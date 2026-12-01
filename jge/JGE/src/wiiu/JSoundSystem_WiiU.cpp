//-------------------------------------------------------------------------------------
//
// JGE++ is a hardware accelerated 2D game SDK for PSP/Windows.
//
// Licensed under the BSD license, see LICENSE in JGE root for details.
//
// Copyright (c) 2007 James Hui (a.k.a. Dr.Watson) <jhkhui@gmail.com>
//
// Wii U sound backend: software mixer with a separate mix for the TV and for
// the GamePad speakers, output through AX.
//
//  * Two mixes (TV, GamePad), so local multiplayer can give every player the
//    sound of their own position: each voice has its own volume / panning
//    per device (JSoundSystem::PlaySampleOn). SDL's audio driver sends one
//    mix to both devices, so it is not used.
//  * Output: four looping AX voices (TV L/R, GamePad L/R), each playing a
//    ring buffer of 16-bit PCM routed to a single channel of one device. A
//    mixer thread keeps the rings filled a few tens of ms ahead of the AX
//    play position.
//  * WAV files are parsed byte by byte (RIFF is little-endian, the Wii U is
//    big-endian) and converted to native signed 16-bit at load time.
//  * Voices are resampled (linear interpolation) to the 48 kHz output, with
//    constant power panning, like the 3DS backend. Instances of the same
//    sample are capped and old voices are stolen, so rapid fire cannot
//    saturate the mix.
//  * Music (MP3) is streamed with libmpg123 from a copy of the file in RAM
//    and plays on both devices.
//
//-------------------------------------------------------------------------------------

#include <SDL.h>
#include <mpg123.h>
#include <whb/log.h>
#include <sndcore2/core.h>
#include <sndcore2/voice.h>
#include <sndcore2/device.h>
#include <coreinit/cache.h>
#include <coreinit/time.h>
#include <coreinit/thread.h>

#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include <math.h>
#include <vector>

#include "../../Dependencies/include/fmod.h"

#include "../../include/JSoundSystem.h"
#include "../../include/JFileSystem.h"

#define NUM_DEVICES             2           // 0 = TV, 1 = GamePad
#define NUM_OUT_CHANNELS        (NUM_DEVICES * 2)

#define RING_FRAMES             4096        // per output channel (~85 ms)
#define LATENCY_FRAMES          1536        // mixed ahead of the play head (~32 ms)
#define MIX_CHUNK               256

#define NUM_VOICES              24
#define MAX_INSTANCES_PER_SFX   3

// Master gain applied to every voice; several full-scale gunshots mixed
// together must stay below the clip point.
#define SFX_GAIN                0.55f
#define MUSIC_GAIN              0.45f

struct Voice
{
    JSample*    sample;
    u64         pos;                    // 32.32 fixed point frame position
    u64         step;                   // source frames per output frame, 32.32
    float       gainL[NUM_DEVICES];
    float       gainR[NUM_DEVICES];
    u32         startStamp;
    bool        active;
};

struct MusicStream
{
    mpg123_handle*      mh;
    std::vector<u8>     file;       // whole MP3 in memory
    std::vector<s16>    pcm;        // decoded chunk, interleaved
    int                 pcmFrames;
    int                 channels;
    long                rate;
    u64                 pos;        // 32.32 position inside pcm
    bool                playing;
    bool                looping;
    bool                ended;
};

static Voice             gVoices[NUM_VOICES];
static u32               gPlayStamp = 0;
static int               gOutRate = 48000;
static MusicStream*      gMusic = NULL;      // stream being played (owned by its JMusic)
static float             gMasterVolume = 1.0f;

// Output
static bool              gAudioReady = false;
static bool              gAxInitedHere = false;
static AXVoice*          gAxVoices[NUM_OUT_CHANNELS];
static s16*              gRing[NUM_OUT_CHANNELS];
static u32               gWritePos = 0;
static SDL_mutex*        gMutex = NULL;
static SDL_Thread*       gMixThread = NULL;
static volatile bool     gMixRunning = false;
static float             gMix[NUM_OUT_CHANNELS][MIX_CHUNK];

static inline void Lock()   { if (gMutex) SDL_LockMutex(gMutex); }
static inline void Unlock() { if (gMutex) SDL_UnlockMutex(gMutex); }

//////////////////////////////////////////////////////////////////////////
// Music stream
//////////////////////////////////////////////////////////////////////////

static bool MusicRestart(MusicStream* m)
{
    mpg123_close(m->mh);
    if (mpg123_open_feed(m->mh) != MPG123_OK)
        return false;
    if (mpg123_feed(m->mh, &m->file[0], m->file.size()) != MPG123_OK)
        return false;
    m->pcmFrames = 0;
    m->pos = 0;
    m->ended = false;
    return true;
}

// Decode the next chunk into m->pcm. Returns false at the end of the track.
static bool MusicDecode(MusicStream* m)
{
    const size_t kChunkBytes = 8192;
    m->pcm.resize(kChunkBytes / sizeof(s16));
    for (int tries = 0; tries < 8; ++tries)
    {
        size_t done = 0;
        int err = mpg123_read(m->mh, (unsigned char*)&m->pcm[0], kChunkBytes, &done);
        if (err == MPG123_NEW_FORMAT)
        {
            int enc = 0;
            mpg123_getformat(m->mh, &m->rate, &m->channels, &enc);
            if (done == 0) continue;
        }
        if (done > 0)
        {
            m->pcmFrames = (int)(done / (sizeof(s16) * m->channels));
            m->pos = 0;
            return m->pcmFrames > 0;
        }
        if (err == MPG123_NEED_MORE || err == MPG123_DONE)
        {
            if (m->looping && MusicRestart(m))
                continue;
            return false;
        }
        if (err != MPG123_OK && err != MPG123_NEW_FORMAT)
            return false;
    }
    return false;
}

static void MixMusic(int frames)
{
    MusicStream* m = gMusic;
    if (!m || !m->playing || m->ended)
        return;

    float gain = MUSIC_GAIN * gMasterVolume;
    u64 step = ((u64)m->rate << 32) / (u64)gOutRate;
    for (int i = 0; i < frames; ++i)
    {
        int idx = (int)(m->pos >> 32);
        if (idx >= m->pcmFrames)
        {
            if (!MusicDecode(m))
            {
                m->ended = true;
                m->playing = false;
                return;
            }
            idx = 0;
        }
        float l, r;
        if (m->channels == 2)
        {
            l = m->pcm[idx * 2];
            r = m->pcm[idx * 2 + 1];
        }
        else
            l = r = m->pcm[idx];
        l *= gain;
        r *= gain;
        for (int d = 0; d < NUM_DEVICES; ++d)
        {
            gMix[d*2][i]     += l;
            gMix[d*2 + 1][i] += r;
        }
        m->pos += step;
    }
}

//////////////////////////////////////////////////////////////////////////
// Mixer (mixer thread, called with the lock held)
//////////////////////////////////////////////////////////////////////////

static void MixVoice(Voice& v, int frames)
{
    JSample* s = v.sample;
    const s16* data = (const s16*)s->mSample;
    u32 n = s->mNumSamples;
    bool stereo = (s->mFormat == 2);

    for (int i = 0; i < frames; ++i)
    {
        u32 idx = (u32)(v.pos >> 32);
        if (idx >= n)
        {
            v.active = false;
            v.sample = NULL;
            return;
        }
        float frac = (float)(u32)(v.pos & 0xFFFFFFFFu) * (1.0f / 4294967296.0f);
        u32 nxt = (idx + 1 < n) ? idx + 1 : idx;
        float l, r;
        if (stereo)
        {
            l = data[idx*2]   + (data[nxt*2]   - data[idx*2])   * frac;
            r = data[idx*2+1] + (data[nxt*2+1] - data[idx*2+1]) * frac;
        }
        else
        {
            l = r = data[idx] + (data[nxt] - data[idx]) * frac;
        }
        for (int d = 0; d < NUM_DEVICES; ++d)
        {
            gMix[d*2][i]     += l * v.gainL[d];
            gMix[d*2 + 1][i] += r * v.gainR[d];
        }
        v.pos += v.step;
    }
}

// Mix `frames` (<= MIX_CHUNK) frames and store them in the rings at gWritePos.
static void RenderChunk(int frames)
{
    for (int c = 0; c < NUM_OUT_CHANNELS; ++c)
        memset(gMix[c], 0, sizeof(float) * frames);

    for (int i = 0; i < NUM_VOICES; ++i)
        if (gVoices[i].active && gVoices[i].sample)
            MixVoice(gVoices[i], frames);

    MixMusic(frames);

    for (int c = 0; c < NUM_OUT_CHANNELS; ++c)
    {
        u32 pos = gWritePos;
        for (int i = 0; i < frames; ++i)
        {
            float v = gMix[c][i];
            if (v > 32767.0f) v = 32767.0f;
            if (v < -32768.0f) v = -32768.0f;
            gRing[c][pos] = (s16)v;
            if (++pos >= RING_FRAMES) pos = 0;
        }
    }

    // Write the new samples back to memory for the DSP.
    u32 first = gWritePos;
    u32 count1 = (first + frames <= RING_FRAMES) ? frames : (RING_FRAMES - first);
    u32 count2 = frames - count1;
    for (int c = 0; c < NUM_OUT_CHANNELS; ++c)
    {
        DCStoreRange(&gRing[c][first], count1 * sizeof(s16));
        if (count2)
            DCStoreRange(&gRing[c][0], count2 * sizeof(s16));
    }

    gWritePos = (gWritePos + frames) % RING_FRAMES;
}

// Keep the rings LATENCY_FRAMES ahead of the AX play position.
static void FillRings()
{
    u32 play = AXGetVoiceCurrentOffsetEx(gAxVoices[0], gRing[0]);
    if (play >= RING_FRAMES) play %= RING_FRAMES;

    u32 ahead = (gWritePos + RING_FRAMES - play) % RING_FRAMES;
    if (ahead > LATENCY_FRAMES * 2)
    {
        // The play head passed us (we were late): restart just ahead of it.
        gWritePos = play;
        ahead = 0;
    }
    while (ahead < LATENCY_FRAMES)
    {
        int n = LATENCY_FRAMES - ahead;
        if (n > MIX_CHUNK) n = MIX_CHUNK;
        RenderChunk(n);
        ahead += n;
    }
}

static int SDLCALL MixThread(void* unused)
{
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    while (gMixRunning)
    {
        Lock();
        FillRings();
        Unlock();
        OSSleepTicks(OSMillisecondsToTicks(2));
    }
    return 0;
}

static bool StartOutput()
{
    if (!AXIsInit())
    {
        AXInitParams params;
        memset(&params, 0, sizeof(params));
        params.renderer = AX_INIT_RENDERER_48KHZ;
        params.pipeline = AX_INIT_PIPELINE_SINGLE;
        AXInitWithParams(&params);
        gAxInitedHere = true;
    }
    if (!AXIsInit())
    {
        WHBLogPrint("JSoundSystem: AX init failed");
        return false;
    }
    gOutRate = (int)AXGetInputSamplesPerSec();
    if (gOutRate <= 0) gOutRate = 48000;

    for (int c = 0; c < NUM_OUT_CHANNELS; ++c)
    {
        gRing[c] = (s16*)memalign(0x40, RING_FRAMES * sizeof(s16));
        if (!gRing[c]) return false;
        memset(gRing[c], 0, RING_FRAMES * sizeof(s16));
        DCFlushRange(gRing[c], RING_FRAMES * sizeof(s16));

        AXVoice* v = AXAcquireVoice(31, NULL, NULL);
        if (!v)
        {
            WHBLogPrintf("JSoundSystem: AXAcquireVoice %d failed", c);
            return false;
        }
        gAxVoices[c] = v;

        int device = c / 2;     // 0 = TV, 1 = GamePad
        int channel = c % 2;    // 0 = left, 1 = right

        AXVoiceBegin(v);
        AXSetVoiceType(v, 0);

        AXVoiceVeData ve;
        ve.volume = 0x8000;
        ve.delta = 0;
        AXSetVoiceVe(v, &ve);

        // Route this voice to one channel of one device only.
        AXVoiceDeviceMixData tvMix[6], drcMix[6];
        memset(tvMix, 0, sizeof(tvMix));
        memset(drcMix, 0, sizeof(drcMix));
        if (device == 0) tvMix[channel].bus[0].volume = 0x8000;
        else             drcMix[channel].bus[0].volume = 0x8000;
        AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_TV, 0, tvMix);
        AXSetVoiceDeviceMix(v, AX_DEVICE_TYPE_DRC, 0, drcMix);

        AXSetVoiceSrcType(v, AX_VOICE_SRC_TYPE_NONE);
        AXSetVoiceSrcRatio(v, 1.0f);

        AXVoiceOffsets off;
        memset(&off, 0, sizeof(off));
        off.dataType = AX_VOICE_FORMAT_LPCM16;
        off.loopingEnabled = AX_VOICE_LOOP_ENABLED;
        off.loopOffset = 0;
        off.endOffset = RING_FRAMES - 1;
        off.currentOffset = 0;
        off.data = gRing[c];
        AXSetVoiceOffsets(v, &off);
        AXVoiceEnd(v);
    }

    // Start the four voices together so they stay in step.
    for (int c = 0; c < NUM_OUT_CHANNELS; ++c)
        AXVoiceBegin(gAxVoices[c]);
    for (int c = 0; c < NUM_OUT_CHANNELS; ++c)
        AXSetVoiceState(gAxVoices[c], AX_VOICE_STATE_PLAYING);
    for (int c = NUM_OUT_CHANNELS - 1; c >= 0; --c)
        AXVoiceEnd(gAxVoices[c]);

    gWritePos = 0;
    gMixRunning = true;
    gMixThread = SDL_CreateThread(MixThread, "JSoundMixer", NULL);
    if (!gMixThread)
    {
        gMixRunning = false;
        WHBLogPrintf("JSoundSystem: mixer thread failed: %s", SDL_GetError());
        return false;
    }
    return true;
}

static void StopOutput()
{
    if (gMixThread)
    {
        gMixRunning = false;
        SDL_WaitThread(gMixThread, NULL);
        gMixThread = NULL;
    }
    for (int c = 0; c < NUM_OUT_CHANNELS; ++c)
    {
        if (gAxVoices[c])
        {
            AXVoiceBegin(gAxVoices[c]);
            AXSetVoiceState(gAxVoices[c], AX_VOICE_STATE_STOPPED);
            AXVoiceEnd(gAxVoices[c]);
            AXFreeVoice(gAxVoices[c]);
            gAxVoices[c] = NULL;
        }
    }
    if (gAxInitedHere)
    {
        AXQuit();
        gAxInitedHere = false;
    }
    for (int c = 0; c < NUM_OUT_CHANNELS; ++c)
    {
        free(gRing[c]);
        gRing[c] = NULL;
    }
}

//////////////////////////////////////////////////////////////////////////
// JMusic / JSample
//////////////////////////////////////////////////////////////////////////

JMusic::JMusic()
{
    mTrack = NULL;
    mStream = NULL;
}

JMusic::~JMusic()
{
    MusicStream* m = (MusicStream*)mStream;
    if (m)
    {
        Lock();
        if (gMusic == m) gMusic = NULL;
        Unlock();
        if (m->mh)
        {
            mpg123_close(m->mh);
            mpg123_delete(m->mh);
        }
        delete m;
    }
    mStream = NULL;
}

JSample::JSample()
{
    mVoice = -1;
    mVolume = 255;
    mPanning = 127;
    mSample = NULL;
    mNumSamples = 0;
    mFormat = 1;        // channel count
    mRate = 22050.0f;
}

JSample::~JSample()
{
    // Make sure the mixer no longer reads this buffer before freeing it.
    Lock();
    for (int i = 0; i < NUM_VOICES; ++i)
    {
        if (gVoices[i].sample == this)
        {
            gVoices[i].active = false;
            gVoices[i].sample = NULL;
        }
    }
    Unlock();

    if (mSample)
        free(mSample);
    mSample = NULL;
}

//////////////////////////////////////////////////////////////////////////
// JSoundSystem
//////////////////////////////////////////////////////////////////////////

JSoundSystem* JSoundSystem::mInstance = NULL;

JSoundSystem* JSoundSystem::GetInstance()
{
    if (mInstance == NULL)
    {
        mInstance = new JSoundSystem();
        mInstance->InitSoundSystem();
    }
    return mInstance;
}

void JSoundSystem::Destroy()
{
    if (mInstance)
    {
        mInstance->DestroySoundSystem();
        delete mInstance;
        mInstance = NULL;
    }
}

JSoundSystem::JSoundSystem()
{
    mCurrentMusic = NULL;
    mVolume = 100;
    mChannel = 0;
}

JSoundSystem::~JSoundSystem()
{
}

void JSoundSystem::InitSoundSystem()
{
    memset(gVoices, 0, sizeof(gVoices));
    memset(gAxVoices, 0, sizeof(gAxVoices));
    memset(gRing, 0, sizeof(gRing));

    mpg123_init();

    gMutex = SDL_CreateMutex();
    gAudioReady = StartOutput();
    if (gAudioReady)
        WHBLogPrintf("JSoundSystem: AX output %d Hz, separate TV / GamePad mixes", gOutRate);
    else
    {
        StopOutput();
        WHBLogPrint("JSoundSystem: no audio output");
    }
}

void JSoundSystem::DestroySoundSystem()
{
    StopOutput();
    gAudioReady = false;
    memset(gVoices, 0, sizeof(gVoices));
    gMusic = NULL;
    if (gMutex)
    {
        SDL_DestroyMutex(gMutex);
        gMutex = NULL;
    }
}

//////////////////////////////////////////////////////////////////////////
// Music
//////////////////////////////////////////////////////////////////////////

JMusic *JSoundSystem::LoadMusic(const char *fileName)
{
    JMusic* music = new JMusic();

    JFileSystem* fs = JFileSystem::GetInstance();
    if (!fs->OpenFile(fileName))
    {
        WHBLogPrintf("JSoundSystem: cannot open music '%s'", fileName);
        return music;
    }
    int size = fs->GetFileSize();
    if (size <= 0)
    {
        fs->CloseFile();
        return music;
    }

    MusicStream* m = new MusicStream();
    m->file.resize(size);
    fs->ReadFile(&m->file[0], size);
    fs->CloseFile();

    int err = 0;
    m->mh = mpg123_new(NULL, &err);
    if (!m->mh)
    {
        WHBLogPrintf("JSoundSystem: mpg123_new failed (%d)", err);
        delete m;
        return music;
    }
    // Signed 16-bit native endian output, any standard rate, mono or stereo.
    mpg123_format_none(m->mh);
    const long* rates = NULL;
    size_t numRates = 0;
    mpg123_rates(&rates, &numRates);
    for (size_t i = 0; i < numRates; ++i)
        mpg123_format(m->mh, rates[i], MPG123_MONO | MPG123_STEREO, MPG123_ENC_SIGNED_16);

    m->channels = 2;
    m->rate = 44100;
    m->pcmFrames = 0;
    m->pos = 0;
    m->playing = false;
    m->looping = false;
    m->ended = false;
    if (!MusicRestart(m))
    {
        WHBLogPrintf("JSoundSystem: cannot decode music '%s'", fileName);
        mpg123_delete(m->mh);
        delete m;
        return music;
    }
    music->mStream = m;
    return music;
}

void JSoundSystem::PlayMusic(JMusic *music, bool looping)
{
    if (!music || !music->mStream)
        return;
    MusicStream* m = (MusicStream*)music->mStream;
    Lock();
    MusicRestart(m);
    m->looping = looping;
    m->playing = true;
    gMusic = m;
    mCurrentMusic = music;
    Unlock();
}

void JSoundSystem::StopMusic(JMusic *music)
{
    Lock();
    if (music && music->mStream && gMusic == (MusicStream*)music->mStream)
    {
        gMusic->playing = false;
        gMusic = NULL;
    }
    if (mCurrentMusic == music)
        mCurrentMusic = NULL;
    Unlock();
}

void JSoundSystem::ResumeMusic(JMusic *music)
{
    if (!music || !music->mStream)
        return;
    Lock();
    MusicStream* m = (MusicStream*)music->mStream;
    if (!m->ended)
    {
        m->playing = true;
        gMusic = m;
        mCurrentMusic = music;
    }
    Unlock();
}

void JSoundSystem::SetVolume(int volume)
{
    mVolume = volume;
    Lock();
    gMasterVolume = (float)volume / 100.0f;
    if (gMasterVolume < 0.0f) gMasterVolume = 0.0f;
    Unlock();
}

//////////////////////////////////////////////////////////////////////////
// WAV loading
//////////////////////////////////////////////////////////////////////////

static inline u32 rd32(const u8* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }
static inline u16 rd16(const u8* p) { return p[0] | (p[1] << 8); }

static bool ParseWav(JSample* sample, const u8* data, int size)
{
    if (size < 12 || memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0)
        return false;

    int channels = 0, bits = 0, fmtTag = 0;
    u32 rate = 0;
    const u8* pcm = NULL;
    u32 pcmSize = 0;

    int pos = 12;
    while (pos + 8 <= size)
    {
        const u8* chunk = data + pos;
        u32 chunkSize = rd32(chunk + 4);
        const u8* body = chunk + 8;
        u32 avail = (u32)(size - (pos + 8));
        if (chunkSize > avail)
            chunkSize = avail;      // truncated file: use what we have

        if (memcmp(chunk, "fmt ", 4) == 0 && chunkSize >= 16)
        {
            fmtTag   = rd16(body);
            channels = rd16(body + 2);
            rate     = rd32(body + 4);
            bits     = rd16(body + 14);
        }
        else if (memcmp(chunk, "data", 4) == 0)
        {
            pcm = body;
            pcmSize = chunkSize;
        }

        pos += 8 + chunkSize + (chunkSize & 1);     // chunks are word aligned
    }

    // 1 = PCM, 0xFFFE = WAVE_FORMAT_EXTENSIBLE (assume integer PCM)
    if (pcm == NULL || (fmtTag != 1 && fmtTag != 0xFFFE))
        return false;
    if (channels < 1 || channels > 2 || (bits != 8 && bits != 16) || rate == 0)
        return false;

    u32 frameBytes = channels * (bits / 8);
    u32 frames = pcmSize / frameBytes;
    if (frames == 0)
        return false;

    u32 count = frames * channels;
    s16* out = (s16*)malloc(count * sizeof(s16));
    if (!out)
        return false;

    if (bits == 8)
    {
        // WAV 8-bit is unsigned.
        for (u32 i = 0; i < count; ++i)
            out[i] = (s16)(((int)pcm[i] - 128) << 8);
    }
    else
    {
        // Little-endian signed 16-bit -> native.
        for (u32 i = 0; i < count; ++i)
            out[i] = (s16)rd16(pcm + i * 2);
    }

    sample->mSample = out;
    sample->mNumSamples = frames;
    sample->mFormat = (u16)channels;
    sample->mRate = (float)rate;
    return true;
}

JSample *JSoundSystem::LoadSample(const char *fileName)
{
    JSample* sample = new JSample();
    if (!sample)
        return NULL;

    JFileSystem* fileSystem = JFileSystem::GetInstance();
    if (!fileSystem->OpenFile(fileName))
        return sample;

    int size = fileSystem->GetFileSize();
    if (size <= 0)
    {
        fileSystem->CloseFile();
        return sample;
    }

    u8* buffer = (u8*)malloc(size);
    if (!buffer)
    {
        fileSystem->CloseFile();
        return sample;
    }
    fileSystem->ReadFile(buffer, size);
    fileSystem->CloseFile();

    if (!ParseWav(sample, buffer, size))
    {
        // Not a RIFF file: headerless unsigned 8-bit mono at 22050 Hz.
        s16* out = (s16*)malloc(size * sizeof(s16));
        if (out)
        {
            for (int i = 0; i < size; ++i)
                out[i] = (s16)(((int)buffer[i] - 128) << 8);
            sample->mSample = out;
            sample->mNumSamples = size;
            sample->mFormat = 1;
            sample->mRate = 22050.0f;
        }
    }

    free(buffer);
    return sample;
}

//////////////////////////////////////////////////////////////////////////
// Playback
//////////////////////////////////////////////////////////////////////////

// Call with the lock held.
static int PickVoice(JSample* sample)
{
    int freeVoice = -1;
    int oldestAny = 0;
    int oldestSame = -1;
    int sameCount = 0;

    for (int i = 0; i < NUM_VOICES; ++i)
    {
        if (!gVoices[i].active)
        {
            gVoices[i].sample = NULL;
            if (freeVoice < 0)
                freeVoice = i;
            continue;
        }

        if (gVoices[i].sample == sample)
        {
            sameCount++;
            if (oldestSame < 0 || (s32)(gVoices[i].startStamp - gVoices[oldestSame].startStamp) < 0)
                oldestSame = i;
        }

        if ((s32)(gVoices[i].startStamp - gVoices[oldestAny].startStamp) < 0)
            oldestAny = i;
    }

    // Do not let one rapid-fire sound occupy (and saturate) every channel.
    if (sameCount >= MAX_INSTANCES_PER_SFX && oldestSame >= 0)
        return oldestSame;

    if (freeVoice >= 0)
        return freeVoice;

    return oldestAny;
}

// JGE volume 0..256, panning 0 (left) .. 255 (right), 127 = centre ->
// constant power gains, normalised so centre == full volume per side.
static void DeviceGains(int volume, int panning, float masterVolume, float* l, float* r)
{
    float vol = (float)volume / 256.0f;
    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;
    vol *= SFX_GAIN * masterVolume;

    float pan = (float)panning / 255.0f;
    if (pan < 0.0f) pan = 0.0f;
    if (pan > 1.0f) pan = 1.0f;

    float gl = cosf(pan * (float)M_PI_2) * 1.41421356f;
    float gr = sinf(pan * (float)M_PI_2) * 1.41421356f;
    if (gl > 1.0f) gl = 1.0f;
    if (gr > 1.0f) gr = 1.0f;
    *l = gl * vol;
    *r = gr * vol;
}

void JSoundSystem::PlaySampleOn(JSample *sample, const int volume[2], const int panning[2])
{
    if (!gAudioReady || sample == NULL || sample->mSample == NULL || sample->mNumSamples == 0)
    {
        if (sample) sample->mVoice = -1;
        return;
    }
    if (volume[0] <= 0 && volume[1] <= 0)
    {
        sample->mVoice = -1;
        return;
    }

    float master = (float)mVolume / 100.0f;
    float gl[NUM_DEVICES], gr[NUM_DEVICES];
    for (int d = 0; d < NUM_DEVICES; ++d)
        DeviceGains(volume[d], panning[d], master, &gl[d], &gr[d]);

    Lock();
    int ch = PickVoice(sample);
    Voice& v = gVoices[ch];
    v.sample = sample;
    v.pos = 0;
    v.step = (u64)(((double)sample->mRate / (double)gOutRate) * 4294967296.0);
    for (int d = 0; d < NUM_DEVICES; ++d)
    {
        v.gainL[d] = gl[d];
        v.gainR[d] = gr[d];
    }
    v.startStamp = ++gPlayStamp;
    v.active = true;
    Unlock();

    sample->mVoice = ch;
}

void JSoundSystem::PlaySample(JSample *sample)
{
    if (sample == NULL)
        return;
    // Same sound on both devices.
    int volume[2]  = { sample->mVolume,  sample->mVolume };
    int panning[2] = { sample->mPanning, sample->mPanning };
    PlaySampleOn(sample, volume, panning);
}

void JSoundSystem::StopSample(int voice)
{
    if (voice < 0 || voice >= NUM_VOICES)
        return;
    Lock();
    gVoices[voice].active = false;
    gVoices[voice].sample = NULL;
    Unlock();
}

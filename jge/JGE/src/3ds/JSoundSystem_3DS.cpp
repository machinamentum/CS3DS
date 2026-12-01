//-------------------------------------------------------------------------------------
//
// JGE++ is a hardware accelerated 2D game SDK for PSP/Windows.
//
// Licensed under the BSD license, see LICENSE in JGE root for details.
//
// Copyright (c) 2007 James Hui (a.k.a. Dr.Watson) <jhkhui@gmail.com>
//
// 3DS sound backend (NDSP).
//
// Fixes over the original port:
//  * WAV files are parsed properly (RIFF "fmt "/"data" chunks). The old code
//    fed the whole file - header included - to the DSP as raw 8-bit audio,
//    which produced a click/noise burst at the start of every sound and pure
//    noise for any 16-bit WAV.
//  * Every voice owns its own ndspWaveBuf. The old code queued the *same*
//    ndspWaveBuf (stored inside JSample) on several channels whenever a sound
//    overlapped itself (automatic weapons, footsteps...). The DSP keeps a
//    linked list through that struct, so this corrupted the queues and the
//    channels played garbage memory -> loud noise.
//  * Format and sample rate are set per voice from the WAV header instead of
//    being hard coded to 8-bit / 22050 Hz.
//  * Polyphase interpolation instead of none (no aliasing / metallic ring).
//  * Instances of the same sample are capped and old voices are stolen in a
//    predictable way, so overlapping gunshots can no longer stack up and clip.
//  * StopSample() is implemented.
//
//-------------------------------------------------------------------------------------

#include <3ds.h>
#include <string.h>
#include <math.h>

#include "../../Dependencies/include/fmod.h"

#include "../../include/JSoundSystem.h"
#include "../../include/JFileSystem.h"

#define NUM_VOICES              24
#define MAX_INSTANCES_PER_SFX   3

// Master gain applied to every voice. Several full-scale gunshots mixed
// together must stay below the DSP's output clamp, otherwise they distort.
#define SFX_GAIN                0.55f

struct Voice
{
    ndspWaveBuf waveBuf;
    JSample*    sample;
    u32         startStamp;
};

static Voice    gVoices[NUM_VOICES];
static u32      gPlayStamp = 0;
static bool     gNdspReady = false;

// Set by main() when ndspInit() succeeded.
bool g3DSAudioAvailable = false;

static inline bool VoiceBusy(int ch)
{
    const ndspWaveBuf& wb = gVoices[ch].waveBuf;
    if (wb.status == NDSP_WBUF_QUEUED || wb.status == NDSP_WBUF_PLAYING)
        return true;
    return false;
}

static void StopVoice(int ch)
{
    if (gNdspReady)
        ndspChnWaveBufClear(ch);
    gVoices[ch].sample = NULL;
    gVoices[ch].waveBuf.status = NDSP_WBUF_DONE;
}

//////////////////////////////////////////////////////////////////////////
JMusic::JMusic()
{
    mTrack = NULL;
}

JMusic::~JMusic()
{
    JSoundSystem::GetInstance()->StopMusic(this);
}


//////////////////////////////////////////////////////////////////////////
JSample::JSample()
{
    mVoice = -1;
    mVolume = 255;
    mPanning = 127;
    mSample = NULL;
    mNumSamples = 0;
    mFormat = NDSP_FORMAT_MONO_PCM8;
    mRate = 22050.0f;
}

JSample::~JSample()
{
    // Make sure the DSP is no longer reading this buffer before freeing it.
    for (int i = 0; i < NUM_VOICES; ++i)
    {
        if (gVoices[i].sample == this)
            StopVoice(i);
    }

    if (mSample)
        linearFree(mSample);
    mSample = NULL;
}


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
    // ndspInit() is done in main(); it fails when the DSP firmware has not been
    // dumped (sdmc:/3ds/dspfirm.cdc). In that case run silently.
    memset(gVoices, 0, sizeof(gVoices));
    for (int i = 0; i < NUM_VOICES; ++i)
        gVoices[i].waveBuf.status = NDSP_WBUF_DONE;

    gNdspReady = g3DSAudioAvailable;
    if (!gNdspReady)
        return;
    for (int i = 0; i < NUM_VOICES; ++i)
    {
        ndspChnReset(i);
        ndspChnSetInterp(i, NDSP_INTERP_POLYPHASE);
        ndspChnSetRate(i, 22050.0f);
        ndspChnSetFormat(i, NDSP_FORMAT_MONO_PCM16);
    }
}


void JSoundSystem::DestroySoundSystem()
{
    for (int i = 0; i < NUM_VOICES; ++i)
        StopVoice(i);
}


JMusic *JSoundSystem::LoadMusic(const char *fileName)
{
    // Streaming music is not used by CSPSP on 3DS.
    return new JMusic();
}


void JSoundSystem::PlayMusic(JMusic *music, bool looping)
{
}


void JSoundSystem::StopMusic(JMusic *music)
{
}


void JSoundSystem::SetVolume(int volume)
{
    mVolume = volume;
}


//////////////////////////////////////////////////////////////////////////
// WAV parsing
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

    u32 bytes = frames * frameBytes;
    u8* out = (u8*)linearAlloc(bytes);
    if (!out)
        return false;

    if (bits == 8)
    {
        // WAV 8-bit is unsigned, the DSP wants signed.
        for (u32 i = 0; i < bytes; ++i)
            out[i] = pcm[i] ^ 0x80;
        sample->mFormat = (channels == 2) ? NDSP_FORMAT_STEREO_PCM8 : NDSP_FORMAT_MONO_PCM8;
    }
    else
    {
        memcpy(out, pcm, bytes);    // little endian signed 16-bit already
        sample->mFormat = (channels == 2) ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16;
    }

    DSP_FlushDataCache(out, bytes);

    sample->mSample = out;
    sample->mNumSamples = frames;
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
        // Not a RIFF file: fall back to the old assumption of headerless
        // unsigned 8-bit mono at 22050 Hz.
        u8* out = (u8*)linearAlloc(size);
        if (out)
        {
            for (int i = 0; i < size; ++i)
                out[i] = buffer[i] ^ 0x80;
            DSP_FlushDataCache(out, size);
            sample->mSample = out;
            sample->mNumSamples = size;
            sample->mFormat = NDSP_FORMAT_MONO_PCM8;
            sample->mRate = 22050.0f;
        }
    }

    free(buffer);
    return sample;
}


//////////////////////////////////////////////////////////////////////////
// Playback
//////////////////////////////////////////////////////////////////////////
static int PickVoice(JSample* sample)
{
    int freeVoice = -1;
    int oldestAny = 0;
    int oldestSame = -1;
    int sameCount = 0;

    for (int i = 0; i < NUM_VOICES; ++i)
    {
        bool busy = VoiceBusy(i);
        if (!busy)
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


void JSoundSystem::PlaySample(JSample *sample)
{
    if (!gNdspReady || sample == NULL || sample->mSample == NULL || sample->mNumSamples == 0)
    {
        if (sample) sample->mVoice = -1;
        return;
    }

    int ch = PickVoice(sample);
    Voice& v = gVoices[ch];

    if (VoiceBusy(ch))
        ndspChnWaveBufClear(ch);

    // JGE: volume 0..256, panning 0 (left) .. 255 (right), 127 = centre.
    float volume = (float)sample->mVolume / 256.0f;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    volume *= SFX_GAIN * ((float)mVolume / 100.0f);

    float pan = (float)sample->mPanning / 255.0f;
    if (pan < 0.0f) pan = 0.0f;
    if (pan > 1.0f) pan = 1.0f;

    // Constant power panning, normalised so centre == full volume per side.
    float l = cosf(pan * (float)M_PI_2) * 1.41421356f;
    float r = sinf(pan * (float)M_PI_2) * 1.41421356f;
    if (l > 1.0f) l = 1.0f;
    if (r > 1.0f) r = 1.0f;

    float mix[12];
    memset(mix, 0, sizeof(mix));
    mix[0] = l * volume;
    mix[1] = r * volume;

    ndspChnSetInterp(ch, NDSP_INTERP_POLYPHASE);
    ndspChnSetFormat(ch, sample->mFormat);
    ndspChnSetRate(ch, sample->mRate);
    ndspChnSetMix(ch, mix);

    memset(&v.waveBuf, 0, sizeof(ndspWaveBuf));
    v.waveBuf.data_vaddr = sample->mSample;
    v.waveBuf.nsamples = sample->mNumSamples;
    v.waveBuf.looping = false;
    v.sample = sample;
    v.startStamp = ++gPlayStamp;

    ndspChnWaveBufAdd(ch, &v.waveBuf);

    sample->mVoice = ch;
}


void JSoundSystem::StopSample(int voice)
{
    if (voice < 0 || voice >= NUM_VOICES)
        return;
    StopVoice(voice);
}

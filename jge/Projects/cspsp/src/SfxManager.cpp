
#include "SfxManager.h"
JSoundSystem* SfxManager::mSoundSystem = NULL;

//------------------------------------------------------------------------------------------------
SfxManager::SfxManager()
{
	mSoundSystem = JSoundSystem::GetInstance();
	mX = 0;
	mY = 0;
#ifdef _WIIU
	mNumListeners = 0;
	for (int i=0; i<SFX_MAX_LISTENERS; i++) {
		mListenerX[i] = mListenerY[i] = 0.0f;
		mListenerDevices[i] = SFX_DEVICE_TV | SFX_DEVICE_GAMEPAD;
	}
#endif
}

//------------------------------------------------------------------------------------------------
SfxManager::~SfxManager()
{
}

//------------------------------------------------------------------------------------------------
int SfxManager::PlaySample(JSample *sample)
{
	sample->mVolume = 256;
	//sample->mVolume *= 255*powf((1*1)/(1*1+distance*distance),0.5);
	sample->mPanning = 127;

	mSoundSystem->PlaySample(sample);
	return sample->mVoice;
}

//------------------------------------------------------------------------------------------------
#ifdef _WIIU
void SfxManager::SetListener(int index, float x, float y, int devices)
{
	if (index < 0 || index >= SFX_MAX_LISTENERS) return;
	mListenerX[index] = x;
	mListenerY[index] = y;
	mListenerDevices[index] = devices;
	if (index >= mNumListeners) mNumListeners = index+1;
}

int SfxManager::PlaySampleFor(JSample *sample, int listener)
{
	if (mNumListeners <= 0 || listener < 0 || listener >= mNumListeners) {
		return PlaySample(sample);
	}
	int volume[2] = { 0, 0 };
	int panning[2] = { 127, 127 };
	if (mListenerDevices[listener] & SFX_DEVICE_TV) volume[0] = 256;
	if (mListenerDevices[listener] & SFX_DEVICE_GAMEPAD) volume[1] = 256;
	mSoundSystem->PlaySampleOn(sample, volume, panning);
	return sample->mVoice;
}
#endif

int SfxManager::PlaySample(JSample *sample, float x, float y)
{
#ifdef _WIIU
	if (mNumListeners > 0) {
		// Per device (0 = TV, 1 = GamePad): volume and panning from the
		// closest listener that hears through it.
		static const int kDeviceBit[2] = { SFX_DEVICE_TV, SFX_DEVICE_GAMEPAD };
		int volume[2] = { 0, 0 };
		int panning[2] = { 127, 127 };
		for (int d=0; d<2; d++) {
			float best = -1.0f, bestDx = 0.0f;
			for (int i=0; i<mNumListeners; i++) {
				if (!(mListenerDevices[i] & kDeviceBit[d])) continue;
				float ldx = mListenerX[i]-x;
				float ldy = mListenerY[i]-y;
				float dist = sqrtf(ldx*ldx+ldy*ldy);
				if (best < 0.0f || dist < best) {
					best = dist;
					bestDx = ldx;
				}
			}
			if (best >= 0.0f && best <= 500) {
				volume[d] = (int)(256-best*(256.0f/500.0f));
				panning[d] = (best > 5) ? (int)(127.5f-(127.5f*(bestDx/best))) : 127;
			}
		}
		if (volume[0] <= 0 && volume[1] <= 0) return -1;
		mSoundSystem->PlaySampleOn(sample, volume, panning);
		return sample->mVoice;
	}
#endif
	//sample = test;
	float dx = mX-x;
	float dy = mY-y;
	float distance = sqrtf(dx*dx+dy*dy);
	if (distance <= 500) {
		sample->mVolume = (int)(256-distance*(256.0f/500.0f));
		//sample->mVolume *= 255*powf((1*1)/(1*1+distance*distance),0.5);
		if (distance > 5) {
			sample->mPanning = (int)(127.5f-(127.5f*(dx/distance)));
		}
		else {
			sample->mPanning = 127;
		}
		mSoundSystem->PlaySample(sample);
		return sample->mVoice;
	}	
	return -1;
}


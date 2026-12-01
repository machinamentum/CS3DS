#ifndef _SFXMANAGER_H_
#define _SFXMANAGER_H_

#include "JSoundSystem.h"
#include "JGE.h"
//------------------------------------------------------------------------------------------------
class SfxManager
{
private:
	static JSoundSystem* mSoundSystem;

protected:

public:
	float mX;
	float mY;


	SfxManager();
	~SfxManager();
	int PlaySample(JSample *sample);
	int PlaySample(JSample *sample, float x, float y);

#ifdef _WIIU
	// Local multiplayer: one listener per local player (their camera). Each
	// listener hears through a set of output devices (SFX_DEVICE_*): with a
	// single player it is both, otherwise player 1 = GamePad, others = TV.
	// A positional sound uses, per device, the closest listener of that
	// device; mX/mY are not used while listeners are set.
	#define SFX_MAX_LISTENERS	5
	#define SFX_DEVICE_TV		1
	#define SFX_DEVICE_GAMEPAD	2
	int mNumListeners;
	float mListenerX[SFX_MAX_LISTENERS];
	float mListenerY[SFX_MAX_LISTENERS];
	int mListenerDevices[SFX_MAX_LISTENERS];
	void SetListener(int index, float x, float y, int devices);
	// Non-positional sound for one listener only (e.g. their hit marker).
	int PlaySampleFor(JSample *sample, int listener);
#endif
	//Voice_Stop(wavfile->voice);
};

#endif

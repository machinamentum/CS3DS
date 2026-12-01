//-------------------------------------------------------------------------------------
//
// JGE++ is a hardware accelerated 2D game SDK for PSP/Windows.
//
// Licensed under the BSD license, see LICENSE in JGE root for details.
// 
// Copyright (c) 2007 James Hui (a.k.a. Dr.Watson) <jhkhui@gmail.com>
// 
//-------------------------------------------------------------------------------------

#ifndef _JGE_H_
#define _JGE_H_

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "JTypes.h"

#define DEBUG_PRINT

//#define _MP3_ENABLED_

#if defined(WIN32) || defined(_3DS)

    #ifdef WIN32
	#include <windows.h>
    #elif defined(_WIIU)
    #include <wut_types.h>      // typedef int32_t BOOL
    #else
    #define BOOL int
    #endif

	void JGEControl();
	BOOL JGEGetKeyState(int key);
	bool JGEGetButtonState(u32 button);
	bool JGEGetButtonClick(u32 button);
    u8 JGEGetAnalogX();
    u8 JGEGetAnalogY();
#ifdef _3DS
    // Right analog stick (3DS: C-stick on New 3DS / Circle Pad Pro on Old
    // 3DS; Wii U: GamePad right stick). -127..127, +x right, +y down (PS Vita
    // port convention). 0 when not present.
    s8 JGEGetAnalogRX();
    s8 JGEGetAnalogRY();
#endif

#ifdef _3DS
#ifndef _WIIU
#include <3ds.h>
#endif
	// Touch screen, in bottom-canvas coordinates (SCREEN_BOTTOM_WIDTH x
	// SCREEN_BOTTOM_HEIGHT). Each returns the state for this frame and the
	// current (or, on release, last) touch position.
	bool JGEGetTouch(int* x, int* y);
	bool JGEGetTouchDown(int* x, int* y);
	bool JGEGetTouchUp(int* x, int* y);
	void JGEResyncInput();
	// Native software keyboard (blocking). True if confirmed.
	bool JGEShowKeyboard(const char* hint, const char* initial, char* out, int maxLen, bool password);
#ifdef _WIIU
	// Console-unique 64-bit hash for a salt (Wii U stand-in for
	// CFGU_GenHashConsoleUnique). Used to build the online account id.
	void JGEGetConsoleHash(u32 salt, u64* out);

	// Screen mode, toggled by a touch button on the GamePad:
	//   1 = 3DS layout: TV shows the game, GamePad is the touch screen
	//       (bottom canvas, SCREEN_BOTTOM_WIDTH x SCREEN_BOTTOM_HEIGHT).
	//   2 = PSP layout: the game (top canvas) is shown on TV and GamePad.
	int JGEGetScreenMode();
	// Mode 1: the button sits in the top right corner of the touch canvas;
	// the game keeps this much of its top row free (canvas units).
	#define WIIU_MODE_BUTTON_CANVAS_W	56
	#define WIIU_MODE_BUTTON_CANVAS_H	28
	// The toggle button, in GamePad panel pixels (854x480), for the current
	// mode. Drawn by the game from JApp::RenderOverlay().
	void JGEGetScreenModeButton(int* x, int* y, int* w, int* h);
	bool JGEIsScreenModeButtonPressed();

	// Input ports: 0 = GamePad, 1..4 = Wii Remote / Classic / Pro Controller
	// channels. JGEGetButtonState/Click and JGEGetAnalog* read the port set
	// here (default 0), so local players are handled one after the other.
	#define JGE_MAX_INPUT_PORTS		5
	void JGESetInputPort(int port);
	int  JGEGetInputPort();
	bool JGEIsInputPortConnected(int port);
	// Local multiplayer: number of local players in the game. With 2 or more
	// the GamePad (RenderBottom) and the TV (Render) show different players
	// on the TV-sized canvas, and the touch screen / screen mode are off.
	void JGESetLocalPlayers(int n);
	int  JGEGetLocalPlayers();
#endif
#endif

#else

	#include <pspgu.h>
	#include <pspkernel.h>
	#include <pspdisplay.h>
	#include <pspdebug.h> 
	#include <pspctrl.h>
	#include <time.h>
	#include <string.h>
	#include <pspaudiolib.h>
	#include <psprtc.h>

#endif

//#include "JGEInit.h"

//#include "JTypes.h"

#include "Vector2D.h"

class JApp;
class JResourceManager;
class JFileSystem;
class JParticleSystem;
class JMotionSystem;
class JMusic;

//////////////////////////////////////////////////////////////////////////
/// Game engine main interface.
//////////////////////////////////////////////////////////////////////////
class JGE
{
private:
	JApp *mApp;
//	JResourceManager *mResourceManager;
//	JFileSystem* mFileSystem;

//	JParticleSystem* mParticleSystem;
//	JMotionSystem* mMotionSystem;


#if defined(WIN32) || defined(_3DS)
	float mDeltaTime;

	JMusic *mCurrentMusic;
#else
	SceCtrlData mCtrlPad;
	u32 mOldButtons;

	u64 mLastTime;
	u32 mTickFrequency;

#endif

	bool mDone;

	float mDelta;

	bool mDebug;
	
	bool mPaused;

	char mDebuggingMsg[256];

	bool mCriticalAssert;
	const char *mAssertFile;
	int mAssertLine;


	static JGE* mInstance;

public:

	bool mClicked;

	//////////////////////////////////////////////////////////////////////////
	/// Get JGE instance.
	///
	/// @return JGE instance.
	//////////////////////////////////////////////////////////////////////////
	static JGE* GetInstance();
	static void Destroy();

	void Init();
	void Run();
	void End();

	void Update();
	void Render();
    void RenderBottom();
    void RenderOverlay();
    void ResetClicks();

	void Pause();
	void Resume();

	//////////////////////////////////////////////////////////////////////////
	/// Return system timer in milliseconds.
	///
	/// @return System time in milliseconds.
	//////////////////////////////////////////////////////////////////////////
	int GetTime(void);

	//////////////////////////////////////////////////////////////////////////
	/// Return elapsed time since last frame update.
	///
	/// @return Elapsed time in seconds.
	//////////////////////////////////////////////////////////////////////////
	float GetDelta();

	//////////////////////////////////////////////////////////////////////////
	/// Return frame rate.
	///
	/// @note This is just 1.0f/GetDelat().
	///
	/// @return Number of frames per second.
	//////////////////////////////////////////////////////////////////////////
	float GetFPS();

	//////////////////////////////////////////////////////////////////////////
	/// Check the current state of a button.
	///
	/// @param button - Button id.
	///
	/// @return Button state.
	//////////////////////////////////////////////////////////////////////////
	bool GetButtonState(u32 button);

	//////////////////////////////////////////////////////////////////////////
	/// Check if a button is down the first time.
	///
	/// @param button - Button id.
	///
	/// @return Button state.
	//////////////////////////////////////////////////////////////////////////
	bool GetButtonClick(u32 button);

	//////////////////////////////////////////////////////////////////////////
	/// Get x value of the analog pad.
	///
	/// @return X value (0 to 255).
	//////////////////////////////////////////////////////////////////////////
	u8 GetAnalogX();

	//////////////////////////////////////////////////////////////////////////
	/// Get y value of the analog pad.
	///
	/// @return Y value (0 to 255).
	//////////////////////////////////////////////////////////////////////////
	u8 GetAnalogY();

#ifdef _3DS
	//////////////////////////////////////////////////////////////////////////
	/// Right analog stick, -127..127 per axis (+y down). See JGEGetAnalogRX.
	//////////////////////////////////////////////////////////////////////////
	s8 GetAnalogRX();
	s8 GetAnalogRY();
#endif


	//////////////////////////////////////////////////////////////////////////
	/// Get if the system is ended or not.
	///
	/// @return Status of the system.
	//////////////////////////////////////////////////////////////////////////
	bool IsDone() { return mDone; }
	

	//////////////////////////////////////////////////////////////////////////
	/// Set the user's core application class.
	///
	/// @param app - User defined application class.
	//////////////////////////////////////////////////////////////////////////
	void SetApp(JApp *app);
	

	//////////////////////////////////////////////////////////////////////////
	/// Print debug message.
	///
	//////////////////////////////////////////////////////////////////////////
	void printf(const char *format, ...);


	void Assert(const char *filename, long lineNumber);

#if defined(WIN32) || defined(_3DS)
	void SetDelta(int delta);
#endif

protected:
	JGE();
	~JGE();


};


#endif

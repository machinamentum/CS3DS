#ifndef _TOUCHUI_H_
#define _TOUCHUI_H_

// Shared pieces of the bottom-screen touch menus (buy menu, team menu).
// Canvas: SCREEN_BOTTOM_WIDTH x SCREEN_BOTTOM_HEIGHT (3DS: 320x240, 1:1 with
// the panel; Wii U GamePad: 427x240, x2 on the panel); touch input arrives in
// the same coordinates. Layouts derive from TOUCH_W so they fill either.

#ifdef _3DS

#include "JGE.h"
#include "JRenderer.h"

// Hit codes for non-item elements (items use their slot index, >= 0).
#define TOUCH_HIT_NONE		-100
#define TOUCH_HIT_CLOSE		-101
#define TOUCH_HIT_BACK		-102
#define TOUCH_HIT_BUY		-103
#define TOUCH_HIT_SCROLL_UP	-104
#define TOUCH_HIT_SCROLL_DN	-105
#define TOUCH_HIT_TAB0		-106
#define TOUCH_HIT_TAB1		-107

// Canvas size, and the right end of the top row (Wii U: the screen mode
// button takes the top right corner).
#define TOUCH_W				((float)SCREEN_BOTTOM_WIDTH)
#define TOUCH_H				((float)SCREEN_BOTTOM_HEIGHT)
#ifdef _WIIU
#define TOUCH_RIGHT			(TOUCH_W - WIIU_MODE_BUTTON_CANVAS_W - 6.0f)
#else
#define TOUCH_RIGHT			TOUCH_W
#endif

// Two columns with a 4 px margin and gap (154 px wide on the 3DS).
#define TOUCH_COL_W			((TOUCH_W - 12.0f) * 0.5f)
#define TOUCH_COL_STEP		(TOUCH_COL_W + 4.0f)

// Header bar: [< Back]  title ........ [X]
#define TOUCH_HEADER_H		30.0f
#define TOUCH_TOP_Y			2.0f
#define TOUCH_TOP_H			26.0f
#define TOUCH_BACK_X		4.0f
#define TOUCH_BACK_W		60.0f
#define TOUCH_CLOSE_W		40.0f
#define TOUCH_CLOSE_X		(TOUCH_RIGHT - TOUCH_CLOSE_W - 4.0f)

inline bool TouchInRect(int px, int py, float x, float y, float w, float h)
{
	return px >= x && px < x+w && py >= y && py < y+h;
}

// Hit test of the header buttons (TOUCH_HIT_NONE when outside them).
int TouchHeaderHitTest(int px, int py, bool hasBack);
int TouchHeaderHitTestEx(int px, int py, bool hasBack, bool hasClose);

// Button background: normal, selected (D-pad / last tap) or pressed (finger on it).
void DrawTouchButton(float x, float y, float w, float h, bool selected, bool pressed);

// Button with auto-fit centered shadowed label.
void DrawTouchButtonText(float x, float y, float w, float h, const char* label, float scale, bool selected, bool pressed, PIXEL_TYPE textColor = ARGB(255,255,255,255));

// Subtle dark framed container panel.
void DrawTouchPanel(float x, float y, float w, float h);

// Clears the screen and draws the header. "hover" is the element under the
// finger (to show the Back / X buttons pressed). rightText (may be NULL) is
// drawn right-aligned before the X button (or right edge) in rightColor.
void DrawTouchHeader(const char* title, bool hasBack, int hover, const char* rightText, PIXEL_TYPE rightColor);
void DrawTouchHeaderEx(const char* title, bool hasBack, bool hasClose, int hover, const char* rightText, PIXEL_TYPE rightColor);

// Two-tab bar spanning the touch width. Returns TOUCH_HIT_TAB0, TOUCH_HIT_TAB1, or TOUCH_HIT_NONE.
int TouchTabsHitTest(int px, int py, float y, float h);
void DrawTouchTabs(float y, float h, const char* leftLabel, const char* rightLabel, int activeTab, int hover);

// Vertical scrollbar with [^] and [v] buttons at top/bottom of (x, y, w, h).
// HitTest returns TOUCH_HIT_SCROLL_UP, TOUCH_HIT_SCROLL_DN, or TOUCH_HIT_NONE.
int TouchScrollbarHitTest(int px, int py, float x, float y, float w, float h);
void DrawTouchScrollbar(float x, float y, float w, float h, int scrollIndex, int visibleCount, int totalCount, int hover);

#ifdef _WIIU
// GamePad "screen mode" toggle (see JGEGetScreenMode). Call from the overlay
// pass (JApp::RenderOverlay), which uses GamePad panel pixels.
void DrawScreenModeButton();
#endif

#endif

#endif

#include "TouchUI.h"
#include "Globals.h"

#ifdef _3DS

int TouchHeaderHitTestEx(int px, int py, bool hasBack, bool hasClose)
{
	if (hasClose && TouchInRect(px,py,TOUCH_CLOSE_X,TOUCH_TOP_Y,TOUCH_CLOSE_W,TOUCH_TOP_H)) return TOUCH_HIT_CLOSE;
	if (hasBack && TouchInRect(px,py,TOUCH_BACK_X,TOUCH_TOP_Y,TOUCH_BACK_W,TOUCH_TOP_H)) return TOUCH_HIT_BACK;
	return TOUCH_HIT_NONE;
}

int TouchHeaderHitTest(int px, int py, bool hasBack)
{
	return TouchHeaderHitTestEx(px, py, hasBack, true);
}

void DrawTouchButton(float x, float y, float w, float h, bool selected, bool pressed)
{
	JRenderer* renderer = JRenderer::GetInstance();
	PIXEL_TYPE fill = ARGB(255,55,62,62);
	if (pressed) fill = ARGB(255,255,200,80);
	else if (selected) fill = ARGB(255,200,150,40);
	renderer->FillRect(x,y,w,h,fill);
	renderer->DrawRect(x,y,w,h,selected ? ARGB(255,255,255,255) : ARGB(255,120,130,130));
}

void DrawTouchButtonText(float x, float y, float w, float h, const char* label, float scale, bool selected, bool pressed, PIXEL_TYPE textColor)
{
	DrawTouchButton(x, y, w, h, selected, pressed);
	if (label == NULL || label[0] == '\0') return;
	gFont->SetBase(0);
	gFont->SetScale(scale);
	float sw = gFont->GetStringWidth(label);
	if (sw > w - 8.0f && sw > 0.0f) {
		gFont->SetScale(scale * (w - 8.0f) / sw);
	}
	float ty = y + (h - gFont->GetHeight()) * 0.5f;
	gFont->SetColor(textColor);
	gFont->DrawShadowedString(label, x + w * 0.5f, ty, JGETEXT_CENTER);
}

void DrawTouchPanel(float x, float y, float w, float h)
{
	JRenderer* renderer = JRenderer::GetInstance();
	renderer->FillRect(x, y, w, h, ARGB(255,40,45,45));
	renderer->DrawRect(x, y, w, h, ARGB(255,120,130,130));
}

void DrawTouchHeaderEx(const char* title, bool hasBack, bool hasClose, int hover, const char* rightText, PIXEL_TYPE rightColor)
{
	JRenderer* renderer = JRenderer::GetInstance();
	renderer->FillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,ARGB(255,30,34,34));
	renderer->FillRect(0,0,SCREEN_WIDTH,TOUCH_HEADER_H,ARGB(255,20,22,22));
	renderer->DrawLine(0,TOUCH_HEADER_H,SCREEN_WIDTH,TOUCH_HEADER_H,ARGB(255,120,130,130));

	gFont->SetBase(0);
	gFont->SetColor(ARGB(255,255,255,255));
	gFont->SetScale(0.9f);
	gFont->DrawShadowedString(title,hasBack ? TOUCH_BACK_X+TOUCH_BACK_W+8 : 8.0f,6);

	if (rightText != NULL) {
		gFont->SetColor(rightColor);
		float rx = hasClose ? (TOUCH_CLOSE_X - 10.0f) : (TOUCH_RIGHT - 8.0f);
		gFont->DrawShadowedString(rightText, rx, 6, JGETEXT_RIGHT);
	}

	if (hasClose) {
		DrawTouchButton(TOUCH_CLOSE_X,TOUCH_TOP_Y,TOUCH_CLOSE_W,TOUCH_TOP_H,false,hover == TOUCH_HIT_CLOSE);
		gFont->SetColor(ARGB(255,255,255,255));
		gFont->SetScale(0.9f);
		gFont->DrawShadowedString("X",TOUCH_CLOSE_X+TOUCH_CLOSE_W/2,6,JGETEXT_CENTER);
	}

	if (hasBack) {
		DrawTouchButton(TOUCH_BACK_X,TOUCH_TOP_Y,TOUCH_BACK_W,TOUCH_TOP_H,false,hover == TOUCH_HIT_BACK);
		gFont->SetColor(ARGB(255,255,255,255));
		gFont->SetScale(0.75f);
		gFont->DrawShadowedString("< Back",TOUCH_BACK_X+TOUCH_BACK_W/2,8,JGETEXT_CENTER);
	}
}

void DrawTouchHeader(const char* title, bool hasBack, int hover, const char* rightText, PIXEL_TYPE rightColor)
{
	DrawTouchHeaderEx(title, hasBack, true, hover, rightText, rightColor);
}

int TouchTabsHitTest(int px, int py, float y, float h)
{
	if (TouchInRect(px, py, 4.0f, y, TOUCH_COL_W, h)) return TOUCH_HIT_TAB0;
	if (TouchInRect(px, py, 4.0f + TOUCH_COL_STEP, y, TOUCH_COL_W, h)) return TOUCH_HIT_TAB1;
	return TOUCH_HIT_NONE;
}

void DrawTouchTabs(float y, float h, const char* leftLabel, const char* rightLabel, int activeTab, int hover)
{
	DrawTouchButtonText(4.0f, y, TOUCH_COL_W, h, leftLabel, 0.8f, activeTab == 0, hover == TOUCH_HIT_TAB0);
	DrawTouchButtonText(4.0f + TOUCH_COL_STEP, y, TOUCH_COL_W, h, rightLabel, 0.8f, activeTab == 1, hover == TOUCH_HIT_TAB1);
}

int TouchScrollbarHitTest(int px, int py, float x, float y, float w, float h)
{
	float btnH = 24.0f;
	if (btnH * 2.0f > h) btnH = h * 0.5f;
	if (TouchInRect(px, py, x, y, w, btnH)) return TOUCH_HIT_SCROLL_UP;
	if (TouchInRect(px, py, x, y + h - btnH, w, btnH)) return TOUCH_HIT_SCROLL_DN;
	return TOUCH_HIT_NONE;
}

void DrawTouchScrollbar(float x, float y, float w, float h, int scrollIndex, int visibleCount, int totalCount, int hover)
{
	JRenderer* renderer = JRenderer::GetInstance();
	float btnH = 24.0f;
	if (btnH * 2.0f > h) btnH = h * 0.5f;

	DrawTouchButtonText(x, y, w, btnH, "^", 0.85f, false, hover == TOUCH_HIT_SCROLL_UP);
	DrawTouchButtonText(x, y + h - btnH, w, btnH, "v", 0.85f, false, hover == TOUCH_HIT_SCROLL_DN);

	float trackY = y + btnH + 2.0f;
	float trackH = h - btnH * 2.0f - 4.0f;
	if (trackH > 4.0f) {
		renderer->FillRect(x + 2.0f, trackY, w - 4.0f, trackH, ARGB(255,20,24,24));
		renderer->DrawRect(x + 2.0f, trackY, w - 4.0f, trackH, ARGB(255,90,100,100));
		if (totalCount > visibleCount && totalCount > 0) {
			float thumbH = trackH * ((float)visibleCount / (float)totalCount);
			if (thumbH < 12.0f) thumbH = 12.0f;
			if (thumbH > trackH - 2.0f) thumbH = trackH - 2.0f;
			int maxScroll = totalCount - visibleCount;
			float frac = (maxScroll > 0) ? ((float)scrollIndex / (float)maxScroll) : 0.0f;
			if (frac < 0.0f) frac = 0.0f;
			if (frac > 1.0f) frac = 1.0f;
			float thumbY = trackY + 1.0f + frac * (trackH - 2.0f - thumbH);
			renderer->FillRect(x + 4.0f, thumbY, w - 8.0f, thumbH, ARGB(255,200,150,40));
		}
	}
}

#ifdef _WIIU
void DrawScreenModeButton()
{
	if (gFont == NULL) return;

	int x, y, w, h;
	JGEGetScreenModeButton(&x, &y, &w, &h);
	int mode = JGEGetScreenMode();
	bool pressed = JGEIsScreenModeButtonPressed();

	JRenderer* renderer = JRenderer::GetInstance();
	if (mode == 1) {
		DrawTouchButton(x, y, w, h, false, pressed);
	}
	else {
		// Drawn over the gameplay: translucent.
		renderer->FillRect(x, y, w, h, pressed ? ARGB(220,255,200,80) : ARGB(140,30,34,34));
		renderer->DrawRect(x, y, w, h, ARGB(200,200,200,200));
	}

	float oldScale = gFont->GetScale();
	gFont->SetColor(pressed ? ARGB(255,0,0,0) : ARGB(255,255,255,255));
	char label[32];
	sprintf(label, "screen mode %d", mode);
	if (mode == 1) {
		// Narrow side-bar button: two lines.
		gFont->SetScale(1.0f);
		float lh = gFont->GetHeight();
		float ty = y + (h - 2.0f * lh) * 0.5f;
		gFont->DrawString("screen", x + w * 0.5f, ty, JGETEXT_CENTER);
		sprintf(label, "mode %d", mode);
		gFont->DrawString(label, x + w * 0.5f, ty + lh, JGETEXT_CENTER);
	}
	else {
		gFont->SetScale(1.0f);
		float sw = gFont->GetStringWidth(label);
		if (sw > w - 8) gFont->SetScale((w - 8) / sw);
		gFont->DrawString(label, x + w * 0.5f, y + (h - gFont->GetHeight()) * 0.5f, JGETEXT_CENTER);
	}
	gFont->SetScale(oldScale);
}
#endif

#endif

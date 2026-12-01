#include "GameStateMenu.h"
#include "TouchUI.h"

GameStateMenu::GameStateMenu(GameApp* parent): GameState(parent)
{
	mGuiController = NULL;
#ifdef _3DS
	mTouchHit = TOUCH_HIT_NONE;
	mTouchFastForward = false;
#endif
}

GameStateMenu::~GameStateMenu()
{

}


void GameStateMenu::Create()
{
	//gFont->SetBase(0);	// using 2nd font
	mGuiController = new JGuiController(100,this);
	//mGuiController->SetShadingBackground(10, 45, 80, 100, ARGB(255,0,0,0));
	if (mGuiController)
	{
		mGuiController->Add(new MenuItem(1, gFont, "singleplayer", SCREEN_WIDTH-20, 100, TYPE_MAIN, JGETEXT_RIGHT, true));
		mGuiController->Add(new MenuItem(2, gFont, "multiplayer", SCREEN_WIDTH-20, 125, TYPE_MAIN, JGETEXT_RIGHT));
		mGuiController->Add(new MenuItem(3, gFont, "settings", SCREEN_WIDTH-20, 150, TYPE_MAIN, JGETEXT_RIGHT));
		mGuiController->Add(new MenuItem(4, gFont, "credits", SCREEN_WIDTH-20, 175, TYPE_MAIN, JGETEXT_RIGHT));
		mGuiController->Add(new MenuItem(5, gFont, "quit", SCREEN_WIDTH-20, 200, TYPE_MAIN, JGETEXT_RIGHT));
	}
}


void GameStateMenu::Destroy()
{
	SAFE_DELETE(mGuiController);

	/**if (mMusic)
		mEngine->FreeMusic(mMusic);**/

}


void GameStateMenu::Start()
{
	gLogout = false;

	mStage = STAGE_MENU;
	mAlpha = 0.0f;
	mInfoX = -400.0f;
#ifdef _3DS
	mTouchHit = TOUCH_HIT_NONE;
	mTouchFastForward = false;
#endif
	//gLogoQuad->SetHotSpot(64.0f, 32.0f);
	mRenderer->EnableVSync(true);

	gFont->SetBase(0);
	/**mMusic = mEngine->LoadMusic("sfx/Expedite.mp3");
	if (mMusic)
	{
		mEngine->PlayMusic(mMusic);
		mEngine->SetVolume(64);
	}**/
}


void GameStateMenu::End()
{
	mRenderer->EnableVSync(false);

	/**if (mMusic)
	{
		mEngine->StopMusic();
		mEngine->FreeMusic(mMusic);		// need to free the music to stop it, bug in mikmodlib
		mMusic = NULL;
	}**/
}


void GameStateMenu::Update(float dt)
{
	if (mStage==STAGE_INIT)
	{
		mAlpha += FADING_SPEED*dt;
		if (mAlpha > 255.0f)
		{
			mAlpha = 255.0f;
			mStage = STAGE_MENU;

			//mEngine->EnableVSync(false);
		}
	}
	else
	{
#ifdef _3DS
		if (DUAL_SCREEN()) {
			UpdateTouch();
		}
#endif
		if (mStage==STAGE_MENU)
		{
			mInfoX *= 0.75f;
			int i = mGuiController->GetCurr();
			mGuiController->Update(dt);
			if (i != mGuiController->GetCurr()) {
				mInfoX = -400.0f;
			}

		}
		else
		{
			mCreditsYPos -= 0.03f*dt;
			if (mEngine->GetButtonState(PSP_CTRL_CROSS)
#ifdef _3DS
				|| mTouchFastForward
#endif
			) {
				mCreditsYPos -= 0.08f*dt;
			}
			if (mEngine->GetButtonClick(PSP_CTRL_CIRCLE)) {
				mStage = STAGE_MENU;
#ifdef _3DS
				mTouchHit = TOUCH_HIT_NONE;
				mTouchFastForward = false;
#endif
			}
		}
	}
}


void GameStateMenu::Render()
{
	mRenderer->ClearScreen(ARGB(255,255,255,255));
	//mRenderer->FillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,ARGB(255,255,255,255));
	if (mStage == STAGE_INIT)
	{
		int alpha = (int)mAlpha;
		gBgQuad->SetColor(ARGB(alpha,255,255,255));
		gLogoQuad->SetColor(ARGB(alpha,255,255,255));
	}

	mRenderer->RenderQuad(gBgQuad, 0.0f, 0.0f);

	if (mStage == STAGE_MENU)
	{
		int i = mGuiController->GetCurr();
		char info[256];
		if (i == 0) {
			strcpy(info,"Play against bots");
		}
		else if (i == 1) {
			strcpy(info,"Play online with other people!");
		}
		else if (i == 2) {
			strcpy(info,"Change settings and view controls");
		}
		else if (i == 3) {
			strcpy(info,"View the credits roll");
		}
		else if (i == 4) {
			strcpy(info,"Quit the game ):");
		}
		else {
			strcpy(info,"");
		}

#ifdef _3DS
		if (DUAL_SCREEN()) {
			mRenderer->RenderQuad(gLogoQuad, (SCREEN_WIDTH_F - gLogoQuad->mWidth) * 0.5f, 24.0f);

			mRenderer->FillRect(0, 174, SCREEN_WIDTH, 32, ARGB(150,0,0,0));
			mRenderer->DrawLine(0, 174, SCREEN_WIDTH, 174, ARGB(140,255,255,255));
			mRenderer->DrawLine(0, 206, SCREEN_WIDTH, 206, ARGB(140,255,255,255));

			gFont->SetBase(0);
			gFont->SetScale(0.85f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString(info, SCREEN_WIDTH_2 + mInfoX, 183, JGETEXT_CENTER);

			gFont->SetScale(0.75f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->DrawShadowedString("Official Website: http://cspsp.appspot.com", 5, SCREEN_HEIGHT-15);

			gFont->SetColor(ARGB(255,200,200,200));
			gFont->SetScale(0.6f);
			char buffer[10];
			sprintf(buffer,"%.2f",VERSION);
			gFont->DrawString(buffer,SCREEN_WIDTH-4,SCREEN_HEIGHT-12,JGETEXT_RIGHT);
			return;
		}
#endif

		mRenderer->RenderQuad(gLogoQuad, 0.0f, 0.0f);
		mRenderer->FillRect(0,98,SCREEN_WIDTH,125,ARGB(100,0,0,0));
		mRenderer->FillRect(0,98+i*25,SCREEN_WIDTH,25,ARGB(255,0,0,0));
		mGuiController->Render();

		gFont->SetScale(0.75f);
		gFont->SetColor(ARGB(255,255,255,255));

		gFont->DrawString(info,10+mInfoX,103+i*25);

		gFont->SetColor(ARGB(255,255,255,255));
		gFont->DrawShadowedString("Official Website: http://cspsp.appspot.com", 5, SCREEN_HEIGHT-15);

		gFont->SetBase(0);
		gFont->SetColor(ARGB(255,200,200,200));
		gFont->SetScale(0.6f);
		char buffer[10];
		sprintf(buffer,"%.2f",VERSION);
		gFont->DrawString(buffer,SCREEN_WIDTH-4,SCREEN_HEIGHT-12,JGETEXT_RIGHT);
	}
	else if (mStage == STAGE_CREDITS)
	{
		gFont->SetBase(0);
		gFont->SetColor(ARGB(255,255,255,255));
		gFont->SetScale(0.75f);

		float y = mCreditsYPos;
		int count = sizeof(mCredits)/sizeof(char *);
		int alpha;
		//float scale;

		//gFont->SetBase(128);

		for (int i=0;i<count;i++)
		{
			if (y > -20.0f && y < SCREEN_HEIGHT_F)
			{
				//alpha = (int)((y/SCREEN_HEIGHT_F)*255.0f);
				alpha = (int)((SCREEN_HEIGHT-abs((int)(y-SCREEN_HEIGHT_2)))*255/(SCREEN_HEIGHT_2));
				if (alpha < 0)
					alpha = 0;
				//scale = 1.0f + (alpha/255.0f);//*0.5f;
				gFont->SetColor(ARGB(255, 255, 255, 255));
				//gFont->SetScale(0.5f);

				if (i < 2) {
					gFont->SetScale(1.0f);
					gFont->DrawShadowedString(mCategories[i], SCREEN_WIDTH_2, y,JGETEXT_CENTER);
				}
				/*else if (i == count-1) {
					gFont->SetScale(1.0f);
					gFont->DrawShadowedString(mCategories[i], SCREEN_WIDTH_2, y,JGETEXT_CENTER);
				}*/
				else {
					gFont->SetScale(0.75f);
					gFont->SetColor(ARGB(255,0,128,255));
					gFont->DrawShadowedString(mCategories[i], 100, y,JGETEXT_RIGHT);
					gFont->SetColor(ARGB(255,255,255,255));
					gFont->DrawShadowedString(mCredits[i], 120, y);
				}

			}
			y += 18.0f;
		}

		//gFont->SetBase(0);
		if (y < 0.0f) {
			mStage = STAGE_MENU;
#ifdef _3DS
			mTouchHit = TOUCH_HIT_NONE;
			mTouchFastForward = false;
#endif
		}
	}
}

#ifdef _3DS
#ifdef _WIIU
#define MM_BTN_X		8.0f
#define MM_BTN_W		210.0f
#define MM_INFO_X		226.0f
#define MM_INFO_W		(TOUCH_W - MM_INFO_X - 8.0f)
#define MM_CRED_X		64.0f
#define MM_CRED_W		(TOUCH_W - 128.0f)
#else
#define MM_BTN_X		8.0f
#define MM_BTN_W		(TOUCH_W - 16.0f)
#define MM_CRED_X		8.0f
#define MM_CRED_W		(TOUCH_W - 16.0f)
#endif
#define MM_BTN_H		36.0f
#define MM_BTN_STEP		40.0f
#define MM_BTN_Y0		(TOUCH_HEADER_H + 6.0f)

#define MM_CRED_FF_Y	(TOUCH_HEADER_H + 30.0f)
#define MM_CRED_FF_H	56.0f
#define MM_CRED_BACK_Y	(MM_CRED_FF_Y + MM_CRED_FF_H + 16.0f)
#define MM_CRED_BACK_H	44.0f

int GameStateMenu::HitTest(int px, int py)
{
	if (mStage == STAGE_MENU) {
		for (int i = 0; i < 5; i++) {
			float y = MM_BTN_Y0 + i * MM_BTN_STEP;
			if (TouchInRect(px, py, MM_BTN_X, y, MM_BTN_W, MM_BTN_H)) return i;
		}
		return TOUCH_HIT_NONE;
	}
	if (mStage == STAGE_CREDITS) {
		int hdr = TouchHeaderHitTestEx(px, py, true, false);
		if (hdr != TOUCH_HIT_NONE) return hdr;
		if (TouchInRect(px, py, MM_CRED_X, MM_CRED_FF_Y, MM_CRED_W, MM_CRED_FF_H)) return 0;
		if (TouchInRect(px, py, MM_CRED_X, MM_CRED_BACK_Y, MM_CRED_W, MM_CRED_BACK_H)) return 1;
	}
	return TOUCH_HIT_NONE;
}

void GameStateMenu::UpdateTouch()
{
	int x, y;
	mTouchFastForward = false;

	if (mStage == STAGE_CREDITS) {
		if (JGEGetTouch(&x, &y) && HitTest(x, y) == 0) {
			mTouchFastForward = true;
		}
	}

	if (JGEGetTouchDown(&x, &y)) {
		mTouchHit = HitTest(x, y);
		if (mStage == STAGE_MENU && mTouchHit >= 0 && mTouchHit < 5) {
			if (mGuiController->GetCurr() != mTouchHit) {
				mGuiController->SetCurr(mTouchHit);
				mInfoX = -400.0f;
			}
		}
	}
	else if (JGEGetTouchUp(&x, &y)) {
		int hit = HitTest(x, y);
		int pressed = mTouchHit;
		mTouchHit = TOUCH_HIT_NONE;
		if (hit != pressed || hit == TOUCH_HIT_NONE) return;

		if (mStage == STAGE_MENU && hit >= 0 && hit < 5) {
			ButtonPressed(100, hit + 1);
		}
		else if (mStage == STAGE_CREDITS) {
			if (hit == TOUCH_HIT_BACK || hit == 1) {
				mStage = STAGE_MENU;
				mTouchFastForward = false;
			}
		}
	}
}
#endif

void GameStateMenu::RenderBottom()
{
#ifdef _3DS
	if (DUAL_SCREEN()) {
		int tx, ty;
		bool touching = JGEGetTouch(&tx, &ty);
		int hover = (touching && mTouchHit != TOUCH_HIT_NONE && HitTest(tx, ty) == mTouchHit) ? mTouchHit : TOUCH_HIT_NONE;

		if (mStage == STAGE_MENU || mStage == STAGE_INIT) {
			char ver[16];
			sprintf(ver, "v%.2f", VERSION);
			DrawTouchHeaderEx("Main Menu", false, false, hover, ver, ARGB(255,200,200,200));

			static const char* labels[5] = {
				"Singleplayer",
				"Multiplayer",
				"Settings",
				"Credits",
				"Quit"
			};
			int curr = mGuiController->GetCurr();
			for (int i = 0; i < 5; i++) {
				float y = MM_BTN_Y0 + i * MM_BTN_STEP;
				DrawTouchButtonText(MM_BTN_X, y, MM_BTN_W, MM_BTN_H, labels[i], 0.95f, i == curr, hover == i);
			}
#ifdef _WIIU
			// Widescreen GamePad right panel: logo + selected item details.
			float py = MM_BTN_Y0;
			float ph = 4 * MM_BTN_STEP + MM_BTN_H;
			DrawTouchPanel(MM_INFO_X, py, MM_INFO_W, ph);
			if (gLogoQuad != NULL) {
				float ls = (MM_INFO_W - 16.0f) / gLogoQuad->mWidth;
				float lw = gLogoQuad->mWidth * ls;
				mRenderer->RenderQuad(gLogoQuad, MM_INFO_X + (MM_INFO_W - lw) * 0.5f, py + 8.0f, 0.0f, ls, ls);
			}
			mRenderer->DrawLine(MM_INFO_X + 10.0f, py + 104.0f, MM_INFO_X + MM_INFO_W - 10.0f, py + 104.0f, ARGB(255,100,110,110));

			static const char* descs[5] = {
				"Play offline against bots",
				"Play online with others",
				"Options and controls",
				"View the credits roll",
				"Exit the game"
			};
			if (curr >= 0 && curr < 5) {
				gFont->SetBase(0);
				gFont->SetScale(0.9f);
				gFont->SetColor(ARGB(255,255,200,80));
				gFont->DrawShadowedString(labels[curr], MM_INFO_X + MM_INFO_W * 0.5f, py + 116.0f, JGETEXT_CENTER);
				gFont->SetScale(0.72f);
				gFont->SetColor(ARGB(255,235,235,235));
				gFont->DrawShadowedString(descs[curr], MM_INFO_X + MM_INFO_W * 0.5f, py + 142.0f, JGETEXT_CENTER);
			}
			gFont->SetScale(0.6f);
			gFont->SetColor(ARGB(255,170,175,175));
			gFont->DrawShadowedString("GamePad Touch Mode", MM_INFO_X + MM_INFO_W * 0.5f, py + ph - 18.0f, JGETEXT_CENTER);
#endif
		}
		else if (mStage == STAGE_CREDITS) {
			DrawTouchHeaderEx("Credits", true, false, hover, NULL, 0);
			DrawTouchButtonText(MM_CRED_X, MM_CRED_FF_Y, MM_CRED_W, MM_CRED_FF_H, "Hold to Fast Forward", 0.9f, mTouchFastForward, mTouchFastForward);
			DrawTouchButtonText(MM_CRED_X, MM_CRED_BACK_Y, MM_CRED_W, MM_CRED_BACK_H, "Return to Menu", 0.9f, false, hover == 1);
		}
		return;
	}
#endif
	mRenderer->ClearScreen(ARGB(255,255,255,255));
	RenderBackgroundCover();
}


void GameStateMenu::ButtonPressed(int controllerId, int controlId)
{
	switch (controlId)
	{
	case 1:
		mParent->SetNextState(GAME_STATE_NEW_GAME);
		break;
	case 2:
		mParent->SetNextState(GAME_STATE_CONNECT);
		break;
	case 3:
		mParent->SetNextState(GAME_STATE_OPTIONS);
		break;
	case 4:		// credits
		mStage = STAGE_CREDITS;
		mCreditsYPos = 270.0f;
		break;
	case 5:
		mEngine->End();
		break;
	}
}
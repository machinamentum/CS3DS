
#include "TeamMenu.h"
#include "Globals.h"
#include "TouchUI.h"

JGE* TeamMenu::mEngine = NULL;
JRenderer* TeamMenu::mRenderer = NULL;

//------------------------------------------------------------------------------------------------
TeamMenu::TeamMenu()
{
	mEngine = JGE::GetInstance();
	mRenderer = JRenderer::GetInstance();
	
	mTeam = NONE;
	mType = 0;

	mIsActive = false;
	mIsSelected = false;
	mCategoryIndex = MAIN1;
	mSelectedIndex = -1;

	mCategories[MAIN1].id = MAIN1;
	mCategories[MAIN1].buttons.push_back(Button(T,"terrorist forces"));
	mCategories[MAIN1].buttons.push_back(Button(CT,"CT forces"));
	mCategories[MAIN1].buttons.push_back(Button(NONE,"spectator"));

	mCategories[CT].id = CT;
	mCategories[CT].buttons.push_back(Button(0,"SEAL TEAM 6"));
	mCategories[CT].buttons.push_back(Button(1,"GSG-9"));
	mCategories[CT].buttons.push_back(Button(2,"SAS"));
	mCategories[CT].buttons.push_back(Button(3,"GIGN"));

	mCategories[T].id = T;
	mCategories[T].buttons.push_back(Button(0,"PHOENIX CONNEXION"));
	mCategories[T].buttons.push_back(Button(1,"ELITE CREW"));
	mCategories[T].buttons.push_back(Button(2,"ARCTIC AVENGERS"));
	mCategories[T].buttons.push_back(Button(3,"GUERILLA WARFARE"));

	mCT = new Person(gPlayersQuads[CT][0],gPlayersDeadQuads[0][0],NULL,NULL,CT,"test",0);
	mT = new Person(gPlayersQuads[T][0],gPlayersDeadQuads[0][0],NULL,NULL,CT,"test",0);
	mCT->mGuns[KNIFE] = new GunObject(&gGuns[0],0,0);
	mT->mGuns[KNIFE] = new GunObject(&gGuns[0],0,0);
	mCT->PickUp(new GunObject(&gGuns[17],0,0));
	mT->PickUp(new GunObject(&gGuns[18],0,0));
	mCT->mX = -SCREEN_WIDTH_2+330;
	mCT->mY = -SCREEN_HEIGHT_2+155;
	mT->mX = -SCREEN_WIDTH_2+330;
	mT->mY = -SCREEN_HEIGHT_2+155;

	mIsOldStyle = true;

	FormatText(mTeamLines,"Eliminate the other team. The first team to kill all of the other players on the other team wins.",130,0.7f);
	FormatText(mCTFLines,"Capture the enemy flag while defending your own. The team with the most captures by the end of the round wins.",130,0.7f);
	FormatText(mFFALines,"Eliminate everyone else. The player with the most kills by the end of the round wins.\n\nTeam selection only matters for your appearance and weapons.",130,0.7f);
#ifdef _3DS
	// Same texts, wrapped for the full width of the bottom screen.
	FormatText(mTeamLinesWide,"Eliminate the other team. The first team to kill all of the other players on the other team wins.",TOUCH_W-16.0f,0.6f);
	FormatText(mCTFLinesWide,"Capture the enemy flag while defending your own. The team with the most captures by the end of the round wins.",TOUCH_W-16.0f,0.6f);
	FormatText(mFFALinesWide,"Eliminate everyone else. The player with the most kills by the end of the round wins.\n\nTeam selection only matters for your appearance and weapons.",TOUCH_W-16.0f,0.6f);
	mTouchHit = TOUCH_HIT_NONE;
#endif
}

//------------------------------------------------------------------------------------------------
TeamMenu::~TeamMenu()
{
	
}

//------------------------------------------------------------------------------------------------
void TeamMenu::Update(float dt)
{
#ifdef _3DS
	// Dual screen (3DS layout): menu on the touch screen.
	if (DUAL_SCREEN()) {
		UpdateTouch();
		if (!mIsActive) return;
	}
#endif
	if (mEngine->GetButtonClick(PSP_CTRL_CIRCLE)) {
		Disable();
		//mIsActive = false;
		//mTeam = CT;
		return;
	}
	if (mEngine->GetButtonClick(PSP_CTRL_TRIANGLE) && mCategoryIndex != MAIN1) {
		mCategoryIndex = MAIN1;
		// The model lists have 4 entries, the main one only 3.
		if (mIsOldStyle) {
			mSelectedIndex = 0;
		}
	}

	if (mEngine->GetButtonClick(PSP_CTRL_CROSS)) {
		if (mSelectedIndex != -1) {
			if (mCategoryIndex == MAIN1 && mSelectedIndex != 2) {
				mCategoryIndex = mCategories[mCategoryIndex].buttons[mSelectedIndex].id;
				if (mIsOldStyle) {
					mSelectedIndex = 0;
				}
			}
			else if (mCategoryIndex == MAIN1 && mSelectedIndex == 2) {
				mTeam = NONE;
				mType = 0;
				mIsSelected = true;
				Disable();
			}
			else {	
				mTeam = mCategoryIndex;
				mType = mCategories[mCategoryIndex].buttons[mSelectedIndex].id;
				mIsSelected = true;
				Disable();
			}
		}
	}

	if (!mIsOldStyle) {
		float aX = mEngine->GetAnalogX()-127.5f;
		float aY = mEngine->GetAnalogY()-127.5f;
		
		int size = mCategories[mCategoryIndex].buttons.size();
		if (aX >= 20 || aX <= -20 || aY >= 20 || aY <= -20) {
			angle = atan2f(aX,aY) + M_PI;
			if (mCategoryIndex == MAIN1) {
				angle += M_PI/3;
			}
			mSelectedIndex = (int)(size*angle/(2*M_PI)+0.5f);
			// The angle can go past 2pi (the team menu adds an offset):
			// wrap instead of reading past the end of the list.
			if (size > 0) mSelectedIndex %= size;
		}
		else {
			mSelectedIndex = -1;
		}
	}
#ifdef _3DS
	else if (DUAL_SCREEN() && UpdateDpadGrid()) {
	}
#endif
	else {
		int size = mCategories[mCategoryIndex].buttons.size();
		if (mEngine->GetButtonClick(PSP_CTRL_UP)) {
			mSelectedIndex--;
			if (mSelectedIndex < 0) mSelectedIndex = size-1;
		}
		else if (mEngine->GetButtonClick(PSP_CTRL_DOWN)) {
			mSelectedIndex++;
			if (mSelectedIndex >= size) mSelectedIndex = 0;
		}
	}

	mCT->Update(dt);
	mT->Update(dt);
}



//------------------------------------------------------------------------------------------------
void TeamMenu::Render()
{	
	if (!mIsActive) return;
#ifdef _3DS
	if (DUAL_SCREEN()) {
		// The menu itself lives on the bottom screen; just point there.
		mRenderer->FillRect(SCREEN_WIDTH_2-110,SCREEN_HEIGHT-62,220,36,ARGB(200,45,50,50));
		mRenderer->DrawRect(SCREEN_WIDTH_2-110,SCREEN_HEIGHT-62,220,36,ARGB(255,255,255,255));
		gFont->SetColor(ARGB(255,255,255,255));
		gFont->SetScale(0.75f);
		gFont->DrawShadowedString("Team Select - touch screen",SCREEN_WIDTH_2,SCREEN_HEIGHT-59,JGETEXT_CENTER);
		gFont->SetScale(0.6f);
		gFont->DrawShadowedString("[DPAD+A] Select  [X] Return  [B] Cancel",SCREEN_WIDTH_2,SCREEN_HEIGHT-42,JGETEXT_CENTER);
		return;
	}
#endif
	mRenderer->FillRect(300-70,25,SCREEN_WIDTH-300-10+65,SCREEN_HEIGHT-40,ARGB(200,45,50,50));
	mRenderer->DrawRect(300-70,25,SCREEN_WIDTH-300-10+65,SCREEN_HEIGHT-40,ARGB(255,255,255,255));
	//mRenderer->FillCircle(SCREEN_WIDTH_2,SCREEN_HEIGHT_2,SCREEN_HEIGHT_2,ARGB(200,50,50,50));
	gFont->SetColor(ARGB(255,255,255,255));
	gFont->SetScale(1.0f);
	gFont->DrawString("Team Select", 310-70, 40);
	gFont->SetScale(0.75f);

	if (!mIsOldStyle) {
		gFont->DrawString("[ANALOG+A] Select",320-70,70);
	}
	else {
		gFont->DrawString("[DIR PAD+A] Select",320-70,70);
	}
	gFont->DrawString("[B] Cancel",320-70,90);
	if (mCategoryIndex != MAIN1) {
		gFont->DrawString("[^] Return",320-70,110);
	}

	if (mCategoryIndex == MAIN1) {
		if (*mGameType == TEAM) {
			gFont->SetScale(0.75f);
			gFont->DrawString("Team Deathmatch",310-70,140);
			gFont->SetScale(0.6f);
			for (int i=0; i<mTeamLines.size(); i++) {
				gFont->DrawString(mTeamLines[i],315-70,160+10*i);
			}
		}
		else if (*mGameType == FFA) {
			gFont->SetScale(0.75f);
			gFont->DrawString("Free for All",310-70,140);
			gFont->SetScale(0.6f);
			for (int i=0; i<mFFALines.size(); i++) {
				gFont->DrawString(mFFALines[i],315-70,160+10*i);
			}
		}
		else if (*mGameType == CTF) {
			gFont->SetScale(0.75f);
			gFont->DrawString("Capture the Flag",310-70,140);
			gFont->SetScale(0.6f);
			for (int i=0; i<mCTFLines.size(); i++) {
				gFont->DrawString(mCTFLines[i],315-70,160+10*i);
			}
		}
	}

	int size = mCategories[mCategoryIndex].buttons.size();
	float theta = -M_PI_2;
	if (mCategoryIndex == MAIN1) {
		theta += M_PI/3;
	}
	float step = 1.0f/size*(2*M_PI);
	for (int i=0; i<size; i++) {
		//float theta = (float)i/size*(2*M_PI);
		float x = 115+60*cosf(theta);
		float y = SCREEN_HEIGHT_2+60*sinf(theta);
		if (mIsOldStyle) {
			x = 50;
			y = 25+32*i;
		}

		if (i == mSelectedIndex) {
			gFont->SetColor(ARGB(255,255,255,255));
			if (mCategoryIndex == MAIN1) {
				if (i == T) {
					gFont->SetColor(ARGB(255,255,64,64));
				}
				else if (i == CT) {
					gFont->SetColor(ARGB(255,153,204,255));
				}
			}
			else if (mCategoryIndex == T) {
				gFont->SetColor(ARGB(255,255,64,64));
			}
			else if (mCategoryIndex == CT) {
				gFont->SetColor(ARGB(255,153,204,255));
			}

			gFont->SetScale(1.0f);
			if (!mIsOldStyle) {
				mRenderer->FillCircle(x,y,30,ARGB(200,255,255,255));
				mRenderer->DrawCircle(x,y,30,ARGB(255,255,255,255));
				gFont->DrawShadowedString(mCategories[mCategoryIndex].buttons[i].name,x,y-8,JGETEXT_CENTER);
			}
			else {
				mRenderer->FillRect(x,y,200,25,ARGB(200,255,255,255));
				mRenderer->DrawRect(x,y,200,25,ARGB(255,255,255,255));
				gFont->DrawShadowedString(mCategories[mCategoryIndex].buttons[i].name,x+10,y+3);
			}
			//mRenderer->FillPolygon(x,y,150,3,M_PI-theta,ARGB(200,255,255,255));
			//mRenderer->FillRect(x-75,y-25,150,50,ARGB(200,255,255,255));
		}
		else {
			gFont->SetScale(0.75f);

			gFont->SetColor(ARGB(255,255,255,255));
			if (mCategoryIndex == MAIN1) {
				if (i == T) {
					gFont->SetColor(ARGB(255,255,64,64));
				}
				else if (i == CT) {
					gFont->SetColor(ARGB(255,153,204,255));
				}
			}
			else if (mCategoryIndex == T) {
				gFont->SetColor(ARGB(255,255,64,64));
			}
			else if (mCategoryIndex == CT) {
				gFont->SetColor(ARGB(255,153,204,255));
			}

			if (!mIsOldStyle) {
				mRenderer->FillCircle(x,y,20,ARGB(200,45,50,50));
				mRenderer->DrawCircle(x,y,20,ARGB(255,255,255,255));
				gFont->DrawShadowedString(mCategories[mCategoryIndex].buttons[i].name,x,y-5,JGETEXT_CENTER);
			}
			else {
				mRenderer->FillRect(x,y,200,25,ARGB(200,45,50,50));
				mRenderer->DrawRect(x,y,200,25,ARGB(255,255,255,255));
				gFont->DrawShadowedString(mCategories[mCategoryIndex].buttons[i].name,x+10,y+6);
			}
			//mRenderer->FillPolygon(x,y,150,3,M_PI-theta,ARGB(200,50,50,50));
			//mRenderer->FillRect(x-75,y-25,150,50,ARGB(200,50,50,50));
		}
		//mRenderer->FillRect(x-50,y-10,100,20,ARGB(200,50,50,50));
		
		theta -= step;
	}
	if (mCategoryIndex != MAIN1 && mSelectedIndex != -1) {
		int id = mCategories[mCategoryIndex].buttons[mSelectedIndex].id;
		if (mCategoryIndex == CT) {
			mCT->SetQuads(gPlayersQuads[CT][id],gPlayersDeadQuads[0][0]);
			mCT->Render(0,0);
		}
		else if (mCategoryIndex == T) {
			mT->SetQuads(gPlayersQuads[T][id],gPlayersDeadQuads[0][0]);
			mT->Render(0,0);
		}
	}

	//gFont->SetScale(0.6f);
}

//------------------------------------------------------------------------------------------------
void TeamMenu::Enable()
{	
	mIsSelected = false;
	mIsActive = true;
	mCategoryIndex = MAIN1;
#ifdef _3DS
	// The bottom-screen touch menu is a grid; the radial analog style does
	// not apply there.
	if (DUAL_SCREEN()) mIsOldStyle = true;
	mTouchHit = TOUCH_HIT_NONE;
#endif
	if (!mIsOldStyle) {
		mSelectedIndex = -1;
	}
	else {
		mSelectedIndex = 0;
	}
}

//------------------------------------------------------------------------------------------------
void TeamMenu::Disable()
{	
	//mIsSelected = false;
	mIsActive = false;
	*cross = true;
	//mMainController->SetCurr(0);
	//mMainController->SetActive(true);
	//mMainController->mLastKey = PSP_CTRL_UP;
	//mMainController->mKeyRepeatDelay = JGUI_INITIAL_DELAY;
	/*for (int i=PISTOLS; i<=MACHINEGUNS; i++) {
		mControllers[i]->SetCurr(0);
		mControllers[i]->SetActive(false);
	}*/
}

//------------------------------------------------------------------------------------------------
int TeamMenu::GetTeam()
{
	return mTeam;
}

//------------------------------------------------------------------------------------------------
int TeamMenu::GetType()
{
	return mType;
}

#ifdef _3DS
//------------------------------------------------------------------------------------------------
// Bottom-screen touch menu (TOUCH_W x 240, see TouchUI.h).
//------------------------------------------------------------------------------------------------

#define TM_SPEC_Y	146.0f
#define TM_SPEC_H	28.0f
#define TM_DESC_Y	182.0f

void TeamMenu::GetItemRect(int index, float &x, float &y, float &w, float &h)
{
	if (mCategoryIndex == MAIN1) {
		if (index == 2) { // spectator, full width under the two teams
			x = 4.0f; y = TM_SPEC_Y; w = TOUCH_W - 8.0f; h = TM_SPEC_H;
		}
		else { // T left, CT right
			x = 4.0f + index*TOUCH_COL_STEP; y = TOUCH_HEADER_H + 6.0f; w = TOUCH_COL_W; h = TM_SPEC_Y - 4.0f - y;
		}
	}
	else { // 2x2 grid of models
		int col = index % 2;
		int row = index / 2;
		x = 4.0f + col*TOUCH_COL_STEP;
		y = TOUCH_HEADER_H + 6.0f + row*102.0f;
		w = TOUCH_COL_W;
		h = 98.0f;
	}
}

int TeamMenu::HitTest(int px, int py)
{
	int header = TouchHeaderHitTest(px,py,mCategoryIndex != MAIN1);
	if (header != TOUCH_HIT_NONE) return header;
	int size = mCategories[mCategoryIndex].buttons.size();
	for (int i=0; i<size; i++) {
		float x, y, w, h;
		GetItemRect(i,x,y,w,h);
		if (TouchInRect(px,py,x,y,w,h)) return i;
	}
	return TOUCH_HIT_NONE;
}

void TeamMenu::ActivateItem(int index)
{
	if (mCategoryIndex == MAIN1) {
		if (index == 2) { // spectator
			mTeam = NONE;
			mType = 0;
			mIsSelected = true;
			Disable();
		}
		else { // T / CT: choose the model next
			mCategoryIndex = mCategories[MAIN1].buttons[index].id;
			mSelectedIndex = 0;
		}
	}
	else {
		mTeam = mCategoryIndex;
		mType = mCategories[mCategoryIndex].buttons[index].id;
		mIsSelected = true;
		Disable();
	}
}

// Buttons act on release, only if the finger is still on what it pressed.
void TeamMenu::UpdateTouch()
{
	int x, y;
	if (JGEGetTouchDown(&x,&y)) {
		mTouchHit = HitTest(x,y);
		if (mTouchHit >= 0) {
			mSelectedIndex = mTouchHit;
		}
	}
	else if (JGEGetTouchUp(&x,&y)) {
		int hit = HitTest(x,y);
		int pressed = mTouchHit;
		mTouchHit = TOUCH_HIT_NONE;
		if (hit != pressed || hit == TOUCH_HIT_NONE) return;
		if (hit == TOUCH_HIT_CLOSE) {
			Disable();
		}
		else if (hit == TOUCH_HIT_BACK) {
			mCategoryIndex = MAIN1;
			mSelectedIndex = 0;
		}
		else if (hit >= 0) {
			ActivateItem(hit);
		}
	}
}

// D-pad over the on-screen grid. Returns true if it handled the input.
bool TeamMenu::UpdateDpadGrid()
{
	bool up = mEngine->GetButtonClick(PSP_CTRL_UP);
	bool down = !up && mEngine->GetButtonClick(PSP_CTRL_DOWN);
	bool left = !up && !down && mEngine->GetButtonClick(PSP_CTRL_LEFT);
	bool right = !up && !down && !left && mEngine->GetButtonClick(PSP_CTRL_RIGHT);
	if (!up && !down && !left && !right) return true;

	int i = mSelectedIndex;
	if (mCategoryIndex == MAIN1) {
		// [0 T] [1 CT]
		// [  2 spec  ]
		if (i < 0 || i > 2) i = 0;
		if (left || right) {
			if (i == 0) i = 1;
			else if (i == 1) i = 0;
		}
		else if (up || down) {
			if (i == 2) i = 0;
			else i = 2;
		}
	}
	else {
		// [0] [1]
		// [2] [3]
		if (i < 0 || i > 3) i = 0;
		if (left || right) i ^= 1;
		else i ^= 2;
	}
	mSelectedIndex = i;
	return true;
}

// Draws a player model (gPlayersQuads[team][type]) centred at x,y.
void TeamMenu::RenderPreview(int team, int type, float x, float y, float scale)
{
	Person* p = (team == CT) ? mCT : mT;
	p->SetQuads(gPlayersQuads[team][type],gPlayersDeadQuads[0][0]);
	mRenderer->PushMatrix();
	mRenderer->Translate(x,y,0);
	mRenderer->Scale(scale,scale,0);
	// Person::Render(cx,cy) draws the person at
	// (mX - cx + SCREEN_WIDTH_2, mY - cy + SCREEN_HEIGHT_2); place it at local 0,0.
	p->Render(p->mX + SCREEN_WIDTH_2, p->mY + SCREEN_HEIGHT_2);
	mRenderer->PopMatrix();
}

void TeamMenu::RenderBottom()
{
	if (!mIsActive) return;

	int tx, ty;
	bool touching = JGEGetTouch(&tx,&ty);
	int hover = (touching && mTouchHit != TOUCH_HIT_NONE && HitTest(tx,ty) == mTouchHit) ? mTouchHit : TOUCH_HIT_NONE;

	const char* title = "Team Select";
	const char* mode = NULL;
	std::vector<char*>* lines = NULL;
	if (*mGameType == TEAM) { mode = "Team Deathmatch"; lines = &mTeamLinesWide; }
	else if (*mGameType == FFA) { mode = "Free for All"; lines = &mFFALinesWide; }
	else if (*mGameType == CTF) { mode = "Capture the Flag"; lines = &mCTFLinesWide; }
	if (mCategoryIndex == T) title = "Terrorists";
	else if (mCategoryIndex == CT) title = "Counter-Terrorists";

	DrawTouchHeader(title,mCategoryIndex != MAIN1,hover,(mCategoryIndex == MAIN1) ? mode : NULL,ARGB(255,255,200,0));

	PIXEL_TYPE teamColor[2]; // indexed by T / CT
	teamColor[T] = ARGB(255,255,64,64);
	teamColor[CT] = ARGB(255,153,204,255);

	int size = mCategories[mCategoryIndex].buttons.size();
	for (int i=0; i<size; i++) {
		float x, y, w, h;
		GetItemRect(i,x,y,w,h);
		DrawTouchButton(x,y,w,h,i == mSelectedIndex,hover == i);

		if (mCategoryIndex == MAIN1) {
			if (i == 2) {
				gFont->SetColor(ARGB(255,255,255,255));
				gFont->SetScale(0.8f);
				gFont->DrawShadowedString("Spectator",x+w/2,y+(h-13)/2,JGETEXT_CENTER);
			}
			else {
				int team = mCategories[MAIN1].buttons[i].id;
				RenderPreview(team,0,x+w/2,y+h/2-10,2.0f);
				gFont->SetColor(teamColor[team]);
				gFont->SetScale(0.8f);
				gFont->DrawShadowedString((team == T) ? "Terrorists" : "Counter-Terrorists",x+w/2,y+h-20,JGETEXT_CENTER);
			}
		}
		else {
			int type = mCategories[mCategoryIndex].buttons[i].id;
			RenderPreview(mCategoryIndex,type,x+w/2,y+h/2-8,2.0f);
			gFont->SetColor(teamColor[mCategoryIndex]);
			gFont->SetScale(0.7f);
			gFont->DrawShadowedString(mCategories[mCategoryIndex].buttons[i].name,x+w/2,y+h-16,JGETEXT_CENTER);
		}
	}

	if (mCategoryIndex == MAIN1 && lines != NULL) {
		gFont->SetColor(ARGB(255,220,220,220));
		gFont->SetScale(0.6f);
		for (unsigned int i=0; i<lines->size(); i++) {
			gFont->DrawShadowedString((*lines)[i],8,TM_DESC_Y+10*i);
		}
	}
}
#endif

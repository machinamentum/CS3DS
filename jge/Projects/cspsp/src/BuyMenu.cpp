
#include "BuyMenu.h"
#include "Globals.h"
#include "TouchUI.h"

JGE* BuyMenu::mEngine = NULL;
JRenderer* BuyMenu::mRenderer = NULL;

//------------------------------------------------------------------------------------------------
BuyMenu::BuyMenu(Person* player, Gun guns[])
{
	for (int i=0; i<28; i++) {
		mGuns[i] = guns[i];
	}

	mEngine = JGE::GetInstance();
	mRenderer = JRenderer::GetInstance();
	
	mPlayer = player;

	mChoice = -3;

	mIsActive = false;
	mIsSelected = false;
	mCategoryIndex = MAIN;
	mSelectedIndex = -1;

	mCategories[T][MAIN].id = MAIN;
	mCategories[T][MAIN].buttons.push_back(Button(PISTOLS,"pistols"));
	mCategories[T][MAIN].buttons.push_back(Button(SHOTGUNS,"shotguns"));
	mCategories[T][MAIN].buttons.push_back(Button(SMG,"SMGs"));
	mCategories[T][MAIN].buttons.push_back(Button(RIFLES,"rifles"));
	mCategories[T][MAIN].buttons.push_back(Button(MACHINEGUNS,"machine guns"));
	mCategories[T][MAIN].buttons.push_back(Button(EQUIPMENT,"equipment"));
	mCategories[CT][MAIN] = mCategories[T][MAIN];

	for (int i=1; i<=6; i++) {
		if (i == 5) {
			mCategories[CT][PISTOLS].buttons.push_back(Button(i,guns[i].mName));
		}
		else if (i == 6) {
			mCategories[T][PISTOLS].buttons.push_back(Button(i,guns[i].mName));
		}
		else {
			mCategories[T][PISTOLS].buttons.push_back(Button(i,guns[i].mName));
			mCategories[CT][PISTOLS].buttons.push_back(Button(i,guns[i].mName));
		}
	}
	for (int i=7; i<=8; i++) {
		mCategories[T][SHOTGUNS].buttons.push_back(Button(i,guns[i].mName));
		mCategories[CT][SHOTGUNS].buttons.push_back(Button(i,guns[i].mName));
	}	
	for (int i=9; i<=13; i++) {
		if (i == 9) {
			mCategories[CT][SMG].buttons.push_back(Button(i,guns[i].mName));
		}
		else if (i == 10) {
			mCategories[T][SMG].buttons.push_back(Button(i,guns[i].mName));
		}
		else {
			mCategories[T][SMG].buttons.push_back(Button(i,guns[i].mName));
			mCategories[CT][SMG].buttons.push_back(Button(i,guns[i].mName));
		}
	}	
	for (int i=14; i<=23; i++) {
		if (i == 14 || i == 17 || i == 19 || i == 21) {
			mCategories[CT][RIFLES].buttons.push_back(Button(i,guns[i].mName));
		}
		else if (i == 15 || i == 18 || i == 20 || i == 22) {
			mCategories[T][RIFLES].buttons.push_back(Button(i,guns[i].mName));
		}
		else {
			mCategories[T][RIFLES].buttons.push_back(Button(i,guns[i].mName));
			mCategories[CT][RIFLES].buttons.push_back(Button(i,guns[i].mName));
		}
	}	
	mCategories[T][MACHINEGUNS].buttons.push_back(Button(24,guns[24].mName));
	mCategories[CT][MACHINEGUNS].buttons.push_back(Button(24,guns[24].mName));

	for (int i=25; i<=27; i++) {
		mCategories[T][EQUIPMENT].buttons.push_back(Button(i,guns[i].mName));
		mCategories[CT][EQUIPMENT].buttons.push_back(Button(i,guns[i].mName));
	}

	mIsOldStyle = true;
}

//------------------------------------------------------------------------------------------------
BuyMenu::~BuyMenu()
{
}

//------------------------------------------------------------------------------------------------
void BuyMenu::Update(float dt)
{
	int team = mPlayer->mTeam;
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
		return;
	}
	if (mEngine->GetButtonClick(PSP_CTRL_TRIANGLE) && mCategoryIndex != MAIN) {
		mCategoryIndex = MAIN;
#ifdef _3DS
		mSelectedIndex = 0;
		mTouchSelected = -2;
#endif
	}

	if (mEngine->GetButtonClick(PSP_CTRL_CROSS)) {
		if (mSelectedIndex != -1) {
			if (mCategoryIndex == MAIN) {
				mCategoryIndex = mCategories[team][mCategoryIndex].buttons[mSelectedIndex].id;
				if (mIsOldStyle) {
					mSelectedIndex = 0;
				}
#ifdef _3DS
				mTouchSelected = -2;
#endif
			}
			else {	
				Choose(mCategories[team][mCategoryIndex].buttons[mSelectedIndex].id);
			}
		}
		else {
			if (mCategoryIndex == MAIN) {
				Choose(-1);
			}
		}
	}

	if (!mIsOldStyle) {
		float aX = mEngine->GetAnalogX()-127.5f;
		float aY = mEngine->GetAnalogY()-127.5f;
		
		int size = mCategories[team][mCategoryIndex].buttons.size();
		if (aX >= 20 || aX <= -20 || aY >= 20 || aY <= -20) {
			angle = atan2f(aX,aY) + M_PI;
			mSelectedIndex = (int)(size*angle/(2*M_PI)+0.5f);
			// The angle can go past 2pi (the team menu adds an offset):
			// wrap instead of reading past the end of the list.
			if (size > 0) mSelectedIndex %= size;
		}
		else {
			mSelectedIndex = -1;
		}
	}
	else {
#ifdef _3DS
		if (DUAL_SCREEN() && mCategoryIndex == MAIN) {
			// Categories are a 2-column grid (slots 0-3 left, 4.. right):
			// up/down move within the column, left/right jump to the same row
			// of the other column.
			int count = SlotCount();
			int slot = IndexToSlot(mSelectedIndex);
			if (slot < 0 || slot >= count) slot = 0;
			int col = slot / 4;
			int row = slot % 4;
			int colSize = count - col*4;
			if (colSize > 4) colSize = 4;
			if (mEngine->GetButtonClick(PSP_CTRL_UP)) {
				row = (row + colSize - 1) % colSize;
			}
			else if (mEngine->GetButtonClick(PSP_CTRL_DOWN)) {
				row = (row + 1) % colSize;
			}
			else if (mEngine->GetButtonClick(PSP_CTRL_LEFT) || mEngine->GetButtonClick(PSP_CTRL_RIGHT)) {
				int other = 1 - col;
				int otherSize = count - other*4;
				if (otherSize > 4) otherSize = 4;
				if (otherSize > 0) {
					col = other;
					if (row >= otherSize) row = otherSize - 1;
				}
			}
			mSelectedIndex = SlotToIndex(col*4 + row);
			return;
		}
#endif
		int size = mCategories[team][mCategoryIndex].buttons.size();
		if (mEngine->GetButtonClick(PSP_CTRL_UP)) {
			mSelectedIndex--;
			if (mCategoryIndex == MAIN) {
				if (mSelectedIndex < -1) mSelectedIndex = size-1;
			}
			else {
				if (mSelectedIndex < 0) mSelectedIndex = size-1;
			}
		}
		else if (mEngine->GetButtonClick(PSP_CTRL_DOWN)) {
			mSelectedIndex++;
			if (mCategoryIndex == MAIN) {
				if (mSelectedIndex >= size) mSelectedIndex = -1;
			}
			else {
				if (mSelectedIndex >= size) mSelectedIndex = 0;
			}
		}
	}
}



//------------------------------------------------------------------------------------------------
void BuyMenu::Render()
{	
	if (!mIsActive) return;
#ifdef _3DS
	if (DUAL_SCREEN()) {
		// The menu itself lives on the bottom screen; just point there.
		mRenderer->FillRect(SCREEN_WIDTH_2-110,SCREEN_HEIGHT-62,220,36,ARGB(200,45,50,50));
		mRenderer->DrawRect(SCREEN_WIDTH_2-110,SCREEN_HEIGHT-62,220,36,ARGB(255,255,255,255));
		gFont->SetColor(ARGB(255,255,255,255));
		gFont->SetScale(0.75f);
		gFont->DrawShadowedString("Buy Menu - touch screen",SCREEN_WIDTH_2,SCREEN_HEIGHT-59,JGETEXT_CENTER);
		gFont->SetScale(0.6f);
		gFont->DrawShadowedString("[DPAD+A] Select  [X] Return  [B] Cancel",SCREEN_WIDTH_2,SCREEN_HEIGHT-42,JGETEXT_CENTER);
		return;
	}
#endif
	mRenderer->FillRect(300,25,SCREEN_WIDTH-300-10,SCREEN_HEIGHT-40,ARGB(200,45,50,50));
	mRenderer->DrawRect(300,25,SCREEN_WIDTH-300-10,SCREEN_HEIGHT-40,ARGB(255,255,255,255));
	//mRenderer->FillCircle(SCREEN_WIDTH_2,SCREEN_HEIGHT_2,SCREEN_HEIGHT_2,ARGB(200,50,50,50));
	gFont->SetColor(ARGB(255,255,255,255));
	gFont->SetScale(1.0f);
	gFont->DrawString("Buy Menu", 310, 40);
	gFont->SetScale(0.75f);

	if (!mIsOldStyle) {
		gFont->DrawString("[ANALOG+X] Select",320,70);
	}
	else {
		gFont->DrawString("[DIR PAD+X] Select",320,70);
	}
	gFont->DrawString("[O] Cancel",320,90);
	if (mCategoryIndex != MAIN) {
		gFont->DrawString("[^] Return",320,110);
	}

	int team = mPlayer->mTeam;
	int size = mCategories[team][mCategoryIndex].buttons.size();
	float theta = -M_PI_2;
	float step = 1.0f/size*(2*M_PI);
	for (int i=0; i<size; i++) {
		//float theta = (float)i/size*(2*M_PI);
		float x = 140+100*cosf(theta);
		float y = SCREEN_HEIGHT_2+100*sinf(theta);

		if (mIsOldStyle) {
			x = 50;
			y = 25+32*i;
		}

		if (i == mSelectedIndex) {
			gFont->SetScale(1.0f);
			int id = 0;
			if (mCategoryIndex != MAIN) {
				id = mCategories[team][mCategoryIndex].buttons[i].id;
				//gFont->DrawShadowedString(mCategories[team][mCategoryIndex].buttons[i].name,x,y,JGETEXT_CENTER);
			}
			else {
				int cid = mCategories[team][mCategoryIndex].buttons[i].id;
				id = mCategories[team][cid].buttons[0].id;
			}
			
			if (!mIsOldStyle) {
				mRenderer->FillCircle(x,y,30,ARGB(200,255,255,255));
				mRenderer->DrawCircle(x,y,30,ARGB(255,255,255,255));
				mRenderer->RenderQuad(mGuns[id].mGroundQuad,x,y-5,0,1.4f,1.4f);
				gFont->DrawShadowedString(mCategories[team][mCategoryIndex].buttons[i].name,x,y,JGETEXT_CENTER);
			}
			else {
				mRenderer->FillRect(x,y,200,25,ARGB(200,255,255,255));
				mRenderer->DrawRect(x,y,200,25,ARGB(255,255,255,255));
				mRenderer->RenderQuad(mGuns[id].mGroundQuad,x+25,y+12,0,1.4f,1.4f);
				gFont->DrawShadowedString(mCategories[team][mCategoryIndex].buttons[i].name,x+50,y+3);
			}
			//mRenderer->FillPolygon(x,y,150,3,M_PI-theta,ARGB(200,255,255,255));
			//mRenderer->FillRect(x-75,y-25,150,50,ARGB(200,255,255,255));
		}
		else {
			gFont->SetScale(0.75f);
			int id = 0;
			if (mCategoryIndex != MAIN) {
				id = mCategories[team][mCategoryIndex].buttons[i].id;
			}
			else {
				int cid = mCategories[team][mCategoryIndex].buttons[i].id;
				id = mCategories[team][cid].buttons[0].id;
			}

			if (!mIsOldStyle) {
				mRenderer->FillCircle(x,y,20,ARGB(200,45,50,50));
				mRenderer->DrawCircle(x,y,20,ARGB(255,255,255,255));
				mRenderer->RenderQuad(mGuns[id].mGroundQuad,x,y-5);
				gFont->DrawShadowedString(mCategories[team][mCategoryIndex].buttons[i].name,x,y+3,JGETEXT_CENTER);
			}
			else {
				mRenderer->FillRect(x,y,200,25,ARGB(200,45,50,50));
				mRenderer->DrawRect(x,y,200,25,ARGB(255,255,255,255));
				mRenderer->RenderQuad(mGuns[id].mGroundQuad,x+25,y+12);
				gFont->DrawShadowedString(mCategories[team][mCategoryIndex].buttons[i].name,x+50,y+6);
			}

			//mRenderer->FillPolygon(x,y,150,3,M_PI-theta,ARGB(200,50,50,50));
			//mRenderer->FillRect(x-75,y-25,150,50,ARGB(200,50,50,50));
		}
		//mRenderer->FillRect(x-50,y-10,100,20,ARGB(200,50,50,50));
		
		theta -= step;
	}

	if (mCategoryIndex == MAIN) {
		float x = 140;
		float y = SCREEN_HEIGHT_2;
		if (mIsOldStyle) {
			x = 50;
			y = 25+32*size;
		}
		if (!mIsOldStyle) {
			if (mSelectedIndex == -1) {
				gFont->SetScale(1.0f);
				mRenderer->FillCircle(x,y,30,ARGB(200,255,255,255));
				mRenderer->DrawCircle(x,y,30,ARGB(255,255,255,255));
				gFont->DrawShadowedString("ammo",x,y,JGETEXT_CENTER);
			}
			else {
				gFont->SetScale(0.75f);
				mRenderer->FillCircle(x,y,20,ARGB(200,45,50,50));
				mRenderer->DrawCircle(x,y,20,ARGB(255,255,255,255));
				gFont->DrawShadowedString("ammo",x,y+3,JGETEXT_CENTER);
			}
		}
		else {
			if (mSelectedIndex == -1) {
				gFont->SetScale(1.0f);
				mRenderer->FillRect(x,y,200,25,ARGB(200,255,255,255));
				mRenderer->DrawRect(x,y,200,25,ARGB(255,255,255,255));
				gFont->DrawShadowedString("ammo",x+50,y+3);
			}
			else {
				gFont->SetScale(0.75f);
				mRenderer->FillRect(x,y,200,25,ARGB(200,45,50,50));
				mRenderer->DrawRect(x,y,200,25,ARGB(255,255,255,255));
				gFont->DrawShadowedString("ammo",x+50,y+6);
			}
		}
	}

	gFont->SetScale(0.6f);
	if (mCategoryIndex != MAIN && mSelectedIndex != -1) {
		int id = mCategories[team][mCategoryIndex].buttons[mSelectedIndex].id;
		mRenderer->RenderQuad(mGuns[id].mGroundQuad,330,155,0,1.4f,1.4f);
		RenderStats(id,310,175,60.0f,90.0f);
	}

	//gFont->printf(SCREEN_WIDTH_2,SCREEN_HEIGHT_2,"%f",angle);
	/*if (mMainController->IsActive()) {
		mMainController->Render();
	}
	else {
		gFont->DrawString("[^] Return", 220, 90);
		for (int i=PISTOLS; i<=EQUIPMENT; i++) {
			if (mControllers[i]->IsActive()) {
				mControllers[i]->Render();
			}
		}
	}*/
	
	/*for (int i=PISTOLS; i<=EQUIPMENT; i++) {
		if (mControllers[i]->IsActive()) {
			int id = mControllers[i]->GetGuiObject(mControllers[i]->GetCurr())->GetId();
			mRenderer->RenderQuad(mGuns[id].mGroundQuad,236,126);
			char buffer[16];
			sprintf(buffer,"Price: $%i",mGuns[id].mCost);
			gFont->DrawString(buffer,220,142);
		}
	}*/
}

//------------------------------------------------------------------------------------------------
// Damage / accuracy / fire rate bars and price of gun "id", top-left at x,y.
void BuyMenu::RenderStats(int id, float x, float y, float barOffset, float barWidth)
{
	gFont->SetScale(0.6f);
	gFont->SetColor(ARGB(255,255,255,255));
	int width = 0;
	float value = 0.0f;
	float min = 0.0f;
	float max = 1.0f;

	if (id != 25 && id != 27) {
		gFont->DrawString("Damage:",x,y);
		mRenderer->FillRect(x+barOffset,y+2,barWidth,5,ARGB(255,100,100,100));

		value = mGuns[id].mDamage;
		min = 5;
		max = 40;
		if (id >= 1 && id <= 6) { //pistols
		}
		else if (id >= 7 && id <= 8) { //shotguns
			if (id == 7) value *= 6;
			else if (id == 8) value *= 4;
			max = 100;
		}
		else if (id >= 9 && id <= 13) { //smgs
		}
		else if (id == 16 || (id >= 21 && id <= 23)) { //snipers
			max = 100;
		}
		else if (id >= 14 && id <= 20) { //rifles
		}
		else if (id == 24) { //machine guns
		}
		else if (id >= 25) { //nades
			max = 100;
		}
		width = barWidth*((value-min)/(max-min));
		if (width > barWidth) width = barWidth;
		else if (width < 0) width = 0;
		mRenderer->FillRect(x+barOffset,y+2,width,5,ARGB(255,255,255,255));
		y += 12;
	}

	if (id != 25 && id != 26 && id != 27) {
		gFont->DrawString("Accuracy:",x,y);
		mRenderer->FillRect(x+barOffset,y+2,barWidth,5,ARGB(255,100,100,100));

		value = M_PI-mGuns[id].mSpread;
		min = M_PI_2+M_PI_4/2;
		max = M_PI;
		if (id >= 1 && id <= 6) { //pistols
		}
		else if (id >= 7 && id <= 8) { //shotguns
		}
		else if (id >= 9 && id <= 13) { //smgs
		}
		else if (id == 16 || (id >= 21 && id <= 23)) { //snipers
			min = 0;
		}
		else if (id >= 14 && id <= 20) { //rifles
		}
		else if (id == 24) { //machine guns
		}
		else if (id >= 25) { //nades
			value = 0;
		}

		width = barWidth*((value-min)/(max-min));
		if (width > barWidth) width = barWidth;
		else if (width < 0) width = 0;
		mRenderer->FillRect(x+barOffset,y+2,width,5,ARGB(255,255,255,255));
		y += 12;

		gFont->DrawString("Fire Rate:",x,y);
		mRenderer->FillRect(x+barOffset,y+2,barWidth,5,ARGB(255,100,100,100));

		value = 2000-mGuns[id].mDelay;
		min = 1850;
		max = 1950;
		if (id >= 1 && id <= 6) { //pistols
		}
		else if (id >= 7 && id <= 8) { //shotguns
			min = 500;
			max = 3000;
		}
		else if (id >= 9 && id <= 13) { //smgs
		}
		else if (id == 16 || (id >= 21 && id <= 23)) { //snipers
			min = 250;
			max = 3500;
		}
		else if (id >= 14 && id <= 20) { //rifles
		}
		else if (id == 24) { //machine guns
		}
		else if (id >= 25) { //nades
			value = 0;
		}
		width = barWidth*((value-min)/(max-min));
		if (width > barWidth) width = barWidth;
		else if (width < 0) width = 0;
		mRenderer->FillRect(x+barOffset,y+2,width,5,ARGB(255,255,255,255));
		y += 12;
	}


	char buffer[16];
	sprintf(buffer,"$%i",mGuns[id].mCost);
	gFont->DrawString("Price",x,y);
	gFont->DrawString(buffer,x+barOffset,y);
}

//------------------------------------------------------------------------------------------------
void BuyMenu::Enable()
{	
	mIsSelected = false;
	mIsActive = true;
	mCategoryIndex = MAIN;
#ifdef _3DS
	// The bottom-screen touch menu is a list/grid; the radial analog style
	// does not apply there.
	if (DUAL_SCREEN()) mIsOldStyle = true;
	mTouchHit = TOUCH_HIT_NONE;
	mTouchWasSelected = false;
	mTouchSelected = -2;
#endif
	if (!mIsOldStyle) {
		mSelectedIndex = -1;
	}
	else {
		mSelectedIndex = 0;
	}
	/*mMainController->SetCurr(0);
	mMainController->SetActive(true);
	mMainController->mLastKey = PSP_CTRL_UP;
	mMainController->mKeyRepeatDelay = JGUI_INITIAL_DELAY;
	for (int i=PISTOLS; i<=EQUIPMENT; i++) {
		mControllers[i]->SetCurr(0);
		mControllers[i]->SetActive(false);
	}*/
}

//------------------------------------------------------------------------------------------------
void BuyMenu::Disable()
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
int BuyMenu::GetChoice()
{
	return mChoice;
}

//------------------------------------------------------------------------------------------------
void BuyMenu::Choose(int choice)
{
	mChoice = choice;
	mIsSelected = true;
	Disable();
}

#ifdef _3DS
//------------------------------------------------------------------------------------------------
// Bottom-screen touch menu. Canvas is SCREEN_BOTTOM_WIDTH x SCREEN_BOTTOM_HEIGHT
// (see TouchUI.h); touch input is reported in the same coordinates.
//
//  MAIN:      header [title, money, X] + 2 columns x 4 rows of categories
//             (slots 0-3 left column, 4-6 right column; the last is ammo).
//  category:  header [< Back, title, money, X] + list of guns on the left,
//             stats of the selected gun and a BUY button on the right.
//------------------------------------------------------------------------------------------------


// (3DS values in comments; all derive from the canvas width.)
#define BM_LIST_W	((TOUCH_W - 16.0f) * 0.5f)		// category list column (x 4..156)
#define BM_PANEL_X	(BM_LIST_W + 10.0f)				// details panel (x 162..316)
#define BM_BUY_X	BM_PANEL_X
#define BM_BUY_Y	196.0f
#define BM_BUY_W	(TOUCH_W - 4.0f - BM_PANEL_X)	// 154
#define BM_BUY_H	40.0f

// HUD "BUY" button (top right; the money box is centred to its left).
#define BM_OPEN_X	(TOUCH_RIGHT - 80.0f)	// 240
#define BM_OPEN_Y	6.0f
#define BM_OPEN_W	74.0f
#define BM_OPEN_H	26.0f

// Items on screen: in MAIN the categories plus the trailing "ammo" entry.
int BuyMenu::SlotCount()
{
	int size = mCategories[mPlayer->mTeam][mCategoryIndex].buttons.size();
	return (mCategoryIndex == MAIN) ? size+1 : size;
}

int BuyMenu::SlotToIndex(int slot)
{
	if (mCategoryIndex == MAIN && slot == SlotCount()-1) return -1; // ammo
	return slot;
}

int BuyMenu::IndexToSlot(int index)
{
	if (mCategoryIndex == MAIN && index == -1) return SlotCount()-1;
	return index;
}

void BuyMenu::GetSlotRect(int slot, float &x, float &y, float &w, float &h)
{
	if (mCategoryIndex == MAIN) {
		int col = slot / 4;
		int row = slot % 4;
		x = 4.0f + col*TOUCH_COL_STEP;
		y = TOUCH_HEADER_H + 6.0f + row*50.0f;
		w = TOUCH_COL_W;
		h = 46.0f;
	}
	else {
		x = 4.0f;
		y = TOUCH_HEADER_H + 6.0f + slot*33.0f;
		w = BM_LIST_W;
		h = 31.0f;
	}
}

int BuyMenu::HitTest(int px, int py)
{
	int header = TouchHeaderHitTest(px,py,mCategoryIndex != MAIN);
	if (header != TOUCH_HIT_NONE) return header;
	if (mCategoryIndex != MAIN) {
		if (mSelectedIndex >= 0 && TouchInRect(px,py,BM_BUY_X,BM_BUY_Y,BM_BUY_W,BM_BUY_H)) return TOUCH_HIT_BUY;
	}
	int count = SlotCount();
	for (int i=0; i<count; i++) {
		float x, y, w, h;
		GetSlotRect(i,x,y,w,h);
		if (TouchInRect(px,py,x,y,w,h)) return i;
	}
	return TOUCH_HIT_NONE;
}

void BuyMenu::ActivateHit(int hit)
{
	int team = mPlayer->mTeam;
	if (hit == TOUCH_HIT_CLOSE) {
		Disable();
	}
	else if (hit == TOUCH_HIT_BACK) {
		mCategoryIndex = MAIN;
		mSelectedIndex = 0;
		mTouchSelected = -2;
	}
	else if (hit == TOUCH_HIT_BUY) {
		if (mCategoryIndex != MAIN && mSelectedIndex >= 0) {
			Choose(mCategories[team][mCategoryIndex].buttons[mSelectedIndex].id);
		}
	}
	else if (hit >= 0) {
		int index = SlotToIndex(hit);
		if (mCategoryIndex == MAIN) {
			if (index == -1) {
				Choose(-1); // ammo
			}
			else {
				mCategoryIndex = mCategories[team][MAIN].buttons[index].id;
				mSelectedIndex = 0;
				mTouchSelected = -2;
			}
		}
		else {
			// First tap selects (shows stats), tapping the selected gun buys it.
			if (mTouchWasSelected) {
				Choose(mCategories[team][mCategoryIndex].buttons[index].id);
			}
			else {
				mSelectedIndex = index;
			}
		}
	}
}

// Buttons act on release, and only if the finger is still on the element it
// pressed, so a slide off a button cancels the tap.
void BuyMenu::UpdateTouch()
{
	int x, y;
	if (JGEGetTouchDown(&x,&y)) {
		mTouchHit = HitTest(x,y);
		mTouchWasSelected = false;
		if (mTouchHit >= 0) {
			int index = SlotToIndex(mTouchHit);
			mTouchWasSelected = (index == mTouchSelected);
			mSelectedIndex = index;
			mTouchSelected = index;
		}
	}
	else if (JGEGetTouchUp(&x,&y)) {
		int hit = HitTest(x,y);
		int pressed = mTouchHit;
		mTouchHit = TOUCH_HIT_NONE;
		if (hit == pressed && hit != TOUCH_HIT_NONE) {
			ActivateHit(hit);
		}
	}
}

void BuyMenu::RenderBottom()
{
	if (!mIsActive) return;

	int team = mPlayer->mTeam;
	int tx, ty;
	bool touching = JGEGetTouch(&tx,&ty);
	int hover = (touching && mTouchHit != TOUCH_HIT_NONE && HitTest(tx,ty) == mTouchHit) ? mTouchHit : TOUCH_HIT_NONE;

	const char* title = "Buy Menu";
	if (mCategoryIndex != MAIN) {
		for (unsigned int i=0; i<mCategories[team][MAIN].buttons.size(); i++) {
			if (mCategories[team][MAIN].buttons[i].id == mCategoryIndex) {
				title = mCategories[team][MAIN].buttons[i].name;
				break;
			}
		}
	}
	char buffer[32];
	sprintf(buffer,"$%i",mPlayer->mMoney);
	DrawTouchHeader(title,mCategoryIndex != MAIN,hover,buffer,ARGB(255,100,200,100));

	// Items
	int count = SlotCount();
	int selectedSlot = IndexToSlot(mSelectedIndex);
	for (int i=0; i<count; i++) {
		float x, y, w, h;
		GetSlotRect(i,x,y,w,h);
		int index = SlotToIndex(i);
		DrawTouchButton(x,y,w,h,i == selectedSlot,hover == i);

		const char* name = "ammo";
		int id = -1;
		if (index >= 0) {
			name = mCategories[team][mCategoryIndex].buttons[index].name;
			if (mCategoryIndex == MAIN) {
				int cid = mCategories[team][MAIN].buttons[index].id;
				id = mCategories[team][cid].buttons[0].id;
			}
			else {
				id = mCategories[team][mCategoryIndex].buttons[index].id;
			}
		}

		// Gun ground quads are 32x32 with a centred hotspot.
		gFont->SetColor(ARGB(255,255,255,255));
		if (mCategoryIndex == MAIN) {
			if (id >= 0) {
				mRenderer->RenderQuad(mGuns[id].mGroundQuad,x+24,y+h/2,0,1.3f,1.3f);
			}
			gFont->SetScale(0.8f);
			gFont->DrawShadowedString(name,x+48,y+h/2-7);
		}
		else {
			// Name on top, price under it, so long names (SMOKE-GRENADE) fit.
			if (id >= 0) {
				mRenderer->RenderQuad(mGuns[id].mGroundQuad,x+20,y+h/2);
			}
			gFont->SetScale(0.7f);
			gFont->DrawShadowedString(name,x+38,y+2);
			if (id >= 0) {
				sprintf(buffer,"$%i",mGuns[id].mCost);
				gFont->SetScale(0.6f);
				gFont->SetColor((mPlayer->mMoney >= mGuns[id].mCost) ? ARGB(255,100,200,100) : ARGB(255,255,64,64));
				gFont->DrawShadowedString(buffer,x+38,y+h-12);
			}
		}
	}

	// Details of the selected gun + BUY button
	if (mCategoryIndex != MAIN) {
		float px = BM_PANEL_X;
		float py = TOUCH_HEADER_H + 6.0f;
		mRenderer->FillRect(px,py,SCREEN_WIDTH-px-4,BM_BUY_Y-py-4,ARGB(255,40,45,45));
		mRenderer->DrawRect(px,py,SCREEN_WIDTH-px-4,BM_BUY_Y-py-4,ARGB(255,120,130,130));

		if (mSelectedIndex >= 0) {
			int id = mCategories[team][mCategoryIndex].buttons[mSelectedIndex].id;
			float pw = SCREEN_WIDTH-px-4;
			mRenderer->RenderQuad(mGuns[id].mGroundQuad,px+pw/2,py+30,0,1.8f,1.8f);
			gFont->SetColor(ARGB(255,255,255,255));
			gFont->SetScale(0.75f);
			gFont->DrawShadowedString(mGuns[id].mName,px+pw/2,py+62,JGETEXT_CENTER);
			RenderStats(id,px+6,py+82,56.0f,pw-56.0f-12.0f);

			bool affordable = mPlayer->mMoney >= mGuns[id].mCost;
			DrawTouchButton(BM_BUY_X,BM_BUY_Y,BM_BUY_W,BM_BUY_H,affordable,hover == TOUCH_HIT_BUY);
			sprintf(buffer,"BUY  $%i",mGuns[id].mCost);
			gFont->SetScale(1.0f);
			gFont->SetColor(affordable ? ARGB(255,255,255,255) : ARGB(255,255,100,100));
			gFont->DrawShadowedString(buffer,BM_BUY_X+BM_BUY_W/2,BM_BUY_Y+11,JGETEXT_CENTER);
		}
	}
}

void BuyMenu::RenderOpenButton()
{
	int tx, ty;
	bool pressed = JGEGetTouch(&tx,&ty) && TouchInRect(tx,ty,BM_OPEN_X,BM_OPEN_Y,BM_OPEN_W,BM_OPEN_H);
	JRenderer* renderer = JRenderer::GetInstance();
	renderer->FillRect(BM_OPEN_X,BM_OPEN_Y,BM_OPEN_W,BM_OPEN_H,pressed ? ARGB(255,255,200,80) : ARGB(220,200,150,40));
	renderer->DrawRect(BM_OPEN_X,BM_OPEN_Y,BM_OPEN_W,BM_OPEN_H,ARGB(255,255,255,255));
	gFont->SetColor(ARGB(255,255,255,255));
	gFont->SetScale(0.9f);
	gFont->DrawShadowedString("BUY",BM_OPEN_X+BM_OPEN_W/2,BM_OPEN_Y+5,JGETEXT_CENTER);
}

bool BuyMenu::IsOpenButtonTapped()
{
	int x, y;
	return JGEGetTouchDown(&x,&y) && TouchInRect(x,y,BM_OPEN_X,BM_OPEN_Y,BM_OPEN_W,BM_OPEN_H);
}
#endif

/*//------------------------------------------------------------------------------------------------
void BuyMenu::ButtonPressed(int controllerId, int controlId)
{
	if (controllerId == MAIN) {
		if (controlId >= PISTOLS && controlId <= EQUIPMENT) {
			mMainController->SetActive(false);
			mControllers[controlId]->SetActive(true);
		}
		else if (controlId == PRIMARYAMMO) {
			mChoice = -1;
			mIsSelected = true;
			Disable();
		}
		else if (controlId == SECONDARYAMMO) {
			mChoice = -2;
			mIsSelected = true;
			Disable();
		}
	}
	else if (controllerId >= PISTOLS && controllerId <= EQUIPMENT) {
		mChoice = controlId;
		mIsSelected = true;
		Disable();
	}

}*/

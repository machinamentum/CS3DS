#include "GameStateNewGame.h"
#include "TouchUI.h"

#ifdef _3DS
#include <malloc.h>

#ifdef _WIIU
#define NG_VISIBLE		6
#else
#define NG_VISIBLE		5
#endif
#endif

GameStateNewGame::GameStateNewGame(GameApp* parent): GameState(parent)
{
#ifdef _3DS
	mTouchHit = TOUCH_HIT_NONE;
	mTouchDownY = 0;
	mTouchDragStartScroll = 0;
	mTouchDragging = false;
	mTouchWasSelected = false;
#endif
}

GameStateNewGame::~GameStateNewGame()
{

}

void GameStateNewGame::Create()
{
	mMapsListBox = new ListBox(0,65,SCREEN_WIDTH,150,25,6);

	strcpy(mSearchString,"");
	mMatch = true;
	mMatchIndex = -1;

	gFont->SetBase(0);	// using 2nd font

	int y = 20;
	#if defined(WIN32)
	for (int i=0; i<10; i++) {
		char buffer[10];
		sprintf(buffer,"test%d",i);
		mMapsListBox->AddItem(new MapItem(buffer));
	}
    #elif defined(_3DS)
    int index = 0;
    DIR *dip;
    struct dirent *dit;
    dip = opendir("maps");
    char fullname[512];

    if (dip != NULL) {
        while ((dit = readdir(dip)) != NULL)
        {
            static char * name;
            name = (char*)memalign( 16, 300);
            sprintf(name,"%s" , dit->d_name);

            if ((dit->d_type == DT_DIR) && stricmp (name, ".") != 0 && stricmp (name, "..") != 0)
            {
                mMapsListBox->AddItem(new MapItem(name));
            }
        }
        closedir(dip);
    }
	#else
	
	int index = 0;
	DIR *dip;
	struct dirent *dit;
	dip = opendir("maps");
	char fullname[512];

	while ((dit = readdir(dip)) != NULL)
	{
		static char * name; 
		name = (char*)memalign( 16, 300); 
		sprintf(name,"%s" , dit->d_name);  
	 
		if ((FIO_S_IFREG & (dit->d_stat.st_mode & FIO_S_IFMT)) == 0 && stricmp (name, ".") != 0 && stricmp (name, "..") != 0) 
		{
			mMapsListBox->AddItem(new MapItem(name));
		}
	}
	closedir(dip);


	/**int index = 0;
	int fd; 
	struct SceIoDirent dirent; 
	fd = sceIoDopen("ms0:/psp/game/cspsp/maps"); 

	memset( &dirent, 0, sizeof(SceIoDirent)); 
	 
	while (sceIoDread(fd, &dirent) > 0) 
	{ 
		static char * name; 
		name = (char*)memalign( 16, 300); 
		sprintf(name,"%s" , dirent.d_name); 
		//sprintf(fullname, "%s/%s", "ms0:/PSP", dirent.d_name); 
	 
		if ((FIO_S_IFREG & (dirent.d_stat.st_mode & FIO_S_IFMT)) == 0 && stricmp (name, ".") != 0 && stricmp (name, "..") != 0) 
		{ 
			if (index == 0) {
				mGuiController->Add(new MenuItem(index, gFont, name, 20, y, TYPE_NORMAL, JGETEXT_LEFT, true));
			}else{
				mGuiController->Add(new MenuItem(index, gFont, name, 20, y, TYPE_NORMAL, JGETEXT_LEFT, false));
			}
			maps.push_back(name);
			index++;
			y += 20;
		} 
	} 
	sceIoDclose(fd);**/

	#endif

	mMapsListBox->Sort(MapItem::Compare);
}


void GameStateNewGame::Destroy()
{
}


void GameStateNewGame::Start()
{
	mRenderer->EnableVSync(true);
#ifdef _3DS
	mTouchHit = TOUCH_HIT_NONE;
	mTouchDragging = false;
	mTouchWasSelected = false;
#endif
}


void GameStateNewGame::End()
{
	mRenderer->EnableVSync(false);
}


void GameStateNewGame::Update(float dt)
{
	if (!gDanzeff->mIsActive) {
#ifdef _3DS
		if (DUAL_SCREEN()) {
			UpdateTouch();
			if (gDanzeff->mIsActive) return;
		}
#endif
		if (mEngine->GetButtonClick(PSP_CTRL_CIRCLE)) {
			mParent->SetNextState(GAME_STATE_MENU);
			return;
		}
		if (mEngine->GetButtonClick(PSP_CTRL_SQUARE)) {
			gDanzeff->Enable();
			gDanzeff->mString = mSearchString;
			gDanzeff->mHint = "Search maps";
		}
		if (mEngine->GetButtonClick(PSP_CTRL_CROSS)) {
			MapItem *item = (MapItem*)mMapsListBox->GetItem();
			if (item != NULL) {
				gMapName = item->name;
				mParent->SetNextState(GAME_STATE_PLAY);
				return;
			}
		}

		int prevItem = mMapsListBox->mItemIndex;
		mMapsListBox->Update(dt);
#ifdef _3DS
		if (DUAL_SCREEN() && mMapsListBox->mItemIndex != prevItem) {
			const int visible = NG_VISIBLE;
			int n = (int)mMapsListBox->mItems.size();
			if (mMapsListBox->mItemIndex < mMapsListBox->mScrollIndex) {
				mMapsListBox->mScrollIndex = mMapsListBox->mItemIndex;
			}
			else if (mMapsListBox->mItemIndex >= mMapsListBox->mScrollIndex + visible) {
				mMapsListBox->mScrollIndex = mMapsListBox->mItemIndex - visible + 1;
			}
			int maxScroll = n - visible;
			if (maxScroll < 0) maxScroll = 0;
			if (mMapsListBox->mScrollIndex > maxScroll) mMapsListBox->mScrollIndex = maxScroll;
			if (mMapsListBox->mScrollIndex < 0) mMapsListBox->mScrollIndex = 0;
		}
#endif
	}
	else {
		gDanzeff->Update(dt);
		if (gDanzeff->mString.length() > 50) {
			gDanzeff->mString = gDanzeff->mString.substr(0,50);
		}
		bool search = false;
		if (stricmp(mSearchString,(char*)gDanzeff->mString.c_str()) != 0) {
			search = true;
			strcpy(mSearchString,(char*)gDanzeff->mString.c_str());
		}
		if (mEngine->GetButtonClick(PSP_CTRL_START) || gDanzeff->mSubmitted) {
			search = true;
			gDanzeff->Disable();
		}
		else if (mEngine->GetButtonClick(PSP_CTRL_SELECT) || gDanzeff->mCancelled) {
			gDanzeff->Disable();
		}

		if (search) {
			mMatch = false;
			mMatchIndex = -1;
			if (strlen(mSearchString) > 0) {
				for (int i=0; i<(int)mMapsListBox->mItems.size(); i++) {
					MapItem *item = (MapItem*)mMapsListBox->mItems[i];
					//printf("%d\n",strnicmp(mSearchString,mMaps[i].name,strlen(mSearchString)));
					int s = strnicmp(mSearchString,item->name,strlen(mSearchString));
					if (s == 0) {
						mMatch = true;
						mMatchIndex = i;
						break;
					}
					else if (s < 0) {
						mMatch = false;
						mMatchIndex = -1;
						break;
					}
				}
			}
			else {
				mMatch = true;
			}
			for (int i=0; i<(int)mMapsListBox->mItems.size(); i++) {
				MapItem *item = (MapItem*)mMapsListBox->mItems[i];
				if (i == mMatchIndex) {
					item->match = true;
					mMapsListBox->SetIndices(mMatchIndex,mMatchIndex);
					if (mMapsListBox->mScrollIndex < 0) mMapsListBox->mScrollIndex = 0;
				}
				else {
					item->match = false;
				}
			}
		}
	}
}


void GameStateNewGame::Render()
{
	mRenderer->ClearScreen(ARGB(255,255,255,255));
	//mRenderer->FillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,ARGB(255,255,255,255));
	mRenderer->RenderQuad(gBgQuad, 0.0f, 0.0f);
	//mEngine->FillRect(15,15,SCREEN_WIDTH-30,SCREEN_HEIGHT-30,ARGB(150,0,0,0));

#ifdef _3DS
	if (DUAL_SCREEN()) {
		mRenderer->RenderQuad(gLogoQuad, (SCREEN_WIDTH_F - gLogoQuad->mWidth) * 0.5f, 14.0f);

		mRenderer->FillRect(24, 152, SCREEN_WIDTH - 48, 86, ARGB(175,0,0,0));
		mRenderer->DrawRect(24, 152, SCREEN_WIDTH - 48, 86, ARGB(180,255,255,255));

		gFont->SetBase(0);
		gFont->SetScale(0.75f);
		gFont->SetColor(ARGB(255,200,200,200));
		gFont->DrawShadowedString("SINGLEPLAYER  -  SELECTED MAP", SCREEN_WIDTH_2, 162, JGETEXT_CENTER);

		MapItem *item = (MapItem*)mMapsListBox->GetItem();
		gFont->SetScale(1.1f);
		if (item != NULL) {
			gFont->SetColor(ARGB(255,255,200,0));
			gFont->DrawShadowedString(item->name, SCREEN_WIDTH_2, 184, JGETEXT_CENTER);
		}
		else {
			gFont->SetColor(ARGB(255,180,180,180));
			gFont->DrawShadowedString("No maps found", SCREEN_WIDTH_2, 184, JGETEXT_CENTER);
		}

		char info[300];
		if (strlen(mSearchString) > 0) {
			snprintf(info, sizeof(info), "Search: %s%s", mSearchString, mMatch ? "" : " (no match)");
			gFont->SetColor(mMatch ? ARGB(255,100,200,255) : ARGB(255,255,90,90));
		}
		else {
			snprintf(info, sizeof(info), "%d maps available", (int)mMapsListBox->mItems.size());
			gFont->SetColor(ARGB(255,200,200,200));
		}
		gFont->SetScale(0.7f);
		gFont->DrawShadowedString(info, SCREEN_WIDTH_2, 214, JGETEXT_CENTER);

		gFont->SetColor(ARGB(255,255,255,255));
		gFont->SetScale(0.7f);
		gFont->DrawShadowedString("[DPAD/Touch] Select   [A] Play   [Y] Search   [B] Back", SCREEN_WIDTH_2, SCREEN_HEIGHT_F - 20, JGETEXT_CENTER);
		return;
	}
#endif

	mRenderer->FillRect(0,65,SCREEN_WIDTH,175,ARGB(100,0,0,0));
	mRenderer->FillRect(0,35,SCREEN_WIDTH,30,ARGB(175,0,0,0));
	mRenderer->DrawLine(90,35,90,65,ARGB(255,255,255,255));

	gFont->SetColor(ARGB(255,255,255,255));


	gFont->SetScale(1.0f);
	gFont->DrawShadowedString("Map Selection",20,10);
	gFont->DrawShadowedString("search:",20,40);
	if (mMatch) {
		gFont->SetColor(ARGB(255,0,128,255));
	}
	else {
		gFont->SetColor(ARGB(255,255,0,0));
	}
	gFont->DrawShadowedString(mSearchString,100,40);

	gFont->SetColor(ARGB(255,255,255,255));
	if (gDanzeff->mIsActive) {
		gFont->DrawShadowedString("|",100+gFont->GetStringWidth(mSearchString),40);
	}

	mMapsListBox->Render();

	gFont->SetColor(ARGB(255,255,255,255));
	gFont->SetScale(0.75f);
	if (gDanzeff->mIsActive) {
		gFont->DrawShadowedString("[START] Enter    [SELECT] Cancel",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20,JGETEXT_CENTER);
		gDanzeff->Render(SCREEN_WIDTH-175,SCREEN_HEIGHT-175);
	}
	else {
		gFont->DrawShadowedString("[X] Select     [[]] Search     [O] Return to Menu",SCREEN_WIDTH_2,SCREEN_HEIGHT_F-20,JGETEXT_CENTER);
	}
}

#ifdef _3DS
#define NG_HIT_SEARCH	-200
#define NG_HIT_CLEAR	-201
#define NG_HIT_PLAY		-202

#define NG_SEARCH_Y		(TOUCH_HEADER_H + 4.0f)
#define NG_SEARCH_H		24.0f
#define NG_CLEAR_W		54.0f

#define NG_LIST_X		4.0f
#define NG_LIST_Y		(NG_SEARCH_Y + NG_SEARCH_H + 4.0f)
#define NG_SCROLL_W		28.0f

#ifdef _WIIU
// Widescreen GamePad (427x240): 6-row map list + scrollbar on left,
// selected map preview + large PLAY button on right.
#define NG_RIGHT_W		145.0f
#define NG_RIGHT_X		(TOUCH_W - 4.0f - NG_RIGHT_W)
#define NG_SCROLL_X		(NG_RIGHT_X - 4.0f - NG_SCROLL_W)
#define NG_LIST_W		(NG_SCROLL_X - NG_LIST_X - 4.0f)
#define NG_ROW_H		29.0f
#define NG_LIST_H		(NG_ROW_H * NG_VISIBLE)
#define NG_PLAY_X		NG_RIGHT_X
#define NG_PLAY_Y		(NG_LIST_Y + NG_LIST_H - 58.0f)
#define NG_PLAY_W		NG_RIGHT_W
#define NG_PLAY_H		58.0f
#else
#define NG_LIST_W		(TOUCH_W - 12.0f - NG_SCROLL_W)
#define NG_SCROLL_X		(TOUCH_W - 4.0f - NG_SCROLL_W)
#define NG_ROW_H		27.0f
#define NG_LIST_H		(NG_ROW_H * NG_VISIBLE)
#define NG_PLAY_X		4.0f
#define NG_PLAY_Y		(NG_LIST_Y + NG_LIST_H + 5.0f)
#define NG_PLAY_W		(TOUCH_W - 8.0f)
#define NG_PLAY_H		(TOUCH_H - NG_PLAY_Y - 4.0f)
#endif

void GameStateNewGame::LaunchSelectedMap()
{
	MapItem *item = (MapItem*)mMapsListBox->GetItem();
	if (item != NULL) {
		gMapName = item->name;
		mParent->SetNextState(GAME_STATE_PLAY);
	}
}

void GameStateNewGame::ClearSearch()
{
	strcpy(mSearchString, "");
	mMatch = true;
	mMatchIndex = -1;
	for (int i = 0; i < (int)mMapsListBox->mItems.size(); i++) {
		((MapItem*)mMapsListBox->mItems[i])->match = false;
	}
}

int GameStateNewGame::HitTest(int px, int py)
{
	int hdr = TouchHeaderHitTestEx(px, py, true, false);
	if (hdr != TOUCH_HIT_NONE) return hdr;

	bool hasSearch = strlen(mSearchString) > 0;
	float searchW = hasSearch ? (TOUCH_W - 12.0f - NG_CLEAR_W) : (TOUCH_W - 8.0f);
	if (TouchInRect(px, py, 4.0f, NG_SEARCH_Y, searchW, NG_SEARCH_H)) return NG_HIT_SEARCH;
	if (hasSearch && TouchInRect(px, py, TOUCH_W - 4.0f - NG_CLEAR_W, NG_SEARCH_Y, NG_CLEAR_W, NG_SEARCH_H)) return NG_HIT_CLEAR;

	int sb = TouchScrollbarHitTest(px, py, NG_SCROLL_X, NG_LIST_Y, NG_SCROLL_W, NG_LIST_H);
	if (sb != TOUCH_HIT_NONE) return sb;

	if (TouchInRect(px, py, NG_PLAY_X, NG_PLAY_Y, NG_PLAY_W, NG_PLAY_H)) return NG_HIT_PLAY;

	if (TouchInRect(px, py, NG_LIST_X, NG_LIST_Y, NG_LIST_W, NG_LIST_H)) {
		int row = (int)((py - NG_LIST_Y) / NG_ROW_H);
		if (row >= 0 && row < NG_VISIBLE) {
			int idx = mMapsListBox->mScrollIndex + row;
			if (idx >= 0 && idx < (int)mMapsListBox->mItems.size()) return idx;
		}
	}
	return TOUCH_HIT_NONE;
}

void GameStateNewGame::UpdateTouch()
{
	int x, y;
	int n = (int)mMapsListBox->mItems.size();
	int maxScroll = n - NG_VISIBLE;
	if (maxScroll < 0) maxScroll = 0;
	if (mMapsListBox->mScrollIndex > maxScroll) mMapsListBox->mScrollIndex = maxScroll;
	if (mMapsListBox->mScrollIndex < 0) mMapsListBox->mScrollIndex = 0;

	if (JGEGetTouchDown(&x, &y)) {
		mTouchHit = HitTest(x, y);
		mTouchDownY = y;
		mTouchDragStartScroll = mMapsListBox->mScrollIndex;
		mTouchDragging = false;
		mTouchWasSelected = false;
		if (mTouchHit >= 0) {
			mTouchWasSelected = (mTouchHit == mMapsListBox->mItemIndex);
		}
	}
	else if (JGEGetTouch(&x, &y)) {
		if (mTouchHit >= 0 && n > NG_VISIBLE) {
			int dy = y - mTouchDownY;
			if (abs(dy) >= 10) {
				mTouchDragging = true;
			}
			if (mTouchDragging) {
				int deltaRows = (int)(-(float)dy / NG_ROW_H);
				int newScroll = mTouchDragStartScroll + deltaRows;
				if (newScroll < 0) newScroll = 0;
				if (newScroll > maxScroll) newScroll = maxScroll;
				mMapsListBox->mScrollIndex = newScroll;
			}
		}
	}
	else if (JGEGetTouchUp(&x, &y)) {
		int pressed = mTouchHit;
		bool wasDrag = mTouchDragging;
		mTouchHit = TOUCH_HIT_NONE;
		mTouchDragging = false;
		if (wasDrag) return;

		int hit = HitTest(x, y);
		if (hit != pressed || hit == TOUCH_HIT_NONE) return;

		if (hit == TOUCH_HIT_BACK) {
			mParent->SetNextState(GAME_STATE_MENU);
		}
		else if (hit == NG_HIT_SEARCH) {
			gDanzeff->Enable();
			gDanzeff->mString = mSearchString;
			gDanzeff->mHint = "Search maps";
		}
		else if (hit == NG_HIT_CLEAR) {
			ClearSearch();
		}
		else if (hit == TOUCH_HIT_SCROLL_UP) {
			mMapsListBox->mScrollIndex -= NG_VISIBLE;
			if (mMapsListBox->mScrollIndex < 0) mMapsListBox->mScrollIndex = 0;
		}
		else if (hit == TOUCH_HIT_SCROLL_DN) {
			mMapsListBox->mScrollIndex += NG_VISIBLE;
			if (mMapsListBox->mScrollIndex > maxScroll) mMapsListBox->mScrollIndex = maxScroll;
		}
		else if (hit == NG_HIT_PLAY) {
			LaunchSelectedMap();
		}
		else if (hit >= 0 && hit < n) {
			if (mTouchWasSelected && hit == mMapsListBox->mItemIndex) {
				LaunchSelectedMap();
			}
			else {
				mMapsListBox->mItemIndex = hit;
			}
		}
	}
}
#endif

void GameStateNewGame::RenderBottom()
{
#ifdef _3DS
	if (DUAL_SCREEN()) {
		int tx, ty;
		bool touching = JGEGetTouch(&tx, &ty);
		int hover = (touching && !mTouchDragging && mTouchHit != TOUCH_HIT_NONE && HitTest(tx, ty) == mTouchHit) ? mTouchHit : TOUCH_HIT_NONE;

		int n = (int)mMapsListBox->mItems.size();
		int maxScroll = n - NG_VISIBLE;
		if (maxScroll < 0) maxScroll = 0;
		if (mMapsListBox->mScrollIndex > maxScroll) mMapsListBox->mScrollIndex = maxScroll;
		if (mMapsListBox->mScrollIndex < 0) mMapsListBox->mScrollIndex = 0;

		char countBuf[24];
		sprintf(countBuf, "%d maps", n);
		DrawTouchHeaderEx("Map Selection", true, false, hover, countBuf, ARGB(255,200,200,200));

		// Search bar
		bool hasSearch = strlen(mSearchString) > 0;
		float searchW = hasSearch ? (TOUCH_W - 12.0f - NG_CLEAR_W) : (TOUCH_W - 8.0f);
		DrawTouchButton(4.0f, NG_SEARCH_Y, searchW, NG_SEARCH_H, hasSearch, hover == NG_HIT_SEARCH);
		gFont->SetBase(0);
		gFont->SetScale(0.75f);
		if (hasSearch) {
			char sbuf[300];
			snprintf(sbuf, sizeof(sbuf), "Search: %s", mSearchString);
			gFont->SetColor(mMatch ? ARGB(255,255,255,255) : ARGB(255,255,100,100));
			gFont->DrawShadowedString(sbuf, 10.0f, NG_SEARCH_Y + 5.0f);
			DrawTouchButtonText(TOUCH_W - 4.0f - NG_CLEAR_W, NG_SEARCH_Y, NG_CLEAR_W, NG_SEARCH_H, "Clear", 0.7f, false, hover == NG_HIT_CLEAR);
		}
		else {
			gFont->SetColor(ARGB(255,190,190,190));
			gFont->DrawShadowedString("Tap to search maps...", 10.0f, NG_SEARCH_Y + 5.0f);
		}

		// Map list
		DrawTouchPanel(NG_LIST_X, NG_LIST_Y, NG_LIST_W, NG_LIST_H);
		if (n == 0) {
			gFont->SetColor(ARGB(255,180,180,180));
			gFont->SetScale(0.8f);
			gFont->DrawShadowedString("No maps found", NG_LIST_X + NG_LIST_W * 0.5f, NG_LIST_Y + NG_LIST_H * 0.5f - 6.0f, JGETEXT_CENTER);
		}
		else {
			for (int i = 0; i < NG_VISIBLE; i++) {
				int idx = mMapsListBox->mScrollIndex + i;
				if (idx >= n) break;
				MapItem *item = (MapItem*)mMapsListBox->mItems[idx];
				float ry = NG_LIST_Y + i * NG_ROW_H;
				bool sel = (idx == mMapsListBox->mItemIndex);
				bool prs = (hover == idx);
				DrawTouchButton(NG_LIST_X + 2.0f, ry + 1.0f, NG_LIST_W - 4.0f, NG_ROW_H - 2.0f, sel, prs);
				gFont->SetBase(0);
				gFont->SetScale(0.8f);
				PIXEL_TYPE col = ARGB(255,255,255,255);
				if (item->match && !sel) col = ARGB(255,100,200,255);
				gFont->SetColor(col);
				char label[128];
				FormatText(label, item->name, NG_LIST_W - 16.0f, 0.8f);
				gFont->DrawShadowedString(label, NG_LIST_X + 10.0f, ry + (NG_ROW_H - gFont->GetHeight()) * 0.5f);
			}
		}

		// Scrollbar
		DrawTouchScrollbar(NG_SCROLL_X, NG_LIST_Y, NG_SCROLL_W, NG_LIST_H, mMapsListBox->mScrollIndex, NG_VISIBLE, n, hover);

		// Play button (+ selected map details panel on Wii U GamePad)
		MapItem *selItem = (MapItem*)mMapsListBox->GetItem();
#ifdef _WIIU
		float infoH = NG_PLAY_Y - NG_LIST_Y - 6.0f;
		DrawTouchPanel(NG_RIGHT_X, NG_LIST_Y, NG_RIGHT_W, infoH);
		gFont->SetBase(0);
		gFont->SetScale(0.68f);
		gFont->SetColor(ARGB(255,190,195,195));
		gFont->DrawShadowedString("SELECTED MAP", NG_RIGHT_X + NG_RIGHT_W * 0.5f, NG_LIST_Y + 10.0f, JGETEXT_CENTER);
		mRenderer->DrawLine(NG_RIGHT_X + 8.0f, NG_LIST_Y + 26.0f, NG_RIGHT_X + NG_RIGHT_W - 8.0f, NG_LIST_Y + 26.0f, ARGB(255,100,110,110));

		if (selItem != NULL) {
			gFont->SetScale(0.85f);
			float sw = gFont->GetStringWidth(selItem->name);
			if (sw > NG_RIGHT_W - 12.0f && sw > 0.0f) {
				gFont->SetScale(0.85f * (NG_RIGHT_W - 12.0f) / sw);
			}
			gFont->SetColor(ARGB(255,255,200,80));
			gFont->DrawShadowedString(selItem->name, NG_RIGHT_X + NG_RIGHT_W * 0.5f, NG_LIST_Y + 46.0f, JGETEXT_CENTER);
		}
		else {
			gFont->SetScale(0.75f);
			gFont->SetColor(ARGB(255,180,180,180));
			gFont->DrawShadowedString("None", NG_RIGHT_X + NG_RIGHT_W * 0.5f, NG_LIST_Y + 46.0f, JGETEXT_CENTER);
		}

		gFont->SetScale(0.62f);
		gFont->SetColor(ARGB(255,200,200,200));
		gFont->DrawShadowedString("Double-tap or press", NG_RIGHT_X + NG_RIGHT_W * 0.5f, NG_LIST_Y + infoH - 26.0f, JGETEXT_CENTER);
		gFont->DrawShadowedString("PLAY to start match", NG_RIGHT_X + NG_RIGHT_W * 0.5f, NG_LIST_Y + infoH - 14.0f, JGETEXT_CENTER);

		DrawTouchButtonText(NG_PLAY_X, NG_PLAY_Y, NG_PLAY_W, NG_PLAY_H, "PLAY", 1.1f, selItem != NULL, hover == NG_HIT_PLAY);
#else
		char playLabel[300];
		if (selItem != NULL) {
			snprintf(playLabel, sizeof(playLabel), "PLAY  -  %s", selItem->name);
		}
		else {
			strcpy(playLabel, "PLAY");
		}
		DrawTouchButtonText(NG_PLAY_X, NG_PLAY_Y, NG_PLAY_W, NG_PLAY_H, playLabel, 0.9f, selItem != NULL, hover == NG_HIT_PLAY);
#endif
		return;
	}
#endif
	mRenderer->ClearScreen(ARGB(255,255,255,255));
	RenderBackgroundCover();
}

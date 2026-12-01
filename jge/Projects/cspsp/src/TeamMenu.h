#ifndef _TEAMMENU_H_
#define _TEAMMENU_H_

#include "JGE.h"
#include "JRenderer.h"
#include "JGui.h"
#include "MenuItem.h"
#include "Person.h"
#include "Menu.h"

#define MAIN1 2

#define NONE -1
#define T 0
#define CT 1
#define CANCEL 2


//------------------------------------------------------------------------------------------------
class TeamMenu
{
private:
	static JGE* mEngine;
	static JRenderer* mRenderer;
	
	Category mCategories[3];	
	int mCategoryIndex;
	int mSelectedIndex;

	int mTeam;
	int mType;

	float angle;

	Person* mCT;
	Person* mT;

	std::vector<char*> mTeamLines;
	std::vector<char*> mCTFLines;
	std::vector<char*> mFFALines;

#ifdef _3DS
	// Bottom-screen touch menu.
	//   MAIN1: [T] [CT] side by side, [spectator] below, mode description.
	//   T/CT:  2x2 grid of player models.
	std::vector<char*> mTeamLinesWide;
	std::vector<char*> mCTFLinesWide;
	std::vector<char*> mFFALinesWide;
	int mTouchHit;            // element under the finger at touch-down
	int HitTest(int x, int y);
	void GetItemRect(int index, float &x, float &y, float &w, float &h);
	void ActivateItem(int index);
	void UpdateTouch();
	bool UpdateDpadGrid();
	void RenderPreview(int team, int type, float x, float y, float scale);
#endif

protected:

public:
	
	bool mIsActive;
	bool mIsSelected;
	bool* cross;
	bool mIsOldStyle;
	int* mGameType;

	TeamMenu();
	~TeamMenu();

	void Update(float dt);
	void Render();
	void Enable();
	void Disable();
	int GetTeam();
	int GetType();
#ifdef _3DS
	void RenderBottom();
#endif
};

#endif

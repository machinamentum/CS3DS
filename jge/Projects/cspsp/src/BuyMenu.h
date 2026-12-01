#ifndef _BUYMENU_H_
#define _BUYMENU_H_

#include "JGE.h"
#include "JRenderer.h"
#include "JGui.h"
#include "MenuItem.h"
#include "Person.h"
#include "GunObject.h"
#include "SfxManager.h"
#include "Menu.h"

#define MAIN 0
#define PISTOLS 1
#define SHOTGUNS 2
#define SMG 3
#define RIFLES 4
#define MACHINEGUNS 5
#define EQUIPMENT 6
#define PRIMARYAMMO 7
#define SECONDARYAMMO 8


//------------------------------------------------------------------------------------------------
class BuyMenu
{
private:
	static JGE* mEngine;
	static JRenderer* mRenderer;

	Category mCategories[2][EQUIPMENT+1];	
	int mCategoryIndex;
	int mSelectedIndex;

	Person* mPlayer;
	int mChoice;
	Gun mGuns[28];

	float angle;

	void Choose(int choice);
	void RenderStats(int id, float x, float y, float barOffset, float barWidth);

#ifdef _3DS
	// Touch handling for the bottom-screen menu.
	int mTouchHit;            // element under the finger at touch-down
	bool mTouchWasSelected;   // that item was already selected by touch at touch-down
	int mTouchSelected;       // index last selected by touch (-2 = none)
	int HitTest(int x, int y);
	int SlotCount();
	int SlotToIndex(int slot);
	int IndexToSlot(int index);
	void GetSlotRect(int slot, float &x, float &y, float &w, float &h);
	void ActivateHit(int hit);
	void UpdateTouch();
#endif

protected:

public:
	bool mIsActive;
	bool mIsSelected;
	bool* cross;
	JSample* mPickUpSound;
	bool mIsOldStyle;

	BuyMenu(Person* player, Gun guns[]);
	~BuyMenu();

	void Update(float dt);
	void Render();
	void Enable();
	void Disable();
	int GetChoice();
#ifdef _3DS
	// Full-screen touch menu drawn on the bottom screen (400x240 canvas).
	void RenderBottom();
	// "BUY" button shown on the bottom HUD while in a buy zone.
	static void RenderOpenButton();
	static bool IsOpenButtonTapped();
#endif
	//virtual void ButtonPressed(int controllerId, int controlId);
};

#endif

#ifndef _GLOBALS_H_
#define _GLOBALS_H_

#include "JGE.h"
#include "JLBFont.h"
#include <time.h>
#include <vector>
#include "Person.h"
#include "AI.h"
#include "TileMap.h"
#include "ParticleEngine.h"
#include "SfxManager.h"
#include "Bullet.h"
#include "GunObject.h"
#include "BuyMenu.h"
#include "Camera.h"
#include "Hud.h"
#include "Danzeff.h"
#include "hge/hgeparticle.h"
#include "Wlan.h"
#include "HttpManager.h"

enum {
	PARTICLE_EXPLOSION = 0,
	PARTICLE_FLASH,
	PARTICLE_SMOKE
};

extern char* gServerName;
extern char* gServerIP;
extern int gServerPort;
extern char* gMapName;
extern int gTeam;
extern bool gReconnect;
extern bool gLogout;
extern char gName[32];
extern char gDisplayName[32];
extern char gEncodedName[100];
extern char gEncodedDisplayName[100];
extern char gKey[64];
extern char gSessionKey[32];
extern int gKills;
extern int gDeaths;
extern int gKills2;
extern int gDeaths2;
extern unsigned char gIcon[300];

extern JLBFont* gFont;
extern JLBFont* gFontBackdrop;
extern JLBFont* gHudFont;

extern JQuad* gBgQuad;
extern JQuad* gLogoQuad;

extern Gun gGuns[28];
extern JQuad** gGunHandQuads;
extern JQuad** gGunGroundQuads;
extern JQuad* gPlayersQuads[2][4][NUM_QUADS];
extern JQuad* gPlayersDeadQuads[2][4];
extern JQuad* gRadarQuad;
extern JQuad* gBuyZoneQuad;
extern JQuad* gDecalQuads[5];
extern JQuad* gMuzzleFlashQuads[3];
extern JQuad* gHealthBorderQuad;
extern JQuad* gHealthFillQuad;
extern JQuad* gAmmoBarQuad;
extern JQuad* gIconQuad;
extern JTexture* gIconTexture;
extern JQuad* gDamageIndicator;
extern JQuad* gScoreIconQuads[4];
extern JQuad* gFlagQuad;
extern JQuad* gFlagHomeQuad;
extern JQuad* gFlagArrowQuad;
extern JQuad* gFlagRadarQuad;
extern JQuad* gHomeRadarQuad;

extern JSample* gDryFireRifleSound;
extern JSample* gDryFirePistolSound;
extern JSample* gDeploySound;
extern JSample* gPickUpSound;
extern JSample* gAmmoSound;
extern JSample* gPinPullSound;
extern JSample* gFireInTheHoleSound;
extern JSample* gWalkSounds[2];
extern JSample* gRicochetSounds[4];
extern JSample* gHitSounds[3];
extern JSample* gKnifeHitSound;
extern JSample* gDieSounds[3];
extern JSample* gRoundEndSounds[3];
extern JSample* gHEGrenadeSounds[3];
extern JSample* gFlashbangSound;
extern JSample* gSmokeGrenadeSound;
extern JSample* gGrenadeBounceSound;
extern JSample* gHitIndicatorSound;

extern KeyFrameAnim* gKeyFrameAnims[11];

extern ParticleEngine* gParticleEngine;
extern hgeParticleSystem* gParticleSystems[3];
extern SfxManager* gSfxManager;
extern Danzeff* gDanzeff;
extern Socket* gSocket;
extern HttpManager* gHttpManager;

extern char* GetConfig(const char *location, char searchstr[]);

extern u32 gLastKey;
extern float gKeyRepeatDelay;
extern bool KeyRepeated(u32 key, float dt);

extern char gBuffer[8192];
bool ReadHTTP(char* string);

void FormatText(std::vector<char*> &lines, char text[], float width, float scale);

void FormatText(char* buffer, char text[], float width, float scale);

char* DecodeText(char* buffer, char* text);
void EncodeText(char* dest, char* text);

void DrawShadowedString(const char *string, float x, float y, int align = JGETEXT_LEFT);

void UpdateIcon(JTexture* texture, unsigned char* data);
// Stereoscopic 3D depth of each layer of the game view (3DS top screen).
// Units: panel pixels of shift per eye with the 3D slider at maximum (the
// disparity between both eyes is twice that). 0 = screen plane, > 0 pops out
// of the screen, < 0 sinks into it. The HUD stays on the screen plane.
#define DEPTH_HUD			 0.0f
#define DEPTH_FLOOR			-3.0f	// map tiles, decals, field of view shade
#define DEPTH_FLOOR_OBJECT	-2.5f	// bodies, guns and flags lying on the floor
#define DEPTH_PERSON		 0.5f	// feet; body, arms and head go higher (Person::Render)
#define DEPTH_BULLET		 2.0f	// bullets and grenades, at chest height
#define DEPTH_AIM			 2.0f	// crosshair and grenade throw indicator
#define DEPTH_PARTICLES		 2.0f	// blood, sparks, shells
#define DEPTH_EFFECTS		 3.5f	// explosions, flashes, smoke
#define DEPTH_NAME			 4.0f	// name tags above players

// Screen layout. true: two screens like the 3DS (HUD, buy and team menus on
// the touch screen). false: single screen like the PSP (everything drawn on
// the main screen). Fixed on 3DS/PSP, chosen at runtime on Wii U by the
// GamePad "screen mode" button.
#ifdef _WIIU
#define DUAL_SCREEN()		(JGEGetScreenMode() == 1 && JGEGetLocalPlayers() < 2)
#elif defined(_3DS)
#define DUAL_SCREEN()		true
#else
#define DUAL_SCREEN()		false
#endif

#ifdef _3DS
#define SET_DEPTH(d)		JRenderer::SetDepth(d)
#define GET_DEPTH()			JRenderer::GetDepth()
#else
#define SET_DEPTH(d)
#define GET_DEPTH()			0.0f
#endif

// Draws gBgQuad (480x272) scaled to cover the current screen, keeping its
// aspect ratio and centred (used for the 3DS bottom screen).
void RenderBackgroundCover();
#endif

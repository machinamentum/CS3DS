//-------------------------------------------------------------------------------------
//
// JGE++ 3DS entry point.
//
//-------------------------------------------------------------------------------------
#include <3ds.h>
#include <citro3d.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <malloc.h>

#include "../../include/JGE.h"
#include "../../include/JTypes.h"
#include "../../include/JApp.h"
#include "../../include/JFileSystem.h"
#include "../../include/JRenderer.h"
#include "../../include/JSoundSystem.h"
#include "../../include/JGameLauncher.h"

// Milliseconds since boot (used by JGE::GetTime and the game's timers).
int GetTickCount()
{
    return (int)osGetTime();
}

//------------------------------------------------------------------------

static JGE* g_engine = NULL;
static JApp* g_app = NULL;
static JGameLauncher* g_launcher = NULL;

extern bool g3DSAudioAvailable;

static u32 gButtons = 0;
static u32 gOldButtons = 0;

static circlePosition mCirclePos;
static circlePosition mCStickPos;     // C-stick (New 3DS) / Circle Pad Pro (Old 3DS)

// Touch screen state, in bottom-canvas coordinates (SCREEN_BOTTOM_WIDTH x
// SCREEN_BOTTOM_HEIGHT, currently 1:1 with the 320x240 panel).
static bool gTouchHeld = false;
static bool gTouchDown = false;
static bool gTouchUp = false;
static int gTouchX = 0;
static int gTouchY = 0;

static void ReadTouch()
{
    u32 down = hidKeysDown();
    u32 held = hidKeysHeld();
    u32 up = hidKeysUp();
    if (held & KEY_TOUCH)
    {
        touchPosition tp;
        hidTouchRead(&tp);
        gTouchX = (int)tp.px * SCREEN_BOTTOM_WIDTH / 320;
        gTouchY = (int)tp.py * SCREEN_BOTTOM_HEIGHT / 240;
    }
    // On release the last held position is kept (hidTouchRead reports 0,0).
    gTouchHeld = (held & KEY_TOUCH) != 0;
    gTouchDown = (down & KEY_TOUCH) != 0;
    gTouchUp = (up & KEY_TOUCH) != 0;
}

bool JGEGetTouch(int* x, int* y)
{
    if (x) *x = gTouchX;
    if (y) *y = gTouchY;
    return gTouchHeld;
}

bool JGEGetTouchDown(int* x, int* y)
{
    if (x) *x = gTouchX;
    if (y) *y = gTouchY;
    return gTouchDown;
}

bool JGEGetTouchUp(int* x, int* y)
{
    if (x) *x = gTouchX;
    if (y) *y = gTouchY;
    return gTouchUp;
}

u8 JGEGetAnalogX() {
    int dx = mCirclePos.dx;
    if (dx < -127) dx = -127;
    if (dx > 127) dx = 127;
    return (u8)(dx + 128);
}

u8 JGEGetAnalogY() {
    int dy = mCirclePos.dy;
    if (dy < -127) dy = -127;
    if (dy > 127) dy = 127;
    return (u8)(128 - dy);
}

// C-stick / Circle Pad Pro through ir:rst (about +-150 at full tilt). The
// 3DS reports +y up; JGE uses +y down like the PS Vita port.
static inline s8 ClampStick(int v)
{
    if (v < -127) v = -127;
    if (v > 127) v = 127;
    return (s8)v;
}

s8 JGEGetAnalogRX() {
    return ClampStick(mCStickPos.dx);
}

s8 JGEGetAnalogRY() {
    return ClampStick(-mCStickPos.dy);
}

static inline u32 TransformButtons(u32 buttons) {
    u32 out = 0;
    out |= (buttons & KEY_START) ? PSP_CTRL_START : 0;
    out |= (buttons & KEY_SELECT) ? PSP_CTRL_SELECT : 0;
    out |= (buttons & KEY_DUP) ? PSP_CTRL_UP : 0;
    out |= (buttons & KEY_DRIGHT) ? PSP_CTRL_RIGHT : 0;
    out |= (buttons & KEY_DDOWN) ? PSP_CTRL_DOWN : 0;
    out |= (buttons & KEY_DLEFT) ? PSP_CTRL_LEFT : 0;
    out |= (buttons & KEY_L) ? PSP_CTRL_LTRIGGER : 0;
    out |= (buttons & KEY_R) ? PSP_CTRL_RTRIGGER : 0;
    out |= (buttons & KEY_X) ? PSP_CTRL_TRIANGLE : 0;
    out |= (buttons & KEY_Y) ? PSP_CTRL_SQUARE : 0;
    out |= (buttons & KEY_A) ? PSP_CTRL_CROSS : 0;
    out |= (buttons & KEY_B) ? PSP_CTRL_CIRCLE : 0;
    out |= (buttons & KEY_ZL) ? PSP_CTRL_ZL : 0;
    out |= (buttons & KEY_ZR) ? PSP_CTRL_ZR : 0;
    return out;
}

void JGEControl()
{
    gOldButtons = gButtons;
    gButtons = TransformButtons(hidKeysHeld());
}

BOOL JGEGetKeyState(int key)
{
    return 0;
}

bool JGEGetButtonState(u32 button)
{
    return (gButtons&button)==button;
}

bool JGEGetButtonClick(u32 button)
{
    return (gButtons&button)==button && (gOldButtons&button)!=button;
}

// Make whatever is currently held count as "already pressed", so a button
// still down after a blocking applet (software keyboard) does not register as
// a new click in the game.
void JGEResyncInput()
{
    hidScanInput();
    gButtons = TransformButtons(hidKeysHeld());
    gOldButtons = gButtons;
    gTouchHeld = gTouchDown = gTouchUp = false;
}

// Native software keyboard. Blocks until the user closes it. Only printable
// ASCII is kept, since that is all the game font can draw.
// Returns true when the user confirmed, false when cancelled.
bool JGEShowKeyboard(const char* hint, const char* initial, char* out, int maxLen, bool password)
{
    if (maxLen < 1) maxLen = 1;
    char buf[256];
    if (maxLen > (int)sizeof(buf) - 1) maxLen = sizeof(buf) - 1;

    SwkbdState swkbd;
    swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, maxLen);
    swkbdSetValidation(&swkbd, SWKBD_ANYTHING, 0, 0);
    if (hint && hint[0]) swkbdSetHintText(&swkbd, hint);
    if (initial && initial[0]) swkbdSetInitialText(&swkbd, initial);
    if (password) swkbdSetPasswordMode(&swkbd, SWKBD_PASSWORD_HIDE_DELAY);

    buf[0] = 0;
    SwkbdButton button = swkbdInputText(&swkbd, buf, sizeof(buf));
    JGEResyncInput();

    if (button != SWKBD_BUTTON_CONFIRM)
        return false;

    int n = 0;
    for (const unsigned char* p = (const unsigned char*)buf; *p && n < maxLen; ++p)
        if (*p >= 32 && *p < 127)
            out[n++] = (char)*p;
    out[n] = 0;
    return true;
}

//------------------------------------------------------------------------

static bool InitGame()
{
    g_engine = JGE::GetInstance();

    g_app = g_launcher->GetGameApp();
    g_app->Create();
    g_engine->SetApp(g_app);

    JRenderer::GetInstance()->Enable2D();
    return true;
}

static void DestroyGame()
{
    g_engine->SetApp(NULL);
    if (g_app)
    {
        g_app->Destroy();
        delete g_app;
        g_app = NULL;
    }

    JGE::Destroy();
    g_engine = NULL;
}

static void DrawScene()
{
    JRenderer* renderer = JRenderer::GetInstance();

    renderer->BeginFrame();

    renderer->SelectScreen(0);
    g_engine->Render();

    renderer->SelectScreen(1);
    g_engine->RenderBottom();

    renderer->EndFrame();
}

// Longest simulation step handed to the game. A hitch (map load, SD access,
// home menu) must not teleport players or make bullets skip collisions.
#define MAX_DELTA_MS 50

#define SOC_ALIGN       0x1000
#define SOC_BUFFERSIZE  0x100000

static u32 *SOC_buffer = NULL;

int main(int argc, char **argv)
{
    gfxInitDefault();
    // Stereoscopic top screen. The right eye is only drawn while the 3D
    // slider is up (see JRenderer_3DS.cpp); otherwise the left image is shown.
    gfxSet3D(true);
    osSetSpeedupEnable(true);   // New 3DS: 804 MHz + L2 cache. No-op on Old 3DS.
    cfguInit();
    // ir:rst provides ZL/ZR (and the C-stick) on New 3DS and through the
    // Circle Pad Pro on Old 3DS; hidScanInput merges them into hidKeysHeld().
    bool irrstOk = R_SUCCEEDED(irrstInit());

    SOC_buffer = (u32*)memalign(SOC_ALIGN, SOC_BUFFERSIZE);
    if (SOC_buffer && socInit(SOC_buffer, SOC_BUFFERSIZE) != 0)
    {
        free(SOC_buffer);
        SOC_buffer = NULL;
    }

    // Sound: requires sdmc:/3ds/dspfirm.cdc. If missing, the game runs silent.
    bool ndspOk = R_SUCCEEDED(ndspInit());
    g3DSAudioAvailable = ndspOk;
    if (ndspOk)
    {
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        ndspSetOutputCount(1);
        ndspSetMasterVol(1.0f);
    }

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);

    chdir("sdmc:/3ds/cspsp/");

    g_launcher = new JGameLauncher();

    u32 flags = g_launcher->GetInitFlags();
    if ((flags&JINIT_FLAG_ENABLE3D)!=0)
        JRenderer::Set3DFlag(true);

    // Renderer must exist before the game creates textures.
    JRenderer::GetInstance();
    JSoundSystem::GetInstance();

    InitGame();

    u64 lastTick = svcGetSystemTick();

    while (aptMainLoop())
    {
        hidScanInput();
        hidCircleRead(&mCirclePos);
        // hidScanInput() already refreshed ir:rst. Without ir:rst (init
        // failed) there is no right stick.
        if (irrstOk)
            irrstCstickRead(&mCStickPos);
        else
            mCStickPos.dx = mCStickPos.dy = 0;
        ReadTouch();

        if (g_engine->IsDone())
            break;

        u64 now = svcGetSystemTick();
        int dt = (int)((now - lastTick) / CPU_TICKS_PER_MSEC);
        lastTick = now;
        if (dt > MAX_DELTA_MS) dt = MAX_DELTA_MS;
        if (dt < 1) dt = 1;

        JGEControl();
        g_engine->SetDelta(dt);
        g_engine->Update();
        g_engine->mClicked = false;

        DrawScene();
    }

    if (g_launcher)
        delete g_launcher;

    DestroyGame();
    JRenderer::Destroy();
    JSoundSystem::Destroy();

    C3D_Fini();
    if (ndspOk)
        ndspExit();
    if (SOC_buffer)
    {
        socExit();
        free(SOC_buffer);
    }
    if (irrstOk)
        irrstExit();
    cfguExit();
    gfxExit();
    return 0;
}

//-------------------------------------------------------------------------------------
//
// JGE++ Wii U entry point (wut).
//
// Layout mirrors the 3DS port: the game draws a "top" screen (TV, 480x272 PSP
// canvas) and a "bottom" screen (GamePad, 427x240 touch canvas).
//
// Video goes through SDL2 (GX2 renderer, see JRenderer_WiiU.cpp). SDL also
// owns ProcUI (HOME menu, foreground release, exit), so the loop runs on SDL
// events instead of WHBProc. Input is read straight from VPAD. Audio is still
// a NULL backend (JSoundSystem_WiiU.cpp).
//
//-------------------------------------------------------------------------------------
#include <coreinit/time.h>
#include <coreinit/mcp.h>
#include <coreinit/thread.h>
#include <vpad/input.h>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <sysapp/launch.h>
#include <whb/log.h>
#include <whb/log_cafe.h>
#include <whb/log_udp.h>

#include <SDL.h>
#include <SDL_syswm.h>

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <string>

#include "../../include/JGE.h"
#include "../../include/JTypes.h"
#include "../../include/JApp.h"
#include "../../include/JFileSystem.h"
#include "../../include/JRenderer.h"
#include "../../include/JSoundSystem.h"
#include "../../include/JGameLauncher.h"

// Game data folder on the SD card.
#define CSPSP_DATA_DIR  "fs:/vol/external01/wiiu/apps/cspsp/"

// Milliseconds since boot (used by JGE::GetTime and the game's timers).
int GetTickCount()
{
    return (int)OSTicksToMilliseconds(OSGetSystemTime());
}

//------------------------------------------------------------------------

static JGE* g_engine = NULL;
static JApp* g_app = NULL;
static JGameLauncher* g_launcher = NULL;

static VPADStatus gVpad;
static bool gVpadValid = false;

// GamePad panel. VPADGetTPCalibratedPoint() reports touches in a 1280x720
// space whatever the panel size, so they are scaled to panel pixels first.
#define DRC_WIDTH       854
#define DRC_HEIGHT      480
#define TP_SPACE_W      1280
#define TP_SPACE_H      720

// Screen mode (see JGEGetScreenMode in JGE.h).
static int gScreenMode = 1;
// Local players in the current game (JGESetLocalPlayers).
static int gLocalPlayers = 1;

// Screen mode button, panel pixels. Mode 1: top right corner of the touch
// canvas (427x240 shown x2), a corner the game's touch layouts keep free
// (WIIU_MODE_BUTTON_CANVAS_W/H, see TOUCH_RIGHT in TouchUI.h). Mode 2: small,
// top centre, where the PSP HUD has nothing (radar is top left, kill feed
// top right).
static void ScreenModeButtonRect(int mode, int* x, int* y, int* w, int* h)
{
    if (mode == 1)
    {
        const int scale = DRC_HEIGHT / SCREEN_BOTTOM_HEIGHT;
        *x = (SCREEN_BOTTOM_WIDTH - 4 - WIIU_MODE_BUTTON_CANVAS_W) * scale;
        *y = 2 * scale;
        *w = WIIU_MODE_BUTTON_CANVAS_W * scale;
        *h = WIIU_MODE_BUTTON_CANVAS_H * scale;
    }
    else
    {
        *x = 357; *y = 4; *w = 140; *h = 30;
    }
}

int JGEGetScreenMode()
{
    return gScreenMode;
}

void JGEGetScreenModeButton(int* x, int* y, int* w, int* h)
{
    ScreenModeButtonRect(gScreenMode, x, y, w, h);
}

// Bottom-canvas touch state handed to the game (mode 1 only), in
// SCREEN_BOTTOM_WIDTH x SCREEN_BOTTOM_HEIGHT coordinates. The 427x240 canvas
// is shown on the GamePad scaled x2 (full panel; the offset is 0).
#define CANVAS_SCALE    (DRC_HEIGHT / SCREEN_BOTTOM_HEIGHT)
#define CANVAS_OFFSET_X ((DRC_WIDTH - SCREEN_BOTTOM_WIDTH * CANVAS_SCALE) / 2)

static bool gTouchHeld = false;
static bool gTouchDown = false;
static bool gTouchUp = false;
static int gTouchX = 0;
static int gTouchY = 0;

static bool gRawTouchHeld = false;  // finger on the panel (any position)
static bool gButtonTouch = false;   // current touch started on the mode button

bool JGEIsScreenModeButtonPressed()
{
    return gButtonTouch && gRawTouchHeld;
}

static void ReadPad()
{
    VPADReadError err = VPAD_READ_SUCCESS;
    int n = VPADRead(VPAD_CHAN_0, &gVpad, 1, &err);
    // VPAD_READ_NO_SAMPLES just means no new data this frame: keep the last.
    if (n > 0 && err == VPAD_READ_SUCCESS)
        gVpadValid = true;
    else if (err == VPAD_READ_INVALID_CONTROLLER)
        gVpadValid = false;

    bool rawHeld = false;
    int px = 0, py = 0;
    if (gVpadValid && gVpad.tpNormal.touched && gVpad.tpNormal.validity == VPAD_VALID)
    {
        VPADTouchData cal;
        VPADGetTPCalibratedPoint(VPAD_CHAN_0, &cal, &gVpad.tpNormal);
        px = (int)cal.x * DRC_WIDTH / TP_SPACE_W;
        py = (int)cal.y * DRC_HEIGHT / TP_SPACE_H;
        rawHeld = true;
    }
    bool rawDown = rawHeld && !gRawTouchHeld;
    gRawTouchHeld = rawHeld;

    // The mode button swallows the whole touch that starts on it.
    if (rawDown && gLocalPlayers < 2)
    {
        int bx, by, bw, bh;
        ScreenModeButtonRect(gScreenMode, &bx, &by, &bw, &bh);
        gButtonTouch = (px >= bx && px < bx + bw && py >= by && py < by + bh);
        if (gButtonTouch)
        {
            gScreenMode = (gScreenMode == 1) ? 2 : 1;
            WHBLogPrintf("CSPSP Wii U: screen mode %d", gScreenMode);
        }
    }

    // Mode 2 is the PSP layout: the game gets no touch input.
    // Local multiplayer: the GamePad shows player 1's game, no touch screen.
    bool held = rawHeld && !gButtonTouch && gScreenMode == 1 && gLocalPlayers < 2;
    if (held)
    {
        int x = (px - CANVAS_OFFSET_X) / CANVAS_SCALE;
        int y = py / CANVAS_SCALE;
        if (x < 0) x = 0;
        if (x >= SCREEN_BOTTOM_WIDTH) x = SCREEN_BOTTOM_WIDTH - 1;
        if (y < 0) y = 0;
        if (y >= SCREEN_BOTTOM_HEIGHT) y = SCREEN_BOTTOM_HEIGHT - 1;
        gTouchX = x;
        gTouchY = y;
    }
    if (!rawHeld)
        gButtonTouch = false;

    // On release the last held position is kept.
    gTouchDown = held && !gTouchHeld;
    gTouchUp = !held && gTouchHeld;
    gTouchHeld = held;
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

//------------------------------------------------------------------------
// Input ports. 0 = GamePad (VPAD), 1..4 = KPAD channels 0..3 (Pro Controller,
// Classic Controller, Wii Remote + Nunchuk, Wii Remote alone). The JGE input
// functions read the port selected with JGESetInputPort (default 0), so the
// game can handle one local player at a time.
//------------------------------------------------------------------------

struct InputPort
{
    bool  connected;
    u32   buttons;          // PSP_CTRL_* this frame
    u32   oldButtons;       // PSP_CTRL_* last frame
    u32   raw;              // native buttons read this frame
    float lx, ly;           // left stick, -1..1, +y up
    float rx, ry;           // right stick, -1..1, +y up
};

static InputPort gPorts[JGE_MAX_INPUT_PORTS];
static int gCurrentPort = 0;

void JGESetInputPort(int port)
{
    if (port < 0 || port >= JGE_MAX_INPUT_PORTS) port = 0;
    gCurrentPort = port;
}

int JGEGetInputPort()
{
    return gCurrentPort;
}

bool JGEIsInputPortConnected(int port)
{
    if (port < 0 || port >= JGE_MAX_INPUT_PORTS) return false;
    return gPorts[port].connected;
}

void JGESetLocalPlayers(int n)
{
    if (n < 1) n = 1;
    if (n != gLocalPlayers)
        WHBLogPrintf("CSPSP Wii U: %d local player(s)", n);
    gLocalPlayers = n;
}

int JGEGetLocalPlayers()
{
    return gLocalPlayers;
}

static inline u32 MapVPAD(u32 b)
{
    u32 out = 0;
    out |= (b & VPAD_BUTTON_PLUS)  ? PSP_CTRL_START : 0;
    out |= (b & VPAD_BUTTON_MINUS) ? PSP_CTRL_SELECT : 0;
    out |= (b & VPAD_BUTTON_UP)    ? PSP_CTRL_UP : 0;
    out |= (b & VPAD_BUTTON_RIGHT) ? PSP_CTRL_RIGHT : 0;
    out |= (b & VPAD_BUTTON_DOWN)  ? PSP_CTRL_DOWN : 0;
    out |= (b & VPAD_BUTTON_LEFT)  ? PSP_CTRL_LEFT : 0;
    out |= (b & VPAD_BUTTON_L)     ? PSP_CTRL_LTRIGGER : 0;
    out |= (b & VPAD_BUTTON_R)     ? PSP_CTRL_RTRIGGER : 0;
    out |= (b & VPAD_BUTTON_X)     ? PSP_CTRL_TRIANGLE : 0;
    out |= (b & VPAD_BUTTON_Y)     ? PSP_CTRL_SQUARE : 0;
    out |= (b & VPAD_BUTTON_A)     ? PSP_CTRL_CROSS : 0;
    out |= (b & VPAD_BUTTON_B)     ? PSP_CTRL_CIRCLE : 0;
    out |= (b & VPAD_BUTTON_ZL)    ? PSP_CTRL_ZL : 0;
    out |= (b & VPAD_BUTTON_ZR)    ? PSP_CTRL_ZR : 0;
    return out;
}

// Pro Controller and Classic Controller share the bit layout.
static inline u32 MapPro(u32 b)
{
    u32 out = 0;
    out |= (b & WPAD_PRO_BUTTON_PLUS)  ? PSP_CTRL_START : 0;
    out |= (b & WPAD_PRO_BUTTON_MINUS) ? PSP_CTRL_SELECT : 0;
    out |= (b & WPAD_PRO_BUTTON_UP)    ? PSP_CTRL_UP : 0;
    out |= (b & WPAD_PRO_BUTTON_RIGHT) ? PSP_CTRL_RIGHT : 0;
    out |= (b & WPAD_PRO_BUTTON_DOWN)  ? PSP_CTRL_DOWN : 0;
    out |= (b & WPAD_PRO_BUTTON_LEFT)  ? PSP_CTRL_LEFT : 0;
    out |= (b & WPAD_PRO_TRIGGER_L)    ? PSP_CTRL_LTRIGGER : 0;
    out |= (b & WPAD_PRO_TRIGGER_R)    ? PSP_CTRL_RTRIGGER : 0;
    out |= (b & WPAD_PRO_BUTTON_X)     ? PSP_CTRL_TRIANGLE : 0;
    out |= (b & WPAD_PRO_BUTTON_Y)     ? PSP_CTRL_SQUARE : 0;
    out |= (b & WPAD_PRO_BUTTON_A)     ? PSP_CTRL_CROSS : 0;
    out |= (b & WPAD_PRO_BUTTON_B)     ? PSP_CTRL_CIRCLE : 0;
    out |= (b & WPAD_PRO_TRIGGER_ZL)   ? PSP_CTRL_ZL : 0;
    out |= (b & WPAD_PRO_TRIGGER_ZR)   ? PSP_CTRL_ZR : 0;
    return out;
}

// Wii Remote + Nunchuk: stick moves, A fire/confirm, B switch/back,
// C / Z rotate left / right, 1 reload, 2 drop, + start, - select.
static inline u32 MapNunchuk(u32 core, u32 ext)
{
    u32 out = 0;
    out |= (core & WPAD_BUTTON_PLUS)  ? PSP_CTRL_START : 0;
    out |= (core & WPAD_BUTTON_MINUS) ? PSP_CTRL_SELECT : 0;
    out |= (core & WPAD_BUTTON_UP)    ? PSP_CTRL_UP : 0;
    out |= (core & WPAD_BUTTON_RIGHT) ? PSP_CTRL_RIGHT : 0;
    out |= (core & WPAD_BUTTON_DOWN)  ? PSP_CTRL_DOWN : 0;
    out |= (core & WPAD_BUTTON_LEFT)  ? PSP_CTRL_LEFT : 0;
    out |= (core & WPAD_BUTTON_A)     ? PSP_CTRL_CROSS : 0;
    out |= (core & WPAD_BUTTON_B)     ? PSP_CTRL_CIRCLE : 0;
    out |= (core & WPAD_BUTTON_1)     ? PSP_CTRL_SQUARE : 0;
    out |= (core & WPAD_BUTTON_2)     ? PSP_CTRL_TRIANGLE : 0;
    out |= (ext & WPAD_NUNCHUK_BUTTON_C) ? PSP_CTRL_LTRIGGER : 0;
    out |= (ext & WPAD_NUNCHUK_BUTTON_Z) ? PSP_CTRL_RTRIGGER : 0;
    return out;
}

// Wii Remote alone, held sideways (D-pad on the left): the D-pad moves (and
// navigates menus), 2 fire/confirm, 1 switch/back, A reload, B rotate right,
// - rotate left, + start. There are not enough buttons for drop or chat.
static inline u32 MapSideways(u32 core, float* lx, float* ly)
{
    u32 out = 0;
    // Sideways: the remote's UP points left, RIGHT points up.
    bool up    = (core & WPAD_BUTTON_RIGHT) != 0;
    bool down  = (core & WPAD_BUTTON_LEFT) != 0;
    bool left  = (core & WPAD_BUTTON_UP) != 0;
    bool right = (core & WPAD_BUTTON_DOWN) != 0;
    out |= up    ? PSP_CTRL_UP : 0;
    out |= down  ? PSP_CTRL_DOWN : 0;
    out |= left  ? PSP_CTRL_LEFT : 0;
    out |= right ? PSP_CTRL_RIGHT : 0;
    *lx = (right ? 1.0f : 0.0f) - (left ? 1.0f : 0.0f);
    *ly = (up ? 1.0f : 0.0f) - (down ? 1.0f : 0.0f);
    out |= (core & WPAD_BUTTON_PLUS)  ? PSP_CTRL_START : 0;
    out |= (core & WPAD_BUTTON_2)     ? PSP_CTRL_CROSS : 0;
    out |= (core & WPAD_BUTTON_1)     ? PSP_CTRL_CIRCLE : 0;
    out |= (core & WPAD_BUTTON_A)     ? PSP_CTRL_SQUARE : 0;
    out |= (core & WPAD_BUTTON_B)     ? PSP_CTRL_RTRIGGER : 0;
    out |= (core & WPAD_BUTTON_MINUS) ? PSP_CTRL_LTRIGGER : 0;
    return out;
}

// GamePad -> port 0 (gVpad is read by ReadPad).
static void UpdateGamePadPort()
{
    InputPort& p = gPorts[0];
    p.connected = gVpadValid;
    if (!gVpadValid)
    {
        p.raw = 0;
        p.lx = p.ly = p.rx = p.ry = 0.0f;
        return;
    }
    p.raw = MapVPAD(gVpad.hold);
    p.lx = gVpad.leftStick.x;
    p.ly = gVpad.leftStick.y;
    p.rx = gVpad.rightStick.x;
    p.ry = gVpad.rightStick.y;
}

static bool gKpadReady = false;

static void ReadKPads()
{
    if (!gKpadReady) return;
    for (int chan = 0; chan < 4; ++chan)
    {
        InputPort& p = gPorts[chan + 1];
        KPADStatus st;
        KPADError err = KPAD_ERROR_OK;
        memset(&st, 0, sizeof(st));
        uint32_t n = KPADReadEx((KPADChan)chan, &st, 1, &err);
        if (err == KPAD_ERROR_NO_SAMPLES)
            continue;                       // keep the last state
        if (n == 0 || err != KPAD_ERROR_OK)
        {
            p.connected = false;
            p.raw = 0;
            p.lx = p.ly = p.rx = p.ry = 0.0f;
            continue;
        }
        p.connected = true;
        p.rx = p.ry = 0.0f;
        switch (st.extensionType)
        {
        case WPAD_EXT_PRO_CONTROLLER:
            p.raw = MapPro(st.pro.hold);
            p.lx = st.pro.leftStick.x;  p.ly = st.pro.leftStick.y;
            p.rx = st.pro.rightStick.x; p.ry = st.pro.rightStick.y;
            break;
        case WPAD_EXT_CLASSIC:
        case WPAD_EXT_MPLUS_CLASSIC:
            p.raw = MapPro(st.classic.hold);
            p.lx = st.classic.leftStick.x;  p.ly = st.classic.leftStick.y;
            p.rx = st.classic.rightStick.x; p.ry = st.classic.rightStick.y;
            break;
        case WPAD_EXT_NUNCHUK:
        case WPAD_EXT_MPLUS_NUNCHUK:
            p.raw = MapNunchuk(st.hold, st.nunchuk.hold);
            p.lx = st.nunchuk.stick.x; p.ly = st.nunchuk.stick.y;
            break;
        default:
            p.raw = MapSideways(st.hold, &p.lx, &p.ly);
            break;
        }
    }
}

static u8 StickToU8(float v)
{
    int i = (int)(v * 127.0f);
    if (i < -127) i = -127;
    if (i > 127) i = 127;
    return (u8)(i + 128);
}

static s8 StickToS8(float v)
{
    int i = (int)(v * 127.0f);
    if (i < -127) i = -127;
    if (i > 127) i = 127;
    return (s8)i;
}

u8 JGEGetAnalogX()
{
    const InputPort& p = gPorts[gCurrentPort];
    return p.connected ? StickToU8(p.lx) : 128;
}

u8 JGEGetAnalogY()
{
    // PSP convention: 0 = up, 255 = down. Pads: +1 = up.
    const InputPort& p = gPorts[gCurrentPort];
    return p.connected ? StickToU8(-p.ly) : 128;
}

s8 JGEGetAnalogRX()
{
    const InputPort& p = gPorts[gCurrentPort];
    return p.connected ? StickToS8(p.rx) : 0;
}

s8 JGEGetAnalogRY()
{
    // JGE right stick: +y down.
    const InputPort& p = gPorts[gCurrentPort];
    return p.connected ? StickToS8(-p.ry) : 0;
}

void JGEControl()
{
    for (int i = 0; i < JGE_MAX_INPUT_PORTS; ++i)
    {
        gPorts[i].oldButtons = gPorts[i].buttons;
        gPorts[i].buttons = gPorts[i].connected ? gPorts[i].raw : 0;
    }
}

BOOL JGEGetKeyState(int key)
{
    return 0;
}

bool JGEGetButtonState(u32 button)
{
    const InputPort& p = gPorts[gCurrentPort];
    return (p.buttons&button)==button;
}

bool JGEGetButtonClick(u32 button)
{
    const InputPort& p = gPorts[gCurrentPort];
    return (p.buttons&button)==button && (p.oldButtons&button)!=button;
}

void JGEResyncInput()
{
    ReadPad();
    UpdateGamePadPort();
    ReadKPads();
    for (int i = 0; i < JGE_MAX_INPUT_PORTS; ++i)
    {
        gPorts[i].buttons = gPorts[i].connected ? gPorts[i].raw : 0;
        gPorts[i].oldButtons = gPorts[i].buttons;
    }
    gTouchHeld = gTouchDown = gTouchUp = false;
}

static bool gQuit = false;

// Empty frame on both screens (used while a system overlay is shown; the game
// itself is mid-Update and must not be re-entered).
static void DrawBlankFrame()
{
    JRenderer* renderer = JRenderer::GetInstance();
    renderer->BeginFrame();
    renderer->SelectScreen(0);
    renderer->SelectScreen(1);
    renderer->EndFrame();
}

// Native software keyboard (nn::swkbd through SDL). Blocks until the user
// closes it; SDL draws the keyboard when presenting. Only printable ASCII is kept, since that is all the
// game font can draw. Returns true when the user confirmed.
bool JGEShowKeyboard(const char* hint, const char* initial, char* out, int maxLen, bool password)
{
    if (maxLen < 1) maxLen = 1;

    SDL_WiiUSetSWKBDHintText((hint && hint[0]) ? hint : NULL);
    SDL_WiiUSetSWKBDInitialText((initial && initial[0]) ? initial : NULL);
    SDL_WiiUSetSWKBDShowWordSuggestions(SDL_FALSE);
    if (password)
    {
        SDL_WiiUSetSWKBDKeyboardMode(SDL_WIIU_SWKBD_KEYBOARD_MODE_FULL);
        SDL_WiiUSetSWKBDPasswordMode(SDL_WIIU_SWKBD_PASSWORD_MODE_FADE);
    }
    SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);
    SDL_StartTextInput();

    std::string text;
    bool done = false, ok = false;
    while (!done && !gQuit)
    {
        ReadPad();
        if (gVpadValid)
        {
            // The swkbd wants the calibrated touch point in tpNormal.
            VPADStatus st = gVpad;
            VPADGetTPCalibratedPoint(VPAD_CHAN_0, &st.tpNormal, &gVpad.tpNormal);
            SDL_WiiUSetSWKBDVPAD(&st);
        }

        SDL_Event e;
        while (SDL_PollEvent(&e))
        {
            if (e.type == SDL_QUIT)
                gQuit = true;
            else if (e.type == SDL_TEXTINPUT)
                text += e.text.text;
            else if (e.type == SDL_SYSWMEVENT && e.syswm.msg)
            {
                unsigned ev = e.syswm.msg->msg.wiiu.event;
                if (ev == SDL_WIIU_SYSWM_SWKBD_OK_START_EVENT)
                    text.clear();
                else if (ev == SDL_WIIU_SYSWM_SWKBD_OK_FINISH_EVENT)
                    { ok = true; done = true; }
                else if (ev == SDL_WIIU_SYSWM_SWKBD_CANCEL_EVENT)
                    done = true;
            }
        }
        DrawBlankFrame();
    }

    SDL_StopTextInput();
    SDL_EventState(SDL_SYSWMEVENT, SDL_DISABLE);
    JGEResyncInput();

    if (!ok)
        return false;

    int n = 0;
    for (const unsigned char* p = (const unsigned char*)text.c_str(); *p && n < maxLen; ++p)
        if (*p >= 32 && *p < 127)
            out[n++] = (char)*p;
    out[n] = 0;
    return true;
}

// FNV-1a over the console serial + code id, seeded with the salt.
void JGEGetConsoleHash(u32 salt, u64* out)
{
    static bool sRead = false;
    static char sId[32];
    if (!sRead)
    {
        sRead = true;
        memset(sId, 0, sizeof(sId));
        alignas(0x40) static MCPSysProdSettings settings;
        int handle = MCP_Open();
        if (handle >= 0)
        {
            if (MCP_GetSysProdSettings(handle, &settings) == 0)
            {
                memcpy(sId, settings.code_id, sizeof(settings.code_id));
                memcpy(sId + 8, settings.serial_id, sizeof(settings.serial_id));
            }
            MCP_Close(handle);
        }
    }

    u64 h = 0xcbf29ce484222325ULL ^ salt;
    for (int i = 0; i < (int)sizeof(sId); i++)
    {
        h ^= (u8)sId[i];
        h *= 0x100000001b3ULL;
    }
    *out = h;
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

    // Local multiplayer (mode 3): TV and GamePad show different players,
    // both on the TV-sized canvas; the game picks the view in Render (TV)
    // and RenderBottom (GamePad).
    int mode = (gLocalPlayers >= 2) ? 3 : gScreenMode;
    renderer->SetScreenMode(mode);
    renderer->BeginFrame();

    renderer->SelectScreen(0);      // TV
    g_engine->Render();

    // Mode 1: GamePad = touch screen. Mode 2: selecting it replays the TV.
    renderer->SelectScreen(1);
    if (mode == 1 || mode == 3)
        g_engine->RenderBottom();

    if (mode != 3)
    {
        renderer->BeginOverlay();   // screen mode button
        g_engine->RenderOverlay();
    }

    renderer->EndFrame();
}

// Longest simulation step handed to the game (see 3DS main.cpp).
#define MAX_DELTA_MS 50
// Presenting waits for vsync; this only caps the loop if it ever does not
// (e.g. while the app is in the background).
#define FRAME_MS 16

static void PumpEvents()
{
    SDL_Event e;
    while (SDL_PollEvent(&e))
        if (e.type == SDL_QUIT)
            gQuit = true;
}

int main(int argc, char **argv)
{
    WHBLogCafeInit();
    WHBLogUdpInit();
    WHBLogPrint("CSPSP Wii U: starting (SDL2/GX2 video, null audio)");

    // SDL initialises GX2 and ProcUI.
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
        WHBLogPrintf("CSPSP Wii U: SDL_Init failed: %s", SDL_GetError());
    SDL_EventState(SDL_SYSWMEVENT, SDL_DISABLE);

    // Wii Remotes, Classic and Pro Controllers (local multiplayer).
    KPADInit();
    WPADEnableURCC(TRUE);
    gKpadReady = true;


    if (chdir(CSPSP_DATA_DIR) != 0)
        WHBLogPrintf("CSPSP Wii U: chdir(%s) failed - data files will not be found", CSPSP_DATA_DIR);

    g_launcher = new JGameLauncher();

    u32 flags = g_launcher->GetInitFlags();
    if ((flags&JINIT_FLAG_ENABLE3D)!=0)
        JRenderer::Set3DFlag(true);

    // Renderer must exist before the game creates textures.
    JRenderer::GetInstance();
    JSoundSystem::GetInstance();

    InitGame();
    WHBLogPrint("CSPSP Wii U: game created, entering main loop");

    int lastTick = GetTickCount();
    int lastReport = lastTick;
    int frames = 0;
    bool exitRequested = false;

    while (!gQuit)
    {
        PumpEvents();
        if (gQuit)
            break;
        ReadPad();
        UpdateGamePadPort();
        ReadKPads();

        // A Wii U app may not just return: ask the system to go back to the
        // menu and keep pumping events until SDL (ProcUI) reports the exit.
        if (g_engine->IsDone())
        {
            if (!exitRequested)
            {
                exitRequested = true;
                SYSLaunchMenu();
            }
            OSSleepTicks(OSMillisecondsToTicks(FRAME_MS));
            continue;
        }

        int now = GetTickCount();
        int dt = now - lastTick;
        lastTick = now;
        if (dt > MAX_DELTA_MS) dt = MAX_DELTA_MS;
        if (dt < 1) dt = 1;

        JGEControl();
        g_engine->SetDelta(dt);
        g_engine->Update();
        g_engine->ResetClicks();

        DrawScene();

        frames++;
        if (now - lastReport >= 5000)
        {
            WHBLogPrintf("CSPSP Wii U: alive, %d frames in %d ms", frames, now - lastReport);
            frames = 0;
            lastReport = now;
        }

        int spent = GetTickCount() - now;
        if (spent < FRAME_MS)
            OSSleepTicks(OSMillisecondsToTicks(FRAME_MS - spent));
    }

    WHBLogPrint("CSPSP Wii U: shutting down");

    if (g_launcher)
        delete g_launcher;

    DestroyGame();
    JRenderer::Destroy();
    JSoundSystem::Destroy();

    KPADShutdown();
    SDL_Quit();
    WHBLogUdpDeinit();
    WHBLogCafeDeinit();
    return 0;
}

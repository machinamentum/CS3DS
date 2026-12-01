//-------------------------------------------------------------------------------------
//
// JGE++ is a hardware accelerated 2D game SDK for PSP/Windows.
//
// Licensed under the BSD license, see LICENSE in root folder for details.
//
// Copyright (c) 2007 James Hui (a.k.a. Dr.Watson) <jhkhui@gmail.com>
//
// Wii U renderer on SDL2 (whose Wii U render driver is GX2 with precompiled
// shaders, tested on hardware and Cemu - wut has no shader compiler).
//
// Screens follow the 3DS layout:
//   screen 0 = TV      : 480x272 PSP canvas, scaled to 1280x720 (letterboxed)
//   screen 1 = GamePad : 427x240 touch canvas (GamePad aspect ratio), x2 on
//                        the 854x480 panel (main.cpp maps touches the same way)
// Each screen is its own SDL window + renderer. The TV window does not swap
// on present (SDL_WINDOW_WIIU_PREVENT_SWAP); presenting the GamePad window
// swaps both scan buffers, so there is one vsync per frame.
//
// Screen mode 2 (PSP layout): the TV draw calls are recorded and replayed
// on the GamePad renderer, so the game is rendered once but shown on both.
//
// SDL textures belong to one renderer, so every JTexture owns one copy per
// screen. CSPSP's textures are small, the extra memory is not a concern.
//
// Like the 3DS backend, drawing is batched: vertices are accumulated and one
// SDL_RenderGeometry call is issued when the texture, blend mode, clip rect
// or screen changes.
//
//-------------------------------------------------------------------------------------

#include <SDL.h>
#include <whb/log.h>

#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <vector>

#include "../../include/JGE.h"
#include "../../include/JRenderer.h"
#include "../../include/JResourceManager.h"
#include "../../include/JFileSystem.h"
#include "../../include/JAssert.h"

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_THREAD_LOCALS   // RPX has no TLS relocations
#define STB_IMAGE_IMPLEMENTATION
#include "../3ds/stb_image.h"

#define NUM_SCREENS     2

// Logical canvas per screen (see SCREEN_WIDTH in JTypes.h).
int g3DSScreenWidth  = SCREEN_TOP_WIDTH;
int g3DSScreenHeight = SCREEN_TOP_HEIGHT;

static const int sCanvasW[NUM_SCREENS] = { SCREEN_TOP_WIDTH,  SCREEN_BOTTOM_WIDTH  };
static const int sCanvasH[NUM_SCREENS] = { SCREEN_TOP_HEIGHT, SCREEN_BOTTOM_HEIGHT };
static const int sWindowW[NUM_SCREENS] = { 1280, 854 };
static const int sWindowH[NUM_SCREENS] = { 720,  480 };

static SDL_Window*   sWindow[NUM_SCREENS]   = { NULL, NULL };
static SDL_Renderer* sRenderer[NUM_SCREENS] = { NULL, NULL };

static int           sCurrentScreen = -1;
static float         sDepth = 0.0f;
static int           sNextTexId = 1;
// SDL_DestroyRenderer frees the renderer's textures; JTextures destroyed after
// that must not free them again.
static bool          sRenderersGone = false;

// Logical size currently set on each renderer.
static int           sLogicalW[NUM_SCREENS] = { 0, 0 };
static int           sLogicalH[NUM_SCREENS] = { 0, 0 };

static int           sScreenMode = 1;       // 1 = dual screen, 2 = GamePad mirrors TV
static int           sFrameScreenMode = 1;  // mode latched at BeginFrame

// One SDL texture per screen for every JTexture.
struct WiiUTex
{
    SDL_Texture* tex[NUM_SCREENS];
    int scaleMode;              // SDL_ScaleMode applied to tex[]
};

//////////////////////////////////////////////////////////////////////////
// Batch state
//////////////////////////////////////////////////////////////////////////

static std::vector<SDL_Vertex> sVerts;
static WiiUTex*      sBoundTex = NULL;      // texture of the pending batch (NULL = untextured)
static SDL_BlendMode sBlend = SDL_BLENDMODE_BLEND;
static bool          sForceOpaque = false;  // ClearScreen

static bool          sScissorOn = false;
static int           sScissor[4];

// Simple 2D affine "modelview" for Translate/Scale/RotateZ/Push/PopMatrix.
struct Affine { float a, b, c, d, tx, ty; };
static Affine        sMatrix = { 1, 0, 0, 1, 0, 0 };
static bool          sMatrixIdentity = true;
#define MATRIX_STACK 16
static Affine        sMatrixStack[MATRIX_STACK];
static int           sMatrixDepth = 0;

// Recorded TV batches (screen mode 2).
struct RecordedBatch
{
    int start, count;
    struct WiiUTex* tex;
    bool textured;          // tex was non-NULL when recorded (NULL now = deleted)
    SDL_BlendMode mode;
    bool clipOn;
    SDL_Rect clip;
};
static std::vector<SDL_Vertex>    sRecVerts;
static std::vector<RecordedBatch> sRecBatches;
static bool          sRecording = false;

static void SetLogical(int screen, int w, int h)
{
    if (!sRenderer[screen]) return;
    if (sLogicalW[screen] == w && sLogicalH[screen] == h) return;
    SDL_RenderSetLogicalSize(sRenderer[screen], w, h);
    sLogicalW[screen] = w;
    sLogicalH[screen] = h;
}

static inline SDL_Renderer* CurrentRenderer()
{
    return (sCurrentScreen >= 0) ? sRenderer[sCurrentScreen] : NULL;
}

static void FlushBatch()
{
    if (sVerts.empty())
        return;
    SDL_Renderer* ren = CurrentRenderer();
    if (ren)
    {
        SDL_BlendMode mode = sForceOpaque ? SDL_BLENDMODE_NONE : sBlend;
        SDL_Texture* tex = sBoundTex ? sBoundTex->tex[sCurrentScreen] : NULL;
        if (tex)
            SDL_SetTextureBlendMode(tex, mode);
        else
            SDL_SetRenderDrawBlendMode(ren, mode);
        SDL_RenderGeometry(ren, tex, &sVerts[0], (int)sVerts.size(), NULL, 0);
    }
    if (sRecording)
    {
        RecordedBatch b;
        b.start = (int)sRecVerts.size();
        b.count = (int)sVerts.size();
        b.tex = sBoundTex;
        b.textured = (sBoundTex != NULL);
        b.mode = sForceOpaque ? SDL_BLENDMODE_NONE : sBlend;
        b.clipOn = sScissorOn;
        b.clip.x = sScissor[0]; b.clip.y = sScissor[1];
        b.clip.w = sScissor[2] > 0 ? sScissor[2] : 0;
        b.clip.h = sScissor[3] > 0 ? sScissor[3] : 0;
        sRecVerts.insert(sRecVerts.end(), sVerts.begin(), sVerts.end());
        sRecBatches.push_back(b);
    }
    sVerts.clear();
}

static inline void UpdateIdentityFlag()
{
    sMatrixIdentity = (sMatrix.a == 1.0f && sMatrix.b == 0.0f && sMatrix.c == 0.0f &&
                       sMatrix.d == 1.0f && sMatrix.tx == 0.0f && sMatrix.ty == 0.0f);
}

static inline void SetBatchTexture(WiiUTex* tex)
{
    if (tex != sBoundTex)
    {
        FlushBatch();
        sBoundTex = tex;
    }
}

static inline void TransformPoint(float& x, float& y)
{
    if (sMatrixIdentity)
        return;
    float nx = sMatrix.a * x + sMatrix.c * y + sMatrix.tx;
    float ny = sMatrix.b * x + sMatrix.d * y + sMatrix.ty;
    x = nx;
    y = ny;
}

// Split-screen viewport (local multiplayer, several players on the TV).
// While on, the renderer works in window pixels: every vertex is mapped from
// the canvas into sViewRect (scaled to fit, centred) and drawing is always
// clipped to that rectangle, so a view never spills into its neighbours.
static bool     sViewportOn = false;
static float    sViewOX = 0.0f, sViewOY = 0.0f, sViewScale = 1.0f;
static SDL_Rect sViewRect;

static inline void PutVert(float x, float y, float u, float v, u32 color)
{
    TransformPoint(x, y);
    if (sViewportOn)
    {
        x = sViewOX + x * sViewScale;
        y = sViewOY + y * sViewScale;
    }
    SDL_Vertex vert;
    vert.position.x = x;
    vert.position.y = y;
    // JGE colours are ARGB in a u32.
    vert.color.r = (Uint8)(color >> 16);
    vert.color.g = (Uint8)(color >> 8);
    vert.color.b = (Uint8)(color);
    vert.color.a = (Uint8)(color >> 24);
    vert.tex_coord.x = u;
    vert.tex_coord.y = v;
    sVerts.push_back(vert);
}

// Untextured solid triangle.
static inline void PushTri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c0, u32 c1, u32 c2)
{
    if (sCurrentScreen < 0) return;
    SetBatchTexture(NULL);
    PutVert(x0, y0, 0, 0, c0);
    PutVert(x1, y1, 0, 0, c1);
    PutVert(x2, y2, 0, 0, c2);
}

// Generic quad, corners given clockwise starting top-left: 0=TL 1=TR 2=BR 3=BL
static inline void PushQuad(WiiUTex* tex,
                            const float* px, const float* py,
                            const float* pu, const float* pv,
                            const u32* col)
{
    if (sCurrentScreen < 0) return;
    SetBatchTexture(tex);
    PutVert(px[0], py[0], pu[0], pv[0], col[0]);
    PutVert(px[3], py[3], pu[3], pv[3], col[3]);
    PutVert(px[1], py[1], pu[1], pv[1], col[1]);
    PutVert(px[1], py[1], pu[1], pv[1], col[1]);
    PutVert(px[3], py[3], pu[3], pv[3], col[3]);
    PutVert(px[2], py[2], pu[2], pv[2], col[2]);
}

static inline void PushSolidQuad(const float* px, const float* py, const u32* col)
{
    static const float zero[4] = { 0, 0, 0, 0 };
    PushQuad(NULL, px, py, zero, zero, col);
}

// A line of the given thickness as a quad.
static void PushLine(float x1, float y1, float x2, float y2, float width, u32 color)
{
    float dx = x2 - x1;
    float dy = y2 - y1;
    float len = sqrtf(dx * dx + dy * dy);
    if (len <= 0.0001f)
    {
        float px[4] = { x1, x1 + width, x1 + width, x1 };
        float py[4] = { y1, y1, y1 + width, y1 + width };
        u32 c[4] = { color, color, color, color };
        PushSolidQuad(px, py, c);
        return;
    }
    float hw = width * 0.5f;
    float nx = -dy / len * hw;
    float ny = dx / len * hw;
    float px[4] = { x1 + nx, x2 + nx, x2 - nx, x1 - nx };
    float py[4] = { y1 + ny, y2 + ny, y2 - ny, y1 - ny };
    u32 c[4] = { color, color, color, color };
    PushSolidQuad(px, py, c);
}

static void ApplyScissor()
{
    FlushBatch();
    SDL_Renderer* ren = CurrentRenderer();
    if (!ren) return;
    if (sViewportOn)
    {
        SDL_Rect r = sViewRect;
        if (sScissorOn)
        {
            // Canvas scissor -> window pixels, intersected with the view.
            SDL_Rect s;
            s.x = (int)floorf(sViewOX + sScissor[0] * sViewScale);
            s.y = (int)floorf(sViewOY + sScissor[1] * sViewScale);
            s.w = (int)ceilf((sScissor[2] > 0 ? sScissor[2] : 0) * sViewScale);
            s.h = (int)ceilf((sScissor[3] > 0 ? sScissor[3] : 0) * sViewScale);
            if (!SDL_IntersectRect(&s, &sViewRect, &r))
            {
                r.x = sViewRect.x; r.y = sViewRect.y; r.w = 0; r.h = 0;
            }
        }
        SDL_RenderSetClipRect(ren, &r);
        return;
    }
    if (!sScissorOn)
    {
        SDL_RenderSetClipRect(ren, NULL);
        return;
    }
    // Logical canvas coordinates (SDL applies the logical-size scaling).
    SDL_Rect r;
    r.x = sScissor[0];
    r.y = sScissor[1];
    r.w = sScissor[2];
    r.h = sScissor[3];
    if (r.w < 0) r.w = 0;
    if (r.h < 0) r.h = 0;
    SDL_RenderSetClipRect(ren, &r);
}

static SDL_BlendFactor ToSDLFactor(int f)
{
    switch (f)
    {
    case BLEND_ZERO:                return SDL_BLENDFACTOR_ZERO;
    case BLEND_ONE:                 return SDL_BLENDFACTOR_ONE;
    case BLEND_SRC_COLOR:           return SDL_BLENDFACTOR_SRC_COLOR;
    case BLEND_ONE_MINUS_SRC_COLOR: return SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
    case BLEND_SRC_ALPHA:           return SDL_BLENDFACTOR_SRC_ALPHA;
    case BLEND_ONE_MINUS_SRC_ALPHA: return SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    case BLEND_DST_ALPHA:           return SDL_BLENDFACTOR_DST_ALPHA;
    case BLEND_ONE_MINUS_DST_ALPHA: return SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    case BLEND_DST_COLOR:           return SDL_BLENDFACTOR_DST_COLOR;
    case BLEND_ONE_MINUS_DST_COLOR: return SDL_BLENDFACTOR_ONE_MINUS_DST_COLOR;
    default:                        return SDL_BLENDFACTOR_ONE;     // SRC_ALPHA_SATURATE
    }
}

static SDL_BlendMode MakeBlendMode(int src, int dst)
{
    if (src == BLEND_SRC_ALPHA && dst == BLEND_ONE_MINUS_SRC_ALPHA)
        return SDL_BLENDMODE_BLEND;
    if (src == BLEND_SRC_ALPHA && dst == BLEND_ONE)
        return SDL_BLENDMODE_ADD;
    if (src == BLEND_ONE && dst == BLEND_ZERO)
        return SDL_BLENDMODE_NONE;
    return SDL_ComposeCustomBlendMode(ToSDLFactor(src), ToSDLFactor(dst), SDL_BLENDOPERATION_ADD,
                                      SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                                      SDL_BLENDOPERATION_ADD);
}


//////////////////////////////////////////////////////////////////////////
// Texture helpers
//////////////////////////////////////////////////////////////////////////

static int NextPow2(int v)
{
    int p = 8;
    while (p < v) p <<= 1;
    return p;
}

// pixels: tw*th RGBA bytes (R,G,B,A in memory), or NULL for a cleared texture.
static WiiUTex* CreateWiiUTex(int tw, int th, const u8* pixels)
{
    WiiUTex* t = new WiiUTex;
    t->scaleMode = SDL_ScaleModeLinear;
    std::vector<u8> zero;
    if (!pixels)
    {
        zero.assign((size_t)tw * th * 4, 0);
        pixels = &zero[0];
    }
    bool any = false;
    for (int s = 0; s < NUM_SCREENS; ++s)
    {
        t->tex[s] = NULL;
        if (!sRenderer[s]) continue;
        SDL_Texture* tex = SDL_CreateTexture(sRenderer[s], SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, tw, th);
        if (!tex)
        {
            WHBLogPrintf("JRenderer: SDL_CreateTexture %dx%d failed: %s", tw, th, SDL_GetError());
            continue;
        }
        SDL_UpdateTexture(tex, NULL, pixels, tw * 4);
        SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);
        t->tex[s] = tex;
        any = true;
    }
    if (!any)
    {
        delete t;
        return NULL;
    }
    return t;
}

static void DestroyWiiUTex(WiiUTex* t)
{
    if (!t) return;
    if (!sRenderersGone)
        for (int s = 0; s < NUM_SCREENS; ++s)
            if (t->tex[s]) SDL_DestroyTexture(t->tex[s]);
    delete t;
}


//////////////////////////////////////////////////////////////////////////
// JQuad
//////////////////////////////////////////////////////////////////////////

JQuad::JQuad(JTexture *tex, float x, float y, float width, float height)
:mTex(tex), mX(x), mY(y), mWidth(width), mHeight(height)
{
    JASSERT(tex != NULL);

    mHotSpotX = 0.0f;
    mHotSpotY = 0.0f;
    for (int i=0;i<4;i++)
        mColor[i].color = 0xFFFFFFFF;

    mHFlipped = false;
    mVFlipped = false;

    SetTextureRect(x, y, width, height);
}

void JQuad::SetTextureRect(float x, float y, float w, float h)
{
    mX = x;
    mY = y;
    mWidth = w;
    mHeight = h;

    mTX0 = x/mTex->mTexWidth;
    mTY0 = y/mTex->mTexHeight;
    mTX1 = (x+w)/mTex->mTexWidth;
    mTY1 = (y+h)/mTex->mTexHeight;
}

void JQuad::GetTextureRect(float *x, float *y, float *w, float *h)
{
    *x=mX; *y=mY; *w=mWidth; *h=mHeight;
}

void JQuad::SetColor(PIXEL_TYPE color)
{
    for (int i=0;i<4;i++)
        mColor[i].color = color;
}

void JQuad::SetHotSpot(float x, float y)
{
    mHotSpotX = x;
    mHotSpotY = y;
}


//////////////////////////////////////////////////////////////////////////
// JTexture
//////////////////////////////////////////////////////////////////////////

JTexture::JTexture()
{
    mTexId = -1;
    mTex3DS = NULL;
    mBits = NULL;
    mInVideoRAM = false;
}

JTexture::~JTexture()
{
    WiiUTex* t = (WiiUTex*)mTex3DS;
    if (t)
    {
        // Draw anything that still references it before it goes away.
        if (sBoundTex == t)
        {
            FlushBatch();
            sBoundTex = NULL;
        }
        // A recorded TV batch must not replay a freed texture.
        for (size_t i = 0; i < sRecBatches.size(); ++i)
            if (sRecBatches[i].tex == t)
                sRecBatches[i].tex = NULL;
        DestroyWiiUTex(t);
    }
    mTex3DS = NULL;
}

void JTexture::UpdateBits(int x, int y, int width, int height, PIXEL_TYPE* bits)
{
    WiiUTex* t = (WiiUTex*)mTex3DS;
    if (!t || !bits || width <= 0 || height <= 0) return;
    if (sBoundTex == t)
        FlushBatch();

    // JGE pixels are ARGB u32 -> RGBA bytes.
    std::vector<u8> rgba((size_t)width * height * 4);
    for (int i = 0; i < width * height; ++i)
    {
        u32 c = bits[i];
        rgba[i*4+0] = (u8)(c >> 16);
        rgba[i*4+1] = (u8)(c >> 8);
        rgba[i*4+2] = (u8)(c);
        rgba[i*4+3] = (u8)(c >> 24);
    }
    SDL_Rect r = { x, y, width, height };
    for (int s = 0; s < NUM_SCREENS; ++s)
        if (t->tex[s]) SDL_UpdateTexture(t->tex[s], &r, &rgba[0], width * 4);
}


//////////////////////////////////////////////////////////////////////////
// JRenderer
//////////////////////////////////////////////////////////////////////////

JRenderer* JRenderer::mInstance = NULL;
bool JRenderer::m3DEnabled = false;

void JRenderer::Set3DFlag(bool flag) { m3DEnabled = flag; }

JRenderer* JRenderer::GetInstance()
{
    if (mInstance == NULL)
    {
        mInstance = new JRenderer();
        JASSERT(mInstance != NULL);
        mInstance->InitRenderer();
    }
    return mInstance;
}

void JRenderer::Destroy()
{
    if (mInstance)
    {
        mInstance->DestroyRenderer();
        delete mInstance;
        mInstance = NULL;
    }
}

JRenderer::JRenderer()
{
}

JRenderer::~JRenderer()
{
}

void JRenderer::InitRenderer()
{
    mCurrentTextureFilter = TEX_FILTER_NONE;
    mImageFilter = NULL;

    mCurrTexBlendSrc = BLEND_SRC_ALPHA;
    mCurrTexBlendDest = BLEND_ONE_MINUS_SRC_ALPHA;

    mCurrentTex = -1;
    mFOV = 75.0f;
    mVsync = true;

#ifdef USING_MATH_TABLE
    for (int i=0;i<360;i++)
    {
        mSinTable[i] = sinf(i*DEG2RAD);
        mCosTable[i] = cosf(i*DEG2RAD);
    }
#endif

    mCurrentRenderMode = MODE_2D;

    // SDL_Init(SDL_INIT_VIDEO) is done in main().
    static const Uint32 kWindowFlags[NUM_SCREENS] = {
        SDL_WINDOW_WIIU_TV_ONLY | SDL_WINDOW_WIIU_PREVENT_SWAP,
        SDL_WINDOW_WIIU_GAMEPAD_ONLY,
    };
    static const char* kNames[NUM_SCREENS] = { "CSPSP TV", "CSPSP GamePad" };

    for (int s = 0; s < NUM_SCREENS; ++s)
    {
        sWindow[s] = SDL_CreateWindow(kNames[s], SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                      sWindowW[s], sWindowH[s], kWindowFlags[s]);
        if (!sWindow[s])
        {
            WHBLogPrintf("JRenderer: SDL_CreateWindow(%s) failed: %s", kNames[s], SDL_GetError());
            continue;
        }
        sRenderer[s] = SDL_CreateRenderer(sWindow[s], -1,
                                          SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!sRenderer[s])
        {
            WHBLogPrintf("JRenderer: SDL_CreateRenderer(%s) failed: %s", kNames[s], SDL_GetError());
            continue;
        }
        // Keep the canvas aspect ratio, letterbox the rest.
        SetLogical(s, sCanvasW[s], sCanvasH[s]);
        SDL_SetRenderDrawBlendMode(sRenderer[s], SDL_BLENDMODE_BLEND);
    }
    WHBLogPrintf("JRenderer: TV renderer %s, GamePad renderer %s",
                 sRenderer[0] ? "ok" : "MISSING", sRenderer[1] ? "ok" : "MISSING");
}

void JRenderer::DestroyRenderer()
{
    sVerts.clear();
    sBoundTex = NULL;
    sRenderersGone = true;
    for (int s = 0; s < NUM_SCREENS; ++s)
    {
        if (sRenderer[s]) SDL_DestroyRenderer(sRenderer[s]);
        if (sWindow[s]) SDL_DestroyWindow(sWindow[s]);
        sRenderer[s] = NULL;
        sWindow[s] = NULL;
    }
}

static void SetCanvas(int screen)
{
    g3DSScreenWidth  = sCanvasW[screen];
    g3DSScreenHeight = sCanvasH[screen];
}

static void ResetDrawState()
{
    sMatrix.a = 1; sMatrix.b = 0; sMatrix.c = 0; sMatrix.d = 1; sMatrix.tx = 0; sMatrix.ty = 0;
    sMatrixIdentity = true;
    sMatrixDepth = 0;
    sBoundTex = NULL;
    sDepth = 0.0f;
}

void JRenderer::SetScreenMode(int mode)
{
    sScreenMode = (mode == 2 || mode == 3) ? mode : 1;
}

void JRenderer::BeginFrame()
{
    sCurrentScreen = -1;
    sVerts.clear();
    sRecVerts.clear();
    sRecBatches.clear();
    sRecording = false;
    sFrameScreenMode = sScreenMode;
}

// Screen mode 2: draw the recorded TV batches on the GamePad.
static void ReplayOnGamePad()
{
    SDL_Renderer* ren = sRenderer[1];
    if (!ren) return;
    for (size_t i = 0; i < sRecBatches.size(); ++i)
    {
        const RecordedBatch& b = sRecBatches[i];
        if (b.textured && b.tex == NULL)
            continue;                       // texture deleted mid-frame
        SDL_Texture* tex = b.tex ? b.tex->tex[1] : NULL;
        if (b.textured && !tex)
            continue;
        SDL_RenderSetClipRect(ren, b.clipOn ? &b.clip : NULL);
        if (tex)
            SDL_SetTextureBlendMode(tex, b.mode);
        else
            SDL_SetRenderDrawBlendMode(ren, b.mode);
        SDL_RenderGeometry(ren, tex, &sRecVerts[b.start], b.count, NULL, 0);
    }
    SDL_RenderSetClipRect(ren, NULL);
}

void JRenderer::SelectScreen(int screen)
{
    FlushBatch();
    sRecording = false;
    sViewportOn = false;
    if (screen < 0 || screen >= NUM_SCREENS) return;
    sCurrentScreen = screen;

    bool mirror = (sFrameScreenMode == 2);
    // Modes 2 and 3: the GamePad uses the TV canvas (3 = drawn independently,
    // local multiplayer).
    int canvas = ((mirror || sFrameScreenMode == 3) && screen == 1) ? 0 : screen;
    SetCanvas(canvas);
    SetLogical(screen, sCanvasW[canvas], sCanvasH[canvas]);
    ResetDrawState();
    sScissorOn = false;

    SDL_Renderer* ren = sRenderer[screen];
    if (ren)
    {
        SDL_RenderSetClipRect(ren, NULL);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
    }

    if (mirror && screen == 0)
        sRecording = true;
    else if (mirror && screen == 1)
        ReplayOnGamePad();

    ApplyScissor();
}

void JRenderer::SetSplitViewport(int index, int count)
{
    FlushBatch();
    int screen = sCurrentScreen;
    if (screen < 0) return;
    int W = sWindowW[screen], H = sWindowH[screen];

    SDL_Rect r;
    if (count <= 1)
    {
        r.x = 0; r.y = 0; r.w = W; r.h = H;
    }
    else if (count == 2)
    {
        // One above the other.
        r.x = 0; r.y = index * (H / 2); r.w = W; r.h = H / 2;
    }
    else
    {
        // Quadrants: 0 top left, 1 top right, 2 bottom left, 3 bottom right.
        r.x = (index % 2) * (W / 2); r.y = (index / 2) * (H / 2);
        r.w = W / 2; r.h = H / 2;
    }

    float cw = (float)g3DSScreenWidth, ch = (float)g3DSScreenHeight;
    float s = (float)r.w / cw;
    if ((float)r.h / ch < s) s = (float)r.h / ch;
    sViewScale = s;
    sViewOX = r.x + (r.w - cw * s) * 0.5f;
    sViewOY = r.y + (r.h - ch * s) * 0.5f;
    sViewRect = r;
    sViewportOn = true;

    SetLogical(screen, W, H);
    ResetDrawState();
    sScissorOn = false;
    ApplyScissor();
}

void JRenderer::ResetViewport()
{
    FlushBatch();
    if (!sViewportOn) return;
    sViewportOn = false;
    if (sCurrentScreen >= 0)
        SetLogical(sCurrentScreen, g3DSScreenWidth, g3DSScreenHeight);
    ResetDrawState();
    sScissorOn = false;
    ApplyScissor();
}

void JRenderer::BeginOverlay()
{
    FlushBatch();
    sRecording = false;
    sViewportOn = false;
    sCurrentScreen = 1;
    g3DSScreenWidth  = sWindowW[1];
    g3DSScreenHeight = sWindowH[1];
    SetLogical(1, sWindowW[1], sWindowH[1]);
    ResetDrawState();
    sScissorOn = false;
    if (sRenderer[1])
        SDL_RenderSetClipRect(sRenderer[1], NULL);
}

void JRenderer::EndFrame()
{
    FlushBatch();
    sRecording = false;
    sViewportOn = false;
    // TV first (no swap), then the GamePad, whose present swaps both.
    for (int s = 0; s < NUM_SCREENS; ++s)
        if (sRenderer[s]) SDL_RenderPresent(sRenderer[s]);
    sCurrentScreen = -1;
    // Game logic (camera, culling, input) runs against the TV canvas.
    SetCanvas(0);
}

void JRenderer::SetDepth(float depth)   { sDepth = depth; }      // no stereo on Wii U
float JRenderer::GetDepth()             { return sDepth; }
float JRenderer::GetGPUDrawTime()       { return 0.0f; }
float JRenderer::GetCPUProcessTime()    { return 0.0f; }

void JRenderer::BeginScene()
{
    sMatrix.a = 1; sMatrix.b = 0; sMatrix.c = 0; sMatrix.d = 1; sMatrix.tx = 0; sMatrix.ty = 0;
    sMatrixIdentity = true;
}

void JRenderer::EndScene()
{
    FlushBatch();
}

void JRenderer::BindTexture(JTexture *tex)
{
    WiiUTex* t = (WiiUTex*)tex->mTex3DS;
    if (!t) return;

    if (mCurrentTextureFilter != TEX_FILTER_NONE && tex->mFilter != mCurrentTextureFilter)
    {
        if (sBoundTex == t)
            FlushBatch();
        SDL_ScaleMode m = (mCurrentTextureFilter == TEX_FILTER_LINEAR) ? SDL_ScaleModeLinear : SDL_ScaleModeNearest;
        for (int s = 0; s < NUM_SCREENS; ++s)
            if (t->tex[s]) SDL_SetTextureScaleMode(t->tex[s], m);
        t->scaleMode = m;
        tex->mFilter = mCurrentTextureFilter;
    }

    SetBatchTexture(t);
    mCurrentTex = tex->mTexId;
}

void JRenderer::EnableTextureFilter(bool flag)
{
    mCurrentTextureFilter = flag ? TEX_FILTER_LINEAR : TEX_FILTER_NEAREST;
    mCurrentTex = -1;
}

static inline void Swap(float *a, float *b)
{
    float n=*a;
    *a = *b;
    *b = n;
}

// The TV scales the canvas by a non-integer factor, so bilinear filtering
// samples between texels at quad edges and pulls in pixels from the
// neighbouring atlas cell (seams between map tiles). Pull the UVs half a
// texel inwards to keep every sample inside the quad's own rect.
static inline void InsetUV(const JQuad* quad, float& u0, float& v0, float& u1, float& v1)
{
    float hu = 0.5f / (float)quad->mTex->mTexWidth;
    float hv = 0.5f / (float)quad->mTex->mTexHeight;
    if (quad->mWidth > 1.0f)  { u0 += hu; u1 -= hu; }
    if (quad->mHeight > 1.0f) { v0 += hv; v1 -= hv; }
}

void JRenderer::RenderQuad(JQuad* quad, float xo, float yo, float angle, float xScale, float yScale)
{
    WiiUTex* tex = (WiiUTex*)quad->mTex->mTex3DS;
    if (!tex) return;

    float w = quad->mWidth * xScale;
    float h = quad->mHeight * yScale;
    float x = xo - quad->mHotSpotX * xScale;
    float y = yo - quad->mHotSpotY * yScale;

    // corners: TL, TR, BR, BL
    float px[4] = { x, x + w, x + w, x };
    float py[4] = { y, y, y + h, y + h };

    if (angle != 0.0f)
    {
        float ca = cosf(angle);
        float sa = sinf(angle);
        for (int i = 0; i < 4; ++i)
        {
            float dx = px[i] - xo;
            float dy = py[i] - yo;
            px[i] = ca * dx - sa * dy + xo;
            py[i] = sa * dx + ca * dy + yo;
        }
    }

    float u0 = quad->mTX0, u1 = quad->mTX1;
    float v0 = quad->mTY0, v1 = quad->mTY1;
    InsetUV(quad, u0, v0, u1, v1);
    if (quad->mHFlipped) Swap(&u0, &u1);
    if (quad->mVFlipped) Swap(&v0, &v1);

    float pu[4] = { u0, u1, u1, u0 };
    float pv[4] = { v0, v0, v1, v1 };

    // JQuad colours follow the PSP convention: 0=TL 1=BL 2=TR 3=BR
    u32 col[4] = { quad->mColor[0].color, quad->mColor[2].color, quad->mColor[3].color, quad->mColor[1].color };

    BindTexture(quad->mTex);
    PushQuad(tex, px, py, pu, pv, col);
}

void JRenderer::RenderQuad(JQuad* quad, VertexColor* pt)
{
    WiiUTex* tex = (WiiUTex*)quad->mTex->mTex3DS;
    if (!tex) return;

    // PSP mapping: pt[3]=TL, pt[0]=BL, pt[2]=TR, pt[1]=BR
    float px[4] = { pt[3].x, pt[2].x, pt[1].x, pt[0].x };
    float py[4] = { pt[3].y, pt[2].y, pt[1].y, pt[0].y };
    u32 col[4]  = { pt[3].color, pt[2].color, pt[1].color, pt[0].color };

    float u0 = quad->mTX0, u1 = quad->mTX1;
    float v0 = quad->mTY0, v1 = quad->mTY1;
    InsetUV(quad, u0, v0, u1, v1);
    float pu[4] = { u0, u1, u1, u0 };
    float pv[4] = { v0, v0, v1, v1 };

    BindTexture(quad->mTex);
    PushQuad(tex, px, py, pu, pv, col);
}

void JRenderer::FillRect(float x, float y, float width, float height, PIXEL_TYPE color)
{
    float px[4] = { x, x + width, x + width, x };
    float py[4] = { y, y, y + height, y + height };
    u32 c[4] = { color, color, color, color };
    PushSolidQuad(px, py, c);
}

void JRenderer::DrawRect(float x, float y, float width, float height, PIXEL_TYPE color)
{
    // 1 pixel outline as four thin quads
    FillRect(x, y, width, 1.0f, color);
    FillRect(x, y + height - 1.0f, width, 1.0f, color);
    FillRect(x, y + 1.0f, 1.0f, height - 2.0f, color);
    FillRect(x + width - 1.0f, y + 1.0f, 1.0f, height - 2.0f, color);
}

void JRenderer::FillRect(float x, float y, float width, float height, PIXEL_TYPE* colors)
{
    // PSP: 0=TL 1=BL 2=BR 3=TR
    float px[4] = { x, x + width, x + width, x };
    float py[4] = { y, y, y + height, y + height };
    u32 c[4] = { colors[0], colors[3], colors[2], colors[1] };
    PushSolidQuad(px, py, c);
}

void JRenderer::FillRect(float x, float y, float width, float height, JColor* colors)
{
    PIXEL_TYPE c[4];
    for (int i = 0; i < 4; ++i) c[i] = colors[i].color;
    FillRect(x, y, width, height, c);
}

void JRenderer::DrawLine(float x1, float y1, float x2, float y2, PIXEL_TYPE color)
{
    PushLine(x1, y1, x2, y2, 1.0f, color);
}

void JRenderer::Plot(float x, float y, PIXEL_TYPE color)
{
    FillRect(x, y, 1.0f, 1.0f, color);
}

void JRenderer::PlotArray(float *x, float *y, int count, PIXEL_TYPE color)
{
    for (int i = 0; i < count; ++i)
        FillRect(x[i], y[i], 1.0f, 1.0f, color);
}

void JRenderer::ScreenShot(const char* filename)
{
}


//////////////////////////////////////////////////////////////////////////
// Texture loading
//////////////////////////////////////////////////////////////////////////

// Read a whole file through JFileSystem (works for loose files and zips).
static u8* ReadWholeFile(const char* filename, int* outSize)
{
    JFileSystem* fs = JFileSystem::GetInstance();
    if (!fs->OpenFile(filename))
        return NULL;
    int size = fs->GetFileSize();
    if (size <= 0)
    {
        fs->CloseFile();
        return NULL;
    }
    u8* data = (u8*)malloc(size);
    if (data)
        fs->ReadFile(data, size);
    fs->CloseFile();
    *outSize = size;
    return data;
}

// Decode any supported image into a tw*th RGBA buffer (bytes R,G,B,A), padded
// to power-of-two dimensions, as the rest of JGE expects.
static void DecodeImage(const char* filename, u8*& bits, int& w, int& h, int& tw, int& th)
{
    bits = NULL;
    int size = 0;
    u8* file = ReadWholeFile(filename, &size);
    if (!file) return;

    int comp = 0;
    u8* img = stbi_load_from_memory(file, size, &w, &h, &comp, 4);
    free(file);
    if (!img) return;

    tw = NextPow2(w);
    th = NextPow2(h);
    if (tw == w && th == h)
    {
        bits = img;
        return;
    }

    bits = (u8*)malloc(tw * th * 4);
    if (!bits)
    {
        stbi_image_free(img);
        return;
    }
    memset(bits, 0, tw * th * 4);
    for (int y = 0; y < h; ++y)
        memcpy(bits + y * tw * 4, img + y * w * 4, w * 4);
    stbi_image_free(img);
}

void JRenderer::LoadJPG(TextureInfo &ti, const char *filename, int mode)
{
    DecodeImage(filename, ti.mBits, ti.mWidth, ti.mHeight, ti.mTexWidth, ti.mTexHeight);
}

void JRenderer::LoadPNG(TextureInfo &ti, const char *filename, int mode)
{
    DecodeImage(filename, ti.mBits, ti.mWidth, ti.mHeight, ti.mTexWidth, ti.mTexHeight);
}

void JRenderer::LoadGIF(TextureInfo &ti, const char *filename, int mode)
{
    DecodeImage(filename, ti.mBits, ti.mWidth, ti.mHeight, ti.mTexWidth, ti.mTexHeight);
}

int JRenderer::image_readgif(void * handle, TextureInfo &textureInfo, DWORD * bgcolor, InputFunc readFunc,int mode)
{
    return 1;   // unused (stb_image handles GIF)
}

JTexture* JRenderer::LoadTexture(const char* filename, int mode)
{
    TextureInfo ti;
    ti.mBits = NULL;

    DecodeImage(filename, ti.mBits, ti.mWidth, ti.mHeight, ti.mTexWidth, ti.mTexHeight);
    if (ti.mBits == NULL)
    {
        WHBLogPrintf("JRenderer: cannot load texture '%s'", filename);
        return NULL;
    }

    if (mImageFilter != NULL)
        mImageFilter->ProcessImage((PIXEL_TYPE*)ti.mBits, ti.mWidth, ti.mHeight);

    WiiUTex* t = CreateWiiUTex(ti.mTexWidth, ti.mTexHeight, ti.mBits);
    free(ti.mBits);
    if (!t)
        return NULL;

    JTexture *tex = new JTexture();
    tex->mFilter = TEX_FILTER_LINEAR;
    tex->mWidth = ti.mWidth;
    tex->mHeight = ti.mHeight;
    tex->mTexWidth = ti.mTexWidth;
    tex->mTexHeight = ti.mTexHeight;
    tex->mTexId = sNextTexId++;
    tex->mTex3DS = t;
    return tex;
}

JTexture* JRenderer::CreateTexture(int width, int height, int mode)
{
    int tw = NextPow2(width);
    int th = NextPow2(height);
    WiiUTex* t = CreateWiiUTex(tw, th, NULL);
    if (!t)
        return NULL;

    JTexture *tex = new JTexture();
    tex->mFilter = TEX_FILTER_LINEAR;
    tex->mWidth = width;
    tex->mHeight = height;
    tex->mTexWidth = tw;
    tex->mTexHeight = th;
    tex->mTexId = sNextTexId++;
    tex->mTex3DS = t;
    return tex;
}

void JRenderer::EnableVSync(bool flag)
{
    mVsync = flag;
}

void JRenderer::ClearScreen(PIXEL_TYPE color)
{
    // Opaque fill that ignores blending and the transform, like a real clear.
    FlushBatch();
    bool saved = sMatrixIdentity;
    sMatrixIdentity = true;
    sForceOpaque = true;
    FillRect(0.0f, 0.0f, SCREEN_WIDTH_F, SCREEN_HEIGHT_F, color);
    FlushBatch();
    sForceOpaque = false;
    sMatrixIdentity = saved;
}

void JRenderer::SetTexBlend(int src, int dest)
{
    if (src != mCurrTexBlendSrc || dest != mCurrTexBlendDest)
    {
        FlushBatch();
        mCurrTexBlendSrc = src;
        mCurrTexBlendDest = dest;
        sBlend = MakeBlendMode(src, dest);
    }
}

void JRenderer::SetTexBlendSrc(int src)   { SetTexBlend(src, mCurrTexBlendDest); }
void JRenderer::SetTexBlendDest(int dest) { SetTexBlend(mCurrTexBlendSrc, dest); }

void JRenderer::ResetPrivateVRAM() {}
void JRenderer::Enable2D() { mCurrentRenderMode = MODE_2D; }
void JRenderer::Enable3D() {}   // CSPSP is 2D only

void JRenderer::SetClip(int x, int y, int width, int height)
{
    if (x <= 0 && y <= 0 && width >= SCREEN_WIDTH && height >= SCREEN_HEIGHT)
        sScissorOn = false;
    else
    {
        sScissorOn = true;
        sScissor[0] = x; sScissor[1] = y; sScissor[2] = width; sScissor[3] = height;
    }
    if (sCurrentScreen >= 0)
        ApplyScissor();
}

void JRenderer::LoadIdentity()
{
    sMatrix.a = 1; sMatrix.b = 0; sMatrix.c = 0; sMatrix.d = 1; sMatrix.tx = 0; sMatrix.ty = 0;
    sMatrixIdentity = true;
}

void JRenderer::Translate(float x, float y, float z)
{
    sMatrix.tx += sMatrix.a * x + sMatrix.c * y;
    sMatrix.ty += sMatrix.b * x + sMatrix.d * y;
    UpdateIdentityFlag();
}

void JRenderer::Scale(float x, float y, float z)
{
    sMatrix.a *= x; sMatrix.b *= x;
    sMatrix.c *= y; sMatrix.d *= y;
    UpdateIdentityFlag();
}

void JRenderer::RotateX(float angle) {}
void JRenderer::RotateY(float angle) {}

void JRenderer::RotateZ(float angle)
{
    float ca = cosf(angle), sa = sinf(angle);
    Affine m = sMatrix;
    sMatrix.a = m.a * ca + m.c * sa;
    sMatrix.b = m.b * ca + m.d * sa;
    sMatrix.c = -m.a * sa + m.c * ca;
    sMatrix.d = -m.b * sa + m.d * ca;
    UpdateIdentityFlag();
}

void JRenderer::PushMatrix()
{
    if (sMatrixDepth < MATRIX_STACK)
        sMatrixStack[sMatrixDepth++] = sMatrix;
}

void JRenderer::PopMatrix()
{
    if (sMatrixDepth > 0)
    {
        sMatrix = sMatrixStack[--sMatrixDepth];
        UpdateIdentityFlag();
    }
}

void JRenderer::RenderTriangles(JTexture* texture, Vertex3D *vertices, int start, int count)
{
    // 2D projection of the given triangles (z ignored).
    if (sCurrentScreen < 0) return;
    if (texture) BindTexture(texture);
    else SetBatchTexture(NULL);

    int index = start * 3;
    for (int i = 0; i < count; ++i)
        for (int k = 0; k < 3; ++k, ++index)
            PutVert(vertices[index].x, vertices[index].y, vertices[index].u,
                    vertices[index].v, 0xFFFFFFFF);
}

void JRenderer::SetFOV(float fov)
{
    mFOV = fov;
}

void JRenderer::FillPolygon(float* x, float* y, int count, PIXEL_TYPE color)
{
    // triangle fan
    for (int i = 1; i + 1 < count; ++i)
        PushTri(x[0], y[0], x[i], y[i], x[i + 1], y[i + 1], color, color, color);
}

void JRenderer::DrawPolygon(float* x, float* y, int count, PIXEL_TYPE color)
{
    for (int i = 0; i < count; ++i)
    {
        int j = (i + 1) % count;
        PushLine(x[i], y[i], x[j], y[j], 1.0f, color);
    }
}

void JRenderer::DrawLine(float x1, float y1, float x2, float y2, float lineWidth, PIXEL_TYPE color)
{
    // JGE's lineWidth is a half width (see the PSP/Win versions).
    PushLine(x1, y1, x2, y2, lineWidth * 2.0f, color);
}

#define CIRCLE_SEGMENTS 40

void JRenderer::DrawCircle(float x, float y, float radius, PIXEL_TYPE color)
{
    float step = 2.0f * (float)M_PI / CIRCLE_SEGMENTS;
    float px = x + radius, py = y;
    for (int i = 1; i <= CIRCLE_SEGMENTS; ++i)
    {
        float a = i * step;
        float nx = x + radius * cosf(a);
        float ny = y + radius * sinf(a);
        PushLine(px, py, nx, ny, 1.0f, color);
        px = nx; py = ny;
    }
}

void JRenderer::FillCircle(float x, float y, float radius, PIXEL_TYPE color)
{
    float step = 2.0f * (float)M_PI / CIRCLE_SEGMENTS;
    float px = x + radius, py = y;
    for (int i = 1; i <= CIRCLE_SEGMENTS; ++i)
    {
        float a = i * step;
        float nx = x + radius * cosf(a);
        float ny = y + radius * sinf(a);
        PushTri(x, y, px, py, nx, ny, color, color, color);
        px = nx; py = ny;
    }
}

void JRenderer::DrawPolygon(float x, float y, float size, int count, float startingAngle, PIXEL_TYPE color)
{
    float angle = startingAngle;
    float step = 2.0f * (float)M_PI / count;
    size /= 2;
    float px = x + size * cosf(angle), py = y + size * sinf(angle);
    for (int i = 1; i <= count; ++i)
    {
        float a = angle + i * step;
        float nx = x + size * cosf(a), ny = y + size * sinf(a);
        PushLine(px, py, nx, ny, 1.0f, color);
        px = nx; py = ny;
    }
}

void JRenderer::FillPolygon(float x, float y, float size, int count, float startingAngle, PIXEL_TYPE color)
{
    float angle = startingAngle;
    float step = 2.0f * (float)M_PI / count;
    size /= 2;
    float px = x + size * cosf(angle), py = y + size * sinf(angle);
    for (int i = 1; i <= count; ++i)
    {
        float a = angle + i * step;
        float nx = x + size * cosf(a), ny = y + size * sinf(a);
        PushTri(x, y, px, py, nx, ny, color, color, color);
        px = nx; py = ny;
    }
}

void JRenderer::SetImageFilter(JImageFilter* imageFilter)
{
    mImageFilter = imageFilter;
}

void JRenderer::DrawRoundRect(float x, float y, float w, float h, float radius, PIXEL_TYPE color)
{
    // (x,y,w,h) is the inner rectangle, the rounded border extends `radius`
    // outside it (PSP layout).
    float x0 = x - radius, y0 = y - radius;
    float x1 = x + w + radius, y1 = y + h + radius;
    PushLine(x, y0, x + w, y0, 1.0f, color);
    PushLine(x, y1, x + w, y1, 1.0f, color);
    PushLine(x0, y, x0, y + h, 1.0f, color);
    PushLine(x1, y, x1, y + h, 1.0f, color);

    const int seg = 8;
    float cx[4] = { x + w, x, x, x + w };
    float cy[4] = { y + h, y + h, y, y };
    for (int c = 0; c < 4; ++c)
    {
        float base = c * (float)M_PI_2;
        float px = cx[c] + radius * cosf(base), py = cy[c] + radius * sinf(base);
        for (int i = 1; i <= seg; ++i)
        {
            float a = base + i * ((float)M_PI_2 / seg);
            float nx = cx[c] + radius * cosf(a), ny = cy[c] + radius * sinf(a);
            PushLine(px, py, nx, ny, 1.0f, color);
            px = nx; py = ny;
        }
    }
}

void JRenderer::FillRoundRect(float x, float y, float w, float h, float radius, PIXEL_TYPE color)
{
    // inner body + 2 side bands + 4 corner fans
    FillRect(x, y - radius, w, h + 2 * radius, color);
    FillRect(x - radius, y, radius, h, color);
    FillRect(x + w, y, radius, h, color);

    const int seg = 8;
    float cx[4] = { x + w, x, x, x + w };
    float cy[4] = { y + h, y + h, y, y };
    for (int c = 0; c < 4; ++c)
    {
        float base = c * (float)M_PI_2;
        float px = cx[c] + radius * cosf(base), py = cy[c] + radius * sinf(base);
        for (int i = 1; i <= seg; ++i)
        {
            float a = base + i * ((float)M_PI_2 / seg);
            float nx = cx[c] + radius * cosf(a), ny = cy[c] + radius * sinf(a);
            PushTri(cx[c], cy[c], px, py, nx, ny, color, color, color);
            px = nx; py = ny;
        }
    }
}

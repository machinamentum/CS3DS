//-------------------------------------------------------------------------------------
//
// JGE++ is a hardware accelerated 2D game SDK for PSP/Windows.
//
// Licensed under the BSD license, see LICENSE in root folder for details.
//
// Copyright (c) 2007 James Hui (a.k.a. Dr.Watson) <jhkhui@gmail.com>
//
// 3DS renderer built directly on citro3d.
//
// The original 3DS port went through "caelina", an immediate mode OpenGL
// emulation layer. Every glBegin/glEnd pair (i.e. every sprite, tile and
// glyph) allocated a fresh vertex buffer in linear memory, rebuilt the whole
// GPU state, submitted a command list and then *blocked the CPU until the GPU
// had finished drawing it*. A normal CSPSP frame has several hundred of those,
// which is what made the frame rate collapse on Old 3DS.
//
// This backend batches everything: vertices are appended to one big linear
// buffer and a draw call is only issued when the texture, blend mode or
// scissor changes. Rendering of frame N overlaps game logic of frame N+1.
//
// Stereoscopic 3D: every vertex carries a depth (JRenderer::SetDepth) and the
// vertex shader shifts it horizontally by depth * eye offset. The draw calls of
// the top screen are recorded while the left eye is drawn; the right eye then
// replays the same calls (same vertices, still in the frame's vertex buffer)
// with the opposite offset. The game renders the top screen only once, so 3D
// costs GPU time but almost no CPU time. With the 3D slider at 0 the right eye
// is skipped and the system shows the left image to both eyes.
//
//-------------------------------------------------------------------------------------

#include <3ds.h>
#include <citro3d.h>
#include <math.h>
#include <string.h>
#include <malloc.h>
#include <vector>

#include "../../include/JGE.h"
#include "../../include/JRenderer.h"
#include "../../include/JResourceManager.h"
#include "../../include/JFileSystem.h"
#include "../../include/JAssert.h"

#include "sprite_shbin.h"

#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

//////////////////////////////////////////////////////////////////////////
// Batch state
//////////////////////////////////////////////////////////////////////////

struct SpriteVertex
{
    float x, y;
    float u, v;
    u32   color;        // JGE ARGB (bytes B,G,R,A); swizzled in the shader
    float depth;        // stereoscopic depth (see JRenderer::SetDepth)
};

// 6 vertices per quad. ~10k quads per frame is far above what CSPSP draws.
#define MAX_VERTICES    (6 * 10240)

#define DISPLAY_TRANSFER_FLAGS \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
     GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | \
     GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

static DVLB_s*          sShaderDVLB = NULL;
static shaderProgram_s  sShader;
static int              sProjLoc = -1;
static int              sEyeLoc = -1;

static C3D_RenderTarget* sTargets[2] = { NULL, NULL };
static C3D_RenderTarget* sTargetTopRight = NULL;   // right eye of the top screen
static C3D_Mtx          sProjection[2];

// Logical canvas per screen (see SCREEN_WIDTH in JTypes.h).
int g3DSScreenWidth  = SCREEN_TOP_WIDTH;
int g3DSScreenHeight = SCREEN_TOP_HEIGHT;

static const int sCanvasW[2] = { SCREEN_TOP_WIDTH,  SCREEN_BOTTOM_WIDTH  };
static const int sCanvasH[2] = { SCREEN_TOP_HEIGHT, SCREEN_BOTTOM_HEIGHT };
static const int sPanelW[2]  = { 400, 320 };
static const int sPanelH[2]  = { 240, 240 };

// Top screen: by default the 480x272 PSP canvas is scaled uniformly (x0.833)
// so proportions are kept, leaving ~7 px black bars above and below.
// Build with -DCSPSP_STRETCH_TOP to fill the whole panel instead
// (slightly squashed horizontally, no bars).
#ifdef CSPSP_STRETCH_TOP
static const float sTopExtraY = 0.0f;
#else
static const float sTopExtraY = ((float)SCREEN_TOP_WIDTH * 240.0f / 400.0f - (float)SCREEN_TOP_HEIGHT) * 0.5f;
#endif
static int              sCurrentScreen = -1;

static SpriteVertex*    sVertices = NULL;
static int              sVertexCount = 0;      // vertices written this frame
static int              sBatchStart = 0;       // first vertex of the pending batch

static C3D_Tex*         sBoundTex = NULL;      // texture of the pending batch (NULL = untextured)
static bool             sTexEnvTextured = false;
static bool             sTexEnvValid = false;

static GPU_BLENDFACTOR  sBlendSrc = GPU_SRC_ALPHA;
static GPU_BLENDFACTOR  sBlendDst = GPU_ONE_MINUS_SRC_ALPHA;

static bool             sScissorOn = false;
static int              sScissor[4];

// GPU state actually applied (what the current batch will be drawn with);
// recorded with each top-screen draw call so the right eye can replay it.
static GPU_BLENDFACTOR  sAppliedSrc = GPU_SRC_ALPHA;
static GPU_BLENDFACTOR  sAppliedDst = GPU_ONE_MINUS_SRC_ALPHA;
static bool             sAppliedScissorOn = false;
static u32              sAppliedScissor[4];

//////////////////////////////////////////////////////////////////////////
// Stereoscopic 3D
//////////////////////////////////////////////////////////////////////////

// Canvas units per depth unit: depth is in top-panel pixels, the top canvas
// is 480 units wide on a 400 pixel panel.
#define STEREO_CANVAS_PER_PIXEL   ((float)SCREEN_TOP_WIDTH / 400.0f)

static float            sDepth = 0.0f;         // depth of new vertices
static float            sStereoSlider = 0.0f;  // 3D slider this frame (0..1)
static bool             sStereoFrame = false;  // drawing both eyes this frame
static bool             sRecording = false;    // recording top-screen draw calls

struct DrawCmd
{
    int start, count;
    C3D_Tex* tex;
    GPU_BLENDFACTOR src, dst;
    bool scissorOn;
    u32 scissor[4];
};
static std::vector<DrawCmd> sDrawCmds;

static void SetEyeOffset(float offset)
{
    C3D_FVUnifSet(GPU_VERTEX_SHADER, sEyeLoc, offset, 0.0f, 0.0f, 0.0f);
}

// Simple 2D affine "modelview" for Translate/Scale/RotateZ/Push/PopMatrix.
struct Affine { float a, b, c, d, tx, ty; };
static Affine           sMatrix = { 1, 0, 0, 1, 0, 0 };
static bool             sMatrixIdentity = true;
#define MATRIX_STACK    16
static Affine           sMatrixStack[MATRIX_STACK];
static int              sMatrixDepth = 0;

static int              sNextTexId = 1;

// Textures can only be freed once the GPU is done with every frame that may
// reference them; deletions are deferred until the next C3D_FrameBegin.
static std::vector<C3D_Tex*> sPendingDeletes;
static bool             sInFrame = false;

static void FreeTextureNow(C3D_Tex* tex)
{
    C3D_TexDelete(tex);
    free(tex);
}

static void FlushPendingDeletes()
{
    for (size_t i = 0; i < sPendingDeletes.size(); ++i)
        FreeTextureNow(sPendingDeletes[i]);
    sPendingDeletes.clear();
}

static void DeferTextureDelete(C3D_Tex* tex)
{
    sPendingDeletes.push_back(tex);
}

//////////////////////////////////////////////////////////////////////////

static inline void UpdateIdentityFlag()
{
    sMatrixIdentity = (sMatrix.a == 1.0f && sMatrix.b == 0.0f && sMatrix.c == 0.0f &&
                       sMatrix.d == 1.0f && sMatrix.tx == 0.0f && sMatrix.ty == 0.0f);
}

static void ApplyTexEnv(bool textured)
{
    if (sTexEnvValid && sTexEnvTextured == textured)
        return;

    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    if (textured)
    {
        C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    }
    else
    {
        C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    }
    sTexEnvTextured = textured;
    sTexEnvValid = true;
}

// Issue a draw call for everything appended since the last flush.
static void FlushBatch()
{
    int count = sVertexCount - sBatchStart;
    if (count <= 0)
        return;

    if (sBoundTex)
        C3D_TexBind(0, sBoundTex);
    ApplyTexEnv(sBoundTex != NULL);

    C3D_DrawArrays(GPU_TRIANGLES, sBatchStart, count);

    if (sRecording)
    {
        DrawCmd cmd;
        cmd.start = sBatchStart;
        cmd.count = count;
        cmd.tex = sBoundTex;
        cmd.src = sAppliedSrc;
        cmd.dst = sAppliedDst;
        cmd.scissorOn = sAppliedScissorOn;
        memcpy(cmd.scissor, sAppliedScissor, sizeof(cmd.scissor));
        sDrawCmds.push_back(cmd);
    }

    sBatchStart = sVertexCount;
}

static void SetGPUBlend(GPU_BLENDFACTOR src, GPU_BLENDFACTOR dst)
{
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, src, dst, src, dst);
    sAppliedSrc = src;
    sAppliedDst = dst;
}

static void SetGPUScissor(bool on, u32 left, u32 top, u32 right, u32 bottom)
{
    if (on)
        C3D_SetScissor(GPU_SCISSOR_NORMAL, left, top, right, bottom);
    else
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    sAppliedScissorOn = on;
    sAppliedScissor[0] = left; sAppliedScissor[1] = top;
    sAppliedScissor[2] = right; sAppliedScissor[3] = bottom;
}

static inline void SetBatchTexture(C3D_Tex* tex)
{
    if (tex != sBoundTex)
    {
        FlushBatch();
        sBoundTex = tex;
    }
}

// Reserve n vertices in the frame buffer. Returns NULL when the buffer is full
// (the primitive is dropped rather than corrupting memory).
static inline SpriteVertex* AllocVerts(int n)
{
    if (sVertices == NULL || sVertexCount + n > MAX_VERTICES)
        return NULL;
    SpriteVertex* v = &sVertices[sVertexCount];
    sVertexCount += n;
    return v;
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

static inline void PutVert(SpriteVertex* v, float x, float y, float u, float t, u32 color)
{
    TransformPoint(x, y);
    v->x = x;
    v->y = y;
    v->u = u;
    v->v = t;
    v->color = color;
    v->depth = sDepth;
}

// Untextured solid triangle.
static inline void PushTri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c0, u32 c1, u32 c2)
{
    SetBatchTexture(NULL);
    SpriteVertex* v = AllocVerts(3);
    if (!v) return;
    PutVert(&v[0], x0, y0, 0, 0, c0);
    PutVert(&v[1], x1, y1, 0, 0, c1);
    PutVert(&v[2], x2, y2, 0, 0, c2);
}

// Generic quad, corners given clockwise starting top-left: 0=TL 1=TR 2=BR 3=BL
static inline void PushQuad(C3D_Tex* tex,
                            const float* px, const float* py,
                            const float* pu, const float* pv,
                            const u32* col)
{
    SetBatchTexture(tex);
    SpriteVertex* v = AllocVerts(6);
    if (!v) return;
    PutVert(&v[0], px[0], py[0], pu[0], pv[0], col[0]);
    PutVert(&v[1], px[3], py[3], pu[3], pv[3], col[3]);
    PutVert(&v[2], px[1], py[1], pu[1], pv[1], col[1]);
    PutVert(&v[3], px[1], py[1], pu[1], pv[1], col[1]);
    PutVert(&v[4], px[3], py[3], pu[3], pv[3], col[3]);
    PutVert(&v[5], px[2], py[2], pu[2], pv[2], col[2]);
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
        // degenerate: a dot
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
    if (!sScissorOn || sCurrentScreen < 0)
    {
        SetGPUScissor(false, 0, 0, 0, 0);
        return;
    }
    int scr = sCurrentScreen;
    // logical canvas -> physical panel pixels
    float sx = (float)sPanelW[scr] / (float)sCanvasW[scr];
    float sy, oy = 0.0f;
    if (scr == 0)
    {
        sy = (float)sPanelH[0] / ((float)sCanvasH[0] + 2.0f * sTopExtraY);
        oy = sTopExtraY * sy;
    }
    else
        sy = (float)sPanelH[scr] / (float)sCanvasH[scr];

    int left   = (int)(sScissor[0] * sx);
    int top    = (int)(sScissor[1] * sy + oy);
    int right  = (int)((sScissor[0] + sScissor[2]) * sx + 0.999f);
    int bottom = (int)((sScissor[1] + sScissor[3]) * sy + oy + 0.999f);
    int pw = sPanelW[scr], ph = sPanelH[scr];
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > pw) right = pw;
    if (bottom > ph) bottom = ph;
    // Panel (top-left origin) -> rotated framebuffer coordinates.
    SetGPUScissor(true, ph - bottom, pw - right, ph - top, pw - left);
}

static void ApplyBlend()
{
    SetGPUBlend(sBlendSrc, sBlendDst);
}

// Set up the fixed GPU state used by every batch. citro3d keeps this across
// frames, but other code (or a render target switch) may not, so we re-apply
// it once per screen - it is cheap.
static void ApplyBaseState()
{
    C3D_BindProgram(&sShader);

    C3D_AttrInfo* attr = C3D_GetAttrInfo();
    AttrInfo_Init(attr);
    AttrInfo_AddLoader(attr, 0, GPU_FLOAT, 2);             // position
    AttrInfo_AddLoader(attr, 1, GPU_FLOAT, 2);             // texcoord
    AttrInfo_AddLoader(attr, 2, GPU_UNSIGNED_BYTE, 4);     // color
    AttrInfo_AddLoader(attr, 3, GPU_FLOAT, 1);             // depth

    C3D_BufInfo* buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf, sVertices, sizeof(SpriteVertex), 4, 0x3210);

    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaTest(true, GPU_GREATER, 0);    // skip fully transparent texels
    ApplyBlend();

    for (int i = 1; i < 6; ++i)
    {
        C3D_TexEnv* env = C3D_GetTexEnv(i);
        C3D_TexEnvInit(env);
    }
    sTexEnvValid = false;
}


//////////////////////////////////////////////////////////////////////////
// Texture helpers
//////////////////////////////////////////////////////////////////////////

static inline u32 MortonOffset(u32 x, u32 y)
{
    // interleave the 3 low bits of x and y (x in even bits)
    u32 i = (x & 7) | ((y & 7) << 8);
    i = (i ^ (i << 2)) & 0x1313;
    i = (i ^ (i << 1)) & 0x1515;
    return (i & 0xFF) | ((i >> 7) & 0xFF);
}

// Write a w*h block of pixels at (dx,dy) into a tiled RGBA8 texture.
// srcIsARGB: source u32 is JGE PIXEL_TYPE ARGB (0xAARRGGBB).
// otherwise: source bytes are R,G,B,A (decoded images).
static void SwizzleInto(C3D_Tex* tex, int dx, int dy, int w, int h, const u32* src, int srcStride, bool srcIsARGB)
{
    u32* dst = (u32*)tex->data;
    int texW = tex->width;
    for (int y = 0; y < h; ++y)
    {
        int ty = dy + y;
        if (ty < 0 || ty >= tex->height) continue;
        const u32* row = src + y * srcStride;
        u32 tileRow = (u32)(ty >> 3) * (u32)(texW >> 3);
        for (int x = 0; x < w; ++x)
        {
            int tx = dx + x;
            if (tx < 0 || tx >= texW) continue;
            u32 p = row[x];
            u32 out;
            if (srcIsARGB)
                out = (p << 8) | (p >> 24);                 // 0xRRGGBBAA
            else
                out = __builtin_bswap32(p);                 // bytes RGBA -> 0xRRGGBBAA
            u32 offset = ((tileRow + (tx >> 3)) << 6) + MortonOffset(tx, ty);
            dst[offset] = out;
        }
    }
}

static int NextPow2(int v)
{
    int p = 8;                  // PICA200 minimum texture size
    while (p < v) p <<= 1;
    return p;
}

static C3D_Tex* CreateGPUTexture(int texW, int texH, bool linear)
{
    if (texW > 1024 || texH > 1024)
        return NULL;
    C3D_Tex* tex = (C3D_Tex*)malloc(sizeof(C3D_Tex));
    if (!tex) return NULL;
    if (!C3D_TexInit(tex, texW, texH, GPU_RGBA8))
    {
        free(tex);
        return NULL;
    }
    memset(tex->data, 0, tex->size);
    GPU_TEXTURE_FILTER_PARAM f = linear ? GPU_LINEAR : GPU_NEAREST;
    C3D_TexSetFilter(tex, f, f);
    C3D_TexSetWrap(tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    return tex;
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
    C3D_Tex* tex = (C3D_Tex*)mTex3DS;
    if (tex)
    {
        // The GPU may still be reading this texture for the frame in flight.
        if (sBoundTex == tex)
        {
            FlushBatch();
            sBoundTex = NULL;
        }
        DeferTextureDelete(tex);
    }
    mTex3DS = NULL;
}

void JTexture::UpdateBits(int x, int y, int width, int height, PIXEL_TYPE* bits)
{
    C3D_Tex* tex = (C3D_Tex*)mTex3DS;
    if (!tex || !bits) return;
    if (sBoundTex == tex)
        FlushBatch();
    SwizzleInto(tex, x, y, width, height, (const u32*)bits, width, true);
    C3D_TexFlush(tex);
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

    // citro3d itself is initialised in main() (C3D_Init).
    sShaderDVLB = DVLB_ParseFile((u32*)sprite_shbin, sprite_shbin_size);
    shaderProgramInit(&sShader);
    shaderProgramSetVsh(&sShader, &sShaderDVLB->DVLE[0]);
    sProjLoc = shaderInstanceGetUniformLocation(sShader.vertexShader, "projection");
    sEyeLoc = shaderInstanceGetUniformLocation(sShader.vertexShader, "eye");

    sVertices = (SpriteVertex*)linearAlloc(sizeof(SpriteVertex) * MAX_VERTICES);

    sTargets[0] = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1);
    C3D_RenderTargetSetOutput(sTargets[0], GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
    sTargetTopRight = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1);
    C3D_RenderTargetSetOutput(sTargetTopRight, GFX_TOP, GFX_RIGHT, DISPLAY_TRANSFER_FLAGS);
    sTargets[1] = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, -1);
    C3D_RenderTargetSetOutput(sTargets[1], GFX_BOTTOM, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);

    // Top: 480x272 PSP canvas (top-left origin) scaled onto the 400x240 panel,
    // with sTopExtraY logical units of letterbox above and below.
    Mtx_OrthoTilt(&sProjection[0], 0.0f, (float)SCREEN_TOP_WIDTH,
                  (float)SCREEN_TOP_HEIGHT + sTopExtraY, -sTopExtraY, 0.0f, 1.0f, true);
    // Bottom: 320x240 canvas, 1:1 with the panel.
    Mtx_OrthoTilt(&sProjection[1], 0.0f, (float)SCREEN_BOTTOM_WIDTH,
                  (float)SCREEN_BOTTOM_HEIGHT, 0.0f, 0.0f, 1.0f, true);
}

void JRenderer::DestroyRenderer()
{
    FlushPendingDeletes();
    for (int i = 0; i < 2; ++i)
    {
        if (sTargets[i]) C3D_RenderTargetDelete(sTargets[i]);
        sTargets[i] = NULL;
    }
    if (sTargetTopRight) C3D_RenderTargetDelete(sTargetTopRight);
    sTargetTopRight = NULL;
    if (sVertices) linearFree(sVertices);
    sVertices = NULL;
    shaderProgramFree(&sShader);
    if (sShaderDVLB) DVLB_Free(sShaderDVLB);
    sShaderDVLB = NULL;
}

void JRenderer::BeginFrame()
{
    C3D_FrameBegin(mVsync ? C3D_FRAME_SYNCDRAW : 0);
    sInFrame = true;
    // GPU finished the previous frame -> the vertex buffer can be reused and
    // textures released since then can be freed.
    FlushPendingDeletes();
    sVertexCount = 0;
    sBatchStart = 0;
    sBoundTex = NULL;
    sCurrentScreen = -1;

    // Stereo only when the 3D slider is up; otherwise the system shows the
    // left image to both eyes and the right eye costs nothing.
    sStereoSlider = osGet3DSliderState();
    sStereoFrame = gfxIs3D() && sStereoSlider > 0.0f && sTargetTopRight != NULL;
    sDrawCmds.clear();
    sRecording = false;
}

// Cover whatever the game drew outside the 480x272 canvas (tiles overhang it).
static void DrawLetterbox()
{
    if (sTopExtraY <= 0.0f)
        return;
    FlushBatch();
    bool savedScissor = sScissorOn;
    sScissorOn = false;
    ApplyScissor();
    SetGPUBlend(GPU_ONE, GPU_ZERO);
    sMatrixIdentity = true;
    float savedDepth = sDepth;
    sDepth = 0.0f;
    float w = (float)SCREEN_TOP_WIDTH;
    float h = (float)SCREEN_TOP_HEIGHT;
    float e = sTopExtraY + 1.0f;
    float px0[4] = { 0, w, w, 0 }, py0[4] = { -e, -e, 0, 0 };
    float px1[4] = { 0, w, w, 0 }, py1[4] = { h, h, h + e, h + e };
    u32 c[4] = { 0xFF000000, 0xFF000000, 0xFF000000, 0xFF000000 };
    PushSolidQuad(px0, py0, c);
    PushSolidQuad(px1, py1, c);
    FlushBatch();
    ApplyBlend();
    sScissorOn = savedScissor;
    sDepth = savedDepth;
}

// Finish the top screen: letterbox, then the right eye by replaying the
// recorded draw calls with the opposite parallax.
static void FinishTopScreen()
{
    FlushBatch();
    DrawLetterbox();
    sRecording = false;
    if (!sStereoFrame || sDrawCmds.empty())
        return;

    C3D_RenderTargetClear(sTargetTopRight, C3D_CLEAR_ALL, 0x000000FF, 0);
    C3D_FrameDrawOn(sTargetTopRight);
    ApplyBaseState();
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, sProjLoc, &sProjection[0]);
    SetEyeOffset(-sStereoSlider * STEREO_CANVAS_PER_PIXEL);

    for (size_t i = 0; i < sDrawCmds.size(); ++i)
    {
        const DrawCmd& cmd = sDrawCmds[i];
        if (i == 0 || cmd.src != sAppliedSrc || cmd.dst != sAppliedDst)
            SetGPUBlend(cmd.src, cmd.dst);
        if (i == 0 || cmd.scissorOn != sAppliedScissorOn ||
            memcmp(cmd.scissor, sAppliedScissor, sizeof(cmd.scissor)) != 0)
            SetGPUScissor(cmd.scissorOn, cmd.scissor[0], cmd.scissor[1], cmd.scissor[2], cmd.scissor[3]);
        if (cmd.tex)
            C3D_TexBind(0, cmd.tex);
        ApplyTexEnv(cmd.tex != NULL);
        C3D_DrawArrays(GPU_TRIANGLES, cmd.start, cmd.count);
    }
    sDrawCmds.clear();
    // The game's blend mode is re-applied by the next SelectScreen.
}

static void SetCanvas(int screen)
{
    g3DSScreenWidth  = sCanvasW[screen];
    g3DSScreenHeight = sCanvasH[screen];
}

void JRenderer::SelectScreen(int screen)
{
    FlushBatch();
    if (sCurrentScreen == 0)
        FinishTopScreen();
    sCurrentScreen = screen;
    SetCanvas(screen);

    C3D_RenderTargetClear(sTargets[screen], C3D_CLEAR_ALL, 0x000000FF, 0);
    C3D_FrameDrawOn(sTargets[screen]);
    ApplyBaseState();
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, sProjLoc, &sProjection[screen]);
    ApplyScissor();

    // Top screen: left eye now, right eye replayed in FinishTopScreen().
    sDepth = 0.0f;
    bool stereo = (screen == 0 && sStereoFrame);
    SetEyeOffset(stereo ? sStereoSlider * STEREO_CANVAS_PER_PIXEL : 0.0f);
    sRecording = stereo;

    sMatrix.a = 1; sMatrix.b = 0; sMatrix.c = 0; sMatrix.d = 1; sMatrix.tx = 0; sMatrix.ty = 0;
    sMatrixIdentity = true;
    sMatrixDepth = 0;
}

void JRenderer::EndFrame()
{
    FlushBatch();
    if (sCurrentScreen == 0)
        FinishTopScreen();
    C3D_FrameEnd(0);
    sInFrame = false;
    sCurrentScreen = -1;
    // Game logic (camera, culling, input) runs against the top screen canvas.
    SetCanvas(0);
}

void JRenderer::SetDepth(float depth)
{
    sDepth = depth;
}

float JRenderer::GetDepth()
{
    return sDepth;
}

float JRenderer::GetGPUDrawTime()
{
    return C3D_GetDrawingTime();
}

float JRenderer::GetCPUProcessTime()
{
    return C3D_GetProcessingTime();
}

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
    C3D_Tex* t = (C3D_Tex*)tex->mTex3DS;
    if (!t) return;

    if (mCurrentTextureFilter != TEX_FILTER_NONE && tex->mFilter != mCurrentTextureFilter)
    {
        if (sBoundTex == t)
            FlushBatch();
        GPU_TEXTURE_FILTER_PARAM f = (mCurrentTextureFilter == TEX_FILTER_LINEAR) ? GPU_LINEAR : GPU_NEAREST;
        C3D_TexSetFilter(t, f, f);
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

// Texture coordinate t: the PICA200 samples t=1 at the start of texture
// memory, where we store the first image row.
#define TEX_T(v)    (1.0f - (v))

// The top screen scales the 480x272 canvas down to 400x240, so bilinear
// filtering samples between texels at quad edges and pulls in pixels from the
// neighbouring cell of the atlas (seams/lines between map tiles). Pulling the
// UVs half a texel inwards keeps every sample inside the quad's own rect.
static inline void InsetUV(const JQuad* quad, float& u0, float& v0, float& u1, float& v1)
{
    float hu = 0.5f / (float)quad->mTex->mTexWidth;
    float hv = 0.5f / (float)quad->mTex->mTexHeight;
    if (quad->mWidth > 1.0f)  { u0 += hu; u1 -= hu; }
    if (quad->mHeight > 1.0f) { v0 += hv; v1 -= hv; }
}

void JRenderer::RenderQuad(JQuad* quad, float xo, float yo, float angle, float xScale, float yScale)
{
    C3D_Tex* tex = (C3D_Tex*)quad->mTex->mTex3DS;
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
    float pv[4] = { TEX_T(v0), TEX_T(v0), TEX_T(v1), TEX_T(v1) };

    // JQuad colours follow the PSP convention: 0=TL 1=BL 2=TR 3=BR
    u32 col[4] = { quad->mColor[0].color, quad->mColor[2].color, quad->mColor[3].color, quad->mColor[1].color };

    BindTexture(quad->mTex);
    PushQuad(tex, px, py, pu, pv, col);
}


void JRenderer::RenderQuad(JQuad* quad, VertexColor* pt)
{
    C3D_Tex* tex = (C3D_Tex*)quad->mTex->mTex3DS;
    if (!tex) return;

    // PSP mapping: pt[3]=TL, pt[0]=BL, pt[2]=TR, pt[1]=BR
    float px[4] = { pt[3].x, pt[2].x, pt[1].x, pt[0].x };
    float py[4] = { pt[3].y, pt[2].y, pt[1].y, pt[0].y };
    u32 col[4]  = { pt[3].color, pt[2].color, pt[1].color, pt[0].color };

    float u0 = quad->mTX0, u1 = quad->mTX1;
    float v0 = quad->mTY0, v1 = quad->mTY1;
    InsetUV(quad, u0, v0, u1, v1);
    float pu[4] = { u0, u1, u1, u0 };
    float pv[4] = { TEX_T(v0), TEX_T(v0), TEX_T(v1), TEX_T(v1) };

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

void JRenderer::LoadJPG(TextureInfo &textureInfo, const char *filename, int mode)
{
    DecodeImage(filename, textureInfo.mBits, textureInfo.mWidth, textureInfo.mHeight,
                textureInfo.mTexWidth, textureInfo.mTexHeight);
}

void JRenderer::LoadPNG(TextureInfo &textureInfo, const char *filename, int mode)
{
    DecodeImage(filename, textureInfo.mBits, textureInfo.mWidth, textureInfo.mHeight,
                textureInfo.mTexWidth, textureInfo.mTexHeight);
}

void JRenderer::LoadGIF(TextureInfo &textureInfo, const char *filename, int mode)
{
    DecodeImage(filename, textureInfo.mBits, textureInfo.mWidth, textureInfo.mHeight,
                textureInfo.mTexWidth, textureInfo.mTexHeight);
}

int JRenderer::image_readgif(void * handle, TextureInfo &textureInfo, DWORD * bgcolor, InputFunc readFunc,int mode)
{
    return 1;   // unused on 3DS (stb_image handles GIF)
}


JTexture* JRenderer::LoadTexture(const char* filename, int mode)
{
    TextureInfo textureInfo;
    textureInfo.mBits = NULL;

    DecodeImage(filename, textureInfo.mBits, textureInfo.mWidth, textureInfo.mHeight,
                textureInfo.mTexWidth, textureInfo.mTexHeight);

    if (textureInfo.mBits == NULL)
        return NULL;

    if (mImageFilter != NULL)
        mImageFilter->ProcessImage((PIXEL_TYPE*)textureInfo.mBits, textureInfo.mWidth, textureInfo.mHeight);

    C3D_Tex* gpuTex = CreateGPUTexture(textureInfo.mTexWidth, textureInfo.mTexHeight, true);
    if (!gpuTex)
    {
        free(textureInfo.mBits);
        return NULL;
    }

    SwizzleInto(gpuTex, 0, 0, textureInfo.mWidth, textureInfo.mHeight,
                (const u32*)textureInfo.mBits, textureInfo.mTexWidth, false);
    C3D_TexFlush(gpuTex);
    free(textureInfo.mBits);

    JTexture *tex = new JTexture();
    tex->mFilter = TEX_FILTER_LINEAR;
    tex->mWidth = textureInfo.mWidth;
    tex->mHeight = textureInfo.mHeight;
    tex->mTexWidth = textureInfo.mTexWidth;
    tex->mTexHeight = textureInfo.mTexHeight;
    tex->mTexId = sNextTexId++;
    tex->mTex3DS = gpuTex;
    return tex;
}


JTexture* JRenderer::CreateTexture(int width, int height, int mode)
{
    int tw = NextPow2(width);
    int th = NextPow2(height);
    C3D_Tex* gpuTex = CreateGPUTexture(tw, th, true);
    if (!gpuTex)
        return NULL;
    C3D_TexFlush(gpuTex);

    JTexture *tex = new JTexture();
    tex->mFilter = TEX_FILTER_LINEAR;
    tex->mWidth = width;
    tex->mHeight = height;
    tex->mTexWidth = tw;
    tex->mTexHeight = th;
    tex->mTexId = sNextTexId++;
    tex->mTex3DS = gpuTex;
    return tex;
}


void JRenderer::EnableVSync(bool flag)
{
    mVsync = flag;
}


void JRenderer::ClearScreen(PIXEL_TYPE color)
{
    // Opaque fill that ignores blending, like a real clear.
    FlushBatch();
    SetGPUBlend(GPU_ONE, GPU_ZERO);
    bool saved = sMatrixIdentity;
    float savedDepth = sDepth;
    sMatrixIdentity = true;
    sDepth = 0.0f;      // a clear covers the whole screen in both eyes
    FillRect(0.0f, 0.0f, SCREEN_WIDTH_F, SCREEN_HEIGHT_F, color);
    sMatrixIdentity = saved;
    sDepth = savedDepth;
    FlushBatch();
    ApplyBlend();
}


void JRenderer::SetTexBlend(int src, int dest)
{
    if (src != mCurrTexBlendSrc || dest != mCurrTexBlendDest)
    {
        FlushBatch();
        mCurrTexBlendSrc = src;
        mCurrTexBlendDest = dest;
        sBlendSrc = (GPU_BLENDFACTOR)src;
        sBlendDst = (GPU_BLENDFACTOR)dest;
        ApplyBlend();
    }
}


void JRenderer::SetTexBlendSrc(int src)
{
    SetTexBlend(src, mCurrTexBlendDest);
}


void JRenderer::SetTexBlendDest(int dest)
{
    SetTexBlend(mCurrTexBlendSrc, dest);
}


void JRenderer::ResetPrivateVRAM()
{
}


void JRenderer::Enable2D()
{
    mCurrentRenderMode = MODE_2D;
}


void JRenderer::Enable3D()
{
    // CSPSP is 2D only; 3D mode is not supported by this backend.
}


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


void JRenderer::RotateX(float angle)
{
}


void JRenderer::RotateY(float angle)
{
}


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
    C3D_Tex* tex = texture ? (C3D_Tex*)texture->mTex3DS : NULL;
    if (texture) BindTexture(texture);
    else SetBatchTexture(NULL);

    int index = start * 3;
    for (int i = 0; i < count; ++i)
    {
        SpriteVertex* v = AllocVerts(3);
        if (!v) return;
        for (int k = 0; k < 3; ++k, ++index)
            PutVert(&v[k], vertices[index].x, vertices[index].y, vertices[index].u,
                    TEX_T(vertices[index].v), 0xFFFFFFFF);
    }
    (void)tex;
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


// Circles use fewer segments than the PSP version (180) - at these radii 40
// segments are visually identical and much cheaper.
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
    // Matches the PSP layout: (x,y,w,h) is the inner rectangle, the rounded
    // border extends `radius` outside it.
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
    // inner body + 4 side bands + 4 corner fans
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

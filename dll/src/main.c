// TargetEffect.dll - a ring projected on the ground under the selected target.
//
// Loaded by l2.exe through its import table (tools/add_import.py). Settings: system/TargetEffect.ini, read
// again every second. Client only: nothing changes on the server, nothing changes in the interface.
//
// Interfaces that show this effect do it in UnrealScript (TargetStatusWnd spawns an Emitter, target_region_decal):
// it spawns an Engine.DynamicProjector pointing down (pitch -16400) on the target, with the ring texture
// (fx_m_t7183), and every tick moves it to the target, turns it a little (yaw) and makes it breathe (DrawScale
// between CollisionRadius / 80 and that + 0.02). Here the same projector is driven natively, with no package and
// no interface change:
//
// - Target: UGameEngine::OnMyTargetSelected(User*, ...) (MyTargetSelected) gives the target; its id is
//   pawn +0x60 (User +0x204 = pawn). UGameEngine::OnTargetUnselected(User*, ...) of our own character clears
//   it. Every tick the pawn is looked up again with UNetworkHandler::GetUser(id): a target that left the
//   client has no pawn and the effect goes away.
// - Own character: UInteractionMaster::MasterProcessPostRender(UCanvas*): canvas +0xa4 viewport, +0x3c player
//   controller, +0x3bc pawn.
// - Class: Engine.DynamicProjector is loaded on demand (StaticLoadClass) when no actor of the map uses it, and
//   put in the root set (AddToRoot): else the garbage collector frees it on the next map change.
// - Projector: after ULevel::Tick of the target's level, ULevel::SpawnActor(Engine.DynamicProjector), the
//   properties of target_region_decal with UObject::ParseParms, then every tick ULevel::FarMoveActor to the
//   target, Rotation (+0x1c8) written, DrawScale and ProjTexture written at the offsets of their UProperty, and
//   AProjector::Detach / Attach so that it is drawn where the target is in this very frame.
//   ULevel::DestroyActor when there is no target any more.
// - Property offsets: UObject::StaticFindObject(UProperty, class, name) and UProperty +0x54 (Offset, as
//   UObject::ParseParms reads it); checked against Location (+0x1bc) and Rotation (+0x1c8).
// - Diagnosis (Log=1): the first faults of the game are logged with their module, registers and stack.
// - The projector is checked before each use: it is still in UObject::GObjObjects at its index (UObject +0x04),
//   still a DynamicProjector (UObject +0x24) and not pending kill (a level that goes away takes it along).
//
// Texture: the ring (skin/target_ring.png, built into the DLL with #embed) or an image of the system
// folder (Image= in the ini), read with GDI+. Color recolors it: the hue of every pixel becomes the color's,
// brightness and whiteness are kept (Color is R,G,B in the ini). Opacity scales the alpha. Made as in
// RankIcons.dll / PlayerFace.dll: StaticConstructObject(UTexture, TransientPackage), Format (+0x578) RGBA8,
// UTexture::Init, pixels in mip 0, ParseParms (clamped U and V, as target_region_decal sets them), AddToRoot.
// Made again when Color, Opacity or Image change.
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "MinHook.h"

#define THISCALL __attribute__((thiscall))

#define OBJ_INDEX       0x04
#define OBJ_CLASS       0x24
#define PROP_OFFSET     0x54
#define ACTOR_LOCATION  0x1bc
#define ACTOR_ROTATION  0x1c8
#define USER_PAWN       0x204
#define PAWN_USERID     0x60
#define CANVAS_VIEWPORT 0xa4
#define VP_ACTOR        0x3c
#define PC_PAWN         0x3bc

#define TEX_FORMAT 0x578
#define TEX_MIPS   0x5f0
#define MIP_DATA   0x1c
#define MIP_SIZE   0x20
#define TEXF_RGBA8 5

#define PROJ_PITCH   (-16400)          // pointing down, as target_region_decal
#define DEFAULT_SIZE 80.0f             // target_region_decal: DrawScale = CollisionRadius / 80 (512 pixel texture)

typedef struct { float x, y, z; } FVec;
typedef struct { int pitch, yaw, roll; } FRot;
typedef struct { void** data; int num, max; } TArr;

typedef void* (__cdecl *StaticClassFn)(void);
typedef void* (__cdecl *TransientFn)(void);
typedef void* (__cdecl *ConstructFn)(void* cls, void* outer, int name, uint32_t flags, void* tmpl, void* err, void* subRoot);
typedef void* (__cdecl *FindObjectFn)(void* cls, void* outer, const wchar_t* name, int exact);
typedef void* (__cdecl *LoadClassFn)(void* base, void* outer, const wchar_t* name, const wchar_t* file, uint32_t flags, void* map);
typedef void  (THISCALL *TexInitFn)(void* tex, int w, int h);
typedef void  (THISCALL *ParseParmsFn)(void* obj, const wchar_t* parms);
typedef void  (THISCALL *VoidFn)(void* obj);
typedef int   (THISCALL *IntFn)(void* obj);
typedef void* (THISCALL *PtrFn)(void* obj);
typedef void  (THISCALL *DetachFn)(void* proj, int force);
typedef void* (THISCALL *SpawnActorFn)(void* level, void* cls, int name, FVec loc, FRot rot, void* tmpl,
                                       int noCollisionFail, int remoteOwned, void* owner, void* instigator);
typedef int   (THISCALL *DestroyActorFn)(void* level, void* actor, int netForce);
typedef int   (THISCALL *FarMoveFn)(void* level, void* actor, FVec dest, int test, int noCheck, int attachedMove);
typedef void* (THISCALL *GetUserFn)(void* handler, int id);
typedef void  (THISCALL *LevelTickFn)(void* level, int tickType, float delta);
typedef void  (THISCALL *PostRenderFn)(void* master, void* canvas);
typedef int   (THISCALL *MyTargetFn)(void* engine, void* user, int a2, void* item, void* object, int a5);
typedef int   (THISCALL *UnselectFn)(void* engine, void* user, FVec loc, int a3);

static StaticClassFn pTexClass, pPropClass, pActorClass, pProjectorClass, pClassClass;
typedef const wchar_t* (THISCALL *NameFn)(void* obj);
static NameFn pObjName;
static TransientFn pTransient;
static ConstructFn pConstruct;
static FindObjectFn pFindObject;
static LoadClassFn pLoadClass;
static TexInitFn pTexInit;
static ParseParmsFn pParseParms;
static VoidFn pAddToRoot, pRemoveFromRoot, pAttach;
static IntFn pIsPendingKill;
static PtrFn pGetLevel, pGetDefaultActor;
typedef int (THISCALL *IsChildOfFn)(void* cls, void* parent);
static IsChildOfFn pIsChildOf;
static DetachFn pDetach;
static SpawnActorFn pSpawnActor;
static DestroyActorFn pDestroyActor;
static FarMoveFn pFarMove;
static GetUserFn pGetUser;
static TArr* pObjects;
static void** pGError;
static LevelTickFn pOrigLevelTick;
static PostRenderFn pOrigPostRender;
static MyTargetFn pOrigMyTarget;
static UnselectFn pOrigUnselect;

static char g_dir[MAX_PATH], g_ini[MAX_PATH];
static CRITICAL_SECTION g_logLock;

// Game thread only.
static void* g_projClass;              // Engine.DynamicProjector
static int g_offRadius, g_offScale, g_offProjTex;
static int g_ready;                    // classes and offsets found
static void* g_myPawn;                 // own character, from the last frame
static int g_myId;
static int g_targetId;                 // 0 = no target
static void* g_proj;                   // the projector, while there is a target
static void* g_tex;
static struct { uint32_t color; int opacity; char image[MAX_PATH]; int built; } g_texKey;
static float g_yaw, g_phase;
static DWORD g_lastIni;
static int g_busy, g_loggedTick, g_prepared;
static DWORD g_spawnFailedAt;

static struct
{
    int enabled, log, self;
    uint32_t color;                    // 0xFFRRGGBB; 0 = the colors of the image
    int opacity;                       // 0-100
    char image[MAX_PATH];              // empty = built-in ring
    float size;                        // multiplier of the default size
    float fixedRadius;                 // > 0: this radius instead of the target's collision radius
    float pulse;                       // percent of extra size at the top of the breath
    float pulsePeriod;                 // seconds of one breath
    float rotationSpeed;               // degrees per second
    float offsetZ;                     // added to the target's location
} cfg;

// ------------------------------------------------------------------ settings, log

static void Log(const char* fmt, ...)
{
    if (!cfg.log) return;
    char path[MAX_PATH], line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    snprintf(path, sizeof(path), "%sTargetEffect.log", g_dir);
    EnterCriticalSection(&g_logLock);
    FILE* f = fopen(path, "a");
    if (f)
    {
        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(f, "%02d:%02d:%02d.%03d %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, line);
        fclose(f);
    }
    LeaveCriticalSection(&g_logLock);
}

static int IniInt(const char* key, int def)
{
    char buf[32];
    GetPrivateProfileStringA("TargetEffect", key, "", buf, sizeof(buf), g_ini);
    if (!buf[0]) return def;
    return (int)strtoul(buf, NULL, 0);
}

static float IniFloat(const char* key, float def)
{
    char buf[32];
    GetPrivateProfileStringA("TargetEffect", key, "", buf, sizeof(buf), g_ini);
    if (!buf[0]) return def;
    return (float)strtod(buf, NULL);
}

// Color in RGB: "R,G,B" (0-255 each), or "#RRGGBB" / "0xRRGGBB". "original" = the colors of the image
// (returns 0). Anything else that can not be read: def.
static uint32_t IniColor(const char* key, uint32_t def)
{
    char buf[64];
    GetPrivateProfileStringA("TargetEffect", key, "", buf, sizeof(buf), g_ini);
    char* s = buf;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return def;
    if (!_strnicmp(s, "original", 8)) return 0;
    if (strchr(s, ','))
    {
        int c[3] = { 0, 0, 0 }, n = 0;
        for (char* t = strtok(s, ","); t && n < 3; t = strtok(NULL, ",")) c[n++] = atoi(t);
        if (n != 3) return def;
        for (int i = 0; i < 3; i++) c[i] = c[i] < 0 ? 0 : c[i] > 255 ? 255 : c[i];
        return 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | (uint32_t)c[2];
    }
    if (*s == '#') s++;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    char* end;
    uint32_t v = (uint32_t)strtoul(s, &end, 16);
    if (end - s != 6) return def;
    return 0xFF000000u | v;
}

static void LoadConfig(void)
{
    cfg.enabled       = IniInt("Enabled", 1);
    cfg.log           = IniInt("Log", 0);
    cfg.self          = IniInt("Self", 1);
    cfg.color         = IniColor("Color", 0xFFFFCF00u);   // 255,207,0: gold, the color of the built-in ring
    cfg.opacity       = IniInt("Opacity", 100);
    GetPrivateProfileStringA("TargetEffect", "Image", "", cfg.image, sizeof(cfg.image), g_ini);
    cfg.size          = IniFloat("Size", 1.0f);
    cfg.fixedRadius   = IniFloat("FixedRadius", 0.0f);
    cfg.pulse         = IniFloat("Pulse", 15.0f);
    cfg.pulsePeriod   = IniFloat("PulsePeriod", 4.0f);
    cfg.rotationSpeed = IniFloat("RotationSpeed", 6.6f);
    cfg.offsetZ       = IniFloat("OffsetZ", 0.0f);
    if (cfg.opacity < 0) cfg.opacity = 0;
    if (cfg.opacity > 100) cfg.opacity = 100;
    if (cfg.size < 0.05f) cfg.size = 0.05f;
    if (cfg.size > 20.0f) cfg.size = 20.0f;
    if (cfg.fixedRadius < 0.0f) cfg.fixedRadius = 0.0f;
    if (cfg.pulse < 0.0f) cfg.pulse = 0.0f;
    if (cfg.pulse > 200.0f) cfg.pulse = 200.0f;
    if (cfg.pulsePeriod < 0.1f) cfg.pulsePeriod = 0.1f;
}

static int Readable(const void* p, size_t n)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!p || !VirtualQuery(p, &mbi, sizeof(mbi))) return 0;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    return (const uint8_t*)p + n <= (const uint8_t*)mbi.BaseAddress + mbi.RegionSize;
}

// The object is still alive: in GObjObjects at its own index.
static int Alive(void* obj)
{
    if (!Readable(obj, OBJ_CLASS + 4) || !Readable(pObjects, sizeof(TArr))) return 0;
    int idx = *(int*)((uint8_t*)obj + OBJ_INDEX);
    if (idx < 0 || idx >= pObjects->num || !Readable(pObjects->data + idx, 4)) return 0;
    return pObjects->data[idx] == obj;
}

static int ActorAlive(void* actor)
{
    return Alive(actor) && !pIsPendingKill(actor);
}

// ------------------------------------------------------------------ texture

static const uint8_t kRingPng[] = {
#embed "../skin/target_ring.png"
};

typedef struct { UINT32 version; void* debugCallback; BOOL noBackgroundThread, noExternalCodecs; } GpStartupInput;
typedef struct { UINT width, height; INT stride, format; void* scan0; UINT_PTR reserved; } GpBitmapData;
typedef struct { INT x, y, width, height; } GpRect;
typedef int (WINAPI *GpStartupFn)(ULONG_PTR*, const GpStartupInput*, void*);
typedef int (WINAPI *GpFromFileFn)(const WCHAR*, void**);
typedef int (WINAPI *GpFromStreamFn)(void* stream, void**);
typedef void* (WINAPI *MemStreamFn)(const BYTE*, UINT);   // shlwapi SHCreateMemStream: an IStream
typedef int (WINAPI *GpSizeFn)(void*, UINT*);
typedef int (WINAPI *GpLockFn)(void*, const GpRect*, UINT, INT, GpBitmapData*);
typedef int (WINAPI *GpUnlockFn)(void*, GpBitmapData*);
typedef int (WINAPI *GpDisposeFn)(void*);
#define GP_FORMAT_32BPP_ARGB 0x26200a
#define GP_LOCK_READ 1

// Pixels of an image file in the system folder (name) or of the built-in ring (name NULL) as 0xAARRGGBB
// (straight alpha); free() them.
static uint32_t* LoadPixels(const char* name, int* w, int* h)
{
    static GpFromFileFn fromFile;
    static GpFromStreamFn fromStream;
    static MemStreamFn memStream;
    static GpSizeFn width, height;
    static GpLockFn lock;
    static GpUnlockFn unlock;
    static GpDisposeFn dispose;
    static int started;
    if (!started)
    {
        started = -1;
        HMODULE gp = LoadLibraryA("gdiplus.dll");
        GpStartupFn startup = gp ? (GpStartupFn)GetProcAddress(gp, "GdiplusStartup") : NULL;
        fromFile = gp ? (GpFromFileFn)GetProcAddress(gp, "GdipCreateBitmapFromFile") : NULL;
        width = gp ? (GpSizeFn)GetProcAddress(gp, "GdipGetImageWidth") : NULL;
        height = gp ? (GpSizeFn)GetProcAddress(gp, "GdipGetImageHeight") : NULL;
        lock = gp ? (GpLockFn)GetProcAddress(gp, "GdipBitmapLockBits") : NULL;
        unlock = gp ? (GpUnlockFn)GetProcAddress(gp, "GdipBitmapUnlockBits") : NULL;
        dispose = gp ? (GpDisposeFn)GetProcAddress(gp, "GdipDisposeImage") : NULL;
        fromStream = gp ? (GpFromStreamFn)GetProcAddress(gp, "GdipCreateBitmapFromStream") : NULL;
        HMODULE shl = LoadLibraryA("shlwapi.dll");
        memStream = shl ? (MemStreamFn)GetProcAddress(shl, "SHCreateMemStream") : NULL;
        if (!memStream && shl) memStream = (MemStreamFn)GetProcAddress(shl, (LPCSTR)12);   // by ordinal before Vista
        ULONG_PTR token;
        GpStartupInput in = { 1, NULL, FALSE, FALSE };
        if (startup && fromFile && width && height && lock && unlock && dispose && startup(&token, &in, NULL) == 0)
            started = 1;
        else
            Log("GDI+ not available: no texture");
    }
    if (started < 0) return NULL;

    char path[MAX_PATH];
    void* bmp = NULL;
    void* stream = NULL;
    if (name)
    {
        WCHAR wpath[MAX_PATH];
        snprintf(path, sizeof(path), "%s%s", g_dir, name);
        MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, MAX_PATH);
        if (fromFile(wpath, &bmp) != 0 || !bmp) { Log("image not read: %s", path); return NULL; }
    }
    else
    {
        snprintf(path, sizeof(path), "built-in");
        stream = fromStream && memStream ? memStream(kRingPng, sizeof(kRingPng)) : NULL;
        if (!stream || fromStream(stream, &bmp) != 0 || !bmp)
        {
            Log("built-in image not read");
            if (stream) (*(ULONG (WINAPI***)(void*))stream)[2](stream);   // IUnknown::Release
            return NULL;
        }
    }
    UINT iw = 0, ih = 0;
    width(bmp, &iw);
    height(bmp, &ih);
    uint32_t* px = NULL;
    GpBitmapData data;
    GpRect rect = { 0, 0, (INT)iw, (INT)ih };
    if (iw > 0 && ih > 0 && iw <= 1024 && ih <= 1024
        && lock(bmp, &rect, GP_LOCK_READ, GP_FORMAT_32BPP_ARGB, &data) == 0)
    {
        px = (uint32_t*)malloc((size_t)iw * ih * 4);
        for (UINT j = 0; px && j < ih; j++)
            memcpy(px + (size_t)j * iw, (uint8_t*)data.scan0 + (size_t)j * data.stride, (size_t)iw * 4);
        unlock(bmp, &data);
        *w = (int)iw;
        *h = (int)ih;
    }
    else
        Log("image %s: %ux%u not usable (1024 x 1024 at most)", path, iw, ih);
    dispose(bmp);
    if (stream) (*(ULONG (WINAPI***)(void*))stream)[2](stream);   // IUnknown::Release
    return px;
}

// One pixel recolored: the hue becomes the color's, the brightness (largest channel) and the whiteness
// (smallest / largest) of the pixel are kept. The alpha is scaled by the opacity.
static uint32_t Tint(uint32_t p, uint32_t color, float opacity)
{
    float a = (float)(p >> 24) * opacity;
    uint32_t out;
    if (color)
    {
        int c[3] = { (int)(p >> 16 & 0xff), (int)(p >> 8 & 0xff), (int)(p & 0xff) };
        int mx = c[0], mn = c[0];
        for (int i = 1; i < 3; i++) { if (c[i] > mx) mx = c[i]; if (c[i] < mn) mn = c[i]; }
        float white = mx > 0 ? (float)mn / (float)mx : 0.0f, k = (float)mx / 255.0f;
        out = 0;
        for (int i = 0; i < 3; i++)
        {
            float t = (float)(color >> (16 - 8 * i) & 0xff);
            int v = (int)((t * (1.0f - white) + 255.0f * white) * k + 0.5f);
            out |= (uint32_t)(v > 255 ? 255 : v) << (16 - 8 * i);
        }
    }
    else
        out = p & 0xffffff;
    int ai = (int)(a + 0.5f);
    return (uint32_t)(ai > 255 ? 255 : ai) << 24 | out;
}

// Makes the texture again when Color, Opacity or Image change.
static void UpdateTexture(void)
{
    if (g_texKey.built && g_texKey.color == cfg.color && g_texKey.opacity == cfg.opacity
        && !strcmp(g_texKey.image, cfg.image))
        return;
    g_texKey.built = 1;
    g_texKey.color = cfg.color;
    g_texKey.opacity = cfg.opacity;
    snprintf(g_texKey.image, sizeof(g_texKey.image), "%s", cfg.image);

    int w = 0, h = 0;
    uint32_t* src = LoadPixels(cfg.image[0] ? cfg.image : NULL, &w, &h);
    if (!src && cfg.image[0]) src = LoadPixels(NULL, &w, &h);   // file missing: the built-in ring
    if (!src) return;
    // A square power of two, the image in its center: the projector puts the center of the texture on the target.
    int t = 16;
    while (t < w || t < h) t <<= 1;
    void* tex = pConstruct(pTexClass(), pTransient(), 0, 0, NULL, pGError ? *pGError : NULL, NULL);
    if (tex)
    {
        *((uint8_t*)tex + TEX_FORMAT) = TEXF_RGBA8;
        pTexInit(tex, t, t);
        uint8_t* mips = *(uint8_t**)((uint8_t*)tex + TEX_MIPS);
        int count = *(int*)((uint8_t*)tex + TEX_MIPS + 4);
        uint32_t* px = count > 0 && Readable(mips, MIP_SIZE + 4) ? *(uint32_t**)(mips + MIP_DATA) : NULL;
        int size = px ? *(int*)(mips + MIP_SIZE) : 0;
        if (!px || size != t * t * 4 || !Readable(px, size)) { Log("texture: unexpected mip"); tex = NULL; }
        else
        {
            float opacity = (float)cfg.opacity / 100.0f;
            int ox = (t - w) / 2, oy = (t - h) / 2;
            memset(px, 0, (size_t)size);
            for (int j = 0; j < h; j++)
                for (int i = 0; i < w; i++)
                    px[(size_t)(j + oy) * t + i + ox] = Tint(src[(size_t)j * w + i], cfg.color, opacity);
            pParseParms(tex, L"bAlphaTexture=True bMasked=False UClampMode=TC_Clamp VClampMode=TC_Clamp "
                             L"LODSet=LODSET_Interface");
            pAddToRoot(tex);
            Log("texture %s: %dx%d, color %d,%d,%d%s, opacity %d", cfg.image[0] ? cfg.image : "built-in", w, h,
                (int)(cfg.color >> 16 & 0xff), (int)(cfg.color >> 8 & 0xff), (int)(cfg.color & 0xff),
                cfg.color ? "" : " (original)", cfg.opacity);
        }
    }
    free(src);
    if (!tex) return;
    if (g_proj && ActorAlive(g_proj)) *(void**)((uint8_t*)g_proj + g_offProjTex) = tex;
    if (g_tex && pRemoveFromRoot) pRemoveFromRoot(g_tex);
    g_tex = tex;
}

// ------------------------------------------------------------------ projector

// Name of an object, for the log.
static const wchar_t* ObjName(void* obj)
{
    if (!Readable(obj, OBJ_CLASS + 4)) return L"-";
    const wchar_t* name = pObjName(obj);
    return name ? name : L"?";
}

// Engine.DynamicProjector. Loaded here when no actor of the map uses it, so it is put in the root set: else the
// garbage collector frees it on the next map change. Checked before every use and looked up again if needed.
static void* ProjClass(void)
{
    void* projector = pProjectorClass();
    if (g_projClass && Alive(g_projClass) && pIsChildOf(g_projClass, projector)) return g_projClass;
    if (g_projClass) Log("DynamicProjector class %p is gone: looked up again", g_projClass);
    g_projClass = pFindObject(pClassClass(), (void*)-1, L"DynamicProjector", 0);   // ANY_PACKAGE
    if (!g_projClass || !pIsChildOf(g_projClass, projector))
        g_projClass = pLoadClass(projector, NULL, L"Engine.DynamicProjector", NULL, 0, NULL);
    if (!g_projClass || !pIsChildOf(g_projClass, projector)) { g_projClass = NULL; return NULL; }
    pAddToRoot(g_projClass);
    Log("DynamicProjector class %p (%ls), default actor %p", g_projClass, ObjName(g_projClass),
        pGetDefaultActor(g_projClass));
    return g_projClass;
}

// Offset of a property of a class (-1 if not found).
static int PropOffset(void* cls, const wchar_t* name)
{
    uint8_t* prop = (uint8_t*)pFindObject(pPropClass(), cls, name, 0);
    if (!Readable(prop, PROP_OFFSET + 4)) return -1;
    return *(int*)(prop + PROP_OFFSET);
}

static int Prepare(void)
{
    void* actorClass = pActorClass();
    if (!ProjClass()) { Log("class Engine.DynamicProjector not found"); return 0; }
    int loc = PropOffset(actorClass, L"Location"), rot = PropOffset(actorClass, L"Rotation");
    g_offRadius = PropOffset(actorClass, L"CollisionRadius");
    g_offScale = PropOffset(actorClass, L"DrawScale");
    g_offProjTex = PropOffset(pProjectorClass(), L"ProjTexture");   // declared in Projector, not in DynamicProjector
    Log("offsets: Location %#x, Rotation %#x, CollisionRadius %#x, DrawScale %#x, ProjTexture %#x",
        loc, rot, g_offRadius, g_offScale, g_offProjTex);
    if (loc != ACTOR_LOCATION || rot != ACTOR_ROTATION || g_offRadius <= 0 || g_offScale <= 0 || g_offProjTex <= 0)
    {
        Log("unexpected property offsets: disabled");
        return 0;
    }
    return 1;
}

static void* Spawn(void* level, FVec loc, FRot rot)
{
    if (!ProjClass()) return NULL;
    return pSpawnActor(level, g_projClass, 0, loc, rot, NULL, 1, 0, NULL, NULL);
}

static void RemoveProjector(void)
{
    if (g_proj && ActorAlive(g_proj))
    {
        *(void**)((uint8_t*)g_proj + g_offProjTex) = NULL;
        void* level = pGetLevel(g_proj);
        if (Alive(level)) pDestroyActor(level, g_proj, 0);
        Log("projector removed");
    }
    g_proj = NULL;
}

// Pawn of the selected target, or NULL.
static void* TargetPawn(void)
{
    if (!g_targetId || !pGetUser) return NULL;
    uint8_t* user = (uint8_t*)pGetUser(NULL, g_targetId);
    if (!Readable(user, USER_PAWN + 4)) return NULL;
    uint8_t* pawn = *(uint8_t**)(user + USER_PAWN);
    if (!ActorAlive(pawn) || *(int*)(pawn + PAWN_USERID) != g_targetId) return NULL;
    if (pawn == g_myPawn && !cfg.self) return NULL;
    return pawn;
}

static void Update(void* level, float delta)
{
    DWORD now = GetTickCount();
    if (now - g_lastIni > 1000) { g_lastIni = now; LoadConfig(); }
    if (!g_loggedTick) { g_loggedTick = 1; Log("first level tick"); }

    if (g_proj && (!ActorAlive(g_proj) || *(void**)((uint8_t*)g_proj + OBJ_CLASS) != g_projClass))
        g_proj = NULL;                                 // gone with its level

    uint8_t* pawn = cfg.enabled ? (uint8_t*)TargetPawn() : NULL;
    void* pawnLevel = pawn ? pGetLevel(pawn) : NULL;
    if (g_proj)
    {
        void* projLevel = pGetLevel(g_proj);
        if (projLevel != pawnLevel)
        {
            if (level == projLevel) RemoveProjector();          // no target any more: removed in its level
            else if (pawn && level == pawnLevel) g_proj = NULL;   // left behind in an old level
        }
    }
    if (!pawn || level != pawnLevel) return;

    UpdateTexture();
    if (!g_tex) return;

    const float* tl = (const float*)(pawn + ACTOR_LOCATION);
    FVec loc = { tl[0], tl[1], tl[2] + cfg.offsetZ };
    g_yaw += cfg.rotationSpeed * (65536.0f / 360.0f) * delta;
    g_yaw = fmodf(g_yaw, 65536.0f);
    g_phase = fmodf(g_phase + delta / cfg.pulsePeriod, 1.0f);
    FRot rot = { PROJ_PITCH, (int)g_yaw, 0 };

    if (!g_proj)
    {
        if (g_spawnFailedAt && now - g_spawnFailedAt < 2000) return;   // tried again every 2 s
        g_proj = Spawn(level, loc, rot);
        if (!g_proj)
        {
            g_spawnFailedAt = now ? now : 1;
            Log("SpawnActor(DynamicProjector) failed");
            return;
        }
        g_spawnFailedAt = 0;
        // The settings of target_region_decal.InitializeDynamicProjector.
        pParseParms(g_proj, L"FrameBufferBlendingOp=PB_AlphaBlend MaterialBlendingOp=PB_None bDynamicAttach=True "
                            L"bClipBSP=True bClipStaticMesh=True bProjectTerrain=True bProjectActor=True "
                            L"bProjectBSP=True bProjectOnUnlit=True bLevelStatic=True FOV=1 "
                            L"MaxTraceDistance=1000 bGradient=False bSunAffect=False");
        *(void**)((uint8_t*)g_proj + g_offProjTex) = g_tex;
        g_phase = 0.0f;
        Log("projector spawned on target %d", g_targetId);
    }

    float radius = cfg.fixedRadius > 0.0f ? cfg.fixedRadius : *(float*)(pawn + g_offRadius);
    if (radius < 1.0f) radius = 1.0f;
    float breath = 0.5f - 0.5f * cosf(g_phase * 6.2831853f);   // 0 -> 1 -> 0 in one period
    float scale = radius / DEFAULT_SIZE * cfg.size * (1.0f + cfg.pulse / 100.0f * breath);

    pFarMove(level, g_proj, loc, 0, 1, 0);
    *(FRot*)((uint8_t*)g_proj + ACTOR_ROTATION) = rot;
    *(float*)((uint8_t*)g_proj + g_offScale) = scale;
    *(void**)((uint8_t*)g_proj + g_offProjTex) = g_tex;
    pDetach(g_proj, 0);
    pAttach(g_proj);
}

// ------------------------------------------------------------------ crash diagnosis (Log=1)

// Module + offset of an address, for the log.
static void Where(const void* addr, char* out, int size)
{
    HMODULE mod = NULL;
    char name[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)addr, &mod) && mod)
    {
        GetModuleFileNameA(mod, name, sizeof(name));
        const char* base = strrchr(name, '\\');
        snprintf(out, size, "%s+%#x", base ? base + 1 : name, (unsigned)((const uint8_t*)addr - (const uint8_t*)mod));
    }
    else
        snprintf(out, size, "%p", addr);
}

static void LogStack(const uint32_t* sp, const char* title);

// First chance: logs the first faults (address, registers, code addresses found on the stack), then lets the
// game handle them as always.
static LONG CALLBACK Veh(EXCEPTION_POINTERS* ep)
{
    static volatile LONG count;
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION
        && code != EXCEPTION_PRIV_INSTRUCTION && code != EXCEPTION_STACK_OVERFLOW
        && code != EXCEPTION_INT_DIVIDE_BY_ZERO)
        return EXCEPTION_CONTINUE_SEARCH;
    if (!cfg.log || InterlockedIncrement(&count) > 3) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = ep->ContextRecord;
    char at[300];
    Where(ep->ExceptionRecord->ExceptionAddress, at, sizeof(at));
    ULONG_PTR rw = ep->ExceptionRecord->NumberParameters >= 2 ? ep->ExceptionRecord->ExceptionInformation[0] : 0;
    ULONG_PTR va = ep->ExceptionRecord->NumberParameters >= 2 ? ep->ExceptionRecord->ExceptionInformation[1] : 0;
    Log("FAULT %08lx at %s (%s %#lx) eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx ebp=%08lx esp=%08lx "
        "target=%d proj=%p mypawn=%p", code, at, rw == 1 ? "write" : rw == 8 ? "exec" : "read", (unsigned long)va,
        c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Ebp, c->Esp, g_targetId, g_proj, g_myPawn);
    LogStack((const uint32_t*)c->Esp, "stack:");
    return EXCEPTION_CONTINUE_SEARCH;
}

// Code addresses found on the stack from sp (the callers, and some stale values), for the log.
static void LogStack(const uint32_t* sp, const char* title)
{
    char at[300], line[2048];
    int n = 0, len = 0;
    line[0] = 0;
    for (int i = 0; i < 400 && n < 24 && Readable(sp + i, 4); i++)
    {
        MEMORY_BASIC_INFORMATION mbi;
        const void* v = (const void*)sp[i];
        if (!VirtualQuery(v, &mbi, sizeof(mbi)) || mbi.Type != MEM_IMAGE
            || !(mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            continue;
        Where(v, at, sizeof(at));
        len += snprintf(line + len, sizeof(line) - len, " [%d]%s", i, at);
        if (len >= (int)sizeof(line) - 80) break;
        n++;
    }
    Log("%s%s", title, line);
}

// ------------------------------------------------------------------ hooks

static void THISCALL HkLevelTick(void* level, int tickType, float delta)
{
    pOrigLevelTick(level, tickType, delta);
    if (!g_prepared)
    {
        // The classes and offsets are looked up on the game thread, in the first level tick: Engine.u is loaded.
        g_prepared = 1;
        g_ready = Prepare();
    }
    if (!g_ready || g_busy) return;
    g_busy = 1;
    Update(level, delta);
    g_busy = 0;
}

static void THISCALL HkPostRender(void* master, void* canvas)
{
    uint8_t* vp = canvas ? *(uint8_t**)((uint8_t*)canvas + CANVAS_VIEWPORT) : NULL;
    uint8_t* pc = Readable(vp, VP_ACTOR + 4) ? *(uint8_t**)(vp + VP_ACTOR) : NULL;
    uint8_t* pawn = Readable(pc, PC_PAWN + 4) ? *(uint8_t**)(pc + PC_PAWN) : NULL;
    if (Readable(pawn, PAWN_USERID + 4))
    {
        g_myPawn = pawn;
        g_myId = *(int*)(pawn + PAWN_USERID);
    }
    pOrigPostRender(master, canvas);
}

static int UserId(void* user)
{
    uint8_t* u = (uint8_t*)user;
    if (!Readable(u, USER_PAWN + 4)) return 0;
    uint8_t* pawn = *(uint8_t**)(u + USER_PAWN);
    return Readable(pawn, PAWN_USERID + 4) ? *(int*)(pawn + PAWN_USERID) : 0;
}

static int THISCALL HkMyTarget(void* engine, void* user, int a2, void* item, void* object, int a5)
{
    int ret = pOrigMyTarget(engine, user, a2, item, object, a5);
    int id = user ? UserId(user) : 0;
    if (id != g_targetId) Log("target %d", id);
    g_targetId = id;   // an item or a static object: no effect
    return ret;
}

static int THISCALL HkUnselect(void* engine, void* user, FVec loc, int a3)
{
    int ret = pOrigUnselect(engine, user, loc, a3);
    if (user && g_myId && UserId(user) == g_myId)
    {
        if (g_targetId) Log("target cleared");
        g_targetId = 0;
    }
    return ret;
}

// ------------------------------------------------------------------ start

static void* Need(HMODULE mod, const char* name, int* ok)
{
    void* p = (void*)GetProcAddress(mod, name);
    if (!p) { Log("export not found: %s", name); *ok = 0; }
    return p;
}

static int Hook(void* target, void* detour, void** orig, const char* name)
{
    if (MH_CreateHook(target, detour, orig) == MH_OK && MH_EnableHook(target) == MH_OK) return 1;
    Log("hook of %s failed", name);
    return 0;
}

static DWORD WINAPI InitThread(LPVOID param)
{
    HMODULE core = NULL, engine = NULL;
    for (int i = 0; i < 12000 && !(core = GetModuleHandleA("Core.dll")); i++) Sleep(5);
    for (int i = 0; i < 12000 && !(engine = GetModuleHandleA("Engine.dll")); i++) Sleep(5);
    if (!core || !engine) { Log("Core.dll / Engine.dll not loaded"); return 0; }

    // PlayerFace.dll hooks UInteractionMaster::MasterProcessPostRender too, 2.5 s after start: wait for it, so that
    // two hooks are never written to the same function at the same time.
    Sleep(3500);

    int ok = 1;
    pTexClass       = (StaticClassFn)Need(engine, "?StaticClass@UTexture@@SAPAVUClass@@XZ", &ok);
    pActorClass     = (StaticClassFn)Need(engine, "?StaticClass@AActor@@SAPAVUClass@@XZ", &ok);
    pProjectorClass = (StaticClassFn)Need(engine, "?StaticClass@AProjector@@SAPAVUClass@@XZ", &ok);
    pTexInit        = (TexInitFn)Need(engine, "?Init@UTexture@@UAEXHH@Z", &ok);
    pIsPendingKill  = (IntFn)Need(engine, "?IsPendingKill@AActor@@UAEHXZ", &ok);
    pGetLevel       = (PtrFn)Need(engine, "?GetLevel@AActor@@QBEPAVULevel@@XZ", &ok);
    pAttach         = (VoidFn)Need(engine, "?Attach@AProjector@@UAEXXZ", &ok);
    pDetach         = (DetachFn)Need(engine, "?Detach@AProjector@@UAEXH@Z", &ok);
    pSpawnActor     = (SpawnActorFn)Need(engine,
        "?SpawnActor@ULevel@@UAEPAVAActor@@PAVUClass@@VFName@@VFVector@@VFRotator@@PAV2@HH4PAVAPawn@@@Z", &ok);
    pDestroyActor   = (DestroyActorFn)Need(engine, "?DestroyActor@ULevel@@UAEHPAVAActor@@H@Z", &ok);
    pFarMove        = (FarMoveFn)Need(engine, "?FarMoveActor@ULevel@@UAEHPAVAActor@@VFVector@@HHH@Z", &ok);
    pGetUser        = (GetUserFn)Need(engine, "?GetUser@UNetworkHandler@@UAEPAUUser@@H@Z", &ok);
    void* levelTick = Need(engine, "?Tick@ULevel@@UAEXW4ELevelTick@@M@Z", &ok);
    void* postRender = Need(engine, "?MasterProcessPostRender@UInteractionMaster@@QAEXPAVUCanvas@@@Z", &ok);
    void* myTarget  = Need(engine, "?OnMyTargetSelected@UGameEngine@@UAEHPAUUser@@HPAUItem@@PAUFServerStaticObject@@H@Z", &ok);
    void* unselect  = Need(engine, "?OnTargetUnselected@UGameEngine@@UAEHPAUUser@@VFVector@@H@Z", &ok);
    pGetDefaultActor = (PtrFn)Need(core, "?GetDefaultActor@UClass@@QAEPAVAActor@@XZ", &ok);
    pIsChildOf      = (IsChildOfFn)Need(core, "?IsChildOf@UStruct@@QBEHPBV1@@Z", &ok);
    pTransient      = (TransientFn)Need(core, "?GetTransientPackage@UObject@@SAPAVUPackage@@XZ", &ok);
    pConstruct      = (ConstructFn)Need(core,
        "?StaticConstructObject@UObject@@SAPAV1@PAVUClass@@PAV1@VFName@@K1PAVFOutputDevice@@1@Z", &ok);
    pFindObject     = (FindObjectFn)Need(core, "?StaticFindObject@UObject@@SAPAV1@PAVUClass@@PAV1@PBGH@Z", &ok);
    pLoadClass      = (LoadClassFn)Need(core,
        "?StaticLoadClass@UObject@@SAPAVUClass@@PAV2@PAV1@PBG2KPAVUPackageMap@@@Z", &ok);
    pPropClass      = (StaticClassFn)Need(core, "?StaticClass@UProperty@@SAPAVUClass@@XZ", &ok);
    pClassClass     = (StaticClassFn)Need(core, "?StaticClass@UClass@@SAPAV1@XZ", &ok);
    pObjName        = (NameFn)Need(core, "?GetName@UObject@@QBEPBGXZ", &ok);
    pParseParms     = (ParseParmsFn)Need(core, "?ParseParms@UObject@@QAEXPBG@Z", &ok);
    pAddToRoot      = (VoidFn)Need(core, "?AddToRoot@UObject@@QAEXXZ", &ok);
    pRemoveFromRoot = (VoidFn)GetProcAddress(core, "?RemoveFromRoot@UObject@@QAEXXZ");   // old textures
    pObjects        = (TArr*)Need(core, "?GObjObjects@UObject@@1V?$TArray@PAVUObject@@@@A", &ok);
    pGError         = (void**)Need(core, "?GError@@3PAVFOutputDeviceError@@A", &ok);
    if (!ok) return 0;

    AddVectoredExceptionHandler(1, Veh);
    MH_STATUS st = MH_Initialize();
    if (st != MH_OK && st != MH_ERROR_ALREADY_INITIALIZED) { Log("MinHook failed"); return 0; }
    if (!Hook(postRender, (void*)HkPostRender, (void**)&pOrigPostRender, "UInteractionMaster::MasterProcessPostRender")
        || !Hook(myTarget, (void*)HkMyTarget, (void**)&pOrigMyTarget, "UGameEngine::OnMyTargetSelected")
        || !Hook(unselect, (void*)HkUnselect, (void**)&pOrigUnselect, "UGameEngine::OnTargetUnselected")
        || !Hook(levelTick, (void*)HkLevelTick, (void**)&pOrigLevelTick, "ULevel::Tick"))
        return 0;
    Log("hooks ready");
    return 0;
}

// Imported by l2.exe (tools/add_import.py) only so that the DLL gets loaded with the game.
__declspec(dllexport) void TargetEffect(void)
{
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hinst);
        InitializeCriticalSection(&g_logLock);
        GetModuleFileNameA(hinst, g_dir, MAX_PATH);
        char* slash = strrchr(g_dir, '\\');
        if (slash) slash[1] = 0;
        snprintf(g_ini, sizeof(g_ini), "%sTargetEffect.ini", g_dir);
        LoadConfig();
        if (!IniInt("Enabled", 1)) { Log("disabled in TargetEffect.ini"); return TRUE; }
        CreateThread(NULL, 0, InitThread, NULL, 0, NULL);
    }
    return TRUE;
}

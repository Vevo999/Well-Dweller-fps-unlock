// Well Dweller FPS unlock (proxy version.dll)
//
// The game's logic is written per step at a fixed 60 steps/s, with no delta time.
// Raising the step rate would speed everything up, so this DLL keeps the steps at
// their original rate and renders additional frames between them, interpolating
// instances, layers and cameras. Only draw code runs in the additional frames, and
// numeric variables it changes are rolled back, so game speed stays 1:1.
//
// With Physics=120 (or 240) the player's movement and collision are also computed in
// 2 (or 4) smaller parts per step. Everything else keeps the original 60 steps/s.
#include <windows.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <vector>
#include <unordered_map>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;

// ---------------------------------------------------------------- version.dll proxy
static const char *kNames[17] = {
    "GetFileVersionInfoA", "GetFileVersionInfoByHandle", "GetFileVersionInfoExA", "GetFileVersionInfoExW",
    "GetFileVersionInfoSizeA", "GetFileVersionInfoSizeExA", "GetFileVersionInfoSizeExW", "GetFileVersionInfoSizeW",
    "GetFileVersionInfoW", "VerFindFileA", "VerFindFileW", "VerInstallFileA", "VerInstallFileW",
    "VerLanguageNameA", "VerLanguageNameW", "VerQueryValueA", "VerQueryValueW"};
extern "C" {
void *g_real[17];
#define FWD(i, n) __attribute__((naked)) void P_##n() { __asm__("jmp *g_real+8*" #i "(%rip)"); }
FWD(0, GetFileVersionInfoA) FWD(1, GetFileVersionInfoByHandle) FWD(2, GetFileVersionInfoExA)
FWD(3, GetFileVersionInfoExW) FWD(4, GetFileVersionInfoSizeA) FWD(5, GetFileVersionInfoSizeExA)
FWD(6, GetFileVersionInfoSizeExW) FWD(7, GetFileVersionInfoSizeW) FWD(8, GetFileVersionInfoW)
FWD(9, VerFindFileA) FWD(10, VerFindFileW) FWD(11, VerInstallFileA) FWD(12, VerInstallFileW)
FWD(13, VerLanguageNameA) FWD(14, VerLanguageNameW) FWD(15, VerQueryValueA) FWD(16, VerQueryValueW)
}

// ---------------------------------------------------------------- addresses (RVA)
enum : u32 {
    // call sites that get redirected
    SITE_STEP = 0x30cc0b1, SITE_DRAW = 0x30cc0f7, SITE_FLIP = 0x30cd826,
    // engine functions
    FN_STEP = 0x30cc1e0, FN_DRAW = 0x316d2c0, FN_FLIP = 0x30bc630, FN_BEGIN = 0x30bd510, FN_GET_SPEED = 0x30ae400,
    // skeleton animations: where the event callback is given to a new skeleton, the callback, and what it reads
    SITE_ANIM_EVENT = 0x30ed0eb, FN_ANIM_EVENT = 0x30edf50, G_SKELETON_INST = 0x42e81f8, G_SKELETON_SEEN = 0x42e8228,
    // engine globals
    G_TIMER = 0x42e7ff8, G_ROOM = 0x42e7f40, G_NEWROOM = 0x4059ce8, G_CAMERAS = 0x42e8128, G_GLOBAL = 0x42da630,
    G_FRAME_START = 0x42e3e38, G_SLEEP_TIMING = 0x42e3e33, G_TIMING_METHOD = 0x4052778, G_VSYNC = 0x40594e9,
    FN_SET_POS = 0x2ff5570, FN_COLLISION = 0x2d2dc0,
    ID_FR = 0x42c5b68, ID_HSP = 0x42c5b98, ID_VSP = 0x42c5bd8, // variable ids
    G_ALLOW_TEARING = 0x405b785, G_DISPLAY_RESET = 0x42e3e50,
    G_DELTA_TIME = 0x42e3e58, G_RNG = 0x45f8808, G_RNG_SEED = 0x45f8c50,
};
static u8 *B;
template <class T> static T &at(u32 rva) { return *(T *)(B + rva); }
template <class T> static T &fld(void *p, u32 off) { return *(T *)((u8 *)p + off); }

// calls to the Collision script in the player's step event
static const u32 kCollisionSites[] = {0x2f4e9ee, 0x2f715b9, 0x2f78d9e, 0x2f7f76a, 0x2f8543c, 0x2f881d8, 0x2f8f904,
                                      0x2f91582, 0x2f9b7dd, 0x2fa110d, 0x2fa7e92, 0x2fb0c34, 0x2fb0ef5};

// instance fields
enum { I_VARS = 0x8, I_FLAGS = 0xb0, I_SKELETON = 0x98, I_SPRITE = 0xbc, I_INDEX = 0xcc, I_XSCALE = 0xd8, I_YSCALE = 0xdc,
       I_ANGLE = 0xe0, I_X = 0xec, I_Y = 0xf0, I_NEXT = 0x198 };
enum { R_LAYERS = 0x108, R_INSTANCES = 0x88 };
enum { L_X = 0x8, L_Y = 0xc, L_NEXT = 0xb0 };
// A camera holds six 4x4 matrices (projection, view, their product and inverses) and then x, y, w, h.
// The game positions its camera through the view matrix; x and y stay at 0.
enum { C_MAT = 0x8, C_VIEW_TX = 0x78, C_VIEW_TY = 0x7c, C_X = 0x188, C_W = 0x190, C_H = 0x194, C_ID = 0x1b0, C_DIRTY = 0x1e5 };
enum { V_VISIBLE = 0x0, V_CAMERA = 0x40, R_VIEWS = 0x28 };
static const u32 FLAG_BBOX_DIRTY = 8;

typedef void (*FnV)();
typedef u8 (*FnFlip)(u8);
typedef double (*FnSpeed)(void *);

// ---------------------------------------------------------------- config / log
static double cfgFps = 0;    // current limit, 0 = none
static bool cfgAuto = false; // limit follows the monitor: 5% below its refresh rate, inside the VRR range
static int cfgInterp = 1, cfgLog = 0;
static bool cfgVsync = false; // false: the game's VSync is kept off, so only G-Sync/FreeSync synchronizes
static int cfgSub = 1; // parts the player's movement is computed in, per step
static char g_dir[MAX_PATH];
static void wlog(const char *f, ...) {
    char p[MAX_PATH + 32];
    snprintf(p, sizeof p, "%swdfps.log", g_dir);
    static bool first = true;
    FILE *h = fopen(p, first ? "w" : "a");
    first = false;
    if (!h) return;
    va_list a;
    va_start(a, f);
    vfprintf(h, f, a);
    va_end(a);
    fputc('\n', h);
    fclose(h);
}

// ---------------------------------------------------------------- clock (seconds)
static double g_qpf;
static double now() {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return c.QuadPart / g_qpf;
}
static void waitUntil(double t) {
    static HANDLE h = CreateWaitableTimerExW(0, 0, 2 /*HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
    for (;;) {
        double d = t - now();
        if (d <= 0) return;
        if (d > 0.0015) {
            if (h) {
                LARGE_INTEGER due;
                due.QuadPart = -(LONGLONG)((d - 0.001) * 1e7);
                SetWaitableTimer(h, &due, 0, 0, 0, 0);
                WaitForSingleObject(h, 100);
            } else if (d > 0.003) Sleep((DWORD)((d - 0.002) * 1000));
            else YieldProcessor();
        } else YieldProcessor();
    }
}

// ---------------------------------------------------------------- GML variables
struct RValue { union { double d; void *p; }; u32 flags; u32 kind; };
struct VarMap { int size, used; u32 mask, grow; struct E { RValue *v; int key; u32 hash; } *e; };
static bool scalar(const RValue *v) {
    u32 k = v->kind & 0xffffff;
    return k == 0 || k == 7 || k == 10 || k == 13; // real, int32, int64, bool
}
static RValue *findVar(void *obj, int id) {
    VarMap *m = fld<VarMap *>(obj, I_VARS);
    if (!m || !m->e) return 0;
    u32 h = ((u32)id + 1) & 0x7fffffff;
    for (u32 i = h & m->mask, n = 0; n <= m->mask; n++, i = (i + 1) & m->mask) {
        if (m->e[i].hash == h) return m->e[i].v;
        if (!m->e[i].hash) return 0;
    }
    return 0;
}

// Draw-only pose variables the game uses in place of image_angle / image_xscale / x / y.
struct Pose { u32 idRva; const char *name; float maxDelta; };
static Pose kPose[] = {
#include "pose_vars.inc"
};
enum { NPOSE = sizeof kPose / sizeof *kPose };

// ---------------------------------------------------------------- snapshots
enum { NF = 6 };
static const u32 kOff[NF] = {I_X, I_Y, I_ANGLE, I_XSCALE, I_YSCALE, I_INDEX};
struct Inst { float f[NF]; int sprite; double pose[NPOSE]; u32 have; };
static std::unordered_map<void *, Inst> g_prev;
static std::unordered_map<void *, std::pair<float, float>> g_prevLayer;
enum { NCAM = 0x188 / 4 - 2 + 4 }; // matrices, x, y, w, h
struct Cam { float v[NCAM]; };
static std::unordered_map<void *, Cam> g_prevCam;
static void *g_prevRoom;
static bool g_canInterp;

struct FloatW { float *p; float cur, wrote; void *inst; };
struct PoseW { void *inst; double *p; double cur, wrote; };
struct CamW { void *cam; u8 dirty; Cam cur; };
static std::vector<FloatW> g_fw, g_lw;
static std::vector<PoseW> g_pw;
static std::vector<CamW> g_cw;
static std::vector<std::pair<void *, u32>> g_flags;

template <class F> static void eachInst(void *room, F f) {
    for (void *i = fld<void *>(room, R_INSTANCES), *n; i; i = n) {
        n = fld<void *>(i, I_NEXT);
        f(i);
    }
}
template <class F> static void eachLayer(void *room, F f) {
    for (void *l = fld<void *>(room, R_LAYERS); l; l = fld<void *>(l, L_NEXT)) f(l);
}
// Cameras of the room's visible views.
template <class F> static void eachCam(void *room, F f) {
    void **dyn = at<void **>(G_CAMERAS + 0x10);
    int n = at<int>(G_CAMERAS + 0x20);
    if (!dyn) return;
    for (int k = 0; k < 8; k++) {
        void *view = fld<void *>(room, R_VIEWS + k * 8);
        if (!view || !fld<u8>(view, V_VISIBLE)) continue;
        int id = fld<int>(view, V_CAMERA);
        if (id < 0) continue;
        if (id < n && dyn[id] && fld<int>(dyn[id], C_ID) == id) { f(dyn[id]); continue; }
        for (int i = 0; i < n; i++) if (dyn[i] && fld<int>(dyn[i], C_ID) == id) { f(dyn[i]); break; }
    }
}

static void capturePrev() {
    g_prev.clear();
    g_prevLayer.clear();
    g_prevCam.clear();
    void *room = g_prevRoom = at<void *>(G_ROOM);
    if (!room) return;
    eachInst(room, [](void *i) {
        Inst &s = g_prev[i];
        for (int k = 0; k < NF; k++) s.f[k] = fld<float>(i, kOff[k]);
        s.sprite = fld<int>(i, I_SPRITE);
        s.have = 0;
        for (int k = 0; k < NPOSE; k++) {
            RValue *v = findVar(i, at<int>(kPose[k].idRva));
            if (v && (v->kind & 0xffffff) == 0) s.pose[k] = v->d, s.have |= 1u << k;
        }
    });
    eachLayer(room, [](void *l) { g_prevLayer[l] = {fld<float>(l, L_X), fld<float>(l, L_Y)}; });
    eachCam(room, [](void *c) { memcpy(&g_prevCam[c], (u8 *)c + C_MAT, sizeof(Cam)); });
}

static void put(std::vector<FloatW> &w, void *owner, u32 off, float prev, float a, float maxD, bool isInst) {
    float *p = &fld<float>(owner, off), cur = *p, d = cur - prev;
    if (d == 0 || !(fabsf(d) <= maxD)) return; // unchanged, teleport or NaN
    float v = prev + d * a;
    w.push_back({p, cur, v, isInst ? owner : 0});
    *p = v;
}

static void applyInterp(float a) {
    g_fw.clear(); g_lw.clear(); g_pw.clear(); g_cw.clear(); g_flags.clear();
    void *room = at<void *>(G_ROOM);
    if (!g_canInterp || !cfgInterp || !room || room != g_prevRoom || a >= 0.999f) return;
    // A camera cut must not be blended, and neither must anything attached to it.
    bool cut = false;
    eachCam(room, [&](void *c) {
        auto it = g_prevCam.find(c);
        if (it == g_prevCam.end()) return;
        const Cam &p = it->second;
        Cam &v = fld<Cam>(c, C_MAT);
        if (!memcmp(&v, &p, sizeof v)) return;
        const u32 tr[2][3] = {{C_VIEW_TX, C_X, C_W}, {C_VIEW_TY, C_X + 4, C_H}};
        for (auto &t : tr)
            for (int k = 0; k < 2; k++)
                if (!(fabsf(fld<float>(c, t[k]) - p.v[(t[k] - C_MAT) / 4]) <= fld<float>(c, t[2]) * 0.25f)) cut = true;
        if (cut) return;
        g_cw.push_back({c, fld<u8>(c, C_DIRTY), v});
        for (int k = 0; k < NCAM; k++) v.v[k] = p.v[k] + (v.v[k] - p.v[k]) * a;
    });
    if (!cut) eachLayer(room, [&](void *l) {
        auto it = g_prevLayer.find(l);
        if (it == g_prevLayer.end()) return;
        put(g_lw, l, L_X, it->second.first, a, 400, false);
        put(g_lw, l, L_Y, it->second.second, a, 400, false);
    });
    eachInst(room, [&](void *i) {
        auto it = g_prev.find(i);
        if (it == g_prev.end()) return;
        const Inst &s = it->second;
        size_t n0 = g_fw.size();
        float dx = fld<float>(i, I_X) - s.f[0], dy = fld<float>(i, I_Y) - s.f[1];
        bool jump = cut || !(fabsf(dx) <= 250 && fabsf(dy) <= 250);
        if (!jump) {
            put(g_fw, i, I_X, s.f[0], a, 250, true);
            put(g_fw, i, I_Y, s.f[1], a, 250, true);
        }
        float cang = fld<float>(i, I_ANGLE), da = cang - s.f[2];
        da -= 360.f * floorf((da + 180.f) / 360.f);
        if (da != 0 && fabsf(da) < 60) {
            float *p = &fld<float>(i, I_ANGLE), v = cang - da * (1 - a);
            g_fw.push_back({p, cang, v, i});
            *p = v;
        }
        if (fld<int>(i, I_SPRITE) == s.sprite) {
            // a sign change is the sprite turning around, not a scale animation
            if (s.f[3] * fld<float>(i, I_XSCALE) > 0) put(g_fw, i, I_XSCALE, s.f[3], a, 0.5f, true);
            if (s.f[4] * fld<float>(i, I_YSCALE) > 0) put(g_fw, i, I_YSCALE, s.f[4], a, 0.5f, true);
            float cur = fld<float>(i, I_INDEX), b = a, d = cur - s.f[5];
            if (float *shown = fld<float *>(i, I_SKELETON)) {
                // A skeleton already posed ahead of this frame keeps that pose until the frames catch
                // up: to move one back, the runtime plays the whole animation once.
                float k = d ? (*shown - s.f[5]) / d : 0;
                if (k > b && k <= 1.001f) b = k < 1 ? k : 1;
            }
            put(g_fw, i, I_INDEX, s.f[5], b, 2.f, true);
        }
        if (g_fw.size() != n0) g_flags.push_back({i, fld<u32>(i, I_FLAGS)});
        if (!jump) for (int k = 0; k < NPOSE; k++) {
            if (!(s.have >> k & 1)) continue;
            RValue *v = findVar(i, at<int>(kPose[k].idRva));
            if (!v || (v->kind & 0xffffff) != 0) continue;
            double cur = v->d, d = cur - s.pose[k];
            if (d == 0 || !(fabs(d) <= kPose[k].maxDelta)) continue;
            if (kPose[k].maxDelta < 1 && cur * s.pose[k] <= 0) continue;
            double w = s.pose[k] + d * a;
            g_pw.push_back({i, &v->d, cur, w});
            v->d = w;
        }
    });
}

static void restoreInterp() {
    if (g_fw.empty() && g_lw.empty() && g_pw.empty() && g_cw.empty()) return;
    // Drawing can destroy an instance, so touch only those still in the room.
    static std::unordered_map<void *, char> live;
    live.clear();
    void *room = at<void *>(G_ROOM);
    if (room) eachInst(room, [](void *i) { live[i] = 1; });
    for (auto &w : g_fw) if (live.count(w.inst) && *w.p == w.wrote) *w.p = w.cur;
    for (auto &w : g_pw) if (live.count(w.inst) && *w.p == w.wrote) *w.p = w.cur;
    for (auto &f : g_flags) if (live.count(f.first)) fld<u32>(f.first, I_FLAGS) |= f.second & FLAG_BBOX_DIRTY;
    for (auto &w : g_lw) if (*w.p == w.wrote) *w.p = w.cur;
    for (auto &w : g_cw) { fld<Cam>(w.cam, C_MAT) = w.cur; fld<u8>(w.cam, C_DIRTY) |= w.dirty; }
    g_fw.clear(); g_lw.clear(); g_pw.clear(); g_cw.clear(); g_flags.clear();
}

// Rolls back numeric variables changed by draw code in the additional frames.
struct Saved { void *obj; RValue *v; RValue val; };
static std::vector<Saved> g_vars;
static u8 g_rng[0x48];
static u32 g_rngSeed;
static void saveVars() {
    g_vars.clear();
    auto add = [](void *o) {
        VarMap *m = fld<VarMap *>(o, I_VARS);
        if (!m || !m->e) return;
        for (u32 i = 0; i <= m->mask; i++)
            if (m->e[i].hash && m->e[i].v && scalar(m->e[i].v)) g_vars.push_back({o, m->e[i].v, *m->e[i].v});
    };
    if (void *g = at<void *>(G_GLOBAL)) add(g);
    if (void *room = at<void *>(G_ROOM)) eachInst(room, add);
    memcpy(g_rng, B + G_RNG, sizeof g_rng);
    g_rngSeed = at<u32>(G_RNG_SEED);
}
static void restoreVars() {
    static std::unordered_map<void *, char> live;
    live.clear();
    live[at<void *>(G_GLOBAL)] = 1;
    if (void *room = at<void *>(G_ROOM)) eachInst(room, [](void *i) { live[i] = 1; });
    void *last = 0;
    bool ok = false;
    for (auto &s : g_vars) {
        if (s.obj != last) last = s.obj, ok = live.count(last) != 0;
        if (ok && scalar(s.v)) *s.v = s.val;
    }
    memcpy(B + G_RNG, g_rng, sizeof g_rng);
    at<u32>(G_RNG_SEED) = g_rngSeed;
}

// ---------------------------------------------------------------- skeleton animation events
// The runtime advances skeletons while drawing, and that is when it runs the game's animation events
// (end of a slide, moment of an attack). They change the game's state, so they must not run on
// interpolated values nor be rolled back with an additional frame: keep them and run them right after it.
struct SpineEventData { const char *name; void *pad; const char *str; };
struct SpineEvent { SpineEventData *data; int pad, i; float f; int pad2; const char *str; };
struct SpineEntry { u8 pad[0x30]; int track; u8 pad2[0x100]; };
typedef void (*FnAnimEvent)(void *state, int type, SpineEntry *entry, SpineEvent *ev);
struct AnimEvent { void *inst; int track; SpineEvent ev; };
static std::vector<AnimEvent> g_events;
static bool g_deferEvents;
static void hookAnimEvent(void *state, int type, SpineEntry *entry, SpineEvent *ev) {
    void *inst = at<void *>(G_SKELETON_INST);
    if (g_deferEvents && type == 5) {
        if (ev && ev->data && inst && !at<u8>(G_SKELETON_SEEN)) g_events.push_back({inst, entry->track, *ev});
        return;
    }
    ((FnAnimEvent)(B + FN_ANIM_EVENT))(state, type, entry, ev);
}
static void runEvents() {
    g_deferEvents = false;
    std::vector<AnimEvent> evs;
    evs.swap(g_events);
    for (auto &e : evs) {
        void *room = at<void *>(G_ROOM);
        bool live = false;
        if (room) eachInst(room, [&](void *i) { live |= i == e.inst && !(fld<u32>(i, I_FLAGS) & 0x100003); });
        if (!live) continue;
        void *inst = at<void *>(G_SKELETON_INST);
        u8 seen = at<u8>(G_SKELETON_SEEN);
        SpineEntry entry = {};
        entry.track = e.track;
        at<void *>(G_SKELETON_INST) = e.inst;
        at<u8>(G_SKELETON_SEEN) = 0;
        ((FnAnimEvent)(B + FN_ANIM_EVENT))(0, 5, &entry, &e.ev);
        at<void *>(G_SKELETON_INST) = inst;
        at<u8>(G_SKELETON_SEEN) = seen;
    }
}

// ---------------------------------------------------------------- frame pacing
static double g_tick, g_T = 1 / 60.0, g_slot, g_frameDt = 1 / 60.0, g_lastPresent;
static bool g_drew;
static u64 g_nTick, g_nFrame;
static double g_worst;

static float alphaAt(double t) {
    // No room for additional frames: same picture as the original. A limit near 60 still needs blending.
    if (g_frameDt > g_T * 0.9 && !(cfgFps > 0 && 1 / cfgFps > g_T * 0.9)) return 1;
    double a = (t - g_tick) / g_T;       // linear in real time, so motion is even at any frame rate
    return a < 0 ? 0.f : a > 1 ? 1.f : (float)a;
}
static double nextSlot() {
    double t = now();
    return cfgFps > 0 && g_slot > t ? g_slot : t;
}
// Frame times, measured where the limiter releases each frame.
static double g_ftSum, g_ftSq, g_ftMin = 1, g_ftMax, g_release;
static u64 g_ftN;
static void present(double slot) {
    if (cfgFps > 0) {
        waitUntil(slot);
        double t = now(), p = 1 / cfgFps;
        // Keep the even grid, but never follow a late frame with one short enough to leave the VRR range.
        g_slot = slot + p < t + p * 0.97 ? t + p * 0.97 : slot + p;
    }
    double r = now(), f = r - g_release;
    g_release = r;
    if (f < 0.25) {
        g_ftSum += f; g_ftSq += f * f; g_ftN++;
        if (f < g_ftMin) g_ftMin = f;
        if (f > g_ftMax) g_ftMax = f;
    }
    // Plain Present path: this DLL does the timing, the game's VSync option still applies.
    at<u8>(G_SLEEP_TIMING) = 1;
    if (at<int>(G_TIMING_METHOD) == 2) at<int>(G_TIMING_METHOD) = 1;
    ((FnFlip)(B + FN_FLIP))(1);
    double t = now(), d = t - g_lastPresent;
    g_lastPresent = t;
    if (d > g_worst) g_worst = d;
    if (d < 0.1) g_frameDt += (d - g_frameDt) * 0.1;
    g_nFrame++;
}

// ---------------------------------------------------------------- refresh rate of the game's monitor
static BOOL CALLBACK findWindow(HWND h, LPARAM out) {
    DWORD pid;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
    *(HWND *)out = h;
    return FALSE;
}
static double monitorHz() {
    HWND w = 0;
    EnumWindows(findWindow, (LPARAM)&w);
    if (!w) return 0;
    MONITORINFOEXW mi;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi)) return 0;
    // Exact rate (143.98 and not 144), when Windows can tell it.
    UINT32 np = 0, nm = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) == ERROR_SUCCESS && np && nm) {
        std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
        std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), 0) == ERROR_SUCCESS)
            for (UINT32 i = 0; i < np; i++) {
                DISPLAYCONFIG_SOURCE_DEVICE_NAME n = {};
                n.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
                n.header.size = sizeof n;
                n.header.adapterId = paths[i].sourceInfo.adapterId;
                n.header.id = paths[i].sourceInfo.id;
                auto &f = paths[i].targetInfo.refreshRate;
                if (DisplayConfigGetDeviceInfo(&n.header) == ERROR_SUCCESS && f.Denominator &&
                    !wcscmp(n.viewGdiDeviceName, mi.szDevice)) return (double)f.Numerator / f.Denominator;
            }
    }
    DEVMODEW dm = {};
    dm.dmSize = sizeof dm;
    if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) return dm.dmDisplayFrequency;
    return 0;
}
static DWORD WINAPI watchMonitor(void *) {
    double last = 0;
    for (;; Sleep(last ? 2000 : 250)) {
        double hz = monitorHz();
        if (hz < 30 || hz > 2000 || fabs(hz - last) < 0.01) continue;
        last = hz;
        cfgFps = hz * 0.95;
        wlog("Monitor %.2f Hz: limit %.2f FPS", hz, cfgFps);
    }
}

// ---------------------------------------------------------------- player movement in smaller parts
// The player's step event ends its movement in the Collision script, which moves by hsp * global.fr
// and vsp. The first part runs there, the others between this step and the next one. Speeds, timers,
// input and random events are still computed once per step, so the sum matches the original.
typedef RValue *(*FnScript)(void *self, void *other, RValue *result, int argc, RValue **argv);
struct Move { void *self; double hsp, vsp; };
static std::vector<Move> g_moves; // movement still to finish in this step
static int g_part;                // parts done in this step
static void *g_player;
static float g_shownX, g_shownY;  // player position after the step, which is what the frames show
static u64 g_nMove;

static double *realVar(void *obj, u32 idRva) {
    RValue *v = obj ? findVar(obj, at<int>(idRva)) : 0;
    return v && (v->kind & 0xffffff) == 0 ? &v->d : 0;
}
static float g_trail[3]; // player y before each of the previous parts, newest first

static RValue *moveScript(void *self, void *other, RValue *res, int argc, RValue **argv) {
    FnScript fn = (FnScript)(B + FN_COLLISION);
    double *fr = realVar(at<void *>(G_GLOBAL), ID_FR), *vsp = realVar(self, ID_VSP);
    g_nMove++;
    if (cfgSub < 2 || !fr || !vsp) return fn(self, other, res, argc, argv);
    double fr0 = *fr, v0 = *vsp, part = v0 / cfgSub;
    float y = fld<float>(self, I_Y), back = (float)(v0 - part);
    // The player just fell from there, so that place is free.
    bool shifted = v0 > 2 && fabsf(y - g_trail[cfgSub - 2] - back) < 2;
    g_trail[2] = g_trail[1]; g_trail[1] = g_trail[0]; g_trail[0] = y;
    *fr = fr0 / cfgSub;
    if (shifted) {
        // Falling: keep the real vsp, because the landing effects depend on it, and start higher instead.
        ((void (*)(void *, float, float))(B + FN_SET_POS))(self, fld<float>(self, I_X), y - back);
        fn(self, other, res, argc, argv);
    } else {
        *vsp = part;
        fn(self, other, res, argc, argv);
        vsp = realVar(self, ID_VSP);
        if (vsp && *vsp == part) *vsp = v0;
    }
    if ((fr = realVar(at<void *>(G_GLOBAL), ID_FR))) *fr = fr0;
    return res;
}
static RValue *hookCollision(void *self, void *other, RValue *res, int argc, RValue **argv) {
    moveScript(self, other, res, argc, argv);
    double *h = realVar(self, ID_HSP), *v = realVar(self, ID_VSP);
    if (cfgSub > 1 && h && v) g_moves.push_back({self, *h, *v});
    return res;
}
static void movePart() {
    g_part++;
    if (g_moves.empty() || at<int>(G_NEWROOM) != -1) return;
    void *room = at<void *>(G_ROOM);
    for (auto &m : g_moves) {
        bool live = false;
        if (room) eachInst(room, [&](void *i) { live |= i == m.self && !(fld<u32>(i, I_FLAGS) & 0x100003); });
        double *h = realVar(m.self, ID_HSP), *v = realVar(m.self, ID_VSP);
        if (!live || !h || !v) continue;
        // Finish with the speed this movement started with, and keep only what the collision changed.
        double h0 = *h, v0 = *v;
        *h = m.hsp; *v = m.vsp;
        RValue res = {};
        res.kind = 5;
        moveScript(m.self, m.self, &res, 0, 0);
        h = realVar(m.self, ID_HSP); v = realVar(m.self, ID_VSP);
        if (h) { double r = *h; if (r == m.hsp) *h = h0; m.hsp = r; }
        if (v) { double r = *v; if (r == m.vsp) *v = v0; m.vsp = r; }
    }
}
static void finishMoves() {
    while (g_part < cfgSub) movePart();
}
// The frames show the player where the step left it, like every other object.
struct ShownPos {
    void *p = 0; float x = 0, y = 0;
    ShownPos() {
        if (!g_player || g_part < 2) return;
        void *room = at<void *>(G_ROOM);
        if (room) eachInst(room, [&](void *i) { if (i == g_player) p = i; });
        if (!p) return;
        x = fld<float>(p, I_X); y = fld<float>(p, I_Y);
        fld<float>(p, I_X) = g_shownX; fld<float>(p, I_Y) = g_shownY;
        fld<u32>(p, I_FLAGS) |= FLAG_BBOX_DIRTY;
    }
    ~ShownPos() {
        void *room = at<void *>(G_ROOM);
        if (!p || !room) return;
        bool live = false;
        eachInst(room, [&](void *i) { live |= i == p; });
        if (!live) return;
        fld<float>(p, I_X) = x; fld<float>(p, I_Y) = y;
        fld<u32>(p, I_FLAGS) |= FLAG_BBOX_DIRTY;
    }
};

static double g_stepStart, g_lead = 0.004; // time a step and its first frame need
// With VSync off the engine presents with tearing allowed, which is what lets VRR work in a borderless window.
// The swap chain has to be created that way, so ask for the same reset the game's own option asks for.
static void keepVsyncOff() {
    if (cfgVsync || (!at<u8>(G_VSYNC) && at<u8>(G_ALLOW_TEARING))) return;
    at<u8>(G_VSYNC) = 0;
    at<u8>(G_ALLOW_TEARING) = 1;
    at<int>(G_DISPLAY_RESET) = 1;
}
static bool g_skip;                         // no frame is due during this step (limit below 60)
static void hookStep() {
    keepVsyncOff();
    g_stepStart = now();
    g_skip = cfgFps > 0 && g_slot >= g_tick + g_T && g_slot < g_tick + 4 * g_T;
    finishMoves();
    capturePrev();
    if (g_player) {
        auto it = g_prev.find(g_player);
        if (it != g_prev.end()) it->second.f[0] = g_shownX, it->second.f[1] = g_shownY;
    }
    g_canInterp = true;
    g_drew = false;
    g_moves.clear();
    g_player = 0;
    g_part = 1;
    ((FnV)(B + FN_STEP))();
    if (!g_moves.empty() && at<int>(G_NEWROOM) == -1) {
        void *p = g_moves[0].self, *room = at<void *>(G_ROOM);
        if (room) eachInst(room, [&](void *i) { if (i == p) g_player = p; });
        if (g_player) g_shownX = fld<float>(p, I_X), g_shownY = fld<float>(p, I_Y);
    }
    g_nTick++;
}

static void hookDraw() {
    if (g_skip) return;
    g_slot = nextSlot();
    applyInterp(alphaAt(g_slot));
    g_deferEvents = !g_fw.empty() || !g_pw.empty();
    ((FnV)(B + FN_DRAW))();
    restoreInterp();
    runEvents();
    g_drew = true;
    double c = (now() - g_stepStart) * 1.15 + 0.0004;
    g_lead = c > g_lead ? c : g_lead + (c - g_lead) * 0.02;
    if (g_lead > 0.012) g_lead = 0.012;
}

static u8 hookFlip(u8 mode) {
    double sp = ((FnSpeed)(B + FN_GET_SPEED))(B + G_TIMER);
    g_T = sp > 0 ? 1 / sp : 1 / 60.0;
    double deadline = g_tick + g_T;
    if (g_skip && at<int>(G_NEWROOM) == -1) {
        // nothing was drawn: keep the scene open for the next step
    } else if (!mode || !g_drew) ((FnFlip)(B + FN_FLIP))(mode);
    else {
        present(g_slot);
        static double cost = 0.002;
        while (at<int>(G_NEWROOM) == -1) {
            double slot = nextSlot();
            if (slot >= deadline - (cfgFps > 0 ? 0.0002 : cost)) break;
            if (g_part < cfgSub && now() >= g_tick + g_T * g_part / cfgSub) movePart();
            double t0 = now();
            long long dt = at<long long>(G_DELTA_TIME);
            at<long long>(G_DELTA_TIME) = 0; // text and cursor animation advance once per step
            saveVars();
            {
                ShownPos shown;
                applyInterp(alphaAt(slot));
                g_deferEvents = true;
                ((FnV)(B + FN_BEGIN))();
                ((FnV)(B + FN_DRAW))();
                restoreInterp();
            }
            restoreVars();
            at<long long>(G_DELTA_TIME) = dt;
            runEvents();
            double c = now() - t0;
            cost += ((c < g_T ? c : g_T) - cost) * 0.1;
            present(slot);
        }
    }
    finishMoves();
    // With a limit, the next step starts just in time for the next frame: even frames and fresh input.
    bool paced = cfgFps > 0 && g_slot >= deadline && g_slot < deadline + g_T;
    waitUntil(paced ? g_slot - g_lead : deadline);
    double t = now();
    g_tick = t - deadline > (cfgFps > 0 ? 2 : 1) * g_T ? t : deadline; // too slow for real time: slow down like the original
    at<long long>(G_FRAME_START) -= 1000000;    // this step has been timed, the engine must not wait again
    static double s0 = t;
    static u64 k0, f0, m0;
    if (cfgLog && t - s0 >= 5) {
        wlog("steps/s %.2f  fps %.1f  worst frame %.1f ms  vsync %d  instances %d  player moves/s %.1f", (g_nTick - k0) / (t - s0),
             (g_nFrame - f0) / (t - s0), g_worst * 1000, at<u8>(G_VSYNC), (int)g_prev.size(), (g_nMove - m0) / (t - s0));
        double n = g_ftN ? (double)g_ftN : 1, m = g_ftSum / n, v = g_ftSq / n - m * m;
        wlog("  limit %.2f  frame time %.3f ms  deviation %.3f ms  min %.3f  max %.3f", cfgFps, m * 1000,
             sqrt(v > 0 ? v : 0) * 1000, g_ftMin * 1000, g_ftMax * 1000);
        g_ftSum = g_ftSq = g_ftMax = 0; g_ftMin = 1; g_ftN = 0;
        s0 = t; k0 = g_nTick; f0 = g_nFrame; m0 = g_nMove; g_worst = 0;
    }
    return 1;
}

// ---------------------------------------------------------------- install
static bool callsTo(u32 site, u32 fn) {
    return B[site] == 0xe8 && site + 5 + *(int *)(B + site + 1) == fn;
}
static void *nearAlloc() {
    for (u64 a = ((u64)B + 0x4800000) & ~0xffffull; a < (u64)B + 0x70000000; a += 0x10000)
        if (void *p = VirtualAlloc((void *)a, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) return p;
    return 0;
}
// site is a call, or a lea of a function's address when at is the offset of its displacement
static void redirect(u32 site, void *fn, u8 *&stub, int at = 1) {
    memcpy(stub, "\xff\x25\0\0\0\0", 6);
    memcpy(stub + 6, &fn, 8);
    int rel = (int)(stub - (B + site + at + 4));
    DWORD o;
    VirtualProtect(B + site, at + 4, PAGE_EXECUTE_READWRITE, &o);
    memcpy(B + site + at, &rel, 4);
    VirtualProtect(B + site, at + 4, o, &o);
    FlushInstructionCache(GetCurrentProcess(), B + site, at + 4);
    stub += 16;
}

static void install() {
    B = (u8 *)GetModuleHandleW(0);
    auto *nt = (IMAGE_NT_HEADERS64 *)(B + ((IMAGE_DOS_HEADER *)B)->e_lfanew);
    if (nt->OptionalHeader.SizeOfImage < 0x4760000 || !callsTo(SITE_STEP, FN_STEP) || !callsTo(SITE_DRAW, FN_DRAW) ||
        !callsTo(SITE_FLIP, FN_FLIP) || memcmp(B + SITE_ANIM_EVENT, "\x48\x8d\x0d", 3) ||
        SITE_ANIM_EVENT + 7 + *(int *)(B + SITE_ANIM_EVENT + 3) != FN_ANIM_EVENT) {
        wlog("Unsupported WellDweller.exe version: nothing was changed.");
        return;
    }
    for (u32 site : kCollisionSites) if (!callsTo(site, FN_COLLISION)) cfgSub = 1;
    u8 *stub = (u8 *)nearAlloc();
    if (!stub) { wlog("Could not allocate memory near the game: nothing was changed."); return; }
    redirect(SITE_STEP, (void *)hookStep, stub);
    redirect(SITE_DRAW, (void *)hookDraw, stub);
    redirect(SITE_FLIP, (void *)hookFlip, stub);
    redirect(SITE_ANIM_EVENT, (void *)hookAnimEvent, stub, 3);
    if (cfgSub > 1) for (u32 site : kCollisionSites) redirect(site, (void *)hookCollision, stub);
    char lim[32] = "auto";
    if (!cfgAuto) snprintf(lim, sizeof lim, "%g", cfgFps);
    wlog("Active. Limit=%s (0 = unlimited) Interpolate=%d Physics=%d VSync=%s", lim, cfgInterp, 60 * cfgSub, cfgVsync ? "game" : "off");
    if (cfgAuto) if (HANDLE th = CreateThread(0, 0, watchMonitor, 0, 0, 0)) CloseHandle(th);
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);
    char p[MAX_PATH + 32];
    GetSystemDirectoryA(p, MAX_PATH);
    strcat(p, "\\version.dll");
    HMODULE real = LoadLibraryA(p);
    for (int i = 0; i < 17; i++) g_real[i] = real ? (void *)GetProcAddress(real, kNames[i]) : 0;
    GetModuleFileNameA(self, g_dir, MAX_PATH);
    if (char *s = strrchr(g_dir, '\\')) s[1] = 0;
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_qpf = (double)f.QuadPart;
    char v[32];
    snprintf(p, sizeof p, "%swdfps.ini", g_dir);
    GetPrivateProfileStringA("FPS", "Limit", "auto", v, sizeof v, p);
    cfgAuto = !_stricmp(v, "auto") || !_stricmp(v, "vrr");
    cfgFps = cfgAuto ? 0 : atof(v);
    if (cfgFps > 0 && cfgFps < 30) cfgFps = 30;
    cfgInterp = GetPrivateProfileIntA("FPS", "Interpolate", 1, p);
    int phys = GetPrivateProfileIntA("FPS", "Physics", 60, p);
    cfgSub = phys >= 240 ? 4 : phys >= 120 ? 2 : 1;
    cfgVsync = GetPrivateProfileIntA("FPS", "VSync", 0, p) != 0;
    cfgLog = GetPrivateProfileIntA("FPS", "Log", 0, p);
    install();
    return TRUE;
}

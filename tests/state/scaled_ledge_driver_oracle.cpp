// Oracle test of the HeroStateScaledAnimToLedgeLocal / JumpLocal drivers (port/state/scaled_ledge.cpp): the originals
// OnEnter 0x121f490 / 0x121ee30, batch A 0x1220630 / 0x121f100, batch B 0x1220750 / 0x121f170, land read 0x1220ba0,
// land probe 0x1220840, camera blend vf20 0x1220520, camera motion vf19 0x121ff90, OnExit 0x121f740 and
// CheckTransitions 0x121f7b0 / 0x121ee60 / 0x121f240 from Spider-Man2.exe, with the target basis 0x121cd20, JumpArcSolve 0xf3ba10 and the transition data
// constructors and the curve length, advance and point (0x310ec80, 0x3108c00, 0x310f440, on LS LedgePath curves from
// <recordings>/../gta/ledgepaths/gta_ledgepaths.tslp) running for real and the engine calls (base state, camera,
// camera curve objects, sweeps, clips, input, transition manager, tracker, RequestTransition) patched to logging stubs. The port runs on a copy of the same driver with a
// ScaledLedgeDriverWorld that logs the same way; its request methods build the data with the same constructors.
// Compares the 0x198-byte driver, the processor, the camera and transition manager objects, the results and the
// ordered call logs (with the request data), on random states.
// Needs the game files. Usage: state_scaled_ledge_driver_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "ledgeworld.h"
#include "msm2/state_scaled_ledge.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
};

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(10)) return at;
  if (r.chance(5)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}
uint8_t flagb(Rng& r) { return r.chance(50) ? 0 : r.chance(70) ? 1 : uint8_t(r.next()); }

enum Call : uint32_t {
  kResolve, kAdjust, kFlag, kBaseEnter, kEntityId, kCamApply, kCallback, kAdvance, kRefTick, kPathTick, kBaseB,
  kEventTime, kReady, kHit, kHitPos, kClip, kClipRoot, kClipDone, kSweep, kDuration, kCamBlend0, kCamRate, kBaseExit,
  kCamExit, kCurveFind, kCurveStop, kSprint, kPos, kIndoor, kRequest, kWallRun, kMount, kJumpDown, kFall, kLedgeJump,
  kFromEntity, kRel, kJB, kF3d0, kF3d8, kNearEnd, kEntObj, kPathHandle, kLayer, kCurveNew, kCurveGet, kCurveBuild,
  kCamPitch
};
enum Kind : uint32_t { kOverLedge, kBeamIdle, kLedgeVault, kScaledLedge };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x300] = {}, graph[0x100] = {}, ent[0x100] = {}, comp[0x80] = {}, inst[0x410] = {};
  alignas(16) uint8_t actor[0x100] = {}, camE[0x400] = {}, camP[0x400] = {}, tmE[0xb00] = {}, tmP[0xb00] = {};
  alignas(16) uint8_t input[0x10] = {}, inputHolder[0x60] = {}, binding[0x10] = {}, tracker[0x10] = {};
  alignas(16) uint8_t res[2][0x10] = {}, dummy[0x40] = {}, entObj[0x10] = {}, curveObj[0x10] = {};
  alignas(16) uint8_t mover[0x80] = {};
  const void* compVt[0x10] = {};
  const void* tmVt[0xc0] = {};
  Mat4 actorMat{}, identity{};
  const void* pathCls = nullptr;
  const void* procCls[2] = {};
  const void* baseCls = nullptr;
  const void* cls[4] = {};
  ScaledLedgeProc* procE = nullptr;
  ScaledLedgeDriver* dE = nullptr;
  ScaledLedgeDriver* dP = nullptr;
  LedgeRef* ledgeD = nullptr;
  bool resolve = false, hasComp = false, ready = false, hit[2] = {}, hasInst = false, hasCam = false, found = false;
  bool hasInput = false, hasBinding = false, sprint = false, indoor = false, ok[4] = {}, wallRun = false;
  bool mount = false, jumpDown = false, fall = false, nearEnd = false, hasEntObj = false, hasCurve = false;
  const ledge::CurveXform* curve = nullptr;
  uint32_t curveH = 0;
  const void* curveMgr = nullptr;
  uint32_t pathFlags = 0, entityId = 0, clipH = 0, sweepH[2] = {}, sjAnim = 0;
  int nSweep[2] = {};
  int who = 1;  // the side whose log the stubs write: the port world runs some originals too
  uint64_t path = 0, global = 0;
  uint8_t h24[8] = {}, h9c[8] = {};
  float eventTime = 0, now = 0, duration = 0, sjF14 = 0, sjG = 0, sjJG = 0;
  Vec3 padd{}, pdir{}, apos{}, hitPos[2]{}, root{};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
int g_calls[64], g_requests[4];
void call(int who, Call k) {
  val(who, uint32_t(k));
  g_calls[k] += who;
}
void need(bool ok) {
  if (!ok) std::abort();
}
void adjust(Vec3* point, Vec3* dir) {
  point->x += c.padd.x, point->y += c.padd.y, point->z += c.padd.z;
  *dir = c.pdir;
}
// The request data, without the bytes the constructors leave unwritten.
void log_request(int who, Kind kind, const uint8_t* data) {
  call(who, kRequest), val(who, uint32_t(kind));
  if (kind == kOverLedge) {
    uint8_t d[0xb0];
    std::memcpy(d, data, sizeof d);
    for (int b : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x93, 0x9b, 0xab}) d[b] = 0;
    d[0x9a] &= 3;
    put_bytes(who, d, sizeof d);
    return;
  }
  const size_t end = kind == kBeamIdle ? 0x4e : kind == kLedgeVault ? 0x48 : 0x6b;
  put_bytes(who, data, 5);
  put_bytes(who, data + 0x23, end - 0x23);
}

// The original's side.
MSABI void* s_resolve(const uint64_t* h) {
  need(*h == c.path);
  call(c.who, kResolve);
  return c.resolve ? c.ent : nullptr;
}
MSABI void* s_comp(uint8_t* list, const void* cls) {
  if (cls == c.pathCls) {
    need(list == c.ent + 0x80 || list == c.ent + 0x58);
    return c.hasComp ? c.comp : nullptr;
  }
  need((cls == c.procCls[0] || cls == c.procCls[1]) && (list == c.actor + 0x80 || list == c.actor + 0x58));
  return c.procE;
}
MSABI void s_vf60(void* comp, Vec3* point, Vec3* dir) {
  need(comp == c.comp);
  call(1, kAdjust);
  adjust(point, dir);
}
MSABI bool s_flag(void* comp, uint32_t bit) {
  need(comp == c.comp);
  call(1, kFlag), val(1, bit);
  return (c.pathFlags >> bit) & 1;
}
MSABI void s_baseenter(void* d, const void*) {
  need(d == c.dE);
  call(1, kBaseEnter);
}
MSABI uint32_t* s_entityid(const uint64_t* h, void*) {
  call(1, kEntityId), val(1, *h);
  return &c.entityId;
}
MSABI void s_camapply(void* cam, int z, const Vec3* start, int mode) {
  need(cam == c.camE && z == 0);
  call(1, kCamApply), val(1, *start), val(1, mode);
}
MSABI void s_callback(void* d, const uint8_t* desc) {
  need(d == c.dE);
  call(1, kCallback), put_bytes(1, desc, 0x10), put_bytes(1, desc + 0x10, 4), put_bytes(1, desc + 0x18, 0x14);
}
MSABI void s_advance(void* d, const void* cls, uint64_t k, float dt) {
  need(d == c.dE && cls == c.baseCls);
  call(1, kAdvance), val(1, k), val(1, dt);
}
MSABI void s_reftick(const void* ref) {
  need(ref == c.ledgeD);
  call(1, kRefTick);
}
MSABI void s_pathtick(void* ent) { call(1, kPathTick), val(1, uint8_t(ent != nullptr)); }
MSABI void s_baseb(void* d) {
  need(d == c.dE);
  call(1, kBaseB);
}
MSABI float s_eventtime(void* actor, uint32_t hash, int k) {
  need(actor == c.actor && hash == 0x3bff28c9 && k == 0);
  call(1, kEventTime);
  return c.eventTime;
}
MSABI bool s_ready(const uint32_t* h) {
  need(h == c.dE->landSweep);
  call(1, kReady);
  return c.ready;
}
MSABI void* s_result(uint32_t* h) {
  need(h == &c.dE->landSweep[0] || h == &c.dE->landSweep[1]);
  const int i = int(h - c.dE->landSweep);
  call(1, kHit), val(1, i), val(1, *h);
  *h = 0xffff;
  return c.hit[i] ? c.res[i] : nullptr;
}
MSABI const Vec3* s_hitpos(uint8_t* res, int k) {
  need((res == c.res[0] || res == c.res[1]) && k == 0);
  const int i = res == c.res[0] ? 0 : 1;
  call(1, kHitPos), val(1, i);
  return &c.hitPos[i];
}
MSABI uint32_t* s_clip(void* graph, uint32_t* h, uint32_t anim, int k) {
  need(graph == c.graph && k == 0);
  call(1, kClip), val(1, anim);
  *h = c.clipH;
  return h;
}
MSABI void* s_lookup(void*, uint32_t h) {
  need(h == c.clipH);
  return c.hasInst ? c.inst : nullptr;
}
MSABI void s_cliproot(void* inst, uint8_t* out, float t, float dur, uint64_t k) {
  need(inst == c.inst && k == 0);
  call(1, kClipRoot), val(1, t), val(1, dur);
  std::memcpy(out + 0x14, &c.root, 12);
}
MSABI void s_clipdone(void* graph, uint32_t h) {
  need(graph == c.graph);
  call(1, kClipDone), val(1, h);
}
MSABI void* s_dummy() { return c.dummy; }
MSABI uint32_t* s_sweep(void*, uint32_t*, void*, const Vec3* from, const Vec3* to, float radius, int two,
                        const char*) {
  call(1, kSweep), val(1, radius), val(1, *from), val(1, *to), val(1, uint8_t(two));
  return &c.sweepH[c.nSweep[1]++ & 1];
}
MSABI float s_duration(void* graph, int k) {
  need(graph == c.graph && k == 0);
  call(1, kDuration);
  return c.duration;
}
MSABI float s_now(void* graph, int k) {
  need(graph == c.graph && k == 0);
  return c.now;
}
MSABI void s_camblend0(void* x, int a, int b) {
  need(x == c.camE + 0x3a8);
  call(1, kCamBlend0), val(1, a), val(1, uint8_t(b));
}
MSABI void s_camrate(void* x, float rate) {
  need(x == c.camE + 0x3a8);
  call(1, kCamRate), val(1, rate);
}
MSABI void s_baseexit(void* d) {
  need(d == c.dE);
  call(1, kBaseExit);
}
MSABI void s_camexit(void* x, int a) {
  need(x == c.camE + 0x3a8);
  call(1, kCamExit), val(1, uint8_t(a));
}
MSABI void* s_curvefind(const uint32_t* h, uint32_t id) {
  need(h == &c.dE->camCurve);
  call(1, kCurveFind), val(1, id);
  return c.found ? c.curveObj : nullptr;
}
MSABI void s_curvestop(void* x) {
  need(x == c.curveObj);
  call(1, kCurveStop);
}
MSABI void* s_layer(void* graph, uint32_t anim) {
  need(graph == c.graph);
  call(1, kLayer), val(1, anim);
  return c.hasInst ? c.inst : nullptr;
}
MSABI uint32_t* s_curvenew(const void* mgr, uint32_t* out, uint64_t k) {
  need(mgr == c.curveMgr);
  call(1, kCurveNew), val(1, k);
  *out = c.curveH;
  return out;
}
MSABI const void* s_curveget(const uint32_t* h) {
  need(h == &c.dE->camCurve);
  call(1, kCurveGet), val(1, *h);
  return c.hasCurve ? c.curve : nullptr;
}
MSABI void s_curvebuild(const void* obj, const Vec3* pts, uint32_t n, uint32_t flag, const char* name) {
  need(obj == (c.hasCurve ? c.curve : nullptr) && (n == 3 || n == 4));
  need(!std::strcmp(name, "void __cdecl Hero::HeroStateScaledAnimToLedgeLocal::UpdateCameraMotion(float)"));
  call(1, kCurveBuild), val(1, n), put_bytes(1, pts, n * sizeof(Vec3)), val(1, flag);
}
MSABI void s_campitch(void* cam, float x, int k) {
  need(cam == c.camE);
  call(1, kCamPitch), val(1, x), val(1, k);
}
MSABI void* s_binding(void* input, const uint8_t* desc) {
  uint32_t action;
  std::memcpy(&action, desc + 0x14, 4);
  need(input == c.input && action == 0x83646ce7);
  return c.hasBinding ? c.binding : nullptr;
}
MSABI bool s_held(void* input, void* binding, int k) {
  need(input == c.input && binding == c.binding && k == 0);
  call(1, kSprint);
  return c.sprint;
}
MSABI const Vec3* s_pos(void* d) {
  need(d == c.dE);
  call(1, kPos);
  return &c.apos;
}
MSABI bool s_indoor(void* actor) {
  need(actor == c.actor);
  call(1, kIndoor);
  return c.indoor;
}
MSABI bool s_request(void* d, const void* cls, const uint8_t* data) {
  need(d == c.dE);
  int kind = 0;
  while (kind < 4 && c.cls[kind] != cls) ++kind;
  need(kind < 4);
  log_request(1, Kind(kind), data);
  g_requests[kind]++;
  return c.ok[kind];
}
MSABI bool s_wallrun(void* tm, uint32_t a, uint32_t b, uint32_t e, float f) {
  need(tm == c.tmE);
  call(1, kWallRun), val(1, a), val(1, b), val(1, e), val(1, f);
  return c.wallRun;
}
MSABI bool s_mount(void* tm, uint64_t a, uint64_t b, uint64_t e, uint64_t f, uint64_t g, uint64_t h) {
  need(tm == c.tmE);
  call(1, kMount), val(1, uint8_t(a)), val(1, uint8_t(b)), val(1, uint8_t(e)), val(1, uint8_t(f)), val(1, g),
      val(1, uint8_t(h));
  return c.mount;
}
MSABI bool s_jumpdown(void* tm, const uint8_t* data) {
  need(tm == c.tmE);
  call(1, kJumpDown), put_bytes(1, data, 0x1b);
  return c.jumpDown;
}
MSABI bool s_fall(void* tm, const Vec3* vel, uint64_t force, void* p) {
  need(tm == c.tmE);
  call(1, kFall), val(1, *vel), val(1, uint8_t(force)), val(1, uint8_t(p != nullptr));
  return c.fall;
}
MSABI void s_ledgejump(void* actor, int type, SwingJumpData* sj, float height) {
  need(actor == c.actor && type == 7);
  call(1, kLedgeJump), val(1, height);
  sj->anim = c.sjAnim, sj->f14 = c.sjF14, sj->gravity = c.sjG, sj->jumpGravity = c.sjJG;
}
MSABI uint8_t* s_fromentity(uint8_t* out, void* ent) {
  call(1, kFromEntity), val(1, uint8_t(ent != nullptr));
  std::memcpy(out, c.h24, 8);
  return out;
}
MSABI void s_rel(void* t, float a, float b) {
  need(t == c.tracker);
  call(1, kRel), val(1, a), val(1, b);
}
MSABI void s_jb(void* t, float a, float b) {
  need(t == c.tracker);
  call(1, kJB), val(1, a), val(1, b);
}
MSABI void s_f3d0(void* t, float a) {
  need(t == c.tracker);
  call(1, kF3d0), val(1, a);
}
MSABI void s_f3d8(void* t, float a) {
  need(t == c.tracker);
  call(1, kF3d8), val(1, a);
}
MSABI bool s_near_end(void* d, float t, int k) {
  need(d == c.dE && k == 0);
  call(1, kNearEnd), val(1, t);
  return c.nearEnd;
}
MSABI void* s_entobj(const uint32_t* id) {
  need(id == &c.dE->entity);
  call(1, kEntObj), val(1, *id);
  return c.hasEntObj ? c.entObj : nullptr;
}
MSABI uint8_t* s_pathhandle(uint8_t* out, void* obj) {
  call(1, kPathHandle), val(1, uint8_t(obj != nullptr));
  std::memcpy(out, c.h9c, 8);
  return out;
}

ts::Oracle* g_o;

struct ProcPort final : ScaledLedgeWorld {
  Mat4 ActorMatrix() override { return c.actorMat; }
  Vec3 ActorPosition() override { std::abort(); }
  bool PathAdjust(Vec3& point, Vec3& dir) override {
    call(0, kResolve);
    if (!c.resolve || !c.hasComp) return false;
    call(0, kAdjust);
    adjust(&point, &dir);
    return true;
  }
  void PathFlags(bool*, bool*) override { std::abort(); }
  void LedgePathOnEnter(const ScaledLedgeData&) override { std::abort(); }
  bool Clip(uint32_t) override { std::abort(); }
  float ClipLength() override { std::abort(); }
  bool Reswing(float*, uint32_t*, uint64_t*) override { std::abort(); }
  float Config(uint32_t) override { std::abort(); }
  Mat4 SampleBone(float) override { std::abort(); }
  Vec3 RootMotion() override { std::abort(); }
  void ClipDone() override { std::abort(); }
  void Activate() override { std::abort(); }
  void GraphReset() override { std::abort(); }
  void GraphVar(uint32_t, float) override { std::abort(); }
  void StartClip(uint32_t, float) override { std::abort(); }
  void Enter() override { std::abort(); }
  void Callbacks() override { std::abort(); }
};

struct Port final : ScaledLedgeDriverWorld {
  ScaledLedgeProc* proc;
  ProcPort procWorld;
  explicit Port(ScaledLedgeProc* p) : proc(p) {}

  bool resolved() {
    call(0, kResolve);
    return c.resolve;
  }
  // The request data the original builds, made with the same constructors and the ledge fill 0x12189b0.
  void fill(uint8_t* data) { g_o->fn<MSABI void (*)(void*, const void*)>(0x12189b0)(data, c.dP->ledge); }

  ScaledLedgeProc& Processor() override { return *proc; }
  ScaledLedgeWorld& ProcessorWorld() override { return procWorld; }
  Mat4 ActorMatrix() override { return c.actorMat; }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.apos;
  }
  bool PathComponent() override { return resolved() && c.hasComp; }
  bool PathFlag(uint32_t bit) override {
    call(0, kFlag), val(0, bit);
    return (c.pathFlags >> bit) & 1;
  }
  bool PathFlag78() override { return c.comp[0x78] & 0x80; }
  void BaseOnEnter(const ScaledLedgeData&) override { call(0, kBaseEnter); }
  uint32_t EntityId(const uint8_t* handle) override {
    uint64_t h;
    std::memcpy(&h, handle, 8);
    call(0, kEntityId), val(0, h);
    return c.entityId;
  }
  void CameraEnter(bool motion, Vec3* start) override {
    c.camP[0xd0] |= 0xa0;
    const uint32_t two = 2, mode = motion ? 3 : 1;
    if (motion) std::memcpy(start, c.camP + 0x1f0, 12);
    std::memcpy(c.camP + 0x80, &mode, 4);
    std::memcpy(c.camP + 0x84, &two, 4);
    if (motion) call(0, kCamApply), val(0, *start), val(0, 0x19);
  }
  void CameraMotionCallback() override {
    call(0, kCallback), val(0, uint64_t(0x141220820)), val(0, uint64_t(0)), val(0, uint32_t(0)), val(0, c.global),
        val(0, uint64_t(0)), val(0, uint32_t(0x10101));
  }
  void BaseUpdateA(float dt) override {
    call(0, kAdvance), val(0, uint64_t(0)), val(0, dt);
    call(0, kRefTick);
    const bool ent = resolved();
    call(0, kPathTick), val(0, uint8_t(ent));
  }
  void BaseUpdateB(float dt) override {
    call(0, kAdvance), val(0, uint64_t(3)), val(0, dt);
    call(0, kBaseB);
  }
  float ExitEventTime() override {
    call(0, kEventTime);
    return c.eventTime;
  }
  bool LandSweepReady() override {
    call(0, kReady);
    return c.ready;
  }
  uint64_t LandResult(uint32_t* h) override {
    need(h == &c.dP->landSweep[0] || h == &c.dP->landSweep[1]);
    const int i = int(h - c.dP->landSweep);
    call(0, kHit), val(0, i), val(0, *h);
    *h = 0xffff;
    return c.hit[i] ? uint64_t(c.res[i]) : 0;
  }
  Vec3 LandHitPosition(uint64_t r) override {
    need(r == uint64_t(c.res[0]) || r == uint64_t(c.res[1]));
    const int i = r == uint64_t(c.res[0]) ? 0 : 1;
    call(0, kHitPos), val(0, i);
    return c.hitPos[i];
  }
  bool ClipRoot(uint32_t anim, float t, Vec3* root) override {
    call(0, kClip), val(0, anim);
    if (c.hasInst) {
      float dur;
      std::memcpy(&dur, c.inst + 0x400, 4);
      call(0, kClipRoot), val(0, t), val(0, dur);
      *root = c.root;
    }
    call(0, kClipDone), val(0, c.clipH);
    return c.hasInst;
  }
  uint32_t LandSweep(float radius, const Vec3& from, const Vec3& to) override {
    call(0, kSweep), val(0, radius), val(0, from), val(0, to), val(0, uint8_t(2));
    return c.sweepH[c.nSweep[0]++ & 1];
  }
  float LayerDuration() override {
    call(0, kDuration);
    return c.duration;
  }
  float LayerTime() override { return c.now; }
  bool LayerDone() override { return !(c.graph[0xa0] & 1) || (c.graph[0xa8] & 1); }
  void CameraBlend(float rate) override {
    call(0, kCamBlend0), val(0, 6), val(0, uint8_t(1));
    call(0, kCamRate), val(0, rate);
  }
  void BaseOnExit() override { call(0, kBaseExit); }
  void CameraExit() override {
    if (!c.hasCam) return;
    c.camP[0xd0] &= 0x5f;
    call(0, kCamExit), val(0, uint8_t(1));
  }
  void ReleaseCameraCurve(uint32_t h) override {
    call(0, kCurveFind), val(0, h & 0xffffff);
    if (c.found) call(0, kCurveStop);
  }
  bool CameraCurveLive(uint32_t h) override {
    call(0, kCurveFind), val(0, h & 0xffffff);
    return c.found;
  }
  uint32_t CameraCurveNew(const Vec3* pts, uint32_t n) override {
    call(0, kCurveNew), val(0, uint64_t(0));
    call(0, kCurveGet), val(0, c.curveH);
    call(0, kCurveBuild), val(0, n), put_bytes(0, pts, n * sizeof(Vec3)), val(0, 0u);
    return c.curveH;
  }
  const ledge::CurveXform* CameraCurve(uint32_t h) override {
    call(0, kCurveGet), val(0, h);
    return c.hasCurve ? c.curve : nullptr;
  }
  bool ClipPhase(uint32_t anim, float* phase) override {
    call(0, kLayer), val(0, anim);
    if (c.hasInst) std::memcpy(phase, c.inst + 0x3f4, 4);
    return c.hasInst;
  }
  float MoverRadius() override {
    float x;
    std::memcpy(&x, c.mover + 0x78, 4);
    return x;
  }
  void CameraMove(const Vec3& pos) override {
    call(0, kCamApply), val(0, pos), val(0, 1);
    call(0, kCamPitch), val(0, -1.0f), val(0, 0);
  }
  bool SprintHeld() override {
    if (!c.hasInput || !c.hasBinding) return false;
    call(0, kSprint);
    return c.sprint;
  }
  bool Indoor() override {
    call(0, kIndoor);
    return c.indoor;
  }
  bool RequestBeamIdle(uint32_t anim, bool timed) override {
    alignas(16) uint8_t data[0x50] = {};
    g_o->fn<MSABI void (*)(void*)>(0x1209010)(data);
    fill(data);
    data[0x48] = 1;
    data[0x4a] = timed;
    std::memcpy(data + 0x3c, &anim, 4);
    log_request(0, kBeamIdle, data);
    return c.ok[kBeamIdle];
  }
  bool WallRun() override {
    call(0, kWallRun), val(0, 3u), val(0, 0u), val(0, 0u), val(0, 0.0f);
    return c.wallRun;
  }
  bool SprintMount() override {
    call(0, kMount), val(0, uint8_t(1)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)),
        val(0, uint64_t(0)), val(0, uint8_t(0));
    return c.mount;
  }
  bool JumpDown(const Vec3& facing) override {
    uint8_t d[0x1b] = {};
    std::memcpy(d + 4, &facing, 12);
    call(0, kJumpDown), put_bytes(0, d, sizeof d);
    return c.jumpDown;
  }
  SwingJumpData LedgeJump(float height) override {
    call(0, kLedgeJump), val(0, height);
    SwingJumpData sj;
    sj.anim = c.sjAnim, sj.f14 = c.sjF14, sj.gravity = c.sjG, sj.jumpGravity = c.sjJG;
    return sj;
  }
  std::array<uint8_t, 8> PathEntityHandle() override {
    const bool ent = resolved();
    call(0, kFromEntity), val(0, uint8_t(ent));
    std::array<uint8_t, 8> h;
    std::memcpy(h.data(), c.h24, 8);
    return h;
  }
  bool RequestOverLedge(const OverLedgeData& d) override {
    log_request(0, kOverLedge, reinterpret_cast<const uint8_t*>(&d));
    return c.ok[kOverLedge];
  }
  void ReleaseBlend(float a, float b) override { call(0, kRel), val(0, a), val(0, b); }
  void JumpBlend(float a, float b) override { call(0, kJB), val(0, a), val(0, b); }
  void SetF3d0(float x) override { call(0, kF3d0), val(0, x); }
  void SetF3d8(float x) override { call(0, kF3d8), val(0, x); }
  void TmA88() override {
    const uint32_t two = 2;
    std::memcpy(c.tmP + 0xa88, &two, 4);
  }
  bool RequestScaledLedge(uint32_t anim, const Vec3& facing) override {
    alignas(16) uint8_t data[0x6c] = {};
    g_o->fn<MSABI void (*)(void*)>(0x121c460)(data);
    fill(data);
    std::memcpy(data + 0x54, &anim, 4);
    data[0x60] = 0, data[0x66] = 1, data[0x64] = 0;
    const Vec3 zero{0, 0, 0};
    c.who = 0;
    g_o->fn<MSABI void (*)(void*, const Vec3*)>(0x121d180)(data, &facing);
    g_o->fn<MSABI void (*)(void*, const Vec3*)>(0x121d260)(data, &zero);
    c.who = 1;
    data[0x67] = data[0x68] = 1;
    log_request(0, kScaledLedge, data);
    return c.ok[kScaledLedge];
  }
  bool RequestLedgeVault(const Vec3& vault) override {
    alignas(16) uint8_t data[0x48] = {};
    g_o->fn<MSABI void (*)(void*)>(0x1219c50)(data);
    fill(data);
    std::memcpy(data + 0x3c, &vault, 12);
    log_request(0, kLedgeVault, data);
    return c.ok[kLedgeVault];
  }
  bool Fall() override {
    call(0, kFall), val(0, Vec3{0, 0, 0}), val(0, uint8_t(1)), val(0, uint8_t(0));
    return c.fall;
  }
  bool AnimNearEnd(float t) override {
    call(0, kNearEnd), val(0, t);
    return c.nearEnd;
  }
  std::array<uint8_t, 8> EntityPathHandle() override {
    call(0, kEntObj), val(0, c.dP->entity);
    call(0, kPathHandle), val(0, uint8_t(c.hasEntObj));
    std::array<uint8_t, 8> h;
    std::memcpy(h.data(), c.h9c, 8);
    return h;
  }
  std::array<uint8_t, 8> EntityHandle() override {
    call(0, kEntObj), val(0, c.dP->entity);
    call(0, kFromEntity), val(0, uint8_t(c.hasEntObj));
    std::array<uint8_t, 8> h;
    std::memcpy(h.data(), c.h24, 8);
    return h;
  }
};

Vec3 rand_dir(Rng& r) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(3)) return {0.0f, r.chance(50) ? 0.0f : r.uni(-1, 1), 0.0f};
  const float a = r.uni(-3.2f, 3.2f);
  return {std::cos(a), pick(r, -0.3f, 0.3f), std::sin(a)};
}
Vec3 rand_vec(Rng& r, float lo, float hi) { return {pick(r, lo, hi), pick(r, lo, hi), pick(r, lo, hi)}; }
Mat4 rand_pose(Rng& r, float span) {
  const float yaw = r.uni(-3.2f, 3.2f), pitch = r.chance(50) ? 0.0f : r.uni(-0.5f, 0.5f);
  const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  Mat4 m{{{cy, 0, -sy, 0}, {sy * sp, cp, cy * sp, 0}, {sy * cp, -sp, cy * cp, 0}, {0, 0, 0, 1}}};
  m.r[3] = {r.uni(-span, span), r.uni(-span, span), r.uni(-span, span), 1};
  if (r.chance(5)) m.r[r.next() % 4].x = ext(r);
  if (r.chance(3)) m.r[r.next() % 3] = {0, 0, 0, 0};
  return m;
}
void rand_fill(Rng& r, void* p, size_t n) {
  for (size_t b = 0; b < n; ++b) static_cast<uint8_t*>(p)[b] = uint8_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_o = &o;
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_scaled_ledge_driver_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x34d2d20, (const void*)&s_resolve},   {0x29bd860, (const void*)&s_comp},
      {0x29bea20, (const void*)&s_comp},      {0xf9b220, (const void*)&s_flag},
      {0x1218fe0, (const void*)&s_baseenter}, {0x34d2e50, (const void*)&s_entityid},
      {0x1061090, (const void*)&s_camapply},  {0x29b9ef0, (const void*)&s_callback},
      {0x29ba030, (const void*)&s_advance},   {0xfaa060, (const void*)&s_reftick},
      {0xfa3f90, (const void*)&s_pathtick},   {0x119fae0, (const void*)&s_baseb},
      {0x3256ed0, (const void*)&s_eventtime}, {0x2beead0, (const void*)&s_ready},
      {0x2beea10, (const void*)&s_result},    {0x2bf1a40, (const void*)&s_hitpos},
      {0x28ce180, (const void*)&s_clip},      {0x28b6720, (const void*)&s_lookup},
      {0x28d79e0, (const void*)&s_cliproot},  {0x28cc150, (const void*)&s_clipdone},
      {0x2bcdee0, (const void*)&s_dummy},     {0x2be4170, (const void*)&s_dummy},
      {0x2bd6cd0, (const void*)&s_dummy},     {0x2bd6bc0, (const void*)&s_dummy},
      {0x2bd6b90, (const void*)&s_dummy},     {0x2c00900, (const void*)&s_sweep},
      {0x28cc330, (const void*)&s_duration},  {0x28cc750, (const void*)&s_now},
      {0xf7df50, (const void*)&s_camblend0},  {0xf7df10, (const void*)&s_camrate},
      {0x1219040, (const void*)&s_baseexit},  {0xf7bfc0, (const void*)&s_camexit},
      {0x2cf5d60, (const void*)&s_curvefind}, {0x2cf4590, (const void*)&s_curvestop},
      {0x29e1050, (const void*)&s_binding},   {0x29df9b0, (const void*)&s_held},
      {0x29ba760, (const void*)&s_pos},       {0x14543b0, (const void*)&s_indoor},
      {0x119fac0, (const void*)&s_request},   {0xf3ba60, (const void*)&s_ledgejump},
      {0x34d2ea0, (const void*)&s_fromentity}, {0xf33110, (const void*)&s_rel},
      {0xf33280, (const void*)&s_jb},         {0xf332d0, (const void*)&s_f3d0},
      {0xf32890, (const void*)&s_f3d8},       {0x3673e50, (const void*)&s_near_end},
      {0x28a8970, (const void*)&s_entobj},    {0x34d2b10, (const void*)&s_pathhandle},
      {0x28cc1a0, (const void*)&s_layer},     {0x2ce58f0, (const void*)&s_curvenew},
      {0x2cf5f70, (const void*)&s_curveget},  {0x29e86d0, (const void*)&s_curvebuild},
      {0x105f0e0, (const void*)&s_campitch},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<Mat4>(0xa019980) = c.identity;
  c.pathCls = &o.exe.ref<uint8_t>(0xb1f8b70);
  c.baseCls = &o.exe.ref<uint8_t>(0xb2386e0);
  c.cls[kOverLedge] = &o.exe.ref<uint8_t>(0xb2475b0);
  c.cls[kBeamIdle] = &o.exe.ref<uint8_t>(0xb237840);
  c.cls[kLedgeVault] = &o.exe.ref<uint8_t>(0xb2388e0);
  c.cls[kScaledLedge] = &o.exe.ref<uint8_t>(0xb238de0);
  c.global = o.exe.ref<uint64_t>(0xba5b4d0);
  c.curveMgr = &o.exe.ref<uint8_t>(0xc0bd340);
  std::ifstream tf(std::string(argv[1]) + "/../gta/ledgepaths/gta_ledgepaths.tslp", std::ios::binary);
  need(bool(tf));
  const std::vector<char> tslpFile{std::istreambuf_iterator<char>(tf), std::istreambuf_iterator<char>()};
  const tslp::LedgeWorld curves(tslpFile.data());
  const uint32_t nCurves = curves.view().header->path_count;
  const uint32_t overLedgeType = o.exe.ref<uint32_t>(0xb24762c);
  c.compVt[0x60 / 8] = (const void*)&s_vf60;
  const void* p = c.compVt;
  std::memcpy(c.comp, &p, 8);
  c.tmVt[0xb0 / 8] = (const void*)&s_fall;
  c.tmVt[0x320 / 8] = (const void*)&s_jumpdown;
  c.tmVt[0x348 / 8] = (const void*)&s_mount;
  c.tmVt[0x5c8 / 8] = (const void*)&s_wallrun;
  p = c.tmVt;
  std::memcpy(c.tmE, &p, 8);
  p = c.graph, std::memcpy(c.cache + 0x50, &p, 8);
  p = c.inputHolder, std::memcpy(c.cache + 0xa0, &p, 8);
  p = c.tracker, std::memcpy(c.cache + 0x250, &p, 8);
  p = c.mover, std::memcpy(c.cache + 0xf8, &p, 8);
  const uint8_t* vtLocal = &o.exe.ref<uint8_t>(0x54467a8);
  const uint8_t* vtJump = &o.exe.ref<uint8_t>(0x5446860);
  c.procCls[0] = &o.exe.ref<uint8_t>(0xb238de0);
  c.procCls[1] = &o.exe.ref<uint8_t>(0xb238ee0);

  using Fn = MSABI void (*)(void*);
  using Enter = MSABI void (*)(void*, const void*);
  using Batch = MSABI void (*)(void**, int, float);
  using Check = MSABI bool (*)(void*);
  auto o_enter = o.fn<Enter>(0x121f490);
  auto o_jenter = o.fn<Enter>(0x121ee30);
  auto o_batchA = o.fn<Batch>(0x1220630);
  auto o_jbatchA = o.fn<Batch>(0x121f100);
  auto o_batchB = o.fn<Batch>(0x1220750);
  auto o_jbatchB = o.fn<Batch>(0x121f170);
  auto o_read = o.fn<Fn>(0x1220ba0);
  auto o_probe = o.fn<Fn>(0x1220840);
  auto o_blend = o.fn<Fn>(0x1220520);
  auto o_exit = o.fn<Fn>(0x121f740);
  auto o_check = o.fn<Check>(0x121f7b0);
  auto o_jcheck = o.fn<Check>(0x121ee60);
  auto o_jover = o.fn<Check>(0x121f240);
  auto o_motion = o.fn<MSABI void (*)(void*, float)>(0x121ff90);
  static const char* names[] = {"0x121f490", "0x121ee30", "0x1220630", "0x121f100", "0x1220750", "0x121f170", "0x1220ba0",
                                "0x1220840", "0x1220520", "0x121f740", "0x121f7b0", "0x121ee60", "0x121f240", "0x121ff90"};
  constexpr int kSteps = 14;

  static ScaledLedgeDriver s0, de, dp;
  static ScaledLedgeProc q0, pe, pp;
  static LedgeRef ledgeD, ledgeP;
  static ScaledLedgeJumpData req;
  static uint8_t cam0[0x400], tm0[0xb00];
  int n_check[6] = {}, n_jump = 0, n_blend = 0, n_read = 0;
  for (int i = 0; i < n; ++i) {
    // The driver's ledge, the processor's copy of it, actor and lookups.
    std::memset(&ledgeD, 0, sizeof ledgeD);
    ledgeD.point = {r.uni(-100, 100), r.uni(-10, 60), r.uni(-100, 100)};
    ledgeD.normal = rand_dir(r);
    ledgeD.offset = rand_vec(r, -1, 1);
    c.path = r.next();
    std::memcpy(ledgeD.handle, &c.path, 8);
    ledgeD.t = pick(r, 0, 1);
    ledgeD.flag = flagb(r);
    ledgeP = ledgeD;
    ledgeP.flag = flagb(r), ledgeP.t = pick(r, 0, 1);
    if (r.chance(30)) ledgeP.point = rand_vec(r, -100, 100), ledgeP.normal = rand_dir(r);
    c.ledgeD = &ledgeD;
    c.actorMat = rand_pose(r, 1);
    c.actorMat.r[3] = {ledgeD.point.x + r.uni(-3, 3), ledgeD.point.y - r.uni(-1, 3), ledgeD.point.z + r.uni(-3, 3), 1};
    Mat4* am = r.chance(10) ? nullptr : &c.actorMat;
    std::memcpy(c.actor, &am, 8);
    if (!am) c.actorMat = c.identity;
    c.apos = r.chance(80) ? Vec3{c.actorMat.r[3].x, c.actorMat.r[3].y, c.actorMat.r[3].z} : rand_vec(r, -100, 100);
    for (uint8_t* obj : {c.actor, c.ent}) {
      const uint16_t w88 = r.chance(50) ? 0 : 1;
      std::memcpy(obj + 0x88, &w88, 2);
    }
    c.resolve = r.chance(80), c.hasComp = r.chance(80);
    c.comp[0x78] = uint8_t(r.next());
    c.pathFlags = uint32_t(r.next());
    c.padd = rand_vec(r, -1, 1), c.pdir = rand_dir(r);
    // Engine answers.
    c.entityId = uint32_t(r.next());
    c.eventTime = r.chance(30) ? -1.0f : pick(r, 0, 2);
    c.now = pick(r, 0, 2), c.duration = pick(r, 0, 2);
    c.ready = r.chance(60), c.hit[0] = r.chance(60), c.hit[1] = r.chance(60);
    for (Vec3& h : c.hitPos) {
      h = {ledgeD.point.x + pick(r, -12, 12), ledgeD.point.y + pick(r, -3, 3), ledgeD.point.z + pick(r, -12, 12)};
      if (r.chance(20)) h.y = r.uni(-1e4f, 1e4f);
    }
    if (r.chance(5)) c.hitPos[1].x = ledgeD.point.x, c.hitPos[1].z = ledgeD.point.z;
    c.clipH = uint32_t(r.next()), c.hasInst = r.chance(80);
    const float dur = pick(r, 0, 2);
    std::memcpy(c.inst + 0x400, &dur, 4);
    const float phase = r.chance(20) ? 1.0f : r.chance(10) ? std::nextafter(1.0f, 0.0f) : pick(r, 0, 1.3f);
    std::memcpy(c.inst + 0x3f4, &phase, 4);
    const float radius = r.chance(80) ? 0.4f : pick(r, 0, 1);
    std::memcpy(c.mover + 0x78, &radius, 4);
    c.hasCurve = r.chance(80), c.curve = &curves.xform(uint32_t(r.next() % nCurves)), c.curveH = uint32_t(r.next());
    c.root = rand_vec(r, -2, 2);
    c.sweepH[0] = uint32_t(r.next()), c.sweepH[1] = uint32_t(r.next());
    for (int j : {0xa0, 0xa8}) c.graph[j] = uint8_t(r.next());
    c.hasCam = r.chance(85), c.found = r.chance(60);
    c.hasInput = r.chance(85), c.hasBinding = r.chance(85), c.sprint = r.chance(50), c.indoor = r.chance(50);
    p = c.hasInput ? c.input : nullptr, std::memcpy(c.inputHolder + 0x50, &p, 8);
    for (bool& b : c.ok) b = r.chance(70);
    c.wallRun = r.chance(50), c.mount = r.chance(50), c.jumpDown = r.chance(50), c.fall = r.chance(50);
    c.nearEnd = r.chance(70), c.hasEntObj = r.chance(80);
    c.sjAnim = uint32_t(r.next()), c.sjF14 = pick(r, 0, 10), c.sjG = pick(r, 5, 40), c.sjJG = pick(r, 5, 40);
    rand_fill(r, c.h24, 8), rand_fill(r, c.h9c, 8);
    rand_fill(r, cam0, sizeof cam0);
    rand_fill(r, tm0 + 8, sizeof tm0 - 8);
    std::memcpy(tm0, c.tmE, 8);

    // The request.
    rand_fill(r, &req, sizeof req);
    for (uint8_t* b : {&req.d.ledgeBasis, &req.d.f61, &req.d.f62, &req.d.f65, &req.d.f66, &req.d.f68}) *b = flagb(r);
    if (r.chance(30)) req.d.hash2 = 0;

    // The processor (target basis and land probe fields).
    rand_fill(r, &q0, sizeof q0);
    std::memset(q0.base, 0, sizeof q0.base);
    p = c.actor, std::memcpy(q0.base + 0x10, &p, 8);
    q0.ledge = &ledgeP;
    q0.pathAdjust = r.chance(70) ? 0 : 1;
    q0.localTarget = r.chance(50) ? 0 : 1;
    q0.localPos = rand_vec(r, -1, 1);
    q0.localDir = r.chance(30) ? Vec3{-0.0f, -0.0f, -1.0f} : rand_dir(r);
    q0.awayDir = r.chance(50) ? Vec3{0, 0, 0} : rand_dir(r);
    q0.f2a1 = flagb(r);
    q0.tEnd = pick(r, 0, 2);

    // The driver.
    rand_fill(r, &s0, sizeof s0);
    std::memset(s0.base, 0, sizeof s0.base);
    p = c.actor, std::memcpy(s0.base + 0x10, &p, 8);
    p = c.tmE, std::memcpy(s0.base + 0x110, &p, 8);
    p = c.cache, std::memcpy(s0.base + 0x128, &p, 8);
    const float scale = r.chance(80) ? 1.0f : pick(r, 0, 2);
    std::memcpy(s0.base + 0x18, &scale, 4);
    s0.base[0x25] = r.chance(80) ? 1 : uint8_t(r.next());
    s0.ledge = &ledgeD;
    for (uint8_t* b : {&s0.beam, &s0.pathFlag9, &s0.f186, &s0.f187, &s0.camBlendDone}) *b = r.chance(50) ? 0 : 1;
    if (r.chance(50)) s0.pathFlag9 = 0;
    s0.exitAnim = r.chance(30) ? 0 : uint32_t(r.next());
    s0.exitTime = r.chance(10) ? 1e30f : r.chance(10) ? -1.0f : r.chance(20) ? c.now : pick(r, 0, 2);
    s0.landDist = near(r, 8.0f, 0, 12);
    s0.vault = rand_vec(r, -100, 100);
    s0.camCurve = r.chance(40) ? uint32_t(r.next()) & 0xffffff : uint32_t(r.next());
    for (uint8_t* b : {&s0.f188, &s0.f18c, &s0.f18d}) *b = flagb(r);
    // The camera start around the ledge, sometimes exactly over the curve's middle point (the 0.001 tests).
    s0.camStart = {ledgeD.point.x + pick(r, -3, 3), ledgeD.point.y + pick(r, -2, 3), ledgeD.point.z + pick(r, -3, 3)};
    if (r.chance(10)) {
      const float k = radius + 0.25f;
      s0.camStart.x = ledgeD.normal.x * k + ledgeD.point.x;
      if (r.chance(50)) s0.camStart.z = ledgeD.normal.z * k + ledgeD.point.z;
    }
    q0.yAcc = pick(r, -1, 1);
    // Heights: the ledge 0.2 above the actor and 1.5 above the vault point, exactly, around and away.
    const int h = int(r.next() % 4);
    if (h == 0) {
      ledgeD.point.y = 0.0f;
      const float a = r.chance(50) ? 0.2f : std::nextafter(0.2f, r.chance(50) ? 1.0f : 0.0f);
      c.apos.y = r.chance(70) ? -a : -pick(r, -1, 3);
      const float b = r.chance(50) ? 1.5f : std::nextafter(1.5f, r.chance(50) ? 2.0f : 0.0f);
      s0.vault.y = r.chance(70) ? -b : -pick(r, -1, 4);
    } else if (h == 1) {
      c.apos.y = ledgeD.point.y - r.uni(-1, 3);
      s0.vault.y = ledgeD.point.y - r.uni(-1, 4);
    }
    // Camera blend window: now at max(min(exit, duration) - 0.5, 0.05).
    if (r.chance(10)) {
      const float e = std::fmin(s0.exitTime, c.duration);
      c.now = std::fmax(e - 0.5f, 0.05f);
      if (r.chance(50)) c.now = std::nextafter(c.now, r.chance(50) ? 10.0f : -10.0f);
    }
    if (r.chance(5)) c.now = s0.exitTime - std::nextafter(0.001f, r.chance(50) ? 1.0f : 0.0f);

    const float dt = r.chance(5) ? ext(r) : r.uni(0.005f, 0.05f);
    for (int step = 0; step < kSteps; ++step) {
      const bool jump = step == 1 || step == 3 || step == 5 || step == 11 || step == 12;
      de = s0, dp = s0;
      const uint8_t* vt = jump ? vtJump : vtLocal;
      std::memcpy(de.base, &vt, 8), std::memcpy(dp.base, &vt, 8);
      pe = q0, pp = q0;
      c.procE = &pe, c.dE = &de, c.dP = &dp;
      std::memcpy(c.camE, cam0, sizeof cam0), std::memcpy(c.camP, cam0, sizeof cam0);
      std::memcpy(c.tmE, tm0, sizeof tm0), std::memcpy(c.tmP, tm0, sizeof tm0);
      p = step == 9 && !c.hasCam ? nullptr : c.camE, std::memcpy(c.cache + 0x108, &p, 8);
      for (int who = 0; who < 2; ++who) c.log[who].clear(), c.nSweep[who] = 0;
      Port port(&pp);
      bool re = false, rp = false;
      void* arr[2] = {&de, &de};
      switch (step) {
        case 0: o_enter(&de, &req.d), ScaledLedgeDriverOnEnter(dp, req.d, port); break;
        case 1: o_jenter(&de, &req), ScaledLedgeJumpOnEnter(dp, req, port); break;
        case 2: o_batchA(arr, 1, dt), ScaledLedgeDriverUpdateA(dp, dt, port); break;
        case 3: o_jbatchA(arr, 1, dt), ScaledLedgeDriverUpdateA(dp, dt, port); break;
        case 4: o_batchB(arr, 1, dt), ScaledLedgeDriverUpdateB(dp, dt, port); break;
        case 5: o_jbatchB(arr, 1, dt), ScaledLedgeDriverUpdateB(dp, dt, port); break;
        case 6: o_read(&de), ScaledLedgeLandRead(dp, port); break;
        case 7: o_probe(&de), ScaledLedgeLandProbe(dp, port); break;
        case 8: o_blend(&de), ScaledLedgeCameraBlend(dp, port); break;
        case 9: o_exit(&de), ScaledLedgeDriverOnExit(dp, port); break;
        case 10: re = o_check(&de), rp = ScaledLedgeCheckTransitions(dp, overLedgeType, port); break;
        case 11: re = o_jcheck(&de), rp = ScaledLedgeJumpCheckTransitions(dp, overLedgeType, port); break;
        case 12: re = o_jover(&de), rp = ScaledLedgeJumpOverLedge(dp, overLedgeType, port); break;
        case 13: o_motion(&de, dt), ScaledLedgeCameraMotion(dp, port); break;
      }
      char what[64];
      auto cmp = [&](const char* part, const void* a, const void* b, size_t len) {
        std::snprintf(what, sizeof what, "%s %s", names[step], part);
        if (std::memcmp(a, b, len))
          for (size_t x = 0; x < len; ++x)
            if (static_cast<const uint8_t*>(a)[x] != static_cast<const uint8_t*>(b)[x]) {
              std::fprintf(stderr, "  case %d: %s first differs at +%#zx\n", i, what, x);
              break;
            }
        k.eq_bytes({static_cast<const uint8_t*>(a), len}, {static_cast<const uint8_t*>(b), len}, what, i);
      };
      cmp("driver", &dp, &de, sizeof de);
      cmp("processor", &pp, &pe, sizeof pe);
      cmp("camera", c.camP, c.camE, sizeof c.camE);
      cmp("transition manager", c.tmP, c.tmE, sizeof c.tmE);
      cmp("result", &rp, &re, 1);
      std::snprintf(what, sizeof what, "%s calls", names[step]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      const bool layer = !(c.graph[0xa0] & 1) || (c.graph[0xa8] & 1) || c.now >= s0.exitTime;
      if (step == 10 && layer) {
        const float dyA = ledgeD.point.y - c.apos.y, dyS = ledgeD.point.y - s0.vault.y;
        n_check[s0.beam ? 0 : s0.pathFlag9 ? 1 : !(dyS > 1.5f) ? 2 : dyA > 0.2f ? 3 : 4]++;
        if (!s0.beam && !s0.pathFlag9 && (dyA == 0.2f || dyS == 1.5f)) n_check[5]++;
      }
      if (step == 11 && c.nearEnd) n_jump++;
      if (step == 8 && !s0.camBlendDone) n_blend++;
      if (step == 6 && c.ready) n_read++;
    }
  }
  std::fprintf(stderr, "%d cases: CheckTransitions past the layer gate: beam %d, wall run %d, vault-or-over %d, "
               "scaled ledge %d, over %d, at the 0.2 / 1.5 boundary %d; jump checks %d, camera blends %d, land "
               "reads %d\n", n, n_check[0], n_check[1], n_check[2], n_check[3], n_check[4], n_check[5], n_jump,
               n_blend, n_read);
  std::fprintf(stderr, "original calls: requests over ledge %d, beam idle %d, ledge vault %d, scaled ledge %d; sprint "
               "mount %d, jump down %d, wall run %d, fall %d, tracker %d, camera curve releases %d, camera motion %d, clip "
               "roots %d, land hits %d; vf19 curves built %d, curves followed %d, camera moves %d\n", g_requests[0], g_requests[1], g_requests[2], g_requests[3], g_calls[kMount],
               g_calls[kJumpDown], g_calls[kWallRun], g_calls[kFall], g_calls[kRel], g_calls[kCurveStop],
               g_calls[kCallback], g_calls[kClipRoot], g_calls[kHitPos], g_calls[kCurveBuild], g_calls[kCurveGet],
               g_calls[kCamPitch]);
  return k.report();
}

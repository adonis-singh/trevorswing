// Oracle test of HeroStateMeleeAirLocal's motion (port/state/melee_air.cpp, msm2/state_melee_air.h) against
// Spider-Man2.exe: the speed record 0x1465a30 / 0x1466b20 and its inits 0x1459c50 / 0x1459e40, RangeMap 0x1466550
// (all run for real), and the driver virtuals vf39 0x1244e60, vf40 0x12451a0, vf46 0x1245220, vf56 0x1245250 and vf57
// 0x1245be0 and vf48 0x1245d30 and the target space push 0x12462d0 with their engine callees patched to logging stubs (the base
// virtuals 0x12eac20 / 0x12eb0e0 / 0x12ed990 and the manager's 0x369f210 / 0x36a0970 / 0x369e370 / 0x36a1040 / 0x36a0f10 / 0x36a0c00
// stubbed too; 0x12ed210, Normalize 0x38a3d0 and BasisFromDirection 0x311d2f0 run for real), on random drivers with no, one or two
// targets, with and without the processor's manager (+0x498). Compares results, the driver (0x488 bytes) and the call logs. Needs the
// game files.
// Usage: state_melee_air_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

#include "msm2/state_melee_air.h"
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
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }
Vec3 vec(Rng& r, float m) { return {pick(r, -m, m), pick(r, -m, m), pick(r, -m, m)}; }

enum Call : uint32_t { kLoad = 1, kFloat, kFill, kPicker, kTimeTo, kStateType, kHeight, kBase40, kBase56, kPaused,
                       kStop, kVert, kCushion, kMove, kMotion, kRate, kPart, kLayer, kAligned, kTarget, kEntry, kMark, kF10,
                       kLocator, kLocation, kVertHit, kClip, kSlow, kResolve, kLock };

constexpr uint64_t kVertComp = 0xc22b320, kCushionComp = 0xae90720, kMeleeAirProc = 0xb23ada0, kSpaceComp = 0xae97840;
constexpr uint32_t kHeroId = 0x77;

struct Ctx {
  std::vector<uint8_t> log[2];
  uint64_t base = 0;
  alignas(16) uint8_t drv[0x500] = {}, cache[0x300] = {}, actor[0x100] = {}, proc[0x500] = {}, comp228[0x100] = {},
                      picker[0x340] = {}, moverComp[0x700] = {}, cushionComp[0x20] = {};
  alignas(16) Mat4 xf{};
  const void* procVt[0x20] = {};
  const void* drvVt[0x30] = {};
  alignas(16) AirCfg cfg{};
  MeleeAirStateType hst{};
  std::map<uint32_t, float> ranges;
  TransitionWindow fill{};
  bool hasMove = true, hasHst = true, procIsMelee = true, paused = false, cushion = true, vertOk = false;
  float timeTo = 0.0f, dy = 0.0f, tip = 0.0f;
  Vec3 baseOut{}, cushionOut{};
  // The manager and the target.
  alignas(16) uint8_t mgr[0xcb0] = {}, moveObj[0x100] = {}, def[0x300] = {}, part[0x344] = {}, checkerComp[0x20] = {}, entry[0x150] = {},
                      tgtActor[0x20] = {};
  alignas(16) Mat4 locator{};
  bool hasMgr = false, hasPart = false, aligned = false, hasTarget = false, checker = false, hasEntry = false, f10 = false;
  float rate = 0.0f, layer = 0.0f;
  Vec3 mgrDisp{}, mgrFace{}, tgtPos{}, heroPos{}, locPos{};
  alignas(16) uint8_t hitActor[0x100] = {}, botComp[0x10] = {};
  bool hitResolves = false, hitIsTarget = false, isBot = false;
  float clipValue = 0.0f;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) { val(who, uint32_t(k)); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

// ---- the original's side
MSABI void s_load(void* drv) {
  need(drv == c.drv);
  call(1, kLoad);
}
MSABI uint32_t* s_handle(void*, uint32_t* out, uint32_t) {
  *out = 7;
  return out;
}
MSABI void* s_lookup(void*, uint32_t) { return c.proc; }  // any non-null entity
MSABI void* s_cfgBegin(void* cfg, void*, void*, float, float) { return cfg; }
MSABI float s_cfgFloat(void*, uint32_t key) {
  call(1, kFloat), val(1, key);
  return c.ranges.at(key);
}
MSABI void s_fill(void* actor, TransitionWindow* w, void*, void*) {
  need(actor == c.actor);
  call(1, kFill);
  *w = c.fill;
}
MSABI void s_picker(void* p, const TransitionWindow* w, uint8_t follow) {
  need(p == c.picker && follow == 0);
  call(1, kPicker), val(1, *w);
}
MSABI float s_timeTo(void* actor, float t0, float t1) {
  need(actor == c.actor);
  call(1, kTimeTo), val(1, t0), val(1, t1);
  return c.timeTo;
}
MSABI void* s_move(const uint32_t* h) {
  need(h == reinterpret_cast<const uint32_t*>(c.drv + 0x3dc));
  call(1, kMove);
  return c.hasMove ? c.moveObj : nullptr;
}
MSABI void* s_hst(void* move) {
  need(move == c.moveObj);
  call(1, kStateType);
  return c.hasHst ? &c.hst : nullptr;
}
MSABI void* s_findcomp(void* list, void* cls) {
  if (list == c.hitActor + 0x58) {
    need(reinterpret_cast<uint64_t>(cls) - c.base == 0xad6ec60);
    return c.isBot ? c.botComp : nullptr;
  }
  need(list == c.actor + 0x58);
  const uint64_t k = reinterpret_cast<uint64_t>(cls) - c.base;
  if (k == kVertComp) {
    call(1, kHeight);
    return c.moverComp;
  }
  if (k == kSpaceComp) return c.checker ? c.checkerComp : nullptr;
  need(k == kCushionComp);
  return c.cushion ? c.cushionComp : nullptr;
}
MSABI uint32_t* s_ownerId(void* drv, uint32_t* out) {
  need(drv == c.drv);
  *out = kHeroId;
  return out;
}
MSABI Vec3* s_motion(void* mgr, uint32_t id, Vec3* disp, Vec3* face, void* extra) {
  need(mgr == c.mgr && id == kHeroId && !extra && !std::memcmp(face, &c.xf.r[2], 12));
  need(disp->x == 0.0f && disp->y == 0.0f && disp->z == 0.0f);
  call(1, kMotion);
  *disp = c.mgrDisp;
  *face = c.mgrFace;
  return disp;
}
MSABI float s_rate(void* mgr, uint32_t id, uint8_t which) {
  need(mgr == c.mgr && id == kHeroId && which == 0);
  call(1, kRate);
  return c.rate;
}
MSABI void* s_part(void* mgr, uint32_t id) {
  need(mgr == c.mgr && id == kHeroId);
  call(1, kPart);
  return c.hasPart ? c.part : nullptr;
}
MSABI float s_layer(void* graph, int layer) {
  need(graph == c.picker && layer == 0);
  call(1, kLayer);
  return c.layer;
}
MSABI bool s_aligned(void* mgr, uint32_t id) {
  need(mgr == c.mgr && id == kHeroId);
  call(1, kAligned);
  return c.aligned;
}
bool g_hit = false;  // inside 0x1246980: 0x28a8970 resolves the hit's target and the move's
MSABI void* s_target(const uint32_t* h) {
  if (g_hit) {
    call(1, kResolve), val(1, *h);
    if (h == reinterpret_cast<const uint32_t*>(c.drv + 0x3ac)) return c.hitIsTarget ? c.hitActor : c.tgtActor;
    return c.hitResolves ? c.hitActor : nullptr;
  }
  need(h == reinterpret_cast<const uint32_t*>(c.drv + 0x3ac));
  call(1, kTarget);
  return c.hasTarget ? c.tgtActor : nullptr;
}
MSABI void s_location(void* space, Vec3* pos) {  // 0x2afa310(+0x3b0, &pos)
  need(space == c.drv + 0x3b0 && !std::memcmp(pos, &c.tgtPos, 12));
  call(1, kLocation);
  *pos = c.locPos;
}
MSABI void s_vertHit(void* comp, uint32_t move, uint32_t target, uint32_t f1c, uint8_t zero) {
  need(comp == c.comp228 && zero == 0);
  call(1, kVertHit), val(1, move), val(1, target), val(1, f1c);
}
MSABI float s_clipValue(void* actor, uint32_t key, int zero) {
  need(actor == c.actor && zero == 0);
  call(1, kClip), val(1, key);
  return c.clipValue;
}
MSABI void s_slow(void* comp, int32_t channel, float t) {
  need(comp == c.picker && channel == 2);
  call(1, kSlow), val(1, t);
}
MSABI void s_lockBot(void* comp, void* actor, uint32_t a, float b, float b2, int32_t d) {
  need(comp == c.picker && actor == c.hitActor && a == 0x10000 && b == -1.0f && b2 == -1.0f && d == 4);
  call(1, kLock);
}
MSABI const Vec3* s_targetPos(void* a) {
  need(a == c.tgtActor);
  return &c.tgtPos;
}
MSABI const Vec3* s_heroPos(void* drv) {
  need(drv == c.drv);
  return &c.heroPos;
}
MSABI void* s_entry(void* comp, uint32_t id, int32_t which) {
  need(comp == c.checkerComp && which == -1);
  call(1, kEntry), val(1, id);
  return c.hasEntry ? c.entry : nullptr;
}
MSABI void s_mark(void* comp, uint32_t id, int32_t kind, int32_t which) {
  need(comp == c.checkerComp && which == -1);
  call(1, kMark), val(1, id), val(1, kind);
}
MSABI bool s_f10(void* mgr, uint32_t id) {
  need(mgr == c.mgr && id == kHeroId);
  call(1, kF10);
  return c.f10;
}
MSABI Mat4* s_locator(void* mgr, Mat4* out, uint32_t id, uint8_t which) {
  need(mgr == c.mgr && id == kHeroId && which == 0);
  call(1, kLocator);
  *out = c.locator;
  return out;
}
MSABI void* s_findcomp2(void*, void*) { std::abort(); }
MSABI void s_base40(void* drv, float dt) {
  need(drv == c.drv);
  call(1, kBase40), val(1, dt);
}
MSABI Vec3* s_base56(void* drv, Vec3* out, const Vec3* dir, float mag, const Vec3*, float, float, float) {
  need(drv == c.drv);
  call(1, kBase56), val(1, *dir), val(1, mag);
  *out = c.baseOut;
  return out;
}
MSABI bool s_paused(void* actor) {
  need(actor == c.actor);
  call(1, kPaused);
  return c.paused;
}
MSABI void* s_proc(void* list, int) {
  need(list == *reinterpret_cast<void**>(c.drv + 0x48));
  return c.proc;
}
MSABI uint64_t s_procClass(void* p) {
  need(p == c.proc);
  return c.base + (c.procIsMelee ? kMeleeAirProc : 0x1234);
}
MSABI bool s_isA(uint64_t ci, uint64_t want) { return ci == want; }
MSABI void* s_handleObj(void* h) {
  need(h == c.proc + 0x498 || reinterpret_cast<uint64_t>(h) == 0x498);
  return h == c.proc + 0x498 && c.hasMgr ? c.mgr : nullptr;
}
MSABI bool s_vert(void* comp, float* dy) {
  need(comp == c.comp228);
  call(1, kVert);
  *dy = c.dy;
  return c.vertOk;
}
MSABI Vec3* s_cushion(void* comp, Vec3* out, float dt, const Vec3* disp) {
  need(comp == c.cushionComp);
  call(1, kCushion), val(1, dt), val(1, *disp);
  *out = c.cushionOut;
  return out;
}
MSABI float s_tip(void* drv, int layer) {
  need(drv == c.drv && layer == 0);
  return c.tip;
}
MSABI const AirCfg* s_cfg(void* drv) {
  need(drv == c.drv);
  return &c.cfg;
}

// ---- the port's side
struct Port final : MeleeAirVf39Calls, MeleeAirMotionCalls, MeleeAirVf56Calls, MeleeAirHitCalls {
  bool TargetLocation(Vec3* pos) override {
    call(0, kTarget);
    if (!c.hasTarget) return false;
    call(0, kLocation);
    *pos = c.locPos;
    return true;
  }
  void VerticalHit(uint32_t move, uint32_t target, uint32_t f1c) override { call(0, kVertHit), val(0, move), val(0, target), val(0, f1c); }
  float ClipValue(uint32_t key) override {
    call(0, kClip), val(0, key);
    return c.clipValue;
  }
  void SlowMotion(float t) override { call(0, kSlow), val(0, t); }
  uint64_t Resolve(uint32_t handle) override {
    call(0, kResolve), val(0, handle);
    if (resolves++) return uint64_t(c.hitIsTarget ? c.hitActor : c.tgtActor);  // the second question is the move's own target
    return c.hitResolves ? uint64_t(c.hitActor) : 0;
  }
  bool MoveKeepsSpeed() override {
    call(0, kMove);
    return c.hasMove && c.def[0x451];
  }
  void LockBot(uint64_t actor) override {
    need(actor == uint64_t(c.hitActor));
    if (c.isBot) call(0, kLock);
  }
  int resolves = 0;
  bool Manager() override { return c.procIsMelee && c.hasMgr; }
  bool MoveSpaced() override {
    call(0, kMove);
    return c.hasMove && !c.def[0x1f2];
  }
  bool Aligned() override {
    call(0, kAligned);
    return c.aligned;
  }
  bool Target(Vec3* pos) override {
    call(0, kTarget);
    if (!c.hasTarget) return false;
    *pos = c.tgtPos;
    return true;
  }
  bool Checker() override { return c.checker; }
  const uint8_t* SpaceEntry() override {
    call(0, kEntry), val(0, *reinterpret_cast<uint32_t*>(c.drv + 0x3ac));
    return c.hasEntry ? c.entry : nullptr;
  }
  bool ManagerF10() override {
    call(0, kF10);
    return c.f10;
  }
  int32_t ManagerMode() override { return *reinterpret_cast<int32_t*>(c.mgr + 0xbb8); }
  Vec3 Locator() override {
    call(0, kLocator);
    return {c.locator.r[3].x, c.locator.r[3].y, c.locator.r[3].z};
  }
  Vec3 HeroPosition() override { return c.heroPos; }
  void SpaceMark() override { call(0, kMark), val(0, *reinterpret_cast<uint32_t*>(c.drv + 0x3ac)), val(0, int32_t(2)); }
  Vec3 ManagerMotion(Vec3* face) override {
    call(0, kMotion);
    if (face) *face = c.mgrFace;
    return c.mgrDisp;
  }
  float ManagerRate() override {
    call(0, kRate);
    return c.rate;
  }
  bool ParticipantTime(float* t) override {
    call(0, kPart);
    if (!c.hasPart || !(c.part[0x341] & 0x10)) return false;
    std::memcpy(t, c.part + 0x4c, 4);
    return true;
  }
  float LayerTime() override {
    call(0, kLayer);
    return c.layer;
  }
  float TimeBetween(float from, float to) override {
    call(0, kTimeTo), val(0, from), val(0, to);
    return c.timeTo;
  }
  const MeleeAirStateType* SnapType() override { return StateType(); }
  void LoadEntityConfig() override { call(0, kLoad); }
  float ClipRange(uint32_t key) override {
    call(0, kFloat), val(0, key);
    return c.ranges.at(key);
  }
  void FillWindow(TransitionWindow& w) override {
    call(0, kFill);
    w = c.fill;
  }
  int32_t VerticalMode() override { return *reinterpret_cast<int32_t*>(c.comp228 + 0x7c); }
  void PickerWindow(const TransitionWindow& w) override { call(0, kPicker), val(0, w); }
  float TimeTo(float t) override {
    call(0, kTimeTo), val(0, -1.0f), val(0, t);
    return c.timeTo;
  }
  const MeleeAirStateType* StateType() override {
    call(0, kMove);
    if (!c.hasMove) return nullptr;
    call(0, kStateType);
    return c.hasHst ? &c.hst : nullptr;
  }
  float Height() override {
    call(0, kHeight);
    float h;
    std::memcpy(&h, c.moverComp + 0x6e0, 4);
    return h;
  }
  float TimeInPhase() override { return c.tip; }
  bool Paused() override {
    call(0, kPaused);
    return c.paused;
  }
  Vec3 Base(const Vec3& dir, float mag) override {
    call(0, kBase56), val(0, dir), val(0, mag);
    return c.baseOut;
  }
  bool ProcessorStop() override { return c.procIsMelee && (c.proc[0x4e4] & 0x40); }
  bool VerticalOffset(float* dy) override {
    call(0, kVert);
    *dy = c.dy;
    return c.vertOk;
  }
  bool Cushion(float dt, Vec3* d) override {
    if (!c.cushion) return false;
    call(0, kCushion), val(0, dt), val(0, *d);
    *d = c.cushionOut;
    return true;
  }
};

void randomize(Rng& r) {
  for (size_t b = 0x18; b < 0x488; b++) c.drv[b] = uint8_t(r.next());
  put<uint64_t>(c.drv, uint64_t(c.drvVt));
  put<uint64_t>(c.drv + 0x10, uint64_t(c.actor));
  put<uint64_t>(c.drv + 0x48, uint64_t(c.proc + 0x100));  // the processor list (any pointer the stub checks)
  put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
  put<int32_t>(c.drv + 0x3a8, r.chance(40) ? 0 : r.chance(80) ? 1 : 2);
  AirMotionDriver& d = *reinterpret_cast<AirMotionDriver*>(c.drv);
  MeleeAirTail& t = *reinterpret_cast<MeleeAirTail*>(c.drv + 0x3a0);
  d.vy = pick(r, -30, 30);
  d.gravity = pick(r, 0, 40);
  d.f284 = r.chance(30) ? -1.0f : pick(r, -1, 1);
  d.vel = r.chance(10) ? Vec3{0, 0, 0} : vec(r, 20);
  if (r.chance(10)) d.vel.y = r.chance(50) ? 0.0f : -0.0f;
  t.vyOffset = r.chance(30) ? 1e30f : pick(r, -20, 20);
  t.flags = uint8_t(r.next());
  if (r.chance(50)) t.flags &= ~0x20;
  t.controlTime = pick(r, 0, 1);
  auto rec = [&](MeleeAirMotion& m) {
    m.dir = r.chance(50) ? Vec3{0, r.chance(50) ? 1.0f : -1.0f, 0} : vec(r, 1);
    m.speed = pick(r, 0, 20);
    m.accel = r.chance(10) ? 0.0f : -pick(r, 0, 30);
    m.disp = vec(r, 1);
  };
  rec(t.vert);
  rec(t.horiz);
  t.heading = vec(r, 1);
  AirDriver& ad = *reinterpret_cast<AirDriver*>(c.drv);
  ad.f268 = pick(r, 0, 2);
  ad.f294 = pick(r, 0, 2);
  c.drv[0x360] = r.chance(80) ? 0 : 1;

  for (size_t b = 0; b < sizeof c.actor; b++) c.actor[b] = uint8_t(r.next());
  put<uint64_t>(c.actor, uint64_t(&c.xf));
  put<uint16_t>(c.actor + 0x88, 0);
  for (int i = 0; i < 3; i++) c.xf.r[i] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), 0};
  put<uint64_t>(c.cache + 0x50, uint64_t(c.picker));  // graph (only +0x70 passed to the stubbed Handle_Get)
  put<uint64_t>(c.cache + 0x208, uint64_t(c.picker));
  put<uint64_t>(c.cache + 0x228, uint64_t(c.comp228));
  put<int32_t>(c.comp228 + 0x7c, int32_t(r.next() % 4));
  put<float>(c.moverComp + 0x6e0, pick(r, -2, 20));
  c.proc[0x4e4] = uint8_t(r.next());

  c.ranges.clear();
  for (uint32_t k : {0x737a70abu, 0x5c8c0ec0u, 0x34d4f71du}) c.ranges[k] = r.chance(30) ? -1.0f : pick(r, 0, 2);
  for (float& s : c.fill.start) s = pick(r, 0, 1.5f);
  c.fill.end = pick(r, 0, 2);
  c.fill.lockFrom = pick(r, 0, 2);
  c.fill.lockTo = pick(r, 0, 2);
  c.fill.combo = pick(r, 0, 2);
  c.fill.mask = uint32_t(r.next());
  c.hasMove = r.chance(90);
  c.hasHst = r.chance(90);
  c.hst = {};
  c.hst.maxResidualSpeed = r.chance(30) ? -1.0f : pick(r, 0, 5);
  c.hst.maxResidualDistance = r.chance(30) ? -1.0f : pick(r, 0, 5);
  c.timeTo = r.chance(10) ? -1.0f : pick(r, 0, 2);
  c.procIsMelee = r.chance(90);
  c.paused = r.chance(5);
  c.cushion = r.chance(80);
  c.vertOk = r.chance(50);
  c.dy = pick(r, -1, 1);
  c.tip = pick(r, 0, 2);
  c.baseOut = vec(r, 2);
  c.cushionOut = vec(r, 2);
  c.cfg.controlTime = pick(r, 0, 1);

  for (size_t b = 0; b < sizeof c.part; b++) c.part[b] = uint8_t(r.next());
  put<float>(c.part + 0x4c, pick(r, 0, 2));
  for (size_t b = 0; b < sizeof c.entry; b++) c.entry[b] = uint8_t(r.next());
  put<float>(c.entry + 0x10, r.chance(20) ? 1.5f : pick(r, 0, 2.5f));
  put<float>(c.entry + 0x14, pick(r, -1, 1));
  put<float>(c.entry + 0x18, r.chance(10) ? (r.chance(50) ? 0.1f : -0.1f) : pick(r, -0.15f, 0.15f));
  put<float>(c.entry + 0x1c, pick(r, -1, 1));
  if (r.chance(5)) put<float>(c.entry + 0x14, 0.0f), put<float>(c.entry + 0x1c, 0.0f);
  put<int32_t>(c.mgr + 0xbb8, r.chance(80) ? 2 : int32_t(r.next() % 8));
  put<uint64_t>(c.moveObj + 0x90, uint64_t(c.def));
  c.def[0x1f2] = r.chance(85) ? 0 : uint8_t(r.next());
  for (int i = 0; i < 4; i++) c.locator.r[i] = {pick(r, -2, 2), pick(r, -2, 2), pick(r, -2, 2), pick(r, -2, 2)};
  c.hasMgr = r.chance(65);
  c.hasPart = r.chance(85);
  c.aligned = r.chance(25);
  c.hasTarget = r.chance(85);
  c.checker = r.chance(85);
  c.hasEntry = r.chance(85);
  c.f10 = r.chance(15);
  c.rate = pick(r, -1, 3);
  c.layer = pick(r, 0, 2);
  c.mgrDisp = vec(r, 1);
  c.mgrFace = vec(r, 1);
  c.heroPos = vec(r, 50);
  c.tgtPos = r.chance(10) ? c.heroPos : Vec3{c.heroPos.x + pick(r, -3, 3), c.heroPos.y + pick(r, -3, 3), c.heroPos.z + pick(r, -3, 3)};
  c.locPos = r.chance(10) ? c.heroPos : Vec3{c.heroPos.x + pick(r, -3, 3), c.heroPos.y + pick(r, -3, 3), c.heroPos.z + pick(r, -3, 3)};
  if (r.chance(5)) c.locPos.x = c.heroPos.x;
  if (r.chance(5)) c.locPos.z = c.heroPos.z;
  put<uint16_t>(c.hitActor + 0x88, 0);
  c.hitResolves = r.chance(85);
  c.hitIsTarget = r.chance(60);
  c.isBot = r.chance(70);
  c.clipValue = r.chance(40) ? -1.0f : pick(r, 0, 2);
  c.def[0x451] = r.chance(70) ? 0 : uint8_t(r.next());
  c.hst.maxSnapXZ = r.chance(15) ? -1.0f : pick(r, 0, 2);
  c.hst.maxSnapY = r.chance(15) ? -1.0f : pick(r, 0, 2);
  MeleeAirTail& tt = *reinterpret_cast<MeleeAirTail*>(c.drv + 0x3a0);
  tt.targetTravel = r.chance(20) ? Vec3{0, 0, 0} : vec(r, 2);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_melee_air_oracle"};
  Rng r(1);
  c.base = o.exe.base;

  o.exe.patch_jump(0x12eac20, (const void*)&s_load);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x3256630, (const void*)&s_cfgBegin);
  o.exe.patch_jump(0x3256e90, (const void*)&s_cfgFloat);
  o.exe.patch_jump(0x1456490, (const void*)&s_fill);
  o.exe.patch_jump(0xfcabf0, (const void*)&s_picker);
  o.exe.patch_jump(0x3b68e0, (const void*)&s_timeTo);
  o.exe.patch_jump(0xfbe2c0, (const void*)&s_move);
  o.exe.patch_jump(0x1246220, (const void*)&s_hst);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findcomp);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findcomp2);
  o.exe.patch_jump(0x12eb0e0, (const void*)&s_base40);
  o.exe.patch_jump(0x12ed990, (const void*)&s_base56);
  o.exe.patch_jump(0x342a180, (const void*)&s_paused);
  o.exe.patch_jump(0x36743a0, (const void*)&s_proc);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handleObj);
  o.exe.patch_jump(0x1053150, (const void*)&s_vert);
  o.exe.patch_jump(0xafa230, (const void*)&s_cushion);
  o.exe.patch_jump(0x3673d20, (const void*)&s_tip);
  o.exe.patch_jump(0x29ba730, (const void*)&s_ownerId);
  o.exe.patch_jump(0x369f210, (const void*)&s_motion);
  o.exe.patch_jump(0x36a0970, (const void*)&s_rate);
  o.exe.patch_jump(0x369e370, (const void*)&s_part);
  o.exe.patch_jump(0x28cc750, (const void*)&s_layer);
  o.exe.patch_jump(0x36a1040, (const void*)&s_aligned);
  o.exe.patch_jump(0x28a8970, (const void*)&s_target);
  o.exe.patch_jump(0x378800, (const void*)&s_targetPos);
  o.exe.patch_jump(0x29ba760, (const void*)&s_heroPos);
  o.exe.patch_jump(0xb582f0, (const void*)&s_entry);
  o.exe.patch_jump(0xb59070, (const void*)&s_mark);
  o.exe.patch_jump(0x36a0f10, (const void*)&s_f10);
  o.exe.patch_jump(0x36a0c00, (const void*)&s_locator);
  o.exe.patch_jump(0x2afa310, (const void*)&s_location);
  o.exe.patch_jump(0x10533b0, (const void*)&s_vertHit);
  o.exe.patch_jump(0x3256ed0, (const void*)&s_clipValue);
  o.exe.patch_jump(0x10b9400, (const void*)&s_slow);
  o.exe.patch_jump(0xf272a0, (const void*)&s_lockBot);
  put<uint64_t>(c.cache + 0x178, uint64_t(c.picker));
  put<uint64_t>(c.cache + 0x1a8, uint64_t(c.picker));
  c.procVt[0x48 / 8] = (const void*)&s_procClass;
  put<uint64_t>(c.proc, uint64_t(c.procVt));
  c.drvVt[0xa0 / 8] = (const void*)&s_cfg;
  float& airTime = o.exe.ref<float>(0xb24710c);

  auto o_init = o.fn<MSABI void (*)(MeleeAirMotion*, const MeleeAirMotionIn*)>(0x1465a30);
  auto o_step = o.fn<MSABI void (*)(MeleeAirMotion*, float)>(0x1466b20);
  auto o_map = o.fn<MSABI float (*)(float, float, float, float, float)>(0x1466550);
  auto o_hinit = o.fn<MSABI void (*)(MeleeAirMotion*, void*, const Vec3*, float, float, float)>(0x1459c50);
  auto o_vinit = o.fn<MSABI void (*)(MeleeAirMotion*, void*, const Vec3*, float, float, float)>(0x1459e40);
  auto o_vf39 = o.fn<MSABI void (*)(void*)>(0x1244e60);
  auto o_vf40 = o.fn<MSABI void (*)(void*, float)>(0x12451a0);
  auto o_vf46 = o.fn<MSABI bool (*)(void*)>(0x1245220);
  auto o_vf56 = o.fn<MSABI Vec3* (*)(void*, Vec3*, const Vec3*, float, const Vec3*, float, float, float)>(0x1245250);
  auto o_vf57 = o.fn<MSABI Vec3* (*)(void*, Vec3*)>(0x1245be0);
  auto o_vf48 = o.fn<MSABI void (*)(void*, void*, uint8_t*)>(0x1245d30);
  auto o_space = o.fn<MSABI Vec3* (*)(void*, Vec3*, const Vec3*, float)>(0x12462d0);
  auto o_face = o.fn<MSABI void (*)(void*, uint8_t)>(0x1246ca0);
  auto o_hit = o.fn<MSABI void (*)(void*, uint32_t)>(0x1246980);

  int nEmpty = 0, nLimited = 0, nOwn40 = 0, nCfg = 0, nKeep = 0, nStop = 0, nVert = 0;
  int nSynced = 0, nSnap = 0, nSnapLimited = 0, nReached = 0, nShort = 0, nSpace = 0, nPushed = 0, nFace = 0, nScaled = 0;
  int nFaced = 0, nHitFirst = 0, nHitStop = 0;
  alignas(16) uint8_t start[0x488], mine[0x488];
  for (int i = 0; i < n; ++i) {
    // The speed record and RangeMap.
    MeleeAirMotionIn in{vec(r, 20), pick(r, 0, 2), pick(r, -5, 5), pick(r, -30, 30), r.chance(30) ? -1.0f : pick(r, 0, 20)};
    if (r.chance(10)) in.v = {0, 0, 0};
    MeleeAirMotion a{}, b{};
    std::memset(&a, 0xcd, sizeof a);
    std::memset(&b, 0xcd, sizeof b);
    o_init(&a, &in);
    MeleeAirMotionInit(b, in);
    k.eq_bytes({(const uint8_t*)&b, sizeof b}, {(const uint8_t*)&a, sizeof a}, "0x1465a30", i);
    nEmpty += a.speed == 0.0f;
    nLimited += a.accel != -std::fabs(in.accel);
    const float dt = r.chance(5) ? ext(r) : r.uni(0, 0.1f);
    o_step(&a, dt);
    MeleeAirMotionStep(b, dt);
    k.eq_bytes({(const uint8_t*)&b, sizeof b}, {(const uint8_t*)&a, sizeof a}, "0x1466b20", i);
    const float x = pick(r, 0, 12), p0 = r.chance(10) ? x : pick(r, 0, 5), p1 = r.chance(10) ? p0 : pick(r, 0, 12);
    const float m0 = o_map(x, p0, p1, 0.5f, 2.5f), m1 = RangeMap(x, p0, p1, 0.5f, 2.5f);
    k.eq_bytes({(const uint8_t*)&m1, 4}, {(const uint8_t*)&m0, 4}, "0x1466550", i);
    const Vec3 v = vec(r, 20);
    const float tt = pick(r, -1, 2), dd = pick(r, -1, 5), me = pick(r, -1, 5), h = pick(r, -2, 20);
    o_hinit(&a, nullptr, &v, tt, dd, me);
    MeleeAirHorizontalInit(b, v, tt, dd, me);
    k.eq_bytes({(const uint8_t*)&b, sizeof b}, {(const uint8_t*)&a, sizeof a}, "0x1459c50", i);
    put<float>(c.moverComp + 0x6e0, h);
    c.log[1].clear();
    o_vinit(&a, c.actor, &v, tt, dd, me);
    MeleeAirVerticalInit(b, v, tt, dd, me, h);
    k.eq_bytes({(const uint8_t*)&b, sizeof b}, {(const uint8_t*)&a, sizeof a}, "0x1459e40", i);

    // The driver virtuals.
    randomize(r);
    Port port;
    AirMotionDriver& d = *reinterpret_cast<AirMotionDriver*>(c.drv);
    MeleeAirTail& t = *reinterpret_cast<MeleeAirTail*>(c.drv + 0x3a0);
    auto both = [&](const char* what, auto orig, auto mine_fn) {
      std::memcpy(start, c.drv, sizeof start);
      for (int who = 0; who < 2; ++who) c.log[who].clear();
      auto want = orig();
      std::memcpy(mine, c.drv, sizeof mine);
      std::memcpy(c.drv, start, sizeof start);
      auto got = mine_fn();
      k.eq_bytes({(const uint8_t*)&got, sizeof got}, {(const uint8_t*)&want, sizeof want}, what, i);
      k.eq_bytes({c.drv, 0x488}, {mine, 0x488}, what, i);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      std::memcpy(c.drv, mine, sizeof mine);
    };
    nCfg += !c.drv[0x360];
    nKeep += (t.flags & 0x10) != 0;
    both("vf39 0x1244e60", [&] { o_vf39(c.drv); return 0; },
         [&] {
           AirDriver& ad = *reinterpret_cast<AirDriver*>(c.drv);
           MeleeAirVf39(d, t, ad.cfgLoaded, ad.f268, ad.f294, port);
           return 0;
         });
    const float dt2 = r.chance(5) ? ext(r) : r.uni(0, 0.05f);
    nOwn40 += (t.flags & 0x20) != 0;
    both("vf40 0x12451a0", [&] { o_vf40(c.drv, dt2); return 0; }, [&] {
      if (!MeleeAirVf40(d, t, dt2)) call(0, kBase40), val(0, dt2);
      return 0;
    });
    airTime = pick(r, 0, 2);
    both("vf46 0x1245220", [&] { return o_vf46(c.drv); },
         [&] { return MeleeAirVf46(d, t, c.tip, airTime, c.cfg.controlTime); });
    const float mag = pick(r, 0, 1);
    const Vec3 disp = vec(r, 2);
    nStop += c.procIsMelee && (c.proc[0x4e4] & 0x40);
    nVert += c.vertOk;
    {
      const bool mgr = port.Manager() && !c.paused;
      const uint8_t fl = t.flags;
      const bool synced = mgr && (fl & 4), snap = mgr && !(fl & 4) && !(fl & 9) && !c.aligned;
      nSynced += synced;
      nSnap += snap;
      nReached += mgr && !(fl & 4) && (fl & 1) && !(fl & 8);
      nScaled += synced && c.hasPart && (c.part[0x341] & 0x10) && c.timeTo > 0.266f && c.timeTo < 0.4f;
      const Vec3 freeTravel{c.mgrDisp.x + t.targetTravel.x, c.mgrDisp.y + t.targetTravel.y, c.mgrDisp.z + t.targetTravel.z};
      both("vf56 0x1245250", [&] {
        Vec3 out;
        o_vf56(c.drv, &out, &t.heading, mag, &disp, 3.0f, 4.0f, dt2);
        return out;
      }, [&] { return MeleeAirVf56(d, t, mag, dt2, port, port); });
      nSnapLimited += snap && std::memcmp(&t.targetTravel, &freeTravel, 12) != 0;
      for (size_t at = 0; at + 4 <= c.log[1].size(); at += 4) {
        uint32_t w;
        std::memcpy(&w, c.log[1].data() + at, 4);
        nShort += w == kTarget && at + 4 == c.log[1].size() && c.hasTarget;
      }
    }
    const Vec3 push = vec(r, 1);
    {
      const bool reach = port.Manager() && c.hasMove && !c.def[0x1f2] && !c.aligned && c.hasTarget && c.checker;
      nSpace += reach;
      Vec3 w0{}, w1{};
      both("0x12462d0", [&] {
        Vec3 out;
        o_space(c.drv, &out, &push, dt2);
        w0 = out;
        return out;
      }, [&] { return w1 = MeleeAirSpace(push, dt2, port); });
      nPushed += reach && std::memcmp(&w0, &push, 12) != 0;
    }
    nFace += port.Manager() && !c.paused;
    both("vf57 0x1245be0", [&] {
      Vec3 out;
      o_vf57(c.drv, &out);
      return out;
    }, [&] {
      call(0, kPaused);
      return MeleeAirVf57(t, c.paused, {c.xf.r[2].x, c.xf.r[2].y, c.xf.r[2].z}, port);
    });
    {
      const bool force = r.chance(30);
      Vec3 h0 = t.heading;
      both("0x1246ca0", [&] { o_face(c.drv, force); return 0; },
           [&] { MeleeAirFaceTarget(d, t, force, c.tip, port); return 0; });
      nFaced += std::memcmp(&h0, &t.heading, 12) != 0;
      // the hit: the target's handle is the move's (+0x3ac), another, or the move has none
      uint32_t mine;
      std::memcpy(&mine, c.drv + 0x3ac, 4);
      if (r.chance(15)) mine = 0, std::memcpy(c.drv + 0x3ac, &mine, 4);
      const uint32_t hit = r.chance(50) ? mine : uint32_t(r.next()) | 1;
      if (hit == mine) c.hitIsTarget = c.hitResolves;  // one handle resolves one way
      const uint8_t fl = t.flags;
      g_hit = true;
      port.resolves = 0;
      both("0x1246980", [&] { o_hit(c.drv, hit); return 0; }, [&] {
        uint32_t f1c;
        std::memcpy(&f1c, c.drv + 0x1c, 4);
        MeleeAirOnHit(d, t, f1c, hit, port);
        return 0;
      });
      g_hit = false;
      nHitFirst += !(fl & 1);
      nHitStop += d.vel.x == 0.0f && d.vel.y == 0.0f && d.vel.z == 0.0f && t.horiz.speed == 0.0f;
    }
    both("vf48 0x1245d30", [&] {
      uint8_t out = uint8_t(i & 2);
      o_vf48(c.drv, nullptr, &out);
      return out;
    }, [&] {
      uint8_t out = uint8_t(i & 2);
      MeleeAirVf48(port, &out);
      return out;
    });
  }
  std::fprintf(stderr, "melee air: %d empty records, %d accel limited; %d config loads (%d keeping momentum), %d own "
               "vf40, %d processor stops, %d vertical offsets\n", nEmpty, nLimited, nCfg, nKeep, nOwn40, nStop, nVert);
  std::fprintf(stderr, "with a manager: vf56 %d synced (%d inside the rate ramp), %d snapping (%d reached a snap limit), %d reached; "
               "%d ended on the target's stop; 0x12462d0 %d with a checker (%d pushed); vf57 %d from the manager; 0x1246ca0 %d turned; "
               "0x1246980 %d first hits, %d speed stops\n", nSynced, nScaled, nSnap, nSnapLimited, nReached, nShort, nSpace, nPushed,
               nFace, nFaced, nHitFirst, nHitStop);
  return k.report();
}

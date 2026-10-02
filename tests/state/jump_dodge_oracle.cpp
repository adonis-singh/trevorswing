// Oracle test of the HeroStateJumpDodgeLocal driver overrides outside the air motion (port/state/jump_dodge.cpp) on
// random drivers, HeroDodgeJump entries, requests and callee answers. The originals run from Spider-Man2.exe with
// 0x12dee60 and the driver's vf70 0x12e3840 real; every other callee is a logging stub: the hero graph clock, State
// time, the base JumpLocal functions (OnEnter, OnExit, CheckTransitions, vf26, vf27, vf46), actor values, entities
// and their WAMTarget component, the HeroDodgeManager queries, the HeroTransitionManager vf26, 0xf3c940, the
// timescale manager and the HeroPointerCache components. Compares results, call logs, the driver bytes, the
// [cache+0x138] mark and the WAMTarget flag after each call. Needs the game files.
// Usage: state_jump_dodge_oracle [cases]
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_dodge.h"
#include "oracle.h"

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

// No denormals: the game runs with flush-to-zero, so the values it computes never are.
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float val(Rng& r, float a, float b) { return r.chance(3) ? ext(r) : r.uni(a, b); }
Vec3 rvec(Rng& r, float m) { return {val(r, -m, m), val(r, -m, m), val(r, -m, m)}; }
uint8_t flag(Rng& r) { return r.chance(50) ? 0 : uint8_t(r.next() | 1); }

enum Call : uint32_t {
  kAnimTime, kTimeInState, kBaseCheck, kTmVf26, kJumpVf26, kJumpVf27, kAirControl, kLoadCfg, kActorValue,
  kJumpOnEnter, kDataOf, kCushionAdd, kParams, kEntity, k1e8Enter, k208Enter, k1e8Exit, k208Exit, k1a8Release,
  kTimescale, k178Exit, kCushionRemove, kJumpOnExit, k178Busy, kTypeTimed, kB8, kLayerRoot, kBaseMotion, kMsgInit,
  kMsgSet, kMsgSend, kVf49, kStateDt, kLift, kCushion, kVf60Base, kTmVf6d0, kParkourEvent, kRequestLand, kCount
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  float ans[kCount][2] = {};
  int ix[kCount] = {};
  bool baseCheck, tmVf26, jumpVf26, jumpVf27, airControl, b8, entityOk, compOk, busy178, typeTimed, liftOk, cushionOk;
  Vec3 root, v49;
  const void* vt[0x50] = {};
  const void* tmVt[0x100] = {};
  const void* smVt[0x20] = {};
  const void* evVt[0x20] = {};
  bool tmVf6d0, clipOk, cfgOn, landOk;
  uint32_t idleParsed;
  uint64_t exeBase;
  alignas(16) uint8_t sm[0x10] = {}, clipObj[0x10] = {}, cfg[0x10] = {};
  const void* b8Vt[0xd0] = {};
  alignas(16) uint8_t tm[0x40] = {}, cache[0x300] = {}, g[0x600] = {}, b8Obj[0x10] = {}, c178[0x10] = {},
                      c1a8[0x10] = {}, c1e8[0x10] = {}, c208[0x10] = {}, c138[0x10010] = {}, mgr[0x10] = {},
                      params[0x140] = {}, entObj[0x90] = {}, comp[0x110] = {}, actorHolder[0x90] = {},
                      mover[0x700] = {}, c228[0x10] = {}, cushionObj[0x10] = {};
  uint8_t index[0x100];
  alignas(16) Mat4 xf;
  alignas(16) DodgeJumpEntry entry;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
float answer(Call k) { return c.ans[k][c.ix[k]++ & 1]; }
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
bool cacheSet(uint32_t off) { return get<uint64_t>(c.cache + off) != 0; }
// Component lookups: the target entity's WAMTarget and the actor's CeilingCushioner (through their +0x80 or +0x58
// list).
void* component(const uint8_t* list) {
  if (list >= c.entObj && list < c.entObj + sizeof c.entObj) return c.compOk ? c.comp : nullptr;
  if (list >= c.actorHolder && list < c.actorHolder + sizeof c.actorHolder) return c.cushionOk ? c.cushionObj : nullptr;
  return nullptr;
}
const uint8_t* componentList(const uint8_t* obj) { return get<uint16_t>(obj + 0x88) ? obj + 0x80 : obj + 0x58; }
Vec3 cushion(int who, const Vec3& disp, float dt) {
  call(who, kCushion), val(who, disp), val(who, dt);
  return {disp.x * 0.5f, disp.y - 0.25f, disp.z};
}
Vec3 vf60Base(int who, const Vec3& v, float dt) {
  call(who, kVf60Base), val(who, v), val(who, dt);
  return {v.x, v.y * 0.5f + 1.0f, v.z};
}
void msgSet(int who, uint32_t index, uint32_t size, const void* v) {
  call(who, kMsgSet), val(who, index), val(who, size), put_bytes(who, v, size);
}

// ---- stubs (the original's callees) ----
MSABI float s_animTime(void*, int) { return call(1, kAnimTime), answer(kAnimTime); }
MSABI float s_timeInState(void*) { return call(1, kTimeInState), answer(kTimeInState); }
MSABI bool s_baseCheck(void*) { return call(1, kBaseCheck), c.baseCheck; }
MSABI bool s_tmVf26(void*) { return call(1, kTmVf26), c.tmVf26; }
MSABI bool s_tmVf6d0(void*, uint8_t a) { return call(1, kTmVf6d0), val(1, uint32_t(a)), c.tmVf6d0; }
constexpr uint32_t kClipHandle = 0x5150;
MSABI uint32_t* s_handleGet(const uint8_t* at, uint32_t* out, uint64_t) {
  *out = at == c.g + 0x70 ? kClipHandle : 0;
  return out;
}
MSABI void* s_registry(void*, uint32_t h) { return c.clipOk && h == kClipHandle ? c.clipObj : nullptr; }
MSABI void* s_findCfg(const void* actor, const void* clip, uint32_t hash) {
  call(1, kParkourEvent), val(1, uint32_t(actor == c.actorHolder && clip == c.clipObj)), val(1, hash);
  return c.cfgOn ? c.cfg : nullptr;
}
MSABI void s_evCtor(uint8_t* ev) {
  const void* vt = c.evVt;
  std::memcpy(ev, &vt, 8);
  put(ev + 0x154, 0u);
}
MSABI void* s_evVf(void*) { return nullptr; }
MSABI void s_evParse(uint8_t* ev, void*, void*, void*) { put(ev + 0x154, c.idleParsed); }
MSABI void s_nop() {}
void logLand(int who, uint64_t cls, const void* req) {
  uint8_t b[0x6c];
  std::memcpy(b, req, sizeof b);
  std::memset(b + 0x1d, 0, 4), std::memset(b + 0x3e, 0, 2), b[0x6b] = 0;
  call(who, kRequestLand), val(who, cls), put_bytes(who, b, sizeof b);
}
MSABI bool s_requestLand(void*, const void* cls, const void* req) {
  logLand(1, reinterpret_cast<uint64_t>(cls), req);
  return c.landOk;
}
MSABI bool s_jumpVf26(void*) { return call(1, kJumpVf26), c.jumpVf26; }
MSABI bool s_jumpVf27(void*) { return call(1, kJumpVf27), c.jumpVf27; }
MSABI bool s_airControl(void*) { return call(1, kAirControl), c.airControl; }
MSABI void s_loadCfg(void*) { call(1, kLoadCfg); }
MSABI float s_actorValue(void*, uint32_t hash, int) {
  call(1, kActorValue), val(1, hash);
  return answer(kActorValue);
}
MSABI void s_jumpOnEnter(void*, const void*) { call(1, kJumpOnEnter); }
MSABI void* s_dataOf(void*, uint8_t type) {
  call(1, kDataOf), val(1, type);
  return &c.entry;
}
MSABI void s_cushionAdd(void*) { call(1, kCushionAdd); }
MSABI void* s_params(void*) { return call(1, kParams), c.params; }
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return c.entityOk ? c.entObj : nullptr;
}
MSABI void* s_findComponent(uint8_t* list, void*) { return component(list); }
MSABI void s_1e8Enter(void*) { call(1, k1e8Enter); }
MSABI void s_208Enter(void*, uint8_t, int, int) { call(1, k208Enter); }
MSABI void s_1e8Exit(void*) { call(1, k1e8Exit); }
MSABI void s_208Exit(void*) { call(1, k208Exit); }
MSABI void s_1a8Release(void*, uint8_t one) { call(1, k1a8Release), val(1, one); }
MSABI void s_timescale(void*, int id) { call(1, kTimescale), val(1, id); }
MSABI void s_178Exit(void*) { call(1, k178Exit); }
MSABI void s_cushionRemove(void*) { call(1, kCushionRemove); }
MSABI void s_jumpOnExit(void*, void*, void*) { call(1, kJumpOnExit); }
MSABI bool s_178Busy(void*) { return call(1, k178Busy), c.busy178; }
MSABI bool s_typeTimed(uint32_t type) {
  call(1, kTypeTimed), val(1, type);
  return c.typeTimed;
}
MSABI bool s_b8(void*) { return call(1, kB8), c.b8; }
MSABI void* s_layerRoot(void*, uint8_t* out) {
  call(1, kLayerRoot);
  std::memcpy(out + 0x14, &c.root, 12);
  return out;
}
MSABI void s_baseMotion(void*, float dt) { call(1, kBaseMotion), val(1, dt); }
MSABI void s_msgInit(void*, int, int) { call(1, kMsgInit); }
MSABI const uint8_t* s_msgIndex(void*, uint32_t key) { return &c.index[key & 0xff]; }
MSABI void s_msgSet(void*, uint32_t index, const void* v, uint32_t size) { msgSet(1, index, size, v); }
MSABI void s_msgSend(void*, void*) { call(1, kMsgSend); }
MSABI Vec3* s_vf49(void*, Vec3* out) { return call(1, kVf49), *out = c.v49, out; }
MSABI float s_stateDt(void*) { return call(1, kStateDt), answer(kStateDt); }
MSABI bool s_lift(void*, float* out) {
  call(1, kLift);
  *out = answer(kLift);
  return c.liftOk;
}
MSABI Vec3* s_cushion(void*, Vec3* out, float dt, const Vec3* disp) { return *out = cushion(1, *disp, dt), out; }
MSABI Vec3* s_vf60Base(void*, Vec3* io, float dt) { return *io = vf60Base(1, *io, dt), io; }

// ---- the port's side ----
struct Port final : JumpDodgeEnterCalls, JumpDodgeExitCalls, JumpDodgeCheckCalls, JumpDodgeTimeCalls,
                    JumpDodgeVf39Calls, JumpDodgeMotionCalls, JumpDodgeVf28Calls {
  uint32_t type = 0;
  const DodgeJumpEntry* DataOf(uint8_t t) override {
    call(0, kDataOf), val(0, t);
    return &c.entry;
  }
  void JumpOnEnter() override { call(0, kJumpOnEnter); }
  void AddCushion() override { call(0, kCushionAdd); }
  Vec3 Params128() override { return call(0, kParams), get<Vec3>(c.params + 0x128); }
  Vec3 Forward() override { return {xf().r[2].x, xf().r[2].y, xf().r[2].z}; }
  void Cache1e8Enter() override { call(0, k1e8Enter); }
  void Cache208Enter() override { call(0, k208Enter); }
  void Cache138Mark() override { c.c138[0x1000c] |= 1; }
  void Cache1e8Exit() override {
    if (cacheSet(0x1e8)) call(0, k1e8Exit);
  }
  void Cache208Exit() override {
    if (cacheSet(0x208)) call(0, k208Exit);
  }
  void Cache138Unmark() override {
    if (cacheSet(0x138)) c.c138[0x1000c] &= 0xfe;
  }
  void Cache1a8Release() override {
    if (cacheSet(0x1a8)) call(0, k1a8Release), val(0, uint8_t(1));
  }
  uint64_t Entity(uint32_t h) override {
    call(0, kEntity), val(0, h);
    return c.entityOk ? (uint64_t)c.entObj : 0;
  }
  void TargetRelease(uint64_t e) override {
    auto* comp = static_cast<uint8_t*>(component(componentList(reinterpret_cast<const uint8_t*>(e))));
    if (comp) put(comp + 0x108, get<uint32_t>(comp + 0x108) & ~0x100u);
  }
  void TimescaleEnd() override { call(0, kTimescale), val(0, 9); }
  void Cache178Exit() override {
    if (cacheSet(0x178)) call(0, k178Exit);
  }
  void RemoveCushion() override { call(0, kCushionRemove); }
  void JumpOnExit() override { call(0, kJumpOnExit); }
  float AnimTime() override { return call(0, kAnimTime), answer(kAnimTime); }
  bool TmVf26() override { return call(0, kTmVf26), c.tmVf26; }
  bool Cache178Busy() override { return call(0, k178Busy), c.busy178; }
  float TimeInState() override { return call(0, kTimeInState), answer(kTimeInState); }
  bool TypeTimed() override {
    call(0, kTypeTimed), val(0, type);
    return c.typeTimed;
  }
  void LoadEntityConfig() override { call(0, kLoadCfg); }
  float ActorValue(uint32_t hash) override {
    call(0, kActorValue), val(0, hash);
    return answer(kActorValue);
  }
  Vec3 LayerRootTranslation() override { return call(0, kLayerRoot), c.root; }
  RootMotion GraphRoot() override { return get<RootMotion>(c.g + 0x538); }
  void SendRootMotion(const Vec3& disp, const Vec3& facing) override {
    const uint8_t one = 1;
    call(0, kMsgInit);
    msgSet(0, 0x8f, 12, &disp);
    msgSet(0, 0xee, 12, &facing);
    msgSet(0, 0xf0, 1, &one);
    call(0, kMsgSend);
  }
  float StateDt() override { return call(0, kStateDt), answer(kStateDt); }
  bool Lift(float* lift) override {
    call(0, kLift);
    *lift = answer(kLift);
    return c.liftOk;
  }
  Vec3 Cushion(const Vec3& disp, float dt) override {
    return component(componentList(c.actorHolder)) ? cushion(0, disp, dt) : disp;
  }
  static const Mat4& xf() { return *get<const Mat4*>(c.actorHolder); }
  bool TmVf6d0() override { return call(0, kTmVf6d0), val(0, 1u), c.tmVf6d0; }
  uint32_t ParkourIdleClip() override {
    if (!c.clipOk) return 0;
    call(0, kParkourEvent), val(0, 1u), val(0, 0x91a6e23cu);
    return c.cfgOn && (get<uint64_t>(c.cfg) & 1) ? c.idleParsed : 0;
  }
  bool RequestLand(const JumpDodgeLandRequest& r) override {
    logLand(0, c.exeBase + 0xb2465b0, &r);
    return c.landOk;
  }
};

const Mat4* g_default = nullptr;

Vec3 unit(Rng& r) {
  const float x = r.uni(-1, 1), y = r.uni(-1, 1), z = r.uni(-1, 1);
  const float l = std::sqrt(x * x + y * y + z * z);
  return l > 1e-3f ? Vec3{x / l, y / l, z / l} : Vec3{0.0f, 0.0f, 1.0f};
}
Mat4 randomXf(Rng& r) {
  Mat4 m{};
  const Vec3 z = unit(r);
  Vec3 x{z.z, 0.0f, -z.x};
  const float l = std::sqrt(x.x * x.x + x.z * x.z);
  x = l > 1e-3f ? Vec3{x.x / l, 0.0f, x.z / l} : Vec3{1.0f, 0.0f, 0.0f};
  const Vec3 y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
  m.r[0] = {x.x, x.y, x.z, 0.0f};
  m.r[1] = {y.x, y.y, y.z, 0.0f};
  m.r[2] = {z.x, z.y, z.z, 0.0f};
  m.r[3] = {r.uni(-100, 100), r.uni(-10, 100), r.uni(-100, 100), 1.0f};
  return m;
}
Quat unitQuat(Rng& r) {
  const Vec3 a = unit(r);
  const float h = r.uni(-3.2f, 3.2f), s = std::sin(h);
  return {a.x * s, a.y * s, a.z * s, std::cos(h)};
}

void randomDriver(Rng& r, uint8_t* drv) {
  for (uint32_t off = 0; off < 0x3e0; off += 4) put(drv + off, val(r, -3, 3));
  put64(drv, c.vt);
  put64(drv + 0x10, c.actorHolder);
  put64(drv + 0x110, c.tm);
  put64(drv + 0x128, c.cache);
  put64(drv + 0x48, c.sm);
  put(drv + 0x354, uint32_t(r.next() % 0x40));
  for (uint32_t b : {0x360u, 0x36au, 0x3c0u}) drv[b] = flag(r);
  put(drv + 0x3a0, val(r, -0.5f, 2));
  put64(drv + 0x3b8, &c.entry);
  put(drv + 0x144, unit(r));
  put(drv + 0x150, r.chance(90) ? unit(r) : rvec(r, 1e-8f));
  put(drv + 0x308, val(r, 0, 20));
  for (uint32_t b : {0x3b4u, 0x3dcu}) drv[b] = flag(r);
  if (r.chance(30)) put(drv + 0x3d4, std::array{1e30f, 0.0f, 1e25f, -1e30f}[r.next() % 4]);
}

void randomWorld(Rng& r, ts::Oracle& o) {
  c.entry = {};
  c.entry.faceDodgeDirection = flag(r);
  c.entry.requireJumpAnimToFinish = flag(r);
  c.entry.allowSpeedModificationUsingStick = flag(r);
  for (auto& a : c.ans)
    for (float& v : a) v = val(r, -0.5f, 2);
  c.baseCheck = r.chance(50), c.tmVf26 = r.chance(50), c.jumpVf26 = r.chance(50), c.jumpVf27 = r.chance(50);
  c.airControl = r.chance(50), c.b8 = r.chance(50), c.entityOk = r.chance(70), c.compOk = r.chance(70);
  c.busy178 = r.chance(30), c.typeTimed = r.chance(70);
  for (uint32_t off = 0; off < sizeof c.params; off += 4) put(c.params + off, val(r, -3, 3));
  put(c.entObj + 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  put(c.comp + 0x108, uint32_t(r.next()));
  c.c138[0x1000c] = uint8_t(r.next());
  c.xf = randomXf(r);
  c.entry.alignMotionJointWithTravelDirection = flag(r);
  c.entry.velocityAccelAccelMin = val(r, 0, 50), c.entry.velocityAccelAccelMax = val(r, 0, 50);
  c.entry.velocityAccelTimeMin = val(r, 0, 1), c.entry.velocityAccelTimeMax = val(r, 0, 1);
  if (r.chance(10)) c.entry.velocityAccelTimeMax = c.entry.velocityAccelTimeMin;
  c.entry.neutralStickSpeedPct = val(r, 0, 2), c.entry.forwardStickSpeedPct = val(r, 0, 2);
  c.entry.backwardStickSpeedPct = val(r, 0, 2), c.entry.minForwardStickSpeed = val(r, 0, 20);
  c.entry.timeForMaxStickInput = r.chance(10) ? 0.0f : val(r, 0, 1);
  c.entry.maxStickInputAtMinTime = val(r, 0, 1);
  c.liftOk = r.chance(50), c.cushionOk = r.chance(50);
  c.tmVf6d0 = r.chance(20), c.clipOk = r.chance(80), c.cfgOn = r.chance(70), c.landOk = r.chance(50);
  c.idleParsed = r.chance(20) ? 0 : uint32_t(r.next());
  put(c.cfg, uint64_t((r.next() & ~uint64_t(0xf)) | (r.next() & 1)));
  c.root = r.chance(20) ? rvec(r, 1e-4f) : rvec(r, 1);
  c.v49 = rvec(r, 5);
  c.g[0x538] = uint8_t(r.next());
  put(c.g + 0x53c, unitQuat(r));
  put(c.g + 0x54c, rvec(r, 1));
  put(c.actorHolder + 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  put(c.mover + 0x2d4, rvec(r, 100));
  put(c.mover + 0x2e0, r.chance(80) ? Vec3{0.0f, 1.0f, 0.0f} : unit(r));
  put(c.mover + 0x304, rvec(r, 0.1f));
  put(c.mover + 0x3c4, r.chance(10) ? get<Vec3>(c.mover + 0x2d4) : rvec(r, 100));
  put(c.mover + 0x44c, r.chance(10) ? 0.0f : val(r, 0, 0.05f));
  put64(c.actorHolder, r.chance(10) ? g_default : &c.xf);
  c.g[0xa0] = uint8_t(r.next()), c.g[0xa8] = uint8_t(r.next());
  for (uint32_t off : {0x178u, 0x1a8u, 0x1e8u, 0x208u, 0x138u}) {
    uint8_t* p = off == 0x178 ? c.c178 : off == 0x1a8 ? c.c1a8 : off == 0x1e8 ? c.c1e8 : off == 0x208 ? c.c208 : c.c138;
    put64(c.cache + off, r.chance(80) ? p : nullptr);
  }
  o.exe.ref<float>(0x99e7ab4) = r.chance(70) ? 0.4f : val(r, -1, 1);
}

// Answers equal to the thresholds they are compared against.
void tie(Rng& r, uint8_t* drv, float minTime) {
  if (r.chance(10)) c.ans[kTimeInState][0] = r.chance(50) ? 0.35f : 0.4f;
  if (r.chance(10)) c.ans[kTimeInState][0] = fmaxf(minTime + 0.1f, 0.5f);
  if (r.chance(10)) put(drv + 0x3a0, c.ans[kAnimTime][0]);
  if (r.chance(10)) c.ans[kTimeInState][0] = c.entry.velocityAccelTimeMin;
}

void rewind() {
  for (int& i : c.ix) i = 0;
}
void reset() {
  for (auto& l : c.log) l.clear();
  rewind();
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 100000;
  ts::Checker k{"state_jump_dodge_oracle"};
  Rng r(1);
  g_default = reinterpret_cast<const Mat4*>(o.exe.base + 0xa019980);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x28cc750, (const void*)&s_animTime},     {0x3673d70, (const void*)&s_timeInState},
      {0x12e8950, (const void*)&s_baseCheck},    {0x12e9dc0, (const void*)&s_jumpVf26},
      {0x12e9f30, (const void*)&s_jumpVf27},     {0x12ed210, (const void*)&s_airControl},
      {0x12eac20, (const void*)&s_loadCfg},      {0x3256ed0, (const void*)&s_actorValue},
      {0x12e82d0, (const void*)&s_jumpOnEnter},  {0x1086810, (const void*)&s_dataOf},
      {0xafa480, (const void*)&s_cushionAdd},    {0x1086c10, (const void*)&s_params},
      {0x28a8970, (const void*)&s_entity},       {0x29bd860, (const void*)&s_findComponent},
      {0x29bea20, (const void*)&s_findComponent}, {0xfb7150, (const void*)&s_1e8Enter},
      {0xfc6630, (const void*)&s_208Enter},      {0xfb6360, (const void*)&s_1e8Exit},
      {0xfc5da0, (const void*)&s_208Exit},       {0xf26f10, (const void*)&s_1a8Release},
      {0x2daf240, (const void*)&s_timescale},    {0x10b6c30, (const void*)&s_178Exit},
      {0xafa4a0, (const void*)&s_cushionRemove}, {0x12e8050, (const void*)&s_jumpOnExit},
      {0x10b7f30, (const void*)&s_178Busy},      {0xf3c940, (const void*)&s_typeTimed},
      {0x28ccad0, (const void*)&s_layerRoot},    {0x12eb300, (const void*)&s_baseMotion},
      {0x3133b60, (const void*)&s_msgInit},      {0x3093b20, (const void*)&s_msgIndex},
      {0x3505730, (const void*)&s_msgSet},       {0x3678bf0, (const void*)&s_msgSend},
      {0x29ba820, (const void*)&s_stateDt},      {0x1053150, (const void*)&s_lift},
      {0xafa230, (const void*)&s_cushion},       {0x12eea60, (const void*)&s_vf60Base},
      {0x28d2480, (const void*)&s_handleGet},    {0x28b6720, (const void*)&s_registry},
      {0x3256dd0, (const void*)&s_findCfg},      {0x23cbc70, (const void*)&s_evCtor},
      {0x309fe10, (const void*)&s_nop},          {0x30a38f0, (const void*)&s_evParse},
      {0x23dc060, (const void*)&s_nop},          {0x23cdc80, (const void*)&s_nop},
  };
  for (int i = 0; i < 0x100; ++i) c.index[i] = uint8_t(i);
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.vt[0x230 / 8] = reinterpret_cast<const void*>(o.exe.base + 0x12e3840);
  c.vt[0x188 / 8] = (const void*)&s_vf49;
  c.tmVt[0xd0 / 8] = (const void*)&s_tmVf26;
  c.tmVt[0x6d0 / 8] = (const void*)&s_tmVf6d0;
  c.smVt[0x50 / 8] = (const void*)&s_requestLand;
  put64(c.sm, c.smVt);
  for (auto& v : c.evVt) v = (const void*)&s_evVf;
  c.exeBase = o.exe.base;
  put64(c.tm, c.tmVt);
  c.b8Vt[0x678 / 8] = (const void*)&s_b8;
  put64(c.b8Obj, c.b8Vt);
  put64(c.cache + 0x50, c.g);
  put64(c.cache + 0xb8, c.b8Obj);
  put64(c.cache + 0x168, c.mgr);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x228, c.c228);
  const void* landLocal = reinterpret_cast<const void*>(o.exe.base + 0xb2466b0);

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12e1ff0);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*, void*)>(0x12e21e0);
  auto o_vf12 = o.fn<MSABI bool (*)(void*)>(0x12e2300);
  auto o_vf25 = o.fn<MSABI bool (*)(void*)>(0x12e3410);
  auto o_vf26 = o.fn<MSABI bool (*)(void*)>(0x12e36f0);
  auto o_vf27 = o.fn<MSABI bool (*)(void*)>(0x12e3690);
  auto o_vf33 = o.fn<MSABI bool (*)(void*)>(0x12e3650);
  auto o_vf39 = o.fn<MSABI void (*)(void*)>(0x12e2360);
  auto o_vf46 = o.fn<MSABI bool (*)(void*)>(0x12e31a0);
  auto o_vf64 = o.fn<MSABI bool (*)(void*)>(0x12e3730);
  auto o_vf67 = o.fn<MSABI bool (*)(void*)>(0x12e3780);
  auto o_vf68 = o.fn<MSABI bool (*)(void*)>(0x12e37e0);
  auto o_vf28 = o.fn<MSABI bool (*)(void*)>(0x12e34a0);
  auto o_vf22 = o.fn<MSABI void (*)(void*, float*, float*, float*, float*)>(0x12e2960);
  auto o_vf41 = o.fn<MSABI void (*)(void*, float)>(0x12e23b0);
  auto o_vf52 = o.fn<MSABI float (*)(void*, const Vec3*, float, float, float, float, float)>(0x12e2a40);
  auto o_vf57 = o.fn<MSABI Vec3* (*)(void*, Vec3*, const Vec3*, void*, float, const Vec3*)>(0x12e2ee0);
  auto o_vf59 = o.fn<MSABI Vec3* (*)(void*, Vec3*, void*, float, const Vec3*, float, float, float)>(0x12e2c70);
  auto o_vf60 = o.fn<MSABI Vec3* (*)(void*, Vec3*, float)>(0x12e2da0);
  auto o_vf61 = o.fn<MSABI Vec3* (*)(void*, Vec3*, const Vec3*, float, float, float)>(0x12e31c0);

  enum Fn {
    kEnter, kExit, kVf12, kVf25, kVf26, kVf27, kVf33, kVf39, kVf46, kVf64, kVf67, kVf68,
    kVf22, kVf41, kVf52, kVf57, kVf59, kVf60, kVf61, kVf28, kFns
  };
  static const char* names[kFns] = {"OnEnter 0x12e1ff0", "OnExit 0x12e21e0", "vf12 0x12e2300", "vf25 0x12e3410",
                                    "vf26 0x12e36f0",    "vf27 0x12e3690",   "vf33 0x12e3650", "vf39 0x12e2360",
                                    "vf46 0x12e31a0",    "vf64 0x12e3730",   "vf67 0x12e3780", "vf68 0x12e37e0",
                                    "vf22 0x12e2960",    "vf41 0x12e23b0",   "vf52 0x12e2a40", "vf57 0x12e2ee0",
                                    "vf59 0x12e2c70",    "vf60 0x12e2da0",   "vf61 0x12e31c0", "vf28 0x12e34a0"};
  int trues[kFns] = {}, lands = 0;
  alignas(16) static uint8_t drv[0x3e0], drvP[0x3e0];
  static Port port;
  const HeroObj50& g = *reinterpret_cast<const HeroObj50*>(c.g);
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r, o);
      randomDriver(r, drv);
      const float minTime = o.exe.ref<float>(0x99e7ab4);
      tie(r, drv, minTime);
      std::memcpy(drvP, drv, sizeof drv);
      port.type = get<uint32_t>(drvP + 0x354);
      AirMotionDriver& d = *reinterpret_cast<AirMotionDriver*>(drvP);
      const float dt = r.chance(5) ? 0.0f : r.uni(0.005f, 0.05f);
      JumpDodgeTail& t = *reinterpret_cast<JumpDodgeTail*>(drvP + 0x3a0);
      const uint8_t mark = c.c138[0x1000c];
      const uint32_t wam = get<uint32_t>(c.comp + 0x108);
      uint32_t got = 0, want = 0;
      reset();
      auto restoreWorld = [&](uint8_t& markWant, uint32_t& wamWant) {
        markWant = c.c138[0x1000c], wamWant = get<uint32_t>(c.comp + 0x108);
        c.c138[0x1000c] = mark, put(c.comp + 0x108, wam);
        rewind();
      };
      uint8_t markWant;
      uint32_t wamWant;
      switch (f) {
        case kEnter: {
          uint8_t req[0xa8];
          for (uint32_t off = 0; off < sizeof req; off += 4) put(req + off, val(r, -3, 3));
          put(req + 0x34, rvec(r, 1));
          req[0x91] = uint8_t(r.next());
          put(req + 0x9c, uint32_t(r.next()));
          req[0xa4] = uint8_t(r.next());
          put64(c.cache + 0x138, c.c138);
          o_enter(drv, req);
          restoreWorld(markWant, wamWant);
          JumpDodgeOnEnter(d, t, req, port);
          break;
        }
        case kExit: {
          const bool toLand = r.chance(30);
          lands += toLand;
          const void* next = toLand ? landLocal : c.mgr;
          o_exit(drv, next, nullptr);
          restoreWorld(markWant, wamWant);
          JumpDodgeOnExit(t, toLand, port);
          break;
        }
        case kVf12:
          want = o_vf12(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf12(t, port) || (call(0, kBaseCheck), c.baseCheck);
          break;
        case kVf25:
          want = o_vf25(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf25(t, port);
          break;
        case kVf26:
          want = o_vf26(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf26(t, g, [] { return call(0, kJumpVf26), c.jumpVf26; });
          break;
        case kVf27:
          want = o_vf27(drv);
          restoreWorld(markWant, wamWant);
          call(0, kAnimTime);  // the original's unused clip-time query
          got = JumpDodgeVf27(g, [] { return call(0, kJumpVf27), c.jumpVf27; });
          break;
        case kVf33:
          want = o_vf33(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf33(drvP[0x36a], [] { return call(0, kB8), c.b8; });
          break;
        case kVf39:
          o_vf39(drv);
          restoreWorld(markWant, wamWant);
          JumpDodgeVf39(t, drvP[0x360], port);
          break;
        case kVf46:
          want = o_vf46(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf46(t, [] { return call(0, kAirControl), c.airControl; });
          break;
        case kVf64:
          want = o_vf64(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf64(port);
          break;
        case kVf67:
        case kVf68:
          want = (f == kVf67 ? o_vf67 : o_vf68)(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf67(minTime, port);
          break;
        case kVf28: {
          uint32_t& typeId = o.exe.ref<uint32_t>(0xb24662c);
          typeId = uint32_t(r.next());
          want = o_vf28(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf28(d, t, typeId, port);
          break;
        }
        case kVf22: {
          float a[4];
          o_vf22(drv, &a[0], &a[1], &a[2], &a[3]);
          put_bytes(1, a, sizeof a);
          restoreWorld(markWant, wamWant);
          const Speeds s = JumpDodgeVf22(t, d.f308);
          put_bytes(0, &s, sizeof s);
          break;
        }
        case kVf41:
          o_vf41(drv, dt);
          restoreWorld(markWant, wamWant);
          if (!JumpDodgeRootMotion(d, t, Port::xf(), port)) call(0, kBaseMotion), val(0, dt);
          break;
        case kVf52: {
          const Vec3 dir = r.chance(90) ? unit(r) : rvec(r, 1);
          const float mag = r.chance(10) ? val(r, -1, 0) : val(r, 0, 1);
          const float a = val(r, 0, 10), b = val(r, 0, 10), cc = val(r, 0, 10), dd = val(r, 0, 1);
          const float w = o_vf52(drv, &dir, mag, a, b, cc, dd);
          put_bytes(1, &w, 4);
          restoreWorld(markWant, wamWant);
          const float p = JumpDodgeVf52(t, dir, mag, a, b, cc, [] { return call(0, kVf49), c.v49; }, port);
          put_bytes(0, &p, 4);
          break;
        }
        case kVf57: {
          const Vec3 v = r.chance(10) ? rvec(r, 1e-4f) : rvec(r, 10), dir = unit(r);
          Vec3 out{9.0f, 9.0f, 9.0f};
          o_vf57(drv, &out, &dir, nullptr, 0.5f, &v);
          val(1, out);
          restoreWorld(markWant, wamWant);
          val(0, JumpDodgeFacing(d, *reinterpret_cast<const AirMotionMover*>(c.mover), v));
          break;
        }
        case kVf59: {
          const Vec3 v = rvec(r, 10);
          Vec3 out{9.0f, 9.0f, 9.0f};
          o_vf59(drv, &out, nullptr, 0.5f, &v, 1.0f, 1.0f, 1.0f);
          val(1, out);
          restoreWorld(markWant, wamWant);
          val(0, JumpDodgeVf59(d, v));
          break;
        }
        case kVf60: {
          const Vec3 in = rvec(r, 1);
          Vec3 io = in;
          o_vf60(drv, &io, dt);
          val(1, io);
          restoreWorld(markWant, wamWant);
          val(0, JumpDodgeVf60(d, t, dt, [&] { return vf60Base(0, in, dt); }, port));
          break;
        }
        case kVf61: {
          const float span = r.chance(5) ? 1e-8f : 10.0f;
          const Vec3 base = rvec(r, span), tv = rvec(r, span);
          const float mag = val(r, 0, 1), cp = val(r, 0, 20);
          Vec3 io = base;
          o_vf61(drv, &io, &tv, dt, mag, cp);
          val(1, io);
          restoreWorld(markWant, wamWant);
          const float ts = port.TimeInState();
          val(0, JumpDodgeVf61(t, base, tv, dt, mag, cp, ts));
          break;
        }
      }
      k.eq_u32(got, want, names[f], i);
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({drvP, sizeof drvP}, {drv, sizeof drv}, names[f], i);
      k.eq_u32(c.c138[0x1000c], markWant, names[f], i);
      k.eq_u32(get<uint32_t>(c.comp + 0x108), wamWant, names[f], i);
      trues[f] += want;
    }
  }
  for (int f = 0; f < kFns; ++f) std::fprintf(stderr, "%-18s %d cases, %d true\n", names[f], n, trues[f]);
  std::fprintf(stderr, "calls: %d entity lookups, %d exits to JumpDodgeLand\n", c.cnt[kEntity], lands);
  return k.report();
}

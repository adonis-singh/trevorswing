// Oracle test of the HeroStateAirDodgeLocal driver overrides (port/state/air_dodge.cpp, the AirDodge branches of
// port/state/air_motion.cpp) on random drivers, HeroDodgeAir entries, requests, transforms and callee answers. The
// originals run from Spider-Man2.exe with the math (QuatFromTo, RotateVector, BasisFromDirection, MoveTowards,
// ExpLerpVec, LinearStep, ExpDecay, ucrtbase expf), 0x12dee60 and FallRequest_Ctor real; every other callee is a
// logging stub: the hero graph clock and queries, State time, the base JumpLocal functions (OnEnter, OnExit,
// CheckTransitions, vf26, AirMotion), actor values, entity handles, the HeroTransitionManager vcalls, the driver's
// vf60 and the HeroPointerCache components. Compares results, call logs and the driver bytes after each call.
// Needs the game files.
// Usage: state_air_dodge_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_air_dodge.h"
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
Vec3 unit(Rng& r) {
  const float x = r.uni(-1, 1), y = r.uni(-1, 1), z = r.uni(-1, 1);
  const float l = std::sqrt(x * x + y * y + z * z);
  return l > 1e-3f ? Vec3{x / l, y / l, z / l} : Vec3{0.0f, 0.0f, 1.0f};
}

enum Call : uint32_t {
  kAnimTime, kAnimDur, kTimeInState, kPhase, kBaseCheck, kTmVf26, kJumpVf26, kLoadCfg, kActorValue, kEntityId,
  kFall, kLayerRoot, kBaseMotion, kFacing, kVf60, kHandleId, kJumpOnEnter, kDataOf, kEntity, kTargetKind,
  kFaceTarget, k1e8Enter, kFallMode, k208Enter, k1e8Exit, k208Exit, k178Exit, kJumpOnExit, kB8, kCount
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  float ans[kCount][2] = {};
  int ix[kCount] = {};
  bool baseCheck, tmVf26, jumpVf26, fallOk, b8, entityOk;
  uint32_t entityId, kind, type;
  Vec3 root;
  const void* vt[0x50] = {};
  const void* tmVt[0x20] = {};
  const void* b8Vt[0xd0] = {};
  alignas(16) uint8_t tm[0x40] = {}, cache[0x300] = {}, g[0x200] = {}, mover[0x700] = {}, b8Obj[0x10] = {},
                      c178[0x10] = {}, c1e8[0x10] = {}, c208[0x10] = {}, c258[0x15040] = {}, tracker[0x10] = {},
                      mgr[0x10] = {}, ent[0x10] = {}, entObj[0x10] = {}, actorHolder[8] = {};
  alignas(16) Mat4 xf;
  alignas(16) DodgeAirEntry entry;
  uint8_t* drvP = nullptr;  // the port's driver while the port runs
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

// FallRequest bytes FallRequest_Ctor 0x1134e30 leaves unwritten (stack contents in the original) are zeroed.
void logFall(int who, const Vec3& vel, const void* req) {
  uint8_t b[sizeof(FallRequest)];
  std::memcpy(b, req, sizeof b);
  std::memset(b + 0x15, 0, 3);
  std::memset(b + 0x55, 0, 3);
  b[0x99] &= 0x0f;
  std::memset(b + 0x9a, 0, 6);
  call(who, kFall), val(who, vel), put_bytes(who, b, sizeof b);
}
Vec3 vf60(int who, Vec3 out, float dt) {
  call(who, kVf60), val(who, out), val(who, dt);
  out.y = out.y * 0.5f + 1.0f;
  return out;
}
void logFacing(int who, Vec3* f, const void* req) {
  call(who, kFacing), val(who, *f), put_bytes(who, req, 0x1b);
  f->x += 0.25f;
}
void faceTarget(int who, Vec3* facing, const Vec3& dir, const Vec3& stick, uint32_t kind, const void* ent) {
  call(who, kFaceTarget), val(who, *facing), val(who, dir), val(who, stick), val(who, kind), val(who, ent);
  facing->z += 0.5f;
}

// ---- stubs (the original's callees) ----
MSABI float s_animTime(void*, int) { return call(1, kAnimTime), answer(kAnimTime); }
MSABI float s_animDur(void*, int) { return call(1, kAnimDur), answer(kAnimDur); }
MSABI float s_timeInState(void*) { return call(1, kTimeInState), answer(kTimeInState); }
MSABI float s_phase(void*, int) { return call(1, kPhase), answer(kPhase); }
MSABI bool s_baseCheck(void*) { return call(1, kBaseCheck), c.baseCheck; }
MSABI bool s_tmVf26(void*) { return call(1, kTmVf26), c.tmVf26; }
MSABI bool s_jumpVf26(void*) { return call(1, kJumpVf26), c.jumpVf26; }
MSABI void s_loadCfg(void*) { call(1, kLoadCfg); }
MSABI float s_actorValue(void*, uint32_t hash, int) {
  call(1, kActorValue), val(1, hash);
  return answer(kActorValue);
}
MSABI uint32_t* s_handleGet(void*, uint32_t* out) { return *out = 0x1234, out; }
MSABI void* s_lookup(void*, uint32_t) {
  call(1, kEntityId);
  put(c.ent, c.entityId);
  return c.ent;
}
MSABI bool s_fall(void*, const Vec3* vel, uint8_t one, const void* req) {
  logFall(1, *vel, req);
  val(1, one);
  return c.fallOk;
}
MSABI void* s_layerRoot(void*, uint8_t* out) {
  call(1, kLayerRoot);
  std::memcpy(out + 0x14, &c.root, 12);
  return out;
}
MSABI void s_baseMotion(void*, float dt) { call(1, kBaseMotion), val(1, dt); }
MSABI bool s_facing(void*, Vec3* f, const void* req) { return logFacing(1, f, req), true; }
MSABI Vec3* s_vf60(void*, Vec3* out, float dt) { return *out = vf60(1, *out, dt), out; }
MSABI uint32_t* s_handleId(const uint64_t* h, uint32_t* out) {
  call(1, kHandleId), val(1, *h);
  return *out = uint32_t(*h ^ 0x5555), out;
}
MSABI void s_jumpOnEnter(uint8_t* drv, const void*) {
  call(1, kJumpOnEnter);
  put(drv + 0x354, c.type);
}
MSABI void* s_dataOf(void*, uint32_t type) {
  call(1, kDataOf), val(1, type);
  return &c.entry;
}
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return c.entityOk ? c.entObj : nullptr;
}
MSABI uint32_t s_targetKind(uint32_t type) {
  call(1, kTargetKind), val(1, type);
  return c.kind;
}
MSABI void* s_faceTarget(void* out, Vec3* facing, void*, const Vec3* dir, void*, const Vec3* stick, uint32_t kind,
                         void* ent) {
  faceTarget(1, facing, *dir, *stick, kind, ent);
  return out;
}
MSABI void s_1e8Enter(void*) { call(1, k1e8Enter); }
MSABI void s_fallMode(void*, int, int, int) { call(1, kFallMode); }
MSABI void s_208Enter(void*, uint8_t, int, int) { call(1, k208Enter); }
MSABI void s_1e8Exit(void*) { call(1, k1e8Exit); }
MSABI void s_208Exit(void*) { call(1, k208Exit); }
MSABI void s_178Exit(void*) { call(1, k178Exit); }
MSABI void s_jumpOnExit(void*, void*) { call(1, kJumpOnExit); }
MSABI bool s_b8(void*) { return call(1, kB8), c.b8; }

// ---- the port's side ----
struct Port final : AirDodgeEnterCalls, AirDodgeExitCalls, AirDodgeCheckCalls, AirDodgeEarlyCalls, AirDodgeVf33Calls,
                    AirDodgeVf39Calls, AirDodgeMotionCalls, JumpFallEnv {
  uint32_t HandleId(const uint8_t* h) override {
    uint64_t v;
    std::memcpy(&v, h, 8);
    call(0, kHandleId), val(0, v);
    return uint32_t(v ^ 0x5555);
  }
  void JumpOnEnter() override {
    call(0, kJumpOnEnter);
    put(c.drvP + 0x354, c.type);
  }
  const DodgeAirEntry* DataOf(uint32_t type) override {
    call(0, kDataOf), val(0, type);
    return &c.entry;
  }
  uint64_t Entity(uint32_t h) override {
    call(0, kEntity), val(0, h);
    return c.entityOk ? (uint64_t)c.entObj : 0;
  }
  uint32_t TargetKind(uint32_t type) override {
    call(0, kTargetKind), val(0, type);
    return c.kind;
  }
  void FaceTarget(Vec3& facing, const Vec3& dir, const Vec3& stick, uint32_t kind, uint64_t ent) override {
    faceTarget(0, &facing, dir, stick, kind, (const void*)ent);
  }
  Vec3 Forward() override { return {xf().r[2].x, xf().r[2].y, xf().r[2].z}; }
  void Cache1e8Enter() override { call(0, k1e8Enter); }
  void TrackerFallMode0() override { call(0, kFallMode); }
  void Cache208Enter() override { call(0, k208Enter); }
  void Cache1e8Exit() override {
    if (cache<uint8_t*>(0x1e8)) call(0, k1e8Exit);
  }
  void Cache258Clear() override {
    if (cache<uint8_t*>(0x258)) clear258 = true;
  }
  void Cache208Exit() override {
    if (cache<uint8_t*>(0x208)) call(0, k208Exit);
  }
  void Cache178Exit() override {
    if (cache<uint8_t*>(0x178)) call(0, k178Exit);
  }
  void JumpOnExit() override { call(0, kJumpOnExit); }
  float AnimTime() override { return call(0, kAnimTime), answer(kAnimTime); }
  bool TmVf26() override { return call(0, kTmVf26), c.tmVf26; }
  float TimeInState() override { return call(0, kTimeInState), answer(kTimeInState); }
  float AnimDuration() override { return call(0, kAnimDur), answer(kAnimDur); }
  bool CacheB8Vf678() override { return call(0, kB8), c.b8; }
  void LoadEntityConfig() override { call(0, kLoadCfg); }
  float ActorValue(uint32_t hash) override {
    call(0, kActorValue), val(0, hash);
    return answer(kActorValue);
  }
  Vec3 LayerRootTranslation() override { return call(0, kLayerRoot), c.root; }
  float TimeInPhase() override { return call(0, kPhase), answer(kPhase); }
  void RequestFacing(Vec3* f, const wallrun::FacingRequest& r) override { logFacing(0, f, &r); }
  Vec3 FloorClamp(const Vec3&) override { std::abort(); }
  Vec3 Velocity() override { std::abort(); }
  uint32_t ClipEntityId() override { return call(0, kEntityId), c.entityId; }
  bool Fall(const Vec3& vel, const FallRequest& r) override {
    logFall(0, vel, &r);
    val(0, uint8_t(1));
    return c.fallOk;
  }

  template <class T>
  static T cache(uint32_t off) {
    T v;
    std::memcpy(&v, c.cache + off, sizeof v);
    return v;
  }
  static const Mat4& xf() {
    const Mat4* m;
    std::memcpy(&m, c.actorHolder, 8);
    return *m;
  }
  bool clear258 = false;
};

const Mat4* g_default = nullptr;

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

// A driver with random fields, the tail's data pointing at c.entry, and the fixed object pointers.
void randomDriver(Rng& r, uint8_t* drv) {
  for (uint32_t off = 0; off < 0x3d8; off += 4) put(drv + off, val(r, -3, 3));
  put64(drv, c.vt);
  put64(drv + 0x10, c.actorHolder);
  put64(drv + 0x110, c.tm);
  put64(drv + 0x128, c.cache);
  put(drv + 0x144, unit(r));
  put(drv + 0x150, unit(r));
  put(drv + 0x354, uint32_t(0x20 + r.next() % 16));
  for (uint32_t b : {0x360u, 0x364u, 0x36bu, 0x3d1u}) drv[b] = r.chance(50) ? 0 : uint8_t(r.next());
  drv[0x3d0] = uint8_t(r.next());
  put(drv + 0x3a0, r.chance(30) ? 0u : uint32_t(r.next()));
  put64(drv + 0x3a8, &c.entry);
  put(drv + 0x3b0, r.chance(10) ? val(r, -1, 0) : val(r, 0, 1));
  put(drv + 0x3b8, val(r, -0.5f, 1));
  put(drv + 0x3bc, val(r, 0, 2));
  put(drv + 0x308, val(r, 0, 20));
}

void randomWorld(Rng& r) {
  c.entry = {};
  c.entry.timeToPeak = val(r, 0, 1);
  c.entry.timeToFall = val(r, 0, 1);
  c.entry.forceEarlyTransitionStateTime = r.chance(30) ? val(r, -1, 0) : val(r, 0, 1);
  c.entry.faceDodgeDirection = r.chance(50);
  c.entry.alignMotionJointWithTravelDirection = r.chance(70);
  c.entry.dragStartTime = r.chance(20) ? val(r, -1, 0) : val(r, 0, 1);
  c.entry.startingDrag = val(r, -10, 1);
  c.entry.endingDrag = val(r, -10, 1);
  for (auto& a : c.ans)
    for (float& v : a) v = val(r, -0.5f, 2);
  if (r.chance(30)) c.ans[kAnimTime][1] = c.ans[kAnimTime][0];
  c.baseCheck = r.chance(50), c.tmVf26 = r.chance(50), c.jumpVf26 = r.chance(50), c.fallOk = r.chance(50);
  c.b8 = r.chance(50), c.entityOk = r.chance(50);
  c.entityId = uint32_t(r.next()), c.kind = uint32_t(r.next() % 4), c.type = uint32_t(0x20 + r.next() % 16);
  c.root = r.chance(20) ? Vec3{val(r, -1e-4f, 1e-4f), val(r, -1, 1), val(r, -1e-4f, 1e-4f)} : rvec(r, 1);
  c.xf = randomXf(r);
  put64(c.actorHolder, r.chance(10) ? g_default : &c.xf);
  c.g[0xa0] = uint8_t(r.next()), c.g[0xa8] = uint8_t(r.next());
  put(c.mover + 0x2d4, rvec(r, 100));
  put(c.mover + 0x304, rvec(r, 0.1f));
  put(c.mover + 0x3c4, rvec(r, 100));
  put(c.mover + 0x44c, r.chance(10) ? 0.0f : val(r, 0, 0.05f));
  put(c.mover + 0x6dc, val(r, -1, 1));
  for (uint32_t off : {0x178u, 0x1e8u, 0x208u, 0x258u}) {
    uint8_t* p = off == 0x178 ? c.c178 : off == 0x1e8 ? c.c1e8 : off == 0x208 ? c.c208 : c.c258;
    put64(c.cache + off, r.chance(80) ? p : nullptr);
  }
  c.c258[0x1503e] = 1;
}

// Answers and fields equal to the thresholds they are compared against.
void tie(Rng& r, uint8_t* drv) {
  if (r.chance(10)) c.entry.forceEarlyTransitionStateTime = c.ans[kTimeInState][0];
  if (r.chance(10)) c.ans[kTimeInState][0] = r.chance(50) ? 0.25f : 1.0f;
  if (r.chance(10)) put(drv + 0x3bc, float(sf(c.entry.timeToFall) + c.entry.timeToPeak));
  if (r.chance(10)) put(drv + 0x3b0, c.ans[kAnimTime][r.next() & 1]);
  if (r.chance(10)) put(drv + 0x3b8, c.ans[kPhase][0]);
  if (r.chance(10)) put(drv + 0x268, c.ans[kAnimTime][r.next() & 1]);
  if (r.chance(10)) put(drv + 0x270, c.ans[kAnimTime][0]);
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
  ts::Checker k{"state_air_dodge_oracle"};
  Rng r(1);
  g_default = reinterpret_cast<const Mat4*>(o.exe.base + 0xa019980);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x28cc750, (const void*)&s_animTime},   {0x28cc330, (const void*)&s_animDur},
      {0x3673d70, (const void*)&s_timeInState}, {0x3673d20, (const void*)&s_phase},
      {0x12e8950, (const void*)&s_baseCheck},  {0x12e9dc0, (const void*)&s_jumpVf26},
      {0x12eac20, (const void*)&s_loadCfg},    {0x3256ed0, (const void*)&s_actorValue},
      {0x28d2480, (const void*)&s_handleGet},  {0x28b6720, (const void*)&s_lookup},
      {0x28ccad0, (const void*)&s_layerRoot},  {0x12eb300, (const void*)&s_baseMotion},
      {0x28c8f30, (const void*)&s_facing},     {0x34d2e50, (const void*)&s_handleId},
      {0x12e82d0, (const void*)&s_jumpOnEnter}, {0x10862b0, (const void*)&s_dataOf},
      {0x28a8970, (const void*)&s_entity},     {0xf3c9d0, (const void*)&s_targetKind},
      {0x12fb650, (const void*)&s_faceTarget}, {0xfb7150, (const void*)&s_1e8Enter},
      {0xf329f0, (const void*)&s_fallMode},    {0xfc6630, (const void*)&s_208Enter},
      {0xfb6360, (const void*)&s_1e8Exit},     {0xfc5da0, (const void*)&s_208Exit},
      {0x10b6c30, (const void*)&s_178Exit},    {0x12e8050, (const void*)&s_jumpOnExit},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.vt[0x1e0 / 8] = (const void*)&s_vf60;
  c.tmVt[0xd0 / 8] = (const void*)&s_tmVf26;
  c.tmVt[0xb0 / 8] = (const void*)&s_fall;
  put64(c.tm, c.tmVt);
  c.b8Vt[0x678 / 8] = (const void*)&s_b8;
  put64(c.b8Obj, c.b8Vt);
  put64(c.cache + 0x50, c.g);
  put64(c.cache + 0xb8, c.b8Obj);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x168, c.mgr);
  put64(c.cache + 0x250, c.tracker);

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12bee30);
  auto o_exit = o.fn<MSABI void (*)(void*, void*)>(0x12bf060);
  auto o_vf12 = o.fn<MSABI bool (*)(void*)>(0x12bf100);
  auto o_vf22 = o.fn<MSABI void (*)(void*, float*, float*, float*, float*)>(0x12bf5c0);
  auto o_vf25 = o.fn<MSABI bool (*)(void*)>(0x12bfa90);
  auto o_vf26 = o.fn<MSABI bool (*)(void*)>(0x12bfd90);
  auto o_vf27 = o.fn<MSABI bool (*)(void*)>(0x12bfd30);
  auto o_vf29 = o.fn<MSABI bool (*)(void*)>(0x12bfb70);
  auto o_vf33 = o.fn<MSABI bool (*)(void*)>(0x12bfa10);
  auto o_vf39 = o.fn<MSABI void (*)(void*)>(0x12bf1a0);
  auto o_vf41 = o.fn<MSABI void (*)(void*, float)>(0x12bf220);
  auto o_vf52 = o.fn<MSABI float (*)(void*)>(0x12bf5f0);
  auto o_vf56 =
      o.fn<MSABI Vec3* (*)(void*, Vec3*, const Vec3*, float, const Vec3*, float, float, float)>(0x12bf7b0);
  auto o_vf57 = o.fn<MSABI Vec3* (*)(void*, Vec3*, uint8_t*)>(0x12bf600);
  auto o_vf64 = o.fn<MSABI bool (*)(void*)>(0x12bfdc0);

  enum Fn { kEnter, kExit, kVf12, kVf22, kVf25, kVf26, kVf27, kVf29, kVf33, kVf39, kVf41, kVf52, kVf56, kVf57, kVf64, kFns };
  static const char* names[kFns] = {"OnEnter 0x12bee30", "OnExit 0x12bf060", "vf12 0x12bf100", "vf22 0x12bf5c0",
                                    "vf25 0x12bfa90",    "vf26 0x12bfd90",   "vf27 0x12bfd30", "vf29 0x12bfb70",
                                    "vf33 0x12bfa10",    "vf39 0x12bf1a0",   "vf41 0x12bf220", "vf52 0x12bf5f0",
                                    "vf56 0x12bf7b0",    "vf57 0x12bf600",   "vf64 0x12bfdc0"};
  int trues[kFns] = {}, drags = 0;
  alignas(16) static uint8_t drv[0x3d8], drvP[0x3d8];
  static Port port;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r);
      randomDriver(r, drv);
      tie(r, drv);
      std::memcpy(drvP, drv, sizeof drv);
      c.drvP = drvP;
      port.clear258 = false;
      AirMotionDriver& d = *reinterpret_cast<AirMotionDriver*>(drvP);
      JumpLocal& j = *reinterpret_cast<JumpLocal*>(drvP);
      AirDodgeTail& t = *reinterpret_cast<AirDodgeTail*>(drvP + 0x3a0);
      const Mat4& xf = Port::xf();
      const float dt = r.chance(5) ? 0.0f : r.uni(0.005f, 0.05f);
      uint32_t got = 0, want = 0;
      reset();
      switch (f) {
        case kEnter: {
          uint8_t req[0xa8];
          for (uint32_t off = 0; off < sizeof req; off += 4) put(req + off, val(r, -3, 3));
          put(req + 0x34, unit(r));
          put(req + 0x40, rvec(r, 10));
          put(req + 0x9c, r.next());
          req[0xa4] = uint8_t(r.next() & 0x1f);
          o_enter(drv, req);
          rewind();
          AirDodgeOnEnter(d, t, req, port);
          break;
        }
        case kExit: {
          o_exit(drv, nullptr);
          const bool cleared = Port::cache<uint8_t*>(0x258) && c.c258[0x1503e] == 0;
          AirDodgeOnExit(t, port);
          k.eq_u32(port.clear258, cleared, "OnExit 0x12bf060 +0x1503e", i);
          break;
        }
        case kVf12:
          want = o_vf12(drv);
          rewind();
          got = AirDodgeVf12(t, j.f268, port) || (call(0, kBaseCheck), c.baseCheck);
          break;
        case kVf22: {
          float a[4];
          o_vf22(drv, &a[0], &a[1], &a[2], &a[3]);
          put_bytes(1, a, sizeof a);
          const float b[4] = {d.f308, d.f308, d.f308, 1.0f};
          put_bytes(0, b, sizeof b);
          break;
        }
        case kVf25:
          if (r.chance(30)) put(drv + 0x270, -1.0f), put(drvP + 0x270, -1.0f);
          want = o_vf25(drv);
          rewind();
          got = AirDodgeVf25(t, j.f270, port);
          break;
        case kVf26: {
          want = o_vf26(drv);
          const HeroObj50& g = *reinterpret_cast<const HeroObj50*>(c.g);
          got = AirDodgeVf26(g, [] { return call(0, kJumpVf26), c.jumpVf26; });
          break;
        }
        case kVf27:
          want = o_vf27(drv);
          got = AirDodgeVf27(t, *reinterpret_cast<const float*>(c.mover + 0x6dc),
                             *reinterpret_cast<const HeroObj50*>(c.g));
          break;
        case kVf29:
          want = o_vf29(drv);
          got = AirDodgeVf29(j, *reinterpret_cast<const AirMover*>(c.mover), port);
          break;
        case kVf33:
          want = o_vf33(drv);
          rewind();
          got = AirDodgeVf33(t, port);
          break;
        case kVf39:
          o_vf39(drv);
          rewind();
          AirDodgeVf39(t, drvP[0x360], j.f278, port);
          break;
        case kVf41:
          o_vf41(drv, dt);
          rewind();
          AirDodgeAlign(d, t, xf, port);
          call(0, kBaseMotion), val(0, dt);
          break;
        case kVf52: {
          const float a = o_vf52(drv);
          put_bytes(1, &a, 4);
          put_bytes(0, &d.f308, 4);
          break;
        }
        case kVf56: {
          // Finite tuning and clock: ucrtbase's expf error path calls kernel32, which the oracle does not load.
          c.entry.timeToPeak = r.uni(0, 1), c.entry.timeToFall = r.uni(0, 1);
          c.entry.dragStartTime = r.uni(-0.2f, 1), c.entry.startingDrag = r.uni(-10, 1), c.entry.endingDrag = r.uni(-10, 1);
          put(drv + 0x3bc, r.uni(0, 2)), put(drvP + 0x3bc, *reinterpret_cast<const float*>(drv + 0x3bc));
          const Vec3 dir = r.chance(90) ? unit(r) : rvec(r, 1);
          const Vec3 disp = rvec(r, 1);
          Vec3 out{9.0f, 9.0f, 9.0f};
          o_vf56(drv, &out, &dir, 0.5f, &disp, 1.0f, 1.0f, dt);
          val(1, out);
          rewind();
          const float phase = port.TimeInPhase();
          const float f308 = d.f308;
          val(0, vf60(0, AirDodgeDisplacement(d, t, dir, dt, phase), dt));
          drags += std::memcmp(&f308, &d.f308, 4) != 0;
          break;
        }
        case kVf57: {
          uint8_t turned = 0, turnedP = 0;
          const bool flagArg = r.chance(90);
          Vec3 out{9.0f, 9.0f, 9.0f};
          o_vf57(drv, &out, flagArg ? &turned : nullptr);
          val(1, out), val(1, turned);
          rewind();
          const Vec3 p = AirDodgeFacing(d, t, xf, flagArg ? &turnedP : nullptr, port);
          val(0, p), val(0, turnedP);
          break;
        }
        case kVf64:
          want = o_vf64(drv);
          got = true;
          break;
      }
      k.eq_u32(got, want, names[f], i);
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({drvP, sizeof drvP}, {drv, sizeof drv}, names[f], i);
      trues[f] += want;
    }
  }
  for (int f = 0; f < kFns; ++f) std::fprintf(stderr, "%-18s %d cases, %d true\n", names[f], n, trues[f]);
  std::fprintf(stderr, "calls: %d face-target, %d facing requests, %d fall requests; vf56: %d drag decays (expf)\n",
               c.cnt[kFaceTarget], c.cnt[kFacing], c.cnt[kFall], drags);
  return k.report();
}

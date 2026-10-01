// Oracle test of the free-run launch off the ground (port/state/jump_down.cpp): TM vf102 0x1114d00, vf98 0x1113b30
// and TransitionJumpDownFromLedge vf100 0x1113f00, on random transition manager fields, parameters and callee
// answers. The originals run from Spider-Man2.exe with each other (the fake TM's slots +0x310 and +0x320 are the real
// functions, +0x178 and +0x360 the real constant-false ones), SignedAngle 0x3127b50, LinearStep, the 0xf3ba60 fill,
// JumpData_Ctor / SetDirection / SetType and both request constructors real. Every other callee is a logging stub:
// the combat mode, the clearance component, the sphere sweeps and their hit positions, the drop-off queries, input,
// the setting 0x59, the locomotion graph state, Xorshift128, the free-run target, the mount, wall run entry, ground
// jump and free-run transitions, configs, the mover velocity and the state requests (with their data bytes).
// Compares the result, the call logs and the transition manager after the call. Three parts: vf102, vf98 with random
// arguments, vf100 with random parameters.
// Needs the game files. Usage: state_jump_down_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_down.h"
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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t {
  kCombat, kClear, kSweep, kNearDrop, kAction, kSetting, kState, kRandom, kMount, kWallEntry, kDropoff, kGroundJump,
  kMotion, kGrav, kStick, kTravAnim, kComp2a, kVel, kPivot, kDismount, kTarget, kReach, kFreeRun,
};

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  int cnt[32] = {};  // the original's calls per kind
  // Answers.
  int32_t combat;
  float clear, sweepY[3], reach, grav, stick;
  bool sweepHit[3], nearDrop, action, mount[2], wallEntry, gj, pivotRet, dismountRet, freeRun, stateSet, targetSet;
  uint8_t setting;
  uint32_t state, rnd;
  int sweepN = 0, mountN = 0;
  Vec3 dropPt, vel;
  const void* tm_vtable[0xc0] = {};
  const void* ssm_vtable[0x20] = {};
  const void* mover_vtable[0x20] = {};
  alignas(16) uint8_t tm[0xbc0] = {}, actor[0x100] = {}, comp[0x100] = {}, owner[0x10] = {}, ssm[0xe40] = {},
                      buttons[0x10] = {}, motion[0x70] = {}, cache[0x300] = {}, mover[0x10] = {}, combat78[0x10] = {},
                      comp288[0x10] = {}, graph[0x80] = {}, lock128[0x70] = {}, dropoff[0x490] = {},
                      targeting[0x10] = {}, target[0x50] = {}, hit[0x30] = {}, travcfg[0x1d00] = {};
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
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint32_t rva(const void* p) { return uint32_t((const uint8_t*)p - c.base); }

void logSweep(int who, const Vec3& from, const Vec3& to, float radius) {
  call(who, kSweep), val(who, from), val(who, to), val(who, radius);
}
void logGroundJump(int who, const SwingJumpData& d) {
  uint8_t b[sizeof d];
  std::memcpy(b, &d, sizeof b);
  b[0x3f] = 0;
  call(who, kGroundJump), put_bytes(who, b, sizeof b);
}
void logPivot(int who, const void* d) {
  uint8_t b[0x40];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0, b[0x3f] = 0;
  call(who, kPivot), put_bytes(who, b, sizeof b);
}
void logDismount(int who, const void* d) {
  uint8_t b[0xa4];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0, b[0x93] = 0, b[0x9b] = 0;
  b[0x9a] &= 3;
  call(who, kDismount), put_bytes(who, b, sizeof b);
}
bool mountAnswer() { return c.mount[c.mountN++ & 1]; }

struct Port final : FreeRunLaunchEnv {
  JumpMotionConfig MotionConfig(uint32_t type) override {
    call(0, kMotion), val(0, type);
    JumpMotionConfig m;
    std::memcpy(&m, c.motion + 0x20, sizeof m);
    return m;
  }
  float StickInput() override { return call(0, kStick), c.stick; }
  uint32_t TraversalAnim(uint32_t) override { return call(0, kTravAnim), 0u; }
  bool OverrideAnim(uint32_t*) override { return call(0, kComp2a), false; }
  float HeroGravity() override { return call(0, kGrav), c.grav; }
  int32_t CombatMode() override { return call(0, kCombat), c.combat; }
  float Clearance(const Vec3& dir) override { return call(0, kClear), val(0, dir), c.clear; }
  bool DownSweep(const Vec3& from, const Vec3& to, float* hitY) override {
    logSweep(0, from, to, 0.2f);
    const int i = c.sweepN++;
    *hitY = c.sweepY[i];
    return c.sweepHit[i];
  }
  bool NearDropoff() override { return call(0, kNearDrop), c.nearDrop; }
  bool ActionPressed() override { return call(0, kAction), c.action; }
  bool Setting59() override { return call(0, kSetting), c.setting == 1; }
  uint32_t LocomotionState() override { return call(0, kState), c.stateSet ? c.state : 0; }
  uint32_t Random() override { return call(0, kRandom), c.rnd; }
  bool Mount(bool b, bool cc) override { return call(0, kMount), val(0, uint8_t(b)), val(0, uint8_t(cc)), mountAnswer(); }
  bool WallRunEntry(const Vec3& dir, uint32_t state) override {
    return call(0, kWallEntry), val(0, dir), val(0, state), c.wallEntry;
  }
  Vec3 DropoffHighest() override { return call(0, kDropoff), c.dropPt; }
  bool GroundJump(const SwingJumpData& d) override { return logGroundJump(0, d), c.gj; }
  Vec3 MoverVelocity() override { return call(0, kVel), c.vel; }
  bool RequestPivot(const PivotDismountRequest& r) override { return logPivot(0, &r), c.pivotRet; }
  bool RequestDismount(const FallData& j) override { return logDismount(0, &j), c.dismountRet; }
  bool InputHeld() override { return c.ssm[0xe38]; }
  const freerun::FitTarget* LaunchTarget() override {
    call(0, kTarget);
    return c.targetSet ? reinterpret_cast<const freerun::FitTarget*>(c.target) : nullptr;
  }
  float TargetReach() override { return call(0, kReach), c.reach; }
  bool FreeRun(bool a) override { return call(0, kFreeRun), val(0, uint8_t(a)), c.freeRun; }
};

// The original's side.
MSABI void* s_comp(void* list, const void* cls) {
  need(list == c.actor + 0x80 || list == c.actor + 0x58);
  if (rva(cls) == 0xb1f3fb0) return call(1, kComp2a), nullptr;
  need(rva(cls) == 0xb1f26d0);
  return c.comp;
}
MSABI void* s_motion(void* actor, int type) { return need(actor == c.actor), call(1, kMotion), val(1, uint32_t(type)), c.motion; }
MSABI float s_grav(void* actor) { return need(actor == c.actor), call(1, kGrav), c.grav; }
MSABI float s_stick(void* actor, float, uint32_t, uint32_t, int) { return need(actor == c.actor), call(1, kStick), c.stick; }
MSABI void* s_travanim(void*) { return call(1, kTravAnim), c.comp; }
MSABI void* s_travcfg(void* owner) { return need(owner == c.owner), c.travcfg; }
MSABI int32_t s_combat(void* p) { return need(p == c.combat78), call(1, kCombat), c.combat; }
MSABI float s_clear(void* p, const Vec3* dir) { return need(p == c.comp288), call(1, kClear), val(1, *dir), c.clear; }
MSABI void s_nop() {}
MSABI void* s_queryActor(void* actor) { return need(actor == c.actor), nullptr; }
MSABI void* s_sweep(void* world, void* q, const Vec3* from, const Vec3* to, float radius, const void* filter) {
  need(world == *reinterpret_cast<void* const*>(c.base + 0x9f57530) && q && rva(filter) == 0x542fd40);
  logSweep(1, *from, *to, radius);
  const int i = c.sweepN++;
  put(c.hit + 0x18 + 4, c.sweepY[i]);
  return c.sweepHit[i] ? (void*)c.hit : nullptr;
}
MSABI float* s_hitPos(void* hit, int i) { return need(hit == c.hit && i == 0), reinterpret_cast<float*>(c.hit + 0x18); }
MSABI bool s_nearDrop(float a, float b, void* actor) {
  need(a == 5.0f && b == 5.0f && actor == c.actor);
  return call(1, kNearDrop), c.nearDrop;
}
MSABI bool s_action(void* bc, uint32_t hash, float t, float u, uint8_t x, uint8_t y) {
  need(bc == c.buttons && hash == 0x83646ce7 && t == 0.2f && u == -1.0f && x == 0 && y == 0);
  return call(1, kAction), c.action;
}
MSABI uint8_t s_setting(void* table, const int* key) {
  need(rva(table) == 0xb6c9270 && *key == 0x59);
  return call(1, kSetting), c.setting;
}
MSABI int* s_handleGet(void* g, int* out, int z) { return need(g == c.graph + 0x70 && z == 0), *out = 0x4321, out; }
MSABI void* s_registry(void* reg, int id) {
  need(rva(reg) == 0xba9da60 && id == 0x4321);
  return call(1, kState), c.stateSet ? (void*)&c.state : nullptr;
}
MSABI void s_graphGet(void* g, float*, uint32_t hash, uint8_t mode) { need(g == c.graph + 0x70 && hash == 0x995ee29c && mode == 1); }
MSABI uint32_t s_random() { return call(1, kRandom), c.rnd; }
MSABI bool s_mount(void* tm, uint8_t a, void* p3, void* p4, uint8_t b, void* p6, uint8_t cc) {
  need(tm == c.tm && a == 0 && !p3 && !p4 && !p6);
  return call(1, kMount), val(1, uint8_t(b != 0)), val(1, uint8_t(cc != 0)), mountAnswer();
}
MSABI bool s_wallEntry(void* tm, const Vec3* dir, uint32_t state) {
  need(tm == c.tm);
  return call(1, kWallEntry), val(1, *dir), val(1, state), c.wallEntry;
}
MSABI void s_dropoff(void* d, float* out, float a, float b) {
  need(d == c.dropoff && a == 20.0f && b == 8.0f);
  call(1, kDropoff), std::memcpy(out, &c.dropPt, 12);
}
MSABI bool s_gj(void* tm, uint8_t type, uint32_t flags, const Vec3* dir, const SwingJumpData* d, float window) {
  need(tm == c.tm && type == 2 && flags == 1 && !dir && d && window == 0.2f);
  return logGroundJump(1, *d), c.gj;
}
MSABI float* s_vel(void* m, float* out, uint8_t zero) {
  need(m == c.mover && zero == 0);
  call(1, kVel), std::memcpy(out, &c.vel, 12);
  return out;
}
MSABI bool s_request(void* ssm, const void* cls, const void* d) {
  need(ssm == c.ssm);
  if (rva(cls) == 0xb247bb0) return logPivot(1, d), c.pivotRet;
  need(rva(cls) == 0xb2462b0);
  return logDismount(1, d), c.dismountRet;
}
MSABI void* s_target(void* t) {
  need(t == c.targeting);
  return call(1, kTarget), c.targetSet ? (void*)c.target : nullptr;
}
MSABI float s_reach(void* t) { return need(t == c.targeting), call(1, kReach), c.reach; }
MSABI bool s_freeRun(void* tm, uint8_t a, const Vec3* dir, float maxAngle, uint8_t b, uint8_t cc) {
  need(tm == c.tm && !dir && __builtin_bit_cast(uint32_t, maxAngle) == 0x40c90fdb && b == 0 && cc == 0);
  return call(1, kFreeRun), val(1, uint8_t(a != 0)), c.freeRun;
}

Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 rvec(Rng& r, float a) {
  if (r.chance(5)) return {ext(r), ext(r), ext(r)};
  return {r.uni(-a, a), r.uni(-a, a), r.uni(-a, a)};
}
Vec3 flatDir(Rng& r) {
  if (r.chance(10)) return r.chance(50) ? unit(r) : rvec(r, 1);
  const float a = r.uni(-3.2f, 3.2f);
  return {std::sin(a), 0.0f, std::cos(a)};
}
// Hero height over a probed ground: around the 0.45, 1, 4, 5 and 6 m thresholds, or anything.
float dropValue(Rng& r) {
  static const float k[] = {0.0f, 0.3f, 0.45f, 0.5f, 0.9f, 1.0f, 2.0f, 3.9f, 4.0f, 5.0f, 5.5f, 8.0f, 25.0f, -1.0f};
  return r.chance(40) ? k[r.next() % 14] : r.chance(90) ? r.uni(-1, 30) : ext(r);
}
uint32_t stateHash(Rng& r) {
  static const uint32_t k[] = {0x47ff383c, 0x14ab83b5, 0x1ef98d21, 0x157809e7, 0x3b360b5b, 0x8741b81b, 0x7d4e8578,
                               0xbdf0055f, 0xeea4bed6, 0xe4f6b042, 0xadc63069, 0xdb318ed2, 0xa6e83529, 0xd01f8b92,
                               0x88a63795, 0xbc41fbf5, 0xfe51892e, 0x838832d5, 0xf57f8c6e};
  return r.chance(70) ? k[r.next() % 19] : uint32_t(r.next());
}

void randomize(Rng& r) {
  const Vec3 pos{r.uni(-500, 500), r.uni(-10, 300), r.uni(-500, 500)};
  put(c.tm + 0x710, pos);
  put(c.tm + 0x6f0, r.chance(80) ? Vec3{0.0f, 1.0f, 0.0f} : unit(r));
  put(c.tm + 0x700, flatDir(r));
  put(c.tm + 0x760, flatDir(r));
  put<uint32_t>(c.tm + 0x7c0, r.chance(85) ? 0u : uint32_t(r.next()) & 0x40000);
  put<uint32_t>(c.tm + 0x7c4, r.chance(70) ? 0u : uint32_t(r.next()) & 0x110);
  put<uint32_t>(c.tm + 0x7d0, r.chance(50) ? 0u : uint32_t(r.next()) & 0x180100);
  put(c.tm + 0x7d4, r.chance(10) ? 0.04f : r.chance(80) ? r.uni(0, 1) : r.chance(50) ? r.uni(0, 0.05f) : ext(r));
  put(c.tm + 0x7e8, r.chance(90) ? r.uni(-1, 1) : ext(r));
  c.tm[0x7ff] = uint8_t(r.next());
  c.tm[0x802] = uint8_t(r.chance(70) ? 0x40 : r.next());
  put(c.tm + 0xa98, val(r, -1, 1));
  put(c.tm + 0xad8, double(r.uni(0, 1000)));
  c.ssm[0xe38] = uint8_t(r.chance(30));
  put64(c.cache + 0x78, r.chance(60) ? c.combat78 : nullptr);
  put64(c.cache + 0x288, r.chance(60) ? c.comp288 : nullptr);
  put64(c.cache + 0x240, r.chance(90) ? c.targeting : nullptr);
  put<int32_t>(c.lock128 + 0x68, r.chance(90) ? 0 : int32_t(r.next() | 1));
  put(c.dropoff + 0x48c, r.chance(10) ? ext(r) : r.chance(50) ? r.uni(0, 20) : r.uni(20, 60));
  // Answers.
  c.combat = r.chance(70) ? int32_t(r.next() % 6) : int32_t(r.next());
  c.clear = r.chance(10) ? ext(r) : r.uni(0, 3);
  for (int i = 0; i < 3; ++i) {
    c.sweepHit[i] = r.chance(80);
    const float d = i && r.chance(30) ? pos.y - c.sweepY[0] : dropValue(r);
    c.sweepY[i] = pos.y - d;
  }
  c.nearDrop = r.chance(30), c.action = r.chance(50), c.setting = uint8_t(r.chance(60) ? 1 : r.next() % 3);
  c.stateSet = r.chance(90), c.state = stateHash(r), c.rnd = uint32_t(r.next());
  c.mount[0] = r.chance(20), c.mount[1] = r.chance(20), c.wallEntry = r.chance(20), c.gj = r.chance(50);
  c.dropPt = r.chance(50) ? Vec3{pos.x + r.uni(-30, 30), pos.y - r.uni(-5, 60), pos.z + r.uni(-30, 30)} : rvec(r, 300);
  c.vel = r.chance(10) ? rvec(r, 1) : Vec3{r.uni(-12, 12), r.uni(-5, 5), r.uni(-12, 12)};
  c.pivotRet = r.chance(70), c.dismountRet = r.chance(70), c.freeRun = r.chance(50);
  c.targetSet = r.chance(60), c.reach = val(r, -1, 4);
  for (auto& b : c.target) b = uint8_t(r.next());
  put(c.target + 0x10, Vec3{pos.x + r.uni(-8, 8), pos.y + r.uni(-3, 3), pos.z + r.uni(-8, 8)});
  c.target[0x43] = uint8_t(r.chance(50) ? 0 : r.next());
  // Configs.
  for (auto& b : c.motion) b = uint8_t(r.next());
  const JumpMotionConfig m{val(r, 0, 3), val(r, 0.1f, 1), r.chance(10) ? 0.0f : val(r, 0.1f, 1)};
  std::memcpy(c.motion + 0x20, &m, sizeof m);
  c.grav = r.chance(10) ? ext(r) : r.uni(-40, -5);
  c.stick = r.uni(0, 1);
}

JumpDownWorld world(const ts::Oracle& o) {
  JumpDownWorld w;
  uint64_t p;
  std::memcpy(&p, c.cache + 0x78, 8), w.cache78 = p != 0;
  std::memcpy(&p, c.cache + 0x288, 8), w.cache288 = p != 0;
  std::memcpy(&p, c.cache + 0x240, 8), w.cache240 = p != 0;
  std::memcpy(&w.lock128, c.lock128 + 0x68, 4);
  std::memcpy(&w.dropoffReach, c.dropoff + 0x48c, 4);
  w.stickMin = o.exe.ref<float>(0x99c181c);
  w.now = o.exe.ref<double>(0xc10e6e0);
  w.dismountTypeId = o.exe.ref<uint32_t>(0xb24632c);
  w.pivotTypeId = o.exe.ref<uint32_t>(0xb247c2c);
  return w;
}

struct Run {
  alignas(16) uint8_t tm[sizeof c.tm];
  void begin() {
    std::memcpy(tm, c.tm, sizeof tm);
    for (auto& l : c.log) l.clear();
    c.sweepN = 0, c.mountN = 0;
  }
  TransitionManager& port() {
    c.sweepN = 0, c.mountN = 0;
    return *reinterpret_cast<TransitionManager*>(tm);
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_jump_down_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bd860, (const void*)&s_comp},      {0x29bea20, (const void*)&s_comp},       {0xf3c0d0, (const void*)&s_motion},
      {0xf2fcf0, (const void*)&s_grav},       {0x144da50, (const void*)&s_stick},      {0x107db10, (const void*)&s_travanim}, {0x107e070, (const void*)&s_travcfg},
      {0x1069280, (const void*)&s_combat},    {0xf5f1a0, (const void*)&s_clear},       {0x2bcdee0, (const void*)&s_nop},
      {0x2be4170, (const void*)&s_queryActor}, {0x2bd6cd0, (const void*)&s_nop},       {0x2bd6bc0, (const void*)&s_nop},
      {0x2bd6b90, (const void*)&s_nop},       {0x2c00950, (const void*)&s_sweep},      {0x2bf1a40, (const void*)&s_hitPos},
      {0xf0c150, (const void*)&s_nearDrop},   {0x1056430, (const void*)&s_action},     {0x3603cd0, (const void*)&s_setting},
      {0x28d2480, (const void*)&s_handleGet}, {0x28b6720, (const void*)&s_registry},   {0x28d2a10, (const void*)&s_graphGet},
      {0x307ec20, (const void*)&s_random},    {0xf0bb50, (const void*)&s_dropoff},     {0x10a11c0, (const void*)&s_target},
      {0x10a1130, (const void*)&s_reach},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  put64(c.comp + 0x80, c.owner);
  put64(c.tm, c.tm_vtable);
  put64(c.tm + 0x10, c.actor);
  put64(c.tm + 0x50, c.ssm);
  put64(c.tm + 0x60, c.buttons);
  put64(c.tm + 0x658, c.cache);
  c.tm_vtable[0x178 / 8] = c.base + 0x11097d0;
  c.tm_vtable[0x2a8 / 8] = (const void*)&s_gj;
  c.tm_vtable[0x308 / 8] = (const void*)&s_freeRun;
  c.tm_vtable[0x310 / 8] = c.base + 0x1113b30;
  c.tm_vtable[0x320 / 8] = c.base + 0x1113f00;
  c.tm_vtable[0x328 / 8] = (const void*)&s_wallEntry;
  c.tm_vtable[0x348 / 8] = (const void*)&s_mount;
  c.tm_vtable[0x360 / 8] = c.base + 0x1115bb0;
  c.ssm_vtable[0x50 / 8] = (const void*)&s_request;
  put64(c.ssm, c.ssm_vtable);
  c.mover_vtable[0x80 / 8] = (const void*)&s_vel;
  put64(c.mover, c.mover_vtable);
  put64(c.cache + 0x50, c.graph);
  put64(c.cache + 0xe8, c.dropoff);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x128, c.lock128);

  auto o_vf102 = o.fn<MSABI bool (*)(void*, uint8_t)>(0x1114d00);
  auto o_vf98 = o.fn<MSABI bool (*)(void*, uint8_t, uint64_t, uint8_t, const Vec3*)>(0x1113b30);
  auto o_vf100 = o.fn<MSABI bool (*)(void*, const JumpDownParams*)>(0x1113f00);
  static Port port;
  Run run;
  int n_true[3] = {};
  for (int part = 0; part < 3; ++part) {
    for (int i = 0; i < n; ++i) {
      randomize(r);
      o.exe.ref<double>(0xc10e6e0) = r.uni(0, 1000);
      const JumpDownWorld w = world(o);
      run.begin();
      bool want, got;
      if (part == 0) {
        const bool a = r.chance(50);
        want = o_vf102(c.tm, a);
        got = TransitionGroundFreeRun(run.port(), a, w, port);
      } else if (part == 1) {
        const bool b = r.chance(50), reach = r.chance(50);
        const Vec3 d = flatDir(r);
        const Vec3* dir = r.chance(50) ? &d : nullptr;
        want = o_vf98(c.tm, b, r.next(), reach, dir);
        got = TransitionFreeRunLaunch(run.port(), b, reach, dir, w, port);
      } else {
        JumpDownParams p;
        std::memset(&p, 0, sizeof p);
        p.f00 = uint32_t(r.next());
        p.dir = flatDir(r);
        p.anim = r.chance(70) ? 0 : uint32_t(r.next());
        p.dist = r.chance(10) ? ext(r) : r.chance(30) ? r.uni(0.25f, 0.35f) : r.uni(-1, 3);
        p.mount = uint8_t(r.chance(50)), p.force = uint8_t(r.chance(20)), p.run = uint8_t(r.chance(30));
        want = o_vf100(c.tm, &p);
        got = TransitionJumpDownFromLedge(run.port(), p, w, port);
      }
      static const char* const name[3] = {"0x1114d00", "0x1113b30", "0x1113f00"};
      char what[64];
      std::snprintf(what, sizeof what, "%s result", name[part]);
      k.eq_u32(got, want, what, i);
      std::snprintf(what, sizeof what, "%s calls", name[part]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      std::snprintf(what, sizeof what, "%s tm", name[part]);
      k.eq_bytes({run.tm, sizeof run.tm}, {c.tm, sizeof c.tm}, what, i);
      n_true[part] += want;
    }
  }
  std::fprintf(stderr, "%d cases per function; true: vf102 %d, vf98 %d, vf100 %d; original's calls: %d sweeps, "
               "%d mounts, %d wall run entries, %d ground jumps, %d pivot requests, %d dismount requests, %d free runs, "
               "%d random anim pairs\n",
               n, n_true[0], n_true[1], n_true[2], c.cnt[kSweep], c.cnt[kMount], c.cnt[kWallEntry], c.cnt[kGroundJump],
               c.cnt[kPivot], c.cnt[kDismount], c.cnt[kFreeRun], c.cnt[kRandom]);
  return k.report();
}

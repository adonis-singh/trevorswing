// Oracle test of HeroStateBeamMoveLocal::CheckTransitions 0x120d250 (port/state/beam_move.cpp) and
// HeroStateBeamIdleChargeJumpLocal::CheckTransitions 0x120a0d0 (port/state/beam.cpp): the exe runs on a fake Local, TM,
// cache and LedgeRef with 0x1204470, 0x1138aa0, 0x1204780 and 0x1204730 (with the request ctors) native; its engine
// calls (Ready, the TM checks and vfuncs, the jump direction, the handle resolve and components, the finder, the
// walk-off, the side input, State_TimeInPhase, 0x3673dc0, the request) go to stubs that answer and append to a call
// log, and the port's env appends the same records. 0x120a0d0 runs BeamIdle's CheckTransitions 0x120a530 natively up
// to its TM checks (Ready, combat 0x115c720 / 0x115c690 with the time in state, 0x113b0d0, tm vf+0x688: answered so
// that it returns there), then the tracker charge and TransitionBeamIdle tm vf+0x6d8. Per case: the result, the Local
// bytes and the logs must match. Needs the game files.
//
//   state_beam_move_check_oracle [cases]
#include <immintrin.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam_move.h"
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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("");
      default: return uni(-range, range);
    }
  }
};

Vec3 dir(Rng& r) {
  switch (r.next() % 10) {
    case 0: return {0.0f, 0.0f, 0.0f};
    case 1: return {r.any(1), r.any(1), r.any(1)};
    default: {
      const Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{1, 0, 0};
    }
  }
}

enum Id {
  kReady = 1, kInputs, kSides, kB0d0, kQ9210, kTm688, kTm1c0, kTm1f8, kTm4c0, kTm170, kTm260, kTm278, kTm3e0, kJumpDir,
  kResolve, kScale, kGround, kJump, kTm728, kB9a0, kBe0, kPastEnd, kForward, kNear, kWalkoff, kSideIn, kTm650, kPhaseT,
  kClipDone, kMacro, kBlocked, kRequest, kHop, kCombat, kMode12, kStateT, kTm6d8, kTm6d8F40
};
struct Call {
  int id;
  uint32_t a, b;
  float f;
  bool operator==(const Call& o) const { return id == o.id && a == o.a && b == o.b && !std::memcmp(&f, &o.f, 4); }
};
std::vector<Call> g_log;
void log(int id, uint32_t a = 0, uint32_t b = 0, float f = 0.0f) { g_log.push_back({id, a, b, f}); }

uint32_t hash(const void* p, size_t n, uint32_t h = 2166136261u) {
  for (size_t i = 0; i < n; i++) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619u;
  return h;
}
uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

struct Answers {
  bool ready, b0d0, q9210, tm688, tm1c0, tm1f8, tm4c0, tm170, tm260, tm278, tm3e0, hasDir;
  Vec3 dir;
  bool resolves, pathComp;
  float scale;
  bool ground, jump, tm728, b9a0, be0, sideComp, pastEnd, forward, near, walk[2], perchComp, sideIn, tm650;
  float phaseT;
  bool clipDone, tracker, macro, globSet, blocked, request[2], hop;
  float charge;
  int nWalk, nRequest;
  bool combat, mode12, tm6d8;
  float stateT;
} g_a;

alignas(16) uint8_t g_loc[0x2b0], g_tm[0x900], g_actor[0x100], g_cache[0x300], g_ref[0x44], g_ent[0x100],
    g_pathComp[0x10], g_sideComp[0x80], g_perchComp[0x10], g_mover[0x480], g_finder[0x10], g_points[0x10],
    g_tracker[0x300], g_macro[0x10], g_mgr[0x10], g_owner[0x10], g_cfg[0x200], g_glob[0x10], g_proc[0x10], g_xf[0x40];
void* g_locVt[0x20];
void* g_tmVt[0x100];
void* g_macroVt[0x20];

void need(bool ok) {
  if (!ok) std::abort();
}
const void* exeAt(uint64_t a) { return ts::Oracle::get().exe.at(a); }
const ledge::Entry& ref() { return *reinterpret_cast<const ledge::Entry*>(g_ref); }

void inputs(uint8_t block[0x40], Vec3* stickDir, float* stickMag) {
  log(kInputs);
  const void* xf = *reinterpret_cast<void**>(g_actor);
  std::memcpy(block, xf ? xf : exeAt(0xa019980), 0x40);
  std::memcpy(stickDir, g_tm + 0x760, 12);
  std::memcpy(stickMag, g_tm + 0x7d4, 4);
}
bool resolve() {
  log(kResolve, uint32_t(ref().handle));
  return g_a.resolves;
}
bool jumpDir(Vec3* out) {
  log(kJumpDir);
  if (g_a.hasDir) *out = g_a.dir;
  return g_a.hasDir;
}
uint32_t jumpHash(const SwingJumpData& d) {
  return hash(reinterpret_cast<const uint8_t*>(&d) + 0x40, 0x18, hash(&d, 0x3f));
}
bool walkoff(const Vec3& d, uint32_t type) {
  log(kWalkoff, hash(&d, 12), type);
  return g_a.walk[g_a.nWalk++];
}
uint32_t requestHash(const void* d) {
  const uint8_t* p = static_cast<const uint8_t*>(d);
  return hash(p + 0x21, 0x4e - 0x21, hash(p, 0x1d));
}
bool request(uint32_t classInfo, const void* d) {
  need(classInfo == 0xb237940 || classInfo == 0xb237840);
  log(kRequest, classInfo, requestHash(d));
  return g_a.request[g_a.nRequest++];
}

// exe stubs
MSABI bool s_ready(const void* o) {
  need(o == g_mgr);
  log(kReady);
  return g_a.ready;
}
MSABI void s_inputs(uint8_t* self) {
  need(self == g_loc);
  BeamMoveLocal& L = *reinterpret_cast<BeamMoveLocal*>(self);
  inputs(L.b.actorBlock, &L.b.stickDir, &L.b.stickMag);
}
MSABI void s_sides(const void* self) {
  need(self == g_loc);
  log(kSides);
}
MSABI bool s_b0d0(const void* tm) {
  need(tm == g_tm);
  log(kB0d0);
  return g_a.b0d0;
}
MSABI bool s_q9210(const void* self) {
  need(self == g_loc);
  log(kQ9210);
  return g_a.q9210;
}
MSABI bool s_tm688(const void* tm, uint64_t a, uint64_t b, uint64_t c) {
  need(tm == g_tm && !uint8_t(a) && !uint8_t(b) && !uint8_t(c));
  log(kTm688);
  return g_a.tm688;
}
MSABI bool s_tm1c0(const void* tm) {
  need(tm == g_tm);
  log(kTm1c0);
  return g_a.tm1c0;
}
MSABI bool s_tm1f8(const void* tm) {
  need(tm == g_tm);
  log(kTm1f8);
  return g_a.tm1f8;
}
MSABI bool s_tm4c0(const void* tm, const void* r, uint8_t z) {
  need(tm == g_tm && r == g_ref && !z);
  log(kTm4c0);
  return g_a.tm4c0;
}
MSABI bool s_tm170(const void* tm, float w) {
  need(tm == g_tm);
  log(kTm170, 0, 0, w);
  return g_a.tm170;
}
MSABI bool s_tm260(const void* tm, uint8_t z, uint8_t one) {
  need(tm == g_tm && !z && one == 1);
  log(kTm260);
  return g_a.tm260;
}
MSABI bool s_tm278(const void* tm, const void* r, uint8_t one) {
  need(tm == g_tm && r == g_ref && one == 1);
  log(kTm278);
  return g_a.tm278;
}
MSABI bool s_tm3e0(const void* tm, uint32_t flags, uint64_t a, uint64_t b) {
  need(tm == g_tm && !uint8_t(a) && !uint8_t(b));
  log(kTm3e0, flags);
  return g_a.tm3e0;
}
MSABI bool s_jumpDir(const void* self, Vec3* out) {
  need(self == g_loc);
  return jumpDir(out);
}
MSABI const void* s_resolve(const uint64_t* h) {
  need(*h == ref().handle);
  return resolve() ? g_ent : nullptr;
}
MSABI const void* s_comp(const uint8_t* at, const void* cls) {
  const uint8_t* owner = at == g_ent + 0x80 || at == g_ent + 0x58 ? g_ent : g_actor;
  uint16_t n;
  std::memcpy(&n, owner + 0x88, 2);
  need(at == owner + (n ? 0x80 : 0x58));
  if (owner == g_ent && cls == exeAt(0xae9d900)) return g_a.pathComp ? g_pathComp : nullptr;
  if (owner == g_ent && cls == exeAt(0xb1f8b70)) return g_a.sideComp ? g_sideComp : nullptr;
  need(owner == g_actor && cls == exeAt(0xb1f12f0));
  return g_a.perchComp ? g_perchComp : nullptr;
}
MSABI float s_scale(const void* comp, float t, uint8_t one) {
  need(comp == g_pathComp && one == 1);
  log(kScale, 0, 0, t);
  return g_a.scale;
}
MSABI bool s_ground(const void* tm, uint8_t type, uint32_t flags, const Vec3* d, const SwingJumpData* jd, float w) {
  need(tm == g_tm && type == 3 && flags == 0x106);
  log(kGround, d ? hash(d, 12) : 0, jumpHash(*jd), w);
  return g_a.ground;
}
MSABI bool s_jump(const void* tm, float w, uint8_t z, uint8_t one, uint32_t a, uint64_t b, uint64_t c, float m1,
                  int32_t n1) {
  need(tm == g_tm && !z && one == 1 && !a && !b && !c && m1 == -1.0f && n1 == -1);
  log(kJump, 0, 0, w);
  return g_a.jump;
}
MSABI bool s_tm728(const void* tm) {
  need(tm == g_tm);
  log(kTm728);
  return g_a.tm728;
}
MSABI const void* s_proc(const void* self) {
  need(self == g_loc);
  return g_proc;
}
MSABI bool s_b9a0(const void* tm, uint32_t clip, uint8_t chargeType, const void* r) {
  need(tm == g_tm && r == g_ref);
  log(kB9a0, clip, chargeType);
  return g_a.b9a0;
}
MSABI bool s_be0(const void* self) {
  need(self == g_loc);
  log(kBe0);
  return g_a.be0;
}
MSABI const void* s_finder(const void* h) {
  need(h == g_loc + 0x148);
  return g_finder;
}
MSABI bool s_pastEnd(const void* f) {
  need(f == g_finder);
  log(kPastEnd);
  return g_a.pastEnd;
}
MSABI bool s_forward(const void* f) {
  need(f == g_finder);
  log(kForward);
  return g_a.forward;
}
MSABI bool s_near(const void* pts, float dist, float h) {
  need(pts == g_points);
  log(kNear, U(h), 0, dist);
  return g_a.near;
}
MSABI bool s_walkoff(const void* self, const Vec3* d, uint32_t type) {
  need(self == g_loc);
  return walkoff(*d, type);
}
MSABI const void* s_config(const void* owner) {
  need(owner == g_owner);
  return g_cfg;
}
MSABI bool s_sideIn(const void* comp, const Vec3* stick, float angle) {
  need(comp == g_perchComp && stick == reinterpret_cast<const Vec3*>(g_loc + 0x18c));
  log(kSideIn, hash(stick, 12), 0, angle);
  return g_a.sideIn;
}
MSABI bool s_tm650(const void* tm) {
  need(tm == g_tm);
  log(kTm650);
  return g_a.tm650;
}
MSABI float s_phaseT(const void* self, uint32_t i) {
  need(self == g_loc && i == 0);
  log(kPhaseT);
  return g_a.phaseT;
}
MSABI bool s_clipDone(const void* self, uint32_t i) {
  need(self == g_loc && i == 0);
  log(kClipDone);
  return g_a.clipDone;
}
MSABI bool s_macro(const void* m, uint32_t bit) {
  need(m == g_macro && bit == 0x100);
  log(kMacro);
  return g_a.macro;
}
MSABI bool s_blocked(const void* g, const void* cls) {
  need(g == g_glob && cls == exeAt(0xb237a40));
  log(kBlocked);
  return g_a.blocked;
}
MSABI bool s_request(const void* self, const void* cls, const void* d) {
  need(self == g_loc);
  const uint32_t c = cls == exeAt(0xb237940) ? 0xb237940 : cls == exeAt(0xb237840) ? 0xb237840 : 0;
  return request(c, d);
}
MSABI bool s_combat(const void* o) {
  need(o == g_mgr);
  log(kCombat);
  return g_a.combat;
}
MSABI bool s_mode12(const void* o) {
  need(o == g_mgr);
  log(kMode12);
  return g_a.mode12;
}
MSABI float s_stateT(const void* self) {
  need(self == g_loc);
  log(kStateT);
  return g_a.stateT;
}
bool tm6d8(bool ent, float t, uint32_t anim, uint32_t flags, float f40) {
  log(kTm6d8, anim, flags | (ent ? 1u << 31 : 0u), t);
  log(kTm6d8F40, 0, 0, f40);
  return g_a.tm6d8;
}
MSABI bool s_tm6d8(const void* tm, const void* ent, float t, uint32_t anim, uint32_t flags, float f40) {
  need(tm == g_tm && (!ent || ent == g_ent));
  return tm6d8(ent != nullptr, t, anim, flags, f40);
}
MSABI bool s_hop(const void* self, uint64_t a, uint64_t b, uint64_t c) {
  need(self == g_loc && !uint8_t(a) && !uint8_t(b) && !uint8_t(c));
  log(kHop);
  return g_a.hop;
}

// The BeamCheckEnv answers both Locals' CheckTransitions share.
template <class Base>
struct PortBeamCheck : Base {
  bool Ready() override {
    log(kReady);
    return g_a.ready;
  }
  void Inputs(uint8_t block[0x40], Vec3* stickDir, float* stickMag) override { inputs(block, stickDir, stickMag); }
  void RefreshSides() override { log(kSides); }
  bool Tm113b0d0() override {
    log(kB0d0);
    return g_a.b0d0;
  }
  bool Tm688() override {
    log(kTm688);
    return g_a.tm688;
  }
  bool Tm1c0() override {
    log(kTm1c0);
    return g_a.tm1c0;
  }
  bool Tm1f8() override {
    log(kTm1f8);
    return g_a.tm1f8;
  }
  bool Tm4c0() override {
    log(kTm4c0);
    return g_a.tm4c0;
  }
  bool Tm170(float w) override {
    log(kTm170, 0, 0, w);
    return g_a.tm170;
  }
  bool Tm260() override {
    log(kTm260);
    return g_a.tm260;
  }
  bool Tm278() override {
    log(kTm278);
    return g_a.tm278;
  }
  bool Tm3e0(uint32_t flags) override {
    log(kTm3e0, flags);
    return g_a.tm3e0;
  }
  bool JumpDir(Vec3* out) override { return jumpDir(out); }
  bool PathJumpScale(float t, float* out) override {
    if (!resolve() || !g_a.pathComp) return false;
    log(kScale, 0, 0, t);
    *out = g_a.scale;
    return true;
  }
  bool GroundJump(uint8_t type, uint32_t flags, const Vec3* d, const SwingJumpData& jd, float w) override {
    need(type == 3 && flags == 0x106);
    log(kGround, d ? hash(d, 12) : 0, jumpHash(jd), w);
    return g_a.ground;
  }
  bool Jump(float w) override {
    log(kJump, 0, 0, w);
    return g_a.jump;
  }
  bool Tm728() override {
    log(kTm728);
    return g_a.tm728;
  }
  bool Tm113b9a0(uint32_t clip, bool chargeType) override {
    log(kB9a0, clip, chargeType);
    return g_a.b9a0;
  }
  bool Tm650() override {
    log(kTm650);
    return g_a.tm650;
  }
  bool Q1219210() override {
    log(kQ9210);
    return g_a.q9210;
  }
  BeamWalkConfig Config() override {
    BeamWalkConfig c;
    std::memcpy(&c, g_cfg + 0x158, sizeof c);
    return c;
  }
  bool HasActorPerch() override { return g_a.perchComp; }
  bool SideInput(const Vec3& stick, float angle) override {
    log(kSideIn, hash(&stick, 12), 0, angle);
    return g_a.sideIn;
  }
  bool NoSideExit() override {
    if (!resolve() || !g_a.sideComp) return false;
    uint32_t bits;
    std::memcpy(&bits, g_sideComp + 0x78, 4);
    return (bits >> 8) & 1;
  }
  bool Walkoff(const Vec3& d, uint32_t type) override { return walkoff(d, type); }
  bool Q12045f0() override {
    log(kHop);
    return g_a.hop;
  }
  bool Q1204be0() override {
    log(kBe0);
    return g_a.be0;
  }
};

struct PortCheck final : PortBeamCheck<BeamMoveCheckEnv> {
  bool TmF802Bit6() override { return (g_tm[0x802] >> 6) & 1; }
  bool NearPoint(float dist, float h) override {
    log(kNear, U(h), 0, dist);
    return g_a.near;
  }
  bool MoverF45d() override { return g_mover[0x45d]; }
  bool FinderPastEnd() override {
    log(kPastEnd);
    return g_a.pastEnd;
  }
  bool FinderForward() override {
    log(kForward);
    return g_a.forward;
  }
  double FrameDt() override { return ts::Oracle::get().exe.ref<double>(0xc10e6e8); }
  float TimeInPhase() override {
    log(kPhaseT);
    return g_a.phaseT;
  }
  bool ClipDone() override {
    log(kClipDone);
    return g_a.clipDone;
  }
  bool TrackerCharge(float* charge) override {
    if (!g_a.tracker) return false;
    *charge = g_a.charge;
    return true;
  }
  bool Macro100() override {
    log(kMacro);
    return g_a.macro;
  }
  bool ChargeJumpBlocked() override {
    if (!g_a.globSet) return false;
    log(kBlocked);
    return g_a.blocked;
  }
  bool Request(uint32_t classInfo, const LedgeRequestHead& d) override { return request(classInfo, &d); }
};

// 0x120a0d0's env: BeamIdle's CheckTransitions never gets past its TM checks here.
struct PortChargeCheck final : PortBeamCheck<BeamChargeJumpCheckEnv> {
  [[noreturn]] static void deeper() { std::abort(); }
  bool HasCombat() override {
    log(kCombat);
    return g_a.combat;
  }
  bool CombatMode12() override {
    log(kMode12);
    return g_a.mode12;
  }
  float TimeInState() override {
    log(kStateT);
    return g_a.stateT;
  }
  bool Q115dd50() override { deeper(); }
  uint8_t ActorF2f7e0() override { deeper(); }
  const BeamIdleProc& Processor() override { deeper(); }
  bool Proc1209050() override { deeper(); }
  bool NextBeam(ledge::Entry*, float, bool) override { deeper(); }
  bool PlatformChanged() override { deeper(); }
  bool PerchTarget() override { deeper(); }
  bool Pressed(uint32_t, float) override { deeper(); }
  bool Tm528() override { deeper(); }
  bool DropEligible() override { deeper(); }
  bool Fall() override { deeper(); }
  void LockActions() override { deeper(); }
  bool F93d70() override { deeper(); }
  bool Move(float, uint32_t, const ledge::Entry*, uint32_t) override { deeper(); }
  bool OtherResolves() override { deeper(); }
  double Dt() override { deeper(); }
  bool Tm340() override { deeper(); }
  bool Tm318() override { deeper(); }
  bool LocalVfa0() override { deeper(); }
  bool TrackerCharge(float* charge) override {
    if (!g_a.tracker) return false;
    *charge = g_a.charge;
    return true;
  }
  bool BeamIdle(uint64_t handle, float t, uint32_t anim, uint32_t flags, float f40) override {
    need(handle == ref().handle);
    return tm6d8(resolve(), t, anim, flags, f40);
  }
};

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

void randomEntry(Rng& r, uint8_t* e) {
  for (int i = 0; i < 0x44; i++) e[i] = uint8_t(r.next());
  ledge::Entry& x = *reinterpret_cast<ledge::Entry*>(e);
  x.point = {r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
  x.tangent = dir(r);
  x.t = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
  x.flag = r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x115e000, (const void*)&s_ready);
  o.exe.patch_jump(0x1203c30, (const void*)&s_sides);
  o.exe.patch_jump(0x113b0d0, (const void*)&s_b0d0);
  o.exe.patch_jump(0x1219210, (const void*)&s_q9210);
  o.exe.patch_jump(0x1203da0, (const void*)&s_jumpDir);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bd860, (const void*)&s_comp);
  o.exe.patch_jump(0x29bea20, (const void*)&s_comp);
  o.exe.patch_jump(0xba4780, (const void*)&s_scale);
  o.exe.patch_jump(0x119f3f0, (const void*)&s_proc);
  o.exe.patch_jump(0x113b9a0, (const void*)&s_b9a0);
  o.exe.patch_jump(0x1204be0, (const void*)&s_be0);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_finder);
  o.exe.patch_jump(0xf97850, (const void*)&s_pastEnd);
  o.exe.patch_jump(0xf93de0, (const void*)&s_forward);
  o.exe.patch_jump(0xf0bfe0, (const void*)&s_near);
  o.exe.patch_jump(0x1204a40, (const void*)&s_walkoff);
  o.exe.patch_jump(0x107e070, (const void*)&s_config);
  o.exe.patch_jump(0xf116a0, (const void*)&s_sideIn);
  o.exe.patch_jump(0x3673d20, (const void*)&s_phaseT);
  o.exe.patch_jump(0x3673dc0, (const void*)&s_clipDone);
  o.exe.patch_jump(0x29ba530, (const void*)&s_blocked);
  o.exe.patch_jump(0x119fac0, (const void*)&s_request);
  o.exe.patch_jump(0x12045f0, (const void*)&s_hop);
  o.exe.patch_jump(0x115c720, (const void*)&s_combat);
  o.exe.patch_jump(0x115c690, (const void*)&s_mode12);
  o.exe.patch_jump(0x3673d70, (const void*)&s_stateT);
  g_locVt[0x98 / 8] = (void*)&s_inputs;
  g_tmVt[0x688 / 8] = (void*)&s_tm688;
  g_tmVt[0x1c0 / 8] = (void*)&s_tm1c0;
  g_tmVt[0x1f8 / 8] = (void*)&s_tm1f8;
  g_tmVt[0x4c0 / 8] = (void*)&s_tm4c0;
  g_tmVt[0x170 / 8] = (void*)&s_tm170;
  g_tmVt[0x260 / 8] = (void*)&s_tm260;
  g_tmVt[0x278 / 8] = (void*)&s_tm278;
  g_tmVt[0x3e0 / 8] = (void*)&s_tm3e0;
  g_tmVt[0x2a8 / 8] = (void*)&s_ground;
  g_tmVt[0xe0 / 8] = (void*)&s_jump;
  g_tmVt[0x728 / 8] = (void*)&s_tm728;
  g_tmVt[0x650 / 8] = (void*)&s_tm650;
  g_tmVt[0x6d8 / 8] = (void*)&s_tm6d8;
  g_macroVt[0x60 / 8] = (void*)&s_macro;
  put(g_tm, g_tmVt);
  put(g_macro, g_macroVt);
  put(g_cache + 0x80, g_owner);
  put(g_cache + 0xa8, g_macro);
  put(g_cache + 0xd8, g_mgr);
  put(g_cache + 0xe8, g_points);
  put(g_cache + 0xf8, g_mover);
  const auto checkFn = o.fn<MSABI bool (*)(void*)>(0x120d250);
  const auto chargeCheckFn = o.fn<MSABI bool (*)(void*)>(0x120a0d0);
  double& frameDt = o.exe.ref<double>(0xc10e6e8);
  void*& glob = o.exe.ref<void*>(0xb223c48);
  const BeamMoveTypeIds ids{o.exe.ref<uint32_t>(0xb2378bc), o.exe.ref<uint32_t>(0xb2379bc)};
  BeamMoveLocal& L = *reinterpret_cast<BeamMoveLocal*>(g_loc);
  uint8_t start[sizeof g_loc], exeLoc[sizeof g_loc];
  Rng r(1);
  long failed = 0, taken = 0, offEnd = 0, side = 0, charges = 0, idles = 0, hops = 0, chargeCases = 0, chargeTaken = 0,
       backToIdle = 0;
  for (long n = 0; n < cases; n++) {
    for (uint8_t& x : g_loc) x = uint8_t(r.next());
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_loc + 0x110, g_tm);
    put(g_loc + 0x128, g_cache);
    put(g_loc + 0x140, g_ref);
    randomEntry(r, g_ref);
    for (uint8_t& x : g_xf) x = uint8_t(r.next());
    put(g_actor, r.chance(90) ? g_xf : nullptr);
    {
      const Vec3 T = ref().tangent;
      const float k = r.chance(50) ? 1.0f : -1.0f;
      const Vec3 d = dir(r);
      const Vec3 stick = r.chance(40) ? d : Vec3{T.x * k + d.x * 0.3f, T.y * k, T.z * k + d.z * 0.3f};
      std::memcpy(g_tm + 0x760, &stick, 12);
      const float mag = r.chance(5) ? r.any(1) : r.chance(10) ? 0.05f : r.uni(0.0f, 1.0f);
      std::memcpy(g_tm + 0x7d4, &mag, 4);
    }
    g_tm[0x802] = uint8_t(r.next());
    L.b.finderAhead = r.chance(5) ? r.any(1) : r.chance(5) ? 0.05f + 0.25f : r.uni(0.0f, 0.6f);
    L.b.finderBehind = r.chance(5) ? r.any(1) : r.chance(5) ? 0.05f + 0.25f : r.uni(0.0f, 0.6f);
    L.phase.value = int8_t(r.chance(50) ? 3 : int(r.next() % 6));
    L.clip = r.chance(30) ? 0 : int32_t(r.next());
    L.stopTime = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    L.walkoffTime = r.chance(5) ? r.any(1) : r.uni(0.0f, 0.3f);
    {
      float cfg[7];
      for (float& c : cfg) c = r.uni(0.0f, 1.0f);
      cfg[3] = r.uni(0.0f, 90.0f);
      cfg[6] = r.chance(5) ? r.any(1) : r.uni(0.0f, 0.3f);
      std::memcpy(g_cfg + 0x158, cfg, sizeof cfg);
    }
    frameDt = r.chance(5) ? 0.0 : double(r.uni(0.001f, 0.1f)) + double(r.uni(0.0f, 1.0f)) * 1e-9;
    for (uint8_t* e : {g_ent, g_actor}) {
      const uint16_t k = uint16_t(r.chance(50) ? 0 : 1 + r.next() % 3);
      std::memcpy(e + 0x88, &k, 2);
    }
    {
      const uint32_t bits = uint32_t(r.next()) & (r.chance(70) ? ~0x100u : ~0u);
      std::memcpy(g_sideComp + 0x78, &bits, 4);
    }
    g_mover[0x45d] = r.chance(80) ? 0 : uint8_t(r.next());
    g_a.ready = r.chance(95);
    g_a.b0d0 = r.chance(3);
    g_a.q9210 = r.chance(3);
    g_a.tm688 = r.chance(10);
    g_a.tm1c0 = r.chance(3);
    g_a.tm1f8 = r.chance(3);
    g_a.tm4c0 = r.chance(3);
    g_a.tm170 = r.chance(3);
    g_a.tm260 = r.chance(3);
    g_a.tm278 = r.chance(3);
    g_a.tm3e0 = r.chance(3);
    g_a.hasDir = r.chance(60);
    g_a.dir = dir(r);
    g_a.resolves = r.chance(85);
    g_a.pathComp = r.chance(70);
    g_a.scale = r.chance(5) ? r.any(2) : r.uni(-0.5f, 1.5f);
    g_a.ground = r.chance(3);
    g_a.jump = r.chance(3);
    g_a.tm728 = r.chance(3);
    g_a.b9a0 = r.chance(3);
    g_a.be0 = r.chance(3);
    g_a.sideComp = r.chance(70);
    g_a.pastEnd = r.chance(50);
    g_a.forward = r.chance(50);
    g_a.near = r.chance(50);
    g_a.walk[0] = r.chance(50);
    g_a.walk[1] = r.chance(50);
    g_a.perchComp = r.chance(80);
    g_a.sideIn = r.chance(60);
    g_a.tm650 = r.chance(3);
    g_a.phaseT = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.2f);
    g_a.clipDone = r.chance(40);
    g_a.tracker = r.chance(70);
    g_a.charge = r.chance(30) ? 0.0f : r.chance(5) ? r.any(1) : r.chance(5) ? 0.0001f : r.uni(0.0f, 1.0f);
    g_a.macro = r.chance(20);
    g_a.globSet = r.chance(70);
    g_a.blocked = r.chance(20);
    g_a.request[0] = r.chance(50);
    g_a.request[1] = r.chance(50);
    g_a.hop = r.chance(20);
    std::memcpy(&g_tracker[0x2fc], &g_a.charge, 4);
    put(g_cache + 0x250, g_a.tracker ? g_tracker : nullptr);
    glob = g_a.globSet ? g_glob : nullptr;

    std::memcpy(start, g_loc, sizeof start);
    g_log.clear();
    g_a.nWalk = g_a.nRequest = 0;
    const bool exeGo = checkFn(g_loc);
    const std::vector<Call> exeLog = g_log;
    std::memcpy(exeLoc, g_loc, sizeof exeLoc);
    std::memcpy(g_loc, start, sizeof start);
    g_log.clear();
    g_a.nWalk = g_a.nRequest = 0;
    PortCheck env;
    const bool go = BeamMoveCheckTransitions(L, ref(), ids, env);
    if (go != exeGo || g_log != exeLog || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
      if (failed++ < 5) {
        std::fprintf(stderr, "case %ld: %d/%d, %zu vs %zu calls;", n, exeGo, go, exeLog.size(), g_log.size());
        for (size_t i = 0; i < std::min(exeLog.size(), g_log.size()); i++)
          if (!(exeLog[i] == g_log[i])) {
            std::fprintf(stderr, " call %zu id %d/%d a %x/%x b %x/%x f %g/%g", i, exeLog[i].id, g_log[i].id,
                         exeLog[i].a, g_log[i].a, exeLog[i].b, g_log[i].b, exeLog[i].f, g_log[i].f);
            break;
          }
        for (size_t i = 0; i < sizeof exeLoc; i++)
          if (exeLoc[i] != g_loc[i]) std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeLoc[i], g_loc[i]);
        std::fprintf(stderr, "\n");
      }
      if (failed > 50) break;
    }
    taken += go;

    for (const Call& c : g_log) {
      offEnd += c.id == kNear;
      side += c.id == kSideIn;
      charges += c.id == kRequest && c.a == 0xb237940;
      idles += c.id == kRequest && c.a == 0xb237840;
      hops += c.id == kHop;
    }

    // 0x120a0d0 on the same Local bytes as a BeamIdle Local; BeamIdle's CheckTransitions returns at its TM checks.
    {
      g_a.ready = r.chance(60);
      g_a.combat = r.chance(50);
      g_a.mode12 = r.chance(50);
      g_a.stateT = r.chance(5) ? r.any(1) : r.chance(5) ? 0.35f : r.uni(0.0f, 0.7f);
      const bool early = !g_a.ready || (g_a.combat && !g_a.mode12 && !(double(g_a.stateT) >= 0.35));
      if (!early && !g_a.b0d0) g_a.tm688 = true;
      g_a.tm6d8 = r.chance(50);
      std::memcpy(g_loc, start, sizeof start);
      g_log.clear();
      const bool exeC = chargeCheckFn(g_loc);
      const std::vector<Call> exeC_log = g_log;
      std::memcpy(exeLoc, g_loc, sizeof exeLoc);
      std::memcpy(g_loc, start, sizeof start);
      g_log.clear();
      PortChargeCheck cenv;
      const bool portC = BeamChargeJumpCheckTransitions(*reinterpret_cast<BeamIdleLocal*>(g_loc), ref(), cenv);
      chargeCases++;
      chargeTaken += portC;
      for (const Call& c : g_log) backToIdle += c.id == kTm6d8;
      if (portC != exeC || g_log != exeC_log || std::memcmp(exeLoc, g_loc, sizeof exeLoc)) {
        if (failed++ < 5) {
          std::fprintf(stderr, "case %ld charge check: %d/%d, %zu vs %zu calls;", n, exeC, portC, exeC_log.size(),
                       g_log.size());
          for (size_t i = 0; i < std::min(exeC_log.size(), g_log.size()); i++)
            if (!(exeC_log[i] == g_log[i])) {
              std::fprintf(stderr, " call %zu id %d/%d a %x/%x b %x/%x f %g/%g", i, exeC_log[i].id, g_log[i].id,
                           exeC_log[i].a, g_log[i].a, exeC_log[i].b, g_log[i].b, exeC_log[i].f, g_log[i].f);
              break;
            }
          std::fprintf(stderr, "\n");
        }
        if (failed > 50) break;
      }
    }
  }
  std::printf("state_beam_move_check_oracle: %ld cases, %ld taken; %ld path-end near tests, %ld side inputs, %ld "
              "charge-jump requests, %ld idle requests, %ld hop checks; charge-jump check %ld cases, %ld taken, %ld "
              "back to BeamIdle; %ld mismatches\n",
              cases, taken, offEnd, side, charges, idles, hops, chargeCases, chargeTaken, backToIdle, failed);
  return failed ? 1 : 0;
}

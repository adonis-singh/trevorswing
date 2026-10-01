// Differential test of HeroStateJumpLocal::CheckTransitions 0x12e8950 (and the HeroStateFallLocal wrapper
// 0x12d3260). Every recorded call is replayed from its pre-state; hooked callees answer from the recording
// and must be called in the same order with the same arguments. Driver vfuncs are checked against the
// driver bytes they saw and their driver writes are applied. Decision, driver post-state and TM +0xb68
// must match.
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

#include "msm2/state_air.h"
#include "msm2/state_dodge.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

float F(uint32_t b) { return __builtin_bit_cast(float, b); }
uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

constexpr uint32_t kFallVt = 0x5454e08;
constexpr uint32_t kDismountVt = 0x5455e50;
// HeroStateTraversalDodgeLocal (0x3d0 bytes): overrides +0xd0 (vf26) and +0xe8 (vf29) among the slots run here.
constexpr uint32_t kDodgeVt = 0x5463180;
// HeroStateJumpLocal children seen in the air: Jump, Fall, JumpOverLedge, SwingJump, WallRunTopCrest,
// JumpDismount, JumpWallGrasp (0x3a0 bytes, overrides only OnEnter). All share the stub slots +0xc8 (0x1221520: false), +0xf8 (0x1221540: no-op), +0x130
// (0x12eac10: 4), +0x200/+0x210/+0x218/+0x220 (true); Fall overrides +0xe0, +0x100, +0x110, +0x128;
// JumpDismount (0x3a8 bytes) overrides +0x130 (0x12e0470: 12) and +0x200 (0x12e03e0, hooked).
const std::set<uint32_t> kDriverVts = {0x5446e00, kFallVt,     0x5457808, 0x5462ca8,
                                       0x546db90, kDismountVt, 0x5457d18, kDodgeVt};
// HeroStateJumpLocal children whose overrides of the air slots are not ported (data/re/vtables.tsv): counted, not run.
const std::map<uint32_t, const char*> kUnported = {
    {0x5447038, "AirFire"},      {0x5448ba0, "JumpMelee"},   {0x5449158, "MeleeAir"},
    {0x5452900, "AirDodge"},     {0x5452cf8, "AirHitReact"}, {0x5456460, "JumpDodge"},
    {0x5456888, "JumpDodgeOver"}, {0x545a4f8, "StrafeFall"}, {0x545a9d8, "StrafeJump"},
    {0x54627d8, "SwingIntroJump"},
    {0x54531e0, "AirTrick2"}};
// Their processors share vf28 0x12dce10 (TraversalDodge's 0x5462fd0 too).
const std::set<uint32_t> kProcVts = {0x5446ac8, 0x5454c48, 0x5457660, 0x5462b00, 0x546d9e0,
                                     0x5455ca8, 0x5457b70, 0x5462fd0};

struct Driver {
  JumpLocal d;
  uint8_t fall[0x20];  // HeroStateFallLocal +0x3a0..+0x3bf
};
static_assert(sizeof(Driver) == 0x3c0);

struct RecordedEnv final : AirExitEnv, DodgeExitCalls {
  const st::Node& c;
  ts::Checker& chk;
  Driver& drv;
  uint64_t img, drvAddr, actorAddr, tmAddr;
  bool fall, dismount, dodge;
  size_t size;  // driver class size
  size_t cur = 0;
  bool desync = false;
  ActorClock clk;
  double gtime;
  Mat4 xf;
  AirMover mover;
  JumpProcessor proc{};
  AirEntity ent{};
  HeroObj50 h50{};
  bool hasH50;
  uint8_t trk76f;
  float trigger, thr;

  RecordedEnv(const st::Node& c, ts::Checker& chk, Driver& drv, const ts::Recording& rec)
      : c(c), chk(chk), drv(drv), img(rec.image_base) {
    drvAddr = c.pre_regs().rcx;
    auto dd = c.pre_dump("drv");
    actorAddr = st::load<uint64_t>(dd, 0x10);
    tmAddr = st::load<uint64_t>(dd, 0x110);
    uint32_t vt = (uint32_t)(drv.d.vtable - img);
    if (!kDriverVts.count(vt)) {
      std::fprintf(stderr, "driver vtable %#x not a known HeroStateJumpLocal child at frame %llu\n", vt,
                   (unsigned long long)c.frame);
      std::abort();
    }
    fall = vt == kFallVt;
    dismount = vt == kDismountVt;
    dodge = vt == kDodgeVt;
    // The recorded driver dumps end at +0x3c0; vf26/vf29 do not touch the dodge fields after it.
    size = fall || dodge ? 0x3c0 : dismount ? 0x3a8 : 0x3a0;
    clk = st::load<ActorClock>(c.pre_dump("actor"), 0x90);
    gtime = st::load<double>(c.pre_dump("clock"));
    xf = st::load<Mat4>(c.pre_dump("xform"));
    mover = st::load<AirMover>(c.pre_dump("mover"));
    auto h = c.dump(0, "h50");
    hasH50 = h.has_value();
    if (hasH50) h50 = st::load<HeroObj50>(*h);
    trk76f = st::load<uint8_t>(c.pre_dump("trk76f"));
    thr = st::load<float>(c.pre_dump("gthr"));
    trigger = -1.0f;
    for (auto& p : rec.pads)
      if (p.frame == c.frame) trigger = p.rt / 255.0f;
    if (trigger < 0.0f) {
      std::fprintf(stderr, "no pad record for frame %llu\n", (unsigned long long)c.frame);
      std::abort();
    }
  }

  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  const st::Node* take(const std::string& name) {
    if (desync) return nullptr;
    if (cur >= c.kids.size()) {
      fail("port calls " + name + ", recording has no more calls");
      return nullptr;
    }
    const st::Node* k = c.kids[cur];
    if (k->name() != name) {
      fail("port calls " + name + ", recording calls " + k->name());
      return nullptr;
    }
    cur++;
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), c.frame);
  }
  template <class T>
  T stk(const st::Node* k, size_t off) { return st::load<T>(k->pre_dump("stk"), off); }
  static bool al(const st::Node* k) { return (k->post_regs().rax & 0xff) != 0; }
  // A TM slot called with integer arguments (rdx, r8, r9 under mask; ~0 = not checked).
  bool tm(const char* name, uint64_t rdx = ~0ull, uint64_t r8 = ~0ull, uint64_t r9 = ~0ull, uint64_t mask = 0xff) {
    const st::Node* k = take(name);
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rcx, tmAddr, "tm");
    if (rdx != ~0ull) arg(k, r.rdx & mask, rdx, "rdx");
    if (r8 != ~0ull) arg(k, r.r8 & mask, r8, "r8");
    if (r9 != ~0ull) arg(k, r.r9 & mask, r9, "r9");
    return al(k);
  }
  // A driver vfunc: the driver it saw must equal the port's, then its writes are applied.
  const st::Node* vf(int idx, bool fallOverride) {
    char name[32];
    std::snprintf(name, sizeof name, "%s_vf%d", fall && fallOverride ? "FallLocal" : "JumpLocal", idx);
    const st::Node* k = take(name);
    if (!k) return nullptr;
    arg(k, k->pre_regs().rcx, drvAddr, "this");
    chk.eq_bytes({(const uint8_t*)&drv, size}, k->pre_dump("drv").subspan(0, size), (std::string(name) + " driver in").c_str(),
                 c.frame);
    std::memcpy(&drv, k->post_dump("drv").data(), size);
    return k;
  }
  bool vfb(int idx, bool fallOverride = false) {
    auto k = vf(idx, fallOverride);
    return k && al(k);
  }

  void StickDirection(Vec3* dir, float* mag, float deadzone) override {
    auto k = take("stick_world_dir");
    if (!k) return;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rdx, actorAddr, "actor");
    arg(k, r.r9, 0, "r9");
    arg(k, stk<uint8_t>(k, 0x28), 1, "a5");
    chk.eq_u32(stk<uint32_t>(k, 0x30), 0x3ca3d70a, "stick_world_dir a6", c.frame);
    chk.eq_u32(stk<uint32_t>(k, 0x38), U(deadzone), "stick_world_dir a7", c.frame);
    *dir = st::load<Vec3>(k->post_dump("dir"));
    *mag = st::load<float>(k->post_dump("mag"));
  }
  Vec3 Forward() override { return {xf.r[2].x, xf.r[2].y, xf.r[2].z}; }
  void StickTrack(const Vec3& dir, float mag) override {
    auto k = take("fn_f31670");
    if (!k) return;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rcx, actorAddr, "actor");
    arg(k, r.r9 & 0xff, 0, "r9");
    chk.eq_bytes({(const uint8_t*)&dir, 12}, k->pre_dump("dir"), "fn_f31670 dir", c.frame);
    chk.eq_f32(mag, st::load<float>(k->pre_dump("mag")), "fn_f31670 mag", c.frame);
    chk.eq_u32(stk<uint32_t>(k, 0x28), 0x3f333333, "fn_f31670 a5", c.frame);
    arg(k, stk<uint64_t>(k, 0x30), 0, "a6");
    arg(k, stk<uint64_t>(k, 0x38), 0, "a7");
  }
  // 0x119f3f0 and the entity lookup are not hooked; both results are live in rsi / r14 at the next callee
  // 0x113df90 (TM +0xb68 store, ported inline).
  const JumpProcessor& Processor() override {
    if (desync || cur >= c.kids.size() || c.kids[cur]->name() != "fn_113df90") {
      fail("expected fn_113df90 after the stick calls, recording has " +
           (desync || cur >= c.kids.size() ? std::string("nothing") : c.kids[cur]->name()));
      return proc;
    }
    proc = st::load<JumpProcessor>(c.kids[cur]->pre_dump("proc"));
    if (!kProcVts.count((uint32_t)(proc.vtable - img))) {
      std::fprintf(stderr, "processor vtable %#llx not a known HeroStateJump child at frame %llu\n",
                   (unsigned long long)(proc.vtable - img), (unsigned long long)c.frame);
      std::abort();
    }
    return proc;
  }
  const AirEntity* Entity() override {
    auto k = take("fn_113df90");
    if (!k) return nullptr;
    arg(k, k->pre_regs().rcx, tmAddr, "tm");
    if (!k->pre_regs().r14) return nullptr;
    ent = st::load<AirEntity>(k->pre_dump("ent"));
    return &ent;
  }
  const HeroObj50* Hero50() override { return hasH50 ? &h50 : nullptr; }
  float Hero50Time() override {
    fail("0x28cc750 (early TransitionIdle branch) is not recorded");
    return 0.0f;
  }
  float TimeInState() override { return msm2::state::TimeInState(clk, gtime, drv.d.enterTime); }
  bool SwingHeld() override { return std::fabs(trigger) > std::fabs(thr); }
  bool AssistMode() override { auto k = take("fn_1138d30"); return k && al(k); }
  Vec3 Position() override { return {xf.r[3].x, xf.r[3].y, xf.r[3].z}; }
  float StateMinTime(uint32_t type) override {
    auto k = take("fn_f3c5c0");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rdx & 0xffffffff, type, "type");
    return k->post_regs().xmm_f(0);
  }
  // 0x34d2e50 (548 callers) is not hooked: its result is only observable as TM +0x2b0's third argument,
  // which the port then passes back (not independently checked).
  uint32_t Anim344(uint64_t) override {
    for (size_t i = cur; i < c.kids.size(); i++)
      if (c.kids[i]->name() == "fn_1110150") return (uint32_t)c.kids[i]->pre_regs().r8;
    return 0;
  }
  const AirMover& Mover() override { return mover; }
  uint8_t TrackerF76f() override { return trk76f; }
  bool FallGate() override { return false; }  // answered by the caller from the Fall wrapper's record
  void LandedEvent() override { vf(37, true); }
  // 0x2d38870 (156 callers) is not hooked; the fall distance it receives is not checked.
  void FallDistanceStat(float) override {}

  bool Vf25() override { return false; }
  bool Vf26() override { return dodge ? DodgeVf26(*this) : vfb(26); }
  bool Vf27() override { return vfb(27); }
  bool Landing() override { return vfb(28, true); }
  bool Vf29() override { return dodge ? DodgeVf29(drv.d, *this) : vfb(29); }
  // 0x3673dc0 is not hooked under 0x13889a0: it returned true exactly when JumpLocal vf26 follows.
  bool AnimDone() override { return !desync && cur < c.kids.size() && c.kids[cur]->name() == "JumpLocal_vf26"; }
  float JumpGravity() override {
    auto k = take("fn_f2fcf0");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, actorAddr, "actor");
    return k->post_regs().xmm_f(0);
  }
  bool JumpVf26() override { return vfb(26); }
  bool JumpVf29() override { return vfb(29); }
  void Vf31(SwingRequest&) override {}
  bool Vf32(bool a) override {
    auto k = vf(32, true);
    if (!k) return false;
    arg(k, k->pre_regs().rdx & 0xff, a, "a");
    return al(k);
  }
  bool Vf33() override { return vfb(33); }
  bool Vf34() override { return vfb(34, true); }
  bool Vf35() override { return vfb(35); }
  bool Vf36() override { return vfb(36); }
  uint32_t Vf38() override { return dismount ? 12 : 4; }
  bool Vf64() override {
    if (!dismount) return true;
    auto k = take("JumpDismountLocal_vf64");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, drvAddr, "this");
    return al(k);
  }
  bool Vf66() override { return true; }
  bool Vf67() override { return true; }
  bool Vf68() override { return true; }

  bool Pickup() override { return tm("fn_1130c50", 1); }
  bool Idle() override { return tm("cj_tm_idle", 1, 0, 0); }
  bool Tm308(const Vec3& fwd, bool apex) override {
    auto k = take("fn_1112f90");
    if (!k) return false;
    arg(k, k->pre_regs().rdx & 0xff, 0, "rdx");
    chk.eq_bytes({(const uint8_t*)&fwd, 12}, k->pre_dump("dir"), "fn_1112f90 dir", c.frame);
    chk.eq_u32(k->pre_regs().xmm_u(3), 0x3f490fdb, "fn_1112f90 xmm3", c.frame);
    arg(k, stk<uint8_t>(k, 0x28), 1, "a5");
    arg(k, stk<uint8_t>(k, 0x30), apex, "apex");
    return al(k);
  }
  bool WallVault(bool early) override { return tm("fn_1121400", 0, early, 0); }
  bool Tm2b0(uint32_t a, uint32_t anim) override { return tm("fn_1110150", a, anim, ~0ull, 0xffffffff); }
  bool Jump(const SwingJumpData& d) override {
    auto k = take("TM_TransitionJump");
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    chk.eq_u32(r.xmm_u(1), 0x3e4ccccd, "jump xmm1", c.frame);
    arg(k, r.r8 & 0xff, 0, "r8");
    arg(k, r.r9 & 0xff, 0, "r9");
    arg(k, stk<uint32_t>(k, 0x28), 0, "a5");
    arg(k, stk<uint64_t>(k, 0x38), 0, "a7");
    chk.eq_u32(stk<uint32_t>(k, 0x40), 0xbf800000, "jump a8", c.frame);
    arg(k, stk<uint32_t>(k, 0x48), 0xffffffff, "a9");
    auto m = k->pre_dump("jd");
    chk.eq_bytes({(const uint8_t*)&d, 0x3f}, m.subspan(0, 0x3f), "jump data +0x00..+0x3f", c.frame);
    chk.eq_bytes({(const uint8_t*)&d.f40, 0x18}, m.subspan(0x40, 0x18), "jump data +0x40..+0x58", c.frame);
    return al(k);
  }
  bool Tm6d0() override { return tm("fn_112e110", 0); }
  bool Tm1c0() override { return tm("fn_110aa60"); }
  bool TmF8() override { return tm("fn_11064e0", 0); }
  bool Tm1f8() override { return tm("fn_110af30"); }
  bool Tm170() override {
    auto k = take("fn_1108b50");
    if (!k) return false;
    chk.eq_u32(k->pre_regs().xmm_u(1), 0x3e4ccccd, "fn_1108b50 xmm1", c.frame);
    return al(k);
  }
  bool WebYank() override { return tm("fn_110dd50"); }
  bool Tm130() override { return tm("fn_1107910"); }
  bool Tm688() override { return tm("fn_112d0b0", 2, 0, 0, 0xffffffff); }
  bool Tm140() override { return tm("fn_1108130", 0, 0, 0); }
  bool Tm490() override {
    auto k = take("fn_11210b0");
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rdx & 0xff, 0, "rdx");
    arg(k, r.r8 & 0xff, 0, "r8");
    arg(k, r.r9 & 0xff, 0, "r9");
    arg(k, stk<uint8_t>(k, 0x28), 1, "a5");
    arg(k, stk<uint8_t>(k, 0x30), 0, "a6");
    arg(k, stk<uint8_t>(k, 0x38), 0, "a7");
    return al(k);
  }
  bool Tm128() override { return tm("fn_11076e0"); }
  bool WebLineFire() override { return tm("fn_110c8a0", 0, 1); }
  bool WingsuitGlide(uint32_t flags, const float* a, uint32_t a5) override {
    auto k = take("fn_1120960");
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rdx & 0xffffffff, flags, "flags");
    arg(k, r.r8 & 0xff, 0, "r8");
    arg(k, r.r9, a ? drvAddr + ((const uint8_t*)a - (const uint8_t*)&drv) : 0, "r9");
    arg(k, stk<uint32_t>(k, 0x28), a5, "a5");
    return al(k);
  }
  bool SwingCorner() override { return tm("TM_TransitionSwingCorner", 0, 0); }
  bool ChaseZip(const Vec3& v, float g) override {
    auto k = take("fn_110c510");
    if (!k) return false;
    chk.eq_bytes({(const uint8_t*)&v, 12}, k->pre_dump("v"), "fn_110c510 v", c.frame);
    chk.eq_f32(g, k->pre_regs().xmm_f(2), "fn_110c510 gravity", c.frame);
    return al(k);
  }
  bool WallRun(uint32_t flags) override {
    auto k = take("TM_TransitionWallRun");
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rdx & 0xffffffff, flags, "flags");
    arg(k, r.r8 & 0xff, 0, "r8");
    arg(k, r.r9 & 0xff, 0, "r9");
    arg(k, stk<uint32_t>(k, 0x28), 0, "a5");
    return al(k);
  }
  bool Tm658(const Vec3& v) override {
    auto k = take("fn_112bed0");
    if (!k) return false;
    chk.eq_bytes({(const uint8_t*)&v, 12}, k->pre_dump("v"), "fn_112bed0 v", c.frame);
    return al(k);
  }
  bool LedgeCrest() override { return tm("fn_111d9d0", 0); }
  bool Slipstream() override { return tm("fn_1120f70"); }
  bool Swing(const SwingRequest& p) override {
    auto k = take("TM_TransitionSwing");
    if (!k) return false;
    chk.eq_bytes({(const uint8_t*)&p, 0x36}, k->pre_dump("p").subspan(0, 0x36), "swing request p", c.frame);
    return al(k);
  }
  bool GroundJump(bool a, const Vec3* dir) override {
    auto k = take("cj_tm_groundjump");
    if (!k) return false;
    const ts::Regs& r = k->pre_regs();
    arg(k, r.rdx & 0xff, a, "a");
    arg(k, r.r8 & 0xffffffff, 4, "r8");
    if (dir)
      chk.eq_bytes({(const uint8_t*)dir, 12}, k->pre_dump("dir"), "ground jump dir", c.frame);
    else
      arg(k, r.r9, 0, "r9");
    arg(k, stk<uint64_t>(k, 0x28), 0, "a5");
    chk.eq_u32(stk<uint32_t>(k, 0x30), 0x3e4ccccd, "ground jump a6", c.frame);
    return al(k);
  }
  bool Tm98() override { return tm("fn_1103c90"); }
  bool PointLaunch() override {
    auto k = take("tm_pointlaunch");
    if (!k) return false;
    arg(k, k->pre_regs().rdx & 0xffffffff, 0x100010, "rdx");
    arg(k, k->pre_regs().r8 & 0xff, 0, "r8");
    return al(k);
  }
  bool Tm448() override { return tm("fn_111f910", 0); }
};

AirGlobals Globals(const st::Node& c) {
  AirGlobals g;
  g.stickDeadzone = st::load<float>(c.pre_dump("g1824"));
  g.f7a94 = st::load<float>(c.pre_dump("g7a94"));
  g.apexRatio = st::load<float>(c.pre_dump("g8150"));
  g.swing = st::load<GlobalSwingSource>(c.pre_dump("gswing"));
  return g;
}

}  // namespace

static const std::set<std::string> kHooks = {
    "HeroStateFallLocal_CheckTransitions", "HeroStateJumpLocal_CheckTransitions", "JumpDismountLocal_vf64",
    "FallLocal_vf28", "FallLocal_vf32", "FallLocal_vf34", "FallLocal_vf37", "JumpLocal_vf20", "JumpLocal_vf21",
    "JumpLocal_vf22", "JumpLocal_vf24", "JumpLocal_vf26", "JumpLocal_vf27", "JumpLocal_vf28", "JumpLocal_vf29",
    "JumpLocal_vf32", "JumpLocal_vf33", "JumpLocal_vf34", "JumpLocal_vf35", "JumpLocal_vf36", "JumpLocal_vf37",
    "TM_TransitionJump", "TM_TransitionSwing", "TM_TransitionSwingCorner", "TM_TransitionWallRun",
    "cj_tm_groundjump", "cj_tm_idle", "fn_1103c90", "fn_11064e0", "fn_11076e0", "fn_1107910", "fn_1108130",
    "fn_1108b50", "fn_110aa60", "fn_110af30", "fn_110c510", "fn_110c8a0", "fn_110dd50", "fn_1110150",
    "fn_1112f90", "fn_111d9d0", "fn_111f910", "fn_1120960", "fn_1120f70", "fn_11210b0", "fn_1121400",
    "fn_112bed0", "fn_112d0b0", "fn_112e110", "fn_1130c50", "fn_1138d30", "fn_113af90", "fn_113df90",
    "fn_f2fcf0", "fn_f31670", "fn_f3c5c0", "stick_world_dir", "tm_pointlaunch"};

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_air_exit"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_air_exit"};
    st::Tree tree(rec, kHooks);
    // HeroStateFallLocal wrapper: 0x113af90(tm), then a tail call of 0x12e8950.
    std::set<const st::Node*> viaFall;
    std::map<std::string, int> exits, callees;
    std::map<std::string, int> skipped;
    for (const st::Node* f : tree.calls("HeroStateFallLocal_CheckTransitions")) {
      bool got = f->kids.size() >= 1 && f->kids[0]->name() == "fn_113af90";
      chk.eq_u32(got, 1, "fall: first call 0x113af90", f->frame);
      if (!got) continue;
      bool gate = (f->kids[0]->post_regs().rax & 0xff) != 0;
      chk.eq_u32(f->kids.size(), gate ? 1 : 2, "fall: call count", f->frame);
      if (gate || f->kids.size() != 2) {
        chk.eq_u32(f->post_regs().rax & 0xff, 1, "fall: gate decision", f->frame);
        continue;
      }
      const st::Node* j = f->kids[1];
      chk.eq_u32(j->name() == "HeroStateJumpLocal_CheckTransitions", 1, "fall: tail call", f->frame);
      chk.eq_u32(f->post_regs().rax & 0xff, j->post_regs().rax & 0xff, "fall: decision", f->frame);
      viaFall.insert(j);
    }
    for (const st::Node* c : tree.calls("HeroStateJumpLocal_CheckTransitions")) {
      if (auto u = kUnported.find(st::load<uint64_t>(c->pre_dump("drv")) - rec.image_base); u != kUnported.end()) {
        skipped[u->second]++;
        continue;
      }
      Driver drv;
      std::memcpy(&drv, c->pre_dump("drv").data(), sizeof drv);
      TransitionManager tm = st::load<TransitionManager>(c->pre_dump("tm"));
      FrameClock clk = st::load<FrameClock>(c->pre_dump("clock"));
      AirGlobals g = Globals(*c);
      RecordedEnv env(*c, chk, drv, rec);
      bool got = viaFall.count(c) ? FallCheckTransitions(drv.d, tm, clk, g, env) : AirCheckTransitions(drv.d, tm, clk, g, env);
      if (env.desync) continue;
      if (env.cur != c->kids.size()) {
        env.fail("recording has further calls from " + c->kids[env.cur]->name());
        continue;
      }
      chk.eq_u32(got, (uint32_t)(c->post_regs().rax & 0xff), "decision", c->frame);
      chk.eq_bytes({(const uint8_t*)&drv, env.size}, c->post_dump("drv").subspan(0, env.size), "driver post-state", c->frame);
      chk.eq_u32(TmGet<uint32_t>(tm, kTmB68), st::load<uint32_t>(c->post_dump("tmb68")), "tm +0xb68", c->frame);
      for (const st::Node* k : c->kids) callees[k->name()]++;
      exits[got ? c->kids.back()->name() : "(none)"]++;
    }
    std::printf("%s: %zu calls (%zu via HeroStateFallLocal)\n", st::session_name(dir).c_str(),
                tree.calls("HeroStateJumpLocal_CheckTransitions").size(), viaFall.size());
    for (auto& [n, k] : skipped) std::printf("  skipped %-26s %d (not ported)\n", n.c_str(), k);
    for (auto& [n, k] : exits) std::printf("  exit %-28s %d\n", n.c_str(), k);
    for (auto& [n, k] : callees) std::printf("  callee %-26s %d\n", n.c_str(), k);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

// Differential tests of the airborne driver per-frame code: HeroStateJumpLocal_Motion 0x12f0380 (with vf39
// 0x12eac20), HeroStateJumpLocal_Update 0x12f08d0 (every HeroStateJumpLocal child), and the
// HeroStateFallLocal batch A body 0x12d4640 (vf71 0x12d39a0, 0x12d50a0). Every recorded call is replayed
// from its pre-state; hooked callees answer from the recording and must be called in the same order with
// the same arguments. Driver vfuncs (vf41, vf42, vf45 / dive input, Motion inside batch A) are checked
// against the driver bytes they saw and their driver writes are applied.
#include <cstdio>
#include <map>
#include <set>

#include "msm2/state_air.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_fall.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

constexpr uint32_t kFallVt = 0x5454e08;
constexpr uint32_t kDismountVt = 0x5455e50;
// HeroStateTraversalDodgeLocal: vf41 0x1388630 runs DodgeFaceStick, then the hooked base 0x12eb300.
constexpr uint32_t kDodgeVt = 0x5463180;
// HeroStateJumpLocal children; all share +0x138 vf39, +0x148 vf41, +0x150 vf42 and have +0x168 0x12ed170
// except Fall (0x12d3750 dive input).
const std::set<uint32_t> kDriverVts = {0x5446e00, kFallVt, 0x5457808, 0x5462ca8, 0x546db90, kDismountVt, 0x5457d18, kDodgeVt};
// HeroStateJumpLocal children whose overrides of the air slots are not ported (data/re/vtables.tsv): counted, not run.
const std::map<uint32_t, const char*> kUnported = {
    {0x5447038, "AirFire"},      {0x5448ba0, "JumpMelee"},   {0x5449158, "MeleeAir"},
    {0x5452900, "AirDodge"},     {0x5452cf8, "AirHitReact"}, {0x5456460, "JumpDodge"},
    {0x5456888, "JumpDodgeOver"}, {0x545a4f8, "StrafeFall"}, {0x545a9d8, "StrafeJump"},
    {0x54627d8, "SwingIntroJump"}, {0x54531e0, "AirTrick2"}};
constexpr uint32_t kFallProcVt = 0x5454c48;
const std::set<std::string> kModeled = {
    "FallLocal_BatchA", "HeroStateJumpLocal_Motion", "HeroStateJumpLocal_Update", "JumpLocal_vf41", "JumpLocal_vf42",
    "JumpLocal_vf45", "dv_fall", "fd_proc", "fd_procvf28", "anim_instance", "anim_q28cb8c0", "anim_joint_b",
    "State_TimeInPhase", "fn_f26a90", "fn_f26ad0", "fd_350d190", "fd_f308e0", "fd_3257000", "fd_cfgctx", "fd_cfgf",
    "fd_cfgreswing", "fd_cfgwing", "fd_reswing", "fd_wingev", "fd_abilitylock", "fd_1089220", "fd_1056720",
    "fd_1056b90", "fd_348aad0", "fd_cam15", "fd_1088d40", "fd_3678bf0", "fd_msgset", "GetHeroSwingConfig",
    "GetHeroTraversalConfig", "trk_momentum", "fd_focus", "fd_slotted", "fd_campitch", "fd_3533c10", "fn_3534300",
    "fn_3678e20", "fn_f2fcd0", "fn_f310d0"};
constexpr uint32_t kAimVt = 0x541c500;

struct Base {
  const st::Node& c;
  ts::Checker& chk;
  uint64_t img, drvAddr, actorAddr;
  AirDriver& d;
  size_t size;
  bool fall, dodge;
  size_t cur = 0;
  bool desync = false;
  ActorClock clk;
  double gtime;

  Base(const st::Node& c, ts::Checker& chk, AirDriver& d, const ts::Recording& rec, uint64_t drvAddr)
      : c(c), chk(chk), img(rec.image_base), drvAddr(drvAddr), d(d) {
    uint32_t vt = (uint32_t)(d.vtable - img);
    if (!kDriverVts.count(vt)) {
      std::fprintf(stderr, "%s: driver vtable %#x not a known HeroStateJumpLocal child at frame %llu\n", c.name().c_str(), vt,
                   (unsigned long long)c.frame);
      std::abort();
    }
    fall = vt == kFallVt;
    dodge = vt == kDodgeVt;
    size = fall || dodge ? 0x3c0 : vt == kDismountVt ? 0x3a8 : 0x3a0;
    auto actor = c.pre_dump("actor");
    std::memcpy(&actorAddr, (const uint8_t*)&d + 0x10, 8);
    clk = st::load<ActorClock>(actor, 0x90);
    gtime = st::load<double>(c.pre_dump("clock"));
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
  void f32(const st::Node* k, float got, float want, const char* what) {
    chk.eq_u32(U(got), U(want), (k->name() + " " + what).c_str(), c.frame);
  }
  void bytes(const st::Node* k, const void* p, size_t n, std::span<const uint8_t> want, const char* what) {
    chk.eq_bytes({(const uint8_t*)p, n}, want.subspan(0, n), (k->name() + " " + what).c_str(), c.frame);
  }
  static bool al(const st::Node* k) { return (k->post_regs().rax & 0xff) != 0; }
  // A driver vfunc taking dt: the driver it saw must equal the port's, then its writes are applied.
  const st::Node* vf(const char* name, float dt) {
    const st::Node* k = take(name);
    if (!k) return nullptr;
    arg(k, k->pre_regs().rcx, drvAddr, "this");
    f32(k, k->pre_regs().xmm_f(1), dt, "dt");
    bytes(k, &d, size, k->pre_dump("drv"), "driver in");
    std::memcpy(&d, k->post_dump("drv").data(), size);
    return k;
  }
  float TimeInStateNow() { return msm2::state::TimeInState(clk, gtime, d.enterTime); }
  const FallEntity* entity(FallEntity& e, uint64_t& addr) {
    const st::Node* k = take("anim_instance");
    if (!k) return nullptr;
    auto inst = k->dump(1, "inst");
    if (!inst) return nullptr;
    addr = k->dump_addr(1, "inst");
    e = {};
    std::memcpy(&e.id, inst->data(), 4);
    std::memcpy(&e.f3f4, k->post_dump("ent3f4").data(), 0x14);
    return &e;
  }
};

// ---- Motion ------------------------------------------------------------------------------------------

struct MotionEnv final : Base, JumpMotionEnv {
  FallProcessor proc{};
  FallEntity ent{};
  uint64_t entAddr = 0;
  uint64_t h50, trk;
  ActorTransform xf{};
  MotionMover mover{};
  uint8_t e38;
  float& airTime;
  uint8_t* dodgeMoved;  // the dodge's +0x3cc, past the 0x3c0 dump: cleared by OnEnter 0x1388420

  MotionEnv(const st::Node& c, ts::Checker& chk, AirDriver& d, const ts::Recording& rec, float& airTime,
            uint8_t* dodgeMoved)
      : Base(c, chk, d, rec, c.pre_regs().rcx), airTime(airTime), dodgeMoved(dodgeMoved) {
    h50 = st::load<uint64_t>(c.pre_dump("h50"));
    trk = st::load<uint64_t>(c.pre_dump("trk"));
    e38 = st::load<uint8_t>(c.pre_dump("e38"));
  }

  const FallProcessor& Processor() override {
    auto k = take("fd_proc");
    if (k) proc = st::load<FallProcessor>(k->post_dump("proc"));
    return proc;
  }
  float TimeInPhase() override {
    auto k = take("State_TimeInPhase");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, drvAddr, "this");
    arg(k, k->pre_regs().rdx & 0xffffffff, 0, "phase");
    return k->post_regs().xmm_f(0);
  }
  bool HasHero50() override { return h50 != 0; }
  const FallEntity* Entity() override { return entity(ent, entAddr); }
  bool EntityFlag() override {
    auto k = take("anim_q28cb8c0");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, h50, "h50");
    arg(k, k->pre_regs().rdx & 0xff, 0, "rdx");
    return al(k);
  }
  void ConfigBegin(const FallEntity&) override {
    auto k = take("fd_cfgctx");
    if (!k) return;
    arg(k, k->pre_regs().rdx, actorAddr, "actor");
    arg(k, k->pre_regs().r8, entAddr, "entity");
    chk.eq_u32(k->pre_regs().xmm_u(3), 0, "fd_cfgctx xmm3", c.frame);
  }
  float Config(uint32_t hash) override {
    auto k = take("fd_cfgf");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rdx & 0xffffffff, hash, "hash");
    return k->post_regs().xmm_f(0);
  }
  bool ReswingConfig(float* f8) override {
    auto k = take("fd_cfgreswing");
    if (!k) return false;
    arg(k, k->pre_regs().rdx & 0xffffffff, 0xf1342eac, "hash");
    if (!k->post_regs().rax) return false;
    *f8 = st::load<float>(k->post_dump("r"), 8);
    return true;
  }
  const uint8_t* ReswingEvent() override {
    static uint8_t zero[0x80];
    auto k = take("fd_reswing");
    return k ? k->pre_dump("ev").data() : zero;
  }
  bool WingConfig(uint32_t* w8) override {
    auto k = take("fd_cfgwing");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, actorAddr, "actor");
    arg(k, k->pre_regs().rdx, entAddr, "entity");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0x793a8e68, "hash");
    if (!k->post_regs().rax) return false;
    *w8 = st::load<uint32_t>(k->post_dump("r"), 8);
    return true;
  }
  const uint8_t* WingEvent() override {
    static uint8_t zero[0x20];
    auto k = take("fd_wingev");
    return k ? k->pre_dump("ev").data() : zero;
  }
  void Vf41(float dt) override {
    if (dodge) DodgeFaceStick(d.v144, d.v150, *dodgeMoved);
    auto k = vf("JumpLocal_vf41", dt);
    if (!k) return;
    auto x = k->dump(1, "fdxf");
    if (!x) {
      fail("vf41: actor transform object is null");
      return;
    }
    xf = st::load<ActorTransform>(*x);
    auto m = k->post_dump("fdmov");
    std::memcpy(&mover.f70, m.data(), 12);
    mover.f448 = st::load<float>(k->post_dump("fdm448"));
    airTime = st::load<float>(k->post_dump("glead"));  // HeroStateJumpOverLedgeLocal vf56 resets it (0x12f01e0)
  }
  void FallingFlag(bool falling) override { take(falling ? "fn_f26ad0" : "fn_f26a90"); }
  const MotionMover& Mover() override { return mover; }
  const ActorTransform& Transform() override { return xf; }
  Mat4 Joint(uint32_t hash) override {
    auto k = take("anim_joint_b");
    if (!k) return {};
    uint64_t xfAddr;
    std::memcpy(&xfAddr, c.pre_dump("actor").data(), 8);
    arg(k, k->pre_regs().rcx, xfAddr, "transform");
    arg(k, k->pre_regs().r8 & 0xffffffff, hash, "hash");
    return st::load<Mat4>(k->post_dump("m"));
  }
  void LiftFeet(const Vec3& v) override {
    auto k = take("fd_350d190");
    if (!k) return;
    bytes(k, &v, 12, k->pre_dump("v"), "v");
    arg(k, k->pre_regs().r8 & 0xff, 1, "r8");
    chk.eq_u32(k->pre_regs().xmm_u(3), 0x40000000, "fd_350d190 xmm3", c.frame);
    auto s = k->pre_dump("stk");
    arg(k, st::load<uint8_t>(s, 0x28), 1, "a5");
    arg(k, st::load<uint8_t>(s, 0x30), 0, "a6");
  }
  void Vf45(float dt) override { vf(fall ? "dv_fall" : "JumpLocal_vf45", dt); }
  bool HasTracker() override { return trk != 0; }
  bool TrackerF310d0() override {
    auto k = take("fn_f310d0");
    if (!k) return false;
    arg(k, k->pre_regs().rcx, trk, "tracker");
    arg(k, k->pre_regs().rdx & 0xff, 0, "rdx");
    return al(k);
  }
  float TimeInState() override { return TimeInStateNow(); }
  float TrackerF308e0() override {
    auto k = take("fd_f308e0");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, trk, "tracker");
    return k->post_regs().xmm_f(0);
  }
  float EntityRange(const FallEntity&) override {
    auto k = take("fd_3257000");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, actorAddr, "actor");
    arg(k, k->pre_regs().rdx, entAddr, "entity");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0xc9305508, "hash");
    return k->post_regs().xmm_f(0);
  }
  bool StateMachineBusy() override { return e38; }
};

// ---- Update ------------------------------------------------------------------------------------------

struct UpdateEnv final : Base, JumpUpdateEnv {
  Mat4 xf{};
  float aimYaw = 0.0f, aimPitch = 0.0f;
  std::vector<uint32_t> fields;

  UpdateEnv(const st::Node& c, ts::Checker& chk, AirDriver& d, const ts::Recording& rec)
      : Base(c, chk, d, rec, c.pre_regs().rcx) {
    uint64_t vt = st::load<uint64_t>(c.pre_dump("aimvt"));
    if (vt - img != kAimVt) {
      std::fprintf(stderr, "aim generator vtable %#llx is not AimAngleGeneratorLocal at frame %llu\n",
                   (unsigned long long)(vt - img), (unsigned long long)c.frame);
      std::abort();
    }
  }
  void Vf42(float dt) override {
    auto k = vf("JumpLocal_vf42", dt);
    if (!k) return;
    auto x = k->dump(1, "fdxf");
    if (!x) {
      fail("vf42: actor transform object is null (0xa019980 default not recorded)");
      return;
    }
    xf = st::load<Mat4>(*x);
    aimYaw = st::load<float>(k->post_dump("aim"), 0);
    aimPitch = st::load<float>(k->post_dump("aim"), 4);
  }
  Quat PlatformYaw() override {
    auto k = take("fn_3534300");
    return k ? st::load<Quat>(k->post_dump("q")) : Quat{};
  }
  Vec3 PlatformPoint(const Vec3& p) override {
    auto k = take("fd_3533c10");
    if (!k) return {};
    bytes(k, &p, 12, k->pre_dump("p"), "p");
    return st::load<Vec3>(k->post_dump("out"));
  }
  float TimeInState() override { return TimeInStateNow(); }
  const Mat4& Transform() override { return xf; }
  float AimYaw() override { return aimYaw; }
  float AimPitch() override { return aimPitch; }
  void MessageField(uint32_t hash, const void* v, uint32_t n) override {
    auto k = take("fd_msgset");
    if (!k) return;
    arg(k, k->pre_regs().r9 & 0xffffffff, n, "size");
    bytes(k, v, n, k->pre_dump("val"), "value");
    fields.push_back(hash);
  }
  void SendMessage() override {
    auto k = take("fn_3678e20");
    if (!k) return;
    arg(k, k->pre_regs().rcx, drvAddr, "this");
    bytes(k, &d, size, k->pre_dump("drv"), "driver in");
    std::memcpy(&d, k->post_dump("drv").data(), size);
  }
};

// ---- batch A -----------------------------------------------------------------------------------------

struct FrameEnv final : Base, FallFrameEnv {
  FallProcessor proc{};
  uint64_t procAddr = 0;
  FallEntity ent{};
  uint64_t entAddr = 0;
  uint64_t h50, slotted, focus;
  uint32_t dodge;
  float& airTime;
  FallMomentumConfig mcfg{};
  FallDiveConfig dcfg{};

  FrameEnv(const st::Node& c, ts::Checker& chk, AirDriver& d, const ts::Recording& rec, float& airTime)
      : Base(c, chk, d, rec, st::load<uint64_t>(c.pre_dump("list"))), airTime(airTime) {
    h50 = st::load<uint64_t>(c.pre_dump("h50"));
    slotted = st::load<uint64_t>(c.pre_dump("mgr"), 0);
    focus = st::load<uint64_t>(c.pre_dump("mgr"), 8);
    dodge = st::load<uint32_t>(c.pre_dump("dodge"));
  }
  void Motion(float dt) override {
    auto k = vf("HeroStateJumpLocal_Motion", dt);
    if (k) airTime = st::load<float>(k->post_dump("glead"));
  }
  FallProcessor& Processor() override {
    auto k = take("fd_proc");
    if (!k) return proc;
    proc = st::load<FallProcessor>(k->post_dump("proc"));
    procAddr = k->dump_addr(1, "proc");
    if (proc.vtable - img != kFallProcVt) {
      std::fprintf(stderr, "processor vtable %#llx is not HeroStateFall at frame %llu\n",
                   (unsigned long long)(proc.vtable - img), (unsigned long long)c.frame);
      std::abort();
    }
    return proc;
  }
  float TimeInState() override { return TimeInStateNow(); }
  bool HasHero50() override { return h50 != 0; }
  const FallEntity* Entity() override { return entity(ent, entAddr); }
  int TrackerMode() override {
    auto k = take("fn_f2fcd0");
    return k ? (int)(uint32_t)k->post_regs().rax : 0;
  }
  bool AbilityLocked(uint32_t id) override {
    auto k = take("fd_abilitylock");
    if (!k) return false;
    arg(k, k->pre_regs().rdx & 0xffffffff, id, "id");
    return al(k);
  }
  uint32_t DodgeCount() override { return dodge; }
  void DodgeContinue() override { take("fd_1089220"); }
  bool ButtonPressed(uint32_t id, float window) override {
    auto k = take("fd_1056720");
    if (!k) return false;
    arg(k, k->pre_regs().rdx & 0xffffffff, id, "id");
    f32(k, k->pre_regs().xmm_f(2), window, "window");
    arg(k, k->pre_regs().r9 & 0xff, 0, "r9");
    return al(k);
  }
  void ButtonConsume(uint32_t id) override {
    auto k = take("fd_1056b90");
    if (!k) return;
    arg(k, k->pre_regs().rdx & 0xffffffff, id, "id");
    f32(k, k->pre_regs().xmm_f(2), 0.0f, "xmm2");
  }
  float Axis(uint32_t id, float dz) override {
    auto k = take("fd_348aad0");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rdx & 0xffffffff, id, "id");
    f32(k, k->pre_regs().xmm_f(2), dz, "deadzone");
    return k->post_regs().xmm_f(0);
  }
  Mat3 CameraBasis() override {
    auto k = take("fd_cam15");
    return k ? st::load<Mat3>(k->post_dump("m")) : Mat3{};
  }
  void Dodge(const Vec3& dir) override {
    auto k = take("fd_1088d40");
    if (!k) return;
    arg(k, k->pre_regs().rdx & 0xffffffff, 9, "rdx");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0, "r8");
    bytes(k, &dir, 12, k->pre_dump("dir"), "dir");
  }
  void SendFallAction(const Vec3& dir) override {
    auto k = take("fd_msgset");
    if (!k) return;
    arg(k, k->pre_regs().r9 & 0xffffffff, 12, "size");
    bytes(k, &dir, 12, k->pre_dump("val"), "dir");
    k = take("fd_3678bf0");
    if (k) arg(k, k->pre_regs().rcx, drvAddr, "this");
  }
  const FallMomentumConfig& MomentumConfig() override {
    auto k = take("GetHeroSwingConfig");
    if (k) mcfg = st::load<FallMomentumConfig>(k->post_dump("cfg"));
    return mcfg;
  }
  void TrackerMomentum(float a, float b, float cc) override {
    auto k = take("trk_momentum");
    if (!k) return;
    f32(k, k->pre_regs().xmm_f(1), a, "a");
    f32(k, k->pre_regs().xmm_f(2), b, "b");
    f32(k, k->pre_regs().xmm_f(3), cc, "c");
  }
  const FallDiveConfig& DiveConfig() override {
    auto k = take("GetHeroTraversalConfig");
    if (k) dcfg = st::load<FallDiveConfig>(k->post_dump("cfg"));
    return dcfg;
  }
  bool HasFocus() override { return focus != 0; }
  void Focus(float amount) override {
    auto k = take("fd_focus");
    if (!k) return;
    arg(k, k->pre_regs().rcx, focus, "mgr");
    f32(k, k->pre_regs().xmm_f(1), amount, "amount");
    arg(k, k->pre_regs().r8 & 0xffffffff, 10, "r8");
  }
  bool HasSlotted() override { return slotted != 0; }
  void Slotted(float amount) override {
    auto k = take("fd_slotted");
    if (!k) return;
    arg(k, k->pre_regs().rcx, slotted, "mgr");
    f32(k, k->pre_regs().xmm_f(1), amount, "amount");
    arg(k, k->pre_regs().r8 & 0xff, 10, "r8");
  }
  void CameraPitchLimits(const uint8_t block[0x38]) override {
    auto k = take("fd_campitch");
    if (!k) return;
    bytes(k, block, 0x38, k->pre_dump("blk"), "block");
    arg(k, k->pre_regs().r8 & 0xff, 1, "r8");
  }
  float ProcessorVf28() override {
    auto k = take("fd_procvf28");
    if (!k) return 0.0f;
    arg(k, k->pre_regs().rcx, procAddr, "this");
    bytes(k, (const uint8_t*)&proc + 0x4d0, 0x10, k->pre_dump("p4d0"), "processor +0x4d0");
    float v = k->post_regs().xmm_f(0);
    f32(k, FallProcessorVf28(proc), v, "value");
    return v;
  }
};

struct Counts {
  std::map<std::string, int> callees;
  std::map<std::string, int> unported;
  int calls = 0, skipped = 0;
  void print(const char* what) const {
    std::printf("  %s: %d calls (%d not run by the batch)\n", what, calls, skipped);
    for (auto& [n, k] : unported) std::printf("    skipped %-24s %d (not ported)\n", n.c_str(), k);
    for (auto& [n, k] : callees) std::printf("    callee %-26s %d\n", n.c_str(), k);
  }
};

template <class E>
bool finish(E& env, Counts& n) {
  if (env.desync) return false;
  if (env.cur != env.c.kids.size()) {
    env.fail("recording has further calls from " + env.c.kids[env.cur]->name());
    return false;
  }
  for (const st::Node* k : env.c.kids) n.callees[k->name()]++;
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks allM{"state_fall_update motion"}, allU{"state_fall_update update"}, allA{"state_fall_update batchA"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    st::Tree tree(rec, kModeled);
    std::string sess = st::session_name(dir);
    std::printf("%s\n", sess.c_str());

    ts::Checker cm{"state_fall_update motion"};
    Counts nm;
    std::map<uint32_t, int> vts;
    std::map<uint64_t, std::pair<double, uint8_t>> dodges;  // driver address -> enter time, +0x3cc
    for (const st::Node* c : tree.calls("HeroStateJumpLocal_Motion")) {
      AirDriver d;
      std::memcpy(&d, c->pre_dump("drv").data(), sizeof d);
      if (auto u = kUnported.find(d.vtable - rec.image_base); u != kUnported.end()) {
        nm.unported[u->second]++;
        continue;
      }
      float airTime = st::load<float>(c->pre_dump("glead"));
      uint8_t* moved = nullptr;
      if (d.vtable - rec.image_base == kDodgeVt) {
        auto it = dodges.try_emplace(c->pre_regs().rcx, d.enterTime, 0).first;
        if (it->second.first != d.enterTime) it->second = {d.enterTime, 0};
        moved = &it->second.second;
      }
      MotionEnv env(*c, cm, d, rec, airTime, moved);
      TransitionManager tm{};
      std::memcpy((uint8_t*)&tm + 0x7c0, c->pre_dump("tm7c0").data(), 8);
      std::memcpy((uint8_t*)&tm + 0xa28, c->pre_dump("tma28").data(), 0x18);
      FrameClock clk = st::load<FrameClock>(c->pre_dump("clock"));
      uint32_t frameValue;
      std::memcpy(&frameValue, &clk.frameValue, 4);
      nm.calls++;
      vts[(uint32_t)(d.vtable - rec.image_base)]++;
      JumpLocalMotion(d, c->pre_regs().xmm_f(1), tm, frameValue, airTime, env);
      if (!finish(env, nm)) continue;
      cm.eq_bytes({(const uint8_t*)&d, env.size}, c->post_dump("drv").subspan(0, env.size), "motion driver post-state", c->frame);
      cm.eq_u32(U(airTime), st::load<uint32_t>(c->post_dump("glead")), "motion air time", c->frame);
      cm.eq_bytes({(const uint8_t*)&tm + 0xa28, 0x18}, c->post_dump("tma28"), "motion tm +0xa28..+0xa3f", c->frame);
    }
    nm.print("HeroStateJumpLocal_Motion");
    for (auto& [vt, k] : vts) std::printf("    driver vtable %#x %d\n", vt, k);

    ts::Checker cu{"state_fall_update update"};
    Counts nu;
    vts.clear();
    for (const st::Node* c : tree.calls("HeroStateJumpLocal_Update")) {
      AirDriver d;
      std::memcpy(&d, c->pre_dump("drv").data(), sizeof d);
      if (auto u = kUnported.find(d.vtable - rec.image_base); u != kUnported.end()) {
        nu.unported[u->second]++;
        continue;
      }
      UpdateEnv env(*c, cu, d, rec);
      nu.calls++;
      vts[(uint32_t)(d.vtable - rec.image_base)]++;
      JumpLocalUpdate(d, c->pre_regs().xmm_f(1), env.gtime, env);
      if (!finish(env, nu)) continue;
      cu.eq_bytes({(const uint8_t*)&d, env.size}, c->post_dump("drv").subspan(0, env.size), "update driver post-state", c->frame);
    }
    nu.print("HeroStateJumpLocal_Update");
    for (auto& [vt, k] : vts) std::printf("    driver vtable %#x %d\n", vt, k);

    ts::Checker ca{"state_fall_update batchA"};
    Counts na;
    for (const st::Node* c : tree.calls("FallLocal_BatchA")) {
      if ((c->pre_regs().rdx & 0xffffffff) != 1) {
        std::fprintf(stderr, "batch A with %u instances at frame %llu (only the first is dumped)\n",
                     (uint32_t)c->pre_regs().rdx, (unsigned long long)c->frame);
        std::abort();
      }
      AirDriver d;
      std::memcpy(&d, c->pre_dump("drv").data(), sizeof d);
      float airTime = st::load<float>(c->pre_dump("glead"));
      uint8_t cam[4];
      std::memcpy(cam, c->pre_dump("cam").data(), 4);
      FrameEnv env(*c, ca, d, rec, airTime);
      if (!env.fall) {
        std::fprintf(stderr, "batch A driver is not HeroStateFallLocal at frame %llu\n", (unsigned long long)c->frame);
        std::abort();
      }
      na.calls++;
      if (!BatchRuns(d)) {
        na.skipped++;
        ca.eq_u32(c->kids.size(), 0, "batch A: skipped instance makes no calls", c->frame);
      } else {
        FallFrameA(d, BatchDt(d, c->pre_regs().xmm_f(2)), airTime, cam[1], env);
        if (!finish(env, na)) continue;
      }
      ca.eq_bytes({(const uint8_t*)&d, 0x3c0}, c->post_dump("drv"), "batch A driver post-state", c->frame);
      ca.eq_bytes({cam, 4}, c->post_dump("cam"), "batch A camera +0x1260", c->frame);
    }
    na.print("FallLocal_BatchA");

    allM.add(cm, sess);
    allU.add(cu, sess);
    allA.add(ca, sess);
  }
  int m = allM.report(), u = allU.report(), a = allA.report();
  return m | u | a;
}

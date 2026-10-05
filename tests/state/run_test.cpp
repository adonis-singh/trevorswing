// Differential test of the Run driver RunLocal (port/state/run.cpp) on recordings made with
// harness/hook/specs/testset/ground_move.spec: RunMotion vf22 0x13030c0 (run_motion), RunFrame 0x1308910
// (run_dmotion), RunTransitions vf12 0x1302b90 (run_dcheck), RunPhaseB 0x130a1d0 (run_dphaseb), RunEnter 0x13027c0
// (run_denter), RunExit 0x1302bf0 (run_dexit), and the processor's RunProcMessage vf15 0x12ff8e0 (run_paction),
// RunProcEnter vf11 0x12ff7a0 (run_penter) and RunProcExit vf13 0x12ff6f0 (run_pexit). Every recorded call is replayed from the driver's pre dump, the
// mover, the actor, the graph root block and the memory dumps of the call; the port's env answers from the
// recorded engine callees (gm_* and rn_*), which must come in the recorded order. Run's own functions the port runs
// inline (run_speed, run_facing, run_motion, run_daction, run_dupdate, run_plean) are replaced by their calls. The
// driver or processor, the mover, the motion, the result and the restart globals after the call must match.
// Usage: state_run <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

#include "msm2/state_run.h"
#include "msm2/state_jump_land.h"
#include "tse/simd.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

using Span = std::span<const uint8_t>;

bool has_dump(const st::Node& n, int phase, const char* label) {
  for (auto& def : n.hook->dumps)
    if (def.phase == phase && def.label == label) return true;
  return false;
}
std::optional<Span> opt_dump(const st::Node& n, const char* label) {
  return has_dump(n, 0, label) ? n.dump(0, label) : std::nullopt;
}

const std::set<std::string> kInline = {"run_speed", "run_facing", "run_motion", "run_daction", "run_dupdate",
                                        "run_plean", "jl_pvf25"};

// The message members 0x3093b20 resolves and 0x3505730 writes, by crc32 key, up to the send.
using Message = std::map<uint32_t, std::vector<uint8_t>>;

struct Seq {
  const st::Node& on;
  ts::Checker& chk;
  const uint64_t base;
  std::vector<const st::Node*> kids;
  size_t next = 0;
  bool desync = false;
  uint8_t* mover = nullptr;
  std::optional<Span> cache, gflags, avoid, tracker, mj, tm7d0, crowd, alert, stance, enums, fxkeep, actor;
  std::vector<std::pair<size_t, Mat4>> xforms;  // rn_xform results by their position among kids

  Seq(const st::Node& n, ts::Checker& c, uint64_t imageBase, bool flatten) : on(n), chk(c), base(imageBase) {
    add(n, flatten);
    cache = opt_dump(n, "cache"), gflags = opt_dump(n, "gflags"), avoid = opt_dump(n, "avoid");
    tracker = opt_dump(n, "tracker"), mj = opt_dump(n, "mj"), tm7d0 = opt_dump(n, "tm7d0");
    crowd = opt_dump(n, "crowd"), alert = opt_dump(n, "alert"), stance = opt_dump(n, "stance");
    enums = opt_dump(n, "enums"), fxkeep = opt_dump(n, "fxkeep"), actor = opt_dump(n, "actor");
  }
  // rn_xform is the actor's transform; the port reads it from the actor where the exe calls it, so it is answered
  // out of order with the latest one recorded before the next unconsumed kid: a callee can move the actor within
  // one call (RunFrame zip_back frame 5996 reads a new transform after the processor message).
  void add(const st::Node& n, bool flatten) {
    for (const st::Node* k : n.kids)
      if (k->name() == "rn_xform")
        xforms.emplace_back(kids.size(), st::load<Mat4>(k->post_dump("m")));
      else if (flatten && kInline.count(k->name()))
        add(*k, true);
      else
        kids.push_back(k);
  }
  void fail(const char* what) {
    chk.eq_u32(0, 1, what, on.frame);
    desync = true;
  }
  bool done() {
    if (desync) return false;
    if (next != kids.size()) {
      std::fprintf(stderr, "%s frame %llu: recording has further calls: %s\n", on.name().c_str(),
                   (unsigned long long)on.frame, kids[next]->name().c_str());
      chk.eq_u32(0, 1, "call order", on.frame);
      return false;
    }
    return true;
  }
  Mat4 xform() {
    if (xforms.empty()) {
      fail("actor transform not recorded");
      return Mat4{};
    }
    auto it = xforms.begin();
    while (it + 1 != xforms.end() && (it + 1)->first <= next) ++it;
    return it->second;
  }
  const st::Node* peek() const { return !desync && next < kids.size() ? kids[next] : nullptr; }
  const st::Node* kid(const char* name) {
    if (desync) return nullptr;
    if (next >= kids.size() || kids[next]->name() != name) {
      std::fprintf(stderr, "%s frame %llu: expected %s, recording has %s\n", on.name().c_str(),
                   (unsigned long long)on.frame, name, next < kids.size() ? kids[next]->name().c_str() : "no further call");
      fail("call order");
      return nullptr;
    }
    return kids[next++];
  }
  void arg(uint64_t got, uint64_t want, const char* what) { chk.eq_u32(uint32_t(got), uint32_t(want), what, on.frame); }
  void argf(float got, float want, const char* what) {
    uint32_t a, b;
    std::memcpy(&a, &got, 4), std::memcpy(&b, &want, 4);
    chk.eq_u32(a, b, what, on.frame);
  }
  void argv(Span got, const Vec3& want, const char* what) {
    chk.eq_bytes(got.first(12), {reinterpret_cast<const uint8_t*>(&want), 12}, what, on.frame);
  }
  static bool al(const st::Node* k) { return k && uint8_t(k->post_regs().rax); }
  static float xmm0(const st::Node* k) { return k ? k->post_regs().xmm_f(0) : 0.0f; }
  static Vec3 vec(const st::Node* k, const char* label) { return k ? st::load<Vec3>(k->post_dump(label)) : Vec3{}; }
  bool call(const char* name) { return al(kid(name)); }
  void calls(const char* name) { kid(name); }
  template <class T>
  T mem(const std::optional<Span>& d, size_t off, const char* what) const {
    if (!d) {
      std::fprintf(stderr, "%s frame %llu: no %s dump\n", on.name().c_str(), (unsigned long long)on.frame, what);
      std::abort();
    }
    return st::load<T>(*d, off);
  }
  uint64_t slot(size_t off) const { return mem<uint64_t>(cache, off, "cache"); }

  const st::Node* comp() {
    const st::Node* k = peek();
    return kid(k && k->name() == "rn_findcomp2" ? "rn_findcomp2" : "rn_findcomp");
  }
  Message message() {
    Message m;
    while (const st::Node* k = peek()) {
      if (k->name() != "rn_member" || next + 1 == kids.size() || kids[next + 1]->name() != "rn_write") break;
      const uint32_t key = uint32_t(kid("rn_member")->pre_regs().rdx);
      const st::Node* w = kid("rn_write");
      if (!w) break;
      const Span v = w->pre_dump("val");
      m[key].assign(v.begin(), v.begin() + w->pre_regs().r9);
    }
    return m;
  }
  template <class T>
  void member(const Message& m, uint32_t key, const T& v) {
    auto it = m.find(key);
    if (it == m.end()) return fail("message member missing");
    chk.eq_bytes(it->second, {reinterpret_cast<const uint8_t*>(&v), sizeof v}, "message member", on.frame);
  }

};

struct Replay final : Seq, RunLifeEnv, RunTransitionsEnv, RunPhaseBEnv {
  using Seq::Seq;
  RunDriver* driver = nullptr;  // Base lifecycle callees write the same driver Run receives.
  const st::Node* updateInit = nullptr;
  bool jumpLand() const { return st::load<uint64_t>(on.pre_dump("drv")) - base == 0x544a738; }

  void PhaseEvents(RunDriver& d) override {
    RunPhaseEvents(d, *this);
    if (jumpLand()) RunAllowIdleTransitions(d, *this);  // JumpLand vf40 0x12e68f0
  }
  void SprintEffects(RunDriver& d, const RunFrameIn& in) override {
    if (jumpLand()) d.f34f |= 4;  // JumpLand vf51 0x12e6a70
    else RunFrameEnv::SprintEffects(d, in);
  }

  void processorMessage() {
    // The message dispatcher is not a child of rn_send (that wrapper tail-calls it), so the processor is
    // its following sibling. The dedicated run_paction replay checks its body; the driver takes its mover writes.
    if (peek() && peek()->name() == "run_paction") {
      const st::Node* p = kid("run_paction");
      std::memcpy(mover, p->post_dump("mover").data(), 0x780);
    }
  }

  // RunStateEnv
  Vec3 MoverVelocity() override { return vec(kid("rn_movervel"), "v"); }
  void MotionClipLookup() override { calls("rn_cliplookup"); }
  float TimeInState() override { return xmm0(kid("gm_timestate")); }
  float TimeInPhase() override { return xmm0(kid("gm_timephase")); }
  Mat4 ActorXform() override { return xform(); }
  float PhaseTimerAge() override { return xmm0(kid("rn_phaseage")); }

  // RunPhaseEventsEnv
  uint32_t EventTimes(uint32_t hash, float* out, uint32_t max) override {
    const st::Node* k = kid("rn_evtimes");
    if (!k) return 0;
    arg(k->pre_regs().rdx, hash, "event times hash");
    arg(k->pre_regs().r9, max, "event times max");
    std::memcpy(out, k->post_dump("out").data(), max * 4);
    return uint32_t(k->post_regs().rax);
  }
  float EventTime(uint32_t hash) override {
    const st::Node* k = kid("rn_evtime");
    if (k) arg(k->pre_regs().rdx, hash, "event time hash");
    return xmm0(k);
  }
  RunIdleEvent decoded() {
    const st::Node* k = peek();
    if (!k || k->name() != "rn_decode") return {0, 1};
    const Span ev = kid("rn_decode")->post_dump("ev");
    return {st::load<int32_t>(ev), ev[4]};
  }
  RunIdleEvents AllowIdleEvents() override {
    const st::Node* clip = kid("rn_cliplookup");
    if (!clip || !clip->post_regs().rax) return {};
    RunIdleEvents e{};
    const st::Node* track = kid("rn_track");
    e.track = track && track->post_regs().rax;
    e.trackEv = decoded();
    const st::Node* cfg = kid("rn_cfg");
    e.cfg = cfg && cfg->post_regs().rax;
    if (e.cfg) e.cfgTime = st::load<float>(cfg->post_dump("rec"), 8);
    e.cfgEv = decoded();
    return e;
  }

  // RunPhaseEnv
  float PhaseClock() override {
    const st::Node* alias = nullptr;
    if (peek() && peek()->name() == "statevalue_set") alias = kid("statevalue_set");
    const st::Node* k = kid("rn_setphase");
    if (!alias && peek() && peek()->name() == "statevalue_set") alias = kid("statevalue_set");
    if (!k) return 0.0f;
    // 0x3676910 receives driver+0x144; its captured callee clock is at timer+4.
    // The legacy rn_setphase start expression used timer+0x148. Its same-call alias has the correct bytes.
    if (alias) {
      arg(alias->dump_addr(1, "sv") == k->pre_regs().rcx, true, "phase timer alias address");
      return st::load<float>(alias->post_dump("sv"), 4);
    }
    if (k->dump_addr(1, "start") == k->pre_regs().rcx + 4) return st::load<float>(k->post_dump("start"));
    fail("recording lacks phase timer clock");
    return 0.0f;
  }
  float GraphTime() override {
    return xmm0(kid("gm_graphphase"));
  }
  bool GraphNearEnd() override { return call("rn_nearend"); }
  bool LayerLooping() override { return call("rn_gevent"); }
  bool GraphRunning() override {
    return (mem<uint8_t>(gflags, 0, "gflags") & 1) && !(mem<uint8_t>(gflags, 8, "gflags") & 1);
  }
  bool AvoidHoldsGait() override { return avoid && (st::load<uint32_t>(*avoid) & 2); }
  bool HasCombat() override { return call("rn_combat"); }
  int32_t CrowdMode() override { return mem<int32_t>(crowd, 0, "crowd"); }
  void ClearMoverFacingSpeed() override {
    const float z = 0.0f;
    std::memcpy(mover + 0x69c, &z, 4);
  }
  bool ClipAvailable(uint32_t hash) override {
    const st::Node* k = kid("rn_avail");
    if (k) arg(k->pre_regs().rdx, hash, "clip available hash");
    return al(k);
  }
  int32_t GaitIndex() override {
    const st::Node* v = kid("rn_graphu");
    if (v) arg(v->pre_regs().rdx, 0x6341694, "gait variable");
    const st::Node* k = kid("rn_gaitidx");
    return k ? int32_t(k->post_regs().rax) : 0;
  }
  int32_t CurrentClipId() override {
    const st::Node* k = kid("rn_cliplookup");
    return k ? st::load<int32_t>(k->post_dump("inst")) : 0;
  }
  bool ClipAcquire(uint32_t hash) override {
    const st::Node* r = kid("rn_clipresolve");
    if (r) arg(r->pre_regs().r8, hash, "clip resolve hash");
    const st::Node* k = kid("rn_cliplookup");
    return k && k->post_regs().rax;
  }
  void ClipVar(uint32_t var, int32_t) override {
    const st::Node* k = kid("rn_cvar");
    if (k) arg(k->pre_regs().rdx, var, "clip var");
  }
  void ClipEnum(uint32_t var, int32_t value) override {
    const st::Node* k = kid("rn_cenum");
    if (k) arg(k->pre_regs().rdx, uint32_t(value), "clip enum value"), arg(k->pre_regs().r8, var, "clip enum var");
  }
  bool ClipReady() override {
    const st::Node* k = kid("rn_cready");
    return k && uint32_t(k->post_regs().rax);
  }
  void ClipRelease() override { calls("rn_crelease"); }

  // RunFacingEnv
  bool CameraFacing(Vec3* dir) override {
    const st::Node* k = kid("rn_camera");
    *dir = vec(k, "v");
    return al(k);
  }
  bool RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) override {
    const st::Node* k = kid("rn_request");
    if (!k) return false;
    chk.eq_bytes(k->pre_dump("req").first(0x1b), {reinterpret_cast<const uint8_t*>(&r), 0x1b}, "facing request",
                 on.frame);
    *facing = vec(k, "f");
    return al(k);
  }

  // RunMotionEnv
  const RunSpeedCfg& SpeedCfg(int32_t gait) override {
    static const RunSpeedCfg none{};
    const st::Node* k = kid(gait == kGaitWalk ? "gm_walkcfg" : gait == kGaitSprint ? "gm_sprintcfg" : "gm_speedcfg");
    return k ? *reinterpret_cast<const RunSpeedCfg*>(k->post_dump("cfg").data()) : none;
  }
  const RunSteerCfg& SteerCfg(int32_t gait, bool sprint) override {
    static const RunSteerCfg none{};
    const st::Node* k = kid("gm_steercfg");
    if (gait == kGaitWalk) k = kid("gm_steerwalk");
    if (sprint) k = kid("gm_steersprint");
    return k ? *reinterpret_cast<const RunSteerCfg*>(k->post_dump("cfg").data()) : none;
  }

  // RunInputEnv
  const RunSpeedTable& SpeedTable() override {
    static const RunSpeedTable none{};
    const st::Node* b = kid("rn_tblbase");
    const st::Node* o = kid("rn_tbloverride");
    const st::Node* m = kid("rn_tblmgr");
    const st::Node* k = o && o->post_regs().rax ? o : m && m->post_regs().rax ? m : b;
    return k ? *reinterpret_cast<const RunSpeedTable*>(k->post_dump("tbl").data()) : none;
  }
  bool WalkStickFull() override { return call("rn_full"); }
  float TrackerSprintBonus() override { return mem<float>(tracker, 0x30, "tracker"); }
  float RunSpeedCut() override { return xmm0(kid("rn_cut")); }

  // RunStickEnv
  bool HasRawStickComponent() override {
    const st::Node* k = comp();
    return k && k->post_regs().rax;
  }
  Vec3 StickDir(float t) override {
    const st::Node* k = kid("rn_stick");
    if (k) argf(k->pre_regs().xmm_f(2), t, "stick smooth time");
    return vec(k, "v");
  }
  float StickMagnitude() override { return xmm0(kid("rn_stickmag")); }
  bool HalfStickZone() override {
    const st::Node* c = comp();
    if (!c || !c->post_regs().rax) return false;
    return call("rn_halftest");
  }
  void StickModify(Vec3* dir, float* stick) override {
    const st::Node* k = kid("rn_stickmod");
    if (!k) return;
    argv(k->pre_dump("dir"), *dir, "stick modify dir");
    argf(st::load<float>(k->pre_dump("stick")), *stick, "stick modify magnitude");
    *dir = vec(k, "dir");
    *stick = st::load<float>(k->post_dump("stick"));
  }
  int32_t InputMode() override {
    const st::Node* k = kid("rn_inputmode");
    return k ? int32_t(k->post_regs().rax) : 0;
  }
  bool Vf150() override { return call("rn_vf150"); }
  bool RunButton() override { return call("rn_runbtn"); }
  float TrackerStep() override {
    const st::Node* k = kid("rn_trackstep");
    return k ? st::load<float>(k->post_dump("step")) : 0.0f;
  }

  // RunAvoidEnv, RunWallEnv
  void AvoidBump() override {
    if (slot(0x2b0)) calls("rn_bump"), calls("rn_sound");
  }
  bool WallComponent(Vec3* point) override {
    const st::Node* c = comp();
    if (!c || !c->post_regs().rax) return false;
    if (!call("rn_wallok")) return false;
    *point = vec(kid("rn_wallpoint"), "p");
    return true;
  }
  void WallContactEnded(uint8_t side) override {
    if (mem<uint32_t>(tm7d0, 0, "tm7d0") >> 8 & 1) return;
    const st::Node* k = kid("rn_wallended");
    if (k) arg(uint8_t(k->pre_regs().rdx), side, "wall contact side");
  }

  // RunFrameEnv
  void ComponentTick(float dt) override {
    const st::Node* k = kid("rn_tick");
    if (k) argf(k->pre_regs().xmm_f(3), dt, "component tick dt");
  }
  void LiftFeet(const Vec3& lift) override {
    const st::Node* k = kid("rn_lift");
    if (k) argv(k->pre_dump("lift"), lift, "lift feet");
  }
  bool IsMaryJane() override {
    const st::Node* k = kid("rn_mjid");
    return k && mem<uint32_t>(mj, 0, "mj") == uint32_t(k->post_regs().rax);
  }
  bool GotoActive() override { return call("gm_goto"); }
  bool StickGate(const Vec3& dir) override {
    const st::Node* k = kid("rn_gate");
    if (k) argv(k->pre_dump("dir"), dir, "stick gate dir");
    return al(k);
  }
  bool GotoEntity(const float** xf) override {
    const st::Node* k = kid("rn_entity");
    if (!k || !k->post_regs().rax) return false;
    *xf = reinterpret_cast<const float*>(k->post_dump("xf").data());
    return true;
  }
  float GotoAngleMin() override { return xmm0(kid("rn_anglemin")); }
  float GotoAngleMax() override { return xmm0(kid("rn_anglemax")); }
  bool SprintFxBlocked() override { return call("rn_fxblocked"); }
  Vec3 Drift() override { return vec(kid("rn_drift"), "v"); }
  bool ObstaclePush(Vec3* motion, Vec3* facing, Vec3* target, Vec3* offset) override {
    const st::Node* k = kid("gm_push");
    if (!k) return false;
    argv(k->pre_dump("a"), *motion, "push motion");
    argv(k->pre_dump("b"), *facing, "push facing");
    *motion = vec(k, "a"), *facing = vec(k, "b"), *target = vec(k, "o1"), *offset = vec(k, "o2");
    return al(k);
  }
  void SendAction(const RunAction& a) override {
    const Message m = message();
    if (!kid("rn_send")) return;
    member(m, 0xcb86ef8f, a.motion), member(m, 0xb37847ee, a.facing), member(m, 0x71e819a6, a.stick);
    member(m, 0xc9a08f92, a.f1e8), member(m, 0xc6d5613e, a.animRateScale), member(m, 0xbcb74ebf, a.direction);
    member(m, 0x8011f4c8, a.gait), member(m, 0x7a248ff0, a.snapFacing), member(m, 0x5263ab89, a.f154);
    member(m, 0xf877c628, a.sprinting), member(m, 0x955047ae, a.f34fBit2), member(m, 0x31b78a49, a.twist);
    member(m, 0xcb342342, a.cb342342);
    arg(m.size(), 13, "action members");
    processorMessage();
  }
  const RunMomentumCfg& MomentumCfg() override {
    static const RunMomentumCfg none{};
    const st::Node* k = kid("rn_trav");
    return k ? *reinterpret_cast<const RunMomentumCfg*>(k->post_dump("mom").data()) : none;
  }
  void ForcedGaitEnded() override {}
  // HeroStateBaseLocal input locks: driver +0x138 bit 0 / 1 mirrors [cache+0xd0]+0x744 bit 0 / 16 and changes only
  // when [cache+0xd0] exists (set 0x119f570 / 0x119f540, clear 0x11a12d0 / 0x11a12a0 and OnExit 0x119f330).
  void InputLock(uint8_t bit, bool on) {
    if (!driver) std::abort();
    uint8_t& locks = driver->base100[0x38];
    if (bool(locks & bit) != on && slot(0xd0)) locks ^= bit;
  }
  void TimersEnded() override {
    calls("rn_timers");
    InputLock(1, false), InputLock(2, false);
  }
  void SetSprinting(uint8_t on) override {
    const st::Node* k = kid("rn_sprint");
    if (k) arg(uint8_t(k->pre_regs().rdx), on, "sprinting");
  }
  bool HasEffect() override { return slot(0x1a0) != 0; }
  bool EffectWanted() override { return call("rn_effwant"); }
  void Effect(bool on) override { calls(on ? "rn_effon" : "rn_effoff"); }

  // RunLifeEnv: OnEnter / OnExit (activation is not replayed)
  void InitDriver() override { std::abort(); }
  const void* MessageType(const char*) override { std::abort(); }
  uint32_t ClockHandle() override { std::abort(); }
  void SetRunActive(uint32_t) override {}
  uint32_t DriftHandle() override { std::abort(); }
  float ForcedObj78() override { std::abort(); }
  void GraphJumpFlag(bool) override {}
  bool MoverPinned() override { std::abort(); }
  void SubscribeUpdate() override { std::abort(); }
  void BaseEnter() override {
    calls("rn_baseenter");
    // 0x3678b70 calls 0x3673ab0, then copies request+0x21 to driver+0x100.
    if (!driver) std::abort();
    const uint8_t flags = st::load<uint8_t>(on.pre_dump("data"), 0x21);
    driver->base[0xe8] |= 4;
    driver->base[0xe9] = flags;
    driver->base100[0] = flags;
  }
  void ForcedGaitStarted() override {}
  void TimersStarted() override {
    calls("rn_timerson"), InputLock(1, true);
    calls("rn_timerson2"), InputLock(2, true);
  }
  void TimerTag() override {
    if (slot(0x2d8)) calls("rn_timertag");
  }
  void AimEnter(bool) override {}
  void SubscribeEnter() override {
    if (driver) {
      const Message m = message();
      member(m, 0xc9a08f92, driver->f1e8), member(m, 0xc6d5613e, driver->f1f4);
      member(m, 0xbcb74ebf, driver->direction), member(m, 0x8011f4c8, driver->gait);
      member(m, 0xf877c628, driver->sprint), member(m, 0xcb86ef8f, driver->dir);
      arg(m.size(), 6, "sync members");
      // 0x13021a0 reads five of the six fields directly, without a send wrapper.
      for (const uint32_t key : {0xc9a08f92u, 0xbcb74ebfu, 0x8011f4c8u, 0xf877c628u, 0xcb86ef8fu}) {
        const st::Node* field = kid("rn_member");
        if (field) arg(field->pre_regs().rdx, key, "sync read key");
        const st::Node* read = kid("rn_read");
        if (read && !desync) chk.eq_bytes(read->post_dump("v").first(m.at(key).size()), m.at(key),
                                         "sync read value", on.frame);
      }
    }
    static constexpr uint64_t kHandlers[3] = {0x13065e8, 0x13065f4, 0x1306600};
    for (uint64_t h : kHandlers) {
      const st::Node* k = kid("rn_subscribe");
      if (k) arg(st::load<uint64_t>(k->pre_dump("s")) - base, h, "enter subscription handler");
    }
  }
  void BaseExit() override {
    calls("rn_baseexit");
    InputLock(1, false), InputLock(2, false);
  }
  void ReleaseDrift() override {
    calls("rn_releasedrift");
    if (!driver) std::abort();
    driver->driftHandle = 0;  // 0x29bd730 clears the borrowed handle on every branch.
  }
  void AimExit() override {}
  void SprintToJump() override {
    if (slot(0x250)) calls("rn_htt1"), calls("rn_htt2"), calls("rn_htt3"), calls("rn_htt4");
  }
  void SprintEnded() override {
    if (slot(0x250)) calls("rn_trackstep");
  }
  void MoverManagerExit() override {
    if (slot(0xf0)) calls("rn_mmexit");
  }
  void ExitEffect() override {
    const st::Node* c = comp();
    if (c && c->post_regs().rax) calls("rn_effoff");
  }

  // RunTransitionEnv
  bool FreeRunLaunch() override { return call("rn_tm330"); }
  bool TmTimePassed() override { return call("rn_timepassed"); }
  bool WallRun() override { return call("rn_wallrun"); }
  bool Strafe() override { return call("rn_strafe"); }
  bool StrafeStand(bool alerted) override {
    const st::Node* k = kid("rn_strafestand");
    if (k) arg(k->pre_dump("data")[0x10], alerted, "strafe stand alerted");
    return al(k);
  }
  bool AimPreFire(uint32_t anim) override {
    const st::Node* k = kid("rn_aimprefire");
    if (k) arg(k->pre_regs().rdx, anim, "aim pre-fire anim");
    return al(k);
  }
  bool Tm113b4e0() override { return call("rn_tm113b4e0"); }
  bool PathBlockedStop() override { return call("rn_blocked"); }
  bool TransitionIdle(uint8_t flag, uint32_t anim, const Vec3* dir, float blend) override {
    const st::Node* k = kid("rn_idle");
    if (!k) return false;
    const Span a = k->pre_dump("args");
    arg(a[0], flag, "idle flag");
    arg(st::load<uint32_t>(a, 8), anim, "idle anim");
    arg(st::load<uint64_t>(a, 0x10) != 0, dir != nullptr, "idle dir");
    if (dir) argv(k->pre_dump("dir"), *dir, "idle dir");
    argf(st::load<float>(a, 0x18), blend, "idle blend");
    return al(k);
  }
  bool Alerted() override { return slot(0x128) && mem<uint8_t>(alert, 0, "alert"); }
  bool CombatStance() override { return slot(0x2a8) && mem<int32_t>(stance, 0, "stance") == 2; }
  Vec3 MoverFacing() override { return st::load<Vec3>({mover, 0x780}, 0x680); }
  float LookYaw() override {
    // RunSendUpdate allocates its message before querying the aim, while the port supplies the composed message.
    if (peek() && peek()->name() == "rn_msginit") updateInit = kid("rn_msginit");
    return xmm0(kid("rn_lookyaw"));
  }
  float LookPitch() override { return xmm0(kid("rn_lookpitch")); }
  void LookRefresh(bool) override { calls("rn_lookrefresh"); }
  void SendUpdate(const RunUpdate& u) override {
    const st::Node* init = updateInit ? std::exchange(updateInit, nullptr) : kid("rn_msginit");
    if (!init) return;
    arg(init->dump(0, "dir").has_value(), u.startDir != nullptr, "update start dir");
    if (u.startDir) argv(init->pre_dump("dir"), *u.startDir, "update start dir");
    const Message m = message();
    const st::Node* send = kid("rn_sendupd");
    if (!send) return;
    member(m, 0x3cb31d7d, u.yaw), member(m, 0x3ecc7218, u.pitch), member(m, 0x8011f4c8, u.gait);
    if (u.hasF1e8) member(m, 0xc9a08f92, u.f1e8);
    member(m, 0xbcb74ebf, u.direction);
    arg(m.size(), u.hasF1e8 ? 5 : 4, "update members");
    const auto packet = opt_dump(*send, "packet"), type = opt_dump(*send, "type");
    if (!packet || packet->size() < 0x438 || !type || type->size() < 0x1c2) {
      fail("recording lacks update packet/type inputs");
      return;
    }
    // 0x3678e20 timestamps the driver only after the native unsigned serialized-size gate succeeds.
    const uint32_t size = uint32_t((*type)[0x1c1]) + st::load<uint32_t>(*packet, 0x434);
    if (size > 0x7d) return;
    const auto clock = opt_dump(*send, "clock");
    if (!clock || clock->size() < 8 || !driver) {
      fail("recording lacks update timestamp input");
      return;
    }
    arg(send->pre_regs().rcx, on.pre_regs().rcx, "update driver address");
    float timestamp;
    tse::simd::store_ss(&timestamp, tse::simd::cvtpd_ps(tse::simd::set_sd(st::load<double>(*clock))));
    std::memcpy(driver->base100 + 8, &timestamp, sizeof timestamp);
  }

  // RunGroundEnv
  bool TmBusy() override { return call("rn_tmbusy"); }
  bool Death() override { return call("rn_death"); }
  bool Swim() override { return call("rn_swim"); }
  bool Drag() override { return call("rn_drag"); }
  Vec3 FallVelocity() override { return vec(kid("rn_fallvel"), "v"); }
  bool Fall(const Vec3& vel, bool force, bool sprint) override {
    const st::Node* k = kid("rn_fall");
    if (!k) return false;
    argv(k->pre_dump("vel"), vel, "fall velocity");
    arg(uint8_t(k->pre_regs().r8), force, "fall force");
    arg(k->pre_dump("req")[0] >> 3 & 1, sprint, "fall sprint");
    return al(k);
  }
  bool Captured(bool allowIdle, uint32_t anim, float blend) override {
    const st::Node* k = kid("rn_captured");
    if (!k) return false;
    arg(uint8_t(k->pre_regs().rdx), allowIdle, "captured allow idle");
    arg(k->pre_regs().r8, anim, "captured anim");
    argf(k->pre_regs().xmm_f(3), blend, "captured blend");
    return al(k);
  }
  bool Run() override { return call("rn_tmrun"); }
  bool ProximityPickup() override { return call("rn_pickup"); }
  bool Tm113b8b0(uint32_t anim) override {
    const st::Node* k = kid("rn_tm113b8b0");
    if (k) arg(k->pre_regs().rdx, anim, "tm113b8b0 anim");
    return al(k);
  }
  bool PlaceCarryable() override { return call("rn_place"); }
  bool PerchEnter() override { return call("rn_perch"); }
  bool Tm1c0() override { return call("rn_tm1c0"); }
  bool Parry() override { return call("rn_parry"); }
  bool Tm1f8() override { return call("rn_tm1f8"); }
  bool BotStruggle() override { return call("rn_bot"); }
  bool Tm170(float t) override {
    const st::Node* k = kid("rn_tm170");
    if (k) argf(k->pre_regs().xmm_f(1), t, "tm170 t");
    return al(k);
  }
  bool Tm688() override { return call("rn_tm688"); }
  bool WebYank() override { return call("rn_yank"); }
  bool WebZip(uint32_t mode) override {
    const st::Node* k = kid("rn_zip");
    if (k) arg(k->pre_regs().rdx, mode, "zip mode");
    return al(k);
  }
  bool WebLineFire() override { return call("rn_linefire"); }
  bool RunJump() override { return call("rn_jump"); }
  bool Roll(float t) override {
    const st::Node* k = kid("rn_roll");
    if (k) argf(k->pre_regs().xmm_f(1), t, "roll t");
    return al(k);
  }
  bool Tm98() override { return call("rn_tm98"); }
  bool Tm720() override { return call("rn_tm720"); }
  bool BeamMove() override { return call("rn_beam"); }
  bool GroundWallEngage() override { return call("rn_wallengage"); }
  bool YankCollectible() override { return call("rn_yankcoll"); }
  bool Ready() override { return call("rn_ready"); }

  // RunPhaseBEnv
  void SendLook(float yaw, float pitch) override {
    const Message m = message();
    if (!kid("rn_send")) return;
    member(m, 0x3cb31d7d, yaw), member(m, 0x3ecc7218, pitch);
    arg(m.size(), 2, "look members");
    processorMessage();
  }
  void GraphUpdate() override { calls("rn_graphupd"); }
  void SetCombatMode(uint8_t mode) override {
    const st::Node* k = kid("rn_setcombat");
    if (k) arg(uint8_t(k->pre_regs().rdx), mode, "combat mode");
  }
  void SetTurning(bool) override {}
  float TimeSinceMessage() override { return xmm0(kid("rn_tsm")); }
};

// The processor's env. Graph instances are copies of their recorded dumps; the port hands them back by pointer, and
// the calls taking them must get the recorded address.
// Reuse the checked JumpLand vf25 wrapper with Run's actual rate calculation; other override services
// are outside this invocation and reject if reached.
struct JumpLandRate final : JumpLandProcEnv {
  RunProc& p;
  RunProcGraphEnv& env;
  JumpLandRate(RunProc& proc, RunProcGraphEnv& e) : p(proc), env(e) {}
  bool RunVf25(float* out) override { return RunProcStopRate(p, out, env); }
  void RunOnEnter(const JumpLandData&) override { std::abort(); }
  void RunReset() override { std::abort(); }
  void RunOnExit() override { std::abort(); }
  uint32_t RunAnim() override { std::abort(); }
  int32_t Mode2a8() override { std::abort(); }
  bool Flag(uint32_t) override { std::abort(); }
  void SetFlag(uint32_t) override { std::abort(); }
  void ClearFlag(uint32_t) override { std::abort(); }
  bool Combat() override { std::abort(); }
  void RunLandLimits(float*, float*) override { std::abort(); }
  void SetGraphVar(uint32_t, uint32_t) override { std::abort(); }
  bool GraphHas(uint32_t) override { std::abort(); }
  void Clear2d8() override { std::abort(); }
};

struct ProcReplay final : Seq, RunProcEnv {
  using Seq::Seq;
  RunProc* processor = nullptr;
  std::map<const void*, uint64_t> insts;
  std::vector<std::unique_ptr<uint8_t[]>> owned;

  void* inst(const st::Node* k) {
    if (!k || !k->post_regs().rax) return nullptr;
    const Span d = k->post_dump("inst");
    auto copy = std::make_unique<uint8_t[]>(d.size());
    std::memcpy(copy.get(), d.data(), d.size());
    void* p = copy.get();
    owned.push_back(std::move(copy));
    insts[p] = k->post_regs().rax;
    return p;
  }
  uint64_t addr(const void* p) {
    auto it = insts.find(p);
    if (it == insts.end()) std::abort();
    return it->second;
  }

  bool jumpLand() const { return st::load<uint64_t>(on.pre_dump("proc")) - base == 0x544a000; }
  uint32_t IdleAnim(const RunProc& p) override {
    if (!jumpLand()) return RunProcIdleAnim(p, AvoidFlags());
    const st::Node* k = kid("jl_panim");  // checked separately by state_jump_land_oracle
    if (!k) return 0;
    arg(k->pre_regs().rcx, on.pre_regs().rcx, "JumpLand anim processor");
    return uint32_t(k->post_regs().rax);
  }
  bool StopRate(RunProc& p, float* out) override {
    if (!jumpLand()) return RunProcStopRate(p, out, *this);
    JumpLandRate env(p, *this);
    return JumpLandProcVf25(out, env);
  }

  bool HasGraph() override { return slot(0x50) != 0; }
  uint32_t GraphU(uint32_t hash) override {
    const st::Node* k = kid("rn_graphu");
    if (k) arg(k->pre_regs().rdx, hash, "graph var hash");
    return k ? uint32_t(k->post_regs().rax) : 0;
  }
  void GraphTag(uint32_t hash, uint32_t v) override {
    const st::Node* k = kid("rn_graphtag");
    if (k) arg(k->pre_regs().rdx, hash, "graph tag hash"), arg(k->pre_regs().r8, v, "graph tag");
  }
  void GraphInt(uint32_t hash, int32_t v) override {
    const st::Node* k = kid("rn_graphint");
    if (k) arg(k->pre_regs().rdx, hash, "graph int hash"), arg(k->pre_regs().r8, uint32_t(v), "graph int");
  }
  void GraphFloat(uint32_t hash, float v) override {
    const st::Node* k = kid("rn_graphfloat");
    if (k) arg(k->pre_regs().rdx, hash, "graph float hash"), argf(k->pre_regs().xmm_f(2), v, "graph float");
  }
  uint32_t EnumHash(int32_t i) override { return mem<uint32_t>(enums, size_t(i) * 4, "enums"); }
  bool Ride(float*, Vec3*, float*, float*) override {
    const st::Node* c = comp();
    if (c && c->post_regs().rax) fail("ride component not recorded");
    return false;
  }
  float RideBank() override {
    fail("ride component not recorded");
    return 0.0f;
  }
  const RunSteerCfg& SteerCfg(int32_t gait) override {
    static const RunSteerCfg none{};
    const st::Node* k = kid(gait == kGaitSprint ? "gm_steersprint" : gait == kGaitWalk ? "gm_steerwalk" : "gm_steercfg");
    return k ? *reinterpret_cast<const RunSteerCfg*>(k->post_dump("cfg").data()) : none;
  }
  Mat4 ActorXform() override { return xform(); }
  RunLayerInst* LayerInstance() override { return static_cast<RunLayerInst*>(inst(kid("rn_cliplookup"))); }
  float Dt() override { return xmm0(kid("rn_dt")); }
  float GraphVarF(uint32_t hash) override {
    // vf29 reads this tag for an unused result before the float lookup (0x130178e).
    if (hash == 0x2960a194 && peek() && peek()->name() == "rn_graphu") {
      const st::Node* tag = kid("rn_graphu");
      arg(tag->pre_regs().rdx, 0x10a1907e, "unused turn tag");
    }
    const st::Node* k = kid("rn_graphvarf");
    if (!k) return 0.0f;
    arg(k->pre_regs().r8, hash, "graph float var hash");
    return st::load<float>(k->post_dump("v"));
  }
  float SlopeRate() override {
    const st::Node* k = kid("rn_shared");
    return k ? st::load<float>(k->post_dump("rate")) : 0.0f;
  }
  float LayerDuration() override { return xmm0(kid("rn_layerdur")); }
  float LayerTime() override { return xmm0(kid("gm_graphphase")); }
  bool LayerLooping() override { return call("rn_gevent"); }
  float LayerPhase() override { return xmm0(kid("rn_layerphase")); }
  float LayerRootSpeed() override { return xmm0(kid("rn_rootspeed")); }
  float TimeInState() override { return xmm0(kid("gm_timestate")); }
  uint32_t VariantCount() override {
    const st::Node* k = kid("rn_vf32");
    return k ? st::load<uint32_t>(k->post_dump("vc"), 0x10) : 0;
  }
  const RunVariant& Variant(uint32_t i) override {
    static const RunVariant none{};
    const st::Node* k = kid("rn_variant");
    if (!k) return none;
    arg(k->pre_regs().rdx, i, "variant index");
    return *reinterpret_cast<const RunVariant*>(k->post_dump("v").data());
  }
  uint32_t Random() override {
    const st::Node* k = kid("rn_random");
    return k ? uint32_t(k->post_regs().rax) : 0;
  }
  uint32_t AvoidFlags() override { return mem<uint32_t>(avoid, 0, "avoid"); }
  bool WeaponActive() override { return call("rn_weapon"); }
  void* LinkedGraph() override {
    const st::Node* c = comp();
    if (!c || !c->post_regs().rax) return nullptr;
    const st::Node* e = kid("rn_entity");
    if (!e || !e->post_regs().rax) return nullptr;
    const st::Node* g = comp();
    return g ? reinterpret_cast<void*>(g->post_regs().rax) : nullptr;
  }
  void* Instance(void* graph, uint32_t cls) override {
    const st::Node* k = kid("rn_instance");
    if (!k) return nullptr;
    arg(k->pre_regs().rcx, graph ? uint64_t(graph) : slot(0x50), "instance graph");
    arg(k->pre_regs().rdx, cls, "instance class");
    return inst(k);
  }
  void* Request(uint32_t clip, float blend) override {
    const st::Node* k = kid("rn_vf31");
    if (!k) return nullptr;
    arg(k->pre_regs().rdx, clip, "request clip");
    argf(k->pre_regs().xmm_f(3), blend, "request blend");
    return inst(k);
  }
  void PinTag(void* in, uint32_t hash) override {
    const st::Node* k = kid("rn_pintag");
    if (k) arg(k->pre_regs().rcx, addr(in), "pin tag instance"), arg(k->pre_regs().rdx, hash, "pin tag hash");
  }
  void PinValue(void* in, uint32_t hash) override {
    const st::Node* k = kid("rn_pinvalue");
    if (k) arg(k->pre_regs().rcx, addr(in), "pin value instance"), arg(k->pre_regs().rdx, hash, "pin value hash");
  }
  bool Looping(void* in) override { return static_cast<const uint8_t*>(in)[4] & 4; }
  void SetClock(void*, uint16_t, float) override {}
  void Release(void* in) override {
    const st::Node* k = kid("rn_release");
    if (k) arg(k->pre_regs().rdx, addr(in) + 0x42c, "release instance");
  }
  void ClipFx(uint32_t clip) override {
    const st::Node* c = comp();
    if (!c || !c->post_regs().rax) return;
    const st::Node* k = kid("rn_clipfx");
    if (k) arg(k->pre_regs().rdx, clip, "clip fx");
  }
  float ActorScale() override { return actor ? st::load<float>(*actor, 0x78) : 1.0f; }
  bool HasStopTarget() override {
    const st::Node* c = comp();
    return c && c->post_regs().rax;
  }
  float StopDistance() override { return xmm0(kid("rn_stopdist")); }
  void SetRate(float rate, int layer) override {
    const st::Node* k = kid("rn_setrate");
    if (k) argf(k->pre_regs().xmm_f(1), rate, "rate"), arg(k->pre_regs().r8, uint32_t(layer), "rate layer");
  }

  bool MessageField(uint32_t key, void* dst, uint32_t size) override {
    const st::Node* m = kid("rn_member");
    if (!m) return false;
    arg(m->pre_regs().rdx, key, "message key");
    if (!m->dump(1, "idx")) return false;
    const st::Node* r = kid("rn_read");
    if (!r) return false;
    arg(r->pre_regs().r9, size, "message read size");
    if (!al(r)) return false;
    std::memcpy(dst, r->post_dump("v").data(), size);
    return true;
  }
  void MoverMove(const Vec3& disp, const Vec3& facing, bool turn) override {
    const st::Node* k = kid("rn_movermove");
    if (!k) return;
    argv(k->pre_dump("disp"), disp, "mover move");
    argv(k->pre_dump("facing"), facing, "mover move facing");
    arg(uint8_t(k->pre_regs().r9), turn, "mover move turn");
    std::memcpy(mover, k->post_dump("mover").data(), 0x780);
  }
  bool LocalActor() override { return call("rn_local"); }
  void HeadLook(float yaw, float pitch, float yawMax, float pitchMax, float* yawOut, float* pitchOut) override {
    const st::Node* k = kid("rn_headlook");
    if (!k) return;
    argf(k->pre_regs().xmm_f(1), yaw, "head look yaw");
    argf(k->pre_regs().xmm_f(2), pitch, "head look pitch");
    argf(k->pre_regs().xmm_f(3), yawMax, "head look yaw max");
    argf(st::load<float>(k->pre_dump("args")), pitchMax, "head look pitch max");
    for (const st::Node* result : k->kids)
      if (result->name() == "rn_headresult") {
        *yawOut = st::load<float>(result->pre_dump("y"));
        *pitchOut = st::load<float>(result->pre_dump("p"));
        return;
      }
    // Older specs read the output pointers from stack slots the callee overwrites. Keep that recording gap a
    // failed replay, while allowing the rest of the session to report its checks.
    const auto y = k->dump(1, "y"), p = k->dump(1, "p");
    if (!y || !p) {
      fail("head-look output not recorded");
      return;
    }
    *yawOut = st::load<float>(*y);
    *pitchOut = st::load<float>(*p);
  }
  bool HasFootFx() override { return slot(0x318) != 0; }
  void FootFxParam(uint32_t param, uint32_t value) override {
    const st::Node* k = kid("rn_fxparam");
    if (k) arg(k->pre_regs().rdx, param, "foot fx param"), arg(st::load<uint32_t>(k->pre_dump("args"), 0x18), value, "foot fx value");
  }
  void FootFxParamOff(uint32_t param) override {
    const st::Node* k = kid("rn_fxparamoff");
    if (k) arg(k->pre_regs().rdx, param, "foot fx param off");
  }
  void FootFxBegin() override { calls("rn_fxbegin"); }
  void FootFxEnd() override { calls("rn_fxend"); }
  bool FootFxKeep() override { return mem<uint8_t>(fxkeep, 0, "fxkeep"); }
  void Sound(uint32_t event, float a, float b) override {
    const st::Node* k = kid("rn_sound");
    if (!k) return;
    arg(k->pre_regs().rdx, event, "sound event");
    argf(st::load<float>(k->pre_dump("args")), a, "sound a");
    argf(st::load<float>(k->pre_dump("args"), 8), b, "sound b");
  }
  void InitProcessor() override { std::abort(); }
  void SetProcFlags(uint32_t) override { std::abort(); }
  const RunSpeedTable& BaseSpeedTable() override {
    static const RunSpeedTable none{};
    const st::Node* k = kid("rn_tblbase");
    return k ? *reinterpret_cast<const RunSpeedTable*>(k->post_dump("tbl").data()) : none;
  }
  void AbilityUnlock() override { std::abort(); }
  void CameraHint(uint32_t) override { std::abort(); }
  void StateTag(int32_t) override { std::abort(); }
  void Subscribe() override { std::abort(); }
  void BaseOnEnter() override {
    calls("rn_baseonenter"), calls("rn_baseonenter2");
    if (!processor) std::abort();
    processor->base[0xe8] |= 4;  // 0x3673ab0 State::OnEnter
    processor->base[0xe9] = st::load<uint8_t>(on.pre_dump("data"), 0x21);
    // State_EnterData (0x3673f60) checks the data's state type; the typed port already has RunEnterData.
    if (peek() && peek()->name() == "rn_isa") calls("rn_isa");
  }
  void WeaponModes() override {
    if (!slot(0xd0)) return;
    const st::Node* a = kid("rn_setcombat");
    if (a) arg(uint8_t(a->pre_regs().rdx), 3, "weapon mode");
    const st::Node* b = kid("rn_weapon2");
    if (b) arg(uint8_t(b->pre_regs().rdx), 2, "weapon mode 2");
  }
  void HeroGraphRequest(uint32_t hash) override {
    const st::Node* k = kid("rn_herograph");
    if (k) arg(k->pre_regs().rdx, hash, "hero graph request");
  }
  void BaseOnExit() override { calls("rn_baseonexit"); }
  void FootFxStop() override { calls("rn_fxstop1"), calls("rn_fxstop2"); }
  void ReleaseClass(uint32_t cls) override {
    const st::Node* k = kid("rn_releasecls");
    if (k) arg(k->pre_regs().rdx, cls, "release class");
  }
  void RestartLayer(uint32_t layer) override {
    const st::Node* k = kid("rn_restartlayer");
    if (k) arg(k->pre_regs().rdx, layer, "restart layer");
  }
};

// The memory RunFrame and RunRefresh read, from the call's dumps.
struct FrameIn {
  RunFrameIn in{};
  explicit FrameIn(const st::Node& n) {
    const auto actor = n.dump(0, "actor");
    const Span groot = n.pre_dump("groot");
    const Span cache = n.pre_dump("cache");
    const Span tuning = n.pre_dump("tuning");
    const auto avoid = n.dump(0, "avoid");
    const auto tm800 = n.dump(0, "tm800");
    in.actorXf = actor ? reinterpret_cast<const float*>(actor->data()) : nullptr;
    in.cache1c0 = st::load<uint64_t>(cache, 0x1c0) != 0;
    in.graphRoot = groot.data() + 0x70;
    in.graphSide = st::load<float>(groot, 0xc);
    in.stickMin = st::load<float>(n.pre_dump("stickmin"));
    in.walkBand = st::load<float>(tuning);
    in.frameDt = st::load<double>(n.pre_dump("ft"));
    if (avoid) {
      in.avoid.count = st::load<int32_t>(*avoid, 0x10);
      if (in.avoid.count > 0) in.avoid.points = reinterpret_cast<const AvoidPoint*>(n.pre_dump("points").data());
    }
    in.avoid.tuning = st::load<RunAvoidTuning>(tuning, 4);
    const Span slow = n.pre_dump("slow");
    in.avoid.slow[0] = st::load<float>(slow), in.avoid.slow[1] = st::load<float>(slow, 4);
    in.tm800 = st::load<uint64_t>(cache, 0xb8) && st::load<uint64_t>(cache, 0x2c8) && tm800 ? tm800->data() : nullptr;
  }
};

struct Mover {
  alignas(16) uint8_t b[0x780];
  explicit Mover(Span s) { std::memcpy(b, s.data(), sizeof b); }
  mover::MoverStandard& m() { return *reinterpret_cast<mover::MoverStandard*>(b); }
  Span span() const { return {b, sizeof b}; }
};

Span bytes(const RunDriver& d) { return {reinterpret_cast<const uint8_t*>(&d), sizeof d}; }

RunEnterData enter_data(Span s, const Vec3& dir) {
  RunEnterData e{};
  e.startClip = st::load<uint32_t>(s, 0x23), e.clip2a8 = st::load<uint32_t>(s, 0x27);
  e.turnClip = st::load<uint32_t>(s, 0x2b), e.idleAnim = st::load<uint32_t>(s, 0x2f);
  e.forcedTime = st::load<float>(s, 0x33), e.forcedGait = st::load<int8_t>(s, 0x37);
  e.forcedSprint = st::load<float>(s, 0x3b), e.timer = st::load<float>(s, 0x3f);
  e.gaitIndex = st::load<int8_t>(s, 0x45), e.flags = st::load<uint16_t>(s, 0x46);
  e.dir = dir;
  return e;
}

// OnEnter's forced direction (0x35365e0) is part of its data; the port gets it with the data block.
Vec3 take_enter_dir(std::vector<const st::Node*>& kids) {
  for (size_t i = 0; i < kids.size(); ++i)
    if (kids[i]->name() == "rn_enterdir") {
      const Vec3 dir = st::load<Vec3>(kids[i]->post_dump("v"));
      kids.erase(kids.begin() + i);
      return dir;
    }
  return {};
}

struct Count {
  int n = 0, skipped = 0;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_run"};
  std::set<std::string> keep = {"run_motion", "run_dmotion", "run_dcheck", "run_dphaseb", "run_denter", "run_dexit",
                                "run_paction", "run_penter", "run_pexit", "jl_panim", "statevalue_set",
                                "gm_speedcfg", "gm_walkcfg", "gm_sprintcfg", "gm_steercfg", "gm_steerwalk",
                                "gm_steersprint", "gm_timestate", "gm_timephase", "gm_graphphase", "gm_goto", "gm_push"};
  keep.insert(kInline.begin(), kInline.end());
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    for (auto& [id, h] : rec.hooks)
      if (h.name.rfind("rn_", 0) == 0) keep.insert(h.name);
    ts::Checker chk{"state_run"};
    st::Tree tree(rec, keep);
    std::map<std::string, Count> counts;
    int slotMoves = 0;
    const auto run = [&](const char* hook, auto&& body) {
      for (const st::Node* on : tree.calls(hook)) {
        Count& c = counts[hook];
        if (on->name() == "run_dmotion" || on->name() == "run_denter") {
          if (!has_dump(*on, 0, "cache")) {
            chk.eq_u32(0, 1, "recording lacks frame input dumps", on->frame);
            c.skipped++;
            continue;
          }
          const auto avoid = opt_dump(*on, "avoid");
          if ((avoid && avoid->size() < 0x14) ||
              (!avoid && (!has_dump(*on, 0, "avoid") || on->dump_addr(0, "avoid") != 0))) {
            chk.eq_u32(0, 1, "recording lacks avoidance header", on->frame);
            c.skipped++;
            continue;
          }
          // 0x1306c60 uses the recorded count at +0x184 and 0x24-byte entries, not the capture's old bound.
          const int32_t count = avoid ? st::load<int32_t>(*avoid, 0x10) : 0;
          if (count > 0) {
            const auto points = opt_dump(*on, "points");
            const uint64_t required = uint64_t(count) * sizeof(AvoidPoint);
            if (!points || points->size() < required) {
              std::fprintf(stderr, "%s frame %llu: %d avoidance points require %llu bytes, recording has %zu\n",
                           hook, (unsigned long long)on->frame, count, (unsigned long long)required,
                           points ? points->size() : 0);
              chk.eq_u32(0, 1, "recording lacks avoidance points", on->frame);
              c.skipped++;
              continue;
            }
          }
        }
        body(*on) ? c.n++ : c.skipped++;
      }
    };

    run("run_motion", [&](const st::Node& on) {
      RunDriver d = st::load<RunDriver>(on.pre_dump("drv"));
      Replay env(on, chk, rec.image_base, false);
      Mover mv(on.pre_dump("mover"));
      const Span args = on.pre_dump("args");
      const auto actor = on.dump(0, "actor");
      const Span groot = on.pre_dump("groot");
      const RunMotionIn in{actor ? reinterpret_cast<const float*>(actor->data()) : nullptr, groot.data() + 0x70,
                           st::load<float>(groot, 0xc)};
      const Vec3 out = RunMotion(d, st::load<Vec3>(on.pre_dump("dir")), st::load<float>(args, 8),
                                 st::load<float>(args, 0x10), st::load<float>(args, 0x18), mv.m(), in, env);
      if (!env.done()) return false;
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&out), 12}, on.post_dump("out"), "motion", on.frame);
      chk.eq_bytes(bytes(d), on.post_dump("drv"), "motion driver", on.frame);
      return true;
    });
    run("run_dmotion", [&](const st::Node& on) {
      RunDriver d = st::load<RunDriver>(on.pre_dump("drv"));
      Mover mv(on.pre_dump("mover"));
      Replay env(on, chk, rec.image_base, true);
      env.mover = mv.b;
      env.driver = &d;
      const FrameIn fin(on);
      RunFrame(d, on.pre_regs().xmm_f(1), mv.m(), fin.in, env);
      if (!env.done()) return false;
      chk.eq_bytes(bytes(d), on.post_dump("drv"), "frame driver", on.frame);
      chk.eq_bytes(mv.span(), on.post_dump("mover"), "frame mover", on.frame);
      return true;
    });
    run("run_dcheck", [&](const st::Node& on) {
      RunDriver d = st::load<RunDriver>(on.pre_dump("drv"));
      Mover mv(on.pre_dump("mover"));
      Replay env(on, chk, rec.image_base, true);
      env.mover = mv.b;
      env.driver = &d;
      const bool got = RunTransitions(d, env);
      if (!env.done()) return false;
      chk.eq_u32(got, uint8_t(on.post_regs().rax), "transitions result", on.frame);
      chk.eq_bytes(bytes(d), on.post_dump("drv"), "transitions driver", on.frame);
      chk.eq_bytes(mv.span(), on.post_dump("mover"), "transitions mover", on.frame);
      return true;
    });
    run("run_dphaseb", [&](const st::Node& on) {
      RunDriver d = st::load<RunDriver>(on.pre_dump("drv"));
      Mover mv(on.pre_dump("mover"));
      Replay env(on, chk, rec.image_base, true);
      env.mover = mv.b;
      const RunPhaseBIn in{st::load<double>(on.pre_dump("clock")), st::load<float>(on.pre_dump("interval"))};
      env.driver = &d;
      RunPhaseB(d, in, env);
      if (!env.done()) return false;
      chk.eq_bytes(bytes(d), on.post_dump("drv"), "phase B driver", on.frame);
      return true;
    });
    run("run_denter", [&](const st::Node& on) {
      RunDriver d = st::load<RunDriver>(on.pre_dump("drv"));
      Mover mv(on.pre_dump("mover"));
      Replay env(on, chk, rec.image_base, true);
      env.mover = mv.b;
      const Vec3 dir = take_enter_dir(env.kids);
      const FrameIn fin(on);
      RunProc proc{};
      env.driver = &d;
      RunEnter(d, proc, mv.m(), enter_data(on.pre_dump("data"), dir), fin.in, env);
      if (!env.done()) return false;
      chk.eq_bytes(bytes(d), on.post_dump("drv"), "enter driver", on.frame);
      chk.eq_bytes(mv.span(), on.post_dump("mover"), "enter mover", on.frame);
      return true;
    });
    run("run_paction", [&](const st::Node& on) {
      RunProc p = st::load<RunProc>(on.pre_dump("proc"));
      Mover mv(on.pre_dump("mover"));
      ProcReplay env(on, chk, rec.image_base, true);
      env.mover = mv.b;
      RunProcMessage(p, mv.m(), st::load<double>(on.pre_dump("clock")), env);
      if (!env.done()) return false;
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&p), sizeof p}, on.post_dump("proc"), "processor", on.frame);
      chk.eq_bytes(mv.span(), on.post_dump("mover"), "processor mover", on.frame);
      return true;
    });
    run("run_penter", [&](const st::Node& on) {
      RunProc p = st::load<RunProc>(on.pre_dump("proc"));
      Mover mv(on.pre_dump("mover"));
      ProcReplay env(on, chk, rec.image_base, true);
      env.mover = mv.b;
      const Vec3 dir = take_enter_dir(env.kids);
      env.processor = &p;
      RunProcEnter(p, mv.m(), st::load<double>(on.pre_dump("clock")), enter_data(on.pre_dump("data"), dir), env);
      if (!env.done()) return false;
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&p), sizeof p}, on.post_dump("proc"), "processor enter", on.frame);
      chk.eq_bytes(mv.span(), on.post_dump("mover"), "processor enter mover", on.frame);
      return true;
    });
    run("run_pexit", [&](const st::Node& on) {
      const RunProc p = st::load<RunProc>(on.pre_dump("proc"));
      ProcReplay env(on, chk, rec.image_base, true);
      RunProcExit(p, env);
      if (!env.done()) return false;
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&p), sizeof p}, on.post_dump("proc"), "processor exit", on.frame);
      return true;
    });
    run("run_dexit", [&](const st::Node& on) {
      RunDriver d = st::load<RunDriver>(on.pre_dump("drv"));
      Replay env(on, chk, rec.image_base, true);
      env.driver = &d;
      const uint64_t cls = on.pre_regs().rdx;
      RunNext next = !cls ? RunNext::kNone : cls == rec.image_base + 0xb247140 ? RunNext::kJump : RunNext::kOther;
      for (size_t i = 0; i < env.kids.size(); ++i)
        if (env.kids[i]->name() == "rn_isa") {
          if (uint8_t(env.kids[i]->post_regs().rax)) next = RunNext::kRun;
          env.kids.erase(env.kids.begin() + i);
          break;
        }
      const Span pre = on.pre_dump("restart");
      RunRestart restart{pre[1] != 0, st::load<Vec3>(pre, 8)};
      RunExit(d, next, restart, env);
      if (!env.done()) return false;
      const Span post = on.post_dump("restart");
      chk.eq_u32(restart.pending, post[1], "exit restart flag", on.frame);
      chk.eq_bytes({reinterpret_cast<const uint8_t*>(&restart.momentum), 12}, post.subspan(8, 12),
                   "exit restart momentum", on.frame);
      // Component header +0x34: the driver's slot in the engine's active-component list, moved when 0x29ba570
      // deactivates another component of the list (0x29bd730 releasing the drift handle calls it).
      const Span drv = on.post_dump("drv");
      slotMoves += std::memcmp(bytes(d).data() + 0x34, drv.data() + 0x34, 4) != 0;
      std::memcpy(reinterpret_cast<uint8_t*>(&d) + 0x34, drv.data() + 0x34, 4);
      chk.eq_bytes(bytes(d), drv, "exit driver", on.frame);
      return true;
    });

    std::fprintf(stderr, "%s:", st::session_name(dir).c_str());
    for (auto& [hook, c] : counts) std::fprintf(stderr, " %s %d (%d desync)", hook.c_str(), c.n, c.skipped);
    std::fprintf(stderr, " exit component slot moves %d", slotMoves);
    std::fprintf(stderr, "\n");
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

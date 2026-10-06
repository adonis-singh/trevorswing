// Differential test of the host's air motion answers (gta/plugin/src/msm2host/air.cpp HostAirMotionEnv): every
// recorded vf41 0x12eb300 of the states the host runs (Jump types 0, 1, 2, 3, 0x14, 0x17, 0x18, 0x19, 0x2c and 0x33, SwingJump 0x11 and 0x12,
// AirTrick 0x38, Fall 0xb) is replayed from its
// driver pre-state with the host's answers to MSM2's engine calls. Only what the host gets from outside is taken
// from the recording: stick (InputQueryByHash, StickWorldDirection, jump button), camera matrix, MoverStandard,
// state clock, tracker gravity (0xf30e80, 0xf2fce0), HTM air trick input (0x1138620), and the answers the host stands in for (anim layer clock and root rotation, root motion, processor,
// anim entity, tracker speed scale and gravity, mover mode, turn scale, the re-zip count 0x1161fd0 and the fall
// assist component 0xf14c70). The driver post-state, the facing blend
// global and the displacement and facing of the update message must match MSM2. Calls in situations the host does
// not enter (moving platform, air combat handle, MSM2's deflector and input-lock volumes) are counted, not compared. Separately counted: whether the
// host's snapshot (data/gta/tuning/<x>.tsair20) matches the configs and globals MSM2 used on each call. The
// terminal speed is the host's tracker update (port/tracker) run from the value MSM2 read the frame before. Every
// HeroStateJump entry from Idle, Run or SprintMount's parkour launch without the charge launch must have the anim, vy and
// gravities of SwingJumpFill over the snapshot's jump configs.
//
//   air_host <recordings> <testset> <.tsair20>
#include <cmath>
#include <cstring>
#include <deque>

#include "../state/tree.h"
#include "air.h"
#include "ported.h"
#include "zip.h"
#include "msm2/state.h"
#include "msm2/state_air_motion.h"

using namespace msm2;
using namespace msm2::state;
namespace tracker = msm2::tracker;

namespace {

uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

constexpr uint32_t kFallVt = 0x5454e08;
constexpr uint32_t kJumpAirTrick = 0x38;
// (vtable, jump type) -> name, driver size
const std::map<std::pair<uint32_t, uint32_t>, std::pair<const char*, size_t>> kHosted = {
    {{0x5462ca8, 0x11}, {"SwingJump 0x11", 0x3a0}}, {{0x5446e00, 0}, {"Jump 0", 0x3a0}}, {{kFallVt, 0xb}, {"Fall 0xb", 0x3c0}},
    {{0x5462ca8, 0x12}, {"SwingJump 0x12", 0x3a0}}, {{0x5446e00, 0x2c}, {"Jump 0x2c", 0x3a0}},
    {{0x54531e0, kJumpAirTrick}, {"AirTrick 0x38", 0x3c0}}, {{0x5446e00, 0x14}, {"Jump 0x14", 0x3a0}},
    {{0x5446e00, 0x18}, {"Jump 0x18", 0x3a0}}, {{0x5446e00, 1}, {"Jump 1", 0x3a0}}, {{0x5446e00, 3}, {"Jump 3", 0x3a0}},
    {{0x5446e00, 0x1c}, {"Jump 0x1c", 0x3a0}}, {{0x5446e00, 2}, {"Jump 2", 0x3a0}}, {{0x5446e00, 0x19}, {"Jump 0x19", 0x3a0}},
    {{0x5446e00, 0x33}, {"Jump 0x33", 0x3a0}}, {{0x5446e00, 0x17}, {"Jump 0x17", 0x3a0}}};
const std::set<uint32_t> kSnapshotTypes = {0, 1, 2, 3, 7, 0xb, 0x11, 0x12, 0x14, 0x17, 0x18, 0x19, 0x1c, 0x2c, 0x33, kJumpAirTrick, 0x39};

const std::set<std::string> kDriverFns = {
    "JumpLocal_vf49", "FallLocal_vf49", "JumpLocal_vf40", "JumpLocal_vf24", "JumpLocal_vf22", "JumpLocal_vf46",
    "JumpLocal_vf52", "JumpLocal_vf53", "JumpLocal_vf56", "FallLocal_vf56", "FallLocal_vf70", "JumpLocal_vf57",
    "JumpLocal_vf58", "JumpLocal_vf48", "JumpLocal_vf60", "FallLocal_vf60", "JumpLocal_vf61", "JumpLocal_vf62",
    "fn_12efda0"};

std::set<std::string> Keep() {
  std::set<std::string> k = {"JumpLocal_vf41", "HeroStateJumpLocal_OnEnter", "cj_tm_groundjump", "cj_launch", "JumpLocal_vf20", "JumpLocal_vf21", "fn_1137960", "fn_3534300",
                             "fn_35135e0", "fn_28a8970", "fn_3535590", "fn_3512df0", "fn_352f6f0", "InputQueryByHash",
                             "anim_ltime", "anim_ldur", "fn_28cbd60", "stick_world_dir", "cam_matrix",
                             "swing_stickturn", "swing_stickovr", "fn_f31190", "fn_425ee0", "fn_107ddd0", "fn_f3caa0",
                             "swing_platvel", "swing_platdisp", "MoverStandard_vf18", "fn_29bd7b0", "fn_f14c70",
                             "fn_faa7b0", "fn_f30e90", "fn_f30380", "fn_1138880", "fn_f2fd50", "fn_1136980",
                             "fn_f30e80", "fn_f2fce0", "fn_f31080", "fn_f31e30", "fn_f3c540", "fn_f2f5e0",
                             "fn_1161fd0", "fn_1138620", "fn_29e1050", "Input_AnalogAbove", "fd_proc",
                             "GetHeroTraversalConfig", "anim_instance", "fd_msgset", "fd_3678bf0"};
  k.insert(kDriverFns.begin(), kDriverFns.end());
  return k;
}

void flatten(const st::Node* n, std::map<std::string, std::deque<const st::Node*>>& out) {
  for (const st::Node* k : n->kids) {
    if (kDriverFns.count(k->name())) {
      flatten(k, out);
      continue;
    }
    out[k->name()].push_back(k);
  }
}

// Name of the first differing 4-byte word, empty when equal.
std::string diff(const void* a, const void* b, size_t from, size_t n, const char* what) {
  for (size_t i = from; i < n; i += 4)
    if (std::memcmp((const uint8_t*)a + i, (const uint8_t*)b + i, std::min<size_t>(4, n - i))) {
      char s[64];
      std::snprintf(s, sizeof s, "%s +%#zx", what, i);
      return s;
    }
  return {};
}

struct Env final : msm2host::HostAirMotionEnv {
  // This test compares the vf41 producer's recorded MsgSet payloads; it has no processor/message-consumer PRE.
  // The native JumpAction consumer has its own whole-handler oracle in state_jump_exit_oracle.
  void MsgSend() override {}
  std::map<std::string, std::deque<const st::Node*>>& q;
  ActorClock clk;
  double gtime, enter;
  AirCfg rcfg{};
  AirCfg2 rcfg2{};
  AirCfg3 rcfg3{};
  AirMotionProc proc{};
  AirEntity ent{};
  std::set<std::string> missing;  // host calls MSM2 did not make
  std::map<std::string, int>& snapDiff;
  std::string type;

  Env(const msm2host::AirTuning& t, const msm2host::AirTuning::Kind& k, const msm2host::AirFrame& f,
      const TransitionManager& tm, const st::Node& c, double enter, std::map<std::string, std::deque<const st::Node*>>& q,
      std::map<std::string, int>& snapDiff, msm2host::SwingAnim& anim)
      : HostAirMotionEnv(t, k, f, tm, nullptr, enter, anim), q(q), enter(enter), snapDiff(snapDiff) {
    clk = st::load<ActorClock>(c.pre_dump("actor"), 0x90);
    gtime = st::load<double>(c.pre_dump("clock"));
  }
  const st::Node* take(const char* name) {
    auto& d = q[name];
    if (d.empty()) {
      missing.insert(name);
      return nullptr;
    }
    const st::Node* k = d.front();
    d.pop_front();
    return k;
  }
  float xmm0(const char* name) {
    auto k = take(name);
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  bool al(const char* name) {
    auto k = take(name);
    return k && (k->post_regs().rax & 0xff);
  }

  // Inputs from outside the host's MSM2 code.
  float TimeInState() override { return msm2::state::TimeInState(clk, gtime, enter); }
  float StickInput() override { return xmm0("InputQueryByHash"); }
  Vec3 StickWorldDir(float) override {
    auto k = take("stick_world_dir");
    return k ? st::load<Vec3>(k->post_dump("dir")) : Vec3{};
  }
  Mat4 CameraMatrix() override {
    auto k = take("cam_matrix");
    return k ? st::load<Mat4>(k->post_dump("m")) : Mat4{};
  }
  bool JumpButton() override {
    auto& d = q["fn_29e1050"];
    if (d.empty()) return false;
    auto k = take("fn_29e1050");
    if (!k->post_regs().rax) return false;
    return al("Input_AnalogAbove");
  }
  // Stand-ins in the host.
  float AnimDuration() override { return xmm0("anim_ldur"); }
  float AnimTime() override { return xmm0("anim_ltime"); }
  Quat AnimRot(float, float) override {
    auto k = take("fn_28cbd60");
    return k ? st::load<Quat>(k->post_dump("out"), 4) : Quat{};
  }
  RootMotion Root() override {
    auto k = take("fn_425ee0");
    return k ? st::load<RootMotion>(k->post_dump("out")) : RootMotion{};
  }
  const AirMotionProc& Proc() override {
    if (auto k = take("fd_proc")) proc = st::load<AirMotionProc>(k->post_dump("proc"));
    return proc;
  }
  const AirEntity* Entity() override {
    auto& d = q["anim_instance"];
    if (d.empty()) return nullptr;
    auto k = take("anim_instance");
    if (!k->post_regs().rax) return nullptr;
    auto head = k->post_dump("inst");
    auto tail = k->post_dump("ent3f4");
    std::memcpy(&ent, head.data(), head.size());
    std::memcpy((uint8_t*)&ent + 0x3f4, tail.data(), sizeof ent - 0x3f4);
    return &ent;
  }
  float TrackerSpeedScale() override { return xmm0("fn_f2f5e0"); }
  float TrackerGravity() override { return xmm0("fn_f2fce0"); }
  uint32_t MoverMode() override {
    auto k = take("MoverStandard_vf18");
    return k ? (uint32_t)k->post_regs().rax : 0;
  }
  float TmTurnScale() override { return xmm0("fn_1136980"); }
  // Configs: recorded (counted against the snapshot).
  const AirCfg& Cfg() override {
    if (auto k = take("JumpLocal_vf20")) {
      rcfg = st::load<AirCfg>(k->post_dump("cfg"));
      if (auto d = diff(&rcfg, &k_.cfg, offsetof(AirCfg, lift), sizeof rcfg, "vf20 config"); !d.empty()) snapDiff[type + d]++;
    }
    return rcfg;
  }
  const AirCfg2& Cfg2() override {
    if (auto k = take("JumpLocal_vf21")) {
      rcfg2 = st::load<AirCfg2>(k->post_dump("cfg"));
      if (auto d = diff(&rcfg2, &k_.cfg2, offsetof(AirCfg2, f08), sizeof rcfg2, "vf21 config"); !d.empty()) snapDiff[type + d]++;
    }
    return rcfg2;
  }
  const AirCfg3& Cfg3(const AirCfg&) override {
    if (auto k = take("fn_f3c540")) {
      rcfg3 = st::load<AirCfg3>(k->post_dump("cfg"));
      if (auto d = diff(&rcfg3, &k_.cfg3, offsetof(AirCfg3, len0), sizeof rcfg3, "0xf3c540 config"); !d.empty()) snapDiff[type + d]++;
    }
    return rcfg3;
  }
  // Host answers, each counted against MSM2's recorded result.
  std::map<std::string, int>* answerDiff = nullptr;
  void cmp(const char* what, const void* host, std::span<const uint8_t> rec, size_t n) {
    if (std::memcmp(host, rec.data(), n)) (*answerDiff)[type + what]++;
  }
  Vec3 MoverDisp() override {
    Vec3 h = HostAirMotionEnv::MoverDisp();
    if (auto k = take("fn_1137960")) cmp("MoverDisp 0x1137960", &h, k->post_dump("out"), 12);
    return h;
  }
  Vec3 EnvVel(const Vec3& p, const Vec3& v) override {
    Vec3 h = HostAirMotionEnv::EnvVel(p, v);
    if (auto k = take("swing_platvel")) cmp("EnvVel 0x145d7f0", &h, k->post_dump("out"), 12);
    return h;
  }
  Vec3 EnvDisp(const Vec3& p, const Vec3& d) override {
    Vec3 h = HostAirMotionEnv::EnvDisp(p, d);
    if (auto k = take("swing_platdisp")) {
      cmp("EnvDisp 0x145e2e0", &h, k->post_dump("out"), 12);
    }
    return h;
  }
  Vec3 StickTurn(const Vec3& dir, const Mat4& cam) override {
    Vec3 h = HostAirMotionEnv::StickTurn(dir, cam);
    if (auto k = take("swing_stickturn")) cmp("StickTurn 0x1457950", &h, k->post_dump("ret"), 12);
    return h;
  }
  void StickOverride(Vec3* dir) override {
    HostAirMotionEnv::StickOverride(dir);
    if (auto k = take("swing_stickovr")) cmp("StickOverride 0x145e9d0", dir, k->post_dump("dir"), 12);
  }
  void Track(const Vec3& pos, Vec3* dir, float* mag) override {
    HostAirMotionEnv::Track(pos, dir, mag);
    if (auto k = take("fn_f31190")) {
      cmp("Track 0xf31190 dir", dir, k->post_dump("dir"), 12);
      cmp("Track 0xf31190 mag", mag, k->post_dump("mag"), 4);
    }
  }
  void Target367(Vec3* res) override {
    if (auto k = take("fn_f14c70")) *res = st::load<Vec3>(k->post_dump("res"));
  }
  void FacingUpdate(const Vec3& res, Vec3* fac, bool a7) override {
    HostAirMotionEnv::FacingUpdate(res, fac, a7);
    if (auto k = take("fn_f31e30")) cmp("FacingUpdate 0xf31e30", fac, k->post_dump("fac"), 12);
  }
  Quat PlatformRot() override {
    Quat h = HostAirMotionEnv::PlatformRot();
    if (auto k = take("fn_3534300")) cmp("PlatformRot 0x3534300", &h, k->post_dump("q"), 16);
    return h;
  }
  float Terminal() override {
    float h = HostAirMotionEnv::Terminal();
    if (auto k = take("fn_f2fd50")) {
      float r = k->post_regs().xmm_f(0);
      cmp("Terminal 0xf2fd50", &h, {(const uint8_t*)&r, 4}, 4);
    }
    return h;
  }
  void rax(const char* what, const char* fn, uint64_t h, uint64_t mask) {
    if (auto k = take(fn))
      if ((k->post_regs().rax & mask) != (h & mask)) (*answerDiff)[type + what]++;
  }
  uint64_t Platform() override {
    uint64_t h = HostAirMotionEnv::Platform();
    rax("Platform 0x35135e0 (nonzero)", "fn_35135e0", h, ~0ull);
    return h;
  }
  bool HasVertical(uint32_t x) override {
    bool h = HostAirMotionEnv::HasVertical(x);
    if (auto k = take("fn_29bd7b0"))
      if ((k->post_regs().rax != 0) != h) (*answerDiff)[type + "HasVertical 0x29bd7b0"]++;
    return h;
  }
  bool HasTarget367(uint32_t x) override {
    bool h = HostAirMotionEnv::HasTarget367(x);
    if (auto k = take("fn_29bd7b0"))
      if ((k->post_regs().rax != 0) != h) (*answerDiff)[type + "HasTarget367 0x29bd7b0"]++;
    return h;
  }
  // The tracker (tracker tests) and HTM +0xaf8/+0xb00 (HTM input update, abilities_tm_input) come from outside.
  bool TrackerGravityOn() override { return al("fn_f30e80"); }
  bool TmAssist() override { return al("fn_1138620"); }
  bool FacingOverride() override {
    bool h = HostAirMotionEnv::FacingOverride();
    rax("FacingOverride 0xf31080", "fn_f31080", h, 0xff);
    return h;
  }
  uint32_t SpeedStacks() override {
    auto k = take("fn_1161fd0");
    return k ? (uint32_t)k->post_regs().rax : 0;
  }
  bool TypeKeepsDir(uint32_t t) override {
    bool h = HostAirMotionEnv::TypeKeepsDir(t);
    rax("TypeKeepsDir 0xf3caa0", "fn_f3caa0", h, 0xff);
    return h;
  }
  bool TrackerFacingOn() override {
    bool h = HostAirMotionEnv::TrackerFacingOn();
    rax("TrackerFacingOn 0xf30e90", "fn_f30e90", h, 0xff);
    return h;
  }
  bool TmNoCeiling() override {
    bool h = HostAirMotionEnv::TmNoCeiling();
    rax("TmNoCeiling 0x1138880", "fn_1138880", h, 0xff);
    return h;
  }
  float TraversalCfg1fe0() override {
    float host = HostAirMotionEnv::TraversalCfg1fe0();
    if (auto k = take("GetHeroTraversalConfig"))
      if (U(st::load<float>(k->post_dump("c1fe0"))) != U(host)) snapDiff[type + "HeroTraversalConfig +0x1fe0"]++;
    return host;
  }
};

// 0xf3ba60's config calls for the ground jumps, answered as the host's GroundEnvImpl does.
struct GroundFillEnv final : SwingJumpFillEnv {
  const msm2host::AirTuning& t;
  explicit GroundFillEnv(const msm2host::AirTuning& tun) : t(tun) {}
  JumpMotionConfig MotionConfig(uint32_t type) override {
    if (type == msm2host::kJumpSprint) return t.sprintMotion;
    if (type == msm2host::kJumpParkourLaunch) return t.parkourMotion;
    return t.standMotion;
  }
  float StickInput() override { throw std::logic_error("ground jump: 0x144da50"); }
  uint32_t TraversalAnim(uint32_t) override { throw std::logic_error("ground jump: 0x107db10"); }
  bool OverrideAnim(uint32_t*) override { throw std::logic_error("ground jump: override anim"); }
  // TimeToFall > 0 in the stand, sprint and parkour launch configs: JumpSwingData does not read the hero gravity.
  float HeroGravity() override { return std::nanf(""); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  ts::set_game_mxcsr();
  auto tun = msm2host::loadAirTuning(argv[3]);
  std::unique_ptr<msm2host::SwingAnim> anim = msm2host::makeSwingAnimStandIn();  // the anim calls are recorded
  st::SessionChecks all{"air_host"};
  const std::set<std::string> keep = Keep();
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"air_host"};
    st::Tree tree(rec, keep);
    std::map<std::string, int> perClass, snapDiff, answerDiff, unanswered, failedBy;
    std::map<uint64_t, float> terminal;  // frame -> tracker +0x154 as MSM2 read it (0xf2fd50)
    for (const st::Node* k : tree.calls("fn_f2fd50")) terminal.emplace(k->frame, k->post_regs().xmm_f(0));
    for (const st::Node* c : tree.calls("JumpLocal_vf41")) {
      AirMotionDriver drv = st::load<AirMotionDriver>(c->pre_dump("drv"));
      uint32_t vt = (uint32_t)(drv.vtable - rec.image_base);
      auto cls = kHosted.find({vt, drv.type});
      if (cls == kHosted.end()) continue;
      // Fall runs with the config of jump type +0x358, its own for 0x3e (and 0xb).
      uint32_t cfgType = drv.type;
      if (vt == kFallVt && drv.f358 != 0x3e && drv.f358 != 0xb) {
        if (!kSnapshotTypes.contains(drv.f358)) {
          char b[96];
          std::snprintf(b, sizeof b, "Fall with +0x358 %#x: config not in the snapshot (the host does not enter it)",
                        drv.f358);
          unanswered[b]++;
        }
        cfgType = drv.f358;
      }
      const msm2host::AirTuning::Kind& kind = tun->kind(kSnapshotTypes.contains(cfgType) ? cfgType : drv.type);
      size_t size = cls->second.second;
      alignas(16) uint8_t mover[0x780] = {};
      auto md = c->pre_dump("mover");
      std::memcpy(mover, md.data(), md.size());
      msm2host::AirFrame f{};
      const msm2host::HostStickLock noStickLock;  // sessions where MSM2 holds one are unhosted below
      f.stickLock = &noStickLock;
      msm2host::HostSurfaces noPlatform;  // the recordings' air frames ride nothing
      f.platform = &noPlatform;
      f.xf = st::load<Mat4>(c->pre_dump("xform"));
      f.mover = mover;
      if (auto prev = terminal.find(c->frame - 1); prev != terminal.end()) {
        const MoverStandard& m = *reinterpret_cast<const MoverStandard*>(mover);
        tracker::FallSpeed t;
        t.terminal = prev->second;
        tracker::FallSpeedUpdate(t, tun->fallSpeed, MoverVelocity(m, false).y, m.dt);
        f.terminal = t.terminal;
      } else {
        f.terminal = terminal.at(c->frame);
        unanswered["terminal speed taken from the recording (no read the frame before)"]++;
      }
      TransitionManager tm{};
      tm.f7c0 = st::load<int32_t>(c->pre_dump("tm7c0"));
      auto gk = c->pre_dump("gk");
      AirMotionGlobals g;
      g.airTime = st::load<float>(c->pre_dump("glead"));
      g.stickMin = tun->stickMin;
      g.stickDeadzone = tun->stickDeadzone;
      g.ceilMargin = tun->ceilMargin;
      g.frameDt = st::load<double>(c->pre_dump("clock"), 8);
      g.facingBlend = st::load<float>(c->pre_dump("gair"));
      if (U(st::load<float>(gk, 0)) != U(tun->stickMin)) snapDiff["stick min 0x99c181c"]++;
      if (U(st::load<float>(gk, 8)) != U(tun->stickDeadzone)) snapDiff["stick dead zone 0x99c1824"]++;
      if (U(st::load<float>(c->pre_dump("g81d0"))) != U(tun->ceilMargin)) snapDiff["ceiling margin 0x99e81d0"]++;
      std::map<std::string, std::deque<const st::Node*>> q;
      flatten(c, q);
      std::vector<const st::Node*> msgs(q["fd_msgset"].begin(), q["fd_msgset"].end());
      Env env(*tun, kind, f, tm, *c, drv.enterTime, q, snapDiff, *anim);
      env.type = std::string(cls->second.first) + ": ";
      if (vt == kFallVt) {
        char b[32];
        std::snprintf(b, sizeof b, "+0x358 %#x: ", drv.f358);
        env.type += b;
      }
      env.answerDiff = &answerDiff;
      float dt = c->pre_regs().xmm_f(1);
      const uint64_t failedBefore = chk.failed;
      const std::map<std::string, int> answersBefore = answerDiff;
      AirMotion(drv, vt == kFallVt, dt, f.xf, g, env);
      for (auto& n : env.missing) unanswered[std::string(cls->second.first) + ": host calls what MSM2 did not: " + n]++;
      auto answerChanged = [&](const char* what) {
        auto n = answerDiff.find(env.type + what);
        auto b = answersBefore.find(env.type + what);
        return n != answerDiff.end() && (b == answersBefore.end() || b->second != n->second);
      };
      // The host has no moving platforms, no air combat and none of MSM2's traversal volumes.
      const char* unhosted = answerChanged("Platform 0x35135e0 (nonzero)")    ? "MSM2 on a moving platform"
                             : answerChanged("HasVertical 0x29bd7b0")          ? "Fall with an AirCombatMotion handle (+0x3bc)"
                             : answerChanged("EnvDisp 0x145e2e0")              ? "MSM2 in a PlanarTraversalDeflectorVolume"
                             : answerChanged("StickOverride 0x145e9d0")        ? "MSM2 with a HeroInputWorldLockToAngle"
                                                                               : nullptr;
      if (unhosted) {
        unanswered[std::string("not compared: ") + unhosted]++;
        continue;
      }
      chk.eq_bytes({(const uint8_t*)&drv, size}, c->post_dump("drv").subspan(0, size), "driver post-state", c->frame);
      chk.eq_u32(U(g.facingBlend), st::load<uint32_t>(c->post_dump("gair")), "facing blend 0xb247134", c->frame);
      if (msgs.size() < 2) {
        chk.eq_u32(1, 0, "fewer than two message fields recorded", c->frame);
      } else {
        chk.eq_bytes({(const uint8_t*)&env.res, 12}, msgs[0]->pre_dump("val").subspan(0, 12), "message displacement", c->frame);
        chk.eq_bytes({(const uint8_t*)&env.facing, 12}, msgs[1]->pre_dump("val").subspan(0, 12), "message facing", c->frame);
      }
      perClass[cls->second.first]++;
      if (chk.failed != failedBefore) {
        std::string why = env.type + "host answers differing:";
        for (auto& [n, k] : answerDiff)
          if (auto b = answersBefore.find(n); b == answersBefore.end() || b->second != k) why += " " + n.substr(env.type.size());
        for (auto& n : env.missing) why += " (not called by MSM2: " + n + ")";
        failedBy[why]++;
      }
    }
    // HeroStateJump entries from Idle vf20 and Run vf45 through TransitionGroundJump (the request the frame before or
    // the same frame): the jump's anim, vy and gravities are SwingJumpFill over the snapshot's jump configs.
    std::map<uint64_t, const st::Node*> groundJumps;
    for (const st::Node* k : tree.calls("cj_tm_groundjump"))
      if (k->post_regs().rax & 0xff) groundJumps[k->frame] = k;
    std::set<uint64_t> charged;  // frames of the charge launch 0x1135770, which only TransitionGroundJump calls
    for (const st::Node* k : tree.calls("cj_launch")) charged.insert(k->frame);
    GroundFillEnv fill(*tun);
    for (const st::Node* c : tree.calls("HeroStateJumpLocal_OnEnter")) {
      const FallData d = st::load<FallData>(c->pre_dump("data"));
      if (d.type != msm2host::kJumpGround && d.type != msm2host::kJumpSprint && d.type != msm2host::kJumpStand &&
          d.type != msm2host::kJumpParkourLaunch)
        continue;
      auto g = groundJumps.find(c->frame);
      if (g == groundJumps.end()) g = groundJumps.find(c->frame - 1);
      if (g == groundJumps.end()) continue;
      const uint64_t from = st::load<uint64_t>(g->second->pre_dump("stk")) - rec.image_base;
      if (from != 0x1363e54 && from != 0x1305c03 && from != 0x131c3ad) continue;
      if (charged.count(g->second->frame)) {
        unanswered["ground jump: charged (not hosted)"]++;
        continue;
      }
      const SwingJumpData s = SwingJumpFill(d.type, 0.0f, fill);
      chk.eq_u32(d.anim, s.anim, "ground jump anim", c->frame);
      chk.eq_u32(U(d.vy), U(s.f14), "ground jump vy", c->frame);
      chk.eq_u32(U(d.gravity), U(s.gravity), "ground jump gravity", c->frame);
      chk.eq_u32(U(d.jumpGravity), U(s.jumpGravity), "ground jump fall gravity", c->frame);
      perClass["ground jump " + std::to_string(d.type)]++;
    }
    std::printf("%s:", st::session_name(dir).c_str());
    for (auto& [n, k] : perClass) std::printf(" %s %d,", n.c_str(), k);
    std::printf("\n");
    for (auto& [n, k] : snapDiff) std::printf("  snapshot differs: %-40s %d calls\n", n.c_str(), k);
    for (auto& [n, k] : answerDiff) std::printf("  host answer differs: %-40s %d calls\n", n.c_str(), k);
    for (auto& [n, k] : unanswered) std::printf("  %s: %d\n", n.c_str(), k);
    for (auto& [n, k] : failedBy) std::printf("  failing calls: %s: %d\n", n.c_str(), k);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

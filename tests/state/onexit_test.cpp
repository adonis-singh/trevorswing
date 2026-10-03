// Differential test of HeroStateSwingLocal::OnExit 0x1330b80: every recorded call is replayed from the driver
// pre-state and the pre-state of every object it writes (tracker, [cache+0x258], [cache+0x248], [cache+0xd0],
// camera manager, transition manager). Hooked callees answer from the recording in call order (0xf33650's
// tracker post-state is applied); the driver and those objects after the call must match.
#include "msm2/state_swing_proc.h"
#include "tree.h"

#include <cstring>
#include <vector>

using namespace msm2;
using namespace msm2::state;

namespace {

struct RecordedEnv final : SwingOnExitEnv {
  const st::Node& c;
  ts::Checker& chk;
  const SwingLocal& s;
  TraversalTrackerExit* trk;
  uint64_t drvAddr, img, next;
  std::span<const uint8_t> cache;
  FrameClock clk;
  size_t cur = 0;
  bool desync = false;
  SwingMomentumConfig mcfg;
  std::vector<SwingMomentumStage> stages;

  RecordedEnv(const st::Node& c, ts::Checker& chk, const SwingLocal& s, TraversalTrackerExit* trk, uint64_t img)
      : c(c), chk(chk), s(s), trk(trk), img(img) {
    drvAddr = c.pre_regs().rcx;
    next = c.pre_regs().rdx;
    cache = c.pre_dump("cache");
    clk = st::load<FrameClock>(c.pre_dump("clock"));
  }
  uint64_t ptr(size_t off) const { return st::load<uint64_t>(cache, off); }

  void fail(const std::string& what) {
    chk.eq_u32(1, 0, what.c_str(), c.frame);
    desync = true;
  }
  const st::Node* take(const char* name) {
    if (desync) return nullptr;
    const st::Node* k = cur < c.kids.size() ? c.kids[cur] : nullptr;
    if (!k || k->name() != name) {
      fail(std::string("port calls ") + name + ", recording calls " + (k ? k->name() : "nothing"));
      return nullptr;
    }
    cur++;
    return k;
  }
  void arg(const st::Node* k, uint64_t got, uint64_t want, const char* what) {
    chk.eq_u32((uint32_t)(got ^ want) | (uint32_t)((got ^ want) >> 32), 0, (k->name() + " " + what).c_str(), c.frame);
  }
  void argf(const st::Node* k, int xmm, float want, const char* what) {
    chk.eq_f32(k->pre_regs().xmm_f(xmm), want, (k->name() + " " + what).c_str(), c.frame);
  }

  void TrackerEvent(uint32_t) override {}
  float TimeInState() override {
    return state::TimeInState(st::load<ActorClock>(c.pre_dump("actor"), 0x90), clk.now, s.enterTime);
  }
  bool altConfig() const { return st::load<uint8_t>(c.pre_dump("swflag")) != 0; }
  const SwingMomentumConfig& MomentumConfig() override {
    mcfg = st::load<SwingMomentumConfig>(c.pre_dump(altConfig() ? "smc1" : "smc0"));
    return mcfg;
  }
  const SwingMomentumStage* MomentumStages(bool releaseAuto) override {
    const char* label = releaseAuto ? "sma0" : "sms0";
    int64_t ref = releaseAuto ? mcfg.autoStages : mcfg.manualStages;
    uint32_t n = releaseAuto ? mcfg.autoCount : mcfg.manualCount;
    auto d = c.pre_dump(label);
    if (altConfig() || ref < 0 || c.dump_addr(0, label) != (uint64_t)ref || n * sizeof(SwingMomentumStage) > d.size()) {
      std::fprintf(stderr, "momentum stages not recorded (%s, frame %llu)\n", label, (unsigned long long)c.frame);
      std::abort();
    }
    stages.resize(n);
    std::memcpy(stages.data(), d.data(), n * sizeof(SwingMomentumStage));
    return stages.data();
  }
  float MomentumPerk() override {
    if (cur >= c.kids.size() || c.kids[cur]->name() != "fn_1596290") return 1.0f;
    auto k = take("fn_1596290");
    return k->post_regs().rax ? st::load<float>(k->post_dump("perkm")) : 1.0f;
  }
  void TrackerMomentum(float a, float b, float cc, float d) override {
    auto k = take("fn_f33650");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x250), "rcx");
    argf(k, 1, a, "xmm1");
    argf(k, 2, b, "xmm2");
    argf(k, 3, cc, "xmm3");
    chk.eq_f32(st::load<float>(k->pre_dump("stk")), d, "fn_f33650 arg 5", c.frame);
    chk.eq_bytes({(const uint8_t*)trk, sizeof *trk}, k->pre_dump("trk"), "fn_f33650 tracker pre-state", c.frame);
    std::memcpy(trk, k->post_dump("trk").data(), sizeof *trk);
  }
  SwingLoopConfig LoopConfig() override {
    auto d = c.pre_dump(st::load<uint8_t>(c.pre_dump("swflag")) ? "swc1" : "swc0");
    return {st::load<float>(d, 0), st::load<float>(d, 0x28), st::load<float>(d, 0x2c), st::load<float>(d, 0x30)};
  }
  bool HasNext() override { return next != 0; }
  // 0x29ba530: next == target, or target among the next ClassInfo's parents (+0x80, count byte +0xe6).
  bool NextIsJump() override {
    const uint64_t target = img + 0xb247140;
    if (next == target) return true;
    auto n = c.pre_dump("next");
    for (uint32_t i = 0; i < st::load<uint8_t>(n, 0xe6); i++)
      if (st::load<uint64_t>(n, 0x80 + 8 * i) == target) return true;
    return false;
  }
  void TraversalConfig(float* f90, float* f94) override {
    auto d = c.pre_dump(st::load<uint64_t>(c.pre_dump("htcp")) ? "htc0" : "htc1");
    *f90 = st::load<float>(d, 0);
    *f94 = st::load<float>(d, 4);
  }
  void RumbleA(float strength) override {
    auto k = take("fn_10f1ed0");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x188), "rcx");
    argf(k, 1, strength, "xmm1");
    arg(k, k->pre_regs().r8 & 0xffffffff, 0xa, "r8d");
  }
  void RumbleB(float strength) override {
    auto k = take("fn_10ece70");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x180), "rcx");
    argf(k, 1, strength, "xmm1");
    arg(k, k->pre_regs().r8 & 0xff, 0x1a, "r8b");
  }
  void CameraExit() override {
    auto k = take("swing_camturn");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x108), "rcx");
    argf(k, 1, 0.0f, "xmm1");
    argf(k, 2, 0.0f, "xmm2");
  }
  void CameraRelease(float a, float b) override {
    auto k = take("fn_f74360");
    if (!k) return;
    arg(k, k->pre_regs().rcx, ptr(0x108) + 0xc98, "rcx");
    argf(k, 1, a, "xmm1");
    argf(k, 2, b, "xmm2");
  }
  bool SsmE38() override { return st::load<uint8_t>(c.pre_dump("e38")); }
  uint32_t FrameValue() override { return __builtin_bit_cast(uint32_t, clk.frameValue); }
  double Now() override { return clk.now; }
  void ExitEvent() override {
    auto k = take("fn_2a3eea0");
    if (!k) return;
    auto a = c.pre_dump("actor");
    uint32_t handle = ((st::load<uint16_t>(a, 8) & 0x7ffu) << 20) | (st::load<uint32_t>(a, 0xc) & 0xfffffu);
    arg(k, k->pre_regs().rcx, img + 0xbb51c20, "rcx");
    arg(k, k->pre_regs().rdx & 0xffffffff, 0xcdd16db5, "edx");
    arg(k, k->pre_regs().r8 & 0xffffffff, handle, "r8d");
  }
};

// A recorded object as a buffer of `size` bytes with the dump at `at`; null when the cache slot is null.
struct Obj {
  std::vector<uint8_t> b;
  size_t at = 0;
  uint8_t* get() { return b.empty() ? nullptr : b.data(); }
  void load(const st::Node& c, const char* label, bool present, size_t at_, size_t size) {
    if (!present) return;
    at = at_;
    b.assign(size, 0);
    auto d = c.pre_dump(label);
    std::memcpy(b.data() + at, d.data(), d.size());
  }
  void check(ts::Checker& chk, const st::Node& c, const char* label, const char* what) {
    if (b.empty()) return;
    auto d = c.post_dump(label);
    chk.eq_bytes({b.data() + at, d.size()}, d, what, c.frame);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_swing_onexit"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_swing_onexit"};
    st::Tree tree(rec, {"HeroStateSwingLocal_OnExit", "fn_1596290", "fn_f33650", "fn_10f1ed0", "fn_10ece70",
                        "swing_camturn", "fn_f74360", "fn_2a3eea0"});
    for (const st::Node* c : tree.calls("HeroStateSwingLocal_OnExit")) {
      SwingLocal s = st::load<SwingLocal>(c->pre_dump("drv"));
      auto cache = c->pre_dump("cache");
      auto p = [&](size_t off) { return st::load<uint64_t>(cache, off) != 0; };
      Obj trk, o258, o248, cd0, cam, tm;
      trk.load(*c, "trk", p(0x250), 0, sizeof(TraversalTrackerExit));
      o258.load(*c, "o258", p(0x258), 0x254, 0x258);
      o248.load(*c, "o248", p(0x248), 0xf98, sizeof(msm2::launch::PerchTargeting));
      cd0.load(*c, "cd0", p(0xd0), 0x744, 0x748);
      cam.load(*c, "cam", p(0x108), 0x14c, 0x15c);
      tm.load(*c, "tmw", true, 0xa28, sizeof(TransitionManager));
      SwingExitObjects o{};
      o.cacheD0 = cd0.get() ? reinterpret_cast<uint32_t*>(cd0.get() + 0x744) : nullptr;
      o.obj258 = o258.get() ? reinterpret_cast<float*>(o258.get() + 0x254) : nullptr;
      o.perch = reinterpret_cast<msm2::launch::PerchTargeting*>(o248.get());
      o.trk = reinterpret_cast<TraversalTrackerExit*>(trk.get());
      o.cam = cam.get();
      o.tm = reinterpret_cast<TransitionManager*>(tm.get());
      o.rumbleA = p(0x188);
      o.rumbleB = p(0x180);
      o.traversalConfig = p(0x80);
      RecordedEnv env(*c, chk, s, o.trk, rec.image_base);
      SwingDriverOnExit(s, o, env);
      if (env.desync) continue;
      if (env.cur != c->kids.size()) {
        chk.eq_u32(1, 0, ("recording has further calls from " + c->kids[env.cur]->name()).c_str(), c->frame);
        continue;
      }
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, c->post_dump("drv"), "driver post-state", c->frame);
      trk.check(chk, *c, "trk", "tracker post-state");
      o258.check(chk, *c, "o258", "[cache+0x258]+0x254");
      o248.check(chk, *c, "o248", "[cache+0x248]+0xf98");
      cd0.check(chk, *c, "cd0", "[cache+0xd0]+0x744");
      cam.check(chk, *c, "cam", "camera manager +0x14c");
      tm.check(chk, *c, "tmw", "transition manager +0xa28");
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

// Driver CheckTransitions 0x1394750 end to end: the port's exit velocity (0x1395cd0 with the config read inside
// the call, or 0x1396590) and the recorded world calls CheckTransitions and vf+0xc0 make themselves (swim,
// tracker, momentum reward, zip lockout, swing-jump request), checked argument by argument; then the return
// value and the driver post-state.
#include "msm2/state.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

bool own_call(uint64_t r) { return (r >= 0x1394750 && r < 0x1394ae3) || (r >= 0x1395990 && r < 0x13959e8); }

struct Calls {
  std::vector<const ts::Call*> v;
  size_t i = 0;
  const ts::Call* next(uint64_t frame, const char* what) {
    if (i >= v.size()) {
      std::fprintf(stderr, "frame %llu: port calls %s more often than the game\n", (unsigned long long)frame, what);
      __builtin_trap();
    }
    return v[i++];
  }
};

struct Replay : CheckWorld {
  const ts::Recording& rec;
  ts::Checker& chk;
  uint64_t frame;
  Calls swim, state, r329f0, momentum, lockout, lockout4, jump, airtime;
  const ts::Call *exitvel = nullptr, *cfg = nullptr, *launch = nullptr, *slingcfg = nullptr;
  Replay(const ts::Recording& r, ts::Checker& c, uint64_t f) : rec(r), chk(c), frame(f) {}

  [[noreturn]] void fail(const char* what) {
    std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
    __builtin_trap();
  }
  bool TransitionSwim() override { return (swim.next(frame, "TransitionSwim")->post_regs().rax & 0xff) != 0; }
  bool EntityExit() override { fail("entity exit (+0x2fc) is not recorded"); }
  bool ForceReturn() override { fail("force return (+0x2fd) is not recorded"); }
  ExitResult ExitVelocity(const ExitParams& p) override {
    if (!exitvel || !cfg) fail("no exit velocity call with its config getter inside CheckTransitions");
    auto want = exitvel->pre_dump("params");
    auto* got = (const uint8_t*)&p;
    chk.eq_bytes({got, 0x0c}, want.subspan(0, 0x0c), "exit params target", frame);
    chk.eq_bytes({got + 0x18, 0x33 - 0x18}, want.subspan(0x18, 0x33 - 0x18), "exit params", frame);
    Vec3 hv = MoverVelocity(zt::mover_kin(exitvel->pre_dump("mover")), true);
    hv.y = hv.y - hv.y;
    return zip::ExitVelocity(zt::load<WebZipSetupConfig>(cfg->post_dump("cfg")), p, *p.dir,
                             zt::vec(exitvel->pre_dump("pos")), hv);
  }
  ExitResult LaunchVelocity(const ExitParams& p) override {
    if (!launch || !slingcfg) fail("no launch solver call with its config inside CheckTransitions");
    auto c = slingcfg->post_dump("cfg");
    bool perk = zt::has_component(launch->pre_dump("comps"), ts::at<uint16_t>(launch->pre_dump("ncomp"), 0),
                                  rec.image_base + 0xb6b8510);
    return zip::LaunchVelocity(zt::load<SlingshotData>(c.subspan(0x40)), zt::load<SlingshotData>(c.subspan(perk ? 0x90 : 0x68)),
                               1.0f, *p.dir);
  }
  uint32_t TrackerJumpState() override { return (uint32_t)state.next(frame, "tracker state")->post_regs().rax; }
  void TrackerF329f0() override { r329f0.next(frame, "0xf329f0"); }
  void MomentumReward(const Vec3& vin, Vec3& vel) override {
    const ts::Call* c = momentum.next(frame, "momentum reward");
    zt::eq_vec(chk, vin, zt::vec(c->pre_dump("vin")), "momentum vin", frame);
    zt::eq_vec(chk, vel, zt::vec(c->pre_dump("vel")), "momentum vel in", frame);
    vel = zt::vec(c->post_dump("vel"));
  }
  void SetZipLockout(float t) override {
    const ts::Call* c = lockout.next(frame, "zip lockout");
    chk.eq_f32(t, c->pre_regs().xmm_f(1), "zip lockout", frame);
    chk.eq_u32(1, (uint32_t)(c->pre_regs().r8 & 0xff), "zip lockout flag", frame);
  }
  void ZipLockoutF1162120() override { lockout4.next(frame, "0x1162120"); }
  bool SwingJump(const Vec3& vel, const SwingJumpTd& td, bool full_dir, uint32_t flags) override {
    const ts::Call* c = jump.next(frame, "swing jump request");
    auto data = c->pre_dump("data");
    zt::eq_vec(chk, vel, zt::vec(c->pre_dump("vel")), "jump vel", frame);
    chk.eq_u32(td.id, ts::at<uint32_t>(data, 0), "jump id", frame);
    chk.eq_f32(td.rise_gravity, ts::at<float>(data, 0x18), "jump rise gravity", frame);
    chk.eq_f32(td.fall_gravity, ts::at<float>(data, 0x1c), "jump fall gravity", frame);
    if (full_dir) {
      chk.eq_f32(td.ttp, ts::at<float>(data, 0x20), "jump ttp", frame);
      chk.eq_f32(td.pitch_t, ts::at<float>(data, 0x30), "jump pitch", frame);
    }
    chk.eq_u32(0x12, (uint32_t)(c->pre_regs().r9 & 0xff), "jump kind", frame);
    chk.eq_u32(flags, ts::at<uint32_t>(c->pre_dump("stk"), 0x28), "jump flags", frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  void TrackerAirTime(float t) override {
    chk.eq_f32(t, airtime.next(frame, "tracker air time")->pre_regs().xmm_f(1), "tracker air time", frame);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_ct"};
  uint64_t n = 0, njump = 0, nswim = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("zip_momentum")) continue;
    auto setups = rec.calls("zip_setup");
    auto own = [&](const char* hook, const ts::Call& c) {
      Calls k;
      for (auto* x : zt::inner_all(rec, rec.calls(hook), c))
        if (own_call(zt::ret_rva(rec, *x))) k.v.push_back(x);
      return k;
    };
    auto exits = rec.calls("zip_exitvel"), launches = rec.calls("zip_launchvel"), slings = rec.calls("zip_slingcfg");
    std::vector<std::vector<ts::Call>> cfgs;
    for (auto g : {"zip_cfg_340", "zip_cfg_390", "zip_cfg_3e0", "zip_cfg_430"}) cfgs.push_back(rec.calls(g));
    for (auto& c : rec.calls("zip_check")) {
      const ts::Call* setup = nullptr;
      for (auto& s : setups)
        if (zt::idx(rec, s.post) < zt::idx(rec, c.pre)) setup = &s;
      if (!setup) __builtin_trap();
      auto pre = c.pre_dump("drv");
      WebZipDrv d = zt::load<WebZipDrv>(pre);
      float tis = state::TimeInState(zt::load<state::ActorClock>(c.pre_dump("aclock")),
                                     ts::at<double>(c.pre_dump("gtime"), 0), ts::at<double>(pre, 0xe0));
      Replay w(rec, chk, c.frame);
      w.swim = own("fn_112ede0", c);
      w.state = own("fn_f2fcd0", c);
      w.r329f0 = own("zip_trk_329f0", c);
      w.momentum = own("zip_momentum", c);
      w.lockout = own("zip_lockout", c);
      w.lockout4 = own("zip_lockout4", c);
      w.jump = own("TM_TransitionSwingJump", c);
      w.airtime = own("zip_airtime", c);
      w.exitvel = zt::inner(rec, exits, c);
      if (w.exitvel)
        for (auto& v : cfgs)
          if (const ts::Call* x = zt::inner(rec, v, *w.exitvel)) w.cfg = x;
      w.launch = zt::inner(rec, launches, c);
      if (w.launch) w.slingcfg = zt::inner(rec, slings, *w.launch);
      bool got = CheckTransitions(d, tis, ts::at<float>(setup->post_dump("proc"), 0x1a0), w);
      chk.eq_u32(got, (uint32_t)(c.post_regs().rax & 0xff), "result", c.frame);
      for (auto* k : {&w.swim, &w.state, &w.r329f0, &w.momentum, &w.lockout, &w.lockout4, &w.jump, &w.airtime})
        chk.eq_u32((uint32_t)k->i, (uint32_t)k->v.size(), "world calls made", c.frame);
      chk.eq_bytes({(const uint8_t*)&d + 0x140, 0x318 - 0x140}, c.post_dump("drv").subspan(0x140), "driver", c.frame);
      n++;
      if (w.jump.i) njump++;
      if (w.swim.i && got && !w.jump.i) nswim++;
    }
  }
  std::printf("CheckTransitions calls: %llu (%llu swing-jump requests, %llu swim exits)\n", (unsigned long long)n,
              (unsigned long long)njump, (unsigned long long)nswim);
  return chk.report();
}

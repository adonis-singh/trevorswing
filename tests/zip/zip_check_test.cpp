// Driver CheckTransitions 0x1394750 end to end: the port's exit velocity (0x1395cd0 with the config read inside
// the call, or 0x1396590) and the recorded world calls CheckTransitions and vf+0xc0 make themselves (swim,
// tracker, momentum reward, zip lockout, swing-jump request), checked argument by argument; then the return
// value and the driver post-state.
#include <map>

#include "msm2/state.h"
#include "msm2/zip_crest.h"
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

bool own_call(uint64_t r) {
  return (r >= 0x1394750 && r < 0x1394ae3) || (r >= 0x1395990 && r < 0x13959e8) || (r >= 0x1380170 && r < 0x1380400) ||
         (r >= 0x1395940 && r < 0x139598e);
}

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

struct Replay : SlingCheckWorld {
  const ts::Recording& rec;
  ts::Checker& chk;
  uint64_t frame;
  Calls swim, state, r329f0, momentum, lockout, lockout4, jump, airtime, request, entity, handle;
  const ts::Call *check = nullptr, *exitvel = nullptr, *cfg = nullptr, *launch = nullptr, *slingcfg = nullptr;
  Replay(const ts::Recording& r, ts::Checker& c, uint64_t f) : rec(r), chk(c), frame(f) {}

  [[noreturn]] void fail(const char* what) {
    std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
    __builtin_trap();
  }
  bool TransitionSwim() override { return (swim.next(frame, "TransitionSwim")->post_regs().rax & 0xff) != 0; }
  bool EntityExit() override { fail("entity exit (+0x2fc) is not recorded"); }
  uint32_t ForceReturnTypeId() override { return ts::at<uint32_t>(check->pre_dump("frtype"), 0); }
  // The request's td compared outside the bytes the game leaves unwritten (`holes`, [lo, hi) pairs).
  bool Request(uint32_t class_rva, std::span<const uint8_t> td, std::initializer_list<size_t> holes) {
    const ts::Call* c = request.next(frame, "state request");
    chk.eq_u32(1, c->pre_regs().rdx == rec.image_base + class_rva, "request class", frame);
    auto want = c->pre_dump("data");
    size_t lo = 0;
    for (auto it = holes.begin(); it != holes.end(); it += 2) {
      chk.eq_bytes(td.subspan(lo, it[0] - lo), want.subspan(lo, it[0] - lo), "request td", frame);
      lo = it[1];
    }
    chk.eq_bytes(td.subspan(lo), want.subspan(lo, td.size() - lo), "request td", frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  bool RequestForceReturn(const uint8_t (&td)[0x33]) override { return Request(0xb257420, td, {0x1d, 0x21}); }
  uint64_t TargetEntityHandle(uint64_t h) override {
    const ts::Call* e = entity.next(frame, "0x34d2d20");
    chk.eq_bytes({(const uint8_t*)&h, 8}, e->pre_dump("h"), "target handle", frame);
    const ts::Call* k = handle.next(frame, "0x34d2ea0");
    chk.eq_u32(1, e->post_regs().rax == k->pre_regs().rdx, "target entity", frame);
    return ts::at<uint64_t>(k->post_dump("h"), 0);
  }
  bool RequestLedgeCrest(const uint8_t (&td)[0x54]) override {
    return Request(0xb2383e0, td, {0x1d, 0x21, 0x23, 0x24, 0x31, 0x34});
  }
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
  bool SwingJump(const Vec3& vel, const state::SwingJumpData& td, uint32_t flags) override {
    const ts::Call* c = jump.next(frame, "swing jump request");
    zt::eq_vec(chk, vel, zt::vec(c->pre_dump("vel")), "jump vel", frame);
    // +0x3f is not initialised by 0xf3b840.
    chk.eq_bytes({(const uint8_t*)&td, 0x3f}, c->pre_dump("data").subspan(0, 0x3f), "jump data", frame);
    chk.eq_bytes({(const uint8_t*)&td + 0x40, 0x18}, c->pre_dump("data").subspan(0x40, 0x18), "jump data +0x40", frame);
    chk.eq_u32(0x12, (uint32_t)(c->pre_regs().r9 & 0xff), "jump kind", frame);
    chk.eq_u32(flags, ts::at<uint32_t>(c->pre_dump("stk"), 0x28), "jump flags", frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  void ReleaseBlend(float a, float b) override {
    const auto& r = airtime.next(frame, "tracker release blend")->pre_regs();
    chk.eq_f32(a, r.xmm_f(1), "release blend a", frame);
    chk.eq_f32(b, r.xmm_f(2), "release blend b", frame);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_ct"};
  uint64_t n = 0, njump = 0, nswim = 0, nsling = 0, nreq = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, chk);
    auto rec = ts::Recording::load(dir, {"TM_TransitionSwingJump", "fn_112ede0", "fn_f2fcd0", "hero_request_transition",
                                         "zip_airtime", "zip_cfg_340", "zip_cfg_390", "zip_cfg_3e0", "zip_cfg_430",
                                         "zip_check", "zip_exitvel", "zip_launchvel", "zip_lc_entity", "zip_lc_handle",
                                         "zip_lockout", "zip_lockout4", "zip_momentum", "zip_setup", "zip_sling_check",
                                         "zip_slingcfg", "zip_trk_329f0"});
    if (!rec.hook_by_name("zip_momentum") || !rec.hook_by_name("zip_sling_check")) continue;
    auto setups = rec.calls("zip_setup");
    std::map<std::string, std::vector<ts::Call>> world;
    for (auto h : {"fn_112ede0", "fn_f2fcd0", "zip_trk_329f0", "zip_momentum", "zip_lockout", "zip_lockout4",
                   "TM_TransitionSwingJump", "zip_airtime"})
      world[h] = rec.calls(h);
    // Recorded since port-zip-10; sessions without them have no ledge crest or force return request.
    for (auto h : {"hero_request_transition", "zip_lc_entity", "zip_lc_handle"})
      world[h] = rec.hook_by_name(h) ? rec.calls(h) : std::vector<ts::Call>{};
    auto own = [&](const char* hook, const ts::Call& c) {
      Calls k;
      for (auto* x : zt::inner_all(rec, world.at(hook), c))
        if (own_call(zt::ret_rva(rec, *x))) k.v.push_back(x);
      return k;
    };
    auto exits = rec.calls("zip_exitvel"), launches = rec.calls("zip_launchvel"), slings = rec.calls("zip_slingcfg");
    std::vector<std::vector<ts::Call>> cfgs;
    for (auto g : {"zip_cfg_340", "zip_cfg_390", "zip_cfg_3e0", "zip_cfg_430"}) cfgs.push_back(rec.calls(g));
    auto run = [&](const ts::Call& c, bool sling) {
      const ts::Call* setup = nullptr;
      for (auto& s : setups)
        if (zt::idx(rec, s.post) < zt::idx(rec, c.pre)) setup = &s;
      if (!setup) __builtin_trap();
      auto pre = c.pre_dump("drv");
      AutoLaunchSlingDrv d{};
      std::memcpy(&d, pre.data(), sling ? sizeof(AutoLaunchSlingDrv) : sizeof(WebZipDrv));
      float tis = state::TimeInState(zt::load<state::ActorClock>(c.pre_dump("aclock")),
                                     ts::at<double>(c.pre_dump("gtime"), 0), ts::at<double>(pre, 0xe0));
      float T = ts::at<float>(setup->post_dump("proc"), 0x1a0);
      Replay w(rec, chk, c.frame);
      w.swim = own("fn_112ede0", c);
      w.state = own("fn_f2fcd0", c);
      w.r329f0 = own("zip_trk_329f0", c);
      w.momentum = own("zip_momentum", c);
      w.lockout = own("zip_lockout", c);
      w.lockout4 = own("zip_lockout4", c);
      w.jump = own("TM_TransitionSwingJump", c);
      w.airtime = own("zip_airtime", c);
      w.request = own("hero_request_transition", c);
      w.entity = own("zip_lc_entity", c);
      w.handle = own("zip_lc_handle", c);
      w.check = &c;
      if (sling)
        chk.eq_u32(ts::at<uint32_t>(c.pre_dump("lctype"), 0), kTdTypeLedgeCrest, "ledge crest td type id", c.frame);
      w.exitvel = zt::inner(rec, exits, c);
      if (w.exitvel)
        for (auto& v : cfgs)
          if (const ts::Call* x = zt::inner(rec, v, *w.exitvel)) w.cfg = x;
      w.launch = zt::inner(rec, launches, c);
      if (w.launch) w.slingcfg = zt::inner(rec, slings, *w.launch);
      bool got = sling ? SlingCheckTransitions(d, tis, T, zt::vec(c.pre_dump("xform"), 0x30), w)
                       : CheckTransitions(d.z, tis, T, w);
      chk.eq_u32(got, (uint32_t)(c.post_regs().rax & 0xff), "result", c.frame);
      for (auto* k : {&w.swim, &w.state, &w.r329f0, &w.momentum, &w.lockout, &w.lockout4, &w.jump, &w.airtime,
                      &w.request, &w.entity, &w.handle})
        chk.eq_u32((uint32_t)k->i, (uint32_t)k->v.size(), "world calls made", c.frame);
      size_t len = (sling ? sizeof(AutoLaunchSlingDrv) : sizeof(WebZipDrv)) - 0x140;
      chk.eq_bytes({(const uint8_t*)&d + 0x140, len}, c.post_dump("drv").subspan(0x140, len), "driver", c.frame);
      n++;
      if (sling) nsling++;
      if (w.jump.i) njump++;
      if (w.request.i) nreq++;
      if (w.swim.i && got && !w.jump.i) nswim++;
    };
    for (auto& c : rec.calls("zip_check")) run(c, false);
    for (auto& c : rec.calls("zip_sling_check")) run(c, true);
  }
  std::printf("CheckTransitions calls: %llu (%llu AutoLaunchSling; %llu swing-jump requests, %llu swim exits, %llu ledge "
              "crest / force return requests)\n",
              (unsigned long long)n, (unsigned long long)nsling, (unsigned long long)njump, (unsigned long long)nswim,
              (unsigned long long)nreq);
  return chk.report();
}

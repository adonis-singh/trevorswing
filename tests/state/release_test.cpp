// Differential test of Swing_ComputeRelease 0x1338830: every recorded call is replayed from its pre-state;
// the release velocity, both gravities and the whole driver object after the call must match bit for bit.
#include <cstring>

#include "msm2/state.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

std::vector<SwingJumpRedirectZone> zones(const st::Node& c, const HeroSwingConfig& tun, int64_t ref, uint32_t count,
                                         const char* label) {
  std::vector<SwingJumpRedirectZone> z(count);
  if (!count) return z;
  if (ref < 0) {
    std::fprintf(stderr, "self-relative redirect zone reference not recorded (%s)\n", label);
    std::abort();
  }
  auto d = c.pre_dump(label);
  if (c.dump_addr(0, label) != (uint64_t)ref || count * sizeof(SwingJumpRedirectZone) > d.size()) std::abort();
  std::memcpy(z.data(), d.data(), count * sizeof(SwingJumpRedirectZone));
  return z;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_release"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_release"};
    st::Tree tree(rec);
    for (const st::Node* c : tree.calls("Swing_ComputeRelease")) {
      const ts::Regs& r = c->pre_regs();
      auto drvDump = c->pre_dump("drv");
      SwingLocal s = st::load<SwingLocal>(drvDump);
      uint64_t drvAddr = r.rcx;
      bool autoRelease = (r.rdx & 0xff) != 0, lineBroken = (r.r8 & 0xff) != 0, requested = (r.r9 & 0xff) != 0;
      bool alt = st::load<uint8_t>(c->pre_dump("swflag")) != 0;
      auto tunDump = c->pre_dump(alt ? "tun1" : "tun0");
      HeroSwingConfig tun = st::load<HeroSwingConfig>(tunDump);
      auto zsl = zones(*c, tun, tun.RedirectZonesSlow, tun.RedirectZonesSlowCount, alt ? "zs1" : "zs0");
      auto zfa = zones(*c, tun, tun.RedirectZonesFast, tun.RedirectZonesFastCount, alt ? "zf1" : "zf0");
      auto trk = st::load<SwingReleaseParameters>(c->pre_dump("trk"));
      auto clk = st::load<ActorClock>(c->pre_dump("actor"), 0x90);
      double gtime = st::load<double>(c->pre_dump("clock"));
      auto mover = st::load<MoverStandard>(c->pre_dump("mover"));
      Mat4 xf = st::load<Mat4>(c->pre_dump("xform"));

      ReleaseWorld w{};
      w.moverVel = MoverVelocity(mover, true);
      w.timeInState = TimeInState(clk, gtime, s.enterTime);
      w.position = {xf.r[3].x, xf.r[3].y, xf.r[3].z};
      w.heroGravity = st::load<float>(c->pre_dump("trkg"));
      float perk = 0;
      w.jumpBoostPerk = nullptr;
      for (const st::Node* k : c->kids) {
        if (k->name() == "fn_1596290") {
          perk = st::load<float>(k->post_dump("perk"));
          w.jumpBoostPerk = &perk;
        }
        if (k->name() == "fn_f2fcf0") chk.eq_f32(w.heroGravity, k->post_regs().xmm_f(0), "hero gravity source", c->frame);
      }
      w.redirectEnabled = st::load<uint8_t>(c->pre_dump("redir")) != 0;
      w.zonesSlow = zsl.data();
      w.zonesFast = zfa.data();

      Release out = ComputeRelease(s, tun, trk, w, autoRelease, lineBroken, requested);

      uint64_t pVel = c->dump_addr(1, "vel"), pGrav = c->dump_addr(1, "grav"), pJump = c->dump_addr(1, "jgrav");
      auto place = [&](uint64_t p, const void* v, size_t n) {
        if (p >= drvAddr && p + n <= drvAddr + sizeof(SwingLocal)) std::memcpy((uint8_t*)&s + (p - drvAddr), v, n);
      };
      place(pVel, &out.vel, 12);
      place(pGrav, &out.gravity, 4);
      place(pJump, &out.jumpGravity, 4);

      auto vel = c->post_dump("vel");
      chk.eq_f32(out.vel.x, st::load<float>(vel, 0), "vel.x", c->frame);
      chk.eq_f32(out.vel.y, st::load<float>(vel, 4), "vel.y", c->frame);
      chk.eq_f32(out.vel.z, st::load<float>(vel, 8), "vel.z", c->frame);
      chk.eq_f32(out.gravity, st::load<float>(c->post_dump("grav")), "gravity", c->frame);
      chk.eq_f32(out.jumpGravity, st::load<float>(c->post_dump("jgrav")), "jump gravity", c->frame);
      chk.eq_bytes({(const uint8_t*)&s, sizeof s}, c->post_dump("drv"), "driver post-state", c->frame);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}

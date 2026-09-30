// Inputs of one recorded Swing_ComputeRelease call (pre dumps and nested calls).
#pragma once
#include <cstring>
#include <vector>

#include "msm2/state.h"
#include "tree.h"

namespace st {

struct ReleaseInputs {
  msm2::state::SwingLocal drv;
  uint64_t drvAddr;
  bool autoRelease, lineBroken, requested;
  msm2::state::HeroSwingConfig tun;
  msm2::state::SwingReleaseParameters trk;
  std::vector<msm2::state::SwingJumpRedirectZone> zonesSlow, zonesFast;
  float perk;
  float gravitySource;  // 0xf2fcf0 result when it was called, NaN otherwise
  msm2::state::ReleaseWorld w;

  explicit ReleaseInputs(const Node& c) {
    using namespace msm2::state;
    const ts::Regs& r = c.pre_regs();
    drv = load<SwingLocal>(c.pre_dump("drv"));
    drvAddr = r.rcx;
    autoRelease = (r.rdx & 0xff) != 0;
    lineBroken = (r.r8 & 0xff) != 0;
    requested = (r.r9 & 0xff) != 0;
    bool alt = load<uint8_t>(c.pre_dump("swflag")) != 0;
    tun = load<HeroSwingConfig>(c.pre_dump(alt ? "tun1" : "tun0"));
    zonesSlow = zones(c, tun.RedirectZonesSlow, tun.RedirectZonesSlowCount, alt ? "zs1" : "zs0");
    zonesFast = zones(c, tun.RedirectZonesFast, tun.RedirectZonesFastCount, alt ? "zf1" : "zf0");
    trk = load<SwingReleaseParameters>(c.pre_dump("trk"));
    auto clk = load<ActorClock>(c.pre_dump("actor"), 0x90);
    double gtime = load<double>(c.pre_dump("clock"));
    MoverStandard mover{};
    auto md = c.pre_dump("mover");
    std::memcpy(&mover, md.data(), md.size() < sizeof mover ? md.size() : sizeof mover);
    msm2::Mat4 xf = load<msm2::Mat4>(c.pre_dump("xform"));
    w = {};
    w.moverVel = MoverVelocity(mover, true);
    w.timeInState = TimeInState(clk, gtime, drv.enterTime);
    w.position = {xf.r[3].x, xf.r[3].y, xf.r[3].z};
    w.heroGravity = load<float>(c.pre_dump("trkg"));
    gravitySource = __builtin_nanf("");
    for (const Node* k : c.kids) {
      if (k->name() == "fn_1596290") {
        perk = load<float>(k->post_dump("perk"));
        w.jumpBoostPerk = &perk;
      }
      if (k->name() == "fn_f2fcf0") gravitySource = k->post_regs().xmm_f(0);
    }
    w.redirectEnabled = load<uint8_t>(c.pre_dump("redir")) != 0;
    w.zonesSlow = zonesSlow.data();
    w.zonesFast = zonesFast.data();
  }
  ReleaseInputs(const ReleaseInputs&) = delete;

 private:
  static std::vector<msm2::state::SwingJumpRedirectZone> zones(const Node& c, int64_t ref, uint32_t count,
                                                               const char* label) {
    std::vector<msm2::state::SwingJumpRedirectZone> z(count);
    if (!count) return z;
    if (ref < 0) {
      std::fprintf(stderr, "self-relative redirect zone reference not recorded (%s)\n", label);
      std::abort();
    }
    auto d = c.pre_dump(label);
    if (c.dump_addr(0, label) != (uint64_t)ref || count * sizeof(z[0]) > d.size()) std::abort();
    std::memcpy(z.data(), d.data(), count * sizeof(z[0]));
    return z;
  }
};

}  // namespace st

// Point launch driver side: CheckTransitions 0x13a5ae0 exits, path block flags 0x13aa810.
#include "msm2/launch_driver.h"

namespace msm2::launch {

void PathBlocked(ZipToPointLaunchLocal& d, ExitQueries& q) {
  bool found = false;
  if (q.PathResult(0)) {
    found = true;
    if (!(q.PathFrac0() >= 1e-4f)) d.Flags3a6 |= 0x80;
  }
  if (q.PathResult(1)) found = true;
  if (q.PathResult(2)) found = true;
  d.Flags3a6 = uint8_t((d.Flags3a6 & 0xbf) | (!found || (d.Flags3a6 & 0x80) ? 0x40 : 0));
}

Exit CheckExits(ZipToPointLaunchLocal& d, ExitQueries& q) {
  const Vec3 zero{0.0f, 0.0f, 0.0f};
  if (q.ProcDone()) {
    if (!q.ProcE890()) return Exit::Stay;
    if (q.TmToTarget(q.ProcFfe0())) return Exit::Taken;
    return q.TmFall(zero) ? Exit::Taken : Exit::Stay;
  }
  d.Flags3a6 = uint8_t((d.Flags3a6 & 0xdf) | (q.DodgeResult() ? 0 : 0x20));
  PathBlocked(d, q);
  bool airExit = false;
  if (!q.ProcFlying()) airExit = q.ProcA0() > 0.1f && (d.Flags3a6 & 0x20) && !(d.Flags3a7 & 2);
  if (q.Window(0)) {
    const uint8_t bit = (d.Flags3a8 & 8) || q.Tm86e0() ? 8 : 0;
    d.Flags3a8 = uint8_t((d.Flags3a8 & 0xf7) | bit);
    airExit = false;
  }
  if ((d.Flags3a7 & 0x40) && q.Window(1) && q.PlantedAnim()) return Exit::Taken;
  if (!(d.Flags3a7 & 0x40) && q.Proc0fd0()) {
    if (q.Tm170(0.2f)) {
      d.Flags3a5 |= 4;
      return Exit::Taken;
    }
    if ((d.Flags3a8 & 8) && q.TmJump(1)) return Exit::Taken;
    if (q.TmLedgePerch((uint32_t(q.ProcFfc0()) << 5) + 3, d.TargetDist)) {
      d.Flags3a5 |= 1;
      return Exit::Taken;
    }
  }
  if (!(1.0f >= d.SlowTime) && q.TmFall(zero)) return Exit::Stay;
  if (airExit && q.TmJump(0)) return Exit::Taken;
  if (!(d.Flags3a6 & 0x40) || (d.TargetId != 0 && !q.TargetActive())) {
    q.TrackerFallMode0();
    if (q.TmFall(q.MoverVelocity())) return Exit::Taken;
  }
  if ((d.Flags3a7 & 0x40) || !q.Proc0500()) return Exit::Stay;
  const bool custom = q.CustomLive();
  if (!custom || !q.CustomActive()) {
    if (q.LandingLive() && q.LandingLedgePath() && q.ToLedge(d.Anim)) return Exit::Taken;
    if (!custom) return Exit::Launch;
  }
  if (!q.CustomHandspring()) return Exit::Launch;
  if (q.LandingLive() ? q.ToGround() : q.ToVault()) return Exit::Taken;
  return Exit::Launch;
}

}  // namespace msm2::launch

// Point launch driver side: CheckTransitions 0x13a5ae0 exits, path block flags 0x13aa810, batch B 0x13a8b30
// with Update 0x13aa320.
#include "msm2/launch_driver.h"

#include <cstring>

namespace msm2::launch {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

}  // namespace

void PathBlocked(ZipToPointLaunchLocal& d, ExitQueries& q) {
  bool found = false;
  if (q.PathResult(0)) {
    found = true;
    if (!(q.PathFrac0() >= 1e-4f)) d.Flags3a6 |= 0x80;
  }
  d.PathHandle[0] = 0xffff;
  if (q.PathResult(1)) found = true;
  d.PathHandle[1] = 0xffff;
  if (q.PathResult(2)) found = true;
  d.PathHandle[2] = 0xffff;
  d.Flags3a6 = uint8_t((d.Flags3a6 & 0xbf) | (!found || (d.Flags3a6 & 0x80) ? 0x40 : 0));
}

Exit CheckExits(ZipToPointLaunchLocal& d, ExitQueries& q) {
  const Vec3 zero{0.0f, 0.0f, 0.0f};
  if (q.ProcDone()) {
    if (!q.ProcE890()) return Exit::Stay;
    if (q.TmToTarget(q.ProcFfe0())) return Exit::Taken;
    return q.TmFall(zero) ? Exit::Taken : Exit::Stay;
  }
  const bool dodgeHit = q.DodgeResult();
  d.DodgeHandle = 0xffff;
  d.Flags3a6 = uint8_t((d.Flags3a6 & 0xdf) | (dodgeHit ? 0 : 0x20));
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

void Update(ZipToPointLaunchLocal& d, float dt, BatchQueries& q) {
  for (auto& h : d.PathHandle) h = 0xffff;
  if (q.ProcFlying() || q.Window0() || int8_t(d.Flags3a7) < 0) return;
  const Vec3 tp = Pos(q.ProcTarget()), hp = Pos(q.Hero());
  const Vec3 to{tp.x - hp.x, tp.y - hp.y, tp.z - hp.z};
  const float len = Len(to);
  if (len < 3.0f) return;
  const float step = fmin_sse(Len(q.MoverVelocity()) * dt, len * F(0x3effdf40));
  const Vec3 s = SetLen(to, step);
  Vec3 p = hp;
  for (int i = 0; i < 3; i++) {
    q.PathClear(d, p, i);
    p = {p.x + s.x, p.y + s.y, p.z + s.z};
    if (Len({p.x - tp.x, p.y - tp.y, p.z - tp.z}) < 3.0f) break;
  }
}

void BatchB(ZipToPointLaunchLocal& d, float dt, BatchQueries& q) {
  const uint8_t state = d.base[0x25];
  if ((state & 2) || !(state & 1)) return;
  float scale;
  std::memcpy(&scale, d.base + 0x18, 4);
  const float dts = dt * scale;
  const Vec3 hp = Pos(q.Hero());
  d.DodgeHandle = q.DodgeSphere({hp.x, hp.y + 1.0f, hp.z}, F(0x3f733333));
  Update(d, dts, q);
  q.EntityMatrices(d);
  if (d.Flags3a7 & 0x10) return;
  const float range = fmax_sse(Dist(Pos(q.Hero()), Pos(q.ProcTarget())) + 12.0f, 16.0f);
  const bool start = !(d.Flags3a7 & 8);
  q.Camera(start, range);
  if (start) d.Flags3a7 |= 8;
}

}  // namespace msm2::launch

// Point launch processor queries the driver calls: 0x13a0090, 0x139e890, 0x13a0000, 0x13a0fd0, 0x13a0500 and
// vf+0xa0 0x139ab60. Operation order follows their disassembly.
#include "msm2/launch.h"

namespace msm2::launch {

bool IntroGroup(const ZipToPointLaunch& p) {
  const uint32_t ph = p.Phase;
  if (ph == p.PhaseIntro || ph == p.PhaseIntro2 || ph == p.PhaseApproach2) return true;
  return ph == p.PhaseApproach && p.F4e8 == 0;
}

bool ApproachDone(const ZipToPointLaunch& p, QueryEngine& e) {
  const bool fly = p.Phase == p.PhaseFly;
  if (!IntroGroup(p) && !fly) return true;
  const bool near = e.NearEnd(0.05f);
  return fly && near;
}

bool Window(const ZipToPointLaunch& p, bool check, QueryEngine& e) {
  if (!WindowPhase(p)) return false;
  if (!check) return true;
  if (p.Phase == p.PhasePlanted && !(e.TimeInPhase() >= p.F4d0)) return false;
  if (p.Phase != p.PhaseWindow) return true;
  return e.TimeInPhase() >= p.WindowMinT;
}

bool WindowEnd(const ZipToPointLaunch& p, QueryEngine& e) {
  if (p.Phase != p.PhaseWindow || p.F509 || p.F513) return false;
  if (e.TimeInPhase() >= p.WindowMinT) return true;
  return e.LayerDone();
}

bool CanLaunch(const ZipToPointLaunch& p, QueryEngine& e) {
  if (p.Phase == p.PhasePlanted && e.LayerDone()) return true;
  if (p.Phase != p.PhaseWindow) return false;
  return e.TimeInPhase() >= p.WindowMinT;
}

float TimeToTarget(const ZipToPointLaunch& p, QueryEngine& e) {
  if (p.Substate - 1u <= 1u) {
    const float tip = e.TimeInPhase();
    if (p.Phase == p.PhaseFly) return tip > p.FlyMaxT ? 0.0f : (p.FlyMaxT - tip) / p.FlyRate;
    if (p.Phase == p.PhaseApproach)
      return (p.FlyMaxT / p.FlyRate + p.Approach2Time) + fmax_sse(p.IntroTime - tip, 0.0f);
    if (p.Phase == p.PhaseApproach2) return p.FlyMaxT / p.FlyRate + fmax_sse(p.Approach2Time - tip, 0.0f);
    return 0.0f;
  }
  const Mat4 H = e.HeroMatrix();
  const Vec3 h = {H.r[3].x, H.r[3].y, H.r[3].z};
  const Vec3 t = {p.Target[3][0], p.Target[3][1], p.Target[3][2]};
  const float d = Dist(h, t);
  if (!(d >= 1e-4f)) return 0.0f;
  const Vec3 dir = Norm({t.x - h.x, t.y - h.y, t.z - h.z});
  const float speed = (p.Speed + p.Intercept) - p.TargetSlow;
  const Vec3 v = {speed * dir.x, dir.y * speed, dir.z * speed};
  const float len = Len(v);
  float s = len, slow = 0.0f;
  Vec3 w;
  if (e.TargetVelocity(&w)) {
    const float k1 = FloatFromBits(0x3d088889), k2 = FloatFromBits(0x3d888889);  // 1/30, 1/15
    const float d1 = Len({(v.x * k1 + h.x) - (k1 * w.x + t.x), (k1 * v.y + h.y) - (k1 * w.y + t.y),
                          (k1 * v.z + h.z) - (k1 * w.z + t.z)});
    const float d2 = Len({(k2 * v.x + h.x) - (k2 * w.x + t.x), (k2 * v.y + h.y) - (k2 * w.y + t.y),
                          (k2 * v.z + h.z) - (k2 * w.z + t.z)});
    const float c = (fmin_sse(d2 - d1, 0.0f) + fmin_sse(d1 - d, 0.0f)) * 15.0f;
    s = -c;
    slow = c + len;
  }
  if (p.F4e8) {
    const float t0 = s >= 1e-4f ? d / s : 0.0f;
    const float a = fmax_sse(p.Speed - t0 * p.Drag, p.SpeedFloor);
    s = ((((a + p.Speed) * 0.5f) + p.Intercept) - p.TargetSlow) - slow;
  }
  return s >= 1e-4f ? d / s : 0.0f;
}

}  // namespace msm2::launch

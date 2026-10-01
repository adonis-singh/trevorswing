// HeroStateSwingLocal automatic release 0x1339930 (docs/re/swing-state-machine.md).
#include "../swing/arc.h"
#include "msm2/state.h"
#include "msm2/swing_layout.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// Attach point in world space: localA through the attach transform rows (x, y, z, translation).
Vec3 Pivot(const SwingLocal& s) {
  const float* m = s.attachM;
  float a = s.localA.x, b = s.localA.y, c = s.localA.z;
  return {(c * m[8] + a * m[0]) + (b * m[4] + m[12]), (c * m[9] + a * m[1]) + (b * m[5] + m[13]),
          (c * m[10] + a * m[2]) + (b * m[6] + m[14])};
}

}  // namespace

int SwingAutoRelease(SwingLocal& s, SwingExitEnv& env) {
  Vec3 pivot = Pivot(s);
  SwingArc arc = Swing_ArcAngles(pivot, s.f404, s.arcDir, false);
  Vec3 d = s.f404 - pivot;
  Vec3 u = Norm(d);
  float lineAngle = Atan2(u.y, float(LenXZ_MaxZX(u.x, u.z))) * F(0xc2652ee0);  // -57.295776: degrees, > 0 above the pivot
  float len = Len(d);

  const SwingAutoBreakParams& ab = env.AutoBreak();
  float span = ab.LineLengthMax - ab.LineLengthMin;
  float t;
  if (fabs_bits(span) > F(0x38d1b717))  // 0.0001
    t = fmin_sse(fmax_sse((len - ab.LineLengthMin) / span, 0.0f), 1.0f);
  else if (len >= ab.LineLengthMin)
    t = ab.LineLengthMin < len ? 1.0f : 0.5f;
  else
    t = 0.0f;
  float breakAngle = (ab.BreakAngleMax - ab.BreakAngleMin) * t + ab.BreakAngleMin;
  s.apexCap = F(0x7149f2ca);  // 1e30
  int result = Len(s.vel) > ab.ToJumpSpeed ? 1 : 2;

  if (s.f3c8 != 0 && s.mode == 1 && !(lineAngle > 60.0f)) {
    float h = env.VolumeHeight();
    s.apexCap = h - 2.5f;
    ReleaseWorld w = env.ReleaseInputs();
    Release r = ComputeRelease(s, env.SwingConfig(), env.ReleaseParams(), w, true, false, true);
    float ty = r.vel.y / r.gravity;
    float apex = (ty * r.vel.y - 0.5f * r.gravity * ty * ty) + env.Position().y;
    if (apex >= h - 3.5f) return result;
  }
  if (s.mode != 3 && (s.f674 == 0 || s.f675 != 0)) {
    if (env.AssistMode())
      breakAngle = fmin_sse(fmax_sse(s.inputFilter, 0.0f), 1.0f) * (ab.ToggleBreakMax - ab.ToggleBreakMin) +
                   ab.ToggleBreakMin;
    if ((!(lineAngle >= breakAngle) && !(0.0f >= s.vel.y) && s.mode != 0) ||
        (!(arc.tilt > ab.PlaneAngleMax) && arc.arc >= 180.0f - breakAngle))
      return result;
  }
  return 0;
}

}  // namespace msm2::state

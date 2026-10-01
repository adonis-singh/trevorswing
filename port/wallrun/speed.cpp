// Wall run speed: setup blend 0x14249a0 and the settle step 0x1423940.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

WallRunSpeedSetup SpeedSetup(const WallRunMove& d, const SpeedConfigs& c) {
  sf up = fmax_sse(sf(d.vel_dir.y), sf(0.0f));
  float stick = Ramp(d.stick_mag, c.run->stick_lo, c.run->stick_hi);
  WallRunSpeedSetup a{}, b{}, out{};
  Lerp14(reinterpret_cast<float*>(&a), reinterpret_cast<const float*>(&c.a->lo),
         reinterpret_cast<const float*>(&c.a->hi), stick);
  Lerp14(reinterpret_cast<float*>(&b), reinterpret_cast<const float*>(&c.b->lo),
         reinterpret_cast<const float*>(&c.b->hi), stick);
  Lerp14(reinterpret_cast<float*>(&out), reinterpret_cast<const float*>(&a), reinterpret_cast<const float*>(&b),
         float(up));
  return out;
}

float Speed(WallRunMove& d, const SpeedConfigs& c, float dt) {
  const WallRunSpeedSetup s = SpeedSetup(d, c);
  if (!d.speed_init) {
    d.speed = float(fmax_sse(sf(s.total_min), sf(d.speed)));
    d.speed_init = 1;
  }
  d.speed_target = float(fmin_sse(sf(s.settle_max), fmax_sse(sf(s.settle_min), sf(d.speed))));
  const WallRunAngleConfig& ac = *c.angle;
  float deg = float(fabs_bits(sf(d.speed_angle) * sf(57.295776f)));
  sf f = Ramp(deg, ac.angle_min, ac.angle_max);
  sf target_scale = (sf(ac.target_scale) - sf(1.0f)) * f + sf(1.0f);
  sf rate_scale = (sf(ac.rate_scale) - sf(1.0f)) * f + sf(1.0f);
  sf target = target_scale * sf(d.speed_target);
  d.speed_target = float(target);
  sf hold = fmax_sse(sf(d.settle_hold) - sf(dt), sf(0.0f));
  d.settle_hold = float(hold);
  sf speed = d.speed;
  // comiss/jb then ucomiss/jne: unordered compares take the settle path.
  bool settle = !(speed >= target) || !(hold < sf(0.0f) || hold > sf(0.0f));
  if (!settle) return float(speed);
  sf t = sf(dt) + sf(d.settle_time);
  d.settle_time = float(t);
  sf rate = s.settle_accel;
  if (speed >= target) {
    sf g = Ramp(float(speed), s.decel_gap_min, s.decel_gap_max);
    sf r = (sf(s.decel_max) - sf(s.decel_min)) * g + sf(s.decel_min);
    if (!(g < sf(1.0f) || g > sf(1.0f))) r = (speed * speed) * (r / (sf(s.decel_gap_max) * sf(s.decel_gap_max)));
    sf h = 0.0f;
    if (fabs_bits(sf(d.settle_ramp)) > sf(0.0001f))
      h = fmin_sse(fmax_sse(t / sf(d.settle_ramp), sf(0.0f)), sf(1.0f));
    else if (t >= sf(0.0f))
      h = sf(0.0f) < t ? sf(1.0f) : sf(0.5f);
    rate = (h * r) * rate_scale;
  }
  d.speed = MoveTowards(float(speed), float(target), float(rate), dt);
  return d.speed;
}

}  // namespace msm2::wallrun

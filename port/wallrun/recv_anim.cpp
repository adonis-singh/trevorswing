// HeroStateWallRunMove 0x1420730: the receiver's animation part. Every product and sum is in the original's
// instruction order.
#include <cmath>

#include "../wallcrawl/util.h"
#include "msm2/wallrun.h"

namespace msm2::wallrun {

namespace {

// ucomiss + je: equal or unordered.
bool Is1e30(float x) { return !std::islessgreater(x, 1e30f); }

}  // namespace

void ReceiverAnim(WallRunRemote& r, WallRunAnimCalls& c) {
  if (!r.anim_started) {
    c.Restart();
    c.SetVar(0xf8d44865, 0.5f);
  }
  const Vec3 v = c.MoverVelocity();
  const float dt = c.StateDt();
  if (sf(r.f1dc) >= sf(-100.0f)) {
    r.speed = r.f1dc;
  } else {
    const sf vx = v.x, vy = v.y, vz = v.z;
    const sf m = fmax_sse(fmax_sse(fabs_bits(vz), fabs_bits(vy)), fabs_bits(vx));
    const sf k = sf(1.0f) / m;
    const sf y = k * vy, z = k * vz, x = k * vx;
    const sf l = sqrt_ss((y * y + x * x) + z * z) * m;
    r.speed = float(sf(0.0f) < m ? l : sf(0.0f));
  }
  const sf cross = sf(r.normal.z) * sf(r.vel_dir.x) - sf(r.vel_dir.z) * sf(r.normal.x);
  const uint8_t side = !(cross > sf(0.0f));
  if (r.anim_started || !r.f1e3) c.SetVarInt(0x5a9c8ddf, side);
  c.SetVarInt(0xd2a5efb7, side);

  const float yaw = wallcrawl::util::Yaw(r.vel_dir, r.normal);
  float c1 = 0.0f, c2 = 0.0f, max_rate = 0.0f, lo = 0.0f, hi = 0.0f;
  const bool vol = c.VolumeSpring(&c1, &c2, &max_rate, &lo, &hi);
  float s = yaw;
  if (!Is1e30(r.spring))
    s = SpringStep(r.spring, yaw, &r.spring_vel, vol ? c1 : -2.0f, vol ? c2 : -12.0f, vol ? max_rate : 360.0f, dt);
  r.spring = s;
  const sf L = vol ? lo : -90.0f, H = vol ? hi : 90.0f;
  const sf span = H - L;
  sf t;
  if (fabs_bits(span) > sf(0.0001f)) {
    t = fmin_sse(fmax_sse((sf(s) - L) / span, sf(0.0f)), sf(1.0f));
  } else if (!(sf(s) >= L)) {
    t = 0.0f;
  } else {
    t = L < sf(s) ? sf(1.0f) : sf(0.5f);
  }
  const bool first = !r.anim_first || r.anim_hash == r.anim_first;
  if (!Is1e30(r.clip_phase) && first) {
    t = fmin_sse(fmax_sse(sf(r.clip_phase), sf(0.0f)), sf(1.0f));
    r.clip_phase = 1e30f;
  }
  c.SetVar(0x4c4ff823, float(t));

  const bool changed = r.anim_hash && (r.anim_cur != r.anim_hash || r.side_cur != r.side_left);
  if (!r.anim_started || changed) {
    if (r.side_cur != r.side_left) {
      c.SetVarInt(0xbcb74ebf, int32_t(r.side_left));
      r.side_cur = r.side_left;
    }
    if (r.anim_cur != r.anim_hash && c.Request(r.anim_hash)) {
      if (r.f1f6) {
        c.Restart();
      } else {
        c.SetInstanceFlag(0xbcb74ebf);
        if (r.f1e3) c.SetInstanceFlag(0x5a9c8ddf);
      }
      r.anim_cur = r.anim_hash;
    }
    if (!r.anim_first) r.anim_first = r.anim_cur;
    r.anim_started = 1;
    c.ClipMessage(side);
  }

  const sf root = c.RootSpeed();
  const sf k = fmin_sse(fmax_sse(sf(r.speed) / root, sf(0.15f)), sf(1.15f));
  float rate = r.rate;
  if (!(sf(r.rate) > sf(0.0f))) rate = r.anim_cur == 0x3397cc6a ? float(k) : 1.0f;
  c.SetRate(rate);
  r.f1e3 = 0;
}

}  // namespace msm2::wallrun

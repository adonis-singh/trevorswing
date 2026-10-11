// The relative anim camera mover's functions (msm2/anim_mover.h), from the disassembly.
#include "msm2/anim_mover.h"

#include <cstring>

namespace msm2::animcam {

namespace {
constexpr float kOne = FloatFromBits(0x3f800000);
constexpr float kQuarter = FloatFromBits(0x3e800000);      // .rdata 0x52f8510
constexpr float kTiny = FloatFromBits(0x38d1b717);         // 0.0001, .rdata 0x52f7dd4
constexpr float kCos45 = FloatFromBits(0x3f34fdf4);        // 0.707, .rdata 0x5311d7c

// vucomiss a, b ; je / jne: equal or unordered.
bool EqOrUnordered(float a, float b) { return a == b || !(a == a) || !(b == b); }

// The inlined normalise of the camera code (0x9a02f0, 0x99d0a0 ...): m = vmaxss(vmaxss(|z|, |y|), |x|); 0 < m ? v * (1/sqrt(((y s)^2 + (x s)^2) + (z s)^2)) with s = 1/m.
// Returns the length (r * m, or 0); the vector stays as it was when !(m > 0).
struct Unit {
  sf x, y, z, len;
};
// kFirst: the components are multiplied by k as `v * k` (0x9a0542), else `k * v` (0x9a0780).
template <bool kFirst> Unit UnitZYX(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(m > sf(0.0f))) return {x, y, z, sf(0.0f)};
  const sf s = sf(kOne) / m;
  const sf ty = y * s, tz = z * s, tx = x * s;
  const sf q = (ty * ty + tx * tx) + tz * tz;
  const sf r = sqrt_ss(q);
  const sf k = sf(kOne) / r;
  if constexpr (kFirst) return {tx * k, ty * k, tz * k, r * m};
  else return {k * tx, k * ty, k * tz, r * m};
}
}  // namespace

// 0x9a02f0 (vtable-less: called by 0x99b7a0 last). The camera's distance A along the hero-to-camera direction n (horizontal part), a speed D from the def's
// LinearStep over A, the speed's rate and the smoothed look velocity at +0x280.
void LookDirection(Mover& m, const uint8_t* def, LookDirEnv& e) {
  auto df = [&](size_t off) { float v; std::memcpy(&v, def + off, 4); return sf(v); };
  if (!e.HeroExists() || !e.Enabled() || def == nullptr) {
    m.at<uint64_t>(0x280) = 0;
    m.at<uint32_t>(0x288) = 0;
    return;
  }
  const Vec3 up = e.HeroUp();
  const bool hasAnim = e.HasAnim();
  const bool hasSync = e.HasSync();
  const Vec3 p = e.DriverPosition();
  const sf cx = m.at<float>(0x198), cy = m.at<float>(0x19c), cz = m.at<float>(0x1a0);
  const sf d0 = cx - sf(p.x), d1 = cy - sf(p.y), d2 = cz - sf(p.z);
  const sf dot = (sf(up.x) * d0 + sf(up.y) * d1) + sf(up.z) * d2;
  const sf v0 = d0 - sf(up.x) * dot, v2 = d2 - sf(up.z) * dot, v1 = d1 - sf(up.y) * dot;
  const Unit n = UnitZYX<true>(v0, v1, v2);  // n.len: the horizontal distance L
  // The collided position's distance along n, clamped at 0 (A) and what is left of L (B).
  const sf proj = ((sf(m.at<float>(0x26c)) - sf(p.y)) * n.y + (sf(m.at<float>(0x268)) - sf(p.x)) * n.x) +
                  (sf(m.at<float>(0x270)) - sf(p.z)) * n.z;
  const sf a = fmax_sse(proj, sf(0.0f));
  sf b = fmax_sse(n.len - a, sf(0.0f));
  const sf vx = m.at<float>(0x274), vy = m.at<float>(0x278), vz = m.at<float>(0x27c);
  sf wx, wy, wz;
  bool zero = EqOrUnordered(vx.v, 0.0f) && EqOrUnordered(vy.v, 0.0f) && EqOrUnordered(vz.v, 0.0f);
  if (!zero) {
    const sf vdot = (vy * sf(up.y) + vx * sf(up.x)) + vz * sf(up.z);
    if (fabs_bits(vdot) > sf(kCos45)) zero = true;
  }
  if (zero) {
    wx = wy = wz = sf(0.0f);
    b = sf(0.0f);
  } else {
    wx = -n.x;
    wy = -n.y;
    wz = -n.z;
    const sf d = (-n.x * vx + vy * -n.y) + vz * -n.z;
    // keep -n when the camera moves against it, or when the def's weight is not positive
    if (d >= sf(0.0f) && df(0x50) > sf(0.0f)) {
      if (df(0x50) >= sf(kOne)) {
        wx = vx;
        wy = vy;
        wz = vz;
      } else {
        const Vec3 s = SlerpDir({float(wx), float(wy), float(wz)}, {float(vx), float(vy), float(vz)}, float(df(0x50)));
        wx = s.x;
        wy = s.y;
        wz = s.z;
      }
    }
  }
  // w without its up component, normalised
  const sf wd = (wx * sf(up.x) + wy * sf(up.y)) + wz * sf(up.z);
  const Unit w = UnitZYX<false>(wx - wd * sf(up.x), wy - wd * sf(up.y), wz - sf(up.z) * wd);
  const float scale = e.GlobalScale();
  const sf dtScaled = scale > 0.0f ? narrow(sd(e.SimDt())) / sf(scale) : sf(0.0f);
  sf c1 = fmin_sse(fmax_sse(df(0x38) - a, sf(0.0f)), b);
  if (hasAnim) {
    if (!hasSync || e.SyncOk()) {
      float ax, az;
      e.AnimVelocity(&ax, &az);
      const sf q = sf(ax) * sf(ax) + sf(az) * sf(az);
      if (q < sf(kQuarter)) c1 = sf(0.0f);
    }
  }
  const sf ls = sf(Ramp(float(a), float(df(0x38)), float(df(0x3c))));
  const sf span = df(0x44) - df(0x40);
  const bool moving = c1 > sf(kTiny);
  sf target = fmin_sse(ls * span + df(0x40), c1 / dtScaled);
  sf ox = w.x, oy = w.y, oz = w.z;
  if (!moving) {
    target = sf(0.0f);
    const Vec3 old = Norm({m.at<float>(0x280), m.at<float>(0x284), m.at<float>(0x288)});
    ox = old.x;
    oy = old.y;
    oz = old.z;
  }
  const sf cur = m.at<float>(0x28c);
  const sf rate = fabs_bits(cur > target ? df(0x4c) : df(0x48));
  const sf nv = MoveTowards(float(cur), float(target), float(rate), float(dtScaled));
  const sf sp = nv * dtScaled;
  m.at<float>(0x28c) = float(nv);
  m.at<float>(0x280) = float(sp * ox);
  m.at<float>(0x284) = float(sp * oy);
  m.at<float>(0x288) = float(oz * sp);
}

}  // namespace msm2::animcam

// HeroStateWallCrawlCornerLocal camera callback 0x13e0010 -> 0x13e0020.
#include "msm2/wallcrawl_corner_camera.h"

#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const float kTurned = F(0x3f7d70a4);    // .rdata 0x5307e38 (0.99)
const float kAlong = F(0x3f4ccccd);     // .rdata 0x530ba68 (0.8)
const float kBehind = F(0xbf000000);    // .rdata 0x53059c4 (-0.5)
const float kStick = F(0x3d23d70a);     // .data 0x99c181c (0.04)
const float kShort = F(0x38d1b717);     // .rdata 0x52f7dd4 (1e-4)
const float kTiny = F(0x26901d7d);      // .rdata 0x52f8500 (1e-15)
const float kOffNeg = F(0x3f59999a);    // .data 0x99c1864 (0.85)
const float kOffPos = F(0x3f400000);    // .data 0x99c185c (0.75)

float Dot(const Vec3& a, const Vec3& b) { return D(a.x, b.x, a.y, b.y, a.z, b.z); }

// 0x144eba0(a, b).
bool Off(const Vec3& a, const Vec3& b) {
  const float d = Dot(a, b);
  return Abs(d) < (0.0f <= d ? kOffPos : kOffNeg);
}

// v without its part along the unit u, k = v.u. Each site orders the operations differently, which decides the
// NaN that survives: `yx` adds the y product first, `uv` multiplies u by v, `ku` multiplies k by u.
Vec3 Flat(const Vec3& v, const Vec3& u, bool yx, bool uv, bool ku) {
  const auto p = [uv](float a, float b) { return uv ? sf(b) * a : sf(a) * b; };
  const sf px = p(v.x, u.x), py = p(v.y, u.y), pz = p(v.z, u.z);
  const sf k = (yx ? py + px : px + py) + pz;
  const auto m = [k, ku](float a) { return ku ? k * a : sf(a) * k; };
  return {float(sf(v.x) - m(u.x)), float(sf(v.y) - m(u.y)), float(sf(v.z) - m(u.z))};
}

Vec3 Neg(const Vec3& v) { return {float(-sf(v.x)), float(-sf(v.y)), float(-sf(v.z))}; }

// The ease of 0x13e0020: 4t^3 below 0.5, its mirror above.
float Ease(float t) {
  if (!(t >= 0.5f)) return float(sf(t) * 4.0f * t * t);
  const sf a = (sf(t) + t) - 2.0f, b = a * t, c = ((sf(t) - 1.0f) + t) - 1.0f, g = b - c;
  return float((b * a - (g + g)) + 1.0f);
}

}  // namespace

void CornerCamera(CornerLocal& d, const CornerShared& s, CornerCameraWorld& w) {
  const bool current = w.CameraCurrent();
  if (!(d.flags & 2)) {
    const Mat4 S = Mul(s.startLocal, s.base.ent), T = Mul(s.targetLocal, s.base.ent);
    const Vec3 up0 = w.CameraUp();
    Vec3 up = {0.0f, 1.0f, 0.0f};
    w.VolumeUp(T, &up);
    if (d.flags & 1) w.InsideMode();
    d.flags &= ~8;
    if (!(Dot(up0, up) >= kTurned)) d.flags |= 8;
    d.camUp = w.CameraForward();
    const Vec3 s1 = V(S.r[1]), t1 = V(T.r[1]), t2 = V(T.r[2]);
    const bool startOff = Off(s1, up0);
    const bool across = Off(t1, up);
    d.flags = uint8_t((d.flags & ~0x10) | (across << 4));
    if (!across) {
      if (!(Abs(Dot(t1, up)) >= kAlong)) {
        d.camFwd = Norm(Flat(Neg(t1), up, true, false, false));
      } else {
        d.camFwd = Norm(Flat(t2, up, true, true, false));
        d.flags |= 0x40;
      }
    } else if (startOff && Dot(s1, Norm(Flat(d.camUp, up0, false, false, true))) > kBehind) {
      d.camFwd = Norm(Flat(t2, up, true, false, true));
      d.flags |= 0x40;
    } else {
      d.camFwd = Norm(Flat(Neg(t1), up, true, false, true));
    }
    if (s.roof) w.RoofMode();
    d.flags |= 2;
  }
  if (w.CameraStick() >= kStick) d.flags |= 4;
  const Mat4 S = Mul(s.startLocal, s.base.ent), T = Mul(s.targetLocal, s.base.ent);
  const float time = w.AnimTime(), len = w.AnimLength();
  const Vec3 sp = V(S.r[3]);
  d.camUp = w.RiderDir(sp, d.camUp);
  d.camFwd = w.RiderDir(sp, d.camFwd);
  const float span = fmin_sse(len, s.end);
  float t;
  if (Abs(span) > kShort)
    t = Sat(float(sf(time) / span));
  else
    t = 0.0f <= time ? (0.0f < time ? 1.0f : 0.5f) : 0.0f;
  const float e = Ease(t);
  float k = e;
  if (d.flags & 1) {
    const Vec3 s1 = V(S.r[1]), tp = V(T.r[3]);
    const sf dx = sf(tp.x) - sp.x, dy = sf(tp.y) - sp.y, dz = sf(tp.z) - sp.z;
    const sf a = (sf(s1.y) * dy + sf(s1.x) * dx) + sf(s1.z) * dz;
    const sf q = (sf(s1.x) * s1.x + sf(s1.y) * s1.y) + sf(s1.z) * s1.z;
    const sf lift = Abs(float(q)) > kTiny ? a / q : sf(0.0f);
    const sf t2 = sf(t) * t;
    k = (d.flags & 0x40) ? float(t2) : e;
    const auto at = [&](sf dv, float sv, float pv) { return float(((dv - sf(sv) * a) * k + pv) + sf(sv) * lift * t2); };
    w.CameraAt({at(dx, s1.x, sp.x), at(dy, s1.y, sp.y), at(dz, s1.z, sp.z)});
  }
  w.PivotUp(Norm(SlerpDir(V(S.r[1]), V(T.r[1]), k)));
  if ((d.flags & 8) || !(d.flags & 0x10) || (!(d.flags & 4) && !current))
    w.Recenter(Norm(SlerpDir(d.camUp, d.camFwd, k)));
}

}  // namespace msm2::wallcrawl

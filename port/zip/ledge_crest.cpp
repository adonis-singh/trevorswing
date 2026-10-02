// HeroStateLedgeCrest processor 0x5445eb0 and driver 0x5446020. RE: docs/re/webzip.md section 1.3.
#include <cfloat>
#include <cmath>
#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/zip_ledge_crest.h"

namespace msm2::zip {
namespace {

// vucomiss + je/jne: equal or unordered.
bool EqUcomi(float a, float b) { return !(a < b) && !(a > b); }

float Rd(const uint8_t* td, int off) {
  float v;
  std::memcpy(&v, td + off, 4);
  return v;
}

Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

}  // namespace

void JumpArcSolve(float T, float H, float dy, float& g, float& v) {
  sf x = 0.0f;
  if (H > 0.0f) x = (sf(dy) / H) * (sf(T) * 0.66f);
  const sf s = sf(H) + dy;
  const sf k = sf(1.0f) / (x + T);
  const sf vs = (s + s) * k;
  v = float(vs);
  g = float(vs * k);
}

Vec3 LedgeCrestEnd(const LedgeCrestProc& p, LedgeCrestWorld& w) {
  const LedgeRef L = w.Ledge(p.ledge_h, p.ledge_t, p.ledge_flag != 0);
  const sf x = sf(0.8f) * L.dir.x + L.point.x;
  const sf y = sf(0.8f) * L.dir.y + L.point.y;
  const sf z = sf(0.8f) * L.dir.z + L.point.z;
  return Pos(BasisFromDirPos({float(x), float(y + p.yoff), float(z)}, p.dir, {0.0f, 1.0f, 0.0f}));
}

float LedgeCrestTimeToEnd(const LedgeCrestProc& p, const Vec3& end, const Vec3& a) {
  const float dy = float(sf(end.y) - a.y);
  if (!(dy >= 0.0f)) return 0.0f;
  const sf b = p.vy;
  if (!(p.vy >= -1.0f)) return 0.0f;
  const sf A = sf(-0.5f) * p.g;
  const sf c = -(sf(dy) + p.yoff);
  if (EqUcomi(float(A), 0.0f)) {
    if (EqUcomi(p.vy, 0.0f)) return FLT_MAX;
    return float((sf(-1.0f) / b) * c);
  }
  const float disc = float(b * b - (A * 4.0f) * c);
  if (!(disc >= 0.0f)) return FLT_MAX;
  if (disc == 0.0f) return float((b * -0.5f) / A);
  const sf s = std::sqrt(fmax_sse(disc, 0.0f));
  const sf q = p.vy < 0.0f ? (b - s) * -0.5f : b * -0.5f - s * 0.5f;
  return fmin_sse(float(q / A), float(c / q));
}

void LedgeCrestProcEnter(LedgeCrestProc& p, const uint8_t (&td)[0x54], const Mat4& hero, LedgeCrestWorld& w) {
  std::memcpy(&p.anim, td + 0x34, 4);
  std::memcpy(p.ledge_h, td + 0x24, 8);
  p.ledge_t = Rd(td, 0x2c);
  p.ledge_flag = td[0x30];
  std::memcpy(&p.dir, td + 0x38, 12);
  p.height = Rd(td, 0x44);
  p.time = Rd(td, 0x48);
  p.speed = Rd(td, 0x4c);
  p.yoff = Rd(td, 0x50);
  p.hero0 = hero;
  p.t_168 = 0.5f;
  p.t_reach = 0.25f;
  p.lines[0] = p.lines[1] = ~0u;
  p.line_start = p.line_stop = 0xff;
  if (w.Clip(p.anim)) {
    float r = w.ClipRange(0x4ca735f3);
    if (!(r >= 0.0f)) r = w.ClipDuration() * 0.5f;
    p.t_168 = r;
    float e = w.ClipRange(0xafea2dde);
    if (!(e >= 0.0f)) e = p.t_168 * 0.5f;
    p.t_reach = e;
  }
  const Vec3 T = LedgeCrestEnd(p, w);
  JumpArcSolve(p.time, p.height, T.y - p.hero0.r[3].y, p.g, p.vy);
  p.time = p.vy / p.g;
  const float t = LedgeCrestTimeToEnd(p, LedgeCrestEnd(p, w), Pos(hero));
  p.rate = p.t_reach / t;
  w.Request(p.anim);
  w.ClipRate(p.rate);
}

Vec3 LedgeCrestMotion(LedgeCrestProc& p, float dt, const Mat4& hero, float mover74, float mover78,
                      LedgeCrestWorld& w) {
  const LedgeRef L = w.Ledge(p.ledge_h, p.ledge_t, p.ledge_flag != 0);
  const Mat4 B = BasisFromDirPos(L.point, L.dir, {0.0f, 1.0f, 0.0f});
  const Vec3 T = LedgeCrestEnd(p, w);
  const Vec3 h = Pos(hero);
  sf dx = sf(T.x) - h.x, dz = sf(T.z) - h.z;
  const float dy = float(sf(T.y) - h.y);
  const float m = fmax_sse(fmax_sse(fabs_bits(float(dz)), 0.0f), fabs_bits(float(dx)));
  if (m > 0.0f) {
    const sf s = sf(1.0f) / m;
    const sf zz = s * dz, xx = s * dx;
    const sf k = sf(1.0f) / sf(std::sqrt(float(zz * zz + xx * xx)));
    dx = k * xx;
    dz = k * zz;
  }
  const sf v0 = p.vy;
  const sf v1 = v0 - sf(dt) * p.g;
  const sf rise = ((v0 + v1) * 0.5f) * dt;
  p.vy = float(v1);
  const Vec4& f = B.r[2];
  const Vec4& o = B.r[3];
  const float sh = float(((sf(h.x) - o.x) * f.x + (sf(h.y) - o.y) * f.y) + (sf(h.z) - o.z) * f.z);
  const float st = float(((sf(T.x) - o.x) * f.x + (sf(T.y) - o.y) * f.y) + (sf(T.z) - o.z) * f.z);
  sf ox = 0.0f, oy = 0.0f, oz = 0.0f;
  if (!(sh >= st) && !(dy >= 0.0f)) {
    const float top = float(sf(o.y) - ((sf(mover78) + mover74) + h.y));
    float r = 1.0f;
    if (top >= 1e-4f) r = Sat(float(rise / top));
    const sf k = fmin_sse(float(sf(fmax_sse(float(sf(st) - sh), 0.0f)) * r), float(sf(dt) * 12.0f));
    ox = k * f.x;
    oy = k * f.y;
    oz = sf(f.z) * k;
  } else if (sh > float(sf(st) + 0.01f)) {
    const float up = float(sf(T.y) - h.y);
    float r = 1.0f;
    if (up >= 1e-4f) r = Sat(float(rise / up));
    const sf k = fmin_sse(float((sf(fmax_sse(float(sf(sh) - st), 0.0f)) * r) * 0.98f), float(sf(dt) * 20.0f));
    ox = k * dx;
    oz = k * dz;
  }
  if (0.0f > p.vy && !EqUcomi(1.0f, p.rate)) {
    w.ClipRate(1.0f);
    p.rate = 1.0f;
  }
  return {float(ox), float(rise + oy), float(oz)};
}

void LedgeCrestLineEvent(LedgeCrestProc& p, uint32_t type, uint8_t hands) {
  if (type == 0xc2b52c3b) p.line_start = hands;
  else if (type == 0x430d2232) p.line_stop = hands;
}

void LedgeCrestLines(LedgeCrestProc& p, LedgeCrestWorld& w, webline::StateLineCalls& c) {
  if (p.lines[0] == ~0u) c.TakeDelayed(&p.lines[0], &p.lines[1]);
  if (p.line_stop != 0xff) {
    c.Release(&p.lines[0]);
    c.Release(&p.lines[1]);
    p.line_stop = 0xff;
  }
  if (p.line_start == 0xff) return;
  const LedgeRef L = w.Ledge(p.ledge_h, p.ledge_t, p.ledge_flag != 0);
  const Vec3 at = Pos(BasisFromDirPos(L.point, L.dir, {0.0f, 1.0f, 0.0f}));
  uint32_t& h = p.line_start == 2 ? p.lines[1] : p.lines[0];
  c.Acquire(&h, 3, p.line_start != 2, 0, 0, 0);
  c.FarPoint(h, at);
  p.line_start = 0xff;
}

void LedgeCrestExitLines(LedgeCrestProc& p, bool toJump, webline::StateLineCalls& c) {
  if (toJump) {
    c.DropTogether(p.lines[0], p.lines[1], 0.5f);
    return;
  }
  c.Release(&p.lines[0]);
  c.Release(&p.lines[1]);
}

void LedgeCrestDrvEnter(LedgeCrestDrv& d, const uint8_t (&td)[0x54]) {
  std::memcpy(&d.dir, td + 0x38, 12);
  d.speed = Rd(td, 0x4c);
  std::memcpy(&d.anim, td + 0x34, 4);
  d.blend = 1.0f;
  d.b170 = 0;
}

bool LedgeCrestCheck(LedgeCrestDrv& d, const LedgeCrestProc& p, const Vec3& hero_pos, LedgeCrestWorld& w,
                     LedgeCrestCheckWorld& cw) {
  const float t = LedgeCrestTimeToEnd(p, LedgeCrestEnd(p, w), hero_pos);
  if (t > 1e-4f && t < 1000.0f) return false;
  const float a = p.vy / p.g;
  d.blend = a + a;
  return cw.RequestJump({abilities::JumpDataDirection(d.dir, {0.0f, 1.0f, 0.0f}), p.vy, d.speed, p.g, d.anim});
}

}  // namespace msm2::zip

#include <cstring>

#include "msm2/landing_predictor.h"

namespace msm2::predict {
namespace {

constexpr size_t kSeg = 0x18c, kDown = 0x1cc, kUp = 0x20c;
constexpr float kFltMax = 3.40282347e+38f;

struct V {
  sf x, y, z;
};
V Load(const Vec3& v) { return {v.x, v.y, v.z}; }
Vec3 Store(const V& v) { return {float(v.x), float(v.y), float(v.z)}; }
sf Dot(const V& a, const V& b) { return (a.x * b.x + a.y * b.y) + a.z * b.z; }
// ucomiss + jne: NaN takes the zero branch.
bool ZeroOrNan(sf x) { return !(x < sf(0.0f) || x > sf(0.0f)); }

// Coll_GetResult on the handle at byte offset `off`; the handle becomes kNoHandle. Offsets past up[15] reach
// into `land` (the release loop after a hit at i = 15 does this).
const Hit* Consume(TrajectoryResult& r, size_t off, PredictEnv& env) {
  uint8_t* p = reinterpret_cast<uint8_t*>(&r) + off;
  uint32_t h;
  std::memcpy(&h, p, 4);
  const Hit* hit = env.Result(h);
  std::memcpy(p, &kNoHandle, 4);
  return hit;
}

void InitFields(TrajectoryResult& r) {
  r.normal.z = 0.0f;
  r.key = 0;
  r.step = 0.1875f;
  r.hit = 0;
  r.land = {0.0f, -1000.0f, 0.0f};
  r.landArc = r.land;
  r.normal.x = 0.0f;
  r.normal.y = 1.0f;
  r.timeToLand = 1000.0f;
  r.clampTime = 1000.0f;
  r.floorUp = -1e30f;
  r.floorT = 1000.0f;
  r.floorGap = 1e30f;
  r.floorGapT = 1000.0f;
  r.ceilUp = 1e30f;
  r.ceilT = 1000.0f;
  r.ceilGap = 1e30f;
  r.ceilGapT = 1000.0f;
  r.f274 = 0.0f;
}

// 0x46bbf0: roots of a t^2 + b t + c, r0 = q / a and r1 = c / q; FLT_MAX for both without a real root.
void Quad(sf& r0, sf& r1, sf a, sf b, sf c) {
  if (ZeroOrNan(a)) {
    if (ZeroOrNan(b)) {
      r0 = r1 = kFltMax;
      return;
    }
    r0 = r1 = (sf(-1.0f) / b) * c;
    return;
  }
  const sf disc = b * b - (a * sf(4.0f)) * c;
  if (!(disc >= sf(0.0f))) {
    r0 = r1 = kFltMax;
    return;
  }
  if (disc == sf(0.0f)) {
    r0 = r1 = (b * sf(-0.5f)) / a;
    return;
  }
  const sf s = sqrt_ss(fmax_sse(disc, sf(0.0f)));
  const sf q = b >= sf(0.0f) ? b * sf(-0.5f) - s * sf(0.5f) : (b - s) * sf(-0.5f);
  r0 = q / a;
  r1 = c / q;
}

// Landing from a hit on the test from -> to.
void SetLanding(TrajectoryResult& r, const Hit& h, const V& from, const V& to, const V& up, sf offset) {
  const V p = Load(h.pos);
  r.land = Store({up.x * offset + p.x, up.y * offset + p.y, up.z * offset + p.z});
  const sf t = h.t;
  r.landArc = Store({(to.x - from.x) * t + from.x, (to.y - from.y) * t + from.y, (to.z - from.z) * t + from.z});
  r.normal = h.normal;
  r.key = h.key;
}

}  // namespace

bool PredictTrajectory(TrajectoryResult& r, const PredictArgs& a, PredictEnv& env) {
  const uint32_t profile = ((a.flags & 1) * 2) | 1;
  const MoverClamp* clamp = env.Clamp();
  const V up = a.up ? Load(*a.up) : V{0.0f, 1.0f, 0.0f};
  InitFields(r);
  const V pos = Load(a.pos), vel = Load(a.vel);
  const sf accel = a.accel, offset = a.offset;
  const sf len2 = (up.x * up.x + up.y * up.y) + up.z * up.z;
  const sf q = Dot(up, vel) / len2;
  const sf k = sf(1e-15f) < fabs_bits(len2) ? q : sf(0.0f);
  const sf vUp = ((up.x * k) * up.x + up.y * (up.y * k)) + up.z * (up.z * k);
  const sf posUp = Dot(up, pos);
  const bool fromArc = (a.flags >> 2) & 1;

  if (clamp && clamp->active) {
    const sf h = posUp - Dot(Load(clamp->point), up);
    sf r0, r1;
    Quad(r0, r1, accel * sf(0.5f), vUp, h);
    const sf m = fmax_sse(r0, r1);
    if (m > sf(0.0f) && !(m >= sf(100.0f))) r.clampTime = float(m);
  }

  uint32_t i = 0;
  const Hit* first = nullptr;
  for (; i < 16; i++) {
    if ((first = Consume(r, kSeg + 4 * i, env))) break;
    const V mid = Load(r.mid[i]);
    const sf t = sf(float(i));
    if (const Hit* h = Consume(r, kDown + 4 * i, env)) {
      const sf s = Dot(up, Load(h->pos));
      if (s > sf(1e-4f) + sf(r.floorUp)) {
        r.floorUp = float(s);
        r.floorT = float(t * sf(r.step));
      }
      const sf e = Dot(up, mid) - s;
      if (!(e + sf(1e-4f) >= sf(r.floorGap))) {
        r.floorGap = float(e);
        r.floorGapT = float(t * sf(r.step));
      }
    }
    const Hit* h = Consume(r, kUp + 4 * i, env);
    if (h && !(h->flags & 0x100) && h->flags != 0) {
      const sf s = Dot(up, Load(h->pos));
      if (!(s + sf(1e-4f) >= sf(r.ceilUp))) {
        r.ceilUp = float(s);
        r.ceilT = float(t * sf(r.step));
      }
      const sf e = s - Dot(up, mid);
      if (!(e + sf(1e-4f) >= sf(r.ceilGap))) {
        r.ceilGap = float(e);
        r.ceilGapT = float(t * sf(r.step));
      }
    }
  }

  if (first) {
    r.hit = 1;
    SetLanding(r, *first, Load(r.arc[i]), Load(r.arc[i + 1]), up, offset);
    sf dh = Dot(up, Load(fromArc ? r.landArc : r.land)) - posUp;
    if (vUp > sf(0.0f) && !ZeroOrNan(accel))
      dh = fmin_sse((vUp * sf(0.4995f)) * (vUp / fabs_bits(accel)), dh);
    bool solve = true;
    const sf ny = Dot(up, Load(r.normal));
    if (!(ny > sf(0.65f)) && !(fabs_bits(ny) >= sf(0.3f)) && !(a.flags & 2)) {
      // Steep hit: ray 50 m down from 0.3 m short of the hit, along the horizontal direction from the hero.
      const V p = Load(first->pos);
      const V d{p.x - pos.x, p.y - pos.y, p.z - pos.z};
      const sf du = Dot(up, d);
      V hz{d.x - up.x * du, d.y - up.y * du, d.z - up.z * du};
      const sf m = fmax_sse(fabs_bits(hz.x), fmax_sse(fabs_bits(hz.z), fabs_bits(hz.y)));
      if (m > sf(0.0f)) {
        const sf rm = sf(1.0f) / m;
        hz = {rm * hz.x, rm * hz.y, rm * hz.z};
        const sf rs = sf(1.0f) / sqrt_ss((hz.x * hz.x + hz.y * hz.y) + hz.z * hz.z);
        hz = {rs * hz.x, rs * hz.y, rs * hz.z};
      }
      const V from{p.x - sf(0.3f) * hz.x, p.y - hz.y * sf(0.3f), p.z - hz.z * sf(0.3f)};
      const V to{from.x - up.x * sf(50.0f), from.y - up.y * sf(50.0f), from.z - up.z * sf(50.0f)};
      if (const Hit* g = env.RayNow(Store(from), Store(to), profile)) {
        if (!(Dot(up, Load(g->normal)) > sf(0.65f))) {
          solve = false;
        } else {
          SetLanding(r, *g, from, to, up, offset);
          dh = Dot(up, Load(fromArc ? r.landArc : r.land)) - posUp;
        }
      }
    }
    if (solve) {
      sf r0, r1;
      Quad(r0, r1, sf(0.5f) * accel, vUp, -dh);
      sf t = sf(0.0f);
      if (r0 >= sf(0.0f) || r1 >= sf(0.0f)) t = fmax_sse(fmax_sse(r1, r0), sf(0.0f));
      r.timeToLand = float(t);
    }
    Consume(r, kDown + 4 * i, env);
    Consume(r, kUp + 4 * i, env);
    for (uint32_t n = 16 - i; n; n--) {
      Consume(r, kSeg + 4 * (i + 1), env);
      Consume(r, kDown + 4 * (i + 1), env);
      Consume(r, kUp + 4 * (i + 1), env);
    }
  }

  if (sf(1e-4f) > vel.y && clamp && clamp->f45f && sf(clamp->f380) > pos.y) {
    r.timeToLand = 0.02f;
    r.floorUp = float(fmax_sse(sf(r.floorUp), sf(clamp->f380)));
    r.floorT = r.floorGap = r.floorGapT = 0.0f;
  }
  if (!r.hit && sf(r.floorUp) > sf(-1e30f)) {
    const sf f = r.floorUp;
    V l = Load(r.land);
    const sf du = Dot(up, l);
    l = {l.x - up.x * du, l.y - up.y * du, l.z - up.z * du};
    r.land = Store({up.x * f + l.x, up.y * f + l.y, up.z * f + l.z});
    r.landArc = r.land;
  }
  std::memset(r.arc, 0, sizeof r.arc);
  if (!(a.flags & 0x10)) IssueTrajectory(r, a, env);
  return r.hit;
}

void IssueTrajectory(TrajectoryResult& r, const PredictArgs& a, PredictEnv& env) {
  const uint32_t profile = ((a.flags & 1) * 2) | 1;
  const V up = a.up ? Load(*a.up) : V{0.0f, 1.0f, 0.0f};
  const V p = Load(a.pos), v = Load(a.vel);
  const sf du = Dot(up, v);
  const V h{v.x - up.x * du, v.y - up.y * du, v.z - up.z * du};
  const sf m = fmax_sse(fabs_bits(h.x), fmax_sse(fabs_bits(h.z), fabs_bits(h.y)));
  const sf rm = sf(1.0f) / m;
  const V hn{h.x * rm, h.y * rm, h.z * rm};
  const sf speedH = sf(0.0f) < m ? m * sqrt_ss((hn.y * hn.y + hn.x * hn.x) + hn.z * hn.z) : sf(0.0f);
  const sf A = sf(a.accel) * sf(0.5f);

  uint32_t count = 0;
  for (uint32_t i = 0; i < 16; i++) {
    const sf step = r.step;
    const sf t0 = sf(float(i)) * step;
    if (t0 > sf(a.maxTime)) break;
    count++;
    const sf t1 = sf(float(i + 1)) * step;
    const sf g0 = (A * t0) * t0;
    const V g0v{up.x * g0, up.y * g0, up.z * g0};
    const V p0{(t0 * v.x + p.x) + g0v.x, (v.y * t0 + p.y) + g0v.y, (v.z * t0 + p.z) + g0v.z};
    const sf g1 = (A * t1) * t1;
    const V g1v{up.x * g1, g1 * up.y, g1 * up.z};
    const V p1{(t1 * v.x + p.x) + g1v.x, (v.y * t1 + p.y) + g1v.y, (v.z * t1 + p.z) + g1v.z};
    const sf tm = t1 + t0;
    const V mid{((tm * v.x + p.x) + ((p.x + g1v.x) + g0v.x)) * sf(0.5f),
                ((tm * v.y) + (g1v.y + g0v.y) + (p.y + p.y)) * sf(0.5f),
                ((tm * v.z) + (g1v.z + g0v.z) + (p.z + p.z)) * sf(0.5f)};
    r.mid[i] = Store(mid);
    const sf rad = (speedH * sf(r.step)) * sf(0.5f);
    r.arc[i] = Store(p0);
    r.arc[i + 1] = Store(p1);
    if (env.CastsAllowed()) {
      r.down[i] = env.Sweep(r.mid[i], Store({mid.x, mid.y - sf(1000.0f), mid.z}), float(rad), kProfileMid);
      r.up[i] = env.Ray(Store({mid.x, mid.y + sf(1.0f), mid.z}), Store({mid.x, mid.y + sf(1000.0f), mid.z}),
                        kProfileMid);
    }
  }
  for (uint32_t k = 0; k < count; k++)
    r.seg[k] = a.radius > 0.0f ? env.Sweep(r.arc[k], r.arc[k + 1], a.radius, profile)
                               : env.Ray(r.arc[k], r.arc[k + 1], profile);
}

void ResetTrajectory(TrajectoryResult& r, bool full) {
  InitFields(r);
  if (!full) return;
  std::memset(r.mid, 0, sizeof r.mid);
  std::memset(r.arc, 0, sizeof r.arc);
  std::memset(r.seg, 0, sizeof r.seg + sizeof r.down + sizeof r.up);
}

}  // namespace msm2::predict

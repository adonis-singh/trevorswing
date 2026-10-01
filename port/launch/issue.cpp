#include <cstring>

#include "msm2/launch_issue.h"
#include "msm2/ledge.h"
#include "msm2/math.h"

namespace msm2::launch {

namespace {

constexpr float k085 = FloatFromBits(0x3f59999a), k1e15 = FloatFromBits(0x26901d7d);
constexpr float k055 = FloatFromBits(0x3f0ccccd), k06 = FloatFromBits(0x3f19999a);
constexpr float k02 = FloatFromBits(0x3e4ccccd), k02b = FloatFromBits(0x3e4cccce);
constexpr float k03 = FloatFromBits(0x3e99999a), k03b = FloatFromBits(0x3e999998);
constexpr float k04 = FloatFromBits(0x3ecccccd), k07 = FloatFromBits(0x3f333333);
constexpr float k3333 = FloatFromBits(0x40555555), k16 = FloatFromBits(0x3fcccccd);
constexpr float k175 = FloatFromBits(0x3fe00000), kNegDeg = FloatFromBits(0xc2652ee0);
constexpr float k004 = FloatFromBits(0x3d23d70a), k12 = FloatFromBits(0x3f99999a);
constexpr float k0286 = FloatFromBits(0x3cea0ea1), k0167 = FloatFromBits(0x3e2aaaab);
constexpr float k066 = FloatFromBits(0x3f28f5c3), k294 = FloatFromBits(0x403c3c3d);
constexpr float km0333 = FloatFromBits(0xbd088889), k015 = FloatFromBits(0x3e19999a);
constexpr float k195 = FloatFromBits(0x3ff9999a), k001 = FloatFromBits(0x3c23d70a);
constexpr float k035 = FloatFromBits(0x3eb33333), k101 = FloatFromBits(0x3f8147ae);
// Tunables in .data (0x99e83a4, 0x99e83a8).
constexpr float kRadius = FloatFromBits(0x3ecccccd), kOriginUp = FloatFromBits(0x3f000000);

sf blend(bool mask, sf a, sf b) { return mask ? a : b; }

}  // namespace

Vec3 SweepOrigin(const TargetingView& v, float k) {
  sf k3 = sf(k) < sf(0.0f) ? sf(kRadius) : sf(k);
  sf up = k3 + kOriginUp;
  sf x = v.Eye.x, y = v.Eye.y, z = v.Eye.z;
  if (!v.F1e3 && !v.F1e4) {
    if (v.F1e1) {
      x = sf(0.25f) * v.Normal.x + x;
      y = (up + y) + sf(0.25f) * v.Normal.y;
      z = sf(0.25f) * v.Normal.z + z;
    } else {
      y = up + y;
    }
  } else {
    sf s = k3 + k02;
    x = s * v.Normal.x + x;
    y = s * v.Normal.y + y;
    z = s * v.Normal.z + z;
  }
  return {x.v, y.v, z.v};
}

Vec3 IssueOrigin(const TargetingView& v) { return SweepOrigin(v, (v.F1e3 || v.F1e4) ? k055 : -1.0f); }

Vec3 StepToward(const Vec3& a, const Vec3& b, uint32_t flags) {
  if ((flags & 2) && !(a.y >= b.y)) return a;
  const sf one = 1.0f, zero = 0.0f;
  sf dx = sf(b.x) - a.x, dy = sf(b.y) - a.y, dz = sf(b.z) - a.z;
  sf adz = fabs_bits(dz), adx = fabs_bits(dx);
  sf nx, ny = zero, nz;
  if (flags & 1) {
    sf m = fmax_sse(fmax_sse(adz, zero), adx);
    if (m > zero) {
      sf inv = one / m;
      sf z = dz * inv, x = dx * inv;
      sf k = one / sqrt_ss(z * z + x * x);
      nx = k * x, nz = k * z;
    } else {
      nx = dx, nz = dz;
    }
  } else {
    sf m = fmax_sse(fmax_sse(fabs_bits(dy), adz), adx);
    if (m > zero) {
      sf inv = one / m;
      sf y = dy * inv, z = dz * inv, x = dx * inv;
      sf k = one / sqrt_ss((y * y + x * x) + z * z);
      nx = k * x, ny = k * y, nz = k * z;
    } else {
      nx = dx, ny = dy, nz = dz;
    }
  }
  sf m = fmax_sse(fmax_sse(fabs_bits(dy), adz), adx);
  sf inv = one / m;
  sf x = dx * inv, y = dy * inv, z = dz * inv;
  sf len = blend(zero < m, sqrt_ss((y * y + x * x) + z * z) * m, zero);
  sf step = fmin_sse(len * k04, sf(kRadius) * k101);
  return {(nx * step + a.x).v, (ny * step + a.y).v, (step * nz + a.z).v};
}

Vec3 AimSample(const Vec3& o, const Vec3& p, float s, float c) {
  const sf one = 1.0f, zero = 0.0f;
  sf dx = sf(p.x) - o.x, dz = sf(p.z) - o.z;
  sf adz = fabs_bits(dz), adx = fabs_bits(dx);
  sf m = fmax_sse(adz, adx);
  sf zq = dz / m, xq = dx / m;
  sf h = blend(zero < m, sqrt_ss(zq * zq + xq * xq) * m, zero);
  sf pitch = sf(Atan2((sf(p.y) - o.y).v, h.v)) * kNegDeg;
  sf ap = fabs_bits(pitch);
  sf w;
  if (!(ap >= sf(45.0f))) {
    sf u = fmin_sse(fmax_sse((ap - sf(20.0f)) * k004, zero), one);
    w = sf(k12) - sqrt_ss(u) * k06;
  } else {
    sf u = fmin_sse(fmax_sse((ap - sf(45.0f)) * k0286, zero), one);
    w = (u * u) * k03b + k06;
  }
  sf k = fmin_sse(fmax_sse(h, sf(c)), w);
  sf nx = dx, nz = dz;
  sf m2 = fmax_sse(fmax_sse(adz, zero), adx);
  if (m2 > zero) {
    sf inv = one / m2;
    sf zz = inv * dz, xx = inv * dx;
    sf kk = one / sqrt_ss(zz * zz + xx * xx);
    nz = kk * zz, nx = kk * xx;
  }
  sf t = fmin_sse(fmax_sse((h - sf(4.0f)) * k0167, zero), one) * s;
  sf ox = nx * k, oz = nz * k;
  sf g;
  if (pitch > zero) {
    g = sf(0.5f) - fmin_sse(fmax_sse((pitch - sf(5.0f)) * k004, zero), one) * k04;
  } else {
    g = (fmin_sse(fmax_sse((ap - sf(10.0f)) * k0286, zero), one) + one) * sf(0.5f);
  }
  sf ax = ox + o.x;
  sf e = fmin_sse(fmax_sse((g - k066) * k294, zero), one);
  sf az = oz + o.z;
  sf x = ((sf(p.x) - ox) - ax) * g + ax;
  sf y = ((sf(p.y) - o.y) * g + o.y) + (one - e) * t;
  sf z = ((sf(p.z) - oz) - az) * g + az;
  return {x.v, y.v, z.v};
}

Vec3 LiftSample(const Vec3& o, const Vec3& p, const Vec3& n, const Vec3& v) {
  const sf one = 1.0f, zero = 0.0f;
  sf dy = sf(p.y) - o.y, dx = sf(p.x) - o.x, dz = sf(p.z) - o.z;
  sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
  sf inv = one / m;
  sf xq = inv * dx, zq = inv * dz;
  sf h = blend(zero < m, sqrt_ss(zq * zq + xq * xq) * m, zero);
  sf pitch = sf(Atan2(dy.v, h.v)) * kNegDeg;
  if (pitch >= sf(-30.0f)) return v;
  sf dot = (sf(v.z) - p.z) * n.z + (sf(v.x) - p.x) * n.x;
  sf u = fmin_sse(fmax_sse((pitch - sf(-30.0f)) * km0333, zero), one);
  sf w = fmax_sse(sf(0.5f) - fabs_bits(dot), zero);
  sf k = blend(zero <= dot, w, -w) * u;
  return {(k * n.x + v.x).v, (k * n.y + v.y).v, (k * n.z + v.z).v};
}

void CustomLaunchPoint(const LaunchShape& s, const Vec3& d, Vec3* q, Vec3* n) {
  const float(&M)[4][4] = s.M;
  sf dot = (sf(M[2][0]) * d.x + sf(M[2][1]) * d.y) + sf(M[2][2]) * d.z;
  *n = dot > sf(0.0f) ? Vec3{M[2][0], M[2][1], M[2][2]}
                      : Vec3{(-sf(M[2][0])).v, (-sf(M[2][1])).v, (-sf(M[2][2])).v};
  sf h = s.Offset54, r = sf(s.Radius58) + k04;
  q->y = ((sf(M[3][1]) - sf(M[1][1]) * h) + r * n->y).v;
  q->z = ((sf(M[3][2]) - sf(M[1][2]) * h) + r * n->z).v;
  q->x = ((sf(M[3][0]) - sf(M[1][0]) * h) + r * n->x).v;
}

void IssueSweepTest(PerchRecord& r, const Vec3& a, const Vec3& b, float radius, bool step, bool required,
                    IssueQueries& q) {
  Vec3 from = step ? StepToward(a, b, 3) : a;
  uint32_t h = q.Sweep(from, b, radius);
  r.Sweeps[r.SweepCount] = h;
  if (required) r.SweepFlags[r.SweepCount] |= 4;
  r.SweepCount++;
}

void IssueDirectTest(PerchRecord& r, const Vec3& p, float radius, IssueQueries& q) {
  sf e = 0.0f;
  if (uint64_t ent = q.Entity(r.Id)) e = q.Component(ent, kClassBendableLine) ? sf(k015) : sf(0.0f);
  sf a5 = sf(radius) + k03;
  Vec3 lo{p.x, (a5 + p.y).v, p.z};
  sf top = fmax_sse((e + k195) - radius, a5 + k001);
  Vec3 hi{p.x, (top + p.y).v, p.z};
  Vec3 from = StepToward(lo, hi, 3);
  r.Sweeps[r.SweepCount] = q.Sweep(from, hi, radius);
  r.SweepCount++;
}

void IssueSandTest(PerchRecord& r, const Vec3& p, IssueQueries& q) {
  Vec3 from{p.x, (sf(p.y) + k035).v, p.z};
  r.Sweeps[r.SweepCount] = q.Ray(from, p);
  r.SweepFlags[r.SweepCount] |= 8;
  r.SweepCount++;
}

void IssueOverTest(PerchRecord& r, const Vec3& o, float h, uint32_t flags, IssueQueries& q) {
  const Vec3 T = r.Target;
  const sf top = sf(h) + T.y;
  const sf dx = sf(T.x) - o.x, dz = sf(T.z) - o.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
  const sf s = sf(1.0f) / m;
  const sf zs = dz * s, xs = dx * s;
  const sf len = sf(0.0f) < m ? sqrt_ss(zs * zs + xs * xs) * m : sf(0.0f);
  const sf back = fmin_sse(len * sf(0.5f), sf(2.0f));
  const sf q2 = dz * dz + dx * dx;
  const sf k = back / sqrt_ss(q2);
  const bool tiny = q2 < sf(1e-15f);
  const Vec3 A{float(sf(T.x) - (tiny ? back : k * dx)), float(top), float(sf(T.z) - (tiny ? sf(0.0f) : k * dz))};
  r.Sweeps[r.SweepCount++] = q.Sweep(StepToward(o, A, flags), A, kRadius);
  r.Sweeps[r.SweepCount++] = q.Sweep(A, {T.x, float(top), T.z}, kRadius);
}

void IssueSweeps(PerchTargeting& t, const TargetingView& v, const Vec3& O, uint32_t frame, IssueQueries& q) {
  const sf one = 1.0f, zero = 0.0f;
  t.IssueFrame = frame;
  t.Target.Selected = 0;
  uint32_t n = t.Count < 8 ? t.Count : 8;
  for (uint32_t k = 0; k < n; k++) {
    PerchRecord& rec = *t.Ranked[k];
    rec.SweepCount = 0;
    if (!rec.Selected) continue;
    const Vec3 p = rec.Target;
    Vec3 P{p.x, (sf(k085) + p.y).v, p.z};
    uint64_t cpl = 0, ign = 0, crawl = 0;
    if (uint64_t ent = q.Entity(rec.Id)) {
      cpl = q.Component(ent, kClassCustomPointLaunch);
      if (cpl) ign = q.CustomLaunchIgnore(cpl);
      crawl = q.Component(ent, kClassLedgePathCylinderCrawl);
    }
    if (rec.Type == 0x10 && crawl) {
      sf dx = sf(v.AltOrigin.x) - p.x, dy = sf(v.AltOrigin.y) - p.y, dz = sf(v.AltOrigin.z) - p.z;
      sf l2 = (dy * dy + dx * dx) + dz * dz;
      sf kq = sf(k085) / sqrt_ss(l2);
      bool small = l2 < sf(k1e15);
      P.x = (blend(small, k085, kq * dx) + p.x).v;
      P.y = (blend(small, zero, kq * dy) + p.y).v;
      P.z = (blend(small, zero, kq * dz) + p.z).v;
    }
    if (!cpl) IssueDirectTest(rec, p, k055, q);
    if (ign) q.Ignore(ign);
    Vec3 A = AimSample(O, P, k02, k06);
    Vec3 B = AimSample(O, P, 0.5f, k06);

    Vec3 C = A, D = B;
    bool far = false;
    {
      sf dz = sf(O.z) - A.z, dy = sf(O.y) - A.y, dx = sf(O.x) - A.x;
      sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
      sf inv = one / m;
      sf z = dz * inv, y = dy * inv, x = dx * inv;
      sf len = blend(zero < m, sqrt_ss((y * y + x * x) + z * z) * m, zero);
      if (len > sf(5.0f)) {
        sf e = fmin_sse(fmax_sse((len - sf(6.0f)) * sf(0.25f), zero), one);
        sf r = e * sf(3.0f) + sf(5.0f);
        sf cx = sf(A.x) - O.x, cy = sf(A.y) - O.y, cz = sf(A.z) - O.z;
        sf l2 = (cy * cy + cx * cx) + cz * cz;
        sf kq = r / sqrt_ss(l2);
        bool small = l2 < sf(k1e15);
        C = {(blend(small, r, kq * cx) + O.x).v, (blend(small, zero, kq * cy) + O.y).v,
             (blend(small, zero, kq * cz) + O.z).v};
        sf ey = sf(B.y) - O.y, ex = sf(B.x) - O.x, ez = sf(B.z) - O.z;
        sf m2 = (ex * ex + ey * ey) + ez * ez;
        sf kd = r / sqrt_ss(m2);
        small = m2 < sf(k1e15);
        D = {(blend(small, r, ex * kd) + O.x).v, (blend(small, zero, ey * kd) + O.y).v,
             (blend(small, zero, ez * kd) + O.z).v};
        far = true;
      }
    }
    if (rec.Kind == 2 || rec.Kind == 3) {
      A = LiftSample(O, P, rec.Normal, A);
      B = LiftSample(O, P, rec.Normal, B);
    }

    Vec3 U = (v.F1e3 && sf(k07) > sf(v.Normal.y)) ? v.Normal : Vec3{0.0f, 1.0f, 0.0f};
    const Vec3 W{0.0f, 1.0f, 0.0f};
    sf s = fmin_sse(fmax_sse((fmin_sse(fmax_sse(fabs_bits(sf(U.y)), zero), one) - k07) * k3333, zero), one);
    sf h = s * k02b + k04;
    Vec3 E{(sf(U.x) * h + O.x).v, (h * U.y + O.y).v, (sf(U.z) * h + O.z).v};
    Vec3 F{(sf(U.x) * k06 + D.x).v, (sf(U.y) * k06 + D.y).v, (sf(U.z) * k06 + D.z).v};
    Vec3 G{((sf(U.x) + W.x) * k03 + B.x).v, ((sf(U.y) + W.y) * k03 + B.y).v, ((sf(U.z) + W.z) * k03 + B.z).v};
    Vec3 H{(sf(W.x) * k03 + P.x).v, (sf(k03) * W.y + P.y).v, (sf(k03) * W.z + P.z).v};

    bool eyeSweep = v.Ground1e8 && !v.F1e3 && !v.F1e4;
    if (eyeSweep) rec.SweepFlags[rec.SweepCount] |= 1;
    IssueSweepTest(rec, O, C, kRadius, true, false, q);
    IssueSweepTest(rec, E, F, kRadius, true, false, q);
    if (eyeSweep) {
      Vec3 X{v.Eye.x, (sf(v.Eye.y) + k16).v, v.Eye.z};
      float s0, s1;
      Vec3 Y = ledge::ClosestOnSegment(X, H, F, nullptr, &s0);
      Vec3 Z = ledge::ClosestOnSegment(C, F, Y, nullptr, &s1);
      IssueSweepTest(rec, X, Z, 0.25f, true, false, q);
    }
    if (far) {
      IssueSweepTest(rec, C, A, kRadius, false, false, q);
      IssueSweepTest(rec, F, G, kRadius, false, false, q);
    }
    IssueSweepTest(rec, A, P, kRadius, false, false, q);
    IssueSweepTest(rec, G, H, kRadius, false, false, q);
    IssueSandTest(rec, rec.Target, q);

    if (cpl && q.CustomLaunchActive(cpl)) {
      uint64_t ce = q.CustomLaunchEntity(cpl);
      const LaunchShape* sh = ce ? q.Shape(ce) : nullptr;
      if (sh && sh->Type == 2) {
        const float(&M)[4][4] = sh->M;
        sf fx = M[2][0], fy = M[2][1], fz = M[2][2];
        sf l2 = (fx * fx + fy * fy) + fz * fz;
        sf tp = ((sf(P.y) - v.Eye.y) * fy + (sf(P.x) - v.Eye.x) * fx) + (sf(P.z) - v.Eye.z) * fz;
        sf sc = blend(sf(k1e15) < fabs_bits(l2), tp / l2, zero);
        Vec3 d{(fx * sc).v, (fy * sc).v, (fz * sc).v};
        Vec3 Q, N;
        CustomLaunchPoint(*sh, d, &Q, &N);
        sf px = M[3][0], py = M[3][1], pz = M[3][2];
        sf ux = M[1][0], uy = M[1][1], uz = M[1][2];
        sf ax = sf(P.x) - px, ay = sf(P.y) - py, az = sf(P.z) - pz;
        sf dd = (uy * ay + ux * ax) + uz * az;
        Vec3 R{(((ax - ux * dd) + px) - sf(N.x) * sf(2.0f)).v, (((ay - uy * dd) + py) - sf(2.0f) * N.y).v,
               (((az - uz * dd) + pz) - sf(2.0f) * N.z).v};
        sf bx = sf(Q.x) - px, by = sf(Q.y) - py, bz = sf(Q.z) - pz;
        sf d2 = (uy * by + ux * bx) + uz * bz;
        Vec3 S{(((bx - ux * d2) + px) + sf(N.x) * sf(4.0f)).v, (((by - uy * d2) + py) + sf(4.0f) * N.y).v,
               (((bz - uz * d2) + pz) + sf(4.0f) * N.z).v};
        IssueSweepTest(rec, R, S, kRadius, false, false, q);
      }
    }

    if (!t.AltBuilder && !cpl && rec.Kind != 4) {
      sf dz = sf(p.z) - O.z, dx = sf(p.x) - O.x;
      sf m = fmax_sse(fmax_sse(fabs_bits(dz), zero), fabs_bits(dx));
      if (m > zero) {
        sf inv = one / m;
        dz = inv * dz, dx = inv * dx;
        sf kk = one / sqrt_ss(dz * dz + dx * dx);
        dx = kk * dx, dz = kk * dz;
      }
      sf y = sf(p.y) + k175;
      Vec3 from{p.x, y.v, p.z};
      Vec3 to{(dx * sf(4.0f) + p.x).v, y.v, (dz * sf(4.0f) + p.z).v};
      rec.AimSweep = q.Sweep(from, to, 0.5f);
    } else {
      rec.AimSweep = 0xffff;
    }
    if (ign) q.Unignore(ign);
  }
}

void UpdateTargetChange(PerchTargeting& t, float dt, ChangeQueries& q) {
  uint32_t last = t.LastTargetId;
  bool found = t.Target.Selected != 0;
  if (found && t.Target.Id == last) {
    t.TargetTime = (sf(dt) + t.TargetTime).v;
  } else {
    t.LastTargetId = found ? t.Target.Id : 0;
    t.TargetTime = 0.0f;
    bool ent = q.Entity(last);
    if (ent) q.Post(0xba97209d, last, t.PriorityPosted, 1);
    bool priority = (t.Target.PathFlags[0] >> 20 & 1) != 0;
    if (found) q.Post(0xe6500e4c, last, uint32_t(priority) | uint32_t(t.Target.Kind == 4) << 8, 2);
    if (ent && t.PriorityPosted) q.Post(0xca101019, t.Target.Id, 0, 0);
    t.PriorityPosted = 0;
    if (found && t.Target.Kind == 4 && priority) {
      uint32_t y;
      std::memcpy(&y, &t.Target.Target.y, 4);
      q.Post(0xbcb32d6a, t.Target.Id, y, 4);
      t.PriorityPosted = 1;
    }
  }
  if (sf(t.BreakTime) > sf(t.TargetTime) && found) {
    t.RangeOuter = t.RangeBreak;
    t.PriorityRangeOuter = t.PriorityRangeBreak;
    t.HorzOuter = t.HorzBreak;
    t.UpOuter = t.UpBreak;
    t.DownInner = t.DownBreak;
  }
}

void SetupTargeting(PerchTargeting& t, const TargetingView& v, float dt, SetupQueries& q) {
  const sf one = 1.0f, zero = 0.0f, d = dt;
  uint64_t cfg = q.Config();
  t.TargetingConfig = cfg;
  t.CommonConfig = cfg + 0x58;
  t.AltBuilder = (v.NoPriorityBonus || v.Ground1e7 || v.Ground1e6) && !t.Lock;
  Vec3 pos = q.ActorPosition();
  uint32_t mode = v.NoPriorityBonus && !t.Lock ? 3 : t.AltBuilder ? 2 : 1;
  const PerchRangeData& r = q.RangeData(pos, mode);
  const PerchAngleData& a = q.AngleData(pos, mode);
  sf scale = fmax_sse(sf(v.OverrideAngle) / a.OverrideAngle, one);
  t.OverrideScale = scale.v;
  t.RangeInner = r.RangeInner, t.RangeOuter = r.RangeOuter, t.RangeBreak = r.RangeBreak;
  t.PriorityRangeInner = r.PriorityRangeInner, t.PriorityRangeOuter = r.PriorityRangeOuter;
  t.PriorityRangeBreak = r.PriorityRangeBreak;
  sf s1 = scale - one;
  t.HorzInner = ((s1 * a.HorzOverride + one) * a.Horz[0]).v;
  t.HorzOuter = ((s1 * a.HorzOverride + one) * a.Horz[1]).v;
  t.HorzBreak = ((s1 * a.HorzOverride + one) * a.Horz[2]).v;
  t.UpInner = (scale * a.Up[0]).v;
  t.UpOuter = (scale * a.Up[1]).v;
  t.UpBreak = (scale * a.Up[2]).v;
  t.DownInner = ((s1 * a.DownOverride + one) * a.Down[0]).v;
  t.DownOuter = ((s1 * a.DownOverride + one) * a.Down[1]).v;
  t.DownBreak = ((s1 * a.DownOverride + one) * a.Down[2]).v;
  t.BreakTime = a.BreakTime;
  t.PriorityFalloffAngle = a.PriorityFalloffAngle;
  t.PriorityFalloffValue = a.PriorityFalloffValue;
  t.OnlyFlag22 = q.OnlyFlag22();
  if (sf(-25.0f) >= sf(q.Velocity().y)) {
    t.UpInner = (sf(t.UpInner) - sf(10.0f)).v;
    t.UpOuter = (sf(t.UpOuter) - sf(10.0f)).v;
  }
  const sf deg = FloatFromBits(0x3c8efa35);
  t.CullRange = (sf(t.PriorityRangeOuter) + sf(3.0f)).v;
  t.CullCosHorz = crt_cosf(((sf(t.HorzInner) + sf(2.0f)) * deg).v);
  t.CullCosVert = crt_cosf(((fmax_sse(t.UpInner, t.DownInner) + sf(2.0f)) * deg).v);

  auto unlock = [&] {
    t.LockReady = 0;
    t.Lock = 0;
    t.LockDelay = -1.0f;
    t.LockF94 = -1.0f;
    t.LockId = 0;
  };
  if ((v.NoGather || t.Lock) && v.LockHold) {
    sf x = t.LockDelay;
    if (x >= zero) {
      if (x > d || !(d >= zero)) {
        t.LockDelay = (x - d).v;
      } else {
        t.LockReady = 1;
        t.LockDelay = -1.0f;
      }
    }
  } else {
    unlock();
  }
  if (t.Lock) {
    sf y = t.LockF94;
    if (y > zero && !(y > d) && d >= zero) {
      unlock();
    } else {
      if (y > zero) t.LockF94 = (y - d).v;
      if (!(q.Entity(t.LockId) && t.Target.Selected && t.LockReady)) unlock();
    }
  }
  q.HunterRange(fmax_sse(fmax_sse(t.PriorityRangeOuter, t.PriorityRangeBreak), fmax_sse(t.RangeBreak, t.RangeOuter)));
}

void MarkupCandidates(PerchTargeting& t, const TargetingView& v, MarkupQueries& q) {
  const sf one = 1.0f, zero = 0.0f;
  PerchRecord r;
  std::memset(&r, 0, sizeof r);
  sf best = FloatFromBits(0x7149f2ca);
  const uint32_t n = q.MarkupCount();
  for (uint32_t i = 0; i < n; i++) {
    const ZipToPerchMarkup& m = q.Markup(i);
    if (!q.OwnerActive(m.Owner) || !m.Enabled) continue;
    const sf minR = fmax_sse(sf(m.MinRange), zero);
    const sf maxR = sf(m.MaxRange) >= zero ? sf(m.MaxRange) : sf(t.RangeOuter);
    const sf ang = sf(m.Angle) >= zero ? sf(m.Angle) * t.OverrideScale : sf(t.HorzOuter);
    const Vec3 p = q.OwnerPosition(m.Owner);

    sf dx = sf(p.x) - v.Eye.x, dy = sf(p.y) - v.Eye.y, dz = sf(p.z) - v.Eye.z;
    sf mx = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
    sf inv = one / mx;
    sf ux = inv * dx, uy = inv * dy, uz = inv * dz;
    sf len = mx * sqrt_ss((ux * ux + uy * uy) + uz * uz);
    sf dist = zero < mx ? len : zero;
    if (!(dist >= minR) || dist > maxR) continue;

    sf ex = sf(p.x) - v.AltOrigin.x, ey = sf(p.y) - v.AltOrigin.y, ez = sf(p.z) - v.AltOrigin.z;
    sf m2 = fmax_sse(fabs_bits(ex), fmax_sse(fabs_bits(ez), fabs_bits(ey)));
    if (m2 > zero) {
      sf i2 = one / m2;
      ez = ez * i2, ey = ey * i2, ex = i2 * ex;
      sf k = one / sqrt_ss((ex * ex + ey * ey) + ez * ez);
      ez = ez * k, ey = ey * k, ex = ex * k;
    }
    const sf deg = sf(AngleBetween(Vec3{ex.v, ey.v, ez.v}, v.Facing)) * FloatFromBits(0x42652ee0);

    sf fx = dx, fy = dy, fz = dz;
    sf m3 = fmax_sse(fabs_bits(fx), fmax_sse(fabs_bits(fz), fabs_bits(fy)));
    if (m3 > zero) {
      sf i3 = one / m3;
      fz = i3 * fz, fy = i3 * fy, fx = i3 * fx;
      sf k = one / sqrt_ss((fx * fx + fy * fy) + fz * fz);
      fz = fz * k, fy = fy * k, fx = fx * k;
    }
    const sf fd = (fy * v.Facing.y + fx * v.Facing.x) + fz * v.Facing.z;
    const bool behind = !(fd >= sf(FloatFromBits(0x3dcccccd)));
    if (deg > ang || behind || deg > best) continue;

    const uint64_t ent = q.Entity(m.EntityId);
    if (!ent) continue;
    const uint64_t comp = q.LedgePath(ent);
    if (!comp) continue;
    best = deg;
    ledge::Entry e;
    std::memcpy(&e, reinterpret_cast<uint8_t*>(&r) + offsetof(PerchRecord, LedgeData), sizeof e);
    q.SetLedge(e, ent, m.T);
    std::memcpy(reinterpret_cast<uint8_t*>(&r) + offsetof(PerchRecord, LedgeData), &e, sizeof e);
    r.Id = q.EntityId(ent);
    r.Segment = 0;
    r.Target = e.point;
    const Mat4 w = q.OwnerWorld(m.Owner);
    const Vec3& l = m.Local;
    r.Adjusted = {((sf(l.x) * w.r[0].x + sf(l.y) * w.r[1].x) + sf(l.z) * w.r[2].x + w.r[3].x).v,
                  ((sf(l.x) * w.r[0].y + sf(l.y) * w.r[1].y) + sf(l.z) * w.r[2].y + w.r[3].y).v,
                  ((sf(l.x) * w.r[0].z + sf(l.y) * w.r[1].z) + sf(l.z) * w.r[2].z + w.r[3].z).v};
    r.Normal = r.Dir = e.point;
    r.Dist = r.Facing = 1.0f;
    r.Type = 2;
    const LedgePathComponent& lp = q.Component(comp);
    r.Kind = lp.Kind;
    r.PathFlags[0] = lp.Flags;
    r.PathFlags[1] = lp.Flags2;
    r.Score = r.BuildScore = FloatFromBits(0x461c4000);
    r.Selected = 1;
    if (m.Priority) {
      r.PathFlags[0] |= 0x40000000u;
      r.PathFlags[1] |= 1u;
    }
    q.Insert(t, r);
  }
}

void ResolveFrame(PerchTargeting& t, uint32_t frame, float dt, bool debugHits, SweepQueries& sq, ChangeQueries& cq) {
  Resolve(t, frame, debugHits, sq);
  UpdateTargetChange(t, dt, cq);
  std::memset(t.Records, 0, sizeof t.Records);
  t.Count = 0;
}

void SetupFrame(PerchTargeting& t, const TargetingView& v, float dt, SetupQueries& sq, MarkupQueries& mq) {
  SetupTargeting(t, v, dt, sq);
  t.Count = 0;
  MarkupCandidates(t, v, mq);
}

void IssueFrame(PerchTargeting& t, const TargetingView& v, const PerchModeSet& set, bool traverseGlobal,
                uint32_t frame, GatherQueries& gq, IssueQueries& iq) {
  const Vec3 origin = IssueOrigin(v);
  Gather(t, v, set, traverseGlobal, gq);
  IssueSweeps(t, v, origin, frame, iq);
}

void PerchTargetingFrame(PerchTargeting& t, const TargetingView& v, const PerchModeSet& set, bool traverseGlobal,
                         uint32_t frame, float dt, bool debugHits, PerchWorld& w) {
  ResolveFrame(t, frame, dt, debugHits, w.Sweep, w.Change);
  SetupFrame(t, v, dt, w.Setup, w.Markup);
  IssueFrame(t, v, set, traverseGlobal, frame, w.Gather, w.Issue);
}

}  // namespace msm2::launch

// Hero::BeamPathFinder 0xf93640 / 0xf935d0 batches and their parts.
#include <cstring>

#include "msm2/state_beam_finder.h"
#include "tse/simd.h"

namespace msm2::state {

namespace {

constexpr float kFar = FloatFromBits(0x7149f2ca);  // 1e30
constexpr float kPi = FloatFromBits(0x40490fdb);
constexpr float kQuarterPi = FloatFromBits(0x3f490fdb);

bool InfNan(float v) { return (__builtin_bit_cast(uint32_t, v) & 0x7f800000u) == 0x7f800000u; }
bool InfNan(const Vec3& v) { return InfNan(v.x) || InfNan(v.y) || InfNan(v.z); }
// vucomiss + je: equal or unordered.
bool Far(float v) { return !(v < kFar) && !(v > kFar); }

// (x, z) normalised as 0xf95670 inlines it: m = max(max(|z|, 0), |x|), then 1/sqrt(z^2 + x^2); unchanged when m is
// not > 0.
void FlatNormZX(sf& x, sf& z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return;
  const sf s = sf(1.0f) / m;
  const sf a = s * z, b = s * x;
  const sf r = sf(1.0f) / sqrt_ss(a * a + b * b);
  x = r * b;
  z = r * a;
}
// The same with m = max(|x|, max(|z|, 0)) and 1/sqrt(x^2 + z^2) (0xf94030 behind).
void FlatNormXZ(sf& x, sf& z) {
  const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), sf(0.0f)));
  if (!(m > sf(0.0f))) return;
  const sf s = sf(1.0f) / m;
  const sf a = s * z, b = s * x;
  const sf r = sf(1.0f) / sqrt_ss(b * b + a * a);
  z = r * a;
  x = r * b;
}
// Robust 3D length, m = max(max(a, b), |x|) with (a, b) given in the caller's order.
sf Len3(sf x, sf y, sf z, sf a, sf b) {
  const sf m = fmax_sse(fmax_sse(a, b), fabs_bits(x));
  const sf s = sf(1.0f) / m;
  const sf l = sqrt_ss((s * y) * (s * y) + (s * x) * (s * x) + (s * z) * (s * z)) * m;
  return sf(0.0f) < m ? l : sf(0.0f);
}
// Horizontal segment length of 0xf937b0: m = max(|dz|, |dx|), sqrt((dz/m)^2 + (dx/m)^2) * m, 0 unless m > 0.
sf FlatLen(sf dx, sf dz) {
  const sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
  const sf s = sf(1.0f) / m;
  const sf a = s * dz, b = s * dx;
  const sf l = sqrt_ss(a * a + b * b) * m;
  return sf(0.0f) < m ? l : sf(0.0f);
}

// One list of 0xf937b0: the horizontal length from the actor through samples 1..3, or at the first blocked
// segment the hit's distance along it.
float ListDistance(const Vec3& origin, const Vec3* pts, const uint8_t* blocked, const Vec3& hit) {
  float acc = kFar;
  for (int i = 0; i < 3; i++) {
    const Vec3 p = i == 0 ? origin : pts[i];
    const Vec3 n = pts[i + 1];
    const bool first = Far(acc);
    if (!blocked[i]) {
      const sf seg = FlatLen(sf(n.x) - p.x, sf(n.z) - p.z);
      acc = float(first ? seg : sf(acc) + seg);
      continue;
    }
    sf dx = sf(n.x) - p.x, dz = sf(n.z) - p.z;
    const sf dy = sf(n.y) - p.y;
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
    if (m > sf(0.0f)) {
      const sf s = sf(1.0f) / m;
      const sf x = s * dx, y = s * dy, z = s * dz;
      const sf r = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
      dx = r * x;
      dz = r * z;
    }
    const sf v = fabs_bits((sf(hit.z) - p.z) * dz + (sf(hit.x) - p.x) * dx);
    return float(first ? v : sf(acc) + v);
  }
  return acc;
}

// A straight sample of 0xf94030: base along the tangent, its height raised to the walked ref's (h above it)
// unless that is not finite.
Vec3 StraightSample(const Vec3& base, sf hy, bool baseFirst) {
  const sf by = base.y;
  sf y = baseFirst ? fmax_sse(by, hy) : fmax_sse(hy, by);
  if (InfNan(float(y))) y = by;
  return {base.x, float(y), base.z};
}

}  // namespace

void BeamFinderInputs(BeamPathFinder& F, BeamFinderEnv& env) {
  F.actor = env.ActorMatrix();
  F.stick = env.Stick(&F.stickMag);
  F.bendBehind = 0.0f;
  F.bendAhead = 0.0f;
  env.AvailableLength(*F.ref, 0, &F.availAhead, &F.bendAhead);
  env.AvailableLength(*F.ref, 1, &F.availBehind, &F.bendBehind);
  F.sideAhead = F.availAhead;
  F.sideBehind = F.availBehind;
  if (const float* r = env.MoverRadius()) F.radius = *r;
  uint8_t f2ad;
  if (!env.MoveLocalByHandle(F.moveLocal, &f2ad)) F.moveLocal = env.ActorMoveLocal();
  if (env.MoveLocalByHandle(F.moveLocal, &f2ad)) {
    F.forward = f2ad >> 5 & 1;
    return;
  }
  const Vec3& T = F.ref->tangent;
  const Vec4& f = F.actor.r[2];
  F.forward = (sf(T.x) * f.x + sf(T.y) * f.y) + sf(T.z) * f.z > sf(0.0f);
}

void BeamFinderActivate(BeamPathFinder& F, const ledge::Entry* ref, BeamFinderEnv& env) {
  F.ref = ref;
  F.entryFound = 0;
  F.active = 1;
  F.entryAligned = 0;
  BeamFinderInputs(F, env);
}

void BeamFinderEntry(BeamPathFinder& F, BeamFinderEnv& env) {
  F.entryAligned = 0;
  F.entryFound = 0;
  ledge::Entry best;
  env.Assign(best, *F.ref);
  sf bestAng = FloatFromBits(0xf149f2ca), bestDist = kFar;
  const ledge::CurveXform* path = env.Path(F.ref->handle);
  if (!path) return;
  const Vec3 O{F.actor.r[3].x, F.actor.r[3].y, F.actor.r[3].z};
  const sf limitNext = F.forward ? sf(100.0f) : sf(0.25f), limitPrev = F.forward ? sf(0.25f) : sf(100.0f);
  const auto along = [&](const Vec3& P, const Vec3& d) {
    return fabs_bits(((sf(P.y) - O.y) * d.y + (sf(P.x) - O.x) * d.x) + (sf(P.z) - O.z) * d.z);
  };
  const auto stickDot = [&](const Vec3& d) {
    return (sf(d.y) * F.stick.y + sf(d.x) * F.stick.x) + sf(d.z) * F.stick.z;
  };

  if (path->curve.ctype == 2) {
    const int32_t n = path->curve.npts;
    const bool closed = path->curve.flags & 1;
    const int32_t segs = closed ? n : n - 1;
    const int32_t i = simd::cvttss_si32(simd::set_ss(float(sf(float(segs)) * F.ref->t)));
    const int32_t j = i < n ? i + 1 : closed ? 0 : segs;
    const Vec3 Pi = env.ControlPoint(*path, i), Pj = env.ControlPoint(*path, j);
    sf sx = sf(Pj.x) - Pi.x, sz = sf(Pj.z) - Pi.z;
    FlatNormZX(sx, sz);
    const Vec3 seg{float(sx), 0.0f, float(sz)};
    const bool A = F.forward ? true : sf(0.25f) > sf(F.sideAhead);
    const bool B = F.forward ? sf(0.25f) > sf(F.sideBehind) : true;
    const bool checkPrev = F.ref->flag ? A : B, checkNext = F.ref->flag ? B : A;
    if (checkNext && (closed || j != segs)) {
      const Vec3 Pk = env.ControlPoint(*path, (j + 1) % n);
      sf nx = sf(Pk.x) - Pj.x, nz = sf(Pk.z) - Pj.z;
      FlatNormZX(nx, nz);
      const Vec3 next{float(nx), 0.0f, float(nz)};
      if (sf(AngleBetween(seg, next)) > sf(kQuarterPi)) {
        const sf s = stickDot(next);
        const sf gx = sf(Pj.x) - Pk.x, gy = sf(Pj.y) - Pk.y, gz = sf(Pj.z) - Pk.z;
        const sf len = Len3(gx, gy, gz, fabs_bits(gz), fabs_bits(gy));
        const sf x = Sat(sf(0.35f) / len) + sf(float(j));
        const float t = env.SegmentParam(*path, float(x));
        const sf d = along(env.PointWorld(*path, t), seg);
        if (s > bestAng && !(d >= limitNext)) {
          best.t = t;
          env.Refresh(best);
          bestAng = s;
          bestDist = d;
        }
      }
    }
    if (checkPrev && (closed || i > 0)) {
      int32_t p = int32_t(uint32_t(i) - 1u);
      if (p < 0) p = closed ? p + n : 0;
      const Vec3 Pp = env.ControlPoint(*path, p);
      sf ex = sf(Pp.x) - Pi.x, ez = sf(Pp.z) - Pi.z;
      const sf ey = sf(Pp.y) - Pi.y;
      const sf lx = ex, lz = ez;
      FlatNormZX(ex, ez);
      const Vec3 prev{float(ex), 0.0f, float(ez)};
      if (sf(AngleBetween(prev, -seg)) > sf(kQuarterPi)) {
        const sf s = stickDot(prev);
        const sf len = Len3(lx, ey, lz, fabs_bits(ey), fabs_bits(lz));
        const sf x = sf(float(i)) - Sat(sf(0.35f) / len);
        const float t = env.SegmentParam(*path, float(x));
        const sf d = along(env.PointWorld(*path, t), seg);
        if (s > bestAng && !(d >= limitPrev)) {
          best.t = t;
          env.Refresh(best);
          bestAng = s;
          bestDist = d;
        }
      }
    }
  }

  const Vec3& T = F.ref->tangent;
  const Vec3 walk = F.forward ? T : -T;
  sf sideX = walk.z, sideZ = -sf(walk.x);
  FlatNormZX(sideX, sideZ);
  const bool toSide = sideX * F.stick.x + sideZ * F.stick.z > sf(0.0f);
  const Vec3 off = toSide ? Vec3{float(sideX * sf(0.35f)), 0.0f, float(sideZ * sf(0.35f))}
                          : Vec3{float(sideX * sf(-0.35f)), -0.0f, float(sideZ * sf(-0.35f))};
  const auto connected = [&](int dir, ledge::Entry& cand, const sf& limit) {
    int32_t outDir = dir;
    if (!env.NextLedge(*F.ref, dir, &cand, &outDir, &F.stick)) return;
    const uint64_t h = cand.handle;
    const ledge::CurveXform* next = env.Path(h);
    if (!next) throw "BeamPathFinder: a connected ledge without a curve";
    const float endT = (dir == 1) == !F.ref->flag ? 0.0f : 1.0f;
    const Vec3 E = env.PointWorld(*path, endT);
    const Vec3 Q = dir == 1 ? Vec3{float(sf(E.x) + off.x), float(sf(off.y) + E.y), float(sf(off.z) + E.z)}
                            : Vec3{float(sf(E.x) + off.x), float(sf(E.y) + off.y), float(sf(off.z) + E.z)};
    float t;
    env.Closest(*next, Q, &t);
    env.Clear(cand);
    env.SetRef(cand, env.EntityHandle(h), t, sf(t) > sf(0.5f));
    if (!(sf(AngleBetween(cand.tangent, walk)) > sf(kQuarterPi))) return;
    const sf s = stickDot(cand.tangent);
    const sf dx = sf(cand.point.x) - O.x, dy = sf(cand.point.y) - O.y, dz = sf(cand.point.z) - O.z;
    const sf d = fabs_bits((dy * walk.y + dx * walk.x) + dz * walk.z);
    if (!(s > bestAng) || d >= limit) return;
    if (fabs_bits(dz * sideZ + dx * sideX) >= sf(0.4f)) return;
    std::memcpy(&best, &cand, sizeof best);
    bestAng = s;
    bestDist = d;
  };
  ledge::Entry cand;
  env.Assign(cand, *F.ref);
  connected(1, cand, limitPrev);
  std::memcpy(&cand, F.ref, sizeof cand);
  connected(0, cand, limitNext);

  if (Far(float(bestDist))) return;
  std::memcpy(&F.entry, &best, sizeof best);
  F.entryFound = 1;
  if (bestAng > sf(FloatFromBits(0x3eaf1d44))) {
    F.entryDist = float(bestDist);
    F.entryAligned = 1;
  }
}

void BeamFinderDistances(BeamPathFinder& F) {
  F.distAhead = F.distBehind = F.distForward = kFar;
  if (!F.ref) return;
  const Vec3 O{F.actor.r[3].x, F.actor.r[3].y, F.actor.r[3].z};
  F.distAhead = ListDistance(O, F.ahead, F.aheadBlocked, F.aheadHit);
  F.distBehind = ListDistance(O, F.behind, F.behindBlocked, F.behindHit);
  if (F.forwardBlocked) {
    const Vec3& T = F.ref->tangent;
    const Vec3& H = F.forwardHit;
    F.distForward = float(fabs_bits(((sf(H.y) - O.y) * T.y + (sf(H.x) - O.x) * T.x) + (sf(H.z) - O.z) * T.z));
  }
  F.sideAhead = float(fmin_sse(fmax_sse(sf(F.distAhead) - F.radius, sf(0.0f)), sf(F.availAhead)));
  F.sideBehind = float(fmin_sse(fmax_sse(sf(F.distBehind) - F.radius, sf(0.0f)), sf(F.availBehind)));
}

void BeamFinderIssue(BeamPathFinder& F, BeamFinderEnv& env) {
  const ledge::Entry& ref = *F.ref;
  const sf tx = ref.tangent.x, ty = ref.tangent.y, tz = ref.tangent.z;
  const sf fy = ty - ty;
  const Vec3 N = Norm({float(tx), float(fy), float(tz)});
  const sf h = sf(F.radius) + 0.4f;
  const Vec3 P = ref.point;
  const sf Py = h + P.y;
  const sf half = sf(F.radius) * 0.5f;
  const Vec3 a0{float(half * tx + P.x), float(half * ty + Py), float(half * tz + P.z)};
  F.ahead[0] = a0;
  const auto along = [&](const Vec3& b, float k) {
    return Vec3{float(tx * k + b.x), float(ty * k + b.y), float(tz * k + b.z)};
  };
  const auto against = [&](const Vec3& b, float k) {
    return Vec3{float(sf(b.x) - tx * k), float(sf(b.y) - ty * k), float(sf(b.z) - tz * k)};
  };
  ledge::Entry e;
  if (!(sf(F.bendAhead) >= sf(4.0f)) && !(sf(F.bendAhead) + 0.1f >= sf(F.availAhead))) {
    env.Assign(e, ref);
    env.MoveRef(e, F.bendAhead, &F.stick, kPi);
    F.ahead[1] = {e.point.x, float(h + e.point.y), e.point.z};
    if (InfNan(F.ahead[1])) F.ahead[1] = along(a0, 2.5f);
    const Vec3 a1 = F.ahead[1];
    env.MoveRef(e, float(fmin_sse(sf(F.availAhead) - F.bendAhead, sf(0.3f))), &F.stick, kPi);
    const Vec3 d = Norm({float(sf(e.point.x) - a1.x), 0.0f, float(sf(e.point.z) - a1.z)});
    const sf L = fmax_sse(sf(5.0f) - F.bendAhead, sf(1.0f));
    F.ahead[2] = {float(sf(d.x) * L + a1.x), float(sf(d.y) * L + a1.y), float(sf(d.z) * L + a1.z)};
    if (InfNan(F.ahead[2])) F.ahead[2] = along(a0, 5.0f);
    const Vec3 a2 = F.ahead[2];
    F.ahead[3] = {float(sf(d.x) * 0.25f + a2.x), float(sf(a2.y) + sf(0.25f) * d.y),
                  float(sf(a2.z) + sf(0.25f) * d.z)};
    if (InfNan(F.ahead[3])) F.ahead[3] = along(a0, 6.0f);
  } else {
    env.Assign(e, ref);
    env.MoveRef(e, 1.0f, &N, kQuarterPi);
    F.ahead[1] = StraightSample({float(tx + a0.x), float(ty + a0.y), float(tz + a0.z)}, h + e.point.y, false);
    env.Assign(e, ref);
    env.MoveRef(e, 2.5f, &N, kQuarterPi);
    F.ahead[2] = StraightSample(along(a0, 2.5f), h + e.point.y, false);
    env.Assign(e, ref);
    env.MoveRef(e, 5.0f, &N, kQuarterPi);
    F.ahead[3] = StraightSample(along(a0, 5.0f), h + e.point.y, true);
  }

  const Vec3 b0{float(sf(P.x) - half * tx), float(Py - half * ty), float(sf(P.z) - half * tz)};
  F.behind[0] = b0;
  if (!(sf(F.bendBehind) >= sf(4.0f)) && !(sf(F.bendBehind) + 0.1f >= sf(F.availBehind))) {
    env.Assign(e, ref);
    env.MoveRef(e, float(-sf(F.bendBehind)), &F.stick, kPi);
    F.behind[1] = {e.point.x, float(h + e.point.y), e.point.z};
    if (InfNan(F.behind[1])) F.behind[1] = against(b0, 2.5f);
    const Vec3 b1 = F.behind[1];
    env.MoveRef(e, float(-fmin_sse(sf(F.availBehind) - F.bendBehind, sf(0.3f))), &F.stick, kPi);
    sf dx = sf(e.point.x) - b1.x, dz = sf(e.point.z) - b1.z;
    FlatNormXZ(dx, dz);
    const sf L = fmax_sse(sf(5.0f) - F.bendBehind, sf(1.0f));
    F.behind[2] = {float(dx * L + b1.x), b1.y, float(sf(b1.z) + dz * L)};
    if (InfNan(F.behind[2])) F.behind[2] = against(b0, 5.0f);
    const Vec3 b2 = F.behind[2];
    F.behind[3] = {float(dx * 0.25f + b2.x), b2.y, float(dz * 0.25f + b2.z)};
    if (InfNan(F.behind[3])) F.behind[3] = against(b0, 6.0f);
  } else {
    const Vec3 negN = -N;
    env.Assign(e, ref);
    env.MoveRef(e, -1.0f, &negN, kQuarterPi);
    F.behind[1] = StraightSample({float(sf(b0.x) - tx), float(sf(b0.y) - ty), float(sf(b0.z) - tz)},
                                 h + e.point.y, false);
    env.Assign(e, ref);
    env.MoveRef(e, -2.5f, &negN, kQuarterPi);
    F.behind[2] = StraightSample(against(b0, 2.5f), h + e.point.y, false);
    env.Assign(e, ref);
    env.MoveRef(e, -5.0f, &negN, kQuarterPi);
    F.behind[3] = StraightSample(against(b0, 5.0f), h + e.point.y, false);
  }

  sf dx = tx, dy = fy, dz = tz;
  const sf m = fmax_sse(fmax_sse(fabs_bits(tz), fabs_bits(fy)), fabs_bits(tx));
  if (m > sf(0.0f)) {
    const sf s = sf(1.0f) / m;
    const sf z = tz * s, y = fy * s, x = tx * s;
    const sf r = sf(1.0f) / sqrt_ss((x * x + y * y) + z * z);
    dz = z * r;
    dy = y * r;
    dx = x * r;
  }
  if (!F.forward) {
    dx = -dx;
    dy = -dy;
    dz = -dz;
  }
  F.forwardFrom = {float(half * dx + P.x), float(half * dy + Py), float(sf(P.z) + half * dz)};
  F.forwardTo = {float(sf(5.0f) * dx + F.forwardFrom.x), float(dy * sf(5.0f) + F.forwardFrom.y),
                 float(sf(5.0f) * dz + F.forwardFrom.z)};
  const float r = float(sf(F.radius) + 0.02f);
  const auto capsules = [&](const Vec3* p, uint32_t* handles) {
    for (int i = 0; i < 3; i++) {
      const Vec3 a{p[i].x, i == 2 ? float(sf(p[i].y) + 1.0f) : float(sf(1.0f) + p[i].y), p[i].z};
      handles[i] = env.Capsule(a, p[i], r, p[i + 1] - p[i]);
    }
  };
  capsules(F.ahead, F.aheadSweep);
  capsules(F.behind, F.behindSweep);
  F.forwardSweep = env.Sweep(F.forwardFrom, F.forwardTo, r);
  F.issued = 1;
}

void BeamFinderHop(BeamPathFinder& F, BeamFinderEnv& env) {
  F.hopFound = 0;
  F.hopClear = 0;
  if (sf(0.01f) > sf(F.stickMag)) return;
  const ledge::Entry& ref = *F.ref;
  const Vec3 W = F.forward ? ref.tangent : -ref.tangent;
  sf wx = W.x, wy = sf(W.y) - W.y, wz = W.z;
  const sf m = fmax_sse(fabs_bits(wx), fmax_sse(fabs_bits(wz), fabs_bits(wy)));
  if (m > sf(0.0f)) {
    const sf s = sf(1.0f) / m;
    const sf z = wz * s, y = wy * s, x = wx * s;
    const sf r = sf(1.0f) / sqrt_ss((x * x + y * y) + z * z);
    wz = z * r;
    wy = y * r;
    wx = x * r;
  }
  const Vec3 P = ref.point;
  sf sx = wz, sz = -wx;
  {
    const sf m2 = fmax_sse(fabs_bits(wz), fmax_sse(fabs_bits(sz), sf(0.0f)));
    if (m2 > sf(0.0f)) {
      const sf s = sf(1.0f) / m2;
      const sf a = sz * s, b = wz * s;
      const sf r = sf(1.0f) / sqrt_ss(b * b + a * a);
      sz = a * r;
      sx = b * r;
    }
  }
  uint32_t n = 0;
  const ledge::Entry* list = env.HunterList(&n);
  const bool stickSide = sx * F.stick.x + sz * F.stick.z > sf(0.0f);
  sf bestScore = FloatFromBits(0x7f7fffff);
  ledge::Entry sel;
  for (uint32_t i = 0; i < n; i++) {
    ledge::Entry c;
    std::memcpy(&c, &list[i], sizeof c);
    if (env.SameEntity(c.handle, ref.handle)) continue;
    sf dx = sf(c.point.x) - P.x, dy = sf(c.point.y) - P.y, dz = sf(c.point.z) - P.z;
    sf ux = dx, uz = dz;
    FlatNormXZ(ux, uz);
    sf along = (dx * wx + dy * wy) + dz * wz;
    sf across = sx * dx + sz * dz;
    if (!(along >= sf(-0.05f))) continue;
    if (fabs_bits(dy) > sf(0.5f)) continue;
    if (fabs_bits(across) > sf(1.25f)) continue;
    if (along > sf(2.5f)) continue;
    if (env.Reaches(ref, c.handle)) continue;
    uint64_t flags;
    if (!env.PathFlags(c.handle, &flags) || !(flags & 0x80) || (flags & 0x10000)) continue;
    if (!(fabs_bits(across) >= sf(0.2f))) {
      const sf o = stickSide ? sf(0.25f) : sf(-0.25f);
      const Vec3 Q{float(o * sx + P.x), float(sf(0.0f) + P.y), float(o * sz + P.z)};
      if (const ledge::CurveXform* path = env.Path(c.handle)) {
        float t = 0.0f;
        const Vec3 C = env.Closest(*path, Q, &t);
        if (!(fabs_bits((sf(C.x) - P.x) * sx + (sf(C.z) - P.z) * sz) >= sf(0.2f))) continue;
        c.t = t;
        env.Refresh(c);
        dx = sf(c.point.x) - P.x;
        dy = sf(c.point.y) - P.y;
        dz = sf(c.point.z) - P.z;
        ux = dx;
        uz = dz;
        FlatNormXZ(ux, uz);
        along = (dx * wx + dy * wy) + dz * wz;
        across = sz * dz + sx * dx;
      }
    }
    const bool tanSide = sf(c.tangent.x) * sx + sf(c.tangent.z) * sz > sf(0.0f);
    const bool acrossPos = across > sf(0.0f);
    const sf vx = acrossPos != tanSide ? -sf(c.tangent.x) : sf(c.tangent.x);
    const sf vz = acrossPos == tanSide ? sf(c.tangent.z) : -sf(c.tangent.z);
    const Vec3 V = Norm({float(vx), 0.0f, float(vz)});
    const sf dist2 = (dy * dy + dx * dx) + dz * dz;
    const sf a12 = (sf(V.x) * F.stick.x + sf(V.y) * F.stick.y) + sf(F.stick.z) * V.z;
    const sf a13 = (sf(F.stick.x) * ux + sf(F.stick.y) * 0.0f) + sf(F.stick.z) * uz;
    const sf a4 = (sf(F.stick.x) * wx + sf(F.stick.y) * wy) + sf(F.stick.z) * wz;
    const sf k = fmax_sse(sf(1.0f) - a12, sf(0.5f));
    const sf score = (k * dist2) * k;
    const sf t = ref.t;
    const bool nearEnd = F.forward ? t > sf(0.95f) : !(t >= sf(0.05f));
    const bool ok = nearEnd || !(fabs_bits(a4) >= sf(0.8f));
    if (!(a12 >= sf(FloatFromBits(0x3eaf1d44))) && !(a13 >= sf(0.8f))) continue;
    if (!ok) continue;
    if (score > bestScore) continue;
    bestScore = score;
    env.Assign(sel, c);
    const sf w = fmax_sse(sf(1.25f) - fabs_bits(across), sf(0.0f));
    if (w > sf(0.0001f)) env.MoveRef(sel, float(tanSide == stickSide ? w : -w), nullptr, kPi);
    if (tanSide != stickSide) {
      sel.flag = sel.flag == 0;
      env.Refresh(sel);
    }
    F.hopHandle = sel.handle;
    F.hopT = sel.t;
    F.hopPoint = sel.point;
    F.hopDist = float(along);
    F.hopFound = 1;
    F.hopClear = 0;
    F.hopPending = 1;
  }
  if (!F.hopFound || !F.hopPending) return;
  const Vec3 A = env.ActorPosition();
  const Vec3 from{A.x, float(sf(1.25f) + A.y), A.z};
  const Vec3 to{F.hopPoint.x, float(sf(1.25f) + F.hopPoint.y), F.hopPoint.z};
  F.hopSweep[0] = env.Sweep(from, to, 0.05f);
  const Vec3 lower{to.x, float(sf(to.y) - 0.5f), to.z}, upper{to.x, float(sf(to.y) + 0.5f), to.z};
  F.hopSweep[1] = env.Sweep(upper, lower, float(sf(F.radius) + 0.1f));
  F.hopPending = 1;
}

void BeamFinderResults(BeamPathFinder& F, BeamFinderEnv& env) {
  F.distAhead = F.distBehind = 5.0f;
  F.forwardBlocked = F.f13d = 0;
  std::memset(F.aheadBlocked, 0, sizeof F.aheadBlocked);
  std::memset(F.behindBlocked, 0, sizeof F.behindBlocked);
  if (!F.issued) return;
  F.issued = 0;
  const auto list = [&](uint32_t* handles, uint8_t* blocked, Vec3& hit) {
    bool any = false;
    for (int i = 0; i < 3; i++) {
      Vec3 p;
      if (env.Take(handles[i], &p) && !any) {
        any = true;
        blocked[i] = 1;
        hit = p;
      }
    }
  };
  list(F.aheadSweep, F.aheadBlocked, F.aheadHit);
  list(F.behindSweep, F.behindBlocked, F.behindHit);
  Vec3 p;
  if (env.Take(F.forwardSweep, &p)) {
    F.forwardBlocked = 1;
    F.forwardHit = p;
  }
}

void BeamFinderResultsPass(BeamPathFinder& F, BeamFinderEnv& env) {
  if (!F.ref) {
    F.active = 0;
  } else {
    bool holds;
    if (env.MacroState(&holds)) F.active = holds;
    if (!F.active)
      F.ref = nullptr;
    else
      BeamFinderInputs(F, env);
  }
  BeamFinderResults(F, env);
  BeamFinderDistances(F);
}

void BeamFinderUpdate(BeamPathFinder& F, BeamFinderEnv& env) {
  if (!F.active) return;
  BeamFinderInputs(F, env);
  BeamFinderEntry(F, env);
  BeamFinderDistances(F);
  BeamFinderIssue(F, env);
  BeamFinderHop(F, env);
}

bool BeamFinderHopTarget(BeamPathFinder& F, ledge::Entry& out, float dist, BeamFinderEnv& env) {
  if (F.hopFound && F.hopPending) {
    Vec3 p;
    const bool a = env.Take(F.hopSweep[0], &p);
    const bool b = env.Take(F.hopSweep[1], &p);
    F.hopClear = !a && !b;
    F.hopPending = 0;
  }
  if (!F.hopFound || !F.hopClear || !(sf(dist) > sf(F.hopDist))) return false;
  env.SetRef(out, F.hopHandle, F.hopT, false);
  return true;
}

const ledge::Entry* BeamFinderAhead(const BeamPathFinder& F, float dist, bool strict) {
  if (!F.entryAligned) {
    if (strict || !F.entryFound) return nullptr;
  } else if (strict) {
    const sf rem = sf(F.forward ? F.distAhead : F.distBehind) - F.entryDist;
    if (!(rem >= sf(0.4f))) return nullptr;
  }
  if (sf(dist) > sf(F.entryDist)) return &F.entry;
  if (strict || !F.entryFound) return nullptr;
  return &F.entry;
}

bool BeamFinderPastEnd(const BeamPathFinder& F) {
  if (F.entryFound) return false;
  if (!(sf(F.forward ? F.distAhead : F.distBehind) > sf(1.0f))) return false;
  return !(sf(1.9f) >= sf(F.distForward));
}

}  // namespace msm2::state

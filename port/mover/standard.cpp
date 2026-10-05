// MoverStandard frame functions (docs/re/mover.md).
#include "msm2/mover.h"
#include "msm2/moving_surface.h"
#include "msm2/stick.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace msm2::mover {

int MovementMode(MoverStandard& m, MoverWorld& w) {
  if (m.flags & 0x1000000) return 2;
  if (m.flags & 4) return 0;
  const GroundRecord& g = m.ground;
  if (!g.sweepValid) return m.mode;
  if (!g.found) return 2;
  const Vec3& ru = m.refUp;
  const sf h = ((sf(m.target.x) - g.point.x) * ru.x + (sf(m.target.y) - g.point.y) * ru.y) +
               (sf(m.target.z) - g.point.z) * ru.z;
  const sf zero(0.0f), one(1.0f);
  const sf inv = sf(m.moveTime) > zero ? one / m.moveTime : zero;
  const Vec3& e = m.publishedUp;
  const sf vx = sf(m.move.x) * inv, vy = sf(m.move.y) * inv, vz = inv * m.move.z;
  const sf q = (sf(e.x) * e.x + sf(e.y) * e.y) + sf(e.z) * e.z;
  const sf num = (vx * e.x + sf(e.y) * vy) + sf(e.z) * vz;
  const sf s = sf(FloatFromBits(0x26901d7d)) < fabs_bits(q) ? num / q : zero;  // 1e-15
  const sf px = sf(e.x) * s, py = sf(e.y) * s, pz = sf(e.z) * s;
  const Vec3& up = m.up;
  sf vu = zero;
  if ((py * up.y + sf(up.x) * px) + pz * up.z > zero) {
    const sf mm = fmax_sse(fabs_bits(px), fmax_sse(fabs_bits(pz), fabs_bits(py)));
    const sf k = one / mm;
    const sf a = k * px, b = k * py, c = k * pz;
    const sf len = sqrt_ss((a * a + b * b) + c * c) * mm;
    vu = zero < mm ? len : zero;
  }
  const bool vertical = (m.flags2 >> 13) & 1;
  // The steepness test below uses the cosine from before this update.
  const float cosLimit = m.slopeCos;
  if (m.maxSlope < m.slopeCached || m.maxSlope > m.slopeCached) {
    m.slopeCached = m.maxSlope;
    m.slopeCos = crt_cosf(m.maxSlope);
  }
  const Vec3& n = m.surfaceNormal;
  const sf su = ((sf(n.y) * up.y + sf(up.x) * n.x) + sf(n.z) * up.z) * m.vyLimit;
  const sf rise = su + vu;
  const sf kRise(FloatFromBits(0x3ba3d70a));  // 0.005
  if (zero > sf(m.contactTime) || (vertical && rise >= kRise)) {
    if (h > sf(FloatFromBits(0x38d1b717)) && h > sf(m.leaveHeight)) return 2;  // 1e-4
    if (vertical && rise > kRise) return 2;
  } else {
    const Vec3& d = m.targetDelta;
    const sf drop = (sf(d.y) * ru.y + sf(ru.x) * d.x) + sf(d.z) * ru.z;
    const sf h2 = drop < sf(FloatFromBits(0xbd4ccccd)) ? h - drop : h;  // -0.05
    if (h2 > sf(m.stepA) || !(h2 >= sf(m.stepB))) return 2;
  }
  const uint16_t mask = w.GroundMask(m.filter);
  const Vec3 gn = Norm(g.normal);
  const sf slope = (sf(gn.y) * ru.y + sf(gn.x) * ru.x) + sf(gn.z) * ru.z;
  const bool skip = m.skipMaterial == int32_t(g.material) && m.skipMaterial != -1;
  return (mask & g.flags) && !(m.flags2 & 0x400000) && slope >= sf(cosLimit) && !skip ? 0 : 1;
}

namespace {

const sf kZero(0.0f), kOne(1.0f), kTiny(FloatFromBits(0x38d1b717));  // 1e-4

void SmoothMoved(MoverStandard& m) {
  m.smoothDelta = {float(sf(m.smoothTarget.x) - m.smoothPrev.x), float(sf(m.smoothTarget.y) - m.smoothPrev.y),
                   float(sf(m.smoothTarget.z) - m.smoothPrev.z)};
  m.smoothPrev = m.smoothTarget;
}

// Airborne: the smoothed target follows the target except along the reference up, and stays above the ground plane.
void AirEase(MoverStandard& m) {
  m.heights[0] = m.heights[1] = 0.0f;
  m.heightIndex = 0;
  const GroundRecord& g = m.ground;
  if ((m.flags2 & 0x40000) && g.found) {
    m.smoothTarget = g.point;
    return;
  }
  const Vec3& ru = m.refUp;
  const Vec3& up = m.up;
  Vec3& a = m.smoothTarget;
  const sf dx = sf(m.target.x) - a.x, dy = sf(m.target.y) - a.y, dz = sf(m.target.z) - a.z;
  const sf t = (sf(ru.y) * dy + sf(ru.x) * dx) + sf(ru.z) * dz;
  const sf nx = (dx - sf(ru.x) * t) + a.x, ny = (dy - sf(ru.y) * t) + a.y, nz = (dz - sf(ru.z) * t) + a.z;
  a = {float(nx), float(ny), float(nz)};
  if (!g.found) return;
  const sf h = ((ny - g.point.y) * up.y + (nx - g.point.x) * up.x) + (nz - g.point.z) * up.z;
  if (!(h >= kZero)) a = {float(nx - sf(up.x) * h), float(ny - sf(up.y) * h), float(nz - sf(up.z) * h)};
}

}  // namespace

void GroundState(MoverStandard& m, MoverWorld& w) {
  const sf dt(w.Dt());
  const int mode = MovementMode(m, w);
  m.flags &= ~0x1000000u;
  const Vec3& up = m.up;
  GroundRecord& g = m.ground;
  // Unstandable contact right after standing, moving into the surface: back to the previous frame's state.
  if (mode == 1 && m.mode == 0 && (m.flags & 0x40007) == 0x40000 && !(m.flags2 & 0xc0)) {
    sf dx = sf(m.target.x) - m.position.x, dy = sf(m.target.y) - m.position.y, dz = sf(m.target.z) - m.position.z;
    const sf mm = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
    sf len = kZero;
    if (mm > kZero) {
      const sf k = kOne / mm;
      const sf ay = k * dy, az = k * dz, ax = k * dx;
      const sf r = sqrt_ss((ay * ay + ax * ax) + az * az);
      const sf inv = kOne / r;
      dx = ax * inv, dy = ay * inv, dz = az * inv;
      len = r * mm;
    }
    if (len > kTiny) {
      const Vec3& n = g.normal;
      const sf t = (sf(up.x) * n.x + sf(up.y) * n.y) + sf(up.z) * n.z;
      const sf d = ((sf(n.x) - t * up.x) * dx + (sf(n.y) - t * up.y) * dy) + (sf(n.z) - t * up.z) * dz;
      if (!(d >= sf(FloatFromBits(0x3c23d70a)))) {  // 0.01
        std::memcpy(reinterpret_cast<uint8_t*>(&m) + 0x158, m.saved, sizeof m.saved);
        m.f1a8 = 0;
        const Vec3& o = m.groundOffset;
        m.target = {float(sf(o.x) + m.target.x), float(sf(o.y) + m.target.y), float(sf(o.z) + m.target.z)};
        Vec3& s = m.smoothTarget;
        s = {float(sf(s.x) + o.x), float(sf(o.y) + s.y), float(sf(s.z) + o.z)};
        g.point = {float(sf(o.x) + g.point.x), float(sf(o.y) + g.point.y), float(sf(g.point.z) + o.z)};
        m.contactTime = float(fmax_sse(sf(m.contactTime), kZero) + dt);
        return;
      }
    }
  }
  if (m.mode == 0) {
    if (mode != 0) w.LeftGround();
  } else if (mode == 0) {
    w.Landed(g.material);
  }
  const int8_t mode8 = int8_t(mode);
  m.mode = mode8;
  if (mode8 == 0) {
    m.contactTime = float(fmax_sse(sf(m.contactTime), kZero) + dt);
  } else {
    const sf ct = fmin_sse(sf(m.contactTime), kZero) - dt;
    m.contactTime = float(ct);
    if (m.f745) m.contactTime = float(fmin_sse(sf(m.f5e4) - sf(FloatFromBits(0x3d4ccccd)), ct));  // 0.05
  }
  if (g.found) {
    const sf h = ((sf(m.target.y) - g.point.y) * up.y + (sf(m.target.x) - g.point.x) * up.x) +
                 (sf(m.target.z) - g.point.z) * up.z;
    m.heightAbove = float(fmax_sse(h, kZero));
  } else if (g.sweepValid) {
    m.heightAbove = m.length;
  }
  if (m.flags & 4) {
    m.smoothTarget = m.target;
    SmoothMoved(m);
  }
  if (!g.sweepValid) return;
  if (mode8 == 1) {
    m.unstandableTime = float(dt + m.unstandableTime);
  } else {
    m.unstandableTime = 0.0f;
    if (mode8 == 2) return AirEase(m);
  }

  // Height of the target above the ground along the reference up, eased out at settleRate.
  const Vec3 r = Norm(m.refUp);
  const sf q = (sf(r.x) * r.x + sf(r.y) * r.y) + sf(r.z) * r.z;
  const sf num = ((sf(g.point.x) - m.target.x) * r.x + (sf(g.point.y) - m.target.y) * r.y) +
                 (sf(g.point.z) - m.target.z) * r.z;
  const sf s = sf(FloatFromBits(0x26901d7d)) < fabs_bits(q) ? num / q : kZero;  // 1e-15
  const sf vz = sf(r.z) * s, vx = sf(r.x) * s, vy = sf(r.y) * s;
  const sf mm = fmax_sse(fabs_bits(vx), fmax_sse(fabs_bits(vz), fabs_bits(vy)));
  const sf ax = vx / mm, ay = vy / mm, az = vz / mm;
  const sf rl = sqrt_ss((ay * ay + ax * ax) + az * az);
  const sf hgt = kZero < mm ? rl * mm : kZero;
  m.heights[m.heightIndex] = float(hgt);
  m.heightIndex = int8_t((m.heightIndex + 1) % 2);
  m.normals[m.normalIndex] = g.normal;
  m.normalIndex = int8_t((m.normalIndex + 1) % 2);
  const sf avg = (sf(m.heights[1]) + m.heights[0]) * sf(0.5f);
  if (!(fabs_bits(avg) >= kTiny)) m.settleRate = 0.25f;

  const Vec3 &p = m.position, &f = m.queued;
  const sf ex = sf(p.x) - f.x, ey = sf(p.y) - f.y, ez = sf(p.z) - f.z;
  const sf em = fmax_sse(fmax_sse(fabs_bits(ez), fabs_bits(ey)), fabs_bits(ex));
  const sf ek = kOne / em;
  const sf by = ek * ey, bz = ek * ez, bx = ek * ex;
  const sf el = sqrt_ss((by * by + bx * bx) + bz * bz) * em;
  sf speed = (kZero < em ? el : kZero) / fmax_sse(dt, sf(FloatFromBits(0x3c23d70a)));  // 0.01
  if (m.flags2 & 0x80000) speed = fmax_sse(speed, sf(10.0f));
  const sf u(Ramp(float(speed), m.speedLo, m.speedHi));
  const sf lerp = (sf(m.rateHi) - m.rateLo) * u + m.rateLo;
  const sf rate0 = u * sf(59.75f) + sf(0.25f);
  const sf wgt = fmin_sse(fmax_sse((avg - sf(FloatFromBits(0x3d8f5c29))) * sf(FloatFromBits(0x4036db6e)), kZero),
                          kOne);  // (avg - 0.07) / 0.35
  const sf goal = sf(crt_powf(float(wgt), FloatFromBits(0x3faccccd))) * (sf(m.rateTop) - lerp) + lerp;  // 1.35
  const sf rate = sf(crt_powf(float(wgt), FloatFromBits(0x3fe66666))) * (sf(50.0f) - rate0) + rate0;  // 1.8
  m.settleRate = MoveTowards(m.settleRate, float(goal), float(rate), float(dt));
  const Vec3& td = m.targetDelta;
  const sf dv = (sf(r.x) * td.x + sf(r.y) * td.y) + sf(r.z) * td.z;
  const float easeRate = dv < sf(FloatFromBits(0xbc23d70a)) ? 250.0f : m.settleRate;  // -0.01
  const sf settle(MoveTowards(float(hgt), 0.0f, easeRate, float(dt)));
  sf mv = hgt - settle;
  const sf cap(m.settleCap);
  if (fabs_bits(cap) > kTiny) {
    const sf d = ((sf(up.y) * cap) * vy + (sf(up.x) * cap) * vx) + (sf(up.z) * cap) * vz;
    if (!(d >= kZero)) mv = mv + fmin_sse(settle, fabs_bits(cap));
  }
  if (m.flags2 & 0x40000c0) {
    m.flags2 &= ~0x4000000u;
    mv = hgt;
  } else if (m.flags2 & 0x20000) {
    const sf dh = ((sf(g.point.y) - m.target.y) * r.y + (sf(g.point.x) - m.target.x) * r.x) +
                  (sf(g.point.z) - m.target.z) * r.z;
    if (dh >= kZero) mv = dh;
  } else if (m.flags2 & 0x10000000) {
    const sf gd = (sf(up.y) * g.point.y + sf(up.x) * g.point.x) + sf(up.z) * g.point.z;
    const sf pd = (sf(up.y) * p.y + sf(up.x) * p.x) + sf(up.z) * p.z;
    if (pd > gd - kTiny) {
      const sf tdot = (sf(up.x) * m.target.x + sf(up.y) * m.target.y) + sf(up.z) * m.target.z;
      if (!(tdot >= gd)) mv = gd - tdot;
    }
  }
  Vec3 dir;
  if (!(fabs_bits(hgt) >= kTiny)) {
    dir = r;
  } else if (mm > kZero) {
    const sf k = kOne / rl;
    dir = {float(k * ax), float(k * ay), float(k * az)};
  } else {
    dir = {float(vx), float(vy), float(vz)};
  }
  m.smoothTarget = {float(sf(dir.x) * mv + m.target.x), float(sf(dir.y) * mv + m.target.y),
                    float(mv * dir.z + m.target.z)};
  SmoothMoved(m);
}

Vec3 Placement(const MoverStandard& m) {
  if (m.constraint || m.follower) std::abort();
  if (m.mode != 2 && !(m.flags2 & 0xc0)) return m.smoothTarget;
  const Vec3& g = m.ground.point;
  const Vec3& t = m.target;
  if (m.flags2 & 0x20000) {
    const Vec3& r = m.refUp;
    if (m.ground.found && ((sf(g.y) - t.y) * r.y + (sf(g.x) - t.x) * r.x) + (sf(g.z) - t.z) * r.z > kZero) return g;
  } else if (m.flags2 & 0x10000000) {
    const Vec3& up = m.up;
    const Vec3& p = m.position;
    if (m.ground.found) {
      const sf gd = (sf(up.y) * g.y + sf(up.x) * g.x) + sf(up.z) * g.z;
      const sf pd = (sf(up.y) * p.y + sf(up.x) * p.x) + sf(up.z) * p.z;
      const sf td = (sf(up.y) * t.y + sf(up.x) * t.x) + sf(up.z) * t.z;
      if (pd > gd - kTiny && !(td >= gd)) return g;
    }
  }
  return t;
}

namespace {

constexpr Quat kIdentity{0.0f, 0.0f, 0.0f, 1.0f};

bool Differs(const Vec3& a, const Vec3& b) {
  return fabs_bits(sf(a.x) - b.x) > kTiny || fabs_bits(sf(a.y) - b.y) > kTiny || fabs_bits(sf(a.z) - b.z) > kTiny;
}

Vec3 Flat(const Vec3& v) {
  const sf mm = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), kZero), fabs_bits(sf(v.x)));
  if (!(mm > kZero)) return {v.x, 0.0f, v.z};
  const sf k = kOne / mm;
  const sf z = k * v.z, x = k * v.x;
  const sf inv = kOne / sqrt_ss(z * z + x * x);
  return {float(inv * x), 0.0f, float(inv * z)};
}

// 0x3512c80(m, a, b): the turn from a to b about world up, identity when either is within 0.995 of vertical.
Quat YawTurn(const Vec3& a, const Vec3& b) {
  const sf lim(FloatFromBits(0x3f7eb852));  // 0.995
  if (fabs_bits(sf(a.y)) > lim || fabs_bits(sf(b.y)) > lim) return kIdentity;
  return QuatFromTo(Flat(a), Flat(b));
}

Vec3 Goal(uint32_t mode, const MoverStandard& m) {
  if (mode == 3) return {0.0f, 1.0f, 0.0f};
  if (mode == 2) return m.refUp;
  return m.surfaceNormal;
}

bool ZeroOrNan(float v) { return !(sf(v) < kZero) && !(sf(v) > kZero); }

}  // namespace

void Orient(MoverStandard& m, MoverWorld& w) {
  m.turn = m.yawTurn = kIdentity;
  if (m.flags2 & 0x1000) return;
  const Mat4 xf = w.ActorXform();
  const Vec3 fwd{xf.r[2].x, xf.r[2].y, xf.r[2].z};
  if (m.upMode != 4) {
    Quat q;
    if (m.upMode <= 1 && w.RiderTurn(m.upMode == 1, &q)) {
      m.refUp = Rotate(m.refUp, q);
      m.surfaceNormal = Rotate(m.surfaceNormal, q);
    }
    const Vec3 g = Goal(m.upMode, m);
    Vec3& r = m.refUp;
    if (Differs(r, g)) {
      sf ang(AngleBetween(r, g));
      const Vec3 axis = !(ang >= sf(FloatFromBits(0x40437a14)))  // 175 deg
                            ? Norm({float(sf(r.y) * g.z - sf(r.z) * g.y), float(sf(r.z) * g.x - sf(r.x) * g.z),
                                    float(sf(r.x) * g.y - sf(r.y) * g.x)})
                            : Norm(fwd);
      const sf dt(w.Dt());
      const bool snap = dt * sf(FloatFromBits(0x3d0efa35)) > ang;  // 2 deg
      if (!snap) ang = sf(AngleSpringStep(0.0f, float(ang), &m.turnVel, m.turnC1, m.turnC2, m.turnMaxRate, float(dt)));
      const sf d = (sf(axis.y) * r.y + sf(axis.x) * r.x) + sf(axis.z) * r.z;
      if (fabs_bits(d) > sf(FloatFromBits(0x3f733333))) {  // 0.95
        m.turn = QuatFromTo(r, g);
        m.yawTurn = YawTurn(r, g);
        r = Norm(g);
      } else {
        const Quat t = AxisAngle(axis, float(ang));
        const Vec3 old = r;
        r = Norm(snap ? g : Rotate(r, t));
        m.turn = t;
        m.yawTurn = YawTurn(old, r);
      }
    }
  }
  if (m.actorMode == 4) return;
  const Vec3 g = Goal(m.actorMode, m);
  if (!Differs({xf.r[1].x, xf.r[1].y, xf.r[1].z}, g)) return;
  if (ZeroOrNan(g.x) && ZeroOrNan(g.y) && ZeroOrNan(g.z)) return;
  w.SetActorRotation(stick::Orthonormalize(BasisFromDirY(g, Norm(fwd))));
}

namespace {

// 0x3511140.
void ShapeMove(MoverStandard& m) {
  m.slopeScale = 1.0f;
  if ((m.flags2 & 0x100) || m.pubMode != 0) return;
  const Vec3& p = m.position;
  Vec3& q = m.queued;
  sf dx = sf(q.x) - p.x, dy = sf(q.y) - p.y, dz = sf(q.z) - p.z;
  bool snap = false;
  if (m.flags & 0x20000000) {
    const sf lim(FloatFromBits(0x3b03126f));  // 0.002
    const Vec3& s = m.snapDelta;
    if (!(fabs_bits((sf(p.x) + s.x) - q.x) > lim) && !(fabs_bits((sf(p.y) + s.y) - q.y) > lim) &&
        !(fabs_bits((sf(p.z) + s.z) - q.z) > lim)) {
      dx = s.x, dy = s.y, dz = s.z;
      snap = true;
    }
  }
  const sf mm = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const sf k = kOne / mm;
  const sf ky = dy * k, kz = dz * k, kx = dx * k;
  const sf len = kZero < mm ? sqrt_ss((ky * ky + kx * kx) + kz * kz) * mm : kZero;
  if (len > kTiny && (m.flags2 & 0x100000)) {
    const sf half(0.5f), twoThirds(FloatFromBits(0x3f2aaaab));
    const Vec3 &n0 = m.normals[0], &n1 = m.normals[1];
    sf nx = (half * n1.x + n0.x) * twoThirds, ny = (half * n1.y + n0.y) * twoThirds,
       nz = (half * n1.z + n0.z) * twoThirds;
    const sf nm = fmax_sse(fmax_sse(fabs_bits(nz), fabs_bits(ny)), fabs_bits(nx));
    if (nm > kZero) {
      const sf kn = kOne / nm;
      const sf z = kn * nz, x = nx * kn, y = ny * kn;
      const sf inv = kOne / sqrt_ss((y * y + x * x) + z * z);
      nx = inv * x, nz = inv * z, ny = inv * y;
    }
    const Vec3& u = m.up;
    const sf nu = (nx * u.x + ny * u.y) + nz * u.z;
    const sf du = (dx * u.x + dy * u.y) + dz * u.z;
    const sf hx = dx - sf(u.x) * du, hy = dy - sf(u.y) * du, hz = dz - sf(u.z) * du;
    if (!(ZeroOrNan(float(hx)) && ZeroOrNan(float(hy)) && ZeroOrNan(float(hz)))) {
      const sf hm = fmax_sse(fmax_sse(fabs_bits(hz), fabs_bits(hy)), fabs_bits(hx));
      const sf kh = kOne / hm;
      const sf y = kh * hy, z = kh * hz, x = kh * hx;
      const sf hl = kZero < hm ? sqrt_ss((y * y + x * x) + z * z) * hm : kZero;
      const sf inv = kOne / hl;
      const sf along = hl * nu;
      const sf sy = (inv * hy) * along, sx = (inv * hx) * along, sz = (inv * hz) * along;
      const sf ry = dy - hy, rx = dx - hx, rz = dz - hz;
      q = {float((sx + p.x) + rx), float((sy + p.y) + ry), float((sz + p.z) + rz)};
      if (snap) m.snapDelta = {float(sx + rx), float(sy + ry), float(sz + rz)};
      dy = sf(q.y) - p.y, dx = sf(q.x) - p.x, dz = sf(q.z) - p.z;
      m.slopeScale = float(inv * along);
    }
  }
  m.settleCap = 0.0f;
  if ((m.flags2 & 0xc0) || !m.ground.sweepValid) return;
  const Vec3& n = m.pubNormal;
  const Vec3& u = m.up;
  const sf t = (sf(n.x) * dx + sf(n.y) * dy) + sf(n.z) * dz;
  const sf e = ((dx - sf(n.x) * t) * u.x + (dy - sf(n.y) * t) * u.y) + (dz - sf(n.z) * t) * u.z;
  const sf c = fmin_sse(fabs_bits(e) * sf(FloatFromBits(0x3eb33333)), sf(FloatFromBits(0x3e19999a)));  // 0.35, 0.15
  const sf s = kZero <= e ? c : -c;
  q = {float(sf(u.x) * s + q.x), float(sf(u.y) * s + q.y), float(sf(u.z) * s + q.z)};
  if (snap) {
    Vec3& d = m.snapDelta;
    d = {float(s * u.x + d.x), float(s * u.y + d.y), float(s * u.z + d.z)};
  }
  m.settleCap = float(s);
}

// 0x38a3d0
Vec3 Normalize(sf x, sf y, sf z) {
  const sf mm = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(mm > kZero)) return {float(x), float(y), float(z)};
  const sf s = kOne / mm;
  y = y * s, z = z * s, x = x * s;
  const sf k = kOne / sqrt_ss((y * y + x * x) + z * z);
  return {float(k * x), float(k * y), float(k * z)};
}

// vf22 0x350f230: the mover's own fall, when no state owns the vertical move (+0x77c 0x30 clear).
void Gravity(MoverStandard& m, MoverWorld& w) {
  if (m.flags2 & 0x30) {
    m.vyLimit = 0.0f;
    return;
  }
  const sf dt(w.Dt());
  sf v(m.vyLimit);
  if (kZero >= sf(m.contactTime)) {
    const sf n = fmax_sse(dt * sf(m.gravity) + v, sf(m.vyMin));
    v = (v + n) * sf(0.5f);
    m.vyLimit = float(n);
  }
  Vec3 dir = m.surfaceNormal;
  if (m.mode == 1 && !(m.flags2 & 0xc0) && !(m.flags & 3)) {
    const Vec3& a = m.pubSurfaceNormal;
    const Vec3& b = m.pubNormal;
    const sf t = (sf(a.x) * b.x + sf(a.y) * b.y) + sf(a.z) * b.z;
    dir = Normalize(sf(a.x) - sf(b.x) * t, sf(a.y) - t * b.y, sf(a.z) - sf(b.z) * t);
    if (!(m.flags2 & 0x200000)) v = fmax_sse(v, sf(-5.0f));
  }
  const sf s = v * dt;
  m.queued = {float(s * dir.x + m.queued.x), float(s * dir.y + m.queued.y), float(s * dir.z + m.queued.z)};
}

}  // namespace

void ClearRecords(MoverStandard& m) {
  std::memset(&m.contactValue, 0, offsetof(MoverStandard, pad1a9) - offsetof(MoverStandard, contactValue));
  m.contact188 = -1;
  m.contactMaterial = 0xffffffff;
  RecordClear(m.ground);
  m.recordC = {};
  m.recordC.material = 0xffffffff;
  m.f2a0 = 0;
  m.f2a4 = 0xffffffff;
  m.validC = 0;
  m.moveQueued = 0;
}

void Submit(MoverStandard& m, MoverWorld& w) {
  if (m.flags2 & 0x80000000u) {
    m.moveQueued = 0;
    return;
  }
  if (!m.active) std::abort();
  if (m.flags2 & 0x1000000) m.target = m.position;
  m.riding = w.RiderStep();
  if (m.flags2 & 4)
    m.flags2 &= ~4u;
  else
    m.up = m.refUp;
  m.publishedUp = m.up;
  m.moveTime = w.Dt();
  m.moveNormal = m.pubSurfaceNormal = m.surfaceNormal;
  m.move = {float(sf(m.queued.x) - m.position.x), float(sf(m.queued.y) - m.position.y),
            float(sf(m.queued.z) - m.position.z)};
  if ((m.flags2 & 0xc000) != 0xc000 && !ZeroOrNan(m.f73c)) std::abort();
  Gravity(m, w);
  ShapeMove(m);
}

void RiderMotion(MoverStandard& m, MoverWorld& w) {
  m.groundOffset = m.groundLift = {0.0f, 0.0f, 0.0f};
  m.flags &= ~0x100u;
  if (!m.riding || (m.flags2 & 0x200)) return;
  const surface::Rider* r = w.Rider();
  if (!r) return;
  const sf zero(0.0f);
  if (m.flags2 & 0x400) {
    m.flags |= 0x100;
  } else {
    const Vec3& d = r->disp;
    m.queued = {float(sf(d.x) + m.queued.x), float(sf(d.y) + m.queued.y), float(sf(d.z) + m.queued.z)};
    m.groundLift = {float(sf(d.x) + zero), float(sf(d.y) + zero), float(sf(d.z) + zero)};
  }
  m.groundOffset = {float(sf(r->rest.x) + zero), float(sf(r->rest.y) + zero), float(sf(r->rest.z) + zero)};
}

void EndMove(MoverStandard& m) {
  if (!(0.0f > m.contactTime) || (m.flags2 & 0x30)) m.vyLimit = 0.0f;
}

void Publish(MoverStandard& m, MoverWorld& w) {
  const Vec3 A = w.ActorPosition();
  const Vec3& up = m.up;
  const Vec3& t = m.target;
  const Vec3& p = m.position;
  const GroundRecord& g = m.ground;
  const sf hGround =
      ((sf(A.y) - g.point.y) * up.y + (sf(A.x) - g.point.x) * up.x) + (sf(A.z) - g.point.z) * up.z;
  const sf q = (sf(up.x) * up.x + sf(up.y) * up.y) + sf(up.z) * up.z;
  const Vec3& c = m.recordC.point;
  const sf num = ((sf(c.y) - t.y) * up.y + (sf(c.x) - t.x) * up.x) + (sf(c.z) - t.z) * up.z;
  const sf s = sf(FloatFromBits(0x26901d7d)) < fabs_bits(q) ? num / q : kZero;  // 1e-15
  const sf px = s * up.x, py = s * up.y, pz = s * up.z;
  const sf mm = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
  const sf k = kOne / mm;
  const sf ax = px * k, ay = py * k, az = pz * k;
  const sf len = sqrt_ss((ay * ay + ax * ax) + az * az) * mm;
  const sf hC = kZero < mm ? len : kZero;
  m.frameMove = {float(sf(t.x) - p.x), float(sf(t.y) - p.y), float(sf(t.z) - p.z)};
  const sf hB = sf(A.y) - m.recordB.point.y;
  m.actorDelta = {float(sf(A.x) - p.x), float(sf(A.y) - p.y), float(sf(A.z) - p.z)};
  if (m.flags & 0x20000000) {
    const Vec3& d = m.snapDelta;
    const sf qx = sf(p.x) + d.x, qy = sf(d.y) + p.y, qz = sf(d.z) + p.z;
    const sf lim(FloatFromBits(0x3b03126f));  // 0.002
    if (!(fabs_bits(qx - A.x) > lim) && !(fabs_bits(qy - A.y) > lim) && !(fabs_bits(qz - A.z) > lim))
      m.actorDelta = d;
    m.flags &= ~0x20000000u;
  }
  m.publishedUp = up;
  m.pubSurfaceNormal = m.surfaceNormal;
  m.pubVyLimit = m.vyLimit;
  const float kNone = FloatFromBits(0x4b18967f);  // 9999999
  m.heightGround = g.found ? float(hGround) : kNone;
  m.heightB = m.validB ? float(hB) : kNone;
  m.heightC = m.validC ? float(hC) : kNone;
  m.pub178 = m.contact178;
  m.pubMode = m.mode;
  m.velocity = w.Velocity();
  if (m.mode == 0) {
    m.standNormal = g.normal;
    m.standPoint = g.point;
  }
  m.pubHasSides = g.hasSides;
  for (int i = 0; i < 8; i++) m.pubSides[i] = g.sides[i];
  m.pubFound = g.found;
  m.pubSteep = 0;
  m.pubNormal = g.normal;
  m.pubPoint = g.point;
  m.pubEntity[0] = g.entity;
  m.pubValue[0] = g.value;
  m.pubMaterial[0] = g.material;
  m.pubPart = g.part;
  m.pubFlags = g.flags;
  const SurfaceRecord* records[2] = {&m.recordB, &m.recordC};
  Vec3* normals[2] = {&m.pubNormalB, &m.pubNormalC};
  Vec3* points[2] = {&m.pubPointB, &m.pubPointC};
  for (int i = 0; i < 2; i++) {
    *normals[i] = records[i]->normal;
    *points[i] = records[i]->point;
    m.pubEntity[1 + i] = records[i]->entity;
    m.pubValue[1 + i] = records[i]->value;
    m.pubMaterial[1 + i] = records[i]->material;
  }
  m.pubEntity[3] = m.contactEntity;
  m.pubValue[3] = m.contactValue;
  m.pubMaterial[3] = m.contactMaterial;
  m.pubMoveTime = m.moveTime;
  m.pubValidB = m.validB;
  m.pubValidC = m.validC;
  m.pub1a8 = m.f1a8;
  m.pub160 = m.contact160;
  m.pub16c = m.contact16c;
  if (g.found) {
    const Vec3& n = g.normal;
    const Vec3& ru = m.refUp;
    const sf steep = (sf(n.y) * ru.y + sf(n.x) * ru.x) + sf(n.z) * ru.z;
    m.pubSteep = !(steep >= sf(m.slopeCos));
  }
  m.frameId = w.FrameId();
}

namespace {

// The 0x7f800000 lane test of 0x3509a00 / 0x3514d60.
bool Finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

Vec3 ActorPos(MoverWorld& w) {
  const Mat4 a = w.ActorXform();
  return {a.r[3].x, a.r[3].y, a.r[3].z};
}

// 0x8a2460: the rows of a times b, in its operand order (row 1 sums its x and z terms the other way round).
Mat3 MulRows(const Mat3& a, const Mat3& b) {
  const Vec3 &b0 = b.r[0], &b1 = b.r[1], &b2 = b.r[2];
  Mat3 o;
  for (int i = 0; i < 3; ++i) {
    const sf x(a.r[i].x), y(a.r[i].y), z(a.r[i].z);
    const sf ox = i == 1 ? sf(b1.x) * y + sf(b0.x) * x : sf(b0.x) * x + sf(b1.x) * y;
    const sf oz = i == 1 ? sf(b1.z) * y + x * b0.z : sf(b0.z) * x + sf(b1.z) * y;
    o.r[i] = {float(ox + z * b2.x), float((sf(b0.y) * x + sf(b1.y) * y) + sf(b2.y) * z),
              float(oz + (i == 0 ? sf(b2.z) * z : z * b2.z))};
  }
  return o;
}

}  // namespace

Quat RiderRotation(const MoverStandard& m, MoverWorld& w) {
  const surface::Rider* r = w.Rider();
  if (!r) return {0.0f, 0.0f, 0.0f, 1.0f};
  Quat q = surface::RiderYaw(*r);
  if (m.upMode <= 1) w.RiderTurn(m.upMode == 1, &q);
  return q;
}

void SetUp(MoverStandard& m, const Vec3& up) {
  m.surfaceNormal = m.refUp = up;
  m.down = {-up.x, -up.y, -up.z};
}

void SetFacing(MoverStandard& m, const Vec3& f) {
  if (!Finite(f)) return;
  if (std::fabs(f.x) <= 0.001f && std::fabs(f.y) <= 0.001f && std::fabs(f.z) <= 0.001f) return;
  m.facing = Normalize(f.x, f.y, f.z);
}

void QueueMove(MoverStandard& m, const Vec3& p) {
  const bool finite = Finite(p);
  m.queued = finite ? p : m.position;
  m.active = finite;
}

void FacingTurn(MoverStandard& m, bool force, MoverWorld& w) {
  if ((m.flags2 & 2) || ((m.flags2 >> 11 & 1) && !force)) return;
  Mat4 a = w.ActorXform();
  Vec3 up{a.r[1].x, a.r[1].y, a.r[1].z};
  if (0.999f < up.y * m.refUp.y + up.x * m.refUp.x + up.z * m.refUp.z) up = m.refUp;
  if (m.riding && !(m.flags2 & 0x200)) {
    // The platform's turn carries the facing and the actor rows the turn starts from (not set on the actor here).
    const Quat q = RiderRotation(m, w);
    m.facing = Rotate(m.facing, q);
    const Mat3 rows{{{a.r[0].x, a.r[0].y, a.r[0].z}, {a.r[1].x, a.r[1].y, a.r[1].z}, {a.r[2].x, a.r[2].y, a.r[2].z}}};
    const Mat3 turned = stick::Orthonormalize(MulRows(QuatToMat(q), rows));
    for (int i = 0; i < 3; ++i) a.r[i] = {turned.r[i].x, turned.r[i].y, turned.r[i].z, a.r[i].w};
  }
  const Vec3& f = m.facing;
  const float k = up.x * f.x + up.y * f.y + up.z * f.z;
  float dx = f.x - up.x * k, dy = f.y - up.y * k;
  const float dz = f.z - up.z * k;
  if (dx == 0.0f && dy == 0.0f && dz == 0.0f) dy = 1.0f;
  const Vec3 d = Normalize(dx, dy, dz);
  const Vec3 r2{a.r[2].x, a.r[2].y, a.r[2].z};
  const float j = r2.x * up.x + r2.y * up.y + r2.z * up.z;
  const Vec3 c = Normalize(r2.x - up.x * j, r2.y - up.y * j, r2.z - up.z * j);
  const float ang = AngleBetween(c, d);
  if ((m.flags2 & 1) || !(ang > FloatFromBits(0x3ba3d70a))) {  // 0.005
    const Mat4 b = BasisFromDirPos({a.r[3].x, a.r[3].y, a.r[3].z}, d, up);
    w.SetActorRotation({{{b.r[0].x, b.r[0].y, b.r[0].z}, {b.r[1].x, b.r[1].y, b.r[1].z}, {b.r[2].x, b.r[2].y, b.r[2].z}}});
    m.facingSpeed = 0.0f;
    m.facingTurned = 0.0f;
    return;
  }
  // The spring turn about up; the side is c x d unless +0x68c is set and the turn is past +0x698, where the side
  // keeps c x +0x68c's sense.
  Vec3 n = Normalize(sf(c.y) * d.z - sf(c.z) * d.y, sf(c.z) * d.x - sf(c.x) * d.z, sf(c.x) * d.y - sf(c.y) * d.x);
  const Vec3& s = m.facingAxis;
  if ((fabs_bits(s.x) > kTiny || fabs_bits(s.y) > kTiny || fabs_bits(s.z) > kTiny) && ang > m.facingAxisMin) {
    const sf side = ((sf(c.y) * s.z - sf(c.z) * s.y) * n.x + (sf(c.z) * s.x - sf(c.x) * s.z) * n.y) +
                    (sf(c.x) * s.y - sf(c.y) * s.x) * n.z;
    if (!(side >= kZero)) n = {-n.x, -n.y, -n.z};
  }
  const sf along = (sf(n.x) * up.x + sf(n.y) * up.y) + sf(n.z) * up.z;
  const sf signedAng = (kZero <= along ? kOne : sf(-1.0f)) * ang;
  const float dt = w.Dt();
  const sf scale = fmin_sse(m.timeScale, 1.0f);
  const float r = AngleSpringStep(0.0f, float(fmin_sse(signedAng, sf(FloatFromBits(0x40470d23)))), &m.facingSpeed,
                                  float(scale * m.facingRates.x), float(scale * m.facingRates.y),
                                  float(scale * m.facingRates.z), dt);  // 3.11
  const Mat3 rows{{{a.r[0].x, a.r[0].y, a.r[0].z}, {a.r[1].x, a.r[1].y, a.r[1].z}, {a.r[2].x, a.r[2].y, a.r[2].z}}};
  w.SetActorRotation(MulRows(rows, QuatToMat(AxisAngle(up, r))));
  m.facingTurned = r;
}

void Move(MoverStandard& m, const Vec3& disp, const Vec3& facing, bool turn, bool snap, MoverWorld& w) {
  if (m.flags2 >> 31) return;
  if (turn) m.flags2 |= 1;
  SetFacing(m, facing);
  const Vec3 p = ActorPos(w);
  m.position = p;
  if (snap) {
    m.snapDelta = disp;
    m.flags |= 0x20000000;
  }
  FacingTurn(m, false, w);
  QueueMove(m, {disp.x + p.x, disp.y + p.y, disp.z + p.z});
}

void Face(MoverStandard& m, const Vec3& facing, bool turn, MoverWorld& w) {
  if (m.flags2 >> 31) return;
  if (turn) m.flags2 |= 1;
  SetFacing(m, facing);
  const Vec3 p = ActorPos(w);
  m.position = p;
  FacingTurn(m, false, w);
  QueueMove(m, p);
}

void Hold(MoverStandard& m, MoverWorld& w) {
  const Vec3 f = m.facing;
  Face(m, f, false, w);
}

void MovePose(MoverStandard& m, const Vec3& disp, const Mat3& rot, MoverWorld& w) {
  if (m.flags2 >> 31) return;
  Mat3 r{{Normalize(rot.r[0].x, rot.r[0].y, rot.r[0].z), Normalize(rot.r[1].x, rot.r[1].y, rot.r[1].z),
          Normalize(rot.r[2].x, rot.r[2].y, rot.r[2].z)}};
  // The platform's turn rotates the rows (not orthonormalized); the facing below still takes rot's row 2.
  if (m.riding && !(m.flags2 & 0x200)) r = MulRows(r, QuatToMat(RiderRotation(m, w)));
  w.SetActorRotation(r);
  m.flags2 |= 2;
  const float ang = AngleBetween(Normalize(m.facing.x, m.facing.y, m.facing.z),
                                 Normalize(rot.r[2].x, rot.r[2].y, rot.r[2].z));
  const float dt = w.Dt();
  m.facingTurned = ang;
  m.facingSpeed = 0.0001f < dt ? ang / dt : 0.0f;
  SetFacing(m, rot.r[2]);
  const Vec3 p = ActorPos(w);
  m.position = p;
  FacingTurn(m, false, w);
  QueueMove(m, {disp.x + p.x, disp.y + p.y, disp.z + p.z});
}

Mat4 Teleport(MoverStandard& m, const Mat4& to, const Mat4& actor, float t, float dt) {
  const Vec3 p{to.r[3].x, to.r[3].y, to.r[3].z};
  const Vec3 d = 0.0001f <= t ? Vec3{p.x - actor.r[3].x, p.y - actor.r[3].y, p.z - actor.r[3].z} : Vec3{0, 0, 0};
  m.active = 0;
  m.position = m.queued = m.target = m.smoothTarget = p;
  m.targetDelta = m.pub178 = {0, 0, 0};
  m.actorDelta = m.frameMove = d;
  m.pubMoveTime = t < 0.0001f ? dt : t;
  if (!(m.pubKeep & 1)) m.pubFound = 0;
  if (!(m.pubKeep & 2)) m.pubValidB = 0;
  if (!(m.pubKeep & 4)) m.pub1a8 = 0;
  if (!(m.pubKeep & 8)) m.pubValidC = 0;
  m.riding = 0;
  const Mat4 a{{Normalize4(to.r[0]), Normalize4(to.r[1]), Normalize4(to.r[2]), to.r[3]}};
  m.smoothPrev = p;
  m.smoothDelta = {0, 0, 0};
  SetFacing(m, {to.r[2].x, to.r[2].y, to.r[2].z});
  m.f745 = 1;
  return a;
}

Vec3 FloorClamp(MoverStandard& m, float actorY, const Vec3& r, bool ceiling, float ceilMargin) {
  sf floor = sf(-1e30f);
  if (ceiling && m.pubValidB) floor = fmax_sse(sf(m.pubPointB.y) - fmin_sse(sf(ceilMargin), sf(1.0f)), floor);
  if (m.pubFound) floor = fmax_sse(sf(m.pubPoint.y), floor);
  const sf y = actorY;
  Vec3 out = r;
  uint32_t f = m.flags2;
  if (y >= floor && !(y + sf(r.y) >= floor)) {
    out.y = float(floor - y);
    m.flags2 = (f & ~0x80u) | 0x10000000u;
    return out;
  }
  bool up;
  if (y > floor) {
    up = true;
  } else if (sf(0.0f) > sf(r.y)) {
    out.y = 0.0f;
    up = false;
  } else {
    up = y >= floor || sf(0.0f) >= sf(r.y);
  }
  f = up ? f | 0x80u : f & ~0x80u;
  m.flags2 = f & ~0x10000000u;
  return out;
}

}  // namespace msm2::mover


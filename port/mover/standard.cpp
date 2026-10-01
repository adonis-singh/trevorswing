// MoverStandard frame functions (docs/re/mover.md).
#include "msm2/mover.h"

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

  const Vec3 &p = m.position, &f = m.fixedGround;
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

}  // namespace msm2::mover

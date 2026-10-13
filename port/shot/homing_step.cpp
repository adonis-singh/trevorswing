// HomingShotMotion::vf53 0x3624b50 (msm2/shot_motion.h), from the disassembly (Ghidra's decompile was not used): every float operation in the
// asm's operand order (sf), unordered compares as the instructions give them (jb / jae / ja / jbe after vcomiss).
#include "msm2/shot_motion.h"

namespace msm2::shot {

namespace {
constexpr float kEps = FloatFromBits(0x38d1b717);    // 0x52f7dd4: 1e-4
constexpr float kTiny = FloatFromBits(0x26901d7d);   // 0x52f8500: 1e-15
constexpr float kDeg = FloatFromBits(0x42652ee0);    // 0x530c2a0: 180 / pi
constexpr float kMinAngle = FloatFromBits(0x3a83126f);  // 0x52fcc00: 0.001
const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980 (set at startup)

// 0x3624f34 / 0x3625006 / 0x36252ea: the velocity pointing at the target at the current speed. kd: the multiplication is k*d (true) or d*k.
void AimStraight(HomingMotion& m, sf dx, sf dy, sf dz, sf speed, bool kFirst) {
  const sf q = (dy * dy + dx * dx) + dz * dz;
  const sf k = speed / sqrt_ss(q);
  const bool tiny = q < sf(kTiny);
  const sf y = kFirst ? k * dy : dy * k;
  const sf z = kFirst ? k * dz : dz * k;
  const sf x = kFirst ? k * dx : dx * k;
  m.velocity.x = float(tiny ? speed : x);
  m.velocity.y = float(tiny ? sf(0.0f) : y);
  m.velocity.z = float(tiny ? sf(0.0f) : z);
}
}  // namespace

void HomingStep(HomingMotion& m, float dtf, HomingEnv& env) {
  const sf dt = dtf;
  Vec3 target = {0.0f, 0.0f, 0.0f};
  if (m.initial != 0) {
    m.targetPoint = m.initialTarget;
    target = m.initialTarget;
  } else {
    const uint64_t actor = env.LookupTarget();
    if (!actor) {
      if (m.f152 == 0) {
        env.SelfRelease();
      } else if (const uint64_t owner = env.LookupOwner()) {
        if (env.SelfStamp() != env.OwnerStamp(owner)) env.SetSelfStamp(env.OwnerStamp(owner));
      }
      m.targetPoint = target;
      return;
    }
    // cmp word [actor + 0x18], [self + 0x18]; jbe: unsigned
    if (env.ActorOrder(actor) > env.SelfOrder()) env.SetSelfStamp(env.ActorStamp(actor));
    const Mat4* mat = env.ActorMatrix(actor);
    if (!mat) mat = &kIdentity;
    const sf oy = m.localOffset.y, ox = m.localOffset.x, oz = m.localOffset.z;
    const Vec4& r0 = mat->r[0];
    const Vec4& r1 = mat->r[1];
    const Vec4& r2 = mat->r[2];
    const Vec4& r3 = mat->r[3];
    target.x = float(((sf(r1.x) * oy + sf(r0.x) * ox) + sf(r2.x) * oz) + sf(r3.x));
    target.y = float(((sf(r1.y) * oy + sf(r0.y) * ox) + sf(r2.y) * oz) + sf(r3.y));
    target.z = float(((sf(r1.z) * oy + sf(r0.z) * ox) + sf(r2.z) * oz) + sf(r3.z));
    env.AdjustTarget(&target, actor);
    // vcomiss 0, f394; ja: a negative limit skips the off-camera test, an unordered one does not
    if (!(sf(0.0f) > sf(m.offCameraLimit)) && m.brokenOff == 0) {
      bool reset = true;
      if (const uint64_t comp = env.CameraComponent(actor)) {
        if (const uint64_t frustum = env.CameraFrustum(comp)) {
          if (!env.InFrustum(frustum)) {
            m.offCameraTime = float(fmax_sse(sf(m.offCameraTime), sf(0.0f)) + dt);
            reset = false;
          }
        }
      }
      if (reset) m.offCameraTime = -1.0f;
    }
    m.targetPoint = target;
  }

  // 0x3624dd5
  const uint64_t shot = env.LookupShot();
  const Vec3 pos = env.ShotPosition(shot);
  const sf vx = m.velocity.x, vy = m.velocity.y, vz = m.velocity.z;
  const sf m1 = fmax_sse(fmax_sse(fabs_bits(vz), fabs_bits(vy)), fabs_bits(vx));
  const sf s1 = sf(1.0f) / m1;
  const sf zs = s1 * vz, xs = s1 * vx, ys = s1 * vy;
  const sf speedRaw = sqrt_ss((ys * ys + xs * xs) + zs * zs) * m1;
  const sf speed = sf(0.0f) < m1 ? speedRaw : sf(0.0f);

  const sf dx = sf(target.x) - sf(pos.x), dz = sf(target.z) - sf(pos.z), dy = sf(target.y) - sf(pos.y);
  const sf m2 = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const sf ny = dy / m2, nz = dz / m2, nx = dx / m2;
  const sf l = sqrt_ss((nx * nx + ny * ny) + nz * nz);
  const sf distRaw = m2 * l;
  const sf dist = sf(0.0f) < m2 ? distRaw : sf(0.0f);
  if (!(dist >= sf(kEps))) return;  // jb: smaller than 1e-4 or unordered

  sf limitSlot;  // [rsp + 0x30], read at the angle test
  sf ramp;       // xmm5
  if (m.mustHit != 0) {
    const sf reach = speed * dt;
    if (!(dist >= reach)) {  // jae: an unordered pair falls into the snap
      AimStraight(m, dx, dy, dz, speed, true);
      m.initial = 0;
      m.autoHit = 1;
      return;
    }
    if (m.snapped != 0) {
      AimStraight(m, dx, dy, dz, speed, false);
      return;
    }
  }
  // 0x3625085
  ramp = sf(0.0f);
  if (m.scaleRange != 0) ramp = sf(1.0f) - Ramp(float(dist), 4.0f, 10.0f);
  const sf b358 = m.breakoffAngle, b37c = m.turnRate;
  const sf wide = fmax_sse(b358, sf(360.0f)) - b358;
  const sf fast = fmax_sse(b37c, sf(110.0f)) - b37c;
  const sf turn = wide * ramp + b358;
  limitSlot = fast * ramp + b37c;
  sf distRamp;
  if (sf(m.distFull) >= sf(kEps)) distRamp = sf(1.0f) - Ramp(float(dist), m.distFull, m.distStart);
  else distRamp = sf(0.0f);
  if (m.cubic != 0) distRamp = (distRamp * distRamp) * distRamp;
  sf timeRamp;
  if (sf(m.timeFull) >= sf(kEps)) timeRamp = Ramp(m.flightTime, m.timeStart, m.timeFull);
  else timeRamp = sf(0.0f);
  const sf t = fmax_sse(timeRamp, distRamp);
  const sf rate = turn * (((sf(m.speedScale) - sf(1.0f)) * t) + sf(1.0f));
  if (m.counterGravity != 0) {
    const Vec3 g = env.Travel();
    const sf x = sf(m.velocity.x) - (dt * sf(g.x)) * t;
    const sf y2 = dt * sf(g.y);
    m.velocity.x = float(x);
    const sf y = sf(m.velocity.y) - y2 * t;
    const sf z2 = dt * sf(g.z);
    m.velocity.y = float(y);
    m.velocity.z = float(sf(m.velocity.z) - z2 * t);
  }
  const Vec3 cur = Norm(m.velocity);
  Vec3 dir;
  if (m2 > sf(0.0f)) {  // jbe on vcomiss m2, 0
    const sf k = sf(1.0f) / l;
    dir = {float(k * nx), float(k * ny), float(k * nz)};
  } else {
    dir = {float(dx), float(dy), float(dz)};
  }
  const sf angle = sf(AngleBetween(cur, dir)) * sf(kDeg);
  bool off;
  if (m.brokenOff != 0) off = true;
  else if (!(sf(m.offCameraLimit) >= sf(0.0f))) off = false;      // jb
  else off = !(sf(m.offCameraLimit) > sf(m.offCameraTime));        // jbe
  m.brokenOff = off ? 1 : 0;
  if (angle > limitSlot || off) {
    m.snapped = 1;
    if (m.mustHit == 0) {
      m.targetHandle[0] = 0;
      m.targetHandle[1] = 0;
      m.initial = 0;
      return;
    }
    const sf q = (dy * dy + dx * dx) + dz * dz;
    const sf k = speed / sqrt_ss(q);
    const bool tiny = q < sf(kTiny);
    const sf y = k * dy, z = k * dz, x = k * dx;
    m.velocity.x = float(tiny ? speed : x);
    m.velocity.y = float(tiny ? sf(0.0f) : y);
    m.velocity.z = float(tiny ? sf(0.0f) : z);
    return;
  }
  sf frac = sf(1.0f);
  if (angle >= sf(kMinAngle)) frac = fmin_sse(rate * dt, angle) / angle;
  const Vec3 out = SlerpDir(cur, dir, float(frac));
  m.velocity.x = float(speed * sf(out.x));
  m.velocity.y = float(speed * sf(out.y));
  m.velocity.z = float(speed * sf(out.z));
}

}  // namespace msm2::shot

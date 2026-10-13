// Camera2::CombatCameraMover (msm2/combat_camera.h, docs/re/combat-camera.md). Every comparison follows the instruction the exe uses (vcomiss with
// jb / ja / jbe: an unordered compare sets CF and ZF); tests/camera/combat_camera_oracle.cpp checks the words against the exe.
#include "msm2/combat_camera.h"

#include <cstddef>
#include <cstring>

#include "msm2/camera.h"
#include "msm2/hit_effects.h"
#include "msm2/launch_wall.h"
#include "msm2/math.h"
#include "msm2/ranged_target.h"

namespace msm2::combatcam {

namespace {
template <class T> T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

constexpr float kEps = __builtin_bit_cast(float, 0x38d1b717u);     // .rdata 0x52f7dd4: 0.0001
constexpr float kNegEps = __builtin_bit_cast(float, 0xb8d1b717u);  // .rdata 0x52f7e10: -0.0001
}  // namespace

void ZoomHysteresis(uint8_t* m, const DistanceIn& in) {
  if (!in.speed) return;
  const float d = rd<float>(m, kFitDistance) - rd<float>(m, kHeldDistance);
  const bool snap = m[kDistanceSnap] != 0;
  const float out = snap ? 0.0f : in.speed->hysteresisOut, inward = snap ? 0.0f : in.speed->hysteresisIn;
  if (!in.boomModified) {
    const auto cooled = [&] { return float(in.now - rd<double>(m, kDistanceTime)) > in.speed->cooldown; };
    bool change;
    if (d >= out && cooled()) {
      wr<int32_t>(m, kDistanceDir, 1);
      change = true;
    } else if (!(d > -inward) && cooled()) {
      wr<int32_t>(m, kDistanceDir, -1);
      change = true;
    } else {
      const int32_t dir = rd<int32_t>(m, kDistanceDir);
      bool arrived;  // the change in progress has reached the fit distance or passed it
      if (d > kEps) arrived = dir == -1;
      else if (dir == 1) arrived = true;
      else if (!(d >= kNegEps)) arrived = false;
      else arrived = dir == -1;
      if (arrived) wr<int32_t>(m, kDistanceDir, 0);
      change = !arrived && dir != 0;
    }
    if (change) {
      const float gain = d >= 0.0f ? in.speed->gainOut : in.speed->gainIn;
      wr<float>(m, kHeldDistance, rd<float>(m, kFitDistance));
      wr<float>(m, kDistanceGain, gain);
      wr<double>(m, kDistanceTime, in.now);
    }
  }
  m[kDistanceSnap] = 0;
}

void DistanceStep(uint8_t* m, float dt, const DistanceIn& in) {
  ZoomHysteresis(m, in);
  wr<float>(m, kDistanceGoal, in.setDistanceModified ? in.setDistance : rd<float>(m, kHeldDistance));
  wr<float>(m, kDistance, in.distanceModified ? in.distance : ExpDecay(rd<float>(m, kDistance), rd<float>(m, kDistanceGoal), rd<float>(m, kDistanceGain), dt));
  const bool ease = !in.setDistanceModified && in.distanceModified;
  wr<float>(m, kHeldBlend, ease ? ExpDecay(rd<float>(m, kHeldBlend), rd<float>(m, kHeldDistance), rd<float>(m, kDistanceGain), dt) : rd<float>(m, kHeldDistance));
}

int PickZoomEntry(uint8_t* m, bool named, uint32_t name, const Config& config) {
  wr<uint64_t>(m, kZoomEntry, 0);
  wr<uint32_t>(m, kZoomName, named ? name : 0u);
  for (size_t i = 0; i < config.zoom.size(); i++)
    if (!named || name == 0 || config.zoom[i].name == name) return int(i);
  return -1;
}

void ScaleStick(uint8_t* m, float dt, bool fixed) {
  if (fixed) {
    wr<float>(m, kStickScale, 1.0f);
    return;
  }
  const bool wide = m[kStickPlain] == 0;
  const sf scale = ExpDecay(rd<float>(m, kStickScale), wide ? 2.5f : 1.0f, wide ? -4.0f : -8.0f, dt);  // .rdata 0x530c298, 0x532a1f8, 0x531efcc
  wr<float>(m, kStickScale, float(scale));
  if (!(scale < 1.0f || scale > 1.0f)) return;  // vucomiss / je: an unordered scale leaves the copy
  for (size_t off : {size_t(0x30), size_t(0x34), size_t(0x38), size_t(0x3c), size_t(0x40), size_t(0x90), size_t(0x98), size_t(0x9c)})
    wr<float>(m, kStickCopy + off, float(scale * rd<float>(m, kStickCopy + off)));
}

Frustum FramingFrustum(float lens, float viewport41c, const float mult[4]) {
  const sf half = 0.5f;  // .rdata 0x52f7df0
  const sf t = crt_tanf(float(sf(lens) * half));
  const sf t2 = crt_tanf(float((sf(lens) / viewport41c) * half));
  return {1.0f, 20.0f, float(t * mult[0]), float(t * mult[1]), float(t2 * mult[2]), float(t2 * mult[3])};
}

void FrustumPlanes(const Mat4& m, float nearDist, float farDist, float a, float b, float c, float d, Vec4 out[6]) {
  const Vec4 &right = m.r[0], &up = m.r[1], &fwd = m.r[2], &pos = m.r[3];
  const sf n = nearDist, f = farDist, nn = -sf(nearDist);
  {
    const sf y = n * fwd.y + pos.y, x = n * fwd.x + pos.x, z = n * fwd.z + pos.z;
    out[0] = {fwd.x, fwd.y, fwd.z, float(-((y * fwd.y + x * fwd.x) + z * fwd.z))};
  }
  {
    const sf x = f * fwd.x + pos.x, y = f * fwd.y + pos.y, z = f * fwd.z + pos.z;
    const sf nx = -sf(fwd.x), ny = -sf(fwd.y), nz = -sf(fwd.z);
    out[1] = {float(nx), float(ny), float(nz), float(-((nx * x + y * ny) + nz * z))};
  }
  const auto side = [&](sf x, sf y, sf z) {
    const Vec3 v = Norm(Vec3{float(x), float(y), float(z)});
    return Vec4{v.x, v.y, v.z, float(-((sf(v.x) * pos.x + sf(v.y) * pos.y) + sf(v.z) * pos.z))};
  };
  const sf b1 = -sf(b), d1 = -sf(d);
  out[2] = side(sf(a) * fwd.x + nn * right.x, sf(a) * fwd.y + nn * right.y, sf(a) * fwd.z + nn * right.z);
  out[3] = side(b1 * fwd.x + n * right.x, b1 * fwd.y + n * right.y, n * right.z + b1 * fwd.z);
  out[4] = side(sf(c) * fwd.x + nn * up.x, sf(c) * fwd.y + nn * up.y, sf(c) * fwd.z + nn * up.z);
  out[5] = side(d1 * fwd.x + n * up.x, d1 * fwd.y + n * up.y, d1 * fwd.z + n * up.z);
}

Vec3 PlanePush(const Vec4 planes[6], const Vec3& p) {
  sf x = 0.0f, y = 0.0f, z = 0.0f;
  {
    const Vec4& n = planes[0];
    const sf dist = (sf(n.y) * p.y + sf(n.x) * p.x) + (sf(n.z) * p.z + n.w);
    if (!(dist >= 0.0f)) x = sf(n.x) * dist, y = sf(n.y) * dist, z = sf(n.z) * dist;
  }
  for (int k = 2; k < 6; k++) {
    const Vec4& n = planes[k];
    const sf qy = y + p.y, qx = x + p.x, qz = z + p.z;
    const sf xy = k < 4 ? qy * n.y + qx * n.x : qx * n.x + qy * n.y;
    const sf dist = xy + (qz * n.z + n.w);
    if (!(dist >= 0.0f)) x = sf(n.x) * dist + x, y = sf(n.y) * dist + y, z = sf(n.z) * dist + z;
  }
  return {float(x), float(y), float(z)};
}

Vec3 FramePivot(const uint8_t* m, const Vec3& pivot, float dt, const Frustum& fr) {
  Vec4 planes[6];
  FrustumPlanes(rd<Mat4>(m, kFrameMatrix), fr.nearDist, fr.farDist, fr.left, float(-sf(fr.right)), fr.top, float(-sf(fr.bottom)), planes);
  Vec3 out = pivot;
  const int32_t count = rd<int32_t>(m, kFramePointCount);
  for (int32_t i = 0; i < count; i++) {
    const size_t e = kFramePoints + 0x10 * size_t(i);
    const Vec3 push = PlanePush(planes, Vec3{float(sf(rd<float>(m, e + 4)) - out.x), float(sf(rd<float>(m, e + 8)) - out.y), float(sf(rd<float>(m, e + 0xc)) - out.z)});
    const sf w = fmin_sse(rd<float>(m, e), 0.5f);
    const sf k = w + w;
    const sf y = k * push.y, x = k * push.x, z = k * push.z;
    const float length = Len(Vec3{float(x), float(y), float(z)});
    const sf gain = sf(-10.0f) - sf(Sat(float(sf(length) * FloatFromBits(0x3faaaaabu)))) * 30.0f;  // .rdata 0x532ae04, 0x5380358, 0x530cc60
    const sf taken = ExpDecay(0.0f, length, float(gain), dt);
    const sf sq = (y * y + x * x) + z * z;
    const sf scale = taken / sqrt_ss(sq);
    const bool tiny = sq < FloatFromBits(0x26901d7du);  // .rdata 0x52f8500: 1e-15
    const sf dx = tiny ? taken : scale * x, dy = tiny ? sf(0.0f) : scale * y, dz = tiny ? sf(0.0f) : scale * z;
    out = {float(dx + out.x), float(dy + out.y), float(dz + out.z)};
  }
  return out;
}

SolveOut Solve(uint8_t* m, float dt, const SolveIn& in, SolveWorld& world) {
  SolveOut out;
  if (!in.target || rd<uint64_t>(m, kConfig) == 0 || !(in.snap || in.collide) || !in.targetActor || (in.targetActorFlags >> 10 & 1)) return out;
  out.ran = true;
  if (in.node) camera::Camera_SetFov(*in.cameraLens, hitfx::Lens(in.hitEffects, float(sf(in.fovDegrees) * FloatFromBits(0x3c8efa35u))));  // .rdata 0x52f850c
  DistanceStep(m, dt, in.distance);
  const float yaw = rd<float>(m, kYaw);
  const Vec3 d = FromYawNegPitch(yaw, float(sf(rd<float>(m, kPitch)) - in.pitchOffset), 1.0f);
  const Mat3 b = rd<Mat3>(m, kBasis);
  const sf boom = sf(rd<float>(m, kBoomOffset)) + rd<float>(m, kDistance);
  const Vec3 target = rd<Vec3>(m, kTarget), actor = in.actorPosition;
  // The camera's place relative to its actor: the target less the boom along the view.
  const sf px = (sf(target.x) - ((sf(d.y) * b.r[1].x + sf(d.x) * b.r[0].x) + sf(d.z) * b.r[2].x) * boom) - actor.x;
  const sf py = (sf(target.y) - ((sf(d.y) * b.r[1].y + sf(d.x) * b.r[0].y) + sf(d.z) * b.r[2].y) * boom) - actor.y;
  const sf pz = (sf(target.z) - ((sf(d.x) * b.r[0].z + sf(d.y) * b.r[1].z) + sf(d.z) * b.r[2].z) * boom) - actor.z;
  const Vec3 place{float(px), float(py), float(pz)};
  const Vec3 framed = m[kFraming] ? FramePivot(m, place, dt, FramingFrustum(*in.cameraLens, in.viewport41c, in.frustumMult)) : place;
  const sf dx = sf(framed.x) - px, dy = sf(framed.y) - py, dz = sf(framed.z) - pz;
  const Vec3 level = FromYawNegPitch(yaw, 0.0f, 1.0f);
  const sf ux = level.z, uy = 0.0f, uz = -sf(level.x);  // 0x3128d80: the level view's right
  const sf side = rd<float>(m, kSideOffset);
  const sf wy = ((ux * b.r[0].y + uy * b.r[1].y) + uz * b.r[2].y) * side + (sf(framed.y) + actor.y);
  const sf wz = ((ux * b.r[0].z + uy * b.r[1].z) + uz * b.r[2].z) * side + (sf(framed.z) + actor.z);
  const sf wx = ((uy * b.r[1].x + ux * b.r[0].x) + uz * b.r[2].x) * side + (sf(framed.x) + actor.x);
  wr<float>(m, kWanted, float(wx)), wr<float>(m, kWanted + 4, float(wy)), wr<float>(m, kWanted + 8, float(wz));
  const auto moved = [](sf v) { return v < 0.0f || v > 0.0f; };  // vucomiss / jne: an unordered difference counts as none
  if ((moved(dx) || moved(dy) || moved(dz)) && in.offsetComponent) {
    out.offsetSet = true;
    out.offset = {float(dx + in.offset.x), float(dy + in.offset.y), float(dz + in.offset.z)};
  }
  const Vec3 from = rd<Vec3>(m, kCollisionSource);
  const Vec3 offset{float(wx - from.x), float(wy - from.y), float(wz - from.z)};
  float scale = rd<float>(m, kCollisionScale);
  Vec3 placed{float(sf(scale) * offset.x), float(sf(scale) * offset.y), float(sf(scale) * offset.z)};
  world.Collide(from, offset, dt, placed, scale);
  wr<float>(m, kCollisionScale, scale);
  m[kPastLimit] = scale > in.scaleLimit;
  m[kShortened] = !(scale >= 1.0f);
  if (in.actorNode) {
    out.positionSet = true;
    out.position = {float(sf(placed.x) + from.x), float(sf(placed.y) + from.y), float(sf(placed.z) + from.z)};
  }
  return out;
}

float LimitHeight(float y, const SourceIn& in) {
  if (!in.ceiling) return y;
  const sf low = sf(in.floor ? in.floorY : -1000.0f) + in.groundLimit;  // .rdata 0x5380364
  const sf high = sf(in.ceilingY) - in.ceilingLimit;
  return float(fmin_sse(fmax_sse(high, low), sf(y)));
}

void CollisionSourceStep(uint8_t* m, const SourceIn& in) {
  const Vec4& right = in.hero.r[0];
  const Vec4& up = in.hero.r[1];
  const Vec4& forward = in.hero.r[2];
  const Vec4& position = in.hero.r[3];
  sf x = position.x, z = position.z;
  if (in.offsetComponent) {
    Vec3 v = in.offset;
    if (!in.offsetInWorld) {
      const sf lx = in.offset.x, ly = in.offset.y, lz = in.offset.z;
      v.x = float((lx * right.x + ly * up.x) + lz * forward.x);
      v.y = float((lx * right.y + ly * up.y) + lz * forward.y);
      v.z = float((lx * right.z + ly * up.z) + lz * forward.z);
    }
    const auto zero = [](float f) { return !(f < 0.0f || f > 0.0f); };  // vucomiss / jne
    if (!(zero(v.x) && zero(v.y) && zero(v.z))) x = sf(v.x) + position.x, z = sf(v.z) + position.z;
  }
  sf height = in.height, along = 0.0f;
  if (!in.held) {
    if (in.heightOfJoint > 0.0f) {
      const sf near = Sat((sf(rd<float>(m, kCollisionScale)) * rd<float>(m, kDistance) - 2.5f) * FloatFromBits(0xbf2aaaabu));  // .rdata 0x530c298, 0x532ce9c -2/3
      height = height + (sf(in.heightOfJoint) - height) * near;
    }
    along = ((sf(in.actorPosition.y) - position.y) * up.y + (sf(in.actorPosition.x) - position.x) * up.x) + (sf(in.actorPosition.z) - position.z) * up.z;
  }
  const sf h = along + height;
  wr<float>(m, kCollisionSource, float(sf(up.x) * h + x));
  wr<float>(m, kCollisionSource + 4, LimitHeight(float(sf(up.y) * h + position.y), in));
  wr<float>(m, kCollisionSource + 8, float(sf(up.z) * h + z));
}

void FrameBatch(uint8_t* m, const FrameIn& in, FrameWorld& world) {
  if ((m[0x25] & 2) != 0 || (m[0x25] & 1) == 0) return;
  m[kSourcesOn] = in.active;
  if (in.node) wr<Vec3>(m, kTurned, Rotate(rd<Vec3>(m, kTurned), in.turn));
  wr<float>(m, kBoomOffset, in.boomOffset), wr<float>(m, kSideOffset, in.sideOffset), wr<float>(m, kBoomExtra, in.boomExtra), wr<float>(m, kSideHold, in.sideHold);
  // 0x3344100
  const bool alt = m[kAltClock] != 0;
  const uint32_t frame = alt ? in.frameAlt : in.frame;
  if (!in.camera || !in.active) {
    wr<uint32_t>(m, kFrameNumber, frame);
    m[0x2fd] = 0;
    return;
  }
  sf dt = 0.0f;
  if (alt) dt = narrow(sd(in.frameTimeAlt));
  else if (const sf scale = narrow(sd(in.timeScale)); scale > 0.0f) dt = narrow(sd(in.frameTime)) / scale;
  dt = dt * in.scale;
  if (rd<uint32_t>(m, kFrameNumber) != frame) {
    world.FrameA(float(dt));
    world.FrameB(float(dt));
  }
  wr<uint64_t>(m, 0x37c, 0), wr<uint32_t>(m, 0x384, 0);
  if (m[0x2fc] != 0 && sf(kEps) > rd<float>(m, 0x298) && !(fmax_sse(fabs_bits(sf(rd<float>(m, 0x2d8))), fabs_bits(sf(rd<float>(m, 0x2d4)))) >= sf(0.001f))) m[0x2fc] = 0;
  m[0x281] = 0, m[0x2fd] = 0;
}

Vec3 TargetPlace(uint8_t* m, const PlaceIn& in, predict::PredictEnv& env) {
  const sf px = in.position.x, py = in.position.y, pz = in.position.z;
  sf ox = 0.0f, oy = 0.0f, oz = 0.0f;
  const auto zero = [](sf v) { return !(v < 0.0f || v > 0.0f); };  // vucomiss / jne: a NaN counts as zero
  if (in.states && in.flung) {
    if (in.id != rd<uint32_t>(m, kTargetHold)) {
      predict::TrajectoryResult r;
      std::memcpy(&r, m + kLanding, sizeof r);
      predict::ResetTrajectory(r, true);
      std::memcpy(m + kLanding, &r, sizeof r);
      wr<uint32_t>(m, kTargetHold, 0);
    }
    if (in.body) {
      const sf nx = in.bodyUp.x, ny = in.bodyUp.y, nz = in.bodyUp.z;
      const sf vx = in.flungVelocity.x, vy = in.flungVelocity.y, vz = in.flungVelocity.z;
      const sf g = -fabs_bits(sf(in.flungGravity));
      const sf ax = nx * g, ay = ny * g, az = nz * g;
      const sf rise = ((sf(in.bodyPoint.y) - py) * ny + (sf(in.bodyPoint.x) - px) * nx) + (sf(in.bodyPoint.z) - pz) * nz;
      predict::PredictArgs a{};
      a.pos = {float(rise * nx + px), float(rise * ny + py), float(rise * nz + pz)};
      a.vel = in.flungVelocity;
      a.accel = float(g), a.maxTime = 1.0f, a.radius = in.bodyRadius, a.up = nullptr, a.offset = 0.0f, a.flags = 6;
      predict::TrajectoryResult r;
      std::memcpy(&r, m + kLanding, sizeof r);
      predict::PredictTrajectory(r, a, env);
      std::memcpy(m + kLanding, &r, sizeof r);
      if (r.hit != 0) {
        const sf dx = nx * rise, dy = ny * rise, dz = nz * rise;
        const sf over = fabs_bits((dy * r.normal.y + dx * r.normal.x) + dz * r.normal.z) - in.bodyRadius;
        sf cx = 0.0f, cy = 0.0f, cz = 0.0f;
        if (over > kEps) {
          // The time before the landing at which the arc is `over` higher along the body's up: the inline roots of a x^2 + b x + over.
          const sf t = r.timeToLand;
          const sf wx = t * ax + vx, wy = t * ay + vy, wz = t * az + vz;  // the velocity at the landing
          const sf b = (wy * ny + wx * nx) + wz * nz;
          const sf half = sf(-0.5f) * g;
          constexpr float kMost = 3.40282347e+38f;
          sf x;
          bool both = true;
          sf x0 = 0.0f, x1 = 0.0f;
          if (zero(half)) {
            if (zero(b)) both = false, x = kMost;
            else x0 = x1 = -(over / b);
          } else {
            const sf disc = b * b - (half * sf(4.0f)) * over;
            if (!(disc >= 0.0f)) both = false, x = kMost;
            else if (zero(disc)) x0 = x1 = (b * sf(-0.5f)) / half;
            else {
              const sf root = sqrt_ss(fmax_sse(disc, sf(0.0f)));
              const sf q = b < 0.0f ? (b - root) * sf(-0.5f) : b * sf(-0.5f) - root * sf(0.5f);
              x1 = q / half, x0 = over / q;
            }
          }
          if (both) x = x1 >= 0.0f && x0 >= 0.0f ? fmin_sse(x0, x1) : fmax_sse(fmax_sse(x0, x1), sf(0.0f));
          if (x > 0.0f && !(x > t)) {
            cx = ((sf(0.5f) * ax) * x - wx) * x;
            cy = ((sf(0.5f) * ay) * x - wy) * x;
            cz = ((x * az) * sf(0.5f) - wz) * x;
          }
        }
        ox = ((sf(r.landArc.x) - dx) + cx) - px;
        oy = ((sf(r.landArc.y) - dy) + cy) - py;
        oz = ((sf(r.landArc.z) - dz) + cz) - pz;
      } else if (rd<uint32_t>(m, kTargetHold) != 0) {
        const sf along = (ny * vy + nx * vx) + nz * vz;
        ox = vx - nx * along, oz = vz - nz * along, oy = vy - ny * along;
      }
      wr<uint32_t>(m, kTargetHold, in.id);
    }
  }
  if (in.states && in.knockUp) {
    const sf ux = in.knockVelocity.x, uy = sf(in.knockRise) + in.knockVelocity.y, uz = in.knockVelocity.z;
    const sf most = sf(0.0f) <= uy ? 0.35f : 0.0f;
    const sf pull = fabs_bits(sf(in.knockGravity));
    const sf t = uy >= 0.0f && pull > 0.0f ? fmin_sse(uy / pull, most) : most;
    ox = ux * t, oz = uz * t;
    oy = t * uy - (t * t) * (pull * sf(0.5f));
    float distance;
    const Vec3 to = rt::NormalizeLength({float(sf(in.hero.x) - px), float(sf(in.hero.y) - py), float(sf(in.hero.z) - pz)}, &distance);
    const sf toward = (ox * to.x + oy * to.y) + oz * to.z;
    const sf past = toward - distance;
    if (past > 0.0f) {
      const sf cut = fabs_bits(toward) > kEps ? fmin_sse(fmax_sse(past / toward, sf(0.0f)), sf(1.0f)) : sf(1.0f);
      const sf keep = sf(1.0f) - cut;
      ox = ox * keep, oy = oy * keep, oz = oz * keep;
    }
  }
  if (in.states && in.yank) oy = sf(in.yankPlace.y) - py, oz = sf(in.yankPlace.z) - pz, ox = sf(in.yankPlace.x) - px;
  return {float(px + ox), float(py + oy), float(pz + oz)};
}

void TrackTargets(uint8_t* m, const TrackIn& in, TrackWorld& world) {
  if (rd<uint64_t>(m, kZoomEntry) == 0) return;
  uint32_t target = 0;
  double time = in.now;
  const auto pick = [&] {
    if (in.framerTarget != 0 && in.now >= rd<double>(m, kTargetTime)) {
      target = in.framerTarget;
      wr<double>(m, kTargetTime, in.now);
      return;
    }
    if (in.lockTarget != 0 && !(rd<double>(m, kTargetTime) > in.lockTime) && in.lockValid) {
      target = in.lockTarget, time = in.lockTime;
      wr<double>(m, kTargetTime, time);
      return;
    }
    if (in.attack && !(rd<double>(m, kTargetTime) > in.attackTime) && (!in.lockMode || in.lockTarget == in.attackTarget)) {
      target = in.attackTarget, time = in.attackTime;
      wr<double>(m, kTargetTime, time);
      if (rd<uint32_t>(m, kLastTarget) == target) {
        const double last = rd<double>(m, kLastTargetTime);
        time = last > time ? last : time;  // vmaxsd
      }
      if (target != 0) return;
    }
    const uint32_t last = rd<uint32_t>(m, kLastTarget);
    if (last == 0) return;
    const double lastTime = rd<double>(m, kLastTargetTime);
    if (!(lastTime >= rd<double>(m, kTargetTime))) return;
    if (in.lockMode && in.lockTarget != last) return;
    target = last, time = lastTime;
  };
  pick();
  if (target == 0) wr<uint32_t>(m, kTargetHold, 0);
  wr<uint64_t>(m, kTargetCount, 0);
  m[kStickPlain] = 0;
  wr<uint32_t>(m, kTargetAir, 0);
  wr<uint32_t>(m, kTargetActor, 0);
  if (rd<uint32_t>(m, kSourceFrame) != in.frame) return;
  wr<uint32_t>(m, kTargetWord, rd<uint32_t>(m, kSourceWord));
  m[kStickPlain] = m[kSourcePlain];
  wr<uint32_t>(m, kTargetAir, rd<uint32_t>(m, kSourceAir));
  const Mat3 b = rd<Mat3>(m, kBasis);
  for (uint32_t i = 0; i < rd<uint32_t>(m, kSourceCount); i++) {
    const size_t e = kSources + 0x14 * size_t(i);
    const bool main = target == rd<uint32_t>(m, e + 8);
    const Vec3 pos = world.Position(m, i, main, in.hero);
    sf dz = sf(pos.z) - in.hero.z, dy = sf(pos.y) - in.hero.y, dx = sf(pos.x) - in.hero.x;
    const sf vertical = fabs_bits(dy);
    const sf big = fmax_sse(fabs_bits(dx), fmax_sse(vertical, fabs_bits(dz)));
    sf length = 0.0f;
    if (big > 0.0f) {
      const sf inv = sf(1.0f) / big;
      const sf z = inv * dz, y = inv * dy, x = inv * dx;
      const sf s = sqrt_ss((x * x + y * y) + z * z);
      length = s * big;
      const sf r = sf(1.0f) / s;
      dz = z * r, dy = y * r, dx = x * r;
    }
    if (!main && (length > in.maxDistance || vertical > in.entryMaxVertical || length > in.entryMaxDistance)) continue;
    FramingTarget& c = world.Target(i);
    if (c.skip != 0 || rd<uint32_t>(m, kTargetCount) >= 0x20) continue;
    // The pitch to the target in the mover's basis: -Atan2(up, the length along right and forward).
    const sf right = (dx * b.r[0].x + dy * b.r[0].y) + dz * b.r[0].z;
    const sf up = (dx * b.r[1].x + dy * b.r[1].y) + dz * b.r[1].z;
    const sf forward = (dx * b.r[2].x + dy * b.r[2].y) + dz * b.r[2].z;
    const auto zero = [](sf v) { return !(v < 0.0f || v > 0.0f); };  // vucomiss / jne
    sf pitch = 0.0f;
    if (!(zero(right) && zero(up) && zero(forward))) {
      const sf most = fmax_sse(fabs_bits(forward), fabs_bits(right));
      const sf inv = sf(1.0f) / most;
      const sf x = right * inv, z = forward * inv;
      const sf flat = sqrt_ss(z * z + x * x) * most;
      pitch = -sf(Atan2(float(up), sf(0.0f) < most ? float(flat) : 0.0f));
    }
    const uint32_t id = world.ActorId(i);
    const size_t t = kTargets + 0x24 * size_t(rd<uint32_t>(m, kTargetCount));
    wr<uint32_t>(m, t + 8, id);
    wr<Vec3>(m, t + 0xc, pos);
    wr<float>(m, t + 0x18, float(pitch));
    m[t + 0x21] = main;
    m[t + 0x20] = m[e + 0x10];
    wr<uint32_t>(m, t + 0x1c, rd<uint32_t>(m, e + 0xc));
    wr<uint32_t>(m, t, c.kind);
    wr<uint32_t>(m, t + 4, rd<uint32_t>(m, e + 4));
    c.held = m[e + 0x11] ? float(sf(in.frameTime) + c.held) : 0.0f;
    if (main) {
      c.stamp = in.now;
      wr<uint32_t>(m, kTargetActor, id);
      wr<double>(m, kTargetStamp, time);
    } else if (m[e + 0x12]) {
      c.stamp = in.now;
    }
    wr<uint32_t>(m, kTargetCount, rd<uint32_t>(m, kTargetCount) + 1);
  }
}

bool AddSource(uint8_t* m, const SourceActor& a) {
  if (!a.valid) return false;
  if (a.air) wr<uint32_t>(m, kSourceAir, rd<uint32_t>(m, kSourceAir) + 1);
  m[kSourcePlain] = m[kSourcePlain] != 0 || a.onScreen;
  wr<uint32_t>(m, kSourceWord, rd<uint32_t>(m, kSourceWord) + 1);
  if (a.excluded) return false;
  const uint32_t n = rd<uint32_t>(m, kSourceCount);
  if (n >= 0x20) return false;
  const size_t e = kSources + 0x14 * size_t(n);
  wr<uint32_t>(m, e + 8, a.actor);
  wr<uint32_t>(m, e + 0xc, a.word);
  wr<uint32_t>(m, e, a.framing);
  wr<uint32_t>(m, e + 4, a.other);
  m[e + 0x11] = a.onScreen, m[e + 0x12] = a.seen, m[e + 0x10] = a.air;
  wr<uint32_t>(m, kSourceCount, n + 1);
  return true;
}

void FillSources(uint8_t* m, const FillIn& in) {
  if (!m[kSourcesOn]) return;
  wr<uint32_t>(m, kSourceCount, 0), wr<uint32_t>(m, kSourceWord, 0), wr<uint32_t>(m, kSourceAir, 0), m[kSourcePlain] = 0;
  wr<uint32_t>(m, kSourceFrame, in.frame);
  bool listed = false;  // the lock's target was in the list (listed or not)
  for (const SourceActor& a : in.list) {
    AddSource(m, a);
    if (a.actor == in.lockTarget) listed = true;
  }
  if (!listed) AddSource(m, in.lock);
}

Vec3 PivotBlend(const PivotBlendIn& in, const Vec3& p) {
  if (!in.on || !(in.fraction >= 0.0f)) return p;
  const sf t = fmin_sse(fmax_sse(sf(in.fraction), sf(0.0f)), sf(1.0f));
  sf ex = (sf(in.to.x) - in.from.x) * t, ey = (sf(in.to.y) - in.from.y) * t, ez = (sf(in.to.z) - in.from.z) * t;
  sf gx = ex + in.from.x, gy = ey + in.from.y, gz = ez + in.from.z;
  const sf big = fmax_sse(fmax_sse(fabs_bits(ey), fabs_bits(ez)), fabs_bits(ex));
  sf length = 0.0f;
  if (big > 0.0f) {
    const sf inv = sf(1.0f) / big;
    const sf y = inv * ey, z = inv * ez, x = inv * ex;
    const sf s = sqrt_ss((y * y + x * x) + z * z);
    const sf r = sf(1.0f) / s;
    ex = x * r, ey = y * r, ez = z * r;
    length = s * big;
  }
  if (in.limit >= 0.0f && length > in.limit) gx = ex * in.limit + in.from.x, gz = ez * in.limit + in.from.z, gy = ey * in.limit + in.from.y;
  const sf k = in.weight;
  return {float((gx - p.x) * k + p.x), float((gy - p.y) * k + p.y), float((gz - p.z) * k + p.z)};
}

void PivotTrack(uint8_t* m, float dt, const PivotIn& in, const SourceIn& limit) {
  const Vec4 &r0 = in.hero.r[0], &r1 = in.hero.r[1], &r2 = in.hero.r[2];
  const sf ox = in.pivotOffset.x, oy = in.pivotOffset.y, oz = in.pivotOffset.z;
  wr<float>(m, kPivot, float((oy * r1.x + ox * r0.x) + (oz * r2.x + in.base.x)));
  wr<float>(m, kPivot + 4, float((oy * r1.y + ox * r0.y) + (oz * r2.y + in.base.y)));
  wr<float>(m, kPivot + 8, float((oy * r1.z + ox * r0.z) + (oz * r2.z + in.base.z)));
  if (in.ground) {
    const sf groundY = in.groundFound ? in.groundY : in.base.y;
    float speed = rd<float>(m, kGroundSpeed);
    const float eased = in.snap ? float(groundY) : ProfileStep(rd<float>(m, kGroundY), float(groundY), &speed, 10.0f, 10.0f, 10.0f, dt, 0.0f, nullptr);  // .rdata 0x52f9bec
    wr<float>(m, kGroundSpeed, speed);
    wr<float>(m, kGroundY, eased);
    const sf t = crt_tanf(float((sf(in.lens) / in.viewport41c) * 0.5f));
    const sf reach = fmax_sse(sf(rd<float>(m, kBoomExtra)) + rd<float>(m, kDistanceGoal), sf(1.0f));
    const sf span = (reach * t) * in.groundInfluence;
    const sf floor = fmax_sse(sf(in.base.y) - 5.0f, sf(eased));  // .rdata 0x52f9be8
    const sf room = fmin_sse(fmax_sse(sf(in.base.y) - floor, sf(0.0f)), fmax_sse(span, sf(0.0f)));
    const sf goal = !(rd<float>(m, kSideHold) == 0.0f) ? sf(0.0f) : fmin_sse(-room, sf(0.0f));  // vcmpneqss: a NaN holds too
    const sf off = in.offsetComponent ? in.offsetY : 0.0f;
    const sf held = rd<float>(m, kGroundOffset);
    const sf gap = goal - held;
    sf start = held;  // the framing push's shift of the frame is taken at once
    if (!(gap >= 0.0f) && off > 0.0f) start = fmax_sse(-off, gap) + held;
    else if (gap > 0.0f && !(off >= 0.0f)) start = fmin_sse(-off, gap) + held;
    sf offset = ExpDecay(float(start), float(goal), -2.0f, dt);  // .rdata 0x530d7d0
    if (in.groundFound && !(offset >= 0.0f)) {
      const sf under = (offset + rd<float>(m, kPivot + 4)) - (groundY + kEps);
      if (!(under >= 0.0f)) offset = offset - under;
    }
    wr<float>(m, kGroundOffset, float(offset));
    wr<float>(m, kPivot + 4, float(offset + rd<float>(m, kPivot + 4)));
  }
  wr<Vec3>(m, kPivot, PivotBlend(in.blend, rd<Vec3>(m, kPivot)));
  wr<float>(m, kPivot + 4, LimitHeight(rd<float>(m, kPivot + 4), limit));
  std::memcpy(m + kTarget, m + kPivot, 12);
}

namespace {
void AddFramePoint(uint8_t* m, sf weight, const Vec3& p) {
  const int32_t count = rd<int32_t>(m, kFramePointCount);
  if (count >= 0x10) return;
  uint8_t* slot = m + ptrdiff_t(kFramePoints) + 0x10 * ptrdiff_t(count);
  wr<int32_t>(m, kFramePointCount, count + 1);
  wr<Vec3>(slot, 4, p);
  wr<float>(slot, 0, float(weight));
}
}  // namespace

void FramePointsOf(uint8_t* m, const Vec3& at, float weight, bool single, const PointsIn& in) {
  const Vec3& a = in.position;
  const sf dx = sf(at.x) - a.x, dy = sf(at.y) - a.y, dz = sf(at.z) - a.z;
  const sf big = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const sf inv = sf(1.0f) / big;
  const sf y = inv * dy, x = inv * dx, z = inv * dz;
  const sf distance = rd<float>(m, kDistance);
  const sf from = distance * 0.75f, to = distance * 1.5f;  // .rdata 0x52f91cc, 0x53059b0
  const sf s = sqrt_ss((y * y + x * x) + z * z);
  const sf length = sf(0.0f) < big ? s * big : sf(0.0f);
  const sf span = to - from;
  sf t;
  if (fabs_bits(span) > kEps) t = fmin_sse(fmax_sse((length - from) / span, sf(0.0f)), sf(1.0f));
  else if (!(length >= from)) t = 0.0f;
  else t = from < length ? 1.0f : 0.5f;
  const sf w = (sf(1.0f) - t) * weight;
  if (!(w < 0.0f || w > 0.0f)) return;  // vucomiss / je
  if (!single) {
    const sf half = 0.5f;
    const Vec3 middle = in.joints ? Vec3{float((sf(in.mid[0].x) + in.mid[1].x) * half), float((sf(in.mid[0].y) + in.mid[1].y) * half), float((sf(in.mid[0].z) + in.mid[1].z) * half)} : a;
    const sf less = w * 0.9f;  // .rdata 0x53059a8
    if (less > 0.0f) AddFramePoint(m, less, middle);
  }
  const Vec3 top = in.joints ? in.top : Vec3{a.x, float(sf(a.y) + 1.2f), a.z};  // .rdata 0x52f995c
  if (w > 0.0f) AddFramePoint(m, w, top);
}

void FramePoints(uint8_t* m, const PointsIn& in) {
  if (!in.actor) return;
  const bool single = 4.0f > rd<float>(m, kDistance) || !in.stateComponent;  // .rdata 0x52f959c
  wr<int32_t>(m, kFramePointCount, 0);
  FramePointsOf(m, in.position, 1.0f, single, in);
}

bool ShapeHolds(const Shape& s, const Mat4& m, const Vec3& p) {
  switch (s.type) {
    case 0: {  // 0x2af2606
      const sf dx = sf(m.r[3].x) - p.x, dy = sf(m.r[3].y) - p.y, dz = sf(m.r[3].z) - p.z;
      const sf reach = sf(kEps) + s.v[0];
      return reach * reach >= (dy * dy + dx * dx) + dz * dz;  // vcomiss / setae
    }
    case 4: {  // 0x2af2886, the branch of a tolerance not above 0.0002 (0x2af2abd)
      const Mat3 i = Inverse(Mat3{{{m.r[0].x, m.r[0].y, m.r[0].z}, {m.r[1].x, m.r[1].y, m.r[1].z}, {m.r[2].x, m.r[2].y, m.r[2].z}}});
      const sf dx = sf(p.x) - m.r[3].x, dy = sf(p.y) - m.r[3].y, dz = sf(p.z) - m.r[3].z;
      const sf x = (sf(i.r[1].x) * dy + sf(i.r[0].x) * dx) + sf(i.r[2].x) * dz;
      const sf y = (sf(i.r[1].y) * dy + sf(i.r[0].y) * dx) + dz * i.r[2].y;
      const sf z = (dy * i.r[1].z + dx * i.r[0].z) + dz * i.r[2].z;
      if (y > s.v[2] || !(y >= s.v[3])) return false;       // ja; jb: a NaN height is outside
      if (z * z + x * x > sf(s.v[0]) * s.v[0]) return false;  // ja
      return !(fabs_bits(Atan2(float(x), float(z))) >= s.v[1]);  // vcomiss / setb: a NaN angle is inside
    }
    case 6: {  // 0x2af2b84
      const sf half = fabs_bits(sf(s.v[2]) - s.v[3]) * 0.5f, mid = (sf(s.v[2]) + s.v[3]) * 0.5f;
      Mat4 c = m;
      c.r[3] = {float(mid * m.r[1].x + m.r[3].x), float(mid * m.r[1].y + m.r[3].y), float(mid * m.r[1].z + m.r[3].z), 1.0f};
      const Mat4 i = InverseAffine(c);
      const sf x = (sf(p.y) * i.r[1].x + sf(p.x) * i.r[0].x) + (sf(p.z) * i.r[2].x + i.r[3].x);
      const sf z = (sf(p.y) * i.r[1].z + sf(p.x) * i.r[0].z) + (sf(p.z) * i.r[2].z + i.r[3].z);
      const sf tolerance = Len(Vec3{float(sf(kEps) * i.r[0].x), float(sf(kEps) * i.r[0].y), float(sf(kEps) * i.r[0].z)});  // the tolerance in the shape's own scale
      const sf y = fabs_bits((sf(p.y) * i.r[1].y + sf(p.x) * i.r[0].y) + (sf(p.z) * i.r[2].y + i.r[3].y));
      const sf over = y > half ? y - half : sf(0.0f);  // vcomiss / jbe
      if (over > tolerance) return false;
      const sf reach = sqrt_ss(fmax_sse(tolerance * tolerance - over * over, sf(0.0f))) + s.v[0];
      return !(x * x + z * z > reach * reach);  // ja: a NaN is inside
    }
    default:  // the types 1, 2, 3, 5, 7, 8 are not ported; above 8 the exe answers no
      return false;
  }
}

Shape FitShapeAt(const uint8_t* m, const FitShape& f, const Vec3& place, Mat4& frame) {
  Shape s;
  if (f.kind == 0x8d3ae645u) s.type = 0, s.v[0] = f.radius;                                                                // TargetShapeSphere
  if (f.kind == 0xcea9a73au) s.type = 6, s.v[0] = s.v[1] = f.radius, s.v[2] = f.heightUp, s.v[3] = f.heightDown;           // TargetShapeCylinder
  frame = launch::BasisFromUpRef({place.x, float(sf(f.heightOffset) + place.y), place.z}, {0.0f, 1.0f, 0.0f}, rd<Vec3>(m, kFrameMatrix + 0x20));
  if (f.forwardOffset < 0.0f || f.forwardOffset > 0.0f)  // vucomiss / je: a NaN offset moves nothing
    frame.r[3] = {float(sf(f.forwardOffset) * frame.r[2].x + frame.r[3].x), float(sf(f.forwardOffset) * frame.r[2].y + frame.r[3].y), float(sf(f.forwardOffset) * frame.r[2].z + frame.r[3].z), 1.0f};
  return s;
}

bool ShapeFacts::InShape(const FitShape& shape, uint32_t target) {
  Mat4 frame;
  const Shape s = FitShapeAt(mover, shape, place, frame);
  return ShapeHolds(s, frame, rd<Vec3>(mover, kTargets + 0x24 * size_t(target) + 0xc));
}
bool ShapeFacts::CloseMode(uint8_t* m, const FitCondition& condition, uint32_t* list, int32_t& count) { return CloseModeHolds(m, condition, list, count, place, now, *this); }

bool CloseModeHolds(uint8_t* m, const FitCondition& c, const uint32_t* list, int32_t count, const Vec3& place, double now, ShapeFacts& facts) {
  // The frame matrix's forward row on the level, as a unit vector (the inline Normalize of (x, 0, z)).
  sf x = rd<float>(m, kFrameMatrix + 0x20), y = 0.0f, z = rd<float>(m, kFrameMatrix + 0x28);
  if (const sf most = fmax_sse(fmax_sse(sf(0.0f), fabs_bits(z)), fabs_bits(x)); most > 0.0f) {  // vcomiss / jbe
    const sf scale = sf(1.0f) / most;
    const sf sy = scale * 0.0f, sz = scale * z, sx = scale * x;
    const sf unit = sf(1.0f) / sqrt_ss((sy * sy + sx * sx) + sz * sz);
    x = unit * sx, y = unit * sy, z = unit * sz;
  }
  const Vec3 apex{float(sf(place.x) - x * 3.0f), float(sf(place.y) - y * 3.0f), float(sf(place.z) - z * 3.0f)};
  const float up = c.close[2], down = float(-fabs_bits(sf(c.close[3])));
  constexpr float kStartAngle = __builtin_bit_cast(float, 0x3f1c61aau), kEndAngle = __builtin_bit_cast(float, 0x3f29c91fu);  // .rdata 0x5380350 / 0x5380354: 0.610865, 0.663225
  constexpr float kStartInner = __builtin_bit_cast(float, 0x4029999au);                                                      // .rdata 0x538035c: 2.65
  const Shape start{{c.close[0], kStartAngle, up, down}, 4}, startInner{{kStartInner, kStartAngle, up, down}, 4};
  const Shape end{{c.close[1], kEndAngle, up, down}, 4}, endInner{{1.5f, kEndAngle, up, down}, 4};
  const Mat4 frame = BasisFromDirPos(apex, {float(x), float(y), float(z)}, {0.0f, 1.0f, 0.0f});
  const Shape danger{{c.close[4], c.close[4], c.close[5], float(-fabs_bits(sf(c.close[6])))}, 6};
  const Mat4 here{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {place.x, place.y, place.z, 1.0f}}};  // the static identity 0xa019980 at the node's place
  wr<float>(m, kCloseDistance, 1.0e30f);
  wr<uint32_t>(m, kCloseCount, 0);
  sf nearest = 1.0e30f;
  int32_t starts = 0;
  bool main = false;
  for (int32_t i = 0; i < count; i++) {
    const uint32_t t = list[i];
    const size_t at = kTargets + 0x24 * size_t(t);
    const Vec3 p = rd<Vec3>(m, at + 0xc);
    if (double stamp = 0; facts.Stamp(t, stamp) && sd(now) - stamp > sd(double(0.1f))) continue;  // vcomisd / ja; .rdata 0x532b4b0
    bool close = false;
    if (ShapeHolds(start, frame, p) && !ShapeHolds(startInner, frame, p))
      ++starts, close = true;
    else if (ShapeHolds(end, frame, p) && !ShapeHolds(endInner, frame, p))
      close = true;
    if (!close) {
      if (ShapeHolds(danger, here, p)) return false;
      continue;
    }
    if (const int32_t n = rd<int32_t>(m, kCloseCount); n < 32) wr<uint32_t>(m, kCloseList + 4 * size_t(n), t), wr<int32_t>(m, kCloseCount, n + 1);
    if (c.maxCloseEnemies > 0 && rd<int32_t>(m, kCloseCount) > c.maxCloseEnemies) return false;
    const sf dx = sf(p.x) - place.x, dy = sf(p.y) - place.y, dz = sf(p.z) - place.z;
    nearest = fmin_sse((dy * dy + dx * dx) + dz * dz, nearest);
    if (rd<uint32_t>(m, at + 8) == rd<uint32_t>(m, kTargetActor)) main = true;
  }
  const bool on = m[kCloseMode] != 0;
  if (on) starts = rd<int32_t>(m, kCloseCount);
  if (starts == 0) return false;
  if (c.requireAttack && !on && !main) return false;
  wr<float>(m, kCloseDistance, nearest > 0.0f ? float(sqrt_ss(fmax_sse(nearest, sf(0.0f)))) : 0.0f);  // vcomiss / jbe
  return true;
}

const FitShape* ConditionShape(const FitCondition& c) {
  switch (c.kind) {
    case kCondGiant: case kCondSomeWithinShape: case kCondRangedBias: case kCondDistanceType: case kCondAllWithinShape: case kCondAerialMove: case kCondFlying: case kCondSymbioteShade:
      return &c.shape;
    default:
      return nullptr;
  }
}

namespace {
// The tail three counting conditions share (0x995e06): at least `least`, and at most `most` unless that is negative.
bool CountHolds(int32_t n, int32_t least, int32_t most) { return n >= least && (n <= most || most < 0); }

// 0x995bf0(mover, condition, node, list): one condition. The list is 32 indices and their count.
bool ConditionHolds(uint8_t* m, const FitCondition& c, uint32_t* list, int32_t& count, RuleFacts& facts) {
  const auto word = [&](uint32_t t, size_t at) { return rd<uint32_t>(m, kTargets + 0x24 * size_t(t) + at); };
  const auto any = [&](auto&& is) {  // the first listed target that is of the kind and in the shape
    for (int32_t i = 0; i < count; i++)
      if (is(list[i]) && facts.InShape(c.shape, list[i])) return true;
    return false;
  };
  switch (c.kind) {
    case kCondCloseMode:
      return facts.CloseMode(m, c, list, count);
    case kCondRageMode:
      return facts.RageMode();
    case kCondGrabbed:
      return facts.Grabbed();
    case kCondSomeWithinShape: {
      const int32_t total = rd<int32_t>(m, kTargetCount);
      if (total < c.minTotal || (c.maxTotal >= 0 && total > c.maxTotal)) return false;
      int32_t in = 0;
      for (int32_t i = 0; i < count; i++) {
        const uint32_t t = list[i];
        if (!facts.InShape(c.shape, t)) continue;
        if (c.onlyShooters || c.botTypes != 0) {
          uint8_t botType = 0;
          bool shooter = false;
          uint32_t distanceType = 0;
          const bool has = facts.Component(t, botType, shooter, distanceType);
          if (c.onlyShooters && !(has && shooter)) continue;
          if (c.botTypes != 0 && !(has && ((c.botTypes >> (botType & 31)) & 1))) continue;  // bt ecx, eax
        }
        ++in;
        if (c.exclude) list[i] = list[--count], --i;  // the last one takes its place and is looked at next
      }
      return CountHolds(in, c.minInShape, c.maxInShape);
    }
    case kCondAllWithinShape: {
      if (rd<int32_t>(m, kTargetCount) < c.minInShape) return false;
      const uint32_t total = rd<uint32_t>(m, kTargetCount);  // every target, not the list
      for (uint32_t t = 0; t < total; t++)
        if (!facts.InShape(c.shape, t)) return false;
      return CountHolds(int32_t(total), c.minInShape, c.maxInShape);
    }
    case kCondDistanceType:
      return any([&](uint32_t t) {
        uint8_t botType = 0;
        bool shooter = false;
        uint32_t distanceType = 0;
        return facts.Component(t, botType, shooter, distanceType) && distanceType == c.distanceType;
      });
    case kCondRangedBias:
      return any([&](uint32_t t) { return facts.RangedBias(t, c.biases); });
    case kCondSymbioteShade:
      return any([&](uint32_t t) { return facts.SymbioteShade(t); });
    case kCondAerialMove:
      return any([&](uint32_t t) { return facts.AerialMove(t); });
    case kCondFlying:
      if (rd<uint32_t>(m, kTargetAir) == 0) return false;
      return any([&](uint32_t t) { return m[kTargets + 0x24 * size_t(t) + 0x20] != 0; });
    case kCondGiant:
      return any([&](uint32_t t) { return (word(t, 0x1c) & 0x4000000u) != 0; });
    case kCondBaseContext: {
      if (c.names.empty()) return !c.allowNames;
      const uint32_t name = facts.BaseContext();
      for (uint32_t n : c.names)
        if (n == name) return c.allowNames;
      return !c.allowNames;
    }
    default:
      return false;
  }
}
}  // namespace

bool RuleApplies(uint8_t* m, const FitRule& rule, RuleFacts& facts, std::vector<uint32_t>* states) {
  uint32_t list[32];
  const int32_t targets = rd<int32_t>(m, kTargetCount);
  int32_t count = targets <= 32 ? targets : 0;  // cmovle; past 32 the exe's fill runs over its own count (not reproduced)
  for (int32_t i = 0; i < count; i++) list[i] = uint32_t(i);
  if (states) states->assign(rule.conditions.size(), 0);
  bool failed = false;
  for (size_t i = 0; i < rule.conditions.size() && !failed; i++) {
    failed = !ConditionHolds(m, rule.conditions[i], list, count, facts);
    if (states) (*states)[i] = failed ? 2 : 1;
  }
  return !failed;
}

bool RuleAct(const uint8_t* m, const FitRule& rule, float& fit, RuleFacts& facts) {
  const FitAction& a = rule.action;
  // The share of the way from `lo` to `hi` that x is; without a span, 0 below, 1 above, a half on it.
  const auto share = [](sf x, sf lo, sf hi) {
    const sf span = hi - lo;
    if (fabs_bits(span) > kEps) return Sat((x - lo) / span);  // vcomiss / jbe: a NaN span goes the other way
    if (!(x >= lo)) return sf(0.0f);
    return lo < x ? sf(1.0f) : sf(0.5f);
  };
  switch (a.kind) {
    case kActScaleByEnemyCount: {
      uint32_t count = rd<uint32_t>(m, kTargetCount);
      const FitShape* shape = a.useShape ? &a.shape : a.useShapeFromCondition && a.conditionIndex < rule.conditions.size() ? ConditionShape(rule.conditions[a.conditionIndex]) : nullptr;
      if (shape) {
        const uint32_t total = count;
        count = 0;
        for (uint32_t t = 0; t < total; t++) count += facts.InShape(*shape, t);
      }
      const sf f = share(sf(float(uint64_t(count))), sf(float(a.countForMin)), sf(float(a.countForMax)));
      fit = float((sf(a.setMax) - a.setMin) * f + a.setMin);
      break;
    }
    case kActClampMinimum:
      fit = float(fmax_sse(sf(a.value), sf(fit)));
      break;
    case kActClampMaximum:
      fit = !(fit >= 0.0f) ? a.value : float(fmin_sse(sf(fit), sf(a.value)));  // vcomiss / jb: a NaN is replaced too
      break;
    case kActSetDistance:
      fit = a.value;
      break;
    case kActCloseMode: {
      const sf f = share(sf(rd<float>(m, kCloseDistance)), sf(a.enemyDistForMin), sf(a.enemyDistForMax));
      const sf most = a.maxCamDist >= 0.0f ? a.maxCamDist : rd<float>(m, kRuleFit);  // below 0 (or a NaN): what the default rule gave
      fit = float((most - a.value) * f + a.value);
      break;
    }
    default:  // ScaleByEnemyDistance: not ported
      break;
  }
  return !(fit <= 0.0f);  // vcomiss 0, fit / setb
}

float PlaneFit(const Vec4 planes[6], const Vec3& p, const Vec3& d) {
  sf far = 0.0f;
  for (int i : {0, 2, 3, 4, 5}) {
    const Vec4& n = planes[i];
    const sf side = (sf(n.y) * p.y + sf(n.x) * p.x) + (sf(n.z) * p.z + n.w);
    if (side >= 0.0f) continue;  // vcomiss / jae: a NaN counts as behind
    const sf along = i == 0 ? (sf(n.y) * d.y + sf(n.x) * d.x) + sf(n.z) * d.z : (sf(n.x) * d.x + sf(n.y) * d.y) + sf(n.z) * d.z;
    far = fmax_sse(-(side / along), far);
  }
  return float(far);
}

FitOut ZoomFit(uint8_t* m, const FitIn& in, FitWorld& world) {
  FitOut out;
  if (!in.entry) return out;
  const FitEntry& e = *in.entry;
  out.ran = true;
  for (int l = 0; l < 3; l++) out.state[l].assign(e.rules[l].size(), 0);
  float fit = -1.0f;
  wr<float>(m, kRuleFit, -1.0f);
  int firstDefault = -1, firstClose = -1;
  const auto speedOf = [&](int list, size_t i) {
    if (e.rules[list][i].overrideSpeed) out.speedList = list, out.speedIndex = int(i);
  };
  for (size_t i = 0; i < e.rules[0].size(); i++) {
    if (firstDefault >= 0) continue;
    if (!world.Applies(0, int(i))) {
      out.state[0][i] = 2;
      continue;
    }
    if (world.Act(0, int(i), fit)) {
      wr<float>(m, kRuleFit, fit);
      speedOf(0, i);
    }
    firstDefault = int(i), out.state[0][i] = 1;
  }
  for (size_t i = 0; i < e.rules[1].size(); i++) {
    if (firstClose >= 0) continue;
    if (!world.Applies(1, int(i))) {
      out.state[1][i] = 2;
      continue;
    }
    if (world.Act(1, int(i), fit)) speedOf(1, i);
    firstClose = int(i), out.state[1][i] = 1;
  }
  if (firstClose >= 0 && !m[kCloseMode]) wr<double>(m, kCloseModeStart, in.now);
  if (firstClose < 0 && m[kCloseMode]) wr<double>(m, kCloseModeEnd, in.now);
  m[kCloseMode] = firstClose >= 0;
  for (size_t i = 0; i < e.rules[2].size(); i++) {
    if (!world.Applies(2, int(i))) {
      out.state[2][i] = 2;
      continue;
    }
    if (world.Act(2, int(i), fit)) speedOf(2, i);
    out.state[2][i] = 1;
  }
  sf distance = fit >= 0.0f ? fit : e.defaultDistance;
  const FitRule* rule = firstClose >= 0 ? &e.rules[1][size_t(firstClose)] : firstDefault >= 0 ? &e.rules[0][size_t(firstDefault)] : nullptr;
  const sf bonus = rule && rule->overrideBonus ? rule->bonus : e.defaultBonus;
  if (bonus > 0.0f) {
    const Frustum& fr = in.frustum;
    const Vec3 pivot = rd<Vec3>(m, kPivot);
    Mat4 frame = rd<Mat4>(m, kFrameMatrix);
    frame.r[3] = {pivot.x, pivot.y, pivot.z, 1.0f};
    Vec4 planes[6];
    FrustumPlanes(frame, fr.nearDist, fr.farDist, fr.left, float(-sf(fr.right)), fr.top, float(-sf(fr.bottom)), planes);
    const Vec3 forward{frame.r[2].x, frame.r[2].y, frame.r[2].z};
    const sf reach = sf(e.offScreenMaxIgnore) * e.offScreenMaxIgnore;
    sf nearest = 1.0e30f;  // .rdata 0x52f96c0
    const uint32_t count = rd<uint32_t>(m, kTargetCount);  // not capped here: 0x9975b0 builds at most 32
    for (uint32_t t = 0; t < count && kTargets + 0x24 * size_t(t) + 0x18 <= kMoverSize; t++) {
      Vec3 p = rd<Vec3>(m, kTargets + 0x24 * size_t(t) + 0xc);
      p.y = float(sf(1.0f) + p.y);
      const sf dy = sf(p.y) - pivot.y, dx = sf(p.x) - pivot.x, dz = sf(p.z) - pivot.z;
      const sf sq = (dy * dy + dx * dx) + dz * dz;
      if (sq >= reach) continue;  // vcomiss / jae: a NaN is fitted
      nearest = fmin_sse(sf(PlaneFit(planes, p, forward)), nearest);
    }
    if (!(nearest >= 1.0e30f) && nearest > distance) distance = distance + fmin_sse(nearest - distance, bonus);
  }
  wr<float>(m, kFitDistance, float(distance));
  return out;
}

}  // namespace msm2::combatcam

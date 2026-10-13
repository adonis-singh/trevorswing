// Camera2::CombatCameraMover (msm2/combat_camera.h, docs/re/combat-camera.md). Every comparison follows the instruction the exe uses (vcomiss with
// jb / ja / jbe: an unordered compare sets CF and ZF); tests/camera/combat_camera_oracle.cpp checks the words against the exe.
#include "msm2/combat_camera.h"

#include <cstring>

#include "msm2/camera.h"
#include "msm2/hit_effects.h"
#include "msm2/math.h"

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

}  // namespace msm2::combatcam

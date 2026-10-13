// WallHitTrajectoryCheck's query side (msm2/wall_trajectory.h): 0x62c030, 0x62bcb0, 0x62ba30, 0x62b210, 0x62c820, 0x62de60, from the disassembly.
#include <cmath>
#include <cstring>

#include "msm2/math.h"
#include "msm2/ranged_target.h"
#include "msm2/wall_trajectory.h"

namespace msm2::botstate {
namespace {

template <class T> T At(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float F(const uint8_t* p, size_t off) { return At<float>(p, off); }
float Abs(float v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v) & 0x7fffffffu); }
float MaxSS(float a, float b) { return a > b ? a : b; }  // vmaxss dst, a, b: b on an unordered pair

constexpr size_t kA = 0x48, kB = 0x94, kC = 0xe0, kD = 0x12c, kE = 0x178, kRecords = 0x1c4, kBlock = 0x4c, kFeature = 0x70c;
constexpr size_t kPoint = 0x1c, kNormal = 0x28, kValid = 0x34, kFraction = 0x38, kDistance = 0x3c, kEntity = 0x40;

// The entity tests of the sticks and of kind 7: an entity whose component 0xbe27550 has +0x3d6 <= 1 or == 7, or whose 0xad98650 has +0x4c set, refuses.
bool EntityRefuses(const uint8_t* block, TrajectoryEnv& env) {
  const uint64_t actor = env.Actor(block + kEntity);
  if (!actor) return false;
  if (const uint8_t* a = env.Component(actor, 0xbe27550)) {
    const uint16_t w = At<uint16_t>(a, 0x3d6);
    if (w <= 1 || w == 7) return true;
  }
  const uint8_t* b = env.Component(actor, 0xad98650);
  return b && b[0x4c] != 0;
}

// The probe's height at a fraction: (+0x6e8 - +0x6f4) * fraction + +0x6f4.
float HeightAt(const uint8_t* c, float fraction) {
  const float h0 = F(c, 0x6f4);
  return (F(c, 0x6e8) - h0) * fraction + h0;
}

}  // namespace

float TrajectoryGroundUnder(const uint8_t* c, const uint8_t* b, bool stopPast, float extra) {
  const float sx = F(b, 4), sz = F(b, 0xc);
  float dx = sx - F(b, 0x10), dz = sz - F(b, 0x18);
  const float dy = F(b, 8) - F(b, 0x14);
  const float m = MaxSS(MaxSS(Abs(dz), Abs(dy)), Abs(dx));
  float len = 0.0f;
  if (m > 0.0f) {
    const float inv = 1.0f / m;
    dx = dx * inv;
    const float ny = dy * inv, nz = dz * inv;
    const float s = std::sqrt((ny * ny + dx * dx) + nz * nz);
    len = s * m;
    const float r = 1.0f / s;
    dx = dx * r, dz = nz * r;
  }
  const float t = len * F(b, kFraction) + extra;
  const float px = dx * t + sx, pz = dz * t + sz;
  const float rx0 = F(c, kRecords + 4), rz0 = F(c, kRecords + 0xc);
  const uint32_t count = At<uint32_t>(c, 0x6c4);
  uint32_t best = 0x10;
  float bestD = 0.0f;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* rec = c + kRecords + size_t(i) * kBlock;
    const float rx = F(rec, 4), rz = F(rec, 0xc);
    const float v = (rz - rz0) * (rz - pz) + (rx - rx0) * (rx - px);
    if (stopPast) {
      if (v > 0.0f) break;
    } else if (!(v > 0.0f)) {
      continue;
    }
    const float ex = px - rx, ez = pz - rz;
    const float mm = MaxSS(Abs(ez), Abs(ex));
    const float inv = 1.0f / mm;
    const float a = ex * inv, e = ez * inv;
    const float d0 = std::sqrt(e * e + a * a) * mm;
    const float d = 0.0f < mm ? d0 : 0.0f;
    if (!(d > F(c, 0x6bc))) continue;
    if (best != 0x10 && d >= bestD) continue;
    bestD = d, best = i;
  }
  if (best == 0x10) return F(c, 0x6fc);
  const uint8_t* rec = c + kRecords + size_t(best) * kBlock;
  return rec[kValid] ? F(rec, 0x20) : F(rec, 0x14);
}

bool TrajectoryInTime(const uint8_t* c, float fraction, float floor, float span, TrajectoryEnv& env) {
  if (!c[0x6c9]) return true;
  const float dt = env.Dt();
  if (!(span > 0.0f)) return true;
  return MaxSS(dt, floor) / span >= fraction;
}

void TrajectoryWriteFeature(uint8_t* c, const uint8_t* b, uint32_t kind, float limit, TrajectoryEnv& env) {
  std::memcpy(c + kFeature, b + kPoint, 12);
  std::memcpy(c + kFeature + 0xc, b + kNormal, 12);
  std::memcpy(c + kFeature + 0x24, b + kEntity, 8);
  std::memcpy(c + kFeature + 0x30, b + 0x48, 2);
  std::memcpy(c + kFeature + 0x18, c + 0x6a8, 12);
  std::memcpy(c + kFeature + 0x2c, c + 0x6b4, 4);
  Put<uint32_t>(c, kFeature + 0x34, kind);
  Vec3 n = At<Vec3>(c, kFeature + 0xc);
  if (limit > 0.0f) {
    if (Abs(n.y) > limit) {
      const float yaw = Atan2(n.x, n.z);
      const float a = env.Asin(limit);
      const float pitch = 0.0f <= n.y ? a : -a;
      n = FromYawNegPitch(yaw, -pitch, 1.0f);
    }
  } else {
    Put<float>(c, kFeature + 0x10, 0.0f);
    n = Norm(At<Vec3>(c, kFeature + 0xc));
  }
  Put<Vec3>(c, kFeature + 0xc, n);
}

namespace {

// The two sticks' common tail from the chosen block on: the normal's range, the chest and hit heights over the ground, (the low stick's own tests between,) the
// entity, the point, the time test and the feature.
bool StickHeights(const uint8_t* c, const uint8_t* blk, float* ground) {
  const float ny = F(blk, kNormal + 4);
  if (!(ny > -0.8f)) return false;  // 0x5335e90
  if (ny >= 0.71f) return false;    // 0x532b098
  const float h = HeightAt(c, F(blk, kFraction));
  const float g = TrajectoryGroundUnder(c, blk, true, 0.0f);
  const float need = c[0x701] ? F(c, 0x708) : F(c, 0x704);
  if (h - g < need || std::isunordered(h - g, need)) return false;
  const float up = F(blk, 0x20) - g;
  if (up < 0.75f || std::isunordered(up, 0.75f)) return false;
  *ground = g;
  return true;
}
bool StickFinish(uint8_t* c, const uint8_t* blk, uint32_t kind, bool* inTime, TrajectoryEnv& env) {
  if (EntityRefuses(blk, env)) return false;
  if (env.PointRefused(blk + kPoint)) return false;
  *inTime = TrajectoryInTime(c, F(blk, kFraction), F(c, 0x6dc), F(c, 0x6cc), env);
  TrajectoryWriteFeature(c, blk, kind, 0.258f, env);  // 0x5335e8c
  return true;
}

}  // namespace

bool TrajectoryLowStick(uint8_t* c, bool* inTime, TrajectoryEnv& env) {
  *inTime = false;
  const bool a = c[kA + kValid] != 0, b = c[kB + kValid] != 0;
  if (!a && !b) return false;
  const uint8_t* blk = c + (b ? kB : kA);
  float g;
  if (!StickHeights(c, blk, &g)) return false;
  if (a && b && F(c, kB + kDistance) - F(c, kA + kDistance) > 0.25f) return false;
  if (c[kC + kValid] && !(F(c, kC + kDistance) - F(blk, kDistance) > 0.25f)) {
    // the upper block met something at this distance: only a flat top less than 1.2 above the ground lets the low stick pass
    const float top = F(c, kC + 0x20) - g;
    if (top >= 1.2f) return false;                     // 0x52f995c
    if (0.5f >= F(c, kC + kNormal + 4)) return false;  // 0x52f7df0
  }
  return StickFinish(c, blk, 5, inTime, env);
}

bool TrajectoryHighStick(uint8_t* c, bool* inTime, TrajectoryEnv& env) {
  *inTime = false;
  const bool b = c[kB + kValid] != 0, cc = c[kC + kValid] != 0;
  if (!b && !cc) return false;
  const float ct = F(c, kC + kFraction);
  const uint8_t* blk = c + (ct > F(c, kB + kFraction) ? kB : kC);  // cmovbe: C unless its fraction is above B's
  if (b && cc) {
    const float h = HeightAt(c, ct);
    const float g = TrajectoryGroundUnder(c, c + kC, true, 0.0f);
    const bool high = h - g >= F(c, 0x704);
    const float apart = Abs(F(c, kB + kDistance) - F(c, kC + kDistance));
    if (!high) blk = c + kB;
    else if (!(apart >= 0.25f)) blk = c + kC;
  }
  float g;
  if (!StickHeights(c, blk, &g)) return false;
  return StickFinish(c, blk, 6, inTime, env);
}

const uint8_t* TrajectoryQuery(uint8_t* c, uint32_t mask, bool webbedKind, float minHighChest, float minLowChest, TrajectoryEnv& env) {
  if (!c[0x6c8]) return nullptr;
  const float moverHeight = env.MoverHeight();
  Put<float>(c, 0x6fc, env.ActorY() - moverHeight);
  const float upY = env.SideJointUpY();
  c[0x701] = webbedKind;
  c[0x700] = upY > 0.3f;  // 0x52f7dec
  Put<float>(c, 0x704, minHighChest);
  Put<float>(c, 0x708, minLowChest);
  const uint8_t* const feature = c + kFeature;
  if (mask & 0x80) {
    // kind 7: block E's surface faces down (normal y at most -0.8)
    if (c[kE + kValid] && F(c, kE + kNormal + 4) <= -0.8f && !EntityRefuses(c + kE, env) && !env.PointRefused(c + kE + kPoint)) {
      const bool ok = TrajectoryInTime(c, F(c, kE + kFraction), F(c, 0x6dc), F(c, 0x6cc), env);
      TrajectoryWriteFeature(c, c + kE, 7, 0.0f, env);
      Put<float>(c, kFeature + 0xc, 0.0f);
      Put<float>(c, kFeature + 0x10, -1.0f);
      Put<float>(c, kFeature + 0x14, 0.0f);
      return ok ? feature : nullptr;
    }
  }
  bool inTime = false;
  if ((mask & 0x20) && TrajectoryLowStick(c, &inTime, env)) return inTime ? feature : nullptr;
  if ((mask & 0x40) && TrajectoryHighStick(c, &inTime, env)) return inTime ? feature : nullptr;
  const auto finish = [&](size_t block, uint32_t kind, bool ok) {
    TrajectoryWriteFeature(c, c + block, kind, 0.0f, env);
    return ok ? feature : nullptr;
  };
  const bool a = c[kA + kValid] != 0;
  if ((mask & 0x10) && a && !c[kD + kValid] && !(-1.0f > F(c, 0x6ac))) {
    // kind 4: the bot travels at 4 m/s or more
    const float vx = F(c, 0x6a8), vz = F(c, 0x6b0);
    const float m = MaxSS(Abs(vx), Abs(vz));
    const float inv = 1.0f / m;
    const float x = inv * vx, z = inv * vz;
    const float s0 = std::sqrt(z * z + x * x) * m;
    const float speed = 0.0f < m ? s0 : 0.0f;
    if (speed >= 4.0f) {  // 0x52f959c
      const float t = F(c, kA + kFraction);
      const float g = TrajectoryGroundUnder(c, c + kA, true, 0.0f);
      const float h = HeightAt(c, t);
      bool pass = h - g >= F(c, 0x704);
      if (pass && c[kC + kValid] && !(F(c, kC + kDistance) - F(c, kA + kDistance) > 1.5f)) {  // 0x53059b0
        if (F(c, kC + 0x20) - g >= 1.25f) pass = false;                                       // 0x5326b10
        else if (0.5f >= F(c, kC + kNormal + 4)) pass = false;
      }
      if (pass) return finish(kA, 4, TrajectoryInTime(c, t, F(c, 0x6d0), F(c, 0x6cc), env));
    }
  }
  if ((mask & 8) && a && c[kB + kValid] && c[0x700]) {
    const float g = TrajectoryGroundUnder(c, c + kA, true, 0.0f);
    const float h = HeightAt(c, F(c, kA + kFraction));
    bool pass = h - g >= F(c, 0x704);
    const float bd = F(c, kB + kDistance);
    if (pass && bd - F(c, kA + kDistance) > 0.33f) pass = false;  // 0x530c284
    if (pass && F(c, kB + 0x20) - g > 1.1f) pass = false;         // 0x53059ac
    if (pass && c[kC + kValid] && !(F(c, kC + kDistance) - bd > 0.25f)) {
      if (F(c, kC + 0x20) - g >= 1.2f) pass = false;
      else if (0.5f >= F(c, kC + kNormal + 4)) pass = false;
    }
    if (pass) return finish(kA, 3, TrajectoryInTime(c, F(c, kA + kFraction), F(c, 0x6e0), F(c, 0x6cc), env));
  }
  if ((mask & 6) && c[kC + kValid] && !(a && F(c, kC + kDistance) - F(c, kA + kDistance) > 0.25f)) {
    // kinds 1 / 2: block C, with the flatter of B's and C's normals
    Vec3 n = At<Vec3>(c, kC + kNormal);
    if (c[kB + kValid] && !(Abs(F(c, kB + kNormal + 4)) >= Abs(F(c, kC + kNormal + 4)))) n = At<Vec3>(c, kB + kNormal);
    if (!(Abs(n.y) > 0.5f)) {
      const float g = TrajectoryGroundUnder(c, c + kC, true, 0.0f);
      const float over = HeightAt(c, F(c, kC + kFraction)) - g;
      const float top = F(c, kC + 0x20) - g;
      const float need = F(c, 0x704);
      if (top > need && over > need) {
        const bool ok = TrajectoryInTime(c, F(c, kC + kFraction), F(c, 0x6d4), F(c, 0x6cc), env);
        TrajectoryWriteFeature(c, c + kC, over >= 2.0f ? 2 : 1, 0.0f, env);
        Put<Vec3>(c, kFeature + 0xc, n);
        return ok ? feature : nullptr;
      }
    }
  }
  if ((mask & 1) && a) {
    const float t = F(c, kA + kFraction);
    const float h = HeightAt(c, t);
    const float g = TrajectoryGroundUnder(c, c + kA, true, 0.0f);
    if (!(h - g > 1.0f) && !(Abs(F(c, kA + kNormal + 4)) >= 0.5f) && !(h - F(c, kA + 0x20) >= 0.5f))
      return finish(kA, 0, TrajectoryInTime(c, t, F(c, 0x6d8), F(c, 0x6cc), env));
  }
  return nullptr;
}

void TrajectorySeed(uint8_t* c, const Vec3& displacement, const Vec3& velocity, float gravity) {
  Vec3 d = displacement;
  if (c[0x684]) {
    const Vec3 old = At<Vec3>(c, 0x688);
    const float fresh = (d.x * d.x + d.y * d.y) + d.z * d.z, kept = (old.x * old.x + old.y * old.y) + old.z * old.z;
    if (!(fresh > kept)) d = old;
  }
  Put<Vec3>(c, 0x688, d);
  Put<Vec3>(c, 0x694, velocity);
  Put<float>(c, 0x6a0, gravity);
  c[0x684] = 1;
}

void TrajectorySeedDistance(uint8_t* c, const Vec3& displacement, TrajectoryProbeEnv& env) {
  const uint8_t* mover = env.Mover();
  const float gravity = mover[0x716] ? F(mover, 0x61c) : 0.0f;
  const float t = F(c, 0x6cc);
  Vec3 velocity = displacement;
  if (t > 0.0f) {
    const float inv = 1.0f / t;
    velocity = {inv * displacement.x, inv * displacement.y, inv * displacement.z};
  }
  TrajectorySeed(c, displacement, velocity, gravity);
  c[0x6c9] = 0;
}

void TrajectoryDefaultSeed(uint8_t* c, const uint8_t* mover, DefaultSeedEnv& env) {
  Vec3 velocity = env.MoverVelocity();
  const float moverGravity = mover[0x716] ? F(mover, 0x61c) : 0.0f;
  float gravity, own;
  if (env.FlungState(&velocity, &own)) gravity = -own;                 // vxorps with the sign mask
  else if (env.KnockUpState(&velocity, &own)) gravity = -std::fabs(own);  // vandps, vxorps
  else gravity = env.ThirdState() ? 0.0f : moverGravity;
  const float t = F(c, 0x6cc);
  Vec3 d;
  d.y = ((t * t) * gravity) * 0.5f + velocity.y * t;
  d.x = velocity.x * t;
  d.z = t * velocity.z;
  if (c[0x684]) {
    const Vec3 old = At<Vec3>(c, 0x688);
    const float fresh = (d.y * d.y + d.x * d.x) + d.z * d.z, kept = (old.x * old.x + old.y * old.y) + old.z * old.z;
    if (!(fresh > kept)) d = old;  // vcomiss fresh, kept; jbe: an unordered pair keeps the old one
  }
  Put<Vec3>(c, 0x688, d);
  Put<Vec3>(c, 0x694, velocity);
  Put<float>(c, 0x6a0, gravity);
  c[0x684] = 1;
  c[0x6c9] = 1;
}

void TrajectorySeedVelocity(uint8_t* c, const Vec3& velocity, float gravity) {
  const float t = F(c, 0x6cc);
  Vec3 d;
  d.x = t * velocity.x;
  d.z = t * velocity.z;
  d.y = (t * t) * (gravity * 0.5f) + t * velocity.y;
  if (c[0x684]) {
    const Vec3 old = At<Vec3>(c, 0x688);
    const float fresh = (d.y * d.y + d.x * d.x) + d.z * d.z, kept = (old.x * old.x + old.y * old.y) + old.z * old.z;
    if (!(fresh > kept)) d = old;
  }
  Put<Vec3>(c, 0x688, d);
  Put<Vec3>(c, 0x694, velocity);
  Put<float>(c, 0x6a0, gravity);
  c[0x684] = 1;
  c[0x6c9] = 1;
}

void TrajectoryIssue(uint8_t* c, const Vec3& a, const Vec3& velocity, float gravity, TrajectoryProbeEnv& env) {
  c[0x6a4] = 1, c[0x6a5] = 0;
  Vec4 rows[4];
  env.ActorRows(rows);
  const uint8_t* mover = env.Mover();
  const Vec3 pos{rows[3].x, rows[3].y, rows[3].z};
  const Vec3 joint = env.SideJoint();
  Vec3 off;
  if (mover[0x89]) {
    off = At<Vec3>(mover, 0x4c);
  } else {
    const float lx = F(mover, 0x4c), ly = F(mover, 0x50), lz = F(mover, 0x54);
    off.x = (lx * rows[0].x + ly * rows[1].x) + lz * rows[2].x;
    off.y = (lx * rows[0].y + ly * rows[1].y) + lz * rows[2].y;
    off.z = (lx * rows[0].z + ly * rows[1].z) + lz * rows[2].z;
  }
  const float sz = pos.z + off.z, sy = pos.y + off.y, sx = pos.x + off.x;
  Put<Vec3>(c, 0x6a8, velocity);
  Put<uint32_t>(c, 0x6b8, At<uint32_t>(mover, 0x78));
  Put<float>(c, 0x6bc, MaxSS(F(mover, 0xa4), 0.1f));
  Put<uint32_t>(c, 0x6b4, __builtin_bit_cast(uint32_t, gravity) | 0x80000000u);  // -|gravity|
  Put<uint32_t>(c, 0x6c4, 0);
  Put<Vec3>(c, 0x6f0, joint);
  const float ez = joint.z + a.z, ey = joint.y + a.y, ex = joint.x + a.x;
  Put<float>(c, 0x6e4, ex), Put<float>(c, 0x6e8, ey), Put<float>(c, 0x6ec, ez);
  float len = 0.0f;
  Vec3 dir{0.0f, 0.0f, 0.0f};
  if (Abs(a.x) > 1e-4f || Abs(a.y) > 1e-4f || Abs(a.z) > 1e-4f) dir = rt::NormalizeLength(a, &len);  // 0x55a600
  env.QueryBegin();
  const float h = F(c, 0x6b8);
  const float low = h + pos.y;
  const auto block = [&](size_t at, float y) {
    Put<float>(c, at + 4, sx), Put<float>(c, at + 8, y), Put<float>(c, at + 0xc, sz);
    Put<float>(c, at + 0x10, ex), Put<float>(c, at + 0x14, y), Put<float>(c, at + 0x18, ez);
  };
  block(kA, low + 0.2f);
  block(kB, 1.0f + pos.y);
  const float yC = MaxSS(low + 1.1f, sy);
  block(kC, yC);
  const float yD = yC + 0.4f;
  Put<float>(c, kD + 4, sx), Put<float>(c, kD + 8, yD), Put<float>(c, kD + 0xc, sz);
  const Vec3 n = Norm(a);
  const float dz = h * n.z + ez, dy = h * n.y + ey, dx = h * n.x + ex;
  (void)dy;  // written and replaced by the block's height
  Put<float>(c, kD + 0x10, dx), Put<float>(c, kD + 0x14, yD), Put<float>(c, kD + 0x18, dz);
  const float lowE = (h + pos.y) + 0.2f;
  Put<float>(c, kE + 4, pos.x), Put<float>(c, kE + 8, lowE < joint.y ? lowE : joint.y), Put<float>(c, kE + 0xc, pos.z);
  Put<float>(c, kE + 0x10, ex), Put<float>(c, kE + 0x14, ey), Put<float>(c, kE + 0x18, ez);
  if (len > 1e-4f) {
    Put<uint32_t>(c, kA, env.Sweep(c + kA + 4, c + kA + 0x10, h));
    Put<uint32_t>(c, kB, env.Sweep(c + kB + 4, c + kB + 0x10, 0.25f));
    Put<uint32_t>(c, kC, env.Sweep(c + kC + 4, c + kC + 0x10, F(c, 0x6b8)));
    Put<uint32_t>(c, kD, env.Sweep(c + kD + 4, c + kD + 0x10, F(c, 0x6b8)));
    if (dir.y > 0.707f) {
      c[0x6a5] = 1;
      Put<uint32_t>(c, kE, env.Sweep(c + kE + 4, c + kE + 0x10, F(c, 0x6b8)));
    }
  }
  const float total = len + 1.0f;
  const Vec3 along = Norm(a);
  const Vec3 p = env.ActorPosition();
  const float top = F(c, kC + 8);
  // ceil(total / radius) as cvttss2si makes it (out of range: the low word of the 64-bit indefinite, 0), at least 3 (unsigned), at most 16 (signed)
  const float rounded = std::ceil(total / F(c, 0x6bc));
  const uint32_t raw = rounded >= -9.2e18f && rounded < 9.2e18f ? uint32_t(uint64_t(int64_t(rounded))) : 0u;
  const uint32_t atLeast = raw > 3 ? raw : 3;
  const uint32_t count = int32_t(atLeast) < 16 ? atLeast : 16;
  Put<uint32_t>(c, 0x6c4, count);
  Put<float>(c, 0x6c0, total / float(uint64_t(uint32_t(count - 1))));
  env.GroundQueryBegin();
  for (uint32_t i = 0; i < At<uint32_t>(c, 0x6c4); ++i) {
    const float far = float(uint64_t(i)) * F(c, 0x6c0);
    const float q = (along.x * along.x + along.y * along.y) + along.z * along.z;
    const float k = far / std::sqrt(q);
    const bool small = q < 1e-15f;
    const float z = (small ? 0.0f : along.z * k) + p.z;
    const float y = (small ? 0.0f : along.y * k) + top;
    const float x = (small ? far : along.x * k) + p.x;
    uint8_t* rec = c + kRecords + size_t(i) * kBlock;
    Put<float>(rec, 4, x), Put<float>(rec, 8, y), Put<float>(rec, 0xc, z);
    Put<float>(rec, 0x10, x), Put<float>(rec, 0x14, y - 5.0f), Put<float>(rec, 0x18, z);
    Put<uint32_t>(rec, 0, env.Sweep(rec + 4, rec + 0x10, F(c, 0x6bc)));
  }
  env.QueryEnd();
}

void TrajectoryUpdate(uint8_t* c, TrajectoryProbeEnv& env) {
  const float t = env.LookAhead();
  Put<float>(c, 0x6e0, t), Put<float>(c, 0x6cc, t);
  for (size_t off : {0x6d0, 0x6d4, 0x6d8, 0x6dc}) Put<float>(c, off, t);
  if (!c[0x684]) env.DefaultSeed();
  if (c[0x684] && !c[0x6a4]) TrajectoryIssue(c, At<Vec3>(c, 0x688), At<Vec3>(c, 0x694), F(c, 0x6a0), env);
  c[0x684] = 0;
}

namespace {

void ReadBlock(uint8_t* b, TrajectoryProbeEnv& env) {
  const uint64_t r = env.Result(b);
  if (!r) {
    b[kValid] = 0;
    Put<uint32_t>(b, kEntity, 0);
    Put<float>(b, kFraction, 1.0f);
    Put<float>(b, kDistance, 1e30f);
    return;
  }
  b[kValid] = 1;
  Put<float>(b, kFraction, env.Fraction(r));
  uint32_t handle = 0;
  if (env.Entity(r)) {
    const uint8_t* e = env.Entity(r);
    handle = (uint32_t(At<uint16_t>(e, 8)) & 0x7ffu) << 20 | (At<uint32_t>(e, 0xc) & 0xfffffu);
  }
  Put<uint32_t>(b, kEntity, handle);
  Put<Vec3>(b, kNormal, env.Normal(r));
  Put<Vec3>(b, kPoint, env.Position(r));
  Put<uint32_t>(b, 0x48, env.Word18c0(r));
  Put<uint32_t>(b, 0x44, env.Word1920(r));
  const float dy = F(b, 8) - F(b, 0x20), dx = F(b, 4) - F(b, 0x1c), dz = F(b, 0xc) - F(b, 0x24);
  const float m = MaxSS(MaxSS(Abs(dz), Abs(dy)), Abs(dx));
  const float inv = 1.0f / m;
  const float x = inv * dx, y = inv * dy, z = inv * dz;
  const float d = std::sqrt((y * y + x * x) + z * z) * m;
  Put<float>(b, kDistance, 0.0f < m ? d : 0.0f);
}

}  // namespace

void TrajectoryReadResults(uint8_t* c, TrajectoryProbeEnv& env) {
  if (!c[0x6a4]) return;
  c[0x6c8] = 1, c[0x6a4] = 0;
  for (size_t at : {kA, kB, kC, kD, kE}) ReadBlock(c + at, env);
  for (uint32_t i = 0; i < At<uint32_t>(c, 0x6c4); ++i) ReadBlock(c + kRecords + size_t(i) * kBlock, env);
}

}  // namespace msm2::botstate

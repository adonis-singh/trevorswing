// HeroStateMeleeIntoCollision's own virtuals (msm2/state_melee_into_collision.h), from the disassembly of 0x124c280,
// 0x124c4c0, 0x124cc00, 0x124d6a0, 0x124d8e0, 0x124c480, 0x124c4a0 and 0x124cfb0.
#include "msm2/state_melee_into_collision.h"

#include <cstring>

namespace msm2::state {
namespace {

template <class T> T Rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
sf F(const uint8_t* p, size_t off) { return sf(Rd<float>(p, off)); }
sf Abs(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
sf Neg(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) ^ 0x80000000u); }
const sf kZero(0.0f), kOne(1.0f);
const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// The ground object's transform into +0x490: kept when the object is gone, the identity when it has no transform.
void GroundTransform(uint8_t* s, MeleeIntoCollisionEngine& e) {
  const uint8_t* t;
  if (!e.Entity(Rd<uint32_t>(s, 0x460), &t)) return;
  if (t) std::memcpy(s + 0x490, t, 0x40);
  else Wr(s, 0x490, kIdentity);
}

}  // namespace

void MeleeIntoCollisionWorld(uint8_t* s) {
  auto m = [&](int k) { return F(s, 0x490 + 4 * size_t(k)); };
  {
    const sf x = F(s, 0x4d0), y = F(s, 0x4d4), z = F(s, 0x4d8);
    const sf ox = (x * m(0) + y * m(4)) + (z * m(8) + m(12));
    const sf oy = (y * m(5) + x * m(1)) + (z * m(9) + m(13));
    const sf oz = (y * m(6) + x * m(2)) + (z * m(10) + m(14));
    Wr(s, 0x46c, float(oy)), Wr(s, 0x468, float(ox)), Wr(s, 0x470, float(oz));
  }
  {
    const sf x = F(s, 0x4dc), y = F(s, 0x4e0), z = F(s, 0x4e4);
    const sf oy = (y * m(5) + x * m(1)) + z * m(9);
    const sf oz = (y * m(6) + x * m(2)) + z * m(10);
    const sf ox = (m(0) * x + y * m(4)) + z * m(8);
    Wr(s, 0x474, float(ox)), Wr(s, 0x478, float(oy)), Wr(s, 0x47c, float(oz));
  }
  {
    const sf x = F(s, 0x4e8), y = F(s, 0x4ec), z = F(s, 0x4f0);
    const sf oy = (x * m(1) + y * m(5)) + z * m(9);
    const sf oz = (x * m(2) + y * m(6)) + z * m(10);
    const sf ox = (y * m(4) + x * m(0)) + z * m(8);
    Wr(s, 0x480, float(ox)), Wr(s, 0x484, float(oy)), Wr(s, 0x488, float(oz));
  }
}

void MeleeIntoCollisionEnter(uint8_t* s, const MeleeIntoCollisionData& d, MeleeIntoCollisionEngine& e) {
  std::memcpy(s + 0x45c, d.q18, 0xc);        // type, ground, body
  std::memcpy(s + 0x4d0, d.q64, 0x18);       // point, normal
  std::memcpy(s + 0x48c, d.q64 + 0x18, 4);   // material
  for (size_t k = 0; k < 0xc; k += 4) Wr(s, 0x4e8 + k, float(Neg(F(s, 0x4dc + k))));
  Wr(s, 0x490, kIdentity);
  const uint8_t* t;
  if (e.Entity(Rd<uint32_t>(s, 0x460), &t) && t) std::memcpy(s + 0x490, t, 0x40);
  MeleeIntoCollisionWorld(s);
  e.BaseEnter(d);
  uint8_t place[0x28];
  std::memcpy(place, s + 0x45c, 0xc);
  std::memcpy(place + 0xc, s + 0x4d0, 0x18);
  std::memcpy(place + 0x24, s + 0x48c, 4);
  e.UserPlace(place);
  if (e.ExactClass()) e.Vf29();
  e.WallThrashHelper();
}

void MeleeIntoCollisionVf25(uint8_t* s, MeleeIntoCollisionEngine& e) {
  e.BaseVf25();
  e.RemoveManager();
  const uint64_t targetActor = e.Target();
  const bool hasTarget = targetActor != 0;
  sf x, y, z;
  if (hasTarget) {
    const Vec3 hero = e.HeroPosition();
    const Vec3 target = e.TargetPosition(targetActor);
    z = sf(target.z) - sf(hero.z), y = sf(target.y) - sf(hero.y), x = sf(target.x) - sf(hero.x);
  } else {
    x = F(s, 0x144), y = F(s, 0x148), z = F(s, 0x14c);
  }
  y = y - y;
  {  // unit length (the height dropped)
    const sf m = fmax_sse(Abs(x), fmax_sse(Abs(z), Abs(y)));
    if (m > kZero) {
      const sf inv = kOne / m;
      const sf sz = inv * z, sy = inv * y, sx = x * inv;
      const sf q = kOne / sqrt_ss((sx * sx + sy * sy) + sz * sz);
      z = sz * q, y = sy * q, x = sx * q;
    }
  }
  const Vec3 toTarget = {float(x), float(y), float(z)};
  // toward the wall (minus its normal), but at most 10 degrees off the line to the target
  const Vec3 in = {float(Neg(F(s, 0x474))), float(Neg(F(s, 0x478))), float(Neg(F(s, 0x47c)))};
  Wr(s, 0x480, in);
  Quat q = QuatFromTo(toTarget, in);
  Vec3 axis;
  float angle;
  QuatToAxisAngle(q, &axis, &angle);
  angle = float(fmin_sse(fmax_sse(sf(angle), sf(FloatFromBits(0xbe32b8c2))), sf(FloatFromBits(0x3e32b8c2))));  // +- 0.174533 (.rdata 0x5428f0c, 0x5383988)
  q = AxisAngle(axis, angle);
  const Vec3 turned = Rotate(toTarget, q);
  sf dx(turned.x), dz(turned.z);
  {
    const sf m = fmax_sse(Abs(dx), fmax_sse(Abs(dz), kZero));
    if (m > kZero) {
      const sf inv = kOne / m;
      const sf sz = inv * dz, sx = inv * dx;
      const sf k = kOne / sqrt_ss(sx * sx + sz * sz);
      dz = k * sz, dx = k * sx;
    }
  }
  Vec3 dir = {float(dx), 0.0f, float(dz)};
  float travel;
  if (e.ClipTravel(&travel) && sf(travel) > kZero) dir = {float(Neg(dir.x)), float(Neg(dir.y)), float(Neg(dir.z))};
  Wr(s, 0x480, dir);
  Vec3 at = Rd<Vec3>(s, 0x468);
  at.y = hasTarget ? e.TargetPosition(targetActor).y : e.HeroPosition().y;
  const Mat4 anchor = BasisFromDirPos(at, dir, {0.0f, 1.0f, 0.0f});
  Wr(s, 0x458, e.AddManager(e.DamageSynced() ? 1u : 7u, hasTarget, anchor));
  const Mat4 inv = InverseAffine(Rd<Mat4>(s, 0x490));
  const sf i0(inv.r[0].x), i1(inv.r[0].y), i2(inv.r[0].z), i4(inv.r[1].x), i5(inv.r[1].y), i6(inv.r[1].z);
  const sf i8(inv.r[2].x), i9(inv.r[2].y), i10(inv.r[2].z), i12(inv.r[3].x), i13(inv.r[3].y), i14(inv.r[3].z);
  {
    const sf px = F(s, 0x468), py = F(s, 0x46c), pz = F(s, 0x470);
    Wr(s, 0x4d0, float((i4 * py + i0 * px) + (i8 * pz + i12)));
    Wr(s, 0x4d4, float((i5 * py + i1 * px) + (i9 * pz + i13)));
    Wr(s, 0x4d8, float((i6 * py + i2 * px) + (i10 * pz + i14)));
  }
  for (const size_t off : {size_t(0x474), size_t(0x480)}) {
    const sf vx = F(s, off), vy = F(s, off + 4), vz = F(s, off + 8);
    const size_t out = off == 0x474 ? 0x4dc : 0x4e8;
    Wr(s, out, float((i0 * vx + vy * i4) + vz * i8));
    Wr(s, out + 4, float((i1 * vx + i5 * vy) + i9 * vz));
    Wr(s, out + 8, float((i2 * vx + i6 * vy) + i10 * vz));
  }
}

void MeleeIntoCollisionUpdate(uint8_t* s, float dt, MeleeIntoCollisionEngine& e) {
  e.BaseUpdate(dt);
  GroundTransform(s, e);
  MeleeIntoCollisionWorld(s);
  if (uint8_t* anchor = e.ManagerAnchor()) {
    const Mat4 now = Rd<Mat4>(anchor, 0);
    Wr(anchor, 0, BasisFromDirPos({now.r[3].x, now.r[3].y, now.r[3].z}, Rd<Vec3>(s, 0x480), {0.0f, 1.0f, 0.0f}));
  }
}

void MeleeIntoCollisionVf30(const uint8_t* s, Vec3* disp, Vec3* face, uint8_t* flag, MeleeIntoCollisionEngine& e) {
  if (e.ManagerMotion(disp, face)) {
    *flag = 1;
    return;
  }
  // without a manager: the clip's root motion, turned so that it runs along the move's direction
  const uint8_t* t = e.ActorTransform();
  Vec3 up = {0.0f, 1.0f, 0.0f}, forward = {0.0f, 0.0f, 1.0f};
  if (t) {
    const sf sy = F(t, 0x74) > kZero ? kOne / F(t, 0x74) : kZero;
    up = {float(sy * F(t, 0x10)), float(sy * F(t, 0x14)), float(sy * F(t, 0x18))};
    forward = Rd<Vec3>(t, 0x20);
  }
  Quat rot;
  Vec3 move;
  e.GraphRoot(&rot, &move);
  *face = RotateInverse(forward, rot);
  const Mat3 b = BasisFromDirY(up, Rd<Vec3>(s, 0x480));
  const sf tx(move.x), ty(move.y), tz(move.z);
  const sf oy = (tx * sf(b.r[0].y) + ty * sf(b.r[1].y)) + tz * sf(b.r[2].y);
  const sf oz = (ty * sf(b.r[1].z) + tx * sf(b.r[0].z)) + tz * sf(b.r[2].z);
  const sf ox = (ty * sf(b.r[1].x) + tx * sf(b.r[0].x)) + tz * sf(b.r[2].x);
  *disp = {float(ox), float(oy), float(oz)};
}

void MeleeIntoCollisionExit(uint8_t*, MeleeIntoCollisionEngine& e) {
  e.BaseExit();
  e.ReleaseManager();
}

void MeleeIntoCollisionVf20(uint8_t*, MeleeIntoCollisionEngine& e) {
  e.BaseVf20();
  e.ReleaseManager();
}

void MeleeIntoCollisionVf42(uint8_t* s, MeleeIntoCollisionEngine& e) {
  e.BaseVf42();
  if (!e.Manager()) return;
  const int32_t count = Rd<int32_t>(s, 0x138);
  for (int32_t i = 0; i < count; ++i) e.ManagerRelease(Rd<uint32_t>(s, 0x130 + 4 * size_t(i)));
}

}  // namespace msm2::state

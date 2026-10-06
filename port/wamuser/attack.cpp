// HeroWAMUser's attack graph tags 0xfbb590 and its stance 0xfbb0a0 (msm2/wam_user.h).
#include <cstring>

#include "msm2/math.h"
#include "msm2/state_dodge_to_wall.h"
#include "msm2/wam_user.h"

namespace msm2::wamuser {

namespace {

template <class T> T Rd(const void* p, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v);
  return v;
}
template <class T> void Wr(void* p, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v); }

sf Abs(sf x) { return sf(__builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu)); }
// vmaxss a, b: a > b ? a : b (b when unordered).
sf Max(sf a, sf b) { return a > b ? a : b; }

struct Location final : state::CombatLocationCalls {
  AttackTagsEnv& e;
  explicit Location(AttackTagsEnv& env) : e(env) {}
  bool Macro(uint32_t mask) override { return e.Macro(mask); }
  const uint8_t* BeamIdle() override { return e.BeamIdle(); }
  bool WallGrasp() override { return e.WallGrasp(); }
  float MoverF6dc() override { return e.MoverContactTime(); }
};

}  // namespace

void SetStance(HeroWAMUser& u, uint32_t stance, AttackTagsEnv& e) {
  e.SetTag(0x3b8958d4, stance);
  Wr<uint32_t>(&u, 0x124, stance);
}

void AttackTags(HeroWAMUser& u, uint64_t target, const float dir[3], uint32_t move, bool stance, AttackTagsEnv& e) {
  bool range = true;
  if (const uint8_t* m = e.Move(move)) {
    const uint8_t* def = Rd<const uint8_t*>(m, 0x90);
    const void* hst = Rd<const void*>(def, 0x258);
    if (e.IsA(hst, 0xc6aa87cb) && Rd<const void*>(def, 0x258)) {
      stance = false;
    } else {
      const uint64_t f = Rd<uint64_t>(m, 0xd0);
      if (((f >> 13) & 1) || ((f >> 12) & 1)) range = false;
    }
  }
  const sf zero = 0.0f, one = 1.0f;
  sf dx = dir[0], dy = dir[1], dz = dir[2];
  if (target) {
    const Vec3 h = e.HeroPosition();
    const Vec3 t = e.TargetPosition(target);
    dx = sf(t.x) - sf(h.x);
    dz = sf(t.z) - sf(h.z);
    dy = sf(t.y) - sf(h.y);
  }
  // BasisFromDirectionPos 0x311dad0(out, hero position, user +0xe0, up (0, 1, 0)).
  const Mat4 b = BasisFromDirPos(e.HeroPosition(), Rd<Vec3>(&u, 0xe0), Vec3{0.0f, 1.0f, 0.0f});
  sf side = (dy * sf(b.r[0].y) + dx * sf(b.r[0].x)) + dz * sf(b.r[0].z);
  sf fwd = (dy * sf(b.r[2].y) + dx * sf(b.r[2].x)) + dz * sf(b.r[2].z);
  const sf fwdRaw = fwd;
  {
    const sf m = Max(Max(Abs(fwd), zero), Abs(side));
    if (m > zero) {
      const sf k = one / m;
      const sf y4 = k * fwd, y3 = k * side;
      const sf r = sqrt_ss(y4 * y4 + y3 * y3);
      const sf kk = one / r;
      side = kk * y3;
      fwd = kk * y4;
    }
  }
  uint32_t dirTag;
  if (fwd > sf(0.707f)) {
    dirTag = 0x3444af63;
  } else {
    uint32_t a, c;
    if (fwdRaw >= sf(-0.5f)) {
      a = 0xeef2044b;
      c = 0x13eb3383;
    } else {
      a = 0x609b31a4;
      c = 0x9d82066c;
    }
    dirTag = side < zero || side.v != side.v ? a : c;  // cmovb (unordered sets CF)
  }
  e.SetTag(0x4548da6, dirTag);
  if (target) {
    const Vec3 h = e.HeroPosition();
    const Vec3 t = e.TargetPosition(target);
    sf tz = sf(t.z) - sf(h.z);
    sf tx = sf(t.x) - sf(h.x);
    const sf m = Max(Max(Abs(tz), zero), Abs(tx));
    if (m > zero) {
      const sf k = one / m;
      const sf x3 = k * tx, z4 = k * tz;
      const sf r = sqrt_ss(z4 * z4 + x3 * x3);
      const sf kk = one / r;
      tx = kk * x3;
      tz = kk * z4;
    }
    sf fy = zero, fz = one, fx = zero;
    if (const uint8_t* tr = e.TargetTransform(target)) {
      const sf sc = Rd<float>(tr, 0x78);
      const sf k = sc > zero ? one / sc : zero;
      fy = k * sf(Rd<float>(tr, 0x24));
      fz = k * sf(Rd<float>(tr, 0x28));
      fx = k * sf(Rd<float>(tr, 0x20));
    }
    const sf dot = (tx * fx + fy * zero) + fz * tz;
    e.SetTag(0xd2af81f0, dot > zero ? 0xcb6bc5dbu : 0x85e3862cu);  // cmovbe (unordered: 0x85e3862c)
  }
  if (range) {
    sf lo = 2.5f, hi = 2.5f, dist = zero;
    if (const uint8_t* m = e.Move(move)) {
      const uint8_t* def = Rd<const uint8_t*>(m, 0x90);
      lo = Rd<float>(def, 0x198);
      hi = Rd<float>(def, 0x19c);
    }
    if (target) {
      const Vec3 h = e.HeroPosition();
      const Vec3 t = e.TargetPosition(target);
      const sf ry = sf(t.y) - sf(h.y), rx = sf(t.x) - sf(h.x), rz = sf(t.z) - sf(h.z);
      const sf m = Max(Max(Abs(rz), Abs(ry)), Abs(rx));
      const sf k = one / m;
      const sf y = k * ry, z = k * rz, x = k * rx;
      const sf s = (y * y + x * x) + z * z;
      const sf len = sqrt_ss(s) * m;
      dist = zero < m ? len : zero;
    }
    uint32_t tag;
    if (dist > lo) {
      tag = hi > dist ? 0x41974eu : 0x3b482ae0u;
    } else {
      tag = 0xbe49abbe;
    }
    if ((Rd<uint32_t>(&u, 0xec) >> 6) & 1) tag = 0x3b482ae0;
    e.SetTag(0x7e41973b, tag);
    e.SetFloat(0xe69327f1, float(dist));
  }
  if (stance) {
    Location l(e);
    SetStance(u, state::CombatLocation(l), e);
  }
  e.SetTag(0xd86b4289, target ? 0xfd719b99u : 0xf06d4e57u);
  uint32_t kind = 0x19fdf677;
  if (target) {
    uint32_t t;
    if (e.TargetTag(target, &t)) kind = t;
  }
  e.SetTag(0x1f389aec, kind);
  e.SetTag(0xb3fcf4f3, Rd<uint32_t>(&u, 0x128));
  e.TrackerFallMode0();
  e.TrackerF146();
}

}  // namespace msm2::wamuser

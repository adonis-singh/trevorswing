#include <cstring>

#include "msm2/ledge.h"
#include "msm2/zip_target.h"

namespace msm2::zip {

namespace {

Vec3 Flat(XZ d) { return {float(d.x), 0.0f, float(d.z)}; }

// (z, 0, -x) of d normalized, with m = vmaxss(|z|, vmaxss(|-x|, 0)) (0x1141f36).
Vec3 SideZFirst(const Vec3& d) {
  const float a = -d.x, z = d.z;
  const float m = fmax_sse(fabs_bits(z), fmax_sse(fabs_bits(a), 0.0f));
  if (!(m > 0.0f)) return {z, 0.0f, a};
  const sf k = sf(1.0f) / m;
  const sf zs = k * z, as = sf(a) * k;
  const sf k2 = sf(1.0f) / sqrt_ss(as * as + zs * zs);
  return {float(k2 * zs), 0.0f, float(k2 * as)};
}

}  // namespace

void ContextFlagsPreAim(TargetingCtx& t, TargetingFlags& fl, const ContextInputs& in) {
  t.f23c = in.mover_716 == 0;
  t.f23d = in.htm && in.htm_387d0;
  uint8_t* raw = reinterpret_cast<uint8_t*>(&t);
  raw[0x248 - 0x40] = in.htm && in.htm_389b0;
  t.f245 = in.rt_down;
  t.f242 = (in.tracker_76f >> 5) & 1;
  fl.f1503f = in.aim_assist;
  t.f243 = in.cam_68;
  auto macro = [&](uint32_t mask) -> uint8_t { return (in.macro & mask) != 0; };
  t.f235 = macro(0x4);
  t.f237 = macro(0x4000);
  t.f238 = macro(0x10000);
  t.f239 = macro(0x40000);
  t.f23b = macro(0x80000);
  t.f23a = macro(0x100000);
  t.f234 = macro(0x10000000);
  t.f247 = macro(0x100);
  t.f236 = 0;
  if (t.f235) {
    std::memcpy(raw + (0x214 - 0x40), in.tracker_104, sizeof in.tracker_104);
    float c;
    std::memcpy(&c, raw + (0x224 - 0x40), 4);
    t.f236 = !(0.7f >= c);
  }
  if (t.f237) t.plane_n = in.mover_plane;
  if (t.f238) t.plane_n = {t.hero.r[2].x, t.hero.r[2].y, t.hero.r[2].z};
  t.f246 = in.lt_down && (t.f23c || t.f23b || t.f23a);
}

void ContextFlagsPostAim(TargetingCtx& t, const ContextInputs& in) {
  t.f23e = in.comp_b24b850;
  t.f23f = in.comp_b247140;
  t.f240 = in.comp_b247140 && (in.tracker_state == 2 || in.tracker_state == 4);
  t.f241 = in.comp_b242f10;
  t.f244 = in.htm && in.htm_38620;
  if (in.comp_b24b850) {
    t.swing_attach = in.swing_attach;
    t.swing_floor = in.swing_floor;
    t.swing_tan = in.swing_tan;
  } else {
    t.swing_attach = {0.0f, 0.0f, 0.0f};
    t.swing_tan = {0.0f, 0.0f, 1.0f};
    t.swing_floor = FloatFromBits(0xf149f2ca);
  }
  if (in.comp_b247140) {
    t.gravity = in.jump_gravity;
    t.gravity_target = in.jump_gravity_target;
  } else {
    t.gravity = t.gravity_target = 1.0f;
  }
}

void ContextMotion(TargetingCtx& t, const ContextNumericInputs& in) {
  const Vec3 heroFwd{t.hero.r[2].x, t.hero.r[2].y, t.hero.r[2].z};
  t.vel = in.vel;
  t.speed = Len(t.vel);
  t.speed_xz = float(LenXZ_MaxZX(t.vel.x, t.vel.z));
  t.vel_dir = t.speed >= 0.001f ? Norm(t.vel) : heroFwd;
  const Vec3 n = t.vel_dir;
  t.vel_dir_xz = sf(n.x) * n.x + sf(n.z) * n.z >= sf(0.01f) ? Flat(NormXZ_MaxZ0X(n.x, n.z)) : heroFwd;
  t.vel_side = Flat(NormXZ_MaxZ0X(t.vel_dir_xz.z, -t.vel_dir_xz.x));
  t.elev_deg = float(sf(NegElev(t.vel_dir)) * FloatFromBits(0x42652ee0));

  t.stick_dir = t.stick2 = t.stick3 = in.stick_dir;
  t.stick_mag = in.stick_mag;
  if (0.05f > in.stick_mag) {
    if (float(LenXZ_MaxZX(t.vel.x, t.vel.z)) > 0.05f)
      t.stick_dir = Flat(NormXZ_MaxZ0X(t.vel.x, t.vel.z));
    else
      t.stick_dir = {in.hero.r[2].x, in.hero.r[2].y, in.hero.r[2].z};
    t.stick2 = Flat(NormXZ_MaxZ0X(t.cam.r[2].x, t.cam.r[2].z));
    t.stick3 = Flat(NormXZ_MaxZ0X(t.hero.r[2].x, t.hero.r[2].z));
  }
  t.side = Flat(NormXZ_MaxZ0X(t.stick_dir.z, -t.stick_dir.x));
  t.side2 = t.side3 = SideZFirst(t.stick2);
}

void ContextHead(TargetingCtx& t, const ContextNumericInputs& in) {
  t.hero = in.hero;
  t.cam = in.cam;
  uint8_t* raw = reinterpret_cast<uint8_t*>(&t);
  auto put = [&](uint32_t off, float v) { std::memcpy(raw + (off - 0x40), &v, 4); };
  auto get = [&](uint32_t off) {
    float v;
    std::memcpy(&v, raw + (off - 0x40), 4);
    return v;
  };

  float fx = t.cam.r[2].x, fz = t.cam.r[2].z;
  const float m = fmax_sse(fmax_sse(fabs_bits(fz), 0.0f), fabs_bits(fx));
  if (m > 0.0f) {
    const sf inv = sf(1.0f) / m;
    const float a = float(inv * fx), b = float(inv * fz);
    const sf len = sqrt_ss(sf(b) * b + sf(a) * a);
    const sf inv2 = sf(1.0f) / len;
    fx = float(inv2 * a);
    fz = float(inv2 * b);
  }
  t.cam_fwd_xz = {fx, 0.0f, fz};
  t.fov_deg = float(sf(in.fov_rad) * FloatFromBits(0x42652ee0));

  const Mat4& c = t.cam;
  const float basis[9] = {c.r[0].x, c.r[1].x, c.r[2].x, c.r[0].y, c.r[1].y, c.r[2].y, c.r[0].z, c.r[1].z, c.r[2].z};
  std::memcpy(raw + (0xd4 - 0x40), basis, sizeof basis);
  std::memcpy(raw + (0xf8 - 0x40), &t.cam, sizeof t.cam);

  if (t.f236 && !(FloatFromBits(0x3f333333) >= c.r[2].y)) {
    const Vec3 P{t.hero.r[3].x, t.hero.r[3].y, t.hero.r[3].z};
    const Vec3 s{c.r[0].x, c.r[0].y, c.r[0].z};
    const float dx = float(sf(c.r[3].x) - P.x), dy = float(sf(c.r[3].y) - P.y), dz = float(sf(c.r[3].z) - P.z);
    const sf dot = (sf(s.y) * dy + sf(s.x) * dx) + sf(s.z) * dz;
    put(0x130, float((sf(dz) - dot * s.z) + P.z));
    put(0x128, float((sf(dx) - dot * s.x) + P.x));
    put(0x12c, float((sf(dy) - dot * s.y) + P.y));
    put(0x134, 1.0f);
  }

  const Vec3 o{get(0x128), get(0x12c), get(0x130)};
  const Vec3 f{get(0x118), get(0x11c), get(0x120)};
  const sf k100 = FloatFromBits(0x42c80000);
  const Vec3 far{float(k100 * f.x + o.x), float(k100 * f.y + o.y), float(k100 * f.z + o.z)};
  const Vec3 H{t.hero.r[3].x, t.hero.r[3].y, t.hero.r[3].z};
  float t1, t2;
  ledge::ClosestOnSegment({o.x, 0.0f, o.z}, {far.x, 0.0f, far.z}, {H.x, 0.0f, H.z}, nullptr, &t1);
  const Vec3 p2 = ledge::ClosestOnSegment(o, far, H, nullptr, &t2);
  const Vec3 p1{float((sf(far.x) - o.x) * t1 + o.x), float((sf(far.y) - o.y) * t1 + o.y),
                  float((sf(far.z) - o.z) * t1 + o.z)};
  const float e = float(sf(NegElev(f)) * FloatFromBits(0x3fd189f1) - FloatFromBits(0x3fa49249));
  const float w = fmin_sse(fmax_sse(e, 0.0f), 1.0f);
  put(0x130, float((sf(p2.z) - p1.z) * w + p1.z));
  put(0x128, float((sf(p2.x) - p1.x) * w + p1.x));
  put(0x12c, float((sf(p2.y) - p1.y) * w + p1.y));
  put(0x134, 1.0f);
}

void ContextTail(TargetingCtx& t, const ContextNumericInputs& in) {
  uint8_t* raw = reinterpret_cast<uint8_t*>(&t);
  auto at = [&](uint32_t off) { return raw + (off - 0x40); };
  std::memcpy(at(0x22c), &in.cfg_9d8, 4);
  std::memcpy(at(0x230), &in.cfg_9dc, 4);
  *at(0x251) = in.lock && in.locked_20 && !in.c1c0;
  float f254;
  std::memcpy(&f254, at(0x254), 4);
  *at(0x252) = in.lock && in.locked_21;
  *at(0x250) = in.lock && in.locked_1c && FloatFromBits(0x38d1b717) > f254;
  std::memcpy(at(0x200), &in.floor, 4);
  std::memcpy(at(0x204), &in.floor_id, 4);
  if (t.skip_time >= 0.0f) {
    if (t.skip_time > in.dt || !(in.dt >= 0.0f)) {
      t.skip_time = float(sf(t.skip_time) - in.dt);
    } else {
      t.skip_time = -1.0f;
      t.skip_id = 0;
    }
  }
}

void SkipTarget(TargetingCtx& t, uint32_t id, float time) {
  t.skip_time = fmax_sse(time, FloatFromBits(0x38d1b717));
  t.skip_id = id;
}

}  // namespace msm2::zip

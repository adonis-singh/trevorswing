#include <cstring>

#include "msm2/ledge.h"
#include "msm2/zip_target.h"

namespace msm2::zip {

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
  float timer;
  std::memcpy(&timer, at(0x260), 4);
  if (timer >= 0.0f) {
    if (timer > in.dt || !(in.dt >= 0.0f)) {
      timer = float(sf(timer) - in.dt);
    } else {
      timer = -1.0f;
      std::memset(at(0x25c), 0, 4);
    }
    std::memcpy(at(0x260), &timer, 4);
  }
}

}  // namespace msm2::zip

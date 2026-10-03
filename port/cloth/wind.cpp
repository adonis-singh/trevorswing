#include "msm2/cloth_wind.h"

#include <stdexcept>

namespace msm2::cloth {

namespace {

Vec3 Back(const Mat4& m) { return -Vec3{m.r[2].x, m.r[2].y, m.r[2].z}; }

}  // namespace

void HeroWindInit(HeroWind& w, const Mat4& world) {
  w.rest = Back(world);
  w.dir = w.rest;
  w.angVel = 0.0f;
  w.targetSpeed = 0.0f;
  w.speed = 0.0f;
  w.flags = uint8_t((w.flags & 0xfc) | 4);
}

bool HeroWindMessage(HeroWind& w, WindEvent event) {
  switch (event) {
    case WindEvent::Start: w.flags |= 1; return true;
    case WindEvent::Stop: w.flags &= uint8_t(~1); return false;
    case WindEvent::NormalOn: w.flags |= 2; return false;
    case WindEvent::NormalOff: w.flags &= uint8_t(~2); return false;
  }
  throw std::invalid_argument("cloth: unknown hero wind event");
}

WindSource HeroWindUpdate(HeroWind& w, const HeroWindInput& in, float dt, bool* sleep) {
  Vec3 to = Back(in.world);
  w.targetSpeed = 0.0f;
  if ((w.flags & 1) && in.mover) {
    const Vec3& v = in.velocity;
    const sf m = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))), fabs_bits(sf(v.x)));
    bool moving = false;
    if (m > sf(0.0f)) {
      const sf s = sf(1.0f) / m;
      const sf x = sf(v.x) * s, y = sf(v.y) * s, z = sf(v.z) * s;
      const sf l = sqrt_ss((y * y + x * x) + z * z);
      const sf inv = sf(1.0f) / l;
      const sf speed = l * m;
      if (speed >= sf(FloatFromBits(0x3c23d70a))) {
        to = {float(-(inv * x)), float(-(inv * y)), float(-(inv * z))};
        w.targetSpeed = float(speed);
        if (w.flags & 2) to = in.normal;
        moving = true;
      }
    }
    if (!moving) to = w.dir;
  }
  if (w.flags & 4) {
    w.dir = to;
    w.flags &= uint8_t(~4);
  } else {
    w.dir = RotToward(w.dir, to, &w.angVel, -5.0f, -5.0f, FloatFromBits(0x3fc90fdb), dt);
  }
  ApproachLinear(&w.speed, 20.0f, 50.0f, w.targetSpeed, dt);

  WindSource src = {};
  src.pos = {in.world.r[3].x, in.world.r[3].y, in.world.r[3].z};
  src.dir = w.dir;
  src.speed = w.speed;
  src.strength = in.strength;
  src.enabled = 1;
  *sleep = !(w.flags & 1) && !(w.speed >= FloatFromBits(0x38d1b717));
  if (*sleep) {
    src.enabled = 0;
    w.flags |= 4;
  }
  return src;
}

}  // namespace msm2::cloth

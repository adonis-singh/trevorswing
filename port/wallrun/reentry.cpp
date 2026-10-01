// HeroStateWallRunBaseLocal vf22 0x1414610.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include "msm2/wallrun_reentry.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// vucomiss against 0 then jne: an unordered compare counts as equal.
bool NonZero(float v) { return v == v && v != 0.0f; }

}  // namespace

bool ReEnter(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& forward,
             const WallRunReentryOptions* o, const WallRunProbe& W, const WallRunReentryTm& tm,
             WallRunReentryCalls& c) {
  const bool near = W.has_top ? sf(2.3f) > sf(W.top_gap) : false;
  const sf mnz = -sf(normal.z), nx = normal.x;
  const bool side = (nx * sf(forward.z) + mnz * sf(forward.x)) > sf(0.0f);
  WallRunReentry q{};
  q.point = point;
  q.normal = normal;
  q.handle = handle;
  q.vel_dir = {0.0f, 0.0f, 0.0f};
  sf vy = 0.0f;
  if (!o) {
    q.speed = q.min_speed = -1.0f;
  } else {
    q.anim_override = o->anim;
    q.anim_start = o->keep_clip || o->anim;
    q.anim_keep_clip = o->keep_clip;
    q.f6c = o->f25;
    q.f2f2 = o->f2f2;
    q.flatten = o->flatten;
    q.speed = o->speed;
    q.min_speed = o->min_speed;
  }
  if (!o || !o->use_dir) {
    const sf d = ((sf(normal.y) * sf(forward.y)) + (sf(normal.x) * sf(forward.x))) + sf(forward.z) * sf(normal.z);
    const sf lim = o && o->alt_anim ? F(0xbf333333) : -0.5f;
    if (d > sf(0.5f)) return false;
    if (!(d >= lim)) {
      q.vel_dir.y = 1.0f;
      vy = 1.0f;
      if (near) return false;
    } else {
      q.vel_dir = side ? Vec3{float(mnz), 0.0f, float(nx)} : Vec3{float(-mnz), 0.0f, float(-nx)};
      vy = q.vel_dir.y;
      if (vy > sf(0.7f) && near) return false;
    }
  }
  if (o && (NonZero(o->dir.x) || NonZero(o->dir.y) || NonZero(o->dir.z))) {
    q.vel_dir = o->dir;
    vy = o->dir.y;
  }
  if (!(sf(0.0f) >= sf(tm.time))) {
    q.vel_dir = tm.dir;
    vy = tm.dir.y;
    q.timer238 = tm.time;
  }
  if (o && o->alt_anim) {
    const bool second = !(sf(0.7f) >= sf(o->f10));
    uint32_t a, b;
    if (vy > sf(0.7f))
      a = 0x52ea6f92, b = 0x675c74ae;
    else if (side)
      a = 0xae39ccce, b = 0x9b8fd7f2;
    else
      a = 0x1effec62, b = 0x2b49f75e;
    q.anim_start = 1;
    q.f6a = 1;
    q.anim_override = second ? b : a;
  }
  return c.RequestWallRun(q);
}

}  // namespace msm2::wallrun

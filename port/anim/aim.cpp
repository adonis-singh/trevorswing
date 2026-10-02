// AimAngleGeneratorLocal update 0xf68eb0 with its prelude 0xf699f0, the stick source 0xf684c0, the camera source
// 0xf68080, the frame conversion 0xf67810 and the frame step 0xf69ea0.
#include <cstdlib>

#include "msm2/anim_aim.h"
#include "msm2/wallcrawl_transitions.h"

namespace msm2::anim {
namespace {

constexpr float kHalfPi = FloatFromBits(0x3fc90fdb), kNegHalfPi = FloatFromBits(0xbfc90fdb);
constexpr float kPi = FloatFromBits(0x40490fdb), kNegPi = FloatFromBits(0xc0490fdb);
constexpr float kDeg = FloatFromBits(0x3c8efa35);  // 0.0174533

Vec3 Row(const Vec4& r) { return {r.x, r.y, r.z}; }

// vucomiss x, 0 then jne: an unordered compare counts as equal.
bool ZeroOrNaN(float x) { return !(x < 0.0f) && !(x > 0.0f); }

// The inline max-abs normalisation: v / max|c|, then / sqrt; v unchanged when max|c| is not above 0.
Vec3 NormMax(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(m > sf(0.0f))) return {float(x), float(y), float(z)};
  const sf s = sf(1.0f) / m;
  y = s * y, z = s * z, x = s * x;
  const sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
  return {float(k * x), float(k * y), float(k * z)};
}

// Row-vector transforms with the inline operand order ((x*r0 + y*r1) + z*r2) [+ t].
Vec3 ToWorld(const Mat4& m, const Vec3& l) {
  return {float(((sf(l.x) * m.r[0].x + sf(l.y) * m.r[1].x) + sf(l.z) * m.r[2].x) + m.r[3].x),
          float(((sf(l.x) * m.r[0].y + sf(l.y) * m.r[1].y) + sf(l.z) * m.r[2].y) + m.r[3].y),
          float(((sf(l.x) * m.r[0].z + sf(l.y) * m.r[1].z) + sf(l.z) * m.r[2].z) + m.r[3].z)};
}
Vec3 ToLocal(const float* i, const Vec3& w, const Vec3& pos) {
  const sf dx = sf(w.x) - pos.x, dy = sf(w.y) - pos.y, dz = sf(w.z) - pos.z;
  return {float((dx * i[0] + dy * i[3]) + dz * i[6]), float((dx * i[1] + dy * i[4]) + dz * i[7]),
          float((dx * i[2] + dy * i[5]) + dz * i[8])};
}

void Prelude(AimGenerator& a, float dt, AimWorld& w) {
  a.actor = w.ActorTransform();
  const Mat4 inv = Inverse(a.actor);
  for (int r = 0; r < 3; ++r) {
    a.inv[r * 3] = inv.r[r].x;
    a.inv[r * 3 + 1] = inv.r[r].y;
    a.inv[r * 3 + 2] = inv.r[r].z;
  }
  const Vec3 pos = Row(a.actor.r[3]);
  Vec3 t;
  if (!w.HeadPoint(&t)) t = ToLocal(a.inv, w.BoundsPoint(), pos);
  if (a.flags2 & 1) {
    a.flags2 &= 0xfe;
    a.originLocal = t;
  } else {
    a.originLocal = SpringStepV(a.originLocal, t, &a.originVel, FloatFromBits(0xbf000000), FloatFromBits(0xc1f00000),
                                FloatFromBits(0x3e4ccccd), dt);
  }
  a.origin = ToWorld(a.actor, a.originLocal);
  Vec3 j{0.0f, 0.0f, 0.0f};
  w.LookJoint(&j);
  a.jointWorld = j;
  a.joint = ToWorld(a.actor, a.jointWorld);
  a.camera = w.Camera();
}

// 0xf684c0: the stick's world direction; true when its magnitude reaches the stick minimum.
bool StickSource(const AimGenerator& a, Vec3* dir, AimWorld& w) {
  if (a.mask && !(a.mask & 0x10)) return false;
  if (w.Macro100000()) return false;
  if (w.CameraTargetMode() != 0) return false;
  const stick::Args args{true, FloatFromBits(0x3dcccccd), w.StickDeadZone(), nullptr, stick::kMoveX, stick::kMoveY,
                         false, true, 0};
  float mag = 0.0f;
  *dir = w.StickWorld(args, &mag);
  return !(w.StickMin() > mag);
}

// 0xf68080: the camera's forward; past pitchLimit degrees its pitch ramps from level to straight up or down.
// With a mask lacking 8 it returns without writing *dir.
void CameraSource(const AimGenerator& a, Vec3* dir, AimWorld& w) {
  if (a.mask && !(a.mask & 8)) std::abort();  // the caller then reads its stale direction (not modelled)
  *dir = Row(w.Camera().r[2]);
  if (sf(FloatFromBits(0x38d1b717)) >= sf(a.pitchLimit)) return;
  const float yaw = Atan2(dir->x, dir->z);
  const sf e = NegElev(*dir);
  const sf lim = sf(a.pitchLimit) * kDeg;
  const sf ae = fabs_bits(e);
  const sf span = sf(kHalfPi) - lim;
  sf t;
  if (fabs_bits(span) > sf(FloatFromBits(0x38d1b717)))
    t = fmin_sse(fmax_sse((ae - lim) / span, sf(0.0f)), sf(1.0f));
  else if (!(ae >= lim))
    t = sf(0.0f);
  else
    t = lim < ae ? sf(1.0f) : sf(0.5f);
  const sf side = sf(0.0f) <= e ? sf(kHalfPi) : sf(kNegHalfPi);
  *dir = FromYawNegPitch(yaw, float(side * t), 1.0f);
}

}  // namespace

void YawPitch(const Mat4& m, const Vec3& d, float* yaw, float* pitch) {
  sf x = (sf(d.y) * m.r[0].y + sf(d.x) * m.r[0].x) + sf(d.z) * m.r[0].z;
  sf y = (sf(d.y) * m.r[1].y + sf(d.x) * m.r[1].x) + sf(d.z) * m.r[1].z;
  sf z = (sf(d.y) * m.r[2].y + sf(d.x) * m.r[2].x) + sf(d.z) * m.r[2].z;
  const sf mx = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (mx > sf(0.0f)) {
    const sf s0 = sf(1.0f) / mx;
    y = y * s0, z = z * s0, x = x * s0;
    const sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    x = k * x, y = k * y, z = k * z;
  }
  if (fabs_bits(y) > sf(FloatFromBits(0x3f7fbe77))) {
    *pitch = sf(0.0f) <= y ? kHalfPi : kNegHalfPi;
  } else {
    const sf m2 = fmax_sse(fabs_bits(z), fabs_bits(x));
    const sf s = sf(1.0f) / m2;
    const sf zs = z * s, xs = x * s;
    const sf len = sf(0.0f) < m2 ? sqrt_ss(zs * zs + xs * xs) * m2 : sf(0.0f);
    *pitch = float(-sf(Atan2(float(y), float(len))));
  }
  *yaw = Atan2(float(x), float(z));
}

void AimUpdate(AimGenerator& a, uint8_t snap, AimWorld& w) {
  const float dt = w.Dt();
  Prelude(a, dt, w);
  const sf ft = w.FrameTime();
  bool held = false, set = false, ahead = false;  // r14, r13, r15
  if (sf(a.timer) > ft || !(ft >= sf(0.0f))) {
    a.timer = float(sf(a.timer) - ft);
    held = sf(a.timer) > sf(FloatFromBits(0x38d1b717));
  } else {
    a.timer = 0.0f;
  }
  if (a.flags & 0x10) return;
  // Source 0x400 (look at jointWorld) tests +0x1b8 bit 0 as a signed 1-bit field for > 0 (shl 31, jle): never.

  sf c1 = FloatFromBits(0xbfaccccd), c2 = FloatFromBits(0xc20c0000), rateDeg = FloatFromBits(0x43b40000);
  const Vec3 pos = Row(a.actor.r[3]);
  Vec3 dir{};
  uint32_t src;
  if (w.LookAt(&dir)) {
    a.flags |= 4;
    c1 = a.c1, c2 = a.c2, rateDeg = a.rate;
    src = 0x200, held = set = true;
  } else if ((a.mask == 0 || (a.mask & 0x100)) && w.Component2b8(&dir)) {
    c1 = FloatFromBits(0xc0600000), rateDeg = FloatFromBits(0x44870000);
    a.flags |= 4;
    src = 0x100, held = set = true;
  } else if (w.Combat(&dir)) {
    a.flags |= 4;
    c1 = FloatFromBits(0xc1080000), c2 = FloatFromBits(0xc2480000), rateDeg = FloatFromBits(0x44870000);
    src = 1, held = set = true;
  } else if (w.F67e50(&dir, dt)) {
    a.flags &= 0xfb;
    src = 0x80, held = set = true;
  } else if ((a.mask == 0 || (a.mask & 0x40)) && [&] {
               Vec3 p;
               if (!w.CameraTarget(&p)) return false;
               dir = NormMax(sf(p.x) - a.origin.x, sf(p.y) - a.origin.y, sf(p.z) - a.origin.z);
               return true;
             }()) {
    c1 = FloatFromBits(0xc2480000), c2 = c1, rateDeg = FloatFromBits(0x44870000);
    a.flags |= 4;
    src = 0x40, held = set = true;
  } else if (w.F686e0(&dir)) {
    a.flags |= 4;
    src = 2;
  } else if (w.F682b0(&dir)) {
    src = 4;
    a.flags |= 4;
  } else if ((a.mask == 0 || (a.mask & 0x20)) && int8_t(a.flags) < 0) {
    Vec3 s{}, c{};
    const bool stick = StickSource(a, &s, w);
    CameraSource(a, &c, w);
    if (!stick) {
      dir = c;
    } else {
      float yaw, pitch;
      YawPitch(a.actor, s, &yaw, &pitch);
      YawPitch(a.actor, c, &yaw, &pitch);
      const sf t = (fabs_bits(sf(yaw) * FloatFromBits(0x42652ee0)) - sf(FloatFromBits(0x42aa0000))) *
                   sf(FloatFromBits(0x3d23d70a));
      dir = SlerpDir(c, s, float(fmin_sse(fmax_sse(t, sf(0.0f)), sf(1.0f))));
    }
    src = 0x20;
    a.flags |= 4;
  } else if (StickSource(a, &dir, w)) {
    src = 0x10;
    a.flags |= 4;
  } else {
    CameraSource(a, &dir, w);
    set = true;
    ahead = ((a.flags >> 1 ^ a.flags) >> 5) & 1;
    src = 8;
    if (a.flags & 0x20) dir = Row(a.actor.r[2]);
  }

  uint8_t fl = a.flags;
  fl = uint8_t(((fl << 1 ^ fl) & 0x40) ^ fl);
  a.flags = fl;
  if (a.source == src && !ahead) {
    a.sourceTime = float(sf(dt) + a.sourceTime);
  } else {
    fl |= 4;
    a.source = src;
    a.flags = fl;
    a.sourceTime = 0.0f;
  }
  if (ZeroOrNaN(dir.x) && ZeroOrNaN(dir.y) && ZeroOrNaN(dir.z)) {
    a.yaw = a.pitch = a.targetYaw = a.targetPitch = 0.0f;
    return;
  }
  Mat4 m = a.actor;
  if (a.f1bc == 1)
    m = BasisFromDirPos(pos, {float(-sf(a.actor.r[1].x)), float(-sf(a.actor.r[1].y)), float(-sf(a.actor.r[1].z))},
                        Row(a.actor.r[2]));
  YawPitch(m, dir, &a.targetYaw, &a.targetPitch);

  const sf lim = w.YawLimit();
  const sf ty = a.targetYaw;
  sf goal = ty;
  if (fabs_bits(ty) > lim) {
    if ((a.flags & 8) && !held) {
      const sf k = (sf(1.0f) - Ramp(float(fabs_bits(ty)), float(lim), kPi)) * lim;
      goal = sf(0.0f) <= ty ? k : -k;
      a.targetYaw = float(goal);
    } else if (set) {
      if (!(ty >= -lim) && !(sf(0.0f) >= sf(a.yaw))) {
        goal = kPi;
        a.targetYaw = kPi;
      } else if (ty > lim && sf(0.0f) > sf(a.yaw)) {
        goal = kNegPi;
        a.targetYaw = kNegPi;
      }
    }
  }
  a.flags &= 0xfb;
  const uint8_t spring = snap ^ 1;
  a.flags |= uint8_t(spring << 2);
  if (spring) {
    const float rate = float(rateDeg * kDeg);
    a.yaw = SpringStep(a.yaw, float(goal), &a.yawVel, float(c1), float(c2), rate, dt);
    const float p = SpringStep(a.pitch, a.targetPitch, &a.pitchVel, float(c1), float(c2), rate, dt);
    const sf dp = sf(p) - a.targetPitch;
    a.pitch = p;
    const sf dy = sf(a.yaw) - a.targetYaw;
    if (!(fmax_sse(fabs_bits(dp), fabs_bits(dy)) >= sf(FloatFromBits(0x3c0efa35)))) a.flags &= 0xfb;
  } else {
    a.pitch = a.targetPitch;
    a.yaw = float(goal);
  }
}

void AimFrame(AimGenerator& a, bool crawl, const Vec3& up) {
  a.f1bc = crawl && wallcrawl::Across(up, {0.0f, 1.0f, 0.0f});
}

}  // namespace msm2::anim

// The air drivers' landing vf28: HeroStateFallLocal 0x12d3d70 (+ 0x12d4b40) and HeroStateJumpLocal 0x12ea100
// (docs/re/abilities/landing.md).
#include "msm2/state_landing.h"

#include <cstring>

namespace msm2::state {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// 0xc9800000: the height and position the drivers read without a transform.
constexpr float kNoTransform = -1048576.0f;
// 0xa019980 at run time.
constexpr Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// HeroStateFall processor vf27 0x12d17e0, vf49 0x12d17f0, vf50 0x12d1800, vf51 0x12d1830.
bool ProcVf27(const FallProc& p) { return p.b4d0; }
bool ProcVf49(const FallProc& p) { return p.b4d3; }
bool ProcVf50(const FallProc& p) {
  return p.anim450 != p.landAnim && p.anim450 != p.anim4ac && p.anim450 != 0x2eb2f752;
}
bool ProcVf51(const FallProc& p) { return p.anim450 == 0xaeed5231; }

// 0x12d3d70's inline speed: |MoverVelocity(true) less its component along the ground normal| (Len's order).
float FallPlanarSpeed(const MoverStandard& m) {
  const sf inv = sf(0.0f) < sf(m.dt) ? sf(1.0f) / sf(m.dt) : sf(0.0f);
  const sf x = inv * ((sf(m.pos.x) - m.prevPos.x) - m.platDisp.x);
  const sf y = inv * ((sf(m.pos.y) - m.prevPos.y) - m.platDisp.y);
  const sf z = inv * ((sf(m.pos.z) - m.prevPos.z) - m.platDisp.z);
  const sf dot = (sf(m.normal.x) * x + sf(m.normal.y) * y) + sf(m.normal.z) * z;
  return Len({float(x - sf(m.normal.x) * dot), float(y - sf(m.normal.y) * dot), float(z - sf(m.normal.z) * dot)});
}

// 0x12ea100's length of 0x1137960's velocity: m = vmaxss(|x|, vmaxss(|z|, |y|)), ((x^2 + y^2) + z^2).
float JumpPlanarSpeed(const Vec3& v) {
  const sf m = fmax_sse(fabs_bits(sf(v.x)), fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))));
  const sf s = sf(1.0f) / m;
  const sf x = s * v.x, y = s * v.y, z = s * v.z;
  const sf r = sqrt_ss((x * x + y * y) + z * z) * m;
  return float(sf(0.0f) < m ? r : sf(0.0f));
}

// The forward test: stick . transform row 2 in the plane, > 0.
bool Ahead(const Vec3& dir, const ActorTransformBounds* xf) {
  const Vec4& f = (xf ? xf->m : kIdentity).r[2];
  return sf(0.0f) < sf(dir.z) * f.z + sf(dir.x) * f.x;
}

float HeroY(const ActorTransformBounds* xf) { return xf ? xf->m.r[3].y : kNoTransform; }

// A fall longer than the config's limit skips the run landing.
bool PastRunLandFall(float fall, LandingEnv& env) { return env.HasCache1c0() && sf(fall) > sf(env.RunLandMaxFall()); }

}  // namespace

AnimMotionData MakeAnimMotionData(uint32_t typeId) {
  AnimMotionData d{};
  TransitionDataInitBase(reinterpret_cast<uint8_t*>(&d));
  d.typeId = typeId;
  d.size = 0x84;
  d.f68.z = 1.0f;
  return d;
}

JumpLandData MakeJumpLandData(uint32_t typeId) {
  JumpLandData d{};
  uint8_t* b = reinterpret_cast<uint8_t*>(&d);
  TransitionDataInitBase(b);
  const uint32_t lo = 0xccf0abb4, hi = 0x6c5e4010, none = 0xffffffff;
  std::memcpy(b + 0x23, &lo, 4);
  std::memcpy(b + 0x27, &lo, 4);
  std::memcpy(b + 0x2b, &hi, 4);
  std::memcpy(b + 0x37, &none, 4);
  b[0x45] = 0xff;
  d.typeId = typeId;
  d.size = 0x5c;
  return d;
}

JumpLandIdleData MakeJumpLandIdleData(uint32_t typeId) {
  JumpLandIdleData d{};
  d.idle = MakeIdleData(typeId);
  d.idle.size = 0x54;
  return d;
}

camera::CameraSettleDesc LandCameraSettle(const Mat4& camera) {
  const sf zero = 0.0f, one = 1.0f;
  const sf fx = camera.r[2].x, fy = camera.r[2].y, fz = camera.r[2].z;
  // Inlined (x, z) normalize; the raw components when both are 0.
  sf x = fx, z = fz;
  const sf m = fmax_sse(fmax_sse(fabs_bits(fz), zero), fabs_bits(fx));
  if (m > zero) {
    const sf inv = one / m;
    const sf zs = inv * fz, xs = inv * fx;
    const sf k = one / sqrt_ss(zs * zs + xs * xs);
    x = k * xs;
    z = k * zs;
  }
  // Inlined horizontal length of the forward, 0 when both components are 0.
  const sf hm = fmax_sse(fabs_bits(fx), fabs_bits(fz));
  const sf hinv = one / hm;
  const sf hz = fz * hinv, hx = fx * hinv;
  const sf h = zero < hm ? sqrt_ss(hz * hz + hx * hx) * hm : zero;
  const sf s = fmax_sse(fabs_bits(sf(Atan2(float(fy), float(h))) * F(0xc2652ee0)) * F(0x3cb60b61), F(0x3ca3d70a));

  camera::CameraSettleDesc d{};
  d.dir = {float(x), 0.0f, float(z)};
  d.acc = float(s * 1400.0f);
  d.dec = d.vmax = float(s * 500.0f);
  d.tolerance = 0.5f;
  d.yaw_off_max = d.pitch_off_max = d.off_rate = 0.0f;
  d.min_active = d.delay = d.timer = -1.0f;
  d.flags = 0xc;
  d.mode = 0;
  return d;
}

bool FallLanding(JumpLocal& d, FallLocalTail& t, const FallProc& p, const LandGlobals& g, LandingEnv& env) {
  const ActorTransformBounds* xf = env.Transform();
  const float fall = float(sf(d.startY) - HeroY(xf));
  Vec3 dir;
  float mag;
  env.Stick(&dir, &mag);
  const bool ahead = Ahead(dir, xf);
  const bool swingMode = env.TrackerMode() == 4 || env.TrackerMode() == 5;
  const int32_t mode = env.TrackerMode();
  const bool vf27 = ProcVf27(p);
  t.landAnimSet = t.landAnim == 0x1fc77309;
  if (ProcVf51(p)) t.landAnim = 0x1fc77309;
  t.hardLand = 0;
  if (t.landAnim == 0x1fc77309) {
    t.hardLand = 1;
  } else if (!t.diveEntered || !vf27) {
    if ((mode == 2 && vf27 && sf(env.TimeInState()) > sf(3.5f)) || (swingMode && vf27 && sf(env.TimeInState()) > sf(3.5f)))
      t.hardLand = 1;
  } else {
    t.hardLand = !(sf(env.DiveHardLandTime()) > sf(t.diveTime));
  }
  const uint32_t anim = p.landAnim;
  const bool moving = sf(mag) >= sf(g.stickMin) && !(env.TmF7c0() & 0x10);
  const bool pastFall = PastRunLandFall(fall, env);

  if (anim == 0xa261b622) {
    AnimMotionData r = MakeAnimMotionData(g.rollLand);
    r.f68 = {0.0f, 0.0f, 0.0f};
    r.anim = vf27 ? 0u : t.landAnim ? t.landAnim : 0x629b87a0u;
    r.flags |= 0x20;
    if (!env.RequestRollLand(r)) return false;
    FallLanded(d, t, env);
    return true;
  }

  if (moving && ahead && !t.hardLand && t.landAnim == 0 && !pastFall) {
    const float speed = FallPlanarSpeed(env.Mover());
    JumpLandData j = MakeJumpLandData(g.jumpLand);
    j.type = uint8_t(ProcVf50(p) ? d.type358 : d.type);
    j.vy = d.vy;
    j.speed = speed;
    j.fallDist = fall;
    JumpLandF45(j) = uint8_t(env.TmF800() + 1);
    j.anim = mode == 2 ? 0x41553f1fu : 0u;
    const bool combat = env.Tm1138750();
    const int32_t* lock = env.Lock128F68();
    j.f59 = combat || (lock && *lock != 0);
    if (!env.RequestJumpLand(j)) return false;
    FallLanded(d, t, env);
    return true;
  }

  JumpLandIdleData q = MakeJumpLandIdleData(g.jumpLandIdle);
  q.vy = d.vy;
  q.fallDist = fall;
  q.type = uint8_t(ProcVf50(p) ? d.type358 : d.type);
  q.f4d = vf27 && ProcVf49(p);
  q.f4e = 1, q.f4f = 1;
  q.f50 = t.faceVelocity;
  q.f51 = t.hardLand;
  const uint32_t hash = t.hardLand ? 0x31097f85u : swingMode ? 0x8eefe4cfu : mode == 2 ? 0x41553f1fu : 0u;
  q.anim = t.landAnim ? t.landAnim : hash;
  q.idle.stance = int8_t(env.TmF800() + 1);
  if (t.faceVelocity) {
    const sf lim = F(0x3c23d70a);  // 0.01
    const bool still = !(fabs_bits(sf(d.v144.x)) > lim) && !(fabs_bits(sf(d.v144.y)) > lim) &&
                       !(fabs_bits(sf(d.v144.z)) > lim);
    if (!still) {
      const Mat4& m = xf ? xf->m : kIdentity;
      const Vec3 n = Norm(d.v144);
      const Mat4 b = BasisFromDirPos({m.r[3].x, m.r[3].y, m.r[3].z}, {n.x, 0.0f, n.z}, {0.0f, 1.0f, 0.0f});
      if (xf) env.SetTransform(b);
    }
  }
  if (!env.RequestJumpLandIdle(q)) return false;
  if (t.landAnimSet) env.LandAnimEvent();
  FallLanded(d, t, env);
  return true;
}

void FallLanded(JumpLocal& d, const FallLocalTail& t, LandingEnv& env) {
  if (t.diveEntered && (env.TrackerMode() == 2 || env.TrackerMode() == 4)) {
    Vec4 s{0.0f, kNoTransform, 0.0f, 0.0f};
    if (const ActorTransformBounds* xf = env.Transform()) {
      const Mat4& m = xf->m;
      const sf cx = xf->centre.x, cy = xf->centre.y, cz = xf->centre.z;
      s.x = float((cy * m.r[1].x + cx * m.r[0].x) + (cz * m.r[2].x + m.r[3].x));
      s.y = float((cx * m.r[0].y + cy * m.r[1].y) + (cz * m.r[2].y + m.r[3].y));
      s.z = float((cx * m.r[0].z + cy * m.r[1].z) + (cz * m.r[2].z + m.r[3].z));
      const sf k = fmax_sse(fabs_bits(sf(xf->scale.x)), fmax_sse(fabs_bits(sf(xf->scale.z)), fabs_bits(sf(xf->scale.y))));
      s.w = float(k * xf->radius);
    }
    env.DiveImpact(s);
  }
  if (env.HasTracker() && env.TrackerPredicting()) env.TrackerPredictReset();
  if (t.diveEntered || t.camLand) env.CameraLand();
  if (!d.landed) {
    env.LandedEvent();
    env.FallDistanceStat(float(sf(d.startY) - HeroY(env.Transform())));
    d.landed = 1;
  }
}

bool JumpLanding(const JumpLocal& d, const LandGlobals& g, LandingEnv& env) {
  if (env.PerchLanding()) return true;
  const ActorTransformBounds* xf = env.Transform();
  const float fall = float(sf(d.startY) - HeroY(xf));
  Vec3 dir;
  float mag;
  env.Stick(&dir, &mag);
  const bool ahead = Ahead(dir, xf);
  const bool timed = !(sf(d.f278) <= sf(0.0f));
  const bool vf27 = env.ProcessorVf27() || timed;
  const bool moving = sf(mag) >= sf(g.stickMin) && !(env.TmF7c0() & 0x10);
  const bool pastFall = PastRunLandFall(fall, env);

  if (moving && ahead && !timed && !pastFall) {
    const float speed = JumpPlanarSpeed(MoverPlanarVelocity(env.Mover()));
    JumpLandData j = MakeJumpLandData(g.jumpLand);
    j.type = uint8_t(d.type);
    j.fallDist = fall;
    j.speed = speed;
    j.vy = d.vy;
    JumpLandF45(j) = uint8_t(env.TmF800() + 1);
    if (const uint32_t clip = env.ParkourClip(0x144)) j.anim = clip;
    return env.RequestJumpLand(j);
  }

  JumpLandIdleData q = MakeJumpLandIdleData(g.jumpLandIdle);
  q.vy = d.vy;
  q.fallDist = fall;
  q.type = uint8_t(d.type);
  q.f4d = vf27;
  q.f4e = timed || pastFall;
  q.idle.stance = int8_t(env.TmF800() + 1);
  if (const uint32_t clip = env.ParkourClip(0x154)) q.anim = clip;
  return env.RequestJumpLandIdle(q);
}

}  // namespace msm2::state

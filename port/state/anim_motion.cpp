#include <cmath>
#include <cstring>

#include "msm2/state_anim_motion.h"

namespace msm2::state {

namespace {

constexpr uint32_t kStrafe = 0xb24a730, kStrafeStand = 0xb252710;  // HeroStateStrafe / HeroStateStrafeStand ClassInfo

void Or32(uint8_t* p, uint32_t off, uint32_t bits) {
  uint32_t v;
  std::memcpy(&v, p + off, 4);
  v |= bits;
  std::memcpy(p + off, &v, 4);
}

void And32(uint8_t* p, uint32_t off, uint32_t bits) {
  uint32_t v;
  std::memcpy(&v, p + off, 4);
  v &= bits;
  std::memcpy(p + off, &v, 4);
}

void Set32(uint8_t* p, uint32_t off, uint32_t v) { std::memcpy(p + off, &v, 4); }

// 0x12c4ee0's speed along the mover's up: the frame displacement over the move time, projected on up (none when
// |up|^2 <= 1e-15), its length by the largest component: m = vmaxss(vmaxss(|z|, |y|), |x|), ((y^2 + x^2) + z^2).
float SpeedAlongUp(const MoverStandard& m) {
  const sf inv = sf(0.0f) < sf(m.dt) ? sf(1.0f) / sf(m.dt) : sf(0.0f);
  const sf dx = (sf(m.pos.x) - m.prevPos.x) - m.platDisp.x;
  const sf dy = (sf(m.pos.y) - m.prevPos.y) - m.platDisp.y;
  const sf dz = (sf(m.pos.z) - m.prevPos.z) - m.platDisp.z;
  const sf ux = m.up.x, uy = m.up.y, uz = m.up.z;
  const sf uu = (ux * ux + uy * uy) + uz * uz;
  const sf q = ((dx * inv) * ux + (dy * inv) * uy) + (dz * inv) * uz;
  const sf k = sf(1e-15f) < fabs_bits(uu) ? q / uu : sf(0.0f);
  const sf px = k * ux, py = k * uy, pz = k * uz;
  const sf mx = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
  const sf s = sf(1.0f) / mx;
  const sf x = s * px, y = s * py, z = s * pz;
  const sf r = sqrt_ss((y * y + x * x) + z * z) * mx;
  return float(sf(0.0f) < mx ? r : sf(0.0f));
}

}  // namespace

void AnimMotionProcOnEnter(const AnimMotionData& d, AnimMotionProcEnv& env) {
  env.BaseOnEnter();
  for (int i = 0; i < 4 && d.varName[i]; ++i) env.SetGraphVar(d.varName[i], d.varValue[i]);
  for (int i = 0; i < 4 && d.floatName[i]; ++i) env.SetGraphFloat(d.floatName[i], d.floatValue[i]);
  if (d.anim)
    env.GraphRequest(d.anim);
  else if (d.flags & 0x20)
    env.SetGraphRate(1.0f);
  if (d.flags & 2) {
    uint8_t* m = env.Mover();
    Or32(m, 0x154, 1);
    Or32(m, 0x77c, 0xa0);
  }
}

void AnimMotionProcOnExit(AnimMotionProcEnv& env) {
  env.BaseOnExit();
  if (uint8_t* m = env.Mover()) {
    And32(m, 0x154, ~1u);
    And32(m, 0x77c, ~0xa0u);
  }
}

void RollLandProcReset(AnimMotionProcEnv& env) {
  env.InitProcessor();
  env.SetFlag(0x400);
  env.SetProcFlags(1);
  env.LandEffect();
  env.GraphRestart();
  env.SetGraphFloat(0x16753237, 1.0f);
  env.CacheB8();
}

void RollLandProcOnExit(bool next, AnimMotionProcEnv& env) {
  AnimMotionProcOnExit(env);
  env.ClearFlag(0x400);
  if (next && (env.NextIsA(kStrafe) || env.NextIsA(kStrafeStand)) && env.HasGraph()) {
    const float t = env.GraphTime7a0();
    env.GraphRequest(0x79a7f509);
    env.SetGraphTime(t);
  }
  env.Event(0x9cb6188b);
}

void AnimMotionDriverOnEnter(AnimMotionDriver& d, const AnimMotionData& data, AnimMotionEnv& env) {
  env.BaseOnEnter();
  d.updateTag = env.Tag("HeroStateAnimMotionUpdate");
  d.actionTag = env.Tag("HeroStateAnimMotionAction");
  d.end = 1e30f;
  d.f14c = data.f68;
  d.f140 = data.f74;
  const uint16_t f = data.flags;
  d.waitEnd = f & 1;
  d.noFall = (f >> 4) & 1;
  d.run6 = (f >> 2) & 1;
  d.run2 = (f >> 3) & 1;
  d.jumpLand = (f >> 7) & 1;
  d.f17c = (f >> 8) & 1;
  d.anim = data.anim;
  d.jumpAnim = d.landAnim = 0;
  d.idleAnim = 0;
  d.f17d = d.f17e = 0;
  d.idleClip = d.idleArg = 0;
  d.runEvent = 0;
  if (data.anim) {
    const uint32_t h = env.GraphClip(data.anim);
    if (Clip c = env.Lookup(h)) {
      for (int i = 0; i < 4 && data.varName[i]; ++i) env.ClipSetVar(c, data.varName[i], data.varValue[i]);
      env.DriverVf19(c);
    }
    env.ReleaseClip(h);
  } else if (Clip c = env.Lookup(env.GraphCurrent())) {
    std::memcpy(&d.anim, c, 4);
    env.DriverVf19(c);
  }
  uint8_t* cam = env.Camera();
  if (f & 0x40) {
    Set32(cam, 0x80, 2);
    Set32(cam, 0x84, 2);
  } else if (f & 2) {
    Set32(cam, 0x80, 1);
    Set32(cam, 0x84, 2);
  }
  Or32(env.CacheD8(), 0x744, 0x45);
  env.Subscribe();
}

void AnimMotionVf19(AnimMotionDriver& d, Clip c, AnimMotionEnv& env) {
  if (!c) return;
  const float r = env.ClipRange(c, 0x3bff28c9);
  d.end = d.runFrom = sf(r) < sf(0.0f) ? 1e30f : r;
  std::memcpy(&d.idleFrom, c + 0x400, 4);
  float start;
  ClipEventFields ev;
  if (env.ClipEvent(c, 0x4e54fa8f, &start, &ev)) {
    d.runFrom = start;
    d.jumpAnim = ev.anim;
  }
  if (env.ClipEvent(c, 0x372bbe14, &start, &ev)) {
    d.idleFrom = start;
    d.idleArg = ev.f148;
    d.idleClip = ev.f149;
    d.idleAnim = ev.anim;
  }
}

bool AnimMotionCheckTransitions(AnimMotionDriver& d, const LandGlobals& g, AnimMotionEnv& env) {
  const float t = env.GraphTime();
  bool done = true, ended = true;
  if (env.GraphA0()) {
    done = env.GraphA8();
    ended = done || sf(t) >= sf(d.end);
  }
  const bool run = env.DriverVf20(ended, t);
  if (d.waitEnd && !ended) return false;
  if (env.Tm6f8() || env.Tm700() || env.DriverVf21()) return true;
  const Vec3 vel = env.MoverVelocity();
  if (d.jumpLand) {
    JumpLandData j = MakeJumpLandData(g.jumpLand);
    j.vy = SpeedAlongUp(env.Mover());
    j.type = 1;
    j.fallDist = float(sf(d.f140.y) - env.ActorPosition().y);
    j.f5a = d.f17c;
    if (d.landAnim) j.anim = d.landAnim;
    if (env.RequestJumpLand(j)) return true;
  }
  FallRequest fall = DefaultFallRequest();
  fall.f58 = 0x2a;
  if (!d.noFall && env.TmB0Fall(vel, fall)) return true;
  if (run && !d.noFall && env.DriverVf22()) return true;
  const uint32_t mode = d.run6 ? 6 : d.run2 ? 2 : 1;
  if ((ended || d.runEvent) && env.Tm70(mode)) return true;
  if (sf(t) >= sf(d.idleFrom)) return env.DriverVf23(done || (d.idleClip && d.idleArg));
  return done && env.DriverVf23(true);
}

bool AnimMotionVf22(const AnimMotionDriver& d, AnimMotionEnv& env) {
  SwingJumpData s;
  s.anim = d.jumpAnim;
  return env.Tm2a8(0, 0, d.jumpAnim ? &s : nullptr);
}

bool AnimMotionVf23(const AnimMotionDriver& d, bool a, AnimMotionEnv& env) {
  if (env.Tm810()) {
    StrafeStandData s{};
    s.on = d.idleArg;
    s.f01 = a;
    s.anim = d.idleAnim ? d.idleAnim : 0x4551371cu;
    s.lock = env.Lock128();
    return env.Tm6f0(s);
  }
  uint32_t anim = d.idleAnim ? d.idleAnim : 0xffffffffu;
  if (d.idleClip) anim = d.anim;
  return env.Tm68(a, d.idleArg, anim);
}

void AnimMotionRunEvent(AnimMotionDriver& d, uint8_t e138, uint8_t e139) {
  d.runEvent = 1;
  d.run6 = d.run6 || e139;
  d.run2 = d.run2 || e138;
}

void AnimMotionIdleEvent(AnimMotionDriver& d, uint32_t e144, uint8_t e148, uint8_t e149) {
  d.idleArg = e148;
  d.idleClip = e149;
  d.idleAnim = e144;
}

namespace {
// UCOMISS / JNE treats an unordered component like zero in 12c5c5c and 12c5e9e.
bool ZeroUnordered(const Vec3& v) {
  const auto zero = [](float f) { return f == 0.0f || std::isnan(f); };
  return zero(v.x) && zero(v.y) && zero(v.z);
}
Vec3 FrameVector(const Mat4& a, const Vec3& t) {
  return {float((sf(a.r[1].x) * t.y + sf(a.r[0].x) * t.x) + sf(a.r[2].x) * t.z),
          float((sf(a.r[1].y) * t.y + sf(a.r[0].y) * t.x) + sf(a.r[2].y) * t.z),
          float((sf(a.r[1].z) * t.y + sf(a.r[0].z) * t.x) + sf(a.r[2].z) * t.z)};
}
Vec3 WarpPoint(const Mat4& a, const Vec3& t) {
  return {float(((sf(t.x) * a.r[0].x + sf(t.y) * a.r[1].x) + sf(t.z) * a.r[2].x) + a.r[3].x),
          float(((sf(t.x) * a.r[0].y + sf(t.y) * a.r[1].y) + sf(t.z) * a.r[2].y) + a.r[3].y),
          float(((sf(t.y) * a.r[1].z + sf(t.x) * a.r[0].z) + sf(t.z) * a.r[2].z) + a.r[3].z)};
}
} // namespace

void AnimMotionPhaseA(const AnimMotionDriver& d, float dt, AnimMotionFrameEnv& env) {
  bool stopped = false;
  if (!d.waitEnd) {
    float distance;
    if (env.DropEdge(&distance)) stopped = !(sf(distance) >= sf(0.4f)); // COMISS/CMOVB includes unordered
  }
  const Mat4* actor = env.ActorMatrix();
  const Mat4 a = actor ? *actor : Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  Vec3 motion, facing{a.r[2].x, a.r[2].y, a.r[2].z};
  if (!ZeroUnordered(d.f140)) {
    const AnimMotionRoot root = env.RootFromStart();
    const Mat4 basis = BasisFromDirPos(d.f140, d.f14c, {0, 1, 0});
    const Vec3 p = WarpPoint(basis, root.t);
    motion = {float(sf(p.x) - a.r[3].x), float(sf(p.y) - a.r[3].y), float(sf(p.z) - a.r[3].z)};
    facing = Rotate(d.f14c, root.q);
  } else {
    const AnimMotionRoot root = env.FrameRoot();
    if (ZeroUnordered(d.f14c)) {
      motion = stopped ? Vec3{} : FrameVector(a, root.t);
      facing = Rotate(facing, root.q);
    } else {
      facing = d.f14c;
      if (stopped) motion = {};
      else {
        const sf mx = fmax_sse(fmax_sse(fabs_bits(sf(root.t.z)), fabs_bits(sf(root.t.y))), fabs_bits(sf(root.t.x)));
        const sf inv = sf(1.0f) / mx;
        const sf x = inv * root.t.x, y = inv * root.t.y, z = sf(root.t.z) * inv;
        const sf len = sf(0.0f) < mx ? sqrt_ss((y * y + x * x) + z * z) * mx : sf(0.0f);
        motion = {float(len * d.f14c.x), float(len * d.f14c.y), float(len * d.f14c.z)};
      }
    }
  }
  if (d.f17d && (!env.GraphA0() || env.GraphA8())) {
    float previous, phase, length;
    env.ClipClock(&previous, &phase, &length);
    const sf k = sf(dt) / ((sf(phase) - previous) * length);
    motion.x = float(k * motion.x);
    motion.z = float(k * motion.z);
  }
  env.MessageBegin(d.actionTag);
  env.MessageSet(0xcb86ef8f, &motion, 12);
  env.MessageSet(0xb37847ee, &facing, 12);
  env.MessageSet(0x7a248ff0, &d.f17e, 1);
  env.SendMessageA();
}

void AnimMotionPhaseB(const AnimMotionDriver& d, float dt, AnimMotionFrameEnv& env) {
  env.PhaseBegin(dt);
  if (!(sf(env.TimeInState()) > sf(0.005f))) return;
  if (!(sf(env.TimeSinceMessage()) >= sf(0.15f))) return;
  env.MessageBegin(d.updateTag);
  env.UpdateDirection();
  env.UpdateTime();
  env.SendUpdate();
}

void RollLandDriverReset(RollLandDriver& d, AnimMotionEnv& env) {
  env.InitDriver();
  d.eventJump = d.events = 0;
  d.jumpEvent = 0;
  d.eventAnim = 0;
}

void RollLandDriverOnEnter(RollLandDriver& d, const AnimMotionData& data, AnimMotionEnv& env) {
  AnimMotionDriverOnEnter(d.am, data, env);
  uint8_t* cam = env.Camera();
  Set32(cam, 0x80, 1);
  Set32(cam, 0x84, 2);
  env.CameraTag("HeroStateRollLandLocal");
  env.SubscribeRollLand();
}

void RollLandVf19(RollLandDriver& d, Clip c, AnimMotionEnv& env) {
  AnimMotionVf19(d.am, c, env);
  d.events = sf(env.ClipRange(c, 0x2d62526c)) >= sf(0.0f);
}

bool RollLandVf22(const RollLandDriver& d, AnimMotionEnv& env) {
  if (d.eventJump && !env.Indoors()) {
    SwingJumpData s;
    s.anim = d.eventAnim;
    return env.Tm2a8(0x33, 2, &s);
  }
  return AnimMotionVf22(d.am, env);
}

void RollLandJumpEvent(RollLandDriver& d, uint32_t e144) {
  if (!e144) return;
  d.am.jumpAnim = e144;
  d.jumpEvent = 1;
}

void RollLandEvent(RollLandDriver& d, uint32_t type, uint32_t e144, uint8_t e138) {
  if (!d.events) return;
  if (type == 0x2d62526c) {
    d.eventAnim = e144;
    d.eventJump = 1;
    return;
  }
  d.eventJump = 0;
  d.events = e138 == 0;
}

}  // namespace msm2::state

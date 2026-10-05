// HeroStateJumpLocal_Motion 0x12f0380, vf39 0x12eac20 and HeroStateJumpLocal_Update 0x12f08d0
// (docs/re/swing-state-machine.md, "Fall driver per-frame").
#include <cstring>

#include "msm2/state_air.h"
#include "msm2/state_fall.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

constexpr uint32_t kJointA = 0x6c8e2082;
constexpr uint32_t kJointB = 0x96811de1;

// 0x1139b90 / 0x1139bb0: TM +0xa3c / +0xa28 = frame value unless the state machine is busy.
void Stamp(TransitionManager& tm, uint32_t off, uint32_t frameValue, bool busy) {
  if (!busy) TmSet(tm, off, frameValue);
}

}  // namespace

void JumpLocalLoadEntityConfig(AirDriver& d, JumpMotionEnv& env) {
  if (d.cfgLoaded || !env.HasHero50()) return;
  const FallEntity* e = env.Entity();
  bool flag = env.EntityFlag();
  if (!e) return;
  d.cfgLoaded = 1;
  d.entityId = e->id;
  env.ConfigBegin(*e);
  sf v = env.Config(0x4ca735f3);
  d.f268 = float(v);
  bool haveF268 = v >= sf(0.0f);
  if (!haveF268) v = sf(e->f400) * F(0x3f000000);
  d.f268 = float(v);
  d.f270 = env.Config(0x3bff28c9);
  d.f294 = env.Config(0xa47f1d9e);
  d.f298 = env.Config(0xbdcdbce5);
  sf c = env.Config(0x71677b99);
  sf x = d.f298;
  if (c >= sf(0.0f)) x = fmin_sse(c, x);
  d.f29c = float(x);
  d.f2a0 = env.Config(0xae16face);
  d.f278 = env.Config(0x85074850);
  d.f2d8 = env.Config(0x9bae7439);
  d.f274 = env.Config(0xbbdfd32d);
  d.f2a4 = env.Config(0x6d366ecc);
  sf lim = F(0x7149f2ca);
  if (sf(0.0f) > sf(d.f2d8) && !flag && haveF268) lim = sf(d.f268) * F(0x3f666666);
  d.f2d8 = float(lim);
  std::memset(d.reswing, 0, sizeof d.reswing);
  std::memset(d.reswingB, 0, sizeof d.reswingB);
  d.f2dc = 0;
  d.f2e0 = 0;
  float r8;
  if (env.ReswingConfig(&r8)) {
    const uint8_t* ev = env.ReswingEvent();  // event bytes from +0x140
    for (int i = 0; i < 8; i++) std::memcpy(&d.reswing[i], ev + 4 + 0x10 * i, 4);
    std::memcpy(d.reswingB, ev + 0x78, 3);
    d.f2e0 = F(0x3d4ccccd) > r8;
  }
  d.f2dc = e->id;
  uint32_t w8;
  if (env.WingConfig(&w8)) {
    const uint8_t* ev = env.WingEvent();  // event bytes from +0x130
    std::memcpy(&d.f2a8, &w8, 4);
    std::memcpy(&d.f2ac, ev + 8, 4);
    std::memcpy(&d.f2b0, ev + 0x1c, 4);
  } else {
    d.f2a8 = -1.0f;
    d.f2ac = 0;
    d.f2b0 = 0;
  }
}

void JumpMotionEnv::Vf39(AirDriver& d) { JumpLocalLoadEntityConfig(d, *this); }

void JumpLocalMotion(AirDriver& d, float dt, TransitionManager& tm, uint32_t frameValue, float& airTime, JumpMotionEnv& env) {
  float limit = env.Processor().f3cc;
  float phase = env.TimeInPhase();
  d.f361 = !d.f362 && !(phase >= limit);
  env.Vf39(d);
  airTime = float(sf(dt) + sf(airTime));
  d.f284 = float(sf(d.f284) - sf(dt));
  env.Vf41(dt);
  sf g = d.gravity;
  env.FallingFlag(g > sf(0.0f) && !((sf(dt) * F(0x40400000)) * g + sf(d.vy) >= sf(0.0f)));

  const MotionMover& mv = env.Mover();
  sf lift = sf(mv.f70) - sf(mv.f78);
  const ActorTransform& xf = env.Transform();
  sf y = xf.m.r[3].y;
  if (xf.hidden) __builtin_trap();  // 0x2b15fe0 and Mat4 * with a null transform object: not recorded
  Mat4 a = Mul(env.Joint(kJointA), xf.m);
  Mat4 b = Mul(env.Joint(kJointB), xf.m);
  sf low = fmin_sse(sf(a.r[3].y) - y, sf(b.r[3].y) - y);
  Vec3 v{0.0f, 0.0f, 0.0f};
  if (low > lift) {
    sf s = fmin_sse(fmax_sse((sf(mv.f448) - F(0x400ccccd)) * F(0x3fa00001), sf(0.0f)), sf(1.0f));
    v.y = float(fmin_sse(low - lift, sf(F(0x3ea8f5c3))) * s);
  }
  env.LiftFeet(v);
  env.Vf45(dt);
  if (env.HasTracker()) d.f291 = env.TrackerF310d0();

  float t = env.TimeInState();
  bool early = !(t >= F(0x3e4ccccd));
  uint32_t flags = TmGet<uint32_t>(tm, 0x7c0);
  bool keep = TmGet<uint8_t>(tm, 0x7c4) & 1;
  if (flags >> 28 & 1) {
    if (env.TrackerF308e0() > F(0x3e4ccccd)) return;
    const FallEntity* e = env.Entity();
    if (!e) return;
    sf prod = sf(e->f400) * sf(e->f3f4);
    sf span = e->f404;
    sf r = env.EntityRange(*e);
    if (!(r >= sf(0.0f))) return;
    sf ratio = fmax_sse(r - prod, sf(0.0f)) / fmax_sse(span, sf(F(0x3a83126f)));
    if (ratio >= sf(F(0x3e4ccccd))) return;
  } else if (!early) {
    return;
  }
  bool busy = env.StateMachineBusy();
  Stamp(tm, 0xa3c, frameValue, busy);
  if (!keep) Stamp(tm, 0xa28, frameValue, busy);
}

void JumpLocalUpdate(AirDriver& d, float dt, double now, JumpUpdateEnv& env) {
  env.Vf42(dt);
  Quat q = env.PlatformYaw();
  d.v144 = Rotate(d.v144, q);
  d.v174 = Rotate(d.v174, q);
  d.v150 = Rotate(d.v150, q);
  d.v15c = Rotate(d.v15c, q);
  d.v180 = Rotate(d.v180, q);
  d.v18c = Rotate(d.v18c, q);
  d.v198 = Rotate(d.v198, q);
  d.v1a4 = Rotate(d.v1a4, q);
  d.v1b0 = Rotate(d.v1b0, q);
  d.p168 = env.PlatformPoint(d.p168);
  d.p1c0 = env.PlatformPoint(d.p1c0);

  // 0x3678de0 StateDriver time since the last message.
  sf since = d.messageTime == -1.0f ? sf(F(0x49742400)) : narrow(sd(now) - widen(sf(d.messageTime)));
  if (!(since > sf(F(0x3dcccccd)))) {
    float t = env.TimeInState();
    if (t == t && t != 0.0f) return;  // jne on ucomiss: unordered sends
  }
  const Mat4& m = env.Transform();
  Vec4 fwd = m.r[2];
  sf apex = m.r[3].y;
  sf vy = d.vy, g = d.gravity;
  if (vy > sf(F(0x38d1b717)) && g > sf(F(0x38d1b717))) apex = ((vy / g) * vy) * F(0x3f000000) + apex;
  env.MessageField(0x5bf7469f, &d.gravity, 4);
  env.MessageField(0x3797ecbe, &d.f258, 4);
  float apexF = float(apex);
  env.MessageField(0x0c627092, &apexF, 4);
  sf aimYaw = env.AimYaw();
  sf aimPitch = env.AimPitch();
  sf yaw = Atan2(fwd.x, fwd.z);
  sf ax = fabs_bits(sf(fwd.x)), az = fabs_bits(sf(fwd.z));
  sf mx = fmax_sse(ax, az);
  sf inv = sf(1.0f) / mx;
  sf px = sf(fwd.x) * inv, pz = sf(fwd.z) * inv;
  sf len = sqrt_ss(pz * pz + px * px) * mx;
  sf h = sf(0.0f) < mx ? len : sf(0.0f);
  sf pitch = Atan2(fwd.y, float(h));
  float yawOut = WrapPi(float(yaw + aimYaw));
  float pitchOut = WrapPi(float(aimPitch - pitch));
  env.MessageField(0x3cb31d7d, &yawOut, 4);
  env.MessageField(0x3ecc7218, &pitchOut, 4);
  env.MessageField(0x71e819a6, &d.f390, 4);
  env.MessageField(0xf3a88cc7, &d.f394, 1);
  env.SendMessage();
}

}  // namespace msm2::state

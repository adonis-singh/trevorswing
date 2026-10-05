// Fall entry: TransitionFall 0x1103dc0, HeroStateJumpLocal OnEnter 0x12e82d0, HeroStateFallLocal OnEnter
// 0x12d2db0 (docs/re/swing-state-machine.md, "Host seeding of a Fall entry").
#include "msm2/state_fall_enter.h"

#include <cstring>

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

bool AnyAbove(const Vec3& v, float e) {  // ja chain: some |component| > e (ordered)
  return fabs_bits(v.x) > e || fabs_bits(v.y) > e || fabs_bits(v.z) > e;
}
bool NonZero(float x) { return x < 0.0f || x > 0.0f; }  // ucomiss/jne: NaN compares equal to 0
bool AnyNonZero(const Vec3& v) { return NonZero(v.x) || NonZero(v.y) || NonZero(v.z); }

// 0x12ded50 JumpData_SetDirection: remove the component along n, normalise unless every |component| <= 0.01.
Vec3 PlaneDir(const Vec3& d, const Vec3& n) {
  float dot = (d.x * n.x + d.y * n.y) + d.z * n.z;
  Vec3 p{d.x - dot * n.x, d.y - dot * n.y, d.z - dot * n.z};
  return AnyAbove(p, F(0x3c23d70a)) ? Norm(p) : p;
}

}  // namespace

bool JumpCameraLatch(uint32_t type, bool latched, bool indoor) {
  switch (type) {
    case 6: case 7: case 0x13: return true;
    case 0x11: case 0x12: case 0x3a: case 0x3b: return !indoor;
    default: return latched;
  }
}

FallRequest DefaultFallRequest() {
  FallRequest r;
  std::memset(&r, 0, sizeof r);
  r.f58 = 0x3e;
  r.minStartY = F(0xf149f2ca);
  r.flags98 = 2;
  return r;
}

bool TransitionFall(const TransitionManager& tm, const Vec3& vel, bool force, const FallRequest* p, const TransitionFallMover& m,
                    uint32_t typeId, TransitionFallEnv& env) {
  const FallRequest def = DefaultFallRequest();
  const FallRequest& q = p ? *p : def;
  if (!force && !(F(0xbd8f5c29) > m.groundGap)) return false;  // -0.07
  uint32_t type = 0xb + (q.flags99 & 1);
  float cfg10 = env.JumpConfigF10(type);

  const Vec3 n = m.up;
  float dot = (n.x * vel.x + vel.y * n.y) + vel.z * n.z;
  Vec3 h{vel.x - n.x * dot, vel.y - dot * n.y, vel.z - dot * n.z};
  Vec3 dir = m.lastDir;
  if (AnyAbove(h, F(0x3c23d70a))) dir = Norm(h);
  if (AnyAbove(q.dir, F(0x3c23d70a))) dir = Norm(q.dir);
  float speed = Len(h);
  float ratio = 1.0f;
  if (cfg10 > F(0x3a83126f)) ratio = fmin_sse(speed / cfg10, 1.0f);  // 0.001
  if (q.flags98 & 0x20) ratio = tm.f7d4;
  float jumpGravity = q.jumpGravity;
  if (!(fabs_bits(jumpGravity) >= F(0x38d1b717))) jumpGravity = env.HeroGravity();  // 0.0001
  float gravity = jumpGravity;
  if (p && F(0x38d1b717) < p->gravity) gravity = p->gravity;

  // 0x12d2720 on 0x12dec80 on 0x3674cd0.
  FallData d;
  std::memset(&d, 0, sizeof d);
  d.typeId = typeId;
  d.size = 0xb0;
  d.jumpGravity = F(0x7149f2ca);
  d.minStartY = F(0xf149f2ca);
  d.f7c = -1.0f;
  d.f80 = -1.0f;
  d.f84 = F(0x7149f2ca);
  d.f88 = -1.0f;
  d.f92 = 0x3e;
  d.trk97 = 0xff;

  d.dir = PlaneDir(dir, n);
  d.type = (uint8_t)type;  // 0x12df2d0 (type 0x2a does not occur)
  d.f74 = ratio;
  d.f92 = (uint8_t)q.f58;
  d.gravity = gravity;
  d.vy = dot;
  d.hspeed = speed;
  d.jumpGravity = jumpGravity;
  d.f6c = q.f60;
  uint64_t ref = env.ResolveRef(q.animRef);
  std::memcpy(d.animRef, &ref, 8);
  d.f68 = q.f50;
  d.f96 = q.f54 != 0;
  d.minStartY = q.minStartY;
  if ((q.flags98 >> 1) & 1) d.flags &= ~2; else d.flags |= 2;  // 0x12df2a0
  d.anim = q.anim;
  if (q.flags98 & 8) d.flags |= 0x20;
  if (q.flags98 & 0x10) d.flags |= 0x40;
  d.fa8 = (q.flags98 >> 2) & 1;
  d.fa9 = (q.flags98 >> 6) & 1;
  d.f9c = q.f04;
  d.fa0 = q.f08;
  d.faa = q.flags99 & 1;
  d.fab = (q.flags99 >> 2) & 1;
  d.fa4 = q.f0c;
  d.fac = (q.flags99 >> 3) & 1;
  if (q.flags98 & 0x80) d.f99 = 1;
  if (AnyNonZero(q.f74)) d.f40 = q.f74;
  if (AnyNonZero(q.f80)) d.f4c = q.f80;
  d.trk97 = env.TrackerFcd0();
  d.trk98 = env.TrackerFcb0();
  if (env.TrackerFcc0()) d.flags |= 8;
  return env.RequestFall(d);
}

void JumpOnEnter(FallDriver& s, const FallData& d, JumpEnterEnv& env) {
  // 0x3678b70 StateDriverBase::OnEnter -> 0x3673ab0 State::OnEnter.
  s.stateFlags |= 4;
  s.stateE9 = d.f21;
  s.driverF100 = d.f21;

  // 0xfaa0a0(driver+0x310, ref, data +0x68, data +0x96 != 0, null).
  s.anim350 = d.f96 != 0;
  std::memcpy(s.animRef, d.animRef, 8);
  s.anim34c = d.f68;
  s.anim338 = {0.0f, 0.0f, 0.0f};
  uint64_t ref;
  std::memcpy(&ref, d.animRef, 8);
  env.AnimRefStart(ref);

  uint8_t fl = (uint8_t)d.flags, fh = (uint8_t)(d.flags >> 8);
  s.f140 = d.f90;
  s.f364 = !((fl >> 1) & 1);
  s.f36a = fl & 1;
  s.f365 = !((fl >> 2) & 1);
  s.f370 = (fl >> 7) & 1;
  s.f371 = fh & 1;
  s.f372 = d.f99 != 0;
  s.f284 = d.f80;
  s.f288 = d.f88;
  s.f28c = d.f8c;
  s.f1cc = {0.0f, 0.0f, 0.0f};
  static constexpr float kIdent[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  for (int i = 0; i < 9; i++) s.m1d8[i] = kIdent[i];
  s.f363 = 0;
  s.f378 = (d.f9a >> 1) & 1;
  s.f304 = 0.0f;
  s.f27c = F(0xf149f2ca);
  s.f274 = -1.0f;
  s.f180 = d.f40;
  s.f18c = s.f180;
  s.startY = fmax_sse(env.Position().y, d.minStartY);

  s.dir = d.dir;
  s.dir = AnyAbove(s.dir, F(0x38d1b717)) ? Norm(s.dir) : env.Forward();
  s.f150 = s.dir;
  if (AnyAbove(d.f4c, F(0x38d1b717))) {
    s.f150 = d.f4c;
    s.f198 = d.f4c;
  }
  s.f248 = d.f74;
  s.type = d.type;
  s.f358 = d.f92;
  s.hspeed = d.hspeed;
  s.vy = d.vy;
  s.gravity = d.gravity;
  s.jumpGravity = d.jumpGravity >= 10000.0f ? d.gravity : d.jumpGravity;  // 0x12dee40 (jb keeps +0x64)
  s.f26c = d.f7c;
  s.f2f0 = s.hspeed;
  s.f2f8 = s.hspeed;
  s.f2fc = 0.0f;
  s.noWallRun = 0;
  s.f36e = (fl >> 5) & 1;
  s.f36f = (fl >> 6) & 1;
  s.swingHeld = s.f36e || s.f36f;
  s.f379 = (d.flags >> 11) & 1;

  JumpEnterGlobals& g = env.Globals();
  if ((s.type - 0xbu <= 1 || s.type == 0x38) && s.f358 != 0x3e) {
    s.f398 = env.Global134();
    s.f1fc = g.carry;
  } else {
    g.carry = {0.0f, 0.0f, 0.0f};
    g.lead = 0.0f;
  }
  if (!s.f364) {
    env.WeaponFlags() |= 0x4045;
    env.WeaponVf25();
  } else {
    WeaponD8Bytes& w = env.WeaponD8();  // 0x115cb90(obj, 3)
    w.f878 = 3;
    w.f880 = env.FrameValue();
  }
  s.f264 = env.TrackerF154();
  s.f1c0 = env.CameraVf36();
  uint32_t* modes = env.CameraModes();
  modes[0] = 3;
  modes[1] = 2;
  s.f368 = 1;
  env.Camera1061090(s.f1c0);
  CameraEnterBytes& cb = env.CameraBytes();
  if (env.F3d150(s.type, cb.f1263 != 0)) {  // 0xf7dea0(cam+0x3a8, 1)
    cb.f1263 = 1;
    cb.f1258 = -1.0f;
  }
  s.f384 = d.f78;
  s.f380 = d.hspeed;
  Vec3 v = env.MoverVelocity();
  float hs = Len2(v);
  s.f388 = fmax_sse(s.f380 - hs, 0.0f) / s.f384;
  env.CombatCameraJump();
  env.StuckFallTracker();
  if (s.type - 1u <= 1 || s.type == 0x33) {
    env.TrackerF33570();
  } else if (s.type == 0x3a) {
    env.TrackerF33690();
    env.Event3c6ac348();
  }
  s.f37b = (d.f9a >> 2) & 1;
  s.aimAssist = env.AimAssist();
}

void FallOnEnter(FallDriver& s, const FallData& d, FallEnterEnv& env) {
  JumpOnEnter(s, d, env);
  s.dive = 0;
  s.diveType = 0;
  s.f3b0 = F(0x7149f2ca);
  s.diveTime = 0.0f;
  s.f3a4 = 0;
  s.f2e1 = 0;
  s.f3b4 = 1;
  s.f3b5 = 0;
  s.f3b7 = 0;
  s.f3b8 = 0;
  s.pitchSet = 0;
  s.f3aa = 0;
  if (AirCombatMotionBytes* c = env.AirCombatMotion()) {
    s.f3bc = c->f1c;
    if (c->fcc) {  // 0xfaac60(c, driver +0x1c)
      c->f4c = s.f1c;
      c->fe0 = 0;
      c->fe5 = 0;
    }
  }
  if (s.type == 0xc) {
    s.diveType = 1;
    if (!s.dive) {
      env.CameraShakerF7c() = 1;  // 0xf81160
      env.Tm1136110();
    }
    s.dive = 1;
  }
  s.f2e1 = env.TrackerFcd0() - 4u <= 1;
  s.f3b6 = d.faa != 0;
  s.f3ac = d.fa0;
  s.f3ba = d.fab != 0;
  s.f3bb = d.fac;
  if (s.f358 != 0x3e && !d.fa9) {
    s.f363 = 1;
    s.enterVel = env.MoverVelocity();
  }
}

}  // namespace msm2::state

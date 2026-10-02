// TransitionGroundJump 0x110f620 and the SwingJumpData fill 0xf3ba60.
#include <cmath>
#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/state_ground_jump.h"
#include "msm2/zip_target.h"

namespace msm2::state {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }

bool NonZero(float x) { return x < 0.0f || x > 0.0f; }  // ucomiss/jne: NaN compares equal to 0

Vec3 At(const SwingJumpData& d, size_t off) {
  Vec3 v;
  std::memcpy(&v, reinterpret_cast<const uint8_t*>(&d) + off, sizeof v);
  return v;
}

// vcmpneqss against 1e30 then blend: the override wins unless it is exactly 1e30 (NaN wins).
float Override(float mine, float o) { return o != F(0x7149f2ca) ? o : mine; }

uint32_t SwingJumpAnim(uint32_t type, SwingJumpFillEnv& env) {
  switch (type) {
    case 1: case 2: case 0x33: case 0x37: return 0xb19f57df;
    case 4: return 0xccbb5144;
    case 5: return 0x90f47349;
    case 6: return 0x76f6a41f;
    case 7: return 0x62c677d3;
    case 8: case 9: case 10: return 0x0cc72261;
    case 0xe: case 0xf: return 0x41b07f54;
    case 0x11: case 0x12: case 0x3b: return 0x2d8ca290;
    case 0x13: return 0x859fb5c0;
    case 0x15: return 0x26dead96;
    case 0x16: return 0xb84e18df;
    case 0x18: return kWallAttachJumpAnim;
    case 0x19: return 0x2b589664;
    case 0x1a: return 0x5ce409bd;
    case 0x1c: return env.StickInput() >= 0.3f ? 0x053a4e47 : 0xf40b14b0;
    case 0x1e: return 0x053a4e47;
    case 0x20: return env.TraversalAnim(0x664);
    case 0x21: case 0x23: return 0x0292086c;
    case 0x22: return 0xbd65b0dd;
    case 0x24: return env.TraversalAnim(0xe3c);
    case 0x25: return env.TraversalAnim(0xfec);
    case 0x26: return env.TraversalAnim(0xf14);
    case 0x29: return 0xa261b622;
    case 0x2a: {
      uint32_t a;
      return env.OverrideAnim(&a) ? a : 0x40a66ef2;
    }
    case 0x2d: return env.TraversalAnim(0xa64);
    case 0x2e: return env.TraversalAnim(0xb64);
    case 0x2f: return env.TraversalAnim(0xc64);
    case 0x30: return env.TraversalAnim(0xd64);
    case 0x34: return 0x4cc94385;
    case 0x35: return 0x2b572a32;
    case 0x3d: return env.TraversalAnim(0x1094);
    default: return 0x40a66ef2;
  }
}

}  // namespace

FallData JumpDataBase(uint32_t typeId) {
  FallData d;
  std::memset(&d, 0, sizeof d);
  d.typeId = typeId;
  d.size = 0x9c;
  d.jumpGravity = F(0x7149f2ca);
  d.minStartY = F(0xf149f2ca);
  d.f7c = -1.0f;
  d.f80 = -1.0f;
  d.f84 = F(0x7149f2ca);
  d.f88 = -1.0f;
  d.f92 = 0x3e;
  d.trk97 = 0xff;
  return d;
}

TrackerJumpRequest TrackerJumpBase(uint32_t typeId) {
  TrackerJumpRequest r;
  std::memset(&r, 0, sizeof r);
  r.typeId = typeId;
  r.size = 0x38;
  r.f28 = 1.0f;
  r.anim = 0x82c8c6a0;
  r.f34 = 0xeef2044b;
  return r;
}

void SetJumpType(FallData& d, uint32_t type) {
  if (type == 0x2a) {
    d.type = 3;
    d.flags |= 0x100;
  } else {
    d.type = uint8_t(type);
  }
}

SwingJumpData SwingJumpFill(uint32_t type, float height, SwingJumpFillEnv& env) {
  SwingJumpData d;
  const JumpMotionConfig mc = env.MotionConfig(type);
  const uint32_t anim = SwingJumpAnim(type, env);
  JumpSwingData(d, type, anim, mc, height, env.HeroGravity());
  return d;
}

bool TransitionGroundJump(TransitionManager& tm, uint8_t type, uint32_t flags, const Vec3* dir, const SwingJumpData* data,
                          float window, const GroundJumpWorld& w, GroundJumpEnv& env) {
  uint32_t jt = type;
  bool chargeType;
  if (tm.f845 && tm.f844) {
    jt = 1;
    chargeType = true;
  } else {
    chargeType = uint32_t(type - 1) < 2;
  }
  const bool event = !w.cache1c0 && chargeType;
  if (!(flags & 0x10000) && ((uint32_t(tm.f7c0) >> (event ? 6 : 5)) & 1)) return false;
  if (w.moverAir && !(flags & 4) && !(flags & 1) && F(0xbd8f5c29) > w.groundGap) return false;

  const bool pressed = env.JumpPressed(window);
  const bool buffered = env.InputBuffered();
  bool press = tm.f845 ? true : pressed;
  bool launch = false;
  bool charged = false;
  const int32_t action = env.DebugChargeAction();
  const bool debug = action != 0 && env.ActionDown(uint32_t(action));
  if (!((tm.f7c4 >> 14) & 1)) {
    bool open = !(F(0x38d1b717) >= w.charge) || (flags & 0x4000) || debug;
    if (open) open = (type <= 0x1c && ((0x1000000bu >> type) & 1)) || type == 2;
    if (open) {
      press = action != 0 ? (debug || buffered) : buffered;
      launch = env.ChargeReady() || (flags & 0x4000) || debug;
      charged = env.ChargeReady() || (flags & 0x4000) || debug;
    }
  }
  if (env.ActionDown(0x514d1888)) press = env.JumpPressedAlt();
  if (!press && !(flags & 1)) return false;

  if (!w.moverAir && !((uint32_t(tm.f7c0) >> 5) & 1) && !w.cache1c0 && env.TargetInRange()) jt = 0x3d;
  if ((flags & 0x20) && !w.moverAir && jt != 0x3d && env.VolumeJump()) {
    if (!env.InputHeld()) env.Consume();
    return true;
  }
  if (charged) {
    if (type == 3 || type == 0x1c) {
      if (env.ChargeState()) return true;
    } else if (type <= 1 && env.ComboModes24()) {
      if (env.ChargeState()) return true;
    }
  }

  Vec3 d = tm.stick;
  if (((flags >> 15) & 1) && tm.fae7) {
    d = zip::StickCone(d, tm.cam, F(0x3f490fdb));
    env.TrackerStickAssist();
  }
  if (w.stickMin > tm.f7d4) d = tm.facing;
  if (dir) {
    d = *dir;
  } else if (data) {
    const Vec3 o = At(*data, 0x4c);
    if (NonZero(o.x) || NonZero(o.y) || NonZero(o.z)) d = o;
  }

  const float height = data ? FloatFromBits(data->f28) : 0.0f;
  if (env.TrackerTarget()) {
    const int32_t mode = env.TrackerMode();
    if (mode != 2 && mode != 1) {
      jt = 0x2b;
      const SwingJumpData t = SwingJumpFill(0x2b, height, env);
      TrackerJumpRequest r = TrackerJumpBase(w.trackerJumpTypeId);
      if (t.anim) r.anim = t.anim;
      if (env.RequestTrackerJump(r)) return true;
    }
  }

  SwingJumpData s = SwingJumpFill(jt, height, env);
  const GroundJumpSpeed sc = env.SpeedConfig(jt);
  float speed = (flags & 0x400) ? 0.0f : Len(env.PlanarVelocity());
  if (((flags >> 8) & 1) && tm.f7d4 > w.stickMin) speed = (tm.f7d4 * F(0x3f4ccccd) + F(0x3e4ccccd)) * sc.fullSpeed;
  speed = fmax_sse(sc.minSpeed, speed);
  s.f10 = sc.maxSpeed >= 0.0f ? fmin_sse(sc.maxSpeed, speed) : speed;
  if (flags & 0x10) s.f14 = Len(env.NormalVelocity());
  Vec3 v40{};
  if ((flags >> 11) & 1) v40 = env.MoverVf78();
  if (data) {
    s.gravity = Override(s.gravity, data->gravity);
    if (data->anim) s.anim = data->anim;
    s.jumpGravity = Override(s.jumpGravity, data->jumpGravity);
    s.f10 = Override(s.f10, data->f10);
    s.f14 = Override(s.f14, data->f14);
    if (!((flags >> 11) & 1)) v40 = At(*data, 0x40);
  }
  const bool slow = ((flags >> 12) & 1) || type == 2;
  if (launch) launch = env.ChargeLaunch(s, (flags & 0x4000) ? 1.0f : -1.0f);

  FallData jd = JumpDataBase(w.typeId);
  jd.dir = abilities::JumpDataDirection(d, {0.0f, 1.0f, 0.0f});
  jd.f74 = tm.f7d4;
  SetJumpType(jd, jt);
  jd.anim = s.anim;
  jd.f40 = v40;
  jd.vy = s.f14;
  jd.hspeed = s.f10;
  jd.gravity = s.gravity;
  jd.jumpGravity = s.jumpGravity;
  if (slow) jd.flags |= 0x20;
  if (data) {
    jd.f30 = data->f04;
    jd.f88 = data->f34;
    jd.f8c = FloatFromBits(data->f38);
    jd.f9a = uint8_t((jd.f9a & 0xfb) | ((data->f3e & 1) << 2));
    if (jd.f8c > 0.0f) jd.flags |= 0x20;
  }
  if (flags & 8) jd.flags |= 1;
  if (event) env.Event(0x2e4afd95);
  if (!env.RequestJump(jd)) return false;
  if (flags & 2) tm.fa8c = 0;

  if (launch) {
    const float a = s.f14 / s.gravity;
    const float x = a * F(0x3f99999a);
    env.SetReleaseBlend(x, a + F(0x3ea8f5c3));
    env.SetF3d0(x);
    env.SetF3d8(x);
    env.SetF3f0(F(0x3dcccccd));
    env.Event(0x03ec7a17);
  } else if (type == 2) {
    const float a = s.f14 / s.gravity;
    const float x = a * F(0x3f19999a);
    env.SetReleaseBlend(x, a + F(0x3d8f5c29));
    env.SetF3d0(x);
    env.SetF3d8(x);
  } else if (type == 0x28) {
    env.SetF3f0(F(0x3dcccccd));
  }
  if (!env.InputHeld()) env.Consume();
  return true;
}

RunJump RunJumpRequest(const RunJumpIn& in, RunJumpEnv& env) {
  RunJump j{0, {}};
  if (!in.sprint) return j;
  if (in.cache1c0) {
    j.data.f04 = 0x25270fc4;
    j.type = 1;
  }
  if (env.Blocked()) return j;
  const float along = (in.move.y * in.facing.y + in.move.x * in.facing.x) + in.move.z * in.facing.z;
  const float start = in.sprintMove;
  float angle = F(0x7149f2ca);
  if (along > fmax_sse(start, F(0x3a83126f))) angle = AngleBetween(Norm(in.move), in.facing) * F(0x42652ee0);
  if (angle >= in.maxAngle) {
    j.data.f04 = 0xfee3bf73;
  } else {
    j.type = 1;
    j.data.f04 = 0x25270fc4;
  }
  const float speed = Len(env.MoverVelocity());
  const float span = 1.0f - start;
  float t = 0.0f;
  if (fabs_bits(span) > F(0x38d1b717)) {
    t = fmin_sse(fmax_sse((along - start) / span, 0.0f), 1.0f);
  } else if (along >= start) {
    t = start < along ? 1.0f : 0.5f;
  }
  const float base = (20.0f - speed) * F(0x3ea8f5c3) + speed;
  j.data.f10 = fmin_sse(fmax_sse((20.0f - base) * t + base, speed), 30.0f);
  return j;
}

Vec3 SprintMomentum(const Vec3& momentum, const Vec3& d, const Vec3& forward, float dt, const SprintMomentumConfig& c) {
  const float invDt = 1.0f / fmax_sse(dt, F(0x3a83126f));
  if (!(Len(d) * invDt >= F(0x3c23d70a))) return {0.0f, 0.0f, 0.0f};
  Vec3 dir = d;
  const float m = fmax_sse(fmax_sse(fabs_bits(d.z), fabs_bits(d.y)), fabs_bits(d.x));
  if (m > 0.0f) {
    const float s = 1.0f / m;
    const float x = d.x * s, y = d.y * s, z = d.z * s;
    const float k = 1.0f / std::sqrt((y * y + x * x) + z * z);
    dir = {x * k, y * k, z * k};
  }
  const float len = Len(momentum);
  const Vec3 prev = len >= F(0x3a83126f) ? Norm(momentum) : forward;
  const float turn = Ramp(AngleBetween(prev, dir) * F(0x42652ee0) * invDt, c.turnMin, c.turnMax);
  const float next = turn >= F(0x38d1b717) ? fmax_sse(len - turn * c.decay * dt, 0.0f)
                                           : fmin_sse(dt * c.build + len, 1.0f);
  return {next * dir.x, next * dir.y, next * dir.z};
}

}  // namespace msm2::state

#include "msm2/state_run.h"

#include <cstring>

namespace msm2::state {

float RunSpeed(RunDriver& d, float dt, const RunSpeeds& s, float stickMin, RunSpeedEnv& env) {
  int32_t want = kGaitWalk;
  if (!(0.0f >= d.forcedTime) && d.forcedGait > 0) {
    want = d.forcedGait;
  } else {
    const int32_t m = d.inputMode;
    if (m == 1 || uint32_t(m - 4) <= 1) {
      want = !(s.walkStick >= d.stick) ? kGaitRun : kGaitWalk;
      if (d.sprint) want = kGaitSprint;
    } else if (m == 3 && d.runHeld) {
      want = kGaitRun;
    }
  }
  uint8_t ph = d.phase;
  if (!(0.0001f >= d.gaitHoldTime) || ph == 6) {
    want = d.gait;
  } else if (ph == 5) {
    const float t = env.TimeInPhase();
    ph = d.phase;
    if (!(t >= d.phase5Hold)) want = d.gait;
  }
  int32_t cur = d.gait;
  const int32_t mode = d.inputMode;
  const bool analog = ((uint32_t(mode) - 1) & 0xfffffffbu) == 0;
  if (cur == -1) {
    d.gait = want;
    cur = want;
    d.walkTime = 0;
  }
  int32_t g = cur;
  if (ph == 2 || ph == 3) {
    if (want < cur) {
      const float t = dt + d.slowTime;
      d.slowTime = t;
      d.slowStop = t > 0.3f && !(stickMin >= d.stick);
    } else {
      d.slowTime = 0;
      if (want > cur) {
        if (!(env.PhaseTimerAge() >= 0.15f)) d.quickStart = 1;
        else d.slowStop = 1;
        cur = g = d.gait;
      }
    }
    if (!d.quickStart) want = cur = g;
  }
  d.gaitHeld = 0;
  if (d.gaitHold) {
    cur = g;
    if (want != g) {
      want = g;
      d.gaitHeld = 1;
    }
  }
  const bool take = cur == kGaitSprint ? !analog : cur == kGaitRun && mode == 2;
  bool walk;
  if (take) {
    d.gait = g = want;
    d.walkTime = 0;
    walk = g == kGaitWalk;
  } else if (want == kGaitWalk && uint32_t(cur - kGaitRun) <= 1 && !(0.25f >= d.walkTime)) {
    d.gait = want;
    d.walkTime = 0;
    walk = true;
  } else if (want != kGaitWalk && uint32_t(want - kGaitRun) <= 1) {
    d.gait = g = want;
    d.walkTime = 0;
    walk = false;
  } else {
    g = cur;
    if (d.phase != 2 && d.phase != 3) d.walkTime = want == kGaitWalk ? dt + d.walkTime : 0.0f;
    walk = g == kGaitWalk;
  }
  float speed;
  if (walk) {
    const float w = s.walkStick;
    float t;
    if (fabs_bits(w) > 0.0001f) t = Sat(d.stick / w);
    else if (!(d.stick >= 0.0f)) t = 0;
    else t = 0.0f < d.stick ? 1.0f : 0.5f;
    speed = (s.walkMax - s.walkMin) * t + s.walkMin;
  } else if (g == kGaitRun) {
    const float w = s.walkStick, rest = 1.0f - w;
    float t;
    if (fabs_bits(rest) > 0.0001f) t = Sat((d.stick - w) / rest);
    else if (!(d.stick >= w)) t = 0;
    else t = w < d.stick ? 1.0f : 0.5f;
    speed = (s.runMax - s.runMin) * t + s.runMin;
  } else {
    float t = Sat((d.stick - 0.3f) * 0x1.89d89ep+0f);
    if (!(0.0f >= d.forcedTime)) t = Sat(d.forcedSprint);
    speed = (s.sprintMax - s.sprintMin) * t + s.sprintMin;
    d.gait = kGaitSprint;
  }
  if (d.phase == 2) speed = speed * (1.0f - Sat((d.startFade - 0.03f) * 0x1.c92492p+3f));
  return speed;
}

Vec3 ActorForward(const float* xf) {
  if (!xf) return {0.0f, 0.0f, 1.0f};
  const sf s = xf[0x1e] > 0.0f ? sf(1.0f) / sf(xf[0x1e]) : sf(0.0f);
  return {float(s * sf(xf[8])), float(s * sf(xf[9])), float(s * sf(xf[10]))};
}

static sf DotDir(const Vec3& a, const Vec3& b) {
  return (sf(a.x) * sf(b.x) + sf(a.y) * sf(b.y)) + sf(a.z) * sf(b.z);
}

Vec3 RunFacing(RunDriver& d, const Vec3& dir, float mag, mover::MoverStandard& m, const RunFacingIn& in,
               RunFacingEnv& env) {
  Vec3 out = ActorForward(in.actorXf);
  if (uint8_t(d.phase - 2) > 1) {
    Vec3 t;
    if (!env.CameraFacing(&t)) {
      d.flags150 &= 0xffffffd3;
      d.cameraAngle = 0.0f;
      return mag > 0.01f ? dir : m.facing;
    }
    const Vec3& up = m.pubSurfaceNormal;
    const sf dot = (sf(up.x) * sf(t.x) + sf(t.y) * sf(up.y)) + sf(up.z) * sf(t.z);
    const Vec3 p = Norm({float(sf(t.x) - sf(up.x) * dot), float(sf(t.y) - dot * sf(up.y)),
                         float(sf(t.z) - sf(up.z) * dot)});
    const Mat3 b = BasisFromDir(p, up);
    if (mag > 0.0001f) d.cameraAngle = Atan2(float(DotDir(dir, b.r[0])), float(DotDir(dir, b.r[2])));
    d.flags150 &= 0xffffffd3;
    return p;
  }
  if (d.flags150 & 1) {
    d.flags150 &= ~2u;
    return out;
  }
  const bool turning = !(env.GraphTime() >= d.startTurnEnd);
  const Vec3& ss = d.startStick;
  const sf toStart = (sf(ss.y) * sf(dir.y) + sf(dir.x) * sf(ss.x)) + sf(ss.z) * sf(dir.z);
  uint32_t fl = d.flags150;
  const bool away = !(toStart > 0.4f) && !turning;
  if (away || (fl & 2)) {
    if (away && d.f1e8 != 0) {
      d.f1e8 = 0;
      m.facingSpeed = 0.0f;
    }
    if (mag > 0.01f) out = dir;
    d.flags150 &= 0xffffffd3;
    return out;
  }
  const Vec3& st = d.startDir;
  const bool keepSide = uint32_t(d.direction - 0xd) <= 1 ||
                        double(float((sf(st.y) * sf(out.y) + sf(st.x) * sf(out.x)) + sf(st.z) * sf(out.z))) > 0.1;
  bool toStick = false;
  if (toStart > 0.85f || (fl & 0x20)) {
    d.flags150 = fl | 0x20;
    toStick = true;
  }
  if (in.cache1c0 && !(toStart >= 0.75f)) {
    d.flags150 &= ~0x20u;
    toStick = false;
  }
  if (toStick) d.startDir = dir;
  const wallrun::FacingRequest r{d.startDir, 100000.0f, 0.0f, 1e30f, keepSide, 1, 1};
  fl = d.flags150;
  if (turning && env.RequestFacing(&out, r))
    fl |= 8;
  else
    fl = (fl | 2) & ~0xcu;
  d.flags150 = fl;
  const Vec3& s = d.startDir;
  if (!(fabs_bits(sf(s.x) - sf(out.x)) > 0.001f) && !(fabs_bits(sf(s.y) - sf(out.y)) > 0.001f) &&
      !(fabs_bits(sf(s.z) - sf(out.z)) > 0.001f))
    d.flags150 = (fl | 2) & ~4u;
  return out;
}

static Vec3 SetLenYX(const Vec3& v, sf L) {
  const sf x = v.x, y = v.y, z = v.z;
  const sf q = (y * y + x * x) + z * z;
  const sf k = L / sqrt_ss(q);
  if (q < 1e-15f) return {float(L), 0.0f, 0.0f};
  return {float(x * k), float(y * k), float(z * k)};
}

Vec3 RunMotion(RunDriver& d, const Vec3& dir, float speed, float target, float dt, const mover::MoverStandard& m,
               const RunMotionIn& in, RunMotionEnv& env) {
  Vec3 v = dir;
  bool fromStart = false;
  d.platformTime = m.pubMode == 1 ? float(sf(dt) + sf(d.platformTime)) : 0.0f;
  if ((d.f34d & 8) && m.pubMode == 1) return {0.0f, 0.0f, 0.0f};
  if (uint8_t(d.phase - 2) <= 1 && (d.f34c & 8)) {
    if (d.f21a) d.f34c &= 0xfe;
    if (d.flags150 & 1) {
      if (d.phase != 3) return {0.0f, 0.0f, 0.0f};
      const Vec3 vel = env.MoverVelocity();
      return {float(sf(dt) * sf(vel.x)), float(sf(dt) * sf(vel.y)), float(sf(dt) * sf(vel.z))};
    }
    if (!(env.GraphTime() >= d.startRootEnd)) {
      Vec3 now, prev;
      std::memcpy(&now, in.graphRoot + 0x14, sizeof now);
      std::memcpy(&prev, d.rootRec + 0x14, sizeof prev);
      const Vec3 delta{float(sf(now.x) - sf(prev.x)), float(sf(now.y) - sf(prev.y)), float(sf(now.z) - sf(prev.z))};
      d.rootRec[0] = in.graphRoot[0];
      std::memcpy(d.rootRec + 4, in.graphRoot + 4, 0x74);
      const float len = Len(delta);
      if ((d.phase == 3 || (d.f34d & 2) || d.f21a) && delta.z > 0.0f) return SetLen(d.stopDir, len);
      v = d.startDir;
      fromStart = true;
      if (d.phase == 3) return SetLen(d.startDir, len);
    } else if (!(env.GraphTime() >= d.startTurnEnd)) {
      v = d.startDir;
    }
  }
  const RunSpeedCfg& c = env.SpeedCfg(d.gait);
  const sf cur = fmax_sse(sf(c.minSpeed), sf(speed));
  const sf t = (d.f34c & 1) ? sf(1.0f) : sf(Ramp(env.TimeInState(), c.rampStart, c.rampEnd));
  d.accel = float((sf(c.accelEnd) - sf(c.accelStart)) * t + sf(c.accelStart));
  sf acc = d.accel;
  if (!(0.0001f >= d.f26c)) acc = fmax_sse(t, sf(0.05f)) * sf(300.0f);
  sf s = Approach(float(cur), target, float(acc), c.decel, dt);
  if (d.f34c & 1) {
    d.f34c &= 0xfe;
    s = target;
  }
  const sf step = s * sf(dt);
  Vec3 out{0.0f, 0.0f, 0.0f};
  const int32_t mode = d.turnMode;
  if (((mode == 0 || (d.flags150 & 4)) && !d.sprint) || fromStart) {
    out = SetLen(v, float(step));
  } else if (mode == 1 || mode == 2) {
    const float blend = mode == 2 ? env.SteerCfg(d.gait, d.sprint).turnBlend : 0.0f;
    d.turnTime = float(sf(dt) + sf(d.turnTime));
    sf w = Ramp(d.turnTime, 0.0f, 0.001f);
    if (mode == 2) w = w * sf(blend);
    out = SetLenYX(SlerpDir(v, ActorForward(in.actorXf), float(w)), step);
  }
  if (d.phase == 9) {
    const Mat4 x = env.ActorXform();
    const sf k = in.graphSide;
    out = {float(k * sf(x.r[0].x) + sf(out.x)), float(k * sf(x.r[0].y) + sf(out.y)),
           float(k * sf(x.r[0].z) + sf(out.z))};
  }
  return out;
}

}  // namespace msm2::state

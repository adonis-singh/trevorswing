#include "msm2/state_run.h"

#include <cstring>

namespace msm2::state {

float RunSpeed(RunDriver& d, float dt, const RunSpeeds& s, float stickMin, RunStateEnv& env) {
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
  if (!(0.0001f >= d.reverseTime) || ph == 6) {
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
      const float t = float(sf(dt) + sf(d.slowTime));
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
    if (d.phase != 2 && d.phase != 3) d.walkTime = want == kGaitWalk ? float(sf(dt) + sf(d.walkTime)) : 0.0f;
    walk = g == kGaitWalk;
  }
  float speed;
  if (walk) {
    const float w = s.walkStick;
    float t;
    if (fabs_bits(w) > 0.0001f) t = Sat(d.stick / w);
    else if (!(d.stick >= 0.0f)) t = 0;
    else t = 0.0f < d.stick ? 1.0f : 0.5f;
    speed = float((sf(s.walkMax) - sf(s.walkMin)) * sf(t) + sf(s.walkMin));
  } else if (g == kGaitRun) {
    const float w = s.walkStick, rest = 1.0f - w;
    float t;
    if (fabs_bits(rest) > 0.0001f) t = Sat((d.stick - w) / rest);
    else if (!(d.stick >= w)) t = 0;
    else t = w < d.stick ? 1.0f : 0.5f;
    speed = float((sf(s.runMax) - sf(s.runMin)) * sf(t) + sf(s.runMin));
  } else {
    float t = Sat((d.stick - 0.3f) * 0x1.89d89ep+0f);
    if (!(0.0f >= d.forcedTime)) t = Sat(d.forcedSprint);
    speed = float((sf(s.sprintMax) - sf(s.sprintMin)) * sf(t) + sf(s.sprintMin));
    d.gait = kGaitSprint;
  }
  if (d.phase == 2) speed = float(sf(speed) * (sf(1.0f) - sf(Sat((d.startFade - 0.03f) * 0x1.c92492p+3f))));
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

static Vec3 Row(const Mat4& x, int i) { return {x.r[i].x, x.r[i].y, x.r[i].z}; }

void SetPhase(RunDriver& d, uint8_t phase, RunPhaseEnv& env) {
  const float now = env.PhaseClock();
  if (d.phase != phase) d.prevPhase = d.phase;
  d.phaseFlags |= 1;
  d.phaseStart = now;
  d.phase = phase;
}

bool RunStopEnded(RunDriver& d, RunPhaseEnv& env) {
  const bool ending = env.GraphNearEnd() && !env.LayerLooping();
  const float t = env.GraphTime();
  const bool event = d.phaseEventTime >= 0.0f && t > d.phaseEventTime;
  const bool timed = !(0.0f >= d.f214) && env.TimeInState() > d.f214;
  const bool slow = d.slowStop && t >= d.phase5Hold;
  return ending || event || timed || slow;
}

static bool StartClip(RunDriver& d, uint32_t clip, uint8_t phase, RunPhaseEnv& env) {
  if (!env.ClipAvailable(clip)) return false;
  d.f1e8 = int32_t(clip);
  d.phaseEventTime = -1.0f;
  d.phase5Hold = -1.0f;
  SetPhase(d, phase, env);
  return true;
}

bool RunGaitSwitch(RunDriver& d, RunPhaseEnv& env) {
  if (d.f190 == 1 && d.prevF190 == 2) return StartClip(d, 0x604b2bb7, 6, env);
  if (d.f190 == 2 && d.prevF190 == 1) return StartClip(d, 0x319829a6, 6, env);
  return false;
}

bool RunWalkRunSwitch(RunDriver& d, RunPhaseEnv& env) {
  if (env.AvoidHoldsGait()) return false;
  if (d.gait == kGaitRun && d.prevGait == kGaitWalk) return StartClip(d, 0x76742f5b, 5, env);
  if (d.gait == kGaitWalk && d.prevGait == kGaitRun) return StartClip(d, 0xf28a7c75, 5, env);
  return false;
}

void RunStopClip(RunDriver& d, RunPhaseEnv& env) {
  const bool ready = env.ClipAcquire(0xafd5ec47) && env.ClipReady();
  d.f1e8 = ready ? int32_t(0xafd5ec47) : 0;
  d.phaseEventTime = -1.0f;
  d.phase5Hold = -1.0f;
  SetPhase(d, ready ? 4 : 7, env);
  env.ClipRelease();
}

static void ResetRoot(RunDriver& d) {
  d.rootRec[0] = 0;
  std::memset(d.rootRec + 4, 0, sizeof d.rootRec - 4);
  for (const size_t off : {0x10, 0x30, 0x4c, 0x68}) {
    const float one = 1.0f;
    std::memcpy(d.rootRec + off, &one, 4);
  }
}

static void ClearStart(RunDriver& d) {
  d.direction = -1;
  d.startDir.z = 0.0f;
  d.f1e8 = 0;
  d.flags150 &= ~5u;
  d.startStick = {0.0f, 0.0f, 0.0f};
  d.startDir.x = d.startDir.y = 0.0f;
  d.startSide = {1.0f, 0.0f, 0.0f};
  d.startUp = {0.0f, 1.0f, 0.0f};
  d.stopDir = {0.0f, 0.0f, 1.0f};
}

static void KeepRows(RunDriver& d, const Mat4& xf) {
  d.startSide = Row(xf, 0);
  d.startUp = Row(xf, 1);
  d.stopDir = Row(xf, 2);
}

static float Degrees(const Vec3& v, const Mat4& xf, bool vFirst) {
  const Vec4 &s = xf.r[0], &f = xf.r[2];
  const sf y = vFirst ? (sf(v.y) * sf(s.y) + sf(v.x) * sf(s.x)) + sf(v.z) * sf(s.z)
                      : (sf(s.y) * sf(v.y) + sf(s.x) * sf(v.x)) + sf(s.z) * sf(v.z);
  const sf x = vFirst ? (sf(v.y) * sf(f.y) + sf(v.x) * sf(f.x)) + sf(v.z) * sf(f.z)
                      : (sf(f.y) * sf(v.y) + sf(f.x) * sf(v.x)) + sf(f.z) * sf(v.z);
  return float(sf(Atan2(float(y), float(x))) * sf(0x1.ca5dcp+5f));
}

bool RunTurnStart(RunDriver& d, RunPhaseEnv& env) {
  if (d.f34c & 0x40) {
    d.f34c |= 0x80;
    return false;
  }
  bool ready = false;
  if (env.ClipAcquire(d.turnClip)) {
    env.ClipVar(0xe2e03384, d.gait);
    ready = env.ClipReady();
  }
  if (ready) {
    d.dir = d.prevDir = d.startStick = d.startDir = d.reverseDir;
    KeepRows(d, env.ActorXform());
    d.flags150 |= 5;
    d.f1e8 = int32_t(d.turnClip);
    ResetRoot(d);
    d.reverseTime = 0.0f;
    d.phaseEventTime = d.startRootEnd = d.startTurnEnd = d.phase5Hold = d.f20c = -1.0f;
    const float deg = Degrees(d.reverseDir, env.ActorXform(), true);
    d.direction = !(deg >= -135.0f) ? 10 : deg > 135.0f ? 11 : 9;
  } else {
    ClearStart(d);
  }
  env.ClipRelease();
  return ready;
}

static uint8_t StopPhase(const RunDriver& d) { return d.sprint && d.f243 ? 7 : 1; }

static bool Reversed(const RunDriver& d) { return !(0.1f >= d.reverseTime); }

static void EndClip(RunDriver& d, RunPhaseEnv& env) {
  d.f1e8 = 0;
  env.ClearMoverFacingSpeed();
}

static void ToRun(RunDriver& d, RunPhaseEnv& env) {
  d.f1e8 = 0;
  SetPhase(d, 1, env);
}

static void TimedClip(RunDriver& d, uint32_t clip, uint8_t phase, RunPhaseEnv& env) {
  d.f1e8 = int32_t(clip);
  d.phaseEventTime = d.phase5Hold = -1.0f;
  SetPhase(d, phase, env);
}

// The start's end: the gait switch against the gait index the start began with.
static void StartEnd(RunDriver& d, bool sprintStop, RunPhaseEnv& env) {
  const int32_t prev = d.prevF190;
  d.prevF190 = d.startGaitIndex;
  if (!RunGaitSwitch(d, env)) SetPhase(d, sprintStop ? StopPhase(d) : 1, env);
  d.prevF190 = prev;
}

void RunPhaseStep(RunDriver& d, RunPhaseEnv& env) {
  const uint8_t phase = d.phase;
  d.phaseAtStep = phase;
  switch (phase) {
    case 0:
      if (d.f34c & 2) {
        RunStart(d, env);
        if (!(d.f34d & 4)) d.f34d &= ~0x20;
      } else {
        SetPhase(d, d.sprint && d.f243 && !(d.f34d & 0x20) ? 7 : 1, env);
        d.f34d &= ~0x20;
      }
      return;
    case 1: {
      if (Reversed(d) && RunTurnStart(d, env)) return SetPhase(d, 3, env);
      if (d.sprint && d.f243) return RunStopClip(d, env);
      if (RunGaitSwitch(d, env) || RunWalkRunSwitch(d, env)) return;
      const int32_t mode = env.CrowdMode();
      if ((mode == 1 || mode == 2) && env.PhaseTimerAge() > 3.0f) {
        TimedClip(d, mode == 1 ? 0x74dfc17b : 0x61938555, mode == 1 ? 8 : 9, env);  // crc 'Crowd_Strafe' / 'StepAround_Rht'
        d.f1f4 = 1;
      }
      return;
    }
    case 2:
      if (d.f1e8 == 0) {
        StartEnd(d, true, env);
      } else {
        const float t = env.GraphTime();
        if (Reversed(d) && t > d.startTurnEnd) {
          if (RunTurnStart(d, env)) SetPhase(d, 3, env);
          d.flags150 |= 0x10;
        } else if (RunStopEnded(d, env)) {
          EndClip(d, env);
          StartEnd(d, (d.f34d & 0x10) != 0, env);
        }
      }
      if (d.phase != 2) {
        d.f34d &= ~2;
        d.f21a = 0;
      }
      return;
    case 3: {
      if (d.f1e8 == 0) return SetPhase(d, StopPhase(d), env);
      const float t = env.GraphTime();
      const bool held = d.slowStop && t >= d.phase5Hold;
      const bool combat = d.f20c > 0.0f && t >= d.f20c && env.HasCombat();
      if (Reversed(d) && t > fmax_sse(d.startTurnEnd, d.startRootEnd)) {
        RunTurnStart(d, env);
        d.flags150 |= 0x10;
        return;
      }
      if (env.GraphNearEnd() || held || combat || (d.phaseEventTime >= 0.0f && t > d.phaseEventTime)) {
        EndClip(d, env);
        SetPhase(d, StopPhase(d), env);
      }
      return;
    }
    case 4:
      if (Reversed(d) && RunTurnStart(d, env)) return SetPhase(d, 3, env);
      if (!d.sprint) ToRun(d, env);
      if (env.GraphRunning() && !(env.GraphTime() >= d.phaseEventTime)) return;
      d.f1e8 = 0;
      return SetPhase(d, 7, env);
    case 5:
    case 6:
      if (Reversed(d) && RunTurnStart(d, env)) return SetPhase(d, 3, env);
      if (d.sprint && d.f243) TimedClip(d, 0xafd5ec47, 4, env);
      if (RunWalkRunSwitch(d, env)) return;
      if (env.GraphRunning() && !(env.GraphTime() >= d.phaseEventTime)) return;
      return ToRun(d, env);
    case 7:
      if (Reversed(d) && RunTurnStart(d, env)) return SetPhase(d, 3, env);
      if (!d.sprint) return ToRun(d, env);
      if (d.f17c && !d.prevF17c) TimedClip(d, 0xafd5ec47, 4, env);
      return;
    case 8:
    case 9:
      d.f1f4 = 0;
      if (d.sprint && d.f243) return RunStopClip(d, env);
      if (RunGaitSwitch(d, env) || RunWalkRunSwitch(d, env)) return;
      if (env.PhaseTimerAge() > (phase == 8 ? 3.0f : 2.0f)) return ToRun(d, env);
      d.f1f4 = 1;
      return;
    default:
      return;
  }
}

// 0x1301da0
static int32_t StartDirectionClass(int32_t direction) {
  switch (direction) {
    case 4: return 2;
    case 5: case 6: case 7: return 0;
    case 8: return 3;
    case 9: case 10: case 11: return 1;
    default: return -1;
  }
}

void RunStart(RunDriver& d, RunPhaseEnv& env) {
  const Mat4 xf = env.ActorXform();
  const float deg = Degrees(d.dir, xf, false);
  d.direction = !(deg >= -135.0f) ? 10 : deg > 135.0f ? 11 : !(deg >= -45.0f) ? 4 : deg > 45.0f ? 8 : 5;
  ResetRoot(d);
  d.startGaitIndex = env.GaitIndex();
  const auto timesUnset = [&] {
    d.phaseEventTime = d.startRootEnd = d.startTurnEnd = d.phase5Hold = d.f20c = d.f21c = -1.0f;
    d.slowTime = 0.0f;
  };
  if (d.f34d & 4) {
    SetPhase(d, 2, env);
    timesUnset();
    d.f1e8 = env.CurrentClipId();
    d.startStick = Row(xf, 2);
    KeepRows(d, xf);
    return;
  }
  const Vec3& v = d.dir;
  const sf q = (sf(v.x) * sf(v.x) + sf(v.y) * sf(v.y)) + sf(v.z) * sf(v.z);
  d.startStick = d.startDir = fabs_bits(sf(1.0f) - q) > 0.2f ? Row(xf, 2) : d.dir;
  KeepRows(d, xf);
  d.flags150 |= 4;
  d.f1e8 = int32_t((d.f34d & 2) ? d.turnClip : d.startClip);
  timesUnset();
  SetPhase(d, 2, env);
  const bool clip = env.ClipAcquire(uint32_t(d.f1e8));
  if (clip) {
    env.ClipVar(0xe2e03384, d.gait);
    env.ClipEnum(0xbcb74ebf, StartDirectionClass(d.direction));
    env.ClipVar(0x4548da6, d.direction);
  }
  const bool turn = uint32_t(d.direction - 9) <= 2;
  if (!(clip && env.ClipReady() && (turn || !(d.f34d & 1)))) {
    ClearStart(d);
    SetPhase(d, d.sprint && d.f243 ? 4 : 1, env);
  }
  env.ClipRelease();
}

void RunPhaseEvents(RunDriver& d, RunPhaseEventsEnv& env) {
  if (uint8_t(d.phase - 2) > 4) {
    d.f34f |= 8;
    d.quickStart = 0;
    return;
  }
  if (d.quickStart) {
    d.f34f |= 8;
    d.f204 = d.phaseEventTime = d.startRootEnd = d.startTurnEnd = d.phase5Hold = d.f21c = -1.0f;
    d.quickStart = 0;
  }
  if (0.0f > d.phaseEventTime) {
    d.phaseEventTime = 500.0f;
    float t[4];
    const uint32_t n = env.EventTimes(0x3bff28c9, t, 4);
    if (n) {
      const float now = env.TimeInPhase();
      for (uint32_t i = 0; i < n; ++i)
        if (!(now >= t[i])) {
          d.phaseEventTime = t[i];
          break;
        }
      if (!(d.f34d & 4)) d.phaseEventTime = t[n - 1];
    }
  }
  if (0.0f > d.startRootEnd) {
    const float v = env.EventTime(0x3889fb34);
    d.startRootEnd = v < -0.0001f ? 0.0f : v;
  }
  if (0.0f > d.startTurnEnd) {
    const float v = env.EventTime(0x54638a5f);
    d.startTurnEnd = v >= -0.0001f ? v : d.startRootEnd;
  }
  if (0.0f > d.phase5Hold) {
    const float v = env.EventTime(0xdaec0b0d);
    d.phase5Hold = v < -0.0001f ? 1e30f : v;
    d.slowStop = 0;
  }
  if (0.0f > d.f21c) d.f21c = env.EventTime(0xdaa19778);
  if (!(0.0f > d.f204)) return;
  RunAllowIdleTransitions(d, env);
}

void RunAllowIdleTransitions(RunDriver& d, RunPhaseEventsEnv& env) {
  if (!(0.0f > d.f204)) return;  // 0x1307f69; JumpLand calls this even after the event was resolved.
  const RunIdleEvents ev = env.AllowIdleEvents();
  const auto take = [&](const RunIdleEvent& e) {
    d.allowIdleValue = e.value;
    d.f34f = uint8_t((d.f34f & 0xf7) | (e.flag & 1) << 3);
  };
  if (ev.track) take(ev.trackEv);
  if (ev.cfg) {
    d.f204 = ev.cfgTime;
    if (!ev.track) take(ev.cfgEv);
  }
  if (!(d.f204 >= 0.0f)) {
    d.allowIdleValue = 0;
    d.f204 = float(fmax_sse(sf(d.startTurnEnd), sf(0.2f)));
  }
}

void RunInput(RunDriver& d, RunSpeeds& o, float dt, const mover::MoverStandard& mv, RunInputEnv& env) {
  const RunSpeedTable& t = env.SpeedTable();
  const Mat4 xf = env.ActorXform();
  const sf a = AngleBetweenXZ({xf.r[2].x, xf.r[2].y, xf.r[2].z}, mv.facing);
  const sf straight =
      sf(1.0f) - fmin_sse(fmax_sse(a * sf(0x1.e8ec8ap+0f) - sf(0x1.111112p-2f), sf(0.0f)), sf(1.0f));
  const sf b = d.straightBlend;
  if (straight > b) {
    const sf rate = fmax_sse(fmin_sse(sf(dt) * sf(6.0f) + sf(d.straightRate), sf(0x1.851eb8p-2f)), sf(0.25f));
    d.straightRate = float(rate);
    d.straightBlend = float(fmin_sse(rate * sf(dt) + b, sf(1.0f)));
  } else {
    d.straightRate = 0.25f;
    d.straightBlend = float(fmax_sse(b - sf(dt) * sf(1.5f), straight));
  }
  const bool full = env.WalkStickFull();
  const sf bl = d.straightBlend;
  const auto lerp = [&](const float* v) { return float((sf(v[1]) - sf(v[0])) * bl + sf(v[0])); };
  o.walkMin = t.walkMin, o.walkMax = t.walkMax, o.runMin = t.runMin;
  o.runMax = lerp(t.runMax);
  o.walkStick = float(fmin_sse(sf(t.walkStick), sf(0x1.00418ap+0f)));
  o.sprintMin = lerp(t.sprintMin);
  sf bonus = env.TrackerSprintBonus();
  if (d.f17c) bonus = fmax_sse(bonus, sf(1.0f));
  o.sprintMax = float(sf(lerp(t.sprintMax)) + bonus);
  if (full) o.walkStick = 0x1.028f5cp+0f;
  const sf rm = fmax_sse(sf(o.runMax) - sf(env.RunSpeedCut()), sf(o.walkMax));
  o.runMin = float(fmin_sse(rm, sf(o.runMin)));
  o.runMax = float(rm);
  if (d.phase == 8) {
    o.walkMin = float(sf(o.walkMin) * sf(0.5f));
    o.walkMax = float(sf(o.walkMax) * sf(0.4f));
  }
}

static bool Small(const Vec3& v) {
  return !(fabs_bits(sf(v.x)) > 0.0001f) && !(fabs_bits(sf(v.y)) > 0.0001f) && !(fabs_bits(sf(v.z)) > 0.0001f);
}

static bool Unset(float x) { return x == 0.0f || x != x; }

void RunStick(RunDriver& d, float dt, const RunSpeeds& sp, const RunStickIn& in, RunStickEnv& env) {
  d.rawStick = env.HasRawStickComponent();
  d.dir = env.StickDir(float(fmin_sse(fmax_sse(sf(env.TimeInState()) - sf(0.02f), sf(0.0f)), sf(0.14f))));
  Vec3 raw = env.StickDir(0.0f);
  d.stick = env.StickMagnitude();
  if (env.HalfStickZone()) d.stick = float(sf(d.stick) * sf(0.5f));
  if (d.rawStick || d.phase == 3) d.dir = raw;
  if (Small(d.dir) && !Small(raw)) d.dir = raw;
  if (Small(d.dir) && !Small(d.prevDir)) d.dir = raw = d.prevDir;
  if (Small(d.dir)) d.stick = 0.0f;
  env.StickModify(&d.dir, &d.stick);
  env.StickModify(&raw, &d.stick);
  if (!(0.0f >= d.timer28c)) {
    d.dir = raw = d.forcedDir;
    d.stick = float(fmax_sse(sf(d.stick), sf(0.2f)));
  }
  d.startFade = d.stick >= in.stickMin ? 0.0f : float(sf(dt) + sf(d.startFade));
  if (d.stick >= 0.01f) {
    d.stickHeldTime = d.stick >= 0.7f ? float(sf(dt) + sf(d.stickHeldTime)) : 0.0f;
  } else {
    if (!(Unset(d.prevDir.x) && Unset(d.prevDir.y) && Unset(d.prevDir.z))) d.dir = d.prevDir;
    d.stickHeldTime = 0.0f;
  }

  const Vec3 vel = env.MoverVelocity();
  const uint8_t ph = d.phase;
  const bool moving = ph == 1 || uint8_t(ph - 4) <= 3;
  const Vec3 ref = ph == 3 ? d.startDir : d.prevDir;
  const sf ax = fabs_bits(sf(vel.x)), az = fabs_bits(sf(vel.z));
  const sf mx = fmax_sse(az, ax);
  const sf inv = sf(1.0f) / mx;
  const sf zs = sf(vel.z) * inv, xs = sf(vel.x) * inv;
  const sf planar = sf(0.0f) < mx ? sqrt_ss(zs * zs + xs * xs) * mx : sf(0.0f);
  Vec3 hv = d.prevDir;
  if (planar > 0.01f) {
    const sf m2 = fmax_sse(fmax_sse(sf(0.0f), az), ax);
    if (m2 > 0.0f) {
      const sf i = sf(1.0f) / m2;
      const sf a = sf(vel.x) * i, b = i * sf(0.0f), c = sf(vel.z) * i;
      const sf r = sf(1.0f) / sqrt_ss((b * b + a * a) + c * c);
      hv = {float(a * r), float(b * r), float(c * r)};
    } else {
      hv = {vel.x, 0.0f, vel.z};
    }
  }
  const sf dotRef = (sf(raw.y) * sf(ref.y) + sf(raw.x) * sf(ref.x)) + sf(raw.z) * sf(ref.z);
  const sf dotVel = (sf(hv.y) * sf(raw.y) + sf(hv.x) * sf(raw.x)) + sf(raw.z) * sf(hv.z);
  const Vec3 f = ActorForward(in.actorXf);
  const sf dotFwd = (sf(f.y) * sf(raw.y) + sf(raw.x) * sf(f.x)) + sf(f.z) * sf(raw.z);

  if (ph == 3 && 0.3f > d.stick) d.dir = d.startDir;
  const float stick = d.stick;
  const bool held = 0.3f >= d.stickHeldTime || !(0.0f >= d.reverseTime);
  const Vec3& p = d.prevDir;
  const bool back = stick > 0.5f && !((sf(raw.y) * sf(p.y) + sf(raw.x) * sf(p.x)) + sf(raw.z) * sf(p.z) >= -0.7f);
  if ((held || back) && ph != 0 && (d.f34c & 0x10)) {
    const sf x = ph != 3 && moving ? fmin_sse(fmin_sse(dotVel, dotRef), dotFwd) : dotRef;
    if (x >= (ph == 3 ? -0.4f : -0.71f) || !(stick > 0.01f)) {
      d.reverseTime = 0.0f;
    } else {
      if (!(d.f34c & 0x20)) d.reverseTime = ph != 3 ? float(sf(dt) + sf(d.reverseTime)) : 1.0f;
      d.reverseDir = raw;
      d.dir = ref;
    }
  }
  if (!(dotRef >= -0.1f) && !(stick >= 0.8f)) {
    d.backTime = float(sf(dt) + sf(d.backTime));
    if (!(d.backTime >= 0.1f)) d.dir = d.prevDir;
  } else {
    d.backTime = 0.0f;
  }
  float s = stick;
  if (!(stick >= sp.walkStick) && !(sp.walkStick >= d.prevStick) &&
      !(sf(sp.walkStick) - sf(stick) >= sf(in.walkBand))) {
    s = float(sf(stick) + sf(in.walkBand));
    d.stick = s;
  }
  d.prevStick = s;
  if (s >= 0.01f) d.prevDir = d.dir;

  d.inputMode = env.InputMode();
  const sf g = sf(float(in.frameDt));
  const auto down = [&](float v) { return v > g || !(g >= 0.0f) ? float(sf(v) - g) : 0.0f; };
  d.sprintCooldown = down(d.sprintCooldown);
  d.sprintHold = down(d.sprintHold);
  const uint8_t was = d.sprint;
  if (!(d.sprintCooldown > 0.0001f)) {
    const bool button = env.Vf150();
    bool start = false;
    if (d.sprintArmed && env.RunButton()) {
      d.runHeld = 1;
      start = button;
    } else {
      d.runHeld = 0;
    }
    if (!start) start = !(0.0f >= d.forcedTime) && d.forcedGait == kGaitSprint;
    d.sprintArmed = 1;
    if (start) {
      d.sprint = 1;
      d.sprintHold = 0.2f;
    } else if (0.0001f > d.sprintHold) {
      d.sprint = 0;
    }
  }
  if (d.sprint != was) d.sprintCooldown = 0.5f;
  const float tracker = env.TrackerStep();
  d.prevF17c = d.f17c;
  d.f17c = !(0.0001f >= tracker);
}

void RunAvoid(RunDriver& d, float dt, Vec3* motion, float target, const float* xf, const RunAvoidIn& in,
              RunAvoidEnv& env) {
  const RunAvoidTuning& t = in.tuning;
  Vec3& m = *motion;
  const sf mx = fmax_sse(fabs_bits(sf(m.x)), fmax_sse(fabs_bits(sf(m.z)), fabs_bits(sf(m.y))));
  Vec3 n = m;
  sf speed = 0.0f;
  if (mx > 0.0f) {
    const sf i = sf(1.0f) / mx;
    const sf z = i * sf(m.z), y = i * sf(m.y), x = i * sf(m.x);
    const sf q = sqrt_ss((x * x + y * y) + z * z);
    const sf r = sf(1.0f) / q;
    n = {float(r * x), float(r * y), float(r * z)};
    speed = q * mx;
  }
  Vec3 side{1.0f, 0.0f, 0.0f};
  Vec3 o{-0x1p20f, -0x1p20f, -0x1p20f};
  if (xf) {
    const sf s = xf[0x1c] > 0.0f ? sf(1.0f) / sf(xf[0x1c]) : sf(0.0f);
    side = {float(s * sf(xf[0])), float(s * sf(xf[1])), float(s * sf(xf[2]))};
    o = {xf[12], xf[13], xf[14]};
  }

  sf ax = 0.0f, ay = 0.0f, az = 0.0f, tw = 0.0f;
  bool near = false, bump = false;
  for (int k = 0; k < in.count; ++k) {
    const AvoidPoint& e = in.points[k];
    if (e.bump) bump = true;
    if (e.radius > 2.0f) continue;
    if (!(e.radius >= 0.5f)) near = true;
    const sf dz = sf(e.pos.z) - sf(o.z), dy = sf(e.pos.y) - sf(o.y), dx = sf(e.pos.x) - sf(o.x);
    const sf m3 = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
    sf ux = dx, uy = dy, uz = dz;
    if (m3 > 0.0f) {
      const sf i = sf(1.0f) / m3;
      const sf z = i * dz, y = i * dy, x = i * dx;
      const sf r = sf(1.0f) / sqrt_ss((x * x + y * y) + z * z);
      uz = r * z, uy = r * y, ux = r * x;
    }
    const sf sideDot = (uy * sf(side.y) + ux * sf(side.x)) + uz * sf(side.z);
    const sf ahead = (uy * sf(n.y) + sf(n.x) * ux) + uz * sf(n.z);
    if (!(ahead > t.aheadMin)) continue;
    const sf proj = (dx * sf(n.x) + dy * sf(n.y)) + dz * sf(n.z);
    const sf cz = proj * sf(n.z), cy = proj * sf(n.y), cx = sf(n.x) * proj;
    const sf qy = (cy + sf(o.y)) - sf(e.pos.y), qx = (cx + sf(o.x)) - sf(e.pos.x), qz = (cz + sf(o.z)) - sf(e.pos.z);
    const sf m4 = fmax_sse(fmax_sse(fabs_bits(qz), fabs_bits(qy)), fabs_bits(qx));
    const sf i4 = sf(1.0f) / m4;
    const sf a = i4 * qy, b = i4 * qz, c = i4 * qx;
    const sf dist = sf(0.0f) < m4 ? sqrt_ss((a * a + c * c) + b * b) * m4 : sf(0.0f);
    if (dist > t.nearDist) {
      if (!(dist >= 1.5f)) tw = tw + sf(sideDot < 0.0f ? -0.5f : 0.5f);
      continue;
    }
    const sf k1 = (ahead / fmax_sse(sf(e.radius), sf(0.25f))) * ahead;
    const sf sp = fmin_sse(fmax_sse(speed / sf(dt), sf(1.0f)), sf(t.speedScaleMax));
    sf f = (k1 * sp) * (sf(1.0f) - dist / sf(t.nearDist));
    if (sideDot >= 0.0f) {
      f = -f;
      tw = tw + sf(0.5f);
    } else {
      tw = tw + sf(-0.5f);
    }
    ax = ax + f * sf(side.x), ay = ay + f * sf(side.y), az = az + f * sf(side.z);
  }

  const sf m5 = fmax_sse(fmax_sse(fabs_bits(ay), fabs_bits(az)), fabs_bits(ax));
  const sf px = ax / m5, py = ay / m5, pz = az / m5;
  const sf q5 = sqrt_ss((py * py + px * px) + pz * pz);
  const sf plen = sf(0.0f) < m5 ? q5 * m5 : sf(0.0f);
  Vec3& p = d.avoidPush;
  if (plen > t.pushMax) {
    if (m5 > 0.0f) {
      const sf r = sf(1.0f) / q5;
      ay = r * py, az = r * pz, ax = px * r;
    }
    ax = ax * sf(t.pushMax), ay = ay * sf(t.pushMax), az = az * sf(t.pushMax);
  } else if (!(plen >= 0.1f)) {
    ax = sf(-0.1f) * sf(p.x), ay = sf(-0.1f) * sf(p.y), az = sf(-0.1f) * sf(p.z);
  }
  const sf blend = sf(dt) * sf(t.pushBlend);
  const sf ny = (ay - sf(p.y)) * blend + sf(p.y);
  const sf nz = (az - sf(p.z)) * blend + sf(p.z);
  const sf nx = (ax - sf(p.x)) * blend + sf(p.x);
  p = {float(nx), float(ny), float(nz)};
  const sf m6 = fmax_sse(fmax_sse(fabs_bits(ny), fabs_bits(nz)), fabs_bits(nx));
  const sf i6 = sf(1.0f) / m6;
  const sf a6 = i6 * nx, b6 = ny * i6, c6 = nz * i6;
  const sf plen2 = sf(0.0f) < m6 ? sqrt_ss((b6 * b6 + a6 * a6) + c6 * c6) * m6 : sf(0.0f);
  if (plen2 > t.pushSlow) {
    speed = speed - fmin_sse(fmax_sse(plen2 - sf(t.pushSlow), sf(0.1f)), sf(3.0f));
    const Vec3 u = Norm(p);
    p = {float(sf(t.pushSlow) * sf(u.x)), float(sf(t.pushSlow) * sf(u.y)), float(sf(t.pushSlow) * sf(u.z))};
  } else if (near) {
    speed = fmin_sse(sf(in.slow[d.sprint ? 1 : 0]) * sf(target) * sf(dt), speed);
  }
  if (near || bump) env.AvoidBump();

  const sf dts = sf(dt);
  m = {float(dts * sf(p.x) + sf(m.x)), float(dts * sf(p.y) + sf(m.y)), float(dts * sf(p.z) + sf(m.z))};
  const Vec3 mn = Norm(m);
  m = {float(speed * sf(mn.x)), float(speed * sf(mn.y)), float(speed * sf(mn.z))};
  const sf tc = fmin_sse(fmax_sse(tw, sf(-0.5f)), sf(0.5f)) + sf(0.5f);
  d.twist = float((tc - sf(d.twist)) * (dts * sf(4.0f)) + sf(d.twist));
}

static Vec3 SetLenYX(const Vec3& v, sf L) {
  const sf x = v.x, y = v.y, z = v.z;
  const sf q = (y * y + x * x) + z * z;
  const sf k = L / sqrt_ss(q);
  if (q < 1e-15f) return {float(L), 0.0f, 0.0f};
  return {float(x * k), float(y * k), float(z * k)};
}

static Vec3 Flatten(const Vec3& p, const Vec3& n) {
  const sf dot = (sf(p.x) * sf(n.x) + sf(p.y) * sf(n.y)) + sf(p.z) * sf(n.z);
  return {float(sf(p.x) - sf(n.x) * dot), float(sf(p.y) - dot * sf(n.y)), float(sf(p.z) - sf(n.z) * dot)};
}

void RunWall(RunDriver& d, Vec3* motion, const mover::MoverStandard& mv, const float* xf, double frameDt,
             RunWallEnv& env) {
  const sf g = sf(float(frameDt));
  const float v = d.wallTime;
  bool slide = v > g || !(g >= 0.0f);
  d.wallTime = slide ? float(sf(v) - g) : 0.0f;
  Vec3& mo = *motion;
  float k = 0.6f;
  const uint8_t contact = mv.f1a8;
  if (contact) {
    d.wallNormal = Norm(Flatten(mv.contact16c, mv.publishedUp));
    const sf x = d.wallNormal.x, y = d.wallNormal.y, z = d.wallNormal.z;
    const sf mx = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
    const sf i = sf(1.0f) / mx;
    const sf a = i * y, b = i * z, c = i * x;
    const sf len = sf(0.0f) < mx ? sqrt_ss((a * a + c * c) + b * b) * mx : sf(0.0f);
    slide = false;
    if (len > 0.1f && !((y * sf(mo.y) + x * sf(mo.x)) + z * sf(mo.z) >= 0.0f)) {
      d.wallTime = 0.15f;
      slide = true;
    }
    const float row0[3] = {xf ? xf[0] : 1.0f, xf ? xf[1] : 0.0f, xf ? xf[2] : 0.0f};
    sf dx = sf(mv.contact160.x) - sf(xf ? xf[12] : 0.0f), dz = sf(mv.contact160.z) - sf(xf ? xf[14] : 0.0f);
    const sf m2 = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
    if (m2 > 0.0f) {
      const sf i2 = sf(1.0f) / m2;
      const sf zz = dz * i2, xx = dx * i2;
      const sf r = sf(1.0f) / sqrt_ss(zz * zz + xx * xx);
      dx = r * xx, dz = r * zz;
    }
    d.wallSide = (sf(row0[1]) * sf(0.0f) + sf(row0[0]) * dx) + sf(row0[2]) * dz > 0.0f;
  } else {
    Vec3 p;
    if (env.WallComponent(&p)) {
      d.wallNormal = Norm(Flatten(p, mv.publishedUp));
      k = 0.7f;
      d.wallTime = 0.15f;
      slide = true;
    }
  }
  if (slide) {
    const Vec3 w = d.wallNormal;
    const sf mx = mo.x, my = mo.y, mz = mo.z;
    const sf dot = (sf(w.x) * mx + my * sf(w.y)) + mz * sf(w.z);
    const Vec3 t{float(mx - sf(w.x) * dot), float(my - sf(w.y) * dot), float(mz - sf(w.z) * dot)};
    const Vec3 n = Norm(mo);
    const sf q = (sf(w.x) * sf(n.x) + sf(w.y) * sf(n.y)) + sf(w.z) * sf(n.z);
    const sf s = fmin_sse(fmax_sse((q - sf(-0.6f)) * sf(0x1.aaaaaap+1f), sf(0.0f)), sf(1.0f));
    if (s > 0.0001f) {
      const sf L = Len(mo);
      const sf tt = fmin_sse(fmax_sse(sf(crt_powf(float(s), 0.35f)), sf(0.45f)), sf(1.0f));
      const sf a = fmin_sse(tt * (L * sf(k)), L);
      const Vec3 pa = SetLenYX(t, a);
      const Vec3 pb = SetLen(mo, float(L - a));
      mo = {float(sf(pa.x) + sf(pb.x)), float(sf(pa.y) + sf(pb.y)), float(sf(pa.z) + sf(pb.z))};
    }
  }
  if (!contact && d.prevWallContact) env.WallContactEnded(d.wallSide);
  d.prevWallContact = contact;
}

// 0x3129560(out, v, angle): v turned about +Y.
static Vec3 RotateY(const Vec3& v, float angle) {
  float s, c;
  SinCos(&s, &c, angle);
  return {float(sf(v.x) * sf(c) + sf(v.z) * sf(s)), v.y, float(sf(v.z) * sf(c) - sf(v.x) * sf(s))};
}

void RunFrame(RunDriver& d, float dt, mover::MoverStandard& m, const RunFrameIn& in, RunFrameEnv& env) {
  env.ComponentTick(dt);
  const Mat4 xf = env.ActorXform();
  d.liftFeet = MoveTowards(d.liftFeet, d.sprint ? 0x1.333334p-3f : 0.0f, 2.0f, dt);
  env.LiftFeet({0.0f, 0.0f, d.liftFeet});
  env.PhaseEvents(d);
  d.f190 = env.GaitIndex();
  RunSpeeds sp;
  RunInput(d, sp, dt, m, env);
  const sf ramp = (d.f34c & 1) ? sf(1.0f)
                               : fmin_sse(fmax_sse((sf(env.TimeInState()) - sf(0.1f)) * sf(0x1.1c71c8p+0f), sf(0.0f)),
                                          sf(1.0f));
  d.f220 = float(ramp * sf(0.75f));
  if (!d.startDone && env.IsMaryJane()) d.f220 = 0.0f;
  d.startDone = uint8_t(d.phase - 2) <= 1 ? env.TimeInPhase() >= d.f204 : true;
  RunStick(d, dt, sp, {in.actorXf, in.stickMin, in.walkBand, in.frameDt}, env);

  const sf inv = sf(0.0f) < sf(m.pubMoveTime) ? sf(1.0f) / sf(m.pubMoveTime) : sf(0.0f);
  const sf vx = ((sf(m.actorDelta.x) - sf(m.pub178.x)) - sf(m.velocity.x)) * inv;
  const sf vy = ((sf(m.actorDelta.y) - sf(m.pub178.y)) - sf(m.velocity.y)) * inv;
  const sf vz = ((sf(m.actorDelta.z) - sf(m.pub178.z)) - sf(m.velocity.z)) * inv;
  const Vec3& n = m.moveNormal;
  const sf along = (vx * sf(n.x) + vy * sf(n.y)) + vz * sf(n.z);
  sf speed = Len({float(vx - along * sf(n.x)), float(vy - along * sf(n.y)), float(vz - along * sf(n.z))});
  if (m.slopeScale >= 0.0001f) speed = speed / sf(m.slopeScale);
  const float target = RunSpeed(d, dt, sp, in.stickMin, env);
  const float cur = float(fmin_sse(speed, sf(sp.sprintMax)));
  RunPhaseStep(d, env);

  const Vec3& sd = d.dir;
  const sf q = (sf(sd.x) * sf(sd.x) + sf(sd.y) * sf(sd.y)) + sf(sd.z) * sf(sd.z);
  Vec3 dir = fabs_bits(sf(1.0f) - q) > 0.2f ? Row(xf, 2) : d.dir;
  const RunFacingIn fin{in.actorXf, in.cache1c0};
  const RunMotionIn min{in.actorXf, in.graphRoot, in.graphSide};
  Vec3 facing = RunFacing(d, dir, d.stick, m, fin, env);
  Vec3 motion = RunMotion(d, dir, cur, target, dt, m, min, env);
  if (env.GotoActive()) {
    const float* exf;
    if (!env.StickGate(d.dir)) {
      dir = facing = Row(xf, 2);
      motion = {0.0f, 0.0f, 0.0f};
    } else if (env.GotoEntity(&exf)) {
      const float lo = env.GotoAngleMin();
      const float hi = env.GotoAngleMax();
      const Vec3 ef = ActorForward(exf);
      const float a = AngleBetweenUnnorm(d.dir, ef);
      if (a > lo && !(a > hi)) {
        const Vec3 side = Row(env.ActorXform(), 0);
        const sf s = (sf(side.y) * sf(d.dir.y) + sf(side.x) * sf(d.dir.x)) + sf(side.z) * sf(d.dir.z);
        dir = RotateY(ef, float(sf(sf(0.0f) <= s ? 1.0f : -1.0f) * sf(lo)));
      }
      facing = RunFacing(d, dir, d.stick, m, fin, env);
      motion = RunMotion(d, dir, cur, target, dt, m, min, env);
    }
  }
  env.SprintEffects(d, in);
  RunAvoid(d, dt, &motion, target, in.actorXf, in.avoid, env);
  RunWall(d, &motion, m, in.actorXf, in.frameDt, env);
  const Vec3 drift = env.Drift();
  if ((sf(drift.x) * sf(drift.x) + sf(drift.y) * sf(drift.y)) + sf(drift.z) * sf(drift.z) > sf(0.0001f)) {
    const sf k = sf(0.15f) * sf(dt);
    motion = {float(sf(drift.x) * k + sf(motion.x)), float(sf(drift.y) * k + sf(motion.y)),
              float(k * sf(drift.z) + sf(motion.z))};
  }
  Vec3 pushMotion = motion, pushFacing = facing, pushTarget{0.0f, 0.0f, 0.0f}, pushOffset{0.0f, 0.0f, 0.0f};
  if (env.ObstaclePush(&pushMotion, &pushFacing, &pushTarget, &pushOffset)) {
    const Vec3 pos = Row(xf, 3);
    const Vec3 p = MoveTowardsV({float(sf(pos.x) + sf(pushOffset.x)), float(sf(pos.y) + sf(pushOffset.y)),
                                 float(sf(pos.z) + sf(pushOffset.z))},
                                pushTarget, 0.25f, dt);
    motion = {float(sf(p.x) - sf(pos.x)), float(sf(p.y) - sf(pos.y)), float(sf(p.z) - sf(pos.z))};
    if (uint8_t(d.phase - 2) > 1) facing = pushFacing;
  }

  RunAction a;
  a.snapFacing = (d.flags150 >> 3) & 1;
  d.f154 = (d.flags150 >> 4) & 1;
  a.cb342342 = (d.sprint && d.phase == 3) || d.f17c;
  a.motion = motion;
  a.facing = facing;
  a.stick = d.stick;
  a.f1e8 = d.f1e8;
  a.animRateScale = d.f1f4;
  a.direction = d.direction;
  a.gait = d.gait;
  a.f154 = d.f154;
  a.sprinting = d.sprint;
  a.f34fBit2 = (d.f34f >> 2) & 1;
  a.twist = d.twist;
  env.SendAction(a);

  const sf invDt = sf(1.0f) / fmax_sse(sf(dt), sf(0.001f));
  if (!d.sprint || d.phase == 3 || !(sf(Len(motion)) * invDt >= 0.01f)) {
    d.momentum = {0.0f, 0.0f, 0.0f};
  } else {
    const RunMomentumCfg& c = env.MomentumCfg();
    const Mat4 x3 = env.ActorXform();
    const Vec3 dn = Norm(motion);
    const sf L = Len(d.momentum);
    const Vec3 prev = !(L >= 0.001f) ? Row(x3, 2) : Norm(d.momentum);
    const float t = Ramp(float(sf(AngleBetween(prev, dn)) * sf(0x1.ca5dcp+5f) * invDt), c.turnLo, c.turnHi);
    const sf len = !(t >= 0.0001f) ? fmin_sse(sf(dt) * sf(c.grow) + L, sf(1.0f))
                                   : fmax_sse(L - sf(t) * sf(c.shrink) * sf(dt), sf(0.0f));
    d.momentum = {float(len * sf(dn.x)), float(len * sf(dn.y)), float(len * sf(dn.z))};
  }
  d.flags150 &= 0xffffffee;

  bool was[2], runs[2];
  float* timers[2] = {&d.timer28c, &d.forcedTime};
  for (int i = 0; i < 2; ++i) {
    const float v = *timers[i];
    was[i] = v > 0.0f;
    runs[i] = v > dt || !(dt >= 0.0f);
    *timers[i] = runs[i] ? float(sf(v) - sf(dt)) : 0.0f;
  }
  if (was[1] && !runs[1]) env.ForcedGaitEnded();
  if ((was[0] || was[1]) && !(runs[0] || runs[1])) env.TimersEnded();
  d.prevGait = d.gait;
  d.prevF190 = d.f190;
  env.SetSprinting(d.sprint);
  if (env.HasEffect()) {
    const bool on = d.f34f & 1;
    if (env.EffectWanted()) {
      if (!on) {
        env.Effect(true);
        d.f34f |= 1;
      }
    } else if (on) {
      env.Effect(false);
      d.f34f &= 0xfe;
    }
  }
}

void RunFrameEnv::SprintEffects(RunDriver& d, const RunFrameIn& in) {
  if (in.tm800) {
    const bool fx = (*in.tm800 & 0xf) == 0xf && d.sprint && !SprintFxBlocked();
    d.f34f = uint8_t((d.f34f & 0xfb) | (fx ? 4 : 0));
  }
}

Vec3 RunMotion(RunDriver& d, const Vec3& dir, float speed, float target, float dt, const mover::MoverStandard& m,
               const RunMotionIn& in, RunMotionEnv& env) {
  Vec3 v = dir;
  bool fromStart = false;
  d.platformTime = m.pubMode == 1 ? float(sf(dt) + sf(d.platformTime)) : 0.0f;
  if ((d.f34d & 8) && m.pubMode == 1) return {0.0f, 0.0f, 0.0f};
  if (uint8_t(d.phase - 2) <= 1 && (d.f34c & 8)) {
    if (d.f21a) d.f34c &= 0xfe;
    env.MotionClipLookup();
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
  const sf cur = fmax_sse(sf(c.absoluteSpeedMin), sf(speed));
  const sf t = (d.f34c & 1) ? sf(1.0f) : sf(Ramp(env.TimeInState(), c.rampStart, c.rampEnd));
  d.accel = float((sf(c.accelMax) - sf(c.accelMin)) * t + sf(c.accelMin));
  sf acc = d.accel;
  if (!(0.0001f >= d.wallTime)) acc = fmax_sse(t, sf(0.05f)) * sf(300.0f);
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
    const float blend = mode == 2 ? env.SteerCfg(d.gait, d.sprint).inputFaceBlend : 0.0f;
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

// Driver vf 0xf0 0x1304ae0.
static void LookOffsets(const RunDriver& d, bool refresh, double clock, float* yaw, float* pitch,
                        RunTransitionEnv& env) {
  if (refresh && !(d.lookUntil >= 0.0f && float(clock) >= d.lookUntil)) env.LookRefresh(!d.sprint);
  *yaw = env.LookYaw();
  *pitch = env.LookPitch();
}

void RunSendUpdate(RunDriver& d, RunTransitionEnv& env) {
  RunUpdate u{};
  u.startDir = d.f1e8 ? &d.startDir : nullptr;
  float yawOff, pitchOff;
  LookOffsets(d, false, 0.0, &yawOff, &pitchOff, env);
  const Vec3 f = Row(env.ActorXform(), 2);
  u.yaw = WrapPi(float(sf(Atan2(f.x, f.z)) + sf(yawOff)));
  u.pitch = WrapPi(float(sf(-Atan2(f.y, Len2(f))) + sf(pitchOff)));
  u.gait = uint8_t(d.gait);
  u.hasF1e8 = d.f1ec != d.f1e8 || d.f154;
  u.f1e8 = d.f1e8;
  if (u.hasF1e8) d.f1ec = d.f1e8;
  u.direction = d.direction;
  env.SendUpdate(u);
}

// 0x1307bd0: in the start and the stop the idle is allowed from +0x204's phase time.
static bool IdleAllowed(const RunDriver& d, RunStateEnv& env) {
  if (uint8_t(d.phase - 2) > 1) return true;
  return env.TimeInPhase() >= d.f204;
}

// Driver vf37 0x13054f0: the graph is past the stop's end +0x20c (not in phases 4 and 7).
bool RunPastStopEnd(const RunDriver& d, RunGroundEnv& env) {
  if (d.phase == 7 || d.phase == 4 || 0.0f > d.f20c) return false;
  return env.GraphTime() >= d.f20c;
}

bool RunGroundTransitions(const RunDriver& d, RunGroundEnv& env) {
  if (env.TmBusy() || env.Death() || env.Swim() || env.Drag()) return true;
  const bool force = !(d.platformTime <= 0.2f);
  const Vec3 vel = env.FallVelocity();
  if (env.Fall(vel, force, d.sprint & 1)) return true;
  const uint32_t anim = env.CombatStance() ? 0x372c3dd7 : 0xc4a88e8a;
  if (env.Captured(IdleAllowed(d, env), anim, d.f220)) return true;
  const bool free = !(d.timer28c < 0.0f || d.timer28c > 0.0f);
  if (free && (env.Run() || env.ProximityPickup() || env.Tm113b8b0(0xc4a88e8a) || env.PlaceCarryable() ||
               env.PerchEnter() || env.Tm1c0() || env.Parry() || env.Tm1f8()))
    return true;
  if (env.BotStruggle()) return true;
  if (free && (env.Tm170(0.2f) || (RunPastStopEnd(d, env) && env.Tm688()) || env.WebYank() ||
               env.WebZip(d.gait == kGaitWalk ? 2 : 0x102) || env.WebLineFire() || env.RunJump() || env.Roll(0.2f)))
    return true;
  if (env.Tm98()) return true;
  if (free && (env.Tm720() || env.BeamMove() || env.GroundWallEngage())) return true;
  return env.YankCollectible();
}

bool RunTransitions(RunDriver& d, RunTransitionsEnv& env) {
  if (!env.Ready()) return false;
  return RunGroundTransitions(d, env) || RunCheckTransitions(d, env);
}

bool RunCheckTransitions(RunDriver& d, RunTransitionEnv& env) {
  if (env.FreeRunLaunch()) return true;
  if (d.runHeld && env.TmTimePassed() && env.WallRun()) return true;
  if (Unset(d.timer28c)) {
    if (d.gait != kGaitSprint && env.Strafe()) return true;
    if (env.StrafeStand(env.Alerted())) return true;
  }
  const bool stance = env.CombatStance();
  const bool ready = d.phase == 2 || d.phase == 3 ? env.TimeInPhase() >= d.f204 : true;
  const bool blocked = !(0.0f >= d.forcedTime);
  const uint32_t anim = d.allowIdleValue ? uint32_t(d.allowIdleValue) : stance ? 0x372c3dd7u : 0xc4a88e8au;
  const Vec3 fwd = env.MoverFacing();
  Vec3 dir{0.0f, 0.0f, 0.0f};
  bool hasDir = false;
  if (ready) {
    const Vec3& p = d.prevDir;
    const sf dot = (sf(fwd.y) * sf(p.y) + sf(fwd.x) * sf(p.x)) + sf(fwd.z) * sf(p.z);
    if (dot > 0.5f && d.gait != kGaitWalk) {
      dir = p;
      hasDir = true;
    }
  }
  if (!blocked) {
    if (env.AimPreFire(anim)) return true;
    if (ready && env.Tm113b4e0()) {
      RunSendUpdate(d, env);
      return true;
    }
  }
  if (!(d.f34c & 4) && !(env.TimeInState() >= 0.25f) && !blocked && env.PathBlockedStop()) return true;
  if (ready && (d.f34f & 2)) {
    dir = d.idleDir;
    hasDir = true;
  }
  if (!(0.04f >= d.startFade) && !blocked && ready &&
      env.TransitionIdle((d.f34f >> 3) & 1, anim, hasDir ? &dir : nullptr, d.f220)) {
    RunSendUpdate(d, env);
    return true;
  }
  return false;
}

void RunPhaseB(RunDriver& d, const RunPhaseBIn& in, RunPhaseBEnv& env) {
  float yaw, pitch;
  LookOffsets(d, true, in.clock, &yaw, &pitch, env);
  env.SendLook(yaw, pitch);
  env.GraphUpdate();
  if (0.0f > d.f20c || int32_t(int8_t(d.phase)) != int32_t(d.phaseAtStep))
    d.f20c = float(fmax_sse(sf(env.EventTime(0x12e34fa1)), sf(0.0f)));
  env.SetCombatMode(3);
  env.SetTurning(!(0.0f >= d.reverseTime) || uint8_t(d.phase - 2) <= 1);
  if (env.TimeSinceMessage() > in.updateInterval || d.f1e8 != d.f1ec || d.f154) RunSendUpdate(d, env);
}

void RunRefresh(RunDriver& d, mover::MoverStandard& m, const RunFrameIn& in, RunFrameEnv& env) {
  RunSpeeds sp;
  RunInput(d, sp, 0.0f, m, env);
  RunStick(d, 0.0f, sp, {in.actorXf, in.stickMin, in.walkBand, in.frameDt}, env);
  RunSpeed(d, 0.0f, sp, in.stickMin, env);
  RunPhaseStep(d, env);
}

void RunSyncProc(const RunDriver& d, RunProc& p) {
  p.clip = d.f1e8;
  p.direction = d.direction;
  p.gait = d.gait;
  p.sprinting = d.sprint;
  p.motion = d.dir;
}

void RunActivate(RunDriver& d, RunRestart& restart, mover::MoverStandard& m, RunLifeEnv& env) {
  env.InitDriver();
  d.actionType = env.MessageType("HeroStateRunAction");
  d.updateType = env.MessageType("HeroStateRunUpdate");
  d.f34c &= 0x3a;
  d.backTime = -1.0f;
  d.wallTime = 0.0f;
  d.turnMode = 2;
  d.turnTime = 0.0f;
  d.cameraAngle = 0.0f;
  d.gait = d.prevGait = d.f190 = d.prevF190 = d.startGaitIndex = -1;
  d.gaitHold = d.gaitHeld = 0;
  d.walkTime = 9.0f;
  d.slowTime = 0.0f;
  d.runHeld = d.sprint = 0;
  d.sprintArmed = 1;
  d.sprintCooldown = d.sprintHold = 0.0f;
  d.f17c = d.prevF17c = 0;
  d.prevWallContact = 0;
  const uint32_t clock = env.ClockHandle();
  d.phaseFlags = (d.phaseFlags & 0xf9) | 8;
  std::memcpy(d.phaseClock, &clock, 4);
  d.prevDir = d.dir = d.startStick = d.startDir = {0, 0, 0};
  d.startSide = {1, 0, 0};
  d.startUp = {0, 1, 0};
  d.stopDir = {0, 0, 1};
  d.wallNormal = d.forcedDir = {0, 0, 0};
  d.timer28c = 0.0f;
  d.f34c |= 8;
  d.f34d &= 0xe4;
  d.stick = d.prevStick = -1.0f;
  d.startFade = 0.0f;
  d.direction = -1;
  d.flags150 = 0;
  d.f1f0 = -1;
  d.f1e8 = d.f1ec = 0;
  d.f1f4 = 0;
  d.reverseTime = d.stickHeldTime = 0.0f;
  d.f154 = d.phaseAtStep = 0;
  d.straightBlend = 0.35f;
  d.straightRate = 0.0f;
  d.twist = 0.5f;
  d.forcedTime = 0.0f;
  d.forcedGait = -1;
  d.liftFeet = 0.0f;
  d.f220 = 1.0f;
  d.startDone = 0;
  d.f243 = 1;
  d.f204 = d.startTurnEnd = -1.0f;
  d.allowIdleValue = 0;
  ResetRoot(d);
  d.f34f = (d.f34f & 0xf9) | 8;
  d.slowStop = d.quickStart = 0;
  d.momentum = {0, 0, 0};
  d.f20c = -1.0f;
  d.f1a4 = 0.0f;
  d.f21a = 0;
  d.f344 = 0.0f;
  d.lookUntil = d.f21c = -1.0f;
  if (restart.pending) {
    d.momentum = restart.momentum;
    restart.pending = false;
  }
  env.SetRunActive(1);
  d.inputMode = env.InputMode();
  d.driftHandle = env.DriftHandle();
  const float x = env.ForcedObj78();
  d.f34c = uint8_t(((d.f34c & 0xfd) | (!(x <= 0.1f) ? 2 : 0) | 0x10) & 0xdf);
  SetPhase(d, 0, env);
  env.GraphJumpFlag(false);
  if (env.MoverPinned()) m.flags2 |= 0x100000;
  d.startClip = d.clip2a8 = 0xccf0abb4;
  d.turnClip = 0x6c5e4010;
  d.f214 = -1.0f;
  d.avoidPush = {0, 0, 0};
  env.SubscribeUpdate();
}

void RunEnter(RunDriver& d, RunProc& p, mover::MoverStandard& m, const RunEnterData& data, const RunFrameIn& in,
              RunLifeEnv& env) {
  env.BaseEnter();
  d.rawStick = env.HasRawStickComponent();
  d.startClip = data.startClip;
  d.clip2a8 = data.clip2a8;
  d.turnClip = data.turnClip;
  const auto bit = [&](int b) { return uint8_t(data.flags >> b & 1); };
  d.f34c = uint8_t((d.f34c & 0xf8) | ((d.f34c & 2) && bit(0) ? 2 : 0) | bit(2) << 2 | bit(6));
  d.f34d = uint8_t((d.f34d & 0xc8) | (bit(5) | bit(4)) | bit(5) << 1 | bit(7) << 2 | bit(1) << 4 | bit(8) << 5);
  d.f21a = bit(3);
  d.forcedTime = data.forcedTime;
  d.forcedGait = data.forcedGait;
  d.forcedSprint = data.forcedSprint;
  d.timer28c = data.timer;
  d.forcedDir = data.dir;
  d.f34f &= 0xfe;
  d.f190 = d.prevF190 = data.gaitIndex;
  if (!(0.0f >= d.forcedTime)) env.ForcedGaitStarted();
  if (d.forcedTime > 0.0f && d.forcedGait == kGaitSprint) {
    d.sprint = 1;
    d.straightBlend = 1.0f;
  }
  if (fmax_sse(d.forcedTime, d.timer28c) > 0.0f) env.TimersStarted();
  if (d.timer28c > 0.0f) env.TimerTag();
  env.AimEnter(d.sprint != 0);
  RunRefresh(d, m, in, env);
  RunSyncProc(d, p);
  env.SubscribeEnter();
}

void RunExit(const RunDriver& d, RunNext next, RunRestart& restart, RunLifeEnv& env) {
  env.BaseExit();
  env.SetRunActive(0);
  env.ForcedGaitEnded();
  env.ReleaseDrift();
  env.GraphJumpFlag(true);
  env.AimExit();
  if (d.sprint && next != RunNext::kNone) {
    if (next == RunNext::kJump)
      env.SprintToJump();
    else
      env.SprintEnded();
    if (next == RunNext::kRun) restart = {true, d.momentum};
  }
  env.MoverManagerExit();
  if (d.f34f & 1) env.ExitEffect();
}

}  // namespace msm2::state

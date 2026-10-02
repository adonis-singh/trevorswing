#include "msm2/state_run.h"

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

}  // namespace msm2::state

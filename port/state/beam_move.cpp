// HeroStateBeamMove (msm2/state_beam_move.h). docs/re/abilities/perch.md "BeamMove".
#include "msm2/state_beam_move.h"

#include <cmath>
#include <cstring>

namespace msm2::state {

namespace {

// All three |components| not above 1e-4 (NaN counts as small: `ja`).
bool Small(const Vec3& v) {
  return !(std::fabs(v.x) > 1e-4f) && !(std::fabs(v.y) > 1e-4f) && !(std::fabs(v.z) > 1e-4f);
}

uint8_t Bit(uint8_t v, int n) { return (v >> n) & 1; }
void SetBit(uint8_t& v, int n, bool on) { v = uint8_t((v & ~(1u << n)) | (unsigned(on) << n)); }

}  // namespace

void BeamMoveInputs(BeamMoveLocal& L, float dt, float inputMotionAngle, float tmStickMag, BeamMoveInputEnv& env) {
  BeamBaseLocal& b = L.b;
  const Vec3 oldDir = b.stickDir;
  const float oldMag = b.stickMag;
  b.stickDir = env.Stick(0.14f);
  const Vec3 raw = env.Stick(0.0f);
  const float mag = env.StickMagnitude();
  b.stickMag = mag;
  env.ActorBlock(b.actorBlock);
  if (L.f2ac & 0x10) {
    if (!(mag >= 0.05f)) b.stickDir = oldDir;
    b.stickMag = fmax_sse(mag, oldMag);
  }
  if (Small(b.stickDir) && !Small(raw)) b.stickDir = raw;
  if (Small(b.stickDir) && !Small(L.lastDir)) b.stickDir = L.lastDir;
  if (Small(b.stickDir)) b.stickMag = 0.0f;
  L.lowTime = 0.7f > b.stickMag ? dt + L.lowTime : 0.0f;

  L.moverMode = env.MoverMode();
  const bool sprint = env.Sprint();
  SetBit(L.f2ae, 2, sprint);
  SetBit(L.f2ae, 1, L.moverMode == 1 && sprint);
  const ledge::Entry& ref = *reinterpret_cast<const ledge::Entry*>(b.ref);
  bool pos = BeamStickAlong(b, ref, inputMotionAngle + 5.0f, 0.05f, false);
  bool neg = BeamStickAlong(b, ref, inputMotionAngle + 5.0f, 0.05f, true);
  L.idleTime = !pos && !neg ? dt + L.idleTime : 0.0f;
  L.f2ac &= ~0x20;
  if (L.f2ac & 0x10) {
    if (env.SameEntity(L.next.handle, ref.handle)) {
      const float t = L.next.t;
      bool skip = false;
      if (!(t >= 0.5f)) {
        SetBit(L.f2ad, 5, L.next.flag == 0);
      } else {
        SetBit(L.f2ad, 5, L.next.flag & 1);
        skip = t >= 0.99f;
      }
      if (!skip && t > 0.01f && !(0.05f >= b.stickMag)) {
        const Vec3& n = L.next.tangent;
        const Vec3& s = b.stickDir;
        SetBit(L.f2ad, 5, (n.y * s.y + n.x * s.x) + n.z * s.z > 0.0f);
      }
    }
    pos = Bit(L.f2ad, 5);
    neg = !pos;
  } else if (!(0.05f >= b.stickMag)) {
    if (const ledge::Entry* e = env.FinderAhead()) {
      const float near = (L.f2ae & 2) == 0 ? 2.0f : 3.0f;
      const Vec3 T = ref.tangent;
      const Vec3 n = Norm(Vec3{T.x, 0.0f, T.z});
      const Vec3& s = b.stickDir;
      const float d = (n.y * s.y + n.x * s.x) + n.z * s.z;
      Vec3 at;
      std::memcpy(&at, b.actorBlock + 0x30, sizeof at);
      const float along = ((e->point.y - at.y) * T.y + (e->point.x - at.x) * T.x) + (e->point.z - at.z) * T.z;
      const bool forward = Bit(L.f2ad, 5);
      if (!(std::fabs(along) >= (L.phase.value == 3 ? 1.0f : near)) && (forward ? d : -d) > -0.707f) {
        L.f2ac |= 0x20;
        neg = !forward;
        L.idleTime = 0.0f;
        pos = forward;
      }
    }
  }
  SetBit(L.f2ac, 6, env.FinderEnd());
  L.cameraTurn = fmax_sse(L.cameraTurn - dt, 0.0f);
  if (!pos && !neg && !(0.05f >= b.stickMag)) {
    if (std::fabs(env.CameraYawDelta()) > 0.785398f) L.cameraTurn = 0.1f;
    if (!(1e-4f >= L.cameraTurn)) {
      pos = Bit(L.f2ad, 5);
      neg = !pos;
    }
  } else {
    L.cameraTurn = 0.0f;
  }
  SetBit(L.f2ad, 3, pos);
  SetBit(L.f2ad, 4, neg);
  const bool turning = (pos || neg) && pos != Bit(L.f2ad, 5);
  L.turnTime = turning ? dt + L.turnTime : 0.0f;
  SetBit(L.f2ad, 6, L.turnTime > (L.phase.value == 3 ? 1e-4f : 0.1f));
  if ((!(0.05f >= b.stickMag) && !turning && (L.f2ac & 0x60)) || (L.f2ac & 0x10)) {
    L.f2ae &= ~0x10;
    return;
  }
  const float side = (L.phase.value == 3 ? 0.005f : 0.001f) + 0.25f;  // .data 0x99c18fc (0.25)
  const bool stop = !(0.1f >= L.idleTime) || (pos && side > b.finderAhead) || (neg && side > b.finderBehind) ||
                    ((L.f2ae & 0x10) && !pos && !neg);
  SetBit(L.f2ae, 4, stop);
  const float t = env.TimeInPhase();
  if (L.phase.value != 3) return;
  if (!(0.02f >= tmStickMag) && env.EnvironmentAllows()) {  // 0x1138380, .data 0x99c1820
    if (!(L.stopTime >= 0.0f) ? env.PhaseTime() >= 0.15f : t >= L.stopTime) return;
  }
  L.f2ae |= 0x10;
}

void BeamMoveEvents(BeamMoveLocal& L, BeamMoveEventEnv& env) {
  if (uint8_t(L.phase.value - 1) & 0xfd) {
    L.f2ac &= ~8;
    return;
  }
  if (L.f2ac & 8) {
    L.f2ac &= ~8;
    L.stopTime = L.event1ec = L.event1f0 = L.startTime = L.event1f8 = -1.0f;
  }
  if (0.0f > L.stopTime) {
    float range;
    if (env.StopRange(L.clip, &range)) L.stopTime = range;
    if (L.stopTime < 0.0f) L.stopTime = 1e30f;
  }
  if (0.0f > L.event1ec) {
    const float v = env.EventTime(0x3889fb34);
    L.event1ec = v < -1e-4f ? 0.0f : v;
  }
  if (0.0f > L.event1f0) {
    const float v = env.EventTime(0x54638a5f);
    L.event1f0 = v >= -1e-4f ? v : L.event1ec;
  }
  if (0.0f > L.startTime) {
    const float v = env.EventTime(0x372bbe14);
    L.startTime = v >= 0.0f ? v : fmax_sse(L.event1f0, 0.2f);
  }
  if (0.0f > L.event1f8) {
    const float v = env.EventTime(0xdaec0b0d);
    L.f2ac &= ~4;
    L.event1f8 = v < -1e-4f ? 1e30f : v;
  }
}

float BeamMoveSpeed(BeamMoveLocal& L, float dt, bool reset, const BeamMoveSpeeds& c, BeamMovePhaseEnv& env) {
  constexpr int32_t kWalk = 0x17, kRun = 0x18, kSprint = 0x19;
  const float mag = L.b.stickMag;
  int32_t want = kWalk;
  if (L.moverMode == 1 || L.moverMode == 4) {
    if (!(c.runStick >= mag)) want = kRun;
    if (L.f2ae & 2) want = kSprint;
  } else if (L.moverMode == 3 && (L.f2ae & 4)) {
    want = kRun;
  }
  if (!(1e-4f >= L.turnTime) || L.phase.value == 3) want = L.gait;
  const float t = env.TimeInPhase();
  const int8_t phase = L.phase.value;
  const bool early = phase == 0 || (phase == 1 && !(t >= L.event1f8));
  const bool slowStart = (L.f2ae & 0x20) && early;
  if (slowStart || early || L.moverMode != 1) {
    if (slowStart || L.moverMode == 2) want = kWalk;
    else if (want == kSprint) want = kRun;
  }
  if (L.gait == -1 || reset) {
    L.gait = want;
    L.gaitTime = 0.0f;
  }
  if (phase == 1) {
    if (want < L.gait) {
      L.slowTime = dt + L.slowTime;
      L.f2ac = uint8_t((L.f2ac & ~4) | (L.slowTime > 0.3f ? 4 : 0));
    } else {
      L.slowTime = 0.0f;
      if (want > L.gait) L.f2ac |= env.PhaseTime() >= 0.15f ? 4 : 8;
    }
    if (!(L.f2ac & 8)) want = L.gait;
  }
  L.f2ad &= ~2;
  if ((L.f2ac & 0x80) && want != L.gait) {
    L.f2ad |= 2;
    want = L.gait;
  }
  if (want == kSprint || want == kRun ||
      (want == kWalk && uint32_t(L.gait) - uint32_t(kRun) <= 1 && !(0.2f >= L.gaitTime))) {
    L.gait = want;
    L.gaitTime = 0.0f;
  } else if (phase == 2) {
    L.gaitTime = want == kWalk ? dt + L.gaitTime : 0.0f;
  }
  float speed;
  if (L.gait == kWalk) {
    float k = 0.0f;
    if (std::fabs(c.runStick) > 1e-4f) k = fmin_sse(fmax_sse(mag / c.runStick, 0.0f), 1.0f);
    else if (mag >= 0.0f) k = 0.0f < mag ? 1.0f : 0.5f;
    speed = (c.walkMax - c.walkMin) * k + c.walkMin;
  } else if (L.gait == kRun) {
    const float w = 1.0f - c.runStick;
    float k = 0.0f;
    if (std::fabs(w) > 1e-4f) k = fmin_sse(fmax_sse((mag - c.runStick) / w, 0.0f), 1.0f);
    else if (mag >= c.runStick) k = c.runStick < mag ? 1.0f : 0.5f;
    speed = (c.runMax - c.runMin) * k + c.runMin;
  } else {
    const float k = fmin_sse(fmax_sse((mag - 0.3f) * 1.53846157f, 0.0f), 1.0f);
    speed = (c.sprintMax - c.sprintMin) * k + c.sprintMin;
  }
  return (L.f2ad & 0x20) ? speed : -speed;
}

}  // namespace msm2::state

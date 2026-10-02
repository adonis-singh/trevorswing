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

// The inlined scaled length: m the largest |component| (the caller's vmaxss order), 0 unless 0 < m.
float ScaledLen(float m, float x, float y, float z) {
  const sf s = sf(1.0f) / m;
  const sf xs = s * x, ys = s * y, zs = s * z;
  const float l = float(sqrt_ss((ys * ys + xs * xs) + zs * zs) * m);
  return 0.0f < m ? l : 0.0f;
}
float LenZYX(const Vec3& v) {
  return ScaledLen(fmax_sse(fmax_sse(std::fabs(v.z), std::fabs(v.y)), std::fabs(v.x)), v.x, v.y, v.z);
}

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
    if (L.next.handle != ref.handle) {  // 0x34d2b70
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
    if (std::fabs(c.runStick) > 1e-4f) k = fmin_sse(fmax_sse(float(sf(mag) / c.runStick), 0.0f), 1.0f);
    else if (mag >= 0.0f) k = 0.0f < mag ? 1.0f : 0.5f;
    speed = float((sf(c.walkMax) - c.walkMin) * k + c.walkMin);
  } else if (L.gait == kRun) {
    const float w = float(sf(1.0f) - c.runStick);
    float k = 0.0f;
    if (std::fabs(w) > 1e-4f) k = fmin_sse(fmax_sse(float((sf(mag) - c.runStick) / w), 0.0f), 1.0f);
    else if (mag >= c.runStick) k = c.runStick < mag ? 1.0f : 0.5f;
    speed = float((sf(c.runMax) - c.runMin) * k + c.runMin);
  } else {
    const float k = fmin_sse(fmax_sse((mag - 0.3f) * 1.53846157f, 0.0f), 1.0f);
    speed = float((sf(c.sprintMax) - c.sprintMin) * k + c.sprintMin);
  }
  return (L.f2ad & 0x20) ? speed : -speed;
}

Vec3 BeamMoveMotion(BeamMoveLocal& L, float dt, const BeamMoveSpeeds& c, BeamMoveMotionEnv& env, Vec3* disp) {
  const Vec3 zero{0.0f, 0.0f, 0.0f};
  if (!(1e-4f >= L.offset.y)) {
    const Vec3 a = MoveTowardsV({L.offset.x, 0.0f, L.offset.z}, zero, 2.0f, dt);
    L.offsetVy = float(sf(L.offsetVy) - sf(dt) * 30.0f);
    const float s = float(sf(L.offsetVy) * dt);
    const float m = fmin_sse(std::fabs(s), L.offset.y);
    L.offset = {a.x, float((sf(0.0f <= s ? m : -m) + L.offset.y) + a.y), a.z};
  } else {
    L.offset = MoveTowardsV(L.offset, zero, 2.0f, dt);
  }
  const float moverSpeed = LenZYX(env.MoverVelocity());
  const float sp = BeamMoveSpeed(L, dt, false, c, env);
  const float asp = std::fabs(sp);
  L.speed = asp;
  const Vec3 root = env.RootMotion();
  float back = -0.0f, fwd = 0.0f;
  if (dt >= 1e-4f) {
    const float rl = LenZYX(root);
    back = float((sf(-1.0f) / dt) * rl);
    fwd = float(sf(rl) / dt);
  }
  if (L.phase.value == 1) {
    L.accel = fmin_sse(float(sf(fmax_sse(L.accel, 2.0f)) + sf(dt) * 20.0f), 10.0f);
    if (!(env.ClipTime() >= L.event1ec)) L.speed = 0.0f <= L.speed ? fwd : back;
    else if (moverSpeed > asp) L.speed = asp;
    else L.speed = MoveTowards(moverSpeed, asp, L.accel, dt);
  } else if (L.phase.value == 3) {
    const Vec3 stopRoot = env.RootMotion();
    const float v = dt >= 1e-4f ? float(sf(LenZYX(stopRoot)) / dt) : 0.0f;
    L.speed = fmin_sse(float(sf(v) * L.rootScale), moverSpeed);
  }
  const float speed = 0.0f <= sp ? L.speed : -L.speed;
  L.speed = speed;
  const float lim = fmax_sse((speed > 0.0f ? L.b.finderAhead : L.b.finderBehind) - 0.25f, 0.0f);  // .data 0x99c18fc
  const float m = fmin_sse(std::fabs(float(sf(speed) * dt)), lim);
  float step = 0.0f <= speed ? m : -m;

  ledge::Entry& ref = *reinterpret_cast<ledge::Entry*>(L.b.ref);
  Vec3 at;
  std::memcpy(&at, L.b.actorBlock + 0x30, sizeof at);
  const auto pathPoint = [&](const ledge::Entry& e) {
    const Vec3 d = env.PlatformMotion(e.handle, e.point);
    return Vec3{float(sf(e.point.x) - d.x), float(sf(e.point.y) - d.y), float(sf(e.point.z) - d.z)};
  };
  Vec3 base = pathPoint(ref);
  Vec3 X = base;
  if (L.f2ac & 0x10) {
    const Vec3 P = base, Q = pathPoint(L.next);
    const float dy = float(sf(P.y) - Q.y), dz = float(sf(P.z) - Q.z), dx = float(sf(P.x) - Q.x);
    const float mv = std::fabs(float(sf(speed) * dt));
    const float len = ScaledLen(fmax_sse(fmax_sse(std::fabs(dy), std::fabs(dz)), std::fabs(dx)), dx, dy, dz);
    const float k = fmin_sse(fmax_sse(1e-10f < std::fabs(len) ? float(sf(mv) / len) : 0.0f, 0.0f), 1.0f);
    const float blend = fmin_sse(float(sf(k) + L.nextBlend), 1.0f);
    const float rest = fmax_sse(float(sf(mv) - sf(k) * len), 0.0f);
    step = 0.0f <= speed ? rest : -rest;
    const auto lerp = [blend](float p, float q) { return float((sf(q) - p) * blend + p); };
    X = {lerp(P.x, Q.x), lerp(P.y, Q.y), lerp(P.z, Q.z)};
    base = at;
    L.nextBlend = blend;
    if (blend > 0.999f) {
      L.f2ac &= ~0x10;
      ref = L.next;
      if (!(0.05f >= L.f294)) {
        const Vec3& T = ref.tangent;
        SetBit(L.f2ad, 5, (T.y * L.lastDir.y + T.x * L.lastDir.x) + T.z * L.lastDir.z > 0.0f);
      }
    }
  }
  if (!(L.f2ac & 0x10)) {
    env.MoveRef(ref, step, L.b.stickDir);
    X = pathPoint(ref);
  }
  *disp = {float(sf(X.x) - base.x), float(sf(X.y) - base.y), float(sf(X.z) - base.z)};
  const auto out = [](float x, float o, float a) { return float((sf(x) + o) - a); };
  return {out(X.x, L.offset.x, at.x), out(X.y, L.offset.y, at.y), out(X.z, L.offset.z, at.z)};
}


Vec3 BeamMoveFacing(BeamMoveLocal& L, BeamMoveFacingEnv& env) {
  const bool held = L.phase.flags & 1;
  L.phase.flags &= ~1;
  Mat4 A;
  std::memcpy(&A, L.b.actorBlock, sizeof A);
  const Vec3 fwd{A.r[2].x, A.r[2].y, A.r[2].z};
  if (L.phase.value != 2 && ((L.f2ae & 1) || held)) return fwd;
  L.f2ad &= 0x7f;
  const bool along = L.f2ad & 0x20;
  const auto walkTangent = [&](const ledge::Entry& e) {
    Quat q;
    const Vec3 D = env.PlatformTurn(e.handle, e.point, &q) ? BeamUnturn(e.tangent, q) : e.tangent;
    return along ? D : Vec3{-D.x, -D.y, -D.z};
  };
  Vec3 F = walkTangent(*reinterpret_cast<const ledge::Entry*>(L.b.ref));
  if (L.f2ac & 0x10)
    F = SlerpDir(fwd, walkTangent(L.next), float((sf(1.0f) - Cos(L.nextBlend * 3.14159274f)) * 0.5f));
  F = Norm({F.x, 0.0f, F.z});
  if (L.phase.value == 2) {
    L.f2ac &= ~1;
    return F;
  }
  const BeamMoveClip clip = env.Clip();
  const bool turn = clip.exists && clip.turns && L.phase.value == 1;
  const bool steer = turn || (L.f2ac & 1);
  if (steer) env.SetActorMatrix(BasisFromDirPos({A.r[3].x, A.r[3].y, A.r[3].z}, L.graphFacing, {0.0f, 1.0f, 0.0f}));
  Vec3 G = F;
  const bool turned = env.Facing(&G, {F, 100000.0f, 0.0f, 1e30f, 0, 1, 1});
  SetBit(L.f2ad, 7, turned);
  if (turned) F = G;
  L.graphFacing = G;
  if (steer) {
    const float k = fmin_sse(fmax_sse(float(sf(clip.exists ? clip.progress : 1.0f) * 1.66666663f), 0.0f), 1.0f);
    const Vec3& S = L.startFacing;
    const auto cross = [](sf a, sf b, sf c, sf d) { return float(a * b - c * d); };
    Vec3 axis = Norm({cross(F.z, S.y, S.z, F.y), cross(S.z, F.x, F.z, S.x), cross(F.y, S.x, S.y, F.x)});
    const float ang = AngleBetween(S, F);
    if (!((F.x * S.x + F.y * S.y) + F.z * S.z >= -0.995f)) {
      const Vec4& R = A.r[2];
      axis = Norm({cross(F.z, R.y, F.y, R.z), cross(F.x, R.z, F.z, R.x), cross(F.y, R.x, F.x, R.y)});
    }
    F = Rotate(S, AxisAngle(axis, float(sf(k) * ang)));
    env.SetActorMatrix(A);
  }
  SetBit(L.f2ac, 0, turn);
  return F;
}


bool BeamMovePlay(BeamMoveLocal& L, uint32_t hash, int32_t variant, bool setFacing, bool turnStart,
                  BeamMovePhasesEnv& env) {
  if (!env.Play(hash, variant)) return false;
  L.f2ae |= 8;
  L.variant = variant;
  L.clip = int32_t(hash);
  L.turnStart = turnStart;
  if (setFacing) {
    const Mat4 A = env.ActorTransform();
    L.startFacing = {A.r[2].x, A.r[2].y, A.r[2].z};
    L.graphFacing = L.startFacing;
  }
  return true;
}

namespace {

void SetPhase(BeamMoveLocal& L, uint8_t v, BeamMovePhasesEnv& env) {
  const float t = env.PhaseClock();
  if (uint8_t(L.phase.value) != v) L.phase.prev = L.phase.value;
  L.phase.flags |= 1;
  L.phase.time = t;
  L.phase.value = int8_t(v);
}

// The start clip's variant from the actor's flat forward against the flat walk direction.
int32_t StartVariant(const BeamMoveLocal& L, const Vec3& T, BeamMovePhasesEnv& env) {
  Vec4 f;
  std::memcpy(&f, L.b.actorBlock + 0x20, sizeof f);
  sf ax = f.x, az = f.z;
  const float m = fmax_sse(fmax_sse(std::fabs(f.z), 0.0f), std::fabs(f.x));
  if (m > 0.0f) {
    const sf inv = sf(1.0f) / m;
    const sf zs = inv * f.z, xs = inv * f.x;
    const sf r = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
    ax = r * xs, az = r * zs;
  }
  sf tx = T.x, ty = 0.0f, tz = T.z;
  const float mt = fmax_sse(fmax_sse(0.0f, std::fabs(T.z)), std::fabs(T.x));
  if (mt > 0.0f) {
    const sf inv = sf(1.0f) / mt;
    const sf ys = inv * 0.0f, zs = inv * T.z, xs = sf(T.x) * inv;
    const sf r = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
    tx = r * xs, ty = r * ys, tz = r * zs;
  }
  if (!Bit(L.f2ad, 5)) tx = -tx, ty = -ty, tz = -tz;
  const float dot = float(ax * tx + az * tz);
  const bool side = az * tx - ax * tz > sf(0.0f);
  const bool right = env.StanceFlag() ? !side : side;
  if (!(dot >= -0.7f)) return right && !(L.f2ae & 0x20) ? 1 : 2;
  if (!(dot >= 0.7f)) return right ? 3 : 4;
  return 0;
}

}  // namespace

void BeamMovePhases(BeamMoveLocal& L, const BeamMoveSpeeds& c, BeamMovePhasesEnv& env) {
  constexpr uint32_t kStopClip = 0xb693a96;
  uint32_t layerClip;
  const bool hasLayer = env.LayerClip(&layerClip);
  const bool combat = env.HasCombat() && !env.CombatMode12();
  const ledge::Entry& ref = *reinterpret_cast<const ledge::Entry*>(L.b.ref);
  switch (L.phase.value) {
    case 0: {
      const Vec3& T = ref.tangent;
      Vec4 f;
      std::memcpy(&f, L.b.actorBlock + 0x20, sizeof f);
      int32_t variant = int32_t(((T.y * f.y + T.x * f.x) + T.z * f.z > 0.0f) != Bit(L.f2ad, 5)) * 2;
      uint32_t hash = 0x3311fa8;
      if (L.f2ae & 0x20 || L.anim) {
        hash = L.f2ae & 0x20 ? 0x1d283a1c : L.anim;
        variant = StartVariant(L, T, env);
      } else if (L.f2ae & 0x80) {
        if (hasLayer) hash = layerClip;
        variant = -1;
      }
      L.anim = 0;
      if ((L.f2ac & 2) && BeamMovePlay(L, hash, variant, true, Bit(L.f2ad, 6), env)) {
        SetPhase(L, 1, env);
      } else {
        SetPhase(L, 2, env);
        L.f2ac |= 2;
      }
      env.GraphMessage();
      L.f2ae &= 0x7f;
      L.f2ad &= ~0x40;
      L.f2ac |= 8;
      break;
    }
    case 1: {
      const float t = env.ClipTime();
      const bool nearEnd = env.NearEnd(0.05f);
      const bool late = (L.f2ac & 4) && t > L.event1f8;
      if ((L.f2ad & 0x40) && t > L.startTime && !combat) {
        SetPhase(L, 0, env);
        L.f2ad ^= 0x20;
        L.f2ae &= ~0x20;
        BeamMovePhases(L, c, env);
        return;
      }
      if ((L.f2ae & 0x10) && t > L.startTime) {
        const uint32_t stop = env.StopClip();
        BeamMovePlay(L, stop ? stop : kStopClip, L.variant, true, false, env);
        L.f2ac |= 8;
        SetPhase(L, 3, env);
        L.f2ae &= ~0x20;
        L.rootScale = 1.0f;
      } else if (nearEnd || t >= L.stopTime || late) {
        SetPhase(L, 2, env);
        BeamMoveSpeed(L, 0.0f, true, c, env);
        L.f2ae = uint8_t((L.f2ae & ~0x20) | 8);
        L.clip = 0;
        L.turnStart = 0;
      }
      break;
    }
    case 2:
      if ((L.f2ad & 0x40) && !combat) {
        SetPhase(L, 0, env);
        L.f2ad ^= 0x20;
        BeamMovePhases(L, c, env);
        return;
      }
      if (L.f2ae & 0x10) {
        BeamMovePlay(L, kStopClip, 0, true, false, env);
        L.f2ac |= 8;
        SetPhase(L, 3, env);
        L.rootScale = 1.0f;
      }
      break;
    case 3:
      if ((L.f2ae & 0x10) || combat) break;
      SetPhase(L, 0, env);
      SetBit(L.f2ad, 5, (L.f2ad & 0x40) ? !Bit(L.f2ad, 5) : Bit(L.f2ad, 3));
      BeamMoveSpeed(L, 0.0f, true, c, env);
      BeamMovePhases(L, c, env);
      return;
  }
  const Vec3& T = ref.tangent;
  const Mat4 A = env.ActorTransform();
  const Vec4& a = A.r[2];
  const float d = float((sf(T.y) * a.y + sf(T.x) * a.x) + sf(T.z) * a.z);
  const float m = fmax_sse(std::fabs(T.x), std::fabs(T.z));
  const sf inv = sf(1.0f) / m;
  const sf zs = sf(T.z) * inv, xs = sf(T.x) * inv;
  const float l = float(sqrt_ss(zs * zs + xs * xs) * m);
  const float ang = Atan2(T.y, 0.0f < m ? l : 0.0f);
  L.pitch = -float(sf(ang) * (0.0f <= d ? -57.2957764f : 57.2957764f));
}


void BeamMoveCamera(BeamMoveLocal& L, BeamMoveCameraEnv& env) {
  if (!env.HasCamera()) return;
  const bool blending = L.f2ac & 0x10;
  const ledge::Entry& ref = *reinterpret_cast<const ledge::Entry*>(L.b.ref);
  const ledge::Entry& e = blending ? L.next : ref;
  if (L.f2ad & 1) {
    const Mat4 A = env.ActorTransform();
    const Vec4& f = A.r[2];
    sf fx = f.x, fz = f.z;
    const float m = fmax_sse(fmax_sse(std::fabs(f.z), 0.0f), std::fabs(f.x));
    if (m > 0.0f) {
      const sf inv = sf(1.0f) / m;
      const sf zs = inv * f.z, xs = inv * f.x;
      const sf r = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
      fx = r * xs, fz = r * zs;
    }
    const Vec3& T = e.tangent;
    sf tx = T.x, tz = T.z;
    const float mt = fmax_sse(fmax_sse(0.0f, std::fabs(T.z)), std::fabs(T.x));
    if (mt > 0.0f) {
      const sf inv = sf(1.0f) / mt;
      const sf xs = inv * T.x, ys = inv * 0.0f, zs = inv * T.z;
      const sf r = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
      tx = r * xs, tz = r * zs;
    }
    SetBit(L.f2ad, 0, !(std::fabs(float(tx * fx + tz * fz)) >= 0.998f));
  }
  if (blending || (L.f2ad & 1)) {
    if (L.f2ad & 4) return;
    const Vec3& T = e.tangent;
    const Vec3 D = e.handle == ref.handle && !(L.f2ad & 0x20) ? Vec3{-T.x, -T.y, -T.z} : T;  // 0x34d2b50
    env.CameraAlign(e.side, T, D);
    L.f2ad |= 4;
  } else if (L.f2ad & 4) {
    env.CameraRelease();
    L.f2ad &= ~4;
  }
}

void BeamMoveBatchA(BeamMoveLocal& L, float dt, float inputMotionAngle, float tmStickMag, const BeamMoveSpeeds& c,
                    const BeamMoveEnvs& env) {
  env.batch.BaseBatchA(dt);
  BeamMoveEvents(L, env.events);
  if (!(L.f2ac & 0x10)) {
    bool fetch = true;
    if (L.phase.value == 1) fetch = env.phases.TimeInPhase() >= float(sf(L.startTime) + 0.06f);
    else if (L.phase.value == 3) fetch = env.phases.TimeInPhase() >= float(sf(L.stopTime) + 0.06f);
    if (fetch) {
      bool found = false;
      if (const ledge::Entry* n = env.batch.FinderNext()) {
        L.next = *n;
        found = true;
      } else if (!(0.05f >= L.b.stickMag)) {
        found = env.batch.NextBeam(&L.next);
      }
      if (found) {
        L.f2ac |= 0x10;
        L.nextBlend = 0.0f;
      }
    }
  }
  BeamMoveInputs(L, dt, inputMotionAngle, tmStickMag, env.inputs);
  L.f2af |= 1;
  const int8_t phase = L.phase.value;
  env.batch.MoverMode((phase == 1 || phase == 3) && (L.variant != 0 || phase == 3) ? 3 : 2);
  env.batch.CameraFlag(!(0.0f >= L.turnTime) || (L.phase.value == 1 && !(env.phases.PhaseTime() >= 0.35f)));
  Vec3 disp;
  const Vec3 move = BeamMoveMotion(L, dt, c, env.motion, &disp);
  const Vec3 facing = BeamMoveFacing(L, env.facing);
  BeamMovePhases(L, c, env.phases);
  env.batch.SendGraphVars({move, facing, uint8_t(L.f2ad >> 7), L.speed, L.gait, L.clip, L.variant, L.pitch, L.turnStart});
  BeamMoveCamera(L, env.camera);
  L.f2ae &= ~1;
}

void BeamMoveBatchB(BeamMoveLocal& L, float dt, BeamMoveBatchBEnv& env) {
  env.Look(dt);
  const float since = env.SinceUpdate();
  if (since > 0.1f) {
    L.f2ae |= 8;
  } else {
    const float t = env.TimeInState();
    if (!(t > 0.0f || t < 0.0f)) L.f2ae |= 8;
  }
  if (L.f2ae & 8) {
    env.SendUpdate({100.0f < since ? 0.05f : since, L.speed, L.gait, L.clip, L.variant, L.pitch});
    L.f2ae &= ~8;
  }
  env.DriverBatch(dt);
}

void BeamMoveLocalInit(BeamMoveLocal& L, BeamMoveInitEnv& env) {
  env.BaseInit();
  L.speed = 0.0f;
  L.clip = 0;
  L.anim = 0;
  L.turnStart = 0;
  L.variant = -1;
  L.pitch = 0.0f;
  L.stopTime = L.event1ec = L.event1f0 = L.startTime = L.event1f8 = -1.0f;
  L.gait = -1;
  L.gaitTime = 9.0f;
  L.slowTime = 0.0f;
  L.walkoffTime = L.cameraTurn = 0.0f;
  L.idleTime = L.turnTime = 0.0f;
  L.rootScale = 1.0f;
  const Mat4 A = env.ActorTransform();
  L.startFacing = {A.r[2].x, A.r[2].y, A.r[2].z};
  L.graphFacing = L.startFacing;
  L.f2af |= 1;
  L.lastDir = {0.0f, 0.0f, 0.0f};
  L.f294 = -1.0f;
  L.accel = 0.0f;
  L.nextBlend = 0.0f;
  L.f2ac &= 0x40;
  L.f2ad = uint8_t((L.f2ad & 0x39) | 1);
  L.f2ae = uint8_t((L.f2ae & 0x50) | 9);
  L.phase.clock = env.EntityClock();
  L.phase.flags = uint8_t((L.phase.flags & 0xf9) | 8);
  const float t = env.PhaseClock();
  if (L.phase.value != 0) L.phase.prev = L.phase.value;
  L.phase.flags |= 1;
  L.phase.time = t;
  L.phase.value = 0;
}

void BeamMoveProcMessage(const BeamMoveLocal& L, BeamMoveLifeEnv& env) {
  env.SendProcVars({L.speed, L.gait, L.clip, L.variant, uint8_t(!(L.f2ae & 0x80)), L.turnStart});
}

void BeamMoveRefresh(BeamMoveLocal& L, float inputMotionAngle, float tmStickMag, const BeamMoveSpeeds& c,
                     const BeamMoveLifeEnvs& env) {
  BeamMoveInputs(L, 0.0f, inputMotionAngle, tmStickMag, env.inputs);
  env.local.RefreshSides();
  BeamMoveSpeed(L, 0.0f, false, c, env.phases);
  BeamMovePhases(L, c, env.phases);
}

void BeamMoveOnEnter(BeamMoveLocal& L, const BeamMoveRequest& q, float inputMotionAngle, float tmStickMag,
                     const BeamMoveSpeeds& c, const BeamMoveLifeEnvs& env) {
  BeamBaseLocalEnter(L.b, q.head, env.local);
  SetBit(L.f2ac, 1, !q.f40);
  SetBit(L.f2ae, 7, q.f43);
  L.anim = q.anim;
  SetBit(L.f2ae, 5, q.f42);
  const ledge::Entry& ref = *reinterpret_cast<const ledge::Entry*>(L.b.ref);
  const bool pos = BeamStickAlong(L.b, ref, inputMotionAngle, 0.05f, false);
  const bool neg = BeamStickAlong(L.b, ref, inputMotionAngle, 0.05f, true);
  bool along;
  if (!q.f41 && (pos || neg)) {
    along = pos;
  } else {
    const Mat4 A = env.phases.ActorTransform();
    const Vec4& F = A.r[2];
    const Vec3& T = ref.tangent;
    bool facing = float(F.x * T.x + F.y * T.y) + F.z * T.z > 0.0f;
    if (!(ref.t > 0.03f && ref.t < 0.97f)) facing = !(ref.t >= 0.5f);
    along = ref.flag ? !facing : facing;
  }
  SetBit(L.f2ad, 5, along);
  const Vec3 p = env.local.ActorPosition();
  L.offset = {p.x - ref.point.x, p.y - ref.point.y, p.z - ref.point.z};
  const float vy = env.life.MoverVelocity().y;
  L.offsetVy = vy < -4.0f ? vy : -4.0f;
  env.local.ClearCache2d8();
  env.life.LookupMessages();
  BeamMoveRefresh(L, inputMotionAngle, tmStickMag, c, env);
}

void BeamMoveOnExit(BeamMoveLocal& L, const BeamMoveLifeEnvs& env) {
  env.local.BaseExit();
  L.f2ac &= ~0x10;
  BeamMoveCamera(L, env.camera);
}

namespace {

BeamIdleRequest IdleRequest(uint32_t typeId, const ledge::Entry& ref) {
  BeamIdleRequest d{};
  d.head.typeId = typeId;
  d.head.size = 0x50;
  d.head.handle = ref.handle;
  d.head.extra = ref.extra;
  d.head.t = ref.t;
  d.head.flag = ref.flag != 0;
  return d;
}

}  // namespace

bool BeamMoveChargeJump(const ledge::Entry& ref, const BeamMoveTypeIds& ids, BeamMoveCheckEnv& env) {
  float charge;
  if (!env.TrackerCharge(&charge) || 0.0001f >= charge) return false;
  const bool held = env.Macro100();
  if (env.ChargeJumpBlocked() || held) return false;
  BeamIdleRequest d = IdleRequest(ids.chargeJump, ref);
  d.anim = 0x7fd82c63;
  d.charge = 1;
  return env.Request(0xb237940, d.head);
}

bool BeamMoveToIdle(const ledge::Entry& ref, const BeamMoveTypeIds& ids, BeamMoveCheckEnv& env) {
  const BeamIdleRequest d = IdleRequest(ids.beamIdle, ref);
  return env.Request(0xb237840, d.head);
}

bool BeamMoveCheckTransitions(BeamMoveLocal& L, const ledge::Entry& ref, const BeamMoveTypeIds& ids,
                              BeamMoveCheckEnv& env) {
  const bool ready = env.Ready();
  env.Inputs(L.b.actorBlock, &L.b.stickDir, &L.b.stickMag);
  env.RefreshSides();
  if (!ready) return false;
  if (env.Tm113b0d0() || env.Q1219210()) return true;
  if ((L.f2af & 1) && env.Tm688()) return true;
  if (env.Tm1c0() || env.Tm1f8() || env.Tm4c0() || env.Tm170(0.2f) || env.Tm260() || env.Tm278() || env.Tm3e0(8))
    return true;
  Vec3 dir;
  const bool hasDir = env.JumpDir(&dir);
  SwingJumpData jd;
  float scale;
  if (env.PathJumpScale(ref.t, &scale)) jd.f28 = __builtin_bit_cast(uint32_t, Sat(scale));
  if (env.GroundJump(3, 0x106, hasDir ? &dir : nullptr, jd, 0.2f)) return true;
  if (env.Jump(0.2f) || env.Tm728() || env.Tm113b9a0(L.phase.value == 3 ? 0 : 0xb693a96, false) || env.Q1204be0())
    return true;
  if (!env.NoSideExit()) {
    if (!env.MoverF45d() && env.FinderPastEnd()) {
      const float past = 0.05f + 0.25f;  // .data 0x99c18fc (0.25)
      bool off = false;
      if (env.FinderForward()) {
        off = BeamStickAlong(L.b, ref, 91.0f, 0.2f, false) && past > L.b.finderAhead;
      } else {
        off = BeamStickAlong(L.b, ref, 91.0f, 0.2f, true) && past > L.b.finderBehind;
      }
      if (off && (env.TmF802Bit6() || !env.NearPoint(past + 1.5f, 5.0f))) {
        const Vec3& T = ref.tangent;
        const Vec3 d = (L.f2ad & 0x20) ? T : Vec3{-T.x, -T.y, -T.z};
        if (env.Walkoff(d, L.gait)) return true;
      }
    }
    const BeamWalkConfig cfg = env.Config();
    float walkoff = 0.0f;
    if (!(0.05f >= L.b.stickMag) && !(L.f2ac & 0x60) && env.HasActorPerch() &&
        env.SideInput(L.b.stickDir, cfg.sideWalkoffInputAngle))
      walkoff = float(env.FrameDt()) + L.walkoffTime;
    L.walkoffTime = walkoff;
    if (walkoff > cfg.sideWalkoffInputTime && env.Walkoff(L.b.stickDir, L.gait)) return true;
  }
  if (env.Tm650()) return true;
  if (L.phase.value == 3) {
    const float t = env.TimeInPhase();
    bool idle = true;
    if (L.clip != 0 && !env.ClipDone()) {
      idle = false;
      if (!(t > L.stopTime)) return env.Q12045f0();
    }
    if (BeamMoveChargeJump(ref, ids, env)) return true;
    if (idle && BeamMoveToIdle(ref, ids, env)) return true;
  }
  return env.Q12045f0();
}

}  // namespace msm2::state

#include <cmath>

#include "msm2/state_run.h"

namespace msm2::state {

// vf22 0x13002b0 (its stick and facing arguments are unused).
static void FacingRates(const RunProc& p, mover::MoverStandard& m, RunProcEnv& env) {
  if (!env.LocalActor()) {
    m.facingRates = {-3.0f, -80.0f, 0x1.a2e108p+4f};
    return;
  }
  const RunSteerCfg& c = env.SteerCfg(p.sprinting ? kGaitSprint : p.gait == kGaitWalk ? kGaitWalk : kGaitRun);
  m.facingRates = {c.turnGain, c.turnDamp, float(sf(c.turnSpeedMax) * sf(0x1.1df46ap-6f))};
}

// vf28 0x1301570.
static void Look(const RunProc& p, RunProcEnv& env) {
  float pitch, yaw;
  if (!env.MessageField(0x3ecc7218, &pitch, 4) || !env.MessageField(0x3cb31d7d, &yaw, 4)) return;
  const float pitchT = Ramp(pitch, -p.pitchRange, p.pitchRange);
  env.GraphFloat(0xb9381d66, Ramp(yaw, -p.yawRange, p.yawRange));
  env.GraphFloat(0x9de5bef1, pitchT);
  float headYaw = 0.0f, headPitch = 0.0f;
  env.HeadLook(yaw, pitch, p.headYawMax, p.headPitchMax, &headYaw, &headPitch);
  const float headPitchT = Ramp(headPitch, -p.headPitchMax, p.headPitchMax);
  env.GraphFloat(0x18f48f09, Ramp(headYaw, -p.headYawMax, p.headYawMax));
  env.GraphFloat(0x2be47be1, headPitchT);
}

// vf24 0x1300e70.
static void FootFx(RunProc& p, RunProcEnv& env) {
  if (!env.HasFootFx()) return;
  if (p.footFxAllowed && p.gait != kGaitWalk) {
    if (p.footFx) return;
    env.FootFxParam(0x6c8e2082, 0x1b8547c2);
    env.FootFxParam(0x96811de1, 0xa0d49c6e);
    env.FootFxBegin();
    if (!env.FootFxKeep()) env.FootFxEnd();
    p.footFx = 1;
  } else if (p.footFx) {
    env.FootFxEnd();
    env.FootFxParamOff(0x6c8e2082);
    env.FootFxParamOff(0x96811de1);
    p.footFx = 0;
  }
}

void RunProcMessage(RunProc& p, mover::MoverStandard& m, double clock, RunProcEnv& env) {
  if (env.MessageField(0xcb86ef8f, &p.motion, 12)) {
    Vec3 facing = m.facing;
    env.MessageField(0xb37847ee, &facing, 12);
    if (!env.MessageField(0x5becae87, &p.f13c, 4)) p.f13c = -101.0f;
    float stick = 1.0f;
    env.MessageField(0x71e819a6, &stick, 4);
    p.clip = 0;
    p.animRateScale = 0;
    env.MessageField(0xc9a08f92, &p.clip, 4);
    env.MessageField(0xc6d5613e, &p.animRateScale, 1);
    env.MessageField(0xbcb74ebf, &p.direction, 4);
    env.MessageField(0x8011f4c8, &p.gait, 4);
    env.MessageField(0xf877c628, &p.sprinting, 1);
    env.MessageField(0x955047ae, &p.f17f, 1);
    env.MessageField(0xcb342342, &p.f181, 1);
    uint8_t snap = 0;
    env.MessageField(0x7a248ff0, &snap, 1);
    FacingRates(p, m, env);
    env.MoverMove(p.motion, facing, snap != 0);
    uint8_t noGraph = 0;
    env.MessageField(0xbeda8e97, &noGraph, 1);
    if (!noGraph) {
      uint8_t force = 0;
      env.MessageField(0x5263ab89, &force, 1);
      RunProcGraphVars(p, force != 0, m, clock, env);
    }
    env.MessageField(0x31b78a49, &p.twist, 4);
  }
  Look(p, env);
  FootFx(p, env);
  if (!p.prevSprinting && p.sprinting) env.Sound(0x685bab4e, 0.0f, 0.0f);
  if (p.prevSprinting && !p.sprinting) env.Sound(0xe5c69711, 0.0f, 0.0f);
  p.prevSprinting = p.sprinting;
}

uint32_t RunProcIdleAnim(const RunProc& p, uint32_t avoidFlags) {
  if (p.idleAnim) return p.idleAnim;
  return (avoidFlags >> 1) & 1 ? 0x44472ebu : 0xdfaef7c8u;
}

namespace {

constexpr uint32_t kVarAnimGait = 0x6341694, kVarGait = 0xe2e03384;
constexpr uint32_t kMoveTwist = 0xfe11281c;  // 0x307b620("Move_Twist", 0xedb88320), global 0xb248780
constexpr uint32_t kTwist = 0x31b78a49;      // 0x307b620("Twist", 0xedb88320), static 0xb248880

bool LoopClip(int32_t clip) { return uint32_t(clip) == 0xccf0abb4u || uint32_t(clip) == 0x6c5e4010u; }

// The mover's speed over its last move (actor delta less the contact and platform parts), in 3D for the
// 0x557e5c21 = 0x4655a8c0 mode, else along the surface (normal +0x2e0 removed).
float MoverSpeed(const mover::MoverStandard& m, bool full) {
  const sf t = m.pubMoveTime;
  const sf inv = sf(0.0f) < t ? sf(1.0f) / t : sf(0.0f);
  sf x = (sf(m.actorDelta.x) - m.pub178.x - m.velocity.x) * inv;
  sf y = (sf(m.actorDelta.y) - m.pub178.y - m.velocity.y) * inv;
  sf z = (sf(m.actorDelta.z) - m.pub178.z - m.velocity.z) * inv;
  sf n;
  if (full) {
    n = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  } else {
    const Vec3& u = m.moveNormal;
    const sf dot = x * u.x + y * u.y + z * u.z;
    z = z - dot * u.z;
    y = y - dot * u.y;
    x = x - dot * u.x;
    n = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
  }
  const sf r = sf(1.0f) / n;
  const sf sx = x * r, sy = y * r, sz = z * r;
  const sf len = sqrt_ss(sx * sx + sy * sy + sz * sz);
  return float(sf(0.0f) < n ? len * n : sf(0.0f));
}

// vf20 0x12ffdb0. On a ride: +0x148 eases to the ride's bank while it moves along its direction (at 2 dt unless
// already on the bank's side), returned. Else the lean (+-0.9999) from the spring of +0x130 to the facing's signed
// angle off the actor's forward, and the lean weight +0x14c springs to 1 while the lean is past 0.2 or held.
float Lean(RunProc& p, const mover::MoverStandard& m, RunProcGraphEnv& env) {
  float speed, dirX, dirZ;
  Vec3 vel;
  if (env.Ride(&speed, &vel, &dirX, &dirZ)) {
    const sf inv = sf(1.0f) / sf(speed);
    const sf along = inv * vel.x * dirX + inv * vel.z * dirZ;
    sf target = 0.0f;
    bool slow = false;
    if (along > sf(0.8f)) {
      target = sf(env.RideBank()) * sf(-0.63661975f);
      slow = (target > sf(0.0f) && !(sf(0.0f) > sf(p.rideLean))) || (target < sf(0.0f) && sf(0.0f) >= sf(p.rideLean));
    }
    const sf dt = env.Dt();
    p.rideLean = float(slow ? (sf(target) - p.rideLean) * dt + p.rideLean : (dt + dt) * (target - p.rideLean) + p.rideLean);
    return p.rideLean;
  }
  const RunSteerCfg& c = env.SteerCfg(p.sprinting ? kGaitSprint : p.gait == kGaitWalk ? kGaitWalk : kGaitRun);
  const Mat4 xf = env.ActorXform();
  const Vec3 fw{xf.r[2].x, xf.r[2].y, xf.r[2].z}, up{xf.r[1].x, xf.r[1].y, xf.r[1].z};
  const Vec3 f = m.facing;
  const float angle = AngleBetweenXZ(fw, f);
  const sf cx = sf(f.z) * fw.y - sf(fw.z) * f.y;
  const sf cy = sf(f.x) * fw.z - sf(f.z) * fw.x;
  const sf cz = sf(fw.x) * f.y - sf(f.x) * fw.y;
  const sf side = cy * up.y + cx * up.x + cz * up.z;
  const sf target = (sf(0.0f) < side ? sf(57.295776f) : sf(-57.295776f)) * angle;
  const bool grows = fabs_bits(target) >= fabs_bits(sf(p.leanAngle));
  const float c1 = grows ? c.leanOutGain : c.leanInGain, c2 = grows ? c.leanOutDamp : c.leanInDamp;
  const float dt = env.Dt();
  p.leanAngle = SpringStep(p.leanAngle, float(target), &p.leanAngleVel, c1, c2, 2040.0f, dt);
  const sf lo = c.leanAngleMin, range = sf(c.leanAngleMax) - lo, a = fabs_bits(sf(p.leanAngle));
  sf t;
  if (fabs_bits(range) > sf(0.0001f)) t = fmin_sse(fmax_sse((a - lo) / range, sf(0.0f)), sf(1.0f));
  else if (a >= lo) t = lo < a ? sf(1.0f) : sf(0.5f);
  else t = 0.0f;
  t = fmin_sse(fmax_sse(t, sf(0.0001f)), sf(0.9999f));
  const float lean = float(sf(0.0f) <= sf(p.leanAngle) ? t : -t);
  bool weightUp = true;
  if (!(fabs_bits(lean) > 0.2f) && !p.f181) {
    p.leanHold = float(fmax_sse(sf(p.leanHold) - sf(env.Dt()), sf(0.0f)));
    weightUp = p.leanHold > 0.0001f;
  } else {
    p.leanHold = 0.07f;
  }
  p.leanWeight = weightUp ? SpringStep(p.leanWeight, 1.0f, &p.leanWeightVel, -4.25f, -40.0f, 2040.0f, env.Dt())
                          : SpringStep(p.leanWeight, 0.0f, &p.leanWeightVel, -1.25f, -60.0f, 2040.0f, env.Dt());
  return lean;
}

// vf25 0x1300fb0: while the stop anim +0x108 plays on the layer (not looping), the rate that ends it when the
// stop target's distance is covered at +0x138; 1 below 0.0001. Without the stop target +0x108 = 0.
bool StopRate(RunProc& p, float* rate, RunProcGraphEnv& env) {
  if (!rate || !p.idleAnim || !env.HasGraph()) return false;
  if (!env.HasStopTarget()) {
    p.idleAnim = 0;
    return false;
  }
  const RunLayerInst* in = env.LayerInstance();
  if (!in || in->clip != p.idleAnim || (in->flags & 4)) return false;
  const sf dist = env.StopDistance();
  const sf s = p.speed;
  const sf x = (sf(1e-10f) < fabs_bits(s) ? sf(1.0f) / s : sf(0.0f)) * dist;
  const sf dur = in->duration;
  const sf left = dur - dur * in->phase;
  if (!(left >= sf(0.0001f)) || !(x >= sf(0.0001f))) *rate = 1.0f;
  else *rate = float(sf(1e-10f) < fabs_bits(x) ? left / x : sf(0.0f));
  return true;
}

// vf27 0x1301250: the slope (radians) of the mover's last move (as MoverSpeed's, scaled by the inverse time first):
// with full and a found surface (+0x45f) the elevation of the move less its part along pubNormal; else the angle
// between the move and its part off publishedUp, negative when the move goes down. 0 for moves within 0.01.
float MoveSlope(const mover::MoverStandard& m, bool full) {
  const sf t = m.pubMoveTime;
  const sf inv = sf(0.0f) < t ? sf(1.0f) / t : sf(0.0f);
  const sf vx = inv * (sf(m.actorDelta.x) - m.pub178.x - m.velocity.x);
  const sf vy = inv * (sf(m.actorDelta.y) - m.pub178.y - m.velocity.y);
  const sf vz = inv * (sf(m.actorDelta.z) - m.pub178.z - m.velocity.z);
  const auto small = [](sf x, sf y, sf z) {
    return !(fabs_bits(x) > sf(0.01f)) && !(fabs_bits(y) > sf(0.01f)) && !(fabs_bits(z) > sf(0.01f));
  };
  if (small(vx, vy, vz)) return 0.0f;
  if (full && m.pubFound) {
    const Vec3& u = m.pubNormal;
    const sf dot = vx * u.x + vy * u.y + vz * u.z;
    const sf px = vx - sf(u.x) * dot, py = vy - dot * u.y, pz = vz - sf(u.z) * dot;
    const sf n = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
    const sf r = sf(1.0f) / n;
    const sf len = sqrt_ss((r * py) * (r * py) + (r * px) * (r * px) + (r * pz) * (r * pz));
    if (!((sf(0.0f) < n ? len * n : sf(0.0f)) > sf(0.001f))) return 0.0f;
    const Vec3 q = Norm({float(px), float(py), float(pz)});
    const sf mm = fmax_sse(fabs_bits(sf(q.z)), fabs_bits(sf(q.x)));
    const sf s = sf(1.0f) / mm;
    const sf xz = sf(0.0f) < mm ? sqrt_ss((s * q.z) * (s * q.z) + (sf(q.x) * s) * (sf(q.x) * s)) * mm : sf(0.0f);
    return Atan2(q.y, float(xz));
  }
  const Vec3& u = m.publishedUp;
  const sf dot = vx * u.x + vy * u.y + vz * u.z;
  const sf wx = vx - dot * u.x, wy = vy - dot * u.y, wz = vz - sf(u.z) * dot;
  if (small(wx, wy, wz)) return 0.0f;
  const float a = AngleBetweenUnnorm({float(vx), float(vy), float(vz)}, {float(wx), float(wy), float(wz)});
  return vy >= sf(0.0f) ? a : float(-sf(a));
}

// vf26 0x1301140: graph 0xe656b7c = the move's slope in degrees, after the first frame moved there from the
// variable's value at SlopeRate per second.
void SlopeVar(RunProc& p, const mover::MoverStandard& m, float dt, RunProcGraphEnv& env) {
  const float slope = float(sf(MoveSlope(m, env.GraphU(0x557e5c21) == 0x4655a8c0u)) * sf(57.295776f));
  const float v = p.slopeInit ? MoveTowards(env.GraphVarF(0xe656b7c), slope, env.SlopeRate(), dt) : slope;
  env.GraphFloat(0xe656b7c, v);
  if (env.TimeInState() > 0.0f) p.slopeInit = 1;
}

void PinVars(RunProcGraphEnv& env, void* inst) {
  for (const uint32_t h : {0xbcb74ebfu, 0x2960a194u, 0xcb342342u, 0x89d4facbu, 0xbff41680u}) env.PinValue(inst, h);
  for (const uint32_t h : {kVarAnimGait, kVarGait, 0x6db5aa73u, 0x5398d53bu}) env.PinTag(inst, h);
}

// vf30 0x13019f0: pins the layer instance's direction, turn, lean and gait variables, and its twin's in the linked
// graph.
void PinLayerVars(RunProcGraphEnv& env) {
  RunLayerInst* layer = env.LayerInstance();
  if (!layer) return;
  PinVars(env, layer);
  void* linked = env.LinkedGraph();
  if (!linked) return;
  if (void* twin = env.Instance(linked, layer->clip)) PinVars(env, twin);
}

// vf29 0x1301740: graph 0x2960a194 = the Action motion's yaw in the actor frame (degrees). Once the clip is
// requested it decays there from the variable's value, or snaps on a looping clip when more than 135 degrees off
// (pinning the layer variables; returns true). Twist = 0.5.
bool TurnVars(RunProc& p, RunProcGraphEnv& env) {
  const float cur = env.GraphVarF(0x2960a194);
  float target = cur;
  const Mat4 xf = env.ActorXform();
  const Vec3& mv = p.motion;
  sf lx = sf(mv.y) * xf.r[0].y + sf(mv.x) * xf.r[0].x + sf(mv.z) * xf.r[0].z;
  const sf ly = sf(mv.y) * xf.r[1].y + sf(mv.x) * xf.r[1].x + sf(mv.z) * xf.r[1].z;
  sf lz = sf(mv.y) * xf.r[2].y + sf(mv.x) * xf.r[2].x + sf(mv.z) * xf.r[2].z;
  if (ly * ly + lx * lx + lz * lz > sf(0.0001f)) {
    const sf n = fmax_sse(fmax_sse(fabs_bits(lz), fabs_bits(ly)), fabs_bits(lx));
    if (n > sf(0.0f)) {
      const sf r = sf(1.0f) / n;
      const sf a = lx * r, b = ly * r, c = lz * r;
      const sf k = sf(1.0f) / sqrt_ss(b * b + a * a + c * c);
      lx = k * a;
      lz = k * c;
    }
    target = float(sf(Atan2(float(lx), float(lz))) * sf(57.295776f));
  }
  bool snapped = false;
  if (p.requested) {
    const sf cr = sf(cur) * sf(0.017453292f), tr = sf(target) * sf(0.017453292f);
    float v;
    if (fabs_bits(sf(WrapPi(float(tr - cr)))) > sf(2.3561945f) && env.LayerLooping()) {
      PinLayerVars(env);
      snapped = true;
      v = float(tr);
    } else {
      v = AngleExpDecay(float(cr), float(tr), -3.0f, env.Dt());
    }
    target = float(sf(v) * sf(57.295776f));
  }
  env.GraphFloat(0x2960a194, target);
  env.GraphFloat(kTwist, 0.5f);
  return snapped;
}

int32_t DirectionValue(int32_t direction) {
  switch (direction) {
    case 4: return 2;
    case 5: case 6: case 7: return 0;
    case 8: return 3;
    case 9: case 10: case 11: return 1;
    default: return -1;
  }
}

// The variant by weight; the current one only when it may repeat.
void PickVariant(RunProc& p, uint32_t n, RunProcGraphEnv& env) {
  if (!n) return;
  sf sum = 0.0f;
  for (uint32_t i = 0; i < n; ++i) {
    const RunVariant& v = env.Variant(i);
    if (i != uint32_t(p.variant) || v.repeat) sum = sum + v.weight;
  }
  if (!(sum > sf(0.0f))) return;
  sf r = sf(float(env.Random() >> 8)) * sf(0x1p-24f) * sum;
  for (uint32_t i = 0; i < n; ++i) {
    const RunVariant& v = env.Variant(i);
    if (i == uint32_t(p.variant) && !v.repeat) continue;
    r = r - v.weight;
    if (!(r > sf(0.0f))) {
      p.variant = int32_t(i);
      return;
    }
  }
}

}  // namespace

bool RunProcStopRate(RunProc& p, float* rate, RunProcGraphEnv& env) { return StopRate(p, rate, env); }

void RunProcGraphVars(RunProc& p, bool force, const mover::MoverStandard& m, double clock, RunProcGraphEnv& env) {
  if (!env.HasGraph()) return;
  if (!p.requested && p.f17a) PinLayerVars(env);
  const int32_t clipIn = p.clip, prevIn = p.prevClip;
  if (clipIn != prevIn) {
    force = true;
    p.prevClip = clipIn;
    p.prevAnimRateScale = p.animRateScale;
    PinLayerVars(env);
  }
  uint32_t animGait = env.GraphU(kVarAnimGait);
  if (!p.animGait) p.animGait = int32_t(animGait);
  if (p.animGaitSet == -1) {
    if (animGait != uint32_t(p.animGait)) {
      PinLayerVars(env);
      if (!p.f17f) force = !LoopClip(p.prevClip);
      p.animGait = int32_t(animGait);
    }
  } else {
    const uint32_t want = env.EnumHash(p.animGaitSet);
    if (want != animGait) {
      env.GraphTag(kVarAnimGait, want);
      animGait = want;
    }
    p.animGaitSet = -1;
    p.animGait = int32_t(animGait);
  }

  p.speed = p.f13c >= -100.0f ? p.f13c : MoverSpeed(m, env.GraphU(0x557e5c21) == 0x4655a8c0u);
  float lean = Lean(p, m, env);
  if (p.prevClip != 0 && uint32_t(p.prevClip) != 0xafd5ec47u) {
    p.leanAngle = 0.0f;
    lean = 0.0f;
    if (!p.f181) p.leanWeight = p.leanWeightVel = p.leanHold = 0.0f;
  }
  env.GraphFloat(0xf8d44865, lean);
  env.GraphFloat(0xcb342342, p.leanWeight);
  if (p.direction != -1) {
    env.GraphInt(0xbcb74ebf, DirectionValue(p.direction));
    if (env.LayerInstance()) env.GraphTag(0x4548da6, env.EnumHash(p.direction));
  }

  const float dt = env.Dt();
  SlopeVar(p, m, dt, env);
  bool restart = TurnVars(p, env) || force;
  const uint32_t gait = env.GraphU(kVarGait);
  const uint32_t gaitWant = p.gait == -1 ? gait : env.EnumHash(p.gait);
  const float now = float(clock);
  const float dur = env.LayerDuration();
  const bool nearEnd = sd(double(dt)) + sd(0.015) >= widen(sf(dur) - sf(env.LayerTime()));
  const bool looping = env.LayerLooping();
  float startPhase = -1.0f;
  if ((!(env.TimeInState() >= 0.101f) || now > p.gaitSwitchAt) && gait != gaitWant) {
    if (p.requested || p.f17a) PinLayerVars(env);
    env.GraphTag(kVarGait, gaitWant);
    p.gaitSwitchAt = float(sf(now) + sf(0.15f));
    restart = true;
    if (p.prevClip != 0 && clipIn == prevIn) startPhase = env.LayerPhase();
  }
  // 0x13008ae obtains the variant collection before the layer lookup; reuse that collection for the pick.
  const uint32_t variantCount = env.VariantCount();
  const RunLayerInst* layer = env.LayerInstance();
  if (looping && layer) {
    const uint32_t cls = layer->clip;
    if (cls != env.IdleAnim(p) && cls != uint32_t(p.prevClip)) restart = true;
  }

  if (!p.requested || (looping && (p.variant == -1 || nearEnd))) {
    if (p.forcedVariant != -1) p.variant = p.forcedVariant;
    else PickVariant(p, variantCount, env);
  }

  if (!p.requested || restart) {
    void* linked = env.LinkedGraph();
    uint32_t clip = uint32_t(p.prevClip);
    if (!clip) clip = env.IdleAnim(p);
    if (env.WeaponActive()) clip = env.IdleAnim(p);
    void* inst = env.Request(clip, p.requestBlend);
    if (inst && p.prevClip) {
      env.PinTag(inst, kVarGait);
      if (linked)
        if (void* li = env.Instance(linked, clip)) env.PinTag(li, kVarGait);
    }
    if (inst) {
      if (LoopClip(p.prevClip)) env.ClipFx(clip);
      if (startPhase >= 0.0f && std::isfinite(startPhase)) {
        uint16_t loops = 0;
        float t;
        if (!env.Looping(inst)) {
          t = fmin_sse(fmax_sse(startPhase, 0.0f), 1.0f);
        } else {
          const sf fl = simd::cvtss_f32(simd::round_ss<simd::kRoundFloor>(simd::setzero_ps(), simd::set_ss(startPhase)));
          t = float(sf(startPhase) - fl);
          loops = uint16_t(simd::cvttss_si32(simd::set_ss(startPhase)));
        }
        env.SetClock(inst, loops, t);
      }
    } else {
      inst = env.Request(env.IdleAnim(p), p.requestBlend);
      p.variant = -1;
    }
    if (inst) {
      env.PinTag(inst, kVarAnimGait);
      if (linked)
        if (void* li = env.Instance(linked, clip)) env.PinTag(li, kVarAnimGait);
    }
    p.requested = 1;
  }

  const sf rootSpeed = fmax_sse(sf(env.LayerRootSpeed()), sf(0.1f)) * sf(env.ActorScale());
  float rate = p.prevClip != 0 && !p.prevAnimRateScale
                   ? 1.0f
                   : float(fmin_sse(fmax_sse(sf(p.speed) / rootSpeed, sf(p.minRate)), sf(1.5f)));
  env.StopRate(p, &rate);
  env.SetRate(rate, 0);
  void* twist = env.Instance(nullptr, kMoveTwist);
  if ((p.twist < 0.5f || p.twist > 0.5f) && p.prevClip == 0 && gait == 0x588b006au) {
    if (!twist) env.Request(kMoveTwist, -1.0f);
    env.GraphFloat(kTwist, p.twist);
    env.SetRate(rate, 1);
  } else if (twist) {
    env.Release(twist);
  }
}

void RunProcInit(RunProc& p, RunProcEnv& env) {
  env.InitProcessor();
  env.SetProcFlags(0x41);
  p.pitchRange = 0x1.921fb6p+0f;
  p.yawRange = 0x1.921fb6p+1f;
  p.headPitchMax = 0x1.0c1524p-1f;  // global 0x99c191c
  p.headYawMax = 0x1.226c3cp+0f;    // global 0x99c1918
  p.f178 = 0;
  p.f13c = -101.0f;
  p.leanAngle = p.leanAngleVel = 0.0f;
  p.speed = env.BaseSpeedTable().runMax[1];
  p.motion = {};
  p.gaitSwitchAt = 0.0f;
  p.minRate = 0.5f;
  p.rideLean = 0.0f;
  p.requestBlend = 1.0f;
  p.twist = 0.5f;
  p.animGait = 0;
  p.requested = 0;
  p.f17a = 1;
  p.slopeInit = 0;
  p.footFxAllowed = 1;
  p.animGaitSet = -1;
  p.clip = p.prevClip = 0;
  p.animRateScale = p.prevAnimRateScale = 0;
  p.direction = -1;
  p.gait = p.variant = p.forcedVariant = -1;
  p.footFx = p.sprinting = p.f17f = p.prevSprinting = p.f181 = 0;
  p.leanWeight = p.leanWeightVel = p.leanHold = 0.0f;
  env.AbilityUnlock();
  env.CameraHint(0x50f95785);
  env.StateTag(-1);
  env.Subscribe();
}

void RunProcEnter(RunProc& p, mover::MoverStandard& m, double clock, const RunEnterData& in, RunProcEnv& env) {
  env.BaseOnEnter();
  p.animGaitSet = in.gaitIndex;
  FacingRates(p, m, env);
  if (in.flags & 0x80) {
    p.prevClip = p.clip;
    p.prevAnimRateScale = p.animRateScale;
    p.requested = 1;
  }
  p.idleAnim = in.idleAnim;
  env.WeaponModes();
  env.HeroGraphRequest(0x28320e0e);
  RunProcGraphVars(p, !p.requested, m, clock, env);
  FootFx(p, env);
}

void RunProcExit(const RunProc& p, RunProcEnv& env) {
  env.BaseOnExit();
  if (env.HasFootFx()) {
    env.FootFxParamOff(0x6c8e2082);
    env.FootFxParamOff(0x96811de1);
    env.FootFxStop();
  }
  if (env.HasGraph()) {
    env.ReleaseClass(kMoveTwist);
    env.GraphTag(0x5357f7e0, 0xe933da1c);
  }
  if (p.prevSprinting) env.Sound(0xe5c69711, 0.0f, 0.0f);
}

void RunProcEvent(uint32_t layer, RunProcEnv& env) {
  if (env.HasGraph()) env.RestartLayer(layer);
}

}  // namespace msm2::state

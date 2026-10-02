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
  m.facingRates = {c.facingC1, c.facingC2, float(sf(c.facingMaxDeg) * sf(0x1.1df46ap-6f))};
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

void RunProcMessage(RunProc& p, mover::MoverStandard& m, RunProcEnv& env) {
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
      uint8_t f154 = 0;
      env.MessageField(0x5263ab89, &f154, 1);
      env.GraphVars(f154 != 0);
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
void PickVariant(RunProc& p, RunProcGraphEnv& env) {
  const uint32_t n = env.VariantCount();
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

void RunProcGraphVars(RunProc& p, bool force, const mover::MoverStandard& m, double clock, RunProcGraphEnv& env) {
  if (!env.HasGraph()) return;
  if (!p.requested && p.f17a) env.PinLayerVars();
  const int32_t clipIn = p.clip, prevIn = p.prevClip;
  if (clipIn != prevIn) {
    force = true;
    p.prevClip = clipIn;
    p.prevAnimRateScale = p.animRateScale;
    env.PinLayerVars();
  }
  uint32_t animGait = env.GraphU(kVarAnimGait);
  if (!p.animGait) p.animGait = int32_t(animGait);
  if (p.animGaitSet == -1) {
    if (animGait != uint32_t(p.animGait)) {
      env.PinLayerVars();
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
  float lean = env.Lean();
  if (p.prevClip != 0 && uint32_t(p.prevClip) != 0xafd5ec47u) {
    p.f130 = 0.0f;
    lean = 0.0f;
    if (!p.f181) p.f14c = p.f150 = p.f154 = 0.0f;
  }
  env.GraphFloat(0xf8d44865, lean);
  env.GraphFloat(0xcb342342, p.f14c);
  if (p.direction != -1) {
    env.GraphInt(0xbcb74ebf, DirectionValue(p.direction));
    if (env.LayerInstance()) env.GraphTag(0x4548da6, env.EnumHash(p.direction));
  }

  const float dt = env.Dt();
  env.BlendVars(dt);
  bool restart = env.TurnVars(&p.motion) || force;
  const uint32_t gait = env.GraphU(kVarGait);
  const uint32_t gaitWant = p.gait == -1 ? gait : env.EnumHash(p.gait);
  const float now = float(clock);
  const float dur = env.LayerDuration();
  const bool nearEnd = sd(double(dt)) + sd(0.015) >= widen(sf(dur) - sf(env.LayerTime()));
  const bool event = env.GraphEvent();
  float startPhase = -1.0f;
  if ((!(env.TimeInState() >= 0.101f) || now > p.gaitSwitchAt) && gait != gaitWant) {
    if (p.requested || p.f17a) env.PinLayerVars();
    env.GraphTag(kVarGait, gaitWant);
    p.gaitSwitchAt = float(sf(now) + sf(0.15f));
    restart = true;
    if (p.prevClip != 0 && clipIn == prevIn) startPhase = env.LayerPhase();
  }
  const uint32_t* layer = env.LayerInstance();
  if (event && layer) {
    const uint32_t cls = *layer;
    if (cls != RunProcIdleAnim(p, env.AvoidFlags()) && cls != uint32_t(p.prevClip)) restart = true;
  }

  if (!p.requested || (event && (p.variant == -1 || nearEnd))) {
    if (p.forcedVariant != -1) p.variant = p.forcedVariant;
    else PickVariant(p, env);
  }

  if (!p.requested || restart) {
    void* linked = env.LinkedGraph();
    uint32_t clip = uint32_t(p.prevClip);
    if (!clip) clip = RunProcIdleAnim(p, env.AvoidFlags());
    if (env.WeaponActive()) clip = RunProcIdleAnim(p, env.AvoidFlags());
    void* inst = env.Request(clip, p.requestBlend);
    if (inst && p.prevClip) {
      env.Pin(inst, kVarGait);
      if (linked)
        if (void* li = env.Instance(linked, clip)) env.Pin(li, kVarGait);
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
      inst = env.Request(RunProcIdleAnim(p, env.AvoidFlags()), p.requestBlend);
      p.variant = -1;
    }
    if (inst) {
      env.Pin(inst, kVarAnimGait);
      if (linked)
        if (void* li = env.Instance(linked, clip)) env.Pin(li, kVarAnimGait);
    }
    p.requested = 1;
  }

  const sf rootSpeed = fmax_sse(sf(env.LayerRootSpeed()), sf(0.1f)) * sf(env.ActorScale());
  float rate = p.prevClip != 0 && !p.prevAnimRateScale
                   ? 1.0f
                   : float(fmin_sse(fmax_sse(sf(p.speed) / rootSpeed, sf(p.minRate)), sf(1.5f)));
  env.RateScale(&rate);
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

}  // namespace msm2::state

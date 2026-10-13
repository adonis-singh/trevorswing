// BotStateKnockUp (vtable 0x5303538): the state a launcher's knock up node (0x4b89b0) and the generic air react (0x4b55e0) start (msm2/bot_react.h;
// docs/re/enemy-react.md "Round twenty-four"). OnEnter 0x8484f0, vf28 0x847f00, Update 0x8497e0 with the phase 0x84a6b0, the motion 0x849a60, the
// clip's rate 0x8494b0 and the communicator's point 0x8496e0. Read from the disassembly; the comparisons keep the exe's side for an unordered value and
// the sums the exe's operand order. tests/bot/knockup_oracle.cpp runs the exe's functions beside these.
#include <cmath>
#include <cstring>

#include "msm2/bot_react.h"
#include "msm2/math.h"

namespace msm2::bot {
namespace {
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float Bits(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
uint32_t BitsOf(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}
float Abs(float a) { return Bits(BitsOf(a) & 0x7fffffffu); }
float Neg(float a) { return Bits(BitsOf(a) ^ 0x80000000u); }
float Mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
float Mn(float a, float b) { return a < b ? a : b; }  // vminss a, b
bool Zero(float v) { return !(v < 0.0f || v > 0.0f); }  // vucomiss / jne: an unordered value counts as zero
const float kHalf = 0.5f, kMinTime = Bits(0x3d072b02) /* 0.033 */, kTiny = Bits(0x38d1b717) /* 1e-4 */;

// 0x3676910: a value with the one before it and the time it was set.
void SetValue(uint8_t* v, uint8_t x, KnockUpEnv& env) {
  const float t = env.Clock(v[2]);
  if (v[0] != x) v[1] = v[0];
  v[2] |= 1;
  Put<float>(v, 4, t);
  v[0] = x;
}

// A time counted down by a step, not below 0 (the inline form at 0x849b95, 0x849c10, 0x84a252).
float Left(float t, float step) { return (t > step || !(step >= 0.0f)) ? t - step : 0.0f; }

// The actor's forward: its transform's +0x20 over the scale +0x78 (times 0 for a scale that is not above 0); (0, 0, 1) without a transform.
void Forward(const uint8_t* xf, float f[3]) {
  if (!xf) {
    f[0] = 0.0f, f[1] = 0.0f, f[2] = 1.0f;
    return;
  }
  const float scale = Get<float>(xf, 0x78);
  const float inv = scale > 0.0f ? 1.0f / scale : 0.0f;
  f[2] = inv * Get<float>(xf, 0x28), f[1] = inv * Get<float>(xf, 0x24), f[0] = inv * Get<float>(xf, 0x20);
}

// The transform's scale (+0x70), ones without a transform (0x837c650).
void Scale(const uint8_t* xf, float s[3]) {
  if (xf) std::memcpy(s, xf + 0x70, 12);
  else s[0] = s[1] = s[2] = 1.0f;
}

// |(x, z)| the exe's way: over the larger magnitude first; 0 when that is not above 0.
float Len2(float x, float z) {
  const float m = Mx(Abs(z), Abs(x));
  const float inv = 1.0f / m;
  const float a = x * inv, b = z * inv;
  const float len = std::sqrt(b * b + a * a) * m;
  return 0.0f < m ? len : 0.0f;
}
}  // namespace

void KnockUpPlan(uint8_t* st, KnockUpEnv& env) {
  const float fall = Neg(Mx(Abs(Get<float>(st, kKuParams + kKpDescend)), 0.0f));
  Put<float>(st, kKuUpLeft, Mx(Get<float>(st, kKuParams + kKpTimeToPeak), kMinTime));
  Put<float>(st, kKuDownLeft, Mx(Get<float>(st, kKuParams + kKpTimeToDescend), kMinTime));
  const float peak = Get<float>(st, kKuParams + kKpPeak);
  if (const uint8_t* modifier = env.LauncherModifier()) Put<float>(st, kKuDownLeft, Mx(Get<float>(modifier, 0x64), kMinTime));
  const float down = Get<float>(st, kKuDownLeft), up = Get<float>(st, kKuUpLeft);
  const float gravUp = up > 0.0f ? (peak * -2.0f) / (up * up) : 0.0f;
  Put<float>(st, kKuGravUp, gravUp);
  Put<float>(st, kKuGravDown, down > 0.0f ? (fall + fall) / (down * down) : 0.0f);
  Put<float>(st, kKuVy, Neg(up * gravUp));
  if (0.0f > Get<float>(st, kKuParams + kKpTravel)) return;
  const uint8_t flags = st[kKuParams + kKpFlags];
  Put<uint32_t>(st, kKuRootScale, 0);
  const float total = up + down;
  if (!(flags & 6)) {
    // The clip's root travel over the flight.
    const float now = env.AnimTime();
    float r[3], s[3];
    env.RootBetween(now, now + total, r);
    Scale(env.Transform(), s);
    const float x = r[0] * s[0], y = r[1] * s[1], z = r[2] * s[2];
    float len;
    if (flags & 8) {
      len = Len2(x, z);
    } else {
      const float m = Mx(Mx(Abs(y), Abs(z)), Abs(x));
      const float inv = 1.0f / m;
      const float a = inv * x, b = inv * y, c = inv * z;
      len = std::sqrt((b * b + a * a) + c * c) * m;
      len = 0.0f < m ? len : 0.0f;
    }
    if (len > kTiny) {
      Put<float>(st, kKuRootScale, Get<float>(st, kKuParams + kKpTravel) / len);
      Put<uint64_t>(st, kKuVel, 0);
      Put<uint32_t>(st, kKuVel + 8, 0);
    }
  }
  if (!Zero(Get<float>(st, kKuRootScale))) return;
  const float drag = Get<float>(st, kKuParams + kKpDrag), travel = Get<float>(st, kKuParams + kKpTravel);
  float speed = travel / total;
  if (!Zero(drag)) speed = (drag * travel) / (crt_expf(drag * total) - 1.0f);
  const uint8_t* dir = st + kKuParams + kKpDir;
  Put<float>(st, kKuVel + 8, speed * Get<float>(dir, 8));
  Put<float>(st, kKuVel, speed * Get<float>(dir, 0));
  if (!(st[kKuParams + kKpFlags] & 8)) Put<float>(st, kKuVel + 4, speed * Get<float>(dir, 4));
}

void KnockUpAim(uint8_t* st, KnockUpEnv& env) {
  uint8_t* comm = env.Communicator();
  if (!comm || int8_t(st[kKuPhase]) >= 2) return;
  const float up = Get<float>(st, kKuUpLeft);
  float pos[3];
  env.BotPosition(pos);
  const float y = ((Get<float>(st, kKuVy) + Get<float>(st, kKuVel + 4)) * up) * kHalf + pos[1];
  const float z = ((up * Get<float>(st, kKuVel + 8)) * kHalf) + pos[2];
  const float x = ((up * Get<float>(st, kKuVel)) * kHalf) + pos[0];
  Put<float>(comm, 0x6c, x), Put<float>(comm, 0x70, y), Put<float>(comm, 0x74, z);
  comm[0x5c] = 1;
}

void KnockUpEnter(uint8_t* st, const uint8_t* params, KnockUpEnv& env) {
  env.Note(KnockUpEnv::kBaseEnter, 0);
  std::memcpy(st + kKuParams, params, kKnockUpParamsSize);
  Put<uint64_t>(st, kKuVel, 0);
  Put<uint32_t>(st, kKuVel + 8, 0);
  Put<uint64_t>(st, kKuRootScale, 0x3f800000);  // the scale 1, the vertical velocity 0
  Put<uint32_t>(st, kKuGrav, 0);
  float pos[3];
  env.BotPosition(pos);
  std::memcpy(st + kKuOrigin, pos, 12);
  Put<uint32_t>(st, kKuAir, env.AirMotionHandle());
  Put<uint32_t>(st, kKuPull, 0);
  Put<uint32_t>(st, kKuPullLeft, Get<uint32_t>(st, kKuParams + kKpPullTime));
  if (uint8_t* air = env.AirMotion()) air[0xe4] = 1;
  env.Note(KnockUpEnv::kCushionOn, 0);
  float fwd[3];
  Forward(env.Transform(), fwd);
  // A params direction of zero: away from where the actor faces.
  uint8_t* dir = st + kKuParams + kKpDir;
  if (Zero(Get<float>(dir, 0)) && Zero(Get<float>(dir, 4)) && Zero(Get<float>(dir, 8)))
    Put<float>(dir, 0, Neg(fwd[0])), Put<float>(dir, 4, Neg(fwd[1])), Put<float>(dir, 8, Neg(fwd[2]));
  if (const uint8_t* modifier = env.LauncherModifier()) Put<float>(st, kKuParams + kKpTimeToDescend, Mx(Get<float>(modifier, 0x64), 0.0f));
  uint8_t* comm = env.AddCommunicator();
  Put<uint32_t>(st, kKuComm, Get<uint32_t>(comm, 0x1c));
  SetValue(comm + 0x60, 1, env);
  if (uint8_t* target = env.Target()) {
    Put<uint32_t>(target, 0x10c, Get<uint32_t>(target, 0x10c) | 8);  // 0xfdd410(target, 8): the WAMTarget's "knocked up" bit
    env.Note(KnockUpEnv::kTargetTags, 0);
  }
  const float along = (fwd[1] * Get<float>(dir, 4) + fwd[0] * Get<float>(dir, 0)) + fwd[2] * Get<float>(dir, 8);
  env.SetTag(kTagHitDirection, along > 0.0f ? kHitDirectionBack : kHitDirectionFront);
  if (!(st[kKuParams + kKpFlags] & 1)) {
    Put<int32_t>(st, kKuAnim, env.Request(Get<uint32_t>(st, kKuParams + kKpClass), Get<float>(st, kKuParams + kKpBlend)));
    const float impact = env.EventTime(kEventSyncedAnimImpact);
    if (impact > 0.0f) env.SetTime(impact);
    const float start = Get<float>(st, kKuParams + kKpStartTime);
    if (start > 0.0f) env.SetTime(start);
  } else {
    Put<int32_t>(st, kKuAnim, env.Playing());  // a knock up that continues the synced reaction keeps its clip
  }
  env.PauseShare();
  if (st[kKuParams + kKpFlagsB] & 2) {
    float f[3];
    Forward(env.Transform(), f);
    std::memcpy(st + kKuFacing, f, 12);
  } else if (const uint8_t* inst = env.Instance(Get<int32_t>(st, kKuAnim))) {
    float f[3];
    env.ClipFacing(reinterpret_cast<const float*>(dir), inst, f);
    std::memcpy(st + kKuFacing, f, 12);
  } else {
    // Against the direction, on the ground plane.
    float x = Get<float>(dir, 0), z = Get<float>(dir, 8);
    const float m = Mx(Abs(x), Mx(Abs(z), 0.0f));
    if (m > 0.0f) {
      const float inv = 1.0f / m;
      z = inv * z, x = inv * x;
      const float k = 1.0f / std::sqrt(x * x + z * z);
      z = k * z, x = k * x;
    }
    Put<float>(st, kKuFacing, Neg(x)), Put<uint32_t>(st, kKuFacing + 4, 0x80000000u), Put<float>(st, kKuFacing + 8, Neg(z));
  }
  if (env.Movable() && env.HitReact()) env.Note(KnockUpEnv::kHitReactDamager, env.DamagerId());
  if (uint8_t* mover = env.Mover()) {
    env.Note(KnockUpEnv::kMoverVf46, 0);
    Put<uint32_t>(mover, 0x77c, Get<uint32_t>(mover, 0x77c) | 0x22000);
    Put<uint32_t>(mover, 0x154, (Get<uint32_t>(mover, 0x154) & 0xfffec3ffu) | 0x10);
  }
  // A rise the bot already made (in the synced reaction's clip) comes off the rise: its height and the time the same parabola takes for it.
  const float risen = Get<float>(st, kKuParams + kKpRisen), peak = Get<float>(st, kKuParams + kKpPeak);
  if (risen > 0.0f && peak > 0.0f) {
    const float p = Mx(peak, 0.0f), time = Get<float>(st, kKuParams + kKpTimeToPeak);
    const float t = Mx(time, 0.0f);
    const float g = (p * -2.0f) / (t * t);
    const float v = Neg(g * t);
    if (!(risen >= p)) {
      const float spent = Mx((std::sqrt(Mx((g + g) * risen + v * v, 0.0f)) - v) / g, 0.0f);
      Put<float>(st, kKuParams + kKpTimeToPeak, Mx(time - spent, 0.0f));
      Put<float>(st, kKuParams + kKpPeak, Mx(peak - risen, 0.0f));
    }
  }
  KnockUpPlan(st, env);
  const float event = env.EventTime(kEventKnockUpPeak);
  Put<float>(st, kKuEvent, event);
  if (!(event >= 0.0f)) {
    // Without the event: the rise's share of the rest of the clip.
    const float now = env.AnimTime();
    const float rest = env.AnimEnd() - now;
    const float up = Get<float>(st, kKuUpLeft);
    Put<float>(st, kKuEvent, (up / (up + Get<float>(st, kKuDownLeft))) * rest + now);
  }
  if (Get<int32_t>(st, kKuParams + kKpShaderTarget + 4) < 0) {
    if (env.Shader()) env.Note(KnockUpEnv::kShaderOff, 0);
    const float up = Get<float>(st, kKuParams + kKpTimeToPeak);
    env.ApplyShader(Get<uint64_t>(st, kKuParams + kKpShaderTarget), up + Get<float>(st, kKuDownLeft), up);
  }
  if (st[kKuParams + kKpFlagsB] & 0x10) env.Note(KnockUpEnv::kActorFlag, 0x8000);
  SetValue(st + kKuPhase, 0, env);
  KnockUpAim(st, env);
  env.Note(KnockUpEnv::kAttacker, 0);
  uint8_t* mover = env.Mover();  // read unchecked from here on, as the exe
  uint32_t base;
  if (env.MoverBase(&base)) Put<uint32_t>(st, kKuBase, base);
  const uint8_t flagsB = st[kKuParams + kKpFlagsB];
  if (!(flagsB & 0x20)) env.Note(KnockUpEnv::kMoverLimits, 0);
  if (flagsB & 4) Put<uint32_t>(mover, 0x154, Get<uint32_t>(mover, 0x154) | 0x800000);
  else if (flagsB & 8) env.Note(KnockUpEnv::kIgnoreDamager, 0);
  if ((flagsB & 0x40) && env.Machine()) env.Note(KnockUpEnv::kMessage, 0x4584b172);
}

void KnockUpPhase(uint8_t* st, KnockUpEnv& env) {
  uint8_t* comm = env.Communicator();  // read unchecked, as the exe
  uint8_t* phase = st + kKuPhase;
  if ((st[kKuParams + kKpFlags] & 0x10) && !(env.DamagerTime() >= 0.0f)) return SetValue(phase, 3, env);
  switch (int8_t(phase[0])) {
    case 0:
      if (uint8_t(comm[0x4c] - 2) <= 1) return SetValue(phase, 1, env);
      break;
    case 1:
      if (comm[0x4c] == 4) SetValue(phase, 0.0f >= Get<float>(st, kKuUpLeft) ? 2 : 0, env);
      break;
    case 2: {
      // On the phase's first frame the descent's class is requested, at a drawn place of its loop.
      const uint8_t changed = phase[2];
      phase[2] = changed & 0xfe;
      const uint32_t loop = Get<uint32_t>(st, kKuParams + kKpLoopClass);
      if ((changed & 1) && loop && !env.Instance(Get<int32_t>(st, kKuLoop))) {
        const int32_t handle = env.RequestLoop(loop);
        Put<int32_t>(st, kKuLoop, handle);
        uint8_t* inst = env.Instance(handle);
        if (inst && (inst[4] & 4)) {
          const float u = float(env.Xorshift() >> 8) * Bits(0x33800001);
          if ((BitsOf(u) & 0x7f800000u) != 0x7f800000u) {
            const float frac = u - std::floor(u);
            Put<uint16_t>(inst, 0x3fc, uint16_t(int32_t(u)));
            Put<uint32_t>(inst, 8, Get<uint32_t>(inst, 8) | 1);
            Put<float>(inst, 0x3f4, frac), Put<float>(inst, 0x3f0, frac);
          }
        }
      }
      if (0.0f >= Get<float>(st, kKuDownLeft)) return SetValue(phase, 3, env);
      const uint8_t* mover = env.Mover();
      if (!mover || 0.0f >= Get<float>(mover, 0x6dc)) return;
      return SetValue(phase, 3, env);
    }
    default:
      return;
  }
  // The rise is over: the communicator loses its point and the descent begins.
  if (!(0.0f >= Get<float>(st, kKuUpLeft))) return;
  uint8_t* again = env.Communicator();
  again[0x5c] = 0;
  Put<uint64_t>(again, 0x6c, 0), Put<uint32_t>(again, 0x74, 0);
  SetValue(phase, 2, env);
}

void KnockUpMotion(uint8_t* st, float dt, KnockUpEnv& env) {
  const uint8_t* comm = env.Communicator();  // read unchecked in phase 1, as the exe
  if (st[kKuPhase] == 1) {
    // The hero is coming for the bot and needs longer than the rise has left: the rise is planned again, from here, to last until he is there.
    const float hold = Get<float>(comm, 0x58);
    if (hold > Get<float>(st, kKuUpLeft)) {
      const float end = env.AnimEnd();
      const float event = Get<float>(st, kKuEvent);
      const float aim = (end - event) * Bits(0x3ea8f5c3) + event;
      const float time = Mn(Mx(aim - env.AnimTime(), 0.0f) * 2.5f, hold);
      if (time > kMinTime) {
        Put<float>(st, kKuParams + kKpPeak, (Get<float>(st, kKuVy) * Get<float>(st, kKuUpLeft)) * kHalf);
        Put<float>(st, kKuParams + kKpTimeToPeak, time);
        Put<uint32_t>(st, kKuParams + kKpTravel, 0xbf800000);
        KnockUpPlan(st, env);
      }
    }
  }
  float step, grav;
  if (int8_t(st[kKuPhase]) < 2) {
    const float left = Get<float>(st, kKuUpLeft);
    step = Mn(left, dt);
    Put<float>(st, kKuUpLeft, Left(left, step));
    grav = Get<float>(st, kKuGravUp);
  } else {
    const float s = Mn(Mx((env.Setting() - Bits(0x3e4ccccd)) * Bits(0x40555555), 0.0f), 1.0f);
    step = ((s + 1.0f) * kHalf) * dt;
    Put<float>(st, kKuDownLeft, Left(Get<float>(st, kKuDownLeft), step));
    grav = Get<float>(st, kKuGravDown);
    if (env.Floating()) grav = 0.0f;
  }
  float delta[3] = {0.0f, 0.0f, 0.0f};
  float fromAir = 0.0f;
  if ((st[kKuParams + kKpFlags] & 0x40) && env.AirMotionStep(&fromAir)) {
    st[kKuParams + kKpFlags] |= 8;
    delta[1] = fromAir;
    Put<float>(st, kKuVy, dt > 0.0f ? fromAir / dt : 0.0f);
  } else {
    const float v = Get<float>(st, kKuVy);
    const float next = grav * step + v;
    delta[1] = ((v + next) * kHalf) * step;
    Put<float>(st, kKuVy, next);
  }
  // The travel from the clip's root motion, scaled to TravelDistance.
  const uint8_t* root = env.RootBlock();
  const Quat turn = Get<Quat>(root, 4);
  float s[3];
  Scale(env.Transform(), s);
  const float tx = Get<float>(root, 0x14) * s[0], tz = Get<float>(root, 0x1c) * s[2];
  const float scale = Get<float>(st, kKuRootScale);
  const uint8_t* dir = st + kKuParams + kKpDir;
  if (scale > 0.0f) {
    const float len = Len2(tx, tz);
    const float perTime = 1.0f / dt;
    Put<float>(st, kKuVel, (len * perTime) * (scale * Get<float>(dir, 0)));
    Put<float>(st, kKuVel + 8, (len * perTime) * (scale * Get<float>(dir, 8)));
    const float y = len * Get<float>(dir, 4);
    Put<float>(st, kKuVel + 4, (st[kKuParams + kKpFlags] & 8) ? 0.0f : (y * scale) * perTime);
  }
  if (!(st[kKuParams + kKpFlagsB] & 2)) {
    const Vec3 f = Rotate(Get<Vec3>(st, kKuFacing), turn);
    Put<Vec3>(st, kKuFacing, f);
  }
  const float drag = Get<float>(st, kKuParams + kKpDrag);
  const float vx = Get<float>(st, kKuVel), vy = Get<float>(st, kKuVel + 4), vz = Get<float>(st, kKuVel + 8);
  if (!Zero(drag)) {
    const float inv = 1.0f / drag;
    const float e = crt_expf(drag * dt);
    const float gone = e - 1.0f;
    delta[0] = (vx * inv) * gone + delta[0];
    const float dy = (vy * inv) * gone;
    delta[2] = (vz * inv) * gone + delta[2];
    Put<float>(st, kKuVel, vx * e), Put<float>(st, kKuVel + 4, vy * e), Put<float>(st, kKuVel + 8, vz * e);
    delta[1] = delta[1] + dy;
  } else {
    delta[0] = dt * vx + delta[0];
    delta[2] = dt * vz + delta[2];
    delta[1] = delta[1] + dt * vy;
  }
  if (int8_t(st[kKuParams + kKpFlags]) < 0) delta[1] = Mn(Abs(delta[1]), Mx(delta[1], 0.0f));
  // The push: capped at 20 m/s, decaying to zero at -8 /s; the frame moves by the mean of its two ends.
  Vec3 push = Get<Vec3>(st, kKuParams + kKpPush);
  if (!(Zero(push.x) && Zero(push.y) && Zero(push.z))) {
    const float sq = (push.y * push.y + push.x * push.x) + push.z * push.z;
    if (sq > 400.0f) {
      const float k = 20.0f / std::sqrt(sq);
      push = {push.x * k, k * push.y, k * push.z};
    }
    const Vec3 next = ExpLerpV(push, Vec3{0.0f, 0.0f, 0.0f}, -8.0f, dt);
    Put<Vec3>(st, kKuParams + kKpPush, next);
    delta[0] = ((push.x * kHalf + kHalf * next.x) * dt) + delta[0];
    delta[1] = ((kHalf * next.y + push.y * kHalf) * dt) + delta[1];
    delta[2] = ((push.z * kHalf + kHalf * next.z) * dt) + delta[2];
  }
  // The pull to the damager's height while the communicator has him coming.
  if (st[kKuParams + kKpFlagsB] & 1) {
    if (env.Damager()) {
      const uint8_t* c = env.Communicator();
      if (uint8_t(c[0x4c] - 2) <= 1) {
        float bot[3], damager[3];
        env.BotPosition(bot);
        env.DamagerPosition(damager);
        Put<float>(st, kKuPull, damager[1] - bot[1]);
      }
    }
    const float left = Left(Get<float>(st, kKuPullLeft), dt);
    Put<float>(st, kKuPullLeft, left);
    const float time = Get<float>(st, kKuParams + kKpPullTime);
    float f = 1.0f;
    if (time > 0.0f) {
      const float back = Neg(time);
      if (Abs(back) > kTiny) f = Mn(Mx((left - time) / back, 0.0f), 1.0f);
      else if (left >= time) f = time < left ? 1.0f : kHalf;
      else f = 0.0f;
    }
    const float a = Get<float>(st, kKuParams + kKpPullRateA), b = Get<float>(st, kKuParams + kKpPullRateA + 4);
    const float pull = Get<float>(st, kKuPull);
    const float d = ExpDecay(0.0f, pull, (b - a) * f + a, dt);
    delta[1] = d + delta[1];
    Put<float>(st, kKuPull, pull - d);
  }
  env.Cushion(delta, dt);
  const float up = Get<float>(st, kKuVel + 4) + Get<float>(st, kKuVy);
  const float sq = (Get<float>(st, kKuVel) * Get<float>(st, kKuVel) + up * up) + Get<float>(st, kKuVel + 8) * Get<float>(st, kKuVel + 8);
  if (sq > 4.0f) {
    if (!(env.Speed() >= Bits(0x3f8147ae))) env.Note(KnockUpEnv::kFast, 0);
  } else {
    env.Note(KnockUpEnv::kSlow, 0);
  }
  Put<float>(st, kKuGrav, grav);
  float facing[3];
  std::memcpy(facing, st + kKuFacing, 12);
  env.Move(delta, facing, dt, (st[kKuParams + kKpFlagsB] >> 5) & 1);

  // The landing.
  const uint8_t* mover = env.Mover();
  if (!mover) return;
  uint32_t handle = Get<uint32_t>(mover, 0x40c);
  if (!env.Other(handle)) {
    uint32_t carrier;
    if (env.Carrier(&carrier)) handle = carrier;
  }
  const uint8_t* other = env.Other(handle);
  float v[3];
  env.MoverVelocity(v);
  const float speedSq = (v[0] * v[0] + v[1] * v[1]) + v[2] * v[2];
  if (other && speedSq > 1.0f) env.Impact(other, v, 0xffffffffu);
  const bool falling = !(v[1] >= 0.0f);
  const bool passing = falling && !(Abs(Get<float>(mover, 0x440)) >= Neg(v[1] * dt));
  bool still = false;
  if (!(0.0f >= Get<float>(st, kKuParams + kKpDrag))) {
    const float age = float(env.Now() - Get<double>(st, kKuStart));
    still = age > Bits(0x3dcccccd) && !(speedSq >= 0.25f);
  }
  const bool down = falling && (!(0.0f >= Get<float>(mover, 0x6dc)) || passing);
  if (!down && !still) return;
  const uint32_t ground = Get<uint32_t>(mover, 0x400);
  if (env.Other(ground) && env.Machine()) env.Note(KnockUpEnv::kLanded, ground);
  if (!still) env.Impact(other, v, Get<uint32_t>(mover, 0x420));
}

void KnockUpRate(uint8_t* st, float dt, KnockUpEnv& env) {
  const uint8_t* inst = env.Instance(Get<int32_t>(st, kKuAnim));
  if (!inst) return;
  const uint8_t flags = st[kKuParams + kKpFlags];
  const float length = Get<float>(inst, 0x400);
  const float now = length * Get<float>(inst, 0x3f4);
  float rate = 1.0f;
  if (flags & 2) {
    const int8_t phase = int8_t(st[kKuPhase]);
    if (phase == 0) {
      const float left = Mx(Get<float>(st, kKuUpLeft), 0.0f);
      if (left > dt) rate = Mx(Get<float>(st, kKuEvent) - now, 0.0f) / left;
    } else if (phase == 1) {
      const float event = Get<float>(st, kKuEvent);
      const float left = Mx(Get<float>(st, kKuUpLeft), 0.0f);
      if (left > dt) {
        rate = Mx(event - now, 0.0f) / left;
        // Held for the hero: a third of the way past the event rather than slower than 0.4.
        if (!(rate >= Bits(0x3ecccccd))) rate = Mx(((length - event) * Bits(0x3ea8f5c3) + event) - now, 0.0f) / left;
      }
    } else {
      const float left = Mx(Get<float>(st, kKuDownLeft), 0.0f);
      if (left > dt) rate = Mx(length - now, 0.0f) / left;
    }
  }
  if (flags & 0x20) {
    const float time = env.DamagerTime();
    if (time > 0.0f) {
      const float left = Mx(time, 0.0f);
      rate = Mn(left > dt ? Mx(length - now, 0.0f) / left : 1.0f, rate);
    }
  }
  float out = Mn(Mx(rate, kHalf), 2.0f);
  if (st[kKuPhase] == 2) {
    const float down = Get<float>(st, kKuDownLeft);
    const float rest = env.AnimEnd() - now;
    const float left = Mx(down, 0.0f);
    out = Mn(left > dt ? Mx(rest, 0.0f) / left : 1.0f, out);
  }
  env.SetRate(out);
}

void KnockUpUpdate(uint8_t* st, float dt, KnockUpEnv& env) {
  if (env.HitPaused()) return env.Paused(dt);
  KnockUpPhase(st, env);
  KnockUpMotion(st, dt, env);
  KnockUpRate(st, dt, env);
  KnockUpAim(st, env);
}

}  // namespace msm2::bot

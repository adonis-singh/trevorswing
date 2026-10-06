// HeroStateHitReact and HeroStateHitReactLocal (msm2/state_hit_react_state.h).
#include <cstring>
#include <stdexcept>

#include "msm2/state_hit_react_state.h"

namespace msm2::state {

namespace {

constexpr float k1e30 = FloatFromBits(0x7149f2ca);
constexpr uint32_t kDirectionSouth = 0xa97bead5, kKDirection = 0x4548da6, kElevation = 0x6341694,
                   kReactRecover = 0x77cee457;
sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// 0x3676910(+0x100, v).
void SetPhase(HitReactProc& p, int8_t v, HitReactProcEnv& env) {
  const float t = env.StateClockNow();
  if (p.phase.value != uint8_t(v)) p.phase.prev = p.phase.value;
  p.phase.flags |= 1;
  p.phase.time = t;
  p.phase.value = uint8_t(v);
}
// vucomiss / jne: an unordered component counts as zero.
bool Zero(float x) { return !(x < 0.0f || x > 0.0f); }
bool Zero(const Vec3& v) { return Zero(v.x) && Zero(v.y) && Zero(v.z); }
Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace

// ---- processor ----------------------------------------------------------------------------------------------

void HitReactProcReset(HitReactProc& p, HitReactProcEnv& env) {
  env.InitProcessor();
  env.ProcFlags(1);
  const uint32_t id = env.StateId();
  p.phase.flags = uint8_t((p.phase.flags & 0xf9) | 8);
  p.phase.handle = id;
  p.flags &= 0xe1;
  p.rateEnd = k1e30;
  p.deathTime = -1.0f;
  p.ragdollSpeed = FloatFromBits(0x3a83126f);
  p.deathAnim = 0;
  p.deathClip = 0x80000001;
  p.headClip = 0x80000001;
}

void HitReactProcOnEnter(HitReactProc& p, const HitReactRequest& r, HitReactProcEnv& env) {
  env.StateOnEnter();
  if (r.elevation != -1) {
    env.GraphRestart();
    env.SetGraphVar(kElevation, env.ElevationValue(r.elevation));
  }
  std::memcpy(&p.anim, r.anim, 4);
  std::memcpy(&p.dirTag, r.dirTag, 4);
  p.condition = int8_t(r.f4b);
  p.flags = uint8_t(((p.flags ^ r.flags) & 1) ^ p.flags);
  p.level = r.level;
  std::memcpy(&p.dir, r.dir, 12);
  if (r.flags & 8) env.ActorFlag11();
  if (p.condition != -1) env.ConditionApply(p.condition);
  env.Lock60Hold();
  if (p.level == 5) env.CombatKnockdown();
  p.attacker = env.HandleId(r.attacker);
  if ((r.flags & 2) && env.EnviroLock(p.attacker)) p.flags |= kHitReactLock;
  if (r.flags & 0x10) env.MoverFlag20();
  env.MacroSet(0x20000000);
  SetPhase(p, 1, env);  // vf21 0x11c8050
  HitReactProcPhase(p, env);
  env.CameraGroupEnter(r.attacker);
  env.StartedEvent(p.level);
}

void HitReactProcOnExit(const HitReactProc& p, HitReactProcEnv& env) {
  env.BaseOnExit();
  if (p.condition != -1) env.ConditionRemove(p.condition);
  if (p.flags & kHitReactLock) env.EnviroUnlock(p.attacker);
  env.ActorFlag11Clear();
  env.Actor347b610();
  env.MacroClear(0x20000000);
  env.CameraGroupLeave();
  if (int32_t(p.deathClip) > 0) env.ReleaseClip(p.deathClip);
  if (int32_t(p.headClip) > 0) env.ReleaseHeadClip(p.headClip);
}

void HitReactProcMessage(HitReactProc& p, HitReactProcEnv& env) {
  if (env.MessageIsAction()) {
    int8_t phase = 0;
    if (env.MessageField(0x23218051, &phase, 1) && phase > int8_t(p.phase.value)) SetPhase(p, phase, env);
  }
  // HeroStateBase vf15 0x119dfd0: the motion when the message's move or facing is set.
  const bool move = env.MessageDirty(0xcb86ef8f);
  const bool facing = env.MessageDirty(0xb37847ee);
  if (move || facing) {
    uint8_t turn = 0;
    env.MessageField(0x7a248ff0, &turn, 1);
    env.MessageBase(turn);
  }
}

const HeroReactLevelData* HitReactProcLevelData(const HitReactProc& p, HitReactProcEnv& env) {
  const HeroReactConfig* c = env.ReactConfig();
  if (!c) return nullptr;
  if (p.level == 3) return &c->knockback;
  if (p.level == 5) return &c->knockdown;
  return nullptr;
}

void HitReactProcPhase(HitReactProc& p, HitReactProcEnv& env) {
  const int8_t phase = int8_t(p.phase.value);
  if (phase == 0) {
    if (env.ReactTagWaits()) return;
    SetPhase(p, 1, env);
  } else if (phase == 2) {
    throw std::logic_error("HeroStateHitReact phase 2: the death ragdoll (GTA owns death)");
  } else if (phase != 1) {
    return;
  }
  const bool changed = p.phase.flags & 1;
  p.phase.flags &= 0xfe;
  if (changed) {
    env.GraphRestart();
    env.SetGraphInt(env.DirectionVar(), p.dirTag == kDirectionSouth);
    env.SetGraphVar(kKDirection, p.dirTag);
    if (!env.ClipLive(env.GraphRequest(p.anim))) p.flags |= kHitReactNoClip;
    if (const HeroReactLevelData* d = HitReactProcLevelData(p, env)) env.SetGraphRate(d->animRateScale);
    const float end = env.ActorValue(0xa2db0e32);
    p.rateEnd = end < 0.0f ? k1e30 : end;
    p.deathTime = env.ActorValue(0x8b8bf08f);
    env.Actor347b610();
  } else if (env.GraphTime() >= p.rateEnd) {
    env.SetGraphRate(1.0f);
  }
  if ((p.flags & kHitReactDying) && (env.GraphTime() >= p.deathTime || (p.flags & kHitReactNoClip))) {
    SetPhase(p, 2, env);
    p.flags &= 0xef;
  }
}

void HitReactProcBatch(HitReactProc& p, float dt, HitReactProcEnv& env) {
  env.Clock(dt);
  HitReactProcPhase(p, env);
  if (!env.MoverF150()) env.MoverStop();
}

// ---- driver -------------------------------------------------------------------------------------------------

void HitReactDriverReset(HitReactDriver& d, HitReactDriverEnv& env) {
  env.InitDriver();
  d.facingRequest = 0;
  d.immunitySet = 0;
  d.immune = 0;
  d.immuneEnd = -1.0f;
  TransitionWindowInit(d.window, k1e30);
}

void HitReactDriverOnEnter(HitReactDriver& d, const HitReactRequest& r, HitReactDriverEnv& env) {
  env.BaseOnEnter();
  std::memcpy(&d.dir, r.dir, 12);
  const Vec3 u = Row(env.Transform(), 1);
  const sf x = d.dir.x, y = d.dir.y, z = d.dir.z;
  const sf dot = (x * u.x + y * u.y) + z * u.z;
  sf px = x - dot * u.x, pz = z - dot * u.z, py = y - dot * u.y;
  const sf m = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
  if (m > sf(0.0f)) {
    const sf k = sf(1.0f) / m;
    py = py * k, pz = pz * k, px = px * k;
    const sf s = (py * py + px * px) + pz * pz;
    const sf rr = sf(1.0f) / sqrt_ss(s);
    px = rr * px, py = rr * py, pz = rr * pz;
  }
  d.dir = {float(px), float(py), float(pz)};
  std::memcpy(&d.facing, r.motion, 12);
  d.macro = r.flags & 1;
  uint32_t anim;
  std::memcpy(&anim, r.anim, 4);
  d.knockdown = anim == 0x41b07f54;
  d.level = r.level;
  d.dropCheck = uint8_t(~(r.flags >> 2) & 1);
  d.anim = anim;
  d.airborne = 0.0f > env.MoverGroundGap();
  if (d.airborne) d.dropCheck = 0;
  env.Combat744();
  env.Consume(0xd69724b0);
  env.Consume(0x5f911068);
  env.DodgeReset();
}

bool HitReactCheckTransitions(HitReactDriver& d, HitReactDriverEnv& env) {
  const HitReactProc& p = env.Proc();
  const bool canLeave = (p.flags & kHitReactNoClip) || !env.GraphA0() || env.GraphA8();
  if (env.Death()) return true;
  if (env.Swim()) return true;
  if (!d.airborne && !d.knockdown && env.Fall(env.MoverVelocity())) return true;
  if (env.TmB8()) return true;
  const uint32_t allowAll = d.knockdown ? 0x40u : 0xffffffffu;
  AnimTransitionRequest q;
  q.flags = uint8_t((q.flags & 0xfe) | (d.knockdown & 1));
  q.jumpFlags = 0x400;
  q.window = env.DefaultWindow();
  if (TransitionWindowFlags(d.window, env.GraphTime(), canLeave, false) & 1) {
    if (env.StrafeStand(env.Alerted())) return true;
  }
  if (env.AnimTransition(d.window, allowAll, q)) return true;
  if (!canLeave) return false;
  if (d.knockdown && env.RequestRecover(kReactRecover)) return true;
  return env.Idle();
}

void HitReactDriverOnExit(const HitReactDriver& d, HitReactDriverEnv& env) {
  if (d.immune && env.HasHealth()) {
    env.Immunity(2, false);
    env.Immunity(3, false);
  }
  env.BaseLocalOnExit();
}

void HitReactDriverImmunity(HitReactDriver& d, HitReactDriverEnv& env) {
  if (!d.immunitySet) {
    d.immunitySet = 1;
    bool set = true;
    if (d.knockdown) {
      d.immuneEnd = k1e30;
    } else {
      d.immuneEnd = env.ActorValue(0xaeb43c1f);
      set = d.immuneEnd > 0.0f;
    }
    if (set) {
      env.Immunity(2, true);
      env.Immunity(3, true);
      d.immune = 1;
    }
  }
  if (d.immune && env.GraphTime() >= d.immuneEnd) {
    env.Immunity(2, false);
    env.Immunity(3, false);
    d.immune = 0;
  }
}

void HitReactMotion(HitReactDriver& d, Vec3* vel, Vec3* facingOut, uint8_t* turn, HitReactDriverEnv& env) {
  const HitReactProc& p = env.Proc();
  const Mat4& T = env.Transform();
  const Vec3 R0 = Row(T, 0), R1 = Row(T, 1), R2 = Row(T, 2);
  const GraphRootMotion root = env.RootMotion();
  bool toVel = false;
  if (Zero(d.facing)) {
    if (!Zero(d.dir)) {
      const GraphFacing gf = env.ClipFacing();
      const Vec3 u = gf.dir;
      const sf wx = (sf(u.y) * R1.x + sf(u.x) * R0.x) + sf(R2.x) * u.z;
      const sf wy = (sf(u.y) * R1.y + sf(u.x) * R0.y) + sf(R2.y) * u.z;
      const sf wz = (sf(u.y) * R1.z + sf(u.x) * R0.z) + sf(u.z) * R2.z;
      const sf e = F(0x38d1b717);  // 0.0001
      if (fabs_bits(wx) > e || fabs_bits(wy) > e || fabs_bits(wz) > e) {
        const sf m = fmax_sse(fmax_sse(fabs_bits(wz), fabs_bits(wy)), fabs_bits(wx));
        Vec3 w{float(wx), float(wy), float(wz)};
        if (m > sf(0.0f)) {
          const sf k = sf(1.0f) / m;
          const sf zz = k * wz, yy = k * wy, xx = k * wx;
          const sf s = (yy * yy + xx * xx) + zz * zz;
          const sf rr = sf(1.0f) / sqrt_ss(s);
          w = {float(rr * xx), float(rr * yy), float(rr * zz)};
        }
        const Vec3 f = Rotate(R2, QuatFromTo(w, d.dir));
        d.facing = Norm({f.x, 0.0f, f.z});
      } else {
        d.facing = R2;
      }
      const Quat q2 = gf.rot;
      if (fabs_bits(sf(q2.x)) > e || fabs_bits(sf(q2.y)) > e || fabs_bits(sf(q2.z)) > e ||
          fabs_bits(sf(q2.w)) > F(0x3f800347)) {  // 1.0001
        d.facing = Rotate(d.facing, q2);
        Vec3 axis;
        float ang;
        QuatToAxisAngle(q2, &axis, &ang);
        if (fabs_bits(sf(ang)) > sf(env.FacingTurnLimit()) * F(0x3c8efa35)) d.facingRequest = 1;
      }
    }
    if (Zero(d.facing)) {
      *facingOut = R2;  // the root rotation's Rotate result is not used
      d.facingRequest = 0;
      toVel = true;
    }
  }
  if (!toVel) {
    if (d.facingRequest)
      *facingOut = env.FacingRequest({d.facing, FloatFromBits(0x47c35000), 0.0f, k1e30, 0x100, 1});
    else
      *facingOut = d.facing;
  }
  const sf tx = root.move.x, ty = root.move.y, tz = root.move.z;
  if (Zero(d.dir)) {
    const sf vy = (ty * R1.y + tx * R0.y) + tz * R2.y;
    const sf vz = (ty * R1.z + tx * R0.z) + tz * R2.z;
    const sf vx = (ty * R1.x + tx * R0.x) + tz * R2.x;
    *vel = {float(vx), float(vy), float(vz)};
  } else {
    const sf m = fmax_sse(fmax_sse(fabs_bits(tz), fabs_bits(ty)), fabs_bits(tx));
    const sf k = sf(1.0f) / m;
    const sf X = k * tx, Y = k * ty, Z = k * tz;
    const sf L0 = sqrt_ss((Y * Y + X * X) + Z * Z) * m;
    const sf L = sf(0.0f) < m ? L0 : sf(0.0f);
    const sf dx = d.dir.x, dy = d.dir.y, dz = d.dir.z;
    const sf q = (dx * dx + dy * dy) + dz * dz;
    const sf sc = L / sqrt_ss(q);
    const bool tiny = q < F(0x26901d7d);
    *vel = {float(tiny ? L : dx * sc), float(tiny ? sf(0.0f) : dy * sc), float(tiny ? sf(0.0f) : dz * sc)};
  }
  if (const HeroReactLevelData* c = env.ProcLevelData()) {
    if (!(env.GraphTime() >= p.rateEnd)) {
      const sf s = c->distanceScale;
      *vel = {float(s * vel->x), float(s * vel->y), float(s * vel->z)};
    }
  }
  env.TrackFacing(vel, facingOut);
  if (d.dropCheck) {
    env.DropoffDirection(*vel);
    if (env.DropEdge()) *vel = {0.0f, 0.0f, 0.0f};
  }
  *turn = d.facingRequest;
}

void HitReactDriverAction(HitReactDriver& d, float dt, HitReactDriverEnv& env) {
  env.Clock(0, dt);
  d.dir = env.RiderDir(d.dir);
  d.facing = env.RiderDir(d.facing);
  env.DropoffOverride(d.dir);
  if (env.Proc().phase.value != 1) return;
  if (!(d.window.end < k1e30 || d.window.end > k1e30)) env.WindowReset();  // vucomiss / jne: unordered resets
  HitReactDriverImmunity(d, env);
  Vec3 vel{0.0f, 0.0f, 0.0f};
  Vec3 facing = Row(env.Transform(), 2);
  uint8_t turn = 0;
  HitReactMotion(d, &vel, &facing, &turn, env);
  env.SendAction(vel, facing, turn);
  env.Combat348();
}

void HitReactDriverUpdate(HitReactDriver& d, float dt, HitReactDriverEnv& env) {
  (void)d;
  env.Clock(3, dt);
  if (env.TimeInState() > F(0x3ba3d70a) && env.TimeSinceMessage() >= F(0x3e4ccccd)) env.SendUpdate();
}

}  // namespace msm2::state

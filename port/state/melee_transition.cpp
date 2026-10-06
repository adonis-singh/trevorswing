// HTM +0x168 0x1108c30, +0x170 0x1108b50 and +0x148 0x11083e0 (msm2/melee_transition.h, docs/re/melee-air.md).
#include "msm2/melee_transition.h"

#include <cstring>
#include <stdexcept>

#include "msm2/state.h"
#include "msm2/state_ground_jump.h"

namespace msm2::state {
namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

bool Zero(float x) { return !(x < 0.0f || x > 0.0f); }  // ucomiss / jne: unordered counts as zero

// 0x12ded50 JumpData_SetDirection(data, &dir, &up): dir without its component along up, normalised unless every
// |component| <= 0.01.
Vec3 PlaneDirection(const Vec3& d, const Vec3& n) {
  const sf dot = (sf(d.x) * n.x + sf(d.y) * n.y) + sf(d.z) * n.z;
  const Vec3 p = {float(sf(d.x) - dot * n.x), float(sf(d.y) - dot * n.y), float(sf(d.z) - dot * n.z)};
  const sf e = F(0x3c23d70a);
  return fabs_bits(sf(p.x)) > e || fabs_bits(sf(p.y)) > e || fabs_bits(sf(p.z)) > e ? Norm(p) : p;
}

// 0x1248d40 with the subclass type id, the fields 0x1108c30 writes and the stance last.
MeleeData MakeMelee(uint32_t typeId, const WamAttack& q, const Vec3& dir, uint32_t sub, MeleeTransitionEnv& env) {
  MeleeData d{};
  TransitionDataInitBase(d.base);
  std::memcpy(d.base, &typeId, 4);
  d.base[4] = 0x3f;
  d.move = q.move;
  d.f33 = q.f80;
  d.dir = dir;
  d.subLocation = sub;
  d.stance = env.Stance();
  return d;
}

// The WAMHeroStateType_Air branch: HeroStateMeleeAir's data (0x1243f30 on JumpData_Ctor) with the mover's velocity,
// clamped to MaxInitialSpeedWithNoTarget and turned toward the move by KeepMomentumWithNoTarget when there is no target.
bool RequestAir(const WamMove& m, const WamAttack& q, const Vec3& dir, bool actor, bool flag, uint32_t sub,
                bool grounded, const MeleeTransitionGlobals& g, MeleeTransitionEnv& env) {
  const MeleeAirStateType* hst = env.AirStateType(m);
  if (!hst) throw std::logic_error("0x1108c30: the Air HeroStateType is not WAMHeroStateType_Air");
  MeleeAirData d;
  std::memset(&d, 0, sizeof d);
  FallData& j = reinterpret_cast<FallData&>(d);
  const bool interest = actor && env.TargetInterest(q.target);
  if (interest && grounded) return false;
  const FallData base = JumpDataBase(g.meleeAir);
  std::memcpy(&d, &base, 0x9c);
  j.size = 0xbb;
  d.dir = dir;
  d.move = q.move;
  d.targetHit = actor ? env.TargetOnGround(q.target) : 0;
  d.fa0 = q.f80;
  d.subLocation = sub;
  d.fb6 = flag && !env.ActionF1f2(m);
  const uint32_t stance = env.Stance();
  std::memcpy(d.stance, &stance, 4);
  j.dir = PlaneDirection(dir, {0.0f, 1.0f, 0.0f});

  const AirMotionMover& mover = env.Mover();
  const sf k = sf(0.0f) < sf(mover.dt) ? sf(1.0f) / mover.dt : sf(0.0f);
  sf vz = k * ((sf(mover.pos.z) - mover.prevPos.z) - mover.platDisp.z);
  sf vx = k * ((sf(mover.pos.x) - mover.prevPos.x) - mover.platDisp.x);
  sf vy = k * ((sf(mover.pos.y) - mover.prevPos.y) - mover.platDisp.y);
  const sf cap0 = hst->maxInitialSpeed;
  if (!actor && cap0 >= sf(0.0f)) {
    const sf m1 = fmax_sse(fmax_sse(fabs_bits(vz), fabs_bits(vy)), fabs_bits(vx));
    if (m1 > sf(0.0f)) {
      const sf s = sf(1.0f) / m1;
      const sf a = vz * s, b = vx * s, cc = vy * s;
      const sf len = sqrt_ss((cc * cc + b * b) + a * a);
      const sf inv = sf(1.0f) / len;
      if (len * m1 > cap0) {
        vx = (b * inv) * cap0;
        vy = (cc * inv) * cap0;
        vz = (a * inv) * cap0;
      }
    }
  }
  if (hst->keepMomentum && !actor) {
    const float* cfg = env.KeepConfig();
    const sf m2 = fmax_sse(fmax_sse(fabs_bits(vz), sf(0.0f)), fabs_bits(vx));
    const sf s2 = sf(1.0f) / m2;
    const sf bx = vx * s2, bz = vz * s2;
    const Vec3 n = Norm({float(vx), 0.0f, float(vz)});
    const sf dot = (sf(dir.y) * n.y + sf(dir.x) * n.x) + sf(dir.z) * n.z;
    sf r = Ramp(float(fmax_sse(dot, sf(0.0f))), 0.0f, float(F(0x3f75c28f)));
    const sf hl = sf(0.0f) < m2 ? sqrt_ss(bz * bz + bx * bx) * m2 : sf(0.0f);
    r = r * hl;
    const sf px = r * dir.x, py = sf(dir.y) * r, pz = sf(dir.z) * r;
    const sf m3 = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
    const sf s3 = sf(1.0f) / m3;
    const sf a3 = s3 * py, c3 = s3 * pz, b3 = s3 * px;
    const sf plen = sf(0.0f) < m3 ? sqrt_ss((a3 * a3 + b3 * b3) + c3 * c3) * m3 : sf(0.0f);
    const sf cap = cfg[2];
    if (cap >= sf(0.0f) && !(vy >= sf(0.0f))) vy = fmax_sse(-cap, vy);
    j.hspeed = float(plen);
    j.f40 = {float(vx - px), float(-py), float(vz - pz)};
    j.vy = float(vy);
    j.jumpGravity = cfg[1];
    j.gravity = cfg[0];
  } else {
    j.f40 = {float(vx), float(vy), float(vz)};
    j.vy = 0.0f;
    j.hspeed = 0.0f;
    j.gravity = 0.0f;
    j.jumpGravity = 0.0f;
  }
  SetJumpType(j, 0x39);
  j.flags |= 1;
  if (hst->rateScaleToSpeed) {
    j.f40 = {0.0f, 0.0f, 0.0f};
    d.rateScale = 1;
  }
  return env.RequestMeleeAir(d);
}

}  // namespace

bool TransitionMelee(const WamAttack* q, const MeleeTm& tm, uint32_t frame, uint32_t& tmB60,
                     const MeleeTransitionGlobals& g, MeleeTransitionEnv& env) {
  if (!q) return false;
  WamMove* m = env.Move(*q);
  const bool free = m && (m->f1b8 & 2);
  const bool bit15 = m && ((m->fd0 >> 15) & 1);
  if (!free && (((bit15 ? tm.f7c8 >> 2 : tm.f7c0 >> 3)) & 1)) return false;
  tmB60 = frame;
  if (env.Busy()) return false;
  if (!m) return false;
  if (!free && ((m->fd0 >> 10) & 1) && ((tm.f7c4 >> 22) & 1)) return false;
  Vec3 dir = m->dir;
  if (Zero(dir.x) && Zero(dir.y) && Zero(dir.z)) {
    dir = sf(F(0x3c23d70a)) >= sf(tm.stickMag) ? tm.facing : tm.stick;
    m->dir = dir;
  }
  const bool grounded = !(sf(0.0f) > sf(env.MoverF6dc()));
  env.SetUserF128(q->f08);
  uint32_t sub = 0;
  bool actor = false, flag = false;
  if (q->targetCount >= 1 && env.TargetActor(q->target)) {
    actor = true;
    if (env.WamTarget(q->target)) {
      flag = env.WamTargetFlag(q->target);
      uint32_t s;
      if (env.WamTargetSub(q->target, q->move, &s)) sub = s;
    }
  }

  switch (env.StateTypeHash(*m)) {
    case kWamStateThrowHeldBot: {
      if (!env.HasThrow()) return false;
      uint64_t bot;
      if (!env.HeldBot(&bot)) return false;
      ThrowHeldBotData d{};
      TransitionDataInitBase(d.base);
      std::memcpy(d.base, &g.throwHeldBot, 4);
      d.base[4] = 0x44;
      d.bot = bot;
      d.f3c = 0xed30b40a;
      d.move = q->move;
      std::memcpy(d.tm784, tm.f784, sizeof d.tm784);
      return env.RequestThrowHeldBot(d);
    }
    case kWamStateGroundPound: {
      GroundPoundData d{};
      TransitionDataInitBase(d.base);
      std::memcpy(d.base, &g.groundPound, 4);
      d.base[4] = 0x3b;
      d.move = q->move;
      d.stance = env.Stance();
      d.dir = dir;
      d.kind = 3;
      if ((tm.f7c4 >> 5) & 1) return false;
      if ((tm.f7c4 >> 21) & 1) return false;
      return env.RequestGroundPound(d);
    }
    case kWamStateSyncedToPerch:
      return env.RequestSyncedToPerch(MakeMelee(g.syncedToPerch, *q, dir, sub, env));
    case kWamStateVaultIntro:
      return env.VaultIntro(*q);
    case kWamStateSymbioteStrike:
      return env.SymbioteStrike(*q);
    case kWamStateWebLineFire:
      return env.WebLineFire(*q);
    case kWamStateJump:
      return env.JumpMelee(*q);
    case kWamStateTweakSync:
      return env.RequestTweakSync(MakeMelee(g.tweakSync, *q, dir, sub, env));
    case kWamStateAir:
      return RequestAir(*m, *q, dir, actor, flag, sub, grounded, g, env);
    case kWamStateIronWhiplash:
      return env.RequestIronWhiplash(MakeMelee(g.ironWhiplash, *q, dir, sub, env));
    case kWamStateIntoCollision: {
      uint32_t q18;
      std::memcpy(&q18, q->f18, 4);
      if (q18 == 0) return false;
      MeleeIntoCollisionData d{};
      d.melee = MakeMelee(g.intoCollision, *q, dir, sub, env);
      d.melee.base[4] = 0x67;
      std::memcpy(d.q18, q->f18, sizeof d.q18);
      std::memcpy(d.q64, q->f18 + (0x64 - 0x18), sizeof d.q64);
      return env.RequestIntoCollision(d);
    }
    case kWamStateWebStrikeIntro:
      return env.WebStrikeIntro(*q);
    case kWamStateGroundPoundLand: {
      GroundPoundLandData d{};
      TransitionDataInitBase(d.base);
      std::memcpy(d.base, &g.groundPoundLand, 4);
      d.base[4] = 0x30;
      d.move = q->move;
      d.f2c = 1;
      d.kind = 3;
      return env.RequestGroundPoundLand(d);
    }
    case kWamStatePivot:
      return env.Pivot(*q);
    case kWamStateUnsynced:
      return env.RequestUnsynced(MakeMelee(g.unsynced, *q, dir, sub, env));
    default:
      return env.RequestSynced(MakeMelee(g.synced, *q, dir, sub, env));
  }
}

bool TmMeleeAttack(uint32_t tm7c0, uint32_t frame, uint32_t& tmB60, uint32_t& tmB74, MeleeAttackEnv& env) {
  if ((tm7c0 >> 3) & 1) return false;
  tmB60 = frame;
  tmB74 = frame;
  if (env.Busy()) return false;
  WamAttack q;
  if (!env.Query(q)) return false;
  if (!env.Move(q)) return false;
  return env.Melee(q);
}

bool TmMeleeTarget(bool target, const TransitionWindow& w, float time, bool impact, uint8_t* out, MeleeTargetEnv& env) {
  float lock = 0.0f;
  const bool has = env.LockOn(&lock);
  const sf t = env.GraphTime();
  *out = 0;
  if (!has || t > sf(lock) || !target) return false;
  *out = 1;
  const sf lim = sf(time) >= sf(0.0f) && impact ? fmin_sse(sf(time) + F(0x3dcccccd), sf(w.combo)) : sf(w.start[0]);
  if (!(t >= lim)) return false;
  if (t >= sf(w.lockFrom) && !(t >= sf(w.lockTo))) return false;  // jb: below (or unordered) passes
  if (env.Attack()) return true;
  *out = 0;
  return false;
}

}  // namespace msm2::state

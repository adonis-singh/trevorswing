// HeroStateBeamIdleLocal::CheckTransitions 0x120a530 and its beam helpers.
#include <cmath>

#include "msm2/state_beam.h"
#include "msm2/wallcrawl_transitions.h"

namespace msm2::state {

bool BeamJumpDir(const BeamIdleLocal& L, const ledge::Entry& ref, Vec3* out) {
  if (0.05f > L.stickMag) return false;
  const float zero = 0.0f;
  float x = ref.tangent.x, y = 0.0f, z = ref.tangent.z;
  const float m = fmax_sse(fmax_sse(std::fabs(zero), std::fabs(z)), std::fabs(x));
  if (m > 0.0f) {
    const float s = 1.0f / m;
    y = s * zero, z = s * z, x = s * x;
    const float k = 1.0f / std::sqrt((y * y + x * x) + z * z);
    x = k * x, y = k * y, z = k * z;
  }
  const Vec3& S = L.stickDir;
  const float d = (y * S.y + x * S.x) + z * S.z;
  const Vec3 F = d >= 0.0f ? Vec3{x, y, z} : Vec3{-x, -y, -z};
  const float w = fmin_sse(fmax_sse(crt_acosf(std::fabs(d)) * 5.72957754f - 1.0f, 0.0f), 1.0f);
  *out = Norm(SlerpDir(F, S, w));
  return w < 0.99f;
}

bool BeamIdleCheckTransitions(BeamIdleLocal& L, const ledge::Entry& ref, BeamIdleCheckEnv& env) {
  bool ready = env.Ready();
  env.Inputs(L.actorBlock, &L.stickDir, &L.stickMag);
  env.RefreshSides();
  if (!ready) return false;
  if (env.HasCombat() && !env.CombatMode12() && !(double(env.TimeInState()) >= 0.35)) return false;
  if (env.Tm113b0d0() || env.Tm688()) return true;
  if (env.Q115dd50()) return false;
  if (env.Tm1c0() || env.Tm1f8() || env.Tm4c0() || env.Tm170(0.2f) || env.Tm260() || env.Tm278()) return true;

  const uint8_t f7e0 = env.ActorF2f7e0();
  const BeamIdleProc& P = env.Processor();
  const uint32_t charge = P.flags & 8;
  const bool animDone = env.Proc1209050();
  const int32_t mode = P.mode;
  uint32_t f3e0 = (charge | 1) << 3;
  if (f7e0 == 1) f3e0 |= 0x80;
  if (mode == 8 || mode == 7) f3e0 |= 0x10000;
  if (env.Tm3e0(f3e0)) return true;

  const bool along = mode >= 0 && mode <= 9 && ((0x212u >> mode) & 1);
  ledge::Entry next{};
  const bool hasNext = env.NextBeam(&next, 0.6f, along);
  const bool alongEnd = along && !hasNext;
  Vec3 dir;
  const bool hasDir = !alongEnd && env.JumpDir(&dir);
  const uint8_t type = charge ? 0x1c : 3;
  uint32_t flags = 0x104 | (charge ? 0 : 2);
  if (env.PlatformChanged()) flags |= 0x800;
  SwingJumpData jd;
  float scale;
  if (env.PathJumpScale(ref.t, &scale)) jd.f28 = __builtin_bit_cast(uint32_t, Sat(scale));
  if (env.GroundJump(type, flags, hasDir ? &dir : nullptr, jd, 0.2f)) {
    L.jumped = 1;
    return true;
  }
  if (env.Jump(0.2f) || env.Tm728() || env.Tm113b9a0((P.flags >> 3) & 1) || env.Tm650()) return true;
  if ((env.Processor().flags & 8) && env.PerchTarget() && env.Pressed(0x10e38fe, 0.2f) && env.Tm528()) return true;
  if (env.Q1219210()) return true;

  if (!(mode - 7u <= 1) && !alongEnd && !(1.0f >= L.f1c0) && env.DropEligible() && env.Fall()) {
    env.LockActions();
    return true;
  }
  const BeamWalkConfig cfg = env.Config();
  bool f93 = false, side = false;
  float walkoff = 0.0f;
  if (!alongEnd) {
    f93 = env.F93d70();
    if (!(0.05f >= L.stickMag) && !f93) {
      if (env.HasActorPerch() && env.SideInput(L.stickDir, cfg.sideWalkoffInputAngle)) side = true;
      if (hasNext && env.Move(cfg.inputMotionAngle, (charge | 4) >> 1, &next, 0)) return true;
      if (side) walkoff = float(env.Dt()) + L.walkoffTime;
    } else if (env.OtherResolves() && env.Move(cfg.inputMotionAngle, (charge | 0x20) >> 1, &P.other, 0x3311fa8)) {
      return true;
    }
    L.walkoffTime = walkoff;
    if (walkoff > cfg.sideWalkoffInputTime && !env.NoSideExit() &&
        env.Walkoff(L.stickDir, 0x17 + !(0.9f >= L.stickMag)))
      return true;
    if (!side && env.Q12045f0()) return true;
  }
  if (!side) {
    if (!alongEnd && env.Move(cfg.inputMotionAngle, f93 ? (charge >> 1) | 2 : charge >> 1, nullptr, 0)) return true;
      const bool noSideExit = env.NoSideExit();
      if (!(0.05f >= L.stickMag) && !noSideExit) {
      const float d = (ref.side.y * L.stickDir.y + ref.side.x * L.stickDir.x) + ref.side.z * L.stickDir.z;
      const float deg = crt_acosf(std::fabs(d)) * 57.2957764f;
      const bool taken = deg >= cfg.sideWalkoffInputAngle ? env.Q1204be0() : env.Tm340() || env.Tm318();
      if (taken) return true;
    }
  }
  return animDone && env.LocalVfa0();
}

namespace {

LedgeRequestHead RefHead(uint32_t typeId, uint8_t size, const ledge::Entry& ref, float t) {
  LedgeRequestHead h{};
  h.typeId = typeId;
  h.size = size;
  h.handle = ref.handle;
  h.extra = ref.extra;
  h.t = t;
  h.flag = ref.flag != 0;
  return h;
}

}  // namespace

bool TransitionPerch(bool force, const PerchTmInput& tm, const PerchTypeIds& ids, TransitionPerchEnv& env) {
  const PerchRecord* r = env.Selected();
  if (!r || r->type != 3) return false;
  if (!force && !(5.0f >= tm.vel.y)) return false;
  const uint8_t kind = r->kind;
  if ((uint8_t(kind - 1) & 0xfd) == 0 && !env.Pressed()) return false;
  const bool block = tm.f7c4 & 1, noDirect = (tm.f7c4 >> 1) & 1;
  if ((noDirect || kind != 2) && block) return false;
  const float dx = r->ref.point.x - tm.pos.x, dy = r->ref.point.y - tm.pos.y, dz = r->ref.point.z - tm.pos.z;
  if (!force && tm.vel.y * 0.1f > dy) return false;
  if (!(dy >= -2.5f)) return false;
  const bool component = env.HasPathComponent(r->ref.handle);
  const float speed = float(LenXZ_MaxXZ(tm.vel.x, tm.vel.z));
  if (speed > 18.0f || (!component && speed > 12.0f)) return false;
  const float horiz = float(LenXZ_MaxXZ(dx, dz));
  const float w = fmin_sse(fmax_sse((std::fabs(dy) - 0.5f) * 0.285714298f, 0.0f), 1.0f);
  if (horiz > (w + 1.0f) * 0.5f) return false;
  if (kind == 2 && !noDirect) {
    if (!(0.04f >= tm.stickMag)) {
      BeamMoveRequest d{};
      d.head = RefHead(ids.beamMove, 0x44, r->ref, r->ref.t);
      d.anim = 0x84f42a6a;
      d.f41 = 1;
      return env.Request(0xb237d90, d.head);
    }
    float t = r->ref.t;
    env.PathT(r->ref.handle, t, &t);
    BeamIdleRequest d{};
    d.head = RefHead(ids.beamIdle, 0x50, r->ref, t);
    d.anim = 0x84f42a6a;
    d.f4b = 1;
    return env.Request(0xb237840, d.head);
  }
  if (block) return false;
  PerchEnterRequest d{};
  d.head = RefHead(ids.perchEnter, 0x54, r->ref, r->ref.t);
  d.anim = (w + 1.0f) > horiz ? 0x1b4bdf1d : 0x3389e2c7;
  return env.Request(0xb24d180, d.head);
}

bool TransitionBeamIdle(uint64_t entity, float t, uint32_t anim, uint32_t flags, float f40, uint32_t typeId,
                        TransitionBeamIdleEnv& env) {
  if (!entity) return false;
  uint8_t mode;
  if (!env.PerchMode(entity, &mode)) return false;
  BeamIdleRequest d{};
  d.head.typeId = typeId;
  d.head.size = 0x50;
  d.head.handle = env.EntityHandle(entity);
  d.head.t = t;
  d.anim = anim;
  d.f40 = f40;
  d.f44 = (flags >> 2) & 1;
  d.f45 = (flags >> 6) & 1;
  d.f46 = (flags >> 1) & 1;
  d.charge = (flags & 0x9e) || mode == 4;
  d.f49 = (flags >> 5) & 1;
  d.f4a = flags & 1;
  d.f4b = 1;
  d.f4c = (flags >> 9) & 1;
  if ((flags >> 8) & 1) d.f4c = env.GraphFloat() > 0.99f;
  return env.Request(0xb237840, d.head);
}

namespace {

// 0x134e780: the jump off the perch enter. Early in the phase, with a shallow entry and the stick along the entry
// velocity, a held jump is a type 0x1e jump with its own SwingJumpData; otherwise the charge jump 0x1c.
bool PerchEnterJump(const PerchEnterLocal& L, PerchEnterCheckEnv& env) {
  const float phase = env.TimeInPhase();
  const Vec3 v = L.entryVel;
  const float pitch = Atan2(v.y, float(LenXZ_MaxXZ(v.x, v.z)));
  if (!(std::fabs(pitch) >= 0.52359879f) && !(phase - L.minPhaseTime >= 0.66f)) {
    const Vec3 stick = env.StickDir();
    const XZ n = NormXZ_MaxZ0X(v.x, v.z);
    const float along = float(n.z) * stick.z + float(n.x) * stick.x;
    if (along > 0.5f) {
      const float hold = fmin_sse(fmax_sse(env.TimeInState() - 0.05f, 0.0f), 0.75f);
      if (env.JumpGate(hold)) {
        SwingJumpData jd;
        jd.anim = 0x53a4e47;
        jd.f10 = 18.0f, jd.f14 = 8.75f, jd.gravity = 21.875f, jd.jumpGravity = 20.0f;
        if (env.GroundJump(0x1e, 5, &jd, 0.2f)) return true;
      }
    }
  }
  return env.GroundJump(0x1c, 0x104, nullptr, 0.2f);
}

}  // namespace

bool PerchEnterCheckTransitions(const PerchEnterLocal& L, const ledge::Entry& ref, PerchEnterCheckEnv& env) {
  const uint64_t proc = env.Processor();
  const bool phaseDone = env.PhaseDone();
  const bool ready = env.AtTarget(proc) || phaseDone;
  if (L.waitPhase) {
    const float wait = L.minPhaseTime;
    const bool waited = env.TimeInPhase() >= wait && wait >= 0.0f;
    if (!ready || (!phaseDone && !waited)) return false;
  } else if (!ready) {
    return false;
  }
  if (L.checkLedge && env.Tm4c0()) return true;
  if (env.Tm3e0() || env.Tm2f0() || PerchEnterJump(L, env)) return true;
  if (env.Jump(fmin_sse(env.TimeInState() + 0.2f, 0.75f))) return true;
  if (env.Tm1c0() || env.Tm1f8() || env.Tm170(0.2f) || env.Tm260()) return true;
  uint32_t flags = (L.waitPhase != 0) + 0x10;
  if (L.charge) flags |= 4;
  return env.BeamIdle(env.Resolve(ref.handle), ref.t, flags, 0.0f);
}

Vec3 PerchEnterTargetDir(const Mat4& actor, const Vec3& point, const Vec3& normal, const Vec3& f178, const Vec3& f188) {
  const Vec4& fwd = actor.r[2];
  const Vec4& pos = actor.r[3];
  const XZ f = NormXZ_MaxZ0X(fwd.x, fwd.z);
  Vec3 dir{float(f.x), 0.0f, float(f.z)};
  const sf dx = sf(point.x) - sf(pos.x), dz = sf(point.z) - sf(pos.z);
  if (LenXZ_MaxZX(dx, dz) > 0.3f) {
    const XZ d = NormXZ_MaxZ0X(dx, dz);
    dir = {float(d.x), 0.0f, float(d.z)};
  }
  if (!wallcrawl::Opposed(f178, {0.0f, 1.0f, 0.0f})) return dir;
  const sf nx = -sf(f188.x), ny = -sf(f188.y), nz = -sf(f188.z);
  const sf dot = (ny * sf(normal.y) + nx * sf(normal.x)) + nz * sf(normal.z);
  return Norm({float(nx - dot * sf(normal.x)), float(ny - dot * sf(normal.y)), float(nz - dot * sf(normal.z))});
}

bool PerchEnterAtTarget(const Mat4& actor, const Vec3& point, const Vec3& dir) {
  const Vec4& pos = actor.r[3];
  const sf x = sf(pos.x) - sf(point.x), y = sf(pos.y) - sf(point.y), z = sf(pos.z) - sf(point.z);
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  const sf s = sf(1.0f) / m;
  const sf xs = x * s, ys = y * s, zs = z * s;
  const float angle = AngleBetween(dir, {actor.r[2].x, actor.r[2].y, actor.r[2].z});
  const sf len = sqrt_ss((xs * xs + ys * ys) + zs * zs) * m;
  const sf dist = sf(0.0f) < m ? len : sf(0.0f);
  return !(dist >= 0.01f) && !(angle >= 0.017453292f);
}

}  // namespace msm2::state

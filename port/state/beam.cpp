// HeroStateBeamIdleLocal::CheckTransitions 0x120a530 and its beam helpers.
#include <cmath>
#include <cstring>

#include "msm2/camera.h"
#include "msm2/state_beam.h"
#include "msm2/wallcrawl_transitions.h"

namespace msm2::state {

void BeamRefreshSides(BeamBaseLocal& L, const ledge::Entry& ref, float finderAhead, float finderBehind,
                      launch::SnapWorld& w) {
  L.finderAhead = finderAhead;
  L.finderBehind = finderBehind;
  const float maxAngle = FloatFromBits(0x3fdf66f3);
  const Vec3 T = ref.tangent, back{-T.x, -T.y, -T.z};
  launch::AvailableLength(ref, 0, 0x80, 5.0f, true, &L.ahead, &T, maxAngle, nullptr, false, w);
  launch::AvailableLength(ref, 1, 0x80, 5.0f, true, &L.behind, &back, maxAngle, nullptr, false, w);
  float fwd[3];
  std::memcpy(fwd, L.actorBlock + 0x20, sizeof fwd);
  L.along = sf(0.0f) < (sf(T.y) * fwd[1] + sf(T.x) * fwd[0]) + sf(T.z) * fwd[2];
}

bool BeamJumpDir(const BeamBaseLocal& L, const ledge::Entry& ref, Vec3* out) {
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

Vec3 BeamUnturn(const Vec3& tangent, const Quat& q) {
  const sf nx = -q.x, ny = -q.y, nz = -q.z, w = q.w;
  const sf k = sf(1.0f) / ((ny * ny + nx * nx) + (nz * nz + w * w));
  return Rotate(tangent, {float(nx * k), float(ny * k), float(nz * k), float(k * w)});
}

void BeamIdleHandPoses(BeamIdleProc& p, BeamIdleHandEnv& env) {
  if (!(p.flags & 0x20) || !(p.flags & 8) || (p.flags & 0x80) || env.Macro100()) return;
  const Mat4 a = env.Actor();
  if (env.Ready(p.f168)) p.flags = uint8_t((p.flags & ~0x20) | (env.Hit(p.f168) ? 0x20 : 0));
  if (!(p.flags & 0x20)) return;
  const Vec4 &f = a.r[2], &pos = a.r[3];
  const sf x = sf(f.x) * 0.15f + pos.x, y = sf(pos.y) + sf(f.y) * 0.15f, z = sf(pos.z) + sf(f.z) * 0.15f;
  p.f168 = env.Ray({float(x), float(y + 0.1f), float(z)}, {float(x), float(y - 0.1f), float(z)});
}

void BeamIdleMotion(BeamIdleProc& p, const ledge::Entry& ref, float dt, BeamIdleMotionEnv& env) {
  const Vec3 shift = env.PlatformMotion(ref.handle, ref.point);
  const sf Px = sf(ref.point.x) - shift.x, Py = sf(ref.point.y) - shift.y, Pz = sf(ref.point.z) - shift.z;
  Vec3 D = ref.tangent;
  Quat q;
  if (env.PlatformTurn(ref.handle, ref.point, &q)) D = BeamUnturn(ref.tangent, q);
  const Mat4 a = env.Actor();
  const Vec4 &f = a.r[2], &pos = a.r[3];
  const sf dx = Px - pos.x, dy = Py - pos.y, dz = Pz - pos.z;
  Vec3 facing{f.x, f.y, f.z};
  if (!(p.flags & 8)) {
    const sf s = sf(0.0f) <= (sf(f.x) * D.x + sf(f.y) * D.y) + sf(f.z) * D.z ? sf(1.0f) : sf(-1.0f);
    facing = {float(s * D.x), float(s * D.y), float(s * D.z)};
  }
  const sf ax = fabs_bits(dx), ay = fabs_bits(dy), az = fabs_bits(dz);
  sf nx = dx, nz = dz;
  const sf m1 = fmax_sse(fmax_sse(az, sf(0.0f)), ax);
  if (m1 > sf(0.0f)) {
    const sf inv = sf(1.0f) / m1;
    const sf zs = inv * dz, xs = inv * dx;
    const sf r = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
    nx = r * xs, nz = r * zs;
  }
  const sf m2 = fmax_sse(az, ax);
  const sf inv2 = sf(1.0f) / m2;
  const sf a2 = inv2 * dz, b2 = inv2 * dx;
  const sf horiz = sf(0.0f) < m2 ? sqrt_ss(a2 * a2 + b2 * b2) * m2 : sf(0.0f);
  const sf step = sf(dt) * sf(4.0f);
  sf mx, my, mz;
  if (p.flags & 4) {
    mx = nx * horiz, mz = nz * horiz, my = dy;
  } else {
    const sf h = fmin_sse(step, horiz);
    mx = nx * h, mz = h * nz;
    const sf v = fmin_sse(ay, step);
    my = sf(0.0f) <= dy ? v : -v;
    if (!(dy >= sf(0.0f))) {
      const sf g = fmin_sse(sf(p.fallSpeed) - sf(dt) * sf(30.0f), sf(-4.0f));
      my = fmax_sse(g * dt, dy);
      p.fallSpeed = float(my / dt);
    }
  }
  const sf m3 = fmax_sse(fmax_sse(ay, az), ax);
  const sf inv3 = sf(1.0f) / m3;
  const sf xs = inv3 * dx, ys = inv3 * dy, zs = inv3 * dz;
  const sf dist = sf(0.0f) < m3 ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m3 : sf(0.0f);
  Vec3 disp{0.0f, 0.0f, 0.0f};
  if (!(sf(p.holdDist) > dist)) {
    disp = {float(mx), float(my), float(mz)};
    p.holdDist = 0.0f;
  }
  env.HeroMove(disp, facing);
  p.flags &= ~4;
}

bool BeamIdleCheckTransitions(BeamIdleLocal& L, const ledge::Entry& ref, BeamIdleCheckEnv& env) {
  bool ready = env.Ready();
  env.Inputs(L.b.actorBlock, &L.b.stickDir, &L.b.stickMag);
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
  if (env.Jump(0.2f) || env.Tm728() || env.Tm113b9a0(0, (P.flags >> 3) & 1) || env.Tm650()) return true;
  if ((env.Processor().flags & 8) && env.PerchTarget() && env.Pressed(0x10e38fe, 0.2f) && env.Tm528()) return true;
  if (env.Q1219210()) return true;

  if (!(mode - 7u <= 1) && !alongEnd && !(1.0f >= L.b.shortTime) && env.DropEligible() && env.Fall()) {
    env.LockActions();
    return true;
  }
  const BeamWalkConfig cfg = env.Config();
  bool f93 = false, side = false;
  float walkoff = 0.0f;
  if (!alongEnd) {
    f93 = env.F93d70();
    if (!(0.05f >= L.b.stickMag) && !f93) {
      if (env.HasActorPerch() && env.SideInput(L.b.stickDir, cfg.sideWalkoffInputAngle)) side = true;
      if (hasNext && env.Move(cfg.inputMotionAngle, (charge | 4) >> 1, &next, 0)) return true;
      if (side) walkoff = float(env.Dt()) + L.walkoffTime;
    } else if (env.OtherResolves() && env.Move(cfg.inputMotionAngle, (charge | 0x20) >> 1, &P.other, 0x3311fa8)) {
      return true;
    }
    L.walkoffTime = walkoff;
    if (walkoff > cfg.sideWalkoffInputTime && !env.NoSideExit() &&
        env.Walkoff(L.b.stickDir, 0x17 + !(0.9f >= L.b.stickMag)))
      return true;
    if (!side && env.Q12045f0()) return true;
  }
  if (!side) {
    if (!alongEnd && env.Move(cfg.inputMotionAngle, f93 ? (charge >> 1) | 2 : charge >> 1, nullptr, 0)) return true;
      const bool noSideExit = env.NoSideExit();
      if (!(0.05f >= L.b.stickMag) && !noSideExit) {
      const float d = (ref.side.y * L.b.stickDir.y + ref.side.x * L.b.stickDir.x) + ref.side.z * L.b.stickDir.z;
      const float deg = crt_acosf(std::fabs(d)) * 57.2957764f;
      const bool taken = deg >= cfg.sideWalkoffInputAngle ? env.Q1204be0() : env.Tm340() || env.Tm318();
      if (taken) return true;
    }
  }
  return animDone && env.LocalVfa0();
}

void BeamCollisionIssue(BeamCollision& c, const BeamWalkConfig& cfg, BeamCollisionEnv& env) {
  const float r = cfg.sideWalkoffTestRadius, down = cfg.sideWalkoffDropDistance + 4.0f;
  const float lift = r + 0.35f;
  const float left = fmax_sse(cfg.sideWalkoffTestLeft - (r + r), 0.05f);
  const Vec3 P = c.point, S = c.side;
  const float y = lift + P.y;
  Vec3 a{S.x * r + P.x, S.y * r + y, P.z + S.z * r};
  const float out = left + r;
  Vec3 b{S.x * out + P.x, S.y * out + y, S.z * out + P.z};
  env.Sweep(0, a, b, r);
  env.Sweep(1, b, {b.x, b.y - down, b.z}, r);
  a = {P.x - S.x * r, y - S.y * r, P.z - S.z * r};
  b = {a.x - S.x * left, a.y - S.y * left, a.z - S.z * left};
  env.Sweep(2, a, b, r);
  env.Sweep(3, b, {b.x, b.y - down, b.z}, r);
  c.pending = 1;
}

void BeamCollisionResults(BeamCollision& c, const BeamWalkConfig& cfg, BeamCollisionEnv& env) {
  if (!c.pending) return;
  c.clear[0] = c.clear[1] = 0;
  c.pending = 0;
  c.valid = 1;
  const float drop = cfg.sideWalkoffDropDistance;
  for (int s = 0; s < 2; s++) {
    BeamSideHit outHit, downHit;
    const bool blocked = env.Result(2 * s, &outHit);
    const bool ground = env.Result(2 * s + 1, &downHit);
    if (blocked || !ground) continue;
    const float d = c.point.y - downHit.y;
    if (-0.275f < d && !(d >= drop) && ((downHit.flags >> 2) & 1)) c.clear[s] = 1;
  }
}

bool BeamSideInput(const BeamCollision& c, const Vec3& stick, float angle) {
  if (!c.valid) return false;
  const float d = (c.side.y * stick.y + stick.x * c.side.x) + c.side.z * stick.z;
  if (!(!(d > 0.0f) ? c.clear[1] : c.clear[0])) return false;
  return !(crt_acosf(std::fabs(d)) * 57.2957764f > angle);
}

bool BeamWalkoff(const Vec3& stick, uint32_t type, BeamWalkoffEnv& env) {
  if ((env.TmF7c0() >> 4) & 1) return false;
  BeamRunRequest q;
  q.type = type == 0x17 ? 0x17 : 0x18;
  q.speed = q.type == 0x17 ? 0.5f : 0.4f;
  q.dir = stick;
  Mat3 m;
  if (env.PlatformRotation(&m)) {
    const float x = stick.x, y = stick.y, z = stick.z;
    q.dir = {(y * m.r[0].y + x * m.r[0].x) + z * m.r[0].z, (y * m.r[1].y + x * m.r[1].x) + z * m.r[1].z,
             (y * m.r[2].y + x * m.r[2].x) + z * m.r[2].z};
  }
  if (!env.RequestRun(q)) return false;
  env.SkipPerched(1.25f);
  env.AddLock(0x21, 2, q.speed);
  return true;
}

bool BeamSideExit(const BeamBaseLocal& L, const TransitionManager& tm, BeamSideExitEnv& env) {
  if (0.02f >= tm.f7d4 || !env.StickGate(tm.stick)) return false;  // .data 0x99c1820
  if (!((tm.f802 >> 6) & 1) || env.NoSideExit()) return false;
  float f[3];
  std::memcpy(f, L.actorBlock + 0x20, sizeof f);
  const Vec3& S = L.stickDir;
  const sf d = (sf(S.y) * f[1] + sf(S.x) * f[0]) + sf(S.z) * f[2];
  if (!(d >= sf(0.8f))) return false;
  const float side = L.along ? L.ahead : L.behind;
  if (side > 1.5f) return false;
  return env.GroundFreeRun();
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

bool BeamStickAlong(const BeamBaseLocal& L, const ledge::Entry& ref, float angle, float minMag, bool neg) {
  if (minMag > L.stickMag) return false;
  const float x = neg ? -ref.tangent.x : ref.tangent.x, z = neg ? -ref.tangent.z : ref.tangent.z;
  Vec3 d{x, 0.0f, z};
  const float m = fmax_sse(fmax_sse(0.0f, std::fabs(z)), std::fabs(x));
  if (m > 0.0f) {
    const float s = 1.0f / m;
    const float xs = s * x, ys = s * 0.0f, zs = s * z;
    const float k = 1.0f / std::sqrt((ys * ys + xs * xs) + zs * zs);
    d = {k * xs, k * ys, k * zs};
  }
  return angle > AngleBetween(d, L.stickDir) * 57.2957764f;
}

bool BeamMove(const BeamBaseLocal& L, uint32_t tmF7c4, float tmStickMag, float angle, uint32_t mode,
              const ledge::Entry* ref, uint32_t hash, uint32_t typeId, BeamMoveEnv& env) {
  if ((tmF7c4 >> 1) & 1) return false;
  const ledge::Entry& cur = *reinterpret_cast<const ledge::Entry*>(L.ref);
  const float side = 0.25f + 0.005f;  // .data 0x99c18fc (0.25)
  const bool along = (BeamStickAlong(L, cur, angle, 0.2f, false) && !(side >= L.finderAhead)) ||
                     (BeamStickAlong(L, cur, angle, 0.2f, true) && !(side >= L.finderBehind));
  if (!(mode & 0x18)) {
    if (!along && !((mode >> 1) & 1)) return false;
    if (0.02f >= tmStickMag || !env.EnvironmentAllows()) return false;  // .data 0x99c1820
  }
  const ledge::Entry& to = ref ? *ref : cur;
  BeamMoveRequest d{};
  d.head = RefHead(typeId, 0x44, to, to.t);
  d.anim = hash;
  d.f40 = mode & 1;
  d.f41 = !along;
  d.f42 = (mode >> 2) & 1;
  d.f43 = (mode >> 3) & 1;
  return env.Request(env.DynamicSpline(to.handle) ? 0xb2380e0 : 0xb237d90, d.head);
}

bool TransitionPerch(bool force, const PerchTmInput& tm, const PerchTypeIds& ids, TransitionPerchEnv& env) {
  const launch::PerchRecord* r = env.Selected();
  if (!r || r->Type != 3) return false;
  if (!force && !(5.0f >= tm.vel.y)) return false;
  const uint8_t kind = r->Kind;
  const ledge::Entry ref = zip::LoadEntry(*r);
  if ((uint8_t(kind - 1) & 0xfd) == 0 && !env.Pressed()) return false;
  const bool block = tm.f7c4 & 1, noDirect = (tm.f7c4 >> 1) & 1;
  if ((noDirect || kind != 2) && block) return false;
  const float dx = ref.point.x - tm.pos.x, dy = ref.point.y - tm.pos.y, dz = ref.point.z - tm.pos.z;
  if (!force && tm.vel.y * 0.1f > dy) return false;
  if (!(dy >= -2.5f)) return false;
  const bool component = env.HasPathComponent(ref.handle);
  const float speed = float(LenXZ_MaxXZ(tm.vel.x, tm.vel.z));
  if (speed > 18.0f || (!component && speed > 12.0f)) return false;
  const float horiz = float(LenXZ_MaxXZ(dx, dz));
  const float w = fmin_sse(fmax_sse((std::fabs(dy) - 0.5f) * 0.285714298f, 0.0f), 1.0f);
  if (horiz > (w + 1.0f) * 0.5f) return false;
  if (kind == 2 && !noDirect) {
    if (!(0.04f >= tm.stickMag)) {
      BeamMoveRequest d{};
      d.head = RefHead(ids.beamMove, 0x44, ref, ref.t);
      d.anim = 0x84f42a6a;
      d.f41 = 1;
      return env.Request(0xb237d90, d.head);
    }
    float t = ref.t;
    env.PathT(ref.handle, t, &t);
    BeamIdleRequest d{};
    d.head = RefHead(ids.beamIdle, 0x50, ref, t);
    d.anim = 0x84f42a6a;
    d.f4b = 1;
    return env.Request(0xb237840, d.head);
  }
  if (block) return false;
  PerchEnterRequest d{};
  d.head = RefHead(ids.perchEnter, 0x54, ref, ref.t);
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
  const Vec3 v = L.entryDir;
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

namespace {
float EventOr1e30(float t) { return t < 0.0f ? 1e30f : t; }
}  // namespace

void BeamIdleRequestClip(BeamIdleProc& p, bool syncVar, BeamIdleEnterEnv& env) {
  env.GraphReset();
  const float rate = (p.flags & 4) ? 0.0f : 1.0f;
  env.SetGraphBool(0x65df552d, env.ActorF2f7e0());
  if (syncVar) {
    const float cur = env.GraphFloat(0x67421fec);
    const float want = (p.flags & 0x20) ? 0.0f : 1.0f;
    p.flags = uint8_t((((p.flags << 1) ^ p.flags) & 0x40) ^ p.flags);
    if (cur < want || cur > want) env.SetGraphFloat(0x67421fec, want);
  }
  if (!env.HasCombat() && !env.Q115dd50()) {
    env.SetGraphFloat(0x9de5bef1, 0.5f);
    env.SetGraphFloat(0xb9381d66, 0.5f);
    env.SetGraphFloat(0x18f48f09, 0.5f);
    env.SetGraphFloat(0x2be47be1, 0.5f);
  }
  const uint64_t inst = env.RequestClip(p.anim, rate);
  if (!inst) return;
  env.InstanceFlag(inst, 0xe2e03384, true);
  env.InstanceVar(inst, 0x65df552d, true);
  env.InstanceVar(inst, 0x67421fec, true);
  p.animClass = p.anim;
  p.eventA = EventOr1e30(env.EventTime(inst, 0x372bbe14));
  p.eventEnd = EventOr1e30(env.EventTime(inst, 0x3bff28c9));
}

void BeamIdleOnEnter(BeamIdleProc& p, const BeamIdleRequest& q, BeamIdleEnterEnv& env) {
  env.BaseEnter();
  uint8_t f = p.flags;
  f = uint8_t((f & ~4) | (q.f45 ? 4 : 0));
  f = uint8_t((f & ~8) | (q.charge ? 8 : 0));
  f = uint8_t((f & ~0x10) | (q.f49 ? 0x10 : 0));
  const bool direct = q.f4a && !(f & 4) && (f & 8);
  f = uint8_t((f & ~2) | 1);
  p.anim = q.anim;
  p.holdDist = q.f40;
  p.animClass = 0;
  p.f18c = 5.0f;
  p.fidgetTimer = p.eventA = p.eventEnd = 1e30f;
  uint8_t top;
  if (q.f4c && !q.f4d) {
    f = uint8_t((f & ~0x20) | 0x40);
    top = 0;
  } else {
    f |= 0x60;
    top = q.f4d ? 0x80 : 0;
  }
  p.flags = uint8_t((f & 0x7f) | top);
  p.f168 = 0xffff;
  env.ProcFlags(0x41);
  if (p.flags & 8) env.HeroPerch();
  const uint64_t inst = env.LayerInstance();
  if (inst) {
    env.InstanceFlag(inst, 0xe2e03384, true);
    p.animClass = env.InstanceClass(inst);
  }
  env.GraphPair(0xe2e03384, 0x93ecf2a);
  if (p.flags & 8) {
    if (direct || p.anim != 0) {
      env.SetPhase(4);
    } else if (p.flags & 0x10) {
      env.SetPhase(3);
      p.anim = 0x99e042eb;
    } else {
      env.SetPhase(2);
      p.anim = 0x90f34330;
    }
  } else if (p.anim == 0 && !direct) {
    env.SetPhase(0);
    p.anim = 0xf0d04aa7;
  } else {
    env.SetPhase(1);
  }
  if (p.anim != 0) {
    BeamIdleRequestClip(p, true, env);
  } else {
    env.ActorF32780();
    env.SetGraphFloat(0x67421fec, (p.flags & 0x20) ? 0.0f : 1.0f);
    p.flags = uint8_t((((p.flags << 1) ^ p.flags) & 0x40) ^ p.flags);
    p.eventA = EventOr1e30(env.EventTime(inst, 0x372bbe14));
    p.eventEnd = EventOr1e30(env.EventTime(inst, 0x3bff28c9));
  }
  if (!(p.flags & 8) && 0.03f > p.holdDist) env.FootIk();
  env.MoverFlags(4u | (q.f44 ? 1u << 26 : 0u));
  env.Fbb0a0((p.flags & 8) ? 0xcebd9429 : 0xa037459e);
  env.Q115ca20(3);
  env.Q115cbb0(1);
  const float vy = env.MoverVelocity().y;
  p.fallSpeed = vy < 0.0f ? vy : 0.0f;
  env.CameraHint((p.flags & 8) ? 0x88e8e8ed : 0x78d96fd9);
  p.mode = -1;
  uint8_t mode;
  if (q.charge && env.PerchTargetMode(&mode)) p.mode = mode;
  if (uint32_t(p.mode - 7) <= 1) env.ClearCrawlFlag();
  if (p.mode == 8)
    env.GraphPair(0x4548da6, 0xc5de725a);
  else if (p.mode == 7)
    env.GraphPair(0x4548da6, 0xa3460509);
}

bool BeamIdleIntroDone(const BeamIdleProc& p, BeamIdlePhaseEnv& env) {
  const uint8_t phase = p.phase[0];
  if (phase != 1 && phase != 4) return true;
  env.PhaseDone();
  const float t = env.TimeInPhase();
  return t >= p.eventA || t >= p.eventEnd;
}

void BeamIdleOnExit(const BeamIdleProc& p, bool toPointLaunch, BeamIdleExitEnv& env) {
  env.BaseExit();
  env.MoverClear(4);
  env.CameraHint(0);
  if (p.flags & 8) env.MacroClear(0x80000);
  env.SetCrawlFlag();
  env.Q115b440();
  if (!toPointLaunch) env.GraphPair(0x4548da6, 0xfe3ea8d6);
}

void BeamIdleAnimUpdate(BeamIdleProc& p, float dt, BeamIdleUpdateEnv& env) {
  const uint32_t kStance = 0xc8a42f82, kStanceCharge = 0x6ef065cd, kLoop = 0x90f34330, kAlert = 0xee09575;
  const uint32_t kFidget = 0xfdaae112;
  if (p.phase[0] != 6 && env.HasCombat() && env.GraphInstance(0x8fb2406f)) {
    const uint32_t stance = (p.flags & 8) ? kStanceCharge : kStance;
    if (!env.GraphInstance(stance)) {
      env.GraphRequest(stance);
      env.SetAnimRate(0.0f);
      env.SetPhase(6);
    }
  }
  switch (int8_t(p.phase[0])) {
    case 1:
      if (!env.PhaseDone()) return;
      p.anim = 0xf0d04aa7;
      BeamIdleRequestClip(p, false, env);
      env.SetPhase(0);
      return;
    case 2: {
      const uint8_t entered = p.phase[2];
      p.phase[2] = entered & 0xfe;
      if (entered & 1) p.fidgetTimer = env.Random(5.0f, 8.0f);
      if (!(p.flags & 0x20) && (p.flags & 0x40)) {
        p.anim = kAlert;
        BeamIdleRequestClip(p, true, env);
        env.SetPhase(4);
      }
      if (!(p.flags & 1)) return;
      const float left = p.fidgetTimer;
      if (left > dt || !(dt >= 0.0f)) {
        p.fidgetTimer = left - dt;
        return;
      }
      p.fidgetTimer = 0.0f;
      if (!(p.flags & 2) && !env.CameraBusy() && !env.Q0a8e4d0()) {
        const uint64_t inst = env.RequestClip(kFidget, -1.0f);
        p.flags = uint8_t((p.flags & ~1) | (inst != 0));
        if (inst) {
          env.InstanceFlag(inst, 0x5398d53b, true);
          env.Fidget(kFidget);
          env.SetPhase(5);
          return;
        }
      }
      p.fidgetTimer = env.Random(5.0f, 8.0f);
      return;
    }
    case 3:
      if (!(env.PhaseClock() > 3.0f)) return;
      p.flags &= ~0x10;
      p.anim = 0x578c9dae;
      BeamIdleRequestClip(p, true, env);
      env.SetPhase(4);
      return;
    case 4: {
      const bool done = env.PhaseDone();
      const float t = env.TimeInPhase();
      if (!done && !(t > p.eventA)) return;
      const uint8_t f = p.flags;
      if (!(f & 0x20) && (f & 0x40) && !(f & 0x10)) {
        p.anim = kAlert;
        BeamIdleRequestClip(p, true, env);
        env.SetPhase(4);
        return;
      }
      if (!done) return;
      p.anim = (f & 0x10) ? 0x99e042eb : kLoop;
      BeamIdleRequestClip(p, false, env);
      env.SetPhase(uint8_t(((p.flags & 0x10) | 0x20) >> 4));
      return;
    }
    case 5:
      if (!env.PhaseDone()) return;
      p.anim = kLoop;
      BeamIdleRequestClip(p, false, env);
      env.SetPhase(2);
      return;
    case 6: {
      if (env.HasCombat()) return;
      const uint64_t inst = env.GraphInstance(0x8fb2406f);
      if (inst && !((env.InstanceWord(inst) >> 21) & 1)) return;
      const bool charge = p.flags & 8;
      p.flags &= ~0x10;
      p.anim = charge ? kStanceCharge : kStance;
      BeamIdleRequestClip(p, false, env);
      env.SetPhase((p.flags & 8) ? 4 : 1);
      return;
    }
    default:
      return;
  }
}

void BeamChargeJumpOnEnter(BeamIdleProc& p, const BeamIdleRequest& q, BeamIdleEnterEnv& env) {
  BeamIdleOnEnter(p, q, env);
  p.flags &= ~1;
}

void BeamChargeJumpUpdate(BeamIdleProc& p, BeamIdleUpdateEnv& env) {
  const int8_t phase = int8_t(p.phase[0]);
  if (phase != 1 && phase != 4) return;
  const bool done = env.PhaseDone();
  const float t = env.TimeInPhase();
  if (!done && !(t > p.eventA)) return;
  p.anim = 0xbe7e406b;
  BeamIdleRequestClip(p, false, env);
  env.SetPhase(2);
}

bool BeamChargeJumpCheckTransitions(BeamIdleLocal& L, const ledge::Entry& ref, BeamChargeJumpCheckEnv& env) {
  if (BeamIdleCheckTransitions(L, ref, env)) return true;
  float charge;
  if (!env.TrackerCharge(&charge) || !(0.0f >= charge)) return false;
  return env.BeamIdle(ref.handle, ref.t, 0x597a6fc5, 0x210, 0.1f);
}

void PerchPathFrame(uint64_t handle, float t, const Vec3& fwd, Vec3* point, Vec3* dir, Vec3* tangent, PerchPathEnv& env) {
  *point = {0.0f, 0.0f, 0.0f};
  *dir = fwd;
  uint8_t mode;
  const ledge::CurveXform* x = env.Path(handle, &mode);
  if (!x) return;
  const Mat4& M = x->m;
  const Vec3 v = ledge::Eval(x->curve, t);
  *point = {float((sf(v.y) * M.r[1].x + sf(v.x) * M.r[0].x) + (sf(v.z) * M.r[2].x + M.r[3].x)),
            float((sf(v.y) * M.r[1].y + sf(v.x) * M.r[0].y) + (sf(v.z) * M.r[2].y + M.r[3].y)),
            float((sf(v.y) * M.r[1].z + sf(v.x) * M.r[0].z) + (sf(v.z) * M.r[2].z + M.r[3].z))};
  const Vec3 u = ledge::Tangent(x->curve, t);
  const sf tx = (sf(u.x) * M.r[0].x + sf(u.y) * M.r[1].x) + sf(u.z) * M.r[2].x;
  const sf ty = (sf(u.y) * M.r[1].y + sf(u.x) * M.r[0].y) + sf(u.z) * M.r[2].y;
  const sf tz = (sf(u.y) * M.r[1].z + sf(u.x) * M.r[0].z) + sf(u.z) * M.r[2].z;
  *tangent = {float(tx), float(ty), float(tz)};
  if (mode == 2) {
    sf x1 = tx, z1 = tz;
    const sf m1 = fmax_sse(fmax_sse(fabs_bits(tz), sf(0.0f)), fabs_bits(tx));
    if (m1 > sf(0.0f)) {
      const sf s = sf(1.0f) / m1;
      const sf zs = tz * s, xs = tx * s;
      const sf k = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
      x1 = k * xs, z1 = k * zs;
    }
    sf a = -x1, b = z1;
    const sf m2 = fmax_sse(fmax_sse(fabs_bits(a), sf(0.0f)), fabs_bits(b));
    if (m2 > sf(0.0f)) {
      const sf s = sf(1.0f) / m2;
      const sf as = a * s, bs = s * b;
      const sf k = sf(1.0f) / sqrt_ss(as * as + bs * bs);
      b = k * bs, a = k * as;
    }
    *dir = {float(b), 0.0f, float(a)};
    if (!((sf(dir->y) * fwd.y + sf(dir->x) * fwd.x) + sf(dir->z) * fwd.z >= sf(0.0f)))
      *dir = {-dir->x, -dir->y, -dir->z};
  }
  if (env.Custom(handle)) env.Adjust(handle, point, dir);
}

void PerchPathPoint(const Mat4& actor, uint64_t handle, float t, Vec3* point, Vec3* tangent, const Vec3* fwd,
                    bool platform, PerchPathEnv& env) {
  const Vec3 f = fwd ? *fwd : Vec3{actor.r[2].x, actor.r[2].y, actor.r[2].z};
  Vec3 dir;
  PerchPathFrame(handle, t, f, point, &dir, tangent, env);
  if (!platform) return;
  const Vec3 m = env.PlatformMotion(handle, *point);
  *point = {float(sf(point->x) - m.x), float(sf(point->y) - m.y), float(sf(point->z) - m.z)};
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

namespace {
Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }
float Sign(float x) { return 0.0f <= x ? 1.0f : -1.0f; }
}  // namespace

bool PerchEnterSetup(PerchEnterProc& p, uint32_t anim, PerchEnterEnv& env) {
  float length;
  if (!anim || !env.ProbeClip(anim, &length)) return false;
  const float end = env.EventTime(0xfaac5e2);
  p.duration = end >= 0.0f ? end : length;
  const float f1cc = env.EventTime(0x3bff28c9);
  p.f1cc = f1cc < 0.0f ? 1e30f : f1cc;
  p.vel = env.MoverVelocity();
  const Mat4 M = env.Actor();
  Vec3 point, normal;
  env.PathPoint(&point, &normal);
  const sf dx = sf(point.x) - sf(M.r[3].x), dy = sf(point.y) - sf(M.r[3].y), dz = sf(point.z) - sf(M.r[3].z);
  const sf ax = fabs_bits(dx), az = fabs_bits(dz);
  const sf m = fmax_sse(ax, fmax_sse(fabs_bits(dy), az));
  sf nx = dx, ny = dy, nz = dz;
  if (m > 0.0f) {
    const sf s = sf(1.0f) / m;
    const sf x = s * dx, y = s * dy, z = s * dz;
    const sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    nx = k * x, ny = k * y, nz = k * z;
  }
  const sf hm = fmax_sse(ax, fmax_sse(az, sf(0.0f)));
  sf hx = dx, hz = dz;
  if (hm > 0.0f) {
    const sf s = sf(1.0f) / hm;
    const sf x = dx * s, z = dz * s;
    const sf k = sf(1.0f) / sqrt_ss(z * z + x * x);
    hx = k * x, hz = k * z;
  }
  const sf vx = p.vel.x, vy0 = p.vel.y, vz = p.vel.z, T = p.duration;
  const sf s = sf(1.0f) / m;
  const sf dist = sf(0.0f) < m ? sqrt_ss(((dy * s) * (dy * s) + (dx * s) * (dx * s)) + (dz * s) * (dz * s)) * m : sf(0.0f);
  const sf along = (ny * vy0 + vx * nx) + vz * nz;
  const sf tt = fmin_sse(fmax_sse(dist / fmax_sse(along, sf(30.0f)), T * sf(0.5f)), T * sf(3.0f));
  const sf hs = sf(1.0f) / hm;
  const sf hdist = sf(0.0f) < hm ? sqrt_ss((dz * hs) * (dz * hs) + (dx * hs) * (dx * hs)) * hm : sf(0.0f);
  const sf inv = sf(1.0f) / tt;
  const sf avg = hdist * inv;
  const sf h0 = fmax_sse(hz * vz + hx * vx, avg * sf(1.25f));
  p.decel = float((h0 - ((avg + avg) - h0)) * inv);
  const sf vy = dy >= 0.0f ? fmax_sse(vy0, sf(0.0f)) : fmin_sse(vy0, sf(0.0f));
  const sf rise = dy - vy * tt;
  p.gravity = float((rise + rise) / (tt * tt));
  p.vel = {float(hx * h0), float(vy), float(hz * h0)};
  p.rate = T >= 0.05f ? float(T * inv) : 1.0f;
  p.snapY = Sign(p.gravity) != Sign(float(vy)) && float(fabs_bits(vy) / fabs_bits(sf(p.gravity))) > p.duration;
  env.ReleaseClip();
  return true;
}

void PerchEnterOnEnter(PerchEnterProc& p, const PerchEnterRequest& q, PerchEnterEnv& env) {
  env.BaseEnter();
  p.start = env.Actor();
  const bool ballistic = PerchEnterSetup(p, q.anim, env);
  p.ballistic = ballistic;
  p.clipDriven = ballistic && q.clipDriven;
  std::memcpy(p.f1b4, q.f3c, sizeof p.f1b4);
  if (q.resetRate || p.clipDriven) p.rate = 1.0f;
  if (ballistic) {
    env.RequestClip(q.anim);
    env.SetAnimRate(p.rate);
  }
  p.f1d4 = 1;
  env.ActorEnter();
}

void PerchEnterUpdate(PerchEnterProc& p, float dt, PerchEnterEnv& env) {
  const Mat4 M = env.Actor();
  const Vec3 pos = Xyz(M.r[3]);
  Vec3 point, normal;
  env.PathPoint(&point, &normal);
  Vec3 dir = PerchEnterTargetDir(M, point, normal, Xyz(p.start.r[1]), Xyz(p.start.r[2]));
  Vec3 up{0.0f, 1.0f, 0.0f};
  const Mat3 S{{Xyz(p.start.r[0]), Xyz(p.start.r[1]), Xyz(p.start.r[2])}};
  const sf sx = p.start.r[3].x, sy = p.start.r[3].y, sz = p.start.r[3].z;
  Vec3 disp;
  if (p.clipDriven) {
    const float time = env.ClipTime();
    const launch::RootDelta root = env.Root(0.0f, time);
    const Mat4 T = BasisFromDirPos(point, dir, {0.0f, 1.0f, 0.0f});
    const sf k = fmin_sse(fmax_sse(sf(time) / sf(p.duration), sf(0.0f)), sf(1.0f));
    const Vec3 basisDir = wallcrawl::Across(S.r[1], {0.0f, 1.0f, 0.0f}) ? Vec3{0.0f, 1.0f, 0.0f}
                                                                         : Vec3{-dir.x, -dir.y, -dir.z};
    const Mat3 B = BasisFromDir(basisDir, S.r[1]);
    const sf tx = root.t.x, ty = root.t.y, tz = root.t.z;
    const sf rx = (ty * sf(B.r[1].x) + tx * sf(B.r[0].x)) + tz * sf(B.r[2].x);
    const sf ry = (ty * sf(B.r[1].y) + tx * sf(B.r[0].y)) + tz * sf(B.r[2].y);
    const sf rz = (ty * sf(B.r[1].z) + tx * sf(B.r[0].z)) + tz * sf(B.r[2].z);
    const sf dx = sf(point.x) - (rx + sx), dy = sf(point.y) - (ry + sy), dz = sf(point.z) - (rz + sz);
    const Mat3 T3{{Xyz(T.r[0]), Xyz(T.r[1]), Xyz(T.r[2])}};
    const Mat3 D = camera::MulMat3(Inverse(camera::MulMat3(QuatToMat(root.q), S)), T3);
    const Vec3 next{float((rx + sx) + dx * k), float((ry + sy) + dy * k), float((rz + sz) + dz * k)};
    const Mat3 I{{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
    const Mat3 slerp = MatSlerp(I, D, float(k));
    const Mat3 F = camera::MulMat3(camera::MulMat3(QuatToMat(root.q), S), slerp);
    dir = F.r[2], up = F.r[1];
    disp = {float(sf(next.x) - sf(pos.x)), float(sf(next.y) - sf(pos.y)), float(sf(next.z) - sf(pos.z))};
  } else {
    sf dispY;
    if (p.ballistic) {
      const sf vx0 = p.vel.x, vy0 = p.vel.y, vz0 = p.vel.z;
      const sf vy = sf(dt) * sf(p.gravity) + vy0;
      const float speed = float(fmax_sse(sf(Len({p.vel.x, 0.0f, p.vel.z})) - sf(dt) * sf(p.decel), sf(2.0f)));
      const Vec3 h = SetLen({p.vel.x, 0.0f, p.vel.z}, speed);
      p.vel = {h.x, float(sf(h.y) + vy), h.z};
      const sf stepX = ((vx0 + sf(p.vel.x)) * sf(0.5f)) * sf(dt);
      const sf stepZ = ((vz0 + sf(p.vel.z)) * sf(0.5f)) * sf(dt);
      const sf dx = sf(point.x) - sf(pos.x), dz = sf(point.z) - sf(pos.z);
      const sf step = fmin_sse(LenXZ_MaxZ0X(stepX, stepZ), LenXZ_MaxZ0X(dx, dz));
      const sf d2 = dz * dz + dx * dx;
      const sf scale = step / sqrt_ss(d2);
      const bool tiny = d2 < 1e-15f;
      disp.x = float(tiny ? step : scale * dx);
      disp.z = float(tiny ? sf(0.0f) : scale * dz);
      dispY = ((sf(p.vel.y) + vy0) * sf(0.5f)) * sf(dt);
      const float dyT = float(sf(point.y) - sf(pos.y));
      const bool withGravity = Sign(float(dispY)) == Sign(p.gravity);
      if (withGravity || p.snapY) {
        if (Sign(float(dispY)) == Sign(dyT))
          dispY = fmin_sse(fabs_bits(sf(dyT)), fabs_bits(dispY)) * sf(Sign(dyT));
        else
          dispY = dyT;
      }
    } else {
      const Vec3 next = MoveTowardsV(pos, point, 8.0f, dt);
      disp.x = float(sf(next.x) - sf(pos.x));
      disp.z = float(sf(next.z) - sf(pos.z));
      dispY = sf(next.y) - sf(pos.y);
    }
    if (!(sf(pos.y) + dispY >= sf(point.y))) dispY = sf(point.y) - sf(pos.y);
    disp.y = float(dispY);
  }
  const Mat3 rot = BasisFromDir(dir, up);
  env.MoverUp(up);
  env.MoverPose(up, disp, rot);
  if (env.AnimTime() >= p.duration) env.SetAnimRate(1.0f);
}

void BeamInputs(BeamBaseLocal& L, BeamLocalEnv& env) {
  const Mat4 identity{{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f},
                       {0.0f, 0.0f, 0.0f, 1.0f}}};
  const Mat4* m = env.ActorMatrix();
  std::memcpy(L.actorBlock, m ? m : &identity, sizeof L.actorBlock);
  L.stickDir = env.StickDir();
  L.stickMag = env.StickMag();
}

void BeamBaseLocalEnter(BeamBaseLocal& L, const LedgeRequestHead& head, BeamLocalEnv& env) {
  env.BaseEnter();
  env.SetRef(head.handle, head.extra, head.t, head.flag != 0);
  L.f148 = env.RefHandle();
  BeamInputs(L, env);
  env.RefreshSides();
  env.EnsureBeamCollision();
  L.lookPitch = 0.5f;
  L.lookYawVel = 0.0f;
  L.shortTime = 0.0f;
  L.lookYaw = 0.5f;
  L.lookPitchVel = 0.0f;
  L.lookSpring = 1;
}

void BeamIdleLocalOnEnter(BeamIdleLocal& L, const BeamIdleRequest& q, BeamLocalEnv& env) {
  BeamBaseLocalEnter(L.b, q.head, env);
  env.ClearCache2d8();
  L.lookHold = 0.0f;
  L.phase5 = 0;
  L.jumped = 0;
  L.walkoffTime = 0.0f;
  const bool look = q.f44 || q.f4b;
  L.lookDelay = look ? 1.5f : -1.0f;
  env.RegisterLookReset();
  if (q.f44) {
    env.SetGraphFloat(0xb9381d66, L.b.lookYaw);
    env.SetGraphFloat(0x9de5bef1, L.b.lookPitch);
    env.SetGraphFloat(0x18f48f09, L.b.lookYaw);
    env.SetGraphFloat(0x2be47be1, L.b.lookPitch);
  } else if (!look) {
    L.b.lookPitch = env.GraphFloat(0x2be47be1);
    L.b.lookYaw = env.GraphFloat(0x18f48f09);
    env.GraphReset();
  }
}

void BeamBaseLocalBatchA(BeamBaseLocal& L, float dt, BeamLocalEnv& env) {
  env.BaseBatchA(dt);
  if (0.5f >= L.finderAhead && 0.5f >= L.finderBehind)
    L.shortTime = dt + L.shortTime;
  else
    L.shortTime = 0.0f;
  BeamInputs(L, env);
  env.RefreshSides();
}

void BeamLook(BeamBaseLocal& L, float dt, BeamLocalEnv& env) {
  env.AimUpdate();
  const float yaw = env.AimYaw(), pitch = env.AimPitch();
  float yawT = (yaw - -3.1415927f) * 0.15915494f;
  yawT = yawT > 0.0f ? yawT : 0.0f;
  yawT = yawT < 1.0f ? yawT : 1.0f;
  float pitchT = (pitch - -1.5707964f) * 0.31830987f;
  pitchT = pitchT > 0.0f ? pitchT : 0.0f;
  pitchT = pitchT < 1.0f ? pitchT : 1.0f;
  const int32_t mirrorVar = env.GraphInt(0x65df552d);
  if (L.lookSpring && !env.Q115dd50() && !env.HasCombat()) {
    L.lookYaw = SpringStep(L.lookYaw, yawT, &L.lookYawVel, -1.85f, -25.0f, 1.0f, dt);
    L.lookPitch = SpringStep(L.lookPitch, pitchT, &L.lookPitchVel, -1.85f, -25.0f, 1.0f, dt);
    const float dy = std::fabs(L.lookYaw - yawT), dp = std::fabs(L.lookPitch - pitchT);
    L.lookSpring = (dp > dy ? dp : dy) > 0.003f;
  } else {
    L.lookYaw = yawT;
    L.lookPitch = pitchT;
  }
  env.SetGraphFloat(0xb9381d66, L.lookYaw);
  env.SetGraphFloat(0x9de5bef1, L.lookPitch);
  env.SetGraphFloat(0x18f48f09, L.lookYaw);
  env.SetGraphFloat(0x2be47be1, L.lookPitch);
  const uint64_t inst = env.LayerInstance();
  if (!inst) return;
  const uint32_t cls = env.InstanceClass(inst);
  const bool mirror = (cls == 0xf0d04aa7 || cls == 0xc8a42f82 || cls == 0x6ef065cd) && mirrorVar != 0;
  const float yawOut = mirror ? 1.0f - L.lookYaw : L.lookYaw;
  env.InstanceFloat(inst, 0xb9381d66, yawOut);
  env.InstanceFloat(inst, 0x9de5bef1, L.lookPitch);
  env.InstanceFloat(inst, 0x18f48f09, yawOut);
  env.InstanceFloat(inst, 0x2be47be1, L.lookPitch);
  env.InstanceDone(inst);
}

namespace {

// 0x134eaa0(L, force).
void PerchEnterImpact(PerchEnterLocal& L, bool force, BeamLocalEnv& env) {
  if (!L.impactPending) return;
  const float t = env.TimeInPhase();
  if (L.impactTime >= 0.0f && t >= L.impactTime)
    env.AtTarget();
  else if (!env.AtTarget() && !force)
    return;
  if (env.PlayImpact()) L.impactPending = 0;
}

}  // namespace

void BeamIdleLocalBatchB(BeamIdleLocal& L, float dt, BeamLocalEnv& env) {
  env.BaseBatchB(dt);
  if (env.HasCombat()) L.lookDelay = 0.0f;
  if (env.Cache128F68() != 0) L.lookDelay = 0.0f;
  const uint8_t phase5 = env.ProcPhase5();
  const float tx = std::fabs(env.CameraTurnX()), ty = std::fabs(env.CameraTurnY());
  const bool turned = (ty > tx ? ty : tx) > 0.05f;
  float hold = 0.5f;
  if (!turned) {
    hold = L.lookHold - dt;
    hold = hold > 0.0f ? hold : 0.0f;
  }
  L.lookHold = hold;
  env.ProcHold(hold > 0.0001f);
  uint8_t latch = L.phase5;
  if (!latch) {
    L.phase5 = latch = phase5;
  } else if (!phase5 && turned) {
    L.phase5 = latch = 0;
  }
  env.AimFlag(latch & 1);
  if (env.TimeInState() >= L.lookDelay) BeamLook(L.b, dt, env);
}

void BeamIdleLocalOnExit(BeamIdleLocal& L, BeamLocalEnv& env) {
  env.BaseExit();
  env.AimFlag(false);
  if (L.jumped) env.CameraJumpBlend();
}

void PerchEnterLocalOnEnter(PerchEnterLocal& L, const PerchEnterRequest& q, const ledge::Entry& ref,
                            BeamLocalEnv& env) {
  BeamBaseLocalEnter(L.b, q.head, env);
  L.impactTime = 1e30f;
  L.waitPhase = q.anim != 0;
  L.minPhaseTime = q.anim ? -1.0f : 1e30f;
  L.impactPending = q.impact;
  L.charge = q.charge;
  L.checkLedge = q.checkLedge;
  const Vec3 pos = env.ActorPosition();
  float dx = ref.point.x - pos.x, dy = ref.point.y - pos.y, dz = ref.point.z - pos.z;
  const float az = std::fabs(dz), ay = std::fabs(dy), ax = std::fabs(dx);
  float m = az > ay ? az : ay;
  m = m > ax ? m : ax;
  if (0.0f < m) {
    const float s = 1.0f / m;
    const float y = s * dy, z = s * dz, x = s * dx;
    const float k = 1.0f / std::sqrt((y * y + x * x) + z * z);
    dx = k * x, dy = k * y, dz = k * z;
  }
  L.entryDir = {dx, dy, dz};
}

void PerchEnterLocalBatch(PerchEnterLocal& L, BeamLocalEnv& env) {
  if (0.0f > L.minPhaseTime) {
    const float e = env.EventTime(0x3bff28c9);
    L.minPhaseTime = e < 0.0f ? 1e30f : e;
    L.impactTime = env.EventTime(0xfaac5e2);
  }
  PerchEnterImpact(L, false, env);
}

void PerchEnterLocalOnExit(PerchEnterLocal& L, BeamLocalEnv& env) {
  env.BaseExit();
  PerchEnterImpact(L, true, env);
}

}  // namespace msm2::state

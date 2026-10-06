// HeroStateAirDodge: the HeroStateAirDodgeLocal driver and the processor overrides (docs/re/abilities/dodge.md).
#include "msm2/state_air_dodge.h"

#include <cstring>

#include "msm2/state_direction.h"

namespace msm2::state {

namespace {

Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace

void AirDodgeOnEnter(AirMotionDriver& d, AirDodgeTail& t, const uint8_t* request, AirDodgeEnterCalls& c) {
  const uint8_t rf = request[0xa4];
  if (rf & 4) t.target = c.HandleId(request + 0x9c);
  c.JumpOnEnter();
  t.riseRate = 0.0f;
  t.faceEnd = -1.0f;
  t.f3d1 = 0;
  t.dragTime = 0.0f;
  uint8_t f = (t.flags & 0xfe) | kAirDodgeAlign;
  f = (f & ~kAirDodgeEarly) | (rf << 2 & kAirDodgeEarly);
  f = (f & ~kAirDodgeTmExit) | (~(rf >> 3) << 3 & kAirDodgeTmExit);
  t.flags = f;
  std::memcpy(&t.introVel, request + 0x40, sizeof t.introVel);
  d.vel = {0.0f, 0.0f, 0.0f};
  d.velPrev = {0.0f, 0.0f, 0.0f};
  t.data = c.DataOf(d.type);
  Vec3 dir;
  std::memcpy(&dir, request + 0x34, sizeof dir);
  d.stickDir = dir;
  d.f198 = dir;
  if (const uint64_t e = c.Entity(t.target)) {
    const Vec3 pos = c.EntityPos(e);
    d.facing = FaceTarget(c.Forward(), c.Position(), d.stickDir, DodgeTypeOfJump(d.type), &pos).facing;
    t.flags |= kAirDodgeTarget;
  } else if (!t.data->faceDodgeDirection) {
    d.facing = c.Forward();
  }
  c.Cache1e8Enter();
  c.TrackerFallMode0();
  c.Cache208Enter();
}

void AirDodgeOnExit(const AirDodgeTail& t, AirDodgeExitCalls& c) {
  c.Cache1e8Exit();
  c.Cache258Clear();
  c.Cache208Exit();
  if (t.f3d1) c.Cache178Exit();
  c.JumpOnExit();
}

bool AirDodgeVf12(const AirDodgeTail& t, float f268, AirDodgeCheckCalls& c) {
  if (!(t.flags & kAirDodgeTmExit)) return false;
  const sf t1 = c.AnimTime();
  if (!(sf(c.AnimTime()) >= sf(t.introEnd))) return false;
  if (t.target && !(t1 >= sf(f268))) return false;
  return c.TmVf26();
}

bool AirDodgeVf25(AirDodgeTail& t, float f270, AirDodgeEarlyCalls& c) {
  if (t.flags & kAirDodgeEarly) {
    const sf early = t.data->forceEarlyTransitionStateTime;
    if (early > sf(0.0f) && sf(c.TimeInState()) > early) t.flags &= ~kAirDodgeEarly;
  }
  if (!(t.flags & kAirDodgeEarly)) return false;
  const sf dur = c.AnimDuration();
  const sf end = sf(f270) > sf(0.0f) ? fmin_sse(sf(f270), dur) : sf(c.AnimDuration());
  if (!(sf(c.AnimTime()) >= end)) return true;
  t.flags &= ~kAirDodgeEarly;
  return false;
}

bool AirDodgeVf27(const AirDodgeTail& t, float moverF6dc, const HeroObj50& g) {
  if (!(sf(0.0f) > sf(moverF6dc))) return false;
  if (!(sf(t.data->timeToFall) + t.data->timeToPeak > sf(t.dragTime))) return true;
  if (!(g.fa0 & 1)) return true;
  return g.fa8 & 1;
}

bool AirDodgeVf33(const AirDodgeTail& t, AirDodgeVf33Calls& c) {
  const sf ts = c.TimeInState();
  if (!(ts >= sf(0.25f)) || ts > sf(1.0f)) return false;
  if (!(sf(c.AnimTime()) > sf(t.introEnd))) return false;
  return c.CacheB8Vf678();
}

void AirDodgeVf39(AirDodgeTail& t, uint8_t f360, float& f278, AirDodgeVf39Calls& c) {
  if (f360) return;
  c.LoadEntityConfig();
  t.introEnd = c.ActorValue(0xf7b9026f);
  if (t.flags & kAirDodgeTarget) {
    const float v = c.ActorValue(0x654cd1bc);
    t.faceEnd = v < 0.0f ? 0.25f : v;
  }
  f278 = -1.0f;
}

bool AirDodgeVf29(const JumpLocal& d, const AirMover& m, JumpFallEnv& env) {
  const sf inv = sf(0.0f) < sf(m.dt) ? sf(1.0f) / m.dt : sf(0.0f);
  const sf vz = (sf(m.pos.z) - m.prevPos.z) - m.platDisp.z;
  const sf vx = (sf(m.pos.x) - m.prevPos.x) - m.platDisp.x;
  const uint32_t id = env.ClipEntityId();
  FallRequest r = DefaultFallRequest();
  r.anim = d.f36b ? id : 0;
  r.f10 = id;
  r.f58 = d.type;
  r.minStartY = d.startY;
  r.f60 = d.f254;
  r.f74 = d.f180;
  r.flags98 = (r.flags98 & 0xf9) | uint8_t(((d.f364 & 1) | 0x10) << 1);
  return env.Fall({float(vx * inv), d.vy, float(vz * inv)}, r);
}

void AirDodgeAlign(AirMotionDriver& d, AirDodgeTail& t, const Mat4& xf, AirDodgeMotionCalls& c) {
  if (!(t.flags & kAirDodgeAlign)) return;
  if (t.data->alignMotionJointWithTravelDirection) {
    const Vec3 m = c.LayerRootTranslation();
    const Vec4 &r0 = xf.r[0], &r1 = xf.r[1], &r2 = xf.r[2];
    const sf wx = (sf(m.y) * r1.x + sf(m.x) * r0.x) + sf(m.z) * r2.x;
    const sf wz = (sf(m.y) * r1.z + sf(m.x) * r0.z) + sf(m.z) * r2.z;
    if (fabs_bits(wx) > sf(1e-4f) || fabs_bits(wz) > sf(1e-4f)) {
      Vec3 from{float(wx), 0.0f, float(wz)};
      const sf mx = fmax_sse(fmax_sse(fabs_bits(wz), sf(0.0f)), fabs_bits(wx));
      if (mx > sf(0.0f)) {
        const sf k = sf(1.0f) / mx;
        const sf z = wz * k, x = wx * k;
        const sf inv = sf(1.0f) / sqrt_ss(z * z + x * x);
        from = {float(inv * x), 0.0f, float(inv * z)};
      }
      const Vec3 v = Rotate(Row(xf, 2), QuatFromTo(from, d.stickDir));
      const sf my = fmax_sse(fmax_sse(sf(0.0f), fabs_bits(sf(v.z))), fabs_bits(sf(v.x)));
      if (my > sf(0.0f)) {
        const sf k = sf(1.0f) / my;
        const sf y = k * 0.0f, z = k * v.z, x = k * v.x;
        const sf inv = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
        d.facing = {float(inv * x), float(inv * y), float(inv * z)};
      } else {
        d.facing = {v.x, 0.0f, v.z};
      }
    }
  }
  if (!(sf(0.0f) >= sf(t.introEnd))) {
    const sf rem = sf(t.introEnd) - c.AnimTime();
    if (rem > sf(0.0f)) {
      const sf y = t.introVel.y;
      const sf rate = -(y / rem);
      t.riseRate = float(rate);
      if (fabs_bits(((rate * 0.5f) * rem + y) * rem) > sf(1.0f)) {
        const sf s = sf(0.0f) <= y ? sf(1.0f) : sf(-1.0f);
        const sf a = s - y * rem;
        t.riseRate = float((a + a) / (rem * rem));
      }
    }
  }
}

Vec3 AirDodgeDisplacement(AirMotionDriver& d, AirDodgeTail& t, const Vec3& dir, float dt, float phaseTime) {
  Vec3 out{0.0f, 0.0f, 0.0f};
  if (!(sf(phaseTime) >= sf(t.introEnd))) {
    t.introVel.y = MoveTowards(t.introVel.y, 0.0f, float(fabs_bits(sf(t.riseRate))), dt);
    t.introVel = ExpLerpV(t.introVel, {0.0f, 0.0f, 0.0f}, -1.0f, dt);
  } else {
    t.dragTime = float(sf(dt) + t.dragTime);
    const DodgeAirEntry& e = *t.data;
    const sf start = e.dragStartTime;
    if (sf(t.dragTime) > start && start > sf(0.0f)) {
      const sf s0 = e.startingDrag;
      const sf l = Ramp(t.dragTime, float(start), float(sf(e.timeToFall) + e.timeToPeak));
      const sf drag = l * (sf(e.endingDrag) - s0) + s0;
      const sf k = (sf(crt_expf(float(drag * dt))) - 1.0f) * (sf(d.f308) / drag);
      out = {float(k * dir.x), float(k * dir.y), float(k * dir.z)};
      d.f308 = ExpDecay(d.f308, 0.0f, float(drag), dt);
    } else {
      const sf s = d.f308;
      out = {float((s * dir.x) * dt), float((s * dir.y) * dt), float((s * dir.z) * dt)};
    }
  }
  return {float(sf(dt) * d.vel.x + out.x), float(sf(dt) * d.vel.y + out.y), float(sf(dt) * d.vel.z + out.z)};
}

Vec3 AirDodgeFacing(const AirMotionDriver& d, const AirDodgeTail& t, const Mat4& xf, uint8_t* turned,
                    AirDodgeMotionCalls& c) {
  Vec3 out = d.facing;
  if ((t.flags & kAirDodgeTarget) && !(sf(c.TimeInPhase()) >= sf(t.faceEnd))) {
    const Vec4& r2 = xf.r[2];
    const sf dot = (sf(r2.y) * d.facing.y + sf(r2.x) * d.facing.x) + sf(r2.z) * d.facing.z;
    const wallrun::FacingRequest r{d.facing, 100000.0f, 0.0f, t.faceEnd, dot > sf(0.0f), 0, 1};
    c.RequestFacing(&out, r);
  } else if (!(t.flags & kAirDodgeAlign)) {
    return out;
  }
  if (turned) *turned = 1;
  return out;
}

void AirDodgeProcRate(AirDodgeProc& p, AirDodgeRateCalls& c) {
  const sf t = c.AnimTime();
  const sf intro = p.introEnd;
  if (!(t > intro)) {
    if (p.flags & kAirDodgeRateIntro) return;
    p.flags |= kAirDodgeRateIntro;
    const sf dur = p.data->introDuration;
    if (dur > sf(0.0f) && intro > sf(0.0f)) c.SetGraphSpeed(float(intro / dur));
    return;
  }
  const sf rise = p.riseEnd;
  if (!(t > rise)) {
    if (p.flags & kAirDodgeRateRise) return;
    p.flags |= kAirDodgeRateRise;
    const sf peak = p.data->timeToPeak;
    c.SetGraphSpeed(peak > sf(0.0f) ? float((rise - t) / peak) : 1.0f);
    return;
  }
  sf end = p.fallEnd;
  if (!(p.flags & kAirDodgeRateFall)) {
    p.flags |= kAirDodgeRateFall;
    if (!(end > sf(0.0f))) end = c.AnimDuration();
    c.SetGraphSpeed(float(fmax_sse((end - t) / sf(p.data->timeToFall), sf(0.0f))));
    return;
  }
  if (end > sf(0.0f) && t > end) c.SetGraphSpeed(1.0f);
}

void AirDodgeProcOnEnter(AirDodgeProc& p, const uint8_t* request, AirDodgeProcEnterCalls& c) {
  const uint8_t rf = request[0xa4];
  if (rf & 2) p.entity = c.HandleId(request + 0x9c);
  if (rf & 4) p.target = c.HandleId(request + 0x9c);
  const uint8_t type = request[0x91];
  p.data = c.DataOf(type);
  const uint8_t counter = c.CounterRecord(p.target) ? kAirDodgeCounter : 0;
  p.transition = 0;
  p.flags = (p.flags & ~kAirDodgeCounter) | counter;
  const uint32_t kind = DodgeTypeOfJump(type);
  Vec3 dir;
  std::memcpy(&dir, request + 0x34, sizeof dir);
  if (const uint64_t e = c.Entity(p.target)) {
    const Vec3 pos = c.EntityPos(e);
    const DodgeFacing f = FaceTarget(c.ActorRows().r[2], c.Position(), dir, kind, &pos);
    const Mat3 rows = BasisFromDir(f.basis, {0.0f, 1.0f, 0.0f});
    c.SetTag(kDirection, DirectionTag(DirectionLocal(f.dir, rows), false, false, Cos(FloatFromBits(0x3f490fdbu))));
  } else {
    c.SetTag(kDirection, DirectionTag(DirectionLocal(dir, c.ActorRows()), false, false, FloatFromBits(0x3f34fdf4u)));
  }
  c.JumpOnEnter();
  c.MacroSet(0x400);
  c.ProcFlags(1);
  p.introEnd = c.ActorValue(0xf7b9026f);
  p.flags474 &= 0xbf;
  p.flags &= 0xc8;
  p.vyAtEnter = p.vy;
  p.ignoring = 0;
  c.FxStart();
  p.invulnerability = c.Invulnerability(p.data->invulnerableTime, p.data->knockbackImmuneTime, -1.0f);
  if (c.HasGraph()) c.PinTag(kDirection);
  p.f458 = 0;
  if (c.Entity(p.entity) && c.CollisionObject()) {
    c.Ignore(p.entity);
    p.ignoring = 1;
  }
  const uint64_t e = c.Entity(p.target);
  if (e && c.IsLocal()) {
    c.Lock(e);
    c.Notify(e);
    c.Track(e);
    c.Group();  // called twice; the first result is unused
    if (const uint64_t g = c.Group()) {
      if (kind == 0xb) {
        const uint32_t tag = c.GraphTag(kDirection);
        if (tag == 0x13eb3383) {
          c.GroupSet(g, 2);
          p.transition = 0x2e001471;
        } else if (tag == 0xeef2044b) {
          c.GroupSet(g, 1);
          p.transition = 0xe156f62d;
        } else {
          p.transition = tag == 0x3444af63 ? 0xd051a36 : 0xa0d1784e;
        }
      } else if (kind == 0xa) {
        p.transition = 0xa0d1784e;
      }
      if (p.transition) c.GroupTransition(g, p.transition);
    }
  }
  AirDodgeProcRate(p, c);
  c.Sound(0xb92f03ed);
}

void AirDodgeProcOnExit(const AirDodgeProc& p, AirDodgeProcExitCalls& c) {
  c.JumpOnExit();
  c.FxStop();
  c.CollisionScaleReset();
  c.Release(p.invulnerability);
  if (c.HasMacro()) c.MacroClear(0x400);
  if (p.ignoring && c.CollisionObject()) c.Unignore(p.entity);
  if (c.HasRope()) {
    c.ExitChannel(7, 0);
    c.ExitChannel(7, 1);
  }
  if (c.IsLocal()) {
    if (const uint64_t g = c.Group()) {
      c.GroupReset(g);
      c.GroupLeave(g, p.transition);
    }
  }
  if (c.HasCache228()) c.Cache228Exit();
  c.SetGraphSpeed(1.0f);
  c.Sound(0xfefa7741);
}

void AirDodgeProcVf15(AirDodgeProc& p, AirDodgeVf15Calls& c) {
  c.JumpVf15();
  if (!c.JumpAction()) return;
  if (!(sf(c.AnimTime()) > sf(p.introEnd))) p.vy = p.vyAtEnter;
}

void AirDodgeProcStart(const AirDodgeProc& p, AirDodgeStartCalls& c) {
  const uint32_t type = DodgeTypeOfJump(p.type);
  if (!p.target) {
    if (type) {
      if (c.DodgeManagerActive() == 0)
        c.DodgeStart(type, 0, p.dir);
      else
        c.DodgeChain();
    }
  } else if (c.Entity(p.target)) {
    if (c.DodgeManagerActive() == 0) c.DodgeStart(type, p.target, p.dir);
    c.ListenFx();
  }
  c.Cache228(6, 0, p.f1c);
}

void AirDodgeProcEnd(const AirDodgeProc& p, bool toDodgeToWall, AirDodgeEndCalls& c) {
  if (p.target) {
    c.Cache300Vf11(9, -1.0f);
    if (c.HasLock() && c.LockedTarget() == p.target) c.LockSet(c.LockTime());
    if (c.HasTrack()) c.TrackEnd();
  }
  if (!toDodgeToWall && c.HasDodgeManager()) c.DodgeContinue();
}

}  // namespace msm2::state

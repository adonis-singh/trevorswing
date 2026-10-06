// HeroStateRoll and HeroStateRollLocal (msm2/state_roll.h), HeroDodgeManager's roll type 0x10865b0.
#include "msm2/state_roll.h"

#include <cstring>

#include "msm2/state_direction.h"

namespace msm2::state {

namespace {

constexpr float k1e30 = FloatFromBits(0x7149f2ca);
constexpr float kMessageTime = FloatFromBits(0x3e19999a);  // .data 0x99e815c 0.15
constexpr float kStickHold = FloatFromBits(0x3ecccccd);    // .data 0x99e7ab4 0.4
constexpr uint32_t kFootLeft = 0x6c8e2082, kFootRight = 0x96811de1;
constexpr uint32_t kStance = 0x6341694;

uint32_t EntityIdBits(const void* e) {
  uint16_t a;
  uint32_t b;
  std::memcpy(&a, static_cast<const uint8_t*>(e) + 8, sizeof a);
  std::memcpy(&b, static_cast<const uint8_t*>(e) + 0xc, sizeof b);
  return uint32_t(a & 0x7ff) << 20 | (b & 0xfffff);
}

// The request direction: its packed yaw (0x35064d0) out of the frame of the request's platform entity (+0x11 handle
// when live, else +0x19).
template <class C>
Vec3 RequestDir(const RollRequest& r, C& c) {
  const uint8_t* b = reinterpret_cast<const uint8_t*>(&r);
  uint32_t id;
  if (c.HandleLive(b + 0x11)) id = c.HandleId(b + 0x11);
  else std::memcpy(&id, b + 0x19, 4);
  return c.DirToWorld(ByteToYawDir(r.yaw), id);
}

}  // namespace

uint32_t DodgeGroundOffset(int32_t type) {
  switch (type) {
    case 1: return 0x138;
    case 2: return 0x1c0;
    case 3: return 0x248;
    case 4: return 0x2d0;
    case 5: return 0x358;
    case 6: return 0x3e0;
    case 7: return 0x4f0;
    case 0x16: return 0x468;
    default: return 0;
  }
}

uint8_t RollKind(int32_t type) {
  switch (type) {
    case 2: case 5: case 6: case 0xb: return 3;
    case 3: case 0xa: return 2;
    default: return 1;
  }
}

int32_t RollType(const void* target, const Vec3& stick, RollTypeEnv& env) {
  const DodgeCounterAway& cfg = env.CounterAway();
  bool venom = false, mj = false;
  if (env.HasHeroMode()) {
    venom = env.HeroModeId() == 0x3634a525;
    mj = env.HeroModeKind() == 4;
  }
  if (!target) {
    if (venom) return 4;
    if (mj) return 7;
    return env.RageMode() ? 0x16 : 1;
  }
  const Vec3 a = env.ActorPosition();
  const Vec3 p = env.EntityPos(target);
  const sf dx = sf(p.x) - a.x, dz = sf(p.z) - a.z, dy = sf(p.y) - a.y;
  const sf dist2 = (dy * dy + dx * dx) + dz * dz;
  bool strafe = dist2 > sf(cfg.maxDist) * cfg.maxDist;
  if (!strafe) {
    // The target seen from the hero moved CounterDodgeAwayTestDist along the stick.
    sf x = sf(p.x) - (sf(stick.x) * cfg.testDist + a.x);
    sf z = sf(p.z) - (sf(stick.z) * cfg.testDist + a.z);
    if (fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x)) > sf(0.0f)) {
      const XZ n = NormXZ_MaxZ0X(x, z);
      x = n.x;
      z = n.z;
    }
    const sf dot = (sf(0.0f) * stick.y + sf(stick.x) * x) + sf(stick.z) * z;
    const sf c = fmin_sse(fmax_sse(-dot, sf(-1.0f)), sf(1.0f));
    strafe = sf(crt_acosf(float(c))) * FloatFromBits(0x42652ee0) > sf(cfg.maxAngle);  // .rdata 0x530c2a0 57.29578
  }
  if (strafe) return venom ? 5 : 2;
  return venom ? 6 : 3;
}

// ---- processor --------------------------------------------------------------------------------------------

void RollProcReset(RollProc& p, RollProcCalls& c) {
  c.InitProcessor();
  c.MacroSet(0x400);
  c.ProcFlags(1);
  c.ActorFlagSet();
  c.MoverRollSet();
  p.flags = (p.flags & 0x98) | kRollRightHand;
  p.travelEnd = -1.0f;
  p.stopEnd = -1.0f;
  p.transition = 0xb422327a;
  c.FxStart();
  predict::ResetTrajectory(p.landing, true);
}

void RollProcOnEnter(RollProc& p, const RollRequest& r, RollProcCalls& c) {
  c.StateOnEnter();
  p.target = r.target;
  p.type = r.type;
  p.kind = RollKind(r.type);
  const mover::MoverStandard& m = c.Mover();
  const DodgeGroundEntry& e = c.GroundEntry(r.type);
  if (!e.canCrouchDodge) {
    c.GraphRestart();
    c.SetGraphVar(kStance, 0x4796a3f6);
  }
  const Vec3 up = m.pubNormal;
  const Vec3 dir = RequestDir(r, c);
  c.RollEffect(BasisFromDirY(up, dir));
  if (c.HasCacheB8()) c.CacheB8();
  const Vec3 requestDir = RequestDir(r, c);
  const void* target = c.Entity(r.target);
  Vec3 targetPos;
  if (target) targetPos = c.EntityPos(target);
  const DodgeFacing f =
      FaceTarget(c.Forward(), c.Position(), requestDir, uint32_t(r.type), target ? &targetPos : nullptr);
  const Mat3 rows = BasisFromDir(f.basis, {0.0f, 1.0f, 0.0f});
  c.SetGraphVar(kDirection, DirectionTag(DirectionLocal(f.dir, rows), false, false, Cos(FloatFromBits(0x3f490fdb))));
  const uint32_t name = NameRecordHash(e.animName);
  const uint32_t h = c.GraphRequest(name ? name : 0xbd65b0dd);
  const bool recovery = e.waitForDodgeRecovery && NameRecordHash(e.recoveryAnimName);
  p.flags = (p.flags & ~kRollRecovered) | (recovery ? 0 : kRollRecovered);
  const float travel = c.ActorValue(0xa2db0e32);
  p.travelEnd = sf(travel) >= sf(0.0f) ? travel : e.travelTime;
  const float stop = c.ActorValue(0x85074850);
  p.stopEnd = sf(stop) >= sf(0.0f) ? stop : p.travelEnd;
  if (sf(e.travelTime) > sf(0.0f)) {
    const sf rate = (sf(p.travelEnd) - fmax_sse(sf(e.animStartTime), sf(0.0f))) / e.travelTime;
    if (rate > sf(1.0f)) c.SetRate(float(rate));
  }
  c.ClipStarted(h);
  if (sf(e.animStartTime) > sf(0.0f)) c.SetClipTime(e.animStartTime);
  if (p.target) {
    if (const uint64_t g = c.Group()) {
      p.transition = 0xb422327a;
      if (p.type == 2) {
        const uint32_t tag = c.GraphTag(kDirection);
        if (tag == 0x13eb3383) {  // West
          c.GroupSet(g, 2);
          p.transition = 0x681a77c3;
        } else if (tag == 0xeef2044b) {  // East
          c.GroupSet(g, 1);
          p.transition = 0x27de9d69;
        } else if (tag == 0x3444af63) {  // North
          p.transition = 0x5ef0e471;
        }
      } else if (p.type == 5) {
        p.transition = 0x586a5aec;
      } else if (p.type == 0x16) {
        p.transition = 0xdb1c7198;
      }
      c.GroupTransition(g, p.transition);
    }
  }
  p.flags = (p.flags & ~kRollCounter) | (c.CounterRecord(p.target) ? kRollCounter : 0);
  c.DodgeStart(p.type, p.target, dir);
  c.BlockComponent();
  c.MoverLimits(-10.0f, -10.0f, FloatFromBits(0x41490fdb));  // .rdata 0x532ae04 -10, 0x53655e0 4 pi
  p.invulnerability = c.Invulnerability(e.invulnerableTime, e.knockbackImmuneTime, -1.0f);
  if (c.Entity(p.target)) {
    uint8_t rightHand;
    if (c.ClipFx(&rightHand)) p.flags = (p.flags & ~kRollRightHand) | (rightHand << 3 & kRollRightHand);
  }
  c.MoverManagerF30();
  if (c.HasCacheD0()) c.CacheD0();
  c.ListenFx();
}

void RollProcOnExit(const RollProc& p, RollProcCalls& c) {
  c.BaseOnExit();
  c.FxStop();
  if (c.HasGraph()) c.GraphRestart();
  c.ActorFlagClear();
  if (c.HasMacro()) c.MacroClear(0x400);
  if (c.HasMover()) c.MoverRollClear();
  c.CollisionScaleClear();
  c.CollisionScaleReset();
  c.Release(p.invulnerability);
  if (c.HasDodgeManager()) c.DodgeContinue();
  if (c.HasIk()) {
    c.IkPelvis(false);
    c.IkChainOff(kFootLeft);
    c.IkChainOff(kFootRight);
  }
  if (const uint64_t g = c.Group()) {
    c.GroupReset(g);
    c.GroupLeave(g, p.transition);
  }
  c.Event(0x9cb6188b);
}

void RollProcMessage(RollProcCalls& c) {
  uint8_t buf[12];
  const bool disp = c.MessageField(0xcb86ef8f, buf, 12);
  const bool facing = c.MessageField(0xb37847ee, buf, 12);
  if (disp || facing) {
    uint8_t turn = 0;
    c.MessageField(0x7a248ff0, &turn, 1);
    c.MessageBase(turn != 0);
  }
  c.HeroMessage();
}

void RollProcRecovery(RollProc& p, RollProcCalls& c) {
  if (p.flags & kRollRecovered) return;
  const DodgeGroundEntry& e = c.GroundEntry(p.type);
  const uint32_t anim = NameRecordHash(e.recoveryAnimName);
  if (e.waitForDodgeRecovery && anim) {
    if (!c.NearEnd(FloatFromBits(0x3d4ccccd))) return;  // .rdata 0x52f9954 0.05
    c.GraphRequest(anim);
  }
  p.flags |= kRollRecovered;
}

void RollProcMotion(RollProc& p, RollProcCalls& c) {
  const sf t = c.GraphTime();
  if (p.flags & kRollFxPending) {
    RollProcTargetReaction(p, c);
    p.flags &= ~kRollFxPending;
  }
  if (t >= sf(p.travelEnd)) {
    c.SetRate(1.0f);
    p.flags &= ~kRollSlowed;
  } else {
    const bool reacting = !(p.flags & kRollReacted) && p.target;
    if (!(sf(0.0f) >= sf(p.stopEnd)) && !reacting) {
      const mover::MoverStandard& m = c.Mover();
      if (sf(FloatFromBits(0x3c23d70a)) >= sf(m.heightAbove)) {  // .rdata 0x5301270 0.01
        if (p.flags & kRollSlowed) {
          c.SetRate(1.0f);
          p.flags &= ~kRollSlowed;
        }
      } else {
        const Vec3 a = c.Position();
        const Vec3 from{a.x, float(sf(a.y) + FloatFromBits(0x3d4ccccd)), a.z};  // .rdata 0x52f9954 0.05
        Vec3 vel = c.MoverVelocity();
        vel.y = m.vyLimit;
        c.Predict(p.landing, from, vel, float(-fabs_bits(sf(m.gravity))));
        if (p.landing.hit) {
          const sf rem = sf(p.stopEnd) - t;
          sf rate = 1.0f;
          if (rem > sf(0.0f))
            rate = fmin_sse(fmax_sse(rem / p.landing.timeToLand, sf(FloatFromBits(0x3f28f5c3))), sf(1.0f));  // 0.66
          c.SetRate(float(rate));
          p.flags = (p.flags & ~kRollSlowed) | (!(rate >= sf(1.0f)) ? kRollSlowed : 0);
        }
      }
    }
  }
  const mover::MoverStandard& m = c.Mover();
  const uint32_t stance = c.GraphVar(kStance);
  if (!c.HasIk()) return;
  const bool feet = !(sf(0.0f) > sf(m.contactTime)) && stance != 0xdbbbceaf &&
                    sf(c.TimeInPhase()) >= sf(p.travelEnd) + FloatFromBits(0x3dcccccd);  // .rdata 0x52f7de8 0.1
  if (feet) {
    if (p.flags & kRollFeet) return;
    p.flags |= kRollFeet;
    c.IkChainSet(kFootLeft);
    c.IkChainSet(kFootRight);
    c.IkPelvis(true);
  } else {
    if (!(p.flags & kRollFeet)) return;
    p.flags &= ~kRollFeet;
    c.IkChainOff(kFootLeft);
    c.IkChainOff(kFootRight);
    c.IkPelvis(false);
  }
}

void RollProcTargetReaction(RollProc& p, RollProcCalls& c) {
  p.flags |= kRollReacted;
  const void* t = c.Entity(p.target);
  if (!t) return;
  if (const void* owner = c.CounterOwner(t)) t = owner;
  uint32_t kind = 2;
  if ((p.flags & kRollCounter) && c.CounterHit(t)) kind = 6;
  const bool staggered = c.Staggered(t);
  void* melee = c.Melee();
  if (!melee) return;
  const uint8_t rightHand = p.fx[0x138];
  uint32_t f4f4;
  std::memcpy(&f4f4, p.fx + 0x13c, 4);
  if (staggered) c.MeleeHit(melee, t, rightHand);
  else c.MeleeReact(melee, rightHand, t, f4f4, kind);
}

// ---- driver -----------------------------------------------------------------------------------------------

void RollOnEnter(RollDriver& d, const RollRequest& r, RollDriverCalls& c) {
  c.BaseOnEnter();
  d.target = r.target;
  d.type = r.type;
  d.flags2 = (d.flags2 & ~kRollOverEdges) | (r.flags << 2 & kRollOverEdges);
  d.kind = RollKind(r.type);
  d.dir = RequestDir(r, c);
  d.faceRate = -1.0f;
  d.faceEnd = k1e30;
  d.scaleFrom = 0.0f;
  d.scaleTo = k1e30;
  d.distance = -1.0f;
  d.scale = 1.0f;
  TransitionWindowInit(d.window, k1e30);
  d.flags2 = (d.flags2 & 0xfc) | kRollContinue;
  d.flags = d.kind == 1 ? kRollBasisFirst : 0;  // bits 3 and 4 are kept, then set from the entry below
  d.fx = 0.0f;
  d.clipTime = 0.0f;
  d.stopTime = -1.0f;
  const DodgeGroundEntry& e = c.GroundEntry(d.type);
  const void* target = c.Entity(d.target);
  const bool recovery = (e.waitForDodgeRecovery & 1) && NameRecordHash(e.recoveryAnimName);
  d.flags |= (e.waitForDodgeRecovery << 3 & kRollWait) | (recovery ? kRollWaitClip : 0);
  const Vec3 requestDir = RequestDir(r, c);
  const void* faced = c.Entity(r.target);
  Vec3 facedPos;
  if (faced) facedPos = c.EntityPos(faced);
  const DodgeFacing f =
      FaceTarget(c.Forward(), c.Position(), requestDir, uint32_t(r.type), faced ? &facedPos : nullptr);
  d.facing = f.facing;
  d.basis = f.basis;
  d.updateTag = c.Tag("HeroStateRollUpdate");
  d.actionTag = c.Tag("HeroStateRollAction");
  c.CameraModes();
  if (c.HasInterpolator()) c.InterpolatorDir(d.dir);
  c.Cache1e8Enter();
  c.Cache1e8Position(c.ActorPosition());
  c.Cache208Enter();
  if (target) {
    if (const void* owner = c.CounterOwner(target)) target = owner;
    d.targetId = EntityIdBits(target);
    c.Lock(target);
    c.Track(EntityIdBits(target));
    c.Notify(d.targetId);
  }
  c.DodgeHint(d.dir);
}

bool RollCheckTransitions(RollDriver& d, RollDriverCalls& c) {
  if (!(d.flags & kRollWindowSet)) return false;
  const mover::MoverStandard& m = c.Mover();
  const RollProc& p = c.Proc();
  AnimTransitionRequest q;
  const sf t = sf(c.GraphTime()) + d.clipTime;
  const bool ended = t > sf(d.end) || !c.GraphA0() || c.GraphA8();
  q.flags = ended ? 0 : 3;
  q.time = float(t);
  if (t >= sf(d.fallFrom) && sf(0.0f) >= sf(m.contactTime)) {
    // Fall at the time to the ground, when that is more than 0.1 s past the clip's stop.
    const sf vy = m.vyLimit;
    const sf toGround = vy >= sf(0.0f) ? sf(k1e30) : -(sf(m.heightAbove) / vy);
    const sf stop = p.stopEnd;
    const sf rate = c.GraphRate();
    sf rem = stop - t;
    if (rate > sf(0.0f)) rem = rem / rate;
    if (toGround - rem > sf(FloatFromBits(0x3dcccccd))) d.window.start[3] = float(t);  // .rdata 0x52f7de8 0.1
  }
  const uint32_t open = TransitionWindowFlags(d.window, float(t), ended, c.ModeB());
  const bool grounded = !(sf(0.0f) > sf(m.contactTime));
  const bool parry = open >> 12 & 1;
  const uint32_t roll = open & 0x204;
  const bool groundJump = grounded && (open & 8);
  const bool jump = grounded && (roll || groundJump || (open & 0x82));
  const bool free = !(d.flags & kRollWait) || t >= sf(d.waitEnd);
  if (c.Tm660()) return ended && c.TmVf15();
  if (!free) return false;
  if (parry && c.Parry()) return true;
  if (roll && c.Roll(uint32_t(d.flags & kRollDropEdge) << 1)) {
    RollUpdateMessage(d, c);
    return true;
  }
  if (jump && !(d.flags2 & kRollJumpTried)) {
    const float window = fmin_sse(c.TimeInState(), FloatFromBits(0x3eb33333));  // .rdata 0x531efac 0.35
    if (c.JumpPressed(window) && c.Jump(d.dir)) {
      c.JumpConsume();
      RollUpdateMessage(d, c);
      return true;
    }
  }
  if (open & 1) {
    if (groundJump) {
      d.flags2 |= kRollJumpTried;
      if (c.GroundJump()) {
        RollUpdateMessage(d, c);
        return true;
      }
    }
    if (c.HasGraph() && c.HasCombat() && (c.Q115dfb0() || c.Q115c720() || c.Q115dd50()) &&
        c.StrafeStand(c.Alerted()))
      return true;
  }
  return c.AnimTransition(d.window, 0xfffffdf3, q);
}

void RollOnExit(RollDriver& d, bool toFall, RollDriverCalls& c) {
  c.BaseLocalOnExit();
  if (c.HasCamera()) {
    c.CameraRelease();
    d.flags |= kRollLate;
  }
  if (c.HasCache1e8()) c.Cache1e8Exit();
  if (c.HasCache208()) c.Cache208Exit();
  if (c.HasTrack()) c.TrackEnd();
  if (c.HasDodgeManager()) c.DodgeHintClear();
  if (d.targetId && c.HasLock() && c.LockedTarget() == d.targetId) {
    c.LockSet(c.LockTime());
    c.LockClear(8);
  }
  if (toFall && c.HasGraph()) c.GraphStop();
  c.Cache300(9, -1.0f);
}

void RollClipConfig(RollDriver& d, RollDriverCalls& c) {
  if (d.flags & kRollClipRead) return;
  const uint8_t* clip = c.Lookup(c.ClipHandle());
  const RollProc& p = c.Proc();
  if (!clip) return;
  d.flags |= kRollClipRead;
  const DodgeGroundEntry& e = c.GroundEntry(d.type);
  if (sf(e.translationDistance) > sf(0.0f)) d.distance = e.translationDistance;
  c.ConfigBegin(clip);
  d.faceRate = c.ConfigFloat(0x7452c742);
  const float faceEnd = c.ConfigFloat(0x654cd1bc);
  d.faceEnd = sf(faceEnd) < sf(0.0f) ? k1e30 : faceEnd;
  float end = d.faceEnd;
  if (d.kind != 1 && sf(e.forceRotateToTargetEndTime) > sf(0.0f) && d.target) end = e.forceRotateToTargetEndTime;
  d.faceEnd = fmin_sse(end, p.travelEnd);
  float scale = 1.0f;
  if (!(sf(0.0f) >= sf(d.distance))) {
    // The root motion over [scaleFrom, scaleTo] scaled so the whole clip's covers TranslationDistance.
    d.scaleFrom = fmax_sse(c.ConfigFloat(0x3425fd39), 0.0f);
    d.scaleTo = sf(p.travelEnd) < sf(0.0f) ? k1e30 : p.travelEnd;
    const Vec3 a = c.RootDelta(d.scaleFrom, d.scaleTo);
    const Vec3 b = c.RootTotal();
    const sf part = LenXZ_MaxXZ(a.x, a.z);
    if (part > sf(0.0f)) {
      const sf rest = LenXZ_MaxXZ(b.x, b.z) - part;
      scale = float(fmax_sse(sf(d.distance) - rest, sf(0.0f)) / part);
    }
  }
  d.scale = scale;
  d.fx = c.ConfigFloat(0xfa7a879d);
}

void RollWindow(RollDriver& d, RollDriverCalls& c) {
  if (d.flags & kRollWindowSet) return;
  const RollProc& p = c.Proc();
  if (!(p.flags & kRollRecovered)) return;
  const uint8_t* clip = c.Lookup(c.ClipHandle());
  if (!clip) return;
  const DodgeGroundEntry& e = c.GroundEntry(d.type);
  d.flags |= kRollWindowSet;
  const sf travel = p.travelEnd;
  const float stopEnd = p.stopEnd;
  const float def = float(travel + e.defaultBreakoutTime), offensive = float(travel + e.offensiveBreakoutTime);
  const float defensive = float(travel + e.defensiveBreakoutTime), parry = float(travel + e.parryBreakoutTime);
  const float stop = float(travel + e.stopDodgeTime);
  TransitionWindowInit(d.window, def);
  d.window.end = def;
  TransitionWindowDefensive(d.window, defensive, -1.0f, c.ModeB());
  TransitionWindowOffensive(d.window, offensive, -1.0f, c.ModeB());
  d.window.start[6] = parry;
  d.window.start[3] = k1e30;
  d.stopTime = stop;
  const float fall = c.ActorValue(0xa47f1d9e);
  d.fallFrom = sf(fall) >= sf(0.0f) ? fall : float(sf(stopEnd) - FloatFromBits(0x3dcccccd));  // .rdata 0x52f7de8 0.1
  d.end = fmax_sse(fmax_sse(defensive, def), offensive);
  float wait = c.ClipRange(clip, 0xad0aa0d9);
  if (!(sf(wait) >= sf(0.0f))) std::memcpy(&wait, clip + 0x400, 4);
  d.waitEnd = (d.flags & kRollWaitClip) ? -1.0f : wait;
}

void RollMotion(RollDriver& d, float dt, RollDriverCalls& c) {
  c.TmMinTime(fmin_sse(c.TimeInState(), kStickHold));
  RollClipConfig(d, c);
  RollWindow(d, c);
  if (c.TimeInState() > FloatFromBits(0x3f19999a)) d.flags |= kRollLate;  // .rdata 0x530c28c 0.6
  const bool ended = (d.flags & kRollWindowSet) && (!c.GraphA0() || c.GraphA8());
  const sf t = c.GraphTime();
  if (d.flags2 & kRollContinue) {
    const bool stop = sf(d.stopTime) > sf(0.0f)
                          ? t >= sf(d.stopTime)
                          : sf(d.window.start[1]) != sf(k1e30) && t > sf(d.window.start[1]);
    if (stop) {
      c.Cache300(9, -1.0f);
      if (c.HasDodgeManager()) {
        c.DodgeContinue();
        d.flags2 &= ~kRollContinue;
      }
    }
  }
  if (c.TimeInState() > FloatFromBits(0x3e4ccccd) && c.DebugValue(0xa) >= 1.0f) c.Cache300(9, -1.0f);  // 0.2
  if (ended) d.clipTime = float(sf(dt) + d.clipTime);
  const mover::MoverStandard& m = c.Mover();
  d.dir = Rotate(d.dir, c.MoverTurn());
  d.facing = Rotate(d.facing, c.MoverTurn());
  d.basis = Rotate(d.basis, c.MoverTurn());
  c.TrackFacing(&d.dir, &d.facing);
  sf scale = d.scale;
  if (!(t >= sf(d.scaleFrom)) || t > sf(d.scaleTo)) scale = 1.0f;
  const Vec3 root = c.FrameRootMove();
  sf move = LenXZ_MaxXZ(root.x, root.z) * scale;
  if (c.Proc().flags & kRollSlowed) {
    // The mover's own horizontal speed off its plane, braked at 6 m/s^2.
    const sf time = m.moveTime;
    const sf inv = time > sf(0.0f) ? sf(1.0f) / time : sf(0.0f);
    const sf vz = inv * m.move.z, vx = sf(m.move.x) * inv, vy = sf(m.move.y) * inv;
    const Vec3 n = m.publishedUp;
    const sf dot = (vy * n.y + sf(n.x) * vx) + sf(n.z) * vz;
    const sf px = vx - dot * n.x, pz = vz - dot * n.z;
    move = sf(MoveTowards(float(LenXZ_MaxZX(px, pz)), 0.0f, FloatFromBits(0x40c00000), dt)) * dt;
  }
  if (m.pubMode == 1) {
    const Vec3 up = m.pubNormal;
    const sf dd = (sf(up.y) * d.dir.y + sf(up.x) * d.dir.x) + sf(up.z) * d.dir.z;
    if (!(dd >= sf(FloatFromBits(0xbe4ccccd)))) d.flags |= kRollUphill;  // .rdata 0x531efc8 -0.2
  }
  uint8_t turned = 0;
  Vec3 facing = d.facing;
  if (!(t > sf(d.faceEnd))) {
    const Mat4* xf = c.ActorMatrix();
    const Vec4 r2 = xf ? xf->r[2] : Vec4{0.0f, 0.0f, 1.0f, 0.0f};
    const sf dot = (sf(r2.y) * d.facing.y + sf(d.facing.x) * r2.x) + sf(r2.z) * d.facing.z;
    const wallrun::FacingRequest req{d.facing, FloatFromBits(0x47c35000), d.faceRate, d.faceEnd, dot > sf(0.0f), 0, 1};
    turned = 1;
    c.RequestFacing(&facing, req);
  }
  c.DropoffDirection(SetLen(d.dir, float(move)));
  float speed = (d.flags & kRollUphill) ? 0.0f : float(move);
  c.InterpolatorDir(d.dir);
  if (c.DropEdge()) {
    d.flags |= kRollDropEdge;
    if (!(d.flags2 & kRollOverEdges)) speed = 0.0f;
  } else {
    d.flags &= ~kRollDropEdge;
  }
  const Vec3 disp = SetLen(d.dir, speed);
  c.MessageBegin(d.actionTag);
  c.MessageSet(0xcb86ef8f, &disp, 12);
  if (d.flags & kRollBasisFirst) {
    d.flags &= ~kRollBasisFirst;
    c.MessageSet(0xb37847ee, &d.basis, 12);
    const uint8_t one = 1;
    c.MessageSet(0x7a248ff0, &one, 1);
  } else {
    c.MessageSet(0xb37847ee, &facing, 12);
    c.MessageSet(0x7a248ff0, &turned, 1);
  }
  c.SendMessageA();
}

void RollAction(RollDriver& d, RollDriverCalls& c) {
  c.AimUpdate();
  const float yaw = c.AimYaw();
  const float pitch = c.AimPitch();
  c.MessageBegin(d.actionTag);
  c.MessageSet(0x3cb31d7d, &yaw, 4);
  c.MessageSet(0x3ecc7218, &pitch, 4);
  c.SendMessageA();
  const float every = (d.flags2 & kRollUpdateSent) ? kMessageTime : float(sf(0.5f) * kMessageTime);
  if (c.TimeInState() > FloatFromBits(0x38d1b717) && c.TimeSinceMessage() >= every) {  // .rdata 0x52f7dd4 0.0001
    RollUpdateMessage(d, c);
    d.flags2 |= kRollUpdateSent;
  }
  if (c.HasCache348()) {
    const bool alerted = c.AlertedUnchecked();
    const bool locked = c.TransitionLocked();
    const bool weapon = c.WeaponActive();
    c.Cache348(alerted, locked, weapon);
  }
}

void RollUpdateMessage(RollDriver& d, RollDriverCalls& c) {
  c.MessageBegin(d.updateTag);
  c.UpdateDirection();
  const float since = c.TimeSinceMessage() > 100.0f ? float(sf(kMessageTime) * 0.5f) : c.TimeSinceMessage();
  c.MessageSet(0xe3c752bb, &since, 4);
  c.SendUpdate();
}

}  // namespace msm2::state

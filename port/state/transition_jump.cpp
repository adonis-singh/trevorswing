// HeroTransitionManager TransitionJump 0x1105420 (docs/re/abilities/dodge.md).
#include "msm2/state_transition_jump.h"

#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/state_air.h"

namespace msm2::state {

namespace {

constexpr uint32_t kHeroDodgeJump = 0xc5043bf2, kHeroDodgeAir = 0xd92af381;  // DodgeEntry vf1
constexpr uint32_t kJumpButton = 0xd69724b0, kDodgeButton = 0x5f911068;

// ucomiss with 0: NaN compares equal.
bool NonZero(float f) { return f < 0.0f || f > 0.0f; }

uint32_t EntityIdBits(const void* e) {
  uint16_t a;
  uint32_t b;
  std::memcpy(&a, static_cast<const uint8_t*>(e) + 8, sizeof a);
  std::memcpy(&b, static_cast<const uint8_t*>(e) + 0xc, sizeof b);
  return uint32_t(a & 0x7ff) << 20 | (b & 0xfffff);
}

JumpDodgeRequest RequestOf(const FallData& j) {
  JumpDodgeRequest r{};
  std::memcpy(r.jump, &j, sizeof r.jump);
  return r;
}

}  // namespace

uint32_t DodgeTypeOfJump(uint32_t jumpType) {
  switch (jumpType) {
    case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x11: case 0x36: case 0x37: return 0x10;
    case 0x12: case 0x3b: return 0x0f;
    case 0x20: case 0x21: case 0x22: case 0x2b: return 0x08;
    case 0x24: return 0x09;
    case 0x25: return 0x0a;
    case 0x26: return 0x0b;
    case 0x27: return 0x0c;
    case 0x2d: return 0x11;
    case 0x3d: return 0x17;
    default: return 0;
  }
}

bool TransitionSplineDodge(const TransitionManager& tm, uint8_t kind, uint32_t flags, const SwingJumpData* data,
                           const TransitionJumpWorld& w, SplineDodgeEnv& env) {
  const int32_t type = env.DodgeType(kind, data, tm.f7d4, false);
  if ((flags >> 9 & 1) || type != 0x2b || !w.hasTracker || !env.TrackerTarget() || env.TrackerMode() == 2) return false;
  const SwingJumpData s = SwingJumpFill(0x2b, 0.0f, env);
  TrackerJumpRequest r = TrackerJumpBase(w.trackerJumpTypeId);
  r.f24 = tm.f76c.x;
  r.f28 = tm.f76c.y;
  r.f2c = tm.f76c.z;
  if (s.anim) r.anim = s.anim;
  r.f34 = s.hash08;
  return env.RequestTrackerJump(r);
}

bool TransitionJump(TransitionManager& tm, float window, const Vec3* dir, uint8_t kind, uint32_t flags,
                    const SwingJumpData* data, const void* entity, float minTime, int32_t type,
                    const TransitionJumpWorld& w, TransitionJumpEnv& env) {
  if ((tm.f7c0 >> 10 & 1) || (tm.f7c0 >> 5 & 1) || (tm.f7c0 >> 14 & 1)) return false;
  tm.jumpTime = w.frameTime;
  const bool jumpButton = flags >> 5 & 1;
  const uint32_t button = jumpButton ? kJumpButton : kDodgeButton;
  const bool noVolume = (flags & 0x10) || (tm.f7c4 >> 23 & 1);
  const bool needTarget = flags >> 9 & 1;

  bool press;
  if (!jumpButton && !(w.managerFlags >> 6 & 1)) {
    const bool tap = env.PressedAlt(button, window);
    const bool held = env.Held(button);
    const bool blocked = env.ActionDown(0xcd07a28);
    press = tap || (held && !blocked && (w.assist == 0 || !(tm.f802 & 8)));
  } else {
    press = env.Pressed(button, window);
  }
  if (!press && !jumpButton) press = env.InputQueued();
  if (!(flags & 1) && !press) return false;

  if (type == -1) type = env.DodgeType(kind, data, tm.f7d4, flags >> 10 & 1);
  const DodgeEntry* dd = &env.Entry(type);
  if (!dd->isEnabled) return false;

  Vec3 d = dd->noInputGoesBackward ? -tm.facing : tm.facing;
  if (dir) {
    d = *dir;
  } else {
    const Vec3 h = env.DirectionHint();
    if (NonZero(h.x) || NonZero(h.y) || NonZero(h.z)) d = env.DirectionHint();
  }
  const bool stickOn = tm.f7d4 >= w.stickMin;
  const bool stick = stickOn && !(flags & 2);
  if (stick) d = tm.stick;
  if (flags >> 12 & 1) {
    if (!stickOn) return false;
    if ((sf(d.y) * tm.facing.y + sf(d.x) * tm.facing.x) + sf(d.z) * tm.facing.z > -0.75f) return false;
  }

  const void* target = nullptr;
  if (!noVolume && type == 0x24 && !env.TrackerTarget()) {
    const uint64_t h = env.VolumeHandle();
    if ((h >> 33 & 1) && (target = env.Resolve(h))) {
      if (!stick) {
        const Vec3 p = env.EntityPos(target);
        d = NormOr({float(sf(tm.pos.x) - p.x), -0.0f, float(sf(tm.pos.z) - p.z)}, -tm.facing);
      }
      const int32_t k = env.TargetKind(target, d);
      if (k == 0xb) type = 0x26;
      else if (k == 0xa) type = 0x25;
      dd = &env.Entry(type);
    }
  }

  d = env.DodgeDirection(d);
  SwingJumpData s = SwingJumpFill(uint32_t(type), 0.0f, env);
  if (dd->maxFallGravity >= 0.0f)
    s.jumpGravity = float(fmin_sse(fabs_bits(sf(dd->maxFallGravity)), sf(s.jumpGravity)));
  const sf inv = sf(0.0f) < w.moverDt ? sf(1.0f) / w.moverDt : sf(0.0f);
  const Vec3 vel{float(((sf(w.moverPos.x) - w.moverPrev.x) - w.moverPlatform.x) * inv),
                 float(((sf(w.moverPos.y) - w.moverPrev.y) - w.moverPlatform.y) * inv),
                 float(((sf(w.moverPos.z) - w.moverPrev.z) - w.moverPlatform.z) * inv)};
  const Vec3 up{0.0f, 1.0f, 0.0f};

  if (env.EntryClass(*dd) == kHeroDodgeJump) {
    if (needTarget) return false;
    if (!(tm.f7c4 >> 14 & 1) && !(0.0001f >= w.charge)) return false;
    const DodgeJumpEntry& e = static_cast<const DodgeJumpEntry&>(*dd);
    const sf time = sf(0.0f) < e.translationTime ? sf(e.translationTime)
                                                 : fmax_sse(sf(e.timeToFall), sf(0.0f)) + fmax_sse(sf(e.timeToPeak), sf(0.0f));
    const sf rate = fmax_sse(sf(e.baseTranslationDistance), sf(minTime)) / time;
    FallData j = JumpDataBase(w.jumpDodgeTypeId);
    j.size = 0xa5;
    j.flags |= 1;
    Vec3 t;
    if (env.TrackerTarget() && env.LedgeTangent(t)) d = -t;
    j.dir = abilities::JumpDataDirection(d, up);
    j.f74 = 1.0f;
    SetJumpType(j, uint32_t(type));
    j.vy = s.f14;
    j.hspeed = (flags & 4) ? 0.0f : float(rate);
    j.gravity = s.gravity;
    j.jumpGravity = s.jumpGravity;
    j.anim = s.anim;
    if (env.AssistMode()) j.flags |= 0x40;
    uint8_t rf = 1;
    const uint32_t fa0 = entity ? EntityIdBits(entity) : 0;
    rf |= (flags & 1) ? 5 : 3;
    uint32_t f9c = 0;
    if (env.JumpOffTarget(f9c)) rf |= 0x18;
    if (type == 0x2e || type == 0x30) rf |= 0x20;
    if (data && data->f0c != 0x3e) {
      j.f40 = vel;
      j.f92 = uint8_t(data->f0c);
    }
    JumpDodgeRequest r = RequestOf(j);
    std::memcpy(r.handle, &f9c, 4);
    std::memcpy(r.handle + 4, &fa0, 4);
    r.flags = rf;
    if (!env.Request(0xb2464b0, r)) return false;
    if (!env.InputHeld()) env.Consume();
    return true;
  }

  if (env.TrackerTarget() || env.EntryClass(*dd) != kHeroDodgeAir) return TransitionSplineDodge(tm, kind, flags, data, w, env);
  if (!target && !entity && !(0.0f >= w.managerF1cf4) && !(w.managerFlags & 0x80)) return false;
  const Vec3 mv = env.MoverVelocity();
  if (!target && !entity && !(mv.y >= 0.0f) && !(w.moverF6e0 >= 0.5f)) return false;
  if (env.AirDodgeBlocked()) return true;
  if (needTarget) {
    if (!target) return false;
  } else if (!(flags >> 11 & 1) && env.TraversalDodge(entity)) {
    return true;
  }

  FallData j = JumpDataBase(w.airDodgeTypeId);
  j.size = 0xa5;
  j.f9a |= 1;
  j.flags |= 1;
  j.dir = abilities::JumpDataDirection(d, up);
  j.f74 = 1.0f;
  SetJumpType(j, uint32_t(type));
  j.vy = s.f14;
  j.hspeed = static_cast<const DodgeAirEntry&>(*dd).initialSpeed;
  j.gravity = s.gravity;
  j.jumpGravity = s.jumpGravity;
  j.f40 = vel;
  j.anim = s.anim;
  if (env.AssistMode()) j.flags |= 0x40;
  uint64_t handle = 0;
  uint8_t rf = 0;
  if (target) {
    handle = env.EntityHandle(target);
    rf |= 4;
  } else if (entity) {
    handle = env.EntityHandle(entity);
    rf |= 2;
  }
  if (flags & 0x80) rf |= 8;
  rf |= 1;
  if (data && data->f0c != 0x3e) j.f92 = uint8_t(data->f0c);
  JumpDodgeRequest r = RequestOf(j);
  std::memcpy(r.handle, &handle, sizeof handle);
  r.flags = rf;
  if (!env.Request(0xb2429f0, r)) return false;
  if (!env.InputHeld()) env.Consume();
  return true;
}

bool TransitionJumpDodgeOffWall(const TransitionManager& tm, const Vec3& normal, uint32_t type, float window,
                                bool force, uint32_t typeId, JumpDodgeOffWallEnv& env) {
  if (!force) {
    if (tm.f7c0 >> 5 & 1) return false;
    if (!(tm.f7d0 >> 14 & 1) && sf(-0.5f) > sf(normal.y)) return false;
    if (!env.Pressed(window)) return false;
  }
  const DodgeJumpEntry* e = env.DataOf(0x21);  // the wall entry for either type
  if (!e || !e->isEnabled) return false;
  const SwingJumpData s = SwingJumpFill(type, 0.0f, env);
  // The distance from the stick (0.9 full) between MinForwardStickSpeed and BaseTranslationDistance, over the jump.
  const sf t = Ramp(tm.f7d4, 0.0f, FloatFromBits(0x3f666666));  // .rdata 0x53059a8
  const sf time = sf(e->timeToFall) + e->timeToPeak;
  const sf speed = (t * (sf(e->baseTranslationDistance) - e->minForwardStickSpeed) + e->minForwardStickSpeed) / time;
  const XZ h = NormXZ_MaxZ0X(normal.x, normal.z);
  FallData j = JumpDataBase(typeId);  // 0x12e10f0: then +0x9c..+0xa3 and +0xa4 zero, size 0xa5
  j.size = 0xa5;
  j.flags |= 1;
  j.dir = abilities::JumpDataDirection({float(h.x), 0.0f, float(h.z)}, {0.0f, 1.0f, 0.0f});
  j.f74 = 1.0f;
  SetJumpType(j, type);
  j.anim = s.anim;
  j.vy = s.f14;
  j.hspeed = float(speed);
  j.gravity = s.gravity;
  j.jumpGravity = s.jumpGravity;
  JumpDodgeRequest r = RequestOf(j);
  if (type == 0x23) r.flags |= 0x40;
  if (!env.Request(r)) return false;
  if (!env.InputHeld()) env.Consume();
  return true;
}

bool TransitionRoll(TransitionManager& tm, float window, const Vec3* dir, uint32_t flags, const TransitionRollWorld& w,
                    TransitionRollEnv& env) {
  if (env.Parry()) return true;
  if (tm.f7c0 >> 10 & 1) return false;
  const bool press = (flags & 1) || env.Pressed(window) || env.InputQueued();
  const bool stickOk = !(flags & 0x100) || !(sf(0.0f) >= sf(tm.f7d4));
  const bool go = press && stickOk;
  const bool noVolume = (flags & 0x10) || (tm.f7c4 >> 23 & 1);
  bool roll = !(tm.f7c0 >> 11 & 1);
  const bool needTarget = flags >> 9 & 1;
  if (go) {
    if (env.Tm7a0()) return true;
    if (env.Tm110()) return true;
  }
  uint64_t handle = 0;
  if (!noVolume && go) handle = env.VolumeTarget(flags & 0x100);
  const void* target = env.Resolve(handle);
  const int32_t type = env.DodgeType(tm.f7d4);
  if (!TmGet<uint8_t>(tm, 0x85)) {
    if (type == 0x20) {
      if (target) {
        if ((handle >> 33 & 1) && env.JumpOver(target, true, flags)) return true;
        if (!needTarget && (handle >> 32 & 1) && env.JumpOver(target, false, flags)) return true;
      }
    } else if (type == 0x2b) {
      if (go && !needTarget && env.SplineDodge()) return true;
    } else if (uint32_t(type - 0x24) <= 2) {
      roll = false;
      if (env.TransitionJump(window, dir, flags)) return true;
    }
  }
  if (TmGet<uint8_t>(tm, 0xb8c)) return false;
  tm.jumpTime = w.frameTime;
  if ((flags & 8) || !go) return false;
  if (!noVolume && !(target && (handle >> 33 & 1))) {
    handle = env.VolumeTarget2(flags >> 8 & 1);
    target = env.Resolve(handle);
  }
  if (type == 0x2b && !needTarget && roll && env.SplineDodge()) return true;
  if (!target && !needTarget && env.DodgeToWall(flags)) return true;
  if (!roll) return false;
  if (needTarget && !target) return false;

  const bool stickOn = !(sf(w.stickMin) > sf(tm.f7d4));
  const int32_t rollType = RollType(target, stickOn ? tm.stick : Vec3{0.0f, 0.0f, 0.0f}, env);
  const DodgeGroundEntry& e = env.GroundEntry(rollType);
  Vec3 d;
  const Vec3 h = env.DirectionHint();
  if (NonZero(h.x) || NonZero(h.y) || NonZero(h.z)) d = env.DirectionHint();
  else d = e.noInputGoesBackward ? -tm.facing : tm.facing;
  if (dir) d = *dir;
  if (target && uint32_t(rollType - 2) <= 1) {
    // Away from the target in the plane, -facing when on it.
    const Vec3 p = env.EntityPos(target);
    const sf x = sf(tm.pos.x) - p.x, z = sf(tm.pos.z) - p.z;
    if (fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x)) > sf(0.0f)) {
      const XZ n = NormXZ_MaxZ0X(x, z);
      d = {float(n.x), 0.0f, float(n.z)};
    } else {
      d = -tm.facing;
    }
  } else if (target && rollType == 0x16) {
    // Across the line to the target, on the facing's side.
    const Vec3 p = env.EntityPos(target);
    const Vec3 to = Norm({float(sf(p.x) - tm.pos.x), 0.0f, float(sf(p.z) - tm.pos.z)});
    const Vec3 side = Norm({to.z, 0.0f, float(-sf(to.x))});
    const sf dot = (sf(side.y) * tm.facing.y + sf(side.x) * tm.facing.x) + sf(side.z) * tm.facing.z;
    d = dot >= sf(0.0f) ? side : -side;
  }
  if (stickOn && !(flags & 2)) d = tm.stick;
  d = env.DodgeDirection(d);
  RollRequest r;
  std::memset(&r, 0, sizeof r);
  r.typeId = w.typeId;
  r.size = 0x30;
  r.yaw = YawToByte(env.PlatformDir(d));
  r.type = rollType;
  r.flags = flags >> 6 & 1;
  if (target && (handle >> 33 & 1)) r.target = EntityIdBits(target);
  if (!env.Request(r)) return false;
  if (!env.InputHeld()) env.Consume();
  return true;
}

}  // namespace msm2::state

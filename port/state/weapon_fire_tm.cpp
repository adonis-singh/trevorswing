// HeroTransitionManager +0x688 0x112d0b0 (weapon transition), +0x690 0x112d2d0 (HeroStateStationaryFire request) and
// +0x698 0x112d360 (HeroStateAirFire request), from the disassembly (msm2/state_weapon_fire.h).
#include <cmath>
#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/math.h"
#include "msm2/state_ground_jump.h"
#include "msm2/state_weapon_fire.h"

namespace msm2::state {

bool TransitionWeapon(WeaponTmWords& tm, uint32_t frame, uint32_t flags, uint64_t cls, const uint8_t* data,
                      WeaponTransitionEnv& env) {
  if (env.TrackerBlocked()) return false;
  tm.fb70 = frame;
  const bool modeReady = env.WeaponMode() == 3 && (flags & 1) == 0;  // r14b
  const bool hasManager = env.HasManager();
  const bool managerReady = hasManager && env.ManagerReady();  // bpl
  const bool vf108 = hasManager && env.ManagerVf108();         // al (called with a manager even when not ready)
  if (!modeReady) return false;
  if (!(managerReady && vf108)) return false;
  if (data && cls && env.RequestState(cls, data)) return true;

  const uint32_t stance = env.Stance();
  bool taken;
  if (stance == kStanceAir || ((flags >> 1) & 1)) {
    taken = env.RequestAirFire();
  } else if (stance == kStanceStationary) {
    uint32_t slot = 0, handle = 0;
    env.SelectedSlot(&slot, &handle);
    bool skip = false;
    if (const uint64_t weapon = env.WeaponOf(handle)) {
      uint32_t f74;
      if (env.WeaponSlotF74(weapon, slot, &f74) && f74 == 0 && env.TmVf70()) skip = true;
    }
    if (skip) {
      env.ManagerDone();
      return true;
    }
    taken = env.RequestStationaryFire();
  } else if (stance == kStanceBeam) {
    taken = env.TmVf6a0();
  } else {
    return false;
  }
  if (!taken) return false;
  env.ManagerDone();
  return true;
}

bool TransitionStationaryFire(uint32_t typeId, StationaryRequestEnv& env) {
  if (!env.HasManager()) return false;
  StationaryFireData d;
  std::memset(&d, 0, sizeof d);
  TransitionDataInitBase(d.base);
  std::memcpy(d.base, &typeId, 4);
  d.base[4] = 0x2f;
  uint64_t q = 0;
  uint32_t handle = 0;
  env.SelectedSlot(&q, &handle);
  if (uint32_t(q >> 32) == 0) return false;
  d.weapon = handle;
  d.slot = uint32_t(q);
  return env.Request(d);
}

bool TransitionAirFire(uint8_t f801, const Vec3& pos, uint32_t typeId, AirFireRequestEnv& env) {
  if (f801 & 0x10) return false;
  if (!env.HasManager()) return false;
  uint64_t q = 0;
  uint32_t handle = 0;
  env.SelectedSlot(&q, &handle);
  if (uint32_t(q >> 32) == 0) return false;
  const uint64_t weapon = env.WeaponOf(handle);
  if (!weapon) return false;

  // The hero's velocity this frame: (position - last position - platform displacement) / dt per axis (1 / dt, 0 for a
  // non-positive dt), then its horizontal length with the scale-by-max norm. All arithmetic in the asm's operand order
  // (sf: NaN payloads follow the first source).
  const AirFireMover m = env.Mover();
  const sf inv = sf(0.0f) < sf(m.dt) ? sf(1.0f) / sf(m.dt) : sf(0.0f);
  const sf vx = inv * ((sf(m.pos.x) - sf(m.prevPos.x)) - sf(m.platDisp.x));
  const sf vy = inv * ((sf(m.pos.y) - sf(m.prevPos.y)) - sf(m.platDisp.y));
  const sf vz = inv * ((sf(m.pos.z) - sf(m.prevPos.z)) - sf(m.platDisp.z));
  const sf big = fmax_sse(fmax_sse(fabs_bits(vz), sf(0.0f)), fabs_bits(vx));
  const sf sc = sf(1.0f) / big;
  const sf sx = sc * vx, sz = sc * vz;
  const sf len = sqrt_ss(sz * sz + sx * sx);
  const sf hspeed = sf(0.0f) < big ? len * big : sf(0.0f);
  // vcomiss vy, 0 / ja: taken for an ordered vy > 0; else the mover's +0x6e0 must not be below 0.5 (an unordered
  // compare also continues).
  if (!(vy > sf(0.0f)) && 0.5f > m.f6e0) return false;

  FallData d = JumpDataBase(typeId);
  d.size = 0xb0;
  d.anim = 0x21fdeac3;
  const Vec3 aim = env.WeaponAim(weapon, uint32_t(q), pos);
  d.dir = abilities::JumpDataDirection({float(vx), 0.0f, float(vz)}, {0.0f, 1.0f, 0.0f});
  const Vec3 n = Norm({aim.x, 0.0f, aim.z});
  const float g = env.JumpGravity();
  d.gravity = g;
  d.jumpGravity = g;
  d.hspeed = float(hspeed);
  d.vy = float(vy);
  SetJumpType(d, 0x31);
  d.f30 = 0x93ecf2a;
  if (env.AssistMode()) d.flags |= 0x40;
  d.flags |= 1;
  AirFireData out;
  std::memcpy(out.raw, &d, sizeof out.raw);
  std::memset(out.raw + 0x9c, 0, 8);  // the null entity handle (0x34d2b30)
  std::memcpy(out.raw + 0xa4, &n, sizeof n);
  return env.Request(out);
}

}  // namespace msm2::state

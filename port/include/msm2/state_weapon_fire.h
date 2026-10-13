// MSM2's weapon (RB web shooter, gadgets) entry in the hero: HeroTransitionManager +0x688 0x112d0b0 (the weapon
// transition every state's CheckTransitions tries) and its two requests, +0x690 0x112d2d0 (HeroStateStationaryFire) and
// +0x698 0x112d360 (HeroStateAirFire). Recon: docs/re/web-shooter.md. The hero's components and the engine calls are
// behind the *Env interfaces, one virtual per MSM2 call (or per fixed call group, named where it is declared).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"

namespace msm2::state {

// Stance ids the weapon transition switches on (0xfb9650([cache+0x1f0])).
inline constexpr uint32_t kStanceAir = 0x17ea5606;         // HeroStateAirFire
inline constexpr uint32_t kStanceStationary = 0x28320e0e;  // HeroStateStationaryFire
inline constexpr uint32_t kStanceBeam = 0xa037459e;        // TM +0x6a0

// The TM fields 0x112d0b0 writes: +0xb70 = the frame value (global 0xc10e708).
struct WeaponTmWords {
  uint32_t fb70;
};

struct WeaponTransitionEnv {
  virtual ~WeaponTransitionEnv() = default;
  virtual bool TrackerBlocked() = 0;        // [[cache+0x250]+0x770] & 2: the whole transition is off
  virtual int32_t WeaponMode() = 0;         // 0x115c140([cache+0xd0]): +0x87c, else +0x878; 3 = a weapon is out
  virtual bool HasManager() = 0;            // [cache+0xd8] (the HeroWeaponManagerLocal) != null
  virtual bool ManagerReady() = 0;          // 0x115dd50(mgr): +0x914 in {1, 9} and the weapon resolves
  virtual bool ManagerVf108() = 0;          // mgr vf +0x108 (HeroWeaponManager 0x115ab10)
  // sm vf+0x50(cls, data): the caller's own request (ClassInfo RVA / pointer and data).
  virtual bool RequestState(uint64_t cls, const uint8_t* data) = 0;
  virtual uint32_t Stance() = 0;            // 0xfb9650([cache+0x1f0])
  // 0x115db00(mgr, &slot, &handle): the selected slot (+0x910, may step to the next slot of the same kind) and the
  // weapon handle (+0x918).
  virtual void SelectedSlot(uint32_t* slot, uint32_t* handle) = 0;
  virtual uint64_t WeaponOf(uint32_t handle) = 0;  // 0x3747290([cache+0xd0], handle): the weapon object or 0
  // 0x185a9b0(weapon, slot): the WeaponSlot (class 0x18b5f6c5) or none; its +0x74.
  virtual bool WeaponSlotF74(uint64_t weapon, uint32_t slot, uint32_t* f74) = 0;
  // TM vf+0x70(2, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0, 0, 0, 0): the stationary fire that skips the state.
  virtual bool TmVf70() = 0;
  virtual bool RequestStationaryFire() = 0;  // TM +0x690 0x112d2d0
  virtual bool RequestAirFire() = 0;         // TM +0x698 0x112d360
  virtual bool TmVf6a0() = 0;                // TM +0x6a0
  virtual void ManagerDone() = 0;            // 0x115e0e0(mgr): +0x920 = the u64 global 0xc10e6e0
};

// TM +0x688 0x112d0b0(tm, flags, cls, data): bit 0 of flags refuses (the weapon must not be in a state change), bit 1
// forces HeroStateAirFire; cls / data (both non-null) are the caller's own state request tried first (it then returns
// true without ManagerDone). frame: global 0xc10e708.
bool TransitionWeapon(WeaponTmWords& tm, uint32_t frame, uint32_t flags, uint64_t cls, const uint8_t* data,
                      WeaponTransitionEnv& env);

// HeroStateStationaryFire transition data (0x1371950 on TransitionData_InitBase, 0x2f bytes).
#pragma pack(push, 1)
struct StationaryFireData {
  uint8_t base[0x23];
  uint32_t anim;    // +0x23 0: OnEnter picks the clip; nonzero overrides it
  uint32_t weapon;  // +0x27 the weapon handle (mgr +0x918)
  uint32_t slot;    // +0x2b the weapon slot (mgr +0x910)
};
#pragma pack(pop)
static_assert(sizeof(StationaryFireData) == 0x2f && offsetof(StationaryFireData, weapon) == 0x27);

struct StationaryRequestEnv {
  virtual ~StationaryRequestEnv() = default;
  virtual bool HasManager() = 0;  // [[cache+0x658]+0xd8] != null
  // 0x115db00(mgr, &q, &handle): q is the u64 (+0x910, +0x914); handle +0x918.
  virtual void SelectedSlot(uint64_t* q, uint32_t* handle) = 0;
  virtual bool Request(const StationaryFireData& d) = 0;  // sm vf+0x50(HeroStateStationaryFire 0xb2523b0, &d)
};
// TM +0x690 0x112d2d0.
bool TransitionStationaryFire(uint32_t typeId, StationaryRequestEnv& env);

// HeroStateAirFire transition data: the jump base (0x12dec80, 0x9c bytes, type id global 0xb23935c) with the entity
// handle (+0x9c, null) and the weapon's aim direction (+0xa4); 0xb0 bytes (0x12213b0).
struct AirFireData {
  uint8_t raw[0xb0];
};

// The mover words 0x112d360 reads ([cache+0xf8]).
struct AirFireMover {
  Vec3 pos;        // +0x2d4
  Vec3 platDisp;   // +0x304
  Vec3 prevPos;    // +0x3c4
  float dt;        // +0x44c
  float f6e0;      // +0x6e0
};

struct AirFireRequestEnv {
  virtual ~AirFireRequestEnv() = default;
  virtual bool HasManager() = 0;
  virtual void SelectedSlot(uint64_t* q, uint32_t* handle) = 0;  // 0x115db00
  virtual uint64_t WeaponOf(uint32_t handle) = 0;                 // 0x3747290([cache+0xd0], handle)
  virtual AirFireMover Mover() = 0;                               // [cache+0xf8]
  // weapon vf+0x418 (WeaponGame 0x1858a20 / 0x131): the aim direction from the hero position toward the weapon's
  // target for slot; returns the first and third words (the horizontal aim).
  virtual Vec3 WeaponAim(uint64_t weapon, uint32_t slot, const Vec3& from) = 0;
  virtual float JumpGravity() = 0;      // 0xf2fcf0(actor [tm+0x10])
  virtual bool AssistMode() = 0;        // 0x1138d30(tm)
  virtual bool Request(const AirFireData& d) = 0;  // sm vf+0x50(HeroStateAirFire 0xb2392e0, &d)
};
// TM +0x698 0x112d360. f801: TM +0x801 (bit 4: off); pos: TM +0x710; typeId: global 0xb23935c.
bool TransitionAirFire(uint8_t f801, const Vec3& pos, uint32_t typeId, AirFireRequestEnv& env);

}  // namespace msm2::state

// HeroStateAimModeIdle: standing with the aim mode on (LT), HeroStateIdle with overrides, and its request TM +0x298
// (docs/re/abilities/slingshot.md "Aim mode"). Processor 0xb24ed40 (0x170, Idle's image), vtable 0x545dcd0; driver
// HeroStateAimModeIdleLocal 0xb24ee40 (0x188), vtable 0x545ddf8. Their batches differ from Idle's: the processor's
// 0x13570e0 only sets the graph rate (no update vf20), the driver's first 0x1357800 builds no message (no phase A,
// so vf19 does not run from it); the second 0x1357880 is Idle's phase B 0x13649f0.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_idle.h"

namespace msm2::state {

constexpr uint32_t kAimModeIdleClass = 0xb24ed40;

// HeroTransitionManager +0x298 0x110f3c0(tm, anim, force): HeroStateAimModeIdle with the data 0x13571d0 (IdleData,
// type id u32 0xb24edbc), anim into +0x2f with flags bit 3. Refused by TM +0x801 bit 4, the aim off ([cache+0x128]
// +0x68 == 0), +0x7c4 bit 6, +0x84 bit 2, +0x800 bit 1, a combat action that blocks, the stick past stickMin (unless
// force) and the state already being AimModeIdle.
struct TmAimIdleEnv {
  virtual bool CombatBlocks() = 0;   // [cache+0xd0] set, a = 0x115bac0(it, 0) set and a vf+0x3d8()
  virtual bool InAimModeIdle() = 0;  // [0xb223c48] set and ClassInfo_IsA 0x29ba530(it, 0xb24ed40)
  virtual bool Request(const IdleData& d) = 0;  // [tm+0x50] vf+0x50(0xb24ed40, &d)
};
// aimType: [[tm+0x658]+0x128] +0x68; stickMin: .data 0x99c1820; typeId: u32 0xb24edbc.
bool TransitionAimModeIdle(const TransitionManager& tm, int32_t aimType, uint32_t anim, bool force, float stickMin,
                           uint32_t typeId, TmAimIdleEnv& env);

// Callees of the processor overrides; [cache] is +0xf0, the combat component [cache+0xd0].
struct AimModeIdleProcEnv {
  virtual void IdleOnEnter(const IdleData& d) = 0;  // HeroStateIdle vf11 0x1360320
  virtual void IdleOnExit() = 0;                    // vf13 0x1360860
  virtual void CombatSet888(uint8_t v) = 0;         // 0x115ca20([cache+0xd0], v): +0x888 = v, the component unchecked
  virtual void CombatAim(int32_t v) = 0;            // 0x115cbb0([cache+0xd0], v): +0x87c = v, +0x884 = u32 0xc10e708
  virtual bool HasGraph() = 0;                      // [cache+0x50]
  virtual void SetGraphRate(float rate) = 0;        // 0x28ce590(graph, rate, 0)
  virtual bool Layer0Instance() = 0;                // Handle_Get(graph +0x70), 0x28b6720(0xba9da60, h) != null
  virtual void InstFlag(uint32_t hash) = 0;         // 0x28daca0(that instance, hash, 1)
  virtual bool HasCombat() = 0;                     // [cache+0xd0]
  virtual void CombatAimEnd() = 0;                  // 0x115b440(it): +0x87c = 0, +0x880 = u32 0xc10e708
  virtual bool WeaponFiring() = 0;                  // 0x115c720([cache+0xd0]): the actor has HeroWeaponStateFiring
  virtual bool IsClip(uint32_t anim) = 0;           // 0x3258070(actor, anim, 1)
};

void AimModeIdleProcOnEnter(const IdleData& d, AimModeIdleProcEnv& env);           // vf11 0x1356ed0
void AimModeIdleProcOnExit(AimModeIdleProcEnv& env);                               // vf13 0x1356f10
uint32_t AimModeIdleProcAnim(const IdleProc& p, int32_t mode, AimModeIdleProcEnv& env);  // vf25 0x1356fd0
// vf26 0x1357060: 1 for mode 3, else the game time scale (.data 0x9f97430) within [0.1, 1].
float AimModeIdleProcBlend(int32_t mode, float timeScale);
// The processor batch 0x13570e0's graph rate: 1 / (time scale * the state's +0x18 scale) when that is in (0, 1),
// else 1.
float AimModeIdleProcRate(float timeScale, float stateScale);

struct AimModeIdleDriver {
  IdleDriver idle;        // HeroStateIdleLocal (0x180)
  uint32_t combat;        // +0x180 [[cache+0xd0]+0x1c]: the combat component's handle
  uint8_t pad184[4];
};
static_assert(offsetof(AimModeIdleDriver, combat) == 0x180 && sizeof(AimModeIdleDriver) == 0x188);

// Callees of the driver overrides; [cache] is +0x128, the TM +0x110.
struct AimModeIdleDriverEnv {
  virtual void IdleOnEnter(const IdleData& d) = 0;  // HeroStateIdleLocal vf11 0x1363450
  virtual uint32_t CombatHandle() = 0;              // [[cache+0xd0]+0x1c], the component unchecked
  virtual void TargetTick() = 0;                    // 0xfc6450([cache+0x208], 0.0)
  virtual void IdleMotion(float dt) = 0;            // vf19 0x13636a0 on the message
  virtual bool CombatResolve(uint32_t h) = 0;       // 0x29bd7b0(&h) != null
  virtual bool CombatAction() = 0;                  // 0x115bac0(that, 0) != null
  virtual bool ActionAims() = 0;                    // 0x185aa00(that action) != null with +0xb8 set
  virtual Vec3 Vf24() = 0;                          // +0xc0 0x1357340
  virtual void MessageSet(uint32_t hash, const void* v, uint32_t size) = 0;
  virtual bool WeaponReady() = 0;                   // 0x115e000([cache+0xd8])
  virtual bool IdleTransitions() = 0;               // HeroStateIdleLocal vf20 0x1363bf0
  // vf+0x70 TransitionRun 0x1103340(2, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool TmRun() = 0;
  virtual int32_t AimType() = 0;                    // [[cache+0x128]+0x68]
  virtual float TimeInState() = 0;                  // State_TimeInState 0x3673d70
  virtual int32_t CombatStance() = 0;               // [[cache+0x2a8]+0x50], the component unchecked
  virtual bool GraphHas(uint32_t anim) = 0;         // 0x28cd810([cache+0x50], anim)
  // vf+0x68 TransitionIdle 0x1103080(1, 0, 0, anim != 0, anim, null, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool TmIdle(uint32_t anim) = 0;
};

void AimModeIdleDriverOnEnter(AimModeIdleDriver& d, const IdleData& data, AimModeIdleDriverEnv& env);  // vf11 0x13572f0
// vf13 0x1357330 is HeroStateIdleLocal vf13 0x13635d0 (a jump).
void AimModeIdleDriverMotion(const AimModeIdleDriver& d, float dt, AimModeIdleDriverEnv& env);  // vf19 0x1357560
bool AimModeIdleDriverTransitions(AimModeIdleDriverEnv& env);                        // vf20 0x1357600
bool AimModeIdleDriverExit(AimModeIdleDriverEnv& env);                               // vf21 0x1357640

// vf24 0x1357340: the camera's facing (the camera actor's when [cm+0x1a8] resolves) in the hero's horizontal plane,
// normalized, then 0xf31e30(actor, &dir, &b = the hero's row 2, 0, 0, 0, 0, 0.7, 0), whose b replaces it on a hit.
struct AimModeIdleFacingEnv {
  virtual Vec3 CameraFacing() = 0;                  // [cache+0x108] vf+0x78(&tmp) +0x18
  virtual const Mat4* CameraActorMatrix(bool* found) = 0;  // 0x28a8970([cm+0x1a8]): *found, then [it] or null
  virtual const Mat4* ActorMatrix() = 0;            // [actor], null without (0xa019980 then)
  virtual bool Probe(const Vec3& dir, Vec3* b) = 0; // 0xf31e30
};
Vec3 AimModeIdleDriverFacing(AimModeIdleFacingEnv& env);

}  // namespace msm2::state

// HeroStateAirFire (processor ClassInfo 0xb2392e0, vtable 0x5446c58) and HeroStateAirFireLocal (0xb2393e0, vtable 0x5447038):
// the hero's state while the RB web shooter fires in the air. A HeroStateJump family member (state_air.h): only the overrides
// below are AirFire's own; everything else is the Jump code. Recon: docs/re/web-shooter.md. Every MSM2 call is a virtual on the
// *Env interfaces, one per call, the MSM2 function in the comment.
#pragma once
#include <cstddef>
#include <cstdint>

#include <vector>

#include "msm2/assets.h"
#include "msm2/math.h"
#include "msm2/state_air.h"
#include "msm2/state_air_motion.h"

namespace msm2::state {

// HeroAirFireData (reflect.tsv, 0x28): one entry of HeroGadgetConfig.AirFireData (+0x48), chosen by the number of web shooter charges
// (or by the actor's HeroAirFireDataOverrideArray component 0xb1f6700).
struct AirFireStep {
  float maxSpeed;        // +0x08 thrust / gravity changes only apply below this vertical speed
  float startThrust;     // +0x0c
  float endThrust;       // +0x10
  float thrustTime;      // +0x14
  float startGravity;    // +0x18 (its magnitude)
  float gravityTime;     // +0x1c
  float timeScaleUndo;   // +0x20
};

// HeroGadgetConfig.AirFireData (+0x48) from the install, the rows AirFireSelectStep indexes by charges. A row's missing fields keep
// HeroAirFireData's constructor defaults (vf10 0x1f2a2b0: zeros, timeScaleUndo 1.0).
std::vector<AirFireStep> LoadAirFireSteps(const assets::Archives& archives);

// The processor adds nothing to HeroStateJump's 0x498 bytes; +0x474 bits 0 and 6 are cleared on enter.
struct AirFireProcEnterEnv {
  virtual ~AirFireProcEnterEnv() = default;
  virtual void OwnerSetMode3() = 0;                  // 0x115ca20([cache+0xd0], 3)
  virtual void OwnerSetMode1() = 0;                  // 0x115cbb0([cache+0xd0], 1)
  virtual void SetTag(uint32_t var, uint32_t tag) = 0;  // 0x28ce990([cache+0x50], var, tag)
  virtual void SetStance(uint32_t stance) = 0;       // 0xfbb0a0([cache+0x1f0], stance)
  virtual void JumpProcOnEnter() = 0;                // HeroStateJump_OnEnter 0x12db620(this, request)
  virtual void SetGraphSpeed(float s) = 0;           // 0x28ce590([cache+0x50], s, 0)
};
// vf11 0x1221130.
void AirFireProcOnEnter(uint8_t& f474, AirFireProcEnterEnv& env);

struct AirFireProcExitEnv {
  virtual ~AirFireProcExitEnv() = default;
  virtual void JumpProcOnExit() = 0;  // HeroStateJump_OnExit 0x12dc930
  virtual bool HasOwner() = 0;       // [cache+0xd0] != null
  virtual void OwnerClear() = 0;     // 0x115b440: +0x87c = 0, +0x880 = the frame value
};
// vf13 0x12211e0.
void AirFireProcOnExit(AirFireProcExitEnv& env);

#pragma pack(push, 1)
struct AirFireLocal {
  JumpLocal jump;       // 0x3a0
  uint32_t entity;      // +0x3a0 the request's +0x9c handle id (0x34d2e50): the weapon's target
  Vec3 aim;             // +0x3a4 horizontal direction to the target; the request's +0xa4 direction at first
  uint32_t charges;     // +0x3b0 [[cache+0x1f0]+0x11c] (1 for 0): the step row in use
  float maxSpeed;       // +0x3b4 AirFireStep.maxSpeed
  float thrust;         // +0x3b8 the thrust, from startThrust along the slope
  float thrustSlope;    // +0x3bc (endThrust - startThrust) / thrustTime (0 without a time)
  float thrustTime;     // +0x3c0 remaining thrust time
  float gravity;        // +0x3c4 |startGravity|
  float gravityTime;    // +0x3c8 remaining time of the changed gravity
  float fireTime;       // +0x3cc time in state while the weapon was not busy
  float timeScaleUndo;  // +0x3d0 1.0 on init, then the step's
  float vyRate;         // +0x3d4 saved vertical speed / the weapon's frame ratio
  uint8_t flags;        // +0x3d8 bit 0 thrust active, bit 1 the event ran
  uint8_t pad3d9[7];
};
#pragma pack(pop)
static_assert(sizeof(AirFireLocal) == 0x3e0 && offsetof(AirFireLocal, entity) == 0x3a0 &&
              offsetof(AirFireLocal, charges) == 0x3b0 && offsetof(AirFireLocal, thrustTime) == 0x3c0 &&
              offsetof(AirFireLocal, fireTime) == 0x3cc && offsetof(AirFireLocal, flags) == 0x3d8);

// 0x1222630(this, dt, force): the step row for the current charges.
struct AirFireStepEnv {
  virtual ~AirFireStepEnv() = default;
  virtual uint32_t Charges() = 0;  // [[cache+0x1f0]+0x11c]
  // The actor's HeroAirFireDataOverrideArray component (class 0xb1f6700: list +0x48, count +0x58), else
  // 0x107db70([cache+0x80]) (HeroGadgetConfig: list +0x48, count +0x50). Returns the count (0: no row).
  virtual uint32_t StepCount() = 0;
  virtual AirFireStep Step(uint32_t index) = 0;  // 0x2582e60 / 0x1f29960(list, index)
};
void AirFireSelectStep(AirFireLocal& l, bool force, AirFireStepEnv& env);

// What vf60 obtains beyond the state's own words (also what the air motion's vf60 slot calls, port/state/air_motion.cpp).
struct AirFireVf60Env {
  virtual ~AirFireVf60Env() = default;
  virtual bool Cache0xb0(uint32_t a) = 0;   // 0x1100990([cache+0xb0], a): the time-scale channel a (4: the shot's slow motion) is running
  virtual float ActorTimeScale() = 0;       // [actor+0x90]
  virtual void BaseGravity(Vec3* fin, float dt) = 0;  // HeroStateJumpLocal_Gravity 0x12eea60(this, fin, dt)
  virtual float JumpGravity() = 0;          // 0xf2fcf0(actor)
};

// The message listener 0x1222150 and the OnExit's focus release: [cache+0x178] and the camera's two entities.
struct AirFireEventEnv {
  virtual ~AirFireEventEnv() = default;
  virtual uint32_t CameraHandle(int which) = 0;  // [[cache+0x108]+0x1a8 / +0x1ac]
  virtual uint64_t Entity(uint32_t handle) = 0;   // 0x28a8970(&handle)
  virtual uint64_t FocusComponent(uint64_t entity) = 0;  // the entity's component 0xc1fe940 or 0
  virtual void Cache178Set() = 0;        // 0x10b9400([cache+0x178], 1, -1.0)
  virtual void FocusSet(uint64_t comp) = 0;        // 0x33341a0(comp, 0.3)
};

struct AirFireLocalEnv : AirFireStepEnv, AirFireVf60Env, AirFireEventEnv {
  // vf10
  virtual void JumpInit() = 0;  // 0x12e7c20(this)
  // vf11 OnEnter
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // 0x34d2e50
  virtual Vec3 ActorForward() = 0;     // row 2 of [[this+0x10]] (0xa019980 without a transform)
  virtual void JumpOnEnter() = 0;      // HeroStateJumpLocal_OnEnter 0x12e82d0(this, request)
  virtual void PickerSet() = 0;        // 0xfc6630([cache+0x208], 1, 0, 0)
  virtual void Cache110Range() = 0;    // 0x103b840([cache+0x110], -20, -20, 1)
  virtual void Listen() = 0;           // 0x29b9ef0(this, {0x1222150, 0, 0, global 0xc277718, 0, 0x10101})
  // vf13 OnExit
  virtual void JumpOnExit() = 0;       // HeroStateJumpLocal OnExit 0x12e8050(this, next)
  virtual bool HasManager() = 0;       // [cache+0xd8] != null
  virtual void ManagerExit() = 0;      // 0x115d990(mgr)
  virtual bool HasCache208() = 0;      // [cache+0x208] != null
  virtual void Cache208Exit() = 0;     // 0xfc5da0
  virtual bool HasCache178() = 0;      // [cache+0x178] != null
  virtual void Cache178Exit() = 0;     // 0x10b6c30
  virtual void Cache110Exit() = 0;     // 0x10390a0([cache+0x110])
  virtual bool HasCamera() = 0;        // [cache+0x108] != null
  virtual void FocusRelease(uint64_t comp) = 0;    // 0x33336a0(comp), 0x3333fe0(comp, 0.1, 1.0)
  // vf12 CheckTransitions
  virtual bool ManagerFiringOver() = 0;  // 0x115e000([cache+0xd8]) (vf25)
  virtual float TimeInState() = 0;       // 0x3673d70(this)
  virtual bool Tm688() = 0;              // TM +0x688(2, 0, 0)
  virtual bool JumpChecks() = 0;         // 0x12e8950
  virtual bool JumpVf26() = 0;           // 0x12e9dc0
  virtual bool JumpVf29() = 0;           // 0x12ea620
  virtual float MoverF6dc() = 0;         // [cache+0xf8] +0x6dc
  // batch A
  virtual bool EntityPosition(uint64_t entity, Vec3* pos) = 0;  // [entity]: false without a transform (the far default)
  virtual Vec3 ActorPosition() = 0;      // 0x29ba760(this)
  virtual bool OwnerFlag() = 0;          // 0x115c720([cache+0xd0])
  virtual void DriverUpdate(float dt) = 0;  // 0x29ba030(this, 0xb2393e0, 0, dt)
};

// Globals vf60 reads: the doubles at 0xc10e6a0 / 0xc10e6e8 (game frame timing).
struct AirFireGlobals {
  double d6a0, d6e8;
};

// vf10 0x1221660.
void AirFireLocalInit(AirFireLocal& l, AirFireLocalEnv& env);
// vf11 0x1221690. request: the transition data (+0x9c handle, +0xa4 direction).
void AirFireLocalOnEnter(AirFireLocal& l, const uint8_t* request, AirFireLocalEnv& env);
// vf13 0x1221800. next: the next state's ClassInfo RVA (0 none).
void AirFireLocalOnExit(AirFireLocal& l, uint64_t next, AirFireLocalEnv& env);
// vf25 0x1221c70.
bool AirFireVf25(AirFireLocal& l, AirFireLocalEnv& env);
// vf26 0x1221d10, vf27 0x1221cc0, vf29 0x1221d50.
bool AirFireVf26(AirFireLocal& l, AirFireLocalEnv& env);
bool AirFireVf27(AirFireLocal& l, AirFireLocalEnv& env);
bool AirFireVf29(AirFireLocal& l, AirFireLocalEnv& env);
// vf12 0x1221990 (the Jump CheckTransitions after it).
bool AirFireLocalCheck(AirFireLocal& l, AirFireLocalEnv& env);
// vf60 0x1221a60(this, fin, dt).
void AirFireVf60(AirFireLocal& l, Vec3* fin, float dt, const AirFireGlobals& g, AirFireVf60Env& env);
// The batch A body 0x1221dc0 for one instance (dt already scaled by the batch: dt x +0x18).
void AirFireLocalBatchStep(AirFireLocal& l, float dt, AirFireLocalEnv& env);
// Batch A 0x1221dc0(list, n, dt): the running (+0x25 bit 0 set, bit 1 clear) instances. Both bits are State's flags.
void AirFireLocalBatchA(AirFireLocal* const* list, int n, float dt, AirFireLocalEnv& env);
// The message listener 0x1222150.
void AirFireLocalEvent(AirFireLocal& l, AirFireEventEnv& env);

// vf41 0x12eb300 of a HeroStateAirFireLocal (`d` is the start of a 0x3e0-byte driver, its AirFireLocal tail at +0x3a0): the Jump air motion
// with vf60 0x1221a60 in the vf60 slot (the thrust and gravity of the step row around the Jump gravity).
void AirMotionAirFire(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env, AirFireVf60Env& calls,
                      const AirFireGlobals& globals);

}  // namespace msm2::state

// HeroTransitionManager TransitionGroundJump 0x110f620 (TM vf+0x2a8): the jump off the ground. The ground states
// call it with their own type and flags (Idle vf20 0x1363bf0: 3, 0x22; Run vf45 0x1305920: 0 or 1, 0x22 with an
// override; JumpLand 0x12e6910: 0x33, 0x8002). It picks the jump type and SwingJumpData (0xf3ba60), the speed from
// the mover and HeroJumpSpeedData, runs the charge launch 0x1135770, then requests HeroStateJump (0xb245e90)
// and sets the tracker's release blend.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_wall_attach_jump.h"

namespace msm2::state {

// 0x12dec80 JumpData_Ctor on 0x3674cd0: the HeroStateJump request defaults (typeId: global 0xb245f0c).
FallData JumpDataBase(uint32_t typeId);
// 0x12df2d0 JumpData_SetType: type 0x2a is stored as 3 with flag 0x100.
void SetJumpType(FallData& d, uint32_t type);

// The calls of 0xf3ba60 besides the motion part (JumpSwingData).
struct SwingJumpFillEnv {
  virtual JumpMotionConfig MotionConfig(uint32_t type) = 0;  // 0xf3c0d0(actor, type)
  virtual float StickInput() = 0;                    // 0x144da50(actor, 0, 0x4453c00, 0x73420c96, 0), type 0x1c
  virtual uint32_t TraversalAnim(uint32_t offset) = 0;  // [0x107db10([traversal component +0x80]) + offset]
  virtual bool OverrideAnim(uint32_t* anim) = 0;     // component 0xb1f3fb0 +0x48 (type 0x2a), false without it
  virtual float HeroGravity() = 0;                   // 0xf2fcf0(actor)
};

// 0xf3ba60(actor, type, &d, height) on d = SwingJumpData_Ctor 0xf3b840: the per-type anim switch, then JumpSwingData.
SwingJumpData SwingJumpFill(uint32_t type, float height, SwingJumpFillEnv& env);

// HeroJumpSpeedData fields 0x110f620 reads (0xf3c610(actor, type)).
struct GroundJumpSpeed {
  float fullSpeed;  // +0x10 horizontal speed at full stick
  float minSpeed;   // +0x28
  float maxSpeed;   // +0x2c, negative: no limit
};

// The request for HeroState 0xb249ee0 when the tracker holds a target (0x1317c20 on 0x119e0f0 on 0x3674cd0).
struct TrackerJumpRequest {
  uint32_t typeId;       // +0x00 global 0xb22e03c
  uint8_t size;          // +0x04 0x38
  uint8_t base05[0x1f];  // +0x05 TransitionData base: zero, except +0x1d..+0x20 and +0x23 not written
  float f24, f28, f2c;   // +0x24 0, 1, 0
  uint32_t anim;         // +0x30 the type 0x2b SwingJumpData anim, 0x82c8c6a0 when that is 0
  uint32_t f34;          // +0x34 0xeef2044b
};
static_assert(offsetof(TrackerJumpRequest, f24) == 0x24 && offsetof(TrackerJumpRequest, anim) == 0x30 &&
              sizeof(TrackerJumpRequest) == 0x38);
// 0x1317c20: the defaults above.
TrackerJumpRequest TrackerJumpBase(uint32_t typeId);

// Fields of the hero's other objects 0x110f620 reads directly.
struct GroundJumpWorld {
  bool cache1c0;     // HeroPointerCache +0x1c0 non-null: no 0x2e4afd95 event, and TM +0x7c0 bit 5 gates the jump
  bool moverAir;     // MoverStandard +0x45c
  float groundGap;   // MoverStandard +0x6dc
  float charge;      // HeroTraversalTracker +0x2fc
  float stickMin;    // global 0x99c181c
  uint32_t typeId;   // global 0xb245f0c (HeroStateJump data)
  uint32_t trackerJumpTypeId;  // global 0xb22e03c
};

struct GroundJumpEnv : SwingJumpFillEnv {
  virtual bool JumpPressed(float window) = 0;   // 0x1056720([tm+0x60], 0xd69724b0, window, 0, 0)
  virtual bool InputBuffered() = 0;             // [tm+0x48]+0x50: 0x29e1050, then 0x29df0e0; false without
  virtual int32_t DebugChargeAction() = 0;      // 0x381260(0xac3d400, 0xb), 0 when unbound
  virtual bool ActionDown(uint32_t action) = 0;  // 0x1056910([tm+0x60], action, 1)
  virtual bool ChargeReady() = 0;               // 0xf30f00(tracker)
  virtual bool JumpPressedAlt() = 0;            // 0x10569d0([tm+0x60], 0xd69724b0, 0.2, 0.2, 0, 0)
  virtual bool TargetInRange() = 0;             // 0x1087f70([HeroPointerCache+0x168])
  // 0xfaf800([HeroPointerCache+0x1e8], &zero); with a hit, tm vf+0x138(0x28a8970(entry), 1, 0). True: taken.
  virtual bool VolumeJump() = 0;
  virtual bool ComboModes24() = 0;              // [HeroPointerCache+0x78]: 0x1069280 == 2 && 0x1069210 == 4
  virtual bool ChargeState() = 0;               // tm vf+0x5c0
  virtual void TrackerStickAssist() = 0;         // 0xf330b0(tracker), tracker::DefaultStickAssist
  virtual bool TrackerTarget() = 0;             // 0xf310a0(tracker): handle +0xfc resolves
  virtual int32_t TrackerMode() = 0;            // 0xf30360(tracker): +0x100
  virtual bool RequestTrackerJump(const TrackerJumpRequest& r) = 0;  // [tm+0x50] vf+0x50(0xb249ee0, &r)
  virtual GroundJumpSpeed SpeedConfig(uint32_t type) = 0;           // 0xf3c610(actor, type)
  virtual Vec3 PlanarVelocity() = 0;            // 0x1137960(mover +0x2bc, &v, 0, 1)
  virtual Vec3 NormalVelocity() = 0;            // 0x1137ac0(mover +0x2bc, &v, 0, 1)
  virtual Vec3 MoverVf78() = 0;                 // [HeroPointerCache+0xf8] vf+0x78(&v)
  virtual bool ChargeLaunch(SwingJumpData& d, float force) = 0;  // 0x1135770(tm, &d, force)
  virtual void Event(uint32_t hash) = 0;        // 0x2a3eea0(0xbb51c20, hash, hero handle 0x29ba730, ...)
  virtual bool RequestJump(const FallData& d) = 0;  // [tm+0x50] vf+0x50(0xb245e90, &d)
  virtual void SetReleaseBlend(float a, float b) = 0;  // 0xf33110(tracker, a, b)
  virtual void SetF3d0(float x) = 0;            // 0xf332d0(tracker, x)
  virtual void SetF3d8(float x) = 0;            // 0xf32890(tracker, x)
  virtual void SetF3f0(float x) = 0;            // 0xf32d20(tracker, x)
  virtual bool InputHeld() = 0;                 // [tm+0x50] byte +0xe38
  virtual void Consume() = 0;                   // 0x1056b90([tm+0x60], 0xd69724b0, 0.0, 0, 0)
};

// 0x110f620(tm, type, flags, dir, data, window). Writes tm +0xa8c (flag 2) only.
bool TransitionGroundJump(TransitionManager& tm, uint8_t type, uint32_t flags, const Vec3* dir, const SwingJumpData* data,
                          float window, const GroundJumpWorld& w, GroundJumpEnv& env);

// ---- the Run state's jump: HeroStateRun vf45 0x1305920 -----------------------------------------------

struct RunJumpIn {
  bool sprint;        // Run +0x241
  bool cache1c0;      // HeroPointerCache +0x1c0 non-null
  Vec3 move;          // Run +0x24c move vector, length 1 at full stick
  Vec3 facing;        // Run +0x158
  float maxAngle;     // HeroTraversalConfig +0x1cd0, degrees between move and facing for the sprint jump
  float sprintMove;   // HeroTraversalConfig +0x1cd4, move along facing where the speed blend starts
};

struct RunJumpEnv {
  virtual bool Blocked() = 0;           // [HeroPointerCache+0x60] vf+0x70(6)
  virtual Vec3 MoverVelocity() = 0;     // [HeroPointerCache+0xf8] vf+0x80(&v, 0)
};

// What vf45 passes to TransitionGroundJump (flags 0x22, no direction, window 0.2): the type (1: sprint jump) and
// the override data (SwingJumpData_Ctor, +0x04 anim, +0x10 horizontal speed).
struct RunJump {
  uint8_t type;
  SwingJumpData data;
};
RunJump RunJumpRequest(const RunJumpIn& in, RunJumpEnv& env);

// HeroTraversalConfig SprintJumpMomentum +0x1cc0..+0x1ccc.
struct SprintMomentumConfig {
  float build, decay;       // per second
  float turnMin, turnMax;   // degrees per second: the turn rate ramp from building to decaying
};
// Run's motion processor 0x1308910, inline at 0x1309455 (and the same at 0x130a240), while sprinting and Run +0x144
// != 3 (else +0x24c = 0): the new +0x24c from the old one, this frame's displacement and the actor's forward (row 2
// of 0x3967b0). Run OnEnter 0x13022e0 zeroes +0x24c unless OnExit 0x1302bf0 saved it for a Run -> Run restart.
Vec3 SprintMomentum(const Vec3& momentum, const Vec3& disp, const Vec3& forward, float dt, const SprintMomentumConfig& c);

}  // namespace msm2::state

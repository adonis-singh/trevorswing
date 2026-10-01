// Air tricks: HeroTransitionManager::TransitionAirTrick 0x1133780 (HTM slot 257, +0x808) and the
// HeroStateAirTrick2 processor: trick direction 0x12c3750, chain and clip selection 0x12c3350, chain trick
// 0x12c30d0, clip variable 0x12c3a20. Layouts of MSM2 v1.131.0.0. docs/re/abilities/air-tricks.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/camera_target.h"
#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_air.h"
#include "msm2/state_fall_enter.h"

namespace msm2::abilities {

constexpr uint32_t kClassHeroStateAirTrick2 = 0xb242f10;  // image offset of the ClassInfo
constexpr uint32_t kTmTrickBlock = 0x7c4;      // uint32: bit 11 refuses the trick
constexpr uint32_t kTmTrickRequested = 0xb02;  // uint8: trick mode (X) held longer than 0.07 s
constexpr uint32_t kTrickClipVar = 0xfb7ab66d;   // AnimGraph variable set by 0x12c3a20
constexpr uint32_t kTrickRangeKey = 0x2c38e1a9;  // EntityConfig_Range key: < 0 makes the clip chainable

// HeroStateAirTrick2 transition data: 0x12c2aa0 = jump data 0x12dec80 + 8 bytes (0xa4 bytes).
struct AirTrickData {
  uint32_t typeId;       // +0x00 global 0xb242f8c
  uint8_t size;          // +0x04 0xa4
  uint8_t base05[0x18];  // +0x05 TransitionData base 0x3674cd0: zero
  uint8_t f1d[4];        // +0x1d not written
  uint8_t f21, f22;      // +0x21 zero
  uint8_t f23;           // +0x23 not written
  uint8_t animRef[8];    // +0x24 zero
  uint32_t anim, f30;    // +0x2c zero
  Vec3 dir;              // +0x34 horizontal direction (0x12ded50 with up (0, 1, 0))
  Vec3 f40;              // +0x40 descriptor +0x40
  Vec3 f4c;              // +0x4c zero
  float vy;              // +0x58 descriptor +0x14, else TM velocity y
  float hspeed;          // +0x5c descriptor +0x10, else TM horizontal speed
  float gravity;         // +0x60 descriptor +0x18, else hero gravity
  float jumpGravity;     // +0x64 descriptor +0x1c, else min(hero gravity, 20)
  float f68, f6c;        // +0x68 zero
  float minStartY;       // +0x70 -1e30
  float f74;             // +0x74 TM +0x7d4
  float f78;             // +0x78 zero
  float f7c, f80;        // +0x7c -1
  float f84;             // +0x84 1e30
  float f88;             // +0x88 -1
  float f8c;             // +0x8c zero
  uint8_t f90;           // +0x90 zero
  uint8_t type;          // +0x91 jump type 0x38
  uint8_t id;            // +0x92 descriptor +0x0c
  uint8_t f93;           // +0x93 not written
  uint16_t flags;        // +0x94 bit 0 set
  uint8_t f96;           // +0x96 zero
  uint8_t trk97;         // +0x97 0xff
  uint8_t f98, f99;      // +0x98 zero
  uint8_t f9a;           // +0x9a bits 0..1 cleared, rest not written
  uint8_t f9b;           // +0x9b not written
  float f9c;             // +0x9c TransitionAirTrick float argument -> driver OnEnter
  uint8_t fa0;           // +0xa0 TransitionAirTrick byte argument -> processor +0x4e2, driver +0x3bd
  uint8_t fa1[3];        // +0xa1 not written
};
static_assert(offsetof(AirTrickData, f1d) == 0x1d && offsetof(AirTrickData, animRef) == 0x24 &&
              offsetof(AirTrickData, dir) == 0x34 && offsetof(AirTrickData, vy) == 0x58 &&
              offsetof(AirTrickData, minStartY) == 0x70 && offsetof(AirTrickData, f90) == 0x90 &&
              offsetof(AirTrickData, flags) == 0x94 && offsetof(AirTrickData, f9c) == 0x9c &&
              offsetof(AirTrickData, fa0) == 0xa0 && sizeof(AirTrickData) == 0xa4);

struct AirTrickEnv {
  virtual float HeroGravity() = 0;                   // 0xf2fcf0(actor)
  virtual bool Request(const AirTrickData& d) = 0;   // [tm+0x50] vf 0x50 (0x3676d30): ClassInfo 0xb242f10, &d
};

// 0x1133780 (tm, desc, f9c, force, fa0). desc: the caller's SwingJumpData (fields 1e30 = take from the TM);
// the game reads desc +0x4c without a null check, so every caller passes one. typeId: global 0xb242f8c.
bool TransitionAirTrick(const state::TransitionManager& tm, const state::SwingJumpData& desc, float f9c, bool force,
                        uint8_t fa0, uint32_t typeId, AirTrickEnv& env);

struct TrickSlotEnv {
  // [tm] vf +0x808 (desc, f9c, force, fa0): TransitionAirTrick 0x1133780.
  virtual bool AirTrick(const state::SwingJumpData& desc, float f9c, bool force, uint8_t fa0) = 0;
};

// HeroStateJumpLocal vf32 0x12ea7a0 (driver, fa0), the trick slot of the Jump family's CheckTransitions: with
// processor vf28 >= 0.65, time in state >= 0.05 (both false on NaN) and !(4 > mover +0x6e0), TM +0x808 with the
// SwingJumpData defaults, +0x0c = driver +0x354 (jump type) and +0x18 = driver +0x24c (gravity), f9c 0, no force.
bool JumpTrickSlot(uint32_t jumpType, float gravity, float procVf28, float timeInState, float moverHeight, uint8_t fa0,
                   TrickSlotEnv& env);

// HeroTrickConfig chain entry (TrickModeData, 0xc0 bytes): clip name hashes. Field names follow the order the
// processor uses them (configs/hero/hero_trickconfig_*.config).
struct TrickModeData {
  uint8_t pad0[0x14];
  uint32_t intoPose;   // +0x14 TransitionIntoPose
  uint8_t pad18[0xc];
  uint32_t pose;       // +0x24 PoseName
  uint8_t pad28[0x14];
  struct Trick {
    uint32_t name;     // +0x00 ChainTricks.<dir>Name
    uint8_t pad4[0xc];
    uint32_t loop;     // +0x10 ChainTricks.<dir>NameLoop
    uint8_t pad14[0xc];
  } up, down, left, right;  // +0x3c
  uint8_t padbc[4];
};
static_assert(offsetof(TrickModeData, pose) == 0x24 && offsetof(TrickModeData, up) == 0x3c &&
              offsetof(TrickModeData, down) == 0x5c && offsetof(TrickModeData, left) == 0x7c &&
              offsetof(TrickModeData, right) == 0x9c && sizeof(TrickModeData) == 0xc0);

// HeroTrickConfig (0x4b0 bytes, processor +0x4c0).
struct HeroTrickConfig {
  uint8_t pad0[0x30];
  TrickModeData up, down, left, right, reverseFall, fastFall;  // +0x30
};
static_assert(offsetof(HeroTrickConfig, down) == 0xf0 && offsetof(HeroTrickConfig, fastFall) == 0x3f0 &&
              sizeof(HeroTrickConfig) == 0x4b0);

struct TrickStateValue {  // 0xc bytes, timestamped byte state set by 0x3676910
  uint8_t value;   // +0x0
  uint8_t prev;    // +0x1 previous value (written when a set changes it)
  uint8_t flags;   // +0x2 time source; bit 0 set by every set
  uint8_t pad3;
  float time;      // +0x4 clock at the last set
  uint32_t handle; // +0x8
};

// HeroStateAirTrick2 (0x4e8 bytes): the HeroStateJump processor plus the trick fields.
struct AirTrickProcessor {
  uint8_t pad0[0x498];
  uint32_t compHandle;    // +0x498 0x29bd7b0: component that takes the trick rewards (0x1163d30)
  TrickStateValue phase;  // +0x49c 0 none, 1 into-pose clip, 2 pose, 3 chain trick, 4 chain trick loop
  int32_t dir;            // +0x4a8 stick direction: 0 forward, 1 left, 2 right, 3 back, 8 reverse fall, 9 fast
                          //        fall, 10 none
  int32_t lastTrick;      // +0x4ac trick of the last clip that finished or chained
  int32_t trick;          // +0x4b0 trick playing
  int32_t want;           // +0x4b4 trick the stick asks for: dir, +4 once a chain is chosen
  int32_t chainIdx;       // +0x4b8 trick that chose the chain
  uint8_t pad4bc[4];
  uint64_t cfg;           // +0x4c0 HeroTrickConfig (address)
  uint64_t chain;         // +0x4c8 TrickModeData in use (address inside cfg), 0 before the first direction
  uint32_t next;          // +0x4d0 clip requested when the current one ends
  uint8_t pad4d4[4];
  uint32_t fallAnim;      // +0x4d8 driver vf29: Fall request anim unless landing
  float dirTime;          // +0x4dc time the direction has been held
  uint8_t chainable;      // +0x4e0 current clip's range key < 0: the next trick may start before it ends
  uint8_t trickOn;        // +0x4e1 0x1138620(tm)
  uint8_t f4e2;           // +0x4e2 transition data +0xa0
  uint8_t pad4e3[5];
};
static_assert(offsetof(AirTrickProcessor, phase) == 0x49c && offsetof(AirTrickProcessor, dir) == 0x4a8 &&
              offsetof(AirTrickProcessor, chainIdx) == 0x4b8 && offsetof(AirTrickProcessor, cfg) == 0x4c0 &&
              offsetof(AirTrickProcessor, next) == 0x4d0 && offsetof(AirTrickProcessor, dirTime) == 0x4dc &&
              offsetof(AirTrickProcessor, f4e2) == 0x4e2 && sizeof(AirTrickProcessor) == 0x4e8);

struct TrickDirEnv {
  virtual bool TrickOn() = 0;         // 0x1138620(tm)
  virtual float StickMag() = 0;       // 0x1136cb0(tm)
  virtual Vec3 Stick() = 0;           // 0x1136c70(tm, &out): world stick direction
  virtual Vec3 CameraForward() = 0;   // 0x1136c40(tm, &out)
  virtual uint32_t JumpState() = 0;   // Tracker_JumpState 0xf2fcd0([cache+0x250])
};

// 0x12c3750 (processor, dt).
void TrickDirection(AirTrickProcessor& p, float dt, TrickDirEnv& env);

struct TrickClipEnv {
  virtual bool HasGraph() = 0;                // [cache+0x50] != 0
  virtual uint64_t Component() = 0;           // 0x29bd7b0(&p+0x498)
  virtual uint32_t RequestClip(uint32_t clip) = 0;  // AnimGraph_Request 0x28c7080(graph, &out, clip, 0, -1.0f, 0)
  virtual uint64_t Entity(uint32_t handle) = 0;     // EntityRegistry_Lookup 0x28b6720(0xba9da60, handle), 0 none
  virtual float Range(uint64_t entity, uint32_t key) = 0;  // EntityConfig_Range 0x3257000(actor, entity, key)
  virtual bool ClipDone() = 0;                // 0x3673dc0(p, 0)
  virtual bool ClipValid(uint32_t clip) = 0;  // 0x28cd810(graph, clip)
  virtual uint32_t OverrideClip(int32_t trick) = 0;  // 0x12c2d80(p, trick): AirTrickTransitionOverride, 0 none
  virtual void SetClipVar(uint32_t value) = 0;       // 0x28ce990(graph, 0xfb7ab66d, value)
  virtual void Reward(uint64_t comp, int32_t chainIdx, int32_t trick) = 0;  // 0x1163d30
  virtual void Event(uint32_t id) = 0;        // 0x2a3eea0(0xbb51c20, id, actor handle, ...): sound / effects
  virtual float StateClockNow() = 0;          // time source of 0x3676910 for p.phase
};

// Override clips of an AirTrickTransitionOverrideOne/TwoTransitionEvent payload (+0x138 Up, +0x148 Down, +0x158
// Left, +0x168 Right; each the hash word at +0xc of the field). Zero without the event or its payload.
struct TrickOverride {
  uint32_t up, down, left, right;
};
inline constexpr uint32_t kOverrideOneKey = 0x4a199123;  // crc32 "AirTrickTransitionOverrideOneTransitionEvent"
inline constexpr uint32_t kOverrideTwoKey = 0x1b3919d9;  // crc32 "AirTrickTransitionOverrideTwoTransitionEvent"

struct TrickOverrideEnv {
  // EntityRegistry_Lookup 0x28b6720(0xba9da60, Handle_Get 0x28d2480([cache+0x50]+0x70)): the anim graph's current
  // entity; 0 without a graph component or entity.
  virtual uint64_t Entity() = 0;
  virtual float Phase(uint64_t entity) = 0;     // entity +0x400
  virtual float Duration(uint64_t entity) = 0;  // entity +0x3f4
  virtual float Range(uint64_t entity, uint32_t key) = 0;  // EntityConfig_Range 0x3257000(actor, entity, key)
  virtual TrickOverride Event(uint64_t entity, uint32_t key) = 0;  // EntityConfig_FindWingsuit 0x3256dd0 + payload
};

// 0x12c2d80 AirTrickTransitionOverride (TrickClipEnv::OverrideClip): of the One and Two override events of the
// current clip, the one whose time is closer to the clip time (a time under 0.0001 counts as 1e30) gives the clip
// for trick 4 (Up), 5 (Left), 6 (Right) or 7 (Down); 0 for other tricks.
uint32_t TrickOverrideClip(int32_t trick, TrickOverrideEnv& env);

// HeroStateAirTrick2Local (0x3c0 bytes): HeroStateJumpLocal plus the trick fields.
struct AirTrickLocal {
  state::JumpLocal j;
  uint32_t entity;     // +0x3a0 OnEnter: entity id of [cache+0x50]+0x70
  uint8_t pad3a4[4];
  uint32_t fallAnim;   // +0x3a8 vf29 fall request anim (0 = 0xaeed5231)
  uint32_t fallAnim2;  // +0x3ac vf29 fall request +0x08 (0 = 0x1fc77309)
  uint8_t pad3b0[8];
  float f3b8;          // +0x3b8 above 0.05 the chainable branch skips the landing check; landing needs < 0.0001
  uint8_t land;        // +0x3bc set by CheckTransitions before vf29: ground closer than the landing height
  uint8_t f3bd;        // +0x3bd transition data +0xa0
  uint8_t pad3be[2];
};
static_assert(offsetof(AirTrickLocal, entity) == 0x3a0 && offsetof(AirTrickLocal, fallAnim) == 0x3a8 &&
              offsetof(AirTrickLocal, f3b8) == 0x3b8 && offsetof(AirTrickLocal, land) == 0x3bc &&
              sizeof(AirTrickLocal) == 0x3c0);

struct AirTrickCheckEnv {
  virtual bool Vf35() = 0;           // driver +0x118 (HeroStateJumpLocal vf35 0x12ea990)
  virtual bool Chainable() = 0;      // 0x12c2ae0(processor, 0x1138620(tm)): processor +0x4e0
  virtual bool JumpChecks() = 0;     // 0x12e8950 HeroStateJumpLocal::CheckTransitions (state::AirCheckTransitions)
  virtual bool WebZip(uint32_t flags, uint32_t type) = 0;  // TM +0x3e0 0x111b670 (flags, type, 0)
  virtual bool Tm130() = 0;          // TM +0x130 0x1107910
  virtual bool Tm128() = 0;          // TM +0x128 0x11076e0
  virtual bool SwingCorner() = 0;    // TM +0x3c8 0x111a870 (0, 0)
  virtual bool PointLaunch() = 0;    // TM +0x400 0x111cb10 (0x100010, 0)
  virtual bool HasMover() = 0;       // [cache+0xf8] != 0
  virtual float ProcessorVf28() = 0; // processor vf +0xe0 (0x12dce10)
  virtual float Height() = 0;        // mover +0x6e0
  virtual float LandHeight() = 0;    // 0x35139b0(mover)
  virtual bool Vf29() = 0;           // driver +0xe8 (0x12c4040: landing / Fall)
};

struct AirTrickEnterEnv {
  // EntityRegistry_Lookup 0x28b6720(0xba9da60, Handle_Get([cache+0x50]+0x70)): the entity's first dword; null
  // without a state machine or entity.
  virtual const uint32_t* Entity() = 0;
  virtual uint8_t& Htm76e() = 0;  // [cache+0x250] +0x76e
  // Component 0xc1fe940 of the actor with handle HeroCameraManager +0x1a8 (0x28a8970), null without one.
  virtual camera::CameraTargetBlender* TargetBlender() = 0;
  virtual uint8_t& CameraCd8() = 0;  // HeroCameraManager +0xcd8 (0xf744b0(cam+0xc98, 1))
};

// 0x12c3ba0 HeroStateAirTrick2Local::OnEnter: state::JumpOnEnter, then AirTrickEnterTail.
void AirTrickOnEnter(AirTrickLocal& d, const AirTrickData& t, state::JumpEnterEnv& jump, AirTrickEnterEnv& env);
// The fields 0x12c3ba0 writes after HeroStateJumpLocal_OnEnter returns.
void AirTrickEnterTail(AirTrickLocal& d, const AirTrickData& t, AirTrickEnterEnv& env);

struct AirTrickExitEnv {
  virtual bool HasTracker() = 0;          // [cache+0x250] != 0
  virtual uint8_t& Tracker76e() = 0;
  virtual float* Tracker310() = 0;        // tracker +0x310, +0x314, +0x318
  virtual const float* SwingConfig1098() = 0;  // GetHeroSwingConfig([[tracker+0x48]+0x80]) +0x1098, null without
  virtual bool HasCamera() = 0;           // [cache+0x108] != 0
  virtual uint8_t& CameraCd8() = 0;
  virtual camera::CameraTargetBlender* TargetBlender() = 0;  // as AirTrickEnterEnv
  virtual int32_t TrickModeSetting() = 0; // 0x3603cd0(0xb6c9270, 0x5e)
  virtual uint8_t& TmB00() = 0;           // TM (driver +0x110) +0xb00: trick mode held
  virtual uint32_t& TmAf8() = 0;          // TM +0xaf8: hold time (float)
};

// The fields 0x12c3ee0 (HeroStateAirTrick2Local::OnExit) writes after HeroStateJumpLocal OnExit 0x12e8050 returns.
void AirTrickExitTail(const AirTrickLocal& d, AirTrickExitEnv& env);

// 0x12c3cf0 HeroStateAirTrick2Local::CheckTransitions. Writes d.land.
bool AirTrickCheckTransitions(AirTrickLocal& d, AirTrickCheckEnv& env);

struct ActorXform {  // [actor]: actor transform
  uint8_t pad0[0x20];
  Vec3 fwd;          // +0x20 row 2, scaled
  uint8_t pad2c[0x78 - 0x2c];
  float scale;       // +0x78
  uint8_t pad7c[4];
};
static_assert(offsetof(ActorXform, fwd) == 0x20 && offsetof(ActorXform, scale) == 0x78 && sizeof(ActorXform) == 0x80);

struct AirTrickFallEnv {
  virtual Vec3 Velocity() = 0;          // driver vf +0x190 (0x12ed3b0)
  virtual float HeroGravity() = 0;      // 0xf2fcf0(actor)
  virtual Vec3 LandNormal() = 0;        // [cache+0xf0] vf +0xb0 (&out, 3.0f, 1)
  virtual const ActorXform* Xform() = 0;  // [actor], null without one
  virtual bool Fall(const Vec3& vel, const state::FallRequest& r) = 0;  // TM +0xb0 TransitionFall (&vel, 1, &r)
  virtual void LandedEvent() = 0;       // 0x29ba730 + 0x2a3eea0(0xbb51c20, 0x54ff4bb7, handle, ...)
  virtual void AfterFall() = 0;         // 0x12efcd0(d, 0.1f)
};

// 0x12c4040 HeroStateAirTrick2Local vf29: leave the trick through TransitionFall (landing when d.land).
// trickDir / fallAnim: processor +0x4a8 / +0x4d8.
bool AirTrickLeave(const AirTrickLocal& d, int32_t trickDir, uint32_t fallAnim, AirTrickFallEnv& env);

// 0x12c3350 (processor): picks the chain on the first direction, then steps the clip phases.
void TrickClips(AirTrickProcessor& p, const HeroTrickConfig& cfg, TrickClipEnv& env);
// 0x12c30d0 (processor, trick): starts chain trick `trick` (4..7).
void ChainTrick(AirTrickProcessor& p, int32_t trick, const HeroTrickConfig& cfg, TrickClipEnv& env);

// The anim events of the trick clips, handlers the processor's Activate 0x12c23f0 subscribes (0x29b9ef0).
struct TrickEvent {
  bool suppressed;   // 0x32582c0(ev): the event's entity (+0x38 set, handle +0x3c) is missing or disabled
  uint32_t fallAnim; // +0x144
  uint8_t flag;      // +0x148 bit 0: processor +0x475 bit 5
};
// StateValue age 0x3676890: max(clock - set time, 0), clock = the StateValue's time source (TrickClipEnv
// StateClockNow).
float TrickPhaseAge(const AirTrickProcessor& p, float clockNow);
// 0x12c3060 AirTrickTransitionOnEvent: unless suppressed, with the phase older than 0.1 s: +0x4d8 = fallAnim,
// +0x4e0 = 1 (chainable), +0x475 bit 5 = flag.
void TrickTransitionOn(AirTrickProcessor& p, const TrickEvent& e, float phaseAge);
// 0x12c3020 AirTrickTransitionOffEvent: unless suppressed, with the phase older than 0.1 s: +0x4e0 = 0.
void TrickTransitionOff(AirTrickProcessor& p, const TrickEvent& e, float phaseAge);
// 0x12c2ff0 AirTrickSetToFallDriverEvent (non-null event): +0x4d8 = fallAnim, +0x475 bit 5 = flag.
void TrickSetToFall(AirTrickProcessor& p, const TrickEvent& e);
// AirTrickRevolutionEvent 0x12c2fa0 only grants a reward (0x1163fd0 on the +0x498 component).

// The AirTrick2 batch 0x12c2840 per processor: dt = frame dt * +0x18, HeroStateJump batch A 0x12df410, TrickDirection,
// TrickClips, then in phases 2 and 4 with the graph the layer rate 0x28ce590(graph, rate, 0) of this function:
// 1 + 0.2 * clamp((dirTime - 1) * 0.4, 0, 1). False in the other phases.
bool TrickPoseRate(const AirTrickProcessor& p, float* rate);

}  // namespace msm2::abilities

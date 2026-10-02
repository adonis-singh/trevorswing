// MSM2 HeroStateWallRunTopCrest (HeroStateJumpOverLedge with its own OnEnter): TransitionWallRunTopCrest
// 0x1129d30 (HeroTransitionManager slot +0x608), TransitionJumpOverLedge 0x1129910 (slot +0x600), the OnEnters 0x12f35c0 / 0x1434000, CheckTransitions 0x12f3970
// and OnExit 0x12f39d0 (shared by both classes). The air motion overrides vf56 / vf57 are in state_air_motion.h.
// RE notes: docs/re/swing-state-machine.md, "Jump over ledge and wall run top crest".
#pragma once
#include <array>
#include <cstdint>

#include "msm2/camera.h"
#include "msm2/math.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_fall_enter.h"

namespace msm2::state {

// LedgeRef_Build 0xfa5300 output; also the ledge reference the LedgePath states own ([state+0x100] / [driver+0x140]).
struct LedgeRef {
  uint32_t f00;
  Vec3 point;          // +0x04
  Vec3 normal;         // +0x10 out of the wall
  uint8_t pad1c[0xc];
  Vec3 offset;         // +0x28 LedgePath request +0x2b
  uint8_t handle[8];   // +0x34 ledge path entity handle
  float t;             // +0x3c
  uint8_t flag;        // +0x40
};
static_assert(sizeof(LedgeRef) == 0x44);

// HeroStateJumpOverLedge transition data: 0x12f3430 = jump data 0x12dec80 + ledge fields (0xb0 bytes).
struct OverLedgeData {
  uint32_t typeId;       // +0x00 u32 global 0xb24762c
  uint8_t size;          // +0x04 0xb0
  uint8_t base05[0x1f];  // +0x05 TransitionData base 0x3674cd0: zero, except +0x1d..+0x20 and +0x23 not written
  uint8_t handle24[8];   // +0x24 ledge handle (0x12df2f0)
  uint32_t anim;         // +0x2c 0xbbf6fd08 (OnEnter 0x12f35c0: kind 2)
  uint32_t f30;
  Vec3 dir;              // +0x34 JumpData_SetDirection 0x12ded50(-normal, up (0, 1, 0))
  Vec3 f40;
  Vec3 f4c;
  float vy;              // +0x58
  float hspeed;          // +0x5c
  float gravity;         // +0x60
  float jumpGravity;     // +0x64 1e30 by the constructor
  float t68;             // +0x68 ledge t (0x12df2f0)
  float f6c;
  float minStartY;       // +0x70 -1e30
  float f74;
  float f78;             // +0x78
  float f7c, f80;        // -1
  float f84;             // 1e30
  float f88;             // -1
  float f8c;
  uint8_t f90;
  uint8_t type;          // +0x91 JumpData_SetType 0x12df2d0
  uint8_t f92;           // 0x3e
  uint8_t f93;           // not written
  uint16_t flags;        // +0x94
  uint8_t flag96;        // +0x96 ledge flag (0x12df2f0)
  uint8_t trk97;         // 0xff
  uint8_t f98, f99;
  uint8_t f9a;           // bits 0..1 cleared, the rest not written
  uint8_t f9b;           // not written
  uint8_t handle[8];     // +0x9c ledge handle (0x12f3530)
  float t;               // +0xa4 ledge t
  uint8_t flag;          // +0xa8 ledge flag
  uint8_t launch;        // +0xa9 1 by the constructor -> driver +0x491
  uint8_t faa;           // +0xaa OnEnter: camera 0x12f4be0
  uint8_t fab;           // not written
  float height;          // +0xac -> driver +0x488
};
static_assert(sizeof(OverLedgeData) == 0xb0);

// 0x12f3430 on 0x12dec80 on 0x3674cd0 (typeId = u32 global 0xb24762c).
OverLedgeData NewOverLedgeData(uint32_t typeId);

// A row of the top crest speed table: 24 bytes, 0x1fd18d0(table, i).
struct TopCrestRow {
  uint8_t pad0[8];
  float momentum;  // +0x08 key, ascending
  float maxGain;   // +0x0c most speed the row adds
  float target;    // +0x10 speed the gain aims at
  float minSpeed;  // +0x14
};
static_assert(sizeof(TopCrestRow) == 0x18);

// HeroTraversalConfig 0x107dd60([cache+0x80]) + 0xf0.
struct TopCrestConfig {
  uint8_t pad0[0x10];
  uint32_t rows;     // +0x10 rows of the table at +0x08
  uint32_t pad14;
  float speedLo;     // +0x18 ramp of the jump speed
  float speedHi;     // +0x1c
  float riseLo;      // +0x20 rise at speedLo, added to twice the ledge height
  float riseHi;      // +0x24
  float timeLo;      // +0x28 jump time at speedLo
  float timeHi;      // +0x2c
  float height;      // +0x30 -> data +0xac
  float jumpGravity; // +0x34 -> data +0x64
  float f38;         // +0x38 -> data +0x78
};
static_assert(sizeof(TopCrestConfig) == 0x3c);

// Engine calls of TransitionWallRunTopCrest, in call order. cache = [tm+0x658], tracker = [cache+0x250].
struct TopCrestCalls {
  virtual bool Pressed() = 0;                      // HeroButtonCache_Pressed 0x1056720([tm+0x60], 0xd69724b0, 0.25, 0, 0)
  virtual const TopCrestConfig& Config() = 0;      // 0x107dd60([cache+0x80]) + 0xf0
  virtual const TopCrestRow& Row(uint32_t i) = 0;  // 0x1fd18d0(cfg, i)
  virtual float TrackerMomentum() = 0;             // 0xf2f7b0(tracker)
  virtual bool Request(const OverLedgeData& d) = 0;  // [tm+0x50] vf+0x50(0xb25f8c0, &d)
  virtual void ReleaseBlend(float a, float b) = 0;   // HTT_SetReleaseBlend 0xf33110(tracker, a, b)
  virtual void SetF3d0(float x) = 0;                 // 0xf332d0(tracker, x)
  virtual void SetF3d4(float x) = 0;                 // 0xf32840(tracker, x)
  virtual void SetF3d8(float x) = 0;                 // 0xf32890(tracker, x)
  virtual void JumpBlend(float a, float b) = 0;      // HTT_SetJumpBlend 0xf33280(tracker, a, b)
  virtual bool HeroE38() = 0;                        // byte [[tm+0x50]+0xe38]
  virtual void ConsumeJump() = 0;                    // HeroButtonCache_Consume 0x1056b90([tm+0x60], 0xd69724b0, 0, 0, 0)
};

// 0x1129d30(tm, &ref, speed, force); heroY = tm +0x714, typeId = u32 global 0xb24762c.
bool TransitionWallRunTopCrest(float heroY, const LedgeRef& ref, float speed, bool force, uint32_t typeId,
                               TopCrestCalls& c);

// The ledge object TransitionJumpOverLedge reads: [[0x28a8970(&handle)]], used when kind is 4.
struct OverLedgeObject {
  Vec4 r[3];            // +0x00 rotation rows
  uint8_t pad30[0x2f];
  uint8_t kind;         // +0x5f
};

// Engine calls of TransitionJumpOverLedge, in call order. tracker = [[tm+0x658]+0x250].
struct JumpOverLedgeCalls {
  virtual const OverLedgeObject* Ledge(uint32_t handle) = 0;  // [0x28a8970(&handle)]; null when either is null
  virtual Vec3 LedgePoint(float t) = 0;                        // 0x394bc0(obj, &out, t)
  virtual Vec3 LedgeDir(float t) = 0;                          // 0x310f410(obj+0x80, &out, t), object space
  virtual float HeroF158() = 0;                                // 0xf2fcf0([tm+0x10]): component +0x158, else 22
  // EntityHandle_FromEntity 0x34d2ea0(&out, 0x28a8970(&handle)).
  virtual std::array<uint8_t, 8> EntityHandle(uint32_t handle) = 0;
  virtual bool Request(const OverLedgeData& d) = 0;            // [tm+0x50] vf+0x50(0xb2475b0, &d)
  virtual void ReleaseBlend(float a, float b) = 0;             // HTT_SetReleaseBlend 0xf33110(tracker, a, b)
  virtual void SetF3d0(float x) = 0;                           // 0xf332d0(tracker, x)
  virtual void SetF3d8(float x) = 0;                           // 0xf32890(tracker, x)
  virtual void JumpBlend(float a, float b) = 0;                // HTT_SetJumpBlend 0xf33280(tracker, a, b)
};

// 0x1129910 (HeroTransitionManager slot +0x600)(tm, speed, handle, t, flag, anim); heroY = tm +0x714,
// typeId = u32 global 0xb24762c.
bool TransitionJumpOverLedge(float heroY, float speed, uint32_t handle, float t, bool flag, uint32_t anim,
                             uint32_t typeId, JumpOverLedgeCalls& c);

// The platform entity's transform object ([0x28a8970(&handle)]).
struct EntityTransform {
  Mat4 m;              // +0x00 rows 0..2 scaled by `scale`, row 3 the translation
  uint8_t pad40[0x30];
  Vec3 scale;          // +0x70
};
static_assert(sizeof(EntityTransform) == 0x7c);

// HeroStateWallRunTopCrestLocal fields after the OverLedge tail (+0x498..+0x4f8).
struct TopCrestTail {
  uint8_t f498[0x28];  // +0x498 zeroed by the OnEnter
  uint8_t pad4c0[0x34];
  uint8_t f4f4;        // +0x4f4 zeroed by the OnEnter
  uint8_t pad4f5[3];
};
static_assert(sizeof(TopCrestTail) == 0x60);

// Engine calls of the OverLedge OnEnter after JumpOnEnter, in call order. cam = [[driver+0x128]+0x108].
struct OverLedgeEnterCalls {
  // LedgeRef_Build 0xfa5300(&out, handle, t, flag, 0).
  virtual LedgeRef BuildLedgeRef(const uint8_t (&handle)[8], float t, bool flag) = 0;
  virtual uint32_t ResolveHandle(const uint8_t (&handle)[8]) = 0;  // *0x34d2e50(&handle, &tmp)
  // [0x28a8970(&platform)]; null when the entity or its transform is missing.
  virtual const EntityTransform* PlatformTransform(uint32_t platform) = 0;
  virtual void CameraHold() = 0;      // 0x1061090(cam, 0, &copy of cam +0x1f0, 0x18)
  virtual void CameraTopCrest() = 0;  // 0x12f4be0(driver): 0x105fce0(cam, &handle, 0, OverLedgeCameraSettle(...))
  virtual void CameraHintSet(const Vec3& v) = 0;  // cam +0x14c = v, +0x158 = 1
};

// 0x12f4be0's TargetSettle description for override slot 0, from the HeroCameraManager vf16 (vtable +0x80) matrix:
// the flattened camera forward pitched 8 deg about the camera's right row, rates scaled by the forward's pitch.
// The debug name (+0x38, 'HeroStateZipJumpStartLocal') is left 0; 0x105fa00 does not keep it.
camera::CameraSettleDesc OverLedgeCameraSettle(const Mat4& camera);

// HeroStateJumpOverLedgeLocal OnEnter 0x12f35c0 after its JumpOnEnter 0x12e82d0 (which reads only the jump data base,
// +0x00..+0x9c, so the OverLedgeData can be passed as FallData): s is the jump driver, t its tail at +0x3a0.
void OverLedgeEnterTail(const FallDriver& s, OverLedgeTail& t, const OverLedgeData& d, OverLedgeEnterCalls& c);
// HeroStateWallRunTopCrestLocal OnEnter 0x1434000: the same (JumpOnEnter, OverLedgeEnterTail), then this.
void TopCrestEnterTail(OverLedgeTail& t, TopCrestTail& tc);

// Engine calls of CheckTransitions 0x12f3970.
struct OverLedgeCheckCalls {
  virtual bool Pickup() = 0;      // [driver+0x110] (HeroTransitionManager) vf+0x758 0x1130c50(tm, 1)
  virtual bool JumpChecks() = 0;  // 0x12e8950 HeroStateJumpLocal::CheckTransitions (state::AirCheckTransitions)
};
// 0x12f3970(driver): vy = driver +0x25c.
bool OverLedgeCheckTransitions(float vy, const OverLedgeTail& t, OverLedgeCheckCalls& c);

// Engine calls of OnExit 0x12f39d0, in call order.
struct OverLedgeExitCalls {
  virtual void JumpOnExit() = 0;  // 0x12e8050(driver, next) (state_air_onexit.h)
  // 0x2a3eea0(0xbb51c20, 0x42fcd843, *0x29ba730(driver, &tmp), 0, 0, 0, 0, 0, 1, 0.0, 0.0, 0, 0); the returned
  // event gets +0x138 = kind, +0x08 and +0x18 |= 0x200.
  virtual void LedgeEvent(uint32_t kind) = 0;
  virtual void CameraHintClear() = 0;  // with a camera: +0x14c..+0x158 = 0
};
void OverLedgeOnExit(OverLedgeTail& t, OverLedgeExitCalls& c);

// HeroStateJumpOverLedge processor fields after the HeroStateJump processor's 0x498 bytes (the top crest's processor
// derives from it): what its vf36 needs.
struct OverLedgeLine {
  uint32_t entity;  // +0x498 the ledge's entity (0x34d2e50 of the ledge handle)
  Vec3 local;       // +0x49c the ledge point in the entity's frame
};
// Processor OnEnter 0x12f2f90 after HeroStateJump_OnEnter (the top crest's 0x1433d60 runs it): r = LedgeRef_Build
// 0xfa5300(d.handle, d.t, d.flag), entity = 0x34d2e50(d.handle), plat = [0x28a8970(&entity)]. Not ported: +0x4a8
// max(ledge.y - actor.y, 0), which no virtual of either processor reads, and 0x119f190, the mover's link to the
// entity's moving platform component (no ledge entity on the host has one).
OverLedgeLine OverLedgeLineEnter(const LedgeRef& r, uint32_t entity, const EntityTransform* plat);
// vf36 0x12f3170: the local point back through the entity's matrix (0x3967b0, identity without one); entity +0x498.
Vec3 OverLedgeFarEndPoint(const OverLedgeLine& l, const EntityTransform* plat);

}  // namespace msm2::state

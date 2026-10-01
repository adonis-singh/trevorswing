// MSM2 HeroStateWallRunTopCrest (HeroStateJumpOverLedge with its own OnEnter): TransitionWallRunTopCrest
// 0x1129d30 (HeroTransitionManager slot +0x608). The air motion overrides vf56 / vf57 are in state_air_motion.h.
// RE notes: docs/re/swing-state-machine.md, "Jump over ledge and wall run top crest".
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

// LedgeRef_Build 0xfa5300 output, the fields 0x1129d30 reads.
struct LedgeRef {
  uint32_t f00;
  Vec3 point;          // +0x04
  Vec3 normal;         // +0x10 out of the wall
  uint8_t pad1c[0x18];
  uint8_t handle[8];   // +0x34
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

}  // namespace msm2::state

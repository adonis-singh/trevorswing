// Point launch entry: HeroTransitionManager::TM_TransitionPointLaunch 0x111cb10 and the PointLaunch transition
// data builders 0x139e3a0 / 0x13a0dc0 / 0x13a08d0 / 0x13a0740. docs/re/pointlaunch.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"

namespace msm2::launch {

// HeroTransitionManager fields read by the point launch transition, starting at TM+0x6e0.
struct TmFields {  // TM+0x6e0 .. TM+0xa30
  float Hero[4][4];  // +0x6e0 hero matrix: rows right, up, forward, position (+0x710)
  uint8_t pad720[0x30];
  Vec3 Eye;       // +0x750 view position, used by the spline-crawl zip ray
  uint8_t pad75c[0x4c];
  Vec3 Vel;       // +0x7a8 hero velocity (0x1136cd0)
  uint8_t pad7b4[0xc];
  uint32_t F7c0;  // +0x7c0 bit 28: moving
  uint32_t F7c4;  // +0x7c4
  uint8_t pad7c8[8];
  uint32_t F7d0;  // +0x7d0
  uint8_t pad7d4[0x2b];
  uint8_t F7ff;  // +0x7ff
  uint8_t F800, F801;  // +0x800, +0x801
  uint8_t pad802[0x226];
  uint32_t LastFrame;  // +0xa28
  uint8_t padA2c[4];
};
static_assert(sizeof(TmFields) == 0x350 && offsetof(TmFields, F7c0) == 0xe0 && offsetof(TmFields, F7d0) == 0xf0 &&
              offsetof(TmFields, F7ff) == 0x11f && offsetof(TmFields, LastFrame) == 0x348 &&
              offsetof(TmFields, Vel) == 0xc8 && offsetof(TmFields, Eye) == 0x70 && offsetof(TmFields, F801) == 0x121);

// HeroPerchTargeting candidate / target record (0x10c0f10 result, targeting+0x68).
struct PerchRecord {  // 0x130
  uint32_t Type;           // 0x10: none, 0x14: perch
  uint32_t Sweeps[16];     // +0x4 collision query handles
  uint8_t SweepFlags[16];  // +0x44 per sweep: 1 other hit allowed, 2 other hit seen, 4 hit required, 8 kind 0x40 forbidden
  uint32_t AimSweep;       // +0x54 sweep whose hit scales the score
  uint8_t LedgeData[0x34];  // +0x58 ScaledAnimToLedge source (0x12189b0)
  EntHandle Handle;         // +0x8c target entity
  float Dist94;             // +0x94 -> transition data +0x58
  uint8_t pad98[4];
  uint32_t Id;  // +0x9c
  uint8_t padA0[8];
  uint32_t Segment;  // +0xa8 ledge path segment
  uint32_t SweepCount;  // +0xac sweeps issued into Sweeps (0x10c0f70)
  uint32_t PathFlags[2];  // +0xb0 LedgePathComponent +0x78
  uint8_t Kind;           // +0xb8 LedgePathComponent +0x87
  uint8_t padB9[0xb];
  Vec3 Target;    // +0xc4
  Vec3 Adjusted;  // +0xd0
  Vec3 Normal;    // +0xdc
  Vec3 Dir;       // +0xe8
  uint8_t padF4[0x18];
  float Dist;    // +0x10c from the view eye
  float Facing;  // +0x110 dot of the view direction with view +0x60
  uint8_t pad114[4];
  float Score;      // +0x118
  float BuildScore;  // +0x11c score at build time
  uint8_t pad120[3];
  uint8_t Selected;  // +0x123 in acquire range at build; in targeting+0x68 (targeting+0x18b): a target is set
  uint8_t pad124;
  uint8_t F125;    // +0x125 HTM vf130: floor threshold 0.85 / 0.9 instead of 0.71, and other slopes zip to the wall
  uint8_t F126;    // +0x126 HTM vf130: a floor outside the 0x14541d0 regions zips to the ground
  uint8_t NoAnim;  // +0x127, set when a sweep hit another entity
  uint8_t Valid;   // +0x128
  uint8_t pad129[7];
};
static_assert(sizeof(PerchRecord) == 0x130 && offsetof(PerchRecord, Handle) == 0x8c && offsetof(PerchRecord, Id) == 0x9c &&
              offsetof(PerchRecord, Target) == 0xc4 && offsetof(PerchRecord, NoAnim) == 0x127 &&
              offsetof(PerchRecord, AimSweep) == 0x54 && offsetof(PerchRecord, Score) == 0x118 &&
              offsetof(PerchRecord, Segment) == 0xa8 && offsetof(PerchRecord, PathFlags) == 0xb0 &&
              offsetof(PerchRecord, Kind) == 0xb8 && offsetof(PerchRecord, Dir) == 0xe8 &&
              offsetof(PerchRecord, Dist) == 0x10c && offsetof(PerchRecord, Selected) == 0x123);

// LedgePath entity component (the launch point markup).
struct LedgePathComponent {  // first 0x90 bytes
  uint8_t pad00[0x78];
  uint32_t Flags;  // +0x78 bit 3: no normal test, bit 15: ledge launch, bit 18: anim override, bit 20: priority
  uint32_t Flags2;  // +0x7c
  uint8_t pad80[7];
  uint8_t Kind;  // +0x87 2, 9: special kinds
  uint8_t pad88[8];
};
static_assert(sizeof(LedgePathComponent) == 0x90 && offsetof(LedgePathComponent, Kind) == 0x87);

// PointLaunch transition data (0x139e3a0 layout).
struct PointLaunchTD {  // 0x88
  uint32_t ClassWord;  // +0x00
  uint8_t Size;        // +0x04 0x88
  uint8_t pad05[0x1f];
  EntHandle Entity;  // +0x24 target entity handle
  Vec3 Local;       // +0x2c target in entity space
  Vec3 F38;             // +0x38 nonzero: driver +0x3aa bit 0
  int32_t F44;          // +0x44 -1
  EntHandle Handle48;    // +0x48
  EntHandle Handle50;    // +0x50
  float F58, F5c;       // +0x58 1e30, +0x5c 0
  uint32_t Anim60, F64; // +0x60, +0x64
  uint32_t Anim68, Anim6c, Anim70, Anim74, Anim78, Anim7c;  // +0x68
  uint8_t F80, F81, F82, F83, F84, F85;                     // +0x80 flags
  uint8_t pad86[2];
};
static_assert(sizeof(PointLaunchTD) == 0x88 && offsetof(PointLaunchTD, Entity) == 0x24 &&
              offsetof(PointLaunchTD, Handle48) == 0x48 && offsetof(PointLaunchTD, F58) == 0x58 &&
              offsetof(PointLaunchTD, Anim68) == 0x68 && offsetof(PointLaunchTD, F80) == 0x80);

// World queries and side effects of the transition, in call order.
struct TmQueries {
  virtual const PerchRecord* Target() = 0;       // 0x10c0f10 (updates the targeting first)
  virtual const PerchRecord* TargetAlt() = 0;    // 0x1148210 (flags bit 10)
  virtual bool TransitionPerch(bool same) = 0;   // TM vf+0x460 for record type 0x14
  // 0x34d2d20 + component lookups on the record's entity: false if the entity or its LedgePath is missing.
  // entity: the handle 0x34d2ea0 builds from the entity pointer (transition data +0x24).
  virtual bool Entity(const EntHandle& handle, uint32_t* id, const LedgePathComponent** ledge, bool* customLaunch,
                      EntHandle* entity) = 0;
  virtual bool Trigger(uint32_t hash) = 0;       // 0x1056720(TM+0x60, hash, 0.2)
  virtual bool Gate() = 0;                       // 0x1139300(TM, 0)
  virtual Vec3 ToLocal(const EntHandle& entity, const Vec3& world) = 0;  // 0x3535fd0
  virtual Vec3 ToWorld(const EntHandle& entity, const Vec3& local) = 0;  // 0x3536b80
  virtual EntHandle Handle48(bool tracker) = 0;   // tracker: tracker+0x88 entity, else hero-owned entity
  virtual float PerchDist() = 0;                 // 0x10c8d20 (TM+0x658 +0x1c0 present)
  // CustomPointLaunch component (0xf98130 .. 0xf98540).
  virtual uint32_t CustomAnim() = 0;
  virtual bool CustomModeA() = 0;
  virtual bool CustomPickA(EntHandle* td50, const Vec3& hero, const Vec3& target) = 0;
  virtual bool CustomModeB(EntHandle* td50, const Vec3& hero) = 0;
  virtual bool CustomModeB2() = 0;
  virtual bool CustomEntityDist(const EntHandle& td50, const Vec3& target, float* dist) = 0;  // false: no entity
  virtual bool Request(uint32_t cls, const PointLaunchTD& td) = 0;  // state machine vf+0x50
  virtual bool RequestLedge(uint32_t anim, const PerchRecord& rec) = 0;  // ScaledAnimToLedge 0xb238de0
  virtual void ClearTarget() = 0;         // 0x10c1e10
  virtual void SetTarget(uint32_t id) = 0;  // 0x10c4590
  virtual void SetTargetOwner() = 0;        // 0x10c4590(targeting, *0x29ba730(TM))
  virtual void Sound(uint32_t hash) = 0;  // 0x1056b90 unless state machine +0xe38
};

enum : uint32_t { kClassPointLaunch = 0xb255bb0, kClassZipToWallCrack = 0xb258c80 };

enum class TmPath : uint8_t { None, Perch, Normal, Hang, ScaledLedge, LedgeNear, LedgeFar };

struct TmInputs {
  float TrackerSpeed;    // tracker+0x328
  uint8_t TargetLocked;  // targeting+0xf9c
  uint8_t HasTarget;     // targeting+0xf9d
  uint32_t CurTargetId;  // targeting+0xfb0
  const uint8_t* Input;  // input object +0xba80 (0x210 bytes)
  bool Has1c0;           // TM+0x658 -> +0x1c0 non-null
  uint32_t Frame;        // 0xc10e708
};

struct TmOut {
  bool Ret;
  TmPath Path;
  PointLaunchTD Td;  // Normal / Hang / LedgeNear / LedgeFar
};

// 0x139e3a0 (bytes +0x24 .. +0x84; +0x85 bits 0-1 cleared).
PointLaunchTD TdInit();
// 0x13a08d0: launch anim pair +0x68/+0x6c (and +0x60, +0x83 bits).
void TdAnims(PointLaunchTD& td, const float (&hero)[4][4], bool r8, bool r9, TmQueries& q);
// 0x13a0740: +0x70/+0x74/+0x78/+0x7c by distance and ledge flags.
void TdAnim70(PointLaunchTD& td, const float (&hero)[4][4], bool r8, const LedgePathComponent* ledge, TmQueries& q);

TmOut TransitionPointLaunch(TmFields& tm, uint32_t flags, uint32_t arg3, const TmInputs& in, TmQueries& q);

}  // namespace msm2::launch

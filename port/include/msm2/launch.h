// Point launch: Hero::HeroStateZipToPointLaunch (processor) and HeroStateZipToPointLaunchLocal (driver).
// Structs use the in-memory layout of MSM2 v1.131.0.0, so recorded dumps load directly. RVAs and field
// meanings: docs/re/pointlaunch.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/anim.h"
#include "msm2/math.h"

namespace msm2::launch {

// Entity handle (8 bytes, 4-byte aligned in the game's structs).
struct EntHandle {
  uint32_t w[2];
  bool operator==(const EntHandle&) const = default;
};
static_assert(sizeof(EntHandle) == 8 && alignof(EntHandle) == 4);

// ---- config (reflection layout: every struct starts with an 8-byte header) ------------------------

struct PointLaunchExitData {  // 0x58
  uint8_t hdr[0x20];
  float ExitSpeedMin, ExitSpeedMax, InSpeedMin, InSpeedMax;  // +0x20
  float BaseBoost, BaseBoostMax, BaseBoostCap;               // +0x30
  float InputBoost, InputBoostMax, InputBoostCap;            // +0x3c
  float TimeToPeak, JumpHeight, TimeToPeakBonus, JumpHeightBonus;  // +0x48
};
static_assert(sizeof(PointLaunchExitData) == 0x58 && offsetof(PointLaunchExitData, JumpHeightBonus) == 0x54);

struct PointLaunchMomentumExitBoostData {  // 0x30
  uint8_t hdr[0x20];
  float Momentum, BaseBoostBump, InputBoostBump, CapBump;
};
static_assert(sizeof(PointLaunchMomentumExitBoostData) == 0x30);

struct PointLaunchExitDataSet {  // 0x130
  uint8_t hdr[8];
  uint32_t ApplyMode;  // +0x08
  uint8_t AllowAnalog, AllowBoost, pad0e[2];
  PointLaunchExitData ExitDataFull;  // +0x10
  PointLaunchExitData ExitDataZero;  // +0x68
  PointLaunchExitData ExitDataBack;  // +0xc0
  uint64_t MomentumData;             // +0x118 pointer (not dereferenced by the port)
  uint32_t MomentumCount;            // +0x120
  uint8_t pad124[0xc];
};
static_assert(sizeof(PointLaunchExitDataSet) == 0x130 && offsetof(PointLaunchExitDataSet, MomentumCount) == 0x120);

struct HeroPointLaunchConfig {  // 0xf8
  uint8_t hdr[0x30];
  float YankRangeNear, YankRangeFar;                                // +0x30
  float YankBonusNear, YankBonusCapNear, YankSpeedMinNear;          // +0x38
  float YankBonusFar, YankBonusCapFar, YankSpeedMinFar;             // +0x44
  float YankSpeedVertScale;                                         // +0x50
  float YankDragMin, YankDragMax, YankDragInMin, YankDragInMax;     // +0x54
  uint8_t pad64[4];
  uint8_t StandardSetup[0x40];                                      // +0x68 PointLaunchSetupConfig ref
  float SpeedCarryPitch;                                            // +0xa8
  float BoostWindowMin, BoostWindowMax, BoostMinApply, BoostMaxFXPerc, BoostFocusPerc;  // +0xac
  float MaxExitAngle, GravityFall;                                  // +0xc0
  uint8_t ExitCameraShake[0x18], ExitCameraShakeMax[0x18];          // +0xc8
};
static_assert(sizeof(HeroPointLaunchConfig) == 0xf8 && offsetof(HeroPointLaunchConfig, SpeedCarryPitch) == 0xa8 &&
              offsetof(HeroPointLaunchConfig, GravityFall) == 0xc4);

// PointLaunchExitSpeedPerk data (0x1585f90 result): +8 BaseSpeedBump, +0xc InputSpeedBump, +0x10 CapBump.
struct PointLaunchExitSpeedPerkData {
  uint8_t hdr[8];
  float BaseSpeedBump, InputSpeedBump, CapBump;
};
static_assert(offsetof(PointLaunchExitSpeedPerkData, CapBump) == 0x10);

// ---- driver: HeroStateZipToPointLaunchLocal (vtable 0x5464838, 0x3b0 bytes) ------------------------

struct ZipToPointLaunchLocal {
  uint8_t base[0x140];
  uint32_t UpHandle;         // +0x140 exit probe up sweep
  uint32_t ProbeHandle[8];   // +0x144 exit probe forward sweeps
  float ProbeHeight[8];      // +0x164 their heights above the probe origin (2 + i)
  float PathDist[8];   // +0x184 path-probe distances, 1e30-terminated
  float WallDist;      // +0x1a4 XZ distance to a wall ahead
  float LedgeHeight;   // +0x1a8 0 = no ledge (wall), else ledge height above the hero
  float F1ac;          // +0x1ac
  uint8_t F1b0;        // +0x1b0
  uint8_t pad1b1[3];
  uint32_t ProcHandle;      // +0x1b4 handle of the processor (resolved by 0x29bd7b0)
  uint32_t ObstacleHandle;  // +0x1b8 CustomPointLaunch actor; when live the obstacle adjust is skipped
  uint32_t F1bc;            // +0x1bc
  uint32_t F1c0;            // +0x1c0
  uint32_t DodgeHandle;     // +0x1c4 dodge clear sphere request (batch B)
  uint32_t PathHandle[3];   // +0x1c8 path clear sweeps (0x13a9b50), 0xffff = none
  uint32_t TargetId;   // +0x1d4 id of the target entity (transition data +0x24)
  float TargetDist;    // +0x1d8 transition data +0x58
  Mat4 TargetWorld;    // +0x1dc target entity world matrix without scale (identity when missing)
  Mat4 TargetInv;      // +0x21c Inverse(TargetWorld)
  uint32_t Id25c;      // +0x25c id of transition data +0x48
  Mat4 World25c;       // +0x260 same for Id25c
  Mat4 Inv25c;         // +0x2a0
  EntHandle Handle2e0;  // +0x2e0 transition data +0x50
  uint8_t pad2e8[0x2f4 - 0x2e8];
  Vec3 EntryVel;       // +0x2f4
  Vec3 DirToTarget;    // +0x300 normalized 3D, set on the first UpdateMotion
  Vec3 BaseExitDir;    // +0x30c XZ direction to the target
  Vec3 ExitDir;        // +0x318 chosen exit direction
  float Stick;         // +0x324 stick magnitude; negated for a back exit
  float Power;         // +0x328 boost power
  float SpeedSample;   // +0x32c
  float SlowTime;      // +0x330
  float F334;          // +0x334 transition data +0x5c
  Vec3 CamPoint;       // +0x338 camera target point: hero position at entry, then vf20 / vf22 (msm2/launch_camera.h);
                       //        in target entity space with +0x3aa bit 2
  Vec3 CamOffset;      // +0x344 CamPoint minus the hero position (same space)
  Vec3 CamVel[2];      // +0x350 mover velocity at this and the previous camera follow
  float CamWeight;     // +0x368 follow distance weight, 1e30 = unset
  int32_t F36c;        // +0x36c
  uint8_t F370, F371, F372;  // +0x370, +0x371 transition data +0x80, +0x372
  uint8_t pad373[9];
  uint32_t F37c[2];    // +0x37c
  uint32_t F384;       // +0x384 transition data +0x81
  float PressTimer;    // +0x388 time since the jump press, 1e30 = not pressed
  float RiseTime;      // +0x38c vy / g of the launch
  float TargetDistXZ;  // +0x390
  float MaxExitAngle;  // +0x394 degrees
  float Time;          // +0x398
  uint32_t BoostFx;    // +0x39c 0 none, 1 boost, 2 max boost
  uint32_t Anim;       // +0x3a0 launch anim hash
  uint8_t F3a4;
  uint8_t Flags3a5, Flags3a6, Flags3a7, Flags3a8, Flags3a9, Flags3aa;  // +0x3a5..+0x3aa
  uint8_t pad3ab[5];
};
static_assert(sizeof(ZipToPointLaunchLocal) == 0x3b0);
static_assert(offsetof(ZipToPointLaunchLocal, WallDist) == 0x1a4 && offsetof(ZipToPointLaunchLocal, ObstacleHandle) == 0x1b8);
static_assert(offsetof(ZipToPointLaunchLocal, EntryVel) == 0x2f4 && offsetof(ZipToPointLaunchLocal, Stick) == 0x324);
static_assert(offsetof(ZipToPointLaunchLocal, PressTimer) == 0x388 && offsetof(ZipToPointLaunchLocal, Anim) == 0x3a0);
static_assert(offsetof(ZipToPointLaunchLocal, Flags3a5) == 0x3a5 && offsetof(ZipToPointLaunchLocal, Flags3aa) == 0x3aa);
static_assert(offsetof(ZipToPointLaunchLocal, F1bc) == 0x1bc && offsetof(ZipToPointLaunchLocal, TargetId) == 0x1d4 &&
              offsetof(ZipToPointLaunchLocal, Id25c) == 0x25c && offsetof(ZipToPointLaunchLocal, Handle2e0) == 0x2e0 &&
              offsetof(ZipToPointLaunchLocal, TargetInv) == 0x21c && offsetof(ZipToPointLaunchLocal, Inv25c) == 0x2a0);
static_assert(offsetof(ZipToPointLaunchLocal, CamPoint) == 0x338 && offsetof(ZipToPointLaunchLocal, CamWeight) == 0x368 &&
              offsetof(ZipToPointLaunchLocal, F36c) == 0x36c &&
              offsetof(ZipToPointLaunchLocal, F372) == 0x372 && offsetof(ZipToPointLaunchLocal, F37c) == 0x37c &&
              offsetof(ZipToPointLaunchLocal, F384) == 0x384 && offsetof(ZipToPointLaunchLocal, F3a4) == 0x3a4);

// ---- processor: HeroStateZipToPointLaunch (0x540 bytes) ------------------------------------------

// Motion warp state (engine; init 0x32d1340, SetFrame 0x32d1dc0, update 0x32d21a0), 0xa0 bytes. Moves the
// hero along the clip's root motion, corrected so the motion still to play ends at the requested place.
struct MotionWarp {
  uint32_t Hero;        // +0x00 hero handle
  uint32_t Comp;        // +0x04 hero component 0xba9e3a0 +0x1c (root motion source, 0x29bd7b0)
  uint32_t Clip;        // +0x08 instance +0x42c
  Mat4 Frame;           // +0x0c used instead of the hero matrix when HasFrame
  float Window[4];      // +0x4c clip times: translation [0]..[1], turn [2]..[3] (0x3425fd39, 0xa2db0e32,
                        //       0x7452c742, 0x654cd1bc)
  Vec3 ClipTrans;       // +0x5c whole-clip root translation, hero-scaled
  float ClipTurn;       // +0x68 whole-clip root turn (0x3127b50)
  float AxisMin[3];     // +0x6c 0.1: |ClipTrans_i| <= this gives the time-based factor
  float TurnMin;        // +0x78 5 deg, the same for ClipTurn
  float MaxRate[3];     // +0x7c correction per clip second, < 0 = off
  float MaxPoseFrac[3]; // +0x88 correction per unit of root pose translation, < 0 = off
  float MaxTurnRate;    // +0x94
  float MaxTurnFrac;    // +0x98
  uint8_t Complete;     // +0x9c factor when nothing remains (init argument)
  uint8_t HasFrame;     // +0x9d
  uint8_t KeepSign;     // +0x9e
  uint8_t Heading;      // +0x9f
};
static_assert(sizeof(MotionWarp) == 0xa0 && offsetof(MotionWarp, ClipTrans) == 0x5c && offsetof(MotionWarp, MaxRate) == 0x7c &&
              offsetof(MotionWarp, MaxTurnFrac) == 0x98);

// 0x28cbdd0(comp, inst, out, t0, t1): root motion of the clip instance between t0 and t1 (out +4, +0x14).
struct RootDelta {
  Quat q;
  Vec3 t;
};
// Layer 0 clip instance fields read by 0x13a32d0.
struct Layer0Inst {
  float Phase;     // +0x3f0 fraction of the duration played
  float Duration;  // +0x400
  float Rate;      // +0x404
};

// One root-motion window of the sample (0x32d0f90 output, 0x7c bytes with the remaining time).
struct WarpWindow {
  uint8_t F0;
  uint8_t pad01[3];
  Quat Q;               // +0x04 RootDelta rotation
  Vec3 T;               // +0x14 RootDelta translation times the hero scale, rotated by q0
  uint8_t F20[0x78 - 0x20];  // identity quaternions at +0x24, +0x40, +0x5c
  float Remaining;      // +0x78
};
static_assert(sizeof(WarpWindow) == 0x7c);

// 0x32d16f0 sample state (0x274 bytes, on 0x32d21a0's stack).
struct WarpSample {
  Mat4 M;               // +0x000 Frame, or the hero matrix with unit rows
  Mat4 Inv;             // +0x040 InverseRigid(M)
  uint8_t PoseFlag;     // +0x080 hero component +0x538.. (root pose)
  uint8_t pad81[3];
  Quat PoseQ;           // +0x084
  Vec3 PoseT;           // +0x094 times the hero scale
  uint8_t PoseRest[0xf8 - 0xa0];
  WarpWindow A;         // +0x0f8 translation window [max(W0, now), max(min(W1, end), ..)]
  WarpWindow B;         // +0x174 turn window
  WarpWindow Whole;     // +0x1f0 [now, end], end = max(now, t)
  float Now;            // +0x26c instance phase * duration
  float Rate;           // +0x270 instance +0x404
};
static_assert(sizeof(WarpSample) == 0x274 && offsetof(WarpSample, B) == 0x174 && offsetof(WarpSample, Now) == 0x26c);

struct WarpEngine {
  virtual bool HeroAlive() = 0;                         // 0x28a8970(W) != 0
  virtual bool HeroMatrix(Mat4* m, Vec3* scale) = 0;    // [hero] rows and +0x70; false: none, scale 0x837c650
  virtual bool Instance(float* phase, float* duration, float* rate) = 0;  // inst +0x3f4, +0x400, +0x404
  virtual const uint8_t* RootPose() = 0;                // hero component +0x538, 0x78 bytes
  virtual RootDelta Root(float t0, float t1) = 0;       // 0x28cbdd0 on W's component and instance
};

// 0x32d1340 arguments resolved from the hero and the instance.
struct WarpInitArgs {
  uint32_t Hero, Comp, Clip;
  float Config[4];      // 0x3256e90 lookups for the Window hashes, -1 = absent
  float Duration;       // inst +0x400
  bool HasComp;         // 0x29bd7b0(W+4) != 0
  bool Complete;
};
void WarpInit(MotionWarp& w, const WarpInitArgs& a, WarpEngine& e);
bool WarpSampleState(const MotionWarp& w, WarpSample& s, float t, WarpEngine& e);   // 0x32d16f0
Vec3 WarpTranslate(const MotionWarp& w, const WarpSample& s, const Vec3& p, float dtc);  // 0x32d22b0
Vec3 WarpTurn(const MotionWarp& w, const WarpSample& s, const Vec3& dir, float dtc);     // 0x32d1e80
// 0x32d21a0: t = clip time to reach, dt scaled by the instance rate.
void WarpUpdate(const MotionWarp& w, Vec3* pos, Vec3* dir, const Vec3& inPos, const Vec3& inDir, float t, float dt,
                WarpEngine& e);

struct ZipToPointLaunch {
  uint8_t base[0x18];
  float TimeScale;           // +0x18 batch A dt scale
  uint8_t base1c[0x100 - 0x1c];
  // Entity reference +0x100..+0x183 (vf26 0x139b260); copied to +0x300 at the plant.
  uint32_t TargetHandle;     // +0x100 target entity id (transition data +0x24; LedgePath kind at component +0x87)
  float TargetWorld[4][4];   // +0x104 its world matrix (identity 0xa019980 without the entity)
  float TargetInv[4][4];     // +0x144 Inverse(TargetWorld)
  Vec3 LocalPoint;           // +0x184 target point in entity space (td +0x2c; the ledge point at LedgeT)
  Vec3 WorldPoint;           // +0x190 (TargetWorld row 3 + LocalPoint) rotated by TargetWorld (vf27)
  Vec3 ForcedFacing;         // +0x19c entity-space facing (td +0x38); nonzero: flight facing = target row 2
  Vec3 WorldFacing;          // +0x1a8 ForcedFacing rotated by TargetWorld (vf27)
  float TargetLocal[4][4];   // +0x1b4 Target in entity space: Target * TargetInv (vf43); 16-byte rows
  float Target[4][4];        // +0x1f4 target transform: rows 0-2 rotation, row 3 position (TargetLocal * TargetWorld)
  float LedgeT;              // +0x234 ledge parameter (td +0x58, 1e30 = none)
  float LedgeOffset;         // +0x238 td +0x5c: vf43 moves the ledge point this far along the exit direction
  uint32_t CustomActor;      // +0x23c CustomPointLaunch actor id (0xf981d0 of component 0xb1f88f0)
  int32_t Bone;              // +0x240 td +0x44: >= 0 locator index on component 0xc24ffc0
  uint32_t HeroComp1c;       // +0x244 hero component 0xb262970 (ManualSpaceReservation) +0x1c
  MotionWarp Warp;           // +0x248
  uint32_t Substate;         // +0x2e8 1, 2: flight rate from distance (StartFlying)
  uint8_t pad2ec[0x2f8 - 0x2ec];
  float FlyRateBase;         // +0x2f8
  float FlyRate;             // +0x2fc play rate of the fly clip with Substate 1, 2
  // Entity reference +0x300..+0x383: td +0x48 at OnEnter, the copy of +0x100..+0x183 at the plant (0x139d2b0).
  uint32_t PlantHandle;      // +0x300
  float PlantWorld[4][4];    // +0x304
  float PlantInv[4][4];      // +0x344
  float PlantedHero[4][4];   // +0x384 PlantedWorld * PlantWorld (vf27): the planted hero matrix in world space
  float PlantedWorld[4][4];  // +0x3c4 hero world * TargetInv at the plant; PlantedHero * PlantInv (vf44)
  Vec3 EntryVel;             // +0x404
  Vec3 IntroVel;             // +0x410 velocity at the intro exit (0x13a1af0)
  float IntroAccelXZ;        // +0x41c
  float IntroAccelY;         // +0x420
  float Speed;               // +0x424 zip speed
  float Drag;                // +0x428 deceleration
  float TargetSlow;          // +0x42c speed removed for a target moving toward the hero
  float SpeedFloor;          // +0x430
  float Intercept;           // +0x434 extra speed to catch a moving target (0x139e910)
  uint8_t IntroMoved;        // +0x438 1 in 0x13a2330, cleared at the start of vf32
  uint8_t Planted;           // +0x439 set by 0x139d2b0, cleared by 0x139e4c0
  uint8_t pad43a[2];
  Vec3 LedgeFacing;          // +0x43c SlerpDir(-ledge normal, toward the ledge point) (vf30 0x139baf0)
  Vec3 LocalOffset;          // +0x448 target offset in target space (with UseTargetForward)
  uint8_t UseTargetForward;  // +0x454 (0x13a5180): base exit direction = target row 2
  uint8_t pad455;
  uint8_t Probe[2][4];       // +0x456, +0x45a collision query handles (intro)
  uint8_t pad45e[2];
  float F460;                // +0x460 0.1 at StartFlying
  Vec3 ExitDir;              // +0x464 copy of the driver's exit direction (0x13a0630)
  Vec3 ExitDirLocal;         // +0x470 ExitDir * TargetLocal
  float RootLift;            // +0x47c 0 at vf10 0x1399c10; height carried by the fly motion 0x13a2eb0
  uint32_t Phase;            // +0x480 clip id of the current phase
  uint32_t PhaseIntro;       // +0x484 play rate 1.5
  float IntroMaxT;           // +0x488 intro exit at this layer time
  uint32_t PhaseIntro2;      // +0x48c 0: intro goes to PhaseApproach
  float F490;                // +0x490
  uint32_t PhaseApproach;    // +0x494
  float IntroTime;           // +0x498
  float F49c;                // +0x49c
  uint32_t PhaseFly;         // +0x4a0
  float ZipTime;             // +0x4a4 fly clip duration (0x139f5f0: speed = distance / ZipTime)
  float FlyMaxT;            // +0x4a8 fly phase time limit (1e30 at entry)
  float FlyMinT;             // +0x4ac fly clip time before the rate follows the time to target
  float F4b0;                // +0x4b0 -1 at entry; > 0 selects 0x13a2eb0 in the fly phase
  float F4b4;                // +0x4b4 fly clip root translation length (0x28cbd40)
  uint32_t PhaseApproach2;   // +0x4b8
  float Approach2Time;       // +0x4bc PhaseApproach2 clip duration
  float AlignEnd;            // +0x4c0 Align blend end (layer time)
  uint32_t PhasePlanted;     // +0x4c4
  float PlantedTime;         // +0x4c8 planted clip duration
  float PlantMinT;           // +0x4cc planted: window after this layer time
  float F4d0, F4d4;          // +0x4d0 planted clip ranges 0xafea2dde (>= 0), 0x3bff28c9 (duration without)
  uint32_t PhaseWindow;      // +0x4d8
  float WindowMinT;          // +0x4dc
  uint8_t WindowAlt;         // +0x4e0 graph 0x5398d53b == 0xb5f3b93b at the last swap
  uint8_t WindowSwap;        // +0x4e1
  uint8_t pad4e2[2];
  uint32_t F4e4;             // +0x4e4 td +0x7c
  uint8_t F4e8;              // +0x4e8
  uint8_t pad4e9[0x4ec - 0x4e9];
  Vec3 LateOffset;           // +0x4ec added by LateRoot 0x13a3a90 (0 at vf10 0x1399c10, no other writer)
  uint32_t ObjFlags;         // +0x4f8 bits mirrored to [+0xf0]+0xa8 (StartFlying)
  uint8_t AltSetup;          // +0x4fc ZipSpeedSetup uses 0x139f5f0
  uint8_t F4fd, F4fe, F4ff, F500, F501, F502, F503, F504, F505, F506, F507;  // +0x4fd..+0x507
  uint8_t Mirror;            // +0x508 blend yaw = 1 - yaw
  uint8_t F509, F50a, F50b, F50c, F50d, F50e, F50f;  // +0x509..+0x50f
  uint8_t FaceTargetForward;  // +0x510 flight facing from target row 2; also folds the blend yaw
  uint8_t F511;
  uint8_t RootBackward;      // +0x512 FollowRoot in PhaseApproach2: back along the target forward
  uint8_t F513, F514, F515;  // +0x513..+0x515
  uint8_t WebLinesOn;        // +0x516 1 at vf10 0x1399c10; 0 when the clip has the range but not the event
  uint8_t F517;              // +0x517 OnExit also releases hero signal 1
  uint32_t Lines[2];         // +0x518 web line handles of WebLines, 0 at vf10
  // Clip events (vf29 0x139b950, 0x139ed80).
  float EventTime;           // +0x520 event 0xc2b52c3b time (0.1)
  uint32_t EventClip;        // +0x524 instance id of the clip with that event
  float RangeTime;           // +0x528 range 0x430d2232 (0.15)
  uint32_t RangeClip;        // +0x52c instance id of the clip with that range
  uint8_t EventMode;         // +0x530 F515 ? 1 : 3, or the event payload +0x138
  uint8_t pad531[3];
  uint8_t EventData[8];      // +0x534 event payload +0x164
  uint8_t pad53c[4];
};
static_assert(offsetof(ZipToPointLaunch, Warp) == 0x248 && offsetof(ZipToPointLaunch, Substate) == 0x2e8 &&
              offsetof(ZipToPointLaunch, PlantedWorld) == 0x3c4 && offsetof(ZipToPointLaunch, IntroAccelY) == 0x420 &&
              offsetof(ZipToPointLaunch, Planted) == 0x439 && offsetof(ZipToPointLaunch, F460) == 0x460);
static_assert(offsetof(ZipToPointLaunch, PhaseIntro2) == 0x48c && offsetof(ZipToPointLaunch, FlyMinT) == 0x4ac &&
              offsetof(ZipToPointLaunch, PhaseApproach2) == 0x4b8 && offsetof(ZipToPointLaunch, ObjFlags) == 0x4f8 &&
              offsetof(ZipToPointLaunch, F507) == 0x507 && offsetof(ZipToPointLaunch, F50f) == 0x50f);
static_assert(sizeof(ZipToPointLaunch) == 0x540 && offsetof(ZipToPointLaunch, Target) == 0x1f4 &&
              offsetof(ZipToPointLaunch, UseTargetForward) == 0x454 && offsetof(ZipToPointLaunch, ExitDirLocal) == 0x470);
static_assert(offsetof(ZipToPointLaunch, ZipTime) == 0x4a4 && offsetof(ZipToPointLaunch, AltSetup) == 0x4fc);
static_assert(offsetof(ZipToPointLaunch, TargetWorld) == 0x104 && offsetof(ZipToPointLaunch, TargetInv) == 0x144 &&
              offsetof(ZipToPointLaunch, LocalPoint) == 0x184 && offsetof(ZipToPointLaunch, WorldFacing) == 0x1a8 &&
              offsetof(ZipToPointLaunch, TargetLocal) == 0x1b4 && offsetof(ZipToPointLaunch, HeroComp1c) == 0x244 &&
              offsetof(ZipToPointLaunch, PlantHandle) == 0x300 && offsetof(ZipToPointLaunch, PlantInv) == 0x344 &&
              offsetof(ZipToPointLaunch, PlantedHero) == 0x384 && offsetof(ZipToPointLaunch, F4e4) == 0x4e4 &&
              offsetof(ZipToPointLaunch, F4d4) == 0x4d4 && offsetof(ZipToPointLaunch, WebLinesOn) == 0x516 &&
              offsetof(ZipToPointLaunch, Lines) == 0x518 && offsetof(ZipToPointLaunch, EventTime) == 0x520 &&
              offsetof(ZipToPointLaunch, EventData) == 0x534 &&
              offsetof(ZipToPointLaunch, LedgeFacing) == 0x43c);
static_assert(offsetof(ZipToPointLaunch, EntryVel) == 0x404 && offsetof(ZipToPointLaunch, Intercept) == 0x434 &&
              offsetof(ZipToPointLaunch, LocalOffset) == 0x448 && offsetof(ZipToPointLaunch, Phase) == 0x480 &&
              offsetof(ZipToPointLaunch, PhaseWindow) == 0x4d8 && offsetof(ZipToPointLaunch, FaceTargetForward) == 0x510 &&
              offsetof(ZipToPointLaunch, RootBackward) == 0x512 && offsetof(ZipToPointLaunch, Probe) == 0x456 &&
              offsetof(ZipToPointLaunch, IntroMoved) == 0x438 && offsetof(ZipToPointLaunch, TimeScale) == 0x18 &&
              offsetof(ZipToPointLaunch, IntroMaxT) == 0x488 && offsetof(ZipToPointLaunch, PlantMinT) == 0x4cc &&
              offsetof(ZipToPointLaunch, WindowMinT) == 0x4dc && offsetof(ZipToPointLaunch, WindowSwap) == 0x4e1);

// ---- processor phases (batch A 0x139e0e0 parts) ---------------------------------------------------

// Engine state and calls of the processor phase functions outside the processor and the hero graph.
// `Hero` = [[p+0x10]] world matrix (identity 0xa019980 when null); vf+0xb0 is p.Target.
struct HoldStep;
struct FlightStep;
struct RootStep;
// Argument of the facing request 0x28c8f30(g, &fwd, &req).
struct FacingRequest {
  Vec3 Dir;
  float MaxRate = 1e5f, F10 = 0.0f, F14 = 1e30f;
  uint8_t F18, F19 = 1, F1a = 1;
};
// Engine reads of the processor queries (below) shared with the phase functions.
struct QueryEngine {
  virtual Mat4 HeroMatrix() = 0;   // [[p+0x10]]
  virtual float TimeInPhase() = 0;  // 0x3673d20(p, 0): layer 0 time of the hero graph (0x28cc750)
  virtual bool LayerDone() = 0;    // !(g+0xa0 & 1) || (g+0xa8 & 1) (0x3673dc0(p, 0))
  virtual bool NearEnd(float thr) = 0;  // 0x28cb900(g, thr, 0)
  // The mover 0x35357e0 of entity +0x100 (0x28a8970): its velocity 0x352f6f0. False without one.
  virtual bool TargetVelocity(Vec3* v) = 0;
};

struct ProcEngine : QueryEngine {
  virtual float TimeToTarget() = 0;           // vf+0xa0 0x139ab60
  virtual bool Layer0Phase(float* phase) = 0;  // layer 0 instance +0x3f0 (false: no instance)
  virtual float RequestedDuration() = 0;      // +0x400 of the instance of the last Request
  virtual void ZipSpeedSetup() = 0;           // 0x139f910
  // 0x13a1af0
  virtual void IntroAttach() = 0;             // 0x13a0430(p), mover +0x154 |= 1
  virtual Vec3 MoverVelocity() = 0;           // mover [+0xf0]+0xf8 vf+0x80(1)
  virtual bool TrackerVelocity(Vec3* v) = 0;  // tracker [+0xf0]+0x250 present: its +0x104
  virtual float MoverHeight() = 0;            // fmin(0x35139b0(mover), mover +0x6e0)
  virtual float MoverF6dc() = 0;              // mover +0x6dc
  // arrival
  virtual void PlantedMessages() = 0;         // 0x139d2b0 message 0x4e1801ad to the target (and obstacle)
  virtual void WindowDetach() = 0;            // 0x139e4c0 before its +0x439 = 0
  // StartFlying 0x13a12f0
  virtual uint8_t TargetKind() = 0;           // LedgePath +0x87 of entity +0x100, 0 without one
  virtual void SetGraphHash(uint32_t var, uint32_t value) = 0;  // 0x28ce990(g, var, value)
  virtual void BendableNotify() = 0;          // +0x4fd / +0x4fe with the tracker: 0xba40e0
  virtual void WarpInit() = 0;                // 0x32d1340(+0x248, hero, instance, 0, 0)
  virtual void TrackerLedge() = 0;            // !+0x50a && +0x50b: 0xf32d30(tracker, ref(+0x100, +0x234))
  virtual void GraphFlag() = 0;               // 0x28ceaf0(g, 0x65df552d, 0)
  virtual void HeroF32780() = 0;              // +0x4fe: 0xf32780([+0x10])
  virtual void ObjSetFlag(uint32_t bit, bool on) = 0;  // [[+0xf0]+0xa8] vf+0x50 (on) / vf+0x58 (off)
  // Tracker ([+0xf0]+0x250) ledge point: tracker +0x54..+0x97 copied, entity 0x34d2d20(tracker +0x88) live,
  // point = 0xfaa060 (+4); also sends 0xba40e0 to the entity's component 0xae9d900. False without either.
  virtual bool TrackerPoint(Vec3* pt) = 0;
  virtual Quat LayerRootQuat() = 0;                // 0x28ccad0(g, &out): out +4, layer 0 root rotation
  virtual void GraphRootPose(Quat* q, Vec3* t) = 0;  // g +0x5b4, +0x5c4
  // 0x2beead0(+0x456) && (Coll_GetResult(+0x456) | Coll_GetResult(+0x45a)); each Coll_GetResult releases
  // (writes) its handle in p.Probe.
  virtual bool IntroProbeHit(ZipToPointLaunch& p) = 0;
  virtual float TimeInState() = 0;  // 0x3673d70(p)
  virtual Vec3 GraphRootVelocity() = 0;  // g +0x54c
  virtual Vec3 ClipRootMotion() = 0;     // 0x28ccbe0(g, &out, 1): out +0x14, root translation of the layer 0 clip
  // 0x28c8f30(g, fwd, &r) -> al: turns the hero toward r.Dir now and rewrites *fwd.
  virtual bool RequestFacing(Vec3* fwd, const FacingRequest& r) = 0;
  // vf32 sub-motion effects
  virtual void ApplyHold(const HoldStep& s) = 0;  // 0x3509be0 mover up, 0x3514690 mover set
  virtual void HeroMove(const FlightStep& s) = 0;  // HeroState_Move 0x119e880(p, &Disp, &Facing, 0)
  virtual void MoverMove(const RootStep& s) = 0;   // MoverStandard_Move 0x35145b0(mover, &Vel, &Facing, Faced, 0)
  virtual uint32_t GraphHash(uint32_t var) = 0;  // 0x28cc260(g, var)
  // 0x139e770: h = 0x28ce180(g, clip, 0); instance 0x28b6720(h): *range = EntityConfig_Range(hero, instance,
  // 0x3bff28c9), vf+0xf8(p, instance, clip) (empty in the base, WallClipStarted for ZipToWall); 0x28cc150(g, h).
  // False without an instance.
  virtual bool WindowClipRange(uint32_t clip, float* range) = 0;
  // Message 0xd351d5b3 (0x2a3eea0, list 0xbb51c20, hero id) with +0x138 = target, flags |= 0x200.
  virtual void FlightDoneMessage(uint32_t target) = 0;
  virtual WarpEngine& Warp() = 0;   // the motion warp's engine queries
  virtual void TargetNotify() = 0;  // +0x100 entity (0x28a8970), component 0xae9d900: 0xba4e20(comp, hero id)
  virtual void MoverTimeScales() = 0;  // 0x139e660 with +0x500: hero component 0xc22b210 setters 0x350c8e0,
                                       // 0x350cab0, 0x350c7e0, 0x350cbb0 with 3.0
  // Root motion reads of 0x13a32d0 / 0x13a3a90.
  virtual Layer0Inst Layer0Instance() = 0;  // 0x28d2480(g+0x70) -> 0x28b6720 (not null-checked)
  virtual RootDelta ClipRootDelta() = 0;    // 0x28cbcf0(g, &out) = 0x28cbe50(g, layer 0, out, 0, 1e6)
  virtual RootDelta Layer0Root(float t0, float t1) = 0;  // 0x28cbdd0(g, layer 0 instance, &out, t0, t1)
  virtual RootDelta GraphRoot(float t0, float t1) = 0;   // 0x28cbd60(g, &out, t0, t1) on layer 0
  virtual Vec3 ActorPosition() = 0;         // Driver_ActorPosition 0x29ba760(p)
  virtual void WallNormalSet(const Vec3& n) = 0;  // 0x10bb390([[p+0xf0]+0xf0], &n, 1): its +0xeac and +0xea0
  // Coll_IssueSweep 0x2c00900(0x9f57530, &h, q, &from, &to, radius, 2, "IssueAirSlingValidation") over the query
  // 0x2bcdee0(q, 5), 0x2bd6cd0(q, 0), 0x2bd6bc0(q, hero), q +0x14 bit 0 cleared; returns h.
  virtual uint32_t SlingSweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual void WebLines() = 0;  // vf36 0x139cf50(p, 0)
};

// Engine side of WebLines. The rope calls go to the hero rope manager [cache+0x2e8] (msm2/webline.h).
struct WebLineEngine {
  virtual float TimeInPhase() = 0;  // 0x3673d20(p, 0)
  // 0x29bd7b0(+0x244), the hero's ManualSpaceReservation 0xb262970; when it resolves 0x14650b0(r, &p) and
  // 0x14650e0(r, 1.0).
  virtual void ReserveSpace(uint32_t handle, const Vec3& p) = 0;
  virtual bool Ropes() = 0;  // [cache+0x2e8] is not null
  // 0x3093c20(0x9f0c528, ref): the record's object +0x30 when the record has type 4 and the object's vf+8 is
  // [0x9c3fef8]+8 or its vf+0x40 passes; 0 otherwise.
  virtual uint64_t RopeAsset(uint64_t ref) = 0;
  virtual void Acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg) = 0;  // 0xaac7a0(m, .., 0, 0)
  virtual void SetFarEntity(uint32_t handle, uint32_t entity, const Vec3& p) = 0;  // 0xab5290(m, .., local 0)
  virtual void ReleaseHandle(uint32_t* handle) = 0;  // 0xab25e0(m, handle, 0, 0)
  virtual void ReleaseDelayed() = 0;  // 0x10ebec0(m): ReleaseHandle on m.delayed[0..1], both 0, delay_timer -1
};
// vf36 0x139cf50(p, stop), with WebLinesOn. After EventTime in phase EventClip, with ropes: when Lines[0] is 0,
// Acquire kind 3 with the rope asset EventData (when negative, else cfg 0) into Lines[0] slot 1 (EventMode 0, 1,
// 3), then into the next free of Lines slot 0 (EventMode 2, 3); then each live line's far end goes on TargetHandle
// at Target row 3 (vf37 +0x100, vf38 Target, vf39 joint 0). With stop or after RangeTime in phase RangeClip: with
// ropes ReleaseDelayed when Lines[0] is 0, else ReleaseHandle on both; EventTime and RangeTime = 1e30.
void WebLines(ZipToPointLaunch& p, bool stop, WebLineEngine& e);

// vf33 0x139c5c0: clip play rate of the current phase, through SetRate(rate, 0).
void PlayRate(ZipToPointLaunch& p, anim::AnimGraph& g, ProcEngine& e);
// vf35 0x139caf0 is anim::ZipAnimVars (msm2/anim_zip.h).
// 0x13a1af0: intro clip done, next intro clip or the approach; entry accelerations +0x41c / +0x420.
void IntroNext(ZipToPointLaunch& p, const Mat4& hero, anim::AnimGraph& g, ProcEngine& e);
// vf+0x148 0x139d2b0 / vf+0x150 0x139d570: fly clip done.
void ArrivePlanted(ZipToPointLaunch& p, const Mat4& hero, anim::AnimGraph& g, ProcEngine& e);
void ArriveWindow(ZipToPointLaunch& p, anim::AnimGraph& g, ProcEngine& e);
// 0x13a12f0: approach done, start the fly clip.
void StartFlying(ZipToPointLaunch& p, const Mat4& hero, anim::AnimGraph& g, ProcEngine& e);

// 0x13a4630: the hero holds still (follows the tracker's ledge point with +0x504) and, in the second
// approach phase, turns toward the target: RequestFacing(&fwd, {Dir = target direction off the hero's up axis
// (hero forward when within 1 mm), F18 = AngleBetween(Dir, fwd) < 45 deg}), fwd = hero forward. The basis uses
// the rewritten fwd. The processor is not written.
struct HoldStep {
  bool SetUp;     // +0x4ff: mover +0x104 = Up, 0x3509be0(mover +0x5f4, &Up)
  Vec3 Up;
  Mat3 Basis;     // 0x311d2f0(fwd after the facing request, up)
  Vec3 Vel;       // 0x3514690(mover, &Vel, &Basis)
};
HoldStep Hold(const ZipToPointLaunch& p, const Mat4& hero, ProcEngine& e);
// 0x13a3e40(p, dt, T, basis, a, b): moves the hero onto T with the clip's root pose; the turn toward `basis`
// is blended in over LayerTime(0) in [a, b]. SetUp is true, Vel = new position - hero position.
HoldStep Align(const Mat4& hero, const Mat4& T, const Mat3& basis, float a, float b, anim::AnimGraph& g,
               ProcEngine& e);
// vf+0xc0 0x139b230: Mul(PlantedWorld, PlantWorld).
Mat4 PlantedTarget(const ZipToPointLaunch& p);
// 0x13a3a90(p, dt, frame): the clip's root motion since t0 (F4d0 in PhasePlanted, else FlyMaxT) applied in
// `frame` (p.Target when null) plus LateOffset: Vel = that point - ActorPosition, Basis = BasisFromDirY(up,
// row 2 of QuatToMat(root q) * frame) with up its row 1, or (0, 1, 0) when that row's y > 0.995. SetUp is true.
HoldStep LateRoot(const ZipToPointLaunch& p, const Mat4* frame, anim::AnimGraph& g, ProcEngine& e);
struct FlightStep {
  Vec3 Disp, Facing;  // arguments of Move 0x119e880
};
// 0x13a2330(p, dt): intro fall. EntryVel gains IntroAccelY (only downward unless rising) and its XZ speed
// IntroAccelXZ; Disp = average velocity * dt; Facing = target XZ direction (target forward with
// FaceTargetForward), hero forward for the first 0.1 s. A probe hit zeroes EntryVel and both accelerations.
FlightStep IntroFly(ZipToPointLaunch& p, const Mat4& hero, float dt, ProcEngine& e);
// 0x13a4310(p, dt, flag): MoverStandard_Move 0x35145b0(mover, &Vel, &Facing, Faced, 0). Faced =
// RequestFacing(&Facing, {Dir = target XZ direction, F18 = flag}), Facing starting as the same direction; Vel = graph root velocity in hero space, or with RootBackward in
// PhaseApproach2 its length back along the target forward.
struct RootStep {
  Vec3 Vel, Facing;
  bool Faced;
};
RootStep FollowRoot(const ZipToPointLaunch& p, const Mat4& hero, bool flag, ProcEngine& e);
// 0x13a2eb0(p, dt): fly toward the target at the clip's pace. From the hero lowered by RootLift, the step to the
// target is scaled by s = |vel.xz| / |root.xz| (1 when |root.xz| < 0.001), vel = graph root velocity, root =
// ClipRootMotion. RootLift gains vel.y while layerTime < F4b0, then decays by |min(vel.y, 0)| / |min(root.y, 0)|
// (1 when the divisor < 0.001) down to 0, and is added back to the new height. Facing: the target forward with
// FaceTargetForward, else the target XZ direction, the hero forward within 0.5 of the target.
FlightStep FlyRootPaced(ZipToPointLaunch& p, const Mat4& hero, const Vec3& vel, const Vec3& root, float layerTime);
// 0x13a29a0(p, dt; dt unused): fly straight at the target at the graph root's XZ speed. From the hero lowered by
// RootLift, the step is the direction to the target times |vel.xz| (along +x when the distance^2 < 1e-15); RootLift
// gains vel.y and is added to the new height. Facing as FlyRootPaced (the 0.5 test on the distance from the
// lowered hero).
FlightStep FlyToTarget(ZipToPointLaunch& p, const Mat4& hero, const Vec3& vel);

// vf32 0x139c090(p, dt): per-phase motion. IntroMoved = 0; F460 counts down to MoverTimeScales. Intro: F4ff ?
// Align(vf+0xc0, basis of its row 1 XZ) : Hold. Approach, Intro2: F504 ? Hold : F505 ? FollowRoot(0) : IntroFly.
// Approach2: F500 or PhaseIntro ? FollowRoot(1) (F4ff clear: Hold) : Align(vf+0xc0, basis of the target XZ
// direction). Fly: FlightUpdate with Substate 0 (the caller supplies TargetSlow); else with TimeInPhase in
// [FlyMinT, FlyMaxT]: FlyRootPaced with F4b0 > 0 or Substate 2, else the motion warp curve (SetFrame
// 0x32d1dc0 to the hero position facing the target forward, WarpUpdate toward the target with t = FlyMaxT, Move
// by the difference); past FlyMaxT LateRoot(p.Target); before FlyMinT FlyToTarget.
// Other phases: FlightUpdate.
void PhaseMotion(ZipToPointLaunch& p, const Mat4& hero, float dt, anim::AnimGraph& g, ProcEngine& e);

// vf34 0x139c7c0: window clip swap with WindowSwap, then the phase change when the layer is done (or a phase
// condition holds): IntroNext, Request(PhaseApproach2), StartFlying, FlightDoneMessage + ArrivePlanted or
// ArriveWindow.
void PhaseChange(ZipToPointLaunch& p, const Mat4& hero, anim::AnimGraph& g, ProcEngine& e);

// Batch A 0x139e0e0 for one processor (the caller runs it for +0x25 bit 0 set and bit 1 clear): vf32(dt *
// TimeScale), vf35 ZipAnimVars(Phase), vf34, vf35 again when the phase changed, vf33 PlayRate, TargetNotify.
void BatchStep(ZipToPointLaunch& p, float dt, anim::AnimGraph& g, ProcEngine& e);
// 0x13a00d0 IssueAirSlingValidation(p, dt): sphere sweeps (radius 0.4) Probe[0] from A and Probe[1] from B to
// E, which IntroFly reads. A and B = hero position + (0, 1, 0) + EntryVel * 2dt and * 4dt; E = target + (0, 1.1,
// 0), moved toward the hero across XZ by max(d.y / |d|, 0.5) when the target is more than 0.2 above A (d = target
// - A).
void AirSlingValidation(ZipToPointLaunch& p, const Mat4& hero, float dt, ProcEngine& e);

// Engine calls of the processor OnExit 0x139a7a0. Each call that reads a cache pointer or resolves a handle does
// nothing when it is null or does not resolve.
struct ProcExitEngine {
  virtual void BaseExit() = 0;          // StateProcessorBase::vf13 0x3674a80 (its vf+0x90 is empty here)
  virtual uint8_t* Mover() = 0;         // [[p+0xf0]+0xf8] MoverStandard bytes, null without one
  virtual void MoverFlagsClear() = 0;   // 0x119e210: hero component 0xc22b320 +0x77c &= ~0xa0
  virtual void MoverTimeScales() = 0;   // hero component 0xc22b210 setters 0x350c8e0/cab0/c7e0/cbb0 with 3.0
  virtual void MoverUp(const Vec3& up) = 0;  // 0x3509be0(mover +0x5f4, &up)
  virtual void RiderRelease() = 0;      // 0x3533ce0(0x35139d0(mover), 0)
  virtual void TargetExit() = 0;        // entity +0x100 (0x28a8970), its component 0xae9d900: 0xba4280(comp, hero id)
  virtual void MoverManagerExit() = 0;  // 0x350cd30([cache+0xf0])
  virtual void TrackerExit() = 0;       // 0xf2f430([cache+0x250]): +0x13a = 1
  virtual void GraphRestart() = 0;      // 0x28cb150([cache+0x50], 0)
  virtual void Signal(uint32_t id) = 0;  // [cache+0x60] vf+0x58(id, 2)
  virtual void WebLines(bool stop) = 0;  // vf36 0x139cf50
  virtual bool ReservationRelease() = 0;  // 0x29bd7b0(+0x244) resolves: 0x1465100(h, 1), 0x1465110(h, 0), true
  virtual void CustomActorExit() = 0;   // +0x23c (0x28a8970): 0x2bd7300(hero component 0xbe27550 +0x3bc, entity)
  virtual void ObjClear(uint32_t flags) = 0;  // [cache+0xa8] vf+0x58(flags)
  virtual void Flag2a8() = 0;           // [cache+0x2a8] +0x88 |= 8
  virtual void GraphHash(uint32_t var, uint32_t value) = 0;  // 0x28ce990([cache+0x50], var, value)
  // 0x2a3eea0(0xbb51c20, 0x7a29b704, hero id, ...) with +0x138 = target, +8 and +0x18 |= 0x200.
  virtual void ExitMessage(uint32_t target) = 0;
};
enum class ExitTo { None, Fall, Other };  // OnExit's next state: none, HeroStateFall 0xb244ea0, any other
// vf13 OnExit 0x139a7a0(p, next, arg). With a mover: +0x154 bit 0 and +0x77c bit 0x200 cleared, MoverFlagsClear,
// F50f: +0x154 |= 0x40000, F500: MoverTimeScales, +0x104 = up (vf40; the base 0x139d2a0 gives (0, 1, 0)),
// MoverUp, RiderRelease. Then TargetExit, MoverManagerExit, F507: TrackerExit, into a fall GraphRestart, F517:
// Signal(1), Signal(0x27), WebLines(stop), ReservationRelease (HeroComp1c = 0 when it resolved), CustomActorExit,
// ObjClear(ObjFlags), Flag2a8, direction tag 0x4548da6 = any, and with a next state ExitMessage(TargetHandle).
void ProcOnExit(ZipToPointLaunch& p, ExitTo next, const Vec3& up, ProcExitEngine& e);

// ---- processor queries (called by the driver) -----------------------------------------------------

inline bool ProcDone(const ZipToPointLaunch& p) { return p.F513 != 0; }  // 0x139ffd0
inline uint8_t ProcF509(const ZipToPointLaunch& p) { return p.F509; }     // 0x139ffe0
inline uint8_t ProcWindowAlt(const ZipToPointLaunch& p) { return p.WindowAlt; }  // 0x139ffc0
// 0x13a0090: Phase is PhaseIntro, PhaseIntro2, PhaseApproach2, or PhaseApproach without F4e8.
bool IntroGroup(const ZipToPointLaunch& p);
// 0x139e890: true outside the intro group and the fly phase; in the fly phase NearEnd(0.05).
bool ApproachDone(const ZipToPointLaunch& p, QueryEngine& e);
// 0x13a0000(p, 0): Phase is PhasePlanted or PhaseWindow.
inline bool WindowPhase(const ZipToPointLaunch& p) { return p.Phase == p.PhasePlanted || p.Phase == p.PhaseWindow; }
// 0x13a0000(p, check): WindowPhase; with check also TimeInPhase >= F4d0 (planted) and >= WindowMinT (window).
bool Window(const ZipToPointLaunch& p, bool check, QueryEngine& e);
// 0x13a0fd0: window phase, !F509, !F513 and (TimeInPhase >= WindowMinT or the layer is done).
bool WindowEnd(const ZipToPointLaunch& p, QueryEngine& e);
// 0x13a0500: planted with the layer done, or the window phase past WindowMinT.
bool CanLaunch(const ZipToPointLaunch& p, QueryEngine& e);
// vf+0xa0 0x139ab60: seconds to the target. Substate 1, 2: from the clip times; else distance over the zip
// speed (corrected for a moving target entity; with F4e8 the mean of the current and the dragged speed).
float TimeToTarget(const ZipToPointLaunch& p, QueryEngine& e);

// (dx, 0, dz) normalized over XZ (max-component prescale); unchanged when both are 0.
Vec3 DirXZ(float dx, float dz);
// sqrt((s*z)^2 + (s*x)^2)*m, s = 1/m, 0 unless 0 < m.
float LenXZ(float x, float z, float m);

// ---- processor zip flight -----------------------------------------------------------------------

// ZipSpeedSetup 0x139f910, main path (+0x4fc clear): writes Speed, Drag, SpeedFloor and Intercept from
// `intercept` = 0x139e910(p, Speed). The moving-target TargetSlow part is not ported.
void ZipSpeedSetup(ZipToPointLaunch& p, const HeroPointLaunchConfig& P, const Vec3& heroPos, float intercept);

// ZipSpeedSetup with +0x4fc set, 0x139f5f0: writes Speed and EntryVel. `heroVel` = MoverStandard
// GetVelocity 0x350f0e0(excludePlatform 0).
void ZipSpeedSetupAlt(ZipToPointLaunch& p, const Vec3& heroPos, const Vec3& heroVel);

// Flight per frame 0x13a4b10 (dt in xmm1). `hero` = hero transform rows (row 2 forward, row 3 position).
// The BendableLine target (handle +0x100) and the moving-target TargetSlow update are not ported: the
// caller supplies TargetSlow after the update in p.TargetSlow.
FlightStep FlightUpdate(ZipToPointLaunch& p, const float (&hero)[4][4], float dt);

// ---- UpdateMotion 0x13ab400: target distance, direction to target, exit direction, press timer ------

struct MotionInputs {
  Vec3 HeroPos;     // hero transform translation ([[driver+0x10]] + 0x30)
  float Dt;         // xmm1
  Vec3 StickDir;    // 0x144e060 world stick direction (read when the window is open)
  float StickMag;   // 0x144e060 magnitude (dead zone 0.02), written to driver +0x324
  bool Pressed;     // 0x1056720(jump 0xd69724b0, 0.1 s buffer) when PressTimer is 1e30
};

// Writes TargetDistXZ, DirToTarget (once), BaseExitDir, ExitDir, Stick, PressTimer and, when the window is
// open (WindowPhase), processor ExitDir/ExitDirLocal. Returns whether the stick branch ran (the exit probe
// follows it). The whole of UpdateMotion is in msm2/launch_motion.h.
bool UpdateExitDir(ZipToPointLaunchLocal& d, ZipToPointLaunch& p, const MotionInputs& in);

// 0x13a0630: processor ExitDir = dir, ExitDirLocal = dir * TargetLocal.
void SetExitDir(ZipToPointLaunch& p, const Vec3& dir);

// ---- launch velocity (CheckTransitions 0x13a5ae0, block 0x13a6149-0x13a6b4e) ----------------------

// World and config inputs the launch block reads outside the driver.
struct LaunchInputs {
  const HeroPointLaunchConfig* P;              // 0x107dec0
  const PointLaunchExitDataSet* Set;           // 0x107ddf0 / 0x107d6a0 / 0x107c920 by driver flags; null if Custom
  const PointLaunchMomentumExitBoostData* Momentum;  // Set->MomentumData array (Set->MomentumCount entries)
  const PointLaunchExitData* Custom;           // CustomPointLaunch exit data (0xf980e0), or null
  const PointLaunchExitSpeedPerkData* SpeedPerk;  // or null when the perk is absent
  bool BoostPerk;                              // PointLaunchBoostPerk (ClassInfo 0xb6b48c0) present
  float TrackerMomentum;                       // 0xf2f7b0: max(tracker+0x338, tracker+0x334)
  bool ObstacleEnabled;                        // global byte 0x9e8329
  bool ObstacleHandleLive;                     // 0x29bd7b0(driver+0x1b8) != null
};

struct LaunchOut {
  float Speed, TimeToPeak, Blend;  // exit speed, time to peak and exit data lerp factor before the velocity
  Vec3 Vel;          // after the obstacle adjust
  float RiseGravity;
  float FallGravity;
  uint32_t Anim;
  Vec3 PreVel;       // before the obstacle adjust (0x13a9170 inputs)
  float PreGravity;
  float HorzSpeed;   // jump data |vel.xz|
  Vec3 Facing;       // jump data facing = Norm(vel.x, 0, vel.z)
  bool FlagF4;       // jump data +0x94 |= 8 (driver +0x3a9 sign bit)
};

// Computes the launch jump and writes driver Power (+0x328), BoostFx (+0x39c), Flags3aa bit 1, RiseTime
// (+0x38c) as the original does.
LaunchOut LaunchVelocity(ZipToPointLaunchLocal& d, const LaunchInputs& in);

// 0x13a9170: reshapes the arc for a wall or ledge ahead. `enabled` = global byte 0x9e8329 set, the handle at
// +0x1b8 not live and !(+0x3a9 & 1).
void ObstacleAdjust(const ZipToPointLaunchLocal& d, bool enabled, uint32_t* anim, Vec3* vel, float* g);

}  // namespace msm2::launch

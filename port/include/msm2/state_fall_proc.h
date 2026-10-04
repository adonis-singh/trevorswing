// HeroStateFall processor (ClassInfo 0xb244ea0, vtable 0x5454c48, 0x4e8 bytes; parent HeroStateJump 0x498
// bytes): per-frame batch A 0x12df410 (shared by the HeroStateJump processors) and batch B 0x12df970 with
// the virtuals they call, OnEnter 0x12d1540 (with HeroStateJump_OnEnter 0x12db620) and OnExit 0x12d1740
// (with HeroStateJump_OnExit 0x12dc930). Layouts of MSM2 v1.131.0.0; only the fields the port reads or
// writes are named. Order and conditions: docs/re/swing-state-machine.md ("HeroStateFall processor").
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state.h"
#include "msm2/webline.h"

namespace msm2::state {

#pragma pack(push, 4)
struct FallProc {
  uint64_t vtable;
  uint8_t pad8[0x10 - 0x8];
  uint64_t actor;      // +0x10
  float dtScale;       // +0x18 0x29ba820: dt = (float)frame dt * dtScale
  uint8_t pad1c[0xe0 - 0x1c];
  double enterTime;    // +0xe0 State: actor time at OnEnter
  uint8_t stateFlags;  // +0xe8 State::OnEnter |= 4
  uint8_t stateE9;     // +0xe9 State::OnEnter: TransitionData +0x21
  uint8_t padea[0xf0 - 0xea];
  uint64_t cache;      // +0xf0 HeroPointerCache
  uint32_t procFlags;  // +0xf8 0x119e120 sets, 0x119e2a0 tests; bit 3 landing allowed, bit 5 set by OnEnter
  uint8_t padfc[0x100 - 0xfc];
  uint8_t landSent;    // +0x100 vf21 sent the landing type to [cache+0x320]
  uint8_t pad101[0x108 - 0x101];
  // +0x108 landing predictor, written by 0x1455380 and reset by 0x1456130.
  uint8_t pad108[0x354 - 0x108];
  Vec3 landPoint;      // +0x354
  uint8_t pad360[0x370 - 0x360];
  float f370;          // +0x370
  uint8_t pad374[0x3a4 - 0x374];
  float timeToLand;    // +0x3a4
  float f3a8;          // +0x3a8 second landing time (> 0 when valid)
  uint8_t pad3ac[0x3b8 - 0x3ac];
  // HeroStateJump.
  float f3b8;          // +0x3b8 TransitionData +0x60: predictor argument (negated)
  float f3bc;          // +0x3bc TransitionData +0x7c
  float f3c0, f3c4, f3c8;  // +0x3c0 config
  float phaseLimit;    // +0x3cc +0x474 bit 7 while the phase time is below it (Fall: -1)
  float f3d0, f3d4, f3d8;  // +0x3d0 config
  float vy;            // +0x3dc vertical speed (sound VerticalSpeed)
  float fallTime;      // +0x3e0 time since the vertical speed became <= 0 (sound FallTime)
  float fallDist;      // +0x3e4 height above the predicted landing point (sound FallDistanceToLanding)
  float f3e8;          // +0x3e8
  float f3ec;          // +0x3ec config
  float lean;          // +0x3f0 air lean spring value (anim variable 0xf8d44865)
  float leanVel;       // +0x3f4 its spring velocity (copied to global 0xb245df8)
  float leanStart;     // +0x3f8 phase time after which leanBlend grows
  float leanRate;      // +0x3fc leanBlend growth per second
  float leanBlend;     // +0x400 <= 1
  float f404;          // +0x404
  float f408;          // +0x408
  Vec3 vel;            // +0x40c velocity for the landing predictor (+0x410 = vy at entry)
  Vec3 f418;           // +0x418 vf34 direction (x, z used)
  uint8_t pad424[0x430 - 0x424];
  Vec3 dir;            // +0x430 horizontal direction, carried along with the platform (vf47)
  uint32_t type;       // +0x43c jump type (TransitionData +0x91)
  uint32_t subtype;    // +0x440 TransitionData +0x92
  float peakY;         // +0x444 highest hero y
  float webTimer2;     // +0x448 phase time for 0x10ebec0 (< 0 off)
  float webTimer1;     // +0x44c phase time for the web line (< 0 off)
  uint32_t anim450;    // +0x450 last requested anim hash
  uint32_t anim454;    // +0x454 entry anim hash (vf40)
  uint32_t leanAnim;   // +0x458 0x28d7c72d
  uint32_t headAim;    // +0x45c crc("Air_HeadAim")
  int32_t trkState460; // +0x460 tracker state when the lean anim was requested (-1 none)
  uint8_t trkFlag464;  // +0x464 0xf2fcb0 at that time
  uint8_t pad465[0x468 - 0x465];
  uint32_t f468;       // +0x468
  uint64_t webCfg;     // +0x46c web line config handle; high dword < 0: look it up
  uint8_t flags474;    // +0x474 bit 0 mover +0x77c bit 7 held, 2 landing event sent, 3 vf34 on, 6 landing anim
                       //        playing, 7 phase time below phaseLimit
  uint8_t flags475;    // +0x475 bit 1 platform attached, 4 fall-distance event sent, 5 OnExit rate
  uint8_t pad476[0x478 - 0x476];
  uint64_t cfg478;     // +0x478 fall-distance event thresholds (+0x30 time, +0x34 distance)
  uint64_t cfg480;     // +0x480
  uint64_t f488;       // +0x488
  uint8_t f490;        // +0x490
  uint8_t pad491[0x498 - 0x491];
  // HeroStateFall.
  uint32_t f498;       // +0x498 TransitionData +0x92
  uint32_t trkHandle;  // +0x49c tracker handle (0x29bd7b0)
  uint32_t h4a0;       // +0x4a0 component handle (ClassInfo 0xb215ce0 +0x1c)
  float t4a4;          // +0x4a4 time in the current fall anim
  int32_t trkState4a8; // +0x4a8 tracker state (-1 none)
  uint32_t anim4ac;    // +0x4ac TransitionData +0x9c (landing anim override)
  uint32_t anim4b0;    // +0x4b0 TransitionData +0xa4
  uint32_t landAnim;   // +0x4b4 selected landing anim (0x12d2a70)
  float f4b8;          // +0x4b8
  float f4bc;          // +0x4bc
  float f4c0;          // +0x4c0
  float f4c4;          // +0x4c4
  float f4c8;          // +0x4c8
  float f4cc;          // +0x4cc anim variable 0x9d1aea3d (1e30 unset)
  uint8_t b4d0, b4d1, b4d2, b4d3, b4d4, b4d5, b4d6, b4d7, b4d8, b4d9;  // +0x4d0
  uint8_t pad4da[0x4dc - 0x4da];
  Vec3 msgDir;         // +0x4dc message 0xdb8be1ed
};
static_assert(sizeof(FallProc) == 0x4e8 && offsetof(FallProc, dtScale) == 0x18 && offsetof(FallProc, enterTime) == 0xe0 &&
              offsetof(FallProc, cache) == 0xf0 && offsetof(FallProc, procFlags) == 0xf8 && offsetof(FallProc, landSent) == 0x100 &&
              offsetof(FallProc, landPoint) == 0x354 && offsetof(FallProc, f370) == 0x370 && offsetof(FallProc, timeToLand) == 0x3a4 &&
              offsetof(FallProc, f3b8) == 0x3b8 && offsetof(FallProc, phaseLimit) == 0x3cc && offsetof(FallProc, vy) == 0x3dc &&
              offsetof(FallProc, lean) == 0x3f0 && offsetof(FallProc, leanBlend) == 0x400 && offsetof(FallProc, vel) == 0x40c &&
              offsetof(FallProc, f418) == 0x418 && offsetof(FallProc, dir) == 0x430 && offsetof(FallProc, type) == 0x43c &&
              offsetof(FallProc, peakY) == 0x444 && offsetof(FallProc, anim450) == 0x450 && offsetof(FallProc, trkState460) == 0x460 &&
              offsetof(FallProc, f468) == 0x468 && offsetof(FallProc, webCfg) == 0x46c && offsetof(FallProc, flags474) == 0x474 &&
              offsetof(FallProc, cfg478) == 0x478 && offsetof(FallProc, f490) == 0x490 && offsetof(FallProc, f498) == 0x498 &&
              offsetof(FallProc, t4a4) == 0x4a4 && offsetof(FallProc, landAnim) == 0x4b4 && offsetof(FallProc, f4cc) == 0x4cc &&
              offsetof(FallProc, b4d0) == 0x4d0 && offsetof(FallProc, b4d9) == 0x4d9 && offsetof(FallProc, msgDir) == 0x4dc);

// MoverStandard (cache+0xf8) fields used here.
struct FallMover {
  uint8_t pad0[0x154];
  uint32_t flags154;   // +0x154 Jump OnEnter |= 0x1000000
  uint8_t pad158[0x3f4 - 0x158];
  Vec3 groundNormal;   // +0x3f4 removed from the predictor velocity while +0x45d
  uint8_t pad400[0x424 - 0x400];
  uint32_t f424;       // +0x424 vf21 landing surface argument
  uint8_t pad428[0x440 - 0x428];
  float f440, f444;    // +0x440 vf21: |f440| - f444 selects the landing type
  float f448;          // +0x448
  uint8_t pad44c[0x45d - 0x44c];
  uint8_t onGround;    // +0x45d
  uint8_t pad45e[0x460 - 0x45e];
  uint8_t f460, f461;  // +0x460
  uint8_t pad462[0x680 - 0x462];
  Vec3 f680;           // +0x680 vf31 lean reference direction
  uint8_t pad68c[0x77c - 0x68c];
  uint32_t flags77c;   // +0x77c
};
static_assert(offsetof(FallMover, groundNormal) == 0x3f4 && offsetof(FallMover, f424) == 0x424 && offsetof(FallMover, f440) == 0x440 &&
              offsetof(FallMover, f448) == 0x448 && offsetof(FallMover, onGround) == 0x45d && offsetof(FallMover, f460) == 0x460 &&
              offsetof(FallMover, f461) == 0x461 && offsetof(FallMover, f680) == 0x680 &&
              offsetof(FallMover, flags77c) == 0x77c && sizeof(FallMover) == 0x780);

// Anim instance from 0x28b6720(0xba9da60, handle), fields read.
struct FallAnimInstance {
  uint32_t hash;       // +0x00
  uint32_t flags;      // +0x04 bit 25: 0x28f3b50 gets &+0x58 instead of +0x50
  uint8_t pad8[0x1e - 0x8];
  uint8_t slot;        // +0x1e 0x28cb150 argument
  uint8_t pad1f[0x50 - 0x1f];
  uint64_t f50;        // +0x50
  uint8_t pad58[0x36c - 0x58];
  uint8_t f36c;        // +0x36c nonzero: as flags bit 25
  uint8_t pad36d[0x3f4 - 0x36d];
  float f3f4;          // +0x3f4
  uint8_t pad3f8[0x400 - 0x3f8];
  float f400;          // +0x400
};
#pragma pack(pop)
static_assert(offsetof(FallAnimInstance, slot) == 0x1e && offsetof(FallAnimInstance, f50) == 0x50 &&
              offsetof(FallAnimInstance, f36c) == 0x36c && offsetof(FallAnimInstance, f400) == 0x400 && sizeof(FallAnimInstance) == 0x404);

// Mutable .data globals.
struct FallGlobals {
  float leanVel;       // 0xb245df8 copy of +0x3f4
  uint8_t noLean;      // 0xb245dfc vf31 off
  uint8_t headAim;     // 0xb245dfd vf31 requests +0x45c
  float groundEps;     // 0x993a5ec (0.01) vf21 mover +0x444 limit
  // 0xb245f80/88/90/98: sound parameter ids of VerticalSpeed, FallTime, FallDistanceToLanding,
  // HeroFallTimeToLand (0x307b760 of the name, computed on first use).
  uint32_t soundId[4];
};

// Arguments of the event sender 0x2a3eea0(0xbb51c20, hash, handle, &handle, ...) that vary between sites.
struct FallEvent {
  uint32_t hash;
  uint32_t a20;        // [rsp+0x20]
  uint8_t b40;         // [rsp+0x40]
  float f48, f50;      // [rsp+0x48], [rsp+0x50]
};

// The state class's vf36 (+0x120): the far end of the web line JumpVf35 shoots.
struct JumpFarEnd {
  virtual void FarEnd(Vec3* point, uint32_t* entity) = 0;
};

// Everything the processor obtains from other systems. Comments: the MSM2 call and its arguments; `graph`
// is [cache+0x50]. As a JumpFarEnd it answers the class's vf36.
struct FallProcEnv : JumpFarEnd {
  virtual const Mat4& Transform() = 0;          // [actor]: rows X, Y, Z basis, translation (+0x70 scale)
  virtual float TransformScale() = 0;           // [actor]+0x70 (row 0)
  virtual float TransformScaleZ() = 0;          // [actor]+0x78 (row 2)
  virtual FallMover& Mover() = 0;               // [cache+0xf8]
  virtual float TimeInState() = 0;              // 0x3673d70
  virtual float TimeInPhase() = 0;              // 0x3673d20(proc, 0): 0x28cc750 on the actor's graph component
  virtual double FrameDt() = 0;                 // 0xc10e6e8
  virtual double FrameNow() = 0;                // 0xc10e6e0
  virtual uint32_t ActorHandle() = 0;           // 0x29ba730
  // Anim graph.
  virtual uint32_t LayerHandle() = 0;           // 0x28d2480(graph+0x70, 0)
  virtual const FallAnimInstance* Instance(uint32_t h) = 0;  // 0x28b6720(0xba9da60, h), null when stale
  virtual uint32_t AnimRequest(uint32_t hash, float t) = 0;  // 0x28c7080(graph, &out, hash, 0, t, 0) -> out
  virtual float AnimLocalTime() = 0;            // 0x28cc750(graph, 0)
  virtual float AnimLocalDuration() = 0;        // 0x28cc330(graph, 0)
  virtual bool AnimNearEnd(float t) = 0;        // 0x28cb900(graph, t, 0)
  virtual void AnimSetVar(uint32_t hash, float v) = 0;  // 0x28cebc0(graph, hash, v)
  virtual float AnimGetVar(uint32_t hash) = 0;  // 0x28d2a10(graph+0x70, &v = 0, hash, 1) -> v
  virtual void AnimSetRate(float r) = 0;        // 0x28ce590(graph, r, 0)
  virtual void AnimRestart(uint8_t slot) = 0;   // 0x28cb150(graph, slot)
  virtual void AnimIflag2(const FallAnimInstance* e, uint32_t hash) = 0;  // 0x28daca0(e, hash, 1)
  virtual void Anim28ce660(float t) = 0;                  // 0x28ce660(graph, t, 0)
  virtual uint32_t Anim28ce180(uint32_t hash, bool r9) = 0;  // 0x28ce180(graph, &out, hash, r9) -> out
  virtual void Anim28cc150(uint32_t h) = 0;               // 0x28cc150(graph, h)
  virtual float Anim3257000(const FallAnimInstance* e, uint32_t hash) = 0;  // 0x3257000(actor, e, hash)
  // 0x3256bd0(actor, e, hash, &out, 3, 0) -> count of out values.
  virtual uint32_t Anim3256bd0(const FallAnimInstance* e, uint32_t hash, uint32_t out[3]) = 0;
  // 0x28f3b50(local ? &e+0x58 : e+0x50, hash, v) then 0x28d7b40(e, 0).
  virtual void AnimSetState(const FallAnimInstance* e, bool local, uint32_t hash, uint32_t v) = 0;
  // Tracker (HeroTraversalTracker).
  virtual uint64_t Lookup(uint32_t handle) = 0;           // 0x29bd7b0(&handle)
  virtual uint64_t CacheTracker() = 0;                    // [cache+0x250]
  virtual uint32_t TrackerState(uint64_t trk) = 0;        // 0xf2fcd0
  virtual uint8_t TrackerFlag(uint64_t trk) = 0;          // 0xf2fcb0
  virtual uint8_t TrackerByte76c(uint64_t trk) = 0;       // trk+0x76c
  virtual bool TrackerFcc0(uint64_t trk) = 0;             // 0xf2fcc0
  virtual bool TrackerF70(uint64_t trk) = 0;              // 0xf30f70
  virtual bool TrackerB80(uint64_t trk) = 0;              // 0xf37b80(trk, 1e30, 1e30)
  virtual uint32_t TrackerFda0(uint64_t trk, uint32_t state) = 0;  // 0xf2fda0
  virtual void TrackerSetState(uint64_t trk, int32_t state, int32_t arg, bool flag) = 0;  // 0xf329f0
  // Other components.
  virtual bool Landing() = 0;                   // 0x1454230(actor)
  virtual bool TmLandCheck() = 0;               // 0x1135ff0(tm, 0x1136cd0(tm, &buf), 0); false without [cache+0xb8]
  virtual float Faa920(uint64_t obj) = 0;       // 0xfaa920
  virtual bool AbilityLocked(uint32_t id) = 0;  // [cache+0x60] HeroAbilityLock vf14 0x33cf2b0
  virtual uint8_t* Event(const FallEvent& e, uint32_t handle) = 0;  // 0x2a3eea0 -> event or null
  // 0x1455380(actor, &proc+0x108, &pos, &vel, negF3b8, remaining, 0.3f, 0, 0.0f, 1).
  virtual void PredictLanding(FallProc& p, const Vec3& pos, const Vec3& vel, float negF3b8, float remaining) = 0;
  virtual uint64_t SoundSource() = 0;           // Actor_FindComponent(actor, 0xc0db720)
  // 0x2d38870(comp, hash, v, name, "Hero Jump Update", 0.0f, 0).
  virtual void SoundParam(uint64_t comp, uint32_t hash, float v) = 0;
  virtual const float* Cfg478() = 0;            // [proc+0x478]+0x30: time, distance
  virtual uint64_t Cache320() = 0;              // [cache+0x320]
  virtual void LandType(uint64_t obj, uint32_t type, uint32_t surface) = 0;  // 0xb9ff30(obj, type, surface, 3)
  virtual uint64_t Platform() = 0;              // 0x35139d0(mover)
  virtual void PlatformRelease(uint64_t plat) = 0;  // 0x3533ce0(plat, 1)
  virtual Vec3 PlatformDir(uint64_t plat, const Vec3& pos, const Vec3& dir) = 0;  // *0x3533ae0(plat, &out, &pos, &dir)
  virtual webline::StateLineCalls& Lines() = 0;  // the web line calls on [cache+0x2e8] (vf35, OnExit)

  // OnEnter / OnExit.
  virtual uint64_t ClassInfo(uint32_t rva) = 0;     // image address of a ClassInfo
  virtual uint32_t TrackerHandle(uint64_t trk) = 0;  // trk+0x1c
  virtual uint64_t FindComponent(uint32_t classRva) = 0;  // Actor_FindComponent 0x29bd860(actor+0x80, class)
  virtual uint32_t ComponentHandle(uint64_t comp) = 0;    // comp+0x1c
  virtual float ComponentF60(uint64_t comp) = 0;          // comp+0x60
  virtual void CreateStatsComponent(uint8_t type) = 0;  // 0x28a42c0(actor, 0xb1f3cd0, 0) +0x48 = type
  virtual bool TypeF3c960(uint32_t type) = 0;
  virtual bool TypeF3c920(uint32_t type) = 0;
  virtual uint64_t Cache1d8() = 0;              // [cache+0x1d8]
  virtual bool Obj10b5220(uint64_t obj) = 0;
  virtual void Obj10b46e0(uint64_t obj) = 0;    // 0x10b46e0(obj, 1, 0)
  virtual void Obj10b4640(uint64_t obj) = 0;    // 0x10b4640(obj, 1, 0)
  // 0x29b9ef0(proc, &desc): message subscription; desc +0x18 = the message type [key].
  virtual void Subscribe(FallProc& p, uint32_t keyRva, uint32_t flags) = 0;
  virtual void TmF828() = 0;                    // [cache+0xb8] vf 0x828 (0x1133f70)
  virtual bool TmF810() = 0;                    // [cache+0xb8] vf 0x810 (0x1133b70)(tm, 0, 0, 0)
  virtual void WeaponC8() = 0;                  // [cache+0xd0] vf 0xc8 (0x115a910)
  virtual void WeaponD8() = 0;                  // [cache+0xd0] vf 0xd8 (0x115a8f0)
  virtual void AnimIflag(const FallAnimInstance* e, uint32_t hash) = 0;  // 0x28db0d0(e, hash, 1)
  virtual void AnimSetVarI(uint32_t hash, uint32_t v) = 0;  // 0x28ce990(graph, hash, v)
  virtual void AnimSetBool(uint32_t hash, bool v) = 0;      // 0x28ceaf0(graph, hash, v)
  virtual uint32_t AnimVarTable(int8_t i) = 0;  // [[0x9e9ba70]+0x20] +0x88 + 4 i
  virtual uint32_t* GraphFlags() = 0;           // graph+0x74, null without the graph
  virtual uint32_t* Cache2d8() = 0;             // [cache+0x2d8] +0x240, null without the object
  // 0x3256630(&ctx, actor, e, 0.0f, 1e30f), then its readers on ctx.
  virtual void CfgBegin(const FallAnimInstance* e) = 0;
  virtual float CfgFloat(uint32_t hash) = 0;    // 0x3256e90(&ctx, hash)
  virtual const float* CfgEvent(uint32_t hash) = 0;  // 0x3256da0(&ctx, hash) -> record (+8 time) or null
  virtual float CfgActor(uint32_t hash) = 0;    // 0x3256ed0(actor, hash, 0)
  // Events built from a CfgEvent record (the DDL deserialisation 0x309fe10/0x30a38f0 is not ported); the
  // fields are those the processor copies.
  virtual uint64_t StartWebLineCfg() = 0;       // StartWebLineEvent +0x164 (vf12 0x20ed710)
  virtual bool JumpPeakFlag() = 0;              // JumpPeakEvent +0x138 byte (vf12 0x39a2bd0)
  virtual float StartLeansTime() = 0;           // AnimStartLeansEvent +0x138 (vf12 0x20ed2f0)
  virtual void JumpVf37() = 0;                  // 0x12de090: dodge start (HeroDodgeManager)
  virtual void JumpVf42(FallProc& p) = 0;       // 0x12de550: camera target; writes +0x468
  virtual void ResetPredictor(FallProc& p) = 0;  // 0x1456130(proc+0x108, 1)
  // 0x107e070([cache+0x80]) +0x1e28: config block whose +8 is the fall-distance event config handle.
  virtual uint64_t TraversalConfig() = 0;
  virtual uint64_t ConfigHandle(uint64_t cfg) = 0;  // [cfg+8]
  virtual uint64_t ConfigLookup(uint64_t handle) = 0;  // 0x3093c20(0x9f0c528, handle)
  virtual uint64_t CacheA8() = 0;               // [cache+0xa8] HeroMacroState
  virtual void MacroClear() = 0;                // [cache+0xa8] vf 0x58 (0xf1b620)(macro, 0x20)
  virtual bool IsA(uint64_t cls, uint32_t baseRva) = 0;  // 0x29ba530(cls, base)
  virtual const FallAnimInstance* AnimFindLayer(uint32_t hash) = 0;  // 0x28cc1a0(graph, hash) -> e (+0x20 read)
  virtual void AnimRemove(uint32_t hash) = 0;            // 0x28cae60(graph, hash)
  virtual void SoundDeinit(uint64_t comp, uint32_t hash) = 0;  // 0x2d38590(comp, hash, name, "Hero Jump Deinit", 0.0f, 0)
  virtual void Component29ba570(uint64_t comp) = 0;      // 0x29ba570(comp, 0)
  virtual uint64_t Cache2e8() = 0;              // [cache+0x2e8] rope
  virtual uint64_t Cache108() = 0;              // [cache+0x108] camera
  virtual void Camera105c6b0(uint64_t cam, uint32_t h) = 0;  // 0x105c6b0(cam, h, 0.4f, 3, 0)
  virtual uint64_t Cache168() = 0;              // [cache+0x168] HeroDodgeManager
  virtual void DodgeEnd() = 0;                  // 0x1089220([cache+0x168])
  // Activation (vf10).
  virtual uint64_t HeroPointerCache() = 0;      // GetHeroPointerCache 0xf230a0(actor)
  virtual void MacroSet(uint32_t bits) = 0;     // [cache+0xa8] HeroMacroState vf10 0xf1b350 (slot +0x50)
};

// TransitionData fields read by the Fall and Jump OnEnter.
struct FallEnterData {
  uint8_t pad0[0x21];
  uint8_t f21;         // +0x21 State::OnEnter -> +0xe9
  uint8_t pad22[0x2c - 0x22];
  uint32_t anim;       // +0x2c entry anim (vf40)
  uint32_t animVar;    // +0x30 anim variable 0xe2e03384 when nonzero
  Vec3 dir;            // +0x34
  uint8_t pad40[0x58 - 0x40];
  float vy;            // +0x58
  float f5c;           // +0x5c
  float f3b8;          // +0x60
  uint8_t pad64[0x6c - 0x64];
  float fallTime;      // +0x6c
  float peakY;         // +0x70
  uint8_t pad74[0x7c - 0x74];
  float f3bc;          // +0x7c
  uint8_t pad80[0x84 - 0x80];
  float f84;           // +0x84 anim variable 0x9d1aea3d unless 1e30
  uint8_t pad88[0x91 - 0x88];
  uint8_t type;        // +0x91
  uint8_t subtype;     // +0x92
  uint8_t pad93;
  uint16_t flags;      // +0x94
  uint8_t pad96;
  int8_t trkState;     // +0x97 -1: none
  int8_t trkArg;       // +0x98 also the anim variable table index
  uint8_t f99;         // +0x99
  uint8_t f9a;         // +0x9a bit 0 -> +0x475 bit 0
  uint8_t pad9b;
  uint32_t anim4ac;    // +0x9c
  uint8_t pada0[4];
  uint32_t anim4b0;    // +0xa4
  uint8_t enterEvent;  // +0xa8
};
static_assert(offsetof(FallEnterData, anim) == 0x2c && offsetof(FallEnterData, vy) == 0x58 &&
              offsetof(FallEnterData, f84) == 0x84 && offsetof(FallEnterData, flags) == 0x94 &&
              offsetof(FallEnterData, anim4ac) == 0x9c && offsetof(FallEnterData, enterEvent) == 0xa8);

// Batch A 0x12df410 (dt already scaled by +0x18) and batch B 0x12df970.
void FallUpdateA(FallProc& p, float dt, FallGlobals& g, FallProcEnv& env);
void FallUpdateB(FallProc& p, FallProcEnv& env);

// Virtuals and helpers, exposed for their own tests.
void FallVf29(FallProc& p, float dt, FallProcEnv& env);               // 0x12d18a0 anim state machine
void FallVf30(FallProc& p, float dt, FallProcEnv& env);               // 0x12d2280 anim rate
void JumpVf31(FallProc& p, float dt, FallGlobals& g, FallProcEnv& env);  // 0x12dd330 air lean
void JumpVf33(FallProc& p, const FallGlobals& g, FallProcEnv& env);                     // 0x12dda00 sound parameters
void JumpVf34(FallProc& p, FallProcEnv& env);                         // 0x12ddc80 lean direction variable
// 0x12dddb0 web line timers: at webTimer1 a kind-1 slot-1 line (the StartWebLineEvent's RopeConfig) to the class's
// far end, handed to the delayed pair with 0.5 s; at webTimer2 the delayed pair is released.
void JumpVf35(FallProc& p, float timeInPhase, webline::StateLineCalls& c, JumpFarEnd& far);
// vf36 0x12ddf90 (HeroStateJump, HeroStateFall and 15 more): 20 along the actor's row 1 and 5 along its row 2 from
// its translation ([[p+0x10]], identity without an actor); entity 0.
Vec3 JumpFarEndPoint(const Mat4& actor);
void JumpBaseVf21(FallProc& p, float vy, bool force, FallGlobals& g, FallProcEnv& env);  // 0x12dfbc0
void JumpVf47(FallProc& p, FallProcEnv& env);                         // 0x12de780
uint32_t FallVf40(FallProc& p, uint32_t hash, FallProcEnv& env);      // 0x12d24b0 fall anim hash
void FallAnimSelect(FallProc& p, bool force, int32_t state, FallProcEnv& env);  // 0x12d2a70
void FallLean(FallProc& p, float dt, FallProcEnv& env);               // 0x12d28f0
float JumpVf28(const FallProc& p);                                    // 0x12dce10

// Activation HeroStateJump vf10 0x12dc8b0 (with HeroStateJumpBase vf10 0x12dfad0 and HeroState_InitProcessor
// 0x119deb0); the state machine runs it before OnEnter.
void FallActivate(FallProc& p, FallProcEnv& env);

// OnEnter 0x12d1540 (with HeroStateJump_OnEnter 0x12db620 and State::OnEnter 0x3673ab0) and OnExit 0x12d1740
// (with HeroStateJump_OnExit 0x12dc930). next: ClassInfo of the next state or 0; nextData +0x2c, +0x94 read.
void FallOnEnter(FallProc& p, const FallEnterData& d, const FallGlobals& g, FallProcEnv& env);
// The state class's virtuals HeroStateJump_OnEnter calls: vf40 (+0x140) entry anim, vf45 (+0x168) +0x474 bit 6,
// vf46 (+0x170) whether the playing layer instance counts as the entry anim.
struct JumpClass {
  uint32_t (*vf40)(FallProc& p, uint32_t hash, FallProcEnv& env);
  bool vf45, vf46;
};
uint32_t JumpVf40(FallProc& p, uint32_t hash, FallProcEnv& env);  // 0x12de130 wall hand target anim
uint32_t AirTrickVf40(FallProc& p, uint32_t hash, FallProcEnv& env);  // 0x12c2780
uint32_t MeleeAirVf40(FallProc& p, uint32_t hash, FallProcEnv& env);  // 0x1243bd0 [proc+0x4dc]
constexpr JumpClass kHeroStateJump{JumpVf40, true, true};  // also SwingJump, JumpOverLedge, JumpDismount
constexpr JumpClass kHeroStateFall{FallVf40, false, true};
constexpr JumpClass kHeroStateAirTrick2{AirTrickVf40, false, false};
constexpr JumpClass kHeroStateMeleeAir{MeleeAirVf40, true, true};
// HeroStateJump_OnEnter 0x12db620 (with State::OnEnter 0x3673ab0), which every Jump state's vf11 calls first.
void JumpOnEnter(FallProc& p, const FallEnterData& d, const FallGlobals& g, FallProcEnv& env, const JumpClass& c);
void JumpOnExit(FallProc& p, uint64_t next, const uint8_t* nextData, FallGlobals& g, FallProcEnv& env);  // 0x12dc930
void FallOnExit(FallProc& p, uint64_t next, const uint8_t* nextData, FallGlobals& g, FallProcEnv& env);
void JumpBaseVf20(FallProc& p, const FallGlobals& g, FallProcEnv& env);  // 0x12dfb60


}  // namespace msm2::state

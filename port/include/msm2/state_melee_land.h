// The melee states' ground contact (docs/re/abilities/swing-kick.md "Landing"): the melee driver's CheckTransitions
// 0x1249e80 (HeroStateMeleeBaseLocal vf12, shared by MeleeTweakSyncLocal, the swing kick's) and the two landings it
// requests: HeroStateMeleeLand (0xb23b6c0, 0x1b0; vtable 0x544a110), JumpLand with overrides, its driver
// HeroStateMeleeLandLocal (0xb23b9d0, 0x3c8; vtable 0x544a8e8), and HeroStateMeleeLandIdle (0xb23b7c0, 0x198; vtable
// 0x544a460), JumpLandIdle with overrides, its driver HeroStateMeleeLandIdleLocal (0xb23b8c0, 0x1e8; 0x544a650). The
// overrides not listed are JumpLand's / JumpLandIdle's (MeleeLand vf10 / vf13 and MeleeLandIdle vf13 jump to them).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_jump_land.h"
#include "msm2/state_jump_land_idle.h"
#include "msm2/state_landing.h"
#include "msm2/transition_window.h"

namespace msm2::state {

constexpr uint32_t kMeleeLandClass = 0xb23b6c0, kMeleeLandIdleClass = 0xb23b7c0, kMeleeOutroClass = 0xb23bac0;

#pragma pack(push, 1)
// 0x124f5a0: JumpLand's 0x12e5f60 with type id u32 0xb23b73c, size 0x60 and the move handle +0x5c = 0.
struct MeleeLandData {
  JumpLandData land;
  uint32_t move;  // +0x5c driver +0x384, processor +0x1ac
};
// 0x124f830: JumpLandIdle's 0x1365e90 with type id u32 0xb23b83c, size 0x60, +0x54 0, +0x58 -1, +0x5c 0.
struct MeleeLandIdleData {
  JumpLandIdleData land;
  uint32_t move;  // +0x54 driver +0x1d4, processor +0x188
  float time;     // +0x58 driver +0x1dc when > 0, else .data 0x99e8018
  uint8_t idle;   // +0x5c processor +0x190: Idle's vf25 and graph 0xe2e03384 back at vf32
  uint8_t pad5d[3];
};
// 0x12507a0: the base 0x119e0f0 with type id u32 0xb23bb3c, size 0x28 and +0x24 = 0 (+0x1d..+0x20, +0x23 not written).
struct MeleeOutroData {
  uint8_t base[0x24];
  uint32_t f24;  // [[move+0x90]+0x240] +0x34
};
#pragma pack(pop)
static_assert(sizeof(MeleeLandData) == 0x60 && sizeof(MeleeLandIdleData) == 0x60 &&
              offsetof(MeleeLandIdleData, time) == 0x58 && sizeof(MeleeOutroData) == 0x28);
MeleeLandData MakeMeleeLandData(uint32_t typeId);
MeleeLandIdleData MakeMeleeLandIdleData(uint32_t typeId);

// HeroStateMeleeBaseLocal (0x1a0): the words 0x1249e80 reads and writes. vf11 0x1249bb0 sets the targets from the move
// (data +0x2f), vf19 0x124a6f0 the flags +0x180 bit 2 and +0x184 / +0x198 bit 1 from the move's asset.
struct MeleeDriver {
  uint8_t base[0x140];
  uint32_t targets[2];   // +0x140 the move's targets (+0x60), at most 2
  int32_t count;         // +0x148 their number
  uint32_t target;       // +0x14c the first, 0 without
  uint32_t move;         // +0x150 the move handle (0xfbe2c0), data +0x2f
  uint8_t pad154[0x170 - 0x154];
  float f170;            // +0x170 vf10: the actor's +0x34
  uint8_t pad174[0x17c - 0x174];
  uint32_t f17c;         // +0x17c TM vf+0x138's third argument
  uint8_t flags;         // +0x180 bit 0 the move chains, 1 jump pressed from the window's start[0], 2 the move lands
  uint8_t pad181[3];
  uint32_t web;          // +0x184 the web handle (0x29bd7b0) vf19 takes from the actor's 0xb6b36c0 component
  uint8_t pad188[0x198 - 0x188];
  uint8_t f198;          // +0x198 bit 1: jump pressed while the web holds (the landing becomes a ground jump)
  uint8_t pad199[0x1a0 - 0x199];
};
static_assert(offsetof(MeleeDriver, count) == 0x148 && offsetof(MeleeDriver, move) == 0x150 &&
              offsetof(MeleeDriver, f170) == 0x170 && offsetof(MeleeDriver, flags) == 0x180 &&
              offsetof(MeleeDriver, web) == 0x184 && offsetof(MeleeDriver, f198) == 0x198 &&
              sizeof(MeleeDriver) == 0x1a0);

// The HeroStateMeleeBase processor's words 0x1249e80 reads (and the window's start[1] it may write).
struct MeleeProc {
  uint8_t base[0x100];
  TransitionWindow window;  // +0x100
  uint8_t pad130[0x424 - 0x130];
  float f424;               // +0x424 with +0x42c
  uint8_t pad428[4];
  uint8_t f42c;             // +0x42c
  uint8_t pad42d[0x444 - 0x42d];
  float landFrom;           // +0x444 > 0: the clip time from which the ground is taken
  uint8_t pad448[0x456 - 0x448];
  uint8_t f456;             // +0x456 bit 0: the target chain may take TM vf+0x138
  uint8_t pad457;
};
static_assert(offsetof(MeleeProc, window) == 0x100 && offsetof(MeleeProc, f424) == 0x424 &&
              offsetof(MeleeProc, landFrom) == 0x444 && offsetof(MeleeProc, f456) == 0x456 &&
              sizeof(MeleeProc) == 0x458);

// The actor's AnimImpactEventManager (0xae905c0) words 0x1249e80 reads.
struct MeleeImpact {
  int32_t f1164;  // +0x1164 >= 1: an impact is pending
  uint32_t f1150; // +0x1150 nonzero: +0x1078, else +0x1178, is TM vf+0x148's time
  float f1078, f1178;
};

// 0x1249e80's callees; [cache] is the driver's +0x128, the TM +0x110, the graph [cache+0x50], the mover [cache+0xf8].
struct MeleeCheckEnv {
  virtual bool Impact(MeleeImpact* out) = 0;     // the actor's AnimImpactEventManager; false without
  virtual float GraphTime() = 0;                 // 0x28cc750(graph, 0)
  virtual bool GraphA0() = 0;                    // graph +0xa0 bit 0
  virtual bool GraphA8() = 0;                    // graph +0xa8 bit 0
  virtual bool ActorF60() = 0;                   // 0x342a180(actor): component 0xc219b00 +0x60 > 0
  virtual bool Target() = 0;                     // 0x28a8970(&+0x14c) non-null
  virtual float MoverF6dc() = 0;                 // mover +0x6dc
  virtual bool JumpPressed(float window) = 0;    // HeroButtonCache_Pressed([cache+0x68], 0xd69724b0, window, 0, 0)
  virtual void Notify178A() = 0;                 // 0x10b85f0([cache+0x178])
  virtual void Notify178B() = 0;                 // 0x10b8180([cache+0x178])
  virtual bool TargetFlag8() = 0;                // 0xfdd430(target, 8)
  virtual bool Tm138(uint32_t f17c) = 0;         // TM vf+0x138(target, 1, f17c)
  // TM vf+0x148(target, window, time, impact, &out)
  virtual bool Tm148(const TransitionWindow& w, float time, bool impact, uint8_t* out) = 0;
  virtual const float* LockOn() = 0;             // 0xfc8c30([cache+0x208]): its +0xc, null without
  virtual bool Move() = 0;                       // 0xfbe2c0(&+0x150) non-null
  // [move+0x90] +0x248 set with +8 == 0xfc4681f2: [[move+0x90]+0x240] +0x34 into *v.
  virtual bool MoveOutro(uint32_t* v) = 0;
  virtual bool RequestOutro(const MeleeOutroData& d) = 0;   // HeroState_RequestTransition(0xb23bac0)
  virtual bool Web() = 0;                        // 0x29bd7b0(&+0x184) non-null
  virtual bool HasButtons() = 0;                 // [cache+0x68]
  virtual float WebTime() = 0;                   // 0x1580b10(web)
  virtual void TimeScaleClear() = 0;             // 0x2db0240(.data 0x9f97420, 0x15), then (.., 0, 0)
  virtual bool GroundJump() = 0;                 // TM vf+0x2a8(0, 0x4005, 0, 0, 0.2)
  virtual void WebRelease() = 0;                 // 0x1580b50(web)
  virtual Vec3 MoverVelocity() = 0;              // mover vf+0x80(&v, 1)
  virtual float StickMag() = 0;                  // 0x1136cb0(tm)
  virtual uint8_t TmStance() = 0;                // 0x1138820(tm)
  virtual bool RequestLand(const MeleeLandData& d) = 0;          // HeroState_RequestTransition(0xb23b6c0)
  virtual bool RequestLandIdle(const MeleeLandIdleData& d) = 0;  // HeroState_RequestTransition(0xb23b7c0)
  virtual bool Vf27(uint32_t mask) = 0;          // driver +0xd8
  virtual bool Vf25() = 0;                       // driver +0xc8
  virtual bool Vf26() = 0;                       // driver +0xd0
  virtual bool AnimTransition(const TransitionWindow& w, uint32_t mask) = 0;  // 0x11a0420(drv, w, mask, 0)
  virtual bool Notify178C() = 0;                 // 0x10b7f30([cache+0x178])
  virtual float GraphRate() = 0;                 // 0x28cc700(graph, 0)
  virtual void LockOnTick(const TransitionWindow& w) = 0;  // 0xfcabf0([cache+0x208], w, 1)
  virtual bool Window(const TransitionWindow& w, uint32_t mask) = 0;  // 0x119fb80(drv, w, mask, 0)
};

struct MeleeCheckGlobals {
  float stickMin;           // .data 0x99c181c
  uint32_t landTypeId;      // u32 0xb23b73c
  uint32_t landIdleTypeId;  // u32 0xb23b83c
  uint32_t outroTypeId;     // u32 0xb23bb3c
};
bool MeleeCheckTransitions(MeleeDriver& d, MeleeProc& p, const MeleeCheckGlobals& g, MeleeCheckEnv& env);

// HeroStateMeleeTweakSyncLocal vf27 0x125c110 (the swing kick's driver; 0x1249e80's +0xd8): with the move's flag 11,
// TM +0xd0 TransitionDodgeToWall when past phase 1 or without a target (a target the root component is not synced to
// skips it), then from phase 1 TM +0x668 TransitionWallGrasp(0.5, 1, 0.8, 1) (.data 0x99e8048 / 0x99e804c / 0x99e8050).
struct TweakSyncVf27Env {
  virtual bool Move() = 0;          // 0xfbe2c0(&+0x150) non-null
  virtual uint32_t MoveFlags() = 0; // that move's +0xd0
  virtual bool RootResolve() = 0;   // 0x29bd7b0(&TweakSync +0x458) non-null
  virtual bool RootSynced() = 0;    // 0x36a1040(root, *0x29ba730(drv))
  virtual bool TmD0() = 0;          // TM vf+0xd0 TransitionDodgeToWall 0x11050c0
  virtual bool Tm668(float a, uint8_t p3, float p4, uint8_t p5) = 0;  // TM vf+0x668 TransitionWallGrasp 0x112c300
};
struct TweakSyncVf27Globals {
  float a;     // .data 0x99e8048
  float p4;    // .data 0x99e804c
  uint8_t p5;  // byte .data 0x99e8050
};
// phase: the actor's HeroStateMeleeTweakSync (0xb23c3e0) +0x560.
bool TweakSyncVf27(const MeleeDriver& d, int8_t phase, const TweakSyncVf27Globals& g, TweakSyncVf27Env& env);

// ---- HeroStateMeleeLand

struct MeleeLandProc {
  JumpLandProc land;  // HeroStateJumpLand (0x1a0)
  uint8_t pad1a0[0x1ac - 0x1a0];
  uint32_t move;      // +0x1ac data +0x5c
};
static_assert(offsetof(MeleeLandProc, move) == 0x1ac && sizeof(MeleeLandProc) == 0x1b0);
// vf11 0x124f500: +0x1ac, then JumpLand's vf11 0x12e5cf0.
void MeleeLandProcOnEnter(MeleeLandProc& p, const MeleeLandData& d, JumpLandProcEnv& env);

struct MeleeLandDriver {
  JumpLandDriver land;     // HeroStateJumpLandLocal (0x378)
  uint32_t targets[2];     // +0x378 the move's targets
  int32_t count;           // +0x380
  uint32_t move;           // +0x384 data +0x5c
  uint32_t target;         // +0x388 the first (kept from the reset without a move)
  TransitionWindow window; // +0x38c 0x1456b20(+0x38c, 0.0) at the reset; start[0] gates the jump press
  float time;              // +0x3bc .data 0x99e8018 at the reset: vf52's Idle window, the lock-on's time
  uint8_t flags;           // +0x3c0 bit 0 jump pressed, 1 the lock-on was set (OnExit clears it)
  uint8_t pad3c1[7];
};
static_assert(offsetof(MeleeLandDriver, targets) == 0x378 && offsetof(MeleeLandDriver, target) == 0x388 &&
              offsetof(MeleeLandDriver, window) == 0x38c && offsetof(MeleeLandDriver, time) == 0x3bc &&
              offsetof(MeleeLandDriver, flags) == 0x3c0 && sizeof(MeleeLandDriver) == 0x3c8);

// The move's targets: 0xfbe2c0(&move) +0x60 (count +0x68).
struct MeleeMove {
  uint32_t targets[2];
  int32_t count;
};

struct MeleeLandEnv {
  virtual void LandReset() = 0;                          // JumpLandLocal vf10 0x12e6010
  virtual void LandOnEnter(const MeleeLandData& d) = 0;  // JumpLandLocal vf11 0x12e6080
  virtual bool LandCheck() = 0;                          // JumpLandLocal vf12 0x12e61d0
  virtual void RunOnExit() = 0;                          // RunLocal vf13 0x1302bf0
  virtual bool LandIdle(bool a, uint32_t anim) = 0;      // JumpLandLocal vf52 0x12e69f0
  virtual const MeleeMove* Move(uint32_t move) = 0;      // 0xfbe2c0(&move), null without
  // 0xfc6630([cache+0x208], 1, target, &{0, 0.0, time, 0.0}): the lock-on.
  virtual void LockOnSet(uint32_t target, float time) = 0;
  virtual bool TargetActor(uint32_t target) = 0;         // 0x28a8970(&target) non-null
  virtual void EffectsTime(float t) = 0;                 // 0xf271f0([cache+0x1a8], t)
  virtual bool HasLockOn() = 0;                          // [cache+0x208]
  virtual void LockOnClear() = 0;                        // 0xfc5da0([cache+0x208])
  virtual float GraphTime() = 0;                         // 0x28cc750(graph, 0)
  virtual bool JumpPressed() = 0;                        // HeroButtonCache_Pressed([cache+0x68], 0xd69724b0, 0.2, 0, 0)
  // TM vf+0x148(target, window, 0.0, 1, &out)
  virtual bool Tm148(const TransitionWindow& w) = 0;
  virtual float TimeInState() = 0;                       // 0x3673d70
  virtual float StickMag() = 0;                          // 0x1136cb0(tm)
  virtual bool HasGoto() = 0;                            // [cache+0x2c8]
  virtual uint8_t GotoStance() = 0;                      // 0x30bcfd0([0x9e9ba70], 0x1097d70(goto))
  virtual bool RequestLandIdle(const MeleeLandIdleData& d) = 0;  // HeroState_RequestTransition(0xb23b7c0)
};

struct MeleeLandGlobals {
  float time;               // .data 0x99e8018
  float stickMin;           // .data 0x99c1820
  uint32_t landIdleTypeId;  // u32 0xb23b83c
};
void MeleeLandDriverReset(MeleeLandDriver& d, const MeleeLandGlobals& g, MeleeLandEnv& env);    // vf10 0x124fe90
void MeleeLandDriverOnEnter(MeleeLandDriver& d, const MeleeLandData& data, MeleeLandEnv& env);  // vf11 0x124fed0
bool MeleeLandCheckTransitions(MeleeLandDriver& d, MeleeLandEnv& env);                          // vf12 0x1250000
void MeleeLandDriverOnExit(const MeleeLandDriver& d, MeleeLandEnv& env);                         // vf13 0x12500e0
bool MeleeLandIdleRequest(const MeleeLandDriver& d, bool a, uint32_t anim, const MeleeLandGlobals& g,
                          MeleeLandEnv& env);                                                    // vf52 0x1250120

// ---- HeroStateMeleeLandIdle

struct MeleeLandIdleProc {
  JumpLandIdleProc land;  // HeroStateJumpLandIdle (0x188)
  uint32_t move;          // +0x188 data +0x54
  uint32_t tag;           // +0x18c graph tag 0xe2e03384 at the enter (0x28f3ac0(graph +0x158))
  uint8_t idle;           // +0x190 data +0x5c
  uint8_t pad191[7];
};
static_assert(offsetof(MeleeLandIdleProc, move) == 0x188 && offsetof(MeleeLandIdleProc, idle) == 0x190 &&
              sizeof(MeleeLandIdleProc) == 0x198);

struct MeleeLandIdleProcEnv {
  virtual void LandReset() = 0;                            // JumpLandIdle vf10 0x1365b20
  virtual void LandOnEnter(const MeleeLandIdleData& d) = 0;  // JumpLandIdle vf11 0x1365b40
  virtual uint32_t GraphTag(uint32_t hash) = 0;            // 0x28f3ac0(graph +0x158, hash)
  virtual uint32_t IdleAnim(int32_t mode) = 0;             // HeroStateIdle vf25 0x1360fb0
  virtual uint32_t LandAnim(int32_t mode) = 0;             // JumpLandIdle vf25 0x1365d10
  virtual void SetGraphVar(uint32_t hash, uint32_t v) = 0;  // 0x28ce990(graph, hash, v)
};
void MeleeLandIdleProcReset(MeleeLandIdleProc& p, MeleeLandIdleProcEnv& env);                     // vf10 0x124f690
void MeleeLandIdleProcOnEnter(MeleeLandIdleProc& p, const MeleeLandIdleData& d, MeleeLandIdleProcEnv& env);  // vf11 0x124f6c0
uint32_t MeleeLandIdleProcAnim(const MeleeLandIdleProc& p, int32_t mode, MeleeLandIdleProcEnv& env);  // vf25 0x124f760
void MeleeLandIdleProcVf32(const MeleeLandIdleProc& p, MeleeLandIdleProcEnv& env);               // vf32 0x124f730

struct MeleeLandIdleDriver {
  JumpLandIdleDriver land;  // HeroStateJumpLandIdleLocal (0x1c8)
  uint32_t targets[2];      // +0x1c8
  int32_t count;            // +0x1d0
  uint32_t move;            // +0x1d4 data +0x54
  uint32_t target;          // +0x1d8
  float time;               // +0x1dc data +0x58 when > 0, else .data 0x99e8018
  uint8_t flags;            // +0x1e0 bit 0 jump pressed
  uint8_t pad1e1[7];
};
static_assert(offsetof(MeleeLandIdleDriver, targets) == 0x1c8 && offsetof(MeleeLandIdleDriver, time) == 0x1dc &&
              offsetof(MeleeLandIdleDriver, flags) == 0x1e0 && sizeof(MeleeLandIdleDriver) == 0x1e8);

struct MeleeLandIdleEnv {
  virtual void LandOnEnter(const MeleeLandIdleData& d) = 0;  // JumpLandIdleLocal vf11 0x1366250
  virtual bool LandCheck() = 0;                              // JumpLandIdleLocal vf12 0x1366330
  virtual void LandOnExit() = 0;                             // JumpLandIdleLocal vf13 0x13667d0
  virtual const MeleeMove* Move(uint32_t move) = 0;
  virtual void LockOnSet(uint32_t target, float time) = 0;
  virtual bool TargetActor(uint32_t target) = 0;
  virtual void EffectsTime(float t) = 0;
  virtual bool HasLockOn() = 0;
  virtual void LockOnClear() = 0;
  virtual float GraphTime() = 0;
  virtual bool JumpPressed() = 0;  // HeroButtonCache_Pressed([cache+0x68], 0xd69724b0, 0.2, 0, 0)
  virtual bool Tm148(const TransitionWindow& w) = 0;
  virtual float TimeInState() = 0;
  virtual int32_t IdleMode() = 0;  // the actor's HeroStateIdle (0xb2503d0) component +0x110
  // TM vf+0x68 TransitionIdle(0, 0, 0, 0, -1, null, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool TmIdle() = 0;
};

struct MeleeLandIdleGlobals {
  float time;       // .data 0x99e8018
  uint8_t idleOut;  // byte .data 0x99e8014: the timed Idle exit
};
void MeleeLandIdleDriverOnEnter(MeleeLandIdleDriver& d, const MeleeLandIdleData& data, const MeleeLandIdleGlobals& g,
                                MeleeLandIdleEnv& env);                                          // vf11 0x124f930
bool MeleeLandIdleCheckTransitions(MeleeLandIdleDriver& d, const MeleeLandIdleGlobals& g, MeleeLandIdleEnv& env);  // vf12 0x124fa90
void MeleeLandIdleDriverOnExit(MeleeLandIdleEnv& env);                                          // vf13 0x124fc40

}  // namespace msm2::state

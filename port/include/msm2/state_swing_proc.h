// Swing state exit and the HeroStateSwing processor's entry/exit (docs/re/swing-state-machine.md, "Swing state
// entry and exit"): HeroStateSwingLocal::OnExit 0x1330b80, HeroStateSwing::OnEnter 0x1328600 and
// HeroStateSwing::OnExit 0x1328fd0.
#pragma once
#include "msm2/anim.h"
#include "msm2/anim_initanim.h"
#include "msm2/state_enter.h"

namespace msm2::state {

// ---- HeroTraversalTracker (0x780 bytes): fields written by the swing driver's OnExit ------------------

struct TraversalTrackerExit {
  uint8_t pad0[0xe4];
  Vec3 releaseAttach;  // +0xe4 0xf32d60: world attach point A at release
  Vec3 releaseVel;     // +0xf0 driver velocity at release
  uint8_t padfc[0x348 - 0xfc];
  float momentumT;     // +0x348 0xf33650: momentum stage time (written by 0xf2d8d0)
  uint8_t pad34c[0x398 - 0x34c];
  float f398, f39c;    // +0x398 0xf2d780 (loop-de-loop completed)
  uint8_t pad3a0[0x3bc - 0x3a0];
  float f3bc;          // +0x3bc 0xf33110: 0
  uint8_t pad3c0[0x3c8 - 0x3c0];
  float blendMin, blendMax;  // +0x3c8 0xf33110(driver +0x610, +0x60c): min, max
  float f3d0;          // +0x3d0 0xf332d0: max(driver +0x610, 0)
  uint8_t pad3d4[4];
  float f3d8;          // +0x3d8 0xf32890: max(driver +0x610, 0)
  uint8_t pad3dc[4];
  float f3e0, f3e4;    // +0x3e0 0xf33280(a, b)
  uint8_t pad3e8[0x3fc - 0x3e8];
  float f3fc;          // +0x3fc 0xf33050: game time when +0x770 bit 1 was cleared
  uint8_t pad400[0x738 - 0x400];
  float f738;          // +0x738 0xf32190: raised by 0.35 (to 1) after a high enough swing
  uint8_t pad73c[0x76e - 0x73c];
  uint8_t f76e, f76f, f770;  // +0x76e event-sent bits
  uint8_t pad771[0x780 - 0x771];
};
static_assert(sizeof(TraversalTrackerExit) == 0x780 && offsetof(TraversalTrackerExit, momentumT) == 0x348 &&
              offsetof(TraversalTrackerExit, f398) == 0x398 && offsetof(TraversalTrackerExit, blendMin) == 0x3c8 &&
              offsetof(TraversalTrackerExit, f3e0) == 0x3e0 && offsetof(TraversalTrackerExit, f3fc) == 0x3fc &&
              offsetof(TraversalTrackerExit, f738) == 0x738 &&
              offsetof(TraversalTrackerExit, f76e) == 0x76e);

// HeroSwingConfig fields read by 0xf2d780.
struct SwingLoopConfig {
  float f1028;               // +0x1028
  float f1050, f1054, f1058;  // +0x1050
};

// HeroSwingConfig +0xda8: release momentum (0x1338550).
struct SwingMomentumStage {  // 0x40
  uint8_t pad0[8];
  float angle;               // +0x08 release angle + 90 (degrees) where this stage starts
  uint8_t pad0c[0x30 - 0x0c];
  float f30, f34, f38, f3c;  // +0x30 tracker momentum outputs 1, 2, 4, 3
};
struct SwingMomentumConfig {  // 0x38
  float loop30, loop34, loop38, loop3c;  // +0xda8 stage values after a loop completed on an upswing
  uint8_t pad10[8];
  int64_t manualStages;  // +0xdc0 0x3098730 reference
  uint32_t manualCount;  // +0xdc8
  uint8_t pad24[4];
  int64_t autoStages;    // +0xdd0
  uint32_t autoCount;    // +0xdd8
  uint8_t pad34[4];
};
static_assert(sizeof(SwingMomentumStage) == 0x40 && sizeof(SwingMomentumConfig) == 0x38);

// Objects the driver's OnExit writes besides the driver. Pointers are null when the HeroPointerCache slot is.
struct SwingExitObjects {
  uint32_t* cacheD0;           // [cache+0xd0] +0x744 flags (HeroStateBaseLocal::OnExit 0x119f330)
  float* obj258;               // [cache+0x258] +0x254
  uint8_t* obj248;             // [cache+0x248] +0xf98 float, +0xf9d byte (0x10bfb90)
  TraversalTrackerExit* trk;   // [cache+0x250]
  uint8_t* cam;                // [cache+0x108] HeroCameraManager: +0x14c..+0x158 cleared
  TransitionManager* tm;       // [drv+0x110]: +0xa28 (0x1139bb0), +0xa90 (0x113a410)
  bool rumbleA, rumbleB;       // [cache+0x188], [cache+0x180] are set
  bool traversalConfig;        // [cache+0x80] is set
};

struct SwingOnExitEnv {
  virtual void TrackerEvent(uint32_t id) = 0;  // [[trk+0x48]+0x60] vf+0x50(id, 2, 0.0f)
  virtual float TimeInState() = 0;             // 0x3673d70(drv)
  virtual const SwingMomentumConfig& MomentumConfig() = 0;  // GetHeroSwingConfig([cache+0x80]) +0xda8
  // 0x3098730(&manualStages or &autoStages).
  virtual const SwingMomentumStage* MomentumStages(bool releaseAuto) = 0;
  // 0x1596290(hero component, ClassInfo 0xb6b7710) +0xc; 1 without the component or its data.
  virtual float MomentumPerk() = 0;
  virtual void TrackerMomentum(float a, float b, float c, float d) = 0;  // 0xf33650(trk, a, b, c, d)
  virtual SwingLoopConfig LoopConfig() = 0;    // 0xf2d780: GetHeroSwingConfig([[trk+0x48]+0x80])
  virtual bool NextIsJump() = 0;               // 0x29ba530(next, ClassInfo HeroStateJumpLocal 0xb247140)
  virtual bool HasNext() = 0;                  // next state ClassInfo != null
  // GetHeroTraversalConfig 0x107e070([cache+0x80]) +0x1f90, +0x1f94.
  virtual void TraversalConfig(float* f1f90, float* f1f94) = 0;
  virtual void RumbleA(float strength) = 0;    // 0x10f1ed0([cache+0x188], strength, 0xa, "Swing Jump Exit")
  virtual void RumbleB(float strength) = 0;    // 0x10ece70([cache+0x180], strength, 0x1a, "Swing Jump Exit")
  virtual void CameraExit() = 0;               // 0x1060cd0(cam, 0.0f, 0.0f)
  virtual void CameraRelease(float a, float b) = 0;  // 0xf74360(cam+0xc98, a, b)
  virtual bool SsmE38() = 0;                   // byte [[tm+0x50]+0xe38]
  virtual uint32_t FrameValue() = 0;           // dword 0xc10e708
  virtual double Now() = 0;                    // double 0xc10e6e0
  virtual void ExitEvent() = 0;                // 0x2a3eea0(0x14bb51c20, 0xcdd16db5, 0x29ba730(drv), 0, ..., 1, 0.0f, 0.0f, 0, 0)
};

// 0x1330b80 HeroStateSwingLocal::OnExit(drv, next, data) with the base 0x119f330 inlined.
void SwingDriverOnExit(SwingLocal& s, const SwingExitObjects& o, SwingOnExitEnv& env);

// 0x1338550(drv, releaseAuto, out): tracker momentum stage for the release angle, interpolated between the
// stages around it. False (out untouched) past the apex, without [cache+0x80], or without stages.
bool SwingReleaseMomentum(const SwingLocal& s, bool releaseAuto, bool hasPlayer, SwingOnExitEnv& env, float out[4]);

// ---- HeroStateSwing processor (SwingAnimProc, 0x2f0 bytes) ---------------------------------------------

using anim::SwingAnimProc;

// Objects and globals the processor's OnEnter reads or writes.
struct SwingProcEnterObjects {
  const Mat4* actorXf;  // [actor+0]; nullptr selects the identity at 0xa019980
  uint8_t* mover;       // [cache+0xf8] MoverStandard: +0x154, +0x5c8..+0x5d3, +0x77c
  float trk730;         // [cache+0x250] HeroTraversalTracker +0x730
  uint8_t g632, g633;   // 0xb24b632 (keep +0x1d4..+0x1f5), 0xb24b633 (swap the hand side)
  uint32_t* counters;   // 0xb24b63c: [0] and [5..9] count down to 0, [10] (0xb24b664) counts entries
  const uint32_t* animVars;  // [[0x9e9ba70]+0x20]+0x88, indexed by TransitionData +0x7f
  bool obj2b0;          // [cache+0x2b0] is set
};

struct SwingProcEnterEnv {
  virtual uint32_t AttachHandle(const uint8_t* target) = 0;  // 0x34d2e50(data+0x24, &tmp)
  virtual void AttachTransform() = 0;   // 0x132c020(proc): proc +0x160..+0x19f
  virtual Vec3 MoverVelocity() = 0;     // mover vf16 0x350f0e0(excludePlatform = 1)
  // 0x132a410 Swing_ArcAngles(pivot, pos, vel, &axis, &tilt, &arc, 0): returns arc, writes tilt.
  virtual float ArcAngles(const Vec3& pivot, const Vec3& pos, const Vec3& vel, float* tilt) = 0;
  virtual uint32_t MacroSet(uint32_t bits) = 0;  // HeroMacroState vf+0x50 0xf1b350; returns macro +0x4c after it
  virtual void AnimRestart(uint32_t layer) = 0;  // 0x28cb150([cache+0x50], layer)
  virtual void TrackerSwingAnim(int8_t a, int8_t b, bool c) = 0;  // 0xf329f0([cache+0x250], a, b, c)
  virtual void AnimSetVar(uint32_t hash, uint32_t value) = 0;      // 0x28ce990([cache+0x50], hash, value)
  virtual void AnimSwingVars() = 0;     // 0x132c290(proc, 0.0f, [cache+0x50]): writes proc
  virtual void ProcInit() = 0;          // 0x132b040(proc): writes proc
  virtual void ActorF35206b0() = 0;     // 0x35206b0(actor, 1)
  // 0x28a8970(proc +0x15c) -> 0x35357e0 is a component: 0x3534390(mover +0x740 entity, handle, 1, 0);
  // otherwise 0x3533c80 and 0x3533cd0 on that entity.
  virtual bool AttachComponent() = 0;
  virtual void PlatformAttach() = 0;
  virtual void PlatformDetach() = 0;
  virtual void Obj2b0() = 0;            // 0x418b20([cache+0x2b0], 0x98, 0)
  virtual void EnterEvent(uint32_t hash) = 0;  // 0x2a3eea0(0xbb51c20, hash, 0x29ba730(proc), ...)
  virtual bool AttachEntity() = 0;      // 0x28a8970(proc +0x15c) != null
  virtual void AttachEvent() = 0;       // 0x29ba890(proc, OnHeroSwingAttachEvent, proc +0x15c)
};

// Activation HeroStateSwing vf10 0x1328370 (with HeroState_InitProcessor 0x119deb0); the state machine runs it
// before OnEnter on every entry, on the processor that persists across entries. actorHandle: 0x29ba730(proc), the
// phase clock's entity. The message subscription 0x29b9ef0 writes no state the port models.
void SwingProcActivate(SwingAnimProc& p, uint64_t cache, uint32_t actorHandle, const anim::SwingAnimIn& in,
                       anim::SwingAnimSelectState& select);

// 0x1328600 HeroStateSwing::OnEnter(proc, data) with State::OnEnter 0x3673ab0 inlined. The three
// subscriptions 0x29b9ef0 at the end write no state the port models.
void SwingProcOnEnter(SwingAnimProc& p, const SwingEnterData& d, const SwingProcEnterObjects& o,
                      SwingProcEnterEnv& env);

// 0x1329d70(proc, &out, &vel, fixDown): vel without its component along the hero -> web point (+0x1ac in
// attach space) direction; with fixDown, pointing away from the web point or straight down at |vel|.
Vec3 SwingProcTangent(const SwingAnimProc& p, const Vec3& vel, bool fixDown);

struct SwingProcExitObjects {
  uint8_t* mover;  // [cache+0xf8] or null: +0x154, +0x77c
  bool component;  // actor component ClassInfo 0xb262790
  bool webs;       // [cache+0x2e8], the web lines
  bool anim;       // [cache+0x50]
  bool macro;      // [cache+0xa8]
};

struct SwingProcExitEnv {
  virtual void ChestOff() = 0;          // 0x1461840(comp, identity 0xa019980, 5.0f, 1)
  virtual void ChestReset() = 0;        // 0x1461890(comp)
  virtual bool NextIsJump() = 0;        // next != null && 0x29ba530(next, ClassInfo HeroStateJump 0xb245e90)
  virtual bool NextIsForceReturn() = 0;  // next == ClassInfo HeroStateForceReturn 0xb257120
  virtual uint32_t AnimClip() = 0;      // 0x28ce180([cache+0x50], &out, next data +0x2c, 0)
  // EntityRegistry_Lookup 0x28b6720(0xba9da60, clip) -> 0x3257000(actor, entity, 0x430d2232); false when the
  // lookup finds nothing.
  virtual bool ClipBlend(uint32_t clip, float* blend) = 0;
  virtual void AnimClipRelease(uint32_t clip) = 0;  // 0x28cc150([cache+0x50], clip)
  virtual void ActorF351fc80() = 0;     // 0x351fc80(actor, 1)
  virtual void PlatformF3533ce0() = 0;  // 0x3533ce0(mover +0x740 entity, 1)
  // The swing line on the web lines [cache+0x2e8] (msm2/webline.h).
  virtual void WebSlot(uint32_t id) = 0;                    // 0xab5170(webs, id, 0): SetSlot, the left hand
  virtual void WebSingleHand(uint32_t id) = 0;              // 0x10ebd00(webs, id): SingleHand
  virtual void WebReleaseAfter(uint32_t* id, float t) = 0;  // 0xab2710(webs, &id, t): ReleaseAfter
  virtual void WebDelayRelease(uint32_t id) = 0;            // 0x10ebbc0(webs, id, 0, 0.5f): DelayRelease
  virtual void WebRelease(uint32_t* id) = 0;                // 0xab25e0(webs, &id, 0, 0): ReleaseHandle
  virtual void AnimRelease(uint32_t handle) = 0;        // 0x28cae60([cache+0x50], handle)
  virtual void MacroClear(uint32_t bits) = 0;           // HeroMacroState vf+0x58 0xf1b620
  virtual bool AttachEntity() = 0;      // 0x28a8970(proc +0x15c) != null
  virtual void AttachEvent() = 0;       // 0x29ba890(proc, OnHeroSwingAttachEvent, proc +0x15c)
};

// 0x1328fd0 HeroStateSwing::OnExit(proc, next, nextData). The base 0x3674a80 calls vf+0x90, which is empty
// for this class. nextData +0x94 bit 4 selects the swing line's timed release (WebReleaseAfter).
void SwingProcOnExit(SwingAnimProc& p, uint8_t nextData94, const SwingProcExitObjects& o, SwingProcExitEnv& env);

}  // namespace msm2::state

// HeroStateWebLineFireLocal (ClassInfo 0xb23f3a0, 0x1e8 bytes): the driver of HeroStateWebLineFire (its processor:
// msm2/state_web_line_fire.h). It reads the held web yank button (0x128c250: strike mode 1 on a tap, pull 3 when
// released early), the target's web yank type (0x128cde0), retargets to the collider's type-1 target when the stick
// turns (0x128c580), and leaves (CheckTransitions 0x128a460) through TM +0x4f0 (HeroStateTraversalStrikeFlight, the
// web strike), TM +0x268 (the web yank), TM +0x168 / +0x1a0 / +0x4e8 / +0x4e0 / +0x2f8 / +0x260 / +0xc8 / +0xf8 and
// the anim transition window 0x11a0de0. Messages to the processor go through the engine (SendTargetAction /
// SendYankReaction); the host delivers them as WlfTargetAction / WlfYankReaction.
//
// MSM2's byte layout; every MSM2 call is a WebLineFireLocalEngine virtual.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_web_line_fire.h"
#include "msm2/transition_window.h"

namespace msm2::state {

struct WebLineFireLocal {
  uint8_t base[0x140];
  uint32_t mode;          // +0x140 0, 1 strike, 2 pull, 3 strike after the hold
  uint32_t camHandle;     // +0x144 the camera handle 0x128bb20 keeps (0x29bd730 on exit)
  uint32_t lineTarget;    // +0x148 the target an event said the line reached (0x128bad0)
  uint32_t linePoint[3];  // +0x14c event +0x13c, +0x144, +0x140 (0x128bad0)
  uint32_t stanceKind;    // +0x158 0x12886f0(data +0x33)
  uint32_t target;        // +0x15c
  uint32_t f160;          // +0x160 data +0x2b
  uint32_t reach;         // +0x164 bit 2: the target outside HeroMeleeConfig +0x6d0 / +0x6d4 / +0x6d8
  uint32_t yankType;      // +0x168 0x1460ac0's type
  uint32_t yankKind;      // +0x16c the processor's +0x174
  uint32_t yankDir;       // +0x170 0x1460790's direction (the processor's +0x170)
  uint32_t move;          // +0x174 data +0x2f
  uint32_t f178[3];       // +0x178
  TransitionWindow window;  // +0x184
  float f1b4[2];          // +0x1b4
  float f1bc;             // +0x1bc -1
  float minTime;          // +0x1c0 HeroMeleeConfig +0xa80
  float aimMag;           // +0x1c4 data +0x5b
  float aimDeg;           // +0x1c8 data +0x5f * 57.295776
  float rate;             // +0x1cc the strike-mode clip rate (-1 none)
  uint32_t strikeMode;    // +0x1d0 0..6 (2 default): when strike mode may leave
  uint8_t pad1d4[4];
  double yankDown;        // +0x1d8 kWebYankBot's down time at entry
  uint32_t retarget;      // +0x1e0 0x128c580: 1 / 2 / 3
  uint8_t flags0;         // +0x1e4 bit 0 attached reaction, 1 / 2 yank, 3 WAM strike found, 4 no target data,
                          //        5 time dilation, 7 strike target
  uint8_t flags1;         // +0x1e5 bit 0 target valid, 1, 2 consume window, 3, 4 camera, 5 released, 6, 7
  uint8_t flags2;         // +0x1e6 bit 0 combat state, 1 input mode, 2 data
  uint8_t pad1e7;
};
static_assert(sizeof(WebLineFireLocal) == 0x1e8 && offsetof(WebLineFireLocal, mode) == 0x140 &&
              offsetof(WebLineFireLocal, target) == 0x15c && offsetof(WebLineFireLocal, window) == 0x184 &&
              offsetof(WebLineFireLocal, minTime) == 0x1c0 && offsetof(WebLineFireLocal, yankDown) == 0x1d8 &&
              offsetof(WebLineFireLocal, flags0) == 0x1e4);

struct WebLineFireLocalGlobals {
  uint8_t dirYank;    // 0x99e8081: directional web yank (LT / RT, 0x1460790)
  uint8_t camera;     // 0x99e8080
  float pullTime;     // 0x99e8084 (0x12885d0; <= 0: HeroMeleeConfig +0xa94)
  float yankHold;     // 0x99c9b84
  uint32_t frame;     // 0xc10e6f4
  uint8_t retargetOn; // 0xb23f385 (0x1460360's)
};

struct WebLineFireLocalEngine {
  virtual ~WebLineFireLocalEngine() = default;
  // ---- the state machine
  virtual void InitDriver() = 0;           // HeroStateLocal_InitDriver 0x119f2a0
  virtual void LocalOnEnter() = 0;         // 0x3678b70
  virtual void LocalOnExit() = 0;          // HeroStateBaseLocal_OnExit
  virtual void AddEventHandlers() = 0;     // the three 0x29b9ef0 (0x128bad0 / 0x128bab0 / 0x128ba90)
  virtual void DriverUpdate(uint32_t idx, float dt) = 0;  // 0x29ba030(this, 0xb23f3a0, idx, dt)
  virtual void ResendMessages() = 0;       // 0x119fae0
  virtual float TimeInState() = 0;         // 0x3673d70
  virtual float TimeInPhase() = 0;         // 0x3673d20(this, 0)
  virtual float StateDt() = 0;             // State_Dt 0x29ba820
  virtual double ActorClock() = 0;         // 0x28a5370(actor)
  // ---- the processor: 0x36743a0(+0x48, 0) when it IsA HeroStateWebLineFire; the hero's component of that class
  virtual WebLineFireProc* Processor() = 0;
  virtual const WebLineFireProc* ProcessorComponent() = 0;
  virtual const uint8_t* Manager(uint32_t handle) = 0;   // 0x29bd7b0 (WebLineEventManager +0xc0 spawns)
  virtual void SendTargetAction(const WlfTargetMsg& m) = 0;  // StateDriver_SendMessageA (TargetAction)
  virtual void SendYankReaction(uint32_t yankKind, uint32_t yankType) = 0;  // (YankReaction)
  // ---- ids and actors
  virtual uint32_t IdOfHandle(uint64_t handle) = 0;  // 0x34d2e50
  virtual uint64_t HandleOfId(uint32_t id) = 0;      // 0x34d2ae0
  virtual uint32_t IdOf(uint64_t actor) = 0;         // (actor +8 & 0x7ff) << 20 | actor +0xc & 0xfffff
  virtual uint64_t Resolve(uint32_t id) = 0;         // 0x28a8970
  virtual Vec3 ActorPosition(uint64_t actor) = 0;    // 0x378800
  virtual Vec3 HeroPosition() = 0;                   // Driver_ActorPosition 0x29ba760
  virtual bool ActorAlive(uint64_t actor) = 0;       // 0x3471140
  // ---- the target's components
  virtual bool WamTargetBusy(uint64_t actor, bool* busy) = 0;  // WAMTarget 0xb2173d0: 0xfdd420
  virtual bool ForceZip(uint64_t actor) = 0;         // ForceZipToTarget 0xb2609c0
  virtual bool ChaseZipComp() = 0;                   // the hero's HeroChaseZip 0xb1f1500
  virtual bool ChaseZip9() = 0;                      // its 0xf14620 == 9
  // WebStrikeTarget 0xad99bb0: false without; 0x62e4c0(c, mag, rec) and 0x62e4b0.
  virtual bool StrikeTargetReady(uint64_t actor, float mag, const float rec[6], bool* ok, bool* yank) = 0;
  virtual bool StrikeTargetFlag(uint64_t actor, bool* f) = 0;  // WebStrikeTarget 0xad99bb0: 0x62e1d0
  virtual bool AttackResponse(uint64_t actor, bool* f) = 0;    // BotAttackResponseManager 0xad788c0: 0x42f600
  // ---- config, buttons, the WAM picker
  virtual const uint8_t* MeleeConfig() = 0;          // 0x10b7370([cache+0x178])
  virtual double ButtonDownTime(uint32_t hash) = 0;  // 0x10563c0
  virtual bool ButtonDownOnly(uint32_t hash) = 0;    // Input_ActionDown(cache, hash, 1)
  virtual bool ButtonHeld(uint32_t hash, float minHold, float maxAge, bool ev, bool ih) = 0;  // 0x1056430
  virtual bool ButtonPressed(uint32_t hash, float window) = 0;  // HeroButtonCache_Pressed(.., 0, 0)
  virtual void ButtonConsume(uint32_t hash) = 0;     // 0x1056b90(cache, hash, 0, 0, 0)
  virtual uint32_t InputAction8() = 0;               // 0x381260(0xac3d400, 8)
  virtual void QueryInit(uint8_t q[0x90]) = 0;       // 0xfc5590
  virtual bool WamQuery(uint64_t target, uint8_t q[0x90]) = 0;  // 0xfc7740([cache+0x208], q, 1, 2, target, 0x20, 0)
  virtual uint32_t FollowMove(uint32_t move) = 0;    // 0xfc8c70(picker, &out, move)
  virtual const uint8_t* Move(uint32_t move) = 0;    // 0xfbe2c0 (+0x60 targets, +0x68 count)
  // ---- the HeroRangedTargetCollider [cache+0x128] / processor [cache+0x138] / [cache+0x130]
  virtual uint64_t CollTarget(uint32_t type) = 0;    // 0x10481a0(coll, type, 1)
  virtual void Record1(float out[6]) = 0;            // 0x10ddbd0(proc, &out, 1)
  virtual bool TargetValid(uint32_t id) = 0;         // 0x10de410
  virtual uint64_t TargetFlags(uint32_t id) = 0;     // 0x10ddde0
  virtual const uint8_t* CollEntry(uint32_t id) = 0; // [cache+0x130] && 0x10d2f20(c, id, -1)
  virtual void CollBusy(bool on) = 0;                // [cache+0x130] +0x2bbe8 bit 1
  // ---- web yank
  virtual uint32_t YankType(uint64_t target, uint32_t flags) = 0;  // 0x1460ac0(target, hero, flags)
  virtual uint32_t YankAllowed(uint64_t target) = 0; // 0x1460360(cache, target, 1, 0)
  virtual void YankDirection(uint64_t target, float tis, int32_t out[4]) = 0;  // 0x1460790(&out, cache, tis, 0, t)
  virtual void YankConsume(uint32_t dir) = 0;        // 0x1460d00([cache+0x68], dir)
  virtual bool HasThrowComponent() = 0;              // [cache+0x1c0] != 0
  // ---- MSM2 presentation: messages, camera, time dilation, rumble, combat state
  virtual void HeroMessage(uint32_t hash, uint8_t f138) = 0;  // 0x2a3eea0(.., hash, hero, ..), +0x138 for 0x7994fb1f
  virtual void DilationStart(const uint8_t* cfg) = 0;  // 0x29bfbe0 / 0x2daf1b0([0x9f97420], cfg +0xbd8, ..)
  virtual void DilationEnd() = 0;                    // 0x2daf240([0x9f97420], 0)
  virtual void DilationRate(float rate) = 0;         // 0x2db0130([0x9f97420], 0, rate, +0x1c, ..)
  virtual void Cache1a0(uint64_t target, bool on) = 0;  // 0x10f8ca0([cache+0x1a0], target, 1)
  virtual void Cache260Lock() = 0;                   // 0x1162110([cache+0x260])
  virtual void HeroFlag(float v) = 0;                // the hero's 0xb1f2fe0: 0xf271f0(c, v)
  virtual bool InputContextGlobal() = 0;             // .data 0x99e8081
  virtual void InputContext(bool push) = 0;          // [cache+0x60] vf+0x50(0x26, 2, 0) / vf+0x58(0x26, 2)
  virtual bool InputContextAllows(uint32_t id) = 0;  // [cache+0x60] vf+0x70(id)
  // [cache+0x108] on entry: 0xf7df50(+0x3a8, 0xb, 1) and 0xf79810(+4000, target), else 0xf7df50(+0x3a8, +0x788, 1);
  // +0x80 = 1, +0x84 = 2. On exit: +0x80 / +0x84; to TraversalStrikeFlight 0xf7df50(+0x3a8, 0xb, 1), else
  // 0xf79850 / 0x105c380 / 0xf7bfc0 and (strikeCam) 0x10f9020([cache+0x1a0]).
  virtual void CameraEnter(bool strikeCam, uint32_t target) = 0;
  virtual void CameraExit(bool toStrikeFlight, bool strikeCam) = 0;
  virtual uint32_t StrikeCameraRequest(uint32_t target) = 0;  // 0x128bb20's 0x105aac0 / 0x1060330 / 0x29b9ef0
  virtual void StrikePause(uint32_t target) = 0;  // 0x128b430's hit pause (0x9d7660, cfg, target, camera, TimeInState, 0x9d9470)
  virtual void Rumble3553(uint32_t target) = 0;      // 0xaa1c30([cache+0x300], 0xb, 0x3553dfe7, target)
  virtual void Rumble58() = 0;                       // [cache+0x300] vf+0x58(0xb, -1)
  virtual void HeroLock(uint64_t target) = 0;        // 0xf272a0([cache+0x1a8], target, 0x10000, -1, -1, 4)
  virtual void HeroUnlock() = 0;                     // [cache+0x1a8] && 0xf26f10(c, 0)
  virtual void FaceLock() = 0;                       // 0x1160d90([cache+0x1f8])
  virtual void TrackerAttach(uint64_t target) = 0;   // 0x28a42c0(hero, 0xb23f290, 0), 0x1288ca0(tracker, target)
  virtual void JustFrame() = 0;                      // HeroJustFrameTracker 0xb215ee0 +0x254 = 1
  virtual void CombatStart() = 0;                    // 0x10395c0([cache+0x110]) + 0x9cc870(c, 0xd926da1a, ..)
  virtual void CombatEnd() = 0;                      // 0x10395c0([cache+0x110])
  virtual bool Cache110Present() = 0;                // [cache+0x110] != 0
  virtual bool Cache110Find() = 0;                   // 0x1039690([cache+0x110]) != 0
  virtual void Cache110Off() = 0;                    // 0x9d6ce0(c, 0)
  virtual void Cache110Mark(uint32_t target) = 0;    // 0x1039690 / 0x9d6d70(c, target, -1)
  virtual void ReleaseHandle(uint32_t* handle) = 0;  // 0x29bd730
  // ---- the TM exits [this+0x110]
  virtual bool TmVf260(uint64_t target) = 0;         // +0x260(target, 1): fire again
  virtual bool TmVf4e0(uint64_t target) = 0;         // the ForceZipToTarget exit
  virtual bool TmVf4f0(uint64_t target) = 0;         // HeroStateTraversalStrikeFlight (the web strike)
  virtual bool TmVf268(uint64_t target, uint32_t kind, uint8_t flags, bool location, uint32_t dir) = 0;  // web yank
  virtual bool TmVf168(const uint8_t q[0x90]) = 0;   // the WAM move
  virtual bool TmVf1a0() = 0;
  virtual bool TmVf4e8(uint64_t target) = 0;         // the ground web strike (HeroStateWebRushToMelee)
  virtual bool TmVf2f8(uint32_t target, const uint32_t point[3]) = 0;
  virtual bool TmVfC8() = 0;                         // +0xc8(0.2, 0, 0x800)
  virtual bool TmVfF8() = 0;                         // +0xf8(0)
  virtual bool ModeB() = 0;                          // 0x108ac00
  // ---- the anim graph [cache+0x50]
  virtual bool GraphLayerEnded() = 0;                // +0xa0 bit 0 clear or +0xa8 bit 0
  virtual bool GraphClipDone(float dt) = 0;          // 0x28cb900(graph, dt, 0)
  virtual float GraphTime() = 0;                     // 0x28cc750(graph, 0)
  virtual float GraphDuration() = 0;                 // 0x28cc330(graph, 0)
  virtual bool AnimTransition(const TransitionWindow& w) = 0;  // 0x11a0de0(this, &w, -1, 0)
};

void WlflInitDriver(WebLineFireLocal& l, WebLineFireLocalEngine& e);                          // vf10 0x1289f50
void WlflOnEnter(WebLineFireLocal& l, const WebLineFireData& d, WebLineFireLocalEngine& e);  // vf11 0x1289fe0
bool WlflCheckTransitions(WebLineFireLocal& l, const WebLineFireLocalGlobals& g,
                          WebLineFireLocalEngine& e);                                         // vf12 0x128a460
void WlflOnExit(WebLineFireLocal& l, uint32_t nextClass, WebLineFireLocalEngine& e);           // vf13 0x128aed0
void WlflBatchA(WebLineFireLocal& l, float dt, const WebLineFireLocalGlobals& g, WebLineFireLocalEngine& e);  // 0x128bec0
void WlflBatchB(WebLineFireLocal& l, float dt, const WebLineFireLocalGlobals& g, WebLineFireLocalEngine& e);  // 0x128b170's
// The events the bots send (0x128bad0 the line reached them, 0x128bab0 it left, 0x128ba90 they pulled).
void WlflLineReached(WebLineFireLocal& l, uint32_t id, const uint32_t point[3]);
void WlflLineLeft(WebLineFireLocal& l, uint32_t id);
void WlflPulled(WebLineFireLocal& l, uint32_t id, WebLineFireLocalEngine& e);

}  // namespace msm2::state

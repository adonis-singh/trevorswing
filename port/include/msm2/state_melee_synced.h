// HeroStateMeleeSynced (ClassInfo 0xb23bfc0, 0x470 bytes, vtable 0x54499f0) on HeroStateMeleeBase (0xb23b0c0, 0x458,
// vtable 0x5449480): the melee state of every WAM move whose HeroStateType is WAMHeroStateType_Synced or names no other
// state (TM +0x168 0x1108c30): the ground combo, the launcher (KnockUp), CarryUp, the ground combo enders, BackAttack,
// BlockBreaker, the parry attacks, DodgeUnder. docs/re/melee-synced.md. Its driver HeroStateMeleeSyncedLocal (0xb23c0c0,
// 0x1a0) is HeroStateMeleeBaseLocal with vf11 0x1254120 / vf18 0x1254160 (msm2/state_melee_land.h MeleeDriver,
// CheckTransitions 0x1249e80).
//
// The state builds a SyncedAnimManagerGame component (0xb87e080) on the hero from its move (vf25) and takes its motion
// from that component (vf30, the manager's motion query 0x369f210), so the attack lines up with its target. The
// manager is msm2/synced_anim.h; the state reaches it, the anim graph, the mover and the hero's other components
// through MeleeSyncedEngine.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/melee_transition.h"
#include "msm2/transition_window.h"

namespace msm2::state {

constexpr uint32_t kMeleeSyncedClass = 0xb23bfc0, kMeleeSyncedLocalClass = 0xb23c0c0;

// HeroStateMeleeBase target location (0x28 bytes at +0x160): 0x2afae80 (sub-location 0) or 0x2afa600 fill it, 0x2afa310
// reads its world position.
struct MeleeTargetLocation {
  uint32_t handle;    // +0x00 the target entity's handle (entity +0x64)
  Quat rot;           // +0x04 the local frame's rotation (MatrixToQuat 0x3123850)
  Vec3 pos;           // +0x14 the local frame's translation
  uint32_t joint;     // +0x20 0 (0x2afa600: the joint)
  uint16_t jointIdx;  // +0x24 0xffff (0x2afa600: the joint's index)
  uint8_t flags;      // +0x26 bit 0 entity set, 1 joint, 2 local frame
  uint8_t pad27;
};
static_assert(sizeof(MeleeTargetLocation) == 0x28 && offsetof(MeleeTargetLocation, pos) == 0x14 &&
              offsetof(MeleeTargetLocation, flags) == 0x26);

// HeroStateMeleeBase (0x458 bytes).
struct MeleeBase {
  uint8_t pad0[0x1c];
  uint32_t self;          // +0x1c the state's handle
  uint8_t pad20[0xe8 - 0x20];
  uint8_t stateFlags;     // +0xe8 bit 2 set by State_OnEnter 0x3673ab0
  uint8_t enterKind;      // +0xe9 TransitionData +0x21
  uint8_t padea[0x100 - 0xea];
  TransitionWindow window;  // +0x100 0x1456490 over the move's clip (vf26)
  int32_t targets[2];     // +0x130 the move's targets (at most 2)
  int32_t targetCount;    // +0x138
  uint32_t object;        // +0x13c targets[0], 0 without
  uint32_t move;          // +0x140 the WAM move handle (0xfbe2c0)
  Vec3 heading;           // +0x144 the attack direction (MeleeData +0x23, else the actor's forward)
  uint32_t animClass;     // +0x150 the move anim's +0x14: the hero graph class (vf21)
  uint32_t f154;          // +0x154 MeleeData +0x33; bit 0: anim rate 0 before the request
  uint32_t subLocation;   // +0x158 MeleeData +0x37
  uint32_t stance;        // +0x15c MeleeData +0x3b
  MeleeTargetLocation location;  // +0x160
  uint8_t probe[0x24c];   // +0x188 the trajectory probe (0x1456130 resets it, 0x1455380 runs it)
  Vec3 probePos;          // +0x3d4 its hit position
  uint8_t probe3e0[0x424 - 0x3e0];
  float probeTime;        // +0x424 its time to the hit
  uint8_t probe428[4];
  uint8_t probeHit;       // +0x42c
  uint8_t pad42d[3];
  float window430;        // +0x430 the clip's 0x5c8c0ec0 range (else 0x949cd751)
  float window434;        // +0x434 window start[2]: [cache+0x98] +0x6c = 0x63e3d5e8 once passed
  float window438;        // +0x438 the clip's 0x581166e2 range (else +0x430): the rate window's end (batch B)
  float window43c;        // +0x43c window start[1]: vf36 once passed (vf32)
  float window440;        // +0x440 window start[3]: the landing rate control from here (vf34)
  float window444;        // +0x444 the clip's 0x85074850 range: the landing time
  float window448;        // +0x448 with +0x455 bit 4: +0x430, else window start[3]
  float startTime;          // +0x44c the HeroStateType's +0x30, Synced: the clip's 0xd6c41ca8 with move bit 21
  float f450;             // +0x450 the anim request's blend (-1; 0 with move bit 21)
  uint8_t f454;           // +0x454 bit 0 range 100, 1 limit the fall speed, 2 kind 5 (dodge start), 3 not after a
                          // web rush (target distance), 4 target hold, 5 gravity off, 6 gravity event, 7 locked
  uint8_t f455;           // +0x455 bit 0 synced locks, 1 gravity event seen, 2 web attach, 3 face the target, 4 gate
                          // +0x448, 5 HeroStateType +0x2e, 6 landing rate set, 7 skip vf31
  uint8_t f456;           // +0x456 bit 0 the clip's 0x6552220d range >= 0, 1 the melee start's flag 4, 2 vf20 ran
  uint8_t pad457;
};
static_assert(offsetof(MeleeBase, self) == 0x1c && offsetof(MeleeBase, stateFlags) == 0xe8 &&
              offsetof(MeleeBase, window) == 0x100 && offsetof(MeleeBase, targets) == 0x130 &&
              offsetof(MeleeBase, object) == 0x13c && offsetof(MeleeBase, heading) == 0x144 &&
              offsetof(MeleeBase, location) == 0x160 && offsetof(MeleeBase, probe) == 0x188 &&
              offsetof(MeleeBase, probePos) == 0x3d4 && offsetof(MeleeBase, probeTime) == 0x424 &&
              offsetof(MeleeBase, probeHit) == 0x42c && offsetof(MeleeBase, window430) == 0x430 &&
              offsetof(MeleeBase, startTime) == 0x44c && offsetof(MeleeBase, f454) == 0x454 && sizeof(MeleeBase) == 0x458);

// HeroStateMeleeSynced: the base, then its own words from +0x458.
struct MeleeSynced : MeleeBase {
  uint32_t managerComp;   // +0x458 the SyncedAnimManagerGame component's handle (vf25)
  uint32_t anchorComp;    // +0x45c the anchor modifier component's handle (SAAMFixedDistance / AlignToTargetLocation)
  uint32_t f460;          // +0x460 HeroStateType +0xa4 (2): the manager prius +0x24
  uint32_t f464;          // +0x464 HeroStateType +0xa0 (1): the manager prius +0x20
  uint32_t f468;          // +0x468 HeroStateType +0xa8 (0: 1 for a synced action, else 3): the manager prius +0x48
  uint8_t f46c;           // +0x46c bit 0 the target locks wait for the alignment, 1 manager prius +0x30, 2 prius
                          // +0x28, 3 no motion away from the target, 4 vertical component acquired
  uint8_t pad46d[3];
};
static_assert(sizeof(MeleeSynced) == 0x470);

// The move's anim (move +0x98, the picked WAMAnimVarietyPlug).
struct MeleeMoveAnim {
  uint32_t animClass;  // +0x14 the hero graph class
  uint32_t guestAnim;  // +0x24 the targets' anim (the manager's guest entries)
};
// The move's WAM action def (move +0x90) fields the state reads.
struct MeleeMoveAction {
  uint32_t f34;        // +0x34 0x16ed1a0's argument on the manager
  uint8_t synced;      // +0x1f2
  uint8_t f2c5;        // +0x2c5 (move +0x195 with move +0x1b8 bit 2): vf31 skips the interest test
};
// The action's HeroStateType ([move+0x90] +0x258) when it IsA HeroStateMeleeBase's config 0x86a46881.
struct MeleeStateTypeBase {
  uint8_t f28;          // +0x28 +0x454 bit 5
  uint8_t f29;          // +0x29 +0x454 bit 1
  uint8_t f2a;          // +0x2a +0x454 bit 4
  uint8_t f2d;          // +0x2d +0x454 bit 0
  uint8_t f2e;          // +0x2e +0x455 bit 5
  float startTime;        // +0x30 +0x44c
  int32_t lockMode;     // +0x34 vf23's target lock mode
};
// The HeroStateType when it IsA WAMHeroStateType_Synced 0x4e24ef8e (its +0xa0..+0xaf).
struct MeleeStateTypeSynced {
  uint8_t f28;             // +0x28 (the base config's): +0x454 bit 1 off the ground when clear
  uint32_t fa0, fa4, fa8;  // +0xa0 / +0xa4 / +0xa8
  uint8_t fac, fad, fae;   // +0xac / +0xad / +0xae
};

// .data words the state reads.
struct MeleeSyncedGlobals {
  float moverF5c8[3];   // 0x99e8000 / 0x99e8004 / 0x99e8008 (deg; Mover_SetF5c8 gets the third in radians)
  Mat4 localFrame;      // 0xa019980 identity: the target location's local frame (0x2afae80)
};

// The state's calls. [cache] is the state's +0xf0, the graph [cache+0x50], the mover [cache+0xf8], the actor +0x10.
struct MeleeSyncedEngine {
  // ---- vf10 / vf11
  virtual void InitProcessor() = 0;                          // HeroState_InitProcessor 0x119deb0
  virtual void StateOnEnter() = 0;                           // State_OnEnter 0x3673ab0(this, data)
  // [[this+0x10]]: the hero entity's rows (+0x00..+0x3f) and row lengths (+0x70 / +0x74 / +0x78); false without.
  virtual bool Entity(Mat4* m, Vec3* scale) = 0;
  virtual uint32_t ClockId() = 0;                            // *0x29ba730(this)
  // 0x29b9ef0(this, {handler, 0, 0, [type], 0, flags}): an event handler of the state.
  virtual void AddEventHandler(uint32_t handler, uint32_t type, uint32_t flags) = 0;
  virtual const WamMove& Move() = 0;                          // 0xfbe2c0(+0x140)
  virtual const MeleeMoveAnim& Anim() = 0;                   // move +0x98
  virtual const MeleeMoveAction& Action() = 0;               // move +0x90
  virtual uint8_t MoveF1b8() = 0;                            // move +0x1b8
  virtual const MeleeStateTypeBase* StateTypeBase() = 0;     // null unless the HeroStateType IsA 0x86a46881
  virtual const MeleeStateTypeSynced* StateTypeSynced() = 0; // null unless it IsA 0x4e24ef8e
  virtual bool TargetEntity(uint32_t* id) = 0;               // *0x28a8970(+0x13c): false without; *id its +0x64
  virtual bool HasTargetObject() = 0;                        // 0x28a8970(+0x13c) != 0
  virtual void LocationJoint(MeleeTargetLocation& l, uint32_t sub) = 0;  // 0x2afa600(&l, entity, sub, .., ..)
  virtual bool PrevStateIs() = 0;  // 0x3674330(+0x48, 0) non-null and ClassInfo_IsA(it, HeroStateWebRushToMelee)
  virtual float MoverF6e0() = 0;                             // mover +0x6e0 (height above ground)
  // ---- vf22
  virtual void MoverSetF5c8(float a, float b, float c) = 0;  // Mover_SetF5c8 0x3514e50
  virtual Vec3 MoverVelocity() = 0;                          // mover vf16(out, 1)
  virtual void SetMoverFlags(uint32_t bits) = 0;             // mover +0x77c |= bits
  virtual void ClearMoverFlags(uint32_t keep) = 0;           // mover +0x77c &= keep
  virtual uint32_t MoverFlags() = 0;                         // mover +0x77c
  virtual void SetMoverVyLimit(float vy) = 0;                // mover +0x718
  virtual float MoverVyLimit() = 0;                          // mover +0x718
  // ---- vf23
  virtual void TargetLock(uint32_t target, bool synced) = 0;  // 0x351fa10 / 0x351f9a0(actor, 0x28a8970(&target))
  virtual void ActorFlags(uint32_t bits) = 0;                // 0x35206b0(actor, bits)
  virtual void ActorRange(float v) = 0;                      // 0x3520520(actor, v)
  // ---- vf24
  virtual void AnimEnter() = 0;  // graph +0x74 = (+0x74 & ~0x100) | 4, then 0x28cb150(graph, 0)
  virtual void UserRequest(uint32_t hash) = 0;               // 0xfbb0a0([cache+0x1f0], hash)
  // 0xfbb590([cache+0x1f0], 0x28a8970(&target), &heading, move, noStance): the attack tags from the move's target
  // actor (none: target 0 or one that no longer resolves).
  virtual void UserTarget(uint32_t target, const Vec3& heading, uint32_t move, bool noStance) = 0;
  // ---- vf25
  virtual void SetAnimRate(float rate) = 0;                  // 0x28ce590(graph, rate, 0)
  virtual int32_t AnimRequest(uint32_t cls, float blend) = 0;  // AnimGraph_Request 0x28c7080(graph, &res, cls, 0, blend, 0)
  virtual void AnimRequestFailed(int32_t res) = 0;           // 0x3c6900 "Failed to play hero melee driver %s, error '%s'"
  virtual void AnimStartTime(float v) = 0;                   // 0x28ce660(graph, v, 0): layer 0 jumps to clip time v
  virtual bool DamageSynced() = 0;  // the move's DamageApplicationType ([def +0x268] / move +0x138, +0x28) IsA 0x65f62a4b
  virtual double TargetF140(uint32_t target) = 0;  // the target's WAMTarget +0x140 (0 without the actor or component)
  // The SyncedAnimManagerGame: an old one removed (0x29ba570), a new one added (0x28a42c0(actor, 0xb87e080, &prius))
  // from the prius fields and the guest list (0x369cf80 per guest), 0x16ed1a0(comp, action +0x34), 0xfb9900([cache+
  // 0x1f0], comp, HeroStateType +0xc8 anchor mods, +0xd0 count) and the start 0x369cc80(comp, clock id): its handle.
  struct ManagerDesc {
    uint32_t animClass;     // prius +0x08
    uint32_t f20, f24;      // prius +0x20 (state +0x464), +0x24 (+0x460)
    uint32_t f28;           // prius +0x28 (+0x46c bit 2)
    uint32_t mode;          // prius +0x2c: 1 with a synced damage application, else 7
    uint8_t f30;            // prius +0x30 (+0x46c bit 1)
    uint32_t f48;           // prius +0x48 (+0x468)
    bool f38Clear;          // prius +0x38 = 0 (move bit 21)
    uint32_t guests[2];     // the targets, the WAMTarget with the largest +0x140 first with move bit 21
    int32_t guestCount;
    uint32_t guestAnim;     // move anim +0x24
    uint32_t subLocation;   // +0x158
    uint32_t actionF34;     // action +0x34
  };
  virtual void RemoveManager() = 0;
  // The guests, the move's third participant 0x29bd7b0(move +0xe4) (fails when it resolves: not ported), the
  // component and its start; returns its handle.
  virtual uint32_t AddManager(const ManagerDesc& d) = 0;
  // HeroStateType +0xaf with an anchor modifier (+0xb8, its type +8): 0xdfd5e633 SAAMFixedDistance (0xb87de70),
  // 0x7c955b43 SAAMAlignToTargetLocation (0xb87dc70); the component's handle (0 when its anchor is not found).
  virtual uint32_t AddAnchorModifier(uint32_t type) = 0;
  virtual uint32_t AnchorModifierType() = 0;                 // 0 without HeroStateType +0xaf / +0xb8
  virtual bool CharacterKind4() = 0;                         // [cache+0x78] and 0x1069280 == 4
  virtual void Kind4Tag() = 0;                               // 0x28daca0(0x28cc1a0(graph, +0x150), 0x6341694, 1)
  // ---- vf26 / vf29
  virtual void ConfigBegin() = 0;   // EntityConfig_Begin 0x3256630 over the graph's current clip
  virtual void FillWindow(TransitionWindow& w) = 0;           // 0x1456490(actor, &w, clip, &cfg)
  virtual float ConfigFloat(uint32_t key) = 0;               // EntityConfig_Float 0x3256e90
  // ---- vf27 (the melee base start)
  virtual bool MeleeStart(uint32_t move, uint32_t flags) = 0;  // 0x10b87a0([cache+0x178], move, flags)
  virtual void DodgeStart(uint32_t target, const Vec3& heading) = 0;  // HeroDodgeManager_Start 0x1088d40(.., 0xd, .., 1)
  virtual Vec3 LocationPos(const MeleeTargetLocation& l) = 0;  // 0x2afa310(&l, &out)
  virtual Vec3 ActorPosition() = 0;                          // Driver_ActorPosition 0x29ba760
  virtual void SetTargetDistance(float d) = 0;               // [cache+0x1f0] +0x108
  virtual void CombatTarget() = 0;                           // 0xf272a0([cache+0x1a8], target actor, 0x10000, -1, 4)
  // ---- vf28
  virtual void TargetHold(float t) = 0;                      // 0x1248fc0(actor, target actor, t, &+0x160)
  // ---- batch A 0x1249490
  virtual Quat MoverRotation() = 0;                          // 0x35137d0(mover)
  virtual void MacroSet(uint32_t bits) = 0;                  // [cache+0xa8] vf10
  virtual bool TargetInterest(uint32_t target) = 0;          // 0xf19de0(0x28a8970(&target), 1); false without
  virtual float TimeInPhase() = 0;                           // State_TimeInPhase 0x3673d20(this, 0)
  // The manager (0x29bd7b0(+0x458)): its motion 0x369f210(m, clock, &disp, &face, 0), the alignment's end 0x36a1040(m,
  // clock), a guest's state test 0x36a0db0(m, guest, 4); false / zero without the manager.
  virtual bool Manager() = 0;
  virtual void ManagerMotion(Vec3* disp, Vec3* face) = 0;
  virtual bool ManagerAligned() = 0;
  virtual bool ManagerGuest4(uint32_t guest) = 0;
  virtual void ManagerRelease(uint32_t guest) = 0;           // 0x36a10e0(m, guest), the manager resolved or not
  virtual void ManagerGuestFlags(bool b0, bool b1, bool b2) = 0;  // 0x16ed4f0(m, b0, b1, b2)
  virtual void ManagerDetach() = 0;                          // 0x16ed1b0(m)
  virtual bool VerticalOffset(float* dy) = 0;                // 0x1053150([cache+0x228], dy), *dy = 0 first (no null test)
  virtual void VerticalAcquire(uint32_t move, uint32_t f, uint32_t self) = 0;  // 0x10533b0([cache+0x228], .., 0)
  virtual void VerticalReset() = 0;                          // 0x10537b0([cache+0x228])
  virtual bool UserState(uint32_t bits) = 0;                 // 0xfb94e0([cache+0x1f0], bits)
  virtual float MoverF6dc() = 0;                             // mover +0x6dc
  virtual Vec3 TargetPos() = 0;                              // 0x378800(0x28a8970(+0x13c))
  // The graph's root motion record (anim +0x538 .. +0x5b0): the frame's root rotation +0x53c and translation +0x54c.
  virtual void GraphRoot(Quat* rot, Vec3* move) = 0;
  // 0x28c8f30(graph, &face, &req): the anim turn toward dir (req {dir, 100000, 0, 1e30, ahead, 1, 1}).
  virtual void AnimTurn(const Vec3& dir, bool ahead, Vec3* face) = 0;
  // vf37 0x1248690 with gravity off: 0x145a970(&out, actor, disp, 1).
  virtual Vec3 GravityMove(const Vec3& disp) = 0;
  virtual float AnimTime() = 0;                              // 0x28cc750(graph, 0)
  virtual Vec3 AnimRootDelta(float t0, float t1) = 0;        // 0x28cbd60(graph, &out, t0, t1) out +0x14
  // 0xf31e30(actor, &disp, &face, 0, 0, 0, 0, 0.7, 0) then 0xf0cb50(actor, &disp): the traversal adjustments.
  virtual void TraversalAdjust(Vec3* disp, Vec3* face) = 0;
  // 0x1458a50(actor, &location pos, &out, -1) with a target object, else 0x1458ce0(actor, -1, -1): true when the hero
  // keeps its horizontal motion off.
  virtual bool FaceTarget(const Vec3* locationPos, Vec3* disp) = 0;
  virtual bool Paused() = 0;                                 // 0x342a180(actor)
  virtual void HeroMove(const Vec3& disp, const Vec3& face, bool flag) = 0;  // HeroState_Move 0x119e880
  virtual void TraversalPost(Vec3* disp) = 0;                // 0xf0cb50(actor, &disp)
  virtual void BaseVf42() = 0;  // HeroStateMeleeBase vf42 0x1248a60: +0x455 |= 0x80 (the state's own byte)
  virtual bool HasCharacter() = 0;                           // [cache+0x78]
  virtual void MoverF6f4Zero() = 0;                          // mover +0x6f4 = 0
  virtual void ManagerFinisher() = 0;                        // 0x369e170(m, clock)
  // ---- batch B 0x12497f0
  // The hero's AnimRateWindowController (0xad68900): its +0x154 (1 without), +0x158 = 1 when it exists.
  virtual float RateWindowHold() = 0;
  virtual void RateWindowRelease() = 0;                      // AnimRateWindowController +0x158 = 0
  virtual void Cache98F6c() = 0;                             // [cache+0x98] +0x6c = 0x63e3d5e8 when it exists
  virtual bool WebComp() = 0;                                // [cache+0x310]
  virtual void WebHold(float t) = 0;                         // 0xf194a0(comp, 2, t)
  virtual void WebHoldAgain() = 0;                           // 0xf19850(comp)
  virtual void WebHoldTime(float t) = 0;                     // 0xf19870(comp, t)
  virtual void WebRelease() = 0;                             // 0xf19960(comp)
  // 0x1455380(actor, +0x188, from, vel, -|mover +0x61c|, 1e30, 0.05, 0, 0, 1): the trajectory probe from the actor
  // position + 0.05 up with the mover velocity (its y the mover +0x718 limit unless +0x77c bit 5).
  virtual void Trajectory(MeleeBase& s) = 0;
  virtual float AnimRate() = 0;                              // 0x28cc700(graph, 0)
  // ---- batch C (vf35 0x1248540)
  virtual Vec3 HeadingAdjust(const Vec3& heading) = 0;       // 0x3533ae0([cache+0x100], &out, actor pos, &heading)
  // ---- vf13 / vf36
  virtual void BaseExit() = 0;                               // StateProcessorBase vf13 0x3674a80
  virtual void ActorClear(uint32_t bits) = 0;                // 0x351fc80(actor, bits)
  virtual void TargetUnlock(uint32_t target, bool synced) = 0;  // 0x3520190 then 0x35200c0 / 0x3520050
  virtual void ActorUnlockAll() = 0;                         // 0x351fd90(actor)
  virtual void MeleeCompEnd() = 0;                           // 0x10ba7e0([cache+0xf0])
  virtual void ExitEffect() = 0;  // 0x2a3eea0(0xbb51c20, 0x791ccfa8, clock, 0, .., 1, ...)
  virtual void ExitAnim(bool rate1) = 0;  // graph +0x74 |= 0x104, 0x28cb150(graph, 0); rate 1 with +0x455 bit 6
  virtual void DodgeContinue() = 0;                          // HeroDodgeManager_Continue 0x1089220 ([cache+0x168])
  virtual void MeleeEnd() = 0;                               // 0x10b81f0([cache+0x178])
  virtual void CombatTargetEnd() = 0;                        // 0xf26f10([cache+0x1a8], 0)
  virtual void ReleaseComp(uint32_t* handle) = 0;            // 0x29bd730(&handle)
};

// The vtable slots HeroStateMeleeBase's own functions call and a subclass overrides (on the state the object holds).
struct MeleeBaseSlots {
  virtual ~MeleeBaseSlots() = default;
  virtual void Vf21() = 0;  // base 0x1247760 (MeleeBaseVf21)
  virtual void Vf25() = 0;  // base 0x1247bd0 (MeleeBaseVf25)
  virtual void Vf26() = 0;  // base 0x1247cd0 (MeleeBaseVf26)
  virtual void Vf30(Vec3* disp, Vec3* face, bool* flag) = 0;  // base 0x1248120: nothing
  virtual void Vf32() = 0;  // base 0x1248200 (MeleeBaseVf32)
  virtual void Vf42() = 0;  // base 0x1248a60: +0x455 |= 0x80 (MeleeSyncedEngine::BaseVf42)
};

// HeroStateMeleeBase's own functions (vtable 0x5449480).
void MeleeBaseReset(MeleeBase& s, MeleeSyncedEngine& e);  // vf10 0x1247060
// vf11 0x1247170: the move, its targets, the heading, the target location, vf21, the event handlers.
void MeleeBaseEnter(MeleeBase& s, const MeleeData& d, const MeleeSyncedGlobals& g, MeleeSyncedEngine& e, MeleeBaseSlots& v);
void MeleeBaseVf21(MeleeBase& s, MeleeSyncedEngine& e);
void MeleeBaseVf25(MeleeBase& s, MeleeSyncedEngine& e);
void MeleeBaseVf26(MeleeBase& s, MeleeSyncedEngine& e);
// vf29 0x1248060: vf22 0x12478b0, vf23 0x1247960, vf24 0x1247b30, vf25, the config, vf26, vf27 0x1247e20, vf28 0x1247ff0.
void MeleeBaseVf29(MeleeBase& s, const MeleeSyncedGlobals& g, MeleeSyncedEngine& e, MeleeBaseSlots& v);
void MeleeBaseVf32(MeleeBase& s, MeleeSyncedEngine& e);
// The class's batches: 0 = A 0x1249490 (vf31, vf32, vf30, vf37, HeroState_Move), 3 = B 0x12497f0 (vf33, vf34), 2 = C (vf35 0x1248540; the
// base's batch 0x1248cd0, Synced's 0x1249910).
void MeleeBaseFrameA(MeleeBase& s, MeleeSyncedEngine& e, MeleeBaseSlots& v);
void MeleeBaseFrameB(MeleeBase& s, MeleeSyncedEngine& e);
void MeleeBaseFrameC(MeleeBase& s, MeleeSyncedEngine& e);
void MeleeBaseExit(MeleeBase& s, MeleeSyncedEngine& e);    // vf13 0x12474f0
void MeleeBaseUnlock(MeleeBase& s, MeleeSyncedEngine& e);  // vf36 0x1248590
// vf40 0x1248940 / vf41 0x12489d0; ignored is 0x32582c0(event).
void MeleeBaseGravityOff(MeleeBase& s, bool ignored, bool enterFlag, MeleeSyncedEngine& e);
void MeleeBaseGravityOn(MeleeBase& s, bool ignored, MeleeSyncedEngine& e);

// vf10 0x1252b60 (before OnEnter): HeroStateMeleeBase vf10 0x1247060, then +0x46c bits 0, 1 set, 2..4 clear, +0x460 2,
// +0x464 1, +0x468 0.
void MeleeSyncedReset(MeleeSynced& s, MeleeSyncedEngine& e);
// vf11 0x1252bb0: the event handler 0x1254090 ([.data 0xba4d980]), HeroStateMeleeBase vf11 0x1247170 (with Synced's
// vf21 0x1252ca0), then vf29 0x1248060: vf22 0x12478b0, vf23 0x1247960, vf24 0x1247b30, vf25 0x1252e30, the config,
// vf26 0x1253370, vf27 0x1247e20, vf28 0x1247ff0.
void MeleeSyncedEnter(MeleeSynced& s, const MeleeData& d, const MeleeSyncedGlobals& g, MeleeSyncedEngine& e);
// Batch A 0x1249490 (its dt reaches vf30 / vf37, which do not read it): the heading follows the mover's rotation, macro bit 26,
// vf31 0x1248130, vf32 0x1253a50, vf30 0x12533f0 (the motion), vf37 0x1248690, the traversal adjustments, the target
// facing, HeroState_Move.
void MeleeSyncedFrameA(MeleeSynced& s, MeleeSyncedEngine& e);
// Batch B 0x12497f0: the rate window end +0x438, +0x434, vf33 0x1248250, vf34 0x1248310.
void MeleeSyncedFrameB(MeleeSynced& s, MeleeSyncedEngine& e);
// Batch C 0x1249910: vf35 0x1248540.
void MeleeSyncedFrameC(MeleeSynced& s, MeleeSyncedEngine& e);
// vf13 0x1252c50: HeroStateMeleeBase vf13 0x12474f0, the vertical component with +0x46c bit 4, the manager and anchor
// components released.
void MeleeSyncedExit(MeleeSynced& s, MeleeSyncedEngine& e);
// vf36 0x1248590: the actor locks of vf23 released (+0x454 bit 7).
void MeleeSyncedUnlock(MeleeSynced& s, MeleeSyncedEngine& e);
// vf40 0x1253c50 / vf41 0x1253d40 with HeroStateMeleeBase vf40 0x1248940 / vf41 0x12489d0: the clip's gravity off /
// on events (types 0xba79d98 / 0xba79db0); ignored is 0x32582c0(event) (an event the state does not take).
void MeleeSyncedGravityOff(MeleeSynced& s, bool ignored, bool enterFlag, MeleeSyncedEngine& e);
void MeleeSyncedGravityOn(MeleeSynced& s, bool ignored, MeleeSyncedEngine& e);
// vf43 0x1253bd0: the vertical component acquired once in the air (mover +0x6dc < 0, no WAMUser state bit 3).
void MeleeSyncedVertical(MeleeSynced& s, uint32_t f, MeleeSyncedEngine& e);
// 0x1254090, the handler of event type 0xba4d980: a finisher move (+0xd0 bit 0) tells the manager (0x369e170).
void MeleeSyncedFinisherEvent(MeleeSynced& s, MeleeSyncedEngine& e);

}  // namespace msm2::state

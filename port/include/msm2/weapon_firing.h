// HeroWeaponStateFiring (the weapon manager's state while a trigger fires; 0x1a0 bytes) and its Local's CheckTransitions: when the shot leaves, when the state is
// over and when it ends. From the disassembly; docs/re/web-shooter.md "Round eighteen".
//
// OnEnter 0x146ec80 takes the request's trigger and the manager's stance (+0x888) and calls 0x146f900, which sets the timers from HeroGadgetConfig (0x107db70 of the
// hero's config holder) and the phase (+0x108, a timed state on the hero actor's own clock: flags bit 3, the handle at +0x110). The batch 0x146eff0 runs the update
// 0x1470ff0 on every frame from the entry's on: in phase 3 the pending shot (+0x194) is fired (0x146f3d0: the weapon's vf24) once the time in the phase has reached the
// fire time +0x160, and the phase becomes 4 once it has reached +0x16c. The Local's CheckTransitions 0x1471710 re-enters the state for a new answer of the poll and
// asks for HeroWeaponStateIdleReady in phase 4. The manager's firing-over test 0x115e000 compares the state's time with +0x17c (msm2/weapon_manager.h).
//
// The state's words: +0xf0 the manager, +0x100 the weapon's handle, +0x108 the phase, +0x114 / +0x118 / +0x11c animation handles, +0x120 the trigger, +0x124 its
// kind, +0x128 (phase 2 ends without the animation), +0x129 (no fire animation is needed), +0x138 / +0x13c the fire and the additive animation, +0x14c / +0x150 the
// two hands' weights, +0x158 the manager's +0x838, +0x160 the fire time, +0x164 / +0x168 the pitch hold's times, +0x16c the state's length, +0x170 the interval,
// +0x174 / +0x178 the wrist snap's times, +0x17c the firing-over time, +0x180 the post fire duration, +0x18c the stance, +0x190 the hand, +0x194 a shot is pending,
// +0x195 the state animates, +0x196 (stance 4 taken on entry).
#pragma once
#include <cstdint>

#include "msm2/weapon_poll.h"

namespace msm2::weapon {

constexpr size_t kFiringSize = 0x1a0;
constexpr uint32_t kModeClass = 0x18b5f6c5;  // the class id (vf1) of a trigger definition with a hand and animations
// 0x3676890(s): the time since the timed state was set, on its clock; never under 0.
float TimedStateTime(const TimedState& s, TimedStateEnv& env);

struct FiringEnv : TimedStateEnv {
  virtual uint8_t* Weapon(uint32_t handle) = 0;        // 0x3747290(manager, handle): the weapon object, null without
  virtual const uint8_t* Config() = 0;                 // 0x107db70([cache + 0x80]): HeroGadgetConfig's image
  // ---- OnEnter
  virtual void BaseEnter(const uint8_t* request) = 0;  // State_OnEnter 0x3673ab0
  virtual void ActorFlagSet() = 0;                     // the actor's component 0xb1f1e20: vf10 (+0x50)(0x4000000)
  virtual const uint8_t* Mode(uint8_t* w, uint32_t trigger) = 0;  // 0x3737c80(w, trigger): the trigger's definition (+0xc its kind, +0x14 flags, +0x60 the hand)
  virtual void WeaponEntered(uint8_t* w, uint32_t trigger) = 0;   // 0x185a700(w, trigger)
  virtual float RoundsPerSecond(uint8_t* w) = 0;       // the weapon's vf48 (+0x180)(w, 0)
  virtual void WeaponVf23(uint8_t* w, uint32_t trigger) = 0;      // +0xb8, for a request with the result 9
  virtual uint32_t ModeClass(const uint8_t* def) = 0;  // the definition's vf1
  virtual void ManagerF8f0Cleared() = 0;               // 0x115c7c0(manager), after bit 2 of its +0x8f0 was cleared
  virtual void SelectSlot(bool left, uint32_t index) = 0;  // 0x115cac0(manager, index) for the left hand, else 0x115cb20(manager, index, 1)
  // the component 0xb21c650's 0x1013280; for a weapon whose class (vf9) is neither 0xba19e50 nor 0xba19c40 the component 0xae83570's 0x418b20(.., 0x99, 0); the message
  // 0xc38cf030 to the state's actor
  virtual void EnterTail(uint8_t* w) = 0;
  // ---- the timers 0x146f900
  virtual uint32_t AimType() = 0;                      // [[cache + 0x128] + 0x68]
  virtual bool WeaponCfg221(uint8_t* w) = 0;           // 0x185a5d0(w): the byte +0x221 of the weapon's config
  virtual bool AnimFlag(uint32_t mask) = 0;            // [cache + 0xa8]'s vf12 (+0x60)(mask)
  virtual uint32_t StanceAnim() = 0;                   // 0x146f590(state, state + 0x198, 0, state + 0x15c): the stance's base animation (+0x12c)
  virtual bool ActorFlag8000() = 0;                    // the component 0xb1f1e20 exists and its vf12(0x8000)
  virtual bool Hero1453e20() = 0;                      // 0x1453e20(actor)
  virtual float PlayingEventTime() = 0;                // stance 2: 0x3257000(actor, the graph's playing animation, 0xf1e15095)
  virtual bool HipFire() = 0;                          // [cache + 0xd8] exists and 0x115c6e0 of it is false
  virtual float AnimEventTime(uint32_t anim) = 0;      // 0x32570a0(actor, anim, 0xf1e15095): the fire event's time in the animation, under 0 without
  virtual uint32_t GraphWord() = 0;                    // the low dword of [cache + 0x50], which the hip fire's path reads as that time
  virtual uint32_t WeaponVf14(uint8_t* w) = 0;         // +0x70: bit 24 plays the animation at rate 1
  virtual uint32_t PlayingHandle() = 0;                // stance 2: the handle of the graph's playing animation (+0x114)
  virtual void WamPrepare() = 0;                       // 0xfbb0a0(wam, 0xfb9650(wam)) on [cache + 0x1f0]
  virtual void FireAnim() = 0;                         // 0x146f1c0(state, graph): requests +0x138 (the handle to +0x114)
  virtual void AdditiveAnim() = 0;                     // 0x146f0e0(state, graph): requests +0x13c
  virtual uint8_t* AnimEntity(uint32_t handle) = 0;    // EntityRegistry_Lookup 0x28b6720: the animation's entity (+8 flags, +0x1e its slot, +0x404 the rate), null without
  virtual void EntityPrepare(uint8_t* entity) = 0;     // 0x28db0d0(e, 0xbcb74ebf, 1) and 0x28daca0(e, .., 1) for six variables
  virtual void AnimBatches() = 0;                      // 0x1470990(state, 0), then 0x14702a0(state, 0)
  virtual void GraphClear(uint32_t v) = 0;             // 0x28cae60(graph, v), v the manager's +0x864
  // ---- the update 0x1470ff0 and the fire 0x146f3d0
  virtual uint64_t GraphMask(int which) = 0;           // the graph component's +0xa0 (0) / +0xa8 (1)
  virtual bool GraphDone(uint8_t slot) = 0;            // 0x8f3b90(graph, slot)
  virtual uint32_t FireHandle(uint32_t handle) = 0;    // 0x115cfe0(manager, handle)
  virtual bool AimComponent() = 0;                     // the actor's component 0xb21f680
  virtual uint8_t* AltWeapon() = 0;                    // 0x1896e70(manager, 0xba19920, 0)
  virtual bool AltA(uint8_t* w) = 0;                   // 0x1882390
  virtual bool AltB(uint8_t* w) = 0;                   // 0x1881770
  virtual uint32_t AimComponentType() = 0;             // that component's +0x68
  virtual bool AimTarget() = 0;                        // 0x10481a0(component, 0, 0)
  virtual const uint8_t* TargetComponent() = 0;        // the target's component 0xae9afe0 (+0x181 a byte)
  virtual bool TargetTest() = 0;                       // 0xb84120 of it
  virtual bool EntityInt(uint8_t* entity, uint32_t name, int32_t* v) = 0;  // 0x28d8bf0(entity, &v, name)
  virtual uint32_t OtherTrigger(uint32_t trigger, uint32_t handle) = 0;    // 0x115bfe0(manager, trigger, handle)
  virtual void WeaponFire(uint8_t* w, uint32_t trigger) = 0;               // the weapon's vf24 (+0xc0): the shot
};

// vf10 0x146e870, the words: the phase's clock is the handle's (the state's actor), phase 0; a shot is pending, the state animates, every timer -1.
void FiringInit(uint8_t* s, uint32_t actorHandle, TimedStateEnv& env);
// 0x146f900(state, definition, result).
void FiringTimers(uint8_t* s, const WeaponManager& m, const uint8_t* def, uint32_t result, FiringEnv& env);
// OnEnter 0x146ec80(state, request): request +0x23 the weapon's handle (the base's, 0x14721c0), +0x25 the manager's +0x874, +0x26 the result, +0x2a the trigger.
void FiringEnter(uint8_t* s, WeaponManager& m, const uint8_t* request, FiringEnv& env);
// 0x146f3d0(state): the pending shot.
void FiringFire(uint8_t* s, const WeaponManager& m, FiringEnv& env);
// 0x1470ff0(state), the batch 0x146eff0's first call per state and frame.
void FiringUpdate(uint8_t* s, const WeaponManager& m, FiringEnv& env);

// ---- the state's animation side (port/state/weapon_firing_anim.cpp; docs/re/web-shooter.md "Round twenty-one")
// An animation's entity is the graph instance's image: [0] its class, +4 flags (bit 1 additive, bit 2 looping, bit 21 on its way out), +8 (bit 0: the rate was
// set), +0x1e its layer, +0x3c8 the identity of its resolved clips, +0x3f4 the phase, +0x400 the duration, +0x404 the rate, +0x42c its handle.
constexpr uint32_t kAllowEarlyTransition = 0x3bff28c9;  // AllowEarlyTransitionEvent: the fire animation is let go at its time
constexpr uint32_t kAimWeightVar = 0x2f5fb96e;          // the graph's float the aim driver's weight goes to (+0x158)
struct FiringAnimEnv {
  virtual ~FiringAnimEnv() = default;
  virtual uint32_t Request(uint32_t cls) = 0;                    // AnimGraph_Request 0x28c7080(graph, &h, cls, 0, -1.0, 0): the new instance's handle
  virtual uint8_t* Entity(uint32_t handle) = 0;                  // EntityRegistry_Lookup 0x28b6720, null without
  virtual float EventTime(uint8_t* entity, uint32_t event) = 0;  // 0x3257000(actor, entity, event): the event's time in the animation, not above 0 without
  virtual void NotAdditive() = 0;                                // the warning "Non-Additive animation played for Additivie Fire Anim" (0x28a52e0, 0x3c6900)
  virtual float TimeInState() = 0;                               // State_TimeInState 0x3673d70(state)
  virtual void SetVar(uint32_t name, float v) = 0;               // 0x28cebc0(graph, name, v)
  virtual void Release(uint32_t handle, float scale) = 0;        // 0x28cadb0(graph, handle, scale, 0)
  virtual float LayerRate() = 0;                                 // 0x28cc700(graph, 0)
  virtual float LayerPhase() = 0;                                // 0x28cc7a0(graph, 0)
  virtual void SetPhase(uint8_t* entity, float phase) = 0;       // 0x3bc7c0(entity, phase)
  virtual uint8_t* CurrentOf(uint32_t cls) = 0;                  // 0x28cc1a0(graph, cls)
  virtual uint32_t Tag(uint32_t key) = 0;                        // 0x28cc260(graph, key)
  virtual uint32_t Playing() = 0;                                // Handle_Get 0x28d2480(graph + 0x70): the main driver's handle
  virtual const uint8_t* Config() = 0;                           // HeroGadgetConfig (+0x90 CustomPerchBlendOutScale, +0xa4 AimDefaultAnimName's hash, +0xb0 the count of AimAnimNames)
  virtual const uint8_t* AimAnim(uint32_t i) = 0;                // 0x1f29920(config + 0x78, i): +0x14 MainDriverName, +0x24 AimDriverName, +0x28 MatchTime
  virtual bool ActorFlag(uint32_t mask) = 0;                     // the actor's component 0xb1f1e20: vf12 (+0x60)(mask)
  virtual uint32_t Probe(uint32_t cls) = 0;                      // 0x28ce180(graph, &h, cls, 1)
  virtual uint32_t Ready(uint8_t* entity) = 0;                   // 0x28d7b40(entity, 0)
  virtual void ProbeFree(uint32_t handle) = 0;                   // 0x28cc150(graph, handle)
  virtual void EntityFlag(uint8_t* entity, uint32_t name, bool on) = 0;       // 0x28db0d0(entity, name, on)
  virtual void EntityPin(uint8_t* entity, uint32_t name) = 0;                 // 0x28daca0(entity, name, 1)
  virtual bool EntityInt(uint8_t* entity, uint32_t name, int32_t* v) = 0;     // 0x28d8bf0(entity, &v, name)
  virtual bool EntityBound(uint8_t* entity, uint32_t name) = 0;               // 0x28d8c50(entity, name)
  virtual void EntitySetInt(uint8_t* entity, int32_t v, uint32_t name) = 0;   // 0x28dafe0(entity, v, name)
  virtual void EntitySetFloat(uint8_t* entity, uint32_t name, float v) = 0;   // 0x28db050(entity, name, v)
  virtual void GraphFloat(uint32_t name, float* v) = 0;          // 0x28d2a10(graph + 0x70, &v, name, 1)
  // ---- OnExit
  virtual void BaseExit() = 0;                                   // 0x3674a80(state)
  virtual uint8_t* Weapon(uint32_t handle) = 0;                  // 0x3747290(manager, handle)
  virtual void WeaponExit(uint8_t* w) = 0;                       // 0x185a6f0(w)
  virtual bool HandWeaponFlag() = 0;                             // 0x185abc0 of 0x115bac0(manager, 0)'s weapon, false without one
};
// 0x146f1c0(state, graph): the fire animation +0x138 requested (its handle to +0x114); +0x184 the time of its AllowEarlyTransitionEvent, 1e30 without.
void FiringFireAnim(uint8_t* s, FiringAnimEnv& env);
// 0x146f0e0(state, graph): the same for the additive animation +0x13c (+0x118, +0x188).
void FiringAdditiveAnim(uint8_t* s, FiringAnimEnv& env);
// 0x146f340(state, entity): the new animation keeps its Direction and the tags kElevation, kSpeed, kAwareness, kCombatLocation, kIndex and kGadgetAimLayer.
void FiringEntityPrepare(uint8_t* entity, FiringAnimEnv& env);
// 0x1470e70(state, entity): with the manager's +0x8f1 bit 3 the animation takes the main driver's Mirror, and a mirrored one the other side's Aim_Horizontal.
void FiringMirror(const WeaponManager& m, uint8_t* entity, FiringAnimEnv& env);
// 0x14702a0(state, dt), the batch's second call: in stance 3 the aim driver (the base animation +0x12c: the AimAnimNames entry of the main driver's class, else
// AimDefaultAnimName) is kept requested (+0x11c, the manager's +0x864), outside it released; its rate follows layer 0's. `debug`: the three bytes at 0xb263aa1.
void FiringBaseAnim(uint8_t* s, WeaponManager& m, const uint8_t* debug, FiringAnimEnv& env);
// 0x1470990(state, dt), the batch's third call: from the fire time on the fire animation's rate plays its rest in PostFireDuration; the animations are released at
// their AllowEarlyTransitionEvent; the aim driver's weight +0x158 moves to 1 over the fire time (to 0 after the pitch hold) and goes to the graph.
void FiringWeights(uint8_t* s, const WeaponManager& m, float dt, FiringAnimEnv& env);
// OnExit 0x146ea70(state, the next state's class): the hand's weight and the aim weight go back to the manager (0x115ca50, 0x115caa0); `again` (the next state is
// HeroWeaponStateFiring 0xb2639b0) keeps the animations, else they are released.
void FiringExit(uint8_t* s, WeaponManager& m, bool again, FiringAnimEnv& env);

// HeroWeaponStateFiringLocal's words from +0x128: the weapon's handle, +0x12c the slot's key, +0x130 the poll's words, +0x140 the request's trigger, +0x144 its kind,
// +0x148 (the release was handled), +0x149 (the state re-entered itself).
#pragma pack(push, 1)
struct FiringLocal {
  uint32_t handle;
  uint32_t key;
  PollWords words;
  uint32_t pad13c;
  uint32_t trigger;
  uint32_t kind;
  uint8_t released;
  uint8_t reentered;
};
#pragma pack(pop)
struct FiringCheckEnv {
  virtual ~FiringCheckEnv() = default;
  virtual uint8_t* Weapon(uint32_t handle) = 0;        // 0x3747290(manager, handle)
  virtual bool RequestIdleReady(uint8_t flags) = 0;    // the manager's vf58 (+0x1d0)(HeroWeaponStateIdleReady 0xb263bb0, a request of 0x1471f10 with +0x26 |= flags)
  virtual bool ManagerCanFire() = 0;                   // its vf33 (+0x108)
  virtual int32_t SlotOf(uint32_t handle) = 0;         // 0x3746dc0(manager, handle), -1 without
  virtual void WeaponVf25(uint8_t* w, uint32_t trigger) = 0;   // +0xc8
  virtual void WeaponVf26(uint8_t* w, uint32_t trigger) = 0;   // +0xd0
  virtual void Fire() = 0;                             // 0x146f3d0(the state)
  virtual bool FiringRequest() = 0;                    // 0x146e350(driver) (WeaponFiringRequest)
  // 0x146e150
  virtual bool HeroStateIsA() = 0;                     // [[cache + 0xb8]]'s 0x11377b0 exists and is of the class 0xb2503d0
  virtual const uint8_t* SlotObject(int32_t slot) = 0; // 0x3747230(manager, slot): +8 a word, +0xc a dword (the key)
  virtual bool ManagerVf32() = 0;                      // +0x100
  virtual bool ManagerVf54() = 0;                      // +0x1b0 (manager, 0)
  virtual bool ManagerVf35() = 0;                      // +0x118
};
// 0x146e150(driver): asks for HeroWeaponStateIdleReady when the hero's state is of the class 0xb2503d0 with the manager's +0x934 bit 2, or when the slot's weapon
// changed (its key against the driver's).
bool WeaponIdleReadyRequest(const FiringLocal& d, const WeaponManager& m, FiringCheckEnv& env);
// CheckTransitions 0x1471710(driver): true when it requested a state (HeroWeaponStateFiring again, through 0x146e350, or HeroWeaponStateIdleReady).
bool FiringCheck(FiringLocal& d, const uint8_t* s, const WeaponManager& m, FiringCheckEnv& env);

}  // namespace msm2::weapon

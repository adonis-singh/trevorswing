// MSM2's attack warnings: the HeroDodgeManager attack queue and records (docs/re/spider-sense.md).
// Bots post their attacks to the hero's HeroDodgeManager (RegisterAttack 0x108fe30 and the queue ops 0x108fb90 /
// 0x108fbf0, 32 queue slots of 0x84 bytes at +0xa5c, count +0x1adc); the manager's batch drains the queue
// (0x1089ba0) into up to 16 attack records of 0xa0 bytes at +0x58 (count +0xa58), AddAttack 0x10846b0.
// Record fields (offsets in the record; the manager offset is +0x58 + 0xa0 i more):
//   +0x00 serial (global 0x99e7734), +0x04 kind (desc +0x20: 0 melee .. 2 impact), +0x08 attacker handle,
//   +0x0c hit handle (desc +0x48, else the attacker), +0x10 / +0x14 linked attackers (1087e20), +0x18 ranged warning
//   handle, +0x1c desc +0x44, +0x20 DodgeableAttackModifier handle, +0x24 AnimController handle, +0x28 the hit react
//   reference (desc flag 0x20), +0x30 random reaction ref (0x108c9c0), +0x38 category (1 plain, 2 another state, 3
//   BotStatePounce), +0x3c desc +0x1c, +0x40 / +0x48 doubles: activation time, end time (op 1), +0x50 impact time
//   (now + desc +0x5c, -1 for none), +0x58 manager +0x1d58, +0x60 settings +0x358 or desc +0x34, +0x64 desc +0x2c,
//   +0x68 desc +0x30, +0x6c time scale (dodge time / desc +0x54 clamped to [0.2, 1]), +0x70 dodge time (0x108f340),
//   +0x74 perfect scale, +0x78 desc +0x3c, +0x7c desc +0x40, +0x80 -1, +0x84 frame, +0x88 desc flags, +0x8c state
//   flags, +0x94 desc +0x28, +0x98 desc +0x24, +0x9c / +0x9d counters, +0x9e bit 0.
#pragma once
#include <cstdint>
#include <span>
#include "msm2/dodge_manager.h"

namespace msm2::state {

// The 0x7c-byte attack description a bot fills (0x108e640 default, 0x108f6a0 fill, 0x108f160 finalize).
struct AttackDesc {
  uint8_t b[0x7c];
};

// 0x108e640.
void AttackDescDefault(AttackDesc& d);

// The arguments of a message post: 0x2a3eea0 (13 arguments, two floats) and 0x2a3eba0 (12, one float).
struct ThreatMessage {
  uint32_t hash, target, payload, count;
  uint8_t b5;
  uint64_t p6;
  uint32_t w7;
  uint8_t b8;
  float f9, f10;
  uint64_t p11, p12;
  bool twelve;  // 0x2a3eba0 (no f10)
  bool nullPayload = false;  // the payload pointer is null (payload unused)
};

// The engine calls of the attack functions, one per native callee.
struct ThreatEnv {
  virtual ~ThreatEnv() = default;
  // 0x28a8970: the actor of a handle (nonzero = exists); a token the env resolves in the calls below.
  virtual uint64_t FindActor(uint32_t handle) = 0;
  // An actor's handle ((+8 & 0x7ff) << 20 | +0xc & 0xfffff).
  virtual uint32_t ActorHandle(uint64_t actor) = 0;
  // 0x29bd860 / 0x29bea20 on actor +0x80 / +0x58 by +0x88: a component of class `classInfo` (rva), 0 none.
  virtual uint64_t FindComponent(uint64_t actor, uint32_t classInfo) = 0;
  // 0x29becd0 (the same lookup's other list form, StaticStateMachine 0xc247f40 in AddAttack).
  virtual uint64_t FindComponentB(uint64_t actor, uint32_t classInfo) = 0;
  // Component +0x1c (its handle).
  virtual uint32_t ComponentHandle(uint64_t component) = 0;
  // 0x3ef070 (DodgeableAttackModifier? 0xad6ec60 component): the 8-byte reference at the result.
  virtual uint64_t HitReactReference(uint64_t component) = 0;
  // DodgeableShot 0xb6c9cc0 component +0x7c.
  virtual uint64_t ShotReference(uint64_t component) = 0;
  // 0x28a42c0(actor, SpiderSenseAudioFocusTracker 0xae8b270, prius{vtable 0x3f0510, +0x10 = 1}).
  virtual void CreateAudioFocusTracker(uint64_t actor) = 0;
  // 0x3675a90(state machine, 0x487c50() BotStatePounce / 0x48c420(), 0): the actor is in that state.
  virtual bool InState(uint64_t stateMachine, bool pounce) = 0;
  // 0x107ddc0(cache +0x80) +0x358.
  virtual float Settings358() = 0;
  // 0x29ba730(manager): the hero actor's id.
  virtual uint32_t HeroId() = 0;
  // 0x69d960(handle, dt since manager +0x1d10, hero id): the attacker's attacks are immune now.
  virtual bool AttackImmune(uint32_t handle, float dt, uint32_t heroId) = 0;
  // 0x2a3eea0 / 0x2a3eba0: posts a message; returns its bytes (the caller sets fields at +0x138.. and bits at +8 /
  // +0x18).
  virtual uint8_t* Post(const ThreatMessage& m) = 0;
  // 0x10f4b90(manager +0x48 -> +0x198 spider sense, handle) when the spider sense component exists.
  virtual bool HasSpiderSense() = 0;
  virtual void SpiderSenseRelease(uint32_t handle) = 0;
  // 0x29bd730(record +0x18): releases the ranged warning effect handle.
  virtual void ReleaseHandle(uint32_t handle) = 0;
  // 0xf6c7e0(actor, 0xc0): clears the attacker's WAMTarget bits 0xc0.
  virtual void ClearTargetBits(uint64_t actor, uint32_t bits) = 0;
  // 0x29bd7b0(manager +0x50) then 0x341f150(it, handle): drops a handle from the hero's damage filter.
  virtual void DropDamageFilter(uint32_t handle) = 0;
  // The serial counter global 0x99e7734: read, then incremented.
  virtual uint32_t NextSerial() = 0;
  // Game time 0xc10e6e0.
  virtual double Now() = 0;
  // The debug global 0xb220427 (nonzero: op 3 does not mark impacts; 0 in the shipped game).
  virtual bool ImpactBlocked() = 0;
};

// The difficulty and screen queries of the descriptor's window times.
struct ThreatTimeEnv {
  virtual ~ThreatTimeEnv() = default;
  virtual uint64_t FindActor(uint32_t handle) = 0;  // 0x28a8970
  virtual bool OnScreen(uint64_t attacker, uint64_t target) = 0;  // 0x3f9890
  virtual bool NearScreenEdge(uint64_t target, float x, float y) = 0;  // 0x3f9e90(target, 0.5, 0.5)
  virtual uint64_t FindHandleObject(uint32_t handle) = 0;  // 0x29bd7b0
  virtual int32_t HandleObject58(uint64_t object) = 0;    // +0x58 of it
  // 0x1086c20 (inline in 0x1087420): 0 when 0x3603cd0(0xb6c9270, &0x69) overrides, else 0xbea9f0(0x99bd190).
  virtual uint32_t DifficultyIndex() = 0;
  // The asset reference at desc +0x4c (8 bytes, top bit set = an asset): 0x3093c20 on 0x9f0c528 and the entry's
  // type-4 object (+0x30) when its vf1 matches 0x9bfcfd0 +8 or its vf8 accepts; 0 otherwise.
  virtual uint64_t AssetObject(uint64_t reference) = 0;
  struct Lookup {
    float time, scale;
    bool has;
  };
  // 0xbeac40(0x99bd190, &out, base, category, attacker, &context{n ids (0..1) at +0, the ids, +0x14 index,
  // +0x18 asset}).
  virtual Lookup Difficulty(float base, uint32_t category, uint64_t attacker, uint32_t n, const int32_t* ids,
                            uint32_t index, uint64_t asset) = 0;
  // 0x1086b00 (inline in 0x1087420): 0xf06f50(0x99c9160) -> +0x168 -> +0x48 -> +0x80 -> 0x107db10, + 0x30: the
  // hero's HeroDodgeConfig DefaultWindows (null without a hero). Dodge times +8 / +0xc (melee on / off screen),
  // +0x10 / +0x14 (ranged), perfect windows +0x18 / +0x1c (melee / ranged).
  virtual const float* DefaultWindows() = 0;
};

// 0x108ed90: the dodge time (when the spider sense comes on) of a description.
float AttackDescDodgeTime(const AttackDesc& d, ThreatTimeEnv& env);
// 0x1087420(attacker, ranged, base, scaled, asset reference, out scale): the perfect window.
float AttackPerfectTime(uint64_t attacker, bool ranged, float base, bool scaled, uint64_t asset, float* scale,
                        ThreatTimeEnv& env);
// 0x108f160: fills +0x60 (dodge time), +0x70 / +0x74 (perfect window and scale), +0x5c from +0x60 when unset, +0x24
// from the attacker's 0xad790a0 component +0x120 (flag 8 and +0x24 zero), and sets +0x78 bit 1.
struct ThreatFinalizeEnv : ThreatTimeEnv {
  virtual uint64_t FindComponent(uint64_t actor, uint32_t classInfo) = 0;  // 0xad790a0
  virtual uint32_t Component120(uint64_t component) = 0;
};
void AttackDescFinalize(AttackDesc& d, ThreatFinalizeEnv& env);
// 0x108f340 / 0x108f320: the finalized perfect window (and scale) / dodge time, recomputed unless `cached` (and +0x78
// bit 1).
float AttackDescPerfect(const AttackDesc& d, bool recompute, float* scale, ThreatTimeEnv& env);
float AttackDescDodge(const AttackDesc& d, bool recompute, ThreatTimeEnv& env);

// 0x108fe30 (after the attacker / hero / manager lookups): queue op 0 (add) for `attacker`; a full queue (32) drops
// it (count clamped to 32).
void ThreatQueueAdd(DodgeManager& m, uint32_t attacker, const AttackDesc& d);
// 0x108fb90 (op 1: the attack ended) and 0x108fbf0 (op 3: the attack hit now).
void ThreatQueueOp(DodgeManager& m, uint32_t attacker, uint32_t op);

// 0x1089ba0: drains the queue into the records.
void ThreatDrain(DodgeManager& m, ThreatEnv& env, ThreatFinalizeEnv& time);
// 0x10846b0(manager, attacker actor, desc): adds or refreshes a record (the desc is finalized first).
void ThreatAdd(DodgeManager& m, uint64_t attacker, AttackDesc& d, ThreatEnv& env, ThreatFinalizeEnv& time);
// 0x1084570: the record's activation (messages, +0x8c bit 3 on, bit 4 off).
void ThreatActivate(DodgeManager& m, size_t rec, ThreatEnv& env);
// 0x10859b0: the record's clear.
void ThreatClear(DodgeManager& m, size_t rec, ThreatEnv& env);
// 0x108a780: the "attack registered" message's withdrawal (+0x8c bit 12).
void ThreatWithdraw(DodgeManager& m, size_t rec, ThreatEnv& env);

}  // namespace msm2::state

namespace msm2::state {

// The calls of the attack window update 0x108b1f0 beyond ThreatEnv's.
struct ThreatWindowEnv : ThreatEnv {
  virtual uint32_t Frame() = 0;          // global 0xc10e6f4
  virtual uint64_t Tracker() = 0;        // cache +0x138
  virtual const uint8_t* Config() = 0;   // 0x107db10(cache +0x80): HeroDodgeConfig
  virtual Vec3 HeroPosition() = 0;       // 0x29ba760(manager)
  virtual float ActorTimeStep() = 0;     // 0x28a5370(actor)
  virtual uint32_t DifficultyIndex() = 0;  // 0x3603cd0 / 0xbea9f0 (0x1086c20's)
  virtual void PickReaction(uint32_t index) = 0;  // 0x108c9c0(manager, index)
  virtual uint64_t FindHandleObject(uint32_t handle) = 0;  // 0x29bd7b0
  virtual uint32_t HandleGet(uint64_t object) = 0;  // Handle_Get 0x28d2480(object +0x70, &out, 0)
  virtual uint64_t EntityLookup(uint32_t handle) = 0;  // 0x28b6720(0xba9da60, handle)
  virtual float ActorValue(uint64_t actor, uint64_t entity, uint32_t hash) = 0;  // 0x3257870
  virtual float LayerTime(uint64_t object) = 0;  // 0x28cc750(object, 0)
  virtual Vec3 AttackerPosition(uint64_t actor) = 0;  // 0x378800(actor)
  virtual int32_t DebugMode() = 0;       // global 0xb220430
  virtual bool DebugNoPenalty() = 0;     // global 0xb220423
  virtual float ParryPenalty(const uint8_t* config, uint32_t index) = 0;  // 0x1f1d300(config +0x11a0, index) +8
  virtual void SlowMoHint(size_t rec) = 0;  // 0x108ac60(manager, record)
  virtual void SetTargetBits(uint64_t actor, uint32_t bits) = 0;  // 0xf6c690
  virtual void TrackAttacker(uint64_t tracker, uint64_t actor) = 0;  // 0x10e1450
  virtual uint64_t SpiderSense() = 0;    // cache +0x198
  virtual void ImminentOn(uint64_t sense) = 0;   // 0x10f5110
  virtual void ImminentOff(uint64_t sense) = 0;  // 0x10f4c10
  // 0x10f53e0 (inline store): sense +0x3a8 = time to the nearest perfect window, +0x3ac = in one.
  virtual void SenseWindow(uint64_t sense, uint8_t inWindow, float lead) = 0;
};
// 0x108b1f0(manager, force): the attack windows of every record (dodge, perfect, parry, impact), the summary flags
// +0x1d96..+0x1d98, the attacker and summary messages, the records' removal.
void ThreatWindows(DodgeManager& m, bool force, ThreatWindowEnv& env);

}  // namespace msm2::state

namespace msm2::state {

// The calls of the spider sense pass 0x108ceb0 beyond ThreatWindowEnv's.
struct ThreatSenseEnv : ThreatWindowEnv {
  virtual bool HeroIsLocal() = 0;          // 0x28a5b60(actor)
  virtual uint64_t Camera() = 0;           // 0x2c9faa0(-2)
  virtual bool HeroHasComponent() = 0;     // the hero's 0xb8786c0 component
  virtual bool WebStateBusy() = 0;         // 0x1137b90(cache +0xb8) vf14(10)
  virtual uint32_t ZipFrame() = 0;         // cache +0xb8 -> +0xb64 (frame of the last web zip?)
  virtual uint32_t Frame708() = 0;         // global 0xc10e708
  virtual const float* ActorTransform(uint64_t actor) = 0;  // [actor] (null: none)
  virtual bool SphereVisible(uint64_t camera, const float* sphere, float margin) = 0;  // 0x2c6e280
  virtual bool RangedWarnings() = 0;       // global 0x99e772a
  virtual bool SenseNeedsUnparryable() = 0;  // global 0x99e7728
  virtual bool SenseDisabled() = 0;        // global 0xb220421
  virtual void SenseAdd(uint64_t sense, uint32_t handle) = 0;      // 0x10f50a0
  virtual void SenseRelease(uint64_t sense, uint32_t handle) = 0;  // 0x10f4b90
  // 0x29bd7b0(record +0x1c) / 0xa24a30(attacker, 0), 0xa24b30 +0x82 (SpiderSenseUsesWeaponActor), 0xab9c90 and
  // 0x28a42c0(SpiderSenseRangedWarning 0xae8b670): the ranged warning effect on the attacker (or its weapon actor);
  // returns its handle.
  virtual uint32_t CreateRangedWarning(uint64_t attacker, uint32_t weapon, float leadTime, float perfect,
                                       uint32_t warningId) = 0;
  virtual void HitReactNotify(uint64_t component) = 0;  // 0x3efba0 (attacker's 0xad6ec60 component)
  virtual void AttackerReact(size_t rec) = 0;           // 0x1085010(manager, record)
  virtual void TimeScaleClear() = 0;                    // 0x2db0240(0x9f97420, 3, 0)
  virtual void TimeScaleSet(float scale, float time) = 0;  // 0x2db0240(.., 3, 1) and 0x2db0190(.., 3, scale, time, 0, 0)
};
// 0x108a650: the "attack registered" message to the attacker (+0x8c bit 12).
void ThreatRegisterMessage(DodgeManager& m, size_t rec, ThreatEnv& env);
// 0x108ceb0 (and the same block inline at the end of 0x108dde0): per record, whether the attack counts for the spider
// sense (record +0x8c bit 25, HeroSpiderSenseManager +0x38c), the ranged warning effect (bit 19), the registered
// message (bit 12); the dodge time scale.
void ThreatSense(DodgeManager& m, ThreatSenseEnv& env);

}  // namespace msm2::state

namespace msm2::state {

// The hero's damage filter (manager +0x1ae0, 32 entries of 0x10: record serial (0 = detached), attacker handle,
// flags (0x8000 dodge immunity, 0x10000 beat to the punch, 0x4018000 kept while the record lives), time left; count
// +0x1ce0): the Health component ignores the listed attackers' damage (0x341efb0 adds a handle, 0x341f150 removes it).
struct ThreatImmunityEnv {
  virtual ~ThreatImmunityEnv() = default;
  virtual void AddFilter(uint32_t handle) = 0;     // 0x29bd7b0(manager +0x50), 0x341efb0
  virtual void DropFilter(uint32_t handle) = 0;    // 0x29bd7b0(manager +0x50), 0x341f150
  virtual void FilterObject() = 0;                 // 0x108cb90's one 0x29bd7b0(manager +0x50) before its drops
};
// 0x1085220(manager, record, bits): the record's entry loses `bits` (removed when none are left); the record takes
// `bits` and the attacker is added to the filter.
void ThreatImmune(DodgeManager& m, size_t rec, uint32_t bits, ThreatImmunityEnv& env);
// 0x108a2b0(manager, record, bits, time, mode, detach): a timed entry for an attacker whose record has `bits` (mode 0
// keeps the longer time, 1 the old one, else the new).
void ThreatTimedImmune(DodgeManager& m, size_t rec, uint32_t bits, float time, int32_t mode, bool detach,
                       ThreatImmunityEnv& env);
// 0x108cb90(manager, dt): the filter's countdown; expired entries clear their record's bits and leave the filter
// unless another entry or a living record (0x4018000) keeps the attacker.
void ThreatImmunityTick(DodgeManager& m, float dt, ThreatImmunityEnv& env);

// The calls of the dodge reaction 0x1088650 and the beat-to-the-punch pass 0x108c620.
struct ThreatDodgeEnv : ThreatImmunityEnv {
  virtual uint64_t FindActor(uint32_t handle) = 0;             // 0x28a8970
  virtual uint64_t FindHandleObject(uint32_t handle) = 0;      // 0x29bd7b0
  virtual bool ModifierAllows(uint64_t object, uint32_t dodgeType) = 0;  // 0xa91100 (DodgeableAttackModifier)
  virtual const float* ActorMatrix(uint64_t actor) = 0;        // [actor]
  virtual bool HeroHasThreatSensor() = 0;                      // the hero's HeroThreatSensor 0xb1f3850 component
  virtual uint32_t DifficultyIndex() = 0;                      // 0x1086c20
  virtual uint32_t HeroId() = 0;                               // 0x29ba730
  virtual uint8_t* Post(const ThreatMessage& m) = 0;           // 0x2a3eea0
  virtual void SendTo(DodgeReactionEvent& event, uint32_t handle) = 0;  // 0x29ba890(manager, event, handle)
  // 0x108c620's first block: the hero's melee move on a target lands first ([cache +0x178] +0x118 and +0x6c, the
  // move component 0xae905c0, its time 0x28cc750 against +0x1150 ? +0x1078 : +0x1178, 0xfb9dc0 / 0x3b68e0);
  // `target` from 0x10b71f0, `move` = [cache +0x178] +0x118.
  virtual bool BeatToThePunch(uint32_t& target, int32_t& move) = 0;
  virtual uint64_t FindComponent(uint64_t actor, uint32_t classInfo) = 0;  // the attacker's HitReactGame 0xadf08f0
  virtual void PacketBegin(int32_t move) = 0;   // 0x39ef460 and 0xfb8d00([cache +0x1f0], move, 2, &packet, 0)
  virtual bool Interrupts(uint64_t component) = 0;  // 0x69a3d0(component, 0, 0, &packet, 0)
  // The DamagePacket's construction 0x39ec800 (stage 0), 0x39eed40 after a begin (1), destruction 0x39ec9b0 (2).
  virtual void PacketScope(int stage) = 0;
};
// 0x10883f0(manager, record, dir): the dodge direction against the attack's DodgeLeft/Right/Away/Toward (desc flags
// 0x8000 / 0x10000 / 0x20000 / 0x40000) in the attacker's frame.
bool ThreatDodgeDirection(DodgeManager& m, size_t rec, const Vec3& dir, ThreatDodgeEnv& env);
// 0x1088650(manager, config, event, index, out): the active dodge (+0x1d30) against record `index`: 0 not this
// attack, 1 dodged, 2 accurate, 3 perfect; the dodged message to the hero, the record's immunity.
uint32_t ThreatReact(DodgeManager& m, const uint8_t* config, DodgeReactionEvent& event, uint32_t index,
                     DodgeStartDecision* out, ThreatDodgeEnv& env);
// 0x108c620: beat to the punch (records hit first by the hero's melee move take immunity 0x10000) and the 0x10000
// entries' refresh.
void ThreatBeatPass(DodgeManager& m, ThreatDodgeEnv& env);

}  // namespace msm2::state

namespace msm2::state {

// 0x108a410(manager, target, bits, time): Start's counter immunity: every record of `target` (its attacker, or its
// hit handle when record +0x9e bit 1) that has `bits` gets a filter entry of at least `time`.
void ThreatDamageImmunity(DodgeManager& m, uint32_t target, uint32_t bits, float time, ThreatImmunityEnv& env);
// 0x108a5f0 (HeroStateHitReact OnEnter): +0x1d98 bit 5 and +0x1d58 cleared, each record's +0x58, +0x9c and +0x8c
// bit 21.
void ThreatHitReset(DodgeManager& m);
// 0x1087740(manager, handle): the record of an attacker (its offset), 0 none.
size_t ThreatRecordOf(const DodgeManager& m, uint32_t handle);

// 0x108a940(manager, chase): the dodge's time scale (+0x1d98 bit 4): time scale key 10 on (0x2db0240(0x9f97420, 10,
// 1)), the HeroDodgeConfig TimeScaleBasePrius reference by the dodge (Accurate / Perfect +0xe0 / +0xf0, their Chase
// versions +0x100 / +0x110; a HeroDodgeGround entry's DodgeTimeScale +0x68 when its OverrideTimeScaleValues +0x60),
// applied (0x2daf1b0) when its TimeScale (+0x40) is below 1.
struct ThreatTimeScaleEnv {
  virtual ~ThreatTimeScaleEnv() = default;
  virtual void Enable() = 0;                     // 0x2db0240(0x9f97420, 10, 1)
  virtual const uint8_t* Config() = 0;           // 0x107db10(cache +0x80) (called twice)
  // The TimeScaleBasePrius a reference at config +off points to (null: none) and the reference's name hash (+8 -> +0xc,
  // 0 without a name).
  virtual const uint8_t* Prius(size_t off) = 0;
  virtual uint32_t NameHash(size_t off) = 0;
  virtual void Apply(const uint8_t* prius, uint32_t name) = 0;  // 0x29bfbe0(0xbae4948, name), 0x29ba730, 0x2daf1b0
};
void ThreatRecoveryTimeScale(DodgeManager& m, bool chase, ThreatTimeScaleEnv& env);

}  // namespace msm2::state

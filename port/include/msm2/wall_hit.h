// BehaviorBotReactGraph's wall-hit check 0x4b2810(behavior, checkEntity): what a reacting bot does about the wall its collision finder reports, the web-to-wall stick
// among it (docs/log/claude-rangedtarget.md "ninth round"). From the disassembly; the behavior's bytes are read in place, every callee is a WallHitEnv virtual.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::botstate {

// The behavior's fields the check reads (offsets in the BehaviorBotReactGraph object): +0x34 u8 the reaction's kind (0xc and 0x1f let the finder take webbed bots),
// +0x48 the bot's actor handle, +0x64 the collision finder's component handle, +0x70 the WAMTarget's handle, +0x328 u32 (0x18 allows the stick without the config's
// CanStickToWalls), +0x3b0 / +0x3b1 / +0x3b2 u8: the reaction's wall hit types (light, heavy, light's AllowWallStick; reflect: WallHitReactionTypeLight / Heavy),
// +0x3b4 f32 the wall reaction's delay left (must be <= 0), +0x3b8 f32 its duration left (must not be 0), +0x498 bit 0 (the bot counts as webbed).
struct WallHitEnv {
  virtual ~WallHitEnv() = default;
  virtual const uint8_t* ComponentFromHandle(uint32_t handle) = 0;        // 0x29bd7b0: the finder (returned as an id) or the WAMTarget (+0x108 | +0x10c bit 0 read)
  // 0x69ade0(0x4b0400(behavior)): the bot's BotConfigHitReactGame: +0x88 CanStickToWalls, +0x89 CanCarHoodFlip, +0x8c MinHighChestAboveGround, +0x90 MinLowChestAboveGround.
  virtual const uint8_t* HitReactConfig() = 0;
  virtual uint64_t ActorFromHandle(uint32_t handle) = 0;                  // 0x28a8970
  virtual uint64_t FindComponent(uint64_t actor, uint32_t classInfo) = 0; // 0x29bea20 / 0x29bd860, 0 without
  virtual bool WebbedActive(uint64_t component) = 0;                      // 0x16c2970 of the bot's component 0xb87a000
  // 0x62c030(finder, mask, webbedKind, minHighChest, minLowChest): the finder's collision feature for the kinds of `mask` (0xe1 with the stick's kinds, 0x1f the heavy
  // reaction's, 0xf the light one's; without CanCarHoodFlip not 0x18), null without one. The record: +0x24 the entity's handle, +0x34 its kind.
  virtual const uint8_t* FinderFeature(const uint8_t* finder, uint32_t mask, bool webbedKind, float minHighChest, float minLowChest) = 0;
  virtual const uint8_t* ComponentData(uint64_t component) = 0;           // the component's bytes (0xae988a0: +0x48)
  virtual bool WallStick(const uint8_t* feature) = 0;                     // 0x4bd5f0(behavior, feature): the BotStateWallStuck request (kinds 5, 6, 7)
  virtual bool WallKind4(const uint8_t* feature) = 0;                     // behavior vf 0xc0
  virtual bool WallHeavy(const uint8_t* feature) = 0;                     // behavior vf 0xc8 (kinds 0 .. 4 of a heavy reaction)
  virtual bool WallLight(const uint8_t* feature) = 0;                     // 0x4bd3f0 (kinds 0 .. 3 of a light reaction)
};

// 0x4b2810: true when a wall reaction was started.
bool WallHitCheck(const uint8_t* behavior, bool checkEntity, WallHitEnv& env);

// ---- the wall stick's request
// What 0x4bd5f0 asks of the rest of the game, one virtual per callee.
struct WallStickEnv {
  virtual ~WallStickEnv() = default;
  // 0x28a8970(behavior + 0x48): the bot's actor. +0 its object (null without): +0x10 the up row, +0x20 the forward row, +0x74 / +0x78 their scales.
  virtual const uint8_t* BotActor() = 0;
  // The actor's component of a class (0x29bd860(actor + 0x80) when the u16 at actor +0x88 is not 0, else 0x29bea20(actor + 0x58)), null without. Asked for
  // StatusEffectTrackerWebbed 0xb87d740 (+0x48 its effect's handle, +0x43a u8) and for the webbed status component 0xb87a000.
  virtual const uint8_t* FindComponent(const uint8_t* actor, uint32_t classRva) = 0;
  virtual void TrackerEffectStuck(const uint8_t* tracker) = 0;            // 0x16e7b70: the tracker's effect (handle +0x48) gets 0x16c6f70 unless its +0x8b
  virtual void InitBase(uint8_t* request) = 0;                             // TransitionData_InitBase 0x3674cd0 (the request's constructor 0x895ea0)
  virtual void HandleInit(uint8_t* handle) = 0;                            // 0x34d2b30(request + 0x24)
  virtual const uint8_t* StateClass() = 0;                                 // 0x3f65f0(): BotStateWallStuck's class record, +0xc the id the request starts with
  virtual const uint8_t* EntityActor(const uint8_t* handle) = 0;           // 0x28a8970(feature + 0x24): the wall's entity, null for the static world
  virtual void HandleFromEntity(uint8_t* handle, const uint8_t* actor) = 0;  // EntityHandle_FromEntity 0x34d2ea0
  virtual bool HandleSet(const uint8_t* handle) = 0;                       // 0x34d2c40: the 64-bit handle names an entity
  virtual const uint8_t* MovingSurface(const uint8_t* actor) = 0;          // 0x3535590, null without
  virtual Vec3 CarryDir(const uint8_t* surface, const Vec3& point, const Vec3& dir) = 0;  // the surface's vf11 (+0x58)(out, &point, &dir, -1)
  virtual Vec3 CarryPoint(const uint8_t* surface, const Vec3& point) = 0;  // its vf10 (+0x50)(out, &point, -1)
  virtual bool Parameter(uint8_t* out, const uint8_t* params) = 0;         // 0x3426610(out, 1, behavior + 0x88, 0x73874e82): the reaction's one-byte parameter
  virtual const uint8_t* ComponentFromHandle(const uint8_t* handle) = 0;   // 0x29bd7b0 of behavior +0x6c and +0x68 (+0x168 bit 2 read)
  virtual bool Component6cTest(const uint8_t* component) = 0;              // 0x606700 of the +0x6c component
  virtual void MarkActor(const uint8_t* actor, uint32_t two, uint32_t zero) = 0;  // 0x9fa520(bot actor, 2, 0)
  virtual bool SerialUpdate() = 0;                                         // 0x30838d0
  virtual bool DeferOpen() = 0;                                            // the byte 0xc1e3da0: the parallel update's state request queue takes requests
  // The queue's next entry (counter 0xc1e3d98 under a lock, capacity 0xc1e3d9c; over it nothing is kept): the request's `size` bytes into 0xc1e3d88[i] (0x100
  // each), 0x3277e50(0xc1e3d80 + 0x250 * i), the state class into 0xc1e3d90[i], the behavior into 0xc1e3d78[i].
  virtual void DeferState(const uint8_t* request, uint32_t size) = 0;
  virtual void RequestState(const uint8_t* cls, const uint8_t* request) = 0;  // 0x327c590(behavior, class, request)
  virtual void ReactionStarted(uint32_t a, uint32_t b, uint32_t c) = 0;    // 0x4b1ad0(behavior, 0x15, 0, 6)
};

// 0x4bd5f0(behavior, feature): BotStateWallStuck's request (msm2/wall_stuck.h: request +0x24 the wall's entity, +0x30 damager = behavior +0x320, +0x34 and +0x70
// the damage hash = behavior +0x254, +0x38 point, +0x44 normal, +0x50 up, +0x5c joint, +0x60 second joint, +0x64 kind, +0x68 the feature's +0x28, +0x6c the probe
// length 1.5 (the constructor's), +0x74 the patch's attach mode, +0x78 flags) from the finder's feature (+0 point, +0xc normal, +0x24 entity, +0x28, +0x30 joint,
// +0x34 kind), queued for the bot's state machine. The up vector is the bot's up (its forward for kinds 7 and 8) projected onto the wall plane, (0, 1, 0) when it
// is parallel to the normal within 1e-4 (0x4c1640). With an entity the three vectors go into its joint's space (its object's when the joint matrix is not
// orthonormal within 0.01, 0x3119160), carried by its moving surface first. Always true.
bool WallStickRequest(const uint8_t* behavior, const uint8_t* feature, WallStickEnv& env);

// ---- what sets the check up when a reaction starts
struct WallSetupEnv {
  virtual ~WallSetupEnv() = default;
  // The bot's BotConfigHitReactGame through its hit react component ([[behavior + 8] + 0xe8] + 0x1c -> 0x29bd7b0, a 0xadf08f0; 0x69ade0), null without: +0x70
  // CanWallFlop, +0xac ImpactWebDistToWallStuck, +0xb8 LightWallHitDetectionDistance.
  virtual const uint8_t* HitReactConfig() = 0;
  virtual uint32_t TypeHash(const uint8_t* type) = 0;                     // the wall type object's vf1: 0x241361a6 light, 0x3538470e heavy, 0x594f7d2d the base
  virtual const uint8_t* ComponentFromHandle(uint32_t handle) = 0;        // 0x29bd7b0(behavior + 0x70): +0x108 | +0x10c bit 0, the bot is webbed
  virtual bool EventWallStickDistance(const uint8_t* event, float* out) = 0;  // 0xbe0a00: the event's custom data 0xe4844dab
  // ---- 0x4aefe0's
  // 0x28a42c0(Actor(behavior + 0x48), ClassInfo 0xad99ab0, 0): the bot's WallHitTrajectoryCheck; its handle (+0x1c) goes to behavior +0x64.
  virtual const uint8_t* TrajectoryComponent() = 0;
  virtual const uint8_t* Capsule() = 0;                                   // [[[behavior + 8] + 0x98] + 0x48], null without: +0x70 the radius added to the distance
  virtual const uint8_t* BotObject() = 0;                                 // the bot actor's object, null without: +0x20 its forward, +0x78 its scale
  // The event's damager (the handle at event +0x138): false without its actor; else the bot's and the damager's positions (0x378800).
  virtual bool DamagerPosition(const uint8_t* event, Vec3* bot, Vec3* damager) = 0;
  virtual Vec3 HitDirection(const uint8_t* event) = 0;                    // 0x2ffe480(event + 0x1e8)
  virtual void SeedDistance(const Vec3& displacement) = 0;                // 0x62d420(component, displacement)
  virtual void SeedVelocity(const Vec3& velocity, float gravity) = 0;     // 0x62d880(component, velocity, gravity)
};

// 0x4aefe0(behavior, event, distance, direction, velocity, gravity): the trajectory check's seeds for a reaction. A distance above 0 seeds by distance along the given
// direction, else along the event's hit direction flattened (when it has one), else from the damager to the bot, else the bot's backward, over the distance plus the
// capsule's radius (0.4 without a capsule); a velocity or a gravity seeds by velocity.
void WallSeedForReaction(uint8_t* b, const uint8_t* event, float distance, const Vec3* direction, const Vec3* velocity, float gravity, WallSetupEnv& env);
// 0x4aecf0(behavior, event, type, fallback, direction, velocity, gravity): a reaction's wall type into the behavior's words (+0x3b0 .. +0x3c0) and the seed's distance.
// Light (WallHitReactionTypeLight: +0x28 AllowWallStick, +0x2c InitialCheckDistance, +0x30 Delay, +0x34 MaxDuration): the distance is InitialCheckDistance, or without
// one the config's ImpactWebDistToWallStuck raised to the event's WallStickDistance for a webbed bot whose type allows the stick, else LightWallHitDetectionDistance;
// the window +0x3b8 MaxDuration or 0.1. Heavy (+0x28 ImpactDamage, +0x2c ImpactHitPause, +0x30 InitialCheckDistance, +0x34 Delay, +0x38 MaxDuration): window -1
// without a MaxDuration. The base type takes the fallback once, without direction, velocity and gravity. Nothing without the config's CanWallFlop.
void WallTypeSetup(uint8_t* b, const uint8_t* event, const uint8_t* type, const uint8_t* fallback, const Vec3* direction, const Vec3* velocity, float gravity, WallSetupEnv& env);
// The head of the behavior's update 0x4a84d0(behavior, dt), before its switch on the reaction's kind: the wall check's delay +0x3b4 runs down first (a dt
// under 0 or not a number also only takes from it); once it is not above the dt it is 0 and the window +0x3b8, while above 0, loses the dt (0 when it is not above the dt).
void WallWindowStep(uint8_t* b, float dt);

// ---- the update of the reaction kinds 0 and 8 (the behavior's update 0x4a84d0 switches on +0x34 after the countdown above; kind 8 is a webbed bot's knock-back)
// What 0x4bfa40, the behavior's vf12 0x4a8e00 and 0x4bc740 / 0x4bc4b0 ask of the rest of the game, one virtual per callee, in the order they are asked.
struct ReactUpdateEnv {
  virtual ~ReactUpdateEnv() = default;
  virtual const uint8_t* HitReactState() = 0;   // 0x327c1c0(behavior, 0x3f59c0(), 0): the behavior's BotStateHitReactGame, null without
  // vf12's steps: each true ends the update.
  virtual bool PendingReaction() = 0;           // vf14 0x4a9030: the react graph manager's current result run by vf15 0x4a9080 (true: a reaction was started)
  virtual bool WallCheck() = 0;                 // 0x4b2810(behavior, 0): WallHitCheck
  virtual bool PlummetRescue() = 0;             // 0x4bd070 (reads system_PlummetRescuerConfig: a bot falling from a height)
  virtual bool Step4b2eb0(float minusOne) = 0;  // 0x4b2eb0(behavior, -1.0), only with the arguments' bit 2 (0x4bfa40 never sets it)
  virtual bool SecondResult() = 0;              // 0x4b6110: vf15 on the manager's result at +0xc48
  virtual bool Step4b2750() = 0;                // 0x4b2750 (the manager's +0x15c48 record, key 0xce972d0a)
  // vf17 0x4a9d10(behavior, -1.0, -1.0, time, direction), only with the arguments' bit 0 (the behavior's +0x3c8 above 0); direction null without bit 1
  virtual bool TimedStep(float a, float b, float time, const Vec3* direction) = 0;
  // 0x4bc740: the bot's hit react component ([[behavior + 8] + 0xe8] + 0x1c through 0x29bd7b0, a 0xadf08f0; MSM2 reads through null without one): +0x3b0 f64, a
  // time; the game's time 0xc10e6e0; 0x4bc4b0: 0x4bc510(behavior, 0, the bot actor's component 0xb8792d0, 0.25), a reaction to what the component stamped this frame.
  virtual const uint8_t* HitReactComponent() = 0;
  virtual double Now() = 0;
  virtual const uint8_t* ActorComponent(uint32_t classRva) = 0;
  virtual bool StampedReaction(uint32_t zero, const uint8_t* component, float quarter) = 0;
  virtual bool HitReactDone(const uint8_t* state) = 0;  // 0x843c90(state)
  virtual bool AfterHitReact() = 0;             // 0x4b2b00
  virtual bool StateOver() = 0;                 // 0x327c320
  // vf13 0x4a8ef0(behavior, &end): the reaction's end. The record 0x4bfa40 builds: zero but +0xc and +0x24 f32 -1.0 and +0x22 u8, the behavior's +0x498 bit 1.
  virtual void End(bool bit1) = 0;
};
// The arguments 0x4bfa40 gives vf12: +0 f32 a time, +4 a direction, +0x10 u8 flags (bit 0 the time is given, bit 1 the direction, bit 2 asks 0x4b2eb0).
struct ReactStepArgs {
  float time = -1.0f;
  Vec3 direction{};
  uint8_t flags = 0;
};
// vf12 0x4a8e00(behavior, &args): the reaction's steps in order, true at the first that takes: the pending reaction, the wall check, ...
bool ReactSteps(const uint8_t* b, const ReactStepArgs& args, ReactUpdateEnv& env);
// 0x4bc740(behavior) with 0x4bc4b0: true when the hit react component's time +0x3b0 is the game's (or the difference is not a number) and the reaction started.
bool ReactStamped(const uint8_t* b, ReactUpdateEnv& env);
// 0x4bfa40(behavior): the kinds' update. The steps (with the behavior's +0x3c8 as their time when it is above 0), then the stamped reaction, then, once the
// behavior's BotStateHitReactGame is done, 0x4b2b00; when none took and the state is over, +0x498 bit 1 is set or the hit react was done, the reaction's end.
// So the wall check is asked on every update of the kind that starts no pending reaction, from the update after the one that started this reaction.
void ReactKindUpdate(const uint8_t* b, ReactUpdateEnv& env);

}  // namespace msm2::botstate

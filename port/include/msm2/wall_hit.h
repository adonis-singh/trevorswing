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

}  // namespace msm2::botstate

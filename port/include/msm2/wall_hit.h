// BehaviorBotReactGraph's wall-hit check 0x4b2810(behavior, checkEntity): what a reacting bot does about the wall its collision finder reports, the web-to-wall stick
// among it (docs/log/claude-rangedtarget.md "ninth round"). From the disassembly; the behavior's bytes are read in place, every callee is a WallHitEnv virtual.
#pragma once
#include <cstdint>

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

}  // namespace msm2::botstate

// The web status values of an enemy, from the install: Bot::vf105 0x3e88d0 builds the StatusEffectTrackerWebbedPrius of each bot from the BotConfigStatusEffects its actor's bot component names
// (ThugBot > BotConfigData.StatusEffectsConfig, e.g. configs/statuseffectsconfig/kraven_base_enemy_statuseffectsconfig.config). A config authors only the values that differ from the class defaults, which are
// not in the install's data: the defaults below are the values a tracker held in dev/webshot-3 for a config that does not author them (docs/log/claude-webshooter.md, Round five).
#pragma once
#include <string>
#include <string_view>

#include "msm2/assets.h"

namespace msm2::status {

struct WebbedConfig {
  float threshold = 0;                    // WebbedThreshold: the amount at which the enemy is webbed (Prius Threshhold, tracker +0x350). Unauthored: not known (0)
  float decayRate = 10;                   // WebbedDecayRate: amount per second once the delay is over (+0x354)
  float decayDelay = 0;                   // WebbedDecayDelay: seconds after the last hit before it decays, negative: never (+0x358). Unauthored: not known (0)
  float durationMod = 1;                  // WebbedDurationMod: factor on the effect's duration (+0x360)
  float blockoutTime = 0;                 // WebbedBlockoutTime: seconds after the effect ended in which no hit counts (+0x3ac)
  float resistanceGain = 0;               // WebbedRepeatedlyResistanceGain: the share of the next hit refused after each webbing (+0x3b0), up to
  float resistanceMax = 0;                // WebbedRepeatedlyResistanceMax (+0x3b4)
  float resistanceResetTime = 20;         // WebbedRepeatedlyResetTime: seconds without webbing after which the resistance resets (+0x3b8)
  float refreshMinTime = 0;               // WebbedRefreshMinTime (+0x3bc)
  std::string refreshMode;                // WebbedRefreshMode: "kGradual" or empty (the default, 0)
  // The bot's BotConfigHitReactGame values the webbed bot's wall check (BehaviorBotReactGraph 0x4b2810, msm2/wall_hit.h) and its hit react component read, from
  // the config its actor names (ThugBot > BotBaseData.HitReactConfig, e.g. configs/BaseODHitReactConfig/StandardEnemyHitReactConfig.config), filled by
  // LoadEnemyWebConfig. The defaults are the class's own, BotConfigHitReactGame's SetDefaults (vf10 0x1d5a6f0).
  bool canWallFlop = true;                // CanWallFlop (+0x70); without it no reaction sets a wall check up (0x4aecf0)
  bool canStickToWalls = true;            // CanStickToWalls (+0x88)
  bool canCarHoodFlip = true;             // CanCarHoodFlip (+0x89)
  float minHighChestAboveGround = 0.75f;  // MinHighChestAboveGround (+0x8c)
  float minLowChestAboveGround = 0.1f;    // MinLowChestAboveGround (+0x90)
  float wallStuckDistance = 1.0f;         // ImpactWebDistToWallStuck (+0xac): "Base distance at which we can stick to walls", without the body radius
  float lightWallDistance = 1.0f;         // LightWallHitDetectionDistance (+0xb8)
  std::string orientationJoint = "spine"; // ActorOrientationJoint (+0x78, its name hash +0x84): the joint the hit react's pose tags are read from (0x69acb0)
};

// The StatusEffectsConfig path the actor's ThugBot component names (empty when it names none).
std::string StatusEffectsConfigOf(const assets::Archives& archives, std::string_view actor);
WebbedConfig LoadWebbedConfig(const assets::Archives& archives, std::string_view statusEffectsConfig);
// The HitReactConfig path the actor's ThugBot component names (empty when it names none).
std::string HitReactConfigOf(const assets::Archives& archives, std::string_view actor);
// The web status values of the actor's StatusEffectsConfig and the wall check's values of its HitReactConfig.
WebbedConfig LoadEnemyWebConfig(const assets::Archives& archives, std::string_view actor);

}  // namespace msm2::status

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
};

// The StatusEffectsConfig path the actor's ThugBot component names (empty when it names none).
std::string StatusEffectsConfigOf(const assets::Archives& archives, std::string_view actor);
WebbedConfig LoadWebbedConfig(const assets::Archives& archives, std::string_view statusEffectsConfig);

}  // namespace msm2::status

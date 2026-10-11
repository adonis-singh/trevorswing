#include <stdexcept>

#include "msm2/status_config.h"

namespace msm2::status {

std::string StatusEffectsConfigOf(const assets::Archives& archives, std::string_view actor) {
  const auto bot = assets::ActorComponent(archives, actor, "ThugBot");
  const assets::ConfigNode* data = bot.find("BotConfigData");
  const assets::ConfigNode* path = data ? data->find("StatusEffectsConfig") : nullptr;
  return path ? path->text : std::string();
}

WebbedConfig LoadWebbedConfig(const assets::Archives& archives, std::string_view statusEffectsConfig) {
  const auto config = assets::LoadConfig(archives, statusEffectsConfig);
  if (config.type != "BotConfigStatusEffects") throw std::runtime_error("status config: unexpected type " + config.type);
  WebbedConfig c;
  const auto number = [&](float& field, std::string_view name) {
    if (const assets::ConfigNode* n = config.content.find(name)) field = float(n->number);
  };
  number(c.threshold, "WebbedThreshold");
  number(c.decayRate, "WebbedDecayRate");
  number(c.decayDelay, "WebbedDecayDelay");
  number(c.durationMod, "WebbedDurationMod");
  number(c.blockoutTime, "WebbedBlockoutTime");
  number(c.resistanceGain, "WebbedRepeatedlyResistanceGain");
  number(c.resistanceMax, "WebbedRepeatedlyResistanceMax");
  number(c.resistanceResetTime, "WebbedRepeatedlyResetTime");
  number(c.refreshMinTime, "WebbedRefreshMinTime");
  if (const assets::ConfigNode* n = config.content.find("WebbedRefreshMode")) c.refreshMode = n->text;
  return c;
}

}  // namespace msm2::status

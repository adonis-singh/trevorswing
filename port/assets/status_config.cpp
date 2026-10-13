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
  const auto flag = [&](bool& field, std::string_view name) {
    if (const assets::ConfigNode* n = config.content.find(name)) field = n->number != 0.0;
  };
  flag(c.dissolveShellOnDeath, "DissolveWebShellOnDeath");
  flag(c.destroyShellOnRagdoll, "DestroyWebShellOnRagdoll");
  flag(c.destroyShellOnFinisher, "DestroyWebShellOnFinisher");
  flag(c.canBeIncapacitated, "WebbedCanBeIncapacitated");
  return c;
}

std::string HitReactConfigOf(const assets::Archives& archives, std::string_view actor) {
  const auto bot = assets::ActorComponent(archives, actor, "ThugBot");
  const assets::ConfigNode* data = bot.find("BotBaseData");
  const assets::ConfigNode* path = data ? data->find("HitReactConfig") : nullptr;
  return path ? path->text : std::string();
}

WebbedConfig LoadEnemyWebConfig(const assets::Archives& archives, std::string_view actor) {
  WebbedConfig c = LoadWebbedConfig(archives, StatusEffectsConfigOf(archives, actor));
  const std::string path = HitReactConfigOf(archives, actor);
  if (path.empty()) return c;
  const auto config = assets::LoadConfig(archives, path);
  if (config.type != "BotConfigHitReactGame") throw std::runtime_error("hit react config: unexpected type " + config.type);
  const auto number = [&](float& field, std::string_view name) {
    if (const assets::ConfigNode* n = config.content.find(name)) field = float(n->number);
  };
  const auto flag = [&](bool& field, std::string_view name) {
    if (const assets::ConfigNode* n = config.content.find(name)) field = n->number != 0.0;
  };
  flag(c.canWallFlop, "CanWallFlop");
  flag(c.canStickToWalls, "CanStickToWalls");
  flag(c.canCarHoodFlip, "CanCarHoodFlip");
  number(c.minHighChestAboveGround, "MinHighChestAboveGround");
  number(c.minLowChestAboveGround, "MinLowChestAboveGround");
  number(c.wallStuckDistance, "ImpactWebDistToWallStuck");
  number(c.lightWallDistance, "LightWallHitDetectionDistance");
  if (const assets::ConfigNode* n = config.content.find("ActorOrientationJoint")) c.orientationJoint = n->text;
  return c;
}

}  // namespace msm2::status

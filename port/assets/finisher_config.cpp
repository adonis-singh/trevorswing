#include "msm2/finisher_config.h"

#include <stdexcept>
#include <string>

namespace msm2::finisher {

namespace {
float Number(const assets::ConfigNode* parent, std::string_view name, float fallback) {
  const assets::ConfigNode* n = parent ? parent->find(name) : nullptr;
  return n ? n->f32() : fallback;
}
}  // namespace

TrackerSetup LoadTrackerSetup(const assets::ConfigNode* wamTarget) {
  TrackerSetup s{};
  s.threshold = Number(wamTarget, "OverrideFinisherHealthThreshold", -1.0f);
  s.damage = Number(wamTarget, "OverrideActiveFinisherDamage", -1.0f);
  s.percent = Number(wamTarget, "OverrideActiveFinisherDamagePercent", -1.0f);
  s.always = Number(wamTarget, "IgnoreStateForFinishers", 0.0f) != 0.0f;
  s.ofPhase = Number(wamTarget, "OverrideIsPercentOfCurrentPhase", 0.0f) != 0.0f;
  return s;
}

uint32_t ActiveFinisherBarsRequired(const assets::Archives& archives, std::string_view hitReactConfig) {
  const auto config = assets::LoadConfig(archives, hitReactConfig);
  if (config.type != "BotConfigHitReactGame") throw std::runtime_error("finisher config: unexpected type " + config.type);
  return uint32_t(Number(&config.content, "ActiveFinisherBarsRequired", 1.0f));
}

FinisherDamagePercents LoadFinisherDamagePercents(const assets::Archives& archives) {
  const auto shared = assets::LoadConfig(archives, "configs/heroconfigshared/heroconfigshared.config");
  const assets::ConfigNode* path = shared.content.find("MeleeConfig");
  if (!path) throw std::runtime_error("finisher config: HeroConfigShared names no MeleeConfig");
  const auto melee = assets::LoadConfig(archives, path->text);
  if (melee.type != "HeroMeleeConfig") throw std::runtime_error("finisher config: unexpected type " + melee.type);
  const assets::ConfigNode* percents = melee.content.find("DefaultFinisherDamagePercents");
  return {Number(percents, "HeavyBot", 0.0f), Number(percents, "MeleeWeaponBot", 0.0f), Number(percents, "ShieldBot", 0.0f)};
}

LoadedFocusConfig LoadFocusConfig(const assets::Archives& archives) {
  const auto shared = assets::LoadConfig(archives, "configs/heroconfigshared/heroconfigshared.config");
  const assets::ConfigNode* path = shared.content.find("SpiderAssaultConfig");
  if (!path) throw std::runtime_error("finisher config: HeroConfigShared names no SpiderAssaultConfig");
  const auto config = assets::LoadConfig(archives, path->text);
  if (config.type != "HeroSpiderAssaultConfig") throw std::runtime_error("finisher config: unexpected type " + config.type);
  LoadedFocusConfig out;
  out.rageModeMultiplier = Number(config.content.find("Energies"), "RageModeMultiplier", Number(&config.content, "RageModeMultiplier", 0.0f));
  if (const assets::ConfigNode* segments = config.content.find("Segments"))
    for (const assets::ConfigNode& s : segments->items)
      out.segments.push_back({Number(&s, "MaxEnergy", 0.0f), Number(&s, "FocusMultiplier", 0.0f), Number(&s, "DamageMultiplierWhenFull", 0.0f),
                              Number(&s, "AbilityCooldownRateMultiplier", 0.0f), Number(&s, "RageMeterMultiplier", 0.0f)});
  return out;
}

Energies LoadEnergies(const assets::Archives& archives) {
  const auto shared = assets::LoadConfig(archives, "configs/heroconfigshared/heroconfigshared.config");
  const assets::ConfigNode* path = shared.content.find("SpiderAssaultConfig");
  if (!path) throw std::runtime_error("finisher config: HeroConfigShared names no SpiderAssaultConfig");
  const auto config = assets::LoadConfig(archives, path->text);
  if (config.type != "HeroSpiderAssaultConfig") throw std::runtime_error("finisher config: unexpected type " + config.type);
  const assets::ConfigNode* energies = config.content.find("Energies");
  return {Number(energies, "MeleeDefault", 0.0f), Number(energies, "DefaultKill", 0.0f)};
}

}  // namespace msm2::finisher

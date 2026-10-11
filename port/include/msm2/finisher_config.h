// The active finisher's config values, read from the install (docs/re/finisher.md). A config authors only the values that differ from the class
// defaults, which are not in the install's data: the defaults below are the values the trackers held in dev/finisher-4 (all -1 and false) and
// BotConfigHitReactGame's 1 bar, which every tracker held after configure.
#pragma once
#include <string_view>
#include <vector>

#include "msm2/assets.h"
#include "msm2/finisher.h"

namespace msm2::finisher {

// WAMTargetPrius (an actor's WAMTarget component properties; null: the actor authors none) into what WAMTarget::vf7 0xfdc800 hands the tracker:
// OverrideFinisherHealthThreshold, OverrideActiveFinisherDamage, OverrideActiveFinisherDamagePercent, IgnoreStateForFinishers,
// OverrideIsPercentOfCurrentPhase.
TrackerSetup LoadTrackerSetup(const assets::ConfigNode* wamTarget);

// BotConfigHitReactGame.ActiveFinisherBarsRequired of the hit react config the actor's ThugBot names (BotConfigData.HitReactConfig): the level the
// tracker's OnActivate 0xfc3a80 takes. 1 when the config does not author it.
uint32_t ActiveFinisherBarsRequired(const assets::Archives& archives, std::string_view hitReactConfig);

// HeroMeleeConfig.DefaultFinisherDamagePercents (HeavyBot, MeleeWeaponBot, ShieldBot), the percent 0xfc3c10 gives a bot kind whose finisher
// damage percent is not authored. The hero's melee config is the one HeroConfigShared names.
FinisherDamagePercents LoadFinisherDamagePercents(const assets::Archives& archives);

// HeroSpiderAssaultConfig (configs/hero/hero_Spider_Assault.config, the one HeroConfigShared.SpiderAssaultConfig names): the segments AddFocus
// reads and RageModeMultiplier (Energies; the shipped config does not author it, the class default is not in the data). A segment authors only the values that differ from the class default, which is not in the install: unauthored
// numbers are 0 here (the 4th segment of the shipped config authors only AbilityCooldownRateMultiplier, and the take's 4th bar is 0 / 0).
struct LoadedFocusConfig {
  std::vector<FocusSegment> segments;
  float rageModeMultiplier = 0;
  FocusConfig view() const { return {uint32_t(segments.size()), segments.data(), rageModeMultiplier}; }
};
LoadedFocusConfig LoadFocusConfig(const assets::Archives& archives);

// HeroSpiderAssaultConfig.Energies (HeroEnergyRewards, the same config): the focus a melee hit (MeleeDefault) and a kill (DefaultKill) award.
// 0 when the config does not author them.
struct Energies {
  float meleeDefault = 0, defaultKill = 0;
};
Energies LoadEnergies(const assets::Archives& archives);

// CombatCameraConfig.LastEnemyKillCameras.DefaultMeleeAttack (configs/camera/camera_standard_combat.config, MSM2's kill camera of a melee
// kill; docs/re/finisher-feel.md): ProceduralTimeScale.TimeScale (0.2, the world's scale at the plateau of dev/feedback-1's finisher) and
// TimeScale.In.Start / .End (0.3 / 0.2, which equal the lead and the tail of that slow motion around the clip's impact). 1 / 0 / 0 (no slow
// motion) when the config does not author them.
struct KillCameraTimeScale {
  float scale = 1, inStart = 0, inEnd = 0;
};
KillCameraTimeScale LoadKillCameraTimeScale(const assets::Archives& archives);

}  // namespace msm2::finisher

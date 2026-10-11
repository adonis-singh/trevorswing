// The active finisher's config values, read from the install (docs/re/finisher.md). A config authors only the values that differ from the class
// defaults, which are not in the install's data: the defaults below are the values the trackers held in dev/finisher-4 (all -1 and false) and
// BotConfigHitReactGame's 1 bar, which every tracker held after configure.
#pragma once
#include <string_view>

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

}  // namespace msm2::finisher

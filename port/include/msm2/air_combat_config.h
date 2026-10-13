// configs\hero\hero_air_combat.config (HeroAirCombatConfig) read from the install into the air combat helper's entries (msm2/air_combat_helper.h).
// The class defaults of a field the file does not set are the exe's vf10 of the class (cited in air_combat_config.cpp), not values of any recording.
#pragma once
#include <string>
#include <vector>

#include "msm2/air_combat_helper.h"
#include "msm2/assets.h"

namespace msm2 {
AirCombatConfig AirCombatConfigFromNode(const assets::ConfigNode& content);
AirCombatConfig LoadAirCombatConfig(const assets::Archives& archives);
// The paths of the fields of a config file the reader does not look at (not counting the editor strings and the WAM selectors): a misspelled member name shows here.
std::vector<std::string> AirCombatConfigUnread(const assets::ConfigNode& content);
}  // namespace msm2

// HeroTrickConfig's clip fields from configs/hero/hero_trickconfig_<hero>.config (0x107dd40 layout).
#pragma once
#include <string_view>

#include "msm2/abilities_air_tricks.h"
#include "msm2/assets.h"

namespace msm2::abilities {
HeroTrickConfig LoadHeroTrickConfig(const assets::Archives& archives, std::string_view hero);
}

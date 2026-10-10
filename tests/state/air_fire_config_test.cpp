// HeroGadgetConfig.AirFireData from the installed game (port/assets/air_fire_config.cpp). Needs the game files.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "msm2/state_air_fire.h"

int main() {
  using namespace msm2::state;
  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const auto steps = LoadAirFireSteps(archives);
  std::printf("%zu rows\n", steps.size());
  for (const AirFireStep& s : steps)
    std::printf("maxSpeed %g thrust %g -> %g over %g s, gravity %g for %g s, timeScaleUndo %g\n", s.maxSpeed, s.startThrust,
                s.endThrust, s.thrustTime, s.startGravity, s.gravityTime, s.timeScaleUndo);
  return steps.empty() ? 1 : 0;
}

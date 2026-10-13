// HeroGadgetConfig.AirFireData (msm2/state_air_fire.h) read from the MSM2 install.
#include <stdexcept>

#include "msm2/state_air_fire.h"

namespace msm2::state {

std::vector<AirFireStep> LoadAirFireSteps(const assets::Archives& archives) {
  using Node = assets::ConfigNode;
  const auto config = assets::LoadConfig(archives, "configs/hero/hero_gadgetconfig.config");
  if (config.type != "HeroGadgetConfig") throw std::runtime_error("HeroGadgetConfig: unexpected asset type");
  const Node* rows = config.content.find("AirFireData");
  if (!rows || rows->kind != Node::Kind::Array) throw std::runtime_error("HeroGadgetConfig: no AirFireData array");
  std::vector<AirFireStep> out;
  for (const Node& row : rows->items) {
    if (row.kind != Node::Kind::Object) throw std::runtime_error("HeroAirFireData: expected object");
    AirFireStep s{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    const auto number = [&](float& field, const char* name) {
      if (const Node* v = row.find(name)) {
        if (v->kind != Node::Kind::Number) throw std::runtime_error("HeroAirFireData: expected numeric field");
        field = v->f32();
      }
    };
    number(s.maxSpeed, "MaxSpeed");
    number(s.startThrust, "StartThrust");
    number(s.endThrust, "EndThrust");
    number(s.thrustTime, "ThrustTime");
    number(s.startGravity, "StartGravity");
    number(s.gravityTime, "GravityTime");
    number(s.timeScaleUndo, "TimeScaleUndoFactor");
    out.push_back(s);
  }
  return out;
}

}  // namespace msm2::state

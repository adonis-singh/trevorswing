// The hero's swing web line as MSM2 draws it, read from the player's install: configs/hero/hero_swingconfig.config
// SwingRopeConfig (a HeroRopeConfig: InnerRadius, TileDistance, KnotData) and RopeManagerData (InnerMaterial,
// KnotListConfig, WebConeEndModel), the knot list loaded as 0xaab270 does, the knot and cone models.
#pragma once
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/pose.h"
#include "msm2/webmesh_tube.h"

namespace msm2 {

struct WebLook {
  uint64_t knotListAssetId = 0;
  uint64_t coneAssetId = 0;
  float innerRadius, tileDistance;
  RopeKnots knotData;  // models, weights, scales left empty; knots() fills them
  std::vector<float> knotWeights, knotScales;
  std::vector<assets::Model> knotModels;
  std::string innerMaterial;
  assets::Model cone;
  pose::Pose coneBind;  // native Empty(0) pose, model joint order, for WebRopes::bindCone

  RopeKnots knots() const {
    RopeKnots k = knotData;
    k.models = uint32_t(knotModels.size());
    k.weights = knotWeights.data();
    k.scales = knotScales.data();
    return k;
  }
};

WebLook LoadWebLook(const assets::Archives& a);

}  // namespace msm2

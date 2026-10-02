// MSM2's web line drawn in GTA: the ported rope tube (msm2::BuildRopeTube, 0xaaca50) as GRAPHICS::DRAW_POLY
// triangles. GTA's script polygons are unlit and one-sided, so each triangle is turned to face out of the tube and
// only the ones facing the camera are drawn, white at alpha 0.66: GTA's blend then gives the web G-buffer program's
// albedo mix(scene behind, white, 0.66) (docs/re/webline-render.md), without MSM2's lighting, parallax and normal maps.
#pragma once
#include <cstdint>

#include "coords.h"

namespace msm2host {

// points: the rope in MSM2 world space; eye: the GTA camera position.
void drawWeb(const Vec3* points, uint32_t count, GVec eye);

}  // namespace msm2host

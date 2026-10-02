// MSM2's web line drawn in GTA: the ported rope tube (msm2::BuildRopeTube, 0xaaca50) and knots
// (msm2::BuildRopeKnots, 0x2b4a4c0) with the hero's web look read from the player's MSM2 install, as
// GRAPHICS::DRAW_POLY triangles. Script polygons are unlit and one-sided: each triangle is turned to face out of its
// mesh and only the ones facing the camera are drawn, white at alpha 0.66, so GTA's blend gives the web G-buffer
// program's albedo mix(scene behind, white, 0.66) (docs/re/webline-render.md) without MSM2's lighting, parallax and
// normal maps. At most kMaxPolys per frame, in rope order.
#pragma once
#include <cstdint>
#include <string>

#include "coords.h"
#include "msm2/web_look.h"

namespace msm2host {

class WebDrawer {
 public:
    explicit WebDrawer(const std::string& msm2Dir);
    void beginFrame() { polys_ = 0; }
    // points: the rope in MSM2 world space; seed: the rope's knot seed (MSM2: its tube instance address % 65535);
    // eye: the GTA camera position.
    void draw(const Vec3* points, uint32_t count, uint32_t seed, GVec eye);
    int polys() const { return polys_; }

 private:
    void mesh(const uint8_t* verts, const uint16_t* idx, size_t n, Vec3 center, float scale, const msm2::Mat4* xf,
              GVec eye);
    msm2::WebLook look_;
    int polys_ = 0;
};

}  // namespace msm2host

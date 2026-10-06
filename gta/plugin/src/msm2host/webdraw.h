// MSM2's web lines drawn in GTA: each live rope of the ported HeroRopeManager built by WebMesh (MSM2's tube and knots
// with the hero's web look read from the player's MSM2 install) and submitted as GRAPHICS::DRAW_POLY triangles. Script
// polygons are unlit and one-sided: each triangle faces out of its mesh and only the ones facing the camera are drawn,
// every tube first and then cones and knots nearest first within GTA's per-frame budget (kWebTriBudget),
// white at alpha 0.66 (the web G-buffer program's albedo is mix(scene behind, white, 0.66), engine/shaders/web.frag)
// times one minus the release dissolve, without MSM2's lighting, parallax and normal maps.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "webmesh.h"
#include "webropes.h"

namespace msm2host {

class WebDrawer {
 public:
    explicit WebDrawer(const std::string& msm2Dir);
    // Builds every live rope of webs for this view and draws its triangles that face the camera, within budget
    // (SelectWebTris; kWebTriBudget less what else the frame draws with DRAW_POLY).
    void draw(const WebRopes& webs, const WebView& view, uint32_t budget);
    // This frame's ropes, in rope order, and the triangles submitted.
    const std::vector<WebLineBuilt>& lines() const { return lines_; }
    uint32_t polys() const { return polys_; }
    const msm2::WebLook& look() const { return mesh_.look(); }

 private:
    WebMesh mesh_;
    std::vector<WebTri> tris_;
    std::vector<WebPart> parts_;
    std::vector<uint32_t> drawn_;
    std::vector<WebLineBuilt> lines_;
    uint32_t polys_ = 0;
};

}  // namespace msm2host

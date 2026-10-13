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

#include "cineweb.h"
#include "webmesh.h"
#include "webropes.h"

namespace msm2host {

class WebDrawer {
 public:
    explicit WebDrawer(const std::string& msm2Dir);
    // Builds every live rope of webs for this view and draws its triangles that face the camera, within
    // `budget` triangles (kWebTriBudget less what the web shots took; SelectWebTris). strands: a finisher's cine webs (cineweb.h, null without one), each the prop model's strand meshes skinned on its
    // joints (WebMesh::buildStrand); their lines() rows have kind -1.
    // blankets: the web blankets on downed enemies (webblanket.h, null without one; WebMesh::buildBlanket, rows of kind -2).
    void draw(const WebRopes& webs, const WebView& view, const std::vector<CineWebStrand>* strands, const std::vector<WebBlanketSheet>* blankets,
              uint32_t budget = kWebTriBudget);
    // This frame's ropes, in rope order, and the triangles submitted.
    const std::vector<WebLineBuilt>& lines() const { return lines_; }
    uint32_t polys() const { return polys_; }
    // The textured ones of those (the shells'): never above kShellTexturedMax (webmesh.h) and the frame's cap (drawbudget.h).
    uint32_t texturedPolys() const { return textured_; }
    const msm2::WebLook& look() const { return mesh_.look(); }

 private:
    WebMesh mesh_;
    std::vector<WebTri> tris_;
    std::vector<WebPart> parts_;
    std::vector<uint32_t> drawn_, submit_;  // drawn_: SelectWebTris' choice; submit_: after the textured cap (CapTextured)
    std::vector<WebLineBuilt> lines_;
    uint32_t polys_ = 0, textured_ = 0;
    bool requested_ = false;  // the texture dictionary is asked for on the first draw
};

}  // namespace msm2host

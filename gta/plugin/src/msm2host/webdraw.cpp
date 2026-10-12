#include "webdraw.h"

#include <algorithm>

#include "natives.h"

namespace msm2host {

namespace {

constexpr float kAlpha = 168.0f;  // 0.66 * 255: the web material's cm[4].w

}  // namespace

WebDrawer::WebDrawer(const std::string& msm2Dir) : mesh_(msm2::LoadWebLook(msm2::assets::Archives(msm2Dir))) {}

void WebDrawer::draw(const WebRopes& webs, const WebView& view, const std::vector<CineWebStrand>* strands) {
    tris_.clear();
    parts_.clear();
    lines_.clear();
    // MSM2 seeds a rope's knots with its tube instance's address % 65535; the host's per-rope object is the points.
    webs.forEachLive([&](const msm2::webline::Rope& r) {
        if (r.count >= 2)
            lines_.push_back(mesh_.build(r, uint32_t(reinterpret_cast<uintptr_t>(r.pts) % 65535), view, webs.cone(r.splat),
                                         uint32_t(lines_.size()), tris_, parts_));
    });
    if (strands) {
        // A strand as a rope the mesh builder reads: live, not released, no knots, no cone, a spline through the points (a rope holds 128).
        static msm2::webline::Rope rope;
        for (size_t i = 0; i < strands->size(); ++i) {
            const CineWebStrand& s = (*strands)[i];
            rope = {};
            rope.count = int32_t(std::min<size_t>(s.points.size(), 128));
            if (rope.count < 2) continue;
            std::copy_n(s.points.begin(), rope.count, rope.pts);
            rope.width = s.radius;
            rope.f870 = 1.0f;
            rope.flags = 1;
            rope.kind = -1;
            rope.index = uint16_t(i);
            lines_.push_back(mesh_.build(rope, 0, view, nullptr, uint32_t(lines_.size()), tris_, parts_));
        }
    }
    SelectWebTris(tris_, parts_, toGta(view.eye), kWebTriBudget, lines_, drawn_);
    for (uint32_t i : drawn_) {
        const WebTri& t = tris_[i];
        GRAPHICS::DRAW_POLY(t.a.x, t.a.y, t.a.z, t.b.x, t.b.y, t.b.z, t.c.x, t.c.y, t.c.z, 255, 255, 255,
                            int(kAlpha * (1.0f - t.dissolve) + 0.5f));
    }
    polys_ = uint32_t(drawn_.size());
}

}  // namespace msm2host

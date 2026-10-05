#include "webdraw.h"

#include "natives.h"

namespace msm2host {

namespace {

constexpr float kAlpha = 168.0f;  // 0.66 * 255: the web material's cm[4].w

GVec sub(GVec a, GVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(GVec a, GVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
GVec cross(GVec a, GVec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

}  // namespace

WebDrawer::WebDrawer(const std::string& msm2Dir) : mesh_(msm2::LoadWebLook(msm2::assets::Archives(msm2Dir))) {}

void WebDrawer::draw(const WebRopes& webs, const WebView& view) {
    tris_.clear();
    lines_.clear();
    polys_ = 0;
    // MSM2 seeds a rope's knots with its tube instance's address % 65535; the host's per-rope object is the points.
    webs.forEachLive([&](const msm2::webline::Rope& r) {
        if (r.count >= 2)
            lines_.push_back(mesh_.build(r, uint32_t(reinterpret_cast<uintptr_t>(r.pts) % 65535), view, webs.cone(r.splat), tris_));
    });
    const GVec eye = toGta(view.eye);
    for (const WebTri& t : tris_) {
        if (dot(cross(sub(t.b, t.a), sub(t.c, t.a)), sub(eye, t.a)) <= 0) continue;
        GRAPHICS::DRAW_POLY(t.a.x, t.a.y, t.a.z, t.b.x, t.b.y, t.b.z, t.c.x, t.c.y, t.c.z, 255, 255, 255,
                            int(kAlpha * (1.0f - t.dissolve) + 0.5f));
        ++polys_;
    }
}

}  // namespace msm2host

#include "webdraw.h"

#include <algorithm>

#include "natives.h"

namespace msm2host {

namespace {

constexpr float kAlpha = 168.0f;  // 0.66 * 255: the web material's cm[4].w
constexpr const char* kDict = "trevorswing_fx";  // gta/plugin/tools/spidersense_fx.py --web-dump: web_shape is the shell material's shape texture
constexpr const char* kShape = "web_shape";

}  // namespace

WebDrawer::WebDrawer(const std::string& msm2Dir) : mesh_(msm2::LoadWebLook(msm2::assets::Archives(msm2Dir))) {}

void WebDrawer::draw(const WebRopes& webs, const WebView& view, const std::vector<CineWebStrand>* strands, const std::vector<WebBlanketSheet>* blankets, uint32_t budget) {
    tris_.clear();
    parts_.clear();
    lines_.clear();
    // MSM2 seeds a rope's knots with its tube instance's address % 65535; the host's per-rope object is the points.
    webs.forEachLive([&](const msm2::webline::Rope& r) {
        if (r.count >= 2)
        {
            lines_.push_back(mesh_.build(r, uint32_t(reinterpret_cast<uintptr_t>(r.pts) % 65535), view, webs.cone(r.splat),
                                         uint32_t(lines_.size()), tris_, parts_));
            if (r.slot == 0 || r.slot == 1) {
                const WebRopes::Hand& h = webs.lastHand(r.slot);
                lines_.back().hand = toGta(h.gtaStart), lines_.back().poseStart = toGta(h.poseStart), lines_.back().poseEnd = toGta(h.webEnd), lines_.back().posePelvis = toGta(h.posePelvis);
            }
        }
    });
    if (strands)
        for (size_t i = 0; i < strands->size(); ++i) lines_.push_back(mesh_.buildStrand((*strands)[i], uint32_t(lines_.size()), view, tris_, parts_));
    if (blankets)
        for (const WebBlanketSheet& b : *blankets) lines_.push_back(mesh_.buildBlanket(b, uint32_t(lines_.size()), view, tris_, parts_));
    SelectWebTris(tris_, parts_, toGta(view.eye), budget, lines_, drawn_);
    if (!requested_) GRAPHICS::REQUEST_STREAMED_TEXTURE_DICT(kDict, false), requested_ = true;
    const bool textured = GRAPHICS::HAS_STREAMED_TEXTURE_DICT_LOADED(kDict);
    // The textured polys of all drawing share one frame's cap (drawbudget.h): the shells take what the budget has up to kShellTexturedMax, the spider sense the rest.
    const int frame = MISC::GET_FRAME_COUNT();
    FrameBudget& texturedLeft = texturedBudget();
    uint32_t seen = 0;
    for (uint32_t i : drawn_) seen += tris_[i].textured;
    CapTextured(tris_, drawn_, textured, std::min({seen, kShellTexturedMax, texturedLeft.left(frame)}), submit_);
    uint32_t polys = 0, texturedNow = 0;
    for (uint32_t i : submit_) texturedNow += tris_[i].textured;
    texturedLeft.take(frame, texturedNow);
    for (uint32_t i : submit_) {
        const WebTri& t = tris_[i];
        ++polys;
        if (t.textured) {
            GRAPHICS::DRAW_TEXTURED_POLY(t.a.x, t.a.y, t.a.z, t.b.x, t.b.y, t.b.z, t.c.x, t.c.y, t.c.z, t.rgb[0], t.rgb[1], t.rgb[2], int(kShellAlpha * (1.0f - t.dissolve) + 0.5f), kDict, kShape,
                                         t.uv[0][0], t.uv[0][1], 1.0f, t.uv[1][0], t.uv[1][1], 1.0f, t.uv[2][0], t.uv[2][1], 1.0f);
            continue;
        }
        GRAPHICS::DRAW_POLY(t.a.x, t.a.y, t.a.z, t.b.x, t.b.y, t.b.z, t.c.x, t.c.y, t.c.z, 255, 255, 255,
                            int(kAlpha * (1.0f - t.dissolve) + 0.5f));
    }
    polys_ = polys;
    textured_ = texturedNow;
}

}  // namespace msm2host

// MSM2's web line geometry for the GTA host: the render update 0xaaca50 on each live rope of the ported
// HeroRopeManager (webropes.h), as triangles in GTA world space. Per rope, as 0xaaca50 does: the core tube
// (msm2::BuildRopeTube, 0x2b1c760) on the rope's points (+0x2c, count +0x83c) with its radius +0x864 and u tiling
// +0x870, Catmull-Rom unless +0x840; the knots (msm2::BuildRopeKnots, 0x2b4a4c0) on the tube's spline with the rope's
// knot block (+0x878: flags, then the RopeKnotData its config +0x130..+0x150 gave at the create) and the hero
// manager's knot list (RopeKnotList_Common, loaded from the install), kept within the block's fade distance and inside
// the view frustum (0x2c6e280 on the model's bounding sphere); the release dissolve (instance +0xad =
// Sat(+0x84c / config release time) while the rope is released). The create 0xaabd20 copies the knot count +0x8a0
// from the manager's render block (+0x88 +0xa0), the loaded list's model count; the host's manager has no render
// block, so the mesh supplies it from the look it loaded. Every live rope with two points is built; nothing is capped.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "coords.h"
#include "msm2/web_look.h"
#include "msm2/webline.h"

namespace msm2host {

// The camera the web is drawn for (GTA's scripted camera the host set this frame).
struct WebView {
    Vec3 eye;                                  // MSM2 world
    std::array<std::array<float, 4>, 6> planes;  // MSM2 world, inward normals: n.p + d + r > 0 keeps a sphere
};
// camera: rows X, up, forward, translation (MSM2 world, Output::camera); fovDeg: GTA's vertical field of view;
// aspect: width / height.
WebView MakeWebView(const Mat4& camera, float fovDeg, float aspect);

// One triangle, outward wound (counter-clockwise seen from outside the mesh, GTA world).
struct WebTri {
    GVec a, b, c;
    float dissolve;  // the rope's instance +0xad / 255
};

// What was built for one live rope this frame.
struct WebLineBuilt {
    uint16_t index;  // rope +0x8c8
    int32_t kind, slot;
    uint8_t flags;  // +0x8cc
    uint32_t points;
    GVec nearEnd, farEnd;  // the polyline's first and last point
    float radius;          // +0x864
    float dissolve;
    uint32_t tubeTris, knots, knotTris;
};

class WebMesh {
public:
    explicit WebMesh(msm2::WebLook look) : look_(std::move(look)) {}
    // Appends the rope's triangles to tris. seed: the rope's knot seed (MSM2: its tube instance address % 65535).
    WebLineBuilt build(const msm2::webline::Rope& r, uint32_t seed, const WebView& view, std::vector<WebTri>& tris) const;
    const msm2::WebLook& look() const { return look_; }

private:
    msm2::WebLook look_;
};

}  // namespace msm2host

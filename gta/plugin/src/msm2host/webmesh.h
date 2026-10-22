// MSM2's web line geometry for the GTA host: the render update 0xaaca50 on each live rope of the ported
// HeroRopeManager (webropes.h), as triangles in GTA world space. Per rope, as 0xaaca50 does: the core tube
// (msm2::BuildRopeTube, 0x2b1c760) on the rope's points (+0x2c, count +0x83c) with its radius +0x864 and u tiling
// +0x870, Catmull-Rom unless +0x840; the knots (msm2::BuildRopeKnots, 0x2b4a4c0) on the tube's spline with the rope's
// knot block (+0x878: flags, then the RopeKnotData its config +0x130..+0x150 gave at the create) and the hero
// manager's knot list (RopeKnotList_Common, loaded from the install), kept within the block's fade distance and inside
// the view frustum (0x2c6e280 on the model's bounding sphere), when the rope's knot count +0x8a0 (the manager's
// loaded list, WebRopes::assets) is set; the end cone (WebConeEndModel, rope +0x8dc) skinned on the joints the
// splat state machine posed, once it is placed (state 3 on; at state 2 MSM2's instance still stands at its create
// transform) and while its posed bounds are in the view; the release dissolve (instance +0xad = Sat(+0x84c / config release time) while the rope is released,
// on the tube, its knots and the cone). Every live rope with two points is built; nothing is capped.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include "cineweb.h"
#include "drawbudget.h"
#include "coords.h"
#include "msm2/web_look.h"
#include "msm2/webline.h"
#include "webblanket.h"
#include "webropes.h"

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
    // A web shell's triangle (webblanket.h WebBlanketSheet::textured): drawn whole with MSM2's shape texture (trevorswing_fx's web_shape; uv of a, b, c) in a colour lit by the sun.
    bool textured = false;
    float uv[3][2] = {};
    uint8_t rgb[3] = {255, 255, 255};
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
    uint32_t tubeTris, knots, knotTris, coneTris;
    uint32_t drawnTris;  // submitted to GTA this frame (facing the eye, within kWebTriBudget)
    GVec hand{}, poseStart{}, poseEnd{}, posePelvis{};  // diagnostic (combat_webs.csv): the rope's slot hand as the ropes got it: GTA's hand, MSM2's pose webStart and webEnd locator (zero for a slot past the hands)
};

// One piece of a built line: its tube, its cone or one knot, triangles [first, first + count) of the build's list, with
// the squared distance of its centre from the eye (-1 for the tube).
struct WebPart {
    uint32_t line, first, count;
    float dist2;
};

// GTA keeps the DRAW_POLY triangles of the frames in flight in one buffer of ~120k triangles and drops what does not
// fit (polyprobe-20261005-223245: 80k a frame drew 80k and ~39k on alternate frames, 100k drew 100k and ~20k;
// slingwebs-20261005-215628 submitted 105k a frame and every other frame lost the second slingshot strand). A third of
// it per frame stays drawn with three frames in flight.
constexpr uint32_t kWebTriBudget = 40000;
// The web shots (webshot.h: a ball is up to 3,072 triangles) take at most this much of it (host.cpp webFrame); the webs share the rest.
constexpr uint32_t kShotTriMax = 12000;
// A blanket's drawing (OURS): each of the sheet's triangles is cut into kBlanketCut squared pieces (2.3 cm a side on a blanket spread to 2.75 m); a piece is drawn
// when the net covers kBlanketCover of it, at an alpha of kBlanketGain times its cover (at most the web's), wound to face the eye.
constexpr int kBlanketCut = 6;
// The gain was 4 while the sheet lay as a 2.75 m square; the component gathers it to about a metre round the body (five times the pieces per area), and
// MSM2's net is strands one sees the body through (dev/thin-1 146 s), so 2.
constexpr float kBlanketCover = 0.12f, kBlanketGain = 2.0f;
// A textured shell's triangle (docs/log/claude-weblines.md round thirteen) is drawn whole when the shape texture has any net under it (its cover of the triangle's uv reach
// is at least kShellCover), by the texture's own alpha times kShellAlpha; its colour is lit by one sun (OURS: kShellSun, GTA axes, z up) between a shadow and a lit blue-white
// (MSM2's material is a lit, bluish web: the footage's web is grey-blue in the shade and white in the light).
constexpr float kShellCover = 0.03f, kShellAlpha = 255.0f;
// GTA crashed with DRAW_TEXTURED_POLY at 800 .. 1,500 polys a frame (docs/log/claude-weblines.md round thirteen: 292, 545, 956, 789 and 281, 526, 921, 1514 in four frames, twice; 500 or
// fewer survived), so a textured shell is a coarse mesh of the model: its vertices clustered by (position cell, uv cell), one representative vertex (skin, uv) per cluster, its triangles
// the original triangles on the clusters (kShellCell metres a side, kShellUvCell in uv; about 400 triangles on a whole shell).
constexpr float kShellCell = 0.11f, kShellUvCell = 0.5f;
// The most textured polys all drawing submits in a frame is drawbudget.h kTexturedFrameCap (500). The web shells share it with the spider sense's drops (threats.cpp): the shells
// take at most kShellTexturedMax, so the sense keeps 80 for its halo and a few drops.
constexpr uint32_t kShellTexturedMax = 420;
static_assert(kShellTexturedMax < kTexturedFrameCap);
constexpr float kShellSun[3] = {0.35f, 0.30f, 0.89f};
constexpr uint8_t kShellShade[3] = {88, 106, 154}, kShellLight[3] = {206, 219, 248};

// A built line of this kind is a sheet: a web blanket or a web shell (buildBlanket).
constexpr int32_t kSheetKind = -2;
// The triangles to submit (indices into tris): those facing the eye, within budget (the drawer's kWebTriBudget). The rule (OURS: MSM2 draws every web):
//  1. the ropes and the cine strands come first: part by part, every tube first and then the cones, knots and strands nearest first, each whole; a part
//     that does not fit and every farther one is left out;
//  2. the sheets (web blankets and web shells, thousands of pieces each) share what is left, and none is dropped: a sheet whose pieces fit an equal
//     share of what is left is drawn whole (the smallest first, so that what it leaves goes to the others); every sheet that does not is thinned to its
//     share, every n-th of its pieces with the smallest n that fits. Three shells and two blankets (53,000 pieces) are so three whole shells and two
//     blankets of every second piece, where the farthest sheets used to vanish whole.
// Sets each line's drawnTris.
void SelectWebTris(const std::vector<WebTri>& tris, std::vector<WebPart> parts, GVec eye, uint32_t budget,
                   std::vector<WebLineBuilt>& lines, std::vector<uint32_t>& out);

// The triangles of `drawn` (SelectWebTris' list) to submit: the untextured ones all, the textured ones (a web shell's) thinned to at most `room` (every n-th, ThinEvery);
// none of them when the texture is not loaded. The drawer's only way from the selection to GRAPHICS::DRAW_*.
void CapTextured(const std::vector<WebTri>& tris, const std::vector<uint32_t>& drawn, bool textureLoaded, uint32_t room, std::vector<uint32_t>& out);

class WebMesh {
public:
    explicit WebMesh(msm2::WebLook look) : look_(std::move(look)) {}
    // Appends the rope's triangles to tris. seed: the rope's knot seed (MSM2: its tube instance address % 65535);
    // cone: the rope's end cone instance (WebRopes::cone), null without one.
    // parts: the line's tube, cone and knots as WebParts of line index `line`.
    WebLineBuilt build(const msm2::webline::Rope& r, uint32_t seed, const WebView& view, const WebRopes::Cone* cone,
                       uint32_t line, std::vector<WebTri>& tris, std::vector<WebPart>& parts) const;
    // A finisher's cine web strand (cineweb.h): the strand meshes of the prop's model skinned on the strand's joints, as MSM2 skins the cone (one part,
    // ordered by the hand end's distance from the eye). The built line has kind -1 and `index` as its index; tubeTris counts the strand's triangles.
    WebLineBuilt buildStrand(const CineWebStrand& s, uint32_t index, const WebView& view, std::vector<WebTri>& tris, std::vector<WebPart>& parts) const;
    // A web blanket (webblanket.h): the sheet skinned on its joints, each triangle cut into kBlanketCut squared pieces and a piece kept by the shape
    // texture's cover of it (its alpha by the cover). The built line has kind -2; tubeTris counts the pieces kept.
    WebLineBuilt buildBlanket(const WebBlanketSheet& s, uint32_t index, const WebView& view, std::vector<WebTri>& tris, std::vector<WebPart>& parts) const;
    const msm2::WebLook& look() const { return look_; }

private:
    msm2::WebLook look_;
    // A model mesh's coarse mesh (kShellCell): vertex indices and triangles over them.
    struct Coarse {
        std::vector<uint32_t> rep;
        std::vector<std::array<uint32_t, 3>> tris;
    };
    const Coarse& coarse(const msm2::assets::ModelMesh& me) const;
    mutable std::map<const msm2::assets::ModelMesh*, Coarse> coarse_;
};

}  // namespace msm2host

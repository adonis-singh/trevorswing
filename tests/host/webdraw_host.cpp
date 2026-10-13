// The GTA host's web drawing (gta/plugin/src/msm2host/webmesh.cpp) against the ported rope manager
// (webropes.cpp): on every frame of a swing line, a zip, two zips in a row (the first released and still falling
// while the second shoots) and the slingshot's two strands (ab::SlingshotLinesFire 0x1310fa0), the lines built are
// the manager's live ropes with two points or more, in rope order, each with its own polyline's ends; each line's
// tube reaches both ends and is as thick as the rope's width (+0x864); knots are placed (the hero's knot list read
// from the MSM2 install) and only inside the view; a released line dissolves over its config's release time. Each
// anchor is on a wall (the World the cones' sweep and rays hit): every rope gets its end cone (WebConeEndModel), whose
// splat machine settles (state 6), places the cone at the far end and ends the polyline on it at the wall; the cone is
// drawn once placed. A HeroRopeAttachEvent's kind-7 rope (the AirDodge's, auto release 0.3 s) from the left hand
// aims at the hand's web end 6 m ahead, captures its far end where its ray meets the wall 4 m ahead, and is released
// by its auto release; dodge ropes released on each of their first 10 updates read their freed cone queries as gone.
//   webdraw_host <high_swings.tst> <webline.tswl2> <MSM2 install>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "cineweb.h"
#include "coords.h"
#include "webblanket.h"
#include "msm2/abilities_slingshot.h"
#include "msm2/ledge.h"
#include "drawbudget.h"
#include "webmesh.h"
#include "webropes.h"

using namespace msm2host;
namespace wl = msm2::webline;

namespace {

int g_fail = 0;
int g_checks = 0;

void check(bool ok, const char* what, const char* scene, int frame) {
    ++g_checks;
    if (ok) return;
    std::printf("FAIL %s: %s (frame %d)\n", scene, what, frame);
    ++g_fail;
}

// A wall: the plane z = at (MSM2 world), facing -z.
struct Wall final : World {
    float at;
    explicit Wall(float z) : at(z) {}
    bool cross(Vec3 a, Vec3 b, float radius, RayHit& hit) {
        const float da = at - radius - a.z, db = at - radius - b.z;
        if ((da > 0) == (db > 0) || da == 0) return false;
        const float t = da / (da - db);
        const Vec3 c = a + (b - a) * t;
        hit = {{c.x, c.y, at}, {0, 0, -1}, length(b - a) * t, 0, false};
        return true;
    }
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return cross(a, b, 0, hit); }
    bool sweep(Vec3 a, Vec3 b, float radius, RayHit& hit) override { return cross(a, b, radius, hit); }
    void gather(Vec3, float, std::vector<Volume>&) override { throw std::logic_error("gather"); }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { throw std::logic_error("capsuleCast"); }
    void overlap(Vec3, float, std::vector<RayHit>&) override { throw std::logic_error("overlap"); }
    Mat4 entityTransform(int) override { throw std::logic_error("entityTransform"); }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { throw std::logic_error("spheres"); }
};

struct Ledges final : msm2::ledge::RefLookup {
    const msm2::ledge::CurveXform* resolve(uint64_t, Vec3* jointOffset) override {
        *jointOffset = {0, 0, 0};
        return nullptr;
    }
};

// The states' line calls on the manager, as Ported::StateLines makes them.
struct Lines final : wl::StateLineCalls {
    WebRopes& w;
    explicit Lines(WebRopes& webs) : w(webs) {}
    bool Entity(uint32_t h) override { return w.entity(h); }
    uint64_t RopeAsset(uint64_t ref) override { return w.asset(ref); }
    bool Acquire(uint32_t* h, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) override {
        return w.acquire(h, kind, slot, cfg, user, f984);
    }
    void FarJoint(uint32_t h, uint32_t entity, uint32_t joint) override { w.farJoint(h, entity, joint); }
    void FarEntity(uint32_t h, uint32_t entity, const Vec3& p, bool local) override { w.farEntity(h, entity, p, local); }
    void FarPoint(uint32_t h, const Vec3& p) override { w.farPoint(h, p); }
    void Release(uint32_t* h) override { w.release(h, false, false); }
    void DropTogether(uint32_t h0, uint32_t h1, float t) override { w.delayRelease(h0, h1, t); }
    void TakeDelayed(uint32_t* h0, uint32_t* h1) override { w.takeDelayed(h0, h1); }
    void ReleaseDelayed() override { w.releaseDelayed(); }
};

GVec g(Vec3 v) { return toGta(v); }
float dist(GVec a, GVec b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

// A camera 4 m behind and 1.5 m above the hero looking along +z (MSM2 world), 50 deg vertical, 16:9.
WebView view(Vec3 hero) {
    Mat4 c{};
    c.r[0] = {-1, 0, 0, 0};
    c.r[1] = {0, 1, 0, 0};
    c.r[2] = {0, 0, 1, 0};
    c.r[3] = {hero.x, hero.y + 1.5f, hero.z - 4.0f, 1};
    return MakeWebView(c, 50.0f, 16.0f / 9.0f);
}

struct Scene {
    const char* name;
    WebRopes& w;
    const WebMesh& mesh;
    float wall;
    Vec3 hero{0.3f, 1.5f, 0};
    int frame = 0;
    int maxLines = 0, knots = 0, culledKnots = 0, cones = 0, settled = 0, budgetCuts = 0;
    bool dissolved = false;

    // webEnd 6 m ahead (+z): a kind-7 rope's aim.
    WebRopes::Hand hand(Vec3 p) const { return {p, p + Vec3{0.1f, 0, 0}, p + Vec3{0, 0.01f, 0}, p + Vec3{0, 0, 6}}; }

    // The submitted triangles: every tube's facing triangles, then whole cones and knots nearest first, and the
    // first part left out is past the budget (the parts cover the lines' triangles once).
    void selected(const std::vector<WebTri>& tris, const std::vector<WebPart>& parts, const WebView& v,
                  std::vector<WebLineBuilt>& lines, uint32_t budget) {
        std::vector<uint32_t> out;
        const GVec eye = g(v.eye);
        SelectWebTris(tris, parts, eye, budget, lines, out);
        auto facing = [&](uint32_t i) {
            const WebTri& t = tris[i];
            const GVec ab{t.b.x - t.a.x, t.b.y - t.a.y, t.b.z - t.a.z}, ac{t.c.x - t.a.x, t.c.y - t.a.y, t.c.z - t.a.z};
            const GVec n{ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x};
            return n.x * (eye.x - t.a.x) + n.y * (eye.y - t.a.y) + n.z * (eye.z - t.a.z) > 0;
        };
        check(out.size() <= budget, "submitted within the budget", name, frame);
        std::vector<char> in(tris.size(), 0);
        for (uint32_t i : out) in[i] = 1;
        size_t covered = 0;
        uint32_t drawn = 0;
        for (const WebLineBuilt& l : lines) drawn += l.drawnTris;
        check(drawn == out.size(), "lines' drawn triangles are the submitted ones", name, frame);
        std::vector<WebPart> order = parts;
        std::stable_sort(order.begin(), order.end(), [](const WebPart& a, const WebPart& b) { return a.dist2 < b.dist2; });
        bool cut = false;
        uint32_t before = 0;
        for (const WebPart& p : order) {
            covered += p.count;
            uint32_t face = 0, sent = 0;
            for (uint32_t i = p.first; i < p.first + p.count; i++) {
                face += facing(i);
                sent += in[i];
                check(!in[i] || facing(i), "only facing triangles submitted", name, frame);
            }
            if (p.dist2 < 0) check(sent == face, "every tube submitted whole", name, frame);
            if (!cut && sent == 0 && face > 0) {
                cut = true;
                check(before + face > budget, "a part is left out only past the budget", name, frame);
            }
            if (cut) check(sent == 0, "nothing farther than a left-out part", name, frame);
            if (!cut) check(sent == face, "parts within the budget submitted whole", name, frame);
            before += sent;
        }
        check(covered == tris.size(), "parts cover the triangles", name, frame);
        if (cut) ++budgetCuts;
    }

    // One host frame: the manager update, then the lines built for the view, checked against the live ropes.
    void step(Vec3 move = {0, 0, 0.3f}) {
        const float dt = 1.0f / 30.0f;
        hero = hero + move;
        w.hero(hero, move, 0);
        const WebRopes::Hand hands[2] = {hand(hero + Vec3{-0.6f, 0, 0}), hand(hero)};
        w.update(hands, dt);
        const WebView v = view(hero);
        std::vector<WebTri> tris;
        std::vector<WebPart> parts;
        std::vector<WebLineBuilt> lines;
        std::vector<const wl::Rope*> live;
        w.forEachLive([&](const wl::Rope& r) {
            if (r.count < 2) return;
            live.push_back(&r);
            lines.push_back(mesh.build(r, uint32_t(reinterpret_cast<uintptr_t>(r.pts) % 65535), v, w.cone(r.splat),
                                       uint32_t(lines.size()), tris, parts));
        });
        int ropesLive = 0;
        w.forEachLive([&](const wl::Rope& r) { ropesLive += r.count >= 2; });
        check(lines.size() == size_t(ropesLive), "one line per live rope", name, frame);
        if (int(lines.size()) > maxLines) maxLines = int(lines.size());
        size_t at = 0;
        for (size_t i = 0; i < lines.size(); i++) {
            const WebLineBuilt& l = lines[i];
            const wl::Rope& r = *live[i];
            const uint32_t n = uint32_t(r.count);
            check(l.index == r.index && l.kind == r.kind && l.slot == r.slot, "line is its rope", name, frame);
            check(dist(l.nearEnd, g(r.pts[0])) < 1e-5f && dist(l.farEnd, g(r.pts[n - 1])) < 1e-5f,
                  "line ends are the rope's polyline ends", name, frame);
            check(l.tubeTris > 0, "line has a tube", name, frame);
            check(l.radius == r.width, "tube radius is the rope's width +0x864", name, frame);
            // The tube's vertices: the nearest to each end lies on the end ring (within the radius plus the
            // 16-bit position quantization), and every vertex is within the radius of the polyline's hull.
            float nearMin = 1e9f, farMin = 1e9f;
            for (size_t t = at; t < at + l.tubeTris; t++)
                for (GVec p : {tris[t].a, tris[t].b, tris[t].c}) {
                    nearMin = std::fmin(nearMin, dist(p, l.nearEnd));
                    farMin = std::fmin(farMin, dist(p, l.farEnd));
                }
            const float tol = l.radius * 1.05f + 2e-3f;
            check(nearMin <= tol && farMin <= tol, "tube reaches both ends", name, frame);
            const bool released = (r.flags & 2) != 0;
            check(released == (l.dissolve > 0) || (released && r.released == 0), "dissolve only while released", name,
                  frame);
            if (released && l.dissolve > 0.5f) dissolved = true;
            knots += int(l.knots);
            const WebRopes::Cone* cone = w.cone(r.splat);
            check(cone != nullptr, "rope has its end cone", name, frame);
            check(l.coneTris == 0 || (cone && r.splat_state >= 3), "cone drawn once placed", name, frame);
            if (l.coneTris) ++cones;
            if (r.splat_state == 6) {
                ++settled;
                check(std::fabs(cone->frame.r[3].z - wall) < 1e-3f, "settled cone stands on the wall", name, frame);
                check(std::fabs(r.pts[n - 1].z - wall) < 0.6f && r.pts[n - 1].z <= wall + 1e-3f,
                      "polyline ends on the cone at the wall", name, frame);
            }
            at += l.tubeTris + l.knotTris + l.coneTris;
        }
        check(at == tris.size(), "triangles are the lines'", name, frame);
        // The drawer's budget, and a small one that leaves knots out.
        uint32_t tubes = 0;
        for (const WebLineBuilt& l : lines) tubes += l.tubeTris;
        selected(tris, parts, v, lines, tubes + 3000);
        selected(tris, parts, v, lines, kWebTriBudget);
        // A camera turned away from the ropes that lie wholly behind it: their knots are outside the frustum, dropped.
        Mat4 back{};
        back.r[0] = {1, 0, 0, 0};
        back.r[1] = {0, 1, 0, 0};
        back.r[2] = {0, 0, -1, 0};
        back.r[3] = {hero.x, hero.y + 1.5f, hero.z - 4.0f, 1};
        const WebView away = MakeWebView(back, 50.0f, 16.0f / 9.0f);
        std::vector<WebTri> scratch;
        std::vector<WebPart> scratchParts;
        for (const wl::Rope* r : live) {
            bool behind = true;
            for (int i = 0; i < r->count; i++) behind &= r->pts[i].z > back.r[3].z + 0.5f;
            if (behind) {
                const WebLineBuilt l =
                    mesh.build(*r, uint32_t(reinterpret_cast<uintptr_t>(r->pts) % 65535), away, w.cone(r->splat), 0, scratch,
                               scratchParts);
                culledKnots += int(l.knots) + int(l.coneTris);
            }
        }
        ++frame;
    }
};

void report(const Scene& s, int wantLines) {
    check(s.maxLines == wantLines, "lines at once", s.name, s.frame);
    check(s.knots > 0, "knots placed", s.name, s.frame);
    check(s.culledKnots == 0, "no knots or cones behind the camera", s.name, s.frame);
    check(s.dissolved, "released line dissolves", s.name, s.frame);
    check(s.cones > 0 && s.settled > 0, "cones drawn and settled", s.name, s.frame);
    check(s.budgetCuts > 0, "the small budget left parts out", s.name, s.frame);
    std::printf("%s: %d frames, at most %d lines, %d knots, %d cone frames (%d settled), %d budget cuts\n", s.name,
                s.frame, s.maxLines, s.knots, s.cones, s.settled, s.budgetCuts);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: webdraw_host <high_swings.tst> <webline.tswl2> <MSM2 install>\n");
        return 2;
    }
    std::ifstream f(argv[1], std::ios::binary);
    const std::vector<uint8_t> tst((std::istreambuf_iterator<char>(f)), {});
    if (tst.size() < 8 + 0x780 + 0x10a0 || std::memcmp(tst.data(), "TSTUNE02", 8) != 0)
        throw std::runtime_error(std::string("not a TSTUNE02 tuning file: ") + argv[1]);
    const uint8_t* swing = tst.data() + 8 + 0x780;
    const WebMesh mesh(msm2::LoadWebLook(msm2::assets::Archives(argv[3])));
    Ledges ledges;
    uint32_t rng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};

    {  // Swing: kind 2 from the right hand (the swing engine's acquire and far end), released after 2 s.
        WebRopes w(swing, argv[2], ledges, rng);
        Wall wall(30);
        w.assets(mesh.look(), wall);
        Scene s{"swing", w, mesh, 30.0f};
        uint32_t h = 0;
        w.acquire(&h, 2, 1, 0, 0, 0);
        w.farEntity(h, 0, {4, 12, 30}, false);
        for (int i = 0; i < 60; i++) s.step();
        w.singleHand(h);
        w.release(&h, false, false);
        for (int i = 0; i < 90; i++) s.step();
        report(s, 1);
    }
    {  // Zip: kind 3 (vf27 0x1392010's acquire, user 0x100, far point), dropped 0.25 s after the exit (0x10ebbc0).
        WebRopes w(swing, argv[2], ledges, rng);
        Wall wall(25);
        w.assets(mesh.look(), wall);
        Lines c(w);
        Scene s{"zip", w, mesh, 25.0f};
        uint32_t h = 0;
        c.Acquire(&h, 3, 1, 0, 0x100, 0);
        c.FarPoint(h, {-3, 6, 25});
        for (int i = 0; i < 20; i++) s.step();
        c.DropTogether(h, 0, 0.25f);
        for (int i = 0; i < 90; i++) s.step();
        report(s, 1);
    }
    {  // Two zips: the second shoots 0.65 s after the first was dropped, while the first still falls (peter_jump_zips).
        WebRopes w(swing, argv[2], ledges, rng);
        Wall wall(40);
        w.assets(mesh.look(), wall);
        Lines c(w);
        Scene s{"double zip", w, mesh, 40.0f};
        uint32_t a = 0, b = 0;
        c.Acquire(&a, 3, 1, 0, 0x100, 0);
        c.FarPoint(a, {-3, 6, 40});
        for (int i = 0; i < 12; i++) s.step();
        c.DropTogether(a, 0, 0.25f);
        for (int i = 0; i < 20; i++) s.step();
        c.Acquire(&b, 3, 0, 0, 0x100, 0);
        c.FarPoint(b, {5, 2, 40});
        for (int i = 0; i < 12; i++) s.step();
        c.DropTogether(b, 0, 0.25f);
        for (int i = 0; i < 90; i++) s.step();
        report(s, 2);
    }
    {  // Slingshot: SlingshotLinesFire's two kind-3 strands, slot 0 to the left anchor and slot 1 to the right one,
       // standing (no move), released together (LineRelease 0xab25e0 on both).
        WebRopes w(swing, argv[2], ledges, rng);
        Wall wall(8);
        w.assets(mesh.look(), wall);
        Lines c(w);
        Scene s{"slingshot", w, mesh, 8.0f};
        msm2::abilities::SlingshotProc p{};
        p.left = {-2.5f, 3.0f, 8};
        p.right = {3.5f, 3.0f, 8};
        p.lineTime = 0.1f;
        for (int i = 0; i < 40; i++) {
            msm2::abilities::SlingshotLinesFire(p, float(i) / 30.0f, c);
            s.step({0, 0, 0});
        }
        check(p.linesFired && p.lineLeft && p.lineRight && p.lineLeft != p.lineRight, "two strands acquired", s.name, 0);
        c.Release(&p.lineLeft);
        c.Release(&p.lineRight);
        for (int i = 0; i < 90; i++) s.step({0, 0, 0});
        report(s, 2);
    }
    {  // A dodge's rope event: kind 7 from the left hand, AutoReleaseTime 0.3 s, the wall 4 m ahead of the web end's 6.
        WebRopes w(swing, argv[2], ledges, rng);
        Wall wall(4);
        w.assets(mesh.look(), wall);
        Scene s{"dodge rope", w, mesh, 4.0f};
        w.ropeAttach(0, 0.3f, 0);
        int captured = -1, released = -1;
        for (int i = 0; i < 90; i++) {
            s.step({0, 0, 0});
            w.forEachLive([&](const wl::Rope& r) {
                check(r.kind == 7 && r.slot == 0, "the rope is the event's kind-7 left-hand rope", s.name, i);
                if (captured < 0 && r.splat_state >= 3) {
                    captured = i;
                    check(std::fabs(r.far_local.z - 4.0f) < 1e-3f, "far end captured on the wall", s.name, i);
                }
                if (released < 0 && (r.flags & 2)) released = i;
            });
        }
        check(captured >= 0 && captured <= 3, "the ray captures the wall within 3 frames", s.name, captured);
        check(released >= 8 && released <= 10, "auto release after 0.3 s", s.name, released);
        std::printf("dodge rope: captured at frame %d, released at frame %d\n", captured, released);
        report(s, 1);
    }
    // Dodge ropes whose auto release runs out on each of their first 10 updates. The update the delay runs out in
    // releases the rope and skips its update (UpdateBase's `continue`), so the end cone's sweep or leg rays issued the
    // update before are read two updates after their issue, when MSM2's frame recycle 0x2bf4010 has freed them: Live
    // 0x2beead0 is false and Coll_GetResult null (GTA fuzz seed 14031's `map::at` in air_dodge). Each rope dies.
    for (int k = 1; k <= 10; k++) {
        WebRopes w(swing, argv[2], ledges, rng);
        Wall wall(4);
        w.assets(mesh.look(), wall);
        w.ropeAttach(0, (float(k) - 0.5f) / 30.0f, 0);
        const Vec3 p{0.3f, 1.5f, 0};
        const WebRopes::Hand hands[2] = {{p + Vec3{-0.6f, 0, 0}, p + Vec3{-0.5f, 0, 0}, p + Vec3{-0.6f, 0.01f, 0},
                                          p + Vec3{-0.6f, 0, 6}},
                                         {p, p + Vec3{0.1f, 0, 0}, p + Vec3{0, 0.01f, 0}, p + Vec3{0, 0, 6}}};
        std::string states;
        for (int i = 0; i < 120; i++) {
            w.hero(p, {0, 0, 0}, 0);
            w.update(hands, 1.0f / 30.0f);
            if (i < 12) w.forEachLive([&](const wl::Rope& r) { states += char('0' + r.splat_state); });
        }
        int live = 0;
        w.forEachLive([&](const wl::Rope&) { ++live; });
        check(live == 0, "the released dodge rope dies", "dodge rope delays", k);
        std::printf("dodge rope released on update %d: splat states %s\n", k, states.c_str());
    }
    std::printf("dodge rope delays: 10 ropes released on their updates 1-10\n");
    {  // A finisher's cine web strands (cineweb.h): Kill_v23 at 1.0 s, both strands of the first pair out, the hero at a turned and moved frame.
        const msm2::assets::Archives archives(argv[3]);
        const std::string clip = "characters/hero/hero_spiderman/animations/combat/kill_v23_spiderman.animclip";
        HostCineWebs webs(archives);
        webs.setSpawns(CineWebSpawnsOf(archives.Extract(clip)));
        const float duration = msm2::assets::ClipDuration(msm2::assets::Dat1(archives.Extract(clip)));
        webs.frame(true, msm2::assets::NameHash("Kill_v23"), 1.0f, 1.0f / duration, 1.0f / 60.0f);
        const Mat4 hero{{{0.6f, 0, -0.8f, 0}, {0, 1, 0, 0}, {0.8f, 0, 0.6f, 0}, {12.0f, 3.0f, -7.0f, 1}}};
        const auto& strands = webs.place(hero, [](int, CineWebGuest*) { return false; });
        check(strands.size() == 2, "two strands at 1.0 s", "cine web", int(strands.size()));
        const WebView view = MakeWebView(hero, 50.0f, 16.0f / 9.0f);
        for (const CineWebStrand& st : strands) {
            std::vector<WebTri> tris;
            std::vector<WebPart> parts;
            const WebLineBuilt line = mesh.buildStrand(st, 0, view, tris, parts);
            // The model's strand meshes: the core tube (784 triangles) and the six ribbons round it (13,188); the end cones' 248 are not the strand's.
            check(st.meshes && st.meshes->size() == 2 && tris.size() == 13972 && line.tubeTris == 13972 && line.kind == -1 && parts.size() == 1, "the core and the ribbons, 13,972 triangles",
                  "cine web", int(tris.size()));
            // Every vertex is skinned onto the strand: within the strand's radius of the line through its joints, with 5 mm for the bend between two joints.
            float worst = 0.0f, length = 0.0f;
            for (size_t i = 1; i < st.points.size(); ++i) {
                const Vec3 d = st.points[i] - st.points[i - 1];
                length += std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            }
            for (const WebTri& t : tris) {
                for (const GVec& g : {t.a, t.b, t.c}) {
                    const Vec3 p = toMsm2(g);
                    float best = 1e9f;
                    for (size_t i = 1; i < st.points.size(); ++i) {
                        const Vec3 a = st.points[i - 1], ab = st.points[i] - a, ap = p - a;
                        const float n = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
                        const float u = n > 0.0f ? std::min(1.0f, std::max(0.0f, (ap.x * ab.x + ap.y * ab.y + ap.z * ab.z) / n)) : 0.0f;
                        const Vec3 off{ap.x - ab.x * u, ap.y - ab.y * u, ap.z - ab.z * u};
                        best = std::min(best, std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z));
                    }
                    worst = std::max(worst, best);
                }
            }
            check(worst <= st.radius + 0.005f, "the skinned strand keeps to its joints' line", "cine web", int(worst * 1e4f));
            std::printf("cine web strand %08x: %zu triangles, %.2f m long, radius %.4f m, farthest vertex %.4f m from the joints' line\n", st.driver, tris.size(), length, st.radius, worst);
        }
    }
    {  // The web shell (HostWebBlankets::shell) on a standing ped: the install's FullShell about his torso and arms, cut by the shape texture.
        struct Standing final : WebBlanketWorld {
            bool actor(int, Mat4* m) override {
                if (m) *m = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
                return true;
            }
            bool bone(int, uint32_t locator, Vec3* pos) override {
                // The left arm straight out to the side, the right one down.
                const std::pair<const char*, Vec3> bones[] = {{"igLoc_chest", {0, 1.3f, 0}},          {"igLoc_spine_B", {0, 1.0f, 0}},
                                                              {"igLoc_LF_uparm", {-0.2f, 1.45f, 0}},   {"igLoc_RT_uparm", {0.2f, 1.45f, 0}},
                                                              {"igLoc_LF_loarm", {-0.5f, 1.45f, 0}},   {"igLoc_LF_Hand_Center", {-0.8f, 1.45f, 0}},
                                                              {"igLoc_RT_loarm", {0.2f, 1.15f, 0}},    {"igLoc_RT_Hand_Center", {0.2f, 0.85f, 0}}};
                for (const auto& b : bones)
                    if (locator == msm2::assets::NameHash(b.first)) return *pos = b.second, true;
                return false;
            }
            bool ray(const Vec3&, const Vec3&, Vec3*, Vec3*, int*) override { return false; }
        } standing;
        const msm2::assets::Archives archives(argv[3]);
        HostWebBlankets shells(archives);
        shells.shell(1, {0.0f, 1.3f, 0.0f});
        shells.frame(false, 0.0f, 1.0f / 60.0f, {2.0f, 0.0f, 0.0f}, standing);
        check(shells.sheets().size() == 1, "an impact web on a ped a web shot hit", "web shell", int(shells.sheets().size()));
        if (shells.sheets().size() == 1) {
            const Mat4 front{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 1.3f, -4, 1}}};
            const WebView view = MakeWebView(front, 50.0f, 16.0f / 9.0f);
            std::vector<WebTri> tris;
            std::vector<WebPart> parts;
            WebBlanketSheet geometry = shells.sheets()[0];
            geometry.radius = 0.0f;  // every piece: the geometry checks below are of the whole shell
            mesh.buildBlanket(geometry, 0, view, tris, parts);
            Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
            for (const WebTri& t : tris)
                for (const GVec& g : {t.a, t.b, t.c}) {
                    const Vec3 p = toMsm2(g);
                    low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)}, high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
                }
            // The shell's 8,934 triangles, each one piece; about the torso, and out along the raised left arm: the forearm's joint is on the ped's elbow
            // and the wrist's on the line to his hand.
            const auto jointAt = [&](const char* name) {
                const WebBlanketSheet& sh = shells.sheets()[0];
                for (size_t i = 0; i < sh.model->joints.size(); ++i)
                    if (sh.model->joints[i].name == name) return Vec3{sh.joints[i].r[3].x, sh.joints[i].r[3].y, sh.joints[i].r[3].z};
                return Vec3{};
            };
            const Vec3 elbow = jointAt("LF_loarm"), wrist = jointAt("LF_wrist"), down = jointAt("RT_wrist");
            check(tris.size() > 150 && tris.size() <= kShellTexturedMax - 20 && low.y > 0.3f && high.y < 1.95f && low.z > -0.6f && high.z < 0.6f && high.x < 0.6f,
                  "the shell's pieces lie about the torso", "web shell", int(tris.size()));
            check(std::fabs(elbow.x + 0.5f) < 1e-3f && std::fabs(elbow.y - 1.45f) < 1e-3f && wrist.x < -0.6f && std::fabs(wrist.y - 1.45f) < 2e-3f && std::fabs(wrist.z) < 2e-3f &&
                      std::fabs(down.x - 0.2f) < 2e-3f && down.y < 1.0f && low.x < -0.5f,
                  "the shell's arms go with the ped's: the left out to the side, the right down", "web shell", int(low.x * -1000.0f));
            // The build-up (webblanket.h): a shell that is building up draws the pieces within its radius of the first hit's point (the chest here), the edge ragged; those are
            // pieces of the whole shell, and a wider radius draws more.
            const WebBlanketSheet& thin = shells.sheets()[0];
            const std::vector<WebTri>& allTris = tris;
            std::vector<WebTri> patch;
            std::vector<WebPart> patchParts;
            mesh.buildBlanket(thin, 0, view, patch, patchParts);
            const float share = float(patch.size()) / float(allTris.size());
            check(thin.grow > 0.2f && thin.grow < 0.27f && thin.radius > 0.2f && thin.radius < 0.4f && share > 0.05f && share < 0.5f,
                  "the first hit's shell draws a patch about the first hit, a fraction of the whole shell's pieces", "web shell", int(share * 1000.0f));
            float farthest = 0.0f;
            int outside = 0;
            for (const WebTri& t : patch) {
                const Vec3 q = toMsm2(t.a);
                farthest = std::max(farthest, std::sqrt((q.x - thin.centre.x) * (q.x - thin.centre.x) + (q.y - thin.centre.y) * (q.y - thin.centre.y) + (q.z - thin.centre.z) * (q.z - thin.centre.z)));
                bool found = false;
                for (const WebTri& a : allTris)
                    if (a.a.x == t.a.x && a.a.y == t.a.y && a.a.z == t.a.z && a.b.x == t.b.x && a.c.z == t.c.z) {
                        found = true;
                        break;
                    }
                outside += !found;
            }
            check(outside == 0, "every piece of the patch is one of the whole shell's", "web shell", outside);
            check(farthest < thin.radius * 1.25f + 0.1f + 2.0f * kShellCell && std::fabs(thin.centre.y - 1.3f) < 1e-3f, "no piece of the patch lies beyond its radius (ragged by a quarter, and a piece's vertex lies off its centre)", "web shell", int(farthest * 1000.0f));
            {  // The look (webmesh.h kShell*): every triangle whole with the shape texture's uv and a colour lit by the sun between the shade and the light blue-white.
                size_t textured = 0, inRange = 0;
                float minLit = 1e9f, maxLit = -1e9f;
                const auto facingSun = [](const WebTri& t) {  // the unit normal's dot with the sun (the eye-facing winding, so the sign is the side the eye sees)
                    const Vec3 a = toMsm2(t.a), b = toMsm2(t.b), c = toMsm2(t.c);
                    const Vec3 n = cross(b - a, c - a);
                    const Vec3 sun = toMsm2(GVec{kShellSun[0], kShellSun[1], kShellSun[2]});
                    return dot(n, sun) / length(n) / length(sun);
                };
                for (const WebTri& t : tris) {
                    textured += t.textured;
                    bool ok = true;
                    for (int k = 0; k < 3; ++k) {
                        ok = ok && t.rgb[k] >= kShellShade[k] && t.rgb[k] <= kShellLight[k];
                        ok = ok && std::fabs(t.uv[k][0]) < 4.0f && std::fabs(t.uv[k][1]) < 4.0f;
                    }
                    inRange += ok;
                    const float facing = facingSun(t);
                    if (facing > 0.6f) minLit = std::min(minLit, float(t.rgb[0]));
                    if (facing < -0.6f) maxLit = std::max(maxLit, float(t.rgb[0]));
                }
                size_t nLight = 0, nDark = 0;
                for (const WebTri& t : tris) nLight += facingSun(t) > 0.6f, nDark += facingSun(t) < -0.6f;
                check(textured == tris.size() && inRange == tris.size(), "the shell's triangles are all drawn whole with uv, in a lit colour between the shade and the light", "web shell look", int(textured));
                check(nLight > 10 && nDark > 10 && minLit > maxLit, "triangles facing the sun are all lighter than those facing away", "web shell look", int(minLit - maxLit));
            }
            WebBlanketSheet wider = thin;
            wider.radius = 1.0f;
            std::vector<WebTri> widerTris;
            std::vector<WebPart> widerParts;
            mesh.buildBlanket(wider, 0, view, widerTris, widerParts);
            check(widerTris.size() > patch.size() * 2 && widerTris.size() < allTris.size(), "a wider patch draws more of the shell's pieces", "web shell", int(widerTris.size()));
            std::printf("web shell: %zu of 8934 pieces drawn, x %.2f .. %.2f, y %.2f .. %.2f, z %.2f .. %.2f (chest at 0, 1.3, 0)\n", tris.size(), low.x, high.x, low.y, high.y, low.z, high.z);
            {  // The crash guard (drawbudget.h, docs/log/claude-robust.md): GTA crashed above ~800 textured polys in a frame, so however many shells are in view, and
               // whatever else submits textured polys, the frame's sum stays within 500 (a literal here: the measured limit, not the code's constant).
                shells.shell(2, {0.0f, 1.3f, 0.0f});
                shells.shell(3, {0.0f, 1.3f, 0.0f});
                shells.frame(false, 0.0f, 1.0f / 60.0f, {2.0f, 0.0f, 0.0f}, standing);
                for (size_t count = 1; count <= 3 && count <= shells.sheets().size(); ++count) {
                    std::vector<WebTri> all;
                    std::vector<WebPart> allParts;
                    std::vector<WebLineBuilt> allLines;
                    for (size_t k = 0; k < count; ++k) {
                        WebBlanketSheet whole = shells.sheets()[k];
                        whole.radius = 0.0f;
                        allLines.push_back(mesh.buildBlanket(whole, uint32_t(k), view, all, allParts));
                    }
                    std::vector<uint32_t> chosen, submitted;
                    SelectWebTris(all, allParts, toGta(view.eye), kWebTriBudget, allLines, chosen);
                    uint32_t seen = 0;
                    for (uint32_t t : chosen) seen += all[t].textured;
                    FrameBudget budget(kTexturedFrameCap);
                    const int frame = int(count);
                    CapTextured(all, chosen, true, std::min({seen, kShellTexturedMax, budget.left(frame)}), submitted);
                    uint32_t textured = 0;
                    for (uint32_t t : submitted) textured += all[t].textured;
                    budget.take(frame, textured);
                    std::printf("web shells: %zu in view, %u textured polys facing the eye, %u submitted\n", count, seen, textured);
                    check(count == 1 || seen > 500, "more than one shell in view has more textured polys than the limit before the cap", "textured cap", int(seen));
                    check(textured <= 500, "the drawer submits at most 500 textured polys in a frame with this many shells", "textured cap", int(textured));
                    check(count == 1 ? textured == seen : textured >= 300, "one shell whole; two or three still draw (thinned), not dropped", "textured cap", int(textured));
                    // The spider sense's drops take what the shells left, nothing more (threats.cpp): the frame's sum.
                    uint32_t extra = 0;
                    while (budget.take(frame, 4) == 4) extra += 4;
                    check(textured + extra <= 500 && budget.used(frame) <= 500, "shells and the sense's drops together: at most 500 in the frame", "textured cap", int(textured + extra));
                    check(texturedBudget().cap() <= 500 && kShellTexturedMax <= 500, "the shared cap is the measured limit", "textured cap", int(texturedBudget().cap()));
                }
                // A frame is a budget of its own; a new frame starts empty; the thinning keeps what fits.
                FrameBudget b(10);
                check(b.take(1, 7) == 7 && b.take(1, 7) == 3 && b.take(1, 1) == 0 && b.take(2, 4) == 4 && b.left(2) == 6 && b.left(3) == 10, "FrameBudget: per frame, never above its cap", "textured cap", int(b.left(2)));
                check(ThinEvery(0, 5) == 1 && ThinEvery(5, 5) == 1 && ThinEvery(6, 5) == 2 && ThinEvery(1500, 500) == 3 && ThinEvery(1501, 500) == 4 && ThinEvery(9, 0) == 0, "ThinEvery", "textured cap", int(ThinEvery(1501, 500)));
                // Without the texture dictionary none of the shell is submitted, the rope and the pieces of the blankets are.
                std::vector<WebTri> mixed(3);
                mixed[1].textured = true;
                std::vector<uint32_t> sel;
                CapTextured(mixed, {0, 1, 2}, false, 500, sel);
                check(sel.size() == 2 && sel[0] == 0 && sel[1] == 2, "texture not loaded: the textured triangle is left out only", "textured cap", int(sel.size()));
            }
        }
    }
    {  // A web blanket (webblanket.h) on a victim lying on a flat floor: the sheet's pieces the net covers.
        struct Floor final : WebBlanketWorld {
            bool actor(int, Mat4* m) override {
                if (m) *m = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, -1, 0, 1}}};  // the centre defaults to 1 m above the actor's origin: on the floor here
                return true;
            }
            bool bone(int, uint32_t, Vec3*) override { return false; }
            bool ray(const Vec3& from, const Vec3& to, Vec3* hit, Vec3* normal, int* entity) override {
                *entity = 0;
                const float k = from.y / (from.y - to.y);
                *hit = {from.x + (to.x - from.x) * k, 0.0f, from.z + (to.z - from.z) * k};
                *normal = {0.0f, 1.0f, 0.0f};
                return from.y > 0.0f && to.y < 0.0f;
            }
        } floor;
        const msm2::assets::Archives archives(argv[3]);
        HostWebBlankets blankets(archives);
        // Thrown straight down (a wall blanket's direction is its surface's normal), so that every joint's ray meets the floor and the sheet lies flat;
        // 14 frames on (0.23 s) the joints have flown to their places and the blanket, with no joint on a body, has not yet begun to dissolve.
        blankets.wall(1, {0.0f, 1.0f, 0.0f}, {2.0f, 0.0f, 0.0f}, floor);
        for (int fr = 0; fr < 14; ++fr) blankets.frame(false, 0.0f, 1.0f / 60.0f, {2.0f, 0.0f, 0.0f}, floor);
        check(blankets.sheets().size() == 1, "a blanket thrown onto the floor", "web blanket", int(blankets.sheets().size()));
        if (blankets.sheets().size() == 1) {
            const Mat4 above{{{1, 0, 0, 0}, {0, 0, -1, 0}, {0, -1, 0, 0}, {0, 6, 0, 1}}};  // looking down from 6 m
            const WebView view = MakeWebView(above, 50.0f, 16.0f / 9.0f);
            std::vector<WebTri> tris;
            std::vector<WebPart> parts;
            const WebLineBuilt line = mesh.buildBlanket(blankets.sheets()[0], 0, view, tris, parts);
            // The sheet's 1,600 triangles in 36 pieces each; the net covers under a tenth of the texture, a piece is kept from 12 % cover on.
            float area = 0.0f, reach = 0.0f, lowest = 1e9f, highest = -1e9f, alpha = 0.0f, longest = 0.0f;
            for (const WebTri& t : tris) {
                const Vec3 a = toMsm2(t.a), ab = toMsm2(t.b) - a, ac = toMsm2(t.c) - a, bc = ac - ab;
                const Vec3 n{ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x};
                area += 0.5f * std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
                alpha += 1.0f - t.dissolve;
                for (const Vec3& e : {ab, ac, bc}) longest = std::max(longest, std::sqrt(e.x * e.x + e.y * e.y + e.z * e.z));
                for (const GVec& g : {t.a, t.b, t.c}) {
                    const Vec3 p = toMsm2(g);
                    reach = std::max({reach, std::fabs(p.x), std::fabs(p.z)});
                    lowest = std::min(lowest, p.y), highest = std::max(highest, p.y);
                }
            }
            const float whole = 2.0f * 2.75f * 2.75f;  // the sheet has two layers
            check(line.kind == -2 && parts.size() == 1 && tris.size() == line.tubeTris && tris.size() > 3000 && tris.size() < 30000, "the net's pieces, a part of the sheet's 57,600", "web blanket",
                  int(tris.size()));
            check(area > 0.04f * whole && area < 0.45f * whole, "the pieces kept are a part of the sheet's area", "web blanket", int(1000.0f * area / whole));
            // The host's lift (0.02) over the floor and up to CenterJointNudge (0.075) and the sheet's own relief (0.037 m, its joints' matrices are not scaled) over it; no piece is
            // torn: the model's joint r<j>_c<i> has the component's joint (i, j) (0x16ca510's name table), with the two exchanged the longest edge is 0.060 m.
            check(reach <= 1.376f && lowest >= 0.02f && highest <= 0.02f + 0.075f + 0.037f + 1e-3f && longest < 0.05f, "the pieces lie within the blanket's square on the floor, none torn", "web blanket",
                  int(reach * 1000.0f));
            std::printf("web blanket: %zu of 57600 pieces drawn, %.1f %% of the sheet's area, mean alpha %.2f of the web's, within %.3f m of the centre, %.3f .. %.3f m over the floor, longest edge %.3f m\n", tris.size(),
                        100.0f * area / whole, tris.empty() ? 0.0f : alpha / float(tris.size()), reach, lowest, highest, longest);
        }
    }
    {  // The drawer's rule over its budget (SelectWebTris): a rope, three web shells and two web blankets, 53,500 triangles facing the eye, into 40,000.
        std::vector<WebTri> tris;
        std::vector<WebPart> parts;
        std::vector<WebLineBuilt> lines;
        const GVec eye{0.0f, 0.0f, 10.0f};
        // A line of `count` triangles facing the eye, `away` metres from it.
        const auto add = [&](int32_t kind, uint32_t count, float away) {
            WebLineBuilt line{};
            line.index = uint16_t(lines.size()), line.kind = kind;
            parts.push_back({uint32_t(lines.size()), uint32_t(tris.size()), count, kind == kSheetKind ? away * away : -1.0f});
            for (uint32_t i = 0; i < count; ++i) tris.push_back({{0, 0, 10.0f - away}, {1, 0, 10.0f - away}, {0, 1, 10.0f - away}, 0.0f});
            lines.push_back(line);
        };
        add(0, 500, 3.0f);                // the hero's web line
        add(kSheetKind, 15000, 4.0f);     // a blanket near
        add(kSheetKind, 7000, 5.0f);      // three shells
        add(kSheetKind, 7000, 9.0f);
        add(kSheetKind, 15000, 12.0f);    // a blanket far
        add(kSheetKind, 7000, 20.0f);
        std::vector<uint32_t> out;
        SelectWebTris(tris, parts, eye, kWebTriBudget, lines, out);
        // 39,500 left for five sheets: the shells fit an equal share (7,900) whole; the two blankets share the 18,500 left, every second piece each.
        check(out.size() <= kWebTriBudget && lines[0].drawnTris == 500, "the rope whole, within the budget", "budget", int(out.size()));
        check(lines[2].drawnTris == 7000 && lines[3].drawnTris == 7000 && lines[5].drawnTris == 7000, "the three shells whole, the farthest too", "budget", int(lines[5].drawnTris));
        check(lines[1].drawnTris == 7500 && lines[4].drawnTris == 7500, "the two blankets thinned to every second piece, none dropped", "budget", int(lines[4].drawnTris));
        std::printf("budget: 53,500 facing triangles into %u: %zu drawn (rope %u; sheets nearest first %u %u %u %u %u)\n", kWebTriBudget, out.size(), lines[0].drawnTris, lines[1].drawnTris,
                    lines[2].drawnTris, lines[3].drawnTris, lines[4].drawnTris, lines[5].drawnTris);
        // Under the budget nothing is thinned.
        SelectWebTris(tris, parts, eye, 60000, lines, out);
        check(out.size() == 51500, "under the budget every sheet whole", "budget", int(out.size()));
        // Six blankets: each a sixth of what the rope leaves.
        tris.clear(), parts.clear(), lines.clear();
        add(0, 500, 3.0f);
        for (int i = 0; i < 6; ++i) add(kSheetKind, 15000, 4.0f + float(i));
        SelectWebTris(tris, parts, eye, kWebTriBudget, lines, out);
        bool even = out.size() <= kWebTriBudget;
        for (int i = 1; i <= 6; ++i) even = even && lines[size_t(i)].drawnTris == 5000;
        check(even, "six blankets: every third piece of each", "budget", int(out.size()));
    }
    std::printf(g_fail ? "FAIL %d of %d checks\n" : "PASS %d checks\n", g_fail ? g_fail : g_checks, g_checks);
    return g_fail ? 1 : 0;
}

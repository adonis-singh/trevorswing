// The GTA host's web lines (gta/plugin/src/msm2host/webropes.cpp) on the host's tuning: a swing line (kind 2,
// HeroSwingConfig +0x280) and a zip line (kind 3, +0x448) shot from a moving hand at a fixed point reach it, stay
// finite and leave the hand; released, they die; the corner line (kind 1, +0x7d8) reaches its point; a far end on a
// moving LedgePath entity follows it; a line on a RopeConfig asset reaches its point; a config or asset that is not
// one of webline.tswl2's fails.
//   webropes_host <high_swings.tst> <webline.tswl2>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "coords.h"
#include "msm2/ledge.h"
#include "webropes.h"

using namespace msm2host;

namespace {

int g_fail = 0;

void check(bool ok, const char* what, int frame) {
    if (ok) return;
    std::printf("FAIL %s (frame %d)\n", what, frame);
    ++g_fail;
}

// One LedgePath entity, handle 5.
struct Ledges final : msm2::ledge::RefLookup {
    msm2::ledge::CurveXform x{};
    const msm2::ledge::CurveXform* resolve(uint64_t handle, Vec3* jointOffset) override {
        *jointOffset = {0, 0, 0};
        return handle == 5 ? &x : nullptr;
    }
};

WebRopes::Hand handAt(Vec3 p) { return {p, p + Vec3{0.1f, 0, 0}, p + Vec3{0, 0.01f, 0}}; }

struct Live {
    int ropes = 0;
    bool finite = true;
    Vec3 first{}, last{};
};

Live live(const WebRopes& w) {
    Live l;
    w.forEach([&](const Vec3* pts, uint32_t n) {
        ++l.ropes;
        for (uint32_t i = 0; i < n; i++) l.finite &= std::isfinite(pts[i].x) && std::isfinite(pts[i].y) && std::isfinite(pts[i].z);
        l.first = pts[0];
        l.last = pts[n - 1];
    });
    return l;
}

// One hand's line to `anchor` for `on` frames, then released for 3 s: the swing's (kind 2) through the swing
// engine's calls (0x132ee00: acquire, far end; the processor OnExit's single hand and release), the zip's (kind 3)
// through vf27 0x1392010's acquire and far point and the OnExit release.
void line(WebRopes& w, bool swing, int hand, Vec3 anchor, int on) {
    const float dt = 1.0f / 30.0f;
    const Vec3 move{0, 0, 0.3f};
    Vec3 p{0.3f, 1.5f, 0};
    int arrived = -1;
    uint32_t h = 0;
    for (int f = 0; f < on + 90; f++) {
        if (f == 0 && swing) {
            check(w.acquire(&h, 2, hand, 0, 0, 0), "swing line acquired", f);
            w.farEntity(h, 0, anchor, false);
        } else if (f == 0) {
            check(w.acquire(&h, 3, hand, 0, 0x100, 0), "zip line acquired", f);
            w.farPoint(h, anchor);
        } else if (f == on) {
            if (swing) w.singleHand(h);
            w.release(&h, false, false);
        }
        p = p + move;
        w.hero(p, move, 0);
        WebRopes::Hand h[2] = {handAt(p + Vec3{-0.6f, 0, 0}), handAt(p)};
        w.update(h, dt);
        const Live l = live(w);
        check(l.finite, "finite polyline", f);
        if (f < on) {
            check(l.ropes == 1, "one live rope while shot", f);
            check(length(l.first - h[hand].webStart) < 1.0f, "near end at the hand", f);
            if (arrived < 0 && length(l.last - anchor) < 0.01f) arrived = f;
        }
        if (f >= on + 75) check(l.ropes == 0, "released rope dies (release_time 2 s, 2.25 s)", f);
    }
    check(arrived >= 0 && arrived < 30, "far end reaches the anchor within 1 s", arrived);
    std::printf("%s line: far end at the anchor from frame %d\n", swing ? "swing" : "zip", arrived);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: webropes_host <high_swings.tst> <webline.tswl2>\n");
        return 2;
    }
    std::ifstream f(argv[1], std::ios::binary);
    const std::vector<uint8_t> tst((std::istreambuf_iterator<char>(f)), {});
    if (tst.size() < 8 + 0x780 + 0x10a0 || std::memcmp(tst.data(), "TSTUNE02", 8) != 0)
        throw std::runtime_error(std::string("not a TSTUNE02 tuning file: ") + argv[1]);
    const uint8_t* swing = tst.data() + 8 + 0x780;  // HeroSwingConfig, after the magic and the tracker

    Ledges ledges;
    uint32_t rng[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};
    WebRopes w(swing, argv[2], ledges, rng);
    line(w, true, 1, {4, 30, 12}, 60);
    line(w, false, 0, {-6, 3, 25}, 40);

    // The wall run corner's line: kind 1 with WallRunCornerRopeConfig +0x7d8, from the right hand.
    const WebRopes::Hand hands[2] = {handAt({0, 1, 0}), handAt({0.6f, 1, 0})};
    const Vec3 corner{3, 4, 6};
    uint32_t h = 0;
    int arrived = -1;
    for (int f = 0; f < 30; f++) {
        check(w.acquire(&h, 1, 1, w.config(0x7d8), 0, 0), "corner line acquired", f);
        w.farPoint(h, corner);
        w.update(hands, 1.0f / 30.0f);
        const Live l = live(w);
        check(l.finite && l.ropes == 1, "one finite corner line", f);
        if (arrived < 0 && length(l.last - corner) < 0.01f) arrived = f;
    }
    check(arrived >= 0, "corner line reaches its point", arrived);
    std::printf("corner line: far end at the point from frame %d\n", arrived);
    w.release(&h, true, false);

    // The point launch's line: a far end on a LedgePath entity (handle 5, turned 90 deg about up) that moves
    // follows it.
    ledges.x.m = {{{0, 0, -1, 0}, {0, 1, 0, 0}, {1, 0, 0, 0}, {10, 2, 5, 1}}};
    ledges.x.f5c = 4u << 24;
    const Vec3 target{12, 6, 9}, origin{10, 2, 5};
    uint32_t zip = 0;
    check(w.acquire(&zip, 3, 0, 0, 0, 0), "launch line acquired", 0);
    w.farEntity(zip, 5, target, false);
    float off = 1;
    for (int f = 0; f < 30; f++) {
        ledges.x.m.r[3].x = 10 + 0.1f * f;
        w.update(hands, 1.0f / 30.0f);
        const Live l = live(w);
        const Vec3 moved{ledges.x.m.r[3].x, ledges.x.m.r[3].y, ledges.x.m.r[3].z};
        off = length(l.last - (target + (moved - origin)));
        check(l.finite && l.ropes == 1, "one finite launch line", f);
    }
    check(off < 0.01f, "launch line's far end follows its entity", 30);
    std::printf("launch line: far end %.4f m from the moved entity point\n", off);
    w.release(&zip, true, false);

    // A StartWebLineEvent line on its RopeConfig asset (RopeConfig_PerchToPerch, the point launch clips') reaches its
    // point; an id that is not one of the three assets fails.
    uint32_t perch = 0;
    arrived = -1;
    for (int f = 0; f < 30; f++) {
        check(w.acquire(&perch, 3, 0, w.asset(0x886d55d0161a3ea6), 0, 0), "asset line acquired", f);
        w.farPoint(perch, corner);
        w.update(hands, 1.0f / 30.0f);
        const Live l = live(w);
        check(l.finite && l.ropes == 1, "one finite asset line", f);
        if (arrived < 0 && length(l.last - corner) < 0.01f) arrived = f;
    }
    check(arrived >= 0, "asset line reaches its point", arrived);
    std::printf("asset line: far end at the point from frame %d\n", arrived);
    w.release(&perch, true, false);
    bool unknown = false;
    try {
        w.asset(0x1234);
    } catch (const std::runtime_error&) {
        unknown = true;
    }
    check(unknown, "an asset outside webline.tswl2 fails", 0);

    uint32_t bad = 0;
    w.acquire(&bad, 1, 1, w.config(0x0), 0, 0);
    w.farPoint(bad, corner);
    bool threw = false;
    try {
        w.update(hands, 1.0f / 30.0f);
    } catch (const std::runtime_error& e) {
        threw = std::strstr(e.what(), "+0x0 ") != nullptr;
    }
    check(threw, "a config outside webline.tswl2 fails", 0);

    std::printf(g_fail ? "FAIL %d checks\n" : "PASS\n", g_fail);
    return g_fail ? 1 : 0;
}

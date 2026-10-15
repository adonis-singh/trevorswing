// Where the web grab's lines end (the user, 2026-10-15, on the grab from mid-air off a roof: "the webs attached to the ground, not to the subject ... this also happens when I'm
// very close to the target, it attaches web to the ground next to them"). The whole traversal over the pedrig floor with the web drawer's assets on (so the ropes cast their end
// sweeps and rays as in GTA), Y held at an unarmed ped: for each frame of the line fire and of the web throw the far end of every rope that is out, against the ped's body.
//   weblineend_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
#include "ped_world.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {

// How far a point is from the ped's body: its vertical axis from the feet to 1.8 m (the capsule's axis; the ped stands on y = 0 in the rig).
float FromBody(const Vec3& p, const Vec3& ped) {
    const float dy = std::fmax(std::fmax(p.y - ped.y - 1.8f, ped.y - p.y), 0.0f);
    return std::sqrt((p.x - ped.x) * (p.x - ped.x) + dy * dy + (p.z - ped.z) * (p.z - ped.z));
}

struct Ends {
    int ropeFrames = 0;      // frames of the grab (line fire, web throw) with a rope out
    float worst = 0.0f;      // the largest distance of a rope's far end from the body, held or let go
    float worstBelow = 0.0f; // the lowest a far end was below the feet
    int onGround = 0;        // rope-frames whose far end is on the floor (y < 0.05) and more than 0.4 m from the body's axis
    int lost = 0;            // rope-frames with a zero far end
    int maxRopes = 0, maxPerHand = 0;
};

Ends Measure(const Result& r) {
    Ends e;
    for (const Result::RopeFrame& f : r.ropeLog) {
        if (f.state != "web_line_fire" && f.state != "web_whip" && f.state != "synced_throw") continue;
        int per[11]{};
        int n = 0;
        for (const Result::RopeFrame::Rope& p : f.ropes) {
            if (p.far.x == 0.0f && p.far.y == 0.0f && p.far.z == 0.0f) {
                ++e.lost;
                continue;
            }
            const float d = FromBody(p.far, f.ped);
            e.worst = std::fmax(e.worst, d);
            e.worstBelow = std::fmax(e.worstBelow, f.ped.y - p.far.y);
            e.onGround += p.far.y < 0.05f && d > 0.4f;
            ++n, ++per[std::min(std::max(p.slot, 0), 10)];
        }
        e.ropeFrames += n > 0;
        e.maxRopes = std::max(e.maxRopes, n);
        e.maxPerHand = std::max(e.maxPerHand, *std::max_element(per, per + 11));
    }
    return e;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: weblineend_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    static const msm2::WebLook look = msm2::LoadWebLook(msm2::assets::Archives(argv[3]));
    Script held;
    held.yFrames = 96, held.frames = 480, held.look = &look;
    const bool trace = argc > 5;  // weblineend_host ... trace: every rope of every frame of the grab
    const auto show = [trace](const char* what, const Result& r, const Ends& e) {
        std::printf("      %s: %s\n        rope frames %d, most %d at once (%d on a hand), farthest from the body %.2f m, lowest below the feet %.2f m, on the floor away from it %d, zero ends %d\n", what,
                    r.sequence().c_str(), e.ropeFrames, e.maxRopes, e.maxPerHand, e.worst, e.worstBelow, e.onGround, e.lost);
        if (!trace) return;
        int i = 0;
        for (const Result::RopeFrame& f : r.ropeLog) {
            if (f.state == "web_line_fire" || f.state == "web_whip")
                if (i++ % 10 == 0)
                    for (const Result::RopeFrame::Rope& p : f.ropes)
                        std::printf("          %-13s hero y %.2f ped %.2f %.2f %.2f slot %d %s ent %x joint %x captured %d cap %.2f %.2f %.2f far %.2f %.2f %.2f\n", f.state.c_str(), f.hero.y, f.ped.x, f.ped.y, f.ped.z, p.slot,
                                    p.released ? "let go" : "held", p.entity, p.joint, p.wasCaptured, p.captured.x, p.captured.y, p.captured.z, p.far.x, p.far.y, p.far.z);
        }
    };
    for (const float dist : {1.0f, 1.5f, 2.0f, 3.0f, 5.0f, 10.0f}) {
        PedWorld w;
        w.ped[7].m = PedAt(0, dist);
        const Result r = Run(argv, w, held);
        const std::string name = "Y held, unarmed ped " + std::to_string(int(dist * 10)) + " dm ahead";
        show(name.c_str(), r, Measure(r));
    }
    for (const float height : {4.0f, 10.0f}) {
        PedWorld w;
        w.ped[7].m = PedAt(0, height + 4.0f);
        Script sc = held;
        sc.yFrames = 30, sc.frames = 1000, sc.startHeight = height + 25.0f, sc.yFrom = 79;
        const Result r = Run(argv, w, sc);
        const std::string name = "Y held in free fall ~" + std::to_string(int(height)) + " m up, ped ahead";
        show(name.c_str(), r, Measure(r));
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}

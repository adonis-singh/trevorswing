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
    float centreOff = 0.0f, neckOff = 0.0f;  // the held lines' ends against their points on the ped: the bounds centre (right hand) and the neck (left), whichever way it is swung
};

Ends Measure(const Result& r) {
    Ends e;
    for (const Result::RopeFrame& f : r.ropeLog) {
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
            if (!p.released) {
                const Vec3 want{f.ped.x, f.ped.y + (p.slot == 1 ? 0.915f : 1.5f), f.ped.z};  // the carried ped's centre sits 0.07 m over its rest height (kPedHold)
                const float off = std::sqrt((p.far.x - want.x) * (p.far.x - want.x) + (p.far.y - want.y) * (p.far.y - want.y) + (p.far.z - want.z) * (p.far.z - want.z));
                (p.slot == 1 ? e.centreOff : e.neckOff) = std::fmax(p.slot == 1 ? e.centreOff : e.neckOff, off);
            }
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
        std::fprintf(stderr, "usage: weblineend_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [trace]\n");
        return 2;
    }
    GameMxcsr game;
    static const msm2::WebLook look = msm2::LoadWebLook(msm2::assets::Archives(argv[3]));
    const bool trace = argc > 5;  // every rope of every tenth frame of the grab
    Script held;
    held.yFrames = 96, held.frames = 480, held.look = &look;
    const auto show = [trace](const char* what, const Result& r, const Ends& e) {
        std::printf("      %s: %s\n        rope frames %d, most %d at once (%d on a hand); farthest from the body %.2f m, the bounds-centre line off its point by %.2f m, the neck line by %.2f m, on the floor away from the "
                    "body %d, zero ends %d\n", what, r.sequence().c_str(), e.ropeFrames, e.maxRopes, e.maxPerHand, e.worst, e.centreOff, e.neckOff, e.onGround, e.lost);
        if (!trace) return;
        int i = 0;
        for (const Result::RopeFrame& f : r.ropeLog)
            if ((f.state == "web_line_fire" || f.state == "web_whip") && i++ % 10 == 0)
                for (const Result::RopeFrame::Rope& p : f.ropes)
                    std::printf("          %-13s hero y %.2f ped %.2f %.2f %.2f slot %d %s ent %x joint %x captured %d cap %.2f %.2f %.2f far %.2f %.2f %.2f\n", f.state.c_str(), f.hero.y, f.ped.x, f.ped.y,
                                f.ped.z, p.slot, p.released ? "let go" : "held", p.entity, p.joint, p.wasCaptured, p.captured.x, p.captured.y, p.captured.z, p.far.x, p.far.y, p.far.z);
    };
    // Every line of the grab ends on the ped (the user, 2026-10-15: "the webs attached to the ground, not to the subject ... this also happens when I'm very close to the target, it
    // attaches web to the ground next to them"): held, the bounds-centre line (the right hand's) is on the ped's bounds centre and the neck line (the left's) on its neck, wherever
    // the ped is swung; let go (they die 2 s after the throw) they still end within the body. MSM2's end query is restricted to the line's entity, so the ground or a wall behind
    // the ped cannot take the end; before, any line pointing steeply down (a ped within about 2 m, the hero above it) was captured on the floor 1 m or more past the ped and stayed
    // there while the ped was swung up to the hero's height and round.
    // upright: the ped is carried standing (the ground's throw), so its bounds centre is 0.915 m over its origin. The air throw's counterpart (WebSling_ThrowDown) curls and
    // arches the ped and its bounds centre rises with the pose (up to 0.35 m in the bake of 2026-10-22, the ped's matrix upright throughout): there the bounds-centre line is held
    // to the body (worst), the neck line, on a joint, still to its point.
    const auto onPed = [](const Result& r, const Ends& e, const std::string& name, bool upright) {
        Check(r.after("web_line_fire", "web_whip") && e.ropeFrames > 100 && e.maxRopes == 2 && e.maxPerHand == 1, name + ": the grab, two lines, one a hand: " + r.sequence());
        // In the air the person is pushed off the web end to clear the hero's body (bodyclear.h, up to 0.45 m), and the line's end stays on its point: 0.33 m in the rig;
        // live the farthest end was 0.44 m from the body before and after that push (bef11 / fin6-20261022, docs/log/claude-airbody.md "Lead review").
        const float bodyTol = upright ? 0.3f : 0.35f;
        Check(e.worst < bodyTol, name + ": every line, let go ones too, ends within the ped's body (" + std::to_string(e.worst) + " m)");
        Check((!upright || e.centreOff < 0.2f) && e.neckOff < 0.2f, name + ": the right hand's line stays on the bounds centre (" + std::to_string(e.centreOff) + " m off), the left's on the neck (" + std::to_string(e.neckOff) + " m)");
        Check(e.onGround == 0 && e.lost == 0, name + ": no line ends on the floor away from the body, none lost");
    };
    for (const float dist : {1.0f, 1.5f, 2.0f, 3.0f, 5.0f, 10.0f}) {
        PedWorld w;
        w.ped[7].m = PedAt(0, dist);
        const Result r = Run(argv, w, held);
        const Ends e = Measure(r);
        const std::string name = "Y held, unarmed ped " + std::to_string(int(dist * 10)) + " dm ahead";
        show(name.c_str(), r, e);
        onPed(r, e, name, true);
    }
    for (const float dist : {0.8f, 1.5f, 4.0f}) {  // a wall right behind the ped: the line's sweep, 2 m past its centre, would have met it
        PedWorld w;
        w.ped[7].m = PedAt(0, dist);
        w.walls.push_back({{-4, 0, dist + 0.4f}, {4, 4, dist + 0.6f}});
        const Result r = Run(argv, w, held);
        const Ends e = Measure(r);
        const std::string name = "Y held, unarmed ped " + std::to_string(int(dist * 10)) + " dm ahead, a wall 0.4 m behind it";
        show(name.c_str(), r, e);
        onPed(r, e, name, true);
    }
    for (const float height : {4.0f, 10.0f, 25.0f}) {  // the grab from the air: the lines point steeply down at the ped
        for (const float reach : {1.0f, 1.6f}) {  // the rig's camera looks about 45 degrees down in a fall: a ped nearer than the hero's height is not in the picture
            PedWorld w;
            w.ped[7].m = PedAt(0, height * reach);
            Script sc = held;
            sc.yFrames = 30, sc.frames = 1000, sc.startHeight = height + 25.0f, sc.yFrom = 79;
            const Result r = Run(argv, w, sc);
            const Ends e = Measure(r);
            const std::string name = "Y held in free fall ~" + std::to_string(int(height)) + " m up, ped " + std::to_string(int(height * reach)) + " m ahead";
            show(name.c_str(), r, e);
            onPed(r, e, name, false);
        }
    }
    for (const float dist : {1.0f, 2.0f, 5.0f}) {  // a tap is the strike: the line fire's two lines to the ped, then the zip to it and the melee move (web_rush_to_melee)
        for (const bool aware : {true, false}) {
            PedWorld w;
            w.ped[7].m = PedAt(0, dist);
            w.ped[7].aware = aware;
            Script sc = held;
            sc.yFrames = 6, sc.frames = 360;
            const Result r = Run(argv, w, sc);
            const Ends e = Measure(r);
            const std::string name = std::string("Y tapped, ") + (aware ? "aware" : "unaware") + " ped " + std::to_string(int(dist * 10)) + " dm ahead";
            show(name.c_str(), r, e);
            Check(r.frames("web_line_fire") > 0 && r.frames("web_whip") == 0 && e.ropeFrames > 0, name + ": the strike, its lines are out: " + r.sequence());
            Check(e.worst < 0.45f && e.onGround == 0 && e.lost == 0, name + ": every line ends within the ped's body, knocked about as it is (" + std::to_string(e.worst) + " m)");
        }
    }
    {  // the line is blocked: MSM2's ranged pick (its collider's sweeps and rays from the camera to the target, rangedtarget.cpp IssueSweep / IssueRay / clear()) offers no ped behind a wall,
       // so there is no grab and no line; the lines themselves cannot be blocked (their end queries are entity-only). Mutant: those three answering no hit, the grab is made through the wall.
        PedWorld w;
        w.ped[7].m = PedAt(0, 5);
        w.walls.push_back({{-4, 0, 2.0f}, {4, 4, 2.2f}});
        const Result r = Run(argv, w, held);
        const Ends e = Measure(r);
        show("Y held, a wall between the hero and the ped", r, e);
        Check(r.frames("web_line_fire") == 0 && r.frames("web_whip") == 0 && e.ropeFrames == 0, "a wall between: no grab, no line (the ped is not in sight): " + r.sequence());
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}

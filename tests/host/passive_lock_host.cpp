// HeroEmoteManager's passive lock (ability lock 3) and the trick-or-melee word (TM +0x802 bit 3) through the whole traversal (msm2host::makePorted) without a
// game: the hero on a flat floor at the origin facing +z, a ped on the floor (ped_world.h) that is in view or not, in the fight or not, with the world's avoid list
// (World::crowd) on.
//   passive_lock_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// What MSM2 does (docs/log/claude-combatfix.md "Row 20"): the manager is passive while the avoid list has someone within 10 m, the combat tracker is out of combat
// and the mover stands, unless an enemy of the hero's halo is within 10 m; passive, it holds ability lock 3 and TM +0x170 refuses the X melee (0x1092690,
// 0x1090660). Off the ground the mover does not stand, so the lock never holds in the air: there X is a trick or a melee attack by TM +0x802 bit 3 alone
// (HeroTraversalTracker's traversal word, no enemy of the fight within 50 m).
// Three presses: X on the ground (frame 60), X in a standing jump (A 30, X 50: no traversal word, so melee), X held from frame 100 in the jump off a zip (A 30,
// A again at 74 zips to the ground ahead, the zip's swing jump from 92 has the traversal word).
// Checked here:
//  - nobody: the ground combo and the air melee without a target, the air trick;
//  - a ped 5 m ahead in view, not in a fight: the ground hit and the air attack on him (anyone can be attacked), the air trick (no fight: X is a trick);
//  - a ped 5 m away out of view: the hero is passive: X on the ground starts nothing; in the jump the lock is off and the air melee starts; the air trick;
//  - the same ped 12 m away, or with the avoid list empty: not passive, the ground combo;
//  - the same ped in the fight: in combat, not passive: the ground combo; X after the zip is melee, not a trick.
#include "pad_run.h"

using namespace msm2host;
using namespace msm2host::pedrig;

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: passive_lock_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    GameMxcsr game;
    const bool verbose = argc > 5 && std::string(argv[5]) == "-v";
    enum Press { Ground, Jump, ZipJump };
    struct World {
        float z = 0;
        bool ped = false, hidden = false, fighting = false, crowded = true;
    };
    const auto run = [&](const World& k, Press press) {
        PedWorld w;
        w.crowded = k.crowded;
        if (k.ped) w.ped[7].m = PedAt(0, k.z), w.ped[7].hidden = k.hidden, w.ped[7].fighting = k.fighting;
        PadScript s;
        s.verbose = verbose, s.frames = 300;
        if (press == Ground) s.spans = {{60, 4, Pad::X}};
        if (press == Jump) s.spans = {{30, 4, Pad::A}, {50, 4, Pad::X}};
        if (press == ZipJump) s.spans = {{30, 4, Pad::A}, {74, 4, Pad::A}, {100, 40, Pad::X}};
        return RunPad(argv, w, s);
    };
    const auto melee = [](const PadRun& r, const char* state, int targets) {
        return !r.threw && !r.moves.empty() && r.moves[0].state == state && r.moves[0].targets == targets;
    };
    const auto trick = [](const PadRun& r) { return !r.threw && r.moves.empty() && r.entered("air_trick") > 100; };
    const auto three = [&](const char* name, const World& k, PadRun out[3]) {
        static const char* const kPress[3] = {"X on the ground", "X in a jump", "X held in the zip's jump"};
        for (int i = 0; i < 3; ++i) {
            out[i] = run(k, Press(i));
            Show((std::string(name) + ", " + kPress[i]).c_str(), out[i]);
            Check(!out[i].threw, std::string(name) + ", " + kPress[i] + ": no exception");
        }
    };
    PadRun r[3];
    three("nobody", {}, r);
    Check(melee(r[0], "melee_synced", 0), "nobody: the ground combo without a target");
    Check(melee(r[1], "melee_air", 0), "nobody: the air melee without a target");
    Check(trick(r[2]), "nobody: the air trick");

    three("a ped 5 m ahead in view", {5, true}, r);
    Check(melee(r[0], "melee_synced", 1) && r[0].hits(7) == 1, "in view: X on the ground hits him (no lock)");
    Check(melee(r[1], "swing_kick", 1) && r[1].hits(7) == 1, "in view: X in the jump is the air attack on him");
    Check(trick(r[2]), "in view, no fight: X held in the traversal jump is the air trick");

    three("a ped 5 m away out of view", {5, true, true}, r);
    Check(!r[0].threw && r[0].moves.empty() && r[0].states.size() == 1 && r[0].states[0] == "idle", "out of view: passive, X on the ground starts nothing (ability lock 3)");
    Check(melee(r[1], "melee_air", 0), "out of view: the lock is off in the air, the air melee starts");
    Check(trick(r[2]), "out of view: the air trick");

    three("a ped 12 m away out of view", {12, true, true}, r);
    Check(melee(r[0], "melee_synced", 0), "12 m: nobody in the avoid list's 10 m, not passive: the ground combo");

    three("a ped 5 m away out of view, the avoid list empty", {5, true, true, false, false}, r);
    Check(melee(r[0], "melee_synced", 0), "no avoid list: not passive: the ground combo");

    three("a ped 5 m away out of view, in the fight", {5, true, true, true}, r);
    Check(melee(r[0], "melee_synced", 0), "in the fight: in combat, not passive: the ground combo");
    Check(!r[2].threw && !r[2].moves.empty() && r[2].moves[0].state == "melee_air" && r[2].entered("air_trick") < 0, "in the fight: X in the traversal jump is melee, no trick");

    std::printf("%s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}

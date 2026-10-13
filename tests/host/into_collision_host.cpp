// The WAMCollisionFinder on the host (HostWam::finderRead / finderIssue over port/wam/collision_finder.cpp) through the whole traversal without a game: the hero on
// a flat floor at the origin facing +z, a ped 1.6 m ahead (ped_world.h), walls as boxes that block the finder's sweeps.
//   into_collision_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// HeroStateMeleeIntoCollision itself is not hosted yet (docs/log/claude-combatfix.md "Round three"): the finder is off in the plugin (Traversal::setCollisionFinder)
// and this test shows what turning it on gives:
//  - no wall, finder on: X is the ground combo's first hit (HeroStateMeleeSynced), as with the finder off;
//  - a wall 1 m behind the ped, finder off: the same;
//  - the wall, finder on: the picker's move is one whose HeroStateType is WAMHeroStateType_IntoCollision and TM +0x168 asks for the state (the host's
//    "requested HeroStateMeleeIntoCollision" exception, until the state is hosted);
//  - the wall 1.8 m behind the ped: the same (the range is the install's MaxWallCollisionRange 1.5 m plus the ped's radius, 0.45 m on the host); 2.2 m behind: the
//    ground combo.
#include "pad_run.h"

using namespace msm2host;
using namespace msm2host::pedrig;

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: into_collision_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    GameMxcsr game;
    const bool verbose = argc > 5 && std::string(argv[5]) == "-v";
    struct Case {
        const char* what;
        float wall;  // the wall's near face this far behind the ped (0: no wall)
        bool finder, intoCollision;
    };
    for (const Case& c : {Case{"no wall, finder on", 0.0f, true, false}, Case{"wall 1 m behind the ped, finder off", 1.0f, false, false},
                          Case{"wall 1 m behind the ped, finder on", 1.0f, true, true}, Case{"wall 1.8 m behind the ped, finder on", 1.8f, true, true},
                          Case{"wall 2.2 m behind the ped, finder on", 2.2f, true, false}}) {
        PedWorld w;
        w.ped[7].m = PedAt(0, 1.6f);
        if (c.wall > 0) w.walls.push_back({{-6.0f, -1.0f, 1.6f + c.wall}, {6.0f, 6.0f, 1.6f + c.wall + 1.0f}});
        PadScript s;
        s.verbose = verbose, s.frames = 200, s.collisionFinder = c.finder;
        s.spans = {{60, 4, Pad::X}};
        const PadRun r = RunPad(argv, w, s);
        Show(c.what, r);
        const std::string name = c.what;
        if (c.intoCollision) {
            Check(r.threw && r.what.find("HeroStateMeleeIntoCollision") != std::string::npos,
                  name + ": TM +0x168 asks for HeroStateMeleeIntoCollision (the picker took a move of that state type from the finder's record)");
        } else {
            Check(!r.threw && r.moves.size() == 1 && r.hits(7) == 1, name + ": one ground hit, no exception");
            Check(r.entered("melee_synced") >= 60, name + ": the hit is HeroStateMeleeSynced");
        }
    }
    std::printf("%s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}

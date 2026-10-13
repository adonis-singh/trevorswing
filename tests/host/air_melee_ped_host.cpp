// X in the air with a ped in reach, through the whole traversal (msm2host::makePorted, as the plugin runs it) without a game: the hero on a flat floor at the
// origin facing +z jumps (A at frame 30, in the air from 33, the top 2.0 m at 53, down at 77) and X is pressed at frame 50; peds stand on the floor or are held in
// the air (ped_world.h), the real HostEnemies are the guests.
//   air_melee_ped_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// What MSM2 does (docs/log/claude-combatfix.md "Row 18"): X in the air at an enemy on the ground is the WAM action AirToGround (Air_To_Ground_Attack), a
// WAMHeroStateType_TweakSync move in HeroStateMeleeTweakSync (dev/hitfx-1: 16 entries, dev/hitfx-2: 7; neither take enters HeroStateMeleeAir). At an enemy in
// the air (WAMTarget kInAir without kNearGround: more than 1 m up) it is ComboAir1 with that target, HeroStateMeleeAir with a SyncedAnimManagerGame.
// Checked here:
//  - a ped on the ground 1.5, 3 and 5 m ahead: the hosted TweakSync move with one target, the ped hit once in it, the hero back on the ground in Idle;
//  - a ped held 1 m up (kInAir | kNearGround): the same move;
//  - a ped 7 m ahead and no ped: the no-target air melee (HeroStateMeleeAir), no hit;
//  - NOT HOSTED, printed and not checked: a ped held 2 m and 3 m up: HeroStateMeleeAir with a target, whose OnEnter throws (the hand-back PENDING's defect 18
//    names). The log lists what a host of it needs.
#include "pad_run.h"

using namespace msm2host;
using namespace msm2host::pedrig;

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: air_melee_ped_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    GameMxcsr game;
    constexpr uint32_t kTweakSync = 0x9643ec51, kAir = 0xa8b625e1;  // WAMHeroStateType_TweakSync / _Air
    PadScript jumpX;
    jumpX.verbose = argc > 5 && std::string(argv[5]) == "-v";
    jumpX.spans = {{30, 4, Pad::A}, {50, 4, Pad::X}};
    const auto run = [&](float z, float y, bool ped) {
        PedWorld w;
        if (ped) w.ped[7].m = PedAt(0, z), w.ped[7].m.r[3].y = y;
        return RunPad(argv, w, jumpX);
    };
    const auto tweakSync = [](const std::string& name, const PadRun& r) {
        Check(!r.threw, name + ": no exception");
        Check(r.moves.size() == 1 && r.moves[0].stateType == kTweakSync && r.moves[0].targets == 1 && r.moves[0].state == "swing_kick",
              name + ": one move, AirToGround's TweakSync state with the ped as its target");
        Check(r.hits(7) == 1 && r.frame[size_t(r.hitFrames.at(7)[0])].state == "swing_kick", name + ": the ped is hit once, in that state");
        Check(!r.states.empty() && r.states.back() == "idle", name + ": the hero ends in Idle");
    };
    for (const float z : {1.5f, 3.0f, 5.0f}) {
        char name[64];
        std::snprintf(name, sizeof name, "ped on the ground %.1f m ahead", z);
        const PadRun r = run(z, 0.0f, true);
        Show(name, r);
        tweakSync(name, r);
    }
    {
        const PadRun r = run(2.5f, 1.0f, true);
        Show("ped 1 m up, 2.5 m ahead", r);
        tweakSync("ped 1 m up", r);
    }
    for (const bool ped : {true, false}) {
        const std::string name = ped ? "ped on the ground 7 m ahead" : "no ped";
        const PadRun r = run(7.0f, 0.0f, ped);
        Show(name.c_str(), r);
        Check(!r.threw, name + ": no exception");
        Check(r.moves.size() == 1 && r.moves[0].stateType == kAir && r.moves[0].targets == 0 && r.moves[0].state == "melee_air", name + ": the air melee without a target");
        Check(r.hits(7) == 0, name + ": no hit");
    }
    for (const float y : {2.0f, 3.0f}) {
        char name[64];
        std::snprintf(name, sizeof name, "NOT HOSTED: ped %.0f m up, 2.5 m ahead", y);
        Show(name, run(2.5f, y, true));
    }
    std::printf("%s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}

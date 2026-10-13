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
//  - a ped held 2 m and 3 m up: HeroStateMeleeAir with the ped as its target on MSM2's SyncedAnimManager (the processor's manager, melee_manager.h): the hero
//    flies to the ped (within 1.2 m of it, flat, and 0.5 m of its height at the hit: he started 2.5 m away), the ped is hit once in that state, the hero lands
//    in Idle; the same with the one-hit rule off (the ped lives, and TM +0x140, the jump off the target, is asked and answers no);
//  - two peds held 2 m up side by side, X at 50 and again at 96 (0.72 s into the first move): a second air melee on the other ped, each ped hit once (the
//    air combo with one hit per enemy); X again at 85: printed (the press is not kept; not compared with MSM2).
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
    for (const bool oneHit : {true, false})
        for (const float y : {2.0f, 3.0f}) {
            char buf[80];
            std::snprintf(buf, sizeof buf, "ped %.0f m up, 2.5 m ahead%s", y, oneHit ? "" : ", one-hit rule off");
            const std::string name = buf;
            PedWorld w;
            w.ped[7].m = PedAt(0, 2.5f), w.ped[7].m.r[3].y = y;
            PadScript sc = jumpX;
            sc.oneHit = oneHit;
            const PadRun r = RunPad(argv, w, sc);
            Show(buf, r);
            Check(!r.threw, name + ": no exception");
            Check(r.moves.size() == 1 && r.moves[0].stateType == kAir && r.moves[0].targets == 1 && r.moves[0].state == "melee_air",
                  name + ": one move, the air melee with the ped as its target");
            const bool hit = r.hits(7) == 1 && r.frame[size_t(r.hitFrames.at(7)[0])].state == "melee_air";
            Check(hit, name + ": the ped is hit once, in that state");
            if (hit) {
                const Vec3 h = r.frame[size_t(r.hitFrames.at(7)[0])].pos;
                const float flat = std::hypot(h.x, h.z - 2.5f), up = std::fabs(h.y - kPedOrigin - y);
                std::printf("      at the hit (frame %d): %.2f m from the ped flat, %.2f m in height\n", r.hitFrames.at(7)[0], flat, up);
                Check(flat < 1.2f && up < 0.5f, name + ": the hero is at the ped at the hit");
            }
            Check(!r.states.empty() && r.states.back() == "idle", name + ": the hero ends in Idle");
        }
    for (const int second : {85, 96}) {
        PedWorld w;
        w.ped[7].m = PedAt(-0.8f, 2.5f), w.ped[7].m.r[3].y = 2.0f;
        w.ped[8].m = PedAt(0.8f, 2.5f), w.ped[8].m.r[3].y = 2.0f;
        PadScript sc = jumpX;
        sc.spans.push_back({second, 4, Pad::X});
        const PadRun r = RunPad(argv, w, sc);
        char buf[80];
        std::snprintf(buf, sizeof buf, "two peds 2 m up, X at 50 and %d", second);
        const std::string name = buf;
        Show(buf, r);
        Check(!r.threw, name + ": no exception");
        if (second == 85) continue;  // 0.53 s into the first move: the press is not kept (one move); printed, not compared with MSM2
        Check(r.moves.size() == 2 && r.moves[1].stateType == kAir && r.moves[1].targets == 1 && r.moves[1].state == "melee_air",
              name + ": a second air melee with a target");
        Check(r.hits(7) == 1 && r.hits(8) == 1 && r.hitFrames.at(8)[0] > r.hitFrames.at(7)[0], name + ": each ped is hit once, the second by the second move");
        Check(!r.states.empty() && r.states.back() == "idle", name + ": the hero ends in Idle");
    }
    std::printf("%s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}

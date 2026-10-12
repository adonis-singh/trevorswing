// The RB web shooter through the whole traversal (msm2host::makePorted, as the plugin runs it) without a game, on the rig of webstrike_host (ped_world.h): the hero on a
// flat floor facing +z, peds and walls in a fake World, the real HostEnemies. RB is tapped as gta/harness/combat_check.py --button RB does.
//   webshooter_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
// The shot's target is the aim manager's type-3 pick (kGadget) on MSM2's pipeline (HostRangedTarget); the shot's flight, hit, damage event and the ped's web status
// tracker are the ports of docs/log/claude-webshooter.md. What MSM2 does with the web (takes dev/webshot-3 .. 5): a hit has no damage, only a status amount; at the
// tracker's limit the Webbed effect starts (4 s) and, with a wall behind the enemy, the react graph asks for BotStateWallStuck, whose OnEnter queues the kill; away from a
// wall the enemy is webbed for the effect's time. The host's rules checked here (OURS, the one-hit rule): no web shot is a hit of GTA's (World::hitPed is never called by a
// shot before the tracker's limit), a ped webbed with a wall behind it is pinned and killed by the wall state, a ped webbed without one takes its final blow as it is webbed
// (webbed down is the knock-out; with one_hit 0 it is webbed for the effect's 4 s and lives).
// Scenes: RB tapped four times at a ped 6 m ahead (open ground, with a wall 1 m behind it, with one 3 m behind it); at a ped behind a 2.5 m wall; at a ped 8 m to the side; at nobody.
#include "ped_world.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {

Script Taps(int count, int gap) {
    Script sc;
    sc.frames = 60 + count * gap + 420;
    for (int i = 0; i < count; ++i) sc.rbTaps.push_back(60 + i * gap);
    return sc;
}

void Show(const char* what, const Result& r, const PedWorld& w) {
    std::printf("      %s: %s; shots %d", what, r.sequence().c_str(), r.shots);
    for (const auto& [id, p] : w.ped)
        std::printf("; ped %d: web impacts %d, webbed calls %d (%.0f s), hits %d, taken %d, dead %d, at %.2f %.2f %.2f", id, p.webImpacts, p.webbedCalls, p.webbedSeconds, p.hits, p.taken,
                    p.dead || p.doomed, p.m.r[3].x, p.m.r[3].y, p.m.r[3].z);
    if (!r.deathState.empty()) std::printf("; dead from frame %d of %s", r.deathFrame, r.deathState.c_str());
    std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: webshooter_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    const Script taps = Taps(4, 40);
    for (const bool oneHit : {true, false}) {  // 1. Open ground: the ped is webbed by the third shot; under the one-hit rule that is its knock-out.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        Script sc = taps;
        sc.oneHit = oneHit;
        const Result r = Run(argv, w, sc);
        const std::string name = oneHit ? "open ground, one hit" : "open ground, one_hit 0";
        Show(("RB x 4 at a ped 6 m ahead, " + name).c_str(), r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw, name + ": no exception");
        Check(r.frames("stationary_fire") > 0, name + ": the ground idle takes HeroStateStationaryFire");
        Check(r.shots >= 3, name + ": the taps shoot (" + std::to_string(r.shots) + " shots)");
        Check(p.webImpacts >= 3, name + ": the shots reach the picked ped (" + std::to_string(p.webImpacts) + " web impacts)");
        Check(p.webbedCalls >= 1 && !p.taken, name + ": the ped is webbed (the tracker's effect), not stuck to a wall");
        Check(p.webbedSeconds > 0.0f && p.webbedSeconds < 30.0f, name + ": webbed for the effect's own time (" + std::to_string(p.webbedSeconds).substr(0, 4) + " s)");
        if (oneHit) {
            Check(p.hits == 1 && p.dead, name + ": webbed down is the knock-out (one final blow)");
            Check(p.impactsAtHit == 3 && p.webbedAtHit == 1, name + ": the final blow comes with the webbed state at the third shot (" + std::to_string(p.impactsAtHit) + " web impacts before it), not with the first web");
        } else {
            Check(p.hits == 0 && !p.dead && !p.doomed, name + ": no shot is a hit of GTA's, the ped lives");
        }
    }
    {  // 2. A wall 1 m behind the ped: the web sticks it to the wall (BotStateWallStuck on the bot host), which kills it.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 7.0f}, {3, 4, 7.4f}}};
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at a ped 6 m ahead with a wall 1 m behind it", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw, "wall behind: no exception");
        Check(p.webImpacts == 3, "wall behind: three shots reach the ped (the third fills the tracker; the fourth has no live target)");
        Check(p.taken && p.webbedCalls == 0, "wall behind: the bot host takes the ped for the wall state (MeleeGuests::webWall), no loose webbed state");
        Check(p.hits == 1 && r.deathState == "stationary_fire" && p.impactsAtHit == 3, "wall behind: the one hit is the wall state's kill, after the third shot and after the ped was taken");
        Check(p.m.r[3].z > 6.2f && p.m.r[3].z < 7.0f, "wall behind: the ped is moved to the wall (z " + std::to_string(p.m.r[3].z).substr(0, 4) + ", the wall at 7.0)");
        Check(p.dead || p.doomed, "wall behind: the wall state's own kill takes the ped out");
    }
    {  // 2b. The wall 3 m behind the ped, beyond the stick's reach: webbed where it stands, as on open ground.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 9.0f}, {3, 4, 9.4f}}};
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at a ped 6 m ahead with a wall 3 m behind it", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw && p.webImpacts >= 3, "wall 3 m behind: the shots reach the ped");
        Check(!p.taken && p.webbedCalls >= 1, "wall 3 m behind: webbed where it stands, not stuck to the wall");
        Check(p.hits == 1 && p.dead && p.impactsAtHit == 3, "wall 3 m behind: webbed down is the knock-out, at the third shot");
    }
    {  // 3. The ped behind cover: a 2.5 m wall across the line. The gadget pick has no target; the shots stop at the wall.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 3.0f}, {3, 2.5f, 3.2f}}};
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at a ped behind a 2.5 m wall", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw, "behind cover: no exception");
        Check(p.webImpacts == 0 && p.webbedCalls == 0 && p.hits == 0 && !p.taken, "behind cover: the ped is not picked and not webbed");
    }
    {  // 4. A ped 8 m to the side (outside the pick's cone and the view): not picked.
        PedWorld w;
        w.ped[7].m = PedAt(8, 1);
        const Result r = Run(argv, w, taps);
        Show("RB x 4 with a ped 8 m to the side", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw, "to the side: no exception");
        Check(p.webImpacts == 0 && p.webbedCalls == 0 && p.hits == 0, "to the side: the ped is not picked and not webbed");
    }
    {  // 5. Nobody.
        PedWorld w;
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at nobody", r, w);
        Check(!r.threw && r.shots == 4, "nobody: four shots, no exception");
        // HeroStateStationaryFire stays to the end of the run with no other input, as in the live sessions (rt-rb: idle 26, stationary_fire 337).
        Check(r.frames("stationary_fire") > 0, "nobody: the fire state is taken");
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}

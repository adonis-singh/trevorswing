// The WAMCollisionFinder on the host (HostWam::finderRead / finderIssue over port/wam/collision_finder.cpp) through the whole traversal without a game: the hero on
// a flat floor at the origin facing +z, a ped 1.6 m ahead (ped_world.h), walls as boxes that block the finder's sweeps.
//   into_collision_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// HeroStateMeleeIntoCollision is hosted on HostMeleeSynced (docs/log/claude-combatfix.md "Round four"); the finder is what makes the picker ask for it:
//  - no wall, finder on: X is the ground combo's first hit (HeroStateMeleeSynced), as with the finder off;
//  - a wall 1 m behind the ped, finder off: the same;
//  - the wall, finder on: the picker's move is one whose HeroStateType is WAMHeroStateType_IntoCollision; the state runs the whole move to idle with
//    the ped as the manager's guest, hit once and thrown at the wall in GTA's ragdoll when the hero's clip lets it go; the hero follows;
//  - the wall 1.8 m behind the ped: the same (the range is the install's MaxWallCollisionRange 1.5 m plus the ped's radius, 0.45 m on the host); 2.2 m
//    behind: the ground combo.
#include "msm2/melee_transition.h"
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
        float x = 0;  // the ped this far to the hero's side (and 1.6 m ahead of him)
    };
    for (const Case& c : {Case{"no wall, finder on", 0.0f, true, false}, Case{"wall 1 m behind the ped, finder off", 1.0f, false, false},
                          Case{"wall 1 m behind the ped, finder on", 1.0f, true, true}, Case{"wall 1.8 m behind the ped, finder on", 1.8f, true, true},
                          Case{"wall 2.2 m behind the ped, finder on", 2.2f, true, false},
                          Case{"the ped 0.9 m to the side, wall 1 m behind it, finder on", 1.0f, true, true, 0.9f}}) {
        PedWorld w;
        w.ped[7].m = PedAt(c.x, 1.6f);
        if (c.wall > 0) w.walls.push_back({{-6.0f, -1.0f, 1.6f + c.wall}, {6.0f, 6.0f, 1.6f + c.wall + 1.0f}});
        PadScript s;
        s.verbose = verbose, s.frames = c.intoCollision ? 420 : 200, s.collisionFinder = c.finder;
        s.spans = {{60, 4, Pad::X}};
        std::vector<int> phase(1000, -2);  // BotStateWallFlop's phase (+0x78) of the ped by frame; -1 not in it
        s.bots = [&](int f, const HostEnemies& e) { phase[size_t(f)] = e.wallFlopPhase(7); };
        const PadRun r = RunPad(argv, w, s);
        Show(c.what, r);
        const std::string name = c.what;
        if (!c.intoCollision) {
            Check(!r.threw && r.moves.size() == 1 && r.hits(7) == 1, name + ": one ground hit, no exception");
            Check(r.entered("melee_synced") >= 60, name + ": the hit is HeroStateMeleeSynced");
            continue;
        }
        const float face = 1.6f + c.wall;  // the wall's near face
        const int began = r.entered("melee_into_collision");
        Check(!r.threw && r.moves.size() == 1 && r.moves[0].stateType == msm2::state::kWamStateIntoCollision && began >= 60,
              name + ": the picker's move is a WAMHeroStateType_IntoCollision one and HeroStateMeleeIntoCollision takes it, no exception");
        if (r.threw || began < 0) continue;
        Check(r.states.size() == 3 && r.states.back() == "idle", name + ": idle, the move, idle: it runs to its own end");
        Check(r.hits(7) == 1, name + ": the ped is hit once");
        float heroMax = 0;
        for (const auto& fr : r.frame) heroMax = std::fmax(heroMax, fr.pos.z);
        const int hit = r.hitFrames.at(7)[0];
        const PedWorld::Ped& p = w.ped.at(7);
        std::printf("        the move from frame %d, the hit in frame %d; the ped: taken in frame %d, last placed in frame %d at %.2f m (the wall's face %.2f m), released %s with (%.2f %.2f %.2f) m/s; "
                    "the hero: %.2f m at the hit, at most %.2f m\n",
                    began, hit, p.takenAt, p.movedAt, p.m.r[3].z, face, p.ragdolled ? "to the ragdoll" : "standing", p.releaseVel.x, p.releaseVel.y, p.releaseVel.z,
                    r.frame[size_t(hit)].pos.z, heroMax);
        // The bot's side: the move's guest (React_Combo_Wall_n on the manager) from the hit to the hero clip's release, then the react graph's BotReactMeleeWallFlopNodeDef:
        // BotStateWallFlop (hosted, ported) carries the bot to the wall point and holds it there in its reaction class until the clip ends, then GTA's ragdoll takes it where
        // it hangs (no throw: [ours] the end).
        Check(p.takenAt == began && p.movedAt > hit && p.m.r[3].z > 1.6f && p.m.r[3].z < face, name + ": the ped is the host's from the move's start, moved by the move's guest clip after the hit, on this side of the wall");
        const float reach = 0.485f;  // the wall flop clip's travel along the normal: the state's +0x1e4 (the bot stands this far from the wall point)
        Check(p.released && p.ragdolled && p.dead && std::hypot(p.releaseVel.x, p.releaseVel.y) + std::fabs(p.releaseVel.z) < 0.01f && std::fabs(p.m.r[3].z - (face - reach)) < 0.3f,
              name + ": then dead in GTA's ragdoll with no velocity, at the wall point the state carried it to (" + std::to_string(p.m.r[3].z).substr(0, 4) + " against " + std::to_string(face - reach).substr(0, 4) + ")");
        const float toPed = std::atan2(c.x, 1.6f);
        const auto away = [&](int k) { return face - p.placedAt.upper_bound(hit + k)->second.r[3].z; };
        // The bot's distance from the wall point along the normal (the wall face): dev/enemyreact-8's first entries and dev/enemyreact-2's (start 2.16 / 2.2 m, 13 updates later
        // 0.493 / 0.531 against the state's reach 0.485; 10 updates on 0.471 / 0.504). The hit's frame + 6 is the state's first Update; its clip is at the impact event
        // (0.35 s) and reaches the wall time 0.567 s 13 frames later, with the host's one frame of join: the bot is at its reach at the 21st frame after the hit, within 0.06 m,
        // and 18 frames later (the take: +10 updates) 0.35 .. 0.6 m from the wall, by the clip's own pull-back (it goes out again later, as the takes' long entries do: 0.5 -> 0.9).
        // The carry is paced: still on its way at the 12th frame (the engine's solve brings the bot to its point at the clip's wall time, not at once).
        Check(away(12) > away(21) + 0.2f, name + ": the carry takes its time (" + std::to_string(away(12)).substr(0, 5) + " m from the wall 12 frames after the hit, " + std::to_string(away(21)).substr(0, 5) + " at 21)");
        Check(phase[size_t(hit + 10)] == 0 && phase[size_t(hit + 40)] == 1 && phase[size_t(hit + 2)] == -1, name + ": the state is in its phase 0 (carried) 10 frames after the hit and in its phase 1 (on the wall) 40 frames after it (phases "
                  + std::to_string(phase[size_t(hit + 10)]) + ", " + std::to_string(phase[size_t(hit + 40)]) + ")");
        Check(std::fabs(away(21) - reach) < 0.06f && away(39) > 0.35f && away(39) < 0.6f, name + ": at the wall point's reach 21 frames after the hit (" + std::to_string(away(21)).substr(0, 5) + " against " + std::to_string(reach).substr(0, 5) + "), " + std::to_string(away(39)).substr(0, 5) + " m from the wall 18 frames on");
        Check(heroMax > 0.5f && heroMax < p.m.r[3].z, name + ": the hero follows and stays on his side of the ped");
        // The anchor's direction (the state's +0x480: the line to the target turned toward the wall by at most 10 degrees, pinned on the manager at its
        // creation and rebuilt by the state's update): the guest's travel under the manager runs along it.
        const float want = toPed > 0.1745329f ? toPed - 0.1745329f : 0.0f;
        const Mat4& under = p.placedAt.upper_bound(hit + 5)->second;  // 5 frames after the hit the hero's clip still holds the guest; BotStateWallFlop takes it from the 6th
        const float went = std::atan2(under.r[3].x - c.x, under.r[3].z - 1.6f);
        const float travel = std::hypot(under.r[3].x - c.x, under.r[3].z - 1.6f);
        std::printf("        the ped's travel under the manager: %.3f m, %.2f deg off the hero's first facing (the anchor's direction %.2f deg; the line to the ped %.2f deg)\n", travel,
                    went * 57.29578f, want * 57.29578f, toPed * 57.29578f);
        // The length's bound only says that he moved: how far MSM2's bot travels before its wall flop is not measured (dev/intocollision-2 has one entry).
        Check(travel > 0.01f && std::fabs(went - want) < 0.02f, name + ": the guest travels along the pinned anchor's direction (within 1.1 deg)");
    }
    // Other places and a target that lives: a low obstacle (the wall 1.2 m high: the finder's type 3, the railing moves), and four presses with the one-hit
    // rule off (the wall combo's later moves on the same ped).
    for (const bool low : {true, false}) {
        PedWorld w;
        w.ped[7].m = PedAt(0, 1.6f);
        w.walls.push_back({{-6.0f, -1.0f, 2.6f}, {6.0f, low ? 1.2f : 6.0f, 3.6f}});
        PadScript s;
        s.verbose = verbose, s.frames = 420, s.collisionFinder = true, s.oneHit = low;
        s.spans = {{60, 4, Pad::X}};
        if (!low) s.spans = {{60, 4, Pad::X}, {100, 4, Pad::X}, {140, 4, Pad::X}, {180, 4, Pad::X}};
        const PadRun r = RunPad(argv, w, s);
        const std::string name = low ? "a 1.2 m obstacle 1 m behind the ped" : "the wall, four presses, the ped lives";
        Show(name.c_str(), r);
        int into = 0;
        for (const PadRun::Move& m : r.moves) into += m.stateType == msm2::state::kWamStateIntoCollision;
        Check(!r.threw && into >= 1 && r.states.back() == "idle", name + ": HeroStateMeleeIntoCollision moves, back to idle, no exception");
        Check(r.hits(7) == int(r.moves.size()), name + ": one hit a move");
    }
    std::printf("%s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}

// The attack picker's target and buffer through the whole traversal (msm2host::makePorted) without a game: the hero on a flat floor at the origin facing +z, peds
// on the floor (ped_world.h), the real HostEnemies, the one-hit rule off so that a combo has an enemy to stay on.
//   lockon_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// What MSM2 does (docs/log/claude-combatfix.md "Row 21"): the picker [cache+0x208] keeps the running move's first target in +0x64 from the move's start 0xfca200 to
// its end 0xfc5da0; a press without the stick picks along the direction to that target (0xfc8320), with the stick along the stick. The picker's buffered press is
// dropped by 0xfc6450, which the aim manager calls every frame the aim trigger is held (0x104c100) after the hero states have run.
// Checked here:
//  - two peds, one 1.6 m ahead and one nearer at the side: three X without the stick all hit the one ahead (the combo keeps its enemy);
//  - the second press with the stick toward the other ped takes that ped, and the third press, without the stick, stays on it;
//  - a second X during the first hit is the buffered follow-up (the second hit starts when the first one's window opens);
//  - the same with the aim trigger held: the buffered follow-up is dropped, the first hit plays alone; a press in the frame a state takes it still starts;
//  - in HeroStateAimModeIdle the hero graph's Aim_Horizontal and Aim_Vertical are 0.5 with the camera behind the hero and follow the camera when it turns and
//    pitches (Idle's processor vf28 0x13615e0, IdleProcLook; PENDING's defect 22 had them at 0).
#include "pad_run.h"

using namespace msm2host;
using namespace msm2host::pedrig;

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: lockon_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    GameMxcsr game;
    const bool verbose = argc > 5 && std::string(argv[5]) == "-v";
    const uint32_t X = Pad::X;
    const auto twoPeds = [](PedWorld& w) {
        w.ped[7].m = PedAt(0, 1.6f);       // ahead
        w.ped[8].m = PedAt(1.1f, -0.4f);   // nearer (1.17 m), at the side and a little behind
    };
    {
        PedWorld w;
        twoPeds(w);
        PadScript s;
        s.oneHit = false, s.verbose = verbose, s.frames = 300;
        s.spans = {{60, 4, X}, {95, 4, X}, {130, 4, X}};
        const PadRun r = RunPad(argv, w, s);
        Show("three X, no stick, a nearer ped at the side", r);
        Check(!r.threw && r.moves.size() == 3, "no stick: three moves, no exception");
        Check(r.hits(7) == 3 && r.hits(8) == 0, "no stick: all three hits on the ped the combo began on, none on the nearer one");
    }
    {
        PedWorld w;
        twoPeds(w);
        PadScript s;
        s.oneHit = false, s.verbose = verbose, s.frames = 300;
        s.spans = {{60, 4, X}, {95, 4, X, -1.0f, 0.0f}, {130, 4, X}};
        const PadRun r = RunPad(argv, w, s);
        Show("three X, the second with the stick toward the other ped", r);
        Check(!r.threw && r.moves.size() == 3, "stick: three moves, no exception");
        Check(r.hits(7) == 1 && r.hits(8) == 2, "stick: the second hit goes to the ped the stick points at, and the third, without the stick, stays on it");
    }
    for (const float lt : {0.0f, 1.0f}) {
        PedWorld w;
        w.ped[7].m = PedAt(0, 1.6f);
        PadScript s;
        s.oneHit = false, s.verbose = verbose, s.frames = 300;
        s.spans = {{30, 300, 0, 0, 0, lt}, {60, 4, X}, {80, 4, X}};
        const PadRun r = RunPad(argv, w, s);
        Show(lt ? "aim trigger held, X and a second X during the first hit" : "X and a second X during the first hit", r);
        Check(!r.threw, lt ? "aim held: no exception" : "follow-up: no exception");
        if (lt) {
            Check(r.entered("aim_mode_idle") >= 0 && r.entered("aim_mode_idle") < 60, "aim held: the hero is in HeroStateAimModeIdle before the press");
            Check(r.moves.size() == 1 && r.hits(7) == 1, "aim held: the press in the frame the state takes it starts the hit; the buffered second press is dropped (0xfc6450)");
        } else {
            Check(r.moves.size() == 2 && r.hits(7) == 2, "follow-up: the second press waits in the picker's buffer and starts the second hit");
            Check(r.moves.size() == 2 && r.moves[1].frame > 84 + 3, "follow-up: the second hit starts after its press left the pad (frame " +
                                                                        std::to_string(r.moves.size() == 2 ? r.moves[1].frame : -1) + ")");
        }
    }
    {
        constexpr uint32_t kAimHorizontal = 0xb9381d66, kAimVertical = 0x9de5bef1;
        PedWorld w;
        PadScript s;
        s.verbose = verbose, s.frames = 200;
        s.vars = {kAimHorizontal, kAimVertical};
        s.spans = {{30, 170, 0, 0, 0, 1.0f}, {80, 30, 0, 0, 0, 0, 0, 1.0f, 0.0f}, {130, 30, 0, 0, 0, 0, 0, 0.0f, 1.0f}};  // the aim trigger, then the camera stick right, then up
        const PadRun r = RunPad(argv, w, s);
        Show("aim trigger held, the camera turned from frame 80 and pitched from 130", r);
        const bool aiming = !r.threw && r.frame.size() == 200 && r.frame[70].state == "aim_mode_idle" && r.frame[199].state == "aim_mode_idle";
        Check(aiming, "aim variables: HeroStateAimModeIdle through the run");
        if (aiming) {
            const auto& a = r.frame[70].vars;
            const auto& b = r.frame[125].vars;
            const auto& c = r.frame[199].vars;
            std::printf("      Aim_Horizontal / Aim_Vertical at 70: %.4f / %.4f, at 125: %.4f / %.4f, at 199: %.4f / %.4f\n", a[0], a[1], b[0], b[1], c[0], c[1]);
            Check(std::fabs(a[0] - 0.5f) < 0.01f && std::fabs(a[1] - 0.5f) < 0.01f, "aim variables: both 0.5 with the camera behind the hero");
            Check(std::fabs(b[0] - a[0]) > 0.1f && std::fabs(b[1] - a[1]) < 0.01f, "aim variables: Aim_Horizontal follows the camera's turn");
            Check(std::fabs(c[1] - b[1]) > 0.1f && std::fabs(c[0] - b[0]) < 0.01f, "aim variables: Aim_Vertical follows the camera's pitch");
        }
    }
    std::printf("%s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}

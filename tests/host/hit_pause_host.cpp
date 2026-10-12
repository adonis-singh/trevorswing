// The hit pause on the host without a game (docs/re/hit-pause.md): HostWam (gta/plugin/src/msm2host/wam.cpp) over the press rig, a ped hit by a move's impact, the
// frames the hero's pause holds his animation (HostWam::heroHitPaused, which Ported::animAdvance reads) against MSM2's take dev/hitpause-1, and the ped's share.
//   hit_pause_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc>
// The take (rules from hit_pause_replay on the same recording): a synced guest's impact (0.068 s) applies after the anim solve of its frame; the hero's clip then stands
// still on the next 4 frames (the 4 ticks that leave time on the pause at 16.7 ms) and steps again on the 5th. Any other target's (0.06 s, dev/hitpause-1 frame 3571)
// applies before the solve: the apply frame and the next 3 stand still, the 5th steps.
#include "wam_press_rig.h"

using namespace msm2host;
using namespace msm2host::rig;

namespace {

constexpr uint32_t kHitPauseDuration = 0x04e7e2a7;  // SyncedAnimImpactDataHero.HitPauseDuration

struct Run {
    int impactFrame = -1;           // the frame the damage request (the impact) was sent in
    std::vector<int> held;          // the frames heroHitPaused() was true after update (the frames the anim solve is held)
    float share = 0;                // what the ped's reaction got on the impact frame
    float second = -1;              // asking again
};

Run Scenario(const char* const* argv, float duration, bool guestMove) {
    Run out;
    Rig r(argv);
    r.fillBars(3);
    r.hero.impactData = {{kHitPauseDuration, __builtin_bit_cast(uint32_t, duration)}};
    const Pick p = Press(r, kY | kB, 12);
    r.hero.clipOn = true;
    r.hero.clip.rate = 1.0f;
    r.hero.clip.duration = FakeHero::kDuration;
    r.hero.clip.phase = 0.0f;
    if (!p.found || !r.wam.start(p.move, 0)) throw std::runtime_error("the move did not start");
    r.wam.takeStartHits();
    r.wam.setGuests(guestMove ? std::vector<int>{7} : std::vector<int>{});
    for (int f = 0; f < 130; ++f) {
        r.hero.clip.phase = (float(f) * kDt) / FakeHero::kDuration;
        r.wam.setRealDt(kDt);
        const size_t before = r.wam.requestHits().size();
        r.frame(0);
        if (out.impactFrame < 0 && r.wam.requestHits().size() > before && r.wam.requestHits().back().impact == 0) {
            out.impactFrame = f;
            out.share = r.wam.pauseShare()->take(7);
            out.second = r.wam.pauseShare()->take(7);
        }
        if (r.wam.heroHitPaused()) out.held.push_back(f);
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: hit_pause_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc>\n");
        return 2;
    }
    GameMxcsr game;
    try {
        {  // a synced guest's impact (dev/hitpause-1 frame 3979: 0.068 s)
            const Run s = Scenario(argv, 0.068f, true);
            Check(s.impactFrame > 0, "the impact fires and sends its damage request (frame " + std::to_string(s.impactFrame) + ")");
            std::vector<int> want;
            for (int k = 1; k <= 4; ++k) want.push_back(s.impactFrame + k);
            Check(s.held == want, "a synced impact holds the anim on the 4 frames after the impact's frame (the take: 3980 .. 3983), not on its own");
            Check(std::fabs(s.share - 0.068f) < 1e-6f, "the ped's reaction asked its share on the impact frame: the hero's 0.068 s, staged for the next frame, counts as applied");
            Check(s.second == 0.0f, "and gets it once");
        }
        {  // a target that is not a synced guest (dev/hitpause-1 frame 3571: 0.06 s, applied before the solve)
            const Run s = Scenario(argv, 0.06f, false);
            std::vector<int> want;
            for (int k = 0; k <= 3; ++k) want.push_back(s.impactFrame + k);
            Check(s.held == want, "an impact on a target that is no synced guest holds the anim on its own frame and the next 3 (the take: 3571 .. 3574)");
            Check(std::fabs(s.share - 0.06f) < 1e-6f, "its ped's share is the hero's applied 0.06 s");
        }
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("hit_pause_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}

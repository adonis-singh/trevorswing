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
    int crossFrame = -1;            // the frame whose graph advance brought the clip to its impact time (by the fire's rule)
    std::vector<int> held;          // the frames whose graph advance was held (Ported::animAdvance asks heroHitPaused())
    float heldTime = -1;            // the clip time the hero stands at while held
    float crossTime = -1;           // the clip time after the advance of crossFrame
    float share = 0;                // what the ped's reaction got on the frame the target answered
    float second = -1;              // asking again
};

// One move with the frame's order of Ported::step: the updates, the graph advance (held while the hero's pause runs), the impact batch.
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
    int f = 0;
    float time = 0.0f;
    r.advance = [&] {
        if (r.wam.heroHitPaused()) {
            out.held.push_back(f);
            out.heldTime = time;
            return;
        }
        time += kDt;
        r.hero.clip.phase = time / FakeHero::kDuration;
        // The fire's own rule (0xaf8cb0): the clip time with a tenth of the frame's step has reached the impact's.
        if (out.crossFrame < 0 && time + 0.1f * kDt >= FakeHero::kImpactTime) out.crossFrame = f, out.crossTime = time;
    };
    for (; f < 130; ++f) {
        r.wam.setRealDt(kDt);
        const size_t before = r.wam.requestHits().size();
        r.frame(0);
        if (out.impactFrame < 0 && r.wam.requestHits().size() > before && r.wam.requestHits().back().impact == 0) out.impactFrame = f;
        // The ped's reaction asks its share when the target answers: a guest on the impact's frame, any other target on the next.
        if (out.impactFrame >= 0 && out.second < 0 && f == out.impactFrame + (guestMove ? 0 : 1)) {
            out.share = r.wam.pauseShare()->take(7);
            out.second = r.wam.pauseShare()->take(7);
        }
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
        {  // a synced guest's impact (dev/hitpause-1 frame 3979: 0.068 s; dev/hitaudio-1 4154, 5156, 5190 ...: the frame of the fire is the frame whose advance
           // brought the clip to the impact, and the clip stands at that time through the pause)
            const Run s = Scenario(argv, 0.068f, true);
            Check(s.impactFrame > 0, "the impact fires and sends its damage request (frame " + std::to_string(s.impactFrame) + ")");
            Check(s.impactFrame == s.crossFrame, "a synced impact fires in the frame whose graph advance reached the impact time (crossed in frame " +
                                                     std::to_string(s.crossFrame) + "), not a frame later");
            std::vector<int> want;
            for (int k = 1; k <= 4; ++k) want.push_back(s.impactFrame + k);
            Check(s.held == want, "a synced impact holds the anim on the 4 frames after the impact's frame (the take: 3980 .. 3983), not on its own");
            Check(s.heldTime == s.crossTime, "the clip stands at the time the fire saw (" + std::to_string(s.crossTime) + " s): no step between the fire and the hold (stands at " +
                                                 std::to_string(s.heldTime) + ")");
            Check(std::fabs(s.share - 0.068f) < 1e-6f, "the ped's reaction asked its share on the impact frame: the hero's 0.068 s, staged for the next frame, counts as applied");
            Check(s.second == 0.0f, "and gets it once");
        }
        {  // a target that is not a synced guest (dev/hitpause-1 frame 3571: 0.06 s, applied before the solve of the frame after the fire's)
            const Run s = Scenario(argv, 0.06f, false);
            Check(s.impactFrame == s.crossFrame, "its impact fires in the frame whose advance reached the impact time (fired in " + std::to_string(s.impactFrame) +
                                                     ", crossed in " + std::to_string(s.crossFrame) + ")");
            std::vector<int> want;
            for (int k = 1; k <= 4; ++k) want.push_back(s.impactFrame + k);
            Check(s.held == want, "a target that is no synced guest answers before the next frame's advance: that advance and the next 3 are held (the take: 3571 .. 3574)");
            Check(s.heldTime == s.crossTime, "the clip stands at the time the fire saw (" + std::to_string(s.crossTime) + " s; stands at " + std::to_string(s.heldTime) + ")");
            Check(std::fabs(s.share - 0.06f) < 1e-6f, "its ped's share is the hero's applied 0.06 s");
        }
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("hit_pause_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}

// MSM2's timed impact ("perfect hit", Hero::HeroJustFrameTracker: msm2/just_frame.h, docs/re/just-frame.md) on the host without a game: HostWam's tracker over
// the press rig. A ground combo's first move on a ped; the melee button is pressed again at a chosen frame around the move's impact. A press inside the window
// (HeroMeleeConfig.JustFrameWindowTime x 0.5 before the impact, or on a frame of the window after it) is a timed impact: one HeroTimedImpactEvent to the hero
// and the impact's mark; a press before the window, a press held from before the impact into the frames after it, and no press are not.
//   just_frame_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc>
#include <cstdio>
#include <string>

#include "actor_events.h"
#include "wam_press_rig.h"

using namespace msm2host;
using namespace msm2host::rig;

namespace {

struct Seen {
    std::string move;
    bool allows = false;
    int impactFrame = -1, timedFrame = -1;
    uint32_t timed = 0, events = 0;
    bool marked = false;
};
// The move runs 110 frames; the melee button is down on frames [down, up) counted from the move's start (none: down < 0).
Seen Run(const char* const* argv, int down, int up) {
    Seen out;
    Rig r(argv);
    r.hero.impactData = {{0xb2dda91f, msm2::wam::Crc32Name("kImpact_Light")}};  // ImpactLevel
    r.hero.clipOn = true;
    r.hero.clip.rate = 1.0f;
    r.hero.clip.duration = FakeHero::kDuration;
    r.hero.clip.phase = 0.0f;
    const Pick p = Press(r, kX, 12);
    if (!p.found || !r.wam.start(p.move, 0)) throw std::runtime_error("the X move did not start");
    out.move = p.name;
    out.allows = r.wam.move(p.move)->def[0x2cc] != 0;  // WAMDamageProperties.AllowJustFrame
    r.wam.takeStartHits();
    r.wam.setGuests({7});  // the combo's target is the move's synced guest (React_Combo_Ground_1 in the takes): it answers in the frame of the fire
    for (int i = 0; i < 4; ++i) r.frame(0);  // the button comes up
    takeActorEvents();
    for (int f = 0; f < 110; ++f) {
        const float t = float(f) * kDt;
        r.hero.clipOn = t < FakeHero::kDuration;
        r.hero.clip.phase = t / FakeHero::kDuration;
        r.wam.setRealDt(kDt);
        const uint32_t before = r.wam.timedImpacts();
        r.frame(f >= down && f < up ? kX : 0);
        for (const HostWam::HitFxOp& op : r.wam.takeHitFx())
            if (op.kind == HostWam::HitFxOp::Kind::Vibration && out.impactFrame < 0) out.impactFrame = f;
        if (r.wam.timedImpacts() != before && out.timedFrame < 0) out.timedFrame = f;
        for (const ActorEvent& e : takeActorEvents()) out.events += e.hash == msm2::justframe::kTimedImpactEvent;
        if (const uint8_t* c = r.wam.impactComponent()) out.marked = out.marked || c[0x1144] != 0;
    }
    out.timed = r.wam.timedImpacts();
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: just_frame_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc>\n");
        return 2;
    }
    try {
        const char* rigArgv[] = {argv[0], argv[1], argv[2], argv[3], argv[4]};
        const Seen none = Run(rigArgv, -1, -1);
        const int hit = none.impactFrame;
        std::printf("   the move %s (AllowJustFrame %d), its impact on frame %d\n", none.move.c_str(), int(none.allows), hit);
        Check(none.allows && hit > 10, "the X move on a ped allows the just frame and fires its impact");
        Check(none.timed == 0 && none.events == 0 && !none.marked, "no press: no timed impact");
        const Seen after = Run(rigArgv, hit + 2, hit + 5);
        Check(after.timed == 1 && after.events == 1 && after.timedFrame == hit + 2 && after.marked,
              "a press two frames after the impact: one timed impact on the press's frame, HeroTimedImpactEvent to the hero, the impact marked (timed on frame " +
                  std::to_string(after.timedFrame) + ")");
        const Seen just = Run(rigArgv, hit - 2, hit + 4);
        Check(just.timed == 1 && just.events == 1 && just.timedFrame == hit + 1,
              "a press two frames before the impact, still held: timed on the frame after the impact's (the tracker's update runs before the impact batch; " + std::to_string(just.timedFrame) + ")");
        const Seen early = Run(rigArgv, hit - 40, hit + 4);
        Check(early.timed == 0 && early.events == 0 && !early.marked, "a press 40 frames before the impact, still held: missed (older than the window at the impact)");
        const Seen late = Run(rigArgv, hit + 30, hit + 34);
        Check(late.timed == 0 && late.events == 0, "a press half a second after the impact: the window is over");
        const Seen twice = Run(rigArgv, hit + 1, hit + 2);
        const Seen again = Run(rigArgv, hit + 1, hit + 12);
        Check(twice.timed == 1 && again.timed == 1, "a tap and a long hold from the frame after the impact: one timed impact each");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "just_frame_host: %s\n", e.what());
        return 1;
    }
    std::printf("just_frame_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}

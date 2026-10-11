// The world's time scale around a finisher's impact: the one part of the knock-out's feel (docs/re/finisher-feel.md) the host has.
//
// What MSM2 does (dev/feedback-1, the finisher at frame 4751, clip aggro_finisher_26 / graph class Kill_v26): the global time scale
// (TimeScaleSystem, .data 0x9f97430) goes to 0.2 for 0.5 s of real time around the clip's SyncedAnimImpactEvent (impact at clip 2.324 s;
// the first slowed frame is clip 2.03 s, the first frame back up 2.52 s). The system follows the requested value at its channel's rate,
// MoveTowards(scale, target, rate, real dt) of 0x2dafaf0 with rate 30 / s (0x2db0190's default for a request without a time: 0x41f00000),
// which is why the take's ramps are two frames long (1.0 -> 0.5 -> 0.2 -> 0.2 ..., 0.2 -> 0.63 -> 1.0).
//
// STAND-INS, each one a guess the next take (re/specs/enemyreact/finisher_feel.spec) settles:
//  - WHO ASKS. MSM2's requester of that slow motion was not found (no clip event, no time scale call in the finisher's move code). The
//    host asks at every impact of every finisher move (selector bit 0), for the window [impact - lead, impact + tail] of the clip's time.
//    dev/feedback-1 is the only take of a finisher with that shape; dev/finisher-4's finisher (a 2-bar one) slows twice with 20-frame
//    ramps (a slower channel rate or a ramped request), and dev/finisher-5's short clip (1.8 s) does not slow at all: those moves get
//    this window here too, which is wrong for them.
//  - THE NUMBERS. The scale (0.2) and the window (lead 0.3, tail 0.2) are CombatCameraConfig.LastEnemyKillCameras.DefaultMeleeAttack's
//    ProceduralTimeScale.TimeScale and TimeScale.In.Start / .End (finisher_config.h); that those two are the window is a coincidence of
//    values the take supports, not a read of the code.
//  - THE HERO. MSM2 may run the hero at its own time scale during the slow motion (HeroTimeScaleManager, ActorTimeScaleMatch*);
//    unknown. On the host SET_TIME_SCALE slows GTA's whole world, Trevor included.
//  - ONE CHANNEL. The system has 28 channels; the host has this one and the dodge's (HostThreats' own envelope): the smaller scale wins
//    (MSM2's resolve takes the smallest requested scale of the frame).
// Not exact against MSM2: no function here is an exe oracle's. MoveTowards is port/math's (0x3113c10).
#pragma once
#include <cstdint>
#include <span>

#include "msm2/math.h"

namespace msm2host {

class FinisherFeel {
public:
    struct Window {
        float scale = 1.0f;  // the plateau (ProceduralTimeScale.TimeScale)
        float lead = 0.0f;   // seconds of the clip's time before an impact at which the slow motion is requested
        float tail = 0.0f;   // and after it
    };
    // The system's default channel rate (0x2db0190: a request with a negative time keeps 30.0).
    static constexpr float kRate = 30.0f;

    FinisherFeel() = default;
    explicit FinisherFeel(Window w) : w_(w) {}

    // One host frame. `active`: a finisher move runs (HostWam::impactClock); `clipTime`, `impacts`: its clip's time and its impact events'
    // times; `realDt`: the frame's unscaled time. Returns the global scale to apply.
    float frame(bool active, float clipTime, std::span<const float> impacts, float realDt) {
        float target = 1.0f;
        if (active)
            for (const float t : impacts)
                if (clipTime >= t - w_.lead && clipTime < t + w_.tail) target = w_.scale;
        scale_ = msm2::MoveTowards(scale_, target, kRate, realDt);
        return scale_;
    }
    float scale() const { return scale_; }
    void reset() { scale_ = 1.0f; }

private:
    Window w_;
    float scale_ = 1.0f;
};

}  // namespace msm2host

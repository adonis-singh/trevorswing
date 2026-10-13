// HeroEnvironmentManager 0x1094d38 creates Hero::Attitude for the playable hero.
#pragma once
#include "msm2/hero_attitude.h"
#include "ported.h"

namespace msm2host {
class HostAttitude {
public:
    explicit HostAttitude(SwingAnim& anim) : anim_(anim) {
        msm2::hero::AttitudeInit(state_);
        graphTag();  // Initial phase-B graph write before gameplay; subsequent frames run both phases.
    }
    void phaseA(float dt, msm2::hero::AttitudeInputs input) {
        input.profileMode = anim_.heroDefaultAttitude();
        input.frameTime = frameTime_.PhaseA(input.frameTime);
        msm2::hero::AttitudePhaseA(state_, dt, input);
    }
    void phaseB(float dt, const msm2::hero::AttitudeInputs& input) {
        graphTag();  // f0a370 writes the graph before updating timers/flags.
        msm2::hero::AttitudePhaseB(state_, dt, input);
        frameTime_.PhaseB(input.frameTime);
    }
    int32_t mode() const { return state_.mode; }  // Attitude +0x50

private:
    void graphTag() {
        constexpr uint32_t key = 0x5398d53b;
        auto& graph = anim_.heroGraph();
        if (const auto tag = msm2::hero::AttitudeGraphTag(state_, graph.Tag(key))) graph.SetTag(key, *tag);
    }
    SwingAnim& anim_;
    msm2::hero::Attitude state_{};
    msm2::hero::AttitudeFrameTime frameTime_;
};
}  // namespace msm2host

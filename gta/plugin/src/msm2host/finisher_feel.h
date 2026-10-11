// The world's time scale around a finisher: MSM2's own time scale system and ramped request component (port/timescale, exe oracle:
// tests/timescale), with the one part the take does not explain, who starts the component and with which numbers, left as a stand-in
// (docs/re/finisher-feel.md section 7).
//
// What MSM2 does (dev/finisher-feel-1, three finishers): the slow motion is a TimeScaleRamped component (channel 0x15) that asks the
// TimeScaleSystem for its scale every frame (blend in, hold for Duration real seconds, blend out), and the per-frame resolve (0x2dafaf0) moves
// the global scale to the strongest channel's scale with MoveTowards at the channel's rate (30 / s). The take's three windows: Kill_v6 (0.15,
// Duration 0.15, blend 0.1 in / 0.1 out), Kill_Heavy_v1 twice (0.2, Duration 0.4 or 0.5, blend 0.4 in / 0.1 out). dev/feedback-1's finisher
// (Kill_v26, no ts_* dump): 0.2 for 0.5 s of real time around the clip's impact, two-frame ramps, which is what a component with blends of 0
// gives under the system's 30 / s rate.
//
// EXACT (oracle-checked): the component's state machine and request, the system's request / set / resolve and the global scale's
// MoveTowards (timescale_oracle 1M cases; timescale_replay on the take: 138 component frames and 4356 resolves). The test replays the take's three
// windows through the pieces below.
// STAND-INS, each one a guess the next take (re/specs/enemyreact/finisher_feel.spec: ts_comp, cc_mupd) settles:
//  - WHO STARTS THE COMPONENT, AND WHEN. MSM2 creates it from an EVENT (handler 0x2daf370 on the time scale system, return address 0x2daf406 of the factory
//    0x28a42c0, dev/finisher-feel-2 ts_comp: the event carries a TimeScaleRampedPrius), but who posts the event and the per-move numbers' source were not found
//    (ts_start 0x2daf1b0 was never called; no clip event of the moves carries them; docs/re/finisher-feel.md section 9.2). Kill_v11's numbers (0.05 / 0.3 / 0.5 / 0.5,
//    exponents 0.5 / 0.15, two windows) are known too. The host starts one at every impact of a finisher move (selector bit 0) when the clip's time reaches
//    impact - lead, with Duration lead + tail and blends of 0 (feedback-1's shape) and the scale of the install's kill camera config
//    (CombatCameraConfig.LastEnemyKillCameras.DefaultMeleeAttack ProceduralTimeScale.TimeScale; lead / tail are TimeScale.In.Start / .End, a
//    coincidence of values the take supports). Kill_v6's and Kill_Heavy_v1's numbers (above) are known but not selected per move: the host
//    gives them feedback-1's window too, which is wrong for them; a move without a time scale (the 1.8 s clip 0x60e0258e) gets one as well,
//    except the two the takes name by class (NoTimeScale). Kill_v25 (0.5 for 13 frames, then 0.25 for 29) and Kill_Air_To_Ground_v1 (0.25 for 32
//    frames, dev/finisher-feel-3) are known too and not selected.
//  - THE HERO. MSM2 may run the hero at its own time scale during the slow motion (HeroTimeScaleManager, ActorTimeScaleMatch*); the live run of
//    round four supports real speed (GET_FRAME_TIME is scaled by SET_TIME_SCALE and Ported::step divides the hero's dt by the scale).
//  - ONE CHANNEL, NO EVENTS. The system here has this channel (0x15) only; the dodge's envelope stays HostThreats' and the smaller scale wins
//    (the resolve takes the smallest requested scale). The system's events (channel start / stop, the audio smoothing) are not posted: the
//    owner is absent (SystemEnv::HasOwner).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/math.h"
#include "msm2/timescale.h"

namespace msm2host {

class FinisherFeel {
public:
    struct Window {
        float scale = 1.0f;  // the plateau (ProceduralTimeScale.TimeScale)
        float lead = 0.0f;   // seconds of the clip's time before an impact at which the component starts
        float tail = 0.0f;   // and after it (the window's end is the component's Duration: lead + tail real seconds)
    };
    // One TimeScaleRamped component's prius (docs/re/finisher-feel.md section 7.1).
    struct Params {
        float scale = 1.0f, duration = 0.0f, blendIn = 0.0f, blendOut = 0.0f, exponentIn = 0.65f, exponentOut = 0.5f;
    };
    // The channel the finishers' components use (the take's 0x15).
    static constexpr uint32_t kChannel = 0x15;

    FinisherFeel() { init(); }
    explicit FinisherFeel(Window w) : w_(w) { init(); }

    // Starts a component now, as the engine's creator does: its first update of the creation frame (the take's) runs with no time.
    void start(const Params& p) {
        Comp c;
        std::memset(c.r.b, 0, sizeof c.r.b);
        c.r.at<uint32_t>(msm2::timescale::Ramped::kHandle) = ++handle_;
        c.r.at<float>(msm2::timescale::Ramped::kDuration) = p.duration;
        c.r.at<float>(msm2::timescale::Ramped::kTimeScale) = p.scale;
        c.r.at<uint32_t>(msm2::timescale::Ramped::kChannel) = kChannel;
        c.r.at<int32_t>(msm2::timescale::Ramped::kUnits) = 1;
        c.r.at<float>(msm2::timescale::Ramped::kBlendIn) = p.blendIn;
        c.r.at<float>(msm2::timescale::Ramped::kBlendOut) = p.blendOut;
        c.r.at<float>(msm2::timescale::Ramped::kExpIn) = p.exponentIn;
        c.r.at<float>(msm2::timescale::Ramped::kExpOut) = p.exponentOut;
        comps_.push_back(c);
        update(comps_.back(), 0.0f);
    }

    // STAND-IN with the one above (who starts the component): the finisher moves MSM2's takes show without any time scale request, by hero class
    // (dev/finisher-feel-3: Kill_v13 at frame 7718 and Kill_v23 at 9410, the global scale 1 for the whole move, no TimeScaleRamped component).
    static bool NoTimeScale(uint32_t heroClass) { return heroClass == 0x95e7ef1d || heroClass == 0xbecabcde; }

    // One host frame: the components of the frame, then the system's resolve. `active`: a finisher move runs (HostWam::impactClock); `clipTime`,
    // `impacts`: its clip's time and its impact events' times; `realDt`: the frame's unscaled time. Returns the global scale to apply.
    float frame(bool active, float clipTime, std::span<const float> impacts, float realDt) {
        if (!active) started_.clear();
        if (active) {
            if (started_.size() < impacts.size()) started_.resize(impacts.size(), false);
            for (size_t i = 0; i < impacts.size(); ++i) {
                if (started_[i] || !(clipTime >= impacts[i] - w_.lead && clipTime < impacts[i] + w_.tail)) continue;
                started_[i] = true;
                start(Params{w_.scale, w_.lead + w_.tail, 0.0f, 0.0f});
            }
        }
        env_.realDt = realDt;
        const float simDt = float(msm2::sf(realDt) * msm2::sf(sys_.at<float>(msm2::timescale::System::kGlobal)));
        for (size_t i = 0; i < comps_.size();) {
            update(comps_[i], simDt);
            if (comps_[i].done) comps_.erase(comps_.begin() + long(i));
            else ++i;
        }
        msm2::timescale::Resolve(sys_, env_);
        return scale();
    }
    float scale() const { return sys_.at<float>(msm2::timescale::System::kGlobal); }
    void reset() {
        comps_.clear();
        started_.clear();
        init();
    }

private:
    struct Comp {
        alignas(16) msm2::timescale::Ramped r;
        bool done = false;
    };
    // The engine calls the component's functions make: no owner (no events), no actor clock (units 1 only), the removal runs the release.
    struct Env final : msm2::timescale::SystemEnv, msm2::timescale::RampedEnv {
        double realDt = 0;
        msm2::timescale::System* sys = nullptr;
        Comp* current = nullptr;
        double RealDt() override { return realDt; }
        void SetGlobalDouble(double) override {}
        void CallFirstSlow(msm2::timescale::System&) override {}
        void CallLastRestore(msm2::timescale::System&) override {}
        bool HasOwner() override { return false; }
        float ChannelTable(int) override { return 0.0f; }
        void PostEvent(uint32_t, int) override {}
        void PostSystemStart(int) override {}
        void PostSystemStop() override {}
        void PostSlowEntered() override {}
        void LogChange(float) override {}
        void Smoothed(float, msm2::timescale::System&) override {}
        void ClearSlowed(msm2::timescale::System&) override {}
        bool ActorScale(uint32_t, float*) override { return false; }
        void PostBlendOut(float, float) override {}
        void Disable() override {
            current->r.at<uint8_t>(0x25) = (current->r.at<uint8_t>(0x25) & 0xfe) | 2;
            msm2::timescale::RampedRelease(current->r, *sys);
            current->done = true;
        }
    };

    void init() {
        using S = msm2::timescale::System;
        std::memset(sys_.b, 0, sizeof sys_.b);
        sys_.at<float>(S::kGlobal) = 1.0f;
        sys_.at<float>(S::kSmoothed) = 1.0f;
        for (int c = 0; c < msm2::timescale::kChannels; ++c) {
            sys_.at<float>(S::kScale + 4 * c) = 1.0f;
            sys_.at<float>(S::kPrevScale + 4 * c) = 1.0f;
            sys_.at<float>(S::kRate + 4 * c) = 30.0f;
            sys_.at<uint32_t>(S::kRequests + 0x24 * c + 4) = msm2::timescale::kNoRequestBits;
            sys_.at<uint8_t>(S::kEnabled + c) = 1;
        }
        sys_.at<int32_t>(S::kActive) = int32_t(kChannel);
        env_.sys = &sys_;
    }
    void update(Comp& c, float simDt) {
        env_.current = &c;
        msm2::timescale::RampedUpdate(c.r, sys_, simDt, env_);
    }

    Window w_;
    alignas(16) msm2::timescale::System sys_;
    Env env_;
    std::vector<Comp> comps_;
    std::vector<bool> started_;
    uint32_t handle_ = 0;
};

}  // namespace msm2host

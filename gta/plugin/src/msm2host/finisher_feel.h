// The world's time scale around a finisher or any other melee move: MSM2's own time scale system and ramped request component (port/timescale, exe oracle:
// tests/timescale), started by the clips' own events (docs/re/finisher-feel.md sections 7, 9 and 16).
//
// What MSM2 does: a clip's TimeScaleStartEvent (0x659a8191; on hero clips and on camera clips) and the playing camera clip's AnimCameraTimeScaleStartEvent (0xdc029525) carry a
// TimeScaleRampedPrius or TimeScaleBasePrius (TimeScale, Duration, DurationUnits, BlendIn/Out Duration and Exponent, Channel); when the clip's time
// passes the event, the event handler 0x2daf370 on the time scale system makes a TimeScaleRamped component from the prius. The component asks the
// TimeScaleSystem for its scale every frame (blend in, hold for Duration, blend out) on its channel, and the per-frame resolve (0x2dafaf0) moves the
// global scale to the strongest channel's scale with MoveTowards at the channel's rate (30 / s). TimeScaleCancelEvent (0x298310ec) names a channel.
// The numbers are read from the install's clips at run time (assets::ClipEvents); nothing is tabled.
//
// EXACT (oracle-checked): the component's state machine and request, the system's request / set / resolve and the global scale's MoveTowards
// (timescale_oracle 1M cases; timescale_replay on dev/finisher-feel-1: 138 component frames and 4356 resolves). The events' numbers and times are the
// install's; tests/host/finisher_feel_host.cpp replays Kill_v11, Kill_Heavy_v1, Kill_v6 and Kill_v25 through this class against the takes' global scale.
// THE CHANNEL OF AN EVENT THAT NAMES NONE is MSM2's rule, read from the exe: the melee system filters every TimeScaleStartEvent before the time scale
// system sees it (0x10b7ac0, registered by 0xc40cf0): when the prius' Channel is 0 and the event's actor is the hero or a Camera actor, and the hero's
// current WAM move kills its target (the move's WAMDamageProperties.KillsTarget, 0x10b7090: [move +0x194] with the move's own copy, else [def +0x2c4]) or
// a stealth takedown runs (HeroStealthAttackManager +0x15a0 bit 0: not hosted), the Channel becomes 21 (kHeroMeleeKill); otherwise it stays 0
// (kHeroMelee). The takes agree: Kill_v6, Kill_Heavy_v1, Kill_v11 (hero clips) and Kill_Air_To_Ground_v1 (camera clip) on 21. The filter is on
// TimeScaleStartEvent only: an AnimCameraTimeScaleStartEvent keeps its prius' channel (Kill_v25: 0). A named channel is used as named.
// THE CLOCKS: an event is compared with the clock of the clip that carries it, the hero clip's own time or the camera clip's; both run on the scaled game
// time, on the host as in MSM2 (the second event of a move comes later in real frames by what the first window stretched: Kill_v11's at E+127).
// STAND-INS, each named with what would settle it:
//  - TimeScaleBasePrius runs as a Ramped component with blends of 0 (the exe's TimeScaleBase update was not read; the Base class defaults are TimeScale 1,
//    Duration 1, 0x9fc4aa0). DurationUnits kAnimTime (the hero actor's anim scale, ActorScale) runs as game time: the host has no actor scale to give.
//  - TimeScaleCancelEvent ends the running components of its channel with the component's release (scale 1 requested once); the handler 0x2daf360 was not read.
//    AnimCameraTimeScaleCancelEvent (0xe536ff6d) is not hosted.
//  - ONE SYSTEM WITHOUT EVENTS. The channels' priorities and default types are zero, the system's events (channel start / stop, the audio smoothing)
//    are not posted: the owner is absent (SystemEnv::HasOwner). The dodge's envelope stays HostThreats' and the smaller scale wins.
//  - HeroAnimSetLocalTimeScaleEvent (0x85847721, the hero's own rate inside a move), hit pause and sound are not hosted.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/math.h"
#include "msm2/timescale.h"

namespace msm2host {

// One TimeScaleRamped component's prius (docs/re/finisher-feel.md section 7.1): channel is the TimeScale channel enum (d4d128f9), units the DurationUnits
// enum (7d9b794e: 0 kGameTime, 1 kRealWorldTime, 2 kAnimTime), which is the component's +0x58.
struct TimeScaleParams {
    float scale = 1.0f, duration = 0.0f, blendIn = 0.0f, blendOut = 0.0f, exponentIn = 0.65f, exponentOut = 0.5f;
    uint32_t channel = 0;
    int32_t units = 0;
};

// One clip event of the time scale family, as the install authors it.
struct ClipTimeScaleEvent {
    bool cancel = false;     // a TimeScaleCancelEvent
    float time = 0.0f;       // seconds on the clock of the clip that carries it: time / 65535 * the clip's duration
    TimeScaleParams params;  // a start event's component
    bool killFilter = false; // a TimeScaleStartEvent whose prius names no channel: 0x10b7ac0 moves it to kHeroMeleeKill in a killing move
    uint32_t channel = 0;    // a cancel event's
};

class FinisherFeel {
public:
    using Params = TimeScaleParams;
    static constexpr uint32_t kHeroMeleeKill = 21;  // the TimeScale channel enum's kHeroMeleeKill (data/re/enums.tsv d4d128f9)

    FinisherFeel() { init(); }

    // Starts a component now, as the engine's creator does: its first update of the creation frame (the take's) runs with no time.
    void start(const Params& p) {
        Comp c;
        std::memset(c.r.b, 0, sizeof c.r.b);
        c.r.at<uint32_t>(msm2::timescale::Ramped::kHandle) = ++handle_;
        c.r.at<float>(msm2::timescale::Ramped::kDuration) = p.duration;
        c.r.at<float>(msm2::timescale::Ramped::kTimeScale) = p.scale;
        c.r.at<uint32_t>(msm2::timescale::Ramped::kChannel) = p.channel;
        c.r.at<int32_t>(msm2::timescale::Ramped::kUnits) = p.units;
        c.r.at<float>(msm2::timescale::Ramped::kBlendIn) = p.blendIn;
        c.r.at<float>(msm2::timescale::Ramped::kBlendOut) = p.blendOut;
        c.r.at<float>(msm2::timescale::Ramped::kExpIn) = p.exponentIn;
        c.r.at<float>(msm2::timescale::Ramped::kExpOut) = p.exponentOut;
        comps_.push_back(c);
        update(comps_.back(), 0.0f);
    }

    // The events of the hero clip(s) the playing move uses, and of the camera clip the anim camera plays (a new list restarts the track: nothing fired).
    void setHeroEvents(std::vector<ClipTimeScaleEvent> events);
    void setCameraEvents(std::vector<ClipTimeScaleEvent> events);
    bool heroTrackEmpty() const;

    // One host frame: the events whose time the clips' clocks have passed fire (a hero clip that is not playing, or a camera that is not active, fires
    // nothing and rearms its track), then the components of the frame, then the system's resolve. `heroTime`, `cameraTime`: the clips' times in
    // seconds; `realDt`: the frame's unscaled time. Returns the global scale to apply.
    float frame(bool heroPlaying, float heroTime, bool cameraPlaying, float cameraTime, float realDt);
    // TimeScaleCancelEvent's handler 0x2daf360 -> 0x2daf240(system, channel), which the melee manager also calls for channels 0 and 21 at every move's
    // start and end (port/melee/manager.cpp TimeScaleClear): the channel's components are removed (0x29ba570) and its request reset.
    void cancel(uint32_t channel) {
        for (Comp& c : comps_)
            if (c.r.at<uint32_t>(msm2::timescale::Ramped::kChannel) == channel) {
                env_.current = &c;
                env_.Disable();
            }
        comps_.erase(std::remove_if(comps_.begin(), comps_.end(), [](const Comp& c) { return c.done; }), comps_.end());
    }
    // HeroTimeScaleManager's update (msm2/hero_timescale.h, hosted in webshooter.cpp) sets its record's world scale straight on a channel before the frame's
    // resolve, 0x2db0190(system, channel, scale, -1, null, type), and clears the channel when no record runs: 0x2daf240, which after the components' removal
    // (cancel) resets the channel's request and sets its scale to 1 (read from the disassembly; port/timescale's Set is the oracle-checked one).
    const msm2::timescale::System& system() const { return sys_; }
    void channelSet(uint32_t channel, float scale, int32_t type) { msm2::timescale::Set(sys_, channel, scale, -1.0f, nullptr, type, env_); }
    void channelClear(uint32_t channel) {
        if (channel > 0x1b) return;
        cancel(channel);
        sys_.at<uint32_t>(msm2::timescale::System::kRequests + 0x24 * channel + 4) = msm2::timescale::kNoRequestBits;
        sys_.at<uint32_t>(msm2::timescale::System::kRequests + 0x24 * channel) = 0;
        channelSet(channel, 1.0f, 0);
    }
    // The hero's current WAM move kills its target (0x10b7090's test): an unnamed TimeScaleStartEvent fired from now on runs on kHeroMeleeKill.
    void setKillMove(bool kills) { killMove_ = kills; }

    float scale() const { return sys_.at<float>(msm2::timescale::System::kGlobal); }
    void reset() {
        comps_.clear();
        hero_ = {};
        camera_ = {};
        init();
    }

private:
    struct Comp {
        alignas(16) msm2::timescale::Ramped r;
        bool done = false;
    };
    bool killMove_ = false;
    struct Track {
        std::vector<ClipTimeScaleEvent> events;
        std::vector<bool> fired;
        float last = 0.0f;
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
        env_.sys = &sys_;
    }
    void update(Comp& c, float simDt) {
        env_.current = &c;
        msm2::timescale::RampedUpdate(c.r, sys_, simDt, env_);
    }
    void fire(const ClipTimeScaleEvent& e);
    void tick(Track& t, bool playing, float time);

    alignas(16) msm2::timescale::System sys_;
    Env env_;
    std::vector<Comp> comps_;
    Track hero_, camera_;
    uint32_t handle_ = 0;
};

inline void FinisherFeel::setHeroEvents(std::vector<ClipTimeScaleEvent> events) {
    hero_.events = std::move(events);
    hero_.fired.assign(hero_.events.size(), false);
    hero_.last = 0.0f;
}
inline void FinisherFeel::setCameraEvents(std::vector<ClipTimeScaleEvent> events) {
    camera_.events = std::move(events);
    camera_.fired.assign(camera_.events.size(), false);
    camera_.last = 0.0f;
}
inline bool FinisherFeel::heroTrackEmpty() const { return hero_.events.empty(); }

inline void FinisherFeel::fire(const ClipTimeScaleEvent& e) {
    if (e.cancel) return cancel(e.channel);
    Params p = e.params;
    if (e.killFilter && killMove_) p.channel = kHeroMeleeKill;
    start(p);
}

inline void FinisherFeel::tick(Track& t, bool playing, float time) {
    if (!playing) {
        t.fired.assign(t.events.size(), false);
        t.last = 0.0f;
        return;
    }
    if (time < t.last) t.fired.assign(t.events.size(), false);  // the clip restarted
    t.last = time;
    for (size_t i = 0; i < t.events.size(); ++i) {
        if (t.fired[i] || time < t.events[i].time) continue;
        t.fired[i] = true;
        fire(t.events[i]);
    }
}

inline float FinisherFeel::frame(bool heroPlaying, float heroTime, bool cameraPlaying, float cameraTime, float realDt) {
    tick(hero_, heroPlaying, heroTime);
    tick(camera_, cameraPlaying, cameraTime);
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

// ---- the events from the install --------------------------------------------------------------------------------------------

// The TimeScale channel enum's names in value order (data/re/enums.tsv, hash d4d128f9), and the DurationUnits enum's (7d9b794e).
inline uint32_t TimeScaleChannelOf(const msm2::assets::EventEnum& e) {
    static const char* const kNames[] = {"kHeroMelee", "kQuickSelect", "kBoss", "kIncomingAttack", "kGame", "kScript", "kHeroFocus", "kHeroRangedTargetSelect",
                                         "kHeroObserveTargeting", "kHeroComboInput", "kDodge", "kSpiderAssault", "kHeroAimMode", "kVehicleTakedown",
                                         "kCombatChoreography", "kQTE", "kTutorialMessage", "kCombatKillingBlow", "kCine2", "kAirAssist", "kHeroTimeScale",
                                         "kHeroMeleeKill", "kGeneric", "kMidTeamup", "kLoading", "kHeroDeath", "kSwingCorner", "kSimpleDodge"};
    constexpr uint32_t kCount = sizeof kNames / sizeof *kNames;
    if (const uint32_t* v = std::get_if<uint32_t>(&e)) {
        if (*v >= kCount) throw std::runtime_error("time scale event: channel number out of range");
        return *v;
    }
    const std::string& s = std::get<std::string>(e);
    for (uint32_t i = 0; i < kCount; ++i)
        if (s == kNames[i]) return i;
    throw std::runtime_error("time scale event: unknown channel " + s);
}
inline int32_t TimeScaleUnitsOf(const msm2::assets::EventEnum& e) {
    if (const uint32_t* v = std::get_if<uint32_t>(&e)) {
        if (*v > 2) throw std::runtime_error("time scale event: DurationUnits out of range");
        return int32_t(*v);
    }
    const std::string& s = std::get<std::string>(e);
    if (s == "kGameTime") return 0;
    if (s == "kRealWorldTime") return 1;
    if (s == "kAnimTime") return 2;
    throw std::runtime_error("time scale event: unknown DurationUnits " + s);
}

// The component an event's prius makes, with the class defaults for the fields the clip leaves out (the exe's own default images, tests/wam type_defaults on
// the type: TimeScaleRampedPrius 0x9fc4bf0 has TimeScale 0, Duration 0, units 0, Channel 0, BlendIn/Out 0.15, exponents 0.65 / 0.65; TimeScaleBasePrius 0x9fc4aa0
// has TimeScale 1, Duration 1, units 0, Channel 0 and no blends). False for a prius type that is neither.
inline bool TimeScaleParamsOf(const msm2::assets::TimeScaleEventFields& f, FinisherFeel::Params* out) {
    if (!f.priusType) return false;
    FinisherFeel::Params p;
    if (*f.priusType == "TimeScaleRampedPrius") {
        p = FinisherFeel::Params{0.0f, 0.0f, 0.15f, 0.15f, 0.65f, 0.65f, 0, 0};
    } else if (*f.priusType == "TimeScaleBasePrius") {
        p = FinisherFeel::Params{1.0f, 1.0f, 0.0f, 0.0f, 0.65f, 0.65f, 0, 0};
    } else {
        return false;
    }
    if (f.timeScale) p.scale = *f.timeScale;
    if (f.duration) p.duration = *f.duration;
    if (f.blendInDuration) p.blendIn = *f.blendInDuration;
    if (f.blendInExponent) p.exponentIn = *f.blendInExponent;
    if (f.blendOutDuration) p.blendOut = *f.blendOutDuration;
    if (f.blendOutExponent) p.exponentOut = *f.blendOutExponent;
    if (f.channel) p.channel = TimeScaleChannelOf(*f.channel);
    if (f.durationUnits) p.units = TimeScaleUnitsOf(*f.durationUnits);
    *out = p;
    return true;
}

// The time scale events of one clip asset (a hero clip's or a camera clip's): TimeScaleStartEvent and AnimCameraTimeScaleStartEvent, not the disabled ones
// (IsEnabled false), and TimeScaleCancelEvent. Sorted by time.
inline std::vector<ClipTimeScaleEvent> ClipTimeScaleEventsOf(std::span<const uint8_t> clipAsset) {
    const msm2::assets::Dat1 dat(clipAsset);
    const float duration = msm2::assets::ClipDuration(dat);
    std::vector<ClipTimeScaleEvent> out;
    for (const msm2::assets::AnimEvent& e : msm2::assets::ClipEvents(dat)) {
        const auto f = e.TimeScale();
        if (!f) continue;
        ClipTimeScaleEvent c;
        c.time = float(e.time) / 65535.0f * duration;
        if (f->cancel) {
            c.cancel = true;
            c.channel = f->channel ? TimeScaleChannelOf(*f->channel) : 0;  // the class default
        } else {
            if (f->isEnabled && !*f->isEnabled) continue;
            if (!TimeScaleParamsOf(*f, &c.params)) continue;
            c.killFilter = e.type == msm2::assets::kTimeScaleStartEvent && c.params.channel == 0;
        }
        out.push_back(c);
    }
    std::stable_sort(out.begin(), out.end(), [](const ClipTimeScaleEvent& a, const ClipTimeScaleEvent& b) { return a.time < b.time; });
    return out;
}

// The hero clips' events by asset id, read from the install on first use.
class ClipTimeScaleEvents {
public:
    explicit ClipTimeScaleEvents(const msm2::assets::Archives& archives) : archives_(&archives) {}
    // The merged events of these hero clips (the events of a move's clips are on one clock: the instance's).
    std::vector<ClipTimeScaleEvent> ofHeroClips(const std::vector<uint64_t>& assets) {
        std::vector<ClipTimeScaleEvent> out;
        for (const uint64_t id : assets) {
            auto it = cache_.find(id);
            if (it == cache_.end()) {
                std::vector<ClipTimeScaleEvent> events;
                try {
                    events = ClipTimeScaleEventsOf(archives_->Extract(id));
                } catch (const std::exception& e) {
                    std::fprintf(stderr, "timescale: clip %016llx: %s\n", (unsigned long long)id, e.what());
                }
                it = cache_.emplace(id, std::move(events)).first;
            }
            out.insert(out.end(), it->second.begin(), it->second.end());
        }
        std::stable_sort(out.begin(), out.end(), [](const ClipTimeScaleEvent& a, const ClipTimeScaleEvent& b) { return a.time < b.time; });
        return out;
    }

private:
    const msm2::assets::Archives* archives_;
    std::map<uint64_t, std::vector<ClipTimeScaleEvent>> cache_;
};

}  // namespace msm2host

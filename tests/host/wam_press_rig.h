// The WAM press rig shared by finisher_press_host and takedown_press_host: HostWam (gta/plugin/src/msm2host/wam.cpp) with Peter's WAM graph,
// the hero's real button cache (the snapshot of MSM2's), GTA peds as targets and HostFinisher's trackers, over a fake hero standing still
// on a flat floor at the origin facing +z. A test presses buttons (Press) and reads the move the picker asks for.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "msm2/anim_impact.h"
#include "msm2/finisher.h"
#include "msm2/melee_manager.h"
#include "msm2/melee_transition.h"
#include "msm2/wam_picker.h"
#include "mxcsr.h"
#include "tminput.h"
#include "wam.h"

namespace msm2host::rig {

inline int fails = 0;
inline void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

struct TrapHunter final : msm2::hunter::HunterEngine {
    Mat4 HeroMatrix() override { __builtin_trap(); }
    bool EntityPos(uint32_t, Vec3*) override { __builtin_trap(); }
    uint32_t IssueRay(const Vec3&, const Vec3&) override { __builtin_trap(); }
    bool RayHit(uint32_t, Vec3*) override { __builtin_trap(); }
    void SetBatchFlags(uint16_t) override { __builtin_trap(); }
    void ClearBatchFlags(uint16_t) override { __builtin_trap(); }
};

// The hero on a flat floor facing +z; everything MSM2 reads from a state the test does not run is the standing hero's.
struct FakeHero final : WamHero {
    HostTmInput input;
    TrapHunter engine;
    msm2::hunter::Hunter swingHunter{};
    alignas(16) uint8_t moverImage[0x780] = {};
    uint32_t rngState[4] = {0x1234567u, 0x2345678u, 0x3456789u, 0x456789au};
    uint32_t frameCount = 0;
    explicit FakeHero(const std::string& buttons) : input(buttons) {
        const float contact = 1.0f, up[3] = {0, 1, 0};
        std::memcpy(moverImage + 0x6dc, &contact, 4);
        std::memcpy(moverImage + 0x2ec, up, 12);
    }
    Mat4 matrix() override {
        Mat4 m{};
        m.r[0] = {1, 0, 0, 0};
        m.r[1] = {0, 1, 0, 0};
        m.r[2] = {0, 0, 1, 0};
        m.r[3] = {0, 0, 0, 1};
        return m;
    }
    msm2::input::ButtonCache& buttons() override { return input.cache(); }
    float stickAmount() override { return 0.0f; }
    Vec3 stickDirection() override { return {0, 0, 1}; }
    float inputWindow() override { return 0.2f; }
    uint32_t tmFrame() override { return frameCount; }
    float animTime() override { return 0.0f; }
    uint8_t combatState() override { return 3; }
    bool abilityLocked(uint32_t) override { return false; }
    const uint8_t* mover() override { return moverImage; }
    Vec3 moverVelocity() override { return {0, 0, 0}; }
    bool trackerSprint() override { return false; }
    msm2::hunter::Hunter& hunter() override { return swingHunter; }
    msm2::hunter::HunterEngine& hunterEngine() override { return engine; }
    bool swingAttachPoint(const Vec3&) override { return false; }
    uint32_t* rng() override { return rngState; }
    // The finisher's clip as dev/finisher-5 recorded it (docs/log/claude-finisher.md "Round three"): 0x60e0258e, one impact event at
    // 1.3839 s, NoTargetTime 0.25004 s, no trail event; the test sets the clip's phase each frame (clipOn).
    static constexpr uint32_t kClip = 0x60e0258e;
    static constexpr float kImpactTime = 1.3839424f, kNoTargetTime = 0.2500445f, kDuration = 1.8f;
    bool clipOn = false;
    // The impact event's payload fields (name hash, raw value) beyond the class defaults, e.g. HitPauseDuration 0x04e7e2a7.
    std::vector<std::pair<uint32_t, uint32_t>> impactData;
    int impactCount = 1;  // the clip's impact events, all with impactData
    msm2::animgraph::Instance clip{};
    uint32_t currentAnim() override { return clipOn ? 1 : 0; }
    uint32_t probeAnim(uint32_t) override { return clipOn ? 1 : 0; }
    void releaseAnim(uint32_t) override {}
    float animDuration(uint32_t) override { return 1.0f; }
    uint32_t animClass(uint32_t) override { return clipOn ? kClip : 0; }
    float animEvent(uint32_t, uint32_t hash) override { return clipOn && hash == msm2::animimpact::kNoTargetTime ? kNoTargetTime : -1.0f; }
    float animParam(uint32_t) override { return 0.0f; }
    std::vector<float> animEvents(uint32_t, uint32_t hash) override {
        std::vector<float> v;
        if (clipOn && hash == msm2::animimpact::kImpactEvent)
            for (int i = 0; i < impactCount; ++i) v.push_back(kImpactTime - 0.4f * float(impactCount - 1 - i));  // the last at kImpactTime
        return v;
    }
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> animEventData(uint32_t, uint32_t hash) override {
        using Data = std::vector<std::vector<std::pair<uint32_t, uint32_t>>>;
        return clipOn && hash == msm2::animimpact::kImpactEvent ? Data(size_t(impactCount), impactData) : Data{};
    }
    const msm2::animgraph::Instance* currentOf(uint32_t) override { return clipOn ? &clip : nullptr; }
    bool macro(uint32_t) override { return false; }
    const uint8_t* beamIdle() override { return nullptr; }
    bool wallGrasp() override { return false; }
    void trackerFallMode0() override {}
    void trackerF146() override {}
};

inline constexpr uint16_t kX = 0x4000, kY = 0x8000, kB = 0x2000;
inline constexpr float kDt = 1.0f / 60.0f;

struct Rig {
    FakeHero hero;
    HostWam wam;
    double now;
    std::vector<WorldPed> peds;
    // The default ped: 1.5 m in front of the hero, facing him, standing, healthy, aware of him.
    static WorldPed FacingPed() {
        WorldPed p;
        p.entity = 7;
        p.m.r[0] = {-1, 0, 0, 0};
        p.m.r[1] = {0, 1, 0, 0};
        p.m.r[2] = {0, 0, -1, 0};
        p.m.r[3] = {0, 0, 1.5f, 1};
        p.visible = true;
        p.groundTime = 2.0f;
        p.health = 150.0f;
        return p;
    }
    Rig(const char* const* argv, const WorldPed& ped = FacingPed())
        : hero(argv[4]), wam(argv[2], argv[3], hero, loadFinisherInstall(msm2::assets::Archives(argv[1]))), now(hero.input.startTime() + 1.0) {
        g_focusFull = false;  // the scenarios set the bars themselves (fillBars)
        wam.reset(now);
        peds.push_back(ped);
        for (int i = 0; i < 5; ++i) frame(0);  // the trackers' first updates and the picker's idle frames
    }
    // One frame: the pad into the cache, HostWam's frame and updates.
    void frame(uint16_t buttons) {
        now += kDt;
        ++hero.frameCount;
        hero.input.frame({buttons, 0, 0, 0, 0, 0, 0}, now, kDt);
        wam.frame(now, now, kDt, peds);
        wam.update();
        if (advance) advance();  // the frame's graph advance (Ported::animAdvance), between the updates and the impact batch
        wam.impactBatch();
    }
    std::function<void()> advance;
    void fillBars(int full) {  // the bars as a fight leaves them: `full` bars of three full, the next one a little filled
        HostFinisher& f = wam.finisher();
        f.resetFocus(0.0f);
        msm2::finisher::AddFocus(f.focus(), full * 100.0f + (full < 3 ? 40.0f : 0.0f), 0, f);
        f.takeEvents();
    }
    uint32_t fullBars() { return wam.finisher().focus().at<uint32_t>(msm2::finisher::Focus::kFull); }
};

// The action name of a move.
inline std::string Name(HostWam& w, uint32_t move) {
    const msm2::wam::WamMove* m = w.move(move);
    if (!m) return "(none)";
    return std::string(*reinterpret_cast<const char* const*>(m->def + 0x28), *reinterpret_cast<const uint32_t*>(m->def + 0x30));
}

// Holds `buttons` for `frames` frames asking for a move each frame (as the ground states' transition does); returns the first
// move picked, its name, and whether any frame picked one.
struct Pick {
    bool found = false;
    uint32_t move = 0;
    std::string name = "(none)";
    uint32_t targets = 0;
    int32_t targetCount = 0;
    int frame = -1;
};
inline Pick Press(Rig& r, uint16_t buttons, int frames) {
    Pick p;
    for (int i = 0; i < frames && !p.found; ++i) {
        r.frame(buttons);
        msm2::state::WamAttack q;
        if (r.wam.query(q)) {
            p.found = true;
            p.move = q.move;
            p.name = Name(r.wam, q.move);
            p.targetCount = q.targetCount;
            p.targets = q.target;
            p.frame = i;
        }
    }
    return p;
}

}  // namespace msm2host::rig

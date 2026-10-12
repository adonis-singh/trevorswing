// MSM2's camera reaction to a melee hit on the hosted camera: Camera2::CombatCameraHitEffects (port/melee/hit_effects.cpp, docs/re/hit-effects.md).
// The component belongs to MSM2's combat camera; its lens offset (+0xe0) is added to that camera's lens each frame (0x990870: 0x9d3df0, 0x2983b20).
// Hosted: the lens kick. The melee manager's CombatCameraStart arms it for a move with a target (the FOV entry of the move's FOVLevel, of its name, of its
// kPopUp / kComboEnder tag, or of the clip's impact level; blend times and values from configs/camera/camera_combat_camera_hit_effects.config of the install),
// the update runs on the hero clip's time, and the offset is added to the hosted camera's lens.
// STAND-INS, each because the host has no MSM2 combat camera:
//  - the base lens is the hosted follow camera's, not the combat camera's 80 degrees;
//  - the phase-out near the hero (FOVChangePhaseOut) is off: it needs the camera actor's CombatCameraMover distance (+0x568). In dev/hitpause-1 the three
//    recorded kicks reach the full -4 / -7.5 / -7.5 degrees, which the formula with the install's values gives at no positive distance;
//  - no custom combat camera context cancels the kick (the context blender's +0x57c8 is taken as 0);
//  - the clip record is the hero graph's current instance of the class the move started with: MSM2 keeps the record by its id while the instance lives
//    (also while it blends out), so the host's return to the idle decay can come earlier than MSM2's;
//  - the joint tracking (the camera's yaw, pitch and roll following the hero's cameraTarget joint, 0x9d43b0 / 0x9d28e0 / 0x9d3e00) is not ported: its words
//    are armed and damped, nothing reads them.
#pragma once
#include <array>
#include <cstdint>
#include <string>

#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/hit_effects.h"
#include "msm2/wam_graph.h"

namespace msm2host {

// CameraHitEffectsConfig from the install; a field the asset leaves out is 0 (the classes' SetDefaults 0x1dcaaa0 / 0x1dcabc0 / 0x1dcabf0 set no number).
inline msm2::hitfx::Config LoadHitEffectsConfig(const msm2::assets::Archives& archives, const char* path = "configs/camera/camera_combat_camera_hit_effects.config") {
    using msm2::assets::ConfigNode;
    const auto config = msm2::assets::LoadConfig(archives, path);
    const auto number = [](const ConfigNode* n, const char* name) {
        const ConfigNode* f = n ? n->find(name) : nullptr;
        return f ? f->f32() : 0.0f;
    };
    const auto name = [](const ConfigNode& n) {
        const ConfigNode* f = n.find("Name");
        return f ? msm2::wam::Crc32Name(f->text) : 0u;
    };
    msm2::hitfx::Config c;
    if (const ConfigNode* list = config.content.find("FOVNamedEntries"))
        for (const ConfigNode& e : list->items) {
            const ConfigNode* t = e.find("BlendTimes");
            c.fov.push_back({name(e), number(&e, "FOVChange"), uint8_t(number(&e, "UseCustomBlending") != 0.0f), number(t, "RelativeStartTime"),
                             number(t, "BlendInDuration"), number(t, "RelativeEndTime"), number(t, "BlendOutDuration")});
        }
    if (const ConfigNode* list = config.content.find("JointTrackingNamedEntries"))
        for (const ConfigNode& e : list->items)
            c.joint.push_back({name(e), number(&e, "YawScale"), number(&e, "PitchScale"), number(&e, "RollScale"), number(&e, "MaxRoll"),
                               uint8_t(number(&e, "TrackInCameraSpace") != 0.0f), uint8_t(number(&e, "OverrideResetGainValues") != 0.0f),
                               number(&e, "ResetGain"), number(&e, "ResetRollGain")});
    const ConfigNode* t = config.content.find("FOVDefaultBlendTimes");
    c.relStart = number(t, "RelativeStartTime"), c.blendIn = number(t, "BlendInDuration"), c.relEnd = number(t, "RelativeEndTime"), c.blendOut = number(t, "BlendOutDuration");
    c.resetGain = number(&config.content, "JointTrackingResetGain"), c.resetRollGain = number(&config.content, "JointTrackingResetRollGain");
    const ConfigNode* p = config.content.find("FOVChangePhaseOut");
    c.phaseStart = number(p, "DistanceToStartPhaseOut"), c.phaseFull = number(p, "DistanceForFullPhaseOut"), c.phasePercent = number(p, "PhaseOutTargetPercent");
    return c;
}

class HostHitFx {
public:
    void setConfig(msm2::hitfx::Config c) {
        config_ = std::move(c);
        loaded_ = true;
    }
    bool loaded() const { return loaded_; }
    // Mode entry: the component as its Init leaves it (0x9d24b0: 0x9d3210).
    void reset(double now) {
        Now e(now);
        c_.fill(0);
        msm2::hitfx::Reset(c_.data(), e);
        clipClass_ = 0;
        lastClip_ = false;
    }
    // 0x9d3570 at the melee manager's CombatCameraStart: def is the move's def, selector its tags, in the clip's events (HostWam::HitFxOp), clip the started
    // class's current instance. MSM2 starts a move after the component's update of that frame (dev/hitpause-1: the lens takes one more step, then stands still).
    void start(uint32_t move, const uint8_t* def, uint64_t selector, uint32_t clipClass, msm2::hitfx::StartIn in, const msm2::animgraph::Instance* clip, double now) {
        if (!loaded_) return;
        Now e(now);
        msm2::hitfx::MoveStart(c_.data(), config_, move, def, selector, msm2::wam::Crc32Name("kPopUp"), msm2::wam::Crc32Name("kComboEnder"), &in);
        static constexpr const char* kLevels[] = {"kImpact_None", "kImpact_Light", "kImpact_Medium", "kImpact_Heavy", "kImpact_Extreme"};
        for (int i = 0; i < 5; i++) in.levelName[i] = msm2::wam::Crc32Name(kLevels[i]);
        in.mover = false;  // STAND-IN: no CombatCameraMover (the phase-out is off)
        msm2::hitfx::Start(c_.data(), config_, in, e);
        clipClass_ = clipClass;
        remember(clip);
    }
    void end(double now) {  // 0x9d3fe0 at the manager's CombatCameraMoveEnd
        Now e(now);
        msm2::hitfx::End(c_.data(), e);
    }
    uint32_t clipClass() const { return clipClass_; }
    // 0x9d4930 once a camera frame, before the frame's starts: clip is the started class's current instance in the hero graph, null when it is gone. The component
    // updates before the frame's animation solve, so it reads the clip time the last frame ended with (dev/hitpause-1: the kick's first step, frame 3986).
    void frame(float dt, const msm2::animgraph::Instance* clip, double now) {
        if (!loaded_) return;
        Now e(now);
        msm2::hitfx::UpdateIn in;
        in.clip = lastClip_;
        in.clipTime = lastTime_;  // the record's +0x400 x +0x3f4
        msm2::hitfx::Update(c_.data(), dt, in, e);
        remember(clip);
    }
    float lens(float base) const { return msm2::hitfx::Lens(c_.data(), base); }  // 0x9d3df0, radians
    float offset() const { return lens(0.0f); }
    uint8_t state() const { return c_[msm2::hitfx::kFovState]; }
    const uint8_t* component() const { return c_.data(); }

private:
    struct Now final : msm2::hitfx::Env {
        explicit Now(double now) : now(now) {}
        float Clock(uint8_t) override { return float(now); }  // the StateValues' clock 0xc10e6e0 (their flags name no other)
        double now;
    };
    msm2::hitfx::Config config_;
    bool loaded_ = false;
    std::array<uint8_t, msm2::hitfx::kSize> c_{};
    uint32_t clipClass_ = 0;
    bool lastClip_ = false;  // the clip record as the last frame left it
    float lastTime_ = 0;
    void remember(const msm2::animgraph::Instance* clip) {
        lastClip_ = clip != nullptr;
        lastTime_ = clip ? clip->duration * clip->phase : 0.0f;
    }
};

}  // namespace msm2host

// MSM2's camera reaction to a melee hit on the hosted camera: Camera2::CombatCameraHitEffects (port/melee/hit_effects.cpp, docs/re/hit-effects.md).
// The component belongs to MSM2's combat camera; its lens offset (+0xe0) is added to that camera's lens each frame (0x990870: 0x9d3df0, 0x2983b20).
// Hosted: the lens kick. The melee manager's CombatCameraStart arms it for a move with a target (the FOV entry of the move's FOVLevel, of its name, of its
// kPopUp / kComboEnder tag, or of the clip's impact level; blend times and values from configs/camera/camera_combat_camera_hit_effects.config of the install,
// the class defaults for what the asset leaves out), the update runs on the hero clip's time, and the offset is added to the hosted camera's lens.
// Hosted too: joint tracking and roll (the camera turns after the hero's cameraTarget joint while a move tracks: yaw about +Y, pitch about the camera's X row,
// a roll against the yaw's speed), on the camera's rendered matrix.
// STAND-INS:
//  - the base lens and matrix are the hosted follow camera's (MSM2's hero camera in a fight shows 80 degrees);
//  - the phase-out near the hero (FOVChangePhaseOut) is off: 0x9d36c0 applies it only when the camera's actor has a CombatCameraMover, and in dev/hitpause-1
//    the hero camera's mover is a FollowCameraMover (its vf14 0x999a50 runs every frame of the fight) and the three recorded kicks reach the full values;
//  - no custom combat camera context cancels the kick (the context blender's +0x57c8 is taken as 0);
//  - the clip record is the hero graph's current instance of the class the move started with: MSM2 keeps the record by its id while the instance lives
//    (also while it blends out), so the host's return to the idle decay can come earlier than MSM2's;
//  - the tracked actor's AnimController transforms (+0x5b4 / +0x5d4, which the sample turns the joint by) are taken as identity and its flag +0x48 bit 12
//    (the tracking holds) as clear: what they are is not read;
//  - the turn is applied to the rendered camera only: MSM2 writes it to the camera actor, whose matrix the hero's controls read.
#pragma once
#include <array>
#include <cstdint>
#include <string>

#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/hit_effects.h"
#include "msm2/wam_graph.h"

namespace msm2host {

// CameraHitEffectsConfig from the install; a field the asset leaves out keeps the class default (msm2::hitfx::Config's initializers).
inline msm2::hitfx::Config LoadHitEffectsConfig(const msm2::assets::Archives& archives, const char* path = "configs/camera/camera_combat_camera_hit_effects.config") {
    using msm2::assets::ConfigNode;
    const auto config = msm2::assets::LoadConfig(archives, path);
    const auto number = [](const ConfigNode* n, const char* name, float* out) {
        if (const ConfigNode* f = n ? n->find(name) : nullptr) *out = f->f32();
    };
    const auto flag = [](const ConfigNode* n, const char* name, uint8_t* out) {
        if (const ConfigNode* f = n ? n->find(name) : nullptr) *out = f->number != 0;
    };
    const auto name = [](const ConfigNode& n) {
        const ConfigNode* f = n.find("Name");
        return f ? msm2::wam::Crc32Name(f->text) : 0u;
    };
    const auto times = [&](const ConfigNode* t, float* relStart, float* blendIn, float* relEnd, float* blendOut) {
        number(t, "RelativeStartTime", relStart), number(t, "BlendInDuration", blendIn), number(t, "RelativeEndTime", relEnd), number(t, "BlendOutDuration", blendOut);
    };
    msm2::hitfx::Config c;
    if (const ConfigNode* list = config.content.find("FOVNamedEntries"))
        for (const ConfigNode& e : list->items) {
            msm2::hitfx::FovEntry f;
            f.name = name(e);
            number(&e, "FOVChange", &f.change), flag(&e, "UseCustomBlending", &f.custom);
            times(e.find("BlendTimes"), &f.relStart, &f.blendIn, &f.relEnd, &f.blendOut);
            c.fov.push_back(f);
        }
    if (const ConfigNode* list = config.content.find("JointTrackingNamedEntries"))
        for (const ConfigNode& e : list->items) {
            msm2::hitfx::JointEntry j;
            j.name = name(e);
            number(&e, "YawScale", &j.yaw), number(&e, "PitchScale", &j.pitch), number(&e, "RollScale", &j.roll), number(&e, "MaxRoll", &j.maxRoll);
            flag(&e, "TrackInCameraSpace", &j.cameraSpace), flag(&e, "OverrideResetGainValues", &j.overrideReset);
            number(&e, "ResetGain", &j.resetGain), number(&e, "ResetRollGain", &j.resetRollGain);
            c.joint.push_back(j);
        }
    times(config.content.find("FOVDefaultBlendTimes"), &c.relStart, &c.blendIn, &c.relEnd, &c.blendOut);
    const ConfigNode* root = &config.content;
    number(root, "JointTrackingMaxDegreesPerFrame", &c.maxDegreesPerFrame), number(root, "JointTrackingYawSpeedToRoll", &c.yawSpeedToRoll);
    number(root, "JointTrackingResetGain", &c.resetGain), number(root, "JointTrackingResetRollGain", &c.resetRollGain);
    number(root, "JointTrackingMinDistanceToCamera", &c.minDistance);
    const ConfigNode* p = config.content.find("FOVChangePhaseOut");
    number(p, "DistanceToStartPhaseOut", &c.phaseStart), number(p, "DistanceForFullPhaseOut", &c.phaseFull), number(p, "PhaseOutTargetPercent", &c.phasePercent);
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
    // Joint tracking and roll. 0x9d43b0 before the frame's update: joint is the hero's cameraTarget joint (0x6fa4c3e9) in the hero's model space (0x2b15dc0).
    // fromStart: the tracked actor's AnimController +0x5b4 / +0x5c4, the graph's root from the clip's start (pose::ControllerRoots::fromStart); its second
    // transform (+0x5d4 / +0x5e4) is the identity on every sample of dev/hitfx-2. The controller's hold flag (+0x48 bit 12, set on 115 of the take's 1597
    // samples) is not read: clear.
    void track(const msm2::Mat4* joint, const msm2::animgraph::Graph::RootPose& fromStart) {
        if (!loaded_) return;
        msm2::hitfx::TrackIn in;
        in.clip = lastClip_ && joint != nullptr;
        if (joint) in.joint = {joint->r[3].x, joint->r[3].y, joint->r[3].z};
        in.qa = fromStart.q, in.pa = fromStart.t;
        in.qb = {0.0f, 0.0f, 0.0f, 1.0f};
        msm2::hitfx::Track(c_.data(), in);
    }
    // 0x9d3e00 in the camera mover's update (FollowCameraMover vf14 0x999a50): the camera's matrix turned by the tracking's yaw and pitch and the roll.
    msm2::Mat4 turn(float dt, const msm2::Mat4& camera, const msm2::Mat4& hero) {
        if (!loaded_) return camera;
        msm2::hitfx::SolveIn in;
        in.node = true, in.hero = hero, in.camera = camera;
        return msm2::hitfx::Turn(c_.data(), config_, dt, in);
    }
    float lens(float base) const { return msm2::hitfx::Lens(c_.data(), base); }  // 0x9d3df0, radians
    float offset() const { return lens(0.0f); }
    uint8_t state() const { return c_[msm2::hitfx::kFovState]; }
    bool tracking() const { return c_[msm2::hitfx::kJointState] != 0; }  // a move's joint tracking is on (0x9d43b0 samples only then)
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

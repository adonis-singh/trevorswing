// The ported MSM2 follow camera (port/camera) on the host: HeroCameraManager's FollowController (+0x3a8), the
// FollowCameraMover of the camera actor, its camera matrix, lens FOV, collision component and Follower modifier,
// run in MSM2's order. Each frame, after the hero update: targetFrame() and update() (HeroCameraManager::Update: the
// camera target 0x1064220, mover stick config choice 0x1062c30, camera settings choice 0x1062ef0, FollowController::
// Update 0xf7ee30 and Output 0xf7be60); then targetUpdate() (the camera's CameraTargetBlender), frameA() (mover vf
// 0x68 0x9999c0), frameB() (vf 0x70 0x999a50) and targetEnd(). CameraEnter 0x105ea30 (swing OnEnter) is enter(),
// inside the hero update. Camera settings (FollowCameraUserConfig) are applied as 0x105def0 does when the choice changes.
// Engine reads come from a CameraWorld; the hero states call the HeroCameraManager API methods below and write
// controller and mover fields through controller() and mover(). Everything is MSM2 space; call inside
// GameMxcsr. Contract: docs/re/swing-camera.md "Host camera".
#pragma once
#include "answers.h"
#include "msm2/camera.h"
#include "msm2/camera_blend.h"
#include "msm2/camera_target.h"
#include "msm2/mover.h"

namespace msm2host {

namespace cam = msm2::camera;

// The camera actor's FollowModifierFollower component, with the engine reads of its next update.
class HostFollower final : public cam::FollowModifier {
public:
    cam::FollowModFollower m{};
    cam::FollowerGame g{};
    cam::TargetFacingGame tg{};
    bool Update(cam::FollowModCtx& ctx, bool last) override;
    float FadeTime() const override { return m.tf.fade_time; }
};

// The FollowModifierTargetSettle 0x105fa00 puts in an override camera slot, with the engine reads of its next update.
class HostSettle final : public cam::FollowModifier {
public:
    cam::FollowModSettle m{};
    cam::TargetSettleGame g{};
    bool Update(cam::FollowModCtx& ctx, bool last) override {
        return cam::FollowModifierTargetSettle_Update(m, ctx, last, g);
    }
    float FadeTime() const override { return m.tf.fade_time; }
};

// Engine reads of each camera call. The host camera points the late update (g.pos.hero) at its controller and
// the collision (g.pos.coll) at its component when the world sets them non-null.
class CameraWorld {
public:
    virtual ~CameraWorld() = default;
    // Game time 0x14c10e6e0 of the frame.
    virtual double time() = 0;
    // FollowController::Update inputs. The host camera fills g.swing.cam_q / cam_q_dive from its Follower; the world
    // sets g.swing_world.follow_active (cm+0x1a8 is the active camera, HostCamera::followActive) and points
    // g.swing_world.calls at HostCamera::swingCalls() or its own answers.
    virtual void controller(const cam::FollowController& c, bool snap, cam::FollowControllerGame& g) = 0;
    // The camera object vf 0x120 matrix read by the Output pivot.
    virtual msm2::Mat4 pivotCamera() = 0;
    virtual void frameA(const cam::FollowCameraMover& mv, cam::MoverFrameAGame& g) = 0;
    // g.step.mod_list: the camera object's modifiers in priority order, with follower() in its place; the world
    // sets follower()->g / tg, and after it the live override slots (HostCamera::overrideSlot) in ascending priority
    // with their g. The host sets g.step.cfg and src_cfg (its stick config choice, stickOverride()).
    virtual void frameB(const cam::FollowCameraMover& mv, cam::MoverFrameBGame& g) = 0;
    // Camera settings choice 0x1062ef0: the assets and every input but the controller mode.
    virtual void settings(cam::CameraSettingsSet& set, cam::CameraSettingsState& st) = 0;
    // Mover stick config choice 0x1062c30: the configs and every input but the controller mode.
    virtual void moverConfig(cam::MoverConfigSet& set, cam::MoverConfigState& st) = 0;
    // Mover vf 0x58 0x3344290 at the next step: the stick config of a component overriding the mover's, or null.
    virtual const cam::CameraStickConfig* stickOverride() = 0;
    // State of a Follower component the settings apply 0x105def0 creates (0x9884b0) before applying to it.
    virtual cam::FollowModFollower newFollower() = 0;
    // CameraTargetBlender update inputs of the camera's blender (batch 0x3333460): dt (State_Dt) and hold_req
    // (!0x3361940 of the camera actor). The host sets the rest from its camera target component.
    virtual void target(cam::CameraTargetGame& g) = 0;
    // Engine reads of the camera target update 0x1064220. The host sets cam_height and last_pos.
    virtual void targetInputs(cam::CameraTargetInputs& in) = 0;
    // 0x3533c10 of the hero's surface (0x35139d0 of the mover) and of the camera's surface ([[cm+0x78]+0x100]).
    virtual msm2::Vec3 riderPoint(const msm2::Vec3& p) = 0;
    virtual msm2::Vec3 cameraSurfacePoint(const msm2::Vec3& p) = 0;
    // The position chain of the camera activation's snap (vf 0xb8 with dt 0 and collision).
    virtual void activation(const cam::FollowCameraMover& mv, cam::MoverPosGame& g) = 0;
};

// The camera's CameraCollisionLine query (vf 0x60, CameraCollision_Query) on the world's sphere sweeps; the world
// points g.pos.cg.query at it.
class WorldCollisionQuery final : public cam::CollisionQuery {
public:
    using Observer = void (*)(const answers::CameraCollision&);
    WorldCollisionQuery(const cam::CollisionLineCfg& cfg, cam::CollisionSweeps& sweeps, Observer observer = nullptr)
        : cfg_(cfg), sweeps_(sweeps), observer_(observer) {}
    const cam::CollisionLine& query(const msm2::Vec3& from, const msm2::Vec3& dir, float margin, float min_dist,
                                    float& d_target, float& d_limit) override {
        cam::CameraCollision_Query(line_, cfg_, game_, from, dir, margin, min_dist, d_target, d_limit, sweeps_);
        if (observer_) {
            const answers::CameraCollision answer{from, dir, margin, min_dist, cfg_.r_target, cfg_.r_limit,
                                                   d_target, d_limit, uint32_t(cfg_.enabled), uint32_t(game_.platform),
                                                   game_.offset, line_};
            observer_(answer);
        }
        return line_;
    }
    void enable(bool on) { cfg_.enabled = on; }
    void game(const cam::CollisionQueryGame& g) { game_ = g; }

private:
    cam::CollisionLineCfg cfg_;
    cam::CollisionQueryGame game_;
    cam::CollisionSweeps& sweeps_;
    Observer observer_;
    cam::CollisionLine line_{};
};

class HostCamera {
public:
    // SwingCam's override owner id (global 0x14b1f6c24, set at startup; this is its recorded value).
    static constexpr uint32_t kSwingCamOwner = 0x67f193d0;

    // settings: the asset applied at the start (cm+0x398); blender: the camera actor's CameraTargetBlender; stick:
    // the mover's stick config at the start (+0x50); roll / pitch: the camera actor's effect components; target /
    // yaw: cm+0x80 / cm+0x2f0; target_mat: the target component's matrix of the last frame (cm+0x1c0).
    HostCamera(const cam::FollowController& c, const cam::FollowCameraMover& mv, const msm2::Mat4& matrix,
               float lensFov, const cam::CameraCollision& coll, const cam::FollowCameraUserConfig* settings,
               const cam::CameraTargetBlender& blender, const cam::CameraStickConfig* stick,
               const cam::CameraRollEffect& roll, const cam::CameraPitchEffect& pitch,
               const cam::HeroCameraTarget& target, const cam::HeroCameraTargetYaw& yaw, const msm2::Mat4& target_mat);

    // HeroCameraManager::Update: the camera target update 0x1064220 (targetFrame), then update(): stick and settings
    // choices and FollowController::Update (with Output).
    void targetFrame(float dt, CameraWorld& w);
    void update(bool snap, CameraWorld& w);
    // 0x1061090(cm, slot, &p, flags), see HeroCameraTarget_At.
    void targetAt(int slot, const msm2::Vec3& p, uint32_t flags, CameraWorld& w);
    // The hero states' own writes of cm+0x80 (mode) and +0x84 (release).
    void targetMode(int32_t mode, int32_t release) {
        targetState().src.mode = mode;
        targetState().src.release = release;
    }
    // HeroCameraManager vf34 0x1058d10, from HTM 0x11396f0 at every hero state change before the new state's
    // OnEnter, its target part: with release 2, flags &= 0x5f and mode 0, or 1 while the mover's +0x45c is set.
    // Not hosted: its cm+0x1308 / +0x130c bit 1, the +0x12a0 countdown, FollowController 0xf7dec0 (+0x1263 with
    // +0x1258 > 0) and +0x142d.
    void targetStateChange(const msm2::mover::MoverStandard& m);
    // HeroCameraManager_BatchC 0x105a760 at the end of the frame: the target matrix kept for the next velocity.
    void targetEnd() { targetLast_ = target_.mat; }
    // cm+0x1f0: the target position BatchC kept.
    msm2::Vec3 targetLastPos() const { return {targetLast_.r[3].x, targetLast_.r[3].y, targetLast_.r[3].z}; }
    // The HeroCameraManager bytes the hero states write directly: +0x80..+0x18c is the target (the velocity override
    // +0x14c..+0x158 is SwingCameraHint).
    uint8_t* managerBytes() { return mgr_; }
    cam::HeroCameraTarget& targetState() { return *reinterpret_cast<cam::HeroCameraTarget*>(mgr_ + 0x80); }
    cam::HeroCameraTargetYaw& targetYaw() { return yaw_; }
    // The hero's CameraTargetManual (handle cm+0x1bc): vf 0x58 matrix (row 3 vf 0x50), 0x60 up, 0x68 velocity,
    // 0x98 surface velocity, 0xa0 turn.
    cam::CameraTargetManual& target() { return target_; }
    // CameraEnter 0x105ea30: FollowController::Update without snap, the settings choice, then target mode 1.
    void enter(CameraWorld& w);
    // Camera cut 0x105bf70(cm, time, &zero, 0, 1) while the camera system's active camera is this one: cut() is its
    // FollowController::Update with snap (the world supplies dt 0.01), cutPush() queues its desc (0x35df670): flags
    // 0x2181, type 1, ease 1 / 1, `time` (cm+0x1270, which zeroes it, is never set on the host), no look-at point,
    // distance limit 0. The next systemUpdate() pushes it (0x2986790): the mover activation vf12 0x3344360 with this
    // camera as the previous one (its reset vf 0xf0 0x999f60, then the snap), then a blend node on top of the layer
    // from a copy of view() to this camera, the copy held relative to the camera's matrix after the activation. The
    // push's system update 0x2987820 does not run (the same camera before and after).
    void cut(CameraWorld& w);
    void cutPush(float time) {
        pushPending_ = true;
        pushTime_ = time;
    }
    // The camera system's update of this camera's layer (0x2987820) at the end of the frame: a queued push runs (it
    // copies the view of the last update: dev/camera-cut1's from node is the previous frame's view, its to node the
    // camera after the activation), the camera's node takes matrix() and lensFov(), and a blend node on top advances
    // by dt (0x2987f60) and leaves at weight 1.
    void systemUpdate(float dt, CameraWorld& w);
    // The layer's top node (0x2985240): the shown camera and its lens FOV (radians).
    const msm2::Mat4& view() const { return blending_ ? blend_.m : node_.m; }
    float viewFov() const { return blending_ ? blend_.fov : node_.fov; }
    bool blending() const { return blending_; }
    // The actual unblended camera-system node, including its placed view and lens metadata.
    const cam::CameraNode& node() const { return node_; }
    // Camera reset 0x105f0e0 while the camera system's active camera is this one (hero states call it, also from
    // their camera callbacks inside HeroCameraManager::Update before update()): the settings in force applied
    // again (0x105def0), 0x99a5c0(mover, 1) (the mover reset vf 0xf0 0x999f60 while +0x3d0 is clear, then +0x3d0 =
    // 1), then the mover stick config choice. The world clears cm+0x1303 (moverConfig st.f1303).
    void reset(CameraWorld& w);
    // Camera reset 0x105f0e0 while another camera is the active camera (a combat camera ends): FollowController::Update
    // (the world supplies dt 0.01) with snap when the camera component's 0x29838f0 value is 0, the camera-system
    // activation (not part of the host camera), then reset().
    void resetInactive(bool snap, CameraWorld& w);
    // 0x105f0e0 returning from an external camera with no MSM2 LookCameraMover: componentBlend is the own
    // camera's 0x29838f0 result, previous is the camera-system top node. Negative time selects native 0.75 s.
    // The activation is queued before any self-cut and consumed by systemUpdate (0x35df670 -> 0x2986790).
    // request: the blend's type and flags as the caller's request function made them (0x105f0e0 for the combat camera's hand-back: type 1, flags
    // 0x81; msm2/combat_request.h); null: the system's own for a camera handed back (type 0; flags 0x81, with 2 for a cut).
    // With a request the push (0x2986790) runs at once, not at systemUpdate: the combat camera's request is applied inside the selection, before this camera's own
    // frame (activateFrom, then the frame, then systemUpdate).
    struct BlendRequest {
        uint32_t type, flags;
    };
    const cam::CameraNode& blendNode() const { return blend_; }  // the blend the last push started (its type, flags and duration)
    void activateFrom(const cam::CameraNode& previous, float componentBlend, float time, CameraWorld& w, const BlendRequest* request = nullptr);
    // The camera system's activation (0x2986790) of this camera with no previous camera, as when a level starts
    // on it: the mover activation vf12 0x3344360 with no previous camera component (behind the target at the
    // Follower's default pitch, the reset vf 0xf0 0x999f60 and the snap) and the node at the camera, no blend node.
    void activateFirst(CameraWorld& w);
    // CameraTargetBlender update 0x33343f0 of the camera's blender, between update() and frameA(). The mover pivots
    // on its position (0x3333780) in the frame of the target matrix (camera object vf 0x58).
    void targetUpdate(CameraWorld& w);
    void frameA(CameraWorld& w);
    void frameB(float dt, bool collide, CameraWorld& w);

    // Camera transform [[mover+0x10]]: rows X, Y (up), Z (forward), translation.
    const msm2::Mat4& matrix() const { return matrix_; }
    // Lens FOV (camera component +0x74), radians.
    float lensFov() const { return lens_; }
    // HeroCameraManager vf20 (+0xa0), read by Swing_Steering 0x1331c40.
    float turn() const { return cam::HeroCameraManager_vf20(mv_); }
    // Camera effects of the camera actor (port/camera/effects.cpp). HeroCameraManager::Update sets their targets
    // (SwingCam 0x9be2c0 when it runs past its early return, Output 0x9bd8a0 on every update). MSM2 applies them
    // after frameB (roll 0x9bdfb0, then pitch 0x9bd580; dt = the frame time as float) and removes them at the
    // start of the next frame before the hero update (0x9bdd90, then 0x9bd370); the transform in between is the
    // rendered camera. live = the spring gate 0x2983a60, false while another camera (a combat camera) is the active
    // camera; the springs then snap to their targets.
    void applyRoll(float dt, bool live) { matrix_ = cam::CameraRollEffect_Apply(rollFx_, matrix_, dt, live); }
    void applyPitch(float dt, bool live) { matrix_ = cam::CameraPitchEffect_Apply(pitchFx_, matrix_, dt, live); }
    void removeRoll() { matrix_ = cam::CameraRollEffect_Remove(rollFx_, matrix_); }
    void removePitch() { matrix_ = cam::CameraPitchEffect_Remove(pitchFx_, matrix_); }
    cam::CameraRollEffect& rollEffect() { return rollFx_; }
    cam::CameraPitchEffect& pitchEffect() { return pitchFx_; }
    // Follower reads of the last FollowController update (SwingCam: 0x105d280, 0x105e120 by followActive()), as
    // SwingCam made them.
    struct FollowerReads {
        float cam_q, cam_q_dive;
        bool follow_active;
    };
    const FollowerReads& followerReads() const { return reads_; }

    // The camera actor gets a (new) Follower component / loses it.
    void setFollower(const cam::FollowModFollower& f);
    void removeFollower() { hasFollower_ = false; }
    HostFollower* follower() { return hasFollower_ ? &follower_ : nullptr; }

    // HeroCameraManager API (each does nothing without a Follower).
    void followerRoll(float src, float gain);                          // 0x1060cd0
    void followerEnable(bool on, bool reset, uint32_t kind, double time);  // 0x1060870
    void followerInputNow(double time);                                // 0x105f7f0
    void followerInputClear();                                         // 0x1061950

    // Override camera slots of the main camera (cm+0x220 + 4 * slot); only TargetSettles are hosted. A slot's
    // modifier leaves once its update removed it (comp_flags bit 1, at the end of frameB).
    static constexpr int kOverrideSlots = 6;
    // 0x105fce0: handle 0 for slot 0, 1 or 3 while slot 5 holds a modifier without destroy_on_complete, else
    // 0x105fa00 replaces the slot's modifier with a TargetSettle from d and the slot's new handle. (Its test of slot
    // 1 for slot 0 also needs the comp state [[cm+0x78]+0x120]+0x68 == 2, which the host never has.)
    uint32_t settleSlot(int slot, const cam::CameraSettleDesc& d, double time);
    // 0x105fce0 from a caller the host does not run: when the write is accepted, 0x105fa00 removes the slot's
    // modifier (the new one is not the host's).
    void foreignOverride(int slot);
    // 0x105c380(cm, slot, complete): complete sets the slot modifier's destroy_on_complete, else removes it.
    void clearSlot(int slot, bool complete);
    HostSettle* overrideSlot(int slot) { return live_[slot] ? &ovr_[slot] : nullptr; }
    // cm+0x220 + 4 * slot: the slot's last handle (0x29bd7b0 resolves it while the modifier lives).
    uint32_t slotHandle(int slot) const { return handle_[slot]; }
    bool overrideLive() const;
    // The live slot modifier with handle h (0x29bd7b0), or null.
    HostSettle* settle(uint32_t h);
    // 0x105e120 at this point of the running FollowController update: the world's g.swing_world.follow_active, no
    // live override slot, and the Follower (when there is one) idle. Kept in followerReads().
    bool followActive();
    // SwingCam's HeroCameraManager calls on this camera, for g.swing_world.calls.
    cam::SwingCamCalls& swingCalls() {
        swingCalls_.c = this;
        return swingCalls_;
    }
    // SwingCam BaseOffset's 0x105f7f0 inside the running update (its 0x105d280 read is then 0).
    void swingInputNow() {
        inputNow_ = true;
        followerInputNow(time_);
    }
    // FollowController forced mode request slots: 0xf7df50, 0xf7bfc0.
    void forceMode(int32_t mode, int slot) { cam::FollowController_ForceMode(ctrl_, mode, slot); }
    void clearMode(int slot) { cam::FollowController_ClearMode(ctrl_, slot); }
    // HeroStateSlingshotPlant 0x1311d50: the asset's block (0xf7dd50, CamBlock_Copy) with the offset x of the
    // controller's blend, the blend spring 0xf7def0, then the block override 0xf7ddf0.
    void blockIn(const cam::CamBlockConfig& asset, float gain, float damp, float speed);
    void blockOut(float gain, float damp, float speed, float delay) {
        cam::FollowController_PopBlock(ctrl_, gain, damp, speed, delay);
    }
    // FollowController pivot requests 0xf7de20, 0xf7e5f0, 0xf7e040 / 0xf7dfa0 and 0xf7e220 (their camera object vf
    // 0x120 matrix is target().mat), and 0xf7dee0 (+0xec1).
    void pivotUp(const msm2::Vec3& up, bool b) { cam::FollowController_PivotUp(ctrl_, up, b); }
    void pivotPoint(const msm2::Vec3& p) { cam::FollowController_PivotPoint(ctrl_, p, target_.mat); }
    void pivotRelease() { cam::FollowController_PivotRelease(ctrl_, target_.mat); }
    void pivotRelease(float gain, float damp, float rate) {
        cam::FollowController_PivotRelease(ctrl_, target_.mat, gain, damp, rate);
    }
    void pivotFromWorld(bool follow) {
        msm2::Mat4 world = target_.mat;
        world.r[3] = {blender_.pos.x, blender_.pos.y, blender_.pos.z, 1.0f};
        cam::FollowController_PivotFromWorld(ctrl_, target_.mat, world, follow);
    }
    void freeze(bool on) { ctrl_.frozen = on; }
    // SwingCam (cm+0xc98) 0xf745f0, 0xf745e0.
    void swingZOverride(const float (&p)[8]) { cam::SwingCam_SetZOverride(ctrl_.swingcam, p); }
    void swingPitchToTarget() { cam::SwingCam_PitchToTarget(ctrl_.swingcam); }
    // Override settings slot 0..2 (cm+0x2c0..; the highest set slot wins over the chosen asset): 0x1061440, and
    // 0x105c520 with null. Slot 1 is the camera config volumes' (0x1066f40).
    void settingsSlot(int slot, const cam::FollowCameraUserConfig* s, CameraWorld& w);
    const cam::FollowCameraUserConfig* settings() const { return settings_; }
    // The mover's stick config (+0x50) as the host chose it.
    const cam::CameraStickConfig* stickConfig() const { return stick_; }
    // Settings applies (0x105def0) so far and the last asset applied.
    uint32_t applies() const { return applies_; }
    const cam::FollowCameraUserConfig* lastApplied() const { return lastApplied_; }
    // Mover pitch limit overrides in degrees (cm+0x12d4 / +0x12d8; kNoLimit = the asset's), then the current asset
    // applied again: 0x10614d0, and 0x105c530 with kNoLimit.
    static constexpr float kNoLimit = 1e30f;
    void pitchLimits(float min, float max, CameraWorld& w);

    cam::FollowController& controller() { return ctrl_; }
    cam::FollowCameraMover& mover() { return mv_; }
    cam::CameraCollision& collision() { return coll_; }
    msm2::Mat4& matrixState() { return matrix_; }
    float& lensState() { return lens_; }
    // Seed the camera-system base node too: the first push copies its prior view (0x2986790).
    void placeView(const msm2::Mat4& matrix, float lensFov) {
        matrix_ = node_.m = node_.pose = matrix;
        lens_ = node_.fov = lensFov;
    }
    cam::CameraTargetBlender& blender() { return blender_; }

private:
    struct TargetCalls final : cam::CameraTargetWorld {
        HostCamera* c;
        CameraWorld* w;
        TargetCalls(HostCamera* c, CameraWorld* w) : c(c), w(w) {}
        msm2::Vec3 riderPoint(const msm2::Vec3& p) override { return w->riderPoint(p); }
        msm2::Vec3 cameraSurfacePoint(const msm2::Vec3& p) override { return w->cameraSurfacePoint(p); }
        // cm+0x12b0 is 0 in every recorded frame.
        bool joint(msm2::Mat4&) override { return false; }
        void blenderSnap() override { cam::CameraTargetBlender_Snap(c->blender_, false); }
    };
    cam::CameraTargetInputs targetInputs(CameraWorld& w);

    struct SwingCalls final : cam::SwingCamCalls {
        HostCamera* c = nullptr;  // set by swingCalls()
        bool aimLive(uint32_t h) override { return c->settle(h) != nullptr; }
        void aimUpdate(uint32_t h, const msm2::Vec3& dir, float a, float b, float cc) override {
            cam::FollowModifierTargetFacing_Retarget(c->settle(h)->m.tf, dir, a, b, cc);
        }
        uint32_t aimCreate(const cam::CameraSettleDesc& d) override { return c->settleSlot(0, d, c->time_); }
        // Whether slot 0 holds it (0x105c380(cm, 0, 0)) or another slot (0x29ba570), the modifier leaves.
        void aimRelease(uint32_t h) override {
            if (HostSettle* s = c->settle(h)) c->live_[s - c->ovr_] = false;
        }
        void inputNow() override { c->swingInputNow(); }
        bool followActive() override { return c->followActive(); }
        bool resolves(uint32_t h) override { return c->settle(h) != nullptr; }
    };

    struct ActivateCalls final : cam::MoverActivateCalls {
        HostCamera* c;
        CameraWorld* w;
        ActivateCalls(HostCamera* c, CameraWorld* w) : c(c), w(w) {}
        msm2::Vec3 pivot() override { return cam::FollowCameraMover_Pivot(c->mv_, c->blender_.pos, c->target_.mat); }
        float defaultPitch() override { return c->hasFollower_ ? c->follower_.m.default_pitch : 0.0f; }
        // 0x999f60: mod_w, the Follower's block time and every TargetFacing-class modifier's vf 0x98 (`own` gates
        // only BossTargeting +0x1bf, which the host has none of).
        void reset(bool own) override;
        void snap() override;
    };

    void bind(cam::MoverPosGame& g);
    void push(float time, CameraWorld& w, const cam::CameraNode* previous = nullptr, float componentBlend = 0, const BlendRequest* request = nullptr);
    void blendUpdate(float dt);
    void controllerUpdate(bool snap, CameraWorld& w);
    void select(CameraWorld& w);
    void stickSelect(CameraWorld& w);
    const cam::FollowCameraUserConfig* slot() const;
    bool settleRefused(int slot) const;
    void apply(const cam::FollowCameraUserConfig& s, CameraWorld& w);

    cam::FollowController ctrl_;
    cam::FollowCameraMover mv_;
    msm2::Mat4 matrix_;
    float lens_;
    cam::CameraCollision coll_;
    HostFollower follower_;
    bool hasFollower_ = false;
    HostSettle ovr_[kOverrideSlots];
    bool live_[kOverrideSlots] = {};
    uint32_t handle_[kOverrideSlots] = {};
    uint32_t lastHandle_ = 0;
    SwingCalls swingCalls_;
    double time_ = 0;          // world time of the running FollowController update
    bool followWorld_ = true;  // its g.swing_world.follow_active
    bool inputNow_ = false;    // its SwingCam called 0x105f7f0
    cam::CameraRollEffect rollFx_;
    cam::CameraPitchEffect pitchFx_;
    FollowerReads reads_{};
    const cam::FollowCameraUserConfig* settings_;
    const cam::FollowCameraUserConfig* slots_[3] = {};
    float pitchMin_ = kNoLimit, pitchMax_ = kNoLimit;
    uint32_t applies_ = 0;
    const cam::FollowCameraUserConfig* lastApplied_ = nullptr;
    cam::CameraTargetBlender blender_;
    alignas(16) uint8_t mgr_[0x18c] = {};
    cam::HeroCameraTargetYaw yaw_;
    cam::CameraTargetManual target_{};
    msm2::Mat4 targetLast_;
    const cam::CameraStickConfig* stick_;
    // The camera system layer: this camera's node, and while a cut blends, the blend node on top with its from node.
    cam::CameraNode node_{};
    cam::CameraNode blend_{};
    cam::CameraNode blendFrom_{};
    bool blending_ = false;
    bool pushPending_ = false;
    float pushTime_ = 0.0f;
    bool externalPending_ = false;
    cam::CameraNode externalFrom_{};
    float externalBlend_ = 0, externalTime_ = 0;
    bool externalRequested_ = false;  // externalRequest_ is the caller's (activateFrom's request)
    BlendRequest externalRequest_{};
};

// The hero states' calls of the hero camera target during the hero update (docs/re/swing-camera.md 5d), with the
// hero as it is at the call.
class CameraTargetCalls {
public:
    virtual ~CameraTargetCalls() = default;
    virtual cam::HeroCameraTarget& state() = 0;                 // cm+0x80, which the states also write directly
    virtual void stateChange() = 0;                             // HostCamera::targetStateChange
    virtual void at(const msm2::Vec3& p, uint32_t flags) = 0;  // 0x1061090(cm, 0, &p, flags)
    virtual msm2::Mat4 matrix() = 0;                            // vf36 0x1059a40: the CameraTargetManual matrix
    virtual float height() = 0;                                 // cm+0x3e4: FollowController blend.v[1]
    virtual msm2::Vec3 last() = 0;                              // cm+0x1f0
    virtual cam::FollowController& controller() = 0;            // cm+0x3a8
};

}  // namespace msm2host

#include "camera.h"

#include <bit>
#include <cstdlib>
#include <cstring>

namespace msm2host {

bool HostFollower::Update(cam::FollowModCtx& ctx, bool last) {
    if (cam::FollowModifierFollower_Prepare(m, ctx, last, g) == cam::FollowerStep::Inactive) return false;
    cam::FollowModifierTargetFacing_Update(m.tf, cam::FollowModKind::Follower, ctx, tg);
    return true;
}

HostCamera::HostCamera(const cam::FollowController& c, const cam::FollowCameraMover& mv, const msm2::Mat4& matrix,
                       float lensFov, const cam::CameraCollision& coll, const cam::FollowCameraUserConfig* settings,
                       const cam::CameraTargetBlender& blender, const cam::CameraStickConfig* stick,
                       const cam::CameraRollEffect& roll, const cam::CameraPitchEffect& pitch,
                       const cam::HeroCameraTarget& target, const cam::HeroCameraTargetYaw& yaw,
                       const msm2::Mat4& target_mat)
    : ctrl_(c), mv_(mv), matrix_(matrix), lens_(lensFov), coll_(coll), rollFx_(roll), pitchFx_(pitch),
      settings_(settings), blender_(blender), yaw_(yaw), targetLast_(target_mat), stick_(stick) {
    targetState() = target;
    target_.mat = target_mat;
    node_.m = matrix;
    node_.fov = lensFov;
}

cam::CameraTargetInputs HostCamera::targetInputs(CameraWorld& w) {
    cam::CameraTargetInputs in{};
    w.targetInputs(in);
    in.cam_height = ctrl_.blend.v[1];
    in.last_pos = {targetLast_.r[3].x, targetLast_.r[3].y, targetLast_.r[3].z};
    return in;
}

void HostCamera::targetFrame(float dt, CameraWorld& w) {
    const cam::CameraTargetInputs in = targetInputs(w);
    TargetCalls calls(this, &w);
    cam::HeroCameraTarget_Update(targetState(), yaw_, target_, dt, in, calls);
}

void HostCamera::targetAt(int slot, const msm2::Vec3& p, uint32_t flags, CameraWorld& w) {
    const cam::CameraTargetInputs in = targetInputs(w);
    TargetCalls calls(this, &w);
    cam::HeroCameraTarget_At(targetState(), target_, slot, p, flags, in, calls);
}

void HostCamera::targetStateChange(const msm2::mover::MoverStandard& m) {
    cam::CameraTargetSource& s = targetState().src;
    if (s.release != 2) return;
    s.flags &= 0x5f;
    s.mode = m.pubMode != 0 ? 1 : 0;
}

void HostCamera::update(bool snap, CameraWorld& w) {
    stickSelect(w);
    select(w);
    controllerUpdate(snap, w);
}

void HostCamera::enter(CameraWorld& w) {
    controllerUpdate(false, w);
    select(w);
    targetMode(1, 2);
}

void HostCamera::cut(CameraWorld& w) { controllerUpdate(true, w); }

void HostCamera::ActivateCalls::reset(bool) {
    c->mv_.mod_w = 0.0f;
    if (c->hasFollower_) {
        c->follower_.m.block_until = static_cast<float>(w->time()) + std::bit_cast<float>(0x3a83126fu);
        cam::FollowModifier_Reset(c->follower_.m.tf, cam::FollowModKind::Follower);
    }
    for (int i = 0; i < kOverrideSlots; i++)
        if (c->live_[i]) cam::FollowModifier_Reset(c->ovr_[i].m.tf, cam::FollowModKind::TargetSettle);
}

void HostCamera::ActivateCalls::snap() {
    cam::MoverPosGame g{};
    w->activation(c->mv_, g);
    c->bind(g);
    cam::FollowCameraMover_Snap(c->mv_, c->matrix_, c->lens_, g);
}

void HostCamera::push(float time, CameraWorld& w, const cam::CameraNode* previous, float componentBlend, const BlendRequest* request) {
    const cam::CameraNode& top = previous ? *previous : blending_ ? blend_ : node_;
    cam::MoverActivateGame g{};
    g.flags = request ? request->flags : previous ? 0x81u | (time < std::bit_cast<float>(0x38d1b717u) ? 2u : 0u) : 0x2181u;
    g.time = time;
    g.blend = componentBlend;
    g.prev = true;
    g.prev_own = previous == nullptr;
    g.prev_mat = previous ? top.m : matrix_;
    g.prev_mover = previous ? nullptr : &mv_;
    g.system_mat = top.m;
    g.target = true;
    g.target_mat = target_.mat;
    g.actor_mat = matrix_;
    ActivateCalls calls(this, &w);
    cam::FollowCameraMover_Activate(mv_, g, calls);

    // The top node's +0x4c is its +0xc of the last system update (dev/camera-cut1).
    cam::CameraNode from{};
    from.m = from.pose = top.m;
    std::memcpy(from.lens, top.lens, sizeof from.lens);
    from.vel = top.vel;
    from.nearZ = top.nearZ;
    from.farZ = top.farZ;
    from.fov = top.fov;
    from.local = msm2::Mul(from.pose, msm2::Inverse(matrix_));
    cam::CameraNode b{};
    b.m = b.pose = top.m;
    b.nearZ = top.nearZ;
    b.farZ = top.farZ;
    b.fov = top.fov;
    b.duration = time;
    b.type = request ? request->type : previous ? 0 : 1;
    b.flags = g.flags;
    b.easeIn = b.easeOut = std::bit_cast<float>(0x40a00000u) * std::bit_cast<float>(0x3e4ccccdu);
    blendFrom_ = from;
    blend_ = b;
    blending_ = true;
}

void HostCamera::blendUpdate(float dt) {
    node_.m = matrix_;
    node_.fov = lens_;
    if (!blending_) return;
    blend_.from = &blendFrom_;
    blend_.to = &node_;
    blend_.dt = dt;
    if (cam::CameraBlend_Update(blend_)) blending_ = false;
}

void HostCamera::systemUpdate(float dt, CameraWorld& w) {
    if (externalPending_) {
        externalPending_ = false;
        push(externalTime_, w, &externalFrom_, externalBlend_, externalRequested_ ? &externalRequest_ : nullptr);
    }
    if (pushPending_) {
        pushPending_ = false;
        push(pushTime_, w);
    }
    blendUpdate(dt);
}

void HostCamera::blockIn(const cam::CamBlockConfig& asset, float gain, float damp, float speed) {
    cam::CamBlock b = cam::CamBlock_Copy(asset);
    b.v[4] = ctrl_.blend.v[4];
    b.v[7] = ctrl_.blend.v[7];
    b.v[10] = ctrl_.blend.v[10];
    cam::FollowController_BlendSpring(ctrl_, gain, damp, speed);
    cam::FollowController_PushBlock(ctrl_, b);
}

void HostCamera::reset(CameraWorld& w) {
    const cam::FollowCameraUserConfig* now = slot();
    apply(now ? *now : *settings_, w);
    if (!mv_.reset_done) ActivateCalls(this, &w).reset(true);
    mv_.reset_done = 1;
    stickSelect(w);
}

void HostCamera::resetInactive(bool snap, CameraWorld& w) {
    controllerUpdate(snap, w);
    reset(w);
}

void HostCamera::activateFrom(const cam::CameraNode& previous, float componentBlend, float time, CameraWorld& w, const BlendRequest* request) {
    controllerUpdate(componentBlend == 0, w);
    externalFrom_ = previous;
    externalRequested_ = request != nullptr;
    if (request) externalRequest_ = *request;
    externalBlend_ = componentBlend;
    externalTime_ = time < 0 ? std::bit_cast<float>(0x3f400000u) : time; // 0x105f219, .rdata 0x52f91cc.
    // The combat camera's request is applied where it is made (0x35df670 calls the push 0x2986790 inside the selection, before this camera's mover runs its frame:
    // cm_select comes before nav_cam2 on the request's frame in dev/camera-10): the activation and the blend's local pose are measured against the actor as the
    // activation left it, and the frame that follows moves the actor (and with it the blend's from node, which is a fixed offset from it). The other callers' push is
    // queued for systemUpdate, after their frame.
    if (request) {
        externalPending_ = false;
        reset(w);
        push(externalTime_, w, &externalFrom_, externalBlend_, &externalRequest_);
        return;
    }
    externalPending_ = true;
    reset(w);
}

void HostCamera::activateFirst(CameraWorld& w) {
    cam::MoverActivateGame g{};
    g.target = true;
    g.target_mat = target_.mat;
    g.actor_mat = matrix_;
    ActivateCalls calls(this, &w);
    cam::FollowCameraMover_Activate(mv_, g, calls);
    blending_ = false;
    placeView(matrix_, lens_);
}

void HostCamera::stickSelect(CameraWorld& w) {
    cam::MoverConfigSet set;
    cam::MoverConfigState st;
    w.moverConfig(set, st);
    st.mode = ctrl_.mode;
    stick_ = cam::MoverConfig_Select(set, st);
}

const cam::FollowCameraUserConfig* HostCamera::slot() const {
    for (int i = 2; i >= 0; i--)
        if (slots_[i]) return slots_[i];
    return nullptr;
}

void HostCamera::select(CameraWorld& w) {
    cam::CameraSettingsSet set;
    cam::CameraSettingsState st;
    w.settings(set, st);
    st.mode = ctrl_.mode;
    const cam::FollowCameraUserConfig* s = cam::CameraSettings_Select(set, st);
    if (s == settings_) return;
    settings_ = s;
    if (!slot()) apply(*s, w);
}

void HostCamera::settingsSlot(int slot, const cam::FollowCameraUserConfig* s, CameraWorld& w) {
    if (slots_[slot] == s) return;
    const cam::FollowCameraUserConfig* before = this->slot();
    slots_[slot] = s;
    const cam::FollowCameraUserConfig* now = this->slot();
    if (now != before) apply(now ? *now : *settings_, w);
}

void HostCamera::apply(const cam::FollowCameraUserConfig& s, CameraWorld& w) {
    applies_++;
    lastApplied_ = &s;
    cam::CameraTargetBlender_Apply(blender_, s.TargetTrackingData, false);
    if (s.VelocityFollowData.Enabled) {
        if (!hasFollower_) setFollower(w.newFollower());
        cam::FollowModifierFollower_ApplySettings(follower_.m, s.VelocityFollowData);
    } else {
        hasFollower_ = false;
    }
    const float d2r = std::bit_cast<float>(0x3c8efa35u);
    mv_.pitch_min = (pitchMin_ != kNoLimit ? pitchMin_ : s.PitchMin) * d2r;
    mv_.pitch_max = (pitchMax_ != kNoLimit ? pitchMax_ : s.PitchMax) * d2r;
}

void HostCamera::pitchLimits(float min, float max, CameraWorld& w) {
    pitchMin_ = min;
    pitchMax_ = max;
    const cam::FollowCameraUserConfig* now = slot();
    apply(now ? *now : *settings_, w);
}

void HostCamera::controllerUpdate(bool snap, CameraWorld& w) {
    cam::FollowControllerGame g{};
    w.controller(ctrl_, snap, g);
    const double t = w.time();
    time_ = t;
    followWorld_ = g.swing_world.follow_active;
    if (hasFollower_) {
        g.swing.cam_q = cam::FollowModifierFollower_SinceInput(follower_.m, t);
        cam::FollowModFollower dive = follower_.m;
        cam::FollowModifierFollower_ClearInputTime(dive);
        g.swing.cam_q_dive = cam::FollowModifierFollower_SinceInput(dive, t);
    }
    inputNow_ = false;
    cam::FollowControllerOut out;
    cam::FollowController_Update(ctrl_, snap, g, out);
    const cam::SwingCamUpdateOut& s = out.swing;
    reads_.cam_q = inputNow_ && !s.dive_start ? 0.0f : g.swing.cam_q;
    reads_.cam_q_dive = g.swing.cam_q_dive;
    if (hasFollower_) {
        cam::FollowModFollower& f = follower_.m;
        if (s.dive_start) cam::FollowModifierFollower_ClearInputTime(f);
        if (s.pitch_set) {
            cam::FollowModifierFollower_SetPitch(f, s.pitch, kSwingCamOwner);
            cam::FollowModifierFollower_SetResponse(f, ctrl_.swingcam.resp0, ctrl_.swingcam.resp1,
                                                    ctrl_.swingcam.resp2, kSwingCamOwner);
        }
        if (s.deactivate) {
            cam::FollowModifierFollower_ClearOverride(f, kSwingCamOwner);
            cam::FollowModifierFollower_SetInputTime(f, t);
        }
    }
    if (s.roll_set) cam::CameraEffect_Set(rollFx_.roll, s.roll);
    const float pitch[4] = {cam::FollowController_Output(ctrl_, w.pivotCamera(), lens_, mv_), -1.0f, -1.0f, -1.0f};
    cam::CameraEffect_Set(pitchFx_.pitch, pitch);
}

void HostCamera::targetUpdate(CameraWorld& w) {
    cam::CameraTargetGame g{};
    w.target(g);
    g.has_target = true;
    g.actor = matrix_;
    g.pos = {target_.mat.r[3].x, target_.mat.r[3].y, target_.mat.r[3].z};
    g.mat = target_.mat;
    g.up = target_.up;
    g.offset = target_.surface_vel;
    g.vel = target_.vel;
    cam::CameraTargetBlender_Update(blender_, g);
}

void HostCamera::bind(cam::MoverPosGame& g) {
    g.target = blender_.pos;
    g.cam = target_.mat;
    if (g.hero) g.hero = &ctrl_;
    if (g.coll) g.coll = &coll_;
}

void HostCamera::frameA(CameraWorld& w) {
    cam::MoverFrameAGame g{};
    w.frameA(mv_, g);
    bind(g.pos);
    cam::FollowCameraMover_FrameA(mv_, matrix_, lens_, g);
}

void HostCamera::frameB(float dt, bool collide, CameraWorld& w) {
    cam::MoverFrameBGame g{};
    w.frameB(mv_, g);
    const cam::CameraStickConfig* over = w.stickOverride();
    g.step.cfg = over ? *over : *stick_;
    g.step.src_cfg = stick_;
    bind(g.pos);
    cam::FollowCameraMover_FrameB(mv_, dt, collide, matrix_, lens_, g);
    for (int i = 0; i < kOverrideSlots; i++)
        if (live_[i] && (ovr_[i].m.tf.comp_flags & 2)) live_[i] = false;
}

void HostCamera::setFollower(const cam::FollowModFollower& f) {
    follower_.m = f;
    hasFollower_ = true;
}

void HostCamera::followerRoll(float src, float gain) {
    if (hasFollower_) cam::FollowModifierFollower_SetRoll(follower_.m, src, gain);
}

void HostCamera::followerEnable(bool on, bool reset, uint32_t kind, double time) {
    if (hasFollower_) cam::FollowModifierFollower_Enable(follower_.m, kind, on, reset, time);
}

void HostCamera::followerInputNow(double time) {
    if (hasFollower_) cam::FollowModifierFollower_SetInputTime(follower_.m, time);
}

void HostCamera::followerInputClear() {
    if (hasFollower_) cam::FollowModifierFollower_ClearInputTime(follower_.m);
}

bool HostCamera::settleRefused(int slot) const {
    return (slot == 0 || slot == 1 || slot == 3) && live_[5] && !ovr_[5].m.tf.destroy_on_complete;
}

uint32_t HostCamera::settleSlot(int slot, const cam::CameraSettleDesc& d, double time) {
    if (settleRefused(slot)) return 0;
    ovr_[slot].m = cam::FollowModifierTargetSettle_Create(d, slot, time);
    ovr_[slot].m.tf.comp_flags = 1;
    live_[slot] = true;
    handle_[slot] = ++lastHandle_;
    return handle_[slot];
}

HostSettle* HostCamera::settle(uint32_t h) {
    for (int i = 0; i < kOverrideSlots; i++)
        if (live_[i] && h && handle_[i] == h) return &ovr_[i];
    return nullptr;
}

bool HostCamera::followActive() {
    reads_.follow_active =
        followWorld_ && !overrideLive() && (!hasFollower_ || cam::FollowModifierFollower_Idle(follower_.m, time_));
    return reads_.follow_active;
}

void HostCamera::foreignOverride(int slot) {
    if (!settleRefused(slot)) live_[slot] = false;
}

void HostCamera::clearSlot(int slot, bool complete) {
    if (!live_[slot]) return;
    if (complete)
        ovr_[slot].m.tf.destroy_on_complete = 1;
    else
        live_[slot] = false;
}

bool HostCamera::overrideLive() const {
    for (bool l : live_)
        if (l) return true;
    return false;
}

}  // namespace msm2host

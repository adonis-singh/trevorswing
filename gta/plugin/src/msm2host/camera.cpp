#include "camera.h"

#include <bit>
#include <cstdlib>
#include <stdexcept>

namespace msm2host {

bool HostFollower::Update(cam::FollowModCtx& ctx, bool last) {
    if (cam::FollowModifierFollower_Prepare(m, ctx, last, g) == cam::FollowerStep::Inactive) return false;
    cam::FollowModifierTargetFacing_Update(m.tf, cam::FollowModKind::Follower, ctx, tg);
    return true;
}

HostCamera::HostCamera(const cam::FollowController& c, const cam::FollowCameraMover& mv, const msm2::Mat4& matrix,
                       float lensFov, const cam::CameraCollision& coll, const cam::FollowCameraUserConfig* settings,
                       const cam::CameraTargetBlender& blender, const cam::CameraStickConfig* stick,
                       const cam::CameraRollEffect& roll, const cam::CameraPitchEffect& pitch)
    : ctrl_(c), mv_(mv), matrix_(matrix), lens_(lensFov), coll_(coll), rollFx_(roll), pitchFx_(pitch),
      settings_(settings), blender_(blender), stick_(stick) {}

void HostCamera::update(bool snap, CameraWorld& w) {
    stickSelect(w);
    select(w);
    controllerUpdate(snap, w);
}

void HostCamera::enter(CameraWorld& w) {
    controllerUpdate(false, w);
    select(w);
}

void HostCamera::cut(CameraWorld& w) { controllerUpdate(true, w); }

void HostCamera::reset(CameraWorld& w) {
    if (!mv_.reset_done) throw std::runtime_error("HostCamera::reset: mover reset vf 0xf0 (mover +0x3d0 clear) is not ported");
    const cam::FollowCameraUserConfig* now = slot();
    apply(now ? *now : *settings_, w);
    stickSelect(w);
}

void HostCamera::resetInactive(bool snap, CameraWorld& w) {
    controllerUpdate(snap, w);
    reset(w);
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
    double t = w.time();
    g.swing_world.follower = hasFollower_;
    g.swing_world.follow_active = g.swing_world.follow_active && !overrideLive();
    if (hasFollower_) {
        g.swing_world.follow_active = g.swing_world.follow_active && cam::FollowModifierFollower_Idle(follower_.m, t);
        g.swing.cam_q = cam::FollowModifierFollower_SinceInput(follower_.m, t);
        cam::FollowModFollower dive = follower_.m;
        cam::FollowModifierFollower_ClearInputTime(dive);
        g.swing.cam_q_dive = cam::FollowModifierFollower_SinceInput(dive, t);
    }
    reads_ = {g.swing.cam_q, g.swing.cam_q_dive, g.swing_world.follow_active};
    cam::FollowControllerOut out;
    cam::FollowController_Update(ctrl_, snap, g, out);
    const cam::SwingCamUpdateOut& s = out.swing;
    if (hasFollower_) {
        cam::FollowModFollower& f = follower_.m;
        if (s.aim.wallrun_release) cam::FollowModifierFollower_SetInputTime(f, t);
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
    if (s.aim.wallrun_release && !s.dive_start) reads_.cam_q = 0.0f;
    if (s.aim.wallrun_release && hasFollower_) reads_.follow_active = false;
    if (s.roll_set) cam::CameraEffect_Set(rollFx_.roll, s.roll);
    w.controllerDone(ctrl_, out);
    const float pitch[4] = {cam::FollowController_Output(ctrl_, w.pivotCamera(), lens_, mv_), -1.0f, -1.0f, -1.0f};
    cam::CameraEffect_Set(pitchFx_.pitch, pitch);
}

void HostCamera::targetUpdate(CameraWorld& w) {
    cam::CameraTargetGame g{};
    w.target(g);
    g.has_target = true;
    g.actor = matrix_;
    cam::CameraTargetBlender_Update(blender_, g);
    targetMat_ = g.mat;
}

void HostCamera::bind(cam::MoverPosGame& g) {
    g.target = blender_.pos;
    g.cam = targetMat_;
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

bool HostCamera::settleSlot(int slot, const cam::CameraSettleDesc& d, double time) {
    if (settleRefused(slot)) return false;
    ovr_[slot].m = cam::FollowModifierTargetSettle_Create(d, slot, time);
    ovr_[slot].m.tf.comp_flags = 1;
    live_[slot] = true;
    return true;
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

#include "camera.h"

namespace msm2host {

bool HostFollower::Update(cam::FollowModCtx& ctx, bool last) {
    if (cam::FollowModifierFollower_Prepare(m, ctx, last, g) == cam::FollowerStep::Inactive) return false;
    cam::FollowModifierTargetFacing_Update(m.tf, cam::FollowModKind::Follower, ctx, tg);
    return true;
}

HostCamera::HostCamera(const cam::FollowController& c, const cam::FollowCameraMover& mv, const msm2::Mat4& matrix,
                       float lensFov, const cam::CameraCollision& coll)
    : ctrl_(c), mv_(mv), matrix_(matrix), lens_(lensFov), coll_(coll) {}

void HostCamera::update(bool snap, CameraWorld& w) {
    cam::FollowControllerGame g{};
    msm2::Mat4 pivotCam{};
    w.controller(ctrl_, snap, g, pivotCam);
    double t = w.time();
    if (hasFollower_) {
        g.swing_world.follow_active = g.swing_world.follow_active && cam::FollowModifierFollower_Idle(follower_.m, t);
        g.swing.cam_q = cam::FollowModifierFollower_SinceInput(follower_.m, t);
        cam::FollowModFollower dive = follower_.m;
        cam::FollowModifierFollower_ClearInputTime(dive);
        g.swing.cam_q_dive = cam::FollowModifierFollower_SinceInput(dive, t);
    }
    cam::FollowControllerOut out;
    cam::FollowController_Update(ctrl_, snap, g, out);
    const cam::SwingCamUpdateOut& s = out.swing;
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
    roll_ = {{s.roll[0], s.roll[1], s.roll[2], s.roll[3]}};
    w.controllerDone(ctrl_, out);
    float v3 = cam::FollowController_Output(ctrl_, pivotCam, lens_, mv_);
    pitch_ = {{v3, -1.0f, -1.0f, -1.0f}};
}

void HostCamera::bind(cam::MoverPosGame& g) {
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
    bind(g.pos);
    cam::FollowCameraMover_FrameB(mv_, dt, collide, matrix_, lens_, g);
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

}  // namespace msm2host

#include "camera.h"

namespace msm2host {

HostCamera::HostCamera(const cam::FollowController& c, const cam::FollowCameraMover& mv, const msm2::Mat4& matrix,
                       float lensFov, const cam::CameraCollision& coll)
    : ctrl_(c), mv_(mv), matrix_(matrix), lens_(lensFov), coll_(coll) {}

void HostCamera::update(bool snap, CameraWorld& w) {
    cam::FollowControllerGame g{};
    msm2::Mat4 pivotCam{};
    w.controller(ctrl_, snap, g, pivotCam);
    cam::FollowControllerOut out;
    cam::FollowController_Update(ctrl_, snap, g, out);
    w.controllerDone(ctrl_, out);
    cam::FollowController_Output(ctrl_, pivotCam, lens_, mv_);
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

}  // namespace msm2host

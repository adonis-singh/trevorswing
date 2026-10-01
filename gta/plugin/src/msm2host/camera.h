// The ported MSM2 follow camera (port/camera) on the host: HeroCameraManager's FollowController (+0x3a8), the
// FollowCameraMover of the camera actor, its camera matrix, lens FOV and collision component, run in MSM2's
// order. Each frame: update() (FollowController::Update 0xf7ee30 + Output 0xf7be60, from
// HeroCameraManager::Update), after the hero update; then frameA() (mover vf 0x68 0x9999c0) and frameB() (vf 0x70
// 0x999a50). CameraEnter 0x105ea30 (swing OnEnter) runs one more update() inside the hero update.
// Engine reads come from a CameraWorld; the hero states write controller and mover fields through controller()
// and mover(). Everything is MSM2 space; call inside GameMxcsr. Contract: docs/re/swing-camera.md "Host camera".
#pragma once
#include "msm2/camera.h"

namespace msm2host {

namespace cam = msm2::camera;

// Engine reads of each camera call. The host camera points the late update (g.pos.hero) at its controller and
// the collision (g.pos.coll) at its component when the world sets them non-null.
class CameraWorld {
public:
    virtual ~CameraWorld() = default;
    // FollowController::Update inputs, and the camera object vf 0x120 matrix read by the Output pivot.
    virtual void controller(const cam::FollowController& c, bool snap, cam::FollowControllerGame& g,
                            msm2::Mat4& pivotCam) = 0;
    // Engine calls requested by the update; may set the handles the engine creates (swingcam.h_120).
    virtual void controllerDone(cam::FollowController& c, const cam::FollowControllerOut& out) = 0;
    virtual void frameA(const cam::FollowCameraMover& mv, cam::MoverFrameAGame& g) = 0;
    // The modifier list of g.step belongs to the world (camera object components).
    virtual void frameB(const cam::FollowCameraMover& mv, cam::MoverFrameBGame& g) = 0;
};

class HostCamera {
public:
    HostCamera(const cam::FollowController& c, const cam::FollowCameraMover& mv, const msm2::Mat4& matrix,
               float lensFov, const cam::CameraCollision& coll);

    void update(bool snap, CameraWorld& w);
    void frameA(CameraWorld& w);
    void frameB(float dt, bool collide, CameraWorld& w);

    // Camera transform [[mover+0x10]]: rows X, Y (up), Z (forward), translation.
    const msm2::Mat4& matrix() const { return matrix_; }
    // Lens FOV (camera component +0x74), radians.
    float lensFov() const { return lens_; }
    // HeroCameraManager vf20 (+0xa0), read by Swing_Steering 0x1331c40.
    float turn() const { return cam::HeroCameraManager_vf20(mv_); }

    cam::FollowController& controller() { return ctrl_; }
    cam::FollowCameraMover& mover() { return mv_; }
    cam::CameraCollision& collision() { return coll_; }
    msm2::Mat4& matrixState() { return matrix_; }
    float& lensState() { return lens_; }

private:
    void bind(cam::MoverPosGame& g);

    cam::FollowController ctrl_;
    cam::FollowCameraMover mv_;
    msm2::Mat4 matrix_;
    float lens_;
    cam::CameraCollision coll_;
};

}  // namespace msm2host

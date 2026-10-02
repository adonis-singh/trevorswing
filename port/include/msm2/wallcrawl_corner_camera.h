// HeroStateWallCrawlCornerLocal's camera callback 0x13e0010 -> 0x13e0020(driver), registered by the driver's
// OnEnter (CornerWorld::CameraCallback) for StateUpdateCameraCallbackEvent. The first call picks the camera
// direction on the next surface; every call turns the pivot up from the start pose's up to the target pose's by
// the eased clip time, places target point A along the turn for an inside corner, and recenters the camera from
// the direction it had at the first call toward the picked one unless the player turned it. CornerLocal::camUp
// (+0x1e8) holds that first-call camera forward; flags bit 2 is set once the camera stick passed 0.04.
#pragma once

#include "msm2/wallcrawl_corner.h"

namespace msm2::wallcrawl {

// Engine calls. cm = [cache+0x108], graph = [cache+0x50], mover = [cache+0xf8], actor = [driver+0x10].
struct CornerCameraWorld {
  virtual bool CameraCurrent() = 0;  // 0x105e840(cm): one of the manager's cameras is the camera system's current
  // 0x13dc6a0(actor): row 1 of the hero camera's FollowCameraMover basis (0x3346a40), (0, 1, 0) without it.
  virtual Vec3 CameraUp() = 0;
  // 0x13dfdd0(driver, &target, &up): a camera-up volume ([cache+0x2f8]) at the target pose replaces up.
  virtual void VolumeUp(const Mat4& target, Vec3* up) = 0;
  virtual Vec3 CameraForward() = 0;  // row 2 of cm vf 0x78 0x1058fd0, the 3x3 of vf16 0x1059030
  virtual float CameraStick() = 0;   // cm vf 0xb0 0x1059910(cm, 0)
  virtual float AnimTime() = 0;      // 0x28cc750(graph, 0)
  virtual float AnimLength() = 0;    // 0x28cc330(graph, 0)
  virtual Vec3 RiderDir(const Vec3& p, const Vec3& d) = 0;  // 0x3533ae0(0x35139d0(mover), &out, &p, &d)
  virtual void InsideMode() = 0;     // cm +0xcc = 0.05, +0x80 = 3, +0x84 = 2
  virtual void RoofMode() = 0;       // 0xf7df50(cm+0x3a8, 1, 1)
  virtual void CameraAt(const Vec3& p) = 0;  // 0x1061090(cm, 0, &p, 0)
  virtual void PivotUp(const Vec3& up) = 0;  // 0xf7de20(cm+0x3a8, &up, 0)
  virtual void Recenter(const Vec3& d) = 0;  // 0x1060da0(cm, &d, 1)
};

// 0x13e0020(driver); s = 0x119f3f0(driver).
void CornerCamera(CornerLocal& d, const CornerShared& s, CornerCameraWorld& w);

}  // namespace msm2::wallcrawl

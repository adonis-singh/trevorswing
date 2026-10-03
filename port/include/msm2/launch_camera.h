// Camera of the ZipTo point drivers HeroStateZipToPointLaunchLocal (vtable 0x5464838) and HeroStateZipToGroundLocal,
// which share vf20 0x13a9650 and vf21..vf27 (HeroStateZipToWallLocal shares vf22 / vf23). vf20 runs after the
// driver's OnEnter: it registers the callback 0x13a9610 for StateUpdateCameraCallbackEvent (0x29b9ef0), which
// HeroCameraManager::Update 0x10665a0 dispatches before the camera target update 0x1064220; the callback runs
// UpdateEntityMatrices 0x13abe50, then vf21 with the event's dt (+0x138). The target follows the hero toward the
// launch target (vf22), the camera is re-aimed at the target once (vf23), the mode 6 module turns toward it
// (vf21) and the FollowController pivot is put on the camera target point while +0x3a8 bit 1 (vf24 / vf25).
// HeroCameraManager is [cache+0x108]; its FollowController is cm+0x3a8, SwingCam cm+0xc98, mode 6 module cm+0x868.
#pragma once
#include <cstdint>

#include "msm2/camera.h"
#include "msm2/launch.h"

namespace msm2::launch {

// The processor (0x29bd7b0 of +0x1b4), the hero and the collision.
struct LaunchCameraQueries {
  virtual bool Flying() = 0;          // 0x13a0090(proc)
  virtual bool Window0() = 0;         // 0x13a0000(proc, 0)
  virtual float TimeToTarget() = 0;   // proc vf+0xa0 (0x139ab60)
  virtual float TimeToFinish() = 0;   // proc vf+0xa8 (0x139b110)
  virtual Mat4 ProcTarget() = 0;      // proc vf+0xb0 (target transform +0x1f4)
  // The hero.
  virtual Vec3 ActorPosition() = 0;   // Driver_ActorPosition 0x29ba760(driver)
  virtual Mat4 Hero() = 0;            // [[driver+0x10]] (identity 0xa019980 when null)
  virtual Vec3 MoverVelocity() = 0;   // [cache+0xf8] vf+0x80(&v, 0): GetVelocity, platform included
  virtual Vec3 MoverSurfaceNormal() = 0;  // [cache+0xf8] +0x600
  virtual float TimeInState() = 0;    // 0x3673d70(driver)
  virtual bool TargetMover() = 0;     // 0x35357e0(0x28a8970(&+0x1d4)) != null: the target entity has a mover
  virtual void HeroLocal12c(float v) = 0;  // 0xf01f90([cache+0xa0], v): +0x12c = v
  // Collision: Coll_GetResult(&+0x1c0) (which sets the handle to 0xffff; the port does that) and
  // CollResult_HitPosition 0x2bf1a40(result, 0); the sweep 0x2c00900(0x9f57530, &h, q, &from, &to, 0.2, 2, name)
  // over the query 0x2bcdee0(q, 5), 0x2bd6cd0(q, 0), 0x2bd6bc0(q, [driver+0x10]), q +0x14 bit 0 cleared.
  virtual bool FloorHit(uint32_t h, Vec3* pos) = 0;
  virtual uint32_t FloorSweep(const Vec3& from, const Vec3& to) = 0;
  virtual ~LaunchCameraQueries() = default;
};

// HeroCameraManager ([cache+0x108]).
struct LaunchCameraManager {
  virtual Mat4 CameraTarget() = 0;    // vf36 0x1059a40 (vtable +0x120)(&m, 0): CameraTargetManual matrix
  virtual Mat4 CameraMatrix() = 0;    // vf16 (vtable +0x80)
  virtual Mat3 CameraRotation() = 0;  // vtable +0x78: rotation of vf16
  virtual void TargetMode(int32_t mode, int32_t release) = 0;  // cm +0x80, +0x84
  virtual void TargetAt(const Vec3& p, uint32_t flags) = 0;    // 0x1061090(cm, 0, &p, flags)
  virtual void TargetFlagsA0() = 0;   // cm +0xd0 |= 0xa0
  virtual void ForceMode(int32_t mode) = 0;  // 0xf7df50(cm+0x3a8, mode, 1)
  virtual void ModeReselect() = 0;    // 0xf7c1b0(cm+0x3a8): +0xebd = 1, +0x5a5 = 0
  virtual void Mode6Freeze(bool on) = 0;     // 0xf715b0 (on) / 0xf71630 (off)(cm+0x868): +0xeb
  virtual void Mode6Dir(const Vec3& d) = 0;  // 0xf715c0(cm+0x868, &d): +0xb0 = d, +0xe7 = 1
  virtual void Mode2BLocal(const Vec3& v) = 0;  // cm +0x830 (FollowController m2_b_local) = v
  virtual void SwingCamVelocity(const Vec3& v) = 0;  // 0xf74520(cm+0xc98, &v): +0x220 = v, +0x22c = 1
  virtual Vec3 PivotOffset() = 0;     // 0xf7c1c0(cm+0x3a8, &out)
  virtual void PivotPoint(const Vec3& p) = 0;  // 0xf7e5f0(cm+0x3a8, &p)
  virtual void PivotRelease() = 0;    // 0xf7e040(cm+0x3a8)
  virtual void BlenderSnap() = 0;     // 0x1061ad0(cm, 0)
  virtual uint32_t Settle(const camera::CameraSettleDesc& d) = 0;  // 0x105fce0(cm, &h, 0, &d): h
  virtual ~LaunchCameraManager() = default;
};

// Processor vf+0xa8 0x139b110: tt (vf+0xa0) plus the time of the arrival phases still to play: outside the
// planted and window phases the planted clip (blended toward its window start by tt) and the window minimum;
// in them what is left of the planted or window phase (TimeInPhase 0x3673d20(p, 0)).
float TimeToFinish(const ZipToPointLaunch& p, float tt, QueryEngine& e);

// vf20 0x13a9650 after the callback registration: with +0x371 < 2 the camera target point +0x338 (the
// CameraTargetManual position) and its offset from the hero +0x344, target mode 3 at that point, the forced mode
// of vf27, cm +0xd0 |= 0xa0; +0x371 == 2: target mode 1. Then +0x3a8 bits 0 / 1 from +0x3a9, the mode 6 freeze,
// the mode 2 B vector, vf24, and +0x372 = 2 when the camera looks down steeply (vf16 row 2 y > 0.8).
void LaunchCamera_Enter(ZipToPointLaunchLocal& d, LaunchCameraQueries& q, LaunchCameraManager& cm);
// vf21 0x13a7290: the mode 6 turn toward the target once the flight is over (+0x3a8 bit 0), the forced mode
// when vf27 changes, the re-aim (+0x372, before 0.75 s to the target), vf22 while +0x371 <= 1, vf25, and the
// blender snap while the pivot is held (+0x3a8 bit 1) after 0.1 s in the state.
void LaunchCamera_Update(ZipToPointLaunchLocal& d, float dt, LaunchCameraQueries& q, LaunchCameraManager& cm);
// vf22 0x13a74c0: flying, the point is the hero (or the camera target with +0x3a9 bit 6); else it lags toward
// the processor target, its horizontal distance from the hero held under 3.75 * +0x368 + 0.5 (+0x368 shrinks
// with the elevation of the target and its angle off the view), its height the hero's (blended to the point's
// own within 1 m of the target, or the floor sweep's hit), then 0x1061090 flags 1 and the next floor sweep.
// +0x371 != 0: the point keeps its offset from the hero, released over the time to the target.
void LaunchCamera_Follow(ZipToPointLaunchLocal& d, float dt, LaunchCameraQueries& q, LaunchCameraManager& cm);
// vf23 0x13a8280 (+0x372 set): re-aim toward the target forward (+0x372 == 1) or the view's flat forward turned
// 5 / 45 deg about its side (skipped while the view is 5..45 deg down), override slot 0 "PointLaunchWindow";
// +0x1bc = handle, +0x3a7 bit 0 = (+0x372 == 1); +0x372 = 0.
void LaunchCamera_Reaim(ZipToPointLaunchLocal& d, LaunchCameraQueries& q, LaunchCameraManager& cm);
// vf24 0x13a8670 (+0x3a8 bit 1): the pivot at the mover pivot offset in the camera target frame, +0x3a8 |= 4.
void LaunchCamera_Pivot(ZipToPointLaunchLocal& d, LaunchCameraManager& cm);
// vf25 0x13a87b0 (+0x3a8 bit 1, not flying): pivot release, +0x3a8 &= ~6.
void LaunchCamera_Release(ZipToPointLaunchLocal& d, LaunchCameraQueries& q, LaunchCameraManager& cm);
// vf27 0x13a8a20: the camera mode to force (-1: none).
int32_t LaunchCamera_Mode(const ZipToPointLaunchLocal& d, bool landed);

}  // namespace msm2::launch

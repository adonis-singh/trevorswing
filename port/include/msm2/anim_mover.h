// MSM2's relative anim camera mover (Camera2::MeleeRelAnimCameraMover, ClassInfo 0xae73880, vtable 0x53805a8; the finisher's camera,
// docs/re/finisher-feel.md sections 2, 7.2, 9) from the disassembly. RVAs are image-relative (Spider-Man2.exe 1.131.0.0). The mover is an object of
// 0x600 bytes inside the camera actor; its update 0x99b7a0 runs 0x99ffa0 (anchor), 0x99f7c0 (offset and ray), 0x3347b60 (vf13 0x99be40, vf14
// 0x99d0a0) and 0x9a02f0 (look direction). Engine calls the functions make (components, handles, the synced anim manager, rays) go through the
// Env structs, one virtual per callee with its RVA in the comment.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::animcam {

// The mover image. Offsets named as the functions use them:
//   +0x10 actor  +0x54 anchor matrix (4x4; row 3 = +0x84)  +0xac distance weight  +0x128 camera def pointer  +0x148 / +0x150 hero / target handles
//   +0x168 actor matrix after vf13, +0x1a8 after vf14's copy  +0x198 its position  +0x268 collided position  +0x274 look direction
//   +0x280 smoothed look velocity  +0x28c its rate  +0x294 lens (rad)  +0x2b8 flags  +0x3b0 3 handles
struct Mover {
  alignas(16) uint8_t b[0x600];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
};

// ---- 0x9a02f0: the look direction's smoothing -------------------------------------------------------------------------------
// The camera def (the object at mover +0x128; the pick's def, 0x99db60's r9/r8 side): +0x38 / +0x3c LinearStep range of the camera's
// distance along the hero-to-camera ray, +0x40 / +0x44 the speed it maps to, +0x48 / +0x4c the rate of the speed (rising / falling), +0x50 the slerp weight.
struct LookDirEnv {
  virtual ~LookDirEnv() = default;
  virtual bool Enabled() = 0;                             // .data byte 0x993733a (a camera setting)
  virtual bool HeroExists() = 0;                          // 0x28a8970(mover + 0x148) != 0
  virtual Vec3 HeroUp() = 0;                              // the hero's component 0xc22b320, +0x60c (the up vector)
  virtual bool HasAnim() = 0;                             // the hero's component 0xba9e3a0 exists
  virtual bool HasSync() = 0;                             // 0x99dad0(mover, hero, target) != 0 (the synced anim manager)
  virtual bool SyncOk() = 0;                              // 0x36a1040(sync, hero handle)
  virtual Vec3 DriverPosition() = 0;                      // mover vf15 (vtable + 0x78): the point the camera orbits (the hero)
  virtual void AnimVelocity(float* x, float* z) = 0;      // 0x28cbf10(anim, out, -1.0): out +0x14 and +0x1c (the hero's planar root velocity)
  virtual float GlobalScale() = 0;                        // .data 0x9f97430
  virtual double SimDt() = 0;                             // .data 0xc10e6e8
};
void LookDirection(Mover& m, const uint8_t* def, LookDirEnv& e);

}  // namespace msm2::animcam

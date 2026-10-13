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

// ---- the pose functions: vf15 0x99bad0, vf16 0x99bc00, the base vf14 0x33486e0 and vf14 0x99d0a0 (+ 0x99e7c0, 0x99e150) -------------------------------------------
// The camera actor's node is the object at **(mover + 0x10): a 4x4 matrix at +0x0 and the axis lengths at +0x70 / +0x74 / +0x78 (0x3967b0 reads them
// back as unit axes); nothing in these functions reads it without the Env.
struct PoseEnv {
  virtual ~PoseEnv() = default;
  virtual const float* Node() = 0;                        // **(mover + 0x10), or null: 32 floats (matrix, axis lengths at floats 0x1c .. 0x1e)
  virtual void SetNodeMatrix(const Mat4& m) = 0;          // 0x2cf6980(node, m) (only when Node() is non-null)
  virtual void SetNodePosition(const Vec3& p) = 0;        // 0x2cf6a30(node, p) (only when Node() is non-null)
  virtual void SetLens(float rad) = 0;                    // 0x2983b20(the actor's component 0xbae3190, lens)
  virtual const float* CameraNodeMatrix() = 0;            // vf15: the component 0xbae3190 -> 0x2983930 -> its vf[0x58](buf): 16 floats, or null (none)
  virtual Vec3 BaseDriverPosition() = 0;                  // vf15 without that node: 0x3348970
  virtual bool HeroExists() = 0;                          // 0x28a8970(mover + 0x148) != 0
  virtual const float* HeroMatrix() = 0;                  // **hero: the hero's transform (16 floats), or null (the identity at .data 0xa019980)
  virtual bool Ray(const Vec3& from, const Vec3& to, float radius, float* frac, Vec3* normal) = 0;  // 0x2c00950(world, prof, from, to, mover + 0xbc), 0x2bf1a80, 0x2bf1960
  virtual bool Cfg(int which) = 0;                        // .data bytes 0x9937338 (0), 0x9937339 (1)
  virtual float GlobalScale() = 0;                        // .data 0x9f97430
  virtual double SimDt() = 0;                             // .data 0xc10e6e8
};
// 0x99bad0 (vf15): the point the camera orbits: the offset at +0x2a8 in the camera node's frame.
Vec3 DriverPosition(Mover& m, PoseEnv& e);
// 0x99bc00 (vf16): casts from -> to; +0x268 / +0x274 get the end (or the hit) and the hit normal; returns the distance from `from` to the end (100 without a hit).
float RayDistance(Mover& m, const Vec3& from, const Vec3& to, PoseEnv& e);
// 0x33486e0 (base vf14): the distance weight at +0xac (a spring toward the free fraction of the driver-to-camera segment) and the camera node pulled to it.
void BaseVf14(Mover& m, PoseEnv& e);
// 0x99d0a0 (vf14) with 0x99e7c0: base vf14, the node matrix copied to +0x1a8, the lens, and the pull of the camera's aim toward the hero while +0xac < 1.
void Vf14(Mover& m, PoseEnv& e);

// ---- the pose: base vf13 0x3347ed0 and vf13 0x99be40 ---------------------------------------------------------------------------------
// Domain of the port (every recorded update of dev/finisher-feel-3 is inside it; outside it the port stops with Unsupported() instead of guessing):
// mover +0xc3 == 0 (no root-motion step), +0xc4 == 0 or +0x110 == 0 (no smoothing against the previous matrix), no explicit clip block (the clip id at +0x114
// not found, or +0x124 == 0 and +0x120 <= 0), the hero-joint attachment of 0x3348e90 absent (the handle at +0x50 does not resolve), +0x2f0 == 0 (aim at the
// target), +0x300 == 0 (clamp), +0x3a0 == 0 (lens tweak), the debug byte .data 0xae73865 == 0.
struct Vf13Env : PoseEnv {
  virtual bool HandleValid(uint32_t handle) = 0;          // 0x29bd7b0: the handle resolves to a live object (the cached handles at +0x48 anim comp, +0x4c camera comp)
  virtual uint32_t AnimCompHandle() = 0;                  // the camera actor's component 0xba9e3a0, +0x1c (0 without one)
  virtual uint32_t CamCompHandle() = 0;                   // the camera actor's component 0xbae3190, +0x1c (0 without one)
  virtual bool HeroAttached() = 0;                        // 0x28a8970(mover + 0x50) != 0 (0x3348e90's joint attachment)
  virtual void AnimState(float s[16]) = 0;                // 0x28cba80(anim comp, out): the camera clip's two transforms: quat at +4, vec3 at +0x14, quat at +0x24, vec3 at +0x34
  virtual bool AnimVar(uint32_t id, float out[4]) = 0;    // 0x28cbff0(anim comp, out, id): a graph variable of the camera's anim controller
  virtual void SetCamLens(float lens) = 0;                // 0x2983b20(camera comp, lens)
  virtual bool CamActive() = 0;                           // 0x2983a60(camera comp, 0)
  virtual bool SetDof(float a, float b, float c, float d) = 0;  // 0x2983930 -> its actor -> component 0xc2072a0 -> 0x3392e40(comp, 1, a, b, c, d, -1.0); false when a link is missing
  virtual bool ClipFound(uint32_t id) = 0;                // 0x28b6720(.data 0xba9da60, id) != 0
  virtual void SetNodeWorld(const Mat4& m) = 0;           // 0x2cf66b0(node, m, node + 0x70)
  virtual bool TargetExists() = 0;                        // 0x28a8970(mover + 0x150) != 0
  virtual bool ClipListConfig() = 0;                      // the camera clip entity has the property 0x6962f881 (0x3256dd0): the list at +0x2c8 is read from it
  virtual void ReadClipList(uint8_t* dest) = 0;           // 0x141ec1fe0(mover + 0x2c8, list)
  virtual bool HeroDrift(Vec3* v) = 0;                    // the hero's component 0xb87e170, +0x5c (false without one)
  virtual bool GraphVar(int which, float* v) = 0;         // 0x28d2a10(component + 0x70, v, 0x9de5bef1, 1): which 0 = the camera node's actor's anim comp, 1 = this actor's
  virtual bool OtherAnimComp() = 0;                       // 0x2983930(camera comp) -> its actor -> component 0xba9e3a0 exists
  virtual bool Cfg2() = 0;                                // .data byte 0x993733b
  virtual bool DebugCfg() = 0;                            // .data byte 0xae73865
  virtual void Unsupported(const char* what) = 0;         // a branch outside the domain above was reached
};
// 0x3347ed0 (RelativeAnimCameraMover::vf13): the camera clip's pose composed with the anchor, mirrored, written to the camera node; the lens from the clip.
void BaseVf13(Mover& m, float dt, Vf13Env& e);
// 0x99be40 (vf13): the base step, the clip list on the first call, the hero drift, the lens (+0x294), the node matrix copied to +0x168.
void Vf13(Mover& m, float dt, Vf13Env& e);

// ---- the update: vf10 0x99b7a0 ---------------------------------------------------------------------------------------------------------
struct UpdateEnv {
  virtual ~UpdateEnv() = default;
  virtual bool CamActive() = 0;                           // 0x2983a60(the actor's camera component 0xbae3190, 1)
  virtual int NoCameraFlag() = 0;                         // .data int 0xa1967e4
  virtual bool AnimFlagA() = 0;                           // the actor's anim component 0xba9e3a0: byte +0xa0 bit 0
  virtual bool AnimFlagB() = 0;                           // ... byte +0xa8 bit 0
  virtual bool SyncMgr() = 0;                             // 0x99dad0(mover, hero, target) != 0
  virtual int SyncCount() = 0;                            // [sync + 0xa18]
  virtual bool SyncMember(int i, uint32_t stamp, uint32_t* handle) = 0;  // 0x1436a0940(sync, i) -> actor 0x28a8970; its component 0xae76ea0 disabled (0x29ba570(c, 0)) and a new one made (0x28a42c0(actor, 0xae76ea0, &stamp)): its handle (+0x1c)
  virtual void Anchor(Mover& m) = 0;                      // 0x99ffa0
  virtual void Offset(Mover& m, float dt) = 0;            // 0x99f7c0
  virtual void Step(Mover& m, float dt) = 0;              // 0x3347b60: vf13 then, when +0x18 * 8 is set, vf14
  virtual void Look(Mover& m, float dt) = 0;              // 0x9a02f0
  virtual bool HeroExists() = 0;                          // 0x28a8970(mover + 0x148) != 0
  virtual void StopCombatCamera() = 0;                    // the hero's component 0xb21eef0: 0x103c310(c, 1, 0, -1.0)
  virtual void ReleaseHandle(uint32_t* h) = 0;            // 0x29bd730(h)
  virtual bool CamNodeComp() = 0;                         // 0x2983930(camera comp) -> its actor's component 0xb21fd70 exists
  virtual uint32_t OwnHandle() = 0;                       // *0x29ba730(mover): the mover's own handle
  virtual void ReleaseCamera(uint32_t handle) = 0;        // 0x105c6b0(the component, handle, 0, 0, 0)
  virtual void ReleaseCameraNoComp(uint32_t handle) = 0;  // 0x35de2d0(.data 0xa196530, handle, 0)
  virtual void DestroyActor() = 0;                        // tail call 0x28a4cf0(actor)
};
// 0x99b7a0 (vf10, the mover's update, once per frame). Returns true on the path that ends the camera (the actor is destroyed).
bool Update(Mover& m, float dt, UpdateEnv& e);

}  // namespace msm2::animcam

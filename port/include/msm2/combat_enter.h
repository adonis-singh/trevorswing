// How Camera2::CombatCameraMover starts (docs/re/combat-camera.md section 7d): the words its C++ constructor 0x991a30 and its init vf0 0x98f8c0 write, its
// enter vf12 0x990180 (the camera system calls it when the combat camera becomes the hero's), its frame start vf10 0x9906a0 and the small enters of the
// camera actor's components the enter calls. The mover is its image, as in msm2/combat_camera.h; what a function reads outside it comes in a struct, and
// the steps that are ports of their own (the distance step, the zoom entry pick, the collision source, the pivot, the frame points, the blender's update,
// the hit effects' reset) are the caller's, asked for through a world in the exe's order.
#pragma once
#include <cstdint>

#include "msm2/combat_camera.h"
#include "msm2/math.h"

namespace msm2::combatcam {

// The mover's words this file names (the others: msm2/combat_camera.h).
constexpr size_t kHeroComponentA = 0xcd4,   // u32: the hero's component 0xc2208d0, its handle (+0x1c); 0 without a hero
                 kHeroGround = 0xfec,       // u32: the hero's component 0xc22b320 (the ground probe PivotTrack and LimitHeight read)
                 kOffsetComponent = 0xff0,  // u32: the camera actor's component 0xae73f70 (its +0x360 is the solve's pitch offset)
                 kAutoRotate = 0xff4,       // u32: the camera actor's component 0xae76690
                 kFramer = 0xff8,           // u32: the camera actor's component 0xae76bb0 (TrackTargets asks it for a target)
                 kHeroComponentB = 0xffc,   // u32: the hero's component 0xb222370
                 kHeroAttack = 0x1000,      // u32: the hero's component 0xb1f2fe0 (TrackTargets' attack component)
                 kHeroStick = 0x1004,       // u32: the hero's component 0xb1eff90 (its +0x128 gates the enter's pitch clamp)
                 kBlender = 0x1008,         // u32: the camera actor's CombatCameraContextBlender 0xae767a0
                 kPivotBlend = 0x100c,      // u32: the camera actor's component 0xae76ab0 (PivotBlend)
                 kPreRotate = 0x1010,       // u32: the camera actor's CombatCameraPreRotate 0xae76cb0
                 kHitEffects = 0x1014,      // u32: the camera actor's CombatCameraHitEffects 0xae768b0
                 kTurned = 0x106c,          // Vec3: a vector the frame start turns by the node's rotation (zero at the init; its reader is not read)
                 kTrackOffset = 0xfa4;      // Vec3: zero at the init (its reader is not read)
// kSourcesOn (+0x1080, msm2/combat_camera.h): set by the enter; the frame start sets it to "this camera is the active one" and runs its three
// component updates while it is set.

// 0x991a30, the C++ constructor (ClassInfo 0xae73370 +0xc0 / +0xd0 jump to it): the words from +0x3d8 on. The part below +0x3d8 is LookCameraMover's
// and FollowCameraMover's (the component's handle +0x1c, the two CameraStickConfig at +0x70 / +0x140, +0x3d4): not written here.
void Construct(uint8_t* mover);

// What the init reads outside the mover.
struct InitIn {
  uint64_t config = 0;     // +0x3d8: the CombatCameraConfig the prius' asset id (+8) resolves to; the prius itself while the asset is not there
  uint64_t second = 0;     // +0x3f8: the object of the prius' asset id +0x3c (class [0x9c1cb68] +8), 0 without
  uint64_t third = 0;      // +0x418: the object of the prius' asset id +0x60 (class 0xc54baccb), 0 without
  Mat4 actorMatrix{};      // [[mover +0x10]]: the camera actor's node matrix, the identity 0xa019980 without a node
  Vec3 actorPosition{};    // 0x29ba760(mover)
  // The handles (+0x1c) of the components the init adds to the camera actor (0x28a42c0), in the init's order: the context blender 0xae767a0, 0xae76690,
  // the pre-rotate 0xae76cb0, the pivot blend 0xae76ab0, 0xae73f70, 0xae76bb0, the hit effects 0xae768b0.
  uint32_t blender = 0, autoRotate = 0, preRotate = 0, pivotBlend = 0, offsetComponent = 0, framer = 0, hitEffects = 0;
};
// vf0 0x98f8c0(mover, {the actor's init data, the prius}), after FollowCameraMover's own vf0 0x9998f0 and before nothing else: the three config pointers
// (the asset references' bookkeeping +0x3e0 .. +0x430 stays as constructed: the engine's), LookCameraMover's 0x3346f60 (the caller's), then the
// defaults: the frame matrix, the target and the wanted position at the camera actor's place, every distance 5 m with a gain of -3, the distance's
// clock at -100 s, the snap byte, the collision scale 1, the framing push on, the stick scale 1, and the seven components' handles.
void Init(uint8_t* mover, const InitIn& in);

// ---- the enter ----------------------------------------------------------------------------------------------------------------------------------
struct EnterIn {
  // 0x29838f0 of the mover's camera component (handle +0x48) is above 0: the camera still has a weight in the camera system (0x2985020 on 0x9efee10 for
  // the viewport's player). Then nothing is snapped: the blender is not updated, the components keep their state, the view is not taken over.
  bool blending = false;
  bool node = false;            // 0x3346a20(mover): the camera component has a target node (0x2983930)
  bool hero = false;            // [node +0x10]: the node's actor
  uint32_t heroHandles[5] = {};  // the +0x1c of the hero's components 0xc2208d0, 0xb222370, 0xb1f2fe0, 0xb1eff90, 0xc22b320 (0 without one)
  bool from = false;            // rdx: the camera left
  bool request = false;         // r8: the camera system's request
  uint32_t flags = 0;           // its +0x70: bit 4 (0x10) the view is the mover's own actor's, bit 1 (2) the node's
  bool stick = false;           // the hero has the component 0xb1eff90 (asked by class again, not through the handle)
  float stickIdle = 0;          // its +0x128; above PostStickInput.NoTurnUnlessHighPriorityResponse the taken pitch is clamped to the blended limits
  float noTurnTime = 0;         // CombatCameraConfig +0xf4 (PostStickInput +0xc)
  bool actorNode = false;       // [[mover +0x10]]: the camera actor has a node; its transform is set (0x2cf66b0)
};
struct EnterWorld {
  virtual ~EnterWorld() = default;
  virtual void BlenderEnter(bool blending) = 0;       // 0x9cac70 on the blender (BlenderEnter below)
  virtual void Distance(uint8_t* mover) = 0;          // 0x996a50(mover, 0): DistanceStep
  virtual void PickZoom(uint8_t* mover) = 0;          // 0x996910(mover): PickZoomEntry, the entry's address to +0x540
  // 0x9c2dc0 on the component +0xff4, 0x9a7530 on +0xff0 (it does nothing), 0x9d7160 on +0xff8 (FramerEnter), 0x9d8e70 on +0x1010 (PreRotateEnter).
  virtual void ComponentsEnter(bool blending) = 0;
  virtual void CollisionSource(uint8_t* mover) = 0;   // 0x996b40(mover, node, 1): CollisionSourceStep (the third argument is not read)
  virtual void Pivot(uint8_t* mover) = 0;             // 0x997ea0(mover, dt 0, node, snap 1): PivotTrack
  // The view taken over: the matrix of the camera left's actor (0x3967b0 of [from +0x10]) when there is one and the request's bit 4 is clear; else the
  // node's (its vf11) with the request's bit 1; else the mover's own actor's.
  enum View { kFrom, kNode, kOwn };
  virtual Mat4 ViewMatrix(View which) = 0;
  virtual void PitchLimits(float& minDegrees, float& maxDegrees) = 0;  // 0x9c9770(blender): the blended PitchLimits' +0x2c and +0x34
  virtual void SetActor(const Mat4& matrix) = 0;      // 0x2cf66b0([[mover +0x10]], matrix, _)
  virtual void HitEffectsReset() = 0;                 // 0x9d3210 on the component +0x1014 (msm2::hiteffects Reset)
  virtual Mat4 ActorMatrix() = 0;                     // 0x3967b0([mover +0x10]) after the set
  virtual void FramePoints(uint8_t* mover) = 0;       // 0x997470(mover, the hero actor, 0)
};
// vf12 0x990180(mover, from, request), up to its jump into FollowCameraMover's vf12 0x999960 (msm2::camera::FollowCameraMover_Activate on the image's
// first 0x3d8 bytes: the caller's next call, with the mover's own virtuals: the pivot vf27 0x991130 = +0xfd4, the reset vf30 0x990ef0, the snap's
// vf22 0x991060 (SnapMatrix below) and the solve). The hero's component handles; the distance's snap byte and the source filler's byte; the blender's
// enter; the distance step with dt 0 and the zoom entry; the direction and the rule speed cleared; the components' enters. Then, unless the camera is
// still blending: the collision source and the pivot snapped; the yaw and pitch of the view taken over (the pitch clamped to the blended limits while
// the stick has been idle longer than the config's time); the camera actor placed at target - direction x (distance + boom offset), looking along the
// direction with the view's up; that place to +0xfe0; the hit effects reset; the collision scale 1; the frame matrix; the frame points.
void Enter(uint8_t* mover, const EnterIn& in, EnterWorld& world);

// 0x9cac70(blender, blending): the word +0x90 cleared and, unless blending, one update of dt 0 (0x9d2360: BlenderUpdate) with the byte +0x7f set
// round it.
template <class Update> void BlenderEnter(uint8_t* blender, bool blending, Update&& update) {
  blender[0x90] = blender[0x91] = blender[0x92] = blender[0x93] = 0;
  if (blending) return;
  blender[0x7f] = 1;
  update();
  blender[0x7f] = 0;
}
// 0x9d7160(the component +0xff8, blending): unless blending, +0x70 = 1 (a qword), +0x78 = -1, +0x80 = FLT_MAX.
void FramerEnter(uint8_t* framer, bool blending);
// 0x9d8e70(the pre-rotate component): its mode +0x54 (a state value: value, the one before, a changed bit, the clock; 0x3676910) goes to 0 when its
// clock +0x60 is more than 0.1 s behind the game clock 0xc10e6e0; the byte +0x6c is cleared. stateClock: the state value's clock by its flags byte
// (+0x56: no bit: the game clock as a float).
void PreRotateEnter(uint8_t* preRotate, double now, float stateClock);
// 0x9c2dc0(the component +0xff4, blending): unless blending, the byte +0xc9ac of the object at its +0x58 is cleared. True: clear it.
inline bool AutoRotateEnterClears(bool blending, bool object) { return !blending && object; }

// ---- the frame start (vf10 0x9906a0) ------------------------------------------------------------------------------------------------------------
struct FrameStartIn {
  bool active = false;      // 0x3361940(the camera actor's id, 1, 1): this camera is the active one
  bool node = false;        // 0x3346a20(mover)
  Quat nodeTurn{};          // the node's vf20
  const uint8_t* blender = nullptr;  // the component +0x1008 (the exe does not test it)
  float dt = 0;
};
struct FrameStartWorld {
  virtual ~FrameStartWorld() = default;
  virtual void Base(float dt) = 0;        // LookCameraMover's vf10 0x3344100(mover, dt)
  // While active, each for a component that resolves (the world's to know): 0x9d7190(the component +0xff8, dt), 0x9a7540(+0xff0), 0x9c2850(+0xff4, dt).
  virtual void Framer(float dt) = 0;
  virtual void Offset() = 0;
  virtual void AutoRotate(float dt) = 0;
};
// vf10 0x9906a0(mover, dt), the mover's first call of a frame: the byte +0x1080 = active; +0x106c turned by the node's rotation; the blended BoomMod's
// offset and framing offset (blender +0x1c8: +0x28, +0x44) to +0x1058 / +0x105c and the second context's (blender +0x4e8) to +0x1060 / +0x1064;
// LookCameraMover's vf10; and, while active, the three components' updates. (Rounds ten to fifteen called this "the reset"; it runs every frame.)
void FrameStart(uint8_t* mover, const FrameStartIn& in, FrameStartWorld& world);

}  // namespace msm2::combatcam

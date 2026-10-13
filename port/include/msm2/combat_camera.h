// Camera2::CombatCameraMover (vtable 0x5380020, ClassInfo 0xae73370, 0x1130 bytes: a FollowCameraMover with its own words from +0x3d8), the mover that
// frames MSM2's fights on the camera manager's second camera actor (docs/re/combat-camera.md). The functions work on the mover's image by offset, as the
// hit effects port does on its component; what a function reads outside the mover comes in a struct. Ported so far: the distance step, the zoom entry pick,
// vf20, the framing push, the solve vf23, vf13's last step (the collision source).
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/math.h"

namespace msm2::combatcam {

constexpr size_t kMoverSize = 0x1130;  // ClassInfo 0xae73370 +0x78

// The mover's words (the ones the ported functions touch).
constexpr size_t kZoomEntry = 0x540,     // the ZoomToFitEnemies entry in use (CombatCameraConfig.ZoomToFitEnemiesEntries), a pointer
                 kZoomSpeed = 0x548,     // a rule's ZoomToFitSpeed when the rule overrides the entry's DefaultZoomSpeed, a pointer
                 kFitDistance = 0x554,   // the distance the zoom-to-fit rules ask for
                 kHeldDistance = 0x558,  // the fit distance last taken by the hysteresis
                 kHeldBlend = 0x55c,     // the held distance, eased while only the blended context modifies the distance
                 kDistanceGain = 0x560,  // the ExpDecay gain of the last change (the speed's GainIn or GainOut)
                 kDistance = 0x564,      // the boom's base distance (the solve adds +0x1058)
                 kDistanceGoal = 0x568,  // what kDistance eases to (the hit effects' phase-out reads it)
                 kDistanceTime = 0x570,  // f64: the game clock 0xc10e6e0 at the last change
                 kDistanceDir = 0x578,   // i32: 1 while zooming out, -1 in, 0 at rest
                 kDistanceSnap = 0x57c,  // u8: set by the enter; the next step takes any difference, without the hysteresis bands
                 kFramePoints = 0x438,   // sixteen {f32 weight, Vec3 position}: the points the pivot is pushed to keep inside the framing frustum
                 kFramePointCount = 0x538,  // i32
                 kFraming = 0x53c,       // u8: the solve pushes its pivot by the frame points (0x993100)
                 kConfig = 0x3d8,        // the CombatCameraConfig, a pointer
                 kFrameMatrix = 0x1018,  // Mat4: the frame the framing frustum is built in (the camera actor's matrix at the enter)
                 kYaw = 0x2cc, kPitch = 0x2d0, kBasis = 0x210,  // FollowCameraMover's: the angles (rad) and the Mat3 they turn in
                 kStickCopy = 0x70,         // FollowCameraMover's copy of the CameraStickConfig (speeds +0x30 .. +0x40, turn accelerations +0x90 .. +0x9c)
                 kZoomName = 0x550,         // u32: the blended context's ZoomToFitEnemiesByName name, 0 without one
                 kStickPlain = 0xcc4,       // u8: zero: the stick's speeds ease to 2.5 times the config's; else to the config's
                 kStickScale = 0xccc,       // f32: the factor the stick config copy is scaled by each frame
                 kTarget = 0xfb0,           // Vec3: the tracked target position the boom hangs from
                 kCollisionSource = 0xfd4,  // Vec3: where the collision check starts
                 kWanted = 0xfe0,           // Vec3: the camera position before the collision
                 kBoomOffset = 0x1058,      // the blended BoomMod.OffsetDist (the reset copies it), added to the distance
                 kSideOffset = 0x105c,      // the blended BoomMod.DynamicFramingOffset: a shift along the view's right
                 kShortened = 0x1078,       // u8: the collision scale is below 1
                 kPastLimit = 0x1079,       // u8: the collision scale is above the limit of the camera actor's component 0xc200c50 (+0x2bc)
                 kCollisionScale = 0x107c;  // f32: the collision's length scale, kept from frame to frame

// ZoomToFitSpeed (0x20 bytes, the fields from +8). A field an asset leaves out keeps the class default (SetDefaults vf10 0x1ecac70), given here.
struct ZoomSpeed {
  float hysteresisIn = 1.0f;   // +0x08 EnemyFitHysteresisIn
  float hysteresisOut = 1.0f;  // +0x0c EnemyFitHysteresisOut
  float gainIn = -3.0f;        // +0x10 EnemyFitChangeGainIn
  float gainOut = -3.0f;       // +0x14 EnemyFitChangeGainOut
  float cooldown = 0.6f;       // +0x18 EnemyFitChangeCooldownTime
};

// CombatCameraConfig (0x830 bytes, configs/camera/camera_standard_combat.config): the parts the ported functions read.
struct ZoomEntry {             // ZoomToFitEnemies (0x88), an element of ZoomToFitEnemiesEntries (+0xd8)
  uint32_t name = 0;           // ContextName's crc32
  ZoomSpeed defaultSpeed;      // +0x58 DefaultZoomSpeed
  std::vector<ZoomSpeed> ruleSpeeds;  // the ZoomSpeed (+0x40) of each ZoomToFitRuleContainer with OverrideSpeed (+0x38), in the order
                                      // DefaultModeRules, CloseModeRules, AlwaysEnforcedRules
};
struct Config {
  std::vector<ZoomEntry> zoom;
  float frustum[4] = {0.9f, 0.9f, 0.9f, 0.9f};  // +0x198 FrustumSize: LeftMult, RightMult, TopMult, BottomMult (defaults: vf10 0x1ec9790)
};

// What the distance step reads outside the mover. The context blender (the component at the mover's handle +0x1008) has the blended
// CombatCameraContext at +0x98 (0x320 bytes in the config's layout: BoomMod +0x130 = blender +0x1c8, FOV +0x190 = +0x228, BaseCameraDistance +0x1d8 =
// +0x270, ZoomToFitEnemiesByName +0x2c0) and a second CombatCameraContext at +0x3b8, whose parts 0x9c9c40 / 0x9c9b80 return for layer 0 (BoomMod
// +0x4e8, BaseCameraDistance +0x590); a part has its value at +0x28 and IsModified behind it.
struct DistanceIn {
  const ZoomSpeed* speed = nullptr;  // [mover +0x548], else [mover +0x540] +0x58 (the entry's DefaultZoomSpeed); null: the hysteresis does nothing
  bool boomModified = false;         // blender +0x4e8 +0x48: BoomMod.IsModified of the second context
  bool setDistanceModified = false;  // blender +0x590 +0x2c: BaseCameraDistance.IsModified of the second context
  float setDistance = 0;             // blender +0x590 +0x28
  bool distanceModified = false;     // blender +0x270 +0x2c: the blended BaseCameraDistance.IsModified
  float distance = 0;                // blender +0x270 +0x28
  double now = 0;                    // the game clock 0xc10e6e0
};

// 0x996fc0: the fit distance's hysteresis. A difference of at least HysteresisOut (or at most -HysteresisIn) after the cooldown starts a change in that
// direction; a change in progress follows the fit distance until the difference is within 0.0001 or turns round. A change takes the fit distance,
// the direction's gain and the clock. Skipped while the second context's BoomMod is modified. Clears the snap byte.
void ZoomHysteresis(uint8_t* mover, const DistanceIn& in);

// 0x996a50(mover, dt), called by the enter (dt 0) and the solve: the hysteresis, then the goal (the second context's distance when modified, else the held
// one), the boom's distance (the blended distance when modified, else eased to the goal) and the held distance's eased copy.
void DistanceStep(uint8_t* mover, float dt, const DistanceIn& in);

// 0x996910 (the enter and vf13): the ZoomToFitEnemies entry for the blended context's ZoomToFitEnemiesByName (blender +0x98: the Modify byte +0x2b8,
// the name's hash +0x2f4): the first entry of that name, the first entry without a name, none when no entry has the name. Clears +0x540 and writes
// the name; returns the entry's index or -1 (the caller stores the entry's address at +0x540).
int PickZoomEntry(uint8_t* mover, bool named, uint32_t name, const Config& config);

// vf20 0x990f30(mover, dt), after FollowCameraMover's own 0x3343200 (FollowCameraMover_RefreshStickConfig, which refills the stick config copy): the
// stick's scale eased (to 2.5 at gain -4 while +0xcc4 is 0, else to 1 at -8), then the copy's four speeds, AccelTime, TurnAccel, TurnAccelAccel and
// TurnAccelMin times it. fixed: the global byte 0x99e765c, which holds the scale at 1.
void ScaleStick(uint8_t* mover, float dt, bool fixed);

// ---- the framing push of the solve's pivot ---------------------------------------------------------------------------------------------------
// 0x994f50: the framing frustum's six numbers. The half angle's tangent of the camera's lens (the camera component at the mover's handle +0x48, its
// +0x74), and of the lens divided by the viewport's +0x41c ([camera +0x50], else 0x2c97530(0xc0b50e0, 0)), each times a FrustumSize multiplier.
struct Frustum {
  float nearDist, farDist, left, right, top, bottom;  // 1, 20, tan * LeftMult, tan * RightMult, tan2 * TopMult, tan2 * BottomMult
};
Frustum FramingFrustum(float lens, float viewport41c, const float mult[4]);

// 0x9945e0(matrix, near, far, a, b, c, d, out): six planes {normal, w} of a frustum in the matrix's frame (rows: right, up, forward, position): the
// near plane, the far plane and four side planes through the position, their normals a * forward - near * right, near * right - b * forward,
// c * forward - near * up, near * up - d * forward, normalized. 0x993100 passes (left, -right, top, -bottom).
void FrustumPlanes(const Mat4& m, float nearDist, float farDist, float a, float b, float c, float d, Vec4 out[6]);

// 0x9941f0(out, planes, point): the push that brings a point inside: each plane the (pushed) point is behind (n . p + w not >= 0) adds its normal times
// that distance. The far plane (the second) is not used.
Vec3 PlanePush(const Vec4 planes[6], const Vec3& point);

// 0x993100(mover, out, pivot, dt), the solve's call while the mover's +0x53c is set: the pivot pushed by every frame point in turn. A point's push
// (its position relative to the pivot so far, against the planes, times twice its weight capped at 0.5) is taken by ExpDecay(0, length, -10 - 30 *
// Sat(length * 4/3), dt).
Vec3 FramePivot(const uint8_t* mover, const Vec3& pivot, float dt, const Frustum& frustum);

// ---- the solve -------------------------------------------------------------------------------------------------------------------------------
// vf23 0x990870(mover, target, dt, snap, collide): the position chain's slot (FollowCameraMover's is 0x3343510). FrameA calls it with dt 0.001 and
// neither flag and it returns at once; FrameB calls it with the frame's dt and collide; the activation with snap.
struct SolveIn {
  bool target = false;            // the second argument is not null
  bool targetActor = false;       // [target +0x10] is not null
  uint32_t targetActorFlags = 0;  // [[target +0x10] +0x10]: bit 10 skips the solve
  bool snap = false, collide = false;
  bool node = false;              // 0x3346a20(mover) (the camera component's node, 0x2983930) and its +0x10 are not null: the lens is set
  float fovDegrees = 0;           // the blender's blended FOV (+0x228 +0x28)
  const uint8_t* hitEffects = nullptr;  // the CombatCameraHitEffects component (handle +0x1014): its lens 0x9d3df0 rides on the FOV
  float* cameraLens = nullptr;    // the camera component's +0x74 (handle +0x48), set through 0x2983b20 and read back by the framing frustum
  float viewport41c = 0;          // the framing frustum's divisor (FramingFrustum)
  const float* frustumMult = nullptr;   // the config's FrustumSize
  DistanceIn distance;
  float pitchOffset = 0;          // +0x360 of the component at the handle +0xff0, taken off the pitch
  Vec3 actorPosition{};           // 0x29ba760(mover): the camera actor's node position (zero without a node)
  bool offsetComponent = false;   // the camera actor has the component 0xc1fe940
  Vec3 offset{};                  // its +0x48 (0x3333a70)
  float scaleLimit = 0;           // +0x2bc of the camera actor's component 0xc200c50
  bool actorNode = false;         // [[mover +0x10]] is not null: the position is set (0x2cf6a30)
};
struct SolveWorld {
  virtual ~SolveWorld() = default;
  // 0x334ae60(camera actor, 0, dt, &offset, &out, &scale, node, &from, 0.0f): the camera collision (CameraCollision_Update on the actor's component
  // 0xc200a60; without one out = offset and scale = 1). `out` comes in as offset * scale.
  virtual void Collide(const Vec3& from, const Vec3& offset, float dt, Vec3& out, float& scale) = 0;
};
struct SolveOut {
  bool ran = false;
  bool offsetSet = false;    // the framing push moved the pivot: the component 0xc1fe940's +0x48 takes `offset` (0x3333fc0)
  Vec3 offset{};
  bool positionSet = false;  // the camera actor's node takes `position`
  Vec3 position{};
};
SolveOut Solve(uint8_t* mover, float dt, const SolveIn& in, SolveWorld& world);

// ---- the collision source --------------------------------------------------------------------------------------------------------------------
// What vf13's last step reads outside the mover (and its config's PivotHeightLimiting).
struct SourceIn {
  Mat4 hero{};                   // the matrix the target's vf11 fills: rows right, up, forward, position
  bool offsetComponent = false;  // the target's actor has the component 0xc22b320
  bool offsetInWorld = false;    // its +0x89: the offset is in the world's axes, else in the hero's
  Vec3 offset{};                 // its +0x4c
  bool held = false;             // the actor's component 0xb1f1e20 answers its vf12(0x180800): the source is the hero's position plus the height, no more
  float height = 0;              // the blended CollisionSource (0x9c9740: blender +0x160): CollisionSourceHeight +0x28
  float heightOfJoint = 0;       // and CollisionSourceHeightOfJoint +0x48
  Vec3 actorPosition{};          // 0x378800(the target's actor)
  bool ceiling = false;          // the component at the mover's handle +0xfec exists and its +0x2bc +0x1a5 is set (a ceiling was found)
  float ceilingY = 0;            // its +0x2bc +0xf4
  bool floor = false;            // its +0x2bc +0x1a3
  float floorY = 0;              // its +0x2bc +0xc4
  float groundLimit = 0, ceilingLimit = 0;  // CombatCameraConfig +0x1b0 / +0x1b4 (PivotHeightLimiting.GroundLimit / CeilingLimit)
};
// 0x993460(mover, y): under a ceiling the height is at most the ceiling's less CeilingLimit, that bound itself not below the floor's (-1000
// without one) plus GroundLimit.
float LimitHeight(float y, const SourceIn& in);
// 0x996b40(mover, target, 0), vf13's last step: the collision source (mover +0xfd4) = the hero's position, moved by the offset component's offset
// in x and z when that is not zero, plus the hero's up times (the blended height + the actor's position along the up, measured from the hero's
// position); the height goes to HeightOfJoint (when above 0) as the boom's scaled distance (+0x107c x +0x564) falls from 2.5 to 1 m; y through
// LimitHeight.
void CollisionSourceStep(uint8_t* mover, const SourceIn& in);

}  // namespace msm2::combatcam

// Camera2::CombatCameraMover (vtable 0x5380020, ClassInfo 0xae73370, 0x1130 bytes: a FollowCameraMover with its own words from +0x3d8), the mover that
// frames MSM2's fights on the camera manager's second camera actor (docs/re/combat-camera.md). The functions work on the mover's image by offset, as the
// hit effects port does on its component; what a function reads outside the mover comes in a struct. Ported so far: the distance step, the zoom entry pick,
// vf20, the framing push, the solve vf23, vf13's three steps (the framing targets with the main target's place, the pivot, the collision source), the
// frame points, the zoom-to-fit rules with their conditions and actions, the source list's filler, the frame batch. Not here: FollowCameraMover's own
// FrameA / FrameB on this image, the enter and the reset.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "msm2/landing_predictor.h"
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
  float maxDistance = 35.0f;   // +0x1c MaxEnemyDistWorthFitting (the defaults: vf10 0x1ecaa60)
  float maxVertical = 30.0f;   // +0x20 MaxEnemyVerticalDist
  ZoomSpeed defaultSpeed;      // +0x58 DefaultZoomSpeed
  std::vector<ZoomSpeed> ruleSpeeds;  // the ZoomSpeed (+0x40) of each ZoomToFitRuleContainer with OverrideSpeed (+0x38), in the order
                                      // DefaultModeRules, CloseModeRules, AlwaysEnforcedRules
};
struct Config {
  std::vector<ZoomEntry> zoom;
  float groundLimit = 0.5f, ceilingLimit = 0.5f;  // +0x1b0 / +0x1b4 PivotHeightLimiting.GroundLimit / CeilingLimit (defaults: vf10 0x1ec9ab0)
  float frustum[4] = {0.9f, 0.9f, 0.9f, 0.9f};  // +0x198 FrustumSize: LeftMult, RightMult, TopMult, BottomMult (defaults: vf10 0x1ec9790)
  float targetMaxDistance = 30.0f;  // +0xbc Activation.CombatCameraAlreadyOn.PerEnemyMaxDist (ActivationDists' default: vf10 0x1ec8a40; Activation's own not read)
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

// ---- the framing targets (vf13's 0x9975b0) --------------------------------------------------------------------------------------------------
// The source list is filled by 0x9972e0 / 0x992490 (FillSources below) with the frame number.
constexpr size_t kSourceFrame = 0xa00,    // u32: the frame number (0xc10e6f4) the source list was filled on
                 kSources = 0xa04,        // 0x14 bytes each: +0 the framing target component's handle, +4 u32, +8 the actor's handle, +0xc u32,
                                          // +0x10 u8 in the air, +0x11 u8 on screen (the component's +0x58 counts while set), +0x12 u8 seen (the
                                          // component's +0x48 is stamped)
                 kSourceCount = 0xc84,    // u32
                 kSourceWord = 0xc88,     // u32, copied to +0xcbc
                 kSourceAir = 0xc8c,      // u32, copied to +0xcc0 (the base context's step reads it: above 0 picks an air context)
                 kSourcePlain = 0xc90,    // u8: a source is on screen (SourceActor::onScreen), copied to +0xcc4 (vf20's byte)
                 kLastTarget = 0xc94,     // u32: an actor handle that stays the main target while its clock +0xca0 is not behind +0xca8
                 kLastTargetTime = 0xca0, // f64
                 kTargetTime = 0xca8,     // f64: the clock of the last main target's choice
                 kTargetStamp = 0xcb0,    // f64: the clock of the main target in the list (the base context's step: at most 0.2 s old)
                 kTargetCount = 0xcb8,    // u32: the framing targets
                 kTargetWord = 0xcbc, kTargetAir = 0xcc0,
                 kTargetActor = 0xcc8,    // u32: the main target's actor handle bits (BoomMix reads it)
                 kTargets = 0x580,        // 32 of 0x24 bytes: +0 the component's +0x1c, +4 the source's +4, +8 the actor's handle bits, +0xc Vec3
                                          // position, +0x18 the pitch to it in the mover's basis, +0x1c the source's +0xc, +0x20 its +0x10, +0x21 main
                 kTargetHold = 0xf80,     // u32: the handle bits of the flung main target the landing predictor runs for (TargetPlace); cleared
                                          // when there is no main target
                 kLanding = 0xcd8;        // predict::TrajectoryResult (0x2a8 bytes, to +0xf80): the flung main target's landing (TargetPlace)

// Camera2::CombatCameraFramingTarget (ClassInfo 0xae71e80), the component a framed actor carries: the words 0x9975b0 touches. One is added to an
// actor without (0x28a42c0 with a CombatCameraFramingTargetPrius of defaults).
struct FramingTarget {
  uint32_t kind = 0;  // +0x1c
  double stamp = 0;   // +0x48: the game clock when it was last the main target, or seen with the source's byte +0x12
  float held = 0;     // +0x58: the frame times summed while the source's byte +0x11 is set
  uint8_t skip = 0;   // +0x5c: not framed
};
struct TrackIn {
  // The component at the mover's handle +0x1010 (0x9d8a90, 0x9d8ab0, 0x9d9300: not read further).
  uint8_t lockMode = 0;     // +0x54
  uint32_t lockTarget = 0;  // +0x74: an actor handle
  double lockTime = 0;      // +0x60
  bool lockValid = false;   // 0x9d9300
  // The component at the handle +0xff8 (the one BoomMix asks for the pitch framing): 0x9d6e30's actor handle, 0 without the component.
  uint32_t framerTarget = 0;
  // The component at the handle +0x1000: exists and 0xf271a0 says yes; its clock +0x88; 0xf27050(c, _, 1)'s actor handle.
  bool attack = false;
  double attackTime = 0;
  uint32_t attackTarget = 0;
  Vec3 hero{};              // 0x378800 of the camera node's actor
  double now = 0;           // the game clock 0xc10e6e0
  float frameTime = 0;      // float(0xc10e6e8)
  uint32_t frame = 0;       // 0xc10e6f4
  float maxDistance = 0;    // CombatCameraConfig +0xbc
  float entryMaxDistance = 0, entryMaxVertical = 0;  // the zoom entry's MaxEnemyDistWorthFitting +0x1c, MaxEnemyVerticalDist +0x20
};
// ---- the main target's place (0x9952d0) -------------------------------------------------------------------------------------------------------
// What 0x9952d0 reads of the main target's actor. The three states are asked of the actor's StaticStateMachine (component 0xc247f40) by class:
// 0x3675a90(machine, class, 0) is the state of layer 0 ([machine +0x78] while the byte +0x70 is set) when it is of that class or derives from it.
struct PlaceIn {
  Vec3 position{};         // 0x378800(actor): its node's +0x30
  uint32_t id = 0;         // ((u16 [actor +8] & 0x7ff) << 20) | ([actor +0xc] & 0xfffff)
  bool states = false;     // the actor has a StaticStateMachine
  bool flung = false;      // its state is a BotStateFlung (class 0x3f5600)
  Vec3 flungVelocity{};    // the state's +0xc0 (0x8333d0)
  float flungGravity = 0;  // its +0xcc (0x833130); its size is taken
  bool body = false;       // the actor has a MoverStandard (component 0xc22b320); asked only while flung
  Vec3 bodyUp{};           // its +0x104
  Vec3 bodyPoint{};        // its +0x190: the arc starts where the actor's place meets the plane through this point across bodyUp
  float bodyRadius = 0;    // its +0x78: the arc's sweep radius
  bool knockUp = false;    // its state is a BotStateKnockUp (class 0x3f5ba0)
  Vec3 knockVelocity{};    // the state's +0x13c (0x848400 adds knockRise to its y)
  float knockRise = 0;     // its +0x138
  float knockGravity = 0;  // its +0x160 (0x8483f0); its size is taken
  bool yank = false;       // its state is a BotStateWebYank (class 0x3f68c0; 0x8a3230 of it is always true)
  Vec3 yankPlace{};        // the state's +0x314
  Vec3 hero{};             // the fourth argument: 0x378800 of the camera node's actor
};
// 0x9952d0(mover, out, actor, &hero): where the camera frames the main target. His place, but:
// - flung (BotStateFlung): where he will land. The landing predictor at +0xcd8 (predict::PredictTrajectory: reset whole when the word +0xf80 is
//   another actor's) casts his arc from the body point's level under gravity for 1 s, swept with his radius, no steep-hit ray (flags 6). With a
//   hit the place is the arc's landing point lowered by the body point's height over his place, taken back along the arc to where that height
//   along the landing normal is the radius. Without a hit (the casts answer a frame late) it is his place plus his level velocity for 1 s, on
//   the first call for this actor his place. Then +0xf80 is the actor's handle bits.
// - knocked up (BotStateKnockUp): his place after the rise's time to its top, at most 0.35 s (velocity x t - |gravity| t^2 / 2 in y; nothing
//   while he falls); the offset's part toward the hero is at most the distance to the hero (the whole offset is scaled).
// - yanked (BotStateWebYank): the state's place +0x314.
// A later state's answer replaces an earlier one's. `env` is the predictor's world for the actor (its MoverStandard's clamp, the casts).
Vec3 TargetPlace(uint8_t* mover, const PlaceIn& in, predict::PredictEnv& env);

struct TrackWorld {
  virtual ~TrackWorld() = default;
  // A source's place: 0x378800(its actor), or for the main target 0x9952d0(mover, _, actor, &hero) (TargetPlace; it reads and writes +0xcd8 .. +0xf83).
  virtual Vec3 Position(uint8_t* mover, uint32_t source, bool main, const Vec3& hero) = 0;
  virtual FramingTarget& Target(uint32_t source) = 0;  // the component at the source's handle, else the one added to its actor
  virtual uint32_t ActorId(uint32_t source) = 0;       // ((u16 [actor +8] & 0x7ff) << 20) | ([actor +0xc] & 0xfffff)
};
// 0x9975b0(mover), vf13's second step (nothing without a zoom entry): picks the main target (the framer's, else the lock's when valid and not older
// than +0xca8, else the attack component's, else the last one kept), clears the framing targets and, when the source list is this frame's, builds
// them: every source within the config's and the entry's distances (the main target always), up to 32.
void TrackTargets(uint8_t* mover, const TrackIn& in, TrackWorld& world);

// ---- the source list's filler (0x9972e0 with 0x992490) ---------------------------------------------------------------------------------------
// Camera2::CombatCamera's 0x986f20 / 0x987190 call it. The list is the result of a deferred actor query (the handle +0xcd0: 0x36ac620 gives its
// actors); at its end the filler asks for the next one (0x36ad460(the manager 0xa34dc10, out, 0x40 actors at most, 0x36a5fe0(0x36a5f00(the node's
// actor)), 2, 0) into +0xcd0: the caller's here).
constexpr size_t kSourcesOn = 0x1080,   // u8: the filler runs
                 kSourceQuery = 0xcd0;  // u32: the query whose result the next fill reads
// One actor the filler is handed: what 0x992490 reads of it.
struct SourceActor {
  uint32_t actor = 0;     // its handle
  bool valid = false;     // 0x34711b0(handle): the actor exists, 0x3471e50 holds and it has a Health component (0xc21e6b0) that passes
  bool air = false;       // 0x3f95b0(actor): bit 29 of its WAMTarget component's (0xb2173d0) +0x108 | +0x10c
  bool onScreen = false;  // its BotOnScreenTracker's (0xad96550) +0x50 when it has one, else 0x28a6d00(actor)
  bool excluded = false;  // it has a RidableRider component (0xad98d80): counted, not listed
  uint32_t word = 0;      // 0xfdd8a0(actor): its WAMTarget component's +0x108 | +0x10c (bit 26: a giant)
  uint32_t framing = 0;   // its Camera2::CombatCameraFramingTarget component's +0x1c, its handle (0 without one)
  uint32_t other = 0;     // its HeroRangedTargetBiasComponent's (0xb1f6500) +0x1c (0 without one)
  bool seen = false;      // the hero's HeroRangedTargetCollider (the mover's handle +0xffc) has a slot for it (0x10d2f20(collider, id, -1)) with a clear
                          // line: one of the slot's bytes +0x75, +0xb5, +0xd5, +0x115, +0x135
};
// 0x992490(closure, handle): one actor into the source list (+0xa04, 0x14 bytes each, at most 32). A valid one counts (+0xc88; +0xc8c in the air;
// +0xc90 once one is on screen) even when it is excluded or the list is full. True when it was listed.
bool AddSource(uint8_t* mover, const SourceActor& actor);
struct FillIn {
  uint32_t frame = 0;                 // 0xc10e6f4
  std::span<const SourceActor> list;  // the query's result in its order (each entry's handle through 0x36ae6f0)
  uint32_t lockTarget = 0;            // 0x9d8ab0 of the component at the mover's handle +0x1010
  SourceActor lock;                   // that actor (not valid when the handle is no actor's: 0x28a8970), added last when the list did not have its handle
};
// 0x9972e0(mover): nothing while +0x1080 is 0; else the frame number to +0xa00, the counts cleared, every actor of the list and then the lock's
// target. Not here: the next query's request.
void FillSources(uint8_t* mover, const FillIn& in);

// ---- the pivot (vf13's 0x997ea0) -------------------------------------------------------------------------------------------------------------
constexpr size_t kPivot = 0xfbc,         // Vec3: the pivot before it is copied to +0xfb0
                 kGroundY = 0xfc8,       // f32: the ground's height under the hero, eased (ProfileStep 10 / 10 / 10)
                 kGroundSpeed = 0xfcc,   // f32: its speed
                 kGroundOffset = 0xfd0,  // f32: how far the pivot is lowered toward the ground, eased at gain -2
                 kBoomExtra = 0x1060,    // f32: added to the distance goal for the ground's reach (the reset and three others write it)
                 kSideHold = 0x1064;     // f32: not zero holds the ground offset's goal at 0
// 0x9d5ea0(the component at the mover's handle +0x100c, out, pivot): the pivot drawn toward a point between two of the component's.
struct PivotBlendIn {
  bool on = false;      // +0xb0
  float fraction = 0;   // [+0xa8] +0x58: below 0 (or NaN) leaves the pivot
  float limit = 0;      // [+0xa8] +0x5c: when >= 0, the most the point lies from `from`
  float weight = 0;     // +0xbc
  Vec3 from{}, to{};    // +0x7c, +0x90
};
Vec3 PivotBlend(const PivotBlendIn& in, const Vec3& pivot);
struct PivotIn {
  Mat4 hero{};                   // the node's vf11 (rows right, up, forward; its position row is not used)
  Vec3 base{};                   // 0x3333780(the camera actor): its component 0xc1fe940's +0x48 (else the node's position)
  Vec3 pivotOffset{};            // the blended BasePivot's offset (0x9c9780: blender +0x110 +0x20), in the hero's axes
  bool ground = false;           // the component at the mover's handle +0xfec exists
  bool groundFound = false;      // its +0x24c
  float groundY = 0;             // its +0x1b8
  bool snap = false;             // the fourth argument (vf13: 0)
  float lens = 0, viewport41c = 0;  // the camera's +0x74 and its viewport's +0x41c (as FramingFrustum)
  float groundInfluence = 0;     // the blended BasePivot's MaxGroundInfluenceScreenPct (blender +0xe8 +0x58)
  bool offsetComponent = false;  // the camera actor has the component 0xc1fe940
  float offsetY = 0;             // its +0x58 (0x3333910's y)
  PivotBlendIn blend;
};
// 0x997ea0(mover, dt, node, snap): the pivot = base + the blended offset in the hero's axes; with a ground component the pivot is lowered toward
// the ground by at most the screen share the context allows (MaxGroundInfluenceScreenPct x tan(half the vertical lens) x max(goal distance + +0x1060,
// 1)), never below the ground; then PivotBlend, LimitHeight (limit: SourceIn's ceiling fields), and the copy to the target +0xfb0.
void PivotTrack(uint8_t* mover, float dt, const PivotIn& in, const SourceIn& limit);

// ---- the frame points ------------------------------------------------------------------------------------------------------------------------
struct PointsIn {
  bool actor = false;           // the second argument is not null
  bool stateComponent = false;  // the actor has the component 0xb244ea0 (asked only when the distance +0x564 is not below 4)
  Vec3 position{};              // 0x378800(actor)
  bool joints = false;          // the third argument: the points are the actor's joints
  Vec3 mid[2]{};                // the world positions of the joints 0x96811de1 and 0x6c8e2082 (0x2b15fe0 times the actor's node)
  Vec3 top{};                   // of the joint 0x37519912 (0x2b15dc0)
};
// 0x992d10(mover, actor, &at, weight, single, joints): up to two frame points for an actor: weight x (1 - Sat((|at - position| - 0.75 d) / 0.75 d))
// (d the distance +0x564) for the top point (the joint, else position + 1.2 up), and 0.9 of it for the middle one (the two joints' mean, else the
// position) unless `single`.
void FramePointsOf(uint8_t* mover, const Vec3& at, float weight, bool single, const PointsIn& in);
// 0x997470(mover, actor, joints) (the enter, the job 0x991370 and 0x997170): the frame points cleared and set from the actor at weight 1; single
// while the distance is below 4 or the actor has no component 0xb244ea0.
void FramePoints(uint8_t* mover, const PointsIn& in);

// ---- the frame (the batch function 0x9914d0 with LookCameraMover's 0x3344100) -------------------------------------------------------------------
// ClassInfo 0xae73370 +0x10: 0x9914d0(movers, count, dt), for every mover whose byte +0x25 has bit 0 set and bit 1 clear. It runs between the
// frame points' batch (+0x00 0x991370) with the source list's filler, and the zoom-to-fit rules' batch (+0x20 0x9912d0).
constexpr size_t kFrameNumber = 0x268,  // u32: the frame number of the last 0x3344100 without a camera or off the active camera (FrameA writes it too)
                 kAltClock = 0x270,     // u8: the frame's number and time are 0xc10e708 / 0xc10e700
                 kTurned = 0x106c;      // Vec3: turned every frame by the node's vf20 rotation
struct FrameIn {
  bool active = false;      // 0x3361940(the mover's actor handle (0x29ba730), 1): the byte +0x1080 (the source list's filler runs)
  bool node = false;        // 0x3346a20(mover) is not null
  Quat turn{};              // the node's vf20 (+0xa0)
  float boomOffset = 0, sideOffset = 0;  // the blender's (handle +0x1008) blended BoomMod (+0x1c8): +0x28 OffsetDist, +0x44 DynamicFramingOffset
  float boomExtra = 0, sideHold = 0;     // its second context's BoomMod (0x9c9c40(blender, 0): +0x4e8): +0x28, +0x44
  bool camera = false;      // the camera component (handle +0x48) exists
  uint32_t frame = 0, frameAlt = 0;                     // 0xc10e6f4, 0xc10e708
  double frameTime = 0, timeScale = 0, frameTimeAlt = 0;  // 0xc10e6e8, 0xc10e6a0, 0xc10e700
  float scale = 0;          // the mover's vf28 (0x99a0b0: 0x2daf300(0x9f97420, 1))
};
struct FrameWorld {
  virtual ~FrameWorld() = default;
  virtual void FrameA(float dt) = 0;  // vf13 0x9907f0: FollowCameraMover's 0x9999c0, then PickZoomEntry, TrackTargets, PivotTrack, CollisionSourceStep
  virtual void FrameB(float dt) = 0;  // vf14 0x990860 = FollowCameraMover's 0x999a50(mover, dt, 1): the stick's step, then the solve vf23 with collide
};
// One mover of 0x9914d0: the byte +0x1080, +0x106c turned, the four BoomMod words +0x1058 .. +0x1064, then 0x3344100: without a camera or off the
// active camera the frame number to +0x268 and no more; else FrameA and FrameB (unless +0x268 is this frame's) with dt = the frame time over the
// time scale (0 while that is not above 0; the alternate frame time while +0x270) times vf28, the stick words +0x37c .. +0x387 cleared, the
// byte +0x2fc cleared once +0x298 is under 0.0001 and both +0x2d4 and +0x2d8 are within 0.001, +0x281 and +0x2fd cleared. The batch's dt
// argument only reaches the three components it updates after, while +0x1080 is set (the caller's: 0x9d7190 of +0xff8, 0x9a7540 of +0xff0,
// 0x9c2850 of +0xff4, the first and last with dt x the mover's +0x18).
void FrameBatch(uint8_t* mover, const FrameIn& in, FrameWorld& world);

// ---- the zoom-to-fit rules (0x998350) ---------------------------------------------------------------------------------------------------------
// The mover's ClassInfo 0xae73370 has three batch functions beside the vtable; +0x20 0x9912d0(movers, count) calls 0x998350 for every mover whose
// byte +0x25 has bit 0 set and bit 1 clear. 0x998350 is the only writer of the fit distance +0x554 after the constructor.
constexpr size_t kRuleFit = 0x1088,        // f32: the distance the first DefaultModeRules rule that applies gave, -1 without one
                 kCloseMode = 0x1090,      // u8: a CloseModeRules rule applies
                 kCloseModeStart = 0x1098, // f64: the game clock when the close mode last began
                 kCloseModeEnd = 0x10a0;   // f64: and when it last ended
                 // what the CloseMode condition 0x9962a0 (CloseModeHolds) leaves for the CloseMode action:
constexpr size_t kCloseList = 0x10a8,      // 32 u32: the targets in the close region
                 kCloseCount = 0x1128,     // u32
                 kCloseDistance = 0x112c;  // f32: 1e30 at the condition's start; the CloseMode action scales by it
// The classes' name hashes (each object's vf1 returns its own): the actions 0x993500 knows and the conditions 0x995bf0 knows.
constexpr uint32_t kActScaleByEnemyCount = 0x52d84bae, kActScaleByEnemyDistance = 0x8bf90039, kActClampMinimum = 0x5efbc415, kActClampMaximum = 0x7940a324,
                   kActSetDistance = 0xfb547671, kActCloseMode = 0xbf885442;
constexpr uint32_t kCondAllWithinShape = 0x78d7a82f, kCondSomeWithinShape = 0x32860699, kCondGrabbed = 0x0337ebcf, kCondRageMode = 0x22ae9046, kCondCloseMode = 0x2cfb3406,
                   kCondRangedBias = 0x3eb44e5b, kCondDistanceType = 0x75cd9fe3, kCondBaseContext = 0x8840321e, kCondGiant = 0x8b24db96, kCondAerialMove = 0x8f2925b4,
                   kCondFlying = 0xa729d59c, kCondSymbioteShade = 0xde02c210;
struct FitShape {             // ZoomToFitShape (0x28): +0x8 Shape (a TargetShape object and its class), +0x18 ShapeHeightOffset, +0x1c ShapeForwardOffsetXZ
  uint32_t kind = 0;          // the TargetShape's class: 0x8d3ae645 TargetShapeSphere, 0xcea9a73a TargetShapeCylinder (0x36b03d0 knows four more)
  float radius = 0, heightUp = 0, heightDown = 0;  // the object's +0x20, +0x24, +0x28
  float heightOffset = 0, forwardOffset = 0;
};
struct FitCondition {         // a ZoomToFitCondition_* object; the defaults are the classes' vf10 (0x1eca960 Some, 0x1eca5f0 All, 0x1eca750 BaseContext)
  uint32_t kind = 0;
  FitShape shape;             // +0x10 (+0x18 in AnySpecificDistanceTypesWithinShape)
  bool exclude = false;       // Some +0x38 ExcludeEnemiesInShapeFromNextConditions
  bool onlyShooters = false;  // Some +0x39 OnlyCountShooters
  uint32_t botTypes = 0;      // Some +0x3c BotTypes, a mask of the framing target component's +0x5d
  int32_t minInShape = -1, maxInShape = -1;  // Some +0x40 / +0x44; All +0x38 / +0x3c (MinEnemyCount / MaxEnemyCount)
  int32_t minTotal = -1, maxTotal = -1;      // Some +0x48 / +0x4c
  uint32_t distanceType = 0;  // AnySpecificDistanceTypesWithinShape +0x10
  uint32_t biases = 0;        // EnemyWithRangedBiasWithinShape +0x38
  bool allowNames = true;     // BaseContext +0x10
  std::vector<uint32_t> names;  // BaseContext +0x18 BaseContextNames: the names' hashes
  float close[7] = {};        // CloseMode +0x18 .. +0x30 (MaxCloseDistanceToStart, ToEnd, MaxCloseHeightUp, Down, DangerRadius, DangerHeightUp, Down)
  bool requireAttack = false; // CloseMode +0x10
  int32_t maxCloseEnemies = 0;  // CloseMode +0x14
};
struct FitAction {            // a ZoomToFitAction_* object; the defaults are the classes' vf10 (0x1eca3d0, 0x1eca380, 0x1eca360, 0x1eca340, 0x1eca550)
  uint32_t kind = 0;
  bool useShapeFromCondition = false;  // ScaleByEnemyCount +0x8
  uint32_t conditionIndex = 0;         // +0xc
  bool useShape = false;               // +0x10
  FitShape shape;                      // +0x18
  int32_t countForMin = 1, countForMax = 1;  // +0x40 / +0x44
  float setMin = 4.0f, setMax = 4.0f;        // +0x48 / +0x4c SetMinCamDist / SetMaxCamDist
  float value = 0;                     // +0x8: ClampMinimumDistance (default 6), ClampMaximumDistance (6), SetDistance (5), CloseMode's MinCamDist (3)
  float maxCamDist = -1.0f, enemyDistForMin = 6.0f, enemyDistForMax = 20.0f;  // CloseMode +0xc, +0x10, +0x14
};
struct FitRule {               // ZoomToFitRuleContainer (0x78 bytes; defaults vf10 0x1ecab90)
  bool overrideSpeed = false;  // +0x38 OverrideSpeed: the rule's ZoomSpeed +0x40 replaces the entry's DefaultZoomSpeed
  bool overrideBonus = false;  // +0x60 OverrideMaxBonusDistIfNoOnScreenEnemies
  float bonus = 3.0f;          // +0x64 MaxBonusDistIfNoOnScreenEnemies
  std::vector<FitCondition> conditions;  // +0x18 Conditions (0x30 bytes each, the object at +0x18)
  FitAction action;                      // +0x28 Action
};
struct FitEntry {                     // ZoomToFitEnemies (0x88): defaults vf10 0x1ecaa60
  float defaultDistance = 4.0f;       // +0x18 DefaultDistance
  float offScreenMaxIgnore = 20.0f;   // +0x24 EnemyOffScreenMaxIgnoreDist
  float defaultBonus = 3.0f;          // +0x78 DefaultMaxBonusDistIfNoOnScreenEnemies
  std::vector<FitRule> rules[3];      // +0x28 DefaultModeRules, +0x38 CloseModeRules, +0x48 AlwaysEnforcedRules
  int unported = 0;                   // what a loader met that the port does not run (ScaleByEnemyDistance, another shape, an unknown enum name)
};
struct FitWorld {
  virtual ~FitWorld() = default;
  // 0x996760(mover, rule, node): every condition of the rule holds (0x995bf0 for each: not ported).
  virtual bool Applies(int list, int index) = 0;
  // 0x993500(mover, &fit, rule, node): the rule's action on the fit distance (not ported); its answer gates the rule's speed and +0x1088.
  virtual bool Act(int list, int index, float& fit) = 0;
};
struct FitIn {
  const FitEntry* entry = nullptr;  // [mover +0x540]; null: nothing runs
  double now = 0;                   // the game clock 0xc10e6e0
  Frustum frustum{};                // 0x994f50 (FramingFrustum of the camera's lens)
};
struct FitOut {
  int speedList = -1, speedIndex = -1;  // the rule whose ZoomSpeed the mover's +0x548 points at; -1: the entry's DefaultZoomSpeed (entry +0x58)
  std::vector<uint32_t> state[3];       // each rule's DebugState +0x68: 0 not asked, 1 applies, 2 does not
  bool ran = false;
};
// What the conditions and ScaleByEnemyCount read outside the mover. `target` is an index of the framing targets (+0x580).
struct RuleFacts {
  virtual ~RuleFacts() = default;
  // 0x993c20 (the shape set at the node's place, level, along the frame matrix's forward row) and 0x2af2560 (the target's place +0xc in it):
  // ShapeFacts has the port's.
  virtual bool InShape(const FitShape& shape, uint32_t target) = 0;
  // The framing target component (the handle at the target's +0): false without one; its +0x5d (bot type), +0x5e bit 0 (a shooter), 0x9876d0 (distance type).
  virtual bool Component(uint32_t target, uint8_t& botType, bool& shooter, uint32_t& distanceType) = 0;
  virtual bool RangedBias(uint32_t target, uint32_t biases) = 0;  // the component at the target's +4 exists and 0xf6cb90(it, biases)
  virtual bool SymbioteShade(uint32_t target) = 0;                // the target's actor (+8) exists and has the component 0xae55f20
  virtual bool AerialMove(uint32_t target) = 0;                   // the target's actor exists and 0x9918b0(actor, 1) is not null
  virtual bool RageMode() = 0;                                    // the node's actor has the component 0xb222270 with +0x90 bit 0
  virtual bool Grabbed() = 0;                                     // 0x16ed3a0(the node's actor's id, 0, 4, -1) is not null
  virtual uint32_t BaseContext() = 0;                             // the blender's (the mover's handle +0x1008) +0x70: the base context's name
  // 0x9962a0(mover, condition, node, list): the CloseMode condition; it writes the mover's +0x10a8 .. +0x112f. ShapeFacts has the port's.
  virtual bool CloseMode(uint8_t* mover, const FitCondition& condition, uint32_t* list, int32_t& count) = 0;
};
// ---- the shapes (0x36b03d0, 0x993c20, 0x2af2560) and the CloseMode condition (0x9962a0) ---------------------------------------------------------
// A runtime shape as 0x36b03d0 builds it from a TargetShape object (0x14 bytes: four floats and the type). Type 0 a sphere {radius}; 4 a sector
// {radius, half angle in radians, height up, height down} (0x1853af36: the CloseMode condition builds its own); 6 a cylinder {radius, radius, height
// up, height down}; -1 for a class 0x36b03d0 does not know. The types 2, 3 and 8 (three more TargetShape classes) are NOT ported: no shape here has them.
struct Shape {
  float v[4] = {};
  int32_t type = -1;
};
// 0x2af2560(shape, matrix, point): 0x2af2570 with a tolerance of 0.0001. The matrix's rows are right, up, forward, place. A sphere: the point within
// radius + tolerance of the place. A sector: the point in the matrix's own axes (Mat3 inverse) between the heights, within the radius on the
// level and less than the half angle from forward. A cylinder: InverseAffine of the matrix moved to the heights' middle; the tolerance rounds the
// rim. Another type: false.
bool ShapeHolds(const Shape& shape, const Mat4& matrix, const Vec3& point);
// 0x993c20(mover, shape out, matrix out, ZoomToFitShape, node): the runtime shape (a sphere or a cylinder; another class gives type -1) and its frame:
// at the node's place (its vf10) raised by ShapeHeightOffset, up +Y, along the frame matrix's forward row (+0x1038), then moved along its own forward
// row by ShapeForwardOffsetXZ (when that is not 0).
Shape FitShapeAt(const uint8_t* mover, const FitShape& shape, const Vec3& place, Mat4& frame);
// RuleFacts with the shape test and the CloseMode condition by the port. What is left to the host: the node's place, the game clock and the framing
// target components' stamps (and the facts of RuleFacts that are not overridden here).
struct ShapeFacts : RuleFacts {
  const uint8_t* mover = nullptr;  // the mover the rules run on
  Vec3 place{};                    // the node's vf10
  double now = 0;                  // the game clock 0xc10e6e0
  // The framing target component (the handle at the target's +0) exists; its +0x48 (the clock when it was last the main target or seen).
  virtual bool Stamp(uint32_t target, double& stamp) = 0;
  bool InShape(const FitShape& shape, uint32_t target) override;
  bool CloseMode(uint8_t* mover, const FitCondition& condition, uint32_t* list, int32_t& count) override;
};
// 0x9962a0(mover, condition, node, list), the CloseMode condition. A level frame 3 m behind the node's place along the frame matrix's forward row;
// a listed target (one whose component's stamp is more than 0.1 s old is passed over) is close when it is in the start sector (MaxCloseDistanceToStart,
// 0.610865 rad, the close heights) and not within 2.65 m of the apex, or in the end sector (MaxCloseDistanceToEnd, 0.663225 rad) and not within 1.5 m.
// A close target goes to the list +0x10a8 (count +0x1128; more than MaxCloseEnemies, when that is above 0, ends it with no); a target that is not
// close but in the danger cylinder at the node's place ends it with no. It holds with a target in the start sector (while the close mode's byte
// +0x1090 is set: with any close target) and, under RequireAttackToStart while the byte is clear, the main target (+0xcc8) among the close ones;
// then +0x112c is the nearest close target's distance to the node. Before: +0x112c = 1e30, +0x1128 = 0. The list is not changed.
bool CloseModeHolds(uint8_t* mover, const FitCondition& condition, const uint32_t* list, int32_t count, const Vec3& place, double now, ShapeFacts& facts);
// 0x994d50(mover, condition): the shape a condition of this class has, for ScaleByEnemyCount's UseShapeFromCondition.
const FitShape* ConditionShape(const FitCondition& condition);
// 0x996760(mover, rule, node): every condition of the rule holds (0x995bf0 each, in order, none asked after the first that fails). A condition gets
// the list of target indices 0 .. +0xcb8 (none past 32 targets); Some with ExcludeEnemiesInShapeFromNextConditions takes targets out for the next
// ones. `states`: each condition's DebugState +0xc (0 not asked, 1 holds, 2 fails).
bool RuleApplies(uint8_t* mover, const FitRule& rule, RuleFacts& facts, std::vector<uint32_t>* states = nullptr);
// 0x993500(mover, &fit, rule, node): the rule's action on the fit distance; true when the distance is above 0 (or a NaN) after. ScaleByEnemyDistance
// (0x8bf90039; no rule of the install has one) is NOT ported: it leaves the distance, as an unknown class does.
bool RuleAct(const uint8_t* mover, const FitRule& rule, float& fit, RuleFacts& facts);
// ZoomFit's world from the entry's rules: RuleApplies and RuleAct on the mover.
struct RuleWorld final : FitWorld {
  uint8_t* mover;
  const FitEntry& entry;
  RuleFacts& facts;
  RuleWorld(uint8_t* m, const FitEntry& e, RuleFacts& f) : mover(m), entry(e), facts(f) {}
  bool Applies(int list, int index) override { return RuleApplies(mover, entry.rules[list][size_t(index)], facts); }
  bool Act(int list, int index, float& fit) override { return RuleAct(mover, entry.rules[list][size_t(index)], fit, facts); }
};
// 0x994b50(planes, point, direction): how far back along the direction the planes' apex has to go for the point to be inside: the largest of
// -(n . p + w) / (n . direction) over the planes the point is behind, at least 0. The far plane (the second) is not used.
float PlaneFit(const Vec4 planes[6], const Vec3& point, const Vec3& direction);
// 0x998350(mover): the first DefaultModeRules rule that applies acts (and gives +0x1088), then the first CloseModeRules rule (the close mode's byte
// and clocks), then every AlwaysEnforcedRules rule; a fit distance below 0 becomes DefaultDistance. Then the bonus: every framing target (+0x580, its
// place 1 m up) within EnemyOffScreenMaxIgnoreDist of the pivot +0xfbc asks how far the framing frustum (the frame matrix +0x1018 at the pivot) has
// to back up to hold it; the nearest such distance above the fit distance is taken, by at most the rule's (the close rule's, else the default
// rule's) or the entry's MaxBonusDistIfNoOnScreenEnemies. Writes +0x554; the caller stores the speed's address at +0x548.
FitOut ZoomFit(uint8_t* mover, const FitIn& in, FitWorld& world);

}  // namespace msm2::combatcam

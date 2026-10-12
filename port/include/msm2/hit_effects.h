// What a melee impact does besides the hit pause and the slow motion (docs/re/hit-effects.md):
// - the AnimImpactEventManager's vibration event 0xaf6f70 (HeroMeleeVibrationEvent with an ImpactLevel) and its camera shake 0xaf6870 (the
//   camerashake_meleeimpact_<level> configs or the payload's CameraShakeOverride);
// - Camera2::CombatCameraHitEffects (ClassInfo 0xae768b0, 0x120 bytes, on the combat camera's actor): the lens kick. Start 0x9d3570 / 0x9d36c0 at the
//   melee manager's CombatCameraStart, the per-frame update 0x9d4930 with the FOV state machine 0x9d4060, the reset 0x9d3210, the end 0x9d3fe0 and
//   the lens 0x9d3df0; joint tracking and roll: the sample 0x9d43b0, the solve 0x9d28e0 and the camera's turn 0x9d3e00.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/math.h"

namespace msm2::hitfx {

// ---- the impact manager's words --------------------------------------------------------------------------------------------------------------
// The gate both words share: the manager's flag, then the owner when it is the local hero (mgr +0x1189 bit 2: the owner has a HeroLocal component,
// ClassInfo 0xb1eff90), else the target when the target has one (an enemy's manager hitting the hero).
struct Gate {
  bool enabled = false;          // mgr +0x1188 bit 5 (vibration) / bit 4 (camera shake: the move's WAMCameraProperties.ApplyCameraShake, def +0x3c4)
  bool ownerLocalHero = false;   // mgr +0x1189 bit 2
  bool owner = false;            // [mgr +0x10] is not null
  bool target = false;           // the target argument is not null
  bool targetLocalHero = false;  // the target owns a HeroLocal component
};
enum class Receiver : uint8_t { None, Owner, Target };
Receiver GateReceiver(const Gate& g);

// 0xaf6f70: the level is the impact payload's VibrationLevel (+0xcc) when it has OverrideVibration (+0xc8), else the move's WAMFXProperties.VibrationLevel
// (def +0x420; no move: nothing); level 0 posts nothing. payload: the impact's SyncedAnimImpactDataHero (0x16eded0) or null; def: the move's def or null.
struct Vibration {
  Receiver to = Receiver::None;  // who gets HeroMeleeVibrationEvent (0x6845dc9d, ImpactLevel +0x138)
  uint32_t level = 0;
  bool moveRead = false;         // 0xfbe2c0 was asked
};
Vibration ImpactVibration(const Gate& g, const uint8_t* payload, const uint8_t* def);

// 0xaf6870: without a payload nothing. The shake config is the payload's CameraShakeOverride (the asset id at +0xdc, taken when its top bit is set), else by the
// payload's ImpactLevel (+0x4c) 1..4 the four camerashake_meleeimpact configs; any other level keeps the id (0 spawns nothing in 0x3361a80).
struct Shake {
  bool spawn = false;   // 0x3361a80(&id, -1, asset, 0) is called
  uint32_t level = 0;   // 1..4: configs/camerashake_explosionmedium/camerashake_meleeimpact_{light,medium,heavy,extreme}.config; 0: `asset`
  uint64_t asset = 0;
};
Shake ImpactShake(const Gate& g, const uint8_t* payload);

// ---- CombatCameraHitEffects ------------------------------------------------------------------------------------------------------------------
constexpr size_t kSize = 0x120;
// Component offsets (the words this file writes).
constexpr size_t kNode = 0x68, kContext = 0x6c, kAnimController = 0x70, kMove = 0x74, kJointName = 0x78, kTrackGain = 0xb0, kTrackYaw = 0xb4,
                 kTrackPitch = 0xb8, kTrackHold = 0xbc, kClip = 0xc0, kYawScale = 0xc4, kPitchScale = 0xc8, kJointState = 0xcc, kFovName = 0xd8,
                 kImpactTime = 0xdc, kFov = 0xe0, kFovFrom = 0xe4, kFovTo = 0xe8, kBlendIn = 0xec, kBlendOut = 0xf0, kRelStart = 0xf4,
                 kRelEnd = 0xf8, kPhase = 0xfc, kFovState = 0x100, kRollName = 0x10c, kRoll = 0x110, kRollScale = 0x114, kMaxRoll = 0x118,
                 kRollGain = 0x11c;

// The config classes. A field an asset leaves out keeps its class default (the SetDefaults vf10 of each class: 0x1dcb110, 0x1dcb0c0, 0x1dcb190,
// 0x1dcafd0, 0x1dcaf90), given here.
struct FovEntry {  // CameraHitEffectsFOVNamedEntry (0x40)
  uint32_t name = 0;    // +0x14 the Name's crc32
  float change = 0;     // +0x18 FOVChange, degrees
  uint8_t custom = 0;   // +0x1c UseCustomBlending
  float relStart = 0, blendIn = 0.1f, relEnd = 0.6f, blendOut = 0.7f;  // +0x20 BlendTimes (CameraHitEffectsFOVBlendTime): +0x28, +0x2c, +0x30, +0x34
};
struct JointEntry {  // CameraHitEffectsJointTrackingNamedEntry (0x40)
  uint32_t name = 0;                                        // +0x14
  float yaw = 1.0f, pitch = 1.0f, roll = 1.0f, maxRoll = 2.0f;  // +0x18, +0x1c, +0x20, +0x24 (degrees)
  uint8_t cameraSpace = 0, overrideReset = 0;               // +0x28 TrackInCameraSpace, +0x29 OverrideResetGainValues
  float resetGain = -2.8f, resetRollGain = -5.0f;           // +0x2c, +0x30
};
struct Config {  // CameraHitEffectsConfig (0x98)
  std::vector<FovEntry> fov;      // +0x30 FOVNamedEntries
  std::vector<JointEntry> joint;  // +0x40 JointTrackingNamedEntries
  float relStart = 0, blendIn = 0.1f, relEnd = 0.6f, blendOut = 0.7f;  // +0x50 FOVDefaultBlendTimes: +0x58, +0x5c, +0x60, +0x64
  float maxDegreesPerFrame = 1.5f, yawSpeedToRoll = 0.1f;     // +0x68 JointTrackingMaxDegreesPerFrame, +0x6c JointTrackingYawSpeedToRoll
  float resetGain = -2.8f, resetRollGain = -2.8f;             // +0x70 JointTrackingResetGain, +0x74 JointTrackingResetRollGain
  float minDistance = 3.5f;                                   // +0x78 JointTrackingMinDistanceToCamera
  float phaseStart = 4.5f, phaseFull = 3.5f, phasePercent = 0.15f;  // +0x80 FOVChangePhaseOut: +0x88, +0x8c, +0x90
};
const FovEntry* Fov(const Config& c, uint32_t name);      // 0x9d33b0: name 0 finds nothing; the first entry of that name
const JointEntry* Joint(const Config& c, uint32_t name);  // 0x9d3420

struct Env {
  virtual ~Env() = default;
  // The clock of a StateValue (0x3676910 sets, 0x3676890 reads the age), chosen by its flags byte.
  virtual float Clock(uint8_t flags) = 0;
};

// The arguments of 0x9d36c0 and what it reads of the world.
struct StartIn {
  int32_t fovLevel = -1, jointLevel = 0, rollLevel = -1;  // r8, r9, [rsp+0x20]: ImpactLevel values, -1 none, 0 off
  const FovEntry* fovEntry = nullptr;                     // a named entry already chosen (0x9d3570: by the move's name or its selector tags)
  const JointEntry* jointEntry = nullptr;
  bool fromMove = true;        // the last argument: 0 takes the clip's name as the entry name when nothing else names one
  uint32_t cameraNode = 0;     // [0x2983930(camera) +0x1c]
  uint32_t animController = 0; // the tracked actor's AnimControllerComponent +0x1c
  uint32_t clipName = 0, clipId = 0;  // the controller's current clip record (table 0xba9da60): +0, +0x42c
  // The clip's MeleeCameraTrackJointEvent (0x9ea2ec8c) when it has one, else its SyncedAnimImpactEvent (0x5c8c0ec0).
  bool trackEvent = false, useNamedEntry = false;  // UseNamedEntry +0x138
  uint32_t trackName = 0;                          // Name's crc32 +0x14c
  int32_t trackLevel = 0;                          // ImpactLevel +0x150
  bool impactEvent = false, impactPayload = false;
  int32_t impactLevel = 0;                         // the payload's ImpactLevel +0x4c
  float eventTime = 0;                             // the found event's time in the clip (+8), seconds
  bool mover = false;          // the camera's actor has a CombatCameraMover (0xae73370)
  float distance = 0;          // its +0x568
  bool fovOn = true, jointOn = true, rollOn = true;  // the bytes 0x9937488, 0x993748a, 0x9937489
  uint32_t levelName[5] = {};  // the crc32 of the ImpactLevel names (enum 0x3b1e2e8d: the table [0xa77f8e0] +0x20)
};
// 0x9d36c0 once the camera, the tracked actor and its clip record exist (without them it returns false and writes nothing).
void Start(uint8_t* c, const Config& cfg, const StartIn& in, Env& e);

// 0x9d3570's choices from the move: def is the WAMActionNodeDef (WAMCameraProperties at +0x348), selector the move's selector tags (+0xd0);
// popUp / comboEnder are the crc32 of the tag names kPopUp (bit 9) and kComboEnder (bit 3) (the table [0xaa4d5f0] +0x20). Fills the levels and the
// named entries of `in` and writes the move handle (+0x74).
void MoveStart(uint8_t* c, const Config& cfg, uint32_t move, const uint8_t* def, uint64_t selector, uint32_t popUp, uint32_t comboEnder, StartIn* in);

struct UpdateIn {
  bool clip = false;        // the record of +0xc0 still exists
  uint32_t clipFlags = 0;   // its +4 (bit 21 ends both states)
  float clipTime = 0;       // its +0x400 x +0x3f4
  bool hasConfig = true;    // +0x48
  bool context = false;     // the context blender (+0x6c) resolves
  uint32_t contextCustom = 0;  // its +0x57c8 (0x9c97f0): not 0 cancels the FOV change
};
// 0x9d4060: the FOV state machine; true when it is idle and the lens offset has returned (|+0xe0| <= 1e-4).
bool FovUpdate(uint8_t* c, float dt, const UpdateIn& in, Env& e);
// 0x9d4930 (without its debug text): the joint tracking's dampers, the FOV, and the reset once everything has returned.
void Update(uint8_t* c, float dt, const UpdateIn& in, Env& e);
void Reset(uint8_t* c, Env& e);  // 0x9d3210
void End(uint8_t* c, Env& e);    // 0x9d3fe0: the move's end (the FOV state runs on)
float Lens(const uint8_t* c, float base);  // 0x9d3df0: base + the offset, radians

// ---- joint tracking and roll ---------------------------------------------------------------------------------------------------------------------
// More component offsets: +0x7c the last sample, +0x88 this frame's (the cameraTarget joint turned by the controller's two transforms), +0x94 the joint as
// read, +0xa0 the sample's step (in that frame), +0xac a step to solve, +0xad a sample exists, +0xae TrackInCameraSpace.
constexpr size_t kSampleLast = 0x7c, kSample = 0x88, kJoint = 0x94, kStep = 0xa0, kStepSet = 0xac, kSampled = 0xad, kCameraSpace = 0xae;

// 0x9d43b0, the pre-update of a frame: what it reads.
struct TrackIn {
  bool clip = false;       // the record of +0xc0 exists
  uint32_t animFlags = 0;  // the tracked actor's AnimController +0x48 (bit 12: the tracking holds, +0xbc)
  Vec3 joint{};            // the joint 0x6fa4c3e9's translation: its matrix by 0x2b15dc0, or the clip's own pose at the clip's time by 0x28da300 when the
                           // record's +4 has bit 20 or 21 or the dword 0x9efc0e4 is 2
  Quat qa{}, qb{};         // the controller's two transforms: +0x5b4 (quaternion) / +0x5c4 (position), +0x5d4 / +0x5e4
  Vec3 pa{}, pb{};
};
// The controller's two transforms as dev/hitfx-1 shows them: every sample is the joint times 0.999878, which two identity rotations stored as 16-bit
// quaternions (w = 32766 / 32767) give through 0x311e5a0 (its diagonal is w x w). The transforms themselves are not in the take.
inline constexpr Quat kControllerIdentity{0.0f, 0.0f, 0.0f, 32766.0f / 32767.0f};
void Track(uint8_t* c, const TrackIn& in);

// 0x9d28e0(component, dt, camera matrix): a pending step becomes yaw (+0xb4), pitch (+0xb8) and roll (+0x110).
struct SolveIn {
  bool node = false;  // the camera node (+0x68) resolves
  Mat4 hero{};        // the tracked actor's matrix ([[node +0x10]]; the identity 0xa019980 without)
  Mat4 camera{};
};
void Solve(uint8_t* c, const Config& cfg, float dt, const SolveIn& in);
// 0x9d3e00(component, out, dt, camera matrix): the solve, then the camera's rotation turned by the yaw about +Y (0x311b050), the pitch about its own X row
// and the roll about its own Z row (0x311a840); the translation is the camera's.
Mat4 Turn(uint8_t* c, const Config& cfg, float dt, const SolveIn& in);
// 0x311b050 (out, m, angle) and 0x311a840 (out, m, axis, angle): the rows of m turned about +Y, or about Norm(axis).
Mat3 TurnY(const Mat3& m, float angle);
Mat3 TurnAxis(const Mat3& m, const Vec3& axis, float angle);

}  // namespace msm2::hitfx

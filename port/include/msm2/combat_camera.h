// Camera2::CombatCameraMover (vtable 0x5380020, ClassInfo 0xae73370, 0x1130 bytes: a FollowCameraMover with its own words from +0x3d8), the mover that
// frames MSM2's fights on the camera manager's second camera actor (docs/re/combat-camera.md). The functions work on the mover's image by offset, as the
// hit effects port does on its component; what a function reads outside the mover comes in a struct. Ported so far: the boom distance's step.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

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
                 kDistanceSnap = 0x57c;  // u8: set by the enter; the next step takes any difference, without the hysteresis bands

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
};

// What the distance step reads outside the mover. The context blender (the component at the mover's handle +0x1008) keeps its blended channels from
// +0x1c8 (BoomMod +0x1c8, FOV +0x228, BaseCameraDistance +0x270, ...) and a second set from +0x4e8 that 0x9c9c40 / 0x9c9b80 return for layer 0
// (BoomMod +0x4e8, BaseCameraDistance +0x590); a channel is the reflected struct, its value at +0x28 and IsModified behind it.
struct DistanceIn {
  const ZoomSpeed* speed = nullptr;  // [mover +0x548], else [mover +0x540] +0x58 (the entry's DefaultZoomSpeed); null: the hysteresis does nothing
  bool boomModified = false;         // blender +0x4e8 +0x48: BoomMod.IsModified of the second set
  bool setDistanceModified = false;  // blender +0x590 +0x2c: BaseCameraDistance.IsModified of the second set
  float setDistance = 0;             // blender +0x590 +0x28
  bool distanceModified = false;     // blender +0x270 +0x2c: the blended BaseCameraDistance.IsModified
  float distance = 0;                // blender +0x270 +0x28
  double now = 0;                    // the game clock 0xc10e6e0
};

// 0x996fc0: the fit distance's hysteresis. A difference of at least HysteresisOut (or at most -HysteresisIn) after the cooldown starts a change in that
// direction; a change in progress follows the fit distance until the difference is within 0.0001 or turns round. A change takes the fit distance,
// the direction's gain and the clock. Skipped while the second set's BoomMod is modified. Clears the snap byte.
void ZoomHysteresis(uint8_t* mover, const DistanceIn& in);

// 0x996a50(mover, dt), called by the enter (dt 0) and the solve: the hysteresis, then the goal (the second set's distance when modified, else the held
// one), the boom's distance (the blended distance when modified, else eased to the goal) and the held distance's eased copy.
void DistanceStep(uint8_t* mover, float dt, const DistanceIn& in);

}  // namespace msm2::combatcam

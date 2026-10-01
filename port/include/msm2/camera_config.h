// HeroSwingCameraConfig (reflection descriptor 0x9c455b0, 0x3f8 bytes) in its in-memory layout, so a dump
// of the live config loads directly. Field names and offsets from the reflection data
// (python3 re/reflect.py '^HeroSwingCameraConfig$' -f). Every nested config struct starts with an
// 8-byte header. docs/re/swing-camera.md section 4.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::camera {

struct SwingCameraFOVData {  // 0x38
  uint8_t hdr[8];
  float FOVBase, FOVBoostMin, FOVBoostMax, FOVBoostSpeedMin, FOVBoostSpeedMax;
  float BlendUpGain, BlendUpDamp, BlendUpSpeed;
  float BlendDownGain, BlendDownDamp, BlendDownSpeed;
  uint8_t pad[4];
};
static_assert(sizeof(SwingCameraFOVData) == 0x38 && offsetof(SwingCameraFOVData, BlendDownSpeed) == 0x30);

struct SwingCameraZOffsetData {  // 0x30
  uint8_t hdr[8];
  float ZOffsetBonusMax, ZOffsetSpeedMin, ZOffsetSpeedMax, ZOffsetSpeedBias;
  float BlendOutGain, BlendOutDamp, BlendOutSpeed;
  float BlendInGain, BlendInDamp, BlendInSpeed;
};
static_assert(sizeof(SwingCameraZOffsetData) == 0x30 && offsetof(SwingCameraZOffsetData, BlendInSpeed) == 0x2c);

struct SwingCameraYOffsetData {  // 0x30
  uint8_t hdr[8];
  float YOffsetStart, YOffsetTrough, YOffsetPeak;
  float DownSwingGain, DownSwingDamp, DownSwingSpeed;
  float UpSwingGain, UpSwingDamp, UpSwingSpeed;
  uint8_t pad[4];
};
static_assert(sizeof(SwingCameraYOffsetData) == 0x30 && offsetof(SwingCameraYOffsetData, UpSwingSpeed) == 0x28);

struct SwingCameraXOffsetData {  // 0x28
  uint8_t hdr[8];
  float XOffsetBase, XOffsetMax, TurnSpeedMin, TurnSpeedMax, Gain, Damp, Speed;
  uint8_t pad[4];
};
static_assert(sizeof(SwingCameraXOffsetData) == 0x28 && offsetof(SwingCameraXOffsetData, Speed) == 0x20);

struct SwingCameraDiveData {  // 0xb0
  uint8_t hdr[8];
  float TimeMin, TimeMax;                             // +0x08
  float YOffsetMax, YOffsetInSpeed, YOffsetOutSpeed;  // +0x10
  float ZOffsetMin, ZOffsetMax, ZOffsetGain, ZOffsetDamp, ZOffsetSpeedIn, ZOffsetSpeedOut;  // +0x1c
  float PitchTargetMin, PitchTargetMax, PitchTargetTimeDelay, PitchTargetTimeMin, PitchTargetTimeMax;  // +0x34
  float PitchGain, PitchDamp, PitchSpeed;             // +0x48
  float FOVBoost, FOVSpeed;                           // +0x54
  uint8_t pad5c[4];
  uint8_t ShakeConfig[0x18], ShakeSwingConfig[0x18];  // +0x60, +0x78 asset refs
  float ShakeTimeMin, ShakeTimeMax, ShakeMagScaleMin, ShakeMagScaleMax, ShakeFreqScaleMin, ShakeFreqScaleMax;
  uint8_t pad[8];
};
static_assert(sizeof(SwingCameraDiveData) == 0xb0 && offsetof(SwingCameraDiveData, FOVSpeed) == 0x58 &&
              offsetof(SwingCameraDiveData, ShakeTimeMin) == 0x90);

struct SwingCameraSwingTweakData {  // 0x28
  uint8_t hdr[8];
  float OffsetZMax, OffsetZMaxDiveScale, FOVMax, OffsetBaseMin, OffsetBaseMax, OffsetOnSpeed, OffsetOffSpeed;
  uint8_t pad[4];
};
static_assert(sizeof(SwingCameraSwingTweakData) == 0x28 && offsetof(SwingCameraSwingTweakData, OffsetOffSpeed) == 0x20);

struct SwingCameraSwingJumpData {  // 0x28
  uint8_t hdr[8];
  float YOffsetMax, YHoldPercent, VertSpeedMin, VertSpeedMax, BlendGain, BlendDamp, BlendSpeed;
  uint8_t pad[4];
};
static_assert(sizeof(SwingCameraSwingJumpData) == 0x28 && offsetof(SwingCameraSwingJumpData, BlendSpeed) == 0x20);

struct SwingCameraPitchData {  // 0x80
  uint8_t hdr[8];
  float DownPitchMax, DownAngleMin, DownAngleMax, DownAngleBias, DownPitchGain, DownPitchDamp, DownPitchSpeed;
  float UpPitchMax, UpAngleMin, UpAngleMax, UpAngleBias, UpPitchGain, UpPitchDamp, UpPitchSpeed;  // +0x24
  float PostDiveAngleMin, PostDiveAngleMax, PostDiveAngleBias, PostDivePitchDownMax, PostDivePitchUpMax;  // +0x40
  float PostDivePitchGain, PostDivePitchDamp, PostDivePitchSpeed, PostDivePitchDelay;
  float SettlePitchGain, SettlePitchDamp, SettlePitchSpeed;  // +0x64
  float AirbornDefaultPitch, AirbornMaxPitch, AirbornMaxVelPitch;  // +0x70
  uint8_t pad[4];
};
static_assert(sizeof(SwingCameraPitchData) == 0x80 && offsetof(SwingCameraPitchData, UpPitchMax) == 0x24 &&
              offsetof(SwingCameraPitchData, SettlePitchGain) == 0x64 &&
              offsetof(SwingCameraPitchData, AirbornMaxVelPitch) == 0x78);

struct SwingCameraRollData {  // 0x40
  uint8_t hdr[8];
  float RollMax, SwingAngleMin, SwingAngleMax, CounterPlaneScale, TurnSpeedMin, TurnSpeedMax, TurnSpeedAccel;
  float ActiveRollGain, ActiveRollDamp, ActiveRollSpeed, SettleRollGain, SettleRollDamp, SettleRollSpeed;
  uint8_t pad[4];
};
static_assert(sizeof(SwingCameraRollData) == 0x40 && offsetof(SwingCameraRollData, SettleRollSpeed) == 0x38);

struct SlipstreamCameraTweak {  // 0x40
  uint8_t hdr[8];
  uint8_t TargetContext[0x18];  // asset ref, id at +0xc
  float BlendInGain, BlendInDamp, BlendInSpeed, BlendOutGain, BlendOutDamp, BlendOutSpeed;
  uint8_t pad[8];
};
static_assert(sizeof(SlipstreamCameraTweak) == 0x40 && offsetof(SlipstreamCameraTweak, BlendInGain) == 0x20);

struct WingsuitCameraData {  // 0x130
  uint8_t hdr[8];
  float BaseZOffsetTweak, WingsuitFollowHeight;  // +0x08
  SwingCameraXOffsetData XOffsetData;            // +0x10
  SwingCameraZOffsetData ZOffsetData;            // +0x38
  SwingCameraRollData RollData;                  // +0x68
  SlipstreamCameraTweak SlipstreamData;          // +0xa8
  uint8_t CustomizeFOVData;                      // +0xe8 (bool)
  uint8_t padE9[7];
  SwingCameraFOVData WingsuitFOVData;            // +0xf0
  uint8_t pad[8];
};
static_assert(sizeof(WingsuitCameraData) == 0x130 && offsetof(WingsuitCameraData, RollData) == 0x68 &&
              offsetof(WingsuitCameraData, SlipstreamData) == 0xa8 &&
              offsetof(WingsuitCameraData, CustomizeFOVData) == 0xe8 &&
              offsetof(WingsuitCameraData, WingsuitFOVData) == 0xf0);

struct HeroSwingCameraConfig {  // 0x3f8
  uint8_t hdr[0x30];                       // header, ID (+0x8), Comment (+0x10)
  float StandardPivotHeight;               // +0x30
  float StandardFollowDistance;            // +0x34
  float StandardFollowHeight;              // +0x38
  float PostSwingDelay, PostSwingRampTime; // +0x3c
  uint8_t pad44[4];
  SwingCameraFOVData FOVData;              // +0x48
  SwingCameraZOffsetData ZOffsetData;      // +0x80
  SwingCameraYOffsetData YOffsetData;      // +0xb0
  SwingCameraXOffsetData XOffsetData;      // +0xe0
  SwingCameraDiveData DiveData;            // +0x108
  SwingCameraSwingTweakData SwingTweakData;// +0x1b8
  SwingCameraSwingJumpData SwingJumpData;  // +0x1e0
  SwingCameraPitchData PitchData;          // +0x208
  SwingCameraRollData RollData;            // +0x288
  WingsuitCameraData WingsuitData;         // +0x2c8
};
static_assert(sizeof(HeroSwingCameraConfig) == 0x3f8);
static_assert(offsetof(HeroSwingCameraConfig, FOVData) == 0x48 && offsetof(HeroSwingCameraConfig, ZOffsetData) == 0x80 &&
              offsetof(HeroSwingCameraConfig, YOffsetData) == 0xb0 && offsetof(HeroSwingCameraConfig, XOffsetData) == 0xe0 &&
              offsetof(HeroSwingCameraConfig, DiveData) == 0x108 &&
              offsetof(HeroSwingCameraConfig, SwingTweakData) == 0x1b8 &&
              offsetof(HeroSwingCameraConfig, SwingJumpData) == 0x1e0 &&
              offsetof(HeroSwingCameraConfig, PitchData) == 0x208 && offsetof(HeroSwingCameraConfig, RollData) == 0x288 &&
              offsetof(HeroSwingCameraConfig, WingsuitData) == 0x2c8);
static_assert(offsetof(HeroSwingCameraConfig, WingsuitData.WingsuitFOVData) == 0x3b8 &&
              offsetof(HeroSwingCameraConfig, WingsuitData.SlipstreamData.BlendInGain) == 0x390 &&
              offsetof(HeroSwingCameraConfig, DiveData.FOVBoost) == 0x15c);

// CameraStickConfig (reflection hash b3806672, 0xd0 bytes). FollowCameraMover keeps a copy at +0x70 with the
// speeds scaled (0x3343200); the source config is at mover+0x50.
struct CameraStickConfig {
  uint8_t hdr[8];
  uint64_t ID;
  uint8_t Comment[0x20];
  float MaxHorizontalSpeed, MaxHorizontalAccelSpeed, MaxVerticalSpeed, MaxVerticalAccelSpeed;  // +0x30
  float AccelTime;                                                                              // +0x40
  uint8_t pad44[4];
  uint8_t HorizontalSpeedCurve[0x18];  // +0x48 asset ref (asset id at +0xc)
  uint8_t VerticalSpeedCurve[0x18];    // +0x60
  uint8_t DiagonalSpeedCurve[0x18];    // +0x78
  float TurnAccel, TurnDecel, TurnAccelAccel, TurnAccelMin;                                     // +0x90
  float CardinalBias;                                                                           // +0xa0
  float BaseFOV;                                                                                // +0xa4
  uint8_t RelativeToFOV, AllowMenuMoveStickInput;                                               // +0xa8
  uint8_t padaa[2];
  float MouseHorizontalSensitivityScale, MouseVerticalSensitivityScale;                         // +0xac
  uint8_t pad_b4[4];
  struct {                          // +0xb8 ForceLookSettings (deg, deg/s): the recenter 0x3347250
    uint8_t hdr[8];
    float SpeedMax, SpeedAccel, SpeedDecel;
    uint8_t pad[4];
  } ForceLookSettings;
};
static_assert(sizeof(CameraStickConfig) == 0xd0 && offsetof(CameraStickConfig, ForceLookSettings.SpeedMax) == 0xc0);
static_assert(offsetof(CameraStickConfig, MaxHorizontalSpeed) == 0x30 && offsetof(CameraStickConfig, AccelTime) == 0x40 &&
              offsetof(CameraStickConfig, HorizontalSpeedCurve) == 0x48 && offsetof(CameraStickConfig, TurnAccel) == 0x90 &&
              offsetof(CameraStickConfig, CardinalBias) == 0xa0 && offsetof(CameraStickConfig, RelativeToFOV) == 0xa8 &&
              offsetof(CameraStickConfig, ForceLookSettings) == 0xb8);

// CameraCurve config: piecewise linear points (x, y), sorted by x.
struct CameraCurvePoint {
  float x, y;
};
struct CameraCurve {
  const CameraCurvePoint* pts;
  uint32_t n;
};
// Curves named by the stick config's asset refs; null when the asset is not loaded.
struct CameraStickCurves {
  const CameraCurve* horizontal = nullptr;  // HorizontalSpeedCurve
  const CameraCurve* vertical = nullptr;    // VerticalSpeedCurve
  const CameraCurve* diagonal = nullptr;    // DiagonalSpeedCurve
};

// FollowController camera block (13 floats): 0 FOV (degrees), 1 pivot height, 2 pivot side, 3 value for the
// camera object component +0x4c (0x9bd8a0), 4-6 / 7-9 / 10-12 the mover offsets off_level / off_neg / off_pos.
struct CamBlock {
  float v[13];
};
static_assert(sizeof(CamBlock) == 0x34);

// Spring of a camera effect component (CameraRollEffect / CameraPitchEffect): value moved toward target by
// SpringStep with gain / damp / speed; setters write target, gain, damp, speed.
struct EffectSpring {
  float value, target, vel, gain, damp, speed;
};
static_assert(sizeof(EffectSpring) == 0x18);

// Camera block source in a camera config, as read by 0xf7b8b0 (the offsets through 0x2ffe460, which returns
// the Vec3 at +0x20 of a sub-struct at +0x40 / +0x70 / +0xa0).
struct CamBlockConfig {  // 0xe0
  uint8_t pad_0[0x30];
  float fov, height, side;  // +0x30 block 0-2
  uint8_t pad_3c[0x24];
  float off_level[3];       // +0x60 block 4-6
  uint8_t pad_6c[0x24];
  float off_neg[3];         // +0x90 block 7-9
  uint8_t pad_9c[0x24];
  float off_pos[3];         // +0xc0 block 10-12
  uint8_t pad_cc[4];
  float v3;                 // +0xd0 block 3
  uint8_t pad_d4[0xc];
};
static_assert(sizeof(CamBlockConfig) == 0xe0 && offsetof(CamBlockConfig, off_neg) == 0x90 &&
              offsetof(CamBlockConfig, off_pos) == 0xc0 && offsetof(CamBlockConfig, v3) == 0xd0);

// FollowCameraUserConfig assets (descriptor 0x9bef570, 0x100 bytes): camera settings HeroCameraManager applies
// (0x105def0). The SharedHeroConfig references FollowCameraUser* name them (Config = ground, Swing, Traversal =
// airborne, Wingsuit, WallCrawl, AimMode, StandardFast).
struct CameraTargetTrackData {  // 0x40, CameraTargetBlender 0x3333540
  uint8_t hdr[8];
  float TrackForwardGain, TrackForwardDamp, TrackBackGain, TrackBackDamp;
  float TrackLeftGain, TrackLeftDamp, TrackUpGain, TrackUpDamp;
  uint8_t SafeZoneLeftEnabled, pad29[3];
  float SafeZoneLeftAngleMin, SafeZoneLeftAngleMax;
  uint8_t SafeZoneForwardEnabled, pad35[3];
  float SafeZoneForwardDistMin, SafeZoneForwardDistMax;
};
static_assert(sizeof(CameraTargetTrackData) == 0x40 && offsetof(CameraTargetTrackData, SafeZoneForwardDistMax) == 0x3c);

struct VelocityFollowerData {  // 0x88, FollowModifierFollower 0x9ab960
  uint8_t hdr[8];
  uint8_t Enabled, pad9[3];
  float DefaultPitch, SpeedTrigger, LookAheadTimeLinear, LookAheadTimeAngular, MaxAngularBlend;
  float PostInputDelay, PostInputRamp;
  float AngleDeltaMin, AngleDeltaMid, AngleDeltaMax, AngleDeltaRampTime;
  float TurnSpeedMaxMin, TurnSpeedMaxMid, TurnSpeedMaxMax;
  float TurnAccelMin, TurnAccelMid, TurnAccelMax;
  float TurnAccelAccelMin, TurnAccelAccelMid, TurnAccelAccelMax;
  float TurnDecelMin, TurnDecelMid, TurnDecelMax;
  float DeadBackAngle, MinYawDiffTolerance, MinPitchUpDiffTolerance, MinPitchDownDiffTolerance, MinSpeedTolerance;
  float MaxYawDiff, MaxPitch, MinPitch;
};
static_assert(sizeof(VelocityFollowerData) == 0x88 && offsetof(VelocityFollowerData, AngleDeltaMin) == 0x28 &&
              offsetof(VelocityFollowerData, TurnDecelMin) == 0x5c && offsetof(VelocityFollowerData, MinPitch) == 0x84);

struct FollowCameraUserConfig {  // 0x100
  uint8_t hdr[8];
  uint64_t ID;          // HeroCameraManager +0x1318 while applied
  uint8_t Comment[0x20];
  float PitchMin, PitchMax;  // deg; FollowCameraMover pitch limits unless HeroCameraManager +0x12d4 / +0x12d8 override
  CameraTargetTrackData TargetTrackingData;
  VelocityFollowerData VelocityFollowData;
};
static_assert(sizeof(FollowCameraUserConfig) == 0x100 && offsetof(FollowCameraUserConfig, PitchMin) == 0x30 &&
              offsetof(FollowCameraUserConfig, TargetTrackingData) == 0x38 &&
              offsetof(FollowCameraUserConfig, VelocityFollowData) == 0x78);

}  // namespace msm2::camera

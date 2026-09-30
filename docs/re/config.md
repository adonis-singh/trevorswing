# Swing tuning config: classes and field offsets (static RE)

Binary `Spider-Man2.exe` v1.131.0.0, RVAs. Names, types and descriptions come from the engine's
reflection descriptors in .data (`re/reflect.py`, index `data/re/reflect.tsv`). Runtime offsets were
confirmed by matching them against code that reads them (listed below).

## Reflection layout rules (high)

- Every reflected struct starts with an 8-byte vtable pointer. Member offsets are relative to the struct
  start, so a nested struct at parent offset `o` has its first field at `o + 8`. The vtable-only
  constructors (for example 0x1f88e50 `SwingMotionParameters`, which also writes the sub-struct vtables at
  +0x8/+0x30/+0x70/+0xd0) show this directly.
- Member count 0 = dynamic array: data pointer at `o`, u32 count at `o + 8` (e.g. `RedirectZonesSlow`
  read by ComputeRelease 0x1338830 as `curve(tun+0xbc0)`, count `tun+0xbc8`).
- Type codes seen: 0x08 float, 0x0d struct, 0x0a string, 0x10 asset reference. Others are not named.
- The one known bad descriptor: `SwingDragParams` reports size 0x50 but holds two 0x30-byte
  `SwingDragItem`s at +0x8 and +0x38. Not used by runtime swing code.

## Asset structure

`HeroSwingConfig` (size 0x10a0) holds asset references `SwingSetupStandard` +0x30, `SwingSetupGround`
+0x48, `SwingSetupIndoor` +0x60, `SwingSetupTest` +0x78 to `SwingSetupConfig` assets (size 0x370):
`SearchParams` +0x30 `SwingPointParameters`, `MotionParams` +0x90 `SwingMotionParameters`, `DragParams`
+0x190 `SwingDragParams`, `ReleaseParams` +0x1e0 `SwingReleaseParameters`, `AnimParams` +0x360
`SwingAnimParameters`.

At runtime the selected values are copied into `HeroTraversalTracker` (`cache+0x250`). Its constructor
0xf2ef00 lays out the block (high):

| trk offset | Type | Constructor |
|---|---|---|
| +0x370 | HeroMomentumStage | 0x1f88650 |
| +0x418 | SwingPointParameters | 0x1f88eb0 |
| +0x478 | SwingMotionParameters | 0x1f88e50 |
| +0x578 | SwingReleaseParameters | 0x1f88f90 |
| +0x6f8 | SwingAnimParameters | 0x1f88c70 |
| +0x708 | SwingDragItem (one item, the active drag set) | 0x1f88d60 |
| +0x740 | not resolved | 0x1fad2d0 |

`0x107dd00(cache+0x80)` returns the `HeroSwingConfig` itself (`tun` in swing-release.md, `S` in
swing-physics.md).

## Where each block is read

| Block | Reader | Evidence |
|---|---|---|
| SwingPointParameters (trk+0x418) | SwingPointHunter (`cfg = trk+0x418`) | NarrowSearchRadius at cfg+0xc (attach-points.md) |
| SwingMotionParameters sub-structs | swing driver pointers `+0x3a0` Speed (trk+0x480), `+0x398` Turn (trk+0x4a8), `+0x3b0` Gravity (trk+0x4e8), `+0x3b8` AutoBreak (trk+0x548); `+0x3c0 = FloorOffset` (trk+0x570) | stores at 0x1333f85..0x1333fd7; field uses in swing-physics.md section 8 |
| SwingDragItem (trk+0x708) | driver `+0x3a8`; Drag 0x1332a60 (Coef*/UpCoef*), Gravity 0x1337cb0 (FallGravity) | same |
| HeroMomentumStage (trk+0x370) | PivotShift 0x1335f80 (TruePivotFactor*), Steering 0x1331c40 (TurnSpeedScale) | swing-physics.md |
| SwingReleaseParameters (trk+0x578) | ComputeRelease 0x1338830 | HorzBoostData +0x588..+0x5a0, VertBoostData param sets +0x5b0/+0x5e0/+0x610/+0x640, ReleaseGravityData points +0x680/+0x6a8/+0x6d0, JumpLockoutTime +0x6f0 |
| HeroSwingConfig | ComputeRelease (ReleaseAngle*, JumpFromFallHorz*, ExitAngleModData), UpdateInputAndConfig 0x1333910 (SpeedInput*), PivotShift (ZeroInputPivotScale*) | swing-release.md, swing-physics.md |

## HeroTraversalTracker swing block (all fields)

| trk offset | Field | Type | Description |
|---|---|---|---|
| +0x370 | **HeroMomentumStage** (vtable) | | |
| +0x378 | MomentumValue | float |  |
| +0x37c | LineLengthTweak | float |  |
| +0x380 | LineAngleTweak | float |  |
| +0x384 | TruePivotFactorStart | float | 1 is clean swing, 0 is true pivot |
| +0x388 | TruePivotFactorTrough | float | 1 is clean swing, 0 is true pivot |
| +0x38c | TruePivotFactorFinal | float | 1 is clean swing, 0 is true pivot |
| +0x390 | TurnSpeedScale | float |  |
| +0x418 | **SwingPointParameters** (vtable) | | |
| +0x420 | BroadSearchRadius | float | Broad Collection Radius For Collecting Volumes |
| +0x424 | NarrowSearchRadius | float | Narrow Collection Radius For Specific Points |
| +0x428 | IdealLineLengthForward | float | Ideal line length of swing line when swinging forward |
| +0x42c | IdealLineLengthTurn | float | Ideal line length of swing line when trying to turn |
| +0x430 | IdealAngleForward | float | Ideal line angle when swing forward |
| +0x434 | IdealAngleTurn | float | Ideal line angle when trying to turn |
| +0x438 | IdealAngleTurnSpeedMin | float | Scale lerp from forward-to-turn by Normalize( speed, min, max ) |
| +0x43c | IdealAngleTurnSpeedMax | float | Scale lerp from forward-to-turn by Normalize( speed, min, max ) |
| +0x440 | IdealAngleFall | float | Ideal line angle as fall speed increases |
| +0x444 | IdealAngleFallSpeedMin | float | Fall speed to start blending towards fall angle |
| +0x448 | IdealAngleFallSpeedMax | float | Fall speed to fully blend towards fall angle |
| +0x44c | IdealAngleDive | float | Ideal line angle at maximum dive speed |
| +0x450 | IdealAngleDiveSpeedMin | float | Fall speed to start blending toward dive angle |
| +0x454 | IdealAngleDiveSpeedMax | float | Fall speed to full blend toward dive angle |
| +0x458 | NearGroundDistanceMin | float |  |
| +0x45c | NearGroundDistanceMax | float |  |
| +0x460 | NearGroundAngle | float |  |
| +0x464 | LineLengthFallTweak | float |  |
| +0x468 | LineLengthDiveTweak | float |  |
| +0x46c | LineLengthTweakSpeedMin | float |  |
| +0x470 | LineLengthTweakSpeedMax | float |  |
| +0x478 | **SwingMotionParameters** (vtable) | | |
| +0x480 | SpeedParams | SwingMotionSpeedParams |  |
| +0x488 | SpeedParams.TerminalVelocityPureMax | float | True enforced 3D terminal velocity including drop-speed allowance |
| +0x48c | SpeedParams.TermVelFallSpeedMin | float |  |
| +0x490 | SpeedParams.TermVelFallSpeedMax | float |  |
| +0x494 | SpeedParams.TermVelFallBonusMin | float |  |
| +0x498 | SpeedParams.TermVelFallBonusMax | float |  |
| +0x49c | SpeedParams.SpeedBoostTarget | float | Speed that character is boosted to before boost stops |
| +0x4a0 | SpeedParams.SpeedBoostAccel | float | Acceleration applied to reach boost target |
| +0x4a4 | SpeedParams.SpeedBoostAccelAccel | float | Acceleration of acceleration to blend in boost |
| +0x4a8 | TurnParams | SwingMotionTurnParams |  |
| +0x4b0 | TurnParams.TurnSpeedMinMin | float | Min turn speed at min angle delta |
| +0x4b4 | TurnParams.TurnSpeedMinMax | float | Max turn speed at min angle delta |
| +0x4b8 | TurnParams.TurnSpeedMaxMin | float | Min turn speed at max angle delta |
| +0x4bc | TurnParams.TurnSpeedMaxMax | float | Max turn speed at max angle delta |
| +0x4c0 | TurnParams.TurnGainMin | float | Turn speed gain at min angle delta |
| +0x4c4 | TurnParams.TurnGainMax | float | Turn speed gain at max angle delta |
| +0x4c8 | TurnParams.TurnDampMin | float | Turn speed damp at min angle delta |
| +0x4cc | TurnParams.TurnDampMax | float | Turn speed damp at max angle delta |
| +0x4d0 | TurnParams.TurnRampSpeed | float | Speed to change from min-set turn speeds to max-set turn speeds based on input angle delta |
| +0x4d4 | TurnParams.TurnSpeedTiltAngleMin | float | Angle to be at zero tilt turn speed scale |
| +0x4d8 | TurnParams.TurnSpeedTiltAngleMax | float | Angle to be at full tilt turn speed scale |
| +0x4dc | TurnParams.TurnSpeedTiltScale | float | Scale applied to turn speeds at TurnSpeedTiltAngleMax |
| +0x4e0 | TurnParams.TurnSpeedPitchMin | float | Pitch value from trough to allow full max-set turn speed |
| +0x4e4 | TurnParams.TurnSpeedPitchMax | float | Pitch value from trough to limit turn speeds to min-set |
| +0x4e8 | GravityParams | SwingMotionGravityParams |  |
| +0x4f0 | GravityParams.GravityFallHold | float | Gravity applied when holding onto line past initial upswing |
| +0x4f4 | GravityParams.RisePitchAngleMin | float | Low pitch from trough where we use the low-gravity set |
| +0x4f8 | GravityParams.RisePitchAngleMax | float | High pitch from trough where we use high-gravity set |
| +0x4fc | GravityParams.RiseTiltAngleMin | float | Line tilt considered 'straight' for upswing gravity |
| +0x500 | GravityParams.RiseTiltAngleMax | float | Line tilt considered fully tilted for upswing gravity |
| +0x504 | GravityParams.RiseLowSpeedMin | float | Low-gravity blends min/max based on Normalize( speed, RiseLowSpeedMin, RiseLowSpeedMax ) |
| +0x508 | GravityParams.RiseLowSpeedMax | float | Low-gravity blends min/max based on Normalize( speed, RiseLowSpeedMin, RiseLowSpeedMax ) |
| +0x50c | GravityParams.RiseHighSpeedMin | float | High-gravity blends min/max based on Normalize( speed, RiseHighSpeedMin, RiseHighSpeedMax ) |
| +0x510 | GravityParams.RiseHighSpeedMax | float | High-gravity blends min/max based on Normalize( speed, RiseHighSpeedMin, RiseHighSpeedMax ) |
| +0x514 | GravityParams.RiseGravityLowMin | float | Low-gravity at full input calculated based on speed in range [RiseGravityLowMin, RiseGravityLowMax] |
| +0x518 | GravityParams.RiseGravityLowMax | float | Low-gravity at full input calculated based on speed in range [RiseGravityLowMin, RiseGravityLowMax] |
| +0x51c | GravityParams.RiseGravityHighMin | float | High-gravity at full input calculated based on speed in range [RiseGravityHighMin, RiseGravityHighMax] |
| +0x520 | GravityParams.RiseGravityHighMax | float | High-gravity at full input calculated based on speed in range [RiseGravityHighMin, RiseGravityHighMax] |
| +0x524 | GravityParams.RiseGravityLowMinZero | float | Variant of RiseGravityLowMin  used at zero input |
| +0x528 | GravityParams.RiseGravityLowMaxZero | float | Variant of RiseGravityLowMax  used at zero input |
| +0x52c | GravityParams.RiseGravityHighMinZero | float | Variant of RiseGravityHighMin used at zero input |
| +0x530 | GravityParams.RiseGravityHighMaxZero | float | Variant of RiseGravityHighMax used at zero input |
| +0x534 | GravityParams.RiseGravityLowTilt | float | Low-gravity tilt target based on line tilt in range[RiseTiltAngleMin, RiseTiltAngleMax] |
| +0x538 | GravityParams.RiseGravityHighTilt | float | High-gravity tilt target based on line tilt in range[RiseTiltAngleMin, RiseTiltAngleMax] |
| +0x53c | GravityParams.RiseLineLengthScale | float | Maximum rise gravity scale based on line length |
| +0x540 | GravityParams.RiseLineLengthMin | float | Line length to apply no scaling to rise gravity |
| +0x544 | GravityParams.RiseLineLengthMax | float | Line length to apply full scaling of RiseLineLengthScale to rise gravity |
| +0x548 | AutoBreakParams | SwingAutoBreakParams |  |
| +0x550 | AutoBreakParams.LineLengthMin | float | Line length at which to use BreakAngleMin |
| +0x554 | AutoBreakParams.LineLengthMax | float | Line length at which to use BreakAngleMax |
| +0x558 | AutoBreakParams.BreakAngleMin | float | Pitch angle at which to break a short line |
| +0x55c | AutoBreakParams.BreakAngleMax | float | Pitch angle at whcih to break a long line |
| +0x560 | AutoBreakParams.ToJumpSpeed | float | 3D-speed at which to jump-vs-release |
| +0x564 | AutoBreakParams.PlaneAngleMax | float | Maximum swing-plane angle to allow a break |
| +0x568 | AutoBreakParams.ToggleBreakMin | float | Auto break angle at zero input in traversal toggle |
| +0x56c | AutoBreakParams.ToggleBreakMax | float | Auto break angle at full input in traversal toggle |
| +0x570 | FloorOffset | float | Height we try and stay above the floor in order to clear obstacles |
| +0x574 | MomentumScale | float | Percent we let momentum drive rise in max-speed |
| +0x578 | **SwingReleaseParameters** (vtable) | | |
| +0x580 | HorzBoostData | SwingReleaseHorzBoostData |  |
| +0x588 | HorzBoostData.ReleaseBoostXZ | float | Bonus XZ speed added to velocity upon line release |
| +0x58c | HorzBoostData.ReleaseBoostAltMin | float | Minimum XZ speed allowed on a line release |
| +0x590 | HorzBoostData.JumpBoostXZ | float | Bonus XZ speed added to velocity upon jump release |
| +0x594 | HorzBoostData.JumpBoostPitchLowMin | float | Apply zero boost at this pitch |
| +0x598 | HorzBoostData.JumpBoostPitchLowMax | float | Apply full jump boost at this pitch |
| +0x59c | HorzBoostData.JumpBoostPitchHighMin | float | Apply full jump boost at this pitch |
| +0x5a0 | HorzBoostData.JumpBoostPitchHighMax | float | Apply zero jump boost at this pitch |
| +0x5a8 | VertBoostData | SwingReleaseVertBoostData |  |
| +0x5b0 | VertBoostData.ParamsFall | SwingReleaseParamSet |  |
| +0x5b8 | VertBoostData.ParamsFall.ExitAngle | float |  |
| +0x5bc | VertBoostData.ParamsFall.FullAngleWidth | float |  |
| +0x5c0 | VertBoostData.ParamsFall.SwingSpeedMin | float |  |
| +0x5c4 | VertBoostData.ParamsFall.SwingSpeedMax | float |  |
| +0x5c8 | VertBoostData.ParamsFall.JumpBoostMin | float |  |
| +0x5cc | VertBoostData.ParamsFall.JumpBoostMax | float |  |
| +0x5d0 | VertBoostData.ParamsFall.JumpBoostCap | float |  |
| +0x5d4 | VertBoostData.ParamsFall.VertFloorRelease | float |  |
| +0x5d8 | VertBoostData.ParamsFall.VertFloorJump | float |  |
| +0x5e0 | VertBoostData.ParamsLow | SwingReleaseParamSet |  |
| +0x5e8 | VertBoostData.ParamsLow.ExitAngle | float |  |
| +0x5ec | VertBoostData.ParamsLow.FullAngleWidth | float |  |
| +0x5f0 | VertBoostData.ParamsLow.SwingSpeedMin | float |  |
| +0x5f4 | VertBoostData.ParamsLow.SwingSpeedMax | float |  |
| +0x5f8 | VertBoostData.ParamsLow.JumpBoostMin | float |  |
| +0x5fc | VertBoostData.ParamsLow.JumpBoostMax | float |  |
| +0x600 | VertBoostData.ParamsLow.JumpBoostCap | float |  |
| +0x604 | VertBoostData.ParamsLow.VertFloorRelease | float |  |
| +0x608 | VertBoostData.ParamsLow.VertFloorJump | float |  |
| +0x610 | VertBoostData.ParamsMid | SwingReleaseParamSet |  |
| +0x618 | VertBoostData.ParamsMid.ExitAngle | float |  |
| +0x61c | VertBoostData.ParamsMid.FullAngleWidth | float |  |
| +0x620 | VertBoostData.ParamsMid.SwingSpeedMin | float |  |
| +0x624 | VertBoostData.ParamsMid.SwingSpeedMax | float |  |
| +0x628 | VertBoostData.ParamsMid.JumpBoostMin | float |  |
| +0x62c | VertBoostData.ParamsMid.JumpBoostMax | float |  |
| +0x630 | VertBoostData.ParamsMid.JumpBoostCap | float |  |
| +0x634 | VertBoostData.ParamsMid.VertFloorRelease | float |  |
| +0x638 | VertBoostData.ParamsMid.VertFloorJump | float |  |
| +0x640 | VertBoostData.ParamsHigh | SwingReleaseParamSet |  |
| +0x648 | VertBoostData.ParamsHigh.ExitAngle | float |  |
| +0x64c | VertBoostData.ParamsHigh.FullAngleWidth | float |  |
| +0x650 | VertBoostData.ParamsHigh.SwingSpeedMin | float |  |
| +0x654 | VertBoostData.ParamsHigh.SwingSpeedMax | float |  |
| +0x658 | VertBoostData.ParamsHigh.JumpBoostMin | float |  |
| +0x65c | VertBoostData.ParamsHigh.JumpBoostMax | float |  |
| +0x660 | VertBoostData.ParamsHigh.JumpBoostCap | float |  |
| +0x664 | VertBoostData.ParamsHigh.VertFloorRelease | float |  |
| +0x668 | VertBoostData.ParamsHigh.VertFloorJump | float |  |
| +0x670 | ReleaseGravityData | SwingReleaseGravityData |  |
| +0x678 | ReleaseGravityData.LowData | SwingReleaseGravityPoint |  |
| +0x680 | ReleaseGravityData.LowData.ExitAngle | float |  |
| +0x684 | ReleaseGravityData.LowData.SpeedSlow | float |  |
| +0x688 | ReleaseGravityData.LowData.SpeedFast | float |  |
| +0x68c | ReleaseGravityData.LowData.ReleaseGravitySlow | float |  |
| +0x690 | ReleaseGravityData.LowData.ReleaseGravityFast | float |  |
| +0x694 | ReleaseGravityData.LowData.JumpGravitySlow | float |  |
| +0x698 | ReleaseGravityData.LowData.JumpGravityFast | float |  |
| +0x6a0 | ReleaseGravityData.MidData | SwingReleaseGravityPoint |  |
| +0x6a8 | ReleaseGravityData.MidData.ExitAngle | float |  |
| +0x6ac | ReleaseGravityData.MidData.SpeedSlow | float |  |
| +0x6b0 | ReleaseGravityData.MidData.SpeedFast | float |  |
| +0x6b4 | ReleaseGravityData.MidData.ReleaseGravitySlow | float |  |
| +0x6b8 | ReleaseGravityData.MidData.ReleaseGravityFast | float |  |
| +0x6bc | ReleaseGravityData.MidData.JumpGravitySlow | float |  |
| +0x6c0 | ReleaseGravityData.MidData.JumpGravityFast | float |  |
| +0x6c8 | ReleaseGravityData.HighData | SwingReleaseGravityPoint |  |
| +0x6d0 | ReleaseGravityData.HighData.ExitAngle | float |  |
| +0x6d4 | ReleaseGravityData.HighData.SpeedSlow | float |  |
| +0x6d8 | ReleaseGravityData.HighData.SpeedFast | float |  |
| +0x6dc | ReleaseGravityData.HighData.ReleaseGravitySlow | float |  |
| +0x6e0 | ReleaseGravityData.HighData.ReleaseGravityFast | float |  |
| +0x6e4 | ReleaseGravityData.HighData.JumpGravitySlow | float |  |
| +0x6e8 | ReleaseGravityData.HighData.JumpGravityFast | float |  |
| +0x6f0 | JumpLockoutTime | float | Amount of time after attachment before jumps can be performed |
| +0x6f8 | **SwingAnimParameters** (vtable) | | |
| +0x700 | ForceShortSwing | codef |  |
| +0x708 | **SwingDragItem** (vtable) | | |
| +0x710 | MomentumValue | float |  |
| +0x714 | CoefFull | float |  |
| +0x718 | CoefZero | float |  |
| +0x71c | CoefBack | float |  |
| +0x720 | UpCoefFull | float |  |
| +0x724 | UpCoefZero | float |  |
| +0x728 | UpCoefBack | float |  |
| +0x72c | FallGravity | float |  |
| +0x730 | MaxSpeed | float |  |

## HeroSwingConfig fields used by swing code

| tun offset | Field | Type | Description |
|---|---|---|---|
| +0x128 | ReleaseAngleLowStart | float |  |
| +0x12c | ReleaseAngleLowFinal | float |  |
| +0x130 | ReleaseAngleHighStart | float |  |
| +0x134 | ReleaseAngleHighFinal | float |  |
| +0x138 | JumpFromFallHorzDamp | float |  |
| +0x13c | JumpFromFallHorzMin | float |  |
| +0x140 | SpeedInputMin | float |  |
| +0x144 | SpeedInputMid | float |  |
| +0x148 | SpeedInputMax | float |  |
| +0x14c | SpeedInputMidValue | float |  |
| +0x150 | ZeroInputPivotScaleStart | float | Percent from standard to zero pull-factor applied during zero-input condition |
| +0x154 | ZeroInputPivotScaleTrough | float | Percent from standard to zero pull-factor applied during zero-input condition |
| +0x158 | ZeroInputPivotScaleFinal | float | Percent from standard to zero pull-factor applied during zero-input condition |
| +0xba8 | ExitAngleModData | SwingExitAngleModData |  |
| +0xbb0 | ExitAngleModData.RedirectSpeedSlow | float |  |
| +0xbb4 | ExitAngleModData.RedirectSpeedFast | float |  |
| +0xbb8 | ExitAngleModData.RedirectSpeedBias | float |  |
| +0xbc0 | ExitAngleModData.RedirectZonesSlow | SwingJumpRedirectZone[] |  |
| +0xbd0 | ExitAngleModData.RedirectZonesFast | SwingJumpRedirectZone[] |  |
| +0xbe0 | ExitAngleModData.BankZones | SwingJumpBankZone[] |  |

# Web wings (wingsuit), wind tunnels, slipstreams, updrafts

Status: glide driver ported in `port/abilities/web_wings.cpp` (`msm2::abilities`, header
`port/include/msm2/abilities_web_wings.h`): per-frame update 0x143fbe0 with every step, look-ahead probe
issue 0x146ca60, collider read 0x146d3b0, OnEnter 0x14370c0, OnExit 0x1437f10, CheckTransitions 0x14378d0
with the glide landing 0x143d9d0, and the glide start: TransitionWingsuitGlide 0x1120960 with its input test
0x1138ee0 and deploy velocity 0x1135b90. Test `tests/abilities/web_wings_test.cpp` (`abilities_web_wings`):
whole frames, each step on its own, every probe issue, entry, exit, transition check, input test and glide
start replayed against the recording (recorded answers in `tests/abilities/web_wings_rec.h`); dev wings4 +
wings6: 189,167 checks, 0 mismatches; the glide start needs dev wings7 (hooks added after wings6). Spec:
`re/specs/abilities/web_wings.spec` (copy in `harness/hook/specs/testset/`). Updraft, push, view and wind
volumes and the wingsuit volume are MSM2 content: the port traps when one is found. GTA host: see "Host".

Player text: Web Strike in the air toggles web wings, or hold Swing and tap Web Strike (hold mode).

## Input and entry

HTM slot 141 (+0x468) TransitionWingsuitGlide 0x1120960. Callers: HeroStateJumpLocal CheckTransitions
0x12e8950, HeroStateSwingLocal CheckTransitions 0x1330070, CombatChoreoBaseLocal, WingsuitTunnelLocal
0x1445280, 0x14483f0.

- Input test 0x1138ee0: `kSwing` 0xcd07a28 held and `kWingsuit` 0xa8f5e0e4 pressed (tolerance 0.2 s), or
  `kWingsuit` alone when accessibility setting 0x5a (toggle mode) is on. `+0xb01` must be clear.
- Height gate in 0x1138ee0: min(height above ground, mover `+0x6e0`) > 12 m, or > 24 m when HTM
  `+0x801` bit 6 is set and speed `+0x7ec` > 16. Not while HTM `+0x802` bit 0 is set unless speed > 30.
- 0x1120960 itself: not when HTM `+0x7c4` bit 30, `+0xb1d`, or `+0x7ff` bits 4 set and 8 clear; a
  normalised value ≥ 0.75 (or a forced deploy); flag bits from the caller: 0x4 dive deploy (keeps tracker
  `+0x3f8`), 0x8 no ground probe, 0x10 ignores `+0xae5`, 0x20 anim 0xecdcf64e `Wingsuit_Slipstream_Outro`.
- Requests HeroStateWingsuitGlide (0xb25ffc0), consumes `kRoll` and `kWingsuit`. With setting 0x5a it
  sets `+0xae6 = 1` and `+0xaec = 0.7`.
- Input test details (port `WingsInputTest`): a buffered request (`+0xae0` nonzero with the caller's flag
  2) passes first. Press: with setting 0x5a `kWingsuit` pressed within 0.2 s, else `kSwing` held and
  `kWingsuit` held (a tap in input mode 1). With `+0xb01` only the press and the ability table count. In any
  air state (Actor_FindComponent) the test fails while HTM `+0x802` bit 0 is set and speed `+0x7ec` ≤ 30.
  HeroStateAirDodge (vtable 0x5452698): the height gate min(ground distance mover `+0x444` (1e30 without
  ground, `+0x278`), mover `+0x6e0`) > 12, or > 24 with `+0x801` bit 6 and `+0x7ec` > 16; fails with
  `+0x802` bit 1. Jump/Fall (vtables 0x5446ac8 / 0x5454c48): time in state > 0.1 and air time (vf +0xe0
  0x12dce10: JumpLocal `+0x3a8 > 0 ? min(+0x3a8, +0x3a4) : +0x3a4`) above 1.25 with `+0x801` bit 6, else
  above k·0.35 + 0.4 with k = 0 near a dropoff (0xf0c150(8, 8)), else 1 − LinearStep(mover `+0x6e0`, 2, 8).
  A push volume forces the gates true; an updraft volume skips them. Finally the ability table (0x1048c50
  entries 0x13, 0xe, 6, 4, 7, stride 0x34 at `[[tm+0x658]+0x128]+0xbaa4`) must have none busy (state 0x1e /
  0x25 with flag bit 2).
- Deploy velocity 0x1135b90 (flag 8 clear): horizontal speed from HTM `+0x7a8`, camera direction from HTM
  `+0x740/+0x748`, the stick (HTM `+0x79c`) reflected about the camera when it points back,
  StickTurnDirection 0xf415c0, two angle blends (`sat(angle · 2.29183 − 0.8)`), slerp between the velocity
  direction and the turned one, length max(speed, 0.5), plus the HTM vertical velocity; blend 2 (0 when the
  blend factor is below 1e-4) goes to TransitionData `+0x38`.
- TransitionData: `+4` = 0x44, `+0x23` HTM `+0x7d0` bit 28, `+0x24` anim, `+0x28` velocity, `+0x34` forced
  deploy value, `+0x38` blend, `+0x3c` tracker `+0x3f8` (flag 4), `+0x40/+0x41/+0x42` flag bits 0, 2, 3. On a
  refused start `+0xae0` and `+0xae4` are cleared.

## States

| Class | ClassInfo | notes |
|---|---|---|
| HeroStateWingsuitBase / Local | 0xb25fdc0 / – | common base |
| HeroStateWingsuitGlide | 0xb25ffc0 | processor: OnEnter 0x14368f0, OnExit 0x1436940, phaseA batch 0x1436c20 (WingsuitEngagePerk) |
| HeroStateWingsuitGlideLocal | 0xb2600d0 | driver, all flight logic |
| HeroStateWingsuitStop / Local | 0xb2601c0 / 0xb2602c0 | stall/stop: OnEnter 0x1442f00, phaseA 0x14435b0, CheckTransitions 0x1443030 → Fall |
| HeroStateWingsuitTunnel / Local | 0xb2603c0 / 0xb2604c0 | flight inside a WebTunnel actor: OnEnter 0x1443810, phaseA 0x1444700 / 0x1444d60, CheckTransitions 0x1445280 → Glide or Fall |
| HeroStateSlipstream / Local | 0xb24e750 / 0xb24e850 | riding a slipstream spline, LedgePath-based driver (0x1219370 / 0x12193c0), CheckTransitions 0x1354940 → +0x2a8 |

Glide driver:

| RVA | role |
|---|---|
| 0x14370c0 | OnEnter (2 KB): deploy drag transfer, CameraTargetBlender |
| 0x143fbe0 | phaseA per-frame (2.1 KB), see "Per-frame integrator" below. Also camera leveling 0x143dd00, deploy shake 0x143dec0, glide shake 0x1440c10, audio 0x143f280, WingsuitDiveIntensity 0x1440430. |
| 0x14378d0 | CheckTransitions: +0x7a0, Swing +0x3b8, WingsuitStop +0x470, WebZip +0x3e0, web line +0x260, SwingCorner +0x3c8, AirTrick +0x808, drag +0x490, WallRun +0x5c8, … |
| 0x1437f10 | OnExit (WingsuitTunnelLocal clean-up, `kRoll`) |

Collision look-ahead: `WingsuitCollider::IssueLookAheadTests` 0x146ca60 (async line tests ahead of the
flight path).

## Per-frame integrator 0x143fbe0

`this` is HeroStateWingsuitGlideLocal. `S` = WingsuitSetupConfig at `[this+0x510]`, `H` =
HeroWingsuitConfig at `[this+0x508]` (offsets of both in `data/msm2/configs/core/wallrun_wings.txt`).
Every "Ramp(x, a, b)" below is the engine's LinearStep: `Sat((x−a)/(b−a))`, and when `|b−a| ≤ 1e-4` it is
0 below `a`, 1 above, 0.5 at `a`.

Driver fields used by the flight code (floats unless noted):

| offset | meaning |
|---|---|
| 0x518 / 0x51c / 0x520 | carried velocity (deploy-transfer copy of the velocity; its direction at 0x53c..0x544) |
| 0x524 / 0x52c | velocity x / z at the start of the sub-step |
| 0x530 / 0x534 / 0x538 | velocity |
| 0x548 / 0x54c / 0x550 | velocity direction (renormalised after every force step) |
| 0x560 | turn rate (deg/s) |
| 0x564 | strafe speed |
| 0x56c / 0x570 | pitch rate diving / rising |
| 0x574 | pitch input (stick y after deadzone; < 0 means rising) |
| 0x578 | gravity (set each frame, below) |
| 0x57c / 0x580 | lift / drag force magnitudes of the last sub-step |
| 0x584 | high-altitude factor Sat((y − 400)·0.01) |
| 0x588 | time since deploy (sub-stepped) |
| 0x58c | penalty timer (reset to 0 inside an updraft) |
| 0x590 | time rising (reset when not rising) |
| 0x594 | ground-lift timer |
| 0x598 | glide start offset for TimeInState |
| 0x5c0 / 0x5c4 | dive momentum / its drag adjustment |
| 0x5c8 | aero drag scale |
| 0x5d8 | updraft state (0 none, 1 near, 2 inside; 0x1441a30 switches it and sends audio events) |
| 0x5f0 | time inside an updraft |
| 0x604..0x674 | view basis and angle limits, built by 0x1442590 (yaw limits 0x654/0x658, pitch limits 0x65c/0x660) |
| 0x678..0x6a0 | updraft push: direction 0x678, accel 0x684, target speed 0x688, timers 0x68c/0x690, drag scale 0x694, gravity bump 0x698, bump times 0x69c/0x6a0 (filled by 0x1442b80 from `H.UpdraftData`) |
| 0x700 (byte) | mode; 3 = stall |
| 0x7a4..0x7ac | facing, used when speed ≤ 0.03 |
| 0x7b4..0x7bc | hero position (0x7b8 = height) |
| 0x7dc / 0x7e0 | stick x / y (blended in by 0x1440cd0 with `S.PitchInputData.BlendInTime*`) |
| 0x800 | ground height under the hero |
| 0x830 / 0x831 (bytes) | flags; 0x830 bit 5 = ground lift allowed, bit 6 = deploy shake pending |

Order of one frame (`dt` = frame time):

1. 0x143f7d0: reloads `H` (0x107dd80) and `S` (0x107e260) from the hero context. 0x107e260 returns the
   override at `[ctx+0x48]+0xf90` if set, else the setup of a wingsuit volume containing the hero (0x14533d0:
   actors with component 0xb260fd0, shape kind +0x5f == 2, containment test 0x2df8f30), else the default
   `[ctx+0x48]+0xf70`. testset/web_wings enters such a volume at frame 6852 (S+0xf8 ground lift 1.1 -> 4,
   +0x100 4 -> 10, and 20 more fields). Then the aero drag
   scale 0x5c8 from an aero value `x` (passed in xmm1): `x ≤ AeroValueMid`: `lerp(1, DragScaleMid,
   Ramp(x, AeroValueMin, AeroValueMid))`, else `lerp(DragScaleMid, DragScaleMax, Ramp(x, AeroValueMid,
   AeroValueMax))`. With perk 0xb6b9ef0 it is multiplied by `lerp(1, perk+0x24, k)`, where `k` comes from
   0x824 and the perk's ramp (+0x8, +0xc, +0x10, +0x14).
2. After 0.2 s in state, if flag 0x830 bit 6: deploy camera shake (0x143dec0), clear the bit.
3. 0x143f3b0 (service lookup into `+0x81c`).
4. Gravity: `g = lerp(S.GravityInit, S.GravityFull, Ramp(TimeInState − 0x598, 0, S.GravityFullTime))`;
   in stall mode (0x700 == 3 and 0x7f8 < 0x778) `g = S.GravityStall`; when 0x34c9f50(0x34c8e20()) is true, `g −= 20·a`
   with `a = Sat((y − 400)·0.01)` stored at 0x584. 0x34c9f50 is true when the current entry of the table
   `[sys+0x10]+0x68` (0x38-byte entries, index `[0x345d160()+0x6278]`) has kind (+0xc) 4 or 5; it returned 1 on
   every recorded glide frame (wings7, testset/web_wings, testset/peter_zip_wings), so the GTA host answers true.
5. Pre-steps: collider update 0x146d3b0 (`this+0x140`, line-test results), input 0x1440cd0 (stick
   blend-in, barrel-roll trigger), updraft push setup 0x1442b80, impact response 0x143a340 (velocity
   against `H.ImpactResponseData` after collider hits), view basis 0x1442590.
6. Copy velocity to the carried velocity (0x518 = 0x530, 0x53c = 0x548); count down 0x780 (on reaching 0
   calls 0x113a530 on the TM) and 0x82c.
7. Four sub-steps with `h = 0.25·dt`. Each sub-step: 0x524/0x52c = velocity x/z, 0x588 += h,
   0x58c += h, then
   dive boost 0x143a690 → deploy drag 0x1439110 → aero 0x14395e0 → updraft 0x143b1f0 → steering 0x1441c70
   → pitch 0x143a9e0.
8. Post-steps (full `dt`): look-ahead avoidance 0x14387d0 (writes 0x5a4..0x5bc from the collider's line
   tests), body pose springs and animation parameters 0x143ed00 (0x718..0x740), strafe 0x1442920, animation
   0x143e620 (barrel roll: `S.BarrelRollData.SpeedStart/FullTime`, stall and slipstream clips), wind
   0x143c3a0 (HeroWindManager, 0x6ac..0x6ec), slipstream sampling 0x14414f0 (0x102c870), swing-exit
   prediction 0x1441160 (HeroSwingConfig), 0x1440a10, dive intensity 0x1440430, dive momentum 0x143f9c0,
   then two animation variables (0x652cd104, 0xd28c9b42) from the pose springs and the camera heading
   (0x810/0x814, MoveTowards).

### Sub-steps

**Dive boost 0x143a690.** Values `S.InitBoostData` (Accel, Duration, SpeedCap); with
WingsuitDiveBoostPerk (0xb6b9ef0) each is lerped toward the perk's own values (perk data +0x18/+0x1c/+0x20)
by a factor from 0x824. While `0x588 ≤ Duration`: `dv = min((0x59c·0.75 + 0.25)·Accel·h,
max(SpeedCap − |v|, 0))` along the velocity direction (along the facing 0x7a4 if `|v| ≤ 0.03`), added
to the velocity, the carried velocity and 0x524/0x528/0x52c.

**Deploy drag 0x1439110.** `c = lerp(H.DeployDragData.CoefSlow, CoefFast, Ramp(|vy|, CoefSpeedSlow,
CoefSpeedFast))`, `f = 1 − Bias(Ramp(0x588, TimeMin, TimeMax), TimeBias)` (bias 0x506fc8f). Vertical drag
`−0.5·c·f·vy²` on vy and on the carried vy when they are negative; then 0x1439410 moves the loss into
horizontal speed with `TransferPercent = lerp(Slow, Fast, Ramp(|vy|, TransferSpeedSlow, TransferSpeedFast))`
(carried velocity) and with the unclamped ramp (velocity), using gravity 0x578. Velocity direction
renormalised.

**Aero 0x14395e0** (the main lift/drag model):
1. `vy += g·h`; updraft push: along 0x678, add `min(max(0x688 − proj, 0), 0x684·h)`; in the first
   0x6a0 s of an updraft `vy −= (1 − Ramp(0x690 − 0x68c, 0x69c, 0x6a0))·0x698·h`.
2. Lift direction = velocity direction crossed with its horizontal side (0x784 if `|dir.y| > 0.998`),
   reduced by `0.15·Sat((dir.y − 0.3)·1.6667)` when climbing and faded in with the updraft timers.
3. `tb = Ramp(0x588, S.CoefBaseTimeMin, Max)²`, `tz = Ramp(horizontal speed, S.CoefZeroSpeedSlow, Fast)`;
   `liftZero = lerp(lerp(LiftCoefZeroStartSlow, FinalSlow, tb), lerp(StartFast, FinalFast, tb), tz)`, same
   for `dragZero` with DragCoefZero*.
4. Pitch `p = NegElevation(dir)` in degrees; a cosine blend with `S.RiseDownAngle` gives the rise amount.
   Rising: drag from `DragCoefRiseTimeMin/Mid/Max` and `DragCoefRiseMid/Max` over 0x590; diving:
   `(DragCoefDiveMax − dragZero)·dive`. When `0x574 < −1e-4` the lift comes from the LiftCoefRamp
   table over 0x590 and `LiftCoefRiseDown`.
5. `drag += Ramp(speed, DragCoefSpeedMin, Max)·DragCoefSpeedTweak·(1 − dive)`, floored at 0.
6. Perks: `liftF = H.PerkData.LiftData.LiftFactor[perk]` if `S.PerkOptionData.ApplyLiftPerk`
   (WingsuitLiftPerk 0xb6ba1f0), `dragF = H.PerkData.DragData.DragFactor[perk]` if ApplyDragPerk
   (WingsuitDragPerk 0xb6b9ff0), else 1.
7. Penalty: `tp = Ramp(0x58c, S.CoefPenaltyTimeMin, Max)`, `m = 1 − 0x5c0`;
   `lift = lift·liftF + (tp·LiftCoefPenaltyMax/liftF)·m`,
   `drag = max((tp·DragCoefPenaltyMax/dragF)·m + dragF·drag·0x5c8·0x694 − 0x5c4, 0)`.
8. Ground lift (not rising more than 0.1 and 0x830 bit 5): `k = 1 − Ramp(y − ground, GroundLiftHeightMin,
   Max)`; 0x594 accumulates `k·h`; `lift += (1 − Ramp(0x594, GroundLiftBonusTimeMin, Max))·GroundLiftBonusFull
   ·Sat(2·0x59c)·k`. Stall mode with 0x7f8 < 0x778: lift = 0.
9. Before 0x598 s in state both coefficients ×0.1. Forces `L = v²·lift·0.005` (0x57c),
   `D = v²·drag·0.005` (0x580). Horizontal: `a = L·liftDir − D·dir`; if it opposes the horizontal velocity
   the horizontal speed is reduced by `|a|·h` but not below min(speed, 0.01), else integrated.
   `vy += (L·liftDir.y − D·dir.y)·h`. Direction renormalised.

**Updraft 0x143b1f0.** Looks up a WingsuitUpdraftVolume near the hero (0x1024da0 at 0x7b4, radius from the
updraft tuning +0x54 plus 1). Without one: clears tracker `+0x771` bit 3, 0x1441a30(state 0), clears
0x830 bit 0 and 0x5f0, returns. Inside one it raises vy toward the volume's lift profile (volume data
+0x24..+0x3c: lift min/max over height and over 0x5f0, accel), sets 0x5f0, 0x5f8..0x600, zeroes 0x58c.

**Steering 0x1441c70.** Steer perk (0xb6ba2f0, `S.PerkOptionData.ApplySteerPerk`) scales the turn speeds.
Target turn rate from stick x: `TurnSpeedMid` up to `TurnMidStickT`, then toward `TurnSpeedMax`;
accelerations `TurnAccelMin/Mid/Max`; deceleration `TurnDecel` (same direction), `CounterDecel`
(reversing), `ZeroDecel` (no stick). The barrel roll scales it by
`lerp(S.BarrelRollData.TurnScaleMax, 1, Ramp(0x774, TurnScaleHoldTime, TurnScaleRampTime))`. Yaw is
limited by 0x654/0x658 relative to the view basis. 0x560 moves toward the target (MoveTowards / ProfileStep);
the velocity is rotated about +Y by `0x560·h` degrees.

**Pitch 0x143a9e0.** `0x574 = stick y` after `S.PitchInputData.InputDeadzone`; 0x590 accumulates while
rising. Rising (stick back) uses `RiseInputData` (PitchMin/Max/Bias, SpeedMin/Max, AccelMin/Max,
StickMidInput/StickMidRemap) to move 0x570; diving uses `DiveInputData` for 0x56c. Pitch limits 0x65c/0x660
and ±85°. The velocity is rotated about its side axis (0x784 when `|dir.y| > 0.995`).

**Dive momentum 0x143f9c0** (post-step): `t = Ramp(|v|, S.DiveMomentumData.SpeedMin, SpeedMax)·
Ramp(pitch°, PitchMin, PitchMax)`; 0x5c0 moves toward 1 at `t/BuildSpeed` (toward 0 at DecaySpeed when
`t < 1e-4`); `0x5c4 = 0x5c0·DragAdjustMax`.

**Strafe 0x1442920** (post-step): 0x564 from stick x with `S.StrafeInputData` (TimeToMax, TimeToZero,
SpeedMin/Max over InSpeedMin/Max, InputDeadzone) and the offset 0x568, scaled by
`Ramp(horizontal speed, InSpeedMin, InSpeedMax)`; both are read by 0x14414f0, and are zero without stick
input.

## Look-ahead probes

The glide batch job 0x1438200 (registered by a static initialiser, not called from the state update) runs
`WingsuitCollider::IssueLookAheadTests` 0x146ca60 on the collider at driver +0x140 (+0x78 points back to
the driver). Origin = actor position + (0, 1, 0) (+0x3b8), length +0x3c4 (40 from OnEnter's 0x146ca40).
A 3×7 fan of sphere sweeps (Coll_IssueSweep 0x2c00900): start direction = velocity direction yawed by
0.279253 rad about +Y and pitched by −0.174533 rad about the horizontal side; columns step −0.0930842 rad
yaw, rows +0.174533 rad pitch; radius 0.65 for the middle column, else 0.2. Handles at +0x00 + k·4, end
points +0xd4 + k·12, distances +0x80 + k·4 (= length), normals +0x1d0 + k·12 (zeroed). Then 4 right and 4
left side sweeps (radius 0.2) from `o + 2k·dir` (k = 1..4) to ± length along the side, handles +0x54 /
+0x64. The next frame's update reads them (0x146d3b0 → 0x146d050): Coll_GetResult 0x2beea10 always
writes the invalid handle 0xffff back; on a hit the horizontal distance to +0x7b4 (max-component
prescaled), the hit position (0x2bf1a40) and the second result vector (0x2bf1960) go into the slots; the
side slots are first reset to (length, zero, zero) at +0x2cc/+0x2dc, +0x2ec/+0x31c, +0x34c/+0x37c.

## Entry, exit, transitions

- OnEnter 0x14370c0: State::OnEnter bits, velocity from TransitionData +0x28 into 0x518 and 0x530,
  actor matrix into 0x784, view basis 0x1442590, game setting 0x5b into 0x59c, direction, ~80 field
  resets, entry anim (TransitionData +0x24 or 0xe959fe1e, 0x8cf29450 when re-entering, or keeps the graph
  and reads four anim params), collider init, config reload with aero, pose step with dt 0, swing carry
  `0x5c0 = max(max(swing +0x338, +0x334) − 2, 0) / max(rate, 1)` (then the swing is ended), deploy camera
  shake unless fast entry (TransitionData +0x41, or vertical speed below −15 / −40 for swing mode 2 /
  other) which sets 0x830 bit 6 and 0x81c = 0.35.
- OnExit 0x1437f10: stops the glide shake (0x818), runs the camera effect timer with dt 100, hands 0x828
  and 0x831 bit 5 to the swing component, consumes button 0x5f911068 unless 0x831 bit 4, posts the
  intensity stop events (0x9c5ea59f, 0xed583225) and 0xfe23525a (0x831 bit 6). The updraft phase change
  0x1441a30 is a no-op while 0x5d8 is 0.
- State OnEnter vf11 0x14368f0 (HeroStateWingsuitGlide) = HeroStateWingsuitBase vf11 0x1436430 (State::OnEnter
  0x3673ab0, HeroMacroState |= 0x10000000, mover +0x77c |= 0xa0 via 0x119e1c0, the driver's OnEnter through vf20
  unless TransitionData +0x23), then 0xf33320(tracker, 1, 0.3): the wings mesh shows 0.3 s after the deploy. The
  mover bits keep MoverStandard vf22's own fall (+0x61c -10 m/s^2 to +0x620 -60 m/s) off: every recorded glide frame
  has +0x77c 0x80a0 and vyLimit 0 (testset web_wings, ct_update mover dump, 763 frames).
- State OnExit vf13 0x1436940 = 0x1436490 (State::OnExit 0x3674a80, macro &= ~0x10000000, mover +0x77c &= ~0xa0 via
  0x119e210, an effect 0x2a3eea0 hash 0x9e4ff0a unless the next state IsA HeroStateWingsuitBase 0xb25fdc0), then the
  wings hide delay by the next state's class: IsA HeroStateJump 0.25, HeroStateCombatChoreoBase 0.01, else 0; into
  HeroStateWebZip 0.25 when its td +0x93 is 4 (the zip button held) and 0xf2d4a0(tracker, 0x1436ff0, 1); unless the
  next is a HeroStateWingsuitBase, 0xf33320(tracker, 0, delay); delay below 1e-4: tracker +0x308 = 0.1 (0xf33560).
  0x1436ff0 (next state change): into HeroStateSwingJump registers 0x1436f70 and hides 0.25 s later, else at once;
  0x1436f70: 0.25 s into HeroStateWingsuitGlide, else at once. Ported: WingsStateEnter / WingsStateExit /
  WingsZipHide / WingsSwingJumpHide (web_wings.cpp), tracker WingsMeshRequest (0xf33320) and SetTimer308.
- The wings mesh (0xf33370 on tracker +0x76e bit 2): with .data 0x99c9701 and 0x99c9702 both 1 (shipped),
  HeroWingsuitManager 0xb224720 shows (0x1162e80, spawning the actor HeroWingsuit,
  characters/hero/hero_spiderman_webwings/hero_spiderman_webwings.actor, look by the suit's WingsuitLook) or hides
  (0x1162e40) it; with 0x99c9702 0, SkinManager's models get the mesh part "wings" (crc32 0xb295ab42) set (0x2b1e4b0).
  hero_spiderman_webwings.model: 3 meshes, materials hero_spiderman_webwings_advanced (Peter, 528 triangles, 338
  vertices), _symbiote (same geometry), hero_spiderman_miles_webwings (316 triangles); positions int16 x +0x18
  without the record's +0x30 offset (the inverse binds place it), UVs half2 at vertex +0xc.
- CheckTransitions 0x14378d0 tries, in order: +0x7a0; Swing +0x3b8 (0x828 = 0.8 before 0.75 s in state,
  else 0.5) and WingsuitStop +0x470 when 0x831 bit 0; push volume 0x143d5e0; WebZip +0x3e0 (0x831 |= 0x20)
  and web line +0x260; SwingCorner +0x3c8 (0x831 |= 0x10); AirTrick +0x808 (after 0x820 s in phase, 0.05 s
  in state, mover speed ≥ 4, not diving steeply); Jump +0xe0 unless held; drag +0x490; ledge +0x2b0;
  WallRun +0x5c8; swim +0x700; pickup +0x758; yank +0x270; +0x668; +0x130; +0x128; +0x668; the landing
  0x143d9d0 (JumpLandIdle 0xb250bc0 or JumpLand 0xb246af0 from the swing tracker's landing prediction with
  t = 0x5c0·5); finally TransitionFall +0xb0 (anim 0x55e71c34 below mover speed 8, else 0x26a5e4cc) unless
  the glide is still young (0x554 below 0.25 s, 1e-4 in assist mode) and neither 0x831 bit 1 nor tm
  +0x7c4 bit 30 forces it.

## Config

- `configs/hero/hero_wingsuitconfig.config` (HeroWingsuitConfig): DefaultWingsuitActor
  `characters/hero/hero_spiderman_webwings/hero_spiderman_webwings.actor`, DeployDragData (TimeMax 1.5,
  TransferPercentFast 0.55 / Slow 0.66, TransferSpeedFast 50 / Slow 25), DamageData, PerkData
  (DragData.DragFactor [1.15, 1.0], LiftData.LiftFactor [0.85, 1.0]), UpdraftData (ApplyDuration 0.8,
  GravityBump 27, GravityTimeMin 0.35 / Max 1.25, LiftAccel 125, LiftSpeedMax 40), and the setup refs.
- `configs/hero/hero_wingsuitsetupstandard.config` (WingsuitSetupConfig): AeroDragData, BarrelRollData,
  glide/dive/steer tables (~150 values). Other setups: `_openwater`, `_sandman_*` (story).
- `configs/hero/hero_wingsuitslipstreamsetup_*.config` (WingsuitSlipstreamSetupConfig): standard, emf,
  highway, superstrong, talonchase.
- All values in `data/msm2/configs/core/wallrun_wings.txt`.
- HeroTraversalConfig `ActionRewardData.WingsuitData` (cooldown reduction 2–5).

## Wind tunnels and what they depend on

"Wind tunnels" in MSM2 are three separate placed-content systems, none of which exists in GTA:

1. **Slipstreams** (`WingsuitSlipstream` actors, `WingsuitSlipstreamGenerator` with SpawnPath 0x1028db0,
   ring handles 0x1026ed0, ping spline 0x1027340, ambient sound 0x1024070): authored splines through
   the city with rings. The glide samples them (0x14414f0 → 0x102c870) and can enter HeroStateSlipstream
   (HTM slot 145 +0x488 0x1120f70). Tuning per slipstream from WingsuitSlipstreamSetupConfig.
2. **Updrafts** (`WingsuitUpdraftVolume`): volumes that apply HeroWingsuitConfig.UpdraftData lift.
3. **Wind** (`HeroWindManager` component 0xb224620, `WindGenerator` / `WindReceiver`): directional wind
   fields from placed generators.
   Also `WebTunnel` actors (HeroStateWebTunnel / WingsuitTunnel, HTM slot 138 +0x450) for authored tunnels.

Web wings themselves (glide, dive, steer, stall) need none of these.

What MSM2 places, from `levels\i20_city\openarea\open_world\i30_slipstreams.zone` (instance section 0x06ABCAB2):

- 36 slipstream splines (record type 4). Each record is the LedgePath curve object (`volumes/MSM2_LEDGEPATHS.md`:
  magic 0x04000010 at +0x5c, offset table at +0x9c, points at +0xb4), curve type 0 (cubic), arc-length table
  resampled to 33 entries. 31.4 km in total, 53-1625 m each (median 0.88 km), 3-14 control points, control
  points at world height y 2-85 m (median 35 m), height change along one
  spline median 15 m, arc length within 1.2% of the polyline.
- 120 `fx_windstreamholder` props (the ring markers), 74 `gbl_antenna_slingshot_01_anim` and 37
  `gbl_antenna_platform` props.
- 172 box records (type 2). Not decoded; matrix scales median 4 x 15 x 4, largest 828 x 400 x 663.

## What to do about wind tunnels in Los Santos (GOAL "Full traversal set")

- Web wings first ship without any of it: glide, dive, steer and stall are complete without wind content, and the
  host answers what MSM2 answers outside it (no updraft, no wind, the slipstream sample returns its input).
- Slipstreams: generate them for Los Santos after the core rows are accepted, the same way the ledge paths are
  generated. Placement follows MSM2's numbers above: long open corridors (the Downtown and Vinewood avenues
  between high-rises, the LS River channel, the freeways for the `highway` setup), 0.5-1.6 km, at 10-60 m
  (MSM2's 10th-90th percentile), below the roofs on both sides. They are LedgePath curves, so the `.tslp` encoder
  (`volumes/lpformat.py`) and the ported curve queries (`port/ledge/curve.cpp`) carry them. What is left is
  HeroStateSlipstream, the glide's slipstream sampling 0x14414f0 / 0x102c870 and the generator (42 functions,
  17 KB). The holder rings are visuals only.
- Updrafts, wind generators and WebTunnels: skipped. MSM2 places them as level design (the box volumes above,
  Sandman's web tunnel configs), and nothing in Los Santos' geometry says where they would go.

## What Los Santos must provide

- Plain gliding: nothing beyond ground height (0x800) and look-ahead collision (async line tests against
  the world). With no updraft volume, 0x143b1f0 takes its early-out branch and 0x1442b80 leaves the push
  fields at zero; wind (0x143c3a0) and slipstreams (0x14414f0) likewise find nothing.

## Host

`gta/plugin/src/msm2host/wings.{h,cpp}` (`HostWings`, native-free, built into the plugin and testable on
Linux). Frame order measured in dev wings6 (874 glide frames):

- start frame: the air or swing CheckTransitions calls TransitionWingsuitGlide → `start()` (0x1120960 +
  OnEnter 0x14370c0 in the same frame) → `update()` → the host applies the displacement → `issue()`.
- glide frame: `check()` (CheckTransitions, OnExit inside when it leaves) → `update()` → move → `issue()`.
- The look-ahead sweeps are issued after the move, from the moved actor position (862 of 874 issue
  transforms differ from the update's).

Host answers: configs, clip data, anim params and settings from `data/gta/tuning/wings.twt`
(`gta/plugin/tools/wings_tuning.py`, format TSWNG004, snapshot of dev wings7 + wings6 and a session since deleted
(clip 0x78502754), plus 0xe959fe1e's vars-0x3f1998ab variant from testset.1002-1015/web_wings; AnimGraph_Request
0x28c7080 picks a variant per request, so a new take can need a new one); perks and their data from
the host's selected perk set (`msm2host/perks.h`); updraft, push and view
volumes, wind and the high-altitude zone are absent; the slipstream sample 0x102c870 returns its input (it
did on all 2622 calls in wings6); the TM writes 0x113a530, 0x113a610, 0x113a520 go to the shared HTM; the
enter time sits at driver `+0xe0` as in MSM2's State base; the ability table is idle; game setting 0x5a comes
from the snapshot (1 in the Peter save: every recorded start leaves HTM `+0xae6` = 1 and `+0xaec` = 0.7, and
the pad deploys with Y alone, RT released, about 4 frames after the press: `kWingsuit` 0xa8f5e0e4 is Y, `kRoll`
0x5f911068 is B, `kFallDive` 0xce39bb4c is LS).
STAND-INs: audio, render parameters, rewards, events, dodge. The camera calls are MSM2's on the host camera:
the deploy leveling (0x105fce0, 0x1061950), the deploy shake 0x143dec0 (`WingsDeployShake`: HeroCameraConfig
ShakeWingsuitDeploy, amplitude from the carried vertical speed, -40..-20 m/s x0.8 at OnEnter, -30..-10 m/s with the
fast-entry leveling), the looping ShakeWingsuitGlide (amplitude and time rate Sat((t - 0.3) / 0.7), stopped with a
0.5 s fade at OnExit), the heading 0x143f4b0 into cm +0x14c / +0x158 and SwingCam +0x220 / +0x22c (both cleared at
OnExit, 0xf73920) and the fast entry's CameraTargetBlender hold 0x33341a0(0.35) with its release 0x143f3b0
(0x33336a0, then 0x3333fe0(0, 0.25)). Sweeps resolve at issue time through `World::sweep`. The rest comes from the host through `WingsHost` (input, anim graph
phase, air state, dropoff hunter, swing tracker carry, landing prediction, exit states).

Measured in dev wings7 (5 glides):

- The driver is allocated per glide (4 different addresses over 5 glides). What OnEnter does not write is the
  allocation's old content, not state from the previous glide.
- 0x143d2a0 requests a clip through AnimGraph_Request 0x28c7080 and reads the clip entity the graph resolves.
  A requested hash can resolve to different variants: 0xe959fe1e has two, with WingsuitEnableAnimVars
  (+0x714, +0x718) = (0.5333, 1.25) or (0.7333, 1.6) and exit phases 0.667666 / 0.667653. Same pad, same
  request: wings6 picked A,A,A,B,A and wings7 B,B,B,A,B. The pick is the graph's (not the glide's input).
  Clips without vars leave +0x718 unwritten.
- The update's dt is the frame dt 0xc10e6e8 (clock +0x8); CheckTransitions' hold timer `+0x554` adds the input
  dt 0xc10e700 (clock +0x20). They differ in wings7.
- Byte 0x99e838c (OnEnter's ForceEnterAnim) is 1 in `.data` and in every recording.
- Driver `+0x28` and `+0x34` are engine handles that change between glide calls, outside the glide's
  functions.
- OnEnter's data `+0x00..+0x23` is an engine header (tag 0x721b476d, per-transition ids, id byte `+0x21`, which
  lands in driver `+0xe9` and `+0x100`); from `+0x24` it is the glide request.
- 4 of the 5 glides end in WallGrasp (HTM vf205 0x112c300, HeroStateWallGrasp; 1) or WallRun (+0x5c8; 3).
- HTM `+0xae6` (set by the glide start) is cleared by the HTM input update 0x113d250 when `+0xaec` runs out;
  0x1139290 (the check's TmCanDodge) reads it.

Offline check `tests/abilities/wings_host_test.cpp` (`abilities_wings_host`): one HostWings chained over
each session, every recorded glide start, check, update and issue in order. Each enter() starts from the
recorded pre-OnEnter driver (`HostWings::setDriver`). The WingsHost side (input, anim graph phase and clip
variant, air state, dropoff hunter, swing tracker, exit states), the HTM after each input update 0x113d250
(`abilities_tm_input` verifies that update) and the live HTM regions come from the recording; the TM bytes the
glide writes (`+0xae0`, `+0xae4`, `+0xae6`, `+0xaec`, `+0xb1d`) are compared with the next input update's
starting TM. Each sweep is checked against the game's and answered with the hit the game's collider read for it
the next frame; the driver is compared after each call with pointer and handle words masked. Exits to HTM
slots the host declines (states it does not have) are counted. dev wings7: 869 starts, 5 entered, 816 updates,
812 checks, 84,206 checks, 0 mismatches; 1 WallGrasp and 3 WallRun exits.

In the ported host (`ported.cpp`, b394ab4) `Ported` is the `WingsHost`: the air CheckTransitions slot
(`AirHooks::wingsuitGlide`, `AirDriver::Result::Glide`) and the swing slot `WingsuitGlide(flags)` call
`start()`; the swing's OnExits run before `enter()`, the air OnExit is not ported (TM state change only). A
glide exit to the swing goes through `AirDriver::transitionSwing` (TransitionSwing(0)) with the swing OnEnter
after the glide's OnExit; WebZip through `zipStart(flags, 0)`; Fall through `AirDriver::enterFall` with the
glide's FallRequest; land/land idle hand back to GTA. Input: `kWingsuit` Y, `kRoll` B (press time, consume),
`kSwing` held = RT > 0.12, `kFallDive` = LS held, move axes through `msm2::input::MoveStick` and `Track`
(Input_Axis window average). Host STAND-INs: HTM input update 0x113d250 (the host writes `+0x740` camera
direction, `+0x760` stick direction, `+0x79c` stick or camera, `+0x7a8` velocity, `+0x7d4` stick magnitude);
the air component's vf+0xe0 0x12dce10 reads the processor's landing prediction (`+0x3a4` time to land,
`+0x3a8` second time, from 0x1455380 in batch A 0x12df410), answered as the ballistic time to the probed
ground; glide mover `+0x444`/`+0x6e0` = probed height, `+0x716` = 0 within 0.3 m of the ground else 2, no
contact; no glide anim graph (phase 0, nothing pending, clip variant 0); swing carry 0 (tracker not ported).

## Porting order

1. Integrator 0x143fbe0 with the sub-steps above: gravity, dive boost, deploy drag, aero, steering,
   pitch, dive momentum, strafe. Pure math on the driver fields and the two configs; difftest each by
   hooking it with pre/post dumps of `this+0x500 0x340` and the two configs.
2. Updraft early-out, wind and slipstream no-ops (no content in LS).
3. Look-ahead avoidance 0x14387d0 and impact response 0x143a340 against the GTA line tests.
4. Pose and animation parameters 0x143ed00 / 0x143e620 (feed the retargeted animation).
- Slipstreams / updrafts / wind: have to be authored for Los Santos (spline paths along avenues, updraft
  volumes over rooftops) in the MSM2 formats, or dropped. Recommended: port plain web wings first, leave
  the three wind systems out.

## Port size

`ability HeroStateWingsuitBase HeroStateWingsuitGlide HeroStateWingsuitStop 1120960 1120c40`: 190
functions, 87 KB. Slipstream + wingsuit tunnel on top: 42 functions, 17 KB (not counting the placed
actor classes).

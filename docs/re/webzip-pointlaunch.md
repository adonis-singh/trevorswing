# Web-zip and point launch (zip to a point, then launch)

Binary: `Spider-Man2.exe` v1.131.0.0, image base 0x140000000. All addresses are RVAs. Conventions
follow `docs/re/hooks-for-recorder.md`: MSVC x64 (`rcx` = this, float args in `xmm0`-`xmm3` by
position), Y is up, a component's position is `[[comp+0x10]]+0x30`.

Confidence: **high** = read in disassembly; **medium** = read in Ghidra decompilation, not
cross-checked instruction by instruction; **low** = guess from context.

Helpers used below:

| RVA | Name | Definition | Conf |
|---|---|---|---|
| 0x424bc0 | LinearStep(x, a, b) | `clamp((x-a)/(b-a), 0, 1)`; when `|b-a| <= 1e-4`: 0 if x < a, 1 if x > a, 0.5 if x == a | high |
| 0x3126910 | atan2f(y, x) | | high |
| 0x4c15d0 | PitchOf(v) | `-atan2(v.y, |v.xz|)` in radians (positive when v points down) | high |
| 0x38a3d0 | Normalize(v) | used on XZ vectors | high |
| 0x311d2f0 | BasisFromDir(dir, up) | 3x3 basis: row0 side, row1 up, row2 forward | medium |
| 0x31235c0 / 0x31297d0 | AxisAngleRotation / TransformVec | rotation about an axis; apply to a vector | medium |
| 0x3673d20(state, 0) / 0x3673d70 | TimeInPhase / TimeInState | seconds | medium |
| 0x119e880(state, Vec3* disp, Vec3* facing, flag) | Move | calls `0x35145b0(MoverStandard, disp, facing, flag, 0)` | high |
| 0x119fac0(driver, ClassInfo*, data) | RequestTransition | | high |
| 0x506fc8f / 0x506fc95 / 0x506fc9b / 0x506fca1 | powf / sinf / cosf / expf | import thunks | high |

Config access: the local driver's pointer cache is at `this+0x128`; `cache+0x80` is the hero config
accessor, whose `+0x48` is the config holder (`HeroConfigManager`, ClassInfo 0xb220220). The getters
in 0x107c000-0x107e300 read resolved config pointers out of the holder:

| RVA | Returns | Conf |
|---|---|---|
| 0x107dec0 | HeroPointLaunchConfig: `holder+0x60` override, else `(holder+0x40 or default holder+0x2af0) + 0x1f0` = `HeroTraversalConfig.PointLaunchConfig` | high |
| 0x107e070 | HeroTraversalConfig: `holder+0x40`, else `holder+0x2af0` | high |
| 0x107df40 | SharedHeroConfig: `holder+0`, else `holder+0x1460` | high |
| 0x107c920(cfg, indoor) / 0x107d6a0 / 0x107ddf0 | a PointLaunchExitDataSet (normal / `+0x3a9&1` case / `+0x3a5&8` case) | medium |
| 0x107d340 / 0x107d390 / 0x107d3e0 / 0x107d430 | a WebZipSetupConfig (the four HeroTraversalConfig refs Indoor/Outdoor/Ground/Combat at +0x430/+0x448/+0x460/+0x478; 0x107d430 reads `holder+0x1098`, falling back to `holder+0x1018`). Which getter maps to which ref is not resolved. | medium |

## 1. Point launch (Hero::HeroStateZipToPointLaunch)

Two objects, as with every hero state:

| Object | Vtable | ClassInfo | Size |
|---|---|---|---|
| processor `HeroStateZipToPointLaunch` | 0x5464540 | 0xb255bb0 | 0x540 |
| local driver `HeroStateZipToPointLaunchLocal` | 0x5464838 | 0xb255cb0 | 0x3b0 |

The processor runs the zip flight (anim phases, motion toward the target). The driver owns the
launch: it tracks the stick-chosen exit direction and, in CheckTransitions, computes the launch
velocity and transitions to `HeroStateJump` (ClassInfo 0xb245e90).

### 1.1 Driver functions

**OnEnter 0x13a5300** `(this, TransitionData* td)` (medium)
- copies td flags `td+0x81..0x85` into the driver; `td+0x38` (a provided exit direction) nonzero
  sets `+0x3aa` bit 0.
- `+0x2e8 = td+0x50`; `+0x1d4` = target handle from `td+0x24`; `+0x25c = td+0x48`; `+0x334 = td+0x5c`.
- `+0x338` = hero position at entry.
- zeroes `+0x30c..+0x323` (exit directions); `+0x324 = 1.0` (stick magnitude); `+0x388 = 1e30`
  (jump-press timer, 1e30 = not pressed).
- `+0x394 = HeroPointLaunchConfig.MaxExitAngle (+0xc0)`, replaced by the CustomPointLaunch
  component's value (ClassInfo 0xb1f88f0, read via 0xf98180) when that is >= 0.
- `+0x32c = HeroMoverManager vf26(0.2, 1, 0)` (a speed sample).
- `+0x2f4..+0x2fc` = entry velocity from `0x1136cd0(HeroTransitionManager)`.

**Batch A 0x13a8ac0** calls **UpdateMotion 0x13ab400** `(this, float dt)` (medium; disassembly saved
in `data/re/scratch/13ab400.asm`):
- calls processor vf22 (`+0xb0`) which fills a struct: `+0x20` provided exit direction, `+0x30`
  target point.
- `+0x390` = XZ distance hero to target.
- `+0x300` = normalized 3D direction hero to target (set once, on the first frame).
- `+0x30c` = base exit direction = normalized XZ direction to the target. It is refreshed while it
  is zero or the distance is > 3.0. When processor `+0x454` is set or `+0x3aa&1`, it is the
  struct's `+0x20` direction instead.
- If not in the launch window (`0x13a0000(proc, 0)` false) or `+0x3a7&0x40`: `+0x318 = +0x30c`.
- Otherwise `0x144e060` gives the stick direction in camera space and its magnitude in `+0x324`
  (dead zone 0.02). If `+0x324 > 0.05`:
  - `angle = |atan2(dot(in, row0), dot(in, row2))|` in degrees, basis from `0x311d2f0(+0x30c, up)`;
  - `angle < MaxExitAngle` (`+0x394`): `+0x318` = stick direction;
  - `angle >= 120`: `+0x324 = -+0x324` (back exit; the launch uses ExitDataBack);
  - otherwise: `+0x318` = `+0x30c` rotated about up by `±MaxExitAngle * 0.0174533` (sign of the
    stick angle), i.e. clamped to the cone.
- `0x13a0630(proc, &+0x318)` stores the chosen direction in processor `+0x464` (world) and `+0x470`
  (target-local, through the 3x3 at `+0x1b4`); then `0x13ab030` UpdateExitProbe.
- `+0x388`: set to 0 when button hash 0xd69724b0 (jump) is pressed within a 0.1 s window
  (`0x1056720`), then accumulates dt. This is the boost timing input.
- `+0x37c`: a camera request through HeroCameraManager vf24 (`+0xc0`) with the asset at
  `SharedHeroConfig+0x107c` (= `CameraConfig(+0xe28).ShakePointLaunchFlight(+0x248)` asset id at
  ref+0xc); released with `0x1062330(cam, id, 0.25)`.
- `+0x330` accumulates time while hero speed < 0.1; `+0x398` accumulates dt.
- ends with `0x113a470(transitionManager, min(timeInState, [0x9e7ab4]))` and `0x13aae70`.

**Batch B 0x13a8b30** (medium): builds `IssueDodgeClearTest` (a sphere request, radius 0.95 =
0x3f733333, at hero position + (0, 1, 0), handle at `+0x1c4`, via 0x2c00680), calls **Update
0x13aa320** (Ghidra failed on it; not analyzed), then 0x13abe50. When global byte 0x9e8328 is set
it also writes a depth of field request: `cache+0x300` is DepthOfFieldProcessorGame (vtable 0x5396338), slot 7
= {masks 0xf, 0xf; range = max(dist + 12, 16), 0, 1.2, 0} through 0x3392de0 (set, then vf+0x50 blend -1.0) on
the first batch and 0x3393130 (rewrite the four floats, mark dirty) after; OnExit ends it with vf+0x58(7, -1.0).

**CheckTransitions 0x13a5ae0** `(this) -> bool` (high; disassembly 0x13a64f2-0x13a6b9a, saved in
`data/re/scratch/13a5ae0.asm`). Launch velocity:

1. Exit set `S`: `0x107ddf0` if `+0x3a5&8`; else `0x107d6a0` if `+0x3a9&1`; else
   `0x107c920(cfg, indoor)`.
2. Momentum bumps: `m = 0x140f2f7b0(HeroTraversalTracker)`. Find the two `S.MomentumData`
   entries (0x30 bytes each, via `0x1fb4e10(S, i)`) that bracket `m` by their `+0x20 Momentum`, and
   LinearStep between them. Each bump (`BaseBoostBump +0x24`, `InputBoostBump +0x28`, `CapBump
   +0x2c`) = interpolated value * `max(+0x324, 0)`. The `PointLaunchExitSpeedPerk` (ClassInfo
   0xb6b49c0) adds `max(+0x324, 0) * perk(+8, +0xc, +0x10)` through 0x1585f90.
3. `AllowBoost` = PointLaunchBoostPerk present (ClassInfo 0xb6b48c0) and `S.AllowBoost (+0xd)`.
4. Exit data `E` (all fields lerped the same way): without `S.AllowAnalog (+0xc)`, `E` = ExitDataFull
   with `t = +0x324`. With AllowAnalog, lerp ExitDataZero -> ExitDataFull by `+0x324` when it is
   >= 0, or ExitDataZero -> ExitDataBack by `|+0x324|` when negative.
5. `pitchT = clamp((|deg(PitchOf(+0x300))| - SpeedCarryPitch) / (90 - SpeedCarryPitch), 0, 1)`
   (HeroPointLaunchConfig `+0xa8`).
6. `inSpeed = |(+0x2f4, +0x2fc)|` (XZ entry speed). If `inSpeed > 0.01` and
   `d = dot(normXZ(vin), +0x30c) > -0.5`:
   `carry = (LinearStep(max(d, 0), 0, 0.7) * 0.25 + 0.75) * inSpeed * cosf(pitchT * 1.5707964)`;
   else `carry = 0`.
7. ```
   minE  = E.ExitSpeedMin
   maxE  = max(E.ExitSpeedMax + CapBump, carry)
   tIn   = LinearStep(inSpeed, E.InSpeedMin, E.InSpeedMax)
   base  = (E.BaseBoostMax - E.BaseBoost) * tIn + E.BaseBoost + BaseBoostBump
   speed = min(max(min(base, max(E.BaseBoostCap + CapBump - carry, 0)) + carry, minE), maxE)
   TTP   = E.TimeToPeak
   H     = E.JumpHeight
   ```
8. Timed boost, if `+0x388 != 1e30`, not `+0x3a9&1`, and AllowBoost:
   ```
   power = max(BoostMinApply, 1 - LinearStep(+0x388, BoostWindowMin, BoostWindowMax))  -> +0x328
   ib    = (E.InputBoost    + InputBoostBump) * power
   ibM   = (E.InputBoostMax + InputBoostBump) * power
   ibT   = (ibM - ib) * tIn + ib
   add   = min(max((E.InputBoostCap + CapBump) * power - speed, 0), ibT)
   ratio = ibT >= 1e-4 ? add / ibT : 1
   TTP  += E.TimeToPeakBonus  * power * ratio
   H    += E.JumpHeightBonus  * power * ratio
   +0x39c = (power >= BoostMaxFXPerc) + 1      (1 = normal boost FX, 2 = max)
   +0x3aa |= 4 if power >= BoostFocusPerc
   speed = min(max(add + speed, minE), maxE)
   ```
9. If `+0x3a5&0x40` (a scripted/special launch): `s = clamp((+0x32c - 8) * 0.0625, 0, 1)`;
   `speed = 8s + 12`; `TTP = 0.1s + 0.4`; `H = s + 3.5`; `+0x39c = 1`.
10. `vUp = 2H / TTP`; `g = vUp / TTP` (constant-gravity arc reaching height H at time TTP).
11. Horizontal: `dir = +0x318`, `L2 = |dir|^2` (3D). `vx = dir.x * speed / L`, `vz = dir.z * speed / L`;
    if `L2 < 1e-15`: `vx = speed, vz = 0`. `vy = vUp`.
12. `0x13a9170(this, &+0x3a0 animHash, &vel, &g)` adjusts for obstacles (below). `+0x38c = vel.y / g`.
13. Jump transition data (0x12dec80 init; 0x12ded50 sets facing = normalize(vx, 0, vz), up (0,1,0);
    0x12df2d0(0x2c); `+0xd4 = 1.0`): `+0xb8 = vy`, `+0xbc = |vxz|`, `+0xc0 = g` (rise gravity),
    `+0xc4 = HeroPointLaunchConfig.GravityFall (+0xc4)` (fall gravity), `+0x8c = +0x3a0` (anim),
    `+0xf4 |= 8` if the `+0x3a9` sign bit is set. Transition to HeroStateJump 0xb245e90.

Other exits from the same function: LedgePath (0xb1f8b70), HeroStatePointLaunchTunnel (0xb253ba0),
HeroStateScaledAnimToLedge (0xb238de0), HeroStateScaledAnimToGround (0xb248ab0),
HeroStateVaultDismount (0xb24ba40).

**Obstacle adjust 0x13a9170** `(this, u32* animHash, Vec3* vel, float* g)` (medium). Runs only when
global byte 0x9e8329 is set, the handle at `+0x1b8` is empty and not `+0x3a9&1`.
- If `+0x1a8 == 0` (wall ahead at XZ distance `+0x1a4`, no ledge height):
  `tPeak = vy/g`, `tWall = +0x1a4 / |vxz|`. If `tWall < 0.6 * tPeak` and anim == 0xd1f08899:
  `tPeak' = 0.85 tPeak`; `H' = (vy tPeak - 0.5 g tPeak^2) * 0.925`; anim = 0xf5f636ff;
  `vy = 2H'/tPeak'`; `g = vy/tPeak'`. Then `vxz *= min(1.1111112 * tWall / tPeak', 1)`.
- Else (ledge at height `+0x1a8`, up to 8 distances at `+0x184..`, 1e30-terminated): for each
  distance `d`: `t = d/|vxz|`, `h = +0x1a8 + 1.25`. Stop if the arc already clears (`vy t - 0.5 g
  t^2 > h - 0.1`) or `t > vy/g`. Otherwise `s = clamp(clamp(t/tPeak, 0, 1) * 1.5151515, 0, 1)`,
  `newHs = (0.97 s + 0.03) |vxz|`, `t' = d/newHs`, `vy = min(max((0.5 g t'^2 + h)/t', vy), 50)`,
  rescale XZ to `newHs`; if the launch pitch exceeds 55 deg, anim 0xd1f08899 -> 0xf5f636ff.
  The distances and heights come from the path probes (IssuePathClearTest 0x13a9b50, not read).

**OnExit 0x13a6ba0** `(this, nextClassInfo, data)` (medium): camera cleanup (HeroCameraManager
`+0x1261 = 1`, release `+0x37c`), events. When `+0x39c != 0` it plays `ExitCameraShake` (asset id at
HeroPointLaunchConfig `+0xd4`), or `ExitCameraShakeMax` (`+0xec`) when `+0x39c == 2`, via
HeroCameraManager vf24 (`+0xc0`). Reward FX use HeroTraversalConfig `+0x1f58..+0x1f6c`.

Driver vtable slots 19-28 (not read): 0x13a7250, 0x13a7280, 0x13a7290, 0x13a74c0, 0x13a8280
(references "PointLaunchWindow"), 0x13a8670, 0x13a87b0, 0x13a8810, 0x13a8a20, 0x13a8aa0.

### 1.2 Processor: zip flight toward the point

**Batch A 0x139e0e0** (medium) calls, in order: vf32 **0x139c090(dt)** (per-phase motion
dispatcher), vf35 **0x139caf0(phase)** (anim blend parameters), vf34 **0x139c7c0** (phase changes when
an anim ends; calls vf41 0x139d2b0 / vf42 0x139d570, not read), vf35 again if the phase changed,
then vf33 **0x139c5c0** (anim play rate).

**Batch B 0x139e220** (ported: `ProcBatchB` in `port/launch/proc_enter.cpp`), per processor with `+0x25`
bit 0 set and bit 1 clear: `0x13a00d0` IssueAirSlingValidation(dt * `+0x18`) when `+0x438 && !+0x511`;
`0x139e4c0` when `+0x439`; then vf26 0x139b260, vf27 0x139b4d0, vf36 0x139cf50(p, 0).

IssueAirSlingValidation 0x13a00d0(p, dt) (ported: `AirSlingValidation`, `launch_proc_oracle`): H = hero
position, v = `+0x404`; A = H + (0, 1, 0) + v * 2dt, B = the same with 4dt; T = vf+0xb0 row 3; d = T - A.
When d.y > 0.2: c = -max(d.y / |d|, 0.5) (|d| through the max-component scaling), l2 = d.x² + d.z²;
(X, Z) = l2 < 1e-15 ? (c, 0) : c / sqrt(l2) * (d.x, d.z); else (0, 0). E = (T.x + X, T.y + 1.1, T.z + Z).
Two sphere sweeps of radius 0.4 (Coll_IssueSweep 0x2c00900 on 0x9f57530, kind 2, query 0x2bcdee0(q, 5) with
the hero excluded 0x2bd6bc0) A -> E into `+0x456` and B -> E into `+0x45a`; IntroFly 0x13a2330 reads them and a
hit zeroes the intro velocity and accelerations.

vf36 0x139cf50(p, stop), ported as WebLines (launch_query_oracle), runs with `+0x516` (1 from vf10 0x1399c10,
cleared by vf29 for a clip with range 0x430d2232 and no event 0xc2b52c3b). It is the launch's web lines on the hero
rope manager `[cache+0x2e8]`: the far end is vf37 0x1399030 (entity `+0x100`), vf38 0x1399040 (vf+0xb0 row 3, the
Target position) and vf39 0x1399070 (joint 0, so always SetFarEntity). First `+0x244`, the hero's
ManualSpaceReservation 0xb262970, gets the point (0x14650b0) and 1.0 (0x14650e0). When TimeInPhase > `+0x520` in
phase `+0x524` with a manager: if `+0x518` is 0, the config is the asset `+0x534` (when negative, 0x3093c20 on
0x9f0c528, record type 4 and an object of type `[0x9c3fef8]+8` or passing vf+0x40; else 0), and 0xaac7a0 kind 3
gets `+0x518` slot 1 for mode `+0x530` 0, 1 or 3, then the next handle slot 0 for mode 2 or 3. Then each non-zero
handle goes through 0xab5290 (local 0). With stop or TimeInPhase > `+0x528` in phase `+0x52c`: with a manager,
0x10ebec0 (the manager's delayed pair `+0x620`/`+0x624` released, `+0x628 = -1`) when `+0x518` is 0, else 0xab25e0
on both handles; then `+0x520` and `+0x528` = 1e30.

OnEnter 0x1399e70. OnExit 0x139a7a0(p, next class, arg), ported as ProcOnExit (launch_proc_oracle): base 0x3674a80; with the mover
`[[p+0xf0]+0xf8]`: `+0x154 &= ~1`, `+0x77c &= ~0x200`, 0x119e210 (hero mover component 0xc22b320 `+0x77c &=
~0xa0`), `+0x50f`: `+0x154 |= 0x40000`, `+0x500`: the 0xc22b210 setters with 3.0, up = vf40 (base 0x139d2a0:
(0, 1, 0)) into `+0x104` and 0x3509be0(`+0x5f4`), rider release 0x3533ce0(0x35139d0(mover), 0). Then the
target's component 0xae9d900 0xba4280(hero id); 0x350cd30(HeroMoverManager): `+0xe20 = 0`, with `+0xe1c`
0x3509a50(mover, 0); `+0x507`: tracker `+0x13a = 1` (0xf2f430); next HeroStateFall (0xb244ea0): graph
Restart(0); `[cache+0x60]` vf+0x58 (1, 2) with `+0x517` and (0x27, 2); vf36(p, 1); the reservation `+0x244`
0x1465100(1) / 0x1465110(0), `+0x244 = 0`; entity `+0x23c` to 0x2bd7300 on hero component 0xbe27550 `+0x3bc`;
`[cache+0xa8]` vf+0x58(`+0x4f8`); `[cache+0x2a8]` `+0x88 |= 8`; 0x28ce990(g, 0x4548da6, 0xfe3ea8d6); with a
next state message 0x7a29b704 (0x2a3eea0, list 0xbb51c20, hero id) with `+0x138` = `+0x100`, flags |= 0x200.

Phases (anim hashes come from `td+0x60..0x7c`): `+0x480` current phase id; values are the offsets
of per-phase records: `+0x484` intro, `+0x48c`, `+0x494`, `+0x4a0` flight, `+0x4b8`, `+0x4c4`
planted, `+0x4d8` launch window (minimum times `+0x4d0`, `+0x4dc`), `+0x4e4`.
- 0x13a0000(p, check) = in phase 0x4c4 or 0x4d8 (with time-in-phase gates when `check`).
- 0x13a0090 = in the intro group; 0x13a0500 = can launch.
- Small getters: 0x13a5180 -> `+0x454`, 0x139ffd0 -> `+0x513`, 0x139ffc0 -> `+0x4e0`, 0x139ffe0 -> `+0x509`.

**StartFlying 0x13a12f0** (medium): phase = `+0x4a0`, `+0x4a4` = anim duration, curve at `+0x248`
(0x32d1340), calls ZipSpeedSetup 0x139f910, `+0x460 = 0.1`. For substates 1 and 2:
`+0x2fc = clamp(1 - (1 - dist'/d) * 0.5, 0.6, 1) * +0x2f8`. When `+0x454` is set it stores a local
target offset in `+0x444..+0x450`.

**ZipSpeedSetup 0x139f910** (high; `data/re/scratch/139f910.asm`). `P` = HeroPointLaunchConfig.
```
d     = target - hero;  dist = |d|;  dirN = d / dist
t     = LinearStep(dist, P.YankRangeNear, P.YankRangeFar)
vs    = (1 - clamp((dist - 4) * 0.125, 0, 1) * |dirN.y|) * (1 - P.YankSpeedVertScale) + P.YankSpeedVertScale
cap   = lerp(P.YankBonusCapNear, P.YankBonusCapFar, t) * vs
in    = |(+0x404, +0x40c)|                    (XZ entry speed)
speed = in < cap ? min(vs * lerp(P.YankBonusNear, P.YankBonusFar, t) + in, cap) : in
speed = max(speed, lerp(P.YankSpeedMinNear, P.YankSpeedMinFar, t) * vs)      -> +0x424
dt'   = LinearStep(speed, P.YankDragInMin, P.YankDragInMax)
if dt' >= 1e-4:  +0x428 = lerp(P.YankDragMin, P.YankDragMax, dt') * (1 - |dirN.y|)   (deceleration)
                 +0x430 = P.YankDragInMin                                             (speed floor)
else:            +0x428 = +0x430 = 0
+0x42c = moving-target offset
+0x434 = 0x139e910 intercept extra speed (only when the target moves at >= 6 m/s);
         if negative, -min(|x|, 0.5 * drag)
```
When `+0x4fc` is set, 0x139f5f0 is used instead (not read).

**Zip flight per frame 0x13a4b10** (substate 0; medium):
```
+0x424 = max(+0x424 - dt * +0x428, +0x430)                      (drag toward the floor speed)
target = struct+0x30 + BendableLine offset + (+0x444 local offset) * clamp((ty - hy - 2) / 6, 0, 1)
dir    = normalize(target - hero);  dist = |target - hero|
+0x42c = min(max(-dot(dir, vTarget), 0) * 0.5, +0x42c)
step   = min((+0x434 + +0x424 - +0x42c) * dt, dist)
disp   = dir * step                                             -> Move 0x119e880
```
Facing: `normXZ(target - hero)` when `|xz| >= 0.01` and `dist >= 2`; the exit direction `+0x464`
in phases 0x4c4/0x4d8; the struct `+0x20` when `td+0x38` was nonzero. There is no gravity during the
zip flight: the hero moves on a straight line to the point at `+0x424` m/s.

Arrival: vf35 0x139caf0 writes anim parameter 0x8f07d7bd = `clamp(dist / (+0x434 + +0x424), 0, 1)`
(seconds to arrival, clamped to 1); the phase changes to planted/launch-window when the flight anim
ends (0x139c7c0). `step` is clamped to `dist`, so the hero stops exactly on the point.

Other phase motion functions (not read): 0x13a29a0 (pre-flight root motion aimed at the target),
0x13a2eb0, 0x13a3a90, 0x13a3e40, 0x13a4630, 0x13a4310, 0x13a2330.

## 2. Web-zip (Hero::HeroStateWebZip)

| Object | Vtable | ClassInfo | Size |
|---|---|---|---|
| processor `HeroStateWebZip` | 0x5461d88 | 0xb2550a0 | 0x1c0 |
| local driver `HeroStateWebZipLocal` | 0x5461f78 | 0xb2551c0 | 0x318 |

Here the processor owns the motion (it calls the mover itself) and the driver owns the probes and
the exit jump.

### 2.1 Processor motion

**OnEnter 0x1390520** (medium): `+0x144` target (from `td+0x5b`), `+0x150 = normXZ(target - hero)`,
`+0x15c` = mover velocity, `+0x138` = mover up (`mover+0x600`). Sling data =
`0x1393070(actor, td+0x97)` -> a HeroSlingData: 0 SlingDataAir, 1 SlingDataGround, 2 SlingDataFast,
3 SlingFromPerch (HeroTraversalConfig `+0x5a0 / +0x4f0 / +0x650 / +0x700`, with an override config).

**Batch A 0x1392450** (high): vf25 `0x1391b30(outDisp, dt)`, vf26 `0x1391ee0(outFacing)`; mover up =
lerp(`+0x138`, (0,1,0), clamp(time * 4, 0, 1)) written to `mover+0x5f4`; then
`0x35145b0(mover, disp, facing, +0x1bc, 0)`; then `0x1393a70(dt)`; then vf27 0x1392010.

**Batch B 0x1392610**: moving-platform compensation of `+0x144, +0x150, +0x15c, +0x188`.

Other slots: vf20 0x13913b0; vf21 0x1391600 sets the mover spring (`mover+0x5c8 = -2x/T`,
`+0x5cc = -30`, `+0x5d0 = 12.566371x/T`); vf22 0x1391640 returns `T = data.Duration (+0x68)`
(minimum 0.1 when `+0x1b5`); vf23 0x1391670 sets up the motion; 0x13928e0 stores the target data.

**Motion setup, vf23 0x1391670** (medium). `T` = Duration, `vin` = entry velocity.
```
+0x1a8 = 0.1;  +0x1a4 = -0.1
hs     = |vin.xz|;  floor (+0x19c) = min(hs * 0.25, 2)
inDir  = hs > 0.001 ? normXZ(vin) : +0x150
D      = max(dot(inDir, +0x150), 0) * (hs * T - 12) + 12        (planned XZ travel)
if +0x1b6: D = min(D, XZ distance to target - 1); floor = 0
a (+0x198) = D <= (hs - 2.5 T) * T ? 2 (D - T hs) / T^2 : -5    (XZ acceleration, usually negative)
ty     = LinearStep(vy, -8, 8)
yDef   = (vy - (3.5 ty + 9) T) * T
maxRise (+0x1a8) = CarryRiseMax (HeroSlingData +0x20)
fall   = FallDataBase, or FallDataReZip[min(+0x130 - 1, count - 1)] on re-zips
if vy <= 0: +0x1a4 = -lerp(fall.MaxFallDeltaMin, fall.MaxFallDeltaMax, LinearStep(|vy|, fall.InSpeedMin, fall.InSpeedMax))
            (t = 1 when vy > 0)
g (+0x194) = yDef > maxRise                 ? 2 (maxRise - vy T) / T^2
           : maxDrop <= yDef                ? -18 - 7 ty
           :                                  2 (maxDrop - vy T) / T^2
if vy < 0: maxRise = 0
vel (+0x188..+0x190) = vin
```
Special cases (`+0x1b1`, `+0x1b2`, `+0x1b7`): `vel = vin`, `a = -hs/T`, floor 0, `g = 0`.

**Per frame, vf25 0x1391b30** (medium):
```
newHs = max(hs + dt * a, floor);  rescale vel.xz to newHs (if hs^2 < 1e-15: vx = newHs, vz = 0)
vy'   = vy + dt * g
disp  = (oldVel + newVel) * 0.5 * dt   (+ anim root motion when +0x1bd)
dy    = clamp(disp.y, +0x1a4 - +0x1ac, +0x1a8 - +0x1ac)   (total rise/drop limits since entry)
ground check through MoverStandard (ClassInfo 0xc22b320, +0x460, +0x398) may zero dy and vy
+0x1ac += dy
```
Facing, vf26 0x1391ee0: `+0x150`, with anim alignment when `+0x1bc`.

### 2.2 Local driver

**OnEnter 0x1394260** (medium): `+0x2a4` target, `+0x2bc` normalized direction (XZ unless `+0x30d`),
`+0x2c8` copy, `+0x2d4` entry velocity, flags from the transition data.

**Batch A 0x13959f0** (medium): counts timer `+0x2e0` down by `dt * scale` and calls vf19 0x1394c10
when it expires; calls **UpdateCollProbes 0x1396a30** every frame.

**Batch B 0x1395ad0**: `0x29ba030(this, ClassInfo, 3, dt)`, `0x119fae0`, then platform compensation of
`+0x2a4, +0x2b0, +0x2bc, +0x2c8, +0x2d4`.

**vf19 0x1394c10** (timer expiry, medium): camera re-aim toward the zip direction through
HeroCameraManager (0x105fce0 or 0x1060330). Yaw/pitch deltas with 5 deg thresholds and
135/50/60 deg checks; turn rates 675/900, 345/460 and 1012.5/1350 deg/s scaled by
`max(angle * 0.63662, 0.05)`.

**CheckTransitions 0x1394750** (medium): early exit on HeroTransitionManager vf(`+0x700`)(0x7855324c).
When `timeInState >= processor Duration (+0x1a0)`: `+0x2fc` -> vf22 0x13954d0; `+0x2fd` -> vf23
0x1395940; otherwise compute the exit with **WebZipExitVelocity 0x1395cd0** (or 0x1396590 when
`+0x30d`, not read), store `+0x2f4` = ratio, and call vf24 **0x1395990**, which asks
HeroTransitionManager vf(`+0x3c0`) for the jump and on success feeds `+0x2f4 * 0.5` to the traversal
tracker (0xf33110). Flags 0x2000/0x2008.

**WebZipExitVelocity 0x1395cd0** `(actor, Vec3* outVel, float* outRiseGravity, float* outFallGravity,
float* outLockout, Params* p, float* outTTP)` (high for the speed and arc part: disassembly
0x13961bc-0x13963ec; `data/re/scratch/1395cd0.asm`). Params built in CheckTransitions:
`p+0x00` target (`+0x2a4`), `p+0x10` pointer to zip dir (`+0x2bc`) or null, `p+0x18` entry velocity
(`+0x2d4`), `p[9]` = `+0x16c` wall distance from the high probe, `p[10]` = `+0x174` ceiling height
(1e30 = none), `p[0xb]` = re-zip count `+0x2e4`, bytes `p+0x30` (`+0x2ff`), `p+0x31` (`+0x301`),
`p+0x32` (`+0x30f`, config choice).

`C` = the chosen WebZipSetupConfig; `R` = the ReZip data for re-zip count 1/2/3 (`C+0x70 / +0x98 /
+0xc0`) or none for count 0.
```
outFallGravity = R ? R.FallGravity (+0x1c) : C.GravityFall (+0x68)
outLockout     = R ? R.ZipLockoutTime (+0x8) : C.ReZipTime (+0x6c)
dir     = p+0x10 ? *dir (3D) : normXZ(target - hero)
arcMode = !p.flag30, or (flag30 and (target.y - hero.y < 0.25, or dir pitch < -20 deg,
          or dot(normalize(target - hero), dir) < 0.92))
vinXZ   = p+0x18 entry velocity;  dotF = dot(dir.xz, normXZ(vinXZ))
back    = dotF < -0.7 and |vinXZ| > 7
proj    = dot(dir, current horizontal velocity)
tIn     = LinearStep(proj, C.SpeedInMin, C.SpeedInMax)
scale   = R ? R.BoostScale (+0xc) : 1
boost   = min(max(C.BoostSpeedCap - proj, 0),
              scale * ((lerp(C.SpeedBoostForwardMin, C.SpeedBoostForwardMax, 1 - tIn) - C.SpeedBoostLeft)
                       * clamp(dotF, 0, 1) + C.SpeedBoostLeft))
floor   = R ? R.OutSpeedFloor (+0x14) : C.OutSpeedFloor (+0x48)
speed   = max(boost + proj, floor);  if back: speed = min(C.OutSpeed180Max, speed)
tO      = speed < C.TTPOutSpeedMin ? 0 : (speed > C.TTPOutSpeedMin ? 1 : 0.5)
          (a step at +0x60; TTPOutSpeedMax +0x64 is not read here)
TTP     = lerp(C.TimeToPeakMin, C.TimeToPeakMax, tO);  H = lerp(C.OutHeightMin, C.OutHeightMax, tO)
if R: TTP *= R.PeakScale (+0x18);  H *= R.PeakScale
if arcMode and proj < 24:                                 (short hop toward a wall)
    far  = 2 TTP speed
    dW   = max(p[9], 1)
    s    = LinearStep(dW - 1, min(0.9 far, C.SpeedScaleRange), far)
    TTP *= s (1 - C.SpeedScaleLimit) + C.SpeedScaleLimit
    speed = min(far, dW) * 0.5 / TTP;  if !back: speed = max(speed, floor)
*outTTP = TTP
vel.x = dir.x speed;  vel.z = dir.z speed
vel.y = 2H / TTP + speed * dir.y
outRiseGravity = vel.y / TTP
if R and entry vy < 0:
    vel.y += entry vy * R.DropSpeedKept (+0x20);  if vel.y > 0: TTP' = TTP * vel.y / old; g = vel.y / TTP'
if arcMode and p[10] != 1e30:               (ceiling)
    t = vel.y / g;  apex = vel.y t - 0.5 g t^2
    if hero.y + apex > p[10]: vel.y *= max(p[10] - hero.y, 0.5) / apex;  g = vel.y / t
else if !arcMode:                            (target above, aimed zip)
    if target pitch < 30 deg: vel.y += (dy + 1.5) * speed / |d.xz|;  g = vel.y / TTP
```

### 2.3 Web-zip collision probes (driver)

**UpdateCollProbes 0x1396a30** (medium). Skipped when `+0x2fc` or `+0x2fd`. Two sphere sweeps,
radius 0.25 (0x3e800000), along the zip direction `+0x2bc` for 30 m: from hero + (0, 1.0, 0) and
from hero + (0, 1.75, 0). The previous frame's results (handles `+0x140`, `+0x144`) are turned into
distances along the zip direction: `+0x168` (low probe), `+0x16c` (high probe), 1e30 when clear.
New requests go out via 0x2c00900 (collision filter at 0x5463aa0). Then calls UpdateVertProbes and
UpdateFanProbes.

**UpdateVertProbes 0x1397510** (medium). Eight upward sphere casts (radius 0.25) at hero +
zipDir * 2i (i = 0..7), from y + 1 to y + 11. A hit only counts when
`2i + 4 * timeInState <= min(+0x16c, +0x168) - 2`; the lowest hit Y goes to `+0x170`, also
min'ed with MoverStandard `+0x288` when `+0x2a8`. `+0x174 = +0x170 - 2.5` (1e30 when none), min'ed
with 0x1007ff0 (a volume height limit). `+0x174` is the ceiling passed to the exit velocity.

**UpdateFanProbes 0x1396d00** (not read).

## 3. Target selection

**IssueWebZipAttachCollision 0x114c900** `(HeroTraversalTargeting* t, Vec3* origin, filter)` (medium,
partial). Called from 0x11512e0 (targeting update).
- Returns early (sets `t+0x15041`) in several traversal states (`t+0x235..0x23e` flags).
- Main ray from `origin` along the aim direction `t+0x1a8`, length 128 m (150 m when `t+0x246`),
  handle `t+0x2f4`. When 0x146c570 finds a candidate within 35 deg, a 0.5 m sphere cast to it,
  handle `t+0x2f8`.
- Fan: 3 rows (6 when `t+0x246`) of yaw offsets {0, 11, 22} deg; with `t+0x246` the rows are
  {0, -11, 11} and pitch offsets (5 - p, 15 - p, 25 - p) where p = aim pitch in degrees. Each row
  casts 3 pairs of rays rotated by +-11.67 deg (0x3e508238 rad), or +-9.33 deg (0x3e26ce93) in the
  `t+0x246` case, about Y; radius 0 or 0.25. Handles at `t+0x264 + row * 0x18`.
- With `t+0x246`, an authored web-zip point entity (type 0x14b2188d0 via 0x33dda50) is used directly:
  its positions go to `t+0x14b24..0x14b38` and `t+0x15041 = 1`.

How the fan results are scored against `HeroWebZipTargetSelection` (MaxViewAngleForZipTarget +0x8,
MinRange +0xc, MaxRange +0x10, PreviewRange +0x14) is not resolved. IssueZipToPerchCollision is in
0x10c0f70 (not read).

## 4. Config classes and offsets read

Offsets are from the reflection descriptors (dumps in `data/re/scratch/configs*.txt`,
`travconfig.txt`). "Read by" lists functions seen reading the field.

**HeroTraversalConfig** (size 0x1fe8): `+0x68` StandardFallGravity, `+0x6c` StandardFallTerminalVelocity,
`+0x1f0` PointLaunchConfig (inline), `+0x418` ZipToGroundTargetConfig, `+0x430/+0x448/+0x460/+0x478`
WebZipSetup Indoor/Outdoor/Ground/Combat (refs), `+0x4f0` SlingDataGround, `+0x5a0` SlingDataAir,
`+0x650` SlingDataFast, `+0x700` SlingFromPerch (HeroSlingDataSet, 0xb0 each), `+0x7c0` JumpConfigs,
`+0x1f58..+0x1f6c` point-launch reward FX (0x13a6ba0).

**HeroPointLaunchConfig** (0xf8):

| Off | Field | Read by |
|---|---|---|
| +0x30 / +0x34 | YankRangeNear / Far | 0x139f910 |
| +0x38 / +0x3c / +0x40 | YankBonusNear / BonusCapNear / SpeedMinNear | 0x139f910 |
| +0x44 / +0x48 / +0x4c | YankBonusFar / BonusCapFar / SpeedMinFar | 0x139f910 |
| +0x50 | YankSpeedVertScale | 0x139f910 |
| +0x54 / +0x58 | YankDragMin / Max | 0x139f910 |
| +0x5c / +0x60 | YankDragInMin / Max | 0x139f910 |
| +0x68 | StandardSetup (PointLaunchSetupConfig; +0x30 ExitSetList) | 0x107c920 |
| +0xa8 | SpeedCarryPitch (deg) | 0x13a5ae0 |
| +0xac / +0xb0 | BoostWindowMin / Max (s) | 0x13a5ae0 |
| +0xb4 | BoostMinApply | 0x13a5ae0 |
| +0xb8 | BoostMaxFXPerc | 0x13a5ae0 |
| +0xbc | BoostFocusPerc | 0x13a5ae0 |
| +0xc0 | MaxExitAngle (deg) | 0x13a5300 |
| +0xc4 | GravityFall | 0x13a5ae0 |
| +0xc8 (+0xd4 id) | ExitCameraShake | 0x13a6ba0 |
| +0xe0 (+0xec id) | ExitCameraShakeMax | 0x13a6ba0 |

**PointLaunchExitDataSet** (0x130): `+0x8` ApplyMode, `+0xc` AllowAnalog, `+0xd` AllowBoost,
`+0x10` ExitDataFull, `+0x68` ExitDataZero, `+0xc0` ExitDataBack, `+0x118` MomentumData array
(pointer; count at `+0x120`; 0x30-byte elements). Read by 0x13a5ae0.

**PointLaunchExitData** (0x58): `+0x20/+0x24` ExitSpeedMin/Max, `+0x28/+0x2c` InSpeedMin/Max,
`+0x30` BaseBoost, `+0x34` BaseBoostMax, `+0x38` BaseBoostCap, `+0x3c` InputBoost, `+0x40`
InputBoostMax, `+0x44` InputBoostCap, `+0x48` TimeToPeak, `+0x4c` JumpHeight, `+0x50`
TimeToPeakBonus, `+0x54` JumpHeightBonus. Read by 0x13a5ae0.

**PointLaunchMomentumExitBoostData**: `+0x20` Momentum, `+0x24` BaseBoostBump, `+0x28`
InputBoostBump, `+0x2c` CapBump. Read by 0x13a5ae0.

**PointLaunchRewardData**: `+0x8/+0xc` LaunchPowerMin/Max, `+0x10/+0x14` FocusReward,
`+0x18/+0x1c` CooldownReduction. (Reader not traced.)

**WebZipSetupConfig** (0xf0; all read by 0x1395cd0 unless noted):

| Off | Field |
|---|---|
| +0x30 / +0x34 | SpeedBoostForwardMin / Max |
| +0x38 | SpeedBoostLeft |
| +0x3c / +0x40 | SpeedInMin / Max |
| +0x44 | BoostSpeedCap |
| +0x48 | OutSpeedFloor |
| +0x4c | OutSpeed180Max |
| +0x50 / +0x54 | OutHeightMin / Max |
| +0x58 / +0x5c | TimeToPeakMin / Max |
| +0x60 | TTPOutSpeedMin (used as a step threshold) |
| +0x64 | TTPOutSpeedMax (not read by 0x1395cd0) |
| +0x68 | GravityFall |
| +0x6c | ReZipTime |
| +0x70 / +0x98 / +0xc0 | ReZipBonus / ReZipTwo / ReZipThree (WebZipReZipData) |
| +0xe8 | SpeedScaleRange |
| +0xec | SpeedScaleLimit |

**WebZipReZipData** (0x28): `+0x8` ZipLockoutTime, `+0xc` BoostScale, `+0x10` BoostCap (not seen
read), `+0x14` OutSpeedFloor, `+0x18` PeakScale, `+0x1c` FallGravity, `+0x20` DropSpeedKept.

**HeroSlingDataSet / HeroSlingData** (read by 0x1391670, 0x1391640): `+0x20` CarryRiseMax,
`+0x28` FallDataBase (HeroSlingFallData: `+0x20/+0x24` InSpeedMin/Max, `+0x28/+0x2c`
MaxFallDeltaMin/Max), `+0x58` FallDataReZip array (count `+0x60`), `+0x68` Duration, `+0x6c`
ScaleAnim.

**WebZipMomentumData** (reader not traced): `+0x8` FullBoostData (HeroMomentumMoveData: `+0x20` Boost,
`+0x24` BoostCap, `+0x28` RetriggerDelay, `+0x2c` DecayDelay), `+0x38` AlwaysFullSpeed, `+0x3c`
SideAngleStart, `+0x40` SideMomentumCut, `+0x44` SideMomentumCap, `+0x48` SideDecayDelay, `+0x4c`
BackAngleStart, `+0x50` BackMomentumCut, `+0x54` BackMomentumCap, `+0x58` BackDecayDelay.

**HeroWebZipTargetSelection** (0x18): `+0x8` MaxViewAngleForZipTarget, `+0xc` MinRange, `+0x10`
MaxRange, `+0x14` PreviewRange (reader not found).

## 5. Recorder hooks

| Hook | RVA | What to read |
|---|---|---|
| point-launch launch | 0x13a5ae0 post (return true) | driver `+0x318` exit dir, `+0x324` stick, `+0x388` press timer, `+0x328` power, `+0x39c`; the jump data fields `+0xb8/+0xbc/+0xc0/+0xc4` |
| point-launch driver per frame | 0x13ab400 pre/post | `+0x300`, `+0x30c`, `+0x318`, `+0x390` |
| zip flight | 0x13a4b10 post | processor `+0x424` speed, `+0x428` drag, `+0x434`, `+0x42c`, `+0x480` phase |
| zip setup | 0x139f910 post | processor `+0x424/+0x428/+0x430/+0x434` |
| web-zip motion | 0x1391b30 post | processor `+0x188..+0x190` velocity, `+0x194` g, `+0x198` a, `+0x1ac` |
| web-zip setup | 0x1391670 post | processor `+0x194..+0x1ac` |
| web-zip exit | 0x1395cd0 post | `rdx` outVel (Vec3), `r8` rise g, `r9` fall g, stack args outLockout / outTTP |
| every mover step | 0x35145b0 pre | `rdx` disp Vec3, `r8` facing Vec3 |

## 6. Unresolved

- 0x13aa320 (ZipToPointLaunchLocal Update, batch B): Ghidra fails; needs disassembly.
- 0x1396590 (web-zip exit when `+0x30d`), 0x1396d00 UpdateFanProbes, 0x13ab030 UpdateExitProbe,
  0x13a9b50 IssuePathClearTest: not read.
- Processor phase functions other than 0x13a4b10; vf41/vf42 arrival handlers 0x139d2b0/0x139d570.
- Which of 0x107d340/390/3e0/430 returns Indoor/Outdoor/Ground/Combat WebZipSetupConfig.
- Target scoring after IssueWebZipAttachCollision (0x11512e0) and IssueZipToPerchCollision 0x10c0f70.
- HeroStateJump's use of the rise gravity `+0xc0` vs fall gravity `+0xc4` (covered by the jump RE,
  not here).

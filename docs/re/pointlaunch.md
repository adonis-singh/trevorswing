# Point launch (zip to a point, then launch)

Binary: `Spider-Man2.exe` v1.131.0.0. All addresses are RVAs. This file replaces section 1 of
`docs/re/webzip-pointlaunch.md` (the web-zip part stays there, owned by port-zip). Conventions as in
`docs/re/hooks-for-recorder.md`: MSVC x64, Y up, a component's transform is `[[comp+0x10]]`.

Confidence: **exact** = ported and bit-exact against recordings (tests named); **high** = read in
disassembly; **medium** = Ghidra decompilation, not checked instruction by instruction; **low** = guess.

Port: `port/include/msm2/launch.h`, `port/launch/`. Tests: `tests/launch/`. Hooks:
`harness/hook/specs/testset/launch.spec`.

## 1. Objects

| Object | Vtable | ClassInfo | Size |
|---|---|---|---|
| processor `Hero::HeroStateZipToPointLaunch` | 0x5464540 | 0xb255bb0 | 0x540 |
| local driver `Hero::HeroStateZipToPointLaunchLocal` | 0x5464838 | 0xb255cb0 | 0x3b0 |

Flow: LT+RT with a launch point in view makes `TM_TransitionPointLaunch 0x111cb10` request the processor
state (section 6). The processor flies the hero in a straight line to the point (section 5). The driver
tracks the stick-chosen exit direction and the jump press (section 2). When the processor reaches the
launch window, driver CheckTransitions computes the launch jump and transitions to `HeroStateJump`
0xb245e90 (section 3). From the jump the hero can swing (the normal air-to-swing transition).

Driver fields (`ZipToPointLaunchLocal` in `launch.h`): `+0x184` 8 path distances (1e30-terminated),
`+0x1a4` wall distance, `+0x1a8` ledge height, `+0x1b4` processor handle, `+0x1b8` CustomPointLaunch
handle, `+0x2f4` entry velocity, `+0x300` direction to target, `+0x30c` base exit direction, `+0x318`
exit direction, `+0x324` stick magnitude (negative = back exit), `+0x328` boost power, `+0x32c` speed
sample, `+0x330` slow time, `+0x388` time since the jump press (1e30 = none), `+0x38c` rise time,
`+0x390` XZ distance to target, `+0x394` max exit angle (deg), `+0x398` time, `+0x39c` boost FX,
`+0x3a0` launch anim hash, flag bytes `+0x3a5..+0x3aa`.

## 2. Driver UpdateMotion 0x13ab400 `(this, float dt)` (exact: `launch_motion`)

Port: `UpdateExitDir` in `port/launch/motion.cpp`. `h` = hero position `[[this+0x10]]+0x30`; `T` =
processor target transform (processor vf22 0x1398fd0 copies processor `+0x1f4..+0x233`; row 2 forward,
row 3 position).

1. `+0x390 = |T.pos - h|` over XZ, robust form `m = max(|dx|, |dz|)`, `sqrt((dz/m)^2 + (dx/m)^2) * m`.
2. While `+0x300` is (0,0,0): `+0x300 = normalize3(T.pos - h)` with `m = max(max(|dy|, |dz|), |dx|)`
   and the sum `((y'^2 + x'^2) + z'^2)`; unnormalized when `m <= 0`.
3. Base exit direction `+0x30c`: `T.row2` if `+0x3aa & 1`. Otherwise, when it is zero or `+0x390 > 3`:
   `T.row2` if processor `+0x454` (0x13a5180), else `normalizeXZ(T.pos - h)` with y = 0
   (`m = max(max(|dz|, 0), |dx|)`).
4. If `0x13a0000(proc, 0)` (launch window) is false or `+0x3a7 & 0x40`: `+0x318 = +0x30c`. Otherwise
   `0x144e060` writes the world stick direction and its magnitude to `+0x324` (dead zone 0.02). If
   `+0x324 > 0.05`: `B = BasisFromDir(+0x30c, (0,1,0))`, `ang = Atan2(dot(s, B.r0), dot(s, B.r2)) *
   57.295776` (0x42652ee0). `|ang| < +0x394`: `+0x318 = s`. `|ang| < 120`: `+0x318 = Rotate(+0x30c,
   AxisAngle(up, ±(+0x394 * 0.017453292)))`, sign + when `0 <= ang`. Otherwise `+0x324 = -+0x324`
   (back exit). With the stick at or under 0.05, `+0x318` keeps last frame's value. Then
   `0x13a0630(proc, &+0x318)` (processor `+0x464 = dir`, `+0x470 = dir * M` with M the rows at
   `+0x1b4`, 16-byte stride; ported as `SetExitDir`) and `0x13ab030` (reads `+0x318`, writes nothing
   here).
5. `+0x388`: when it is 1e30, `!(+0x3a5 & 0x20)` and the jump button (hash 0xd69724b0) was pressed in
   the last 0.1 s (`0x1056720`), set to 0; when it is not 1e30, `+= dt`.
6. The rest (ported as `UpdateMotion` in `msm2/launch_motion.h`; exact against the original in
   `launch_query_oracle`): the exit probe `0x13ab030` runs only after the stick branch of step 4.
   Processor `+0x509 = 1` when `+0x388` is not 1e30 or `+0x3a5 & 0x10`. `0x113a4c0(TM, flag)` writes TM
   `+0xa56 = +0x388 == 1e30 && !(+0x3a5 & 0x20) && !0x13a0090(proc)`. Camera shake `+0x37c`: when 0,
   and not flying (`0x13a0090`), `+0x384 == 0`, `+0x3a8 & 0x10` and (`!(+0x3a8 & 0x20)` or the window
   closed): HeroCameraManager `[cache+0x108]` vf+0xc0(&id, `0x107df40([cache+0x80])+0x107c`, "Point Launch
   Flight", 0, 1) stores the id, then the fade `0x13abba0(this, 0)`. When nonzero: with `+0x3a8 & 0x20`
   and the window open `0x1062330(cm, id, 0.25)` and `+0x37c = 0`, else `0x13abba0(this, dt)`. Fade
   (global byte 0x99e8328 = 1): `+0x380 += dt`, object `0x2986730(+0x37c)` gets `+0x270 = +0x274 = 0.25 +
   0.75 * Sat(+0x380 * 1.81818)`. The shake player (not ported, 10-02): vf+0xc0 0x1059ff0(cm, &id, asset,
   name, stopPrev, flag) stops cm `+0x218`'s shake (0x298a130) and sets `+0x21c = -1` when stopPrev, then
   0x3361a80(&id, -1, asset, {1, -1, -1, 0, 0, 0, name, flag}): the asset table lookup 0x3093c20(0x149f0c528)
   must give type 4, and 0x2987410(shake manager 0x149efee10, &id, -1, asset data +0x30, params) spawns it;
   0x2986730(id) resolves a handle to the instance (+0x270/+0x274 are the fade's scales). When neither `0x13a0000(proc, 0)` nor `0x13a0090(proc)`: `len = |mover
   vf16 velocity|` (`m = max(max(|z|, |y|), |x|)`), `+0x330 = len >= 0.1 ? 0 : +0x330 + dt`, `+0x398 +=
   dt`. Then `0x113a470(TM, minss(TimeInState, 0.4))` (TM `+0x9c = max(0.2, x)`) and the sounds
   `0x13aae70` (flags `+0x3a4`, `+0x3a8`; `UpdateSounds`).
7. Processor queries (ported in `port/launch/query.cpp`, exact in `launch_query_oracle`): 0x13a0090
   intro group (Phase is Intro, Intro2, Approach2, or Approach without `+0x4e8`); 0x139e890 (true outside
   the intro group and fly phase; in the fly phase `NearEnd(0.05)`; in the intro group false);
   0x13a0000(p, check) window;
   0x13a0fd0 window end; 0x13a0500 can launch; vf20 0x139ab60 time to target (clip times for Substate 1,
   2; else distance over the zip speed, with a moving target's closing speed from 1/30 s and 1/15 s
   extrapolation and the drag average with `+0x4e8`).

## 3. Launch jump: CheckTransitions 0x13a5ae0, block 0x13a6136-0x13a6b9a (exact: `launch_velocity`)

Port: `LaunchVelocity` in `port/launch/launch.cpp`. `P` = HeroPointLaunchConfig (0x107dec0).
Every exit data field is lerped `(hi - lo) * t + lo`.

1. Exit data. If the handle at `+0x1b8` resolves and `0xf98540` is true, `E` = CustomPointLaunch exit
   data (`0xf980e0`), `t = +0x324`, no bumps, no boost. Otherwise the set `S` = `0x107ddf0` if
   `+0x3a5 & 8`, else `0x107d6a0` if `+0x3a9 & 1`, else `0x107c920(cfg, 0x11389b0(TM))`.
   `AllowBoost = PointLaunchBoostPerk (ClassInfo 0xb6b48c0) present && S.AllowBoost (+0xd)`.
2. Momentum bumps (only when `S.MomentumCount (+0x120) != 0`): `m = 0xf2f7b0(tracker)` =
   `max(trk+0x338, trk+0x334)`. Walk the elements (`0x1fb4e10(S, i)`, 0x30 bytes) while
   `m > e.Momentum (+0x20)`; `lo`/`hi` = the last two visited. `mt = Ramp(m, lo.M, hi.M)`; each bump
   (base `+0x24`, input `+0x28`, cap `+0x2c`) = `lerp(lo, hi, mt) * max(+0x324, 0)`.
   PointLaunchExitSpeedPerk (0xb6b49c0, data via 0x1585f90) adds `max(+0x324, 0) * perk[+8/+0xc/+0x10]`.
3. `lo`/`hi`/`t`: without `S.AllowAnalog (+0xc)` both are ExitDataFull (`+0x10`), `t = +0x324`. With
   it, `lo` = ExitDataZero (`+0x68`); `+0x324 >= 0`: `hi` = ExitDataFull, `t = +0x324`; else `hi` =
   ExitDataBack (`+0xc0`), `t = |+0x324|`.
4. `pitchT = Ramp(|NegElev(+0x300) * 57.295776|, P.SpeedCarryPitch (+0xa8), 90)`.
   `inSpeed = |(+0x2f4, +0x2fc)|` with `m = max(max(|z|, 0), |x|)`.
   `carry = 0`; if `inSpeed > 0.01`: `n = Norm((x, 0, z))`, `d = (n.y*b.y + n.x*b.x) + n.z*b.z` with
   `b = +0x30c`; if `d > -0.5`: `carry = ((Ramp(max(d, 0), 0, 0.7) * 0.25 + 0.75) * inSpeed) *
   cosf(pitchT * 1.5707964)` (Wine ucrtbase cosf).
5. ```
   minE  = E.ExitSpeedMin
   maxE  = fmax(E.ExitSpeedMax + capBump, carry)
   tIn   = Ramp(inSpeed, E.InSpeedMin, E.InSpeedMax)
   base  = ((E.BaseBoostMax - E.BaseBoost) * tIn + E.BaseBoost) + baseBump
   speed = fmin(fmax(fmin(base, fmax((E.BaseBoostCap + capBump) - carry, 0)) + carry, minE), maxE)
   TTP = E.TimeToPeak;  H = E.JumpHeight
   ```
6. Boost, when `+0x388 != 1e30` (unordered counts as equal), `!(+0x3a9 & 1)` and AllowBoost:
   ```
   power  = fmax(P.BoostMinApply, 1 - Ramp(+0x388, P.BoostWindowMin, P.BoostWindowMax))  -> +0x328
   ib     = (E.InputBoost + inBump) * power;  ibM = (E.InputBoostMax + inBump) * power
   ibT    = (ibM - ib) * tIn + ib
   add    = fmin(fmax((E.InputBoostCap + capBump) * power - speed, 0), ibT)
   ratio  = ibT >= 1e-4 ? add / ibT : 1
   +0x39c = (power >= P.BoostMaxFXPerc) + 1
   TTP   += (E.TimeToPeakBonus * power) * ratio;  H += (E.JumpHeightBonus * power) * ratio
   +0x3aa = (+0x3aa & 0xfd) | (power >= P.BoostFocusPerc ? 2 : 0)
   speed  = fmin(fmax(add + speed, minE), maxE)
   ```
   (The old note said `+0x3aa |= 4`; it is bit 1, and it is also cleared.)
7. `+0x3a5 & 0x40` (special launch): `s = Sat((+0x32c - 8) * 0.0625)`, `speed = s*8 + 12`,
   `TTP = s * 0x3dcccccc + 0.4`, `H = s + 3.5`, `+0x39c = 1`.
8. `inv = 1/TTP`, `vUp = (H + H) * inv`, `g = inv * vUp`. `L2 = (x^2 + y^2) + z^2` of `+0x318`,
   `k = speed / sqrt(L2)`; `vel = (L2 < 1e-15 ? speed : x*k, vUp, L2 < 1e-15 ? 0 : z*k)`.
   `anim = +0x3a0`. `ObstacleAdjust(this, &anim, &vel, &g)`, then `+0x38c = vel.y / g`.
9. Jump data (base = caller `rbp+0x60`, init 0x12dec80): `+0x58` vy, `+0x5c` horizontal speed
   (`m = max(|z|, |x|)`), `+0x60` rise gravity g, `+0x64` fall gravity `P.GravityFall (+0xc4)`, `+0x2c`
   anim, `+0x74 = 1.0`, `+0x94 |= 8` when `(int8)+0x3a9 < 0`; facing `Norm(vx, 0, vz)` and up (0,1,0)
   through 0x12ded50. (The old note's `+0xb8..+0xc4` are the same fields relative to `rbp`.)
   `0x119fac0(this, HeroStateJump 0xb245e90, data)`; on success consume the jump press
   (`0x1056b90(input, 0xd69724b0)`), `+0x3a5 |= 2`, return true.

Other exits of the same function (high, not ported): TM vfs `+0x478`, `+0xb0`, `+0x170`, `+0xe0`
(TM_TransitionJump), `+0x6d8`; LedgePath (0xb1f8b70); HeroStateScaledAnimToLedge 0xb238de0;
HeroStateScaledAnimToGround 0xb248ab0; HeroStateVaultDismount 0xb24ba40; HeroStatePointLaunchTunnel
0xb253ba0.

**ObstacleAdjust 0x13a9170** `(this, u32* anim, Vec3* vel, float* g)` (exact: `launch_velocity`, wall
branch covered). Runs when global byte `0x9e8329` is set, the `+0x1b8` handle does not resolve and
`!(+0x3a9 & 1)`.
- Wall (`+0x1a8` equal to 0 or unordered): `hs = |vel.xz|` (`m = max(|x|, |z|)`), `tW = +0x1a4 / hs`,
  `tP = vy / g`, `arc = vy*tP - (tP*tP)*(g*0.5)`. If `!(tW >= 0.6*tP)` and anim == 0xd1f08899:
  `tP *= 0.85`, `vy = ((arc*0.925) + (arc*0.925)) * (1/tP)`, `g = (1/tP) * vy`, anim = 0xf5f636ff.
  Then `vel.xz *= fmin((1.1111112 / tP) * tW, 1)`.
- Ledge: for each `+0x184[i]` (i < 8, stop at 1e30): `t = d / hs` (`m = max(|z|, |x|)`),
  `h = +0x1a8 + 1.25`; stop if `vy*t - ((g*0.5)*t)*t > h - 0.1` or `t > vy/g`. `s = Sat(Sat(t/(vy/g)) *
  1.5151515)`, `newHs = (s*0.97 + 0.03) * hs`, `t' = d/newHs`, `vy = fmin(fmax(((g*0.5)*t')*t' + h) /
  t', vy), 50)`, XZ rescaled to `newHs` (normalize with `m = max(max(|z|, 0), |x|)`); if
  `NegElev(vel) * -57.295776 > 55` and anim == 0xd1f08899, anim = 0xf5f636ff.
- The distances and heights come from the path probes (IssuePathClearTest 0x13a9b50, not read). Tests
  replay them from the driver dump.

## 3b. Other exits of CheckTransitions 0x13a5ae0 (order, from disassembly; not ported)

HeroTransitionManager vtable 0x542ebe0 (TM_TransitionPointLaunch is slot +0x400). CheckTransitions tries,
in order (return 1 = transition taken):
1. Processor (handle `+0x1b4`) done (0x139ffd0): if 0x139e890, TM `+0x478` (0x1120dd0)(entity `+0x1d4`,
   0x139ffe0) then TM `+0xb0` (0x1103dc0)(zero vector, 1, 0); return 0 when neither transitions.
2. Otherwise: `+0x3a6` bit 5 = handle `+0x1c4` resolves to null; 0x13aa810; candidate air exit (r14) =
   !0x13a0090 and processor vf+0xa0 > 0.1 and `+0x3a6` bit 5 and !`+0x3a7` bit 1.
3. Launch window open (0x13a0000(proc, 0)): `+0x3a8` bit 3 |= 0x11386e0(TM); candidate cleared.
4. `+0x3a7` bit 6 and 0x13a0000(proc, 1): 0x11a0420 (anim transition) with the 0x28cc750 / 0x28cb900 blend.
5. !`+0x3a7` bit 6 and 0x13a0fd0(proc): TM `+0x170` (0x1108b50)(0.2) sets `+0x3a5 |= 4`; else with
   `+0x3a8` bit 3 TM `+0xe0` TM_TransitionJump (0x1105420)(0.2, -1, flag 1); else TM `+0x6d8` (0x112e540,
   LedgePath perch)(entity `+0x1d4`, (0x139ffc0 << 5) + 3, `+0x1d8`) sets `+0x3a5 |= 1`.
6. !(1 >= slow time `+0x330`): TM `+0xb0` (zero vector, 1, 0), returns 0.
7. Candidate air exit: TM `+0xe0` TM_TransitionJump (0.2, -1, 0).
8. Then the launch jump block (section 3).

These exits call transitions owned by other states (jump, air, perch); the point launch specific part is
the order and the conditions above.

## 4. Other driver functions

**OnEnter 0x13a5300** `(this, TransitionData* td)` (high, ported in `port/launch/enter.cpp`, test
`launch_enter`). In order:
1. StateDriverBase::vf11 0x3678b70. `+0x3a0 = td+0x7c`. Flag bytes from td: `+0x3a9` bits 0-6 from
   `td+0x82` (bit 0 = bit 0, 1 = bit 2, 2 = bit 1, 3 = bit 4, 4 = bit 3, 5 = 5, 6 = 6), bit 7 = `td+0x83`
   bit 3; `+0x3a5` bit 7 = `td+0x84` bit 2, bit 6 = `td+0x84` bit 1, bit 3 = `td+0x83` bit 2, bits 0-1
   cleared; `+0x3a7` bits 3-4 cleared, bit 1 = `td+0x84` bit 3 or `td+0x85` bit 1, bit 2 = `td+0x84` bit 3,
   bit 7 = `td+0x85` bit 0, bit 6 = `td+0x84` bit 6 (then `+0x3a8` bit 6 cleared, bit 5 set);
   `+0x3aa` bit 0 = `td+0x38` vector nonzero (ucomiss: NaN counts as zero); `+0x3a8` bit 4 kept only
   if `+0x3a9` bit 5 is clear. `+0x384 = td+0x81`, `+0x371 = td+0x80`, `+0x390 = 1e30`, `+0x36c = -1`,
   `+0x37c` (8 bytes) = 0, `+0x184..+0x1ac` = 1e30, `+0x1b0` (byte), `+0x1bc`, `+0x3a4` = 0,
   `+0x334 = td+0x5c`, `+0x2e0 = td+0x50` (8 bytes), `+0x1d4` = id of the handle `td+0x24` (0x34d2e50),
   `+0x1d8 = td+0x58`, `+0x25c` = id of `td+0x48`.
2. 0x13abe50: `+0x1dc` = world matrix without scale of entity `+0x1d4` (0x28a8970 + 0x3967b0; identity
   when missing), `+0x21c` = Inverse (0x3118560); the same for `+0x25c` at `+0x260` / `+0x2a0`. Also
   called every frame by the driver update (0x13a8b30, 0x13a9610, 0x13abc20).
3. `+0x3aa` bit 2 = the two entities share a nonzero root (0x35357e0). With the target's LedgePath
   component: `+0x3a5` bit 4 = Flags bit 16, or `+0x3a9` bit 0, or `td+0x83` bit 7; `+0x3a6` bit 1 =
   Kind != 0, bit 2 = Flags bit 7. The launch sound 0xe0be6e9d plays when
   `(!(TM+0x7ff bit 2) || TM+0x7ff bit 4) && !(TM+0x7c4 bit 2)` and (`+0x3a6` bit 0 or Flags bit 15);
   otherwise `+0x3a5` bit 5 = !`+0x3a5` bit 4 && !`td+0x84` bit 4.
4. `+0x338` = hero position, `+0x30c..+0x323` = 0, `+0x370 = 0`, `+0x324 = 1`, `+0x388 = 1e30`,
   `+0x39c = 0`, `+0x394 = P.MaxExitAngle (+0xc0)`, `+0x372 = +0x3a5 bit 5 ? 2 : 0`. With a
   CustomPointLaunch component (ClassInfo 0xb1f88f0): `+0x1b8 = c+0x1c`, `+0x394 = c+0x94` when >= 0,
   `+0x3aa` bit 0 |= 0xf98190(c) != 0, `+0x372 = 1` when `c+0xa0 == 1`.
5. `+0x3a8` bit 6: 0xf32fd0(tracker, 1) and tracker `+0x76e |= 0x10`. vf28 0x13a8aa0
   (`!(+0x3a5 bit 5) && td+0x81 == 0`) sets `+0x3a8` bit 7. Hero `+0x60` vf+0x50(0x26, 2, 0).
   `+0x32c` = HeroMoverManager vf26 0x350bac0(0.2, 1, 0) (0 without a mover), `+0x2f4 = TM+0x7a8`
   (0x1136cd0), `+0x300..+0x30b = 0`.
6. `+0x3a7` bit 4: after 0x144c390(owner) when `+0x3a7` bit 2 is still set; else when `td+0x81` is 1 or 2,
   `TM+0x7ff` bit 2, or `TM+0x801` bit 6.

**Batch B 0x13a8b30** (medium): IssueDodgeClearTest (sphere radius 0x3f733333 at hero + (0,1,0),
handle `+0x1c4`), Update 0x13aa320 (not read), 0x13abe50.

**OnExit 0x13a6ba0** (medium): camera cleanup, releases `+0x37c`; plays ExitCameraShake (`P+0xd4`)
or ExitCameraShakeMax (`P+0xec`) when `+0x39c` is 1 or 2; reward FX from HeroTraversalConfig
`+0x1f58..+0x1f6c`.

## 5. Processor: zip flight toward the point (medium, from the old note)

Batch A 0x139e0e0: vf32 0x139c090(dt) per-phase motion, vf35 0x139caf0 anim parameters, vf34
0x139c7c0 phase changes, vf33 0x139c5c0 play rate. Phases (`+0x480`, values are record offsets):
`+0x484` intro, `+0x48c`, `+0x494`, `+0x4a0` flight, `+0x4b8`, `+0x4c4` planted, `+0x4d8` launch window
(minimum times `+0x4d0`, `+0x4dc`), `+0x4e4`. `0x13a0000(p, check)`: phase is `+0x4c4` or `+0x4d8`
(time-in-phase gates when `check`); `0x13a0090`: intro group; `0x13a0500`: can launch.

Batch A 0x139e0e0 per processor with `+0x25` bit 0 set and bit 1 clear: vf32(dt * `+0x18`), vf35(`+0x480`),
vf34(), vf35(new phase) again when vf34 changed `+0x480`, vf33(); then the `+0x100` entity's component
(ClassInfo 0xae9d900) gets 0xba4e20(comp, hero id). Processor vtable 0x5464540: vf32 +0x100 0x139c090, vf33
+0x108 0x139c5c0, vf34 +0x110 0x139c7c0, vf35 +0x118 0x139caf0, +0x148 0x139d2b0 and +0x150 0x139d570
(the two arrival handlers). Phases are anim class hashes: `+0x480` = the current one, compared with the
phase slots `+0x484` (intro), `+0x48c`, `+0x494`, `+0x4a0` (flight), `+0x4b8`, `+0x4c4` (planted), `+0x4d8`.
0x139ffd0 = `+0x513`. 0x13a0090 (intro group) = phase in {`+0x484`, `+0x48c`, `+0x4b8`} or (`+0x494` and
!`+0x4e8`).

vf34 0x139c7c0 (phase change). g = `[+0xf0]+0x50` (anim graph); `t` = LayerTime(0) (0x28cc750);
`done` = `!(g+0xa0 & 1) || (g+0xa8 & 1)`.
1. `+0x4e1` and phase != `+0x4d8`: `h = 0x28cc260(g, 0x5398d53b)`, `s = h == 0xb5f3b93b`; when `s !=
   +0x4e0`: alt = `+0x4d8` in {0xa3d840c8, 0x248b8f92}; new = s ? (alt ? 0x248b8f92 : 0xedc42226) :
   (alt ? 0xa3d840c8 : 0xfbb8c77e); if new != `+0x4d8`: `+0x4d8` = new, 0x139e770; `+0x4e0 = s`.
2. phase `+0x484`: done or t > `+0x488`: 0x13a1af0. phase `+0x48c`: done: 0x13a1af0. phase `+0x494`: when
   done or (`+0x4e8` and !`+0x504` and !`+0x505`): `+0x4b8` == 0: StartFlying; else Request(`+0x4b8`, -1),
   SetInstanceFlag 0xb9381d66 and 0x9de5bef1 on its instance, phase = `+0x4b8`. phase `+0x4b8` and done:
   StartFlying. phase `+0x4a0` and done: message 0xd351d5b3 (0x2a3eea0, list 0xbb51c20, hero id; +0x138 =
   `+0x100`, flags |= 0x200); with `+0x50b` and ((0.05 > `+0x4cc` and !`+0x509`) or (`+0x4c4` == 0 and
   `+0x4d8` != 0)): vf+0x150, else vf+0x148. Else phase `+0x4c4`: !`+0x509`, `+0x50b` and t >= `+0x4cc`:
   vf+0x150.

vf32 0x139c090 (per-phase motion, dt): `+0x438 = 0`; if `+0x460 > 0`: `+0x460 -= dt`, at or below 0
0x139e660. By phase: `+0x484`: `+0x4ff` ? 0x13a3e40(dt, &T (vf+0xc0), basis from the target forward's XZ,
0, `+0x4c0`) : 0x13a4630(dt). `+0x494` / `+0x48c`: `+0x504` ? 0x13a4630 : `+0x505` ? 0x13a4310(dt, 0) :
0x13a2330(dt). `+0x4b8`: `+0x500`: 0x13a4310(dt, 1); else !`+0x4ff`: 0x13a4630; else `+0x484` != 0: 0x13a4310(dt, 1);
else 0x13a3e40 (basis from the hero-to-target XZ). `+0x4a0`: `+0x2e8` == 0 ? FlightUpdate 0x13a4b10 : TimeInPhase > `+0x4a8` ?
0x13a3a90(dt, 0) : TimeInPhase < `+0x4ac` ? 0x13a29a0(dt) : (0 >= `+0x4b0` and `+0x2e8` != 2) ? curve
motion over `+0x248` (0x32d1dc0, 0x32d21a0 with the layer time and duration) and Move : 0x13a2eb0(dt).
Other phases: FlightUpdate.

vf32 as ported (port/launch/proc.cpp PhaseMotion, launch_proc): vf+0xb0 0x1398fd0 copies `+0x1f4` (Target);
vf+0xc0 0x139b230 = Mat4_Mul(PlantedWorld `+0x3c4`, `+0x304`, the plant snapshot's copy of `+0x104`). The
intro Align basis is BasisFromDir(XZ of that matrix's row 1, (0,1,0)); the `+0x4b8` Align basis uses the
hero-to-target XZ direction. Fly phase with `+0x2e8` != 0: TimeInPhase 0x3673d20(p, 0); `> +0x4a8` (1e30 at
entry): 0x13a3a90(dt, 0); `< +0x4ac` (-1 at entry): 0x13a29a0; `0 < +0x4b0` (-1) or substate 2: 0x13a2eb0;
else the warp curve: SetFrame(BasisFromDirPos(hero pos, target row 2, hero row 1)), Update(&pos (0), &dir
(target row 2), target pos, target row 2, t = `+0x4a8`, dt), Move(pos - hero pos, dir, 0). The LayerTime and
LayerDuration calls before it (0x139c474, 0x139c47e) are unused. 0x139e660 (when `+0x460` reaches 0): with
`+0x500`, hero component 0xc22b210 setters 0x350c8e0 / 0x350cab0 / 0x350c7e0 / 0x350cbb0 with 3.0.
Sub-motions:
- Facing request 0x28c8f30(g, &fwd, &req) turns the hero immediately and rewrites `fwd`; Hold 0x13a4630 builds
  its mover basis from the rewritten fwd (dev/launch-17 frames 5969/5970), FollowRoot passes it to the Move.
- Align 0x13a3e40(p, dt, T, basis, a, b): t = LayerTime(0); layer root rotation lq = 0x28ccad0(g) `+4`; graph
  pose (`g+0x5b4` quat pq, `+0x5c4` pos v); T3 = T rows 0-2; C = Inverse(QuatToMat(lq) * T3) * basis (0x8a2460
  products, Inverse 0x3b4cd0(out, in)); f = |b-a| > 1e-4 ? Sat((t-a)/(b-a)) : t >= a ? (a < t ? 1 : 0.5) : 0;
  F = (QuatToMat(pq) * T3) * MatSlerp(I, C, f); position = v through T; mover +0x104 = F row 1, 0x3509be0,
  0x3514690(mover, position - hero pos, F).
- IntroFly 0x13a2330(p, dt): probes `+0x456` / `+0x45a` (0x2beead0, Coll_GetResult) hit: `+0x404..+0x40c` and
  `+0x41c`, `+0x420` = 0. `+0x438 = 1`. XZ speed h = robust |v.xz| + dt * `+0x41c` (>= 0); vy = v.y + dt *
  `+0x420`, clamped to <= 0 unless v.y >= 1e-4; new v = (h along v.xz, 0 + vy); disp = average * dt; facing =
  hero-to-target XZ (target row 2 with `+0x510`), hero forward while TimeInState < 0.1; Move(disp, facing, 0).
- FollowRoot 0x13a4310(p, dt, flag): vel = graph root velocity `g+0x54c` in hero axes; with `+0x512` in phase
  `+0x4b8`: -|v| * target row 2. facing = hero-to-target XZ, request {facing, flag}; MoverStandard_Move
  0x35145b0(mover, &vel, &facing, request result, 0).
vf34 0x139c7c0 details: 0x139e770(p, clip) = 0x28ce180(g, &h, clip, 0), instance 0x28b6720(h): `+0x4dc` =
max(EntityConfig_Range(hero, inst, 0x3bff28c9), 0), vf+0xf8 (empty in the base vtable 0x5464540; the
derived HeroStateZipToVent 0x546ae58 overrides vf+0xb0, +0xf8, vf32, vf33, vf34); 0x28cc150(g, h). The state's
OnEnter (vf11 0x1399e70) calls 0x139ed80, which ends in a tail call of vf33 (SetRate returns to 0x139a28c).

Motion warp (engine code, proc `+0x248`; also used by ~40 other states, e.g. pedestrians, 0x11dfcb0,
0x121dcb0, 0x12f8d00). The flight follows the clip's root motion, warped onto the target:
- Root motion of a clip instance: 0x28cbdd0(comp, inst, out, t0, t1) (leaf, no .pdata): out `+0x10 = 1`,
  `+4..+0xc`, `+0x14..+0x1c` = 0; t0 = max(t0, 0); e = inst `+0x400` - 1e-4 (0x38d1b717); `|t0 - t1| > 1e-4`:
  t1 = fmin(e, t1) else t0 = t1 = fmin(e, t0); tail-calls 0x28d79e0(inst, out, t0, t1): 0x2010-byte stack
  allocator 0x2920c00 (name 'Perf' / 'UserPose' / the instance's clip name), 0x28db610 evaluates the
  instance between t0 and t1, 0x2936380(out, alloc, 2) extracts the root delta, 0x2920b00 releases.
- Init 0x32d1340(W, hero, inst, flag r9b, cfg = arg5, ...): no hero: return. W `+0` = hero handle, `+4` =
  hero component 0xba9e3a0 `+0x1c`, `+8` = inst `+0x42c` (clip). `+0x6c..+0x74 = 0.1`, `+0x78` =
  0x3db2b8c2 (5 deg). Clip config (cfg, or EntityConfig_Begin(hero, inst, 0, 1e30)): `+0x4c` 0x3425fd39,
  `+0x50` 0xa2db0e32, `+0x54` 0x7452c742, `+0x58` 0x654cd1bc (windows, -1 = absent; when only one pair is
  given it is copied to the other); then -1 becomes 0 for `+0x4c`/`+0x54` and inst `+0x400` for
  `+0x50`/`+0x58`. `+0x7c..+0x98 = -1`, `+0x9c` = flag, `+0x9d = 0`, `+0x9e = 1`, `+0x9f = 0`. Component
  0x29bd7b0(W+4) present: whole-clip root delta 0x28cbdd0(comp, inst, &d, 0, inst `+0x400`), translation
  scaled per axis by the hero's `[hero]+0x70` (default 0x837c650), `+0x5c..+0x64` = it, `+0x68` =
  0x3127b50(RotateVector(d.q, (0,0,1)), (0,0,1)) (turn angle); else `+0x5c..+0x6b = 0`.
- SetFrame 0x32d1dc0(W, M): W `+0xc` = M, W `+0x9d` = 1. The point launch sites (0x139c4b5 in vf32
  0x139c090, 0x13a2e03 in 0x13a2d40) call it with a BasisFromDirectionPos frame right before the update.
- Update 0x32d21a0(W, out pos, out facing, in pos, in facing (stack +0x28), t (+0x30), dt (+0x38)):
  0x32d16f0(W, S, t) false: outputs = inputs. Else dtc = S `+0x270` * dt, pos = 0x32d22b0(W, p, S, dtc),
  facing = 0x32d1e80(W, facing, S, dtc). Ported: port/launch/warp.cpp WarpUpdate.
- Sample 0x32d16f0(W, S, t) (S = 0x274-byte state, zeroed): false without the hero (0x28a8970(W)) or the
  clip instance (W `+8`). S `+0` = M, S `+0x40` = InverseRigid(M), M = W `+0xc..+0x4b` when W `+0x9d`, else
  the hero world matrix with rows 0..2 divided by the hero scale (`[m]+0x70/+0x74/+0x78`, 1/s or 0 when
  s <= 0; identity without a matrix). now = inst `+0x3f4` * inst `+0x400` (S `+0x26c`), S `+0x270` = inst
  `+0x404`; S `+0x170` = fmax(fmin(t - now, W.Window[1] - now), 0), S `+0x1ec` = same with Window[3], S
  `+0x268` = fmax(t - now, 0). S `+0x80..+0xf7` = hero component `+0x538..+0x5af` (root pose; `+0x94..+0x9c`
  times the hero scale). q0 = identity; now > 0: d = 0x28cbdd0(comp, inst, 0, now), q0 = 0xf4c690(S+0x84,
  conj(d.q) / ((y^2 + x^2) + (w^2 + z^2))). Then 0x32d0f90({comp, inst, hero}, out, t0, t1, &q0) for
  S `+0x1f0` (now, max(now, t)), S `+0xf8` (a, max(fmin(Window[1], max(now, t)), a)) with a = max(Window[0],
  now), S `+0x174` (b, max(fmin(max(now, t), Window[3]), b)) with b = max(Window[2], now). Returns true.
- 0x32d0f90({comp, inst, hero}, out, t0, t1, &q0): d = 0x28cbdd0(comp, inst, t0, t1) (out `+4..+0x13`
  quaternion, `+0x14..+0x1c` translation); out (0x7c bytes) `+0` = 0, `+4` = d.q, `+0x14` = Rotate(d.t *
  hero scale, q0), quaternion slots `+0x24`, `+0x40`, `+0x5c` identity (w at `+0x30`, `+0x4c`, `+0x68`), rest 0.
  So every root motion input of the warp is RootDelta(inst, t0, t1) = 0x28cbdd0.
- Translation warp 0x32d22b0(W, out, p, S, unused, dtc) (read instruction by instruction; t below is dtc):
  L = p * S.Inv (S `+0x40`). W `+0x9f`: heading turn, q = QuatFromTo(XZ dir of the window translation S
  `+0x10c` (of the root pose translation S `+0x94` when that is all zero), XZ dir of L) ((0,0,1) when the XZ
  length is 0), M' = QuatToMat4(q) * S.M, L = p * InverseRigid(M'). e = L - (S
  `+0x94..+0x9c` + S `+0x204..+0x20c`). k = 0 per axis unless !(S.now < Window[0]) and now - t <
  Window[1]: k_i = 0x32d1120(W, pose_i, pose_i + win_i, S `+0x170`, t, W `+0x6c+4i`, W `+0x5c+4i`) (win =
  S `+0x10c..+0x114`). d_i = k_i * e_i, clamped to +-|pose_i| * W `+0x88+4i` when that is >= 0 and to +-t *
  W `+0x7c+4i` when that is >= 0. r = pose + d; W `+0x9e`: r_i keeps the sign of pose_i (max with 0 /
  min with 0). L_i >= 0: x_i = fmin(fmax(L_i, L_i - whole_i), r_i), else fmax(fmin(L_i, L_i - whole_i),
  r_i). out = x * M' (rows; translation added last).
- Axis factor 0x32d1120(W, a, b, rem, t, lim = W `+0x6c+4i`, c = W `+0x5c+4i`) (leaf, no .pdata): when
  !(lim < |c|) (the clip barely moves on this axis): rem > 0 ? fmin(t / rem, 1) : (W `+0x9c` ? 1 : 0); else
  |b| > 0 ? fmin(|a / b|, 1) : (W `+0x9c` ? 1 : 0). In 0x32d22b0, a = pose_i and b = pose_i + win_i.
- Turn warp 0x32d1e80(W, out, facing, S, unused, dtc): fwd = S.M row 2; cur = 0x3127b50(facing, fwd); end =
  0x3127b50(Rotate(fwd, 0xf4c690(S `+0x84`, S `+0x1f4`)), fwd); d = end - cur wrapped to [-pi, pi) with
  floor(d * 0x3e22f983 + 0.5) * 0x40c90fdb. pose, win = angles of QuatToAxisAngle(S `+0x84`), (S `+0x178`).
  k = 0 unless !(now < Window[2]) and now - dtc < Window[3]: k = 0x32d1120(W, pose, pose + win, S `+0x1ec`,
  dtc, W `+0x78`, W `+0x68`). r = k * d clamped to +-|pose| * W `+0x98` (when >= 0) and +-dtc * W `+0x94`
  (when >= 0). out = XZ direction (scaled by the larger of |x|, |z| first, y = 0) of 0x3129560(Rotate(fwd,
  S `+0x84`), r).
- Helpers: 0x3127b50(a, b) = Acos(clamp((a.y*b.y + b.x*a.x) + b.z*a.z)) * (0 <= b.x*a.z - a.x*b.z ? 1 : -1);
  0xf4c690(a, out, b) quaternion product a*b; 0x3129560(out, v, ang) rotation about +Y with SinCos:
  (v.x*c + v.z*s, v.y, v.z*c - v.x*s).
- Init 0x32d1340 pairing, exactly: when Window[0] and [1] are absent (-1, unordered compare) and [2] or [3]
  is present, [1] = [3] and [0] takes [2]; when [2] and [3] are absent and [0] or [1] is present, [3] = [1]
  and [2] = [0]. Then -1 (ordered) becomes 0 for [0], [2] and the duration for [1], [3]. W `+0xc..+0x4b`
  is not touched. All of the warp is ported in port/launch/warp.cpp (tests/launch/warp_test.cpp).
  re/lift_msm2.py runs engine-world's lift.py on the MSM2 image (only for functions with a .pdata entry;
  its instruction subset does not cover 0x32d0f90).

vf33 0x139c5c0 (play rate, SetRate 0x28ce590(g, rate, 0) at the end; default rate 1):
- inst = layer 0 instance (Handle_Get(g+0x70), EntityRegistry_Lookup); dur = LayerDuration(g, 0);
  t = inst ? dur * inst `+0x3f0` : 0; rem = fmax(dur - t, 0); tt = vf+0xa0() (time to target).
- current `+0x494` or `+0x48c`, with !`+0x504` and !`+0x505`: c = current is `+0x494` and t > `+0x49c`.
  !`+0x4e8` and !c: rate = (`+0x490 + +0x49c`) / `+0x498`. Otherwise ZipSpeedSetup, x = rem + 0.33
  (0x3ea8f5c3); rate = x / tt unless tt >= x or tt < 0.001 (or NaN).
- current `+0x484`: 1.5. `+0x4c4`: `+0x50d` ? 1.35 (0x3faccccd) : 1.
- current `+0x4a0`: `+0x2e8 == 0`: unless t < `+0x4ac` or tt < 0.001, rate = fmax(rem / tt, 0.15)
  (0x3e19999a); `+0x2e8` 1 or 2: rate = `+0x2fc`.

vf35 0x139caf0 (phase; ported by anim as anim::ZipAnimVars, test anim_zip) sets the clip blend variables (SetVar 0x28cebc0 on g = `[+0xf0]+0x50`):
1. T = vf+0xb0, H = hero world matrix (rows r0..r2, pos); d = T.pos - (H.x, H.y + 1.25, H.z);
   `l_i = (r_i.y*dy + r_i.x*dx) + r_i.z*dz` for i = 0, 1, 2.
2. yaw = Sat(Atan2(l0, l2) * 0x3e22f983 + 0.5) (constant 1/2π); horiz = robust |(l0, l2)| with
   `m = max(|l2|, |l0|)`, `s = l2'^2 + l0'^2`, 0 at m <= 0; pitch = Sat(Atan2(l1, horiz) * 0xbea2f983 + 0.5) (-1/π).
   `+0x508` set: yaw = 1 - yaw.
3. `+0x510` set: yaw < 0.25: k = Sat(yaw*4), yaw = ((1 - k) + 1) * 0.25, pitch *= k; yaw > 0.75:
   L = LinearStep(yaw, 0.75, 1), yaw = 0.75 - L*0.25, pitch *= 1 - L.
4. SetVar 0x9de5bef1 = pitch, 0xb9381d66 = yaw.
5. late = phase is `+0x494`, `+0x4b8` or `+0x48c`. When late, or (current `+0x480` == fly `+0x4a0`,
   `+0x2e8 == 0` and Distance(H.pos, T.pos) > 4): e = (H.x, H.y + 1.25, H.z) - T.pos, r = Sat(Len(e) /
   (`+0x434 + +0x424`)) (Len: `m = max(max(|z|, |y|), |x|)`, `(y'^2 + x'^2) + z'^2`); SetVar 0x9d1aea3d =
   pitch < 0.5 ? powf(Sat(pitch + pitch), 1.25) * 0.5 : (powf(Sat(((pitch - 0.5) + pitch) - 0.5), 0.8) + 1)
   * 0.5; late: SetVar 0x8f07d7bd = r.

0x13a1af0 (intro -> next clip): next = `+0x494` from `+0x494` or a nonzero `+0x48c`
(then `again` = 1); from the intro next = `+0x48c` when nonzero, else `+0x494`. Request(next, -1), with
`+0x505` and !`+0x506` SetInstanceFlag 0xb9381d66; phase = next; `again`: return. Otherwise (leaving the
intro), mover = `[+0xf0]+0xf8`: `+0x504` with `+0x4ff`: 0x13a0430, mover `+0x154 |= 1`; `+0x504` or
`+0x505`: `+0x418 = +0x40c = 0`, `+0x41c = -3`, `+0x420 = -20`, return. Else `+0x404 = +0x410` = mover
vf+0x80(1) velocity; d = T.pos - hero (T = vf+0xb0), its XZ direction (robust normalize); with `+0x502` and
the tracker: `+0x404 += 4 * tracker+0x104` (3D), `+0x410 = +0x404`. Then (v = `+0x410..+0x418`, f = `+0x498`, dir = d's XZ direction from
`m = max(|dx|, max(|dz|, 0))`, robust forms throughout):
- distXZ = |d|xz, speedXZ = |v|xz (`m = max(|vz|, |vx|)`), vd = v's XZ direction (`m = max(max(|vz|, 0),
  |vx|)`, unnormalized at m <= 0); `A = (fmin(speedXZ * f, distXZ * 0.75) - 2.5) * fmax(dir.x*vd.x +
  vd.z*dir.z, 0) + 2.5`.
- dist3 = Len(d) (`m = max(max(|dy|, |dz|), |dx|)`). ZipSpeedSetup when `dist3 < 1.5` (or NaN), or when
  `dist3 < 8`, n = Normalize(d), `dot = (vx*n.x + vy*n.y) + vz*n.z` and `(dot > 1 ? dist3/dot : 1e30) < 0.4`.
- `+0x41c` = `(speedXZ - 1.5f) * f >= A` ? `((A - f*speedXZ)*2) / (f*f)` : -3.
- x = fmin(0x35139b0(mover), mover `+0x6e0`); `lo` = x >= 4 ? `-1 - 2*LinearStep(x, 8, 30)` : 0. mover `+0x6dc`
  above 0 (or NaN): `+0x420 = 0`. Else with `e = (vy - 10f) * f`: e > 3: `+0x420 = ((3 - vy*f)*2)/(f*f)`;
  !(e >= lo): `+0x420 = ((lo - vy*f)*2)/(f*f)`; else -20.

Arrival handlers (vf34 at the end of the flight clip):
- vf+0x148 0x139d2b0 (planted): Request(`+0x4c4`, -1), phase = `+0x4c4`; `+0x3c4..+0x403` = Mat4_Mul(hero
  world matrix, `+0x144`); `+0x300..+0x383` = `+0x100..+0x183` (target handle and data snapshot);
  `+0x439 = 1`; message 0x4e1801ad (0x2a3eea0, list 0xbb51c20) to the target entity id, and with a
  CustomPointLaunch component (0xb1f88f0, entity via 0xf981d0) 0x2a3f080 to that entity too.
- vf+0x150 0x139d570 (straight to the launch window): Request(`+0x4d8`, -1), phase = `+0x4d8`, then
  0x139e4c0: target root checks (0x35357e0, 0x35139d0, 0x3534390), bendable line component notify
  (0xba40e0), `+0x439 = 0`.

StartFlying 0x13a12f0 (g = anim graph, kind = LedgePath `+0x87` of entity `+0x100`, else 0):
1. Restart(0) (0x28cb150). kind 8 / 7: 0x28ce990(g, 0x4548da6, 0xc5de725a / 0xa3460509).
2. `+0x4fd` or `+0x4fe`, with the tracker `[+0xf0]+0x250`: its LedgeRef (`+0x54`, 0x44 bytes) entity's
   component 0xae9d900 gets 0xba40e0(comp, hero id, ref t, 0.5 * `[comp+0x390]+0x48`, 0.7, 1, 0, 0, 0).
3. Request(`+0x4a0`, -1); no instance: return. phase = `+0x4a0`, `+0x4a4` = instance `+0x400`,
   0x32d1340(`+0x248`, hero, instance, 0, 0) (curve motion from the clip), ZipSpeedSetup 0x139f910.
4. !`+0x50a` and `+0x50b`: LedgeRef SetRef(handle of `+0x100`, t = `+0x234`), 0xf32d30(tracker, &ref),
   `+0x50a = 1`.
5. `+0x460 = 0.1`; 0x28ceaf0(g, 0x65df552d, 0); `+0x4fe`: 0xf32780(`[+0x10]`).
6. Substate `+0x2e8` not 1 or 2, with `+0x454`: T = vf+0xb0 (rows r0..r2, pos); d = hero - T.pos over XZ,
   divided by its XZ length (robust, `m = max(max(|z|, 0), |x|)`) when that is > 1; local offset
   `+0x448 = (r0.x*dx + r0.z*dz, r1.z*dz + r1.x*dx, dz*r2.z + r2.x*dx)`. Substate 1 or 2: L = Len(T.pos -
   hero pos); k = L >= 1e-4 ? `+0x4b4` / L : 2; `+0x2fc = fmin(fmax(1 - (1 - k)*0.5, 0.6), 1) * +0x2f8`.
7. Flags in `+0x4f8` mirrored to `[+0xf0]+0xa8` (vf+0x50 set, vf+0x58 clear): 0x80000 = `+0x503` and kind
   not 0, 2, 3; 0x100000 = `+0x503` and kind 2 or 3; 0x4000 = `+0x50c`; 0x10000 cleared. Hero component
   0xc0db720: RTPC "CHR_HERO_timeToLedge" (0x13458acf) = vf+0xa0.

ZipSpeedSetup 0x139f910 (high):
```
d = target - hero; dist = |d|; dirN = d / dist
t = Ramp(dist, P.YankRangeNear, P.YankRangeFar)
vs = (1 - Sat((dist - 4) * 0.125) * |dirN.y|) * (1 - P.YankSpeedVertScale) + P.YankSpeedVertScale
cap = lerp(P.YankBonusCapNear, P.YankBonusCapFar, t) * vs
in = |(+0x404, +0x40c)|
speed = in < cap ? min(vs * lerp(P.YankBonusNear, P.YankBonusFar, t) + in, cap) : in
speed = max(speed, lerp(P.YankSpeedMinNear, P.YankSpeedMinFar, t) * vs)          -> +0x424
dt' = Ramp(speed, P.YankDragInMin, P.YankDragInMax)
dt' >= 1e-4: +0x428 = lerp(P.YankDragMin, P.YankDragMax, dt') * (1 - |dirN.y|), +0x430 = P.YankDragInMin
else: +0x428 = +0x430 = 0
+0x42c moving-target offset; +0x434 = 0x139e910 intercept speed (target moving >= 6 m/s)
```

Flight per frame 0x13a4b10 (substate 0): `+0x424 = max(+0x424 - dt*+0x428, +0x430)`; target =
`T.pos` (+ BendableLine offset via handle `+0x100`, + local offset `+0x444` through the rotation
scaled by `Sat((ty - hy - 2) * 0.166667)` when `+0x454`); `+0x42c` reduced for a moving target;
`step = fmin((+0x434 + +0x424 - +0x42c) * dt, dist)`; `disp = dir * step` -> Move 0x119e880. No
gravity: a straight line at `+0x424` m/s that stops exactly on the point.

## 5b. Processor OnEnter vf11 0x1399e70 `(proc, td)` (ported: `port/launch/proc_enter.cpp`, test `launch_penter`)

Order: State_OnEnter 0x3673ab0; `+0x300 = HandleId(td+0x48)`, `+0x100 = HandleId(td+0x24)`; LocalPoint,
ForcedFacing, Bone, LedgeT, LedgeOffset and the 8 clip ids from td `+0x2c..+0x7c`; flags from td
`+0x82/+0x83/+0x84` (`+0x504 = !+0x505 && (F82 & 0xfe || F83 & 1)`); Substate = td `+0x81`; `+0x244` =
hero component 0xb262970 `+0x1c`; Planted = 0; vf26, vf44, vf43, vf27; 0x119f190 (platform);
`+0x514` = both entities have the same nonzero mover 0x35357e0; ObjFlags from F82 (4, 0x80 -> 0x80000;
2 -> 0x100000; 0x20 -> 0x4000; 0x40 -> 0x14000) and `[[p+0xf0]+0xa8]` vf+0x50(flags); hero signal
vf+0x50(0x27, 2, 0); 0x119e1c0; `+0x50f` = mover `+0x154` bit 18 (cleared); 0xf32d80; 0x139ed80;
CustomActor; messages 0xd95f02d8 / 0x80ed63d4; LiftFeet with `+0x500`; vf30; `+0x501`: tracker flag;
0xba4e20 on the path component; hero component 0xb255cb0 vf+0xa0.

- vf26 0x139b260: TargetWorld = entity world 0x3967b0 (identity without), TargetInv = Inverse. With the
  path component 0xae9d900: LocalPoint = PointWorld(curve, LedgeT) rotated by TargetInv's 3x3 only (no
  translation), TargetLocal row 3 = (LocalPoint, 1). Same world/inverse for `+0x300` into `+0x304/+0x344`.
- vf44 0x139e040: PlantedWorld = PlantedHero * PlantInv.
- vf43 0x139d5d0: no entity: Target = BasisFromDirPos(LocalPoint, ForcedFacing, Y). Entity with a curve
  and LedgeT != 1e30 (NaN counts as 1e30): ledge point + LedgeOffset * dir, dir = hero forward minus its
  component along the entity up W.r1, or with `+0x4ff`/`+0x500` the XZ direction of hero row 1/2
  (`|y| < 0.7`) negated when the ledge is 0..0.5 ahead of it; with the hero-to-ledge vector across the
  up longer than 0.01, dir = Norm of it, or LedgeFacing `+0x43c` when that is not all-zero (0x13a5190,
  1e-4); basis up = W.r1. Otherwise row 3 = LocalPoint through TargetWorld with translation. Then
  CustomPointLaunch (not ported) and ForcedFacing (rotated by TargetWorld, projected off the up). TargetLocal
  = Target * TargetInv. The bone locator branch (Bone >= 0, component 0xc24ffc0, 0x36a8730) is not ported.
- vf27 0x139b4d0: WorldPoint = (TargetWorld row 3 + LocalPoint) rotated by TargetWorld (the translation is
  rotated too), WorldFacing, Target = TargetLocal * TargetWorld, PlantedHero = PlantedWorld * PlantWorld,
  ExitDir = ExitDirLocal rotated.
- 0x139ed80: field defaults (IntroTime 0.3/0.4, `+0x49c`, FlyMaxT 1e30, EventTime 0.1, RangeTime 0.15,
  EventMode 3 or 1), Restart, graph bools 0xe205dc76/0x65df552d, then per clip (instance 0x28b6720 of
  0x28ce180): Intro2 duration -> `+0x490`; Intro range 0x3bff28c9 -> IntroMaxT; Approach2 duration and
  range 0x54638a5f (else 0.9 duration) -> AlignEnd; Fly duration -> ZipTime, ranges 0x430d2232 (< 0: 0.1),
  0xafea2dde, 0x4ca735f3, 0x3425fd39, root length 0x28cbd40 -> `+0x4b4`; Planted duration, ranges,
  PlantMinT 0.01 or event 0x9716c2cb time with its payload window clip. "Missing range" tests are `jae`
  (NaN takes the fallback). vf29 0x139b950 on Intro2/Approach/Approach2/Fly: event 0xc2b52c3b (time,
  payload +0x138 mode, +0x164 data) and range 0x430d2232. Window min 0x139e770; event/range clip
  defaults; Restart; ZipAnimVars; IntroStart, IntroNext or StartFlying (+ ArrivePlanted); tail PlayRate.
- 0x13a1060: Request(PhaseIntro, -1); m = PlantedWorld * PlantWorld; yaw var 0xddb2b88c = Sat(angle
  from -Y to m.r2, 2pi - it when m.r2 is behind BasisFromDir(XZ of m.r1)) * 1/2pi); with `+0x4ff`
  "Surface_Angle" 0xc725ab73 = (Sat(1 - atan2(m.r1.y, |m.r1.xz|) * 2/pi) + 1) / 2.
- vf30 0x139baf0: with ForcedFacing zero and (`+0x500` or `+0x4ff` with PhaseIntro), a curve longer than 1
  and the ledge point less than 2 m from the hero on XZ (d): n = XZ normal of the curve tangent (through
  the curve matrix), flipped to face hero row 2 (`+0x500`) or row 1; u = Norm(d) (n when |d| < 0.003);
  along = |d . tangent|. If |d . n| < 0.5 and (along < 1 or |n . u| > 0.4): FaceTargetForward =
  RootBackward = UseTargetForward = 1, LedgeFacing = SlerpDir(-n, u, Sat((along - 0.5) * 0.4)), vf43
  again. Then if UseTargetForward is clear: UseTargetForward = pitch from the actor to Target row 3 *
  -57.2958 < -50 (`!(x >= -50)`).

## 5c. Facts the GTA host relies on (HostLaunch, `gta/plugin/src/msm2host/launch.cpp`)

- Clip queries: EntityConfig_Range 0x3257000 is 0x28d7820, the first event of payload type = tag over the
  instance, returning event `+8` (its time), -1 without one; the event lookup 0x3256dd0 returns the event
  (null without one). Both match `Graph::FirstEvent`.
- Event payloads are stack objects built by a constructor, then given the event's serialized members
  (vf `+0x50`, 0x309fe10, 0x30a38f0) when the event has a body. 0x9716c2cb: ctor 0x23cb450 (vtable
  0x5aa7090) zeroes `+0x138..+0x14f` and copies `+0x130` from the global 0xba80688; the window clip is `+0x144`, so an event without members
  gives 0 and keeps PhaseWindow. None of Peter's 5 such events has members. 0xc2b52c3b: ctor 0x20defa0
  zeroes `+0x140`, `+0x148`, `+0x170`, copies `+0x130` from 0xba461d0 and builds a sub-object at `+0x158` (0x30c85d0); `+0x138` (EventMode)
  is not set by the ctor; `+0x164` (EventData) lies inside the `+0x158` sub-object. Its members in the data:
  HandType (string enum), RopeConfig (string), OverrideLocation (object). Not decoded.
- 0x28cbd40 (ClipRoot, out `+0x14`): only its length is used (`+0x4b4`).
- Graph `+0xa0` bit 0 is set on every phase change; `+0xa8` bit 0 on the last call of each phase (the layer
  0 clip reached its end): LayerDone. (dev/launch-19/-20.)
- A PerchRecord Handle on a LedgePath is the ledge entry handle: entity id = w[0] = path index + 1, w[1] = 0.
- Base OnEnter 0x3678b70: `+0xe8 |= 4; +0xe9 = td+0x21; +0x100 = td+0x21`. Processor State::OnEnter 0x3673ab0
  only does `+0xe8 |= 4`. CurveLength 0x310ec80 = `samples ? samples[n-1] : 0`.
- Launch jump data: 0x12df2d0(data, 0x2c) sets the jump type `+0x91 = 0x2c` (type 0x2a would write 3 and
  `+0x94 |= 0x100`).
- Window clip 0xa3d840c8 (HandPlant_ToPerch): MSM2 with Peter reads WindowMinT 0.200 (dev/peter_swing_launch
  pr_rate +0x4dc from the OnEnter at 180 on), the AllowEarlyTransition time of Miles' clip 0x96aaf654; the
  extracted peter.tsag clips 0xd0a85eda / 0x86c51f75 carry no events, which gives 0. WindowEnd 0x13a0fd0 is
  tested before CanLaunch 0x13a0500 and leads to the TM ledge perch exit once TimeInPhase >= WindowMinT
  (or the layer is done) without a jump press (PressTimer sets `+0x509` in UpdateMotion and keeps it false).

## 6. Entry: TM_TransitionPointLaunch 0x111cb10 (ported: `port/launch/tm.cpp`, test `launch_tm`)

`TM_TransitionPointLaunch(TM, flags, arg3)` (HeroTransitionManager) runs every frame (hook `tm_pointlaunch`).
Inputs: TM `+0x6e0` hero matrix (rows right, up, forward, position `+0x710`), `+0x7c0` (bit 28 moving),
`+0x7c4`, `+0x7d0`, `+0x7ff`, `+0xa28` last frame; HeroPointerCache (`TM+0x658`) `+0x248` HeroPerchTargeting
(`+0xf9c` locked, `+0xf9d` has target, `+0xfb0` current target id, `+0x68` record via `0x10c0f10`),
`+0x250` tracker (`+0x328` speed), `+0x128` input (`+0xba86`, 0x34-byte slots at `+0xba88`: `+0x00` id,
`+0x1c` code, `+0x30` flags bit 1 = held), `+0x1c0` optional object. Structs: `launch_tm.h`.

Order (bit names are `flags` bits unless prefixed):
1. moving = TM+0x7c0 bit 28 or !(1e-4 >= tracker speed). moving and !bit4: 0. !has and moving: 0.
   Unless (has and moving): locked sets bit 0.
2. Once per frame: TM+0xa28 == frame counter 0xc10e708: 0; store it.
3. Record = 0x10c0f10 (null or type 0x10: 0; type 0x14: return TM vf+0x460(bit 0)). bit 10: record =
   0x1148210 (targeting+0x258 object).
4. Input: pass if (slot 0xe held and its id == record +0x9c) or (slot 4 likewise) or bit 10 or input+0xba86.
5. Entity of record +0x8c must exist with a LedgePath component (ClassInfo 0xb1f8b70); entity id =
   ((u16 +8 & 0x7ff) << 20) | (u32 +0xc & 0xfffff); == targeting+0xfb0 sets bit 0 ("same target").
6. If a slot id matched: button = 0x1048c50 (slot held and code 0x1e or 0x25); button: gate =
   0x1056720(TM+0x60, 0x775e96e1, 0.2) result, else gate = 0x1139300(TM, 0). !same and !gate: 0.
7. Need (!TM+0x7c4 bit 1 and LedgePath +0x87 == 2) or !TM+0x7c4 bit 0 or TM+0x658+0x1c0 present.
8. dist3, distXZ (robust lengths, max-abs order z, y, x) and dy from hero position to record +0xc4.
9. Ledge branch when ((TM+0x7ff & 0x14) == 4 and no CustomPointLaunch component, ClassInfo 0xb1f88f0) or
   LedgePath +0x78 bit 15. Needs !bit9, !moving, !bit20. Then:
   - TM+0x7d0 & 0x180000: hang launch (PointLaunch data, anims by dist3 < 10).
   - !bit1, !bit11, distXZ < 8.2, |dy| < 5: ScaledAnimToLedge (0xb238de0) with anim 0x532b6ea9 (distXZ < 2)
     / 0x70fc5ada, or when dy > 0: 0xd4dbb88f (distXZ < 1.5 and dy < 2) / 0xf70c8cfc.
   - distXZ > 20 or bit11 (after the first test failed on bit1 / bit11 / distXZ): far ledge launch
     (0x13a08d0 + 0x13a0740).
   - else near ledge launch: +0x70 by (target - hero) . forward >= -0.15.
10. Normal branch: moving or bit20: clear target (0x10c1e10: with Target.Selected `+0x18b`, LockId = Target.Id,
   Lock `+0xf9c` = 1, `+0xf94` = 0.5) if has, 0. Otherwise build the data: +0x24
   entity, +0x2c target in entity space (0x3535fd0), +0x58 record +0x94, flag bytes +0x82/+0x83/+0x84 from
   flags and TM+0x7d0 bits, +0x48 second handle, 0x13a08d0 anims, 0x13a0740, +0x64 = arg3 or +0x60, the
   near/close anim overrides (dist3 < 20 / < 10, distXZ < 5 / < 3, |dy| < 2), CustomPointLaunch overrides.
11. LedgePath +0x87 == 9: +0x58 = 1, +0x80 = 1, request HeroStateZipToWallCrack 0xb258c80; else request PointLaunch 0xb255bb0 and
   reset the targeting (0x10c4590: ForcedId `+0xfb0` = id) when same target. Sound 0x775e96e1 (button) / 0xcd07a28 unless the
   state machine +0xe38. Return 1.

Transition data (`PointLaunchTD`, 0x88, init 0x139e3a0): `+0x24` entity handle, `+0x2c` local target, `+0x44`
-1, `+0x48`/`+0x50` handles, `+0x58` (1e30), `+0x5c`, `+0x60`/`+0x64`, anim hashes `+0x68..+0x7c`, flag
bytes `+0x80..+0x85`. The driver OnEnter copies `+0x7c` to `+0x3a0` (0xd1f08899 default, tested by
ObstacleAdjust) and the flag bytes to `+0x3a5..`.

`0x13a08d0` picks `+0x68/+0x6c` (and `+0x60`, `+0x83 |= 0x60/0x20`) from `+0x82/+0x83` bits; for bit 0x20
(wall) it uses the hero up vector and the angles from straight down to the target offset projected off the
flattened up and side axes (< 45 and < 25 deg with hero forward.y < -0.1). `0x13a0740` sets `+0x70 =
0x7efc1e57` for 26 < distance < 44, the LedgePath +0x78 bit 18 anim triple, and `+0x70 = 0xb12571e8` for
wall launches facing down or `+0x83` bit 0.

Scoring configs (reflection): `ZipToPerchScoringPriorityCommonData`, `ZipToPerchScoringPriorityMode`
(AngleUp/Down/Side, Range*, Weight*), `ZipToPerchSharedConfig` (SharedHeroConfig `+0x90`),
`ZipToPerchSetup`. The TM test replays the 0x10c0f10 record. Ported HeroPerchTargeting parts: resolve
0x10c4190 + 0x14582a0 (`select.cpp`, `launch_select`), gather 0x10bfbd0 with mode select 0x1458500
(`gather.cpp`, `launch_gather`), segment filter 0x10c0970 (`segment.cpp`, `launch_segment`), builders
0x10c3490 / 0x10c2ca0 and insert 0x10becc0 (`build.cpp`, `launch_build`, `launch_insert`), post filter
0x10c1fe0 (`post.cpp`, `launch_post`); setup, issue and the frame drivers are perch-issue's (`issue.cpp`).

**HeroPerchTargeting call map** (T = targeting, `TM+0x658 -> +0x248`; asm in `data/re/scratch/`). One
frame issues collision sweeps, the next resolves them:
- Issue 0x10c5900 (also 0x10be550): collision filter (0x2bcdee0, 0x2bce000, 0x2bd6cd0 with processor
  `+0x3bc`, 0x2bd6bc0 hero), cone 0x1457040 (-1, or 0.55 when `[T+0xf28]+0x1e3/+0x1e4`), then
  - gather 0x10bfbd0 (287 lines): candidates into the ranked list `T+0x198` (records `T+0x1e8`, 10 x
    0x130, count `T+0xdc8`). Uses LedgePath components (0xb1f8b70), 0x10c2ca0 (408), 0x10c3490 (599),
    0x10c0970 (296), 0x10becc0 (208), 0x10c1fe0 (211), list insert 0x1458500 (189);
  - IssueZipToPerchCollision 0x10c0f70 (750): for the first min(count, 8) records, target point
    `+0xc4` (+0.85 up), CustomPointLaunch (0xb1f88f0) / 0xb1f8d50 components of entity `+0x9c`, aim
    samples 0x10bf850 (145, twice), 0x10c1e40 (86), list helpers 0x1457130/0x1457440/0x1457590/0x14578a0,
    Coll_IssueSweep 0x2c00900; `T+0xfb4` = frame.
- Resolve 0x10c59e0 (also 0x10be6c0): 0x10c4190 (191): when `T+0xfb4` is set and not this frame,
  copies up to 8 records out of the list (0x14582a0, 152), scales each record's score `+0x118` by
  `(0.75 + 0.25 * s * sqrt(s))`, s = Sat((dXZ - 2) * 0.5) with dXZ the XZ distance from the sweep hit
  (Coll_GetResult 0x2beea10, CollResult_HitPosition 0x2bf1a40) to the record `+0xc4`, and copies the
  best record (score > -1e30, ties keep the earlier) to `T+0x68`, `T+0x18b = T+0xfb9 =` found. Coll_GetResult
  (0x2beea10 -> 0x2bf3110) always writes 0xffff to the caller's handle (the query is released), so the
  swept records and the copied `+0x54` end with 0xffff handles. 0x14582a0 per sweep, for ready sweeps only:
  flag 8: fail on hit kind (0x2bf1920) 0x40; no result: fail with flag 4; else unless flag 4, a hit on
  another entity (0x2bf1720 index/serial != record `+0x9c`) sets flag 2 and `+0x127` and fails without flag
  1. Records with no ready sweep or a failure are dropped; kept ones get `+0x128 = 1`. Then 0x10c5520 (190), clears
  `T+0x1e8..+0xdc7` and `T+0xdc8`. 0x10c0f10 = resolve + `T+0x18b ? T+0x68 : null`.
Gather 0x10bfbd0 in detail:
1. `[T+0xf28]+0x1fc`, or `+0x1fd` and `+0x1fe`: `T+0x18b = 0`, return (targeting off).
2. Standing entity = handle `[[T+0x48]+0x250]` (0xf2f5b0) `+0x34`. Nearby entities: 0xfa1840(`[T+0x48]+0x270`,
   3, &n), 0x44-byte entries with the handle at `+0x34`. Scoring context 0x1fe1750 + 0x1458500(ctx,
   `[T+0x58]+0x48`, `[T+0xf28]+0x40`, `[T+0xf28]+0x1ee || [0xb221e40]`).
3. Per entity with a LedgePath component: needs path resource `[comp]` with `+0x5f == 4`, point count
   `+0xb2 >= 2`, `comp+0x87 != 0`, not the standing entity, id != `T+0xf8c`, and when `T+0xf88` the
   LedgePath flag 0x16 (0xf9b220). `comp+0x87 == 4`: one call for the whole path; otherwise each segment
   (`n - 1`, or `n` when `+0xb6` bit 0, closed) that passes 0x10c0970 (296). The candidate builder is
   0x10c2ca0 (408) when `T+0xfb8`, else 0x10c3490 (599); both score with AngleBetween/EngineAtan2/EngineCos/
   LinearStep, 0x10bf080 (178), 0x10c5ec0 (115), 0x1456be0/0x1456b40, and insert with 0x10becc0 (208,
   ranked, max 10).
4. Forced target entity `T+0xfb0`: a type 2 record (target = entity position, scores 1, 10000) inserted
   with 0x10becc0. Then 0x10c1fe0 (211).

**Segment filter 0x10c0970** (ctx, curve, component): control points `seg` and `(seg + 1) % n` in world
space (0x795640: rows `(p.y*r1 + p.x*r0) + (p.z*r2 + r3)`), view test 0x10bf3e0 (current target passes;
robust length >= 1e-4; sphere around view `+0x70` of radius `L/2 + T+0xf78`; plane A / plane B cosines
against `T+0xf7c` / `T+0xf80`), then the closest points between the segment and a 250 m ray along the facing,
flattened and in 3D, blended by `Sat((|f.u|xz - 0.88) * 12.500003)`; behind the facing fails; the LedgeRef
gets `t = Sat(x / (n - !closed))`; LedgePath flag bit 3 and the side dot < 0 set the ref flag (0xfaa060).

**Post filter 0x10c1fe0**: count 0 returns. Default builder: 0x10c2440. Alternate builder: ranked records
(selected, kind != 4) that pass 0x1457b40(&ledge, 0.66) take Target = Adjusted = ledge point, Normal = ledge
side, Dir = ledge tangent. On the ground (view `+0x1e6`): records with `Dist(stand, Target) <= 2|t.Dir| + 3`
(t = standing ledge tangent from `[[T+0x48]+0x250]+0x54`) that 0xfa9840(&ledge, {0x81}, stand handle, 4, 1, 0)
reports on the standing ledge are deselected. Every selected record must pass 0x1464c50(0x99e9d40,
{Target, max|hero scale| * hero radius}, hero id). 0x1464c50 queries the space reservation sphere list (0x99e9d40 +0x10, query
0x3159a10, at most 8) and fails when a resolved entity other than the hero id holds one; the launch's own
ManualSpaceReservation (+0x244) writes there through 0x14650b0 / 0x14650e0. True on all 106,415 calls of
testset.1002-1507.

0x10c2440: per record d = Target - view `+0x70`: {Norm(d) (m = max(max|y|,|z|),|x|)), d.view+0x40, d.y,
d.view+0x60}. With a current target at index i < count - 1, i not priority (PathFlags bit 20), i + 1
priority and `!((Score_i - Build_i) * 0.2 + Build_i >= Score_i+1)`: move i to i + 1. Then the two reorders
and, walking up from the last record, each priority record above a non-priority one is reselected.
Move 0x10c45c0(from, to): shifts records and views up, the moved record (copied with 0x10be9d0, the LedgeRef
assignment) goes to `to` with `Score = min(max(prev - 0.005, next), prev)` (next = prev - 0.1 at the end).
Both reorders retry the same index after a move.
- 0x10c4db0 (height): j after i moves i below j when j is more than 0.05 higher, at least 0.25 farther,
  within `0.5w + 1` in XZ, at most `(hi - lo)w + lo` higher (lo, hi = 1.1, 1.1 with view `+0x1f4`, else
  1.3, 2.3) and the plane A values differ by at most `0.19999999w + 0.3`; `w = Sat((min dist - 10) * 0.05)`.
- 0x10c47d0 (direction): j closer by 4 (j priority, i not) or 0.1, view directions dot >= 0.8, for gaps
  under 2 at most `Sat(gap - 1) * 1.5 + 0.5` lower, yaw (Atan2(x, z)) within `fov/90 * 2 deg` and pitch
  (NegElev) within that (i pitch < j pitch) or `fov/90 * 5 deg` (fov = view `+0xf0`), angle differences
  wrapped with floor.

## 6c. Button prompt manager 0x104eaa0: the slots TM_TransitionPointLaunch reads (ported: `port/launch/prompt.cpp`)

The input object (`[cache+0x128]`, `+0xba80`) holds 25 prompt slots of 0x34 bytes from `+0xba88` (`+0x00` id, `+0x04`,
`+0x08` position, `+0x14` priority, `+0x18` score, `+0x1c` code, `+0x20` icon, `+0x24`..`+0x2c`, `+0x30` flags: bit 0
requested, 1 shown, 2 suppressed, 3 set by 0x1049e50, 4 / 5 request bytes `+0x28` / `+0x29`). Its update 0x104eaa0
runs once a frame after the hero states: it copies the staged slots `+0xc320` over `+0xba88`, inserts the frame's
prompts and marks the shown ones. TM_TransitionPointLaunch of the next frame reads slots 0xe / 4 and `+0xba86`.

- frame = 0xc10e708. Top crest: frame == TM `+0xa44` (TransitionWallRunJump's stamp when the top crest is open) and
  0xf508b0([cache+0x290]) (the wall probe's contour 1 result) `+0x30`: 0x1049fb0 puts slot 5 (priority 6, position
  = the result's `+0x0c`, `+0x2c` 5, code -1, id 0).
- on = frame == TM `+0xa28` (TM_TransitionPointLaunch stores it after its moving / once-per-frame tests; 0x1139bb0
  stamps it from the fall and swing updates) and `[cache+0xa0] +0x134`. `+0xba86` = on and top crest; the perch
  prompt is allowed when on and not top crest. HeroMacroState `[cache+0xa8]` vf+0x60(0x180000) is called on the way
  and its answer dropped.
- Competing prompts, each clearing the perch prompt: the drag target 0x1148790 (with frame == TM `+0xa48`),
  `[cache+0x138]`'s type 9 target (TM `+0xa50`), the ZipToGround target 0x1149040 (TM `+0xa3c` or a 0.15 s hold), the
  tunnel target 0x1148a40 and VentOffer 0x1149120 (+0x13540, filled from the VentOffer components 0xae940c0 by
  0x1147650) when their score 0x10c0740 beats the perch's, the ZipToWallMarkup target 0x11490d0. Los Santos has none
  of them.
- Perch prompt (0x1050bcc): record = 0x11490c0 (the perch targeting's 0x10c0f10: Resolve, then the target when
  Selected), when (TM `+0x7c4` bit 0 clear, or `+0x1c0` and 0x10c9730) or (kind `+0xb8` 2 and `+0x7c4` bit 1 clear).
  Entity 0x28a8970(`+0x9c`); with a CustomPointLaunch component whose 0xf98190 is set: slot 4, icon 0x2d, position
  from 0xf98430; else slot 0xe, icon 0x20 with LedgePath flag 16, else 0x24. Path flags `+0xb0` bit 30: code 0x25,
  priority 4, icon 0x41; bit 31: code 0x6d; else code 6, priority 6. Position `+0xd0`, `+0x04` -1, score bias -0.1,
  byte `+0x29` = 0xf9b220(LedgePath, 0x20). 0x1049e50 takes a request when the slot's position is zero or the
  request's priority is higher (lower value), or equal with a higher score; score 0x1049640 = (1 - Sat(acosf(dir .
  camera forward) 1.3021768 - 0.022727273)) 0.8 + (1 - Sat(dist 0.01)) 0.2 from HeroCameraManager vf+0x80's matrix.
- Shown: unless the UI is hidden (`[cache+0x1f0] +0x16c` bit 3, ...), every slot with bits 0 and not 2 and a non-zero
  position gets bit 1; the interaction focus (`+0xc9b4`) suppresses the other positioned slots.

Check (data/scratch/claude-pointlaunch/fit2.py): slot 14 at the first tm_pointlaunch call of each frame equals (TM
`+0xa28` == the frame before's counter, the frame before's gather target Selected, the `+0x7c4` test, `+0xba86` 0) ?
id : 0 on every frame of 16 references (920 slingshot_ref_1005, 823 air_tricks_ref_1005c, 1178 swing_jump_chain_ref_1005d,
506 air_dodge_ref, 501 wallcrawl_ref_1005, 605 jump_zips_ref_1005b, 533 swing_launch_ref_1005d, 1047 charge_jump_ref_1005,
903 fall_answer_ref_1005d, 340 wall_dodge_ref, 894 corners_turns_ref_1005c, 810 high_swings_ref_1005, 958 web_wings_ref_1005c,
720 zip_wings_ref_1005c, 1307 ground_flat_ref, 362 air_combo_ref); every shown slot 14 has flags 0x0b, code 6, priority 6,
icon 0x24, `+0x04` -1. The TM `+0xa28` test is what empties the slot on SwingJump frames with a selected target
(TM_TransitionPointLaunch returned before storing it the frame before).

## 6b. HeroStateZipToWall: point launch onto a wall spot (core ported; request/placement partial)

Classes: processor HeroStateZipToWall (vtable 0x5464f68, 0x5f0 bytes, derives from HeroStateZipToPointLaunch),
driver HeroStateZipToWallLocal (vtable 0x54650f0, 0x410 bytes, derives from ZipToPointLaunchLocal). ClassInfo
0xb2564b0 (parent PointLaunch 0xb255bb0), registered by 0x160aa0 with ctor 0x13b2b40 and processor batches
0x13b24c0 / 0x13b2530; the batch calls the generic step 0x13a2210 per processor (vf32, vf35, vf34, vf35 again
on a phase change, vf33 PlayRate, then a component update). Not to be confused with HeroStateZipToWallCrack
0xb258c80 (ctor 0x13c9350, the TM's LedgePath kind 9 request, section 6 step 11).

Requested by HTM vf130 0x111de10, vf131 0x111e330 (and vf132 0x111ea60 from it), which TransitionWebZip
0x111b670 tries in its prelude (`+0x418`, `+0x410`), and by 0x13bb560 (HeroStateForceReturnLocal vf12) and
0x13bf030.

vf130 0x111de10 `(HTM, flags)`, zip onto a floor or ceiling spot (ported: TransitionZipToFloor in
port/launch/wall_request.cpp; oracle launch_wall_request_oracle):
1. 0 when HTM `+0x7c0` bit 28 or `+0x7c4` bit 10.
2. entry = `0x11488b0(HTM+0x658 -> +0x258, 0)` (traversal targeting; a PerchRecord); then `0x11490c0` of the
   same targeting; 0 when no entry, or when the second is non-null with kind (`[rax]`) 0x10.
3. c = entry `+0xe0` (normal.y). floor = c > T with T = 0.71 (0x532b098) when entry `+0x125` == 0, else 0.9
   (0x53059a8) with flags bit 11, else 0.85 (0x530cc58); ceiling = c < -0.8 (0x5335e90). Not floor and entry
   `+0x125` == 0 (the test reads the `+0x125` byte still in al, not the ceiling flag): HTM `+0xa5c` = 0,
   return 0. So with `+0x125` set every slope goes on.
4. Unless the hero component `[HTM+0x658]+0x128` is non-null and passes 0x1049190 for 6, 8, 0xe or 0x13:
   HTM `+0xa5c` = 0x28 (ceiling), 0x29 (floor) or 0x27.
5. 0 on flags bit 20; unless flags bit 0, 0 when the chord gate 0x1139300(HTM, 0) is false.
6. w = floor and (0x14541d0(entry+0xc4) or entry `+0x126` == 0), with 0x14541d0 = 0x14544d0(pos, 0x14509d0)
   non-null. A floor without w goes to 8; everything else (w, ceiling, other slopes) to 7.
7. ZipToWall transition data (init 0x13b25a0; entity `0x13a0d40(entry+0x9c)`, local target
   `0x13a0dc0(entry+0xc4)`, local normal `0x13b2c00(entry+0xdc)`, no reference or line); td+0x80 = 0;
   td+0x82 = bits << 1 | (old & 0x81) with bits (high to low) flags 12, flags 11, flags 1, `+0x7d0` bit 11,
   (`+0x7d0` bit 19 or flags bit 6), `+0x7d0` bit 20; td+0x83 bit 0 = flags bit 13; anims 0x13a08d0(r8 0, r9 1)
   / 0x13a0740(r8 1) on HTM+0x6e0; td+0x70 = 0x3255674c on ceiling; td+0x74 = 0xff52b934 if w, else
   0x45f0577d on ceiling, else 0xba600e21; request 0xb2564b0 (state machine `HTM+0x50` vf+0x50); taken -> 1,
   refused -> 8.
8. HeroStateZipToGround (ClassInfo 0xb2559b0, registrar 0x15fd00, 0x548 bytes, vf9 0x13990c0, not ported):
   alt = `[cache+0x78]` non-null and 0x1069260 of it == 0x3634a525; button cache 0x1056b90(0xd69724b0) unless
   state machine `+0xe38`; transition data (0x8c, init 0x1399340 = 0x139e3a0, type word .data 0xb255a2c, size
   0x8c, `+0x88` = 0) with the same entity and target; td+0x82 as in 7 but with `+0x7d0` bit 19 alone; td+0x83
   bit 0 = flags bit 13; td+0x84 bits 6-7 = alt ? 01 : 10; anims as in 7; then td+0x80 = 0, td+0x88 =
   alt ? 0xa3d840c8 : 0x8720d319, td+0x80 = 2 when td+0x82 & 0x60 and 0x4c15d0(0x38a3d0(target - HTM `+0x710`))
   x 57.2958 (0x530c2a0) > 35 (0x53086f4); request 0xb2559b0, its result returned.

vf131 0x111e330 `(HTM, flags)`, zip onto the targeting's wall target (ported: TransitionZipToWall):
1. 0 when HTM `+0x7c0` bit 28 or `+0x7c4` bit 10.
2. e = 0x11490d0(targeting): after the update 0x114f3c0, targeting +0x143a0 when +0x143e0 and +0x143e2 are set
   and the handle e+8 resolves; else 0. Fields: +8 entity handle, +0x28 normal, +0x34 point, +0x43 pressed
   input, +0x44 no input needed, +0x45 reuse.
   The wall target exists only next to a placed ZipToWallMarkup (ClassInfo 0xae9ed10, base 0xae9ec10);
   there is no free wall probe. Producer `Hero::HeroTraversalTargeting::GatherZipToWallMarkupTarget` 0x1146e20
   (job chain 0x11405c0 -> 0x11520c0): clears +0x143a8, +0x143e0, +0x143e2; config = 0x107e070(hero); the
   candidates are every component of type 0xae9ed10 from registry 0xc0bd340 (0x2cf8190), or only the entity at
   targeting +0x2fc when +0x300 == 6. A candidate needs entity flags bit 0 (`[comp+0x10]+0x10`) and, from its
   position p (entity matrix row 3, identity without), d = |p - targeting +0x84| (computed over the max-abs
   component) in [comp+0x5c, comp+0x60] (negative values: -1 and config +0x428), the angle (AngleBetween x
   57.2958) between Normalize(p - targeting +0xc4) and targeting +0xb4 at most comp+0x64 (negative: config
   +0x424) x targeting +0x144 / config +0x420, and Normalize(p - targeting +0x84) . +0xb4 >= 0.1 (0x52f7de8);
   inferred: +0x84 hero position, +0xc4 / +0xb4 view origin and direction. The smallest angle wins (with
   +0x2fc forced, the first). Winner: +0x143a8 = its entity handle, +0x143b0 = p, +0x143bc = 0xbbbd50(comp)
   (a direction), +0x143e3 = comp+0x6a, +0x143e1 = 1 (pending), +0x143e4 = +0x143e5 = forced. Then sweep A
   (Coll_IssueSweep, radius 0.4, filter 5) from Targeting_FanOrigin(+0x54, -1) to q = p + 0.5 x up (up =
   entity matrix row 1, 0x52f7df0) into +0x143a0, and ray B (filter 0xf | 0x200, 0x2c006d0) from q to
   q - 1.6 x up (0x5325280) into +0x143a4. No winner: +0x143b0, +0x143c8, +0x143d4 zeroed.
   Collector 0x114f3c0 (each 0x11490d0 call while +0x143e1): when sweep A is done, +0x143e0 = (no hit or
   +0x143e5), +0x143e1 = 0; when ray B is done with a hit, +0x143d4 = its position, +0x143c8 = its normal
   (0x2bf1960), +0x143e2 = 1, and with targeting +0x237 or +0x238 and not +0x143e5, +0x143e0 = 0 when
   (+0x214) . normal > 0.95 (0x5325090). So the target is the wall point 1.6 m below the markup along its up
   axis, reachable when the 0.4 m sphere from the fan origin is clear.
3. Unless e+0x44: 0 unless 0x1048c30(hero, 0x13) (byte `[hero + 0x13*0x34 + 0xbab8]` bit 1).
4. action = 0x381260(0xac3d400, 0xc); down = action and Input_ActionDown(HTM+0x60, action, 1); press =
   e+0x43 ? HeroButtonCache_Pressed(HTM+0x60, 0x775e96e1, 0.2) : the chord gate 0x1139300(HTM, 0). 0 unless
   press, down or e+0x44.
5. The entity's component 0xae9ec10 (Actor_FindComponent on ent+0x80 when the word ent+0x88 > 0, else
   0x29bea20(ent+0x58)), when both exist: with comp+0x68, ref = Normalize(f - (f.n) n) for f = row 2 of the
   entity matrix `[ent]` (identity 0xa019980 without), unless |f.n| >= 0.95 (0x5325090); line = the handle of
   entity 0x28a8970(comp+0x4c) when it resolves, else lineAlways = comp+0x69; comp vf+0x48 == 0xae9ed10 and
   0xbbbf10(comp) -> [lp] with byte +0x5f == 4: closest point 0x29e7250 / 0x429df0 on the LedgePath curve and
   HTM vf+0x420 (vf132 0x111ea60, ported TransitionZipToSplineCrawl).
6. id = 0x34d2e50(e+8); the zip targeting's 0x11486d0 (targeting+0x2fc) == id: 0x1142550 clears it.
7. ZipToWall transition data (init 0x13b25a0): entity 0x13a0d40(id), local target 0x13a0dc0(e+0x34), local
   normal 0x13b2c00(e+0x28), local ref 0x13b2bc0(ref); td+0x80 = 0; td+0x82 as in vf130 step 7 but with
   `+0x7d0` bit 19 alone; td+0x83 bit 0 = flags bit 13; anims as in vf130; ceiling (-0.7 (0x530cc70) >
   e.normal.y): td+0x70 = 0x3255674c, td+0x74 = 0x45f0577d, else td+0x74 = 0xba600e21; td+0xa8 = line,
   td+0xb0 = lineAlways; td+0x85 bit 0 |= (zip target == id) or e+0x45, bit 1 |= (zip target == id); td+0x80 =
   2 when td+0x82 & 0x60 and EngineAtan2(d.y, LenXZ(d)) x -57.2958 (0x531efd8) > 35 for d = Normalize(e.point -
   HTM `+0x710`).
8. Request 0xb2564b0; refused -> 0; taken: HeroButtonCache_Consume(HTM+0x60, action or 0x775e96e1, 0.0), 1.

**vf132 0x111ea60, TransitionZipToSplineCrawl** (ported in wall_request.cpp): actor/component
LedgePathCylinderCrawl 0xb1f8d50 required. Query shape 0x10 with hero physics/actor filters and bit 0
cleared has a lifetime covering the whole request. Given target point P and axis A:
- Up query 0xf9c190: closest point on the actor's type-4 curve (8 iterations), else P. Component +0x90
  resolves a region with transform type 2. Shape membership 0x2df8f30 scales the inverse transform's
  rows by reciprocal half extents; shapes 1/2/3/4 are box/ellipsoid/cylinder/capsule (height 0.5).
  On membership, up = region world row 1. D = Normalize(up - (up.A) A), ray P+0.5D -> P-radius D
  (radius = component +0xa0). A missing ray hit refuses the transition.
- Without the up region, nearCurve: closest curve point C, V = P-C when component +0xb0 bit 1, else
  C-P. D = Normalize(V - (V.A) A), ray P-0.5D -> P+0.5D, normal = -D after its hit.
- Otherwise D = Normalize((TM.Eye-P) - ((TM.Eye-P).A) A), same radius ray as the up branch.

TD entity/point/normal come from the spline actor and ray hit; F82/F83 copy the same launch flags as
vf131, F80=2. After base clip selection, F82 bit 5 chooses Anim68/6c e07f6bab/a164811e when hero up.y
is below -0.7 or unordered; for up.y<0.7 and normal.up>0.85, e07f6bab/7288f63b instead. Anim60=0 in
these overrides. Ceiling normal.y<-0.8 (including unordered) selects 3255674c/45f0577d; floor >0.71
selects ff52b934 for Anim74; otherwise ba600e21. Surface handle = spline actor.

Reference mode = component +0x9c. With a markup, resolve its line +0x4c again, copy LineAlways +0x69,
and, with UseForward +0x68, dot(markup forward,A)>0.5 selects mode 1, below -0.5/unordered mode 2.
The markup owner's id matching ZipTargetId sets TD F85 bits 0/1 and clears the target. Mode 1 uses A,
mode 2 -A, mode 3 the nearest world tangent, flipped at t>=0.5. Request ZipToWall; query cleanup also
runs on refused requests and failed rays. vf131 delegates directly and does not consume its button.

39c7be32 shared oracle: 300,000 vf132 cases/0 (218,058 requests; all three branches), 300,000 region
cases/0 (60,090 boundary, 15,032 NaN/Inf cases), 30,000 complete vf131->vf132 chains/0. Original
closest spline, tangent, shape, TD builders and animation math run unchanged. Linux/Windows builds
pass. Four NaN ceiling mismatches in the first 1,000-case run were corrected by matching setb/jae.

Transition data (0xb4, init 0x13b25a0 = point launch init 0x139e3a0 then): `+0x00` type word (.data
0xb256530), `+0x04` size 0xb4, `+0x88` wall normal in the target entity's space (0x3535910: world direction
to local), `+0x94` reference direction in target space (zero means use target-minus-planted), `+0xa0` / `+0xa8` handles,
`+0xb0` byte.

Processor overrides (base in parentheses):
- vf10 0x13b1f70 reset: base 0x1399c10, `+0x5e8` = 1e30, `+0x5ec` u16 = 0, `+0x540` = 0.
- vf11 0x13b1fb0 OnEnter: base 0x1399e70, then `+0x5c4` = td+0x88, `+0x5dc` = td+0x94, `+0x540` = handle of
  td+0xa0 (0x34d2e50), `+0x544` (Mat4) = 0x13b2630, vf27, `+0x50b` u16 = 0x100, `+0x503` = 1.
- 0x13b2630 `(proc, Mat4* out)` surface frame: P = translation of vf+0xb0's matrix, d = P - translation of
  vf+0xc0's; n = `+0x5c4` through the rows `+0x104/+0x114/+0x124`; f = `+0x5dc` through the same rows when
  any of its components exceeds 1e-4 (0x52f7dd4) in magnitude, else d minus its n part normalized
  (max-abs scale, then length) when |n.y| > 0.8 (0x530ba68), else (0, 1, 0). When `+0x540`
  resolves to a LedgePath with `+0x5f` == 4: closest parameter 0x29e7250(path, P, 8), tangent
  0x310f410(path+0x80, t) through the path's rows, kept only when its dot with f (or d without a
  reference) is positive; otherwise sign-flipped, including zero/unordered -> f. out = 0x31151c0(0x311dec0(P, n, f), `+0x144`).
- vf21 0x13b20a0 (ported WallTimeToTarget): 0 when 0x13a0000(this, 0), else vf20.
- vf27 0x13b2360: base 0x139b4d0, then `+0x584` = 0x31151c0(`+0x544`, `+0x104`) and `+0x5d0` = `+0x5c4`
  through the rows `+0x104/+0x114/+0x124` (world normal).
- vf31 0x13b2310 anim event: when the event's phase is `+0x4c4`: `+0x5e8` = 0x3257000(`+0x10`, 0x669c4718),
  negative -> the constant at 0x52f96b8.
- vf32 0x13b20d0 motion: in phase `+0x4c4` the wall approach 0x10bb390(graph, `+0x584` matrix, 1) then
  0x13a32d0(this, dt, matrix, `+0x4d0`); otherwise the base 0x139c090.
- vf34 0x13b2160 phase change: in phase `+0x4c4`: t = TimeInPhase 0x3673d20, `+0x5ec` = layer done
  (0x3673dc0) or t >= `+0x4d4`; `+0x5ed` = `+0x5ec` or t >= `+0x5e8`; otherwise the base 0x139c7c0.
- vf40 0x13b21f0 surface normal query: (0, 1, 0) unless the query object is of class 0xb25a0d0 (0x29ba530);
  then the world normal `+0x5c4` through `+0x104..`.
- vf41 0x13b2450 arrival planted: base 0x139d2b0, then `[[+0xf0]+0xf8]+0x154 |= 4` (vf3 0x13b2070 clears it).
- vf1/vf2 0x29ba570(this, 0); vf5 deleting dtor (0x5f0); vf9 ClassInfo.

Driver overrides:
- vf10 0x13b2c70 reset: base 0x13a5200, `+0x3a8` = (`+0x3a8` & 0xaf) | 0x20, `+0x3e0` = -2, `+0x3e5` = 0,
  `+0x3e6` = 1, `+0x3a6` &= ~8, `+0x3e7` = 0.
- vf11 0x13b2cc0 OnEnter: `+0x3b4` = td+0x88, `+0x3b0` = handle td+0xa0, `+0x3e8` = handle td+0xa8,
  `+0x3e5` = 1 when that entity resolves or td+0xb0; base OnEnter 0x13a5300; `+0x3a5` |= 0x20, `+0x3c0` =
  td+0x74, `+0x3e4` = 1; when `+0x3b0` resolves: hero component C = `[+0x128]+0x108`, C+0x308 = 1,
  0x1060870(C, 0, 1, 0), C+0x866 = 1, `+0x372` = 0.
- vf12 0x13b2dc0 CheckTransitions: nothing unless the processor's `+0x5ec` or `+0x5ed`; n = -(TargetWorld
  `+0x1dc` x `+0x3b4`); `+0x5ed`: HTM (`+0x110`) vf+0x5c8(0x200, &n, 0, 0) taken -> 1; `+0x5ec`: entity
  `+0x3b0` resolves -> HTM vf+0x540(`+0x3b0`, `+0x3c0`, 1), else HTM vf+0x530(...) -> 1.
- vf13 0x13b2f90 OnExit: base 0x13a6ba0, then on C: +0x308 = 0, 0x1060870(C, 1, 1, 0), +0x866 = 0,
  0x105c530(C), and 0xf7e040(C+0x3a8) when `+0x3a8` bit 2.
- vf21 0x13b3000: base 0x13a7290, then (while `+0x3e5`) the web line effect of the target entity `+0x3e8`
  (0x105aac0 / 0x1060330 or 0x105fce0) and the hero orientation component (0x3346b90 / 0x3346a40 /
  0x3347110) toward the wall frame `+0x584`.
- vf24 0x13b4050, vf25 0x13b3bf0, vf27 0x13b3a60, vf28 0x13b4040: hand placement on C+0x3a8 (0xf7c1c0,
  0xf7de70, 0xf7e5f0, 0xf7c1b0, 0xf7a310) from the wall point `+0x3c4..` / `+0x3d0..`; vf27 writes the
  world point and normal to C+0x488..+0x49c and `+0x3e0` (15 or -1 from C+0x3e0 == 15).
- vf26 0x13b39b0 aim offset: 0.5 * `+0x3b4` through TargetWorld `+0x1dc` (ported: WallAimOffset,
  `launch_driver_oracle`).

Curve-frame validation (ea43f70f): launch_wall_oracle calls the original closest-spline/tangent code,
patching only entity resolution. 100,000 paths, including 16,832 straight paths, transformed/scaled
splines, missing/other-type entities and zero displacement: 0 mismatches. launch_query_oracle compares
vf21 on 1,000,000 processor states: 0 mismatches. Shared Linux and Windows plugin builds pass;
recorded curve replay still needs a ZipToWall take with the full path/arrays in pz_fpath.

## 7. Launch points in level data

Launch points are not SwingVolumes. They are **LedgePath markup** on level geometry (GDC note: "point
launch works on all edges, merged with zip-to-perch"). Entity component types (Prius):

| Type | Notes |
|---|---|
| `LedgePathModelLocatorPrius` | ledge path from locators on a model |
| `LedgePathCylinderCrawlPrius` | around a cylinder (poles, water towers) |
| `LedgePathWallCrackPrius` | wall cracks |
| `LedgePathFromLocatorsPrius` | polyline from locators |

LedgePath fields include `DisablePointLaunch (+0x3a)`, `ForcePointLaunch (+0x3b)`,
`DetachSurfaceOnLaunch`, `AllowUnderLaunch`, `PerchType`, `PriorityLedge`, `UseAttachPrompt` ("L2 +
R2 prompt"). Related: `ZipToPerchMarkupPrius` (MinimumRange, MaximumRange, AngleTolerance,
UseInteractPrompt); the `CustomPointLaunch` component (ClassInfo 0xb1f88f0), which brings its own exit
data (section 3 step 1) and max exit angle; `SpawnLedgePathOnActivate` / `ParkourLedgePathData`
(ledge paths spawned on actors); `HeroSwingSetupVolumePrius` holds ZipToPerchSetupConfig and
PointLaunchSetupConfig refs (per-area config choice).

For Los Santos: generate ledge paths along roof edges, parapets, tops of poles and signs (polylines on
the top edges of geometry with a walkable top), each point with its outward normal; the perch
targeting then picks a point on the path in view. The launch itself needs only the target transform
(position + forward), the entry velocity and the path-probe distances/heights ahead (section 3).

## 8. Config

**HeroPointLaunchConfig** (0xf8; `HeroTraversalConfig+0x1f0`, getter 0x107dec0): `+0x30/+0x34`
YankRangeNear/Far, `+0x38..+0x4c` YankBonus/BonusCap/SpeedMin Near and Far, `+0x50`
YankSpeedVertScale, `+0x54/+0x58` YankDragMin/Max, `+0x5c/+0x60` YankDragInMin/Max, `+0x68`
StandardSetup (PointLaunchSetupConfig ref), `+0xa8` SpeedCarryPitch, `+0xac/+0xb0`
BoostWindowMin/Max, `+0xb4` BoostMinApply, `+0xb8` BoostMaxFXPerc, `+0xbc` BoostFocusPerc, `+0xc0`
MaxExitAngle, `+0xc4` GravityFall, `+0xc8/+0xe0` ExitCameraShake/Max.

**PointLaunchExitDataSet** (0x130): `+0x8` ApplyMode, `+0xc` AllowAnalog, `+0xd` AllowBoost, `+0x10`
ExitDataFull, `+0x68` ExitDataZero, `+0xc0` ExitDataBack, `+0x118` MomentumData pointer, `+0x120`
count. **PointLaunchExitData** (0x58): `+0x20` ExitSpeedMin, `+0x24` ExitSpeedMax, `+0x28/+0x2c`
InSpeedMin/Max, `+0x30/+0x34/+0x38` BaseBoost/Max/Cap, `+0x3c/+0x40/+0x44` InputBoost/Max/Cap,
`+0x48` TimeToPeak, `+0x4c` JumpHeight, `+0x50` TimeToPeakBonus, `+0x54` JumpHeightBonus.
**PointLaunchMomentumExitBoostData** (0x30): `+0x20` Momentum, `+0x24/+0x28/+0x2c` Base/Input/Cap bump.
**PointLaunchExitSpeedPerk** data: `+8/+0xc/+0x10` Base/Input/Cap speed bump.

## 9. Constants (bits read from the image)

57.295776 = 0x42652ee0 (0x530c2a0; one ulp under the nearest float to 180/pi), -57.295776 =
0xc2652ee0, 1.5707964 = 0x3fc90fdb, 0.017453292 = 0x3c8efa35, 1e30 = 0x7149f2ca, 1e-15 = 0x26901d7d,
1e-4 = 0x38d1b717, 0.01 = 0x3c23d70a, 0.02 = 0x3ca3d70a, 0.05 = 0x3d4ccccd, 0.7 = 0x3f333333, 0.6 =
0x3f19999a, 0.85 = 0x3f59999a, 0.925 = 0x3f6ccccd, 1.1111112 = 0x3f8e38e4, 1.5151515 = 0x3fc1f07c,
0.97 = 0x3f7851ec, 0.03 = 0x3cf5c28f, 0.1 = 0x3dcccccd (ledge test) and 0x3dcccccc (special TTP),
0.4 = 0x3ecccccd.

## 10. Unresolved

- 0x13aa320 driver Update (batch B), 0x13a9b50 IssuePathClearTest (fills `+0x184..+0x1a8`),
  0x13ab030 UpdateExitProbe.
- TM vf+0x460 (record type 0x14); 0x1457b40, 0xfa9840, 0x1464c50 (post filter world queries).
- Processor phase functions other than 0x13a4b10; 0x139d2b0 / 0x139d570 arrival handlers.

# Web-zip (Hero::HeroStateWebZip): targeting, motion, exit

Binary: `Spider-Man2.exe` v1.131.0.0, image base 0x140000000, all addresses RVAs. Split out of
`webzip-pointlaunch.md` (point launch: `pointlaunch.md`). Conventions as in `hooks-for-recorder.md`.
Confidence: **high** = read in disassembly and matched by a bit-exact difftest (`tests/zip`);
**medium** = disassembly or decompilation, not tested; **low** = guess.

Port: `port/zip/`, `port/include/msm2/zip.h`, `zip_target.h`. Hooks: `harness/hook/specs/testset/zip.spec`
(the collision query hooks `zip_cq_*` add ~300 MB per session).

| Object | Vtable | ClassInfo | Size |
|---|---|---|---|
| processor `HeroStateWebZip` | 0x5461d88 | 0xb2550a0 | 0x1c0 |
| local driver `HeroStateWebZipLocal` | 0x5461f78 | 0xb2551c0 | 0x318 |
| targeting `Hero::HeroTraversalTargeting` | | | ~0x15050 |

The processor owns the motion (it calls the mover), the driver owns the probes and the exit jump.

## 1. Transition in

**TM_TransitionWebZip 0x111b670** (medium): after the other traversal transitions decline, and when
the tracker (`cache+0x260`) allows it, takes the first targeting entry `0x1148ac0(targeting, 0)` and builds
the transition data (td; the builders take td' = td+0x23):
- entry `+0x58` is a zip point (0xfa9d50): `0x1393920(td', actor, entry+0x8c, entry+0x94, flag)`: td'+0 point
  handle, td'+0x5c = the float, flags `|= 2`, bit 18 from the flag, td'+0x38 = zip point position in world
  space (point local position through its entity matrix, 0x310f440).
- otherwise `0x1393a40(td', actor, entry+0xc4, entry+0xdc)` (high): td'+0x38 target point, td'+0x44 normal,
  flags `&= ~6`. Attach points: left `0x1393380(td', 0x28a8970(entry+0xbc), entry+0xf4)`, right
  `0x13934e0(td', 0x28a8970(entry+0xc0), entry+0x100)`, chosen by `entry+0x120/+0x121` and the tracker byte
  `+0x60`; with both sides and tracker byte 0, one side at random (`0x307ec20` bit 15). Each builder stores
  the point in the hit entity's local space (rows of 0x3967b0, `R^T (p - t)`) when the handle resolves, else
  the world point; flags `|= 0x1000` (left) / `0x2000` (right).
- Requests ClassInfo 0xb2550a0.

Processor and driver OnEnter read this td (section 2). Not ported: the td build.

## 2. Motion and exit

### 2.1 Processor (high)

**OnEnter 0x1390520 + AttachPoints 0x13928e0** (`ProcEnter`): target `+0x144 = td+0x5b`,
`+0x150 = Norm(dx, 0, dz)`, `+0x15c` mover velocity, `+0x138` mover up (`mover+0x600`), flag bytes from
`td+0x83` (bit0 -> +0x1b0, bit3 -> +0x1b1, bits 4/5 -> +0x1b2, bit15 -> +0x1b3, bit4 -> +0x1b4), `+0x1b5 = td+0xa7`,
`+0x1bb = !+0x1b5`, re-zip count `td+0x9b`, sling kind `td+0x97`. Attach points (`+0x168/+0x174` with flags
bits 12/13): when neither is set and `td+0x2b == 0` and `(td+0x83 & 0x18) == 0`, the side comes from the sign of
`dot(target - hero, hero right)`; bit 7 sets both to the target.

**vf22 0x1391640**: `T = Duration (+0x68)`, `T = min(T, 0.1)` when `+0x1b5` (the old doc said minimum).

**vf23 0x1391670** motion setup and **vf25 0x1391b30** per frame: formulas in `webzip-pointlaunch.md` 2.1
hold; the exact operation order is in `port/zip/webzip_motion.cpp`.

### 2.2 Driver (high unless noted)

**OnEnter 0x1394260** (`DriverEnter`): flag word f = td'+0x60. `+0x2ff` bit1, `+0x300` bit2, `+0x2fc` bit0,
`+0x2fd` bit25, `+0x2fe` bit21, `+0x30b` bit18, `+0x30f` bit23, `+0x301` bit3, `+0x304` bit5, `+0x305` bit6,
`+0x306` bit10, `+0x307` td'[0x63]&1, `+0x308` bit11, `+0x316` bit13, `+0x315` bit12, `+0x302 = (f & 0x30) != 0`,
`+0x309 = bit15 && td'+8 != 0`, `+0x30a = mover+0x744`, `+0x30d = td+0xa8 bit2`. Target `+0x2a4 = td'+0x38`,
`+0x2bc = +0x2c8 = Norm(target - hero)` (y zeroed unless `+0x30d`), `+0x2d4` mover velocity (no platform),
probes 1e30, handles 0xffff, `+0x2f4 = 1`. `+0x28c, +0x2e0, +0x313, +0x314` are written by vf19 0x1394c10
(entry effects: web line visuals), read only by the visual timers 0x13959f0, 0x1397370, 0x1397b90.

**CheckTransitions 0x1394750**:
1. if none of `+0x307, +0x306, +0x308`: `[+0x110] vf+0x700(0x7855324c)` true -> return true.
2. `T` = processor `+0x1a0` (0x119f3f0 -> 0x3674340); `TimeInState < T` (jb) -> false.
3. `+0x2fc` -> vf+0xb0 0x13954d0; `+0x2fd` -> vf+0xb8 0x1395940.
4. exit velocity: 0x1396590 when `+0x30d` (not read), else WebZipExitVelocity 0x1395cd0.
5. `+0x2f4 = (rise/fall) * (vy/rise) + vy/rise` (`ExitAirTime`), `+0x30e = 1`; jump vf+0xc0 0x1395990 with
   flags 0x2008 when `+0x301 && !+0x2fc`, else 0x2000; request: anim id (`+0x2e8` if set, else 0x84afbe9 with
   `+0x301`, else 0x1392d20(`+0x2f0`, tracker 0xf2fcd0, `+0x315`, `+0x315 && +0x316`)), rise g, fall g, and with
   `+0x30d` ttp and `LinearStep(NegElev(dir), -pi/2, pi/2)`. Before it: 0xf329f0(tracker) unless `+0x2f0 == 4`,
   momentum reward 0xf37ca0(tracker, vin, &vel) (the air time uses the rewarded vy), zip lockout
   0x1162150(cache+0x260, lockout, 1) and 0x1162120 when `+0x2f0 == 4`. On success `0xf33110(tracker, +0x2f4 *
   0.5)` twice (vf+0xc0 and CheckTransitions). Port: `CheckTransitions` in `port/zip/webzip_driver.cpp`.
6. Step 1's vf+0x700 is HTM TransitionSwim 0x112ede0. vf+0xb0 0x13954d0 dispatches on the target entity's
   components (VehicleAttach / Vehicle -> HeroStateZipToTarget, SyncedAnim* -> HeroStateZipToSyncedAnim /
   ZipToFalconChaseTakedown, ...); vf+0xb8 0x1395940 requests HeroStateForceReturnWebDodge with target
   `+0x2a4` / `+0x2b0`. Neither flag (`+0x2fc` td bit 0, `+0x2fd` td bit 25) is set in any free-roam recording.

**WebZipExitVelocity 0x1395cd0**: as in `webzip-pointlaunch.md` 2.2 with two corrections:
- `vel.y = (2H) * (1/TTP) + speed * dir.y`, `rise = (1/TTP) * vel.y`.
- the re-zip drop (`R` present and entry vy < 0) reads `R+0x8` (ZipLockoutTime), not DropSpeedKept `+0x20`:
  `vel.y = vin.y * R[+0x8] + vel.y`; if > 0: `TTP *= new/old`, `rise = new / TTP`.

Probes 0x1396a30 / 0x1397510 / 0x1396d00: `webzip-pointlaunch.md` 2.3 (medium, not ported).

## 3. Target selection (HeroTraversalTargeting)

Update 0x1151b60 -> 0x11414b0 (context snapshot `+0x40..+0x264`, aim via 0x1148b20) -> 0x114df80 (gather;
calls the fallback builder 0x114e8b0) -> 0x11512e0 (issues queries, including the fan 0x114c900). Query
0x1148ac0 returns the zip point list `+0x13410` (count `+0x14380`, 0x130-byte entries from 0x1457670 /
0x14582a0) or the fallback entry `+0x14a30` when `+0x14b53`.

Entry (0x130): `+0x0` type (0x12 perch zip point), `+0x9c`, `+0xbc/+0xc0` hit entity ids, `+0xc4` target,
`+0xdc` normal, `+0xf4/+0x100` left/right attach points, `+0x120/+0x121` have left/right, `+0x123` valid.

**Aim 0x1148b20** (high, `Aim`): camera forward = row 2 of HeroCameraManager vf16 0x1059030 (current
matrix; the context copy `+0x94` comes from vf17 0x1059220 and lags a frame). Basis B = BasisFromDirY(up,
fwd).
- `+0x246`: `e = Sat(NegElev(fwd) * -0.955)`, pitch `-0.1047 - e * 0.9425`, yaw `Atan2(fwd.x, fwd.z) *
  0.99999994`, `FromYawNegPitch(yaw, pitch, 1)`.
- stick magnitude < 0.05, `+0x243` or `+0x246`: robust XZ normalize of fwd.
- else stick world direction (0x144e060: dir, magnitude, angle); when `+0x235` and the direction points into
  the wall plane `+0x214`, it is projected onto the plane and the angle becomes 0 or pi by the hero forward.
  `+0x1503f` path calls 0x1457950 (not ported). Angle mapping in degrees: < 6 -> 0; < 90 ->
  `powf(Ramp(6, 90), 1.05) * pi/2`; < 120 -> pi/2; else `(powf(Ramp(120, 170), 0.8) + 1) * pi/2`, signed;
  result `sin(a) B.r0 + cos(a) B.r2`.

**Fan 0x114c900** (high, `Fan`) `(targeting, origin, filter)`: clears entry `+0x120/+0x121/+0x123/+0`.
- Early out when `(+0x23c || +0x23b || +0x23a) && !+0x246` or any of `+0x237, +0x235, +0x238, +0x23e`:
  `+0x15041 = +0x23c && perch entity has component 0xb2188d0`.
- Length L = 128, 150 with `+0x246`. Ray origin -> origin + L*aim, handle
  `+0x2f4`. 0x146c570 (closest registered zip object within 35 deg, list at .data 0xb262fa0) -> 0.5 m sweep,
  handle `+0x2f8`.
- `+0x246`: `+0x15020 = 0`; perch zip point (`[[actor+0x48]+0x2f8]` component 0xb2188d0, points via
  0x28a8970/0x378800) fills the entry directly (type 0x12, target = pos + 100 * matrix row 2, `+0x15041 = 1`)
  and returns. Otherwise pitch rows [0, -11, 11, 5-e, 15-e, 25-e] (e = aim elevation in degrees), radius 0.25
  for rows 3..5, yaw ±0.16290 rad. Without `+0x246`: `+0x15041` = 0x114f680, `+0x15020 = 0`, rows [0, 11, 22],
  radius 0, yaw ±0.20362 rad.
- Row r: `v = Rotate(aim, AxisAngle(Norm(aim.z, 0, -aim.x), pitch[r] * pi/180))`; three pairs with a/b
  rotated cumulatively by +yaw / -yaw about Y; targets `L*a + origin`, `L*b + origin`; sweep when radius >=
  1e-4 else ray; handles `+0x264 + r*0x18 + c*4`. Then `+0x15033 = +0x246`, `+0x15032 = 1`.

**Fallback builder 0x114e8b0** (high, `FallbackTarget`), runs when `+0x15032`: clears the entry flags, reads
the probes through **0x114d3c0** (`+0x2f4`, then `+0x2f8`: a hit with flags != 0 and not bit 8 becomes one
side, right with `+0x246`, else random bit 15 of 0x307ec20). Step = 11.667 deg (9.333 when `+0x15033`); rows
0..5, pairs at yaw step, 2 step, 3 step read `+0x264` handles (A = left, B = right):
- without `+0x246` (stops at the first decision): yaw >= 25: take both, or complete the side that is
  missing; yaw < 25: any hit decides; both hit -> above 15 deg random both-or-one, else one at random.
- with `+0x246` (all rows): rows >= 4 only fill missing sides; both hit -> done; one side hit replaces the
  current one when it is closer in yaw to the other side (or equal within 1e-4 and closer in row).
- then all 36 handles are released; with `+0x246` missing sides become `pos + 60 aim_xz ± 20 side, y - 16`;
  `+0x247` merges to one right point. Valid when any side: `+0x14b53 = 1`, target `pos + 100 aim`,
  normal `-aim`.

**0x307ec20** (high, `Rand`): global xorshift, state .data 0xc149df8: `t = x ^ (x << 11)`,
`r = (((w >> 11) ^ t) >> 8) ^ w ^ t`, state shifts (x, y, z, w) <- (y, z, w, r).

Collision API: 0x2c00900 sweep / 0x2c006d0 ray `(mgr, u32* out handle, params, from*, to* [rsp+0x28],
radius [rsp+0x30])`; 0x2beea10(handle*) -> result (consumes the handle); hit i at `[res] + i*0x40`: `+0x4`
flags (0x2bf1880), `+0x8` entity (24 bits + table tag), `+0x18` position (0x2bf1a40); 0x2bf17e0 -> entity id.

Not resolved: how 0x11512e0/0x114df80 rank the zip point list against HeroWebZipTargetSelection.

## 4. Config

WebZipSetupConfig, WebZipReZipData, HeroSlingData: `webzip-pointlaunch.md` section 4. Only 0x107d430
(outdoor, `holder+0x1098` else `+0x1018`) has run in the recorded sessions.

## 5. Unresolved

- td build (section 1) and 0x1457950 (aim with `+0x1503f`).
- 0x1396590 (exit with `+0x30d`), probes 0x1396a30 / 0x1397510 / 0x1396d00, vf19 entry effects.
- Ranking of the zip point list; the perch zip point path of the fan (world lookups).

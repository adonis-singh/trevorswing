# SwingPointHunter: attach-point query, scoring and selection

Binary: MSM2 PC, image base 0x140000000, all addresses are RVAs. Decompilations and disassembly
used are in `data/re/decomp/<rva>.c` and `data/re/disasm/<rva>.txt` (gitignored).

Confidence: **high** = checked against disassembly, **medium** = read from decompilation with call-site
or constant spot checks, **low** = inferred.

## Port and verification status

Ported bit-exactly in `port/attach/` (API `port/include/msm2/attach.h`): GatherVolumes, GenerateCandidates
and every callee (BuildFaces, ClampToFace, MinSlopeForDirection, RefineSide, RefineCeiling,
BlendRayAndClosest, WithinReach, PointNearOtherVolume, CheckAttach, SegmentHitsOtherVolume + 0x30d54c0,
SwingClearsFloor, Score, FacingIdeal, FacingSide, OffsetForNormal, LengthFit), IssueLineTests, SelectBest,
UpdateInputState (+ StickTurnDirection, VelocityDirections), SlopeBounds, CommitHistory, HuntNow, and the
SwingCollider (section 13; API `port/include/msm2/attach_collider.h`). Tests: `tests/attach/attach_rec.cpp` (recorded stages, spec `harness/hook/specs/testset/attach.spec`) and
`tests/attach/attach_oracle.cpp` (original code in-process on recorded and mutated inputs). Results per
session are in `docs/log/port-attach.md`.

## 0. Conventions

- `S` = SwingPointHunter instance (size 0x10278). `cfg` = `*(S+0x48)`, which points at
  HeroTraversalTracker+0x418 (see section 11).
- Y is up. Matrices are row-major, row vectors: rows are X axis, Y axis, Z axis, translation.
  `p_world = p.x*row0 + p.y*row1 + p.z*row2 + row3`.
- `H` = hero position `S+0xfab8`. `E` = eye point `H + (0,1,0)` (used by candidate generation,
  f4ad80, f46370). The line test origin is `H + (0,1.5,0)`.
- `normalize3(v)` (0x38a3d0): divides by max-abs first, then 1/sqrt; returns `v` unchanged if all
  components are 0. `len3` (0x4c1700): robust length (max-abs scaling), 0 if max-abs is 0.
  `normalize2(v)` below means normalize `(v.x, 0, v.z)`, returning 0 if both are 0.
- `acos01(a,b)` (0x31272c0): `acos(clamp(dot(a,b), -1, 1))` in radians (double polynomial). Result
  used in degrees is multiplied by 57.295776.
- `atan2(y,x)` (0x3126910). `pitch(v)` (0x4c15d0) = `-atan2(v.y, |v.xz|)`.
- `sincos(x)` (0x5067a80) returns lane0 = sin, lane1 = cos. Imports: 0x506fc8f powf, 0x506fc9b cosf,
  0x506fca7 tanf, 0x506fc05 memset, 0x506fbf9 memcpy.
- `slerp(a,b,t)` (0x3129880): rotates `a` toward `b` by `t * angle(a,b)`.
- `sat(x)` = `clamp(x, 0, 1)`. `lerp(a,b,t)` = `a + (b-a)*t`.
- `linstep(x, a, b)` (0x424bc0 and many inlined copies; call order xmm0 = x, xmm1 = a, xmm2 = b,
  high):

```
d = b - a
if |d| > 0.0001: return sat((x - a) / d)
if x < a: return 0
return 1 if a < x else 0.5
```

  NaN `x` with `|d| <= 0.0001`: 0x424bc0 and the copy in f41010 return 0.5. The inline copies that
  branch `jae` on `x >= a` return 0 (`ramp_nan0` in port/attach/internal.h): RefineSide's ratio step,
  Score's direction and elevation first branches and its distance `L3 < Lc` branch, LengthFit's lower
  branches. Read from the disassembly; the tests do not reach NaN inputs there.

## 1. Where it runs

| Step | RVA | Notes |
|---|---|---|
| Component registration | 0x108940 | SwingPointHunter ClassInfo 0xb1f45b0, size 0x10278, ctor 0xf430a0 |
| Per-frame batch A (update slot +0x10) | 0xf40900 | For each active component: memset `S+0x9ab8` 0x2e00 bytes (candidate log), `S+0xc8b8 = 0`, `f41830(S, dt*[S+0x18])`, `f4a9b0(S)` |
| Async job | 0xf44c60 | Runs from HeroOrderedAsync (ClassInfo 0xb1f22d0; batch 0xf21fa0 / single 0xf220b0, handle +0x48). Body: `f423e0(S); f43170(S); jmp f49a60(S)` (tail jump at 0xf44c7e) |
| Per-frame batch B (slot +0x00) | 0xf40890 | For each active component with byte `S+0x10274` set: `f4a540(S)` (selection, reads the async ray results) |
| Slot +0x28 | 0xf40850 | empty |
| Commit to history | 0xf4a070 | called from 0x1119d70, 0x113f010, 0x113f490 |
| Synchronous hunt | 0xf4a1f0 | called from 0x113f010, 0x113f490 |

"Active" in all three per-frame paths (batch A, batch B, and the HeroOrderedAsync batch 0xf21fa0 before it
calls the job) means the component flags byte `S+0x25` has bit 0 set and bit 1 clear (high).

Constructor 0xf430a0 jumps to 0xf40a30 — high. It sets the engine header (vtables, 0x2d695d0 on
+0x20, +0x1c = +0x44 = 0) and zeroes `vol[i].id` for all 128 records. It also stores 0xffff in the nine u32
slots at +0x00..+0x20 of the selected record and of every queued record. Nothing else is written: the
remaining fields come from the component allocation. Fields no hunter function writes (fb6c, fb7c, fbcb,
fa78, the padding after +0x10274) are zero in the first recorded frame of every session, so the port
treats the allocation as zero-filled (`init_hunter`).

## 2. Per-frame entry point — high (ported: `init_hunter`, `hunter_frame`; oracle-verified by chaining)

Call order in every recorded frame of all 9 test set sessions and dev/attach-2 (hooks sph_select, sph_input,
sph_slope, sph_gather, sph_generate, sph_issue): BatchSelect and BatchPre on the main thread, then the job,
all within the same frame. The job runs on a worker thread except in 8 frames, where it ran on the main
thread (still after BatchPre). The only other patterns are frames cut off at the start or end of a
recording. SelectBest runs every frame, because GenerateCandidates always sets `pending`.
Script: `tests/attach/call_order.py <session dir>`.

```
frame N:
  batch B 0xf40890:  if S.pending (0x10274): f4a540(S)  # SelectBest: consumes the line tests issued in frame N-1
  batch A 0xf40900:  memset(S.log, 0, 0x2e00); S.logCount = 0
                     f41830(S, dt * [S+0x18])            # UpdateInputState (component time scale, 1 normally)
                     f4a9b0(S)                           # SlopeBounds
  job 0xf44c60:      f423e0(S)                           # GatherVolumes; sphere query only when not disabled
                     f43170(S)                           # GenerateCandidates, top-16 queue, sets pending
                     f49a60(S)                           # IssueLineTests: one async segment test per queued record
swing start (0x1119d70, 0x113f010, 0x113f490): f4a070(S)  # CommitHistory; scripted starts run f4a1f0 first
```

Port API (`port/include/msm2/attach.h`):

```
init_hunter(h)                                    # once, constructor on zeroed memory
hunter_frame(h, dt, InputHost&, VolumeDatabase&, LineTestService&)   # every frame the hunter is active
hunt_now(h, matrix, InputHost&, VolumeDatabase&, LineTestService&)   # synchronous hunt (scripted starts)
commit_history(h)                                 # when a swing starts from h.selected
```

The result of a frame is `h.selected` (valid when `selected.clear` is 1): attach point `p` (lift
removed), normal `n`, `anchor`, `volId`, `score`. It comes from the queries of the previous frame, so the
attach point lags the query by one frame. Everything else the swing code reads (`ideal`, `vel`, the logs)
is in the same struct.

What the host implements:

- `VolumeDatabase::query(center, radius, out, cap)`: the swing volumes whose bounding sphere touches the
  query sphere (`(dy*dy + dx*dx) + dz*dz <= (R + r)^2`, `r >= 0`), in storage order. The order matters:
  it decides grid order and ties. The hunter asks for center H, radius BroadSearchRadius + 3, cap 0x600.
- `LineTestService`: `issue(from, to)` starts a segment test (MSM2: collision profile 10, the hero
  excluded) and returns a handle. `hit(handle)` is read once, in the next frame's SelectBest, and the hunter
  then drops the handle. A synchronous host can run the test in `issue` and store the answer by handle.
  Records whose target is not finite get no test and keep handle 0; `hit(0)` is still called for them.
  The game getter (0x2beea10 -> 0x2bf3110 on the pool at 0xbea8440+0x90) reads handles as
  `generation << 16 | slot`: a slot >= 0x1000 (so kNoLineTest) is no hit, a generation that differs from
  the slot's current one is no hit. Handle 0 reads pool slot 0 if its generation is 0, so its answer
  depends on the pool state; a host may answer no hit.
- `InputHost`: config, camera, stick, hero matrix, mover velocity/floor, floor probes, ground height, dive
  and transition flags (section 3.1). An inactive hunter (component disabled) runs nothing that frame.

### 2.1 GTA host adapter (`gta/plugin/src/msm2host/hunter.{h,cpp}`)

`HostHunter` owns one Hunter: `reset()` = init_hunter, `frame(dt, HunterFrame, World&)` = hunter_frame,
`attachPoint(H, &AttachPoint)` = get_attach_point 0xf475b0 (what TransitionSwing reads), `commit()` =
commit_history, `state()`. `HunterFrame` carries what UpdateInputState reads from the engine (hero and
camera matrices, stick direction and magnitude, camera turn, mover velocity and floors, dive, transition
disabled, setting 0x5b, SwingPointParameters, tweaks). Volumes: `World::spheres` through
`GtaVolumeDatabase`. Line tests: `HunterLines`, `World::ray` run at issue time, handles laid out as in the
game (slot < 0x1000, generation >= 1, a replaced slot reads as no hit).

Where the adapter answers differently from MSM2:

| Query | MSM2 | Adapter | Evidence |
|---|---|---|---|
| flag_c6 0x14543b0 | actor component lookup | false | `fbc6` is 0 on all 65693 recorded frames of the 18-session test set |
| stick_idle 0xf30200, stick_override 0x145e9d0 | tracker bit +0x76e&0x20 / override actor | no-op | on all 15315 test set frames with stick magnitude < 0.05 the stick stays the flat camera forward |
| stick_assist 0xf310d0 | on when tracker +0x770 & 0x18 or tracker +0x314 > 0.0001 | off | not checked (the raw stick is not recorded) |
| floor_probe 0xf0bb50 | highest floor point of the hero's DropoffHunter (+0xe8; points +0x290, count +0x488) within `dist` horizontally | the same function over HostDropoff, whose probes run over World::sweep/ray (`dropoff-hunter.md`) | none |
| ground_height 0x145eda0 | ground under the point, -1e30 none | first hit of World::ray from p to p - (0, 200, 0) | |
| camera_turn_active / camera_turn_rate | `[cache+0x108]` = HeroCameraManager vf20 0x10595b0 / vf18 0x1059250: `+0x284` (stick_x) / `+0x2d4` (turn_vx) of the active camera's mover (cm+0x1a8, +0x1ac, +0x200) | `HunterFrame::camTurnActive/Rate` = the host FollowCameraMover's stick_x / turn_vx | ring entry exact on 68,540 of 68,543 test set frames against the follow mover recorded in the same frame (stick_x after mover_input, turn_vx after mover_integrate 0x3345fc0, which can change it); the 3 others are in low_swings at the end of a 50-frame stretch where the follow mover's turn update did not run; `tests/attach/host_inputs_check.py` |
| dive | `Actor_FindComponent(HeroStateFallLocal 0xb244fa0)` +0x3a8 (selects IdealAngleDive and LineLengthDiveTweak) | `HunterFrame::dive` = in Fall and the air driver image +0x3a8 | fbc8 is set only in HeroStateFall on the test set; same script |
| mover floor A | `[cache+0xf8]` MoverStandard +0x24c (its ground probe found ground; +0x440 is 9999999 without) with +0x1b8 (that ground's y), read after this frame's mover update | `HunterFrame::floorA/floorAY` = the host mover's ground ray (`moverFrame`, 200 m down) | `fb74` is never below the +0x1b8 of the next frame's Jump/Swing CheckTransitions mover dump and equals it on about half of those frames; it only matters within 4 m of the ground, where `min(H.y - 4, ground)` does not reach the ground |
| mover floor B | MoverStandard +0x278 with +0x25c | none (`floorB = false`) | STAND-IN: meaning not resolved (TransitionAirDive reads the same pair). On the test set's Jump/Swing CheckTransitions dumps it is set with floor A on 716 frames (air_tricks, swing_dive), never above +0x1b8, so it does not change `fb74` there; without floor A on 196 frames (web_wings) |

Offline check: `tests/attach/host_hunter.cpp` (`attach_host`, Linux build of hunter.cpp against a recorded
World) chains HostHunter against the port called directly with a reference InputHost and line service written
from this section, over every test set session.

## 3. Input state

### 3.1 0xf41830 UpdateInputState(S, dt) — high (ported, `port/attach/input.cpp`, oracle-verified)

Writes the hero, camera, stick and velocity fields used by everything below. The port is the reference;
the steps below are an outline, with these corrections found while porting:

- `fbc5` (set by HuntNow) skips the camera read, the stick read, the hero matrix and the mover read; the
  supplied matrix values stay.
- The ring entry is `|turnRate * dt|`, 0 when there is no camera, when `fbc5` is set or when virtual 0xa0
  is not above 0.01. It is written every frame before the stick is read.
- Stick: 0x144e060 (world direction, magnitude into `fb68`) unless `fbc5`; if 0xf310d0(tracker, 0) then
  0x1457950 rotates it toward the camera; if `0.05 > fb68`, `fb14` = flattened camera forward and
  0xf30200(tracker, &fb14) is called; then 0x145e9d0(actor, &fb14) may replace it.
- Velocity override: when `fa84` is set on entry, `fa78` is zeroed and `fa84` cleared. `fa78` replaces the
  velocity whenever it is nonzero.
- `w4 = sat(acos01(fb08, fb14)*2.8647888 - 0.5)` (camera forward against stick).
- Floor probes: a probe that returns the zero vector counts as the current `fb74`;
  `fb74 = max(max(probe16.y, fb74), probe8.y)`, then the ground height step.

Outline:

1. Camera matrix: from camera manager virtual 0x88 into `S+0xfac8`; if none, copy of hero matrix.
   Camera turn rate: virtual 0x90 if virtual 0xa0 > 0.01. The turn rate goes into a 60-entry ring
   `S+0xf984[60]`, index `S+0xfa74`.
2. `fb08` = `normalize3(fae8, 0, faf0)` (flattened camera forward, row 2 of camera matrix).
3. Stick: FUN_14144e060 (stick input), then 0xf310d0 and FUN_141457950(`fb14`, camera, π/4) produce
   the stick world direction `fb14`; `fb68` = stick magnitude. If `fb68 < 0.05`: `fb14 = fb08` and
   0xf30200 is called.
4. `camTurnAvg = sat(sum(ring60) * 2.8647888 - 1.5)`.
5. Hero matrix from the actor into `S+0xfa88` (translation `fab8` = H, row2 at `faa8`).
6. Velocity from MoverStandard virtual 0x80 into `fb5c` (vx, vy = `fb60`, vz). If `S+0xfa84`
   override flag is set, `fa78` replaces it.
7. Floor `fb74`: from mover+0x1b8 if mover+0x24c, max with mover+0x25c if mover+0x278; default
   -10000.
8. `f4a6d0` computes `fb38` (3D velocity direction, fallback hero forward row 2), `fb44`
   (horizontal velocity direction: `normalize3(fb38.x,0,fb38.z)` if `x²+z² >= 0.01`, else hero forward
   row), `fb50 = normalize3(fb44.z, 0, -fb44.x)`.
9. `tmp = f415c0(fb08, fb44, fb14, &fbc7)` (section 3.2).
10. Velocity is rotated toward `tmp`:

```
hs  = |vel.xz|
src = fb44 if hs >= 0.001 else tmp
w1 = sat(acos01(src,tmp)*1.9098593 - 0.6666667)       # 20°..50°
w2 = sat((hs - 10) * 0.1)
w3 = sat((fb68 - 0.1) * 3.3333333)
kk = 1 if fbc7 else w1*(1-w2)*w3
w4 = sat(acos01(src?, fb14)*2.8647888 - 0.5)          # first operand not resolved, see section 13
fb84 = (1 - w4) * camTurnAvg
t   = 1 if fbc7 else kk + (1-kk)*fb84
rot = slerp(src, tmp, t)
vel = (hs*rot.x, vy + hs*rot.y, hs*rot.z)
```

11. `f4a6d0` again (recomputes fb38/fb44/fb50 from the rotated velocity).
12. Ideal horizontal direction `fb20`:

```
d   = f415c0(fb08, fb44, fb14, &fbc7)
ang = acos01(fb44, d) * 57.295776
t   = 0 if fbc7 else max(1 - powf(sat((ang - 5)*0.025), 0.7), 0.08)
fb20 = normalize3(slerp(d, fb44, t))
if ang > 155: fb20 = -fb44
fb2c = normalize3(fb28, 0, -fb20.x)          # horizontal perpendicular of fb20
```

13. Floor probes (0xf0bb50 with 16.0 and 8.0), ground FUN_14145eda0 at `H+(0,10,0)`;
    `fb74 = max(min(H.y - 4, ground), fb74)`; `fb78 = H.y - fb74`.
14. `fb70 = 1 - sat((dot(fb14, fb44) - 0.5) * 2.5)` (stick misalignment weight, 0 when stick agrees
    with travel within ~60°).
15. `fb80 = max(min(vy*0.35 - 2.45, 0), -12) - 15` (lowest allowed attach dy).
16. `fbc8` = component(0x14b244fa0)+0x3a8 flag; `fbc9 = fbc8 && vy < -40`;
    `fbca` (hunting disabled) = transitionMgr+0x7c0 < 0 || 0x11387c0().

### 3.2 0xf415c0 StickTurnDirection(camFwd, velDir, stick, &reversedFlag) — medium

```
t   = sat(acos01(camFwd, velDir)*1.9098593 - 1)                 # 30°..60°
mid = slerp(camFwd, velDir, t)
ang = acos01(stick, mid) * 57.295776
out = stick
if ang > 90:
    if ang >= 135:
        out = slerp(stick, -mid, sat((ang-135)*0.028571429)*0.65 + 0.35); reversedFlag = 1
    else:
        out = normalize3(stick - dot(stick,mid)*mid)
return out
```

### 3.3 0xf4a9b0 SlopeBounds(S) — medium

Degrees. `fb8c` = min slope (straight ahead), `fb94` = min slope at 90°, `fb90` = min slope
behind, `fb98` = max slope.

```
a = 1 - sat((vy + 28) * 0.05)
p = -atan2(vy, |vel.xz|) * 2.291831 if |vel| > 0.0001 else 0
b = sat(p - 0.6)
c = sat((dot(fb14, fb08) - 0.85) * 10.000004)
h = sat((fb78 - 4) * 0.125)
m = min(h, c, b, a)
fb8c = ((3 - 13*m) - 20)*h + 20
fb90 = 25
fb94 = (18 - 25)*h + 25
fb98 = 70 - (1 - sat((vy + 30) * 0.06666667)) * 10
```

### 3.4 0xf490b0 MinSlopeForDirection(S, P) — high (decompilation checked against constants)

```
d = (P - H).xz
dir = normalize2(d) if |d| >= 0.001 else -fb08
a = acos01(dir, fb08) * 57.295776
if a >= 90: return lerp(fb94, fb90, sat((a - 110) * 0.025))
return fb8c + powf(sat((a - 5) * 0.015384615), 0.8) * (fb94 - fb8c)
```

## 4. Volume gathering: 0xf423e0 GatherVolumes(S) — medium

Source: spatial query `FUN_143159a10(0x1499e9dc0, sphere, outPtrs)` with sphere center `H`,
radius `cfg+0x08 + 3`. Returns up to 0x600 pointers (above that FUN_140f40f50(0x1499e9da0) is
called, an overflow report). Each pointer is a source volume `src` (float array):

| src offset | meaning |
|---|---|
| +0x00..+0x3f | world matrix (rows X, Y, Z, T) |
| +0x40..+0x48 | half-extents hx, hy, hz |
| +0x60..+0x68 | local anchor point |
| +0x6c | id (u32) |
| +0x70 | flags byte |

Setup: grid counts `S+0x9a60[16]` zeroed. X split planes `S+0x9aa0/a4/a8 = H.x - cfg8/2, H.x,
H.x + cfg8/2`, Z planes `S+0x9aac/b0/b4` same with H.z. Cells: 0 = (-inf, p0], 1 = (p0, p1],
2 = (p1, p2], 3 = (p2, inf); cell index = xCell*4 + zCell.

Per source volume (null pointers and every volume after the 128th are skipped; the loop does not stop).
Verified bit-exact (`port/attach/pipeline.cpp`, tests/attach):

```
C = src.T; (hx,hy,hz) = src.halfExt
halfDiag = len_ab(hz, hx)                      # robust 2D length, max(|hz|,|hx|) scaling
dist = len_ab(dz, dx);  dirXZ = dir_xz(dx, dz)  # (dx, dz) = (C - H).xz; unchanged if both 0
if dist > halfDiag + cfg8: skip
if !(min(min(|hz|,|hy|),|hx|) >= 0.001): skip   # NaN skips
yrel = C.y - H.y;  topRel = hy + yrel
if S.fbc4 and topRel > -2 - sat((vy - -30) * 0.033333335) * 8
   and !(dist >= (max(dirXZ.z*fb44.z + dirXZ.x*fb44.x, 0) * (cfgC - 28) + 33) + halfDiag):
    S.fbc4 = 0                       # "something reachable is near" flag cleared
ahead = (((I.y*hd + C.y) - H.y)*I.y + ((I.x*hd + C.x) - H.x)*I.x) + ((I.z*hd + C.z) - H.z)*I.z   # I = fb20
if !(ahead >= 0) and dist > halfDiag + 5: skip              # behind the ideal direction
if !(topRel >= min(fb80 - 2, 4)): skip                      # top too low
if yrel - hy > cfg10 + cfg10: skip                          # bottom too high
append record (below)
for xCell 0..3, zCell 0..3 (bounds -1e30, planes, +1e30):
    if C.x + hd > xlo and C.x - hd < xhi and C.z + hd > zlo and C.z - hd < zhi: grid[x*4+z].push(&rec)
```

### 4.1 Volume record (0xb4 bytes at `S+0x58 + i*0xb4`, count `S+0x5a58`, max 128) — medium

| off | S-relative (i=0) | content |
|---|---|---|
| +0x00 | +0x58 | id (src+0x6c) |
| +0x04 | +0x5c | index i |
| +0x08 | +0x60 | row0 X axis (w) |
| +0x18 | +0x70 | row1 Y axis (up) |
| +0x28 | +0x80 | row2 Z axis |
| +0x38 | +0x90 | row3 translation (box center) |
| +0x48 | +0xa0 | inverse matrix (FUN_143118e10), 64 bytes |
| +0x88 | +0xe0 | half-extents hx, hy, hz (hy scaled) |
| +0x94 | +0xec | copy of half-extents (hy scaled), used by f49570 |
| +0xa0 | +0xf8 | anchor world point |
| +0xac | +0x104 | flag `bottomFace` = bit0 && !bit1 |
| +0xad | +0x105 | flag `sixFaces` = bit4 && !bit1 (two-sided sides, own-index exclusion, face 5 enabled) |
| +0xae | +0x106 | flag `onlyFace1` = bit1 |
| +0xaf | +0x107 | bit2 (not read by this pipeline) |
| +0xb0 | +0x108 | flag `anchorMode` = bit3 |

Source flag bits (src+0x70), confirmed in the code that builds volumes from `SwingHintVolumePrius`
(0x42ee3c0, called by the SwingHintVolume component init 0x1007460) — high:

| bit | Prius field | effect in this pipeline |
|---|---|---|
| 0x01 | +0x08 AttachToBottom | bottom face (face 4) gets candidates, unless 0x02 |
| 0x02 | +0x0a ZFaceAttachOnly | only face 1 (the +Z face) |
| 0x04 | set for every component-owned volume by 0x1007460 | not read |
| 0x08 | set when the CustomLineAttach actor reference (+0x10) is set; 0x42ee450 stores that actor's position in volume-local coordinates at src+0x60 | anchor mode: candidates use the anchor point |
| 0x10 | +0x09 AttachToInterior | two-sided side faces and face 5, unless 0x02 |

DynamicMotion (Prius+0x0b) is not stored in the flags.

Handedness (high): world Y is up; the box axes are the rows of the source matrix, and the frame is
right-handed with the standard cross product (`row0 = cross(row1, row2)`, `row2 = cross(row0, row1)`):
that is how step 5 rebuilds a degenerate X or Z axis. A negative `row1.y` negates rows 0 and 1 (step 2),
which keeps the handedness and makes the Y axis point up. Faces 0..3 are ±row0 and ±row2, so they
face outward in either handedness; only the face tangents depend on it. In the recordings, 66 of
840830 gathered records are left-handed (all in the hitches session), and the rest are right-handed
(`attach_rec` prints this count). A generator should emit right-handed frames with row1 pointing up.

Record construction order:
1. Copy matrix, half-extents (twice), id, index, flags. Bytes +0xb1..+0xb3 are never written.
2. If `0 > row1.y`: multiply all four lanes of row0 and row1 by -1 (vmulps).
3. Anchor `+0xa0` from the source matrix (not the negated copy):
   `w.y = (a.z*m21 + a.x*m01) + (a.y*m11 + T.y)`, same pattern for z and x.
4. `s = Len(row1)`; `hy = s*hy` (both copies); `row1 = (1/s)*row1` (4 lanes). Rows 0 and 2 are not rescaled.
5. If `hx < 0.002`: `row0 = normalize3(cross(row1, row2))`, w = 0.
   If `hz < 0.002`: `row2 = normalize3(cross(row0, row1))`, w = 0.
6. Inverse matrix into `+0x48`.

## 5. Face extraction: 0xf45570 BuildFaces(volRec, out[6*15]) — high

Each face is 15 floats (0x3c bytes): `[0..2]` world normal, `[3..5]` local normal, `[6..8]` world
tangent, `[9..11]` local center, `[12..14]` world center. `r0,r1,r2,T` = record rows.

| face | world normal | local normal | tangent | local center | world center |
|---|---|---|---|---|---|
| 0 | r0 | (1,0,0) | -r2 | (hx,0,0) | T + r0*hx |
| 1 | r2 | (0,0,1) | r0 | (0,0,hz) | T + r2*hz |
| 2 | -r0 | (-1,0,0) | r2 | (-hx,0,0) | T - r0*hx |
| 3 | -r2 | (0,0,-1) | -r0 | (0,0,-hz) | T - r2*hz |
| 4 | -r1 | (0,-1,0) | r2 | (0,-hy,0) | T - r1*hy |
| 5 | -r1 | (0,-1,0) | r2 | (0,+hy,0) | T + r1*hy |

Faces 4 and 5 both face down: face 4 is the underside of the box, face 5 is a downward-facing plane
at the box top. The pipeline treats faces 4 and 5 as "ceiling" faces (argument `ceil = (i >= 4)` in
f4ad80, f46860, f4b830).

Face count = `6 if sixFaces else 4 + bottomFace`. Loop skips: if `onlyFace1`, every face except 1;
if `!bottomFace`, face 4.

## 6. Candidate generation: 0xf43170 GenerateCandidates(S) — high for control flow and constants (disassembly read in full)

### 6.1 Frame setup and ideal line

```
memset(S.queue, 0, 0x640); S.queueCount = 0; S.pending (0x10274) = 1
if S.fbca: return
falling = S.fbc8
(a0,a1,a2) = (C34,C38,C3c) if falling else (C28,C2c,C30)        # Cxx = cfg+0xxx
t1  = linstep(vy, -a2, -a1)
x10 = (a0 - C18)*(1 - t1) + C18
t2  = linstep(fb78, C40, C44)
base = C18 if C48 < 0 else C48
slope0 = lerp(base, x10, t2)
speed3 = len3(vel)
al = sat((max(dot(fb44, fb14), 0) - 0.4) * 1.818182)
t3 = linstep(speed3, C20, C24)
w  = (1 - al) * t3
fbb4 = lerp(slope0, C1c, w)            # ideal slope, degrees
fbb0 = lerp(C10, C14, w)               # ideal line length
if vy > 0:
    g = sat((vy - 1) * 0.047619); x8 = g*8; x10b = g*-5
else:
    x8 = (1 - linstep(vy, -C58, -C54)) * (C50 if falling else C4c); x10b = 0
hs = |vel.xz|
p  = powf(sat((hs - 25) * 0.05), 0.7)
fbb0 = max(p*10, x8) + fbb0 + fbbc    # fbbc = tracker+0x37c
fbb4 = (t2*x10b + fbb4) - t2*fbc0     # fbc0 = tracker+0x380
if fbc7: fbb0 = min(fbb0, 20); fbb4 = max(fbb4, 45)
(s, c) = sincos(fbb4 * 0.0174533)
fbac = s*fbb0; fba8 = c*fbb0           # vertical / horizontal reach of the ideal line
E = H + (0,1,0)
idealDir = normalize3(fb20*fba8 + (0, fbac, 0))
fbb8 = acos01(fb44, fb20) * 57.2958    # angle between travel and ideal direction
```

### 6.2 Per volume, per face

```
for v in S.vol[0 .. count):
    B = {matrix rows, inverse rows (+ (0,0,0,1)), half-extents, face record}   # 50-float struct, 6.3
    faces = BuildFaces(v)
    halfDiag = |(v.hx, v.hz)|
    faceCount = 6 if v.sixFaces else 4 + v.bottomFace
    excl = v.index if v.sixFaces else -1
    for i in 0 .. faceCount:
        if v.onlyFace1 and i != 1: continue
        if not v.bottomFace and i == 4: continue
        F = faces[i]; c = F.worldCenter; n = F.worldNormal
        zero closeOut (0x5c) and rayOut (0x5c)
        rel = c - E
        if rel.y + v.hy < fb80: continue
        if rel.y - v.hy > 50: continue
        if |rel.xz| - halfDiag > cfgC: continue
        fb9c = fbb4; fba0 = fb8c; fba4 = fba8          # per-face working copies
        behind = dot(rel, n) > 0                        # eye is on the back side
        hit = False
        if behind and i < 4 and v.sixFaces:
            negate F.worldNormal, F.localNormal, F.worldTangent;  hit = PlaneTest(fb20)
        elif i < 4:
            if not behind: hit = PlaneTest(fb20)
        else:                                           # ceiling face
            d = dot(n, idealDir)
            used = False
            if d <= -0.001:
                R2 = E + idealDir * (-dot(E - c, n) / d)
                cl = ClampToFace(B, R2)
                dist = len3(E - cl.p)
                if dist < 0.75*fbb0:
                    h = cl.p.y - E.y
                    L = min((h + fb78 + 1)*1.25, h + fb78 + 1 + 4, fbb0)
                    if L > dist:
                        hd = sqrt(max(L*L - h*h, 0))
                        vdir = 1.1 * (fb20*hd + (0,h,0))
                        ang = atan2(vdir.y, |vdir.xz|)
                        fb9c = min(fb9c - (0.33*fb9c - ang*18.907606), fb9c)
                        fba4 = max((hd - fba4)*0.33 + fba4, fba4)
                        hit = PlaneTest(vdir); used = True
            if not used and not behind: hit = PlaneTest(fb20)
        # closest point along the ideal horizontal direction
        s = 0.5 if behind else (min(fba4, |(E - rayOut.p).xz|) if hit else fba4)
        closeOut = ClampToFace(B, E + fb20*s); closeOut.behind = behind
        if not hit and dot(fb20, normalize2(closeOut.p - E)) < 0.2: continue
        fba0 = MinSlopeForDirection(S, closeOut.p)           # f490b0
        fb9c = max(fba0 + 2, fb9c)
        if i < 4:
            RefineSide(S, B, closeOut); if hit: RefineSide(S, B, rayOut)          # f45ac0
        else:
            RefineCeiling(S, B, closeOut); if hit: RefineCeiling(S, B, rayOut)    # f46370
        C = copy(closeOut)
        if hit: BlendRayAndClosest(S, E, closeOut, rayOut, C)                      # f41010
        if not WithinReach(S, C): continue                                         # f4b400
        # normal exposure: drop normals that point into another volume
        cnt = 0; slot = 0
        for k in (0, 1):                                  # only n0 and n1 are tested
            nk = C.normal[k]
            if nk == 0: continue
            probe = (C.x + nk.x, C.y - C.lift + nk.y, C.z + nk.z)
            if PointNearOtherVolume(S, probe, excl):       # f49570
                C.normal[k] = 0
            else:
                move nk into C.normal[slot]; zero its old slot if different; slot += 1; cnt += 1
        if cnt == 0: continue
        if CheckAttach(S, C, i >= 4) != 3: continue        # f4ad80
        if v.anchorMode:
            save C.p, C.lift; C.p = v.anchor; C.lift = 0
            if CheckAttach(S, C, i >= 4) != 3: continue
            restore C.p, C.lift
        for q in S.queue[0 .. queueCount):                  # duplicate test
            if |q.p + (0, q.lift, 0) - C.p|^2 < 0.01: goto next_face
        # occlusion by other gathered volumes
        from = H + (0,1,0);  to = C.p - (0, C.lift, 0) - C.offset
        blocked = SegmentHitsOtherVolume(S, from, to, &frac, excl)          # f44c90
        if blocked:
            rem = len3(H - C.p) * (1 - frac)
            if frac < 0.25 and rem < 2: blocked = False
            elif frac < 0.85 and rem < 10 and i < 4:
                lift2 = min(v.hy - C.v, 5)
                C.p += lift2 * v.row1;  C.v += lift2
                to = C.p - (0, C.lift, 0) - C.offset
                blocked = SegmentHitsOtherVolume(S, from, to, &frac, excl)
        L = S.log[S.logCount]
        L.p = C.p; L.normals = C.normal[0..2] (+0x0c..+0x2f); L.anchor(+0x30) = v.anchor
        L.blocked(+0x58) = blocked; L[+0x59] = 0; L[+0x5a] = v.anchorMode
        if blocked: continue
        # normal ordering: the nonzero normal with smallest |dot(n, fb20)| goes to slot 0
        swap C.normal[0] with C.normal[argmin_k |dot(C.normal[k], fb20)|, nonzero only]
        score = Score(S, C, i >= 4)                         # f46860, writes terms into L
        # top-16 queue
        if S.queueCount < 16:
            slot = S.queueCount; S.queueCount += 1
        else:
            for j in 0 .. 14:                               # one bubble pass, descending
                if q[j+1].score > q[j].score: swap(q[j], q[j+1])
            if score > q[15].score: zero(q[15]); slot = 15
            else: continue
        if not SwingClearsFloor(S, C, i >= 4):              # f4b830
            S.queueCount -= 1; L.blocked = 1; continue
        r = S.queue[slot]
        r.volId(+0x24) = v.id; r.p(+0x28) = C.p - (0, C.lift, 0); r.normal(+0x34) = C.normal[0]
        r.anchor(+0x40) = v.anchor; r.offset(+0x4c) = C.offset; r.lift(+0x58) = C.lift
        r.score(+0x5c) = score; r.anchorMode(+0x61) = v.anchorMode; r.reject(+0x62) = 0
        if score > 0: S.logCount += (S.logCount < 127)
```

Notes (high, from disassembly 0xf44363..0xf44b8f):
- The duplicate test compares the queued `p + (0, lift, 0)` (lifted point) to the candidate's lifted
  point.
- When the queue is full and the replacement slot 15 fails `f4b830`, `queueCount` is decremented to
  15 and the zeroed slot 15 stays outside the count. This loses one queued entry for the rest of the
  frame. Port this as is.
- When `f4b830` fails for a new slot `count-1` the same decrement removes it.
- The log slot is only advanced when the record is kept and `score > 0`; rejected candidates are
  overwritten by the next one.

PlaneTest(dir) (inline, high):

```
dn = dot(dir, n)
if dn > -0.001: return False
R = E + dir * (-dot(E - c, n) / dn)
rayOut = ClampToFace(B, R)
return True
```

### 6.3 The B struct (face context, 50 floats on the stack)

| float index | content |
|---|---|
| 0..15 | volume world matrix (rows X, Y, Z, T) |
| 16..27 | inverse matrix rows 0..2 |
| 28..31 | (0,0,0,1) |
| 32..34 | half-extents hx, hy, hz |
| 35..49 | face record (35..37 world normal, 38..40 local normal, 41..43 world tangent, 44..46 local center, 47..49 world center) |

### 6.4 Candidate struct C (0x5c bytes) — high

| off | float idx | content |
|---|---|---|
| +0x00 | 0..2 | point p (world, includes lift) |
| +0x0c | 3..5 | normal[0] (face normal) |
| +0x18 | 6..8 | normal[1] (edge normal when clamped past a u edge) |
| +0x24 | 9..11 | normal[2] (corner normal = normalize(n0 + n1)) |
| +0x30 | 12..14 | offset vector (edge push, subtracted before occlusion and line tests) |
| +0x3c | 15 | candidate line length Lc |
| +0x40 | 16 | candidate slope, degrees |
| +0x44 | 17 | lift (vertical offset added to p.y; removed when stored) |
| +0x48 | 18 | u coordinate on face |
| +0x4c | 19 | u half-extent |
| +0x50 | 20 | v coordinate |
| +0x54 | 21 | v half-extent |
| +0x58 | byte | clamped past a u edge |
| +0x59 | byte | behind flag |

### 6.5 0xf47c20 ClampToFace(B, P, out) — medium

```
rel = (P - T) * InvRot - F.localCenter           # local coordinates relative to face center
ln = F.localNormal
u = (ln.z, 0, -ln.x) if |ln.y| <= 0.999 else (ln.y, -ln.x, 0)
v = cross(ln, u)
su = dot(u, rel);  eu = |dot(u, halfExt)|
sv = dot(v, rel);  ev = |dot(v, halfExt)|
out.normal[0] = F.worldNormal
margin = min(eu*0.5, 2)
if ||su| - eu| < margin: su = (eu + 0.001) if su >= 0 else -(eu + 0.001)    # snap to just past the edge
if su > eu or su < -eu:
    e = u if su > eu else -u
    out.normal[1] = e * Rot                         # world edge normal
    out.normal[2] = normalize3(out.normal[0] + out.normal[1])
    out.edge (+0x58) = 1
su = clamp(su, -eu, eu); sv = clamp(sv, -ev, ev)
out.p = (su*u + F.localCenter + sv*v) * M
out.u = su; out.uExt = eu; out.v = sv; out.vExt = ev
```

Only the u axis gets edge snapping; for side faces u is horizontal, so the snap moves candidates to
vertical building corners. Fields not listed (offset, Lc, slope, lift) are left as they were.

### 6.6 0xf45ac0 RefineSide(S, B, P) — medium (every constant checked in decompilation)

Moves a side-face candidate along the face tangent and upward so that the line from the hero matches
the ideal length and slope. `n` = B face world normal, `tan` = B face world tangent.

```
d = P.p - H
lat = |dot(d, fb2c)|
k = sat((lat - 4) * 0.071428575); a6 = k*6; a14 = k*14
fwd = dot(d, fb20)
ref = fb20 if (|dot(fb44, n)| > 0.707 or fbb8 > 135) else fb44
pos = dot(ref, tan) >= 0
e = tan if pos else -tan                            # slide direction
ang = acos01(n, fb20)
t90 = sat((|90 - fbb8| - 30) * 0.033333335)
cn = |dot(n, fb20)|
cc = sat((0.9 - |cosf(ang)|) * 1.4285715)
slideW = lerp(cc, (2 - cn)*0.5, 1 - t90)
L = a14 + fbb0;            P.Lc = L
slope = max(a6 + fb9c, fba0);  P.slope = slope
(sn, cs) = sincos(slope * 0.017453292)
hLen = cs*L; vLen = sn*L
if hLen < fwd:
    vLen = vLen + (tanf(slope rad)*fwd - vLen)*0.66; hLen = fwd
over = hLen - fwd
slide = 0
if over > 0.0001:
    target = P.uExt if pos else -P.uExt
    room = |target - P.u|
    if not P.behind:
        slide = min(room, over) * slideW
    elif fbb8 > 40 and P.edge:
        slide = min((1 - linstep(fwd, 5, 16)) * linstep(fbb8, 40, 70) * 8, room)
        P.offset = e * slide
    P.p += e*slide;  P.u += slide if pos else -slide
    fwd = dot(P.p - H, fb20)
if slide < over - 0.25:
    hi = max(hLen*0.9, 16); lo = min(max(hLen*0.5, 8), hi - 2)
    vv = sqrt(max(L*L - fwd*fwd, 0))
    t = linstep(fwd, lo, hi)
    vLen = sqrt(t)*t*((fwd/hLen)*vLen - vv) + vv
need = vLen - d.y                                 # d.y from the original point
done = need
if need > 0.0001:
    room = |P.vExt - P.v|
    up = min(room, need)
    k1 = sat((room - 3) * 0.07692308); k2 = sat((fwd - 8) * 0.083333336)
    lift = min(3*k2 + 2*k1 + 3, need - up)
    P.lift = lift; P.p += up*B.row1; P.p.y += lift; P.v += up
    done = up + lift
    fwd2 = dot(P.p - H, fb20)
    if done < need - 0.25 and over - 0.25 < slide:
        hLen = sqrt(max(L*L - fwd2*fwd2, 0))
if hLen - fwd > 0.0001 and not P.behind:
    s2 = min(|target - P.u|, hLen - fwd) * slideW
    P.p += e*s2;  P.u += s2 if pos else -s2
return 1
```

`fwd` in the last test is the value after the first slide, not after the upward move.

### 6.7 0xf46370 RefineCeiling(S, B, P) — medium

```
E1 = H + (0,1,0); d = P.p - E1
dn = normalize2(d); elev = atan2(d.y, |d.xz|) * 57.295776
ke = sat((elev - 20) * 0.04)
d3 = len3(d); kd = sat((d3 - fbb0) * 0.1)
kv = sat((dn.x*vel.x + dn.z*vel.z - 20) * 0.04)
push = (1 - kd)*(1 - ke)*kv*8
P = ClampToFace(B, P.p + fb20*push)                # rewrites p, normals, u/v
d2 = P.p - E1; d3b = len3(d2)
lift = max(1 - sat((d2.y - 2)*0.1), 1 - sat((d3b - 6)*0.1)) * 4
P.lift = lift; P.p.y += lift
elev2 = atan2(P.p.y - E1.y, |d2.xz|) * 57.295776
dd = clamp((elev2 - elev)*0.66, -5, 5); diff = fb9c - elev2
if sign(dd) == sign(diff) and diff > 1:            # sign(x) = 1 if x >= 0 else -1
    P.slope = sat(dd/diff) * (elev2 - fb9c) + fb9c
P.Lc = fbb0
a = fbb0 - d3b; b = fbb0 - d3
if |b| < |a|: P.Lc = fbb0 + ((a - b)*0.5 if a >= 0 else -(a - b)*0.5)
```

When the slope branch is not taken `P.slope` keeps its previous value, which is 0 because the
struct is zeroed per face and ClampToFace does not write it (medium; this affects f489f0 and the
elevation term of the scorer for ceiling candidates).

### 6.8 0xf41010 BlendRayAndClosest(S, E, Fc, Rc, C) — medium

`C` enters as a copy of `Fc` (closest point). `Rc` is the ray hit.

```
angMin = 1e30
for k in 0..2:
    n = Rc.normal[k]
    if n.y < -0.9: angMin = 0
    elif n != 0: angMin = min(acos01(n, -fb20)*57.295776, angMin)
if angMin >= 70: return
lenF = |(Fc.p - E).xz|; dF = normalize2(Fc.p - E)
lenR = |(Rc.p - E).xz|; dR = normalize2(Rc.p - E)
aR  = acos01(dR, fb20)                       # radians
aFR = acos01(dF, dR)
k3 = sat(aFR*3.3703399 - 0.47058824)         # 8°..25°
k4 = sat(aR*8.185111 - 0.14285715)           # 1°..8°
k5 = 1 - sat((angMin - 30)*0.025)
t0 = linstep(35, lenF, lenR)                 # fraction where horizontal distance reaches 35
t  = min(max(t0, k5), ((1 - k4) - k5)*k3 + k5)
yF = Fc.p.y - Fc.lift; yR = Rc.p.y - Rc.lift
C.p = (lerp(Fc.x, Rc.x, t), lerp(yF, yR, t), lerp(Fc.z, Rc.z, t))
C.u = lerp(Fc.u, Rc.u, t); C.v = lerp(Fc.v, Rc.v, t)
C.lift = lerp(Fc.lift, Rc.lift, t); C.p.y += C.lift
if t > 0.9999: C.normal[0..2] = Rc.normal[0..2]
elif t > 0.0001 and |(Fc.p - Rc.p).xz|^2 > 0.001: C.normal[1] = C.normal[2] = 0
```

`t0` uses the linstep degenerate rule: if `|lenR - lenF| <= 0.0001`, `t0 = 0` when `lenF > 35`,
else `1` if `lenF < 35` else `0.5`.

### 6.9 0xf4b400 WithinReach(S, C) — medium

Globals (initial values read from .data): g9768 = 0.5, g976c = 0.70711, g9770 = 0.96593,
g9774 = 0.42262, g9778 = 0.99619, g977c = 0.57358 (at 0x99c9768..0x99c977c; cosines of 60°, 45°,
15°, 65°, 5°, 55°).

```
d = C.p - H; dn = normalize2(d); dh = |d.xz|
kA = sat((fbb8 - 10) * 0.022222223)
base = g976c if dot(fb44.xz, dn) <= 0 else g9768
f5 = sat((dot(d, fb20) - 20) * 0.041666668) * 0.2 + 0.6
kd = sat((dh - 12) * 0.071428575)
f6 = lerp(g9770, g9774, kA)
mx = max(dot(dn, fb14.xz), dot(dn, fb20.xz))
sameSide = ((fb44.z*fb20.x - fb44.x*fb20.z) > 0) == ((fb44.z*dn.x - fb44.x*dn.z) > 0)
thr = (base - f5) if sameSide else ((lerp(g9778, g977c, kA) - f6)*kd + f6 - f5)
if mx < thr*kA + f5: return False
c1 = max(dot(fb20, fb08), 0); c2 = max(dot(fb44, fb14), 0)
k  = sat((max(mx, 0) - 0.5) * 2.2222223)
f5b = c2*4 + 24
kh = sat((fb78 - 5) * 0.2)
maxDh = ((((cfgC - 45)*kh + 5)*c1 + 8)*c2 + 32 - f5b)*k + f5b
return dh <= maxDh
```

### 6.10 0xf49570 PointNearOtherVolume(S, P, exclIndex) — medium

Finds the grid cell containing `P.xz` (planes at `S+0x9aa0` and `S+0x9aac`, section 4), then for
every record pointer in that cell whose `index != exclIndex`: transforms `P` by the record inverse
matrix (+0x48), clamps each local component to `±halfExtCopy` (+0x94..+0x9c) and returns true if the
squared distance from the clamped point is `< 0.0625` (P within 0.25 of the box).

### 6.11 0xf4ad80 CheckAttach(S, C, ceil) → 0/1/2/3 — high for constants (disassembly call sites checked)

3 = accept, 1 = too low, 2 = too low for a lateral attach near the floor, 0 = reject.

```
dx = C.x - H.x; dz = C.z - H.z; dy = (C.y - C.lift) - (H.y + 1)
dh = |(dx, dz)|; elev = atan2(dy, dh) * 57.295776
r = (sat((elev - 20)*0.04) + 1) * 5
farEnough = ceil or r*r < dx*dx + dy*dy + dz*dz
if not (dy <= 60.001 and dy >= fb80 and dh <= cfgC and farEnough): return 0
v = (dx, dy, dz)
if dot(fb20, fb44) > 0.85:
    lat = dot(v, fb50); a = |lat|
    f = linstep(a, 16, 25) + 1 if a >= 16 else linstep(a, 10.56, 16)
    if dy + fb78 < f*10: return 2
    v = v - lat*fb50
elevV = -pitch(v) * 57.295776
arc = (155 - elevV) * 0.017453292 * len3(v)          # swing arc length
spd = min(len3(vel), 60)
tArc = 1e30 if spd <= 0.01 else arc / spd
minT = 0.66 if ceil else linstep(spd, 25, 55)*0.35 + 1
if not (tArc >= minT or arc >= 35): return 0
if not ceil:
    base = 8 if fbc6 else 12
    if dh < 20:
        minH = linstep(dh, 12, 20)*(4 - base) + base
    else:
        t7 = linstep(dh, 20, 28)
        t6 = linstep(vy, -15, -3); f6 = 1 - (1 - t6)*0.75
        t5 = linstep(-pitch(fb38)*57.295776, 30, 70)
        minH = 4 - f6*(t5*(1 - t7) + t7)*9
    if dy < minH: return 1
    if fba0 <= elev <= fb98: return 3
    return 0
else:
    y0 = C.y - C.lift
    if y0 - H.y < 2: return 1
    if len3(dx, y0 - H.y, dz) >= 4 and len3(dx, C.y - H.y, dz) >= 6:
        if elev <= clamp(fb9c + 4, 70, 85): return 3
    return 0
```

Here `pitch(fb38)` is `-atan2(fb38.y, |fb38.xz|)`, so `-pitch(fb38)*57.3` is the velocity
elevation (positive when rising). `fbc6` = FUN_1414543b0(actor) (unresolved meaning).

### 6.12 0xf44c90 SegmentHitsOtherVolume(S, from, to, &frac, exclIndex) — medium

For each gathered record `i != exclIndex` (loop index), test the segment against the oriented box
(record matrix +0x08, half-extents `max(h - 0.005, 0.001)`) using FUN_1430d54c0. Returns 1 on the
first box hit in record order and writes that box's hit fraction; it does not search for the nearest
hit.

### 6.13 0xf4b830 SwingClearsFloor(S, C, ceil) — medium (FUN_14132a410 semantics low)

```
d = C.p - H; L3 = len3(d)
elev = atan2(normalize3(d).y, |normalize3(d).xz|) * 57.295776
if elev > 55: return True
vdir = (fb38.x, min(fb38.y, -0.01), fb38.z)
FUN_14132a410(C.p, H, vdir, axisOut, _, angleOut, 0)       # swing plane axis and angle
if H.y - L3 >= fb74: return True                           # rope cannot reach the floor
rot = axis_angle(axisOut, (90 - angleOut) * 0.017453292)    # FUN_1431235c0
low = rotate(-d, rot)                                       # FUN_1431297d0
yLow = C.p.y + low.y - fb74
if yLow < 0 and |yLow| > L3*0.55: return False
return C.p.y >= fb74 + (6 if ceil else 8)
```

## 7. Scorer: 0xf46860 Score(S, C, ceil) — high (disassembly read in full)

Higher is better; −1 is a hard reject. Terms are written to the current log slot:
`+0x3c` T1, `+0x40` T2, `+0x44` T3, `+0x48` T4, `+0x4c` T5, `+0x50` total. `W = fb70`.
Global byte 0x99c9798 (`useOffsetDir`) is 1 in the shipped .data.

```
d = C.p - H
dirXZ = normalize3(d.x, 0, d.z); Dh = |(d.x, d.z)|
for each nonzero n in C.normal[0..2]:
    if dot(n, fb44) < -0.7 and dot(n, -dirXZ) < 0.1: return -1

# T1: face facing
tf = 1
if not ceil: tf = lerp(FacingIdeal(S, C, dirXZ), FacingSide(S, C), W)     # f48260, f48550
off = OffsetForNormal(H, C.p, fb20, C.normal[0])                          # f492c0
Q = (C.p + off - H).xz
dirQ = normalize2(Q) if useOffsetDir else dirXZ
A1 = acos01(fb14, fb44); A2 = acos01(fb14, dirQ)                          # radians
A3 = acos01(fb20, dirQ) * 57.2958                                         # degrees
sideStick = (fb44.z*fb14.x - fb44.x*fb14.z) > 0
sideCand  = (fb44.z*dirXZ.x - fb44.x*dirXZ.z) > 0
g  = sat(A1*4.40737 - 0.384615)                                           # 5°..18°
s  = fb50 if sideStick else -fb50
mx = max(dot(n, s) for nonzero n)  (initial -1e30)
p  = sat((mx - 0.6)*2.857143) * g * 0.4
al = sat((dot(dirXZ, fb44) - 0.92) * 16.6667)
T1 = (al*p + (1 - p)) * tf

# T2: direction relative to ideal direction
hd  = sat((Dh - 4) * 0.166667)
lo  = (50 - 35*hd)*W
mid = (50 - 40*hd)*W + 30
hi  = (35 - 25*hd)*W + 60
if A3 >= mid: a2 = 0.5 - 0.5*linstep(A3, mid, hi)
else:         a2 = 1 - 0.5*linstep(A3, lo, mid)
if sideStick != sideCand:
    a2 *= 1 - sat(A1*2.49112 - 0.521739) * sat(A2*2.20368 - 0.153846) * 0.8
if useOffsetDir: a2 *= 1 - sat((Dh - 25)*0.04) * 0.05
T2 = a2 * (1.25 - 0.4*W)

# T3: distance
L3 = len3(d); Lc = C.Lc
r = LengthFit(Lc, C.slope, d, A3)                                          # f489f0
if L3 >= Lc: q = (1 - linstep(L3, Lc, 3*Lc)) * 0.66
else:        q = (1 - linstep(L3, 0.5*Lc, Lc)) * 0.33 + 0.66
T3 = lerp(r, q, W) * (0.3*W + 0.55)

# T4: elevation match
elev = atan2(d.y, Dh) * 57.2958
de = |elev - C.slope|
u = 1 - sat((A3 - 5)*0.111111)
b4 = 2*u + 2; l4 = 4*u + 6; c4 = 7*u + 30
b4 = (3 - b4)*W + b4; l4 = (6 - l4)*W + l4; c4 = (40 - c4)*W + c4
if de >= l4: t = linstep(de, l4, c4); x11 = (1 - t)*0.48;        x12 = (1 - t)*0.2
else:        t = linstep(de, b4, l4); x11 = (1 - t)*0.12 + 0.48; x12 = (1 - t)*0.05 + 0.2
T4 = x11 - x12*W

# T5: turning with the stick
mn = min(dot(fb44, n0), dot(fb44, n1) if n1 != 0, dot(fb44, n2) if n2 != 0)   # n0 unguarded
kn = sat((mn + 0.9) * 3.333334)
kv = sat((dot(dirXZ, fb38) + 0.2) * 1.5384616)
kc = sat((dot(dirXZ, fb08) + 0.2) * 1.5384616)
A5 = acos01(fb14, fb08) * 57.2958
v5 = (sat((A5 - 10)*0.0285714) + 1)*0.5 if A5 >= 10 else sat((A5 - 3)*0.142857)*0.5
sel = v5 if sideStick == sideCand else 0
T5 = (max(sel*0.8, W) * kv) * ((kn*0.4) * kc)

total = ((T4 + T5) + T3) + (T2 + T1)
```

Summation order is as written (matters for bit-exact float results).

### 7.1 0xf48260 FacingIdeal(S, C, dirXZ) — high

```
flag = False; m = -1; idx = -1
for k, n in nonzero normals:
    dI = dot(fb20, n)
    if (dI > 0 and dot(cross(d, fb20), cross(d, n)) > 0) or dot(d, n) < 0: flag = True
    if |dI| < |m| (first normal always taken): m = dI; idx = k
log[+0x54] = idx
if not flag: return 0
r = 1 - |m|
if m < -0.8:
    return max((1 - sat((m + 0.95)*6.666668)) * sat(((C.uExt - C.u) - 2)*0.166667) * 0.65, r)
return r
```

`d = C.p - H`. `C.uExt - C.u` reads floats 19 and 18 of the candidate (distance to the u edge).

### 7.2 0xf48550 FacingSide(S, C) — medium

```
if dot(fb44, fb20) > 0.99: return 0
s = fb50 if (fb44.z*fb20.x - fb20.z*fb44.x) <= 0 else -fb50
acc = 1; mx = -1; cnt = 0
for n in nonzero normals:
    a = dot(n, fb44); b = dot(n, s)
    acc = min(min(a, acc), b); mx = max(max(a, mx), b)
    lo = min(a, b)
    if lo > 0:
        sA = 1 if (n.x*fb44.z - fb44.x*n.z) >= 0 else -1
        sB = 1 if (n.x*s.z - n.z*s.x) >= 0 else -1
        if sA != sB: mx = 1
        cnt += 1
    elif lo > -0.2: cnt += 1
return sat((acc + 0.88)*3.0303032) * max(mx, 0) * ((cnt - 1)*0.07 + 1 if cnt > 1 else 1)
```

### 7.3 0xf492c0 OffsetForNormal(H, P, f, n) — medium

```
dv = (P - H).xz;  dn = normalize2(dv)
t = dot(dv, f.xz) / |f|^2 if |f|^2 > 1e-15 else 0
perp = H + f*t - P
m = min(len3(perp), |dot(dv, n.xz)|)
c = |dot(n, f)|
e = max(dot(f.xz, dn), 0)
k = sat((m*(1 - c)*e - 1) * 0.09090909)
return n * 6 * powf(k, 0.7)
```

### 7.4 0xf489f0 LengthFit(Lc, slope, &d, A3) — high

```
u  = 1 - sat((A3 - 4)*0.125)
w  = 3*u + 5
Lx = (0.2*u + 1.8)*Lc
d3 = len3(d); dh = |d.xz|; dv = |d.y|
(sn, cs) = sincos(slope * 0.0174533)

def far(x, base, lx, l25):                # x beyond the ideal
    return powf(1 - linstep(x, base, lx), 1.25) if x < lx else -0.5*linstep(x, lx, l25)

pA = far(d3, Lc + w, Lx, 2.5*Lc) if d3 >= Lc else powf(linstep(d3, 0, Lc - w), 1.25)
hL = cs*Lc
pB = far(dh, cs*w + hL, cs*Lx, cs*2.5*Lc) if dh >= hL else powf(linstep(dh, 0, hL - 0.35*cs*w), 1.25)
vL = sn*Lc
if dv >= vL: pC = far(dv, sn*w + vL, sn*Lx, sn*2.5*Lc)
else:        base = vL - sn*w; pC = powf(linstep(dv, 0.35*base, base), 1.25)
return 0.33*pA + 0.5*pB + 0.165*pC
```

## 8. Line tests and selection

### 8.1 0xf49a60 IssueLineTests(S) — medium

```
O = H + (0, 1.5, 0)
filter = FUN_142bcdee0(buf, 10); FUN_142bd6cd0(buf, 0); FUN_142bd6bc0(buf, S.actor)   # profile 10, exclude hero
buf.flags(+0x14) &= ~1; if buf.u16(+6) == 0xffff: buf.u16(+6) = 0; buf.u16(+6) |= 0x100
for r in S.queue[0 .. queueCount):
    T = r.p - r.offset                      # +0x28 minus +0x4c
    if any component of T is inf/nan: continue
    D = T - O; L = len3(D)
    len = max(min(L - 1, 4), L - 3)         # stop 1..3 m short of the point
    end = O + D * (len / |D|)  (if |D|^2 < 1e-15: end = O, end.x += len)
    r.handle(+0x00) = FUN_142c006d0(g_0x149f57530, _, buf, &O, &end, 0, 2, 0x14541b780)
FUN_142bd6b90(buf)
```

### 8.2 0xf4a540 SelectBest(S) — high

```
zero S.selected (+0xfbcc .. +0xfc2f)
for r in queue: r.clear(+0x60) = (FUN_142beea10(&r) == 0)       # no hit on the line test; the getter
                                                                # (0x2bf3110) always sets r.handle = 0xffff
for r in queue (index order):
    if r.clear and r.score > S.selected.score (+0xfc28, starts 0) and r.reject(+0x62) == 0:
        copy r[0x00..0x5f] to S.selected; S.selected[+0x60..+0x63] = r[+0x60..+0x63]; S.valid(+0xfc2c) = 1
S.pending (+0x10274) = 0
if S.valid and g_0x14b24b630: f475b0(...)                        # debug draw of the attach point read (below)
```

Ties keep the earlier record. Only records with `score > 0` can be selected.

Line test result getter `0x2beea10(&handle)` -> `0x2bf3110(svc+0x90, &handle)`: handle = `(generation << 16)
| slot`; slot >= 0x1000 gives null; otherwise the slot entry matches when its u16 generation equals the
handle's; state byte 3 becomes 4 (consumed); returns `entry.result + 0x30` when the result has a nonzero
hit count (u16 at +0x3a), else null. The handle is overwritten with 0xffff on every path. Records that got
no test (non-finite target) keep handle 0 from the memset.

### 8.3 Queued / selected record (100 bytes; queue at `S+0xfc30 + j*100`, count `S+0x10270`; selected at `S+0xfbcc`)

| off | content |
|---|---|
| +0x00 | async line test handle (u32) |
| +0x24 | volume id |
| +0x28 | attach point (lift removed) — selected copy at `S+0xfbf4` |
| +0x34 | normal[0] |
| +0x40 | volume anchor point |
| +0x4c | offset vector |
| +0x58 | lift |
| +0x5c | score — selected at `S+0xfc28` |
| +0x60 | byte, line clear — selected valid byte `S+0xfc2c` |
| +0x61 | byte, anchorMode |
| +0x62 | byte, reject (never set in this pipeline; set elsewhere or unused) |

### 8.4 Candidate log record (0x5c; `S+0x9ab8 + k*0x5c`, count `S+0xc8b8`, max 127)

| off | content |
|---|---|
| +0x00 | point |
| +0x0c..+0x2f | normals 0..2 |
| +0x30 | volume anchor point |
| +0x3c..+0x50 | score terms T1, T2, T3, T4, T5, total |
| +0x54 | index of normal chosen in f48260 |
| +0x58 | blocked byte |
| +0x59 | 0 |
| +0x5a | anchorMode |

## 9. Synchronous path and commit

### 9.1 0xf4a1f0 HuntNow(S, Mat4* m) — medium

```
S.heroMatrix (fa88) = *m; S.camMatrix (fac8) = *m
fb08 = normalize3(m.row2.x, 0, m.row2.z); fb14 = same (flattened)
fb68 = 1; fbc5 = 1
if S.pending: f4a540(S)
memset(S.log, 0, 0x2e00); S.logCount = 0
f41830(S, 0); f4a9b0(S)
f423e0(S); f43170(S); f49a60(S)
fbc5 = 0
```

Used to run a query from a supplied matrix (callers 0x113f010, 0x113f490). With `fbc5 = 1` some
inputs in f41830 are taken from the supplied matrix instead of the camera and stick (medium).

### 9.2 0xf4a070 CommitHistory(S) — medium

```
memcpy(S+0xc8bc, S.log, 0x2e00); S+0xf6bc = S.logCount
idx = (S+0xf980 + 1) & 7; S+0xf980 = idx
push fb14, fb20, fb38, fb44, fab8 (H), fbf4 (selected point), fb08 into 8-entry vec3 rings
S+0xf960[idx] = fb70
```

## 10. SwingPointHunter field table

| off | type | meaning | written by |
|---|---|---|---|
| +0x10 | ptr | owning Actor | ctor |
| +0x48 | ptr | cfg = HeroTraversalTracker+0x418 | ctor/init |
| +0x50 | ptr | HeroPointerCache (tracker = *(+0x50)+0x250) | ctor/init |
| +0x58 | rec[128] | volume records, 0xb4 each | f423e0 |
| +0x5a58 | u32 | volume count | f423e0 |
| +0x5a60 | ptr[16][128] | grid cells | f423e0 |
| +0x9a60 | u32[16] | grid cell counts | f423e0 |
| +0x9aa0 | f32[3] | grid X planes | f423e0 |
| +0x9aac | f32[3] | grid Z planes | f423e0 |
| +0x9ab8 | log[127] | candidate log, 0x5c each | f43170, f46860 |
| +0xc8b8 | u32 | log count | f43170 |
| +0xc8bc | log[127] | previous log copy | f4a070 |
| +0xf6bc | u32 | previous log count | f4a070 |
| +0xf960 | f32[8] | fb70 history | f4a070 |
| +0xf980 | u32 | history index (mod 8) | f4a070 |
| +0xf984 | f32[60] | camera turn ring | f41830 |
| +0xfa74 | u32 | ring index | f41830 |
| +0xfa78 | vec3 | velocity override | external |
| +0xfa84 | byte | velocity override flag | external |
| +0xfa88 | mat4 | hero world matrix (H = +0xfab8, forward row2 = +0xfaa8) | f41830, f4a1f0 |
| +0xfac8 | mat4 | camera matrix | f41830, f4a1f0 |
| +0xfb08 | vec3 | flat camera forward | f41830 |
| +0xfb14 | vec3 | stick world direction | f41830 |
| +0xfb20 | vec3 | ideal horizontal direction | f41830 |
| +0xfb2c | vec3 | horizontal perpendicular of fb20 | f41830 |
| +0xfb38 | vec3 | velocity direction (3D) | f4a6d0 |
| +0xfb44 | vec3 | horizontal velocity direction | f4a6d0 |
| +0xfb50 | vec3 | horizontal perpendicular of fb44 | f4a6d0 |
| +0xfb5c | vec3 | effective velocity (vy = +0xfb60) | f41830 |
| +0xfb68 | f32 | stick magnitude | f41830 |
| +0xfb70 | f32 | stick misalignment weight W | f41830 |
| +0xfb74 | f32 | floor height | f41830 |
| +0xfb78 | f32 | height above floor | f41830 |
| +0xfb80 | f32 | lowest allowed attach dy | f41830 |
| +0xfb84 | f32 | camera-turn blend | f41830 |
| +0xfb88 | f32 | tuning lookup id 0x5b (not read by this pipeline) | f41830 |
| +0xfb8c/90/94/98 | f32 | slope bounds (min ahead, min behind, min at 90°, max) | f4a9b0 |
| +0xfb9c | f32 | per-face working slope | f43170 |
| +0xfba0 | f32 | per-face min slope | f43170 |
| +0xfba4 | f32 | per-face horizontal reach | f43170 |
| +0xfba8/+0xfbac | f32 | ideal horizontal / vertical reach | f43170 |
| +0xfbb0 | f32 | ideal line length | f43170 |
| +0xfbb4 | f32 | ideal slope, degrees | f43170 |
| +0xfbb8 | f32 | angle(fb44, fb20), degrees | f43170 |
| +0xfbbc/+0xfbc0 | f32 | tracker+0x37c length add, tracker+0x380 slope subtract | f41830 |
| +0xfbc4 | byte | "no near volume" flag, cleared in f423e0 | f423e0 |
| +0xfbc5 | byte | synchronous hunt in progress | f4a1f0 |
| +0xfbc6 | byte | FUN_1414543b0(actor) | f41830 |
| +0xfbc7 | byte | stick reversed (≥135°) | f415c0 |
| +0xfbc8 | byte | alternate (falling) config set | f41830 |
| +0xfbc9 | byte | fbc8 && vy < -40 | f41830 |
| +0xfbca | byte | hunting disabled | f41830 |
| +0xfbcc | rec | selected record (100 bytes) | f4a540 |
| +0xfc2c | byte | selected valid | f4a540 |
| +0xfc30 | rec[16] | queue | f43170, f49a60 |
| +0x10270 | u32 | queue count | f43170 |
| +0x10274 | byte | results pending | f43170, f4a540 |

## 11. Config fields (`cfg = *(S+0x48)` = HeroTraversalTracker+0x418)

`cfg` is a `SwingPointParameters` (names from reflection, see `config.md`; `fbc8` selects the Dive
variants).

| cfg off | field | read in | meaning |
|---|---|---|---|
| +0x08 | BroadSearchRadius | f423e0 | gather radius: query sphere radius = value + 3, grid half-size = value/2, XZ slack |
| +0x0c | NarrowSearchRadius | f423e0 (−28), f43170, f4ad80, f4b400 (−45) | max horizontal attach distance |
| +0x10 | IdealLineLengthForward | f43170, f423e0 (2×) | ideal length at low speed; 2× = max height of a box bottom above hero |
| +0x14 | IdealLineLengthTurn | f43170 | ideal length at speed |
| +0x18 | IdealAngleForward | f43170 | ideal slope at end of the vy range / default base slope |
| +0x1c | IdealAngleTurn | f43170 | ideal slope at speed |
| +0x20, +0x24 | IdealAngleTurnSpeedMin/Max | f43170 | speed linstep range (3D speed) |
| +0x28, +0x2c, +0x30 | IdealAngleFall, IdealAngleFallSpeedMin/Max | f43170 | slope at low fall speed, vy range (−a2..−a1) — normal |
| +0x34, +0x38, +0x3c | IdealAngleDive, IdealAngleDiveSpeedMin/Max | f43170 | same, used when fbc8 |
| +0x40, +0x44 | NearGroundDistanceMin/Max | f43170 | height-above-floor linstep range |
| +0x48 | NearGroundAngle | f43170 | base slope override (used if ≥ 0) |
| +0x4c / +0x50 | LineLengthFallTweak / LineLengthDiveTweak | f43170 | extra length when vy ≤ 0 (normal / fbc8) |
| +0x54, +0x58 | LineLengthTweakSpeedMin/Max | f43170 | vy linstep range for that extra length (−C58..−C54) |

Tracker fields: +0x37c `HeroMomentumStage.LineLengthTweak` → fbbc (length add), +0x380
`HeroMomentumStage.LineAngleTweak` → fbc0 (slope subtract).

## 12. Globals

| address | value in .data | use |
|---|---|---|
| 0x99c9768..0x99c977c | 0.5, 0.70711, 0.96593, 0.42262, 0.99619, 0.57358 | f4b400 direction thresholds |
| 0x99c9798 | byte 1 | f46860 `useOffsetDir` |
| 0x14b24b630 | byte (bss) | debug draw toggle (calls the attach point read f475b0) |
| 0x1499e9dc0 | object | volume spatial registry queried by f423e0 |
| 0x149f57530 | object | async raycast service used by f49a60 |

## 13. SwingCollider — high (ported, `port/attach/collider.cpp`, oracle-verified, disassembly read in full)

Lives at `C = HeroStateSwingLocal + 0x140`, size 0x258. It uses the same async collision service as the
hunter: issue now, read the result on a later frame. The result getter 0x2beea10 consumes the handle
(writes 0xffff). Layout (`port/include/msm2/attach_collider.h`):

| off | field |
|---|---|
| +0x00 | wall ray handles [9] (u32) |
| +0x24 | look-ahead sweep handles [7] |
| +0x40, +0x50 | side sweep handles A[4], B[4] |
| +0x60 | swing line ray handle |
| +0x68 | owner (HeroStateSwingLocal's actor; position at owner+0x404, velocity at owner+0x598) |
| +0x70, +0x7c, +0x88 | line from, line to, line hit position |
| +0x94 | line fraction (-1 = pending) |
| +0x98 | line blocked time |
| +0x9c, +0xb8, +0x10c | look-ahead distance [7], hit [7], normal [7] |
| +0x160, +0x170 | side distance A[4], B[4] |
| +0x180, +0x1b0, +0x1e0, +0x210 | side hit A, hit B, normal A, normal B [4] |
| +0x240 | side vector |
| +0x24c | stuck time |
| +0x250 | wall ray pending (byte) |

Call graph: HeroStateSwingLocal_Update 0x133bf70 calls 0x14686c0 (Issue: wall plant 0x1467270, swing
line ray inline, tail jump to IssueLookAheadTests 0x1466cd0). UpdateMotion 0x133b2b0 calls
SwingCollider_Update 0x14684c0 (stuck timer, then line result 0x14678c0 and sweep results 0x1467590).
0x1330070 calls the line check 0x1468470 with `dt = (float)` of the double at 0xc10e6e8. 0x1466b70 is
a jump to WallHit 0x1467aa0.

Issue (H = hero position, the hero matrix translation from 0x29ba760; v = owner velocity):

```
if wallPlant (component 0xc22b320 +0x1a8):          # 0x1467270; wallPending = wallPlant
    n = Norm(v); u = -n.x; w = n.z (normalized as a 2D pair when nonzero)
    for i in 0..2: a = i*0.35 - 0.35; (x0, z0) = (w*a + H.x, u*a + H.z)
      for j in 0..2: y = (j*0.65 - 0.65) + (H.y + 1.25)
        handle[3i+j] = ray((x0, y, z0), (x0 + n.x, y + n.y, z0 + n.z))
line: from = H + (0,2,0); to = attach point (0x1339540); fraction = -1; lineHandle = ray(from, to)
look-ahead (0x1466cd0): d = flat v, normalized when nonzero; O = H + (0,1.2,0)
    r = Rotate(d, AxisAngle(up, 0.27925)); step = AxisAngle(up, -0.09308)
    for i in 0..6: sweep(O, O + 40*r, radius 0.65 if i == 3 else 0.2); r = Rotate(r, step)
    side = normalized (d.z, 0, -d.x)
    for i in 1..4: k = 2i; P = O + k*d
        sweepA[i-1] = sweep(P, P + 40*side, 0.2); sweepB[i-1] = sweep(P, P - 40*side, 0.2)
```

Results:

```
line read (0x14678c0): only if 0 > fraction and ready(lineHandle)
    hit: fraction, lineHit = result; miss: fraction = 1, lineHit = 0
    len = Len(from - to); k = sat((len - 5) * 0.0909)
    if !(fraction >= 0.1) or !(fraction*len >= 2k + 2): blocked += dt else blocked = 0
sweep reads (0x1467590): all 15 read every call, look-ahead first, then A0, B0, A1, B1, ...
    miss: dist 40, hit and normal 0; hit: dist = |hit.xz - owner.xz| (robust 2D length)
update (0x14684c0): stuck += dt if !(|mover| >= 2) and !(|mover| >= 0.25|v|) and |v| > 2 and
    TimeInState > 0.5, else stuck = 0; then the line read and the sweep reads
line check (0x1468470): line read, then broken = !(0.05 >= stuck) or !(0.1 >= blocked)
wall hit (0x1467aa0): false unless wallPending; clears it; reads the 9 wall rays in order and
    returns false at the first miss (later handles stay unconsumed). Per grid point k = 3r + c, sums
    the unit normals of the triangles to its grid neighbours (up to four, each
    Norm(cross(Norm(P[a]-P[k]), Norm(P[b]-P[k])))), averages by count, accumulates all nine and returns
    Norm(sum / 9).
```

`|mover|` is the mover component's velocity (vtable 0x80); TimeInState is 0x3673d70. Exact constant
bits are in the port.

## 14. Unresolved

- f41830 helpers 0x144e060 (stick read), 0xf310d0, 0x1457950, 0xf30200, 0x145e9d0: ported as host
  calls (`InputHost`), their internals are not.
- `fb88` (game setting 0x5b via 0x3603c70, the same value the swing driver stores in `+0x474`) is written
  but not read by any function in this pipeline.
- `fbc6` = FUN_1414543b0(actor): meaning unknown (switches base min height 12 vs 8 in f4ad80).
- `fbc8` source component 0x14b244fa0 +0x3a8: assumed "falling / alternate config".
- Resolved by the bit-exact port: 0x132a410 is `Swing_ArcAngles` (port/swing/arc.h), 0x31235c0 AxisAngle,
  0x31297d0 Rotate, 0x30d54c0 segment vs unit box (port/attach/volumes.cpp), 0x2beea10 line test getter
  (section 8.2).
- Meaning of the volume id (src+0x6c).
- Queue record +0x62 (reject) is never set in this pipeline.
- f475b0 is not only debug draw: it is the attach point read TransitionSwing uses (next section).

## Attach point read 0xf475b0 (port `port/attach/point.cpp`, test `attach_point_oracle`)

`0xf47550(S, &point, &pivot, &normal, &volId)` calls `0xf475b0(S, H, ...)` with `H` = Driver_ActorPosition
(0x29ba760). TransitionSwing passes point and pivot to 0x132c1a0, which stores them in entity space as swing
data +0x2c (line end, driver +0x4f8) and +0x38 (driver +0x504, the arc-angle pivot).

1. `if S.pending: SelectBest`. Without `selected.clear` return 0. Outputs: point = `selected.p`, pivot =
   `selected.anchor` when `selected.anchorMode` else `selected.p`, normal = `selected.n`, volId = `selected.volId`.
   With `selected.reject` return 0 (outputs written).
2. `flat = |n.y| > 0.85`: n = horizontal unit (ideal.z, 0, -ideal.x), negated when it points away from the hero.
3. t = projection of (point - H) on `ideal` (0 when |ideal|^2 <= 1e-15); dist = horizontal |H + ideal t - point|;
   amt = min(max(0.75 dist, flat ? 0 : 1), 1 + 5 setting5b); the push is amt when the face normal and the point lie
   on the same side of the ideal line (sign tests against `idealPerp`), else the base (0 or 1).
4. dir = horizontal unit of n. With stickMag > 0.0001: w = Ramp(velDirH . stick, 0.5, 0.85), k = 1 - 5 W
   (1 - Ramp(horizontal |point - H|, 6, 12)), push = (push - k) w + k, dir = SlerpDir(Norm(n - flat unit(point - H)),
   dir, w).
5. point += dir push; point.y += selected.lift. Return 1.

0 mismatches against the original on every recorded UpdateInputState state of the 18 test set sessions and 8
mutations of each (random point, near-horizontal normals, anchor mode, reject, stick, W, setting 0x5b, H).
- Ceiling candidates whose slope branch in f46370 is not taken keep `slope = 0` (observed from
  code; not confirmed at runtime).

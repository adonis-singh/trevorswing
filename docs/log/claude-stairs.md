# claude-stairs: smooth stairs for the hosted hero (2026-10-13)

User, from his play session: "stairs have trevor snap up and down on them, it is not smooth go up or down like either game."
[run] = I ran it, [read] = I read it in code. Branch `claude-stairs`, files gta/plugin/src/msm2host/stairs.{h,cpp} (new), ported.cpp,
camera_world.{h,cpp}, tests/host/stairs_host.cpp.

## Measured before (offline tse_game, 60 Hz, the collision cache; main afaff20a6)

The staircase at 285,-300 (7 treads of about 0.3 m, rise about 0.22 m, z 48.9 -> 53.0), frames.csv z = the ped origin's height (feet + 1).
`data/scratch/claude-stairs/scen.py`, pads of one stick push (14000 = walk, 20000 = jog, 32767 = run).

- [run] At walk speed (stick 14000, 0.5 m/s) the body climbs 0.22 m in 13 frames at 0.019 m/frame, then stands for about 25 frames
  (dz 0.000), then climbs again: a pulse train at 1.6 Hz. Descending is the same pattern backwards (0.019 m/frame for 13 frames, 25 frames
  still). The follow camera's height takes the same pulses, eased, and at 3 points of the walk down its position jumps (below).
- [run] At a run (stick 32767, 4 m/s) the rise per frame alternates 0.09 / 0.09 / 0.035 / 0.000 (one tread is 4 frames).
- [read] The cause is the ported mover and the stair collision, not the host: port/mover/standard.cpp GroundState eases a rise of the
  target to the ground at settleRate (m.settleRate, 0.25 .. 60 m/s by speed) and, when the target is already above the ground, the
  ease is `MoveTowards(hgt, 0, easeRate)`; Placement returns that eased smoothTarget as the actor position. The collision of GTA's
  staircase is real steps. MSM2's own maps use ramps, so MSM2 never shows it. There is no MSM2 smoothing that we skipped: the camera
  target (port/include/msm2/camera_target.h mode 0) uses the same smoothTarget along up, so it pulses with the body.
- [read] The host places the ped at `Output::pos = pos_ + up * kPedOrigin` and the next frame reads it back (`pos_ = obs.pos - ...`).

## What changed (all [ours]; nothing under port/ is touched)

`StairSmoother` (stairs.h) keeps a height lift `lift()` (m along up). While the hero is in `Move::Ground`, the mover is on its ground
and he moves (> 0.1 m/s, full weight from 0.3 m/s):

1. 41 rays (kSide 20 each way, spacing 0.03 m: +-0.6 m) drop from 0.7 m above his feet to 0.7 m below,
   along his horizontal motion; the window runs outward from the ray under him while surfaces are walkable (a steep face is skipped),
   each is no more than a riser (0.28 m) from the last, no more than 0.5 m from his, and three misses in a row end it.
2. The mean of the heights, triangle-weighted (half width 0.65 m), is the smoothed ground; it is a ramp through the treads' middles.
3. It counts as a staircase when the window has at least three rises (each at least 8 cm) in one direction. A curb, two steps, a ramp, a
   bump or flat ground are the mover's own (lift 0). The smoothing comes in over 0.25 s after the first sight of stairs, stays 0.3 s
   after the last and goes out over 0.25 s.
4. The drawn height follows that mean with a time constant of 6 cm of travel / speed (1 frame .. 0.12 s), so it does not lag a slope by
   more than about 5 cm.
5. Off the ground or in any other state: the lift decays with a 0.06 s constant. Standing still on the ground: the lift keeps while
   the mover's own height still moves (> 0.05 m/s), then settles at 0.35 m/s. (First version decayed it at once: the live stop on
   the stairs showed a 0.043 m/frame step as the mover finished its rise, twice the mover's own; stopped by the new settle, the
   offline stop at four phases of a tread now has body max steps 0.0066 / 0.0188 / 0.0097 / 0.0061 against main's 0 / 0.0193 / 0.0002 / 0
   (main: the mover finished its rise or was already still); the settle's total after a stop is 0.09 .. 0.25 m over 0.3 .. 0.5 s,
   main's 0 .. 0.17.)

The lift goes to: `Output::pos` (the ped's placement) and `Output::actor` / `previousActor` (hand locators), the camera's actor
matrix and the camera target's smoothed target (camera_world.cpp `in.smooth_target.y += h_.lift`; mode 0 reads it). The mover's state is
untouched: the next frame subtracts the lift from the ped it observes (`pos_ = obs.pos - ... - kUp * stairs_.lift()`), so a lift of 0
is byte-for-byte what main did (flat check below).

## After (same scenarios) [run]

max per-frame step of the body (ped origin z) and the camera position's z while on the staircase, and the range of the body's
per-frame step (a stall shows as 0):

| scenario | body max before | after | body step range before | after | camera max before | after |
|---|---|---|---|---|---|---|
| up walk  | 0.0198 | 0.0088 | -0.0002 .. +0.0198 | -0.0006 .. +0.0088 | 0.0360 | 0.0230 |
| up jog   | 0.0205 | 0.0120 | -0.0003 .. +0.0205 | +0.0038 .. +0.0120 | 0.0370 | 0.0280 |
| up run   | 0.0983 | 0.0780 | 0 .. +0.0983 | +0.0130 .. +0.0780 | 0.0940 | 0.0780 |
| down walk | 0.0201 | 0.0196 | -0.0201 .. +0.0002 | -0.0196 .. -0.0052 | 0.0940 | 0.0820 |
| down jog | 0.0197 | 0.0288 | -0.0197 .. +0.0001 | -0.0288 .. -0.0105 | 0.0200 | 0.0300 |
| down run | 0.1089 | 0.1088 | -0.1089 .. +0.0001 | -0.1088 .. -0.0161 | 0.1060 | 0.0970 |

Read the step range, not the max: before, every scenario has a frame with a step of 0 (the stall between pulses) and one at twice the mean;
after, the minimum is never 0 on a descent and (jog, run) on a climb, the walk climb's -0.0006 is the entry. The maxima of the descents
are at the top step of the staircase, where the smoothing comes in over 0.25 s and the drawn height leaves the landing ahead of the
mover's own drop (the max is a smooth hump of 5 to 10 frames, not a jump). Sprint (RT held with the stick): on this staircase the
sprint up turns into a wall run at the first riser, down into a jump off the top, in main and here alike (MSM2's rules), so it has no
stairs row.

Where the drawn height is relative to the tread under him (ray at his origin; includes the entry and exit), `drawn - tread` over the run:
up walk [-0.148, +0.084], up jog [-0.145, +0.080], up run [-0.233, +0.072], down walk [-0.073, +0.217], down jog [-0.075, +0.216], down
run [-0.065, +0.440]; the mover alone, same runs: up walk [0.000, +0.222], up jog [-0.039, +0.212], up run [-0.256, +0.188], down
walk [+0.025, +0.248], down jog [+0.116, +0.321], down run [0.000, +0.565]. So going up the feet are in the tread by up to 15 cm at the
middle of the climb of a step (the cost of a ramp through the treads' middles; a half rise is 11 cm) and going down they hover by at most
what the mover alone did (on a descent MSM2's mover hovers 0.25 .. 0.57 m above the tread: it eases a drop). I tried raising the mean
4 cm to lessen the sink: it adds the same to the hover of every descent and fails the test's 16 cm bound; not kept.

### The camera, and what I did not fix

- [run] The camera's height now follows the body's smooth ramp: on the climbs the camera z has no stall frames (up walk per-frame range before 0.000 ..
  0.036, after -0.001 .. +0.023; up jog before 0.000 .. 0.037, after +0.004 .. +0.028).
- [run] **Not fixed, not stairs smoothing:** on the walk down (the staircase's top landing is at 53.97, the camera hangs 4.5 m behind at
  z 53.7) the camera POSITION pops by 0.3 .. 0.4 m in y and 0.05 .. 0.09 m in z in single frames (x at frames 439, 457, 464 of the
  main run and 419 here, `down_walk`): that is the follow camera's collision boom meeting the landing's edge, the ported
  camera collision (CameraCollision_Query). It happens in main the same way (before: max camera step 0.094; after 0.082). It is a camera
  collision defect on this geometry, a separate task.
- [run] down jog's camera max 0.0200 -> 0.0300 and down jog's body max 0.0197 -> 0.0288: the hump at the staircase's top described above
  (the smoothing leaves the landing 0.65 m ahead of the first step). The per-frame step stays monotone and its second difference is
  small, but it is a larger single step than before at that one place.

### Flat ground and everything else [run]

`peter_ground_flat.pad` from Legion Square (210,-905) with main's head build and this one: 2124 rows, x, y, cx, cy, fx, fy, fz identical
to 0.0000, no state differs; z / cz differ only in three windows (rows 1356 .. 1392, 1732 .. 1763, 1833 .. 1865: Legion Square's own
steps, three 0.2 m risers, 0.4 m treads; maximum difference 0.15 m). Everything else, including the curb in the same pad, is
unchanged (z equal to 1e-4). ctest: stairs_host, ground_host, groundexit_host, combat_camera_host, handback_host, dodge_host,
jump_to_air_host, melee_land_host, crawl_perch_host, into_collision_host pass; air_host times out at 120 s here (it replays the missing
test set recordings; untouched code). `padscript_host` and `threat_look_host` pass. The mingw plugin builds (gta/plugin/tools/build.sh).

## Tests

`tests/host/stairs_host.cpp` (ctest stairs_host): synthetic stairs (0.3 m treads, 0.22 m rises) with a mover model that eases onto the
ground 0.15 m ahead of it (live the mover stands up to 0.22 m above the tread) at 1.1 m/s or faster, up and down at 0.5, 1.5, 3 and 6 m/s: the drawn per-frame step stays within 1.5 x the mean slope + 2 mm,
never against the travel, within 16 cm of the tread, the entry is no faster than the mover alone; zero lift on flat ground, a 30 degree
ramp, a curb, two steps, a 0.6 m ledge and a drop below the reach; the lift decays after a stop and off the ground; two runs are equal.
Hand mutants [run], each rebuilt and run, then restored with `git checkout`:

| mutant | result |
|---|---|
| kMinRisers 3 -> 1 | FAIL curb / two steps no lift |
| goal = the mover's height (no smoothing) | FAIL per-frame step at 0.5 m/s up and down, deviation at 0.5 .. 6 m/s |
| the lift kept when off the ground | FAIL "off the ground: the lift is gone" |
| the lift never decays | FAIL stop on the stairs (2 checks) |
| no riser / step limit and kMinRisers 1 | FAIL curb, two steps, ledge down |
| follow distance 1 m | FAIL deviation (3 m/s down, 6 m/s) |
| blend-in 0.001 s | FAIL entry no faster than the mover (1.5, 3 m/s) |
| the lift decays at once when he stands still (the first version) | FAIL stop on the stairs: no step beyond the mover's own (0.035 against the mover's 0.024) |

The camera line (`in.smooth_target.y += h_.lift`) has no unit test; offline tse_game shows it (camera z before/after above). Without
that line the camera keeps the pulses (first build, upA: cz unchanged).

## Live check [run] (GTA, claude-stairs boot 21:32, plugin commit d805c0f96 = the first version, without the stop settle)

Session 21:32 .. 21:45 (boot 3 min; main's plugin restored in the main checkout afterwards with its build.sh). `data/scratch/claude-stairs/stairs_live.py`
(tp to 285,-300 or the top, `padscript`, a screenshot a second, the plugin's per-frame csv) and `stairs_live_report.py`. The first attempt
sent the pad with a relative path (the game resolves it from its own directory: Trevor stood still); the baseline run on main was
lost with it, so there are no live "before" numbers: the before numbers are the offline ones above.

Frames on the staircase, ped z (the plugin's csv z) and the host camera z, per frame:

| scenario | frames | body max step | body step range | camera max step | camera step range |
|---|---|---|---|---|---|
| up walk (stick 14000) | 544 | 0.0431 (the stop, below) | 0.0000 .. +0.0431 | 0.0329 | -0.0003 .. +0.0329 |
| up run (32767) | 65 | 0.0827 | +0.0264 .. +0.0827 | 0.0830 | +0.0123 .. +0.0830 |
| down walk (14000) | 520 | 0.0240 | -0.0226 .. +0.0240 | 0.0478 | -0.0478 .. +0.0139 |

The 0.0431 of up walk is the pad ending in the middle of the staircase: after the stop the body rose 0.22 m in 15 frames, first step 0.043
(drawn lift decayed while the mover finished its rise). That is the defect the stop settle fixes (offline numbers above); it was not
re-run live. Down walk's body step range includes positive 0.024 frames (the stop at the bottom) and its camera -0.0478 is the
camera collision pop described above (or the stop). Contact sheets I looked at: `data/scratch/claude-stairs/live/after/sheet_up_walk.png`
(Trevor climbs in the walk cycle, feet on the treads, the camera steady behind and above him, no visible hitch from frame to frame of the
screenshots) and `sheet_down_walk.png` (down along a wall: close camera, feet on the steps, body upright, no float). They are one frame a second,
so a single-frame snap would not show in them: the csv numbers carry that.

## Not done

- The live re-run with the stop settle (the live numbers above are the first version), and live "before" numbers on main.
- The camera collision pops on the walk down (above).
- The Mission Row PD steps and Legion Square's steps were not looked at one by one (Legion's three shown in the flat pad changed).
- No MSM2 reference exists for stairs; the smoothing is ours.

## Lead review (claude, 2026-10-13 night)

- Stacked on main ccf21bdf1 in data/worktrees/claude-phase1 (4 commits, no conflict); builds. [run] stairs_host, ground_host, groundexit_host, combat_camera_host,
  dodge_host, handback_host, jump_to_air_host, melee_land_host, into_collision_host, padscript_host, synced_guest_host, webstrike_host, webthrow_host pass.
- Lead mutants [run]: the lift's cap 0.3 -> 3.0 m: stairs_host PASSES; the blend-out 0.25 -> 2.5 s: PASSES. Neither constant is covered by the test (no scene
  drives the lift to its cap or measures how fast it leaves after the stairs). Ported's wiring (the lift on the drawn position, the camera's target) has no
  offline test either; the live runs below are its check.
- Live, before and after in one boot [run: data/scratch/claude/stairs_clip.py on main ccf21bdf1, then on the stacked build 661045386; the 285,-300 staircase;
  the hero's z and the camera's z per frame from the plugin's log, frames on the stairs with horizontal motion]:

  | run | frames whose height stood still, before -> after | body's largest step | spread of the body's step (mm) | camera's largest step | spread of the camera's step (mm) |
  |---|---|---|---|---|---|
  | up walk | 175 of 298 -> 0 of 276 | 0.020 -> 0.007 m | 8.1 -> 0.4 | 0.020 -> 0.006 m | 7.8 -> 2.2 |
  | up run | 4 of 57 -> 0 of 59 | 0.108 -> 0.082 m | 26.2 -> 5.8 | 0.107 -> 0.081 m | 14.2 -> 6.6 |
  | down walk | 117 of 186 -> 0 of 224 | 0.020 -> 0.016 m | 7.9 -> 1.5 | 0.053 -> 0.047 m | 10.8 -> 7.3 |
  | down run | 14 of 73 -> 8 of 70 | 0.108 -> 0.102 m | 47.8 -> 43.2 | 0.204 -> 0.286 m | 50.7 -> 56.2 |

  The run down reads poorly in that table because its first frames are the speed of descent building up; per frame it was 0 / -10 cm pulses before
  (... -10 -10 -2 0 -10 -9 -3 0 -9 -9 -4 0 ...) and a steady -6 cm after (the 8 still frames are its end on the landing). The camera's largest step in the run
  down is larger after (0.286 m against 0.204): the worker's "camera collision pops" at the top landing, present on main too; not fixed, not looked into further.
- Looked at: a contact sheet of the walk up (16 frames at 4 a second, cropped on him): he climbs in stride with the camera steady; in two frames the rear foot is
  a little inside the tread (the worker's up to 15 cm at a tread's middle). Side by side of all four runs: data/scratch/claude/stairs/stairs_before_after.mp4.
- The stop in the middle of the staircase (the worker's open item): the walk up of this run ends on the landing, not on the stairs; a stop on the stairs was
  not rerun live by the lead either.

# Round two (claude-stairs2, 2026-10-14)

User, after playing round one's build with a PS5 pad: "Also stairs are still snappy". [run] = I ran it, [read] = I read it in code.
Branch `claude-stairs2`. The game was held by the user's play session for the whole of this round up to the point of writing (see "Not done"),
so everything below is offline (tse_game, 60 Hz, `data/engine/cache_host_world`, the same `tse::CollisionWorld` the plugin queries) unless it says live.

## What GTA's staircases are made of [run] (tse_ray on cache_host_world)

Round one's log says GTA's stairs are "real steps". That is half of it. At 285,-300 (hw1_24_0.ybn) a ray down at x = 285.3 with the host's flags
(1) hits **tread boxes** (type 0x3e, normal up, 0.3 m treads, 0.2185 m risers: tops 49.029, 49.247, 49.467, 49.686, 49.908, 50.127, 50.343 ...); a ray with
every flag (-1) hits, over the same place, **one slope** (type 0x40000000 = `tse::typeflag::MapStairs`, 1 << 30; material DEFAULT; normal
(-0.19,-0.52,0.83) = 34 degrees; z 48.93 at y = -300.0 rising linearly to 52.85 at y = -293.8). The slope lies 0.016 .. 0.095 m over the tread tops at
their noses (e.g. y = -297.0: tread 50.5618, slope 50.8246). That slope is GTA's stair proxy: invisible, there so that its peds' capsules walk up a
staircase smoothly. The host's probe (engine/src/traversal/engine_world.cpp `kProbe = losProbe(1|2|16|128)`) is a LOS probe and skips type 1 << 30, so
**MSM2's mover, which asks the host for the ground, followed every tread box** and the pulses round one measured (0.22 m climbs, 0.4 s standing) are
the mover's ease against steps GTA's own ped never meets. Legion Square's steps (dt1_13_0.ybn, 188 .. 200, -949 .. -937: three 0.2 m risers,
0.4 m treads, slope 26 degrees over 1.15 m, 0.04 .. 0.14 m over the treads) and the Mission Row PD's front steps (dt1_19_0.ybn, x 423 .. 434,
y -970 .. -966, 1.4 m) have the same two layers (proxies.py scan: 8,522 slope hits over the 800 x 1,600 m of the city centre I scanned,
all type 0x40000000).

Consequence for round one's smoothing: it engages on three risers of one direction inside a 1.2 m window. Legion Square's whole staircase is three risers
0.4 m apart, so the window holds three only at the middle: the smoothing is mostly off where the player starts every session (the launcher puts him
at 195,-933, 8 m from them). [run] offline, run (stick 32767) up the steps from 3 m before them, body step per frame (z of the ped, the frames on the steps):
round-one build +0.015 .. +0.067 (max change between frames 0.038), the stair slope for the mover +0.023 .. +0.055 (0.008).

[run] The smoothing at Legion's steps, round-one build, from stairs.csv: the run over them (207 frames near the steps, 12 on them) reaches blend 0.267 and a lift of at
most 0.044 m: the smoothing is off over almost all of it; the jog reaches blend 1.0 only on the last riser (the three-riser rule needs all three inside the window).

## Offline frame by frame, 285,-300 and Legion, round-one build ("base") against the mover on the stair slope ("slope") [run]

`data/scratch/claude-stairs2/{battery,ab}.py`: tse_game from 3 m before / at the top, stick forward at 14000 (walk), 20000 (jog), 32767 (run), the ped's
z on the frames with horizontal motion on the staircase; "still" = |dz| < 1.5 mm; sd = standard deviation of dz; cam step = the largest frame to frame move of the camera.

| run | base: dz range, sd, still | slope: dz range, sd, still |
|---|---|---|
| 285 up walk | -0.001 .. +0.010, 2.8 mm, 18 | +0.006 .. +0.006, 0.1 mm, 0 |
| 285 up jog | +0.002 .. +0.012, 1.6 mm, 0 | +0.007 .. +0.014, 2.0 mm, 0 |
| 285 up run | +0.049 .. +0.081, 5.8 mm, 0 | +0.037 .. +0.093, 12.7 mm, 0 (the slope's own bumps: a rail post at y = -298.8, the entry) |
| 285 down walk | -0.010 .. -0.007, 0.6 mm, 0 | -0.008 .. -0.007, 0.3 mm, 0 |
| 285 down jog | -0.021 .. -0.011, 1.2 mm, 0 | -0.016 .. -0.009, 2.0 mm, 0 |
| 285 down run | -0.106 .. +0.081, 41.7 mm | -0.089 .. +0.081, 40.6 mm (the numbers include the speed building up at the top and the stop at the bottom; mid-staircase dz is -0.056 .. -0.07 in both) |
| Legion up jog | 0.000 .. +0.016, 4.2 mm, 7 | +0.004 .. +0.012, 2.2 mm, 0 |
| Legion up run (12 frames) | +0.015 .. +0.067, 18.8 mm, change 0.038 | +0.023 .. +0.055, 9.7 mm, change 0.008 |

(The walk at 285 is 0.5 m/s: with the slope the body climbs 0.0059 m a frame every frame, base standing 18 of 83.)
In the base build the smoothing's lift swings between -0.05 and -0.19 m with each tread (it cancels the mover's pulses against box tops), i.e.
the drawn body is only as smooth as that cancellation, and it needs the 0.25 s blend-in at the bottom (at the entry the first 4 .. 5 treads are mover
pulses: frames 90 .. 107 of the run down, steps -0.0014, -0.0059, -0.0162 ... -0.1062, -0.0732, -0.0973).

## The camera [run offline, read]

- Descending from a top landing the follow camera is pulled in, in two frames, by 2.3 .. 2.9 m (285 down run: frames 113 -> 114, camera y -291.76 -> -292.37 ->
  -294.66 with the hero at -296.6; the boom goes from 4.8 m to 2.0 m; down jog: 0.525 m in the first frame, then 0.43, 0.35, 0.29, 0.24 and 0.36 again 9
  frames later). Cause (read from the numbers): the camera follows the hero's height down while the landing's floor stays; at frame 113 the camera
  z is 53.19, 0.22 m over the landing (52.97) with a sphere radius of the camera's collision; the boom sweep meets the landing's floor and the ported
  collision (CameraCollision_Query) pulls the camera in at once. It happens with and without the stair slope (base 0.613 / 2.476 m, slope 0.525 / 2.294 m).
  It is the ported camera meeting GTA's floor lip; it is not the stairs smoothing and not a host bug I found. Live, round one saw the same
  (camera step 0.204 -> 0.286 m on the run down).

## Sprint [run offline]

RT held with the stick forward on the 285 staircase: base and slope alike leave `run` for `wall_run` at frame 70 (up) / 89 (down), then jump and swing;
at Legion's three steps the sprint stays `run` over the steps (the first wall run is 200 frames later, at a wall). MSM2's own rules, unchanged.

## What changed (round two) [ours]

1. `World::stairs` (traversal.h) and `StairsScope`; `tse::hostRay / hostRays / hostCapsuleCast(s) / hostConvexCasts / hostOverlap` take `stairs` and then add
   `typeflag::MapStairs` to the probe's type mask (engine_world.cpp `probeFor`); EngineWorld and GtaWorld pass `World::stairs` through.
2. `Ported::moverFrame` runs the mover step, and `Ported::step` the stairs smoothing's rays, inside a `StairsScope`: MSM2's mover now climbs GTA's stair slope,
   as GTA's ped does. Nothing else sees it (camera, wall probes, targeting, rays of other states are as before: the tread boxes). Nothing under port/ changed.
3. Round one's StairSmoother stays for staircases without a slope: its rays now see the slope (a smooth ramp, no risers), so on a staircase with one it idles.
4. Diagnostics: ctl `stairs_trace FRAMES NAME` (main.cpp: the ped, both feet and toes, the camera and the smoother's last frame per tick into NAME_stairs.csv),
   tse_game writes stairs.csv.

## Tests

- `stairs_probe_host` (needs cache_host_world): rays down the 285 staircase at 29 points with the stair slope off and on; the slope is never lower, is
  50.8246 against 50.5618 at y = -297, normal y 0.83; rays(), sweeps() and capsuleCast() follow the flag; flat ground is the same. Mutant: MapStairs dropped from
  the mask: 6 of 65 checks fail.
- `stairs_climb_host`: makePorted over a box world with tread boxes plus a ramp that only `World::stairs` queries meet, 3 and 7 risers up, 7 down, at stick 0.43,
  0.61 and 0.8; at most 3 standing frames in the climb and no step above 1.7 x the mean slope. Mutants (each rebuilt and run): the ramp never shown to the world
  (STAIRS_NO_SLOPE=1): fails up3 walk (18 standing frames, max step 0.0155 against mean 0.006), up7 walk (7), up3 stroll (6); the StairsScope around the mover removed:
  fails every walk and stroll case (34, 52, 51, 11, 16, 16 standing frames).
- ctest: stairs_host, ground_host, groundexit_host, handback_host, combat_camera_host, dodge_host pass.

- Entering a staircase at 35 degrees (285, from (283.8,-302.5) heading 325) and turning on it (60 frames run, 50 frames stick left -22000, 50 frames right) [run offline]:
  round one up run dz +0.051 .. +0.085 (sd 6.9 mm), slope +0.041 .. +0.093 (12.2 mm); up jog +0.003 .. +0.015 (2.4 mm) against +0.011 .. +0.017 (1.9 mm); turn run
  +0.020 .. +0.081 (16.5 mm) against +0.014 .. +0.093 (21.3 mm). At run speed the slope build is not smoother than round one's smoothing on this staircase (a hump of
  +-25 % in the climb rate over ten frames near y = -295.3, in the mover's own motion on the slope); at jog and walk it is.
  Plot of ped z and camera z per frame, 285 up walk / up run / down run / down jog, both builds: data/scratch/claude-stairs2/out/offline_285_steps.png.


## Live, first build of round two (mover on the slope, the smoother's rays on the slope too; boot 13:56, claude-stairs2, 22 recordings) [run]

`data/scratch/claude-stairs2/{rec,analyze,report_live,sheet}.py`: tp, camera behind, `stairs_trace` (the ped origin, both feet and toes from GTA's bones, the camera, the smoother's inputs per tick) +
60 fps capture + pad script; `ctl stairs_slope 0|1` switches the slope off ("tread" = round one's build) or on in the same boot. Window: ped z on the stairs
(Legion 30.12 .. 30.66, 285 49.98 .. 53.0), frames with horizontal motion. "still" = |dz| < 1.5 mm; "change" = the largest change of dz between two frames.

| run | build | frames | dz range | sd mm | still | change |
|---|---|---|---|---|---|---|
| Legion up walk | tread / slope | 91 / 106 | -0.006 .. +0.016 / -0.008 .. +0.006 | 5.3 / 3.2 | 18 / 0 | 0.012 / 0.002 |
| Legion up jog | | 62 / 66 | 0.000 .. +0.016 / -0.010 .. +0.012 | 4.1 / 5.7 | 6 / 0 | 0.012 / 0.003 |
| Legion up run | | 18 / 12 | -0.009 .. +0.067 / +0.023 .. +0.055 | 30.7 / 9.7 | 0 / 0 | 0.014 / 0.008 |
| Legion down jog | | 52 / 67 | -0.026 .. +0.007 / -0.010 .. -0.004 | 8.9 / 1.4 | 3 / 0 | 0.015 / 0.003 |
| 285 up walk | | 138 / 148 | -0.001 .. +0.011 / +0.005 .. +0.006 | 2.3 / 0.1 | 19 / 0 | 0.008 / 0.000 |
| 285 up run | | 48 / 50 | +0.054 .. +0.081 / +0.040 .. +0.093 | 6.5 / 13.4 | 0 / 0 | 0.010 / 0.022 |
| 285 down run | | 63 / 72 | -0.080 .. +0.078 / -0.080 .. +0.078 | 44.4 / 42.6 | 4 / 9 | 0.074 / 0.067 |
| 285 up, turning | | 88 / 89 | +0.013 .. +0.081 / +0.011 .. +0.092 | 19.9 / 23.8 | 0 / 0 | 0.018 / 0.030 |

So live: the walk and the jog, up and down, are smooth with the slope (Legion's down jog: the body went UP 7 mm on a frame while descending, and stood 3 frames, with the treads;
now -4 .. -10 mm every frame); the run up 285 is less even with the slope than with round one's smoothing (the mover's own undulation on a 34 degree slope).
Feet, from the toe bones against the tread box under each toe (flat ground reads +0.03; lower toe of the two): with the slope the lower toe is a median +0.14 .. +0.26 m over the treads
on the runs and the Legion down jog (+0.14), against -0.01 .. -0.006 with the treads: the body rides the slope, which lies over the treads, and nothing lowers it. That is the
second thing the user can see (feet hovering a rise above the treads on the way down); it is why the smoother was changed again (next section).
Contact sheet looked at: data/scratch/claude-stairs2/out/sheet_slope_ls_down_jog.jpg (13 frames, rows 112 .. 196 every 7): Trevor jogs down Legion's three steps in an even
stride, camera steady behind and above him, no frame to frame jump of the body; the steps themselves are at the bottom edge of the picture and the feet are not
readable at that size.

## What changed after that look [ours]

`StairSmoother` (stairs.cpp): (1) its rays see the tread boxes again (Ported no longer scopes the call); (2) it asks one more ray, inside `StairsScope`, whether GTA's stair slope lies more
than 4 mm over the tread under him (`proxied`); a slope counts as a staircase at once, whatever the number of risers (Legion's three, 2 and 7 in the tests), so the smoothing's
three-riser rule is only for stairs without a slope; (3) with the mover on the slope, the lift (the window's tread mean minus the mover's y) is smooth, so the drawn body is the ramp
through the tread middles that round one wanted, without depending on the mover's pulses. `ctl stairs_slope 0` gives round one's behaviour exactly (no scope, no `proxied`).
Offline stairs_climb_host after this change: no standing frame in any of the nine climbs (up3, up7, down7 at three speeds; before: 0 .. 5), max step 0.0072 .. 0.0332.
stairs_host gained a case: two risers with a slope under the mover: the lift engages (> 0.02 m), stays within 0.16 m of the tread and steps no more than the slope's own; mutant
`proxied` never true: 3 of its checks fail (lift 0, 0.2 m from the tread, step 0.0425). Not killed offline: the removal of the mover's StairsScope in Ported (the smoother's own slope
ray lifts the body smoothly anyway in the box world), only the live numbers separate it.

## Live, final build of round two (plugin 23c9b715f, boot 14:43, the same pads and windows; "tread" = `stairs_slope 0` = round one's behaviour) [run]

| run | tread: dz range, sd mm, still, change | final: dz range, sd mm, still, change |
|---|---|---|
| Legion up walk | -0.006 .. +0.016, 5.3, 18, 0.012 | -0.007 .. +0.007, 3.1, 6, 0.002 |
| Legion up jog | 0.000 .. +0.016, 4.1, 6, 0.012 | -0.010 .. +0.011, 4.8, 0, 0.002 |
| Legion up run | -0.009 .. +0.067, 30.7, 0, 0.014 | +0.024 .. +0.051, 8.7, 0, 0.007 |
| Legion up sprint (6 .. 15 frames) | +0.044 .. +0.107, 22.5, 0, 0.028 | -0.009 .. +0.074, 36.8, 0, 0.023 |
| Legion down jog | -0.026 .. +0.007, 8.9, 3, 0.015 | -0.020 .. -0.003, 4.2, 0, 0.005 |
| Legion down run | -0.058 .. -0.032, 8.9, 0, 0.011 | -0.064 .. -0.023, 13.4, 0, 0.017 |
| 285 up walk | -0.001 .. +0.011, 2.3, 19, 0.008 | +0.003 .. +0.006, 0.8, 0, 0.001 |
| 285 up run | +0.054 .. +0.081, 6.5, 0, 0.010 | +0.045 .. +0.063, 3.2, 0, 0.009 |
| 285 down run | -0.080 .. +0.078, 44.4, 4, 0.074 | -0.073 .. +0.078, 43.2, 8, 0.072 |
| 285 up with a turn | +0.013 .. +0.081, 19.9, 0, 0.018 | +0.006 .. +0.057, 20.1, 0, 0.018 |

Camera step maximum (m/frame) is the same in both builds in every row (Legion 0.013 .. 0.160, 285 0.011 .. 0.108): the camera follows the body, and its pop on the way down (below) is untouched.
Feet, lower toe minus the tread box under it (flat ground +0.03; the toe is ahead of the body, so a climb reads sunk): final medians -0.09 / -0.10 (Legion up walk, jog), -0.026 (up run),
-0.025 (down jog), -0.051 (down run), -0.033 (285 up run), -0.037 (285 down run); tread build -0.059 / -0.075, -0.022, -0.004, +0.078, -0.006, -0.071: the feet are where round one had them, not the
+0.14 .. +0.26 of the first slope build. Not measured against a reference: whether the legs look right on the treads (no IK; the clip is the flat-ground run clip).
Contact sheet of the final build, Legion up jog, rows 196 .. 292 every 6 (data/scratch/claude-stairs2/out/sheet_new_ls_up_jog.jpg): Trevor climbs the three steps in an even stride, the body's z rises
30.104 -> 30.690 by about 0.006 m a row throughout (no row steps more than the next), the camera behind and above him steady; his rear foot reads on or in a tread edge in two
frames. Side by side (left round one's behaviour, right the final build, same pad, 60 fps, 2560x720, no labels):
data/scratch/claude-stairs2/out/sbs_ls_down_jog.mp4, sbs_ls_up_jog.mp4, sbs_s285_up_walk.mp4, sbs_s285_up_run.mp4.

## Not done

- The camera's pull-in at the top landing on the way down (2.3 .. 2.9 m in two frames offline; live step 0.108 m): ported collision against GTA's landing floor, not changed.
- Run down 285 (mover's own motion on a 34 degree slope, sd 43 mm both builds) and the sprint (wall run / jump at the first riser: MSM2's rules).
- Legion up walk still has 6 standing frames (the entry onto the slope, mover's own; round one: 18).
- Mission Row's front steps: the hero is stopped by something at y -965.95 at x 428.5 offline; not recorded live. The 'long' staircase (325,-620) was not recorded.
- No leg IK; the legs are the flat-ground clips. The wiring (the mover's StairsScope in Ported) has no offline test that fails without it; the live numbers (first build against tread) are its check.
- One boot ran the whole battery within the lock's ten minutes only because the second battery was started on its own boot; data/scratch/claude-stairs2/live1 holds the first build's recordings.

## Lead review of round two (claude, 2026-10-14)

- Stacked on main 3b1c6ddfc with the lead's armed-ped commit (13 commits, no conflict); the tree and the plugin build; [run] stairs_host, stairs_probe_host,
  stairs_climb_host, ground_host, groundexit_host, handback_host, combat_camera_host, dodge_host, webstrike_host, webthrow_host pass.
- The finding stands on its own: GTA lays an invisible ramp (MapStairs) over its tread boxes and walks its peds on it; the host's probe skipped that type, so
  the ported mover climbed every box. The mover now probes it inside StairsScope (ours, the host's world query; the mover's code is MSM2's).
- Not run live by the lead; the worker's live numbers in one boot with `stairs_slope 0 / 1` stand (Legion up walk 18 -> 6 standing frames, jog 6 -> 0, 285 up
  walk 19 -> 0). The lead looked at sbs_ls_up_jog.mp4 at 15 frames a second: the two halves are not in step and a few centimetres cannot be seen at that size,
  so it is no check; the user's session is. Open: the run down 285 and the sprint (unchanged), the camera at a top landing, the legs (flat clips, no IK).

# Round three (claude-stairs3 recorded and fixed, claude-stairs4 finished the log and checked, 2026-10-15)

User, after round two: "Stairs still look extremely buggy/snappy in a way that might be hard to see in stills, but its very obvious in continious video".
Marks: [run] = I (stairs4) ran it this round; [read] = read from code or from the output claude-stairs3 left (its process ended before it wrote anything up; what it
did is in its ten commits `068a16636 .. f5843c497` on branch claude-stairs3 and in data/scratch/claude-stairs3). Branch `claude-stairs3`, all [ours]; nothing under port/ is touched.

## How it was measured (round three's method) [read]

Round one and two measured the ped's height per frame (z of the origin) and looked at stills. Round three records continuous 60 fps video and, per frame, every body
bone, the shown camera and the animation clip's phase (`gta/harness/stairs_rec.py`: tp onto a staircase, camera put behind him, a constant stick, `log NAME` family +
`stairs_trace`, one capture of the session; `ref` = control=off, GTA's own Trevor on the same stairs, at a stick level or GTA's own TASK_GO_STRAIGHT_TO_COORD at speed 2.0 /
3.0; `host` = the hosted hero; `old` = host with `ctl stairs_phase 0`, the round-two behaviour). `tools/stairs_an.py` turns it into what a viewer sees: the pelvis
height, the head bone projected through the shown camera (pixels), the camera's height; per frame the step, its change (acceleration) and the change of that (jerk), over the
frames on the staircase; and the clip's phase step per frame. Stairs: legion (3 steps, 188..200,-945), s285 (285,-300, 34 degree slope), long (312,-620, long straight flight), flat (control).
Sessions: st1, st2, st4, st6, st7 = GTA's own Trevor; st5 = "old"; st17 (legion, s285) and st18 (long, s285 zig) = the final build, plugin f5843c497.

## What snapped, and why

1. **The legs strobed at 60 Hz** (the headline) [read of the worker's debug output, offline tse_game on the 285 staircase, then confirmed by the test and the live numbers]: the run graph's
   slope variable (0xe656b7c, the mover's move slope in degrees) takes GTA's stair slope, 34 degrees (42 in the variable at the stair's foot, -40 going down). The run layer's instance duration is
   a function of it: 2.1 s flat, then linear down to 0.034 s at 31.5 degrees (the worker's trace: slope 21 -> 0.757 s, 24 -> 0.550, 27 -> 0.344, 30 -> 0.137, 31.5 -> 0.033), with the instance's clock
   capped at 1.5, so the clip's phase advanced 0.5 .. 0.75 of a cycle per frame: two or three poses of the stride alternating at 60 Hz. MSM2's own maps have no run-able slope that steep, so the
   original never meets it; the baked clips carry no slope pose (the bake's grids are X and Lean). In stills it looks like a normal stride; in video it flickers.
   [run] Live, the run clip's phase step per frame on the stairs, p99, before (`stairs_phase 0`) -> after: legion up/down 0.030 / 0.029 -> 0.005; s285 up 0.385 -> 0.005, down 0.384 -> 0.008; long up 0.181 -> 0.005,
   down 0.195 -> 0.005; at a run 0.255 .. 0.287 -> 0.014. (A walk cycle at 1.5 m/s moves about 0.005 a frame.)
   [run] Offline, stairs_climb_host with the hold removed: the instance's duration 0.0336 s and the phase step 0.49 (up3) and 0.37 (up7) per frame; with it, under 0.05 and over 0.5 s (below).
   Fix (`068a16636`): `Ported::stairSlopeVar` holds the variable to +-`kStairSlope` (0) while the stair smoother is on and the hero is on the ground.
2. **The drawn body**: round two's lift left the body 4 .. 10 cm off in each tread's pulses when the mover itself hovered over the treads. Live on 285,-300 at a run the mover hovers
   0.25 .. 0.57 m over the treads going down; the lift's cap was 0.3 m (`f5843c497`: 0.6 m). One frame in 70 at a sprint had nothing walkable under him (the ray at his feet meets a riser edge on): the
   lift then decayed by 24 % in that frame, a 3 cm step in the drawn body (`37704f14f`: it is held for kHold = 0.3 s as after the last stairs).
3. **The feet** (the stride is the flat-ground clip, no leg IK): with the body on the ramp through the treads' middles the lower toe was inside the tread most of the time climbing, and the trailing toe going down
   (`38688c53e`, `7458f5be2`: `stairs_raise`, the drawn body raised while climbing by 0.28 m per unit of grade of the mover's path, the grade filtered over 0.15 s, the raise rate limited to 0.25 m/s; `6f9ff680a`: 0.12 m per unit of
   grade going down). Swept live on the long stairs and 285,-300 (the worker's numbers: 0.14 m at grade 0.5 left the lower toe +4 cm median over the tread, 0.10 m at 0.73 left -6 cm: 0.28 m per unit).

## The reference: GTA's own Trevor on the same stairs [run, from the same recordings]

Pelvis height acceleration p99 (mm per frame squared) of GTA's own Trevor: 5.3 .. 11.4 on every staircase and gait; jerk p99 4.5 .. 11.5; head's screen-y acceleration p99 0.7 .. 3.4 px; camera height acceleration
maximum 2.6 .. 9.9 mm. GTA's own camera never snaps on a staircase. Feet: the lower toe over the tread box under it, median +0.045 .. +0.112 m (5 % of the frames within 5 cm under the tread; 0 .. 26 of 370).
The speeds do not match at a run: GTA's own run is 2.5 m/s, the MSM2 run 5.2 .. 5.6 m/s; the 0.8 stick is 1.5 m/s here, GTA's jog 1.7.

## Before and after, per staircase and speed [run: tools/stairs_an.py through data/scratch/claude-stairs4/final_table.py over st1..st7 (reference), st5 ("before", `stairs_phase 0`), st17 and st18 ("after", the final build)]

ref / before / after in each cell. Acc and jerk are the frame to frame change of the step and of that change; "head" is the head bone's screen y in pixels at 1280x720; "camera z" is the largest frame to frame change of the camera's step.
"Before" (st5, 14:41) is plugin d0f383a with `ctl stairs_phase 0`: round two's behaviour (the slope variable left to the mover, lift cap 0.3 m, no raise, a lost frame decays the lift); "after" (st17,
st18, 15:51 .. 15:58) is plugin f5843c497, every round-three change. The two builds differ by more than the phase hold, so the columns are the round's total, not the hold alone (the hold alone is the last column: phase step).
At a run the host's speed is 5.2 .. 5.6 m/s against GTA's own 2.5, so those rows compare a different gait.

| stairs | dir | speed | m/s ref/host | pelvis acc p99 mm ref / before / after | pelvis jerk p99 mm ref / before / after | head screen y acc p99 px ref / before / after | camera z acc max mm ref / before / after | clip phase step p99 before / after |
|---|---|---|---|---|---|---|---|---|
| legion | up | walk/jog | 1.7 / 1.1 | 6.3 / 11.7 / 3.1 | 7.5 / 11.8 / 5.2 | 3.40 / 2.44 / 0.75 | 6.7 / 1.0 / 1.3 | 0.030 / 0.005 |
| legion | down | walk/jog | 1.7 / 1.1 | 5.3 / 11.8 / 3.2 | 4.9 / 11.6 / 4.9 | 0.73 / 2.54 / 0.75 | 4.2 / 2.5 / 2.3 | 0.029 / 0.005 |
| legion | up | run | 2.5 / 5.4 | 8.6 / 80.5 / 19.4 | 10.4 / 91.5 / 28.8 | 1.45 / 18.34 / 3.37 | 6.1 / 5.4 / 10.7 | 0.037 / 0.014 |
| legion | down | run | 2.5 / 5.4 | 8.6 / 84.9 / 15.2 | 10.4 / 118.7 / 10.9 | 1.45 / 16.95 / 3.24 | 6.1 / 9.3 / 10.5 | 0.038 / 0.013 |
| legion | up | 0.8 stick | 1.7 / 1.5 | 6.3 / 11.7 / 3.9 | 7.5 / 11.8 / 4.3 | 3.40 / 2.44 / 0.91 | 6.7 / 1.0 / 1.1 | 0.030 / 0.008 |
| legion | down | 0.8 stick | 1.7 / 1.5 | 5.3 / 11.8 / 3.7 | 4.9 / 11.6 / 7.0 | 0.73 / 2.54 / 1.18 | 4.2 / 2.5 / 3.1 | 0.029 / 0.007 |
| s285 | up | walk | 1.5 / 1.1 | 8.8 / 45.1 / 4.9 | 9.5 / 73.8 / 8.0 | 1.49 / 10.05 / 1.24 | 3.6 / 6.7 / 1.1 | 0.385 / 0.005 |
| s285 | down | walk | 1.4 / 1.1 | 7.4 / 77.1 / 7.2 | 8.9 / 146.0 / 10.3 | 1.75 / 23.24 / 4.02 | 2.6 / 64.8 / 60.4 | 0.384 / 0.008 |
| s285 | up | run | 2.5 / 5.3 | 8.6 / 205.9 / 11.5 | 10.4 / 411.0 / 15.7 | 1.45 / 45.08 / 2.55 | 6.1 / 7.7 / 11.7 | 0.287 / 0.014 |
| s285 | down | run | 2.5 / 5.2 | 8.6 / 218.4 / 43.1 | 10.4 / 429.9 / 77.4 | 1.45 / 88.25 / 17.72 | 6.1 / 38.2 / 35.4 | 0.280 / 0.014 |
| s285 | up | zig | 1.6 / 2.4 | 10.4 / 196.4 / 12.2 | 9.5 / 384.0 / 18.4 | 1.68 / 85.81 / 7.32 | 8.2 / 238.9 / 202.1 | 0.278 / 0.011 |
| long | up | walk | 1.6 / 1.1 | 11.4 / 64.0 / 3.3 | 9.1 / 128.3 / 5.7 | 1.71 / 13.85 / 0.80 | 9.2 / 4.1 / 1.0 | 0.181 / 0.005 |
| long | down | walk | 1.5 / 1.1 | 5.6 / 80.2 / 3.3 | 4.5 / 141.0 / 5.4 | 0.82 / 16.46 / 0.90 | 9.9 / 28.1 / 23.5 | 0.195 / 0.005 |
| long | up | run | 2.5 / 5.6 | 8.6 / 189.0 / 13.2 | 10.4 / 370.9 / 15.8 | 1.45 / 53.66 / 3.43 | 6.1 / 5.9 / 10.5 | 0.255 / 0.014 |
| long | up | sprint | 2.5 / 9.8 | 13.2 / 52.9 / 25.2 | 11.5 / 94.5 / 31.4 | 2.72 / 12.99 / 6.21 | 8.7 / 20.7 / 22.5 | 0.005 / 0.005 |

Pelvis, head and camera numbers are per 60 Hz frame; the reference's own pelvis acceleration is a stride's bounce (5 .. 11 mm), so "after" within about 2x of it is the gait's own motion, and a number far over it is a snap.
Not separable from the table: s285 down walk's camera (64.8 -> 60.4 mm) and the zig's (239 -> 202 mm) are the camera's pull-in at a landing's edge (below), unchanged by round three.

## Feet [run: data/scratch/claude-stairs4/feet.py, tse_ray under each toe bone; lower toe minus the tread box top under it, frames on the stairs: p5 / median / p95 (m); frames with the lower toe more than 5 cm under the tread]

| run | GTA's own Trevor | before (st5) | after (st17, st18) |
|---|---|---|---|
| long up walk | -0.050 / +0.093 / +0.195, 18 of 370 | -0.226 / -0.091 / +0.086, 341 of 527 | -0.077 / +0.029 / +0.180, 64 of 529 |
| s285 up walk | -0.163 / +0.069 / +0.213, 26 of 302 | -0.326 / -0.138 / +0.057, 314 of 450 | -0.141 / +0.019 / +0.265, 125 of 457 |
| long down walk | +0.004 / +0.071 / +0.186, 8 of 443 | -0.177 / +0.006 / +0.096, 198 of 605 | -0.133 / +0.023 / +0.150, 72 of 605 |
| s285 down walk | +0.024 / +0.112 / +0.256, 0 of 370 | (st5 s285_down_s0.61_old: not in this table) | -0.136 / +0.022 / +0.168, 95 of 486 |
| legion up jog | -0.047 / +0.045 / +0.157, 5 of 139 | -0.136 / +0.020 / +0.041, 59 of 214 | -0.047 / +0.022 / +0.094, 9 of 214 |
| legion down jog | +0.034 / +0.054 / +0.195, 0 of 143 | | -0.067 / +0.021 / +0.094, 13 of 214 |

So the feet are in the treads far less than before (341 -> 64, 314 -> 125, 198 -> 72, 59 -> 9 of the frames) but still more than GTA's own Trevor, whose lower toe is over the tread in nearly every frame (median +0.05 .. +0.11 against
+0.02 .. +0.03). The clips have no leg IK; the raise is a compromise between the toe in the tread and the body floating over it.

## What I saw [run: contact sheets and consecutive frames of the recordings; the side by sides below]

- Strobing (the headline), 12 consecutive 60 fps frames of the long stairs, walk, cropped on him (`out/strip12_old.png`, `strip12_new.png`; both rows in `out/both6.png`): before (st5), the legs are in a different pose in
  every frame (feet together, left leg lifted, right leg lifted, ...: not a stride); after (st18), consecutive frames are nearly identical and the legs move a little at a time. This is the flicker the user saw.
- Contact sheets of `sbs_legion_up_jog` and `sbs_long_up_run` (12 frames across each, GTA's own Trevor left, hosted right): the hosted hero climbs in an even stride, the camera is steady behind and above him.
  The hosted hero is larger in the picture (MSM2's follow camera sits closer than GTA's). At the start of `sbs_long_up_run` the hosted camera is close behind him for the first frames (I did not look into it: unexamined; it is at the run's start, before the staircase).
- The camera's pull-in: `out/cam_pop_s285_down.png` (12 consecutive frames from the pop at game frame 14215 of s285_down_s0.61_host): the camera stands on the top landing behind a wall, and a grey ledge (the landing's edge) in the
  foreground rises in the picture over the last frames: a jump of the picture, not of the body.
I could not watch video as video: I read consecutive frames and strips. "Full speed and quarter speed" below means the frames of the recordings at 60 fps one after the other, and `sbs_legion_down_jog_q.mp4` (4x slower).

## What still snaps [run: stairs_an.py on st17, st18]

1. **The camera's pull-in at a landing's edge, going down** (not fixed). s285 down walk: at game frame 14215 the camera moves 0.348 m in one frame, then 0.28, 0.24, 0.2, 0.16 ... (camera height acceleration 60 mm against GTA's own 2.6);
   long stairs down walk: 0.152 m at frame 19665 (23.5 mm, own 9.9); zig up 285,-300: 0.535, 0.448, 0.384, 0.330, then **1.025 m in one frame** (frame 21897, 202 mm, own 8.2). Legion and every climb: none (1 .. 3 mm).
   Cause [run: the offline replay of the s285 down walk, tse_game with a print in the camera's collision line, `data/scratch/claude-stairs4/off/dn2.err`; the ported camera's CameraCollisionLine_Query]: the camera stands against a wall at the back
   of the top landing, 4.2 m behind him (boom 4.5 m, sphere 0.25 m). He walks down, the camera's height falls 12 mm a frame with his; at offline row 191 the sphere's bottom crosses the landing's top face at its edge (landing at 52.969,
   camera centre 53.218 - 0.25 = 52.968, 2 mm into it) and the sweep that had no hit now has one at 1.685 m: the boom is shortened by 2.5 m in one frame, and MSM2's own ease (about 17 % a frame) takes it in over ten frames.
   That is the ported camera doing what it does at an edge in the way of its boom; MSM2's maps have ramps, not a landing and a drop. GTA's own camera never does.
   What I tried [run, offline, then dropped]: a display filter on `Output::camera` that follows the ported camera outward at once and inward at most 1.5 m/s while he is on stairs, along the same line from him, only while the sphere (0.1 m) sweep from the
   ported camera to the drawn one is free. It smoothed the first 12 frames (steps 0.055 m instead of 0.39 .. 0.08) and then jumped 1.375 m at frame 208, when the edge crosses the line of sight itself (0.15 m lower than the sphere's graze, 12 frames later at this speed): the
   way is blocked and the camera has to be where the ported one is. A camera that does not snap there has to start moving before the edge reaches the boom (anticipation: e.g. sweeps with larger spheres, or a boom that shortens with the height drop) and that is a
   change to the ported camera's behaviour on all geometry; I did not ship a filter that moves the jump. Not done.
2. **The sprint and the long run's camera** (10 .. 22 mm against 6 .. 9): the camera's own motion at 5 .. 10 m/s of travel; not examined frame by frame.
3. **The body at a run down 285,-300** (pelvis acceleration p99 43 mm against GTA's 8.6 at 2.5 m/s, head screen y 17.7 px against 1.45): the next section.

## Round three, last change (this round): the descent at a jog or run [ours]

The drawn height going down at 5 m/s followed the staircase window's mean over one frame (kFollowDistance 0.06 m / speed, min 17 ms): each tread entering the window moves the mean by 3 .. 5 cm, and the mover itself hovers 0.25 .. 0.57 m over the treads
in pulses of 4 .. 10 cm. Offline (tse_game, `data/scratch/claude-stairs4/offrun.sh`, offstat.py: the drawn z's step-to-step change on the staircase frames; baseline = f5843c497), 285,-300 down at a run (stick 32767, 72 frames on the stairs): the step's change p99 47.5 mm, jerk 80.8 mm,
the pulses -45 / -86 / -69 / -53 / -45 / -87 every four frames in the series (one per tread). `StairSmoother`: going down (the grade of the mover's path below 0) the follow takes at least kDescendFollowMin = 0.07 s, and the extra lag that gives
on the slope (grade x speed x the extra time) is added to the goal so the body stays where kDescendRaise was tuned (offline the drawn height over the tread: median +0.151 m against +0.116 m before at the run; walking: unchanged follow, 0.11 m).
Offline, before -> after (step's change p99, mm / jerk p99): 285 down run 47.5 / 80.8 -> 19.7 / 23.9; 285 down walk 8.6 / 12.6 -> 6.6 / 9.1; Legion down jog 4.3 / 4.3 -> 3.2 / 3.2; long down walk 2.8 / 4.6 -> 2.3 / 3.5; long down run 12.9 / 10.8 -> 7.2 / 3.1;
climbing unchanged (285 up run 14.0 / 16.7, up walk 3.5 / 5.6 both builds: climbing uses the old follow). I first tried the same longer follow with the full lag led out and on climbs too: climbing a run got worse at the entry and exit (14 -> 19 mm), the descent's body
then sat 3 cm high at walking pace (stairs_host's raise check failed at 0.0498 against 0.06): hence descents only and the extra lag only.
[run] Live: see the end of this section.

## Tests and mutants [run, this round, tools/capped.sh, ulimit -c 0]

ctest: stairs_host, stairs_probe_host, stairs_climb_host, ground_host, groundexit_world, groundexit_host, handback_host, combat_camera_host, dodge_host, jump_to_air_host, melee_land_host: 11 of 11 pass (plugin and tests built from this branch).
- The run graph's slope hold: `stairs_climb_host` already checks it (the graph's layer instance: its phase step per frame under 0.05 and its duration over 0.5 s while on the stairs). Mutants, each rebuilt and run: the hold returns at once (stairSlopeVar a no-op): FAILS, up3 walk phase step 0.493, duration 0.0336 s; up7 walk 0.366;
  the hold's gate on the smoother inverted (`!onStairs` -> `onStairs`): FAILS the same way; kStairSlope 0 -> 25 degrees: FAILS on the duration (0.378 s) for up3, up7, down7 at walk and stroll.
- Added `stairs_host`: a mover hovering 0.55 m over the treads going down (the lift's cap): the drawn body must come down onto them. Mutant kMaxLift 0.6 -> 0.3: FAILS (mean 0.379 m over the tread against 0.258); before it was not caught.
  Also added: going down at 1 m/s and over, the change of the per-frame step under 6 mm (kDescendFollowMin). Mutants: kDescendFollowMin 0.07 -> 0.017: FAILS at 1.5 (0.0078), 3 (0.0140), 6 m/s (0.0180); the lead dropped: FAILS the within-0.16-m-of-the-tread check (0.27 .. 0.40) and the hover case.
- Mutants of the other round-three changes, existing checks [run]: no lift held across a frame without a walkable surface (`sinceStairs_` branch off): FAILS (stairs_host: 0.0092 m step; the hover case); kDescendRaise 0.12 -> 0: FAILS (the descending raise's mean 0.011 .. 0.043 m against 0.06); kClimbRaise 0.28 -> 0: FAILS (the climbing raise, 0.059 .. 0.075 against 0.1);
  kRaiseRate 0.25 -> 25: FAILS stairs_host and stairs_climb_host (entry steps 0.036 .. 0.059 m, 2 standing frames).
- Not tested offline: the camera (not changed); the wiring of `stairSlopeVar` is the mutant above; `stairs_raise` live numbers are the feet table.

## Lead review of round three (claude, 2026-10-22)

- Stacked on main 43e15e601 (15 commits, no conflict); the tree and the plugin build; [run] stairs_host, stairs_probe_host, stairs_climb_host, ground_host,
  groundexit_host, handback_host, combat_camera_host, dodge_host, jump_to_air_host, melee_land_host, webstrike_host, webthrow_host pass.
- The headline looked at by the lead: out/both6.png, six consecutive 60 fps frames each of the long staircase at a walk: before, the legs are in a different pose in
  every frame (feet together, left lifted, right lifted); after, consecutive frames differ by a little of one stride. That is what the user called "very obvious in
  continuous video" and invisible in stills. The cause (the run graph's slope variable taking GTA's 34 degree stairs, the run layer's cycle falling to 0.034 s) is
  ours to hold: MSM2's maps have no run-able slope that steep.
- The worker's mutants (the hold's gate, kStairSlope, kMaxLift, kDescendFollowMin, the raises) stand; no further lead mutant. Not live-checked by the lead: the
  worker's st17 / st18 runs on f5843c497 and the side by sides are the evidence; the last change (the descent follow) is offline-only.
- Open, as the worker wrote: the camera's pull-in at a landing's edge going down (a 0.35 m step, once 1.0 m) is the ported camera's collision; the feet are in
  the treads in 14 .. 27 % of frames against GTA's 0 .. 7 %.

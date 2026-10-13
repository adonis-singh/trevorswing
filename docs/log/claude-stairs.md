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

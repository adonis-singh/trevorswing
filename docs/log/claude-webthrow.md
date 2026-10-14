# claude-webthrow (2026-10-14): the web throw's direction and hands

Task (the user, playing with a PS5 pad): "the swing to throw things like vehicles, people etc animation is a bit unbaked and his hands sometimes move weird depending on
where he was looking and where the target was. And the target doesn't get thrown where I am looking too". Branch claude-webthrow (rebased on main 6e3d9efc9).
Tags: [run] ran in the game or a test, [read] read in code.

## Tools added
- gta/harness/combat_check.py `--look RX/FROM/TO,...` (right stick during a press, seconds from the press, a step may run on after the buttons are up) and
  `--pre-look RX/SECONDS` (stick before the press). rx 1.0 turns the camera about 90 deg/s [run]; rx 0.3 does not turn it at all.
- gta/harness/throw_check.py SESSION [--vehicle]: the thrown thing's horizontal velocity at the release against the camera forward (cam_rz) and Trevor's heading, the
  flight afterwards, and per row the angle between Trevor's right forearm (SKEL_R_Forearm -> SKEL_R_Hand) and the web line he holds.
- tests/host/webthrow_host.cpp: Script::lookRx / heroYaw, Result::arm (the pose's locators per frame), scenarios 8 and 9, WEBTHROW_ARM=1 prints the arm table.

## A. The throw's direction
[read] The aim is the state's +0x314, written every frame from phase 2 until the release from the camera's flattened forward (WebWhipHooks::throwAim, ported.cpp); the
circle (whipcarry.h) re-plans its remaining angle each frame so the tangent at the release is that aim; carryThrow / carryStep use throwDir() at the release frame.
[run] Measured live, before any change (plugin of main), release row against cam_rz at the same row:
| case | camera turned press..release | velocity vs camera at release | ... 0.67 s later |
|---|---|---|---|
| ped 6 m straight ahead | 0.3 deg | 0.2 deg | 0.0 deg (16.7 m) |
| ped, camera turned 72 deg during the spin (--look 1.0/1.6/2.4) | 71.8 | 0.2 | 0.6 deg |
| ped, camera turned 50 deg before the press (hero 50 deg off the camera) | 0.0 | 0.2 | 7.4 deg (hit the plaza wall at 9.8 m) |
| car 7 m, Y held 2.4 s | 0.5 | 0.0 | 0.0 |
| car, camera turned 152 deg during the carry (--look 1.0/1.2/2.2) | 152.5 | 0.0 | 6.7 deg at 1.33 s (what it hit) |
Offline (webthrow_host scenarios 7 and the new 8): 0.0 .. 4.0 deg for the camera at 0, 34, -51, 126, -166 deg and for the camera turning 49 .. 158 deg during the hold.
Result: **no direction defect was found.** The rule the log and the task ask for (camera at the release) is what the code does, in the game and offline. The code of A is unchanged.
What I measured that could look like one [run]: (a) while the camera is turning the release row is within 0.2 deg of the camera at that row but 3.5 deg (a row earlier) and
7 deg (two rows earlier) off the earlier rows: the camera moves 3.5 deg a row at rx 1.0; (b) the thing's motion in the last three rows before the release is 5 .. 21 deg
off the throw's direction when the camera is turning fast (ped 18.5 deg, car 14 .. 21 deg; 5 .. 13 deg with a still camera): the plan reaches the release bearing but the
camera is still moving; (c) a thrown ped that meets a wall or the ground ends elsewhere (GTA's ragdoll). I could not reproduce the user's complaint with the harness; his cases
(his pad, a camera that is moving all the time) may differ; the camera he sees is cam_ (host camera), which I compared against.

## B. The hands
[run] Through the spin the hero's arm and the thing did not belong together. Per frame (webthrow_host WEBTHROW_ARM=1, ped 5 m): the clip's root turns 6.8 .. 13.5 deg a frame
(one turn per spin loop, graph root rotation) but the hero turned 0.4 .. 0.9 deg a frame (the Local hands the facing to the mover non-exactly in phases below 4: the
mover's spring applies a few percent of it), so the pose's web end swung in 20 .. 60 deg of his front while the thing (our circle) went round him once a loop: bearings
of thing / web end from the hero 118 / 41, 49 / 0, -22 / -6, -102 / 18 deg in successive samples. Live, forearm against the web line it holds: mean 90.9 deg, max 174 (ped; the
forearm points away from the line).
Cause: the arm is MSM2's clip, the circle is ours, and nothing joined them; the vehicle's spin in the game already turned the hero through the clip's rotation (live
before: hero heading 21.8, 242, 157, 25 deg on successive samples; forearm mean 28 deg), the offline rig's vehicle does not (webthrow_host mutant: web end up to 178 deg off).
Input dependence: the start facing / the target's bearing / the camera do not enter the clip; the only ones that did were the hero's start facing against the target (web_line_fire
turns him to a ped; a vehicle starts at phase 0 with the facing as it is) and the phase-4 turn to the camera.
Fix [ours], webwhip.cpp HostWebWhip::Impl::faceTarget (called from carryStep): for a person or vehicle on the web, before the throw clip:
- phases 0 .. 2 the hero's facing is the bearing of the thing (the mover's own turn, not exact);
- phase 3 (the spin) his facing is the thing's bearing minus the pose's web end bearing in his own frame (igLoc_RT_webEnd, low-passed with 0.05 s, eased in over 0.15 s), applied exactly
  each frame: the web end, the hand that holds the line, is on the thing's bearing; the body turns with the circle;
- phase 4 (the throw) is the Local's own turn to the aim, unchanged.
No port changed (no oracle needed); the armed whip (kind 0x13) is untouched (what == Weapon returns).
After [run, live, plugin of 71a5fe5a9]:
| case | forearm-to-line before (mean / max deg) | after |
|---|---|---|
| ped straight ahead | 90.9 / 174.1 | 49.3 / 118.3 |
| ped, camera turned 79 deg during the spin | 91.2 / 174.0 | 49.2 / 117.3 |
| ped, camera 50 deg off the hero before the press | 91.3 / 174.1 | 48.4 / 116.1 |
| car straight | 28.3 / 101.9 | 28.3 / 101.9 |
| car, camera turned 152 deg | 27.6 / 98.2 | 27.1 / 92.3 |
By row (ped, every third row of web_whip): before rows 21 .. 51 (the spin) 90 .. 165 deg, after 32 .. 58; the throw clip's rows (about rows 42 .. 57) 112 .. 117 after and before alike.
Offline (scenario 9, ped and vehicle, hero facing 0, 90, 180, -90 deg to the target at the start): web end within 17.0 deg of the thing's bearing through 56 spin frames, the hero's
facing steps at most 17.8 deg a frame; without faceTarget 175 .. 180 deg off.

## Tests and mutants [run]
- `tools/capped.sh build/tests/host/webthrow_host data/gta/tuning/high_swings.tst data/anim/graph ~/Games/MSM2 data/gta/tuning/react_hunter.twam`: PASS (scenario 8: six camera-turn
  cases; scenario 9: eight hero-facing cases). webwhip_host ok (the armed whip's takes unchanged), enemy_host PASS, webstrike_host (ctest) passed.
- Mutants: faceTarget returns at once: scenario 9 fails 8 of 8 (175 .. 180 deg); the web end's relative bearing left out of the spin's facing: fails (63.9 deg). Both restored.
- Scenario 8 has no mutant that fails: it is a regression guard for A (the code is unchanged); a mutant of A (aim frozen at the press) was not run.

## Clips (data/scratch/claude-webthrow/out/, with sound; the sound recorder starts about 14 s late, the clips are trimmed to start 1.5 s before the first motion)
- web_throw_ped_camera_turns_av.mkv (--look 1.0/1.6/2.4: the camera turns about 75 deg during the spin) and web_throw_car_camera_turns_av.mkv (--look 1.0/1.2/2.2: 150 deg), sheets sheet_ped.jpg /
  sheet_car.jpg. Sheet looked at (ped): Trevor fires the line, the ped is pulled in, goes round him on the line with the arm following it, the camera swings round with the stick, the
  ped leaves toward the left of the final view. Car sheet (trimmed, looked at): the car is lifted on the line, comes round him with the web from his hand to it, the camera swings with the stick, the car is thrown out of frame and lands far away; Trevor ends crouched, then upright.
  Not shown to the user: the throw clip's phase still has the hand off the line (below).

## Not done / unsure
- The throw clip's half second (phase 4): the pose's arm swings round behind and out while our circle goes to the release bearing; forearm-to-line is 112 .. 117 deg there, as before.
  Following the web end through the throw was tried offline and dropped: its path ends 155 deg off the aim and it steps 0.7 rad a frame (webwhip_host's circle checks fail).
- No bug found in the direction; the user's complaint was not reproduced. If it persists the first suspects are his camera (it moves by itself) and the thing's flight after a wall.
- Vehicle: the offline rig and the game disagree on the hero's turn in the spin; live the car's arm was already at 28 deg mean.
- No sound or camera of the move was touched.

## Lead review of round one (claude, 2026-10-14)

- Stacked on main 6e3d9efc9 (7 commits, no conflict); the tree and the plugin build; [run] webthrow_host, webwhip_host, webstrike_host, enemy_host,
  synced_guest_host, webshooter_host pass. The fix is in the host's own carry (webwhip.cpp faceTarget), nothing under port/.
- B is merged as it stands: the forearm against the line in the ped's spin went from a mean of 91 to 49 degrees live; the throw's last half second (phase 4) is
  still 112 .. 117 degrees off and the spin's 49 is not "along the line" yet. Round two.
- A: the worker's finding stands (the velocity at the release is within 0.2 degrees of the camera's heading, also with the camera turning), and it is not what
  the user meant. Measured by the lead on the worker's two clip runs [run, combat.csv and combat_world.csv at throw_check.py's release rows]: at the release
  the ped is 2.2 m from Trevor and 2.2 m to the side of the line through the screen's centre; the car 4.6 m from him and 4.6 m to the side. They leave parallel
  to the camera's heading from the side of the circle, so they pass 2.2 m and 4.6 m beside whatever is in the middle of the picture. That is "doesn't get thrown
  where I am looking". Also seen: the camera looks down 16 .. 17 degrees in those runs, so the screen centre's ray meets the ground 9 m ahead of the camera,
  and the ped's flight ends 13 m from the release (the worker: a plaza wall at 9.8 m in one run; not checked for this one).
- Round two's rule for A (the lead's, ours): the throw converges on the camera's line of sight: the direction is from the release point to a point on the
  screen centre's ray (what the ray hits when that is far enough, else a point ahead on the camera's heading), with the upward angle solved so that it arrives there.

# Round two (claude-webthrow2, 2026-10-14): where the thing goes, the throw's arm, the rig against the game

Branch claude-webthrow2 on main 71cb27194. Tags: [run] ran, [read] read in code, [ours] our rule (no MSM2 original). No port changed (no oracle needed).
Files: gta/plugin/src/msm2host/throwaim.h (new), whipcarry.h, webwhip.{h,cpp}, enemy.{h,cpp}, traversal.h, ported.cpp, main.cpp (ctl `web_throw`), tests/host/webthrow_host.cpp,
webwhip_host.cpp, enemy_host.cpp, gta/harness/combat_check.py (`--at`, `--cam-yaw`, `--aim-car`, `--vehicle-side`, `--pre-look RX/S/RY`, saves ctl `web_throw`), throw_check.py (miss report, per-phase arm).

## A. The rule as built [ours] (throwaim.h; webwhip.cpp updateAim / carryStep; whipcarry.h releaseHeading)
1. Aim point, every frame from the yank (phase 2) to the release: World::ray from where the shown camera's centre ray passes the hero's chest plane (not from the camera behind him) along
   the camera's own forward (pitch included), 250 m. Its first hit (the map and vehicle boxes; a ped is not in World::ray; the carried vehicle is looked through, 6 m past its face) is the
   aim point when it is >= kMinDistance = 15 m from the hero horizontally; otherwise (a nearer hit, or none) the point kDefaultDistance = 30 m ahead along the camera's heading at 1.3 m over his feet.
   Why 15 / 30 [run]: in the usual view the camera is 4.3 m behind and 1.3 m above his feet looking down 10 .. 17 deg, so the centre ray meets the street 2 .. 5 m ahead of him: that is not a
   target, the throw stays the flat one. 30 m rather than 40: a person (30 m/s at launch) loses 0.47 of its speed a second in the air (fit below) and reaches 30 m at chest height on a 14 deg arc;
   40 m needed a 26 .. 31 deg lob and was at the limit (an offline case at 40.2 m was out of reach); a thrown car (84 m/s) is flat at either.
2. Direction at the release: from the thing's place at the release (carry.pos) to the aim point, horizontally (the state's +0x314, which turns the hero, is the heading hero -> aim point). Pitch
   throwaim::pitch: the flatter of the two arcs that arrive at the aim point's height under gravity 9.8 and the thing's linear drag (a numeric search over the angle: the closed form has no drag);
   out of reach: the angle that gets nearest (the longest throw), `reached` false. Launch speeds unchanged (person 1.5 x the fly back's; car 42 m/s x the PerSpinData kinetic). Person drag
   kPersonDrag = 0.47 /s [run: the ragdoll's horizontal speed 26.2 -> 14.6 m/s in 1.4 s, and 31.4 m covered in 1.7 s against the model's 32.6 m at 0.42; 0.47 fits]; car kVehicleDrag = 0
   [run: 83 .. 92 m/s over the first 0.5 s, no loss seen].
3. The circle: whipcarry.h plans the release bearing from WhipCarry::releaseHeading(hero, radius, aim point): the heading from the release place to the point, where the place is the one whose
   tangent is that heading, by fixed-point iteration from the heading seen from the hero. [run] live 3 iterations (2 .. 4 over the runs), the last pass changing the heading by
   <= 0.00015 deg (tolerance 1e-5 rad; the change is measured as a sine: an acos of unit vectors is only good to 3e-4 in float). Each pass shrinks the change by about radius / distance (0.07 .. 0.16).
4. Harness: ctl `web_throw` replies the last throw (aim point, whether the ray found it, release place, launch velocity, pitch, iterations); combat_check saves it, throw_check prints
   AIM / MISS / FLIGHT / CENTRE. "Miss" = the nearest the flight path (60 Hz rows of the thing's position) comes to the aim point, 3D; the flight ends where its speed over 3 rows falls under half of the 3 rows before
   (ground, wall, car), at most 3.5 s. For the before numbers a temporary harness switch ran the round-one rule on the same build (aim point still logged); the switch is removed.

### Measured before / after [run] (plaza at 195,-933 on the stand, same plugin build, camera yaw set with --cam-yaw; "before" = round one's rule)
Place: the plaza; the open wedge there is heading 316 .. 331 (no obstacle to 100 m at 1.1 .. 8 m over the floor, hostray scan), the walls at ~40 m are headings 33 .. 39, a wall at 29 m is heading 0, 84 m heading 60.
(The first batches of the session ran at 150,-900, which is a road: the host dropped Trevor and Y entered a car; discarded, and --cam-yaw now waits for the host.)
| case | aim point | release place beside the centre line | MISS before -> after (3D) | flight ends (m from release) before -> after |
|---|---|---|---|---|
| A ped, camera still, open | default 30 m | 2.2 m | 3.25 -> 0.51 | 28.0 -> 31.2 (lands 3.3 -> 1.7 m from the aim point) |
| B car, camera still, open | default 30 m | 4.6 m | 9.48 -> 0.21 | 22.7 (hit the wall at 25 m) -> 79.4 (flies on past it) |
| C ped, camera turned ~63 deg right during the spin | default | 2.2 | 14.15 -> 5.97 | 16.1 -> 24.0 (met something at (218.6,-940.4): 6 m short) |
| D car, same turn during the carry | default | 4.6 | 6.63 -> 1.18 | 79.1 -> 79.0 |
| E ped standing 3 m to the side, open | default | 2.2 | 3.88 -> 0.51 | 27.4 -> 31.1 |
| F car 2.5 m to the side, open | default | 4.6 | 10.19 -> 0.09 | 21.7 (wall) -> 80.0 |
| G ped, camera pitched up to -2.4 deg, building ahead | default (no ray hit at 15 m or more) | 2.2 | 7.57 -> 1.04 | 22.6 -> 28.9 |
| H car, camera -0.6 deg, wall at 28.6 m | the ray's wall hit, 28.6 m | 4.6 | 6.77 -> 1.05 | 76.9 (over the wall's top) -> 28.3 (at the wall, 1.3 m from the aim point) |
| I car, wall 84 m ahead (camera 0 deg) | the ray's wall hit, 84 m | 4.5 | 9.50 -> 15.11 | 74.5 -> 79.5: both stopped by something at (134.6,-882) / (129.5,-888), 16 m short of the wall: not a measure of the rule; it passes the centre line at 0.1 m (before 5.6 m) |
The flight's nearest approach to the screen centre's vertical plane [run]: before 2.2 / 4.4 .. 4.5 m (the circle's radius) in the still-camera cases, after 0.0 .. 0.1 m (0.5 / 0.8 m with the camera turning: its last frames).
Cases where it still misses: C (the camera is still turning at the release: the aim of the release step is one camera frame old, 3.5 deg x 30 m, and the ped met something 6 m short), I (an obstacle). The ped's
arc at 30 m is 14 deg; its landing is 1.6 .. 1.7 m short of the aim point (the ragdoll's drag is a fit, not exact).
Contact sheet looked at (A, rule 1): Trevor fires the line at the ped, pulls it in, the ped goes round him on the line with the web to his hand, and leaves toward the far building ahead; Trevor ends
upright in the same place; the camera stands still.

### Clips for the user [run] (data/scratch/claude-webthrow2/out/, with sound, trimmed to start about 1.5 s before the first motion; not copied to the Desktop)
- web_throw_ped_lands_at_centre_av.mp4 (8.0 s; session clipped2-20261014-022159, camera yaw 100 turning right during the spin with --look 1.0/1.6/2.3, ending in the open wedge): aim point 30 m ahead (default), the ped came
  down 1.7 m from it, 0.51 m nearest approach, passing 0.0 m from the centre line (before: 2.2 m). Sheet looked at (sheet_ped.jpg): line fired at the ped, pulled in, round him on the web, thrown up the plaza; a small
  figure far ahead in the middle of the picture at the end; Trevor ends upright in place. Camera turn between the press and the release was measured in the run (yaw is not reproducible to better than +-8 deg: GTA turns the camera by rate x frame time).
- web_throw_car_lands_at_centre_av.mp4 (8.6 s; session clipcar-20261014-022056): camera turns during the carry; the car passes the aim point at 0.67 m and the centre line at 0.0 m, flies 80 m to (252,-876). Sheet looked at
  (sheet_car.jpg): the car lifted on the line, round him with the web to his hand, the camera turning with it, the car thrown out of frame to the left and far; Trevor ends crouched, then upright.
  The car leaves the frame at 84 m/s: in the clip it is not visible landing; the landing is in the numbers, not the picture.
Both clips are of the plaza with the camera 10 .. 17 deg down, so the aim point is the default one (the centre ray meets the street under 15 m): "lands where I look" there means along the sight line, 30 m out.
The ray-hit aim (a wall in the middle of the picture) is in cases G, H (rows above): the car stopped 1.3 m from the wall point.

## B. The throw's arm [run]
Forearm (SKEL_R_Forearm -> SKEL_R_Hand) against the line it holds, live (throw_check.py), by phase. "Throw" = the last 37 rows before the release (the whip's phase 4); this window gives 59 / 57 mean where
round one's 112 .. 117 were the worst frames' range.
| | pull + spin start | spin | throw (last 37 rows) |
|---|---|---|---|
| ped, as built (mean / max deg) | 19.0 / 31.3 | 38.7 / 56.6 | 59.4 / 100.8 |
| ped, the thing follows the pose's web end through the throw | 19.1 / 31.3 | 39.1 / 56.8 | 87.6 / 139.1 |
| car, as built | 16.7 / 52.5 | 26.7 / 46.4 | 57.0 / 98.5 |
| car, the thing follows the web end through the throw | 17.0 / 52.5 | 26.2 / 46.7 | 82.3 / 135.2 |
What the clip does in phase 4 [run, offline pose table WEBTHROW_ARM=1]: the pose's web end swings from the front round the left to behind the hero (bearing 6 -> -168 deg in 30 frames: the same sense as
our circle), then whips back forward along the left side (-168 -> -43 -> +2 in 12 frames, ~20 deg a frame) while the hero stands facing the aim; the release is in the middle of that whip. Our circle meanwhile
goes on round in one sense and leaves from the hero's right (bearing ~76 at the release): the web end is 30 .. 60 deg off the thing's bearing in the throw (mean 45.8, max 161 deg), the thing is on the other side
of him from the hand at the release.
Tried: the thing's bearing follows the web end's (rate-limited to 24 rad/s) through phase 4, as the lead suggested, instead of the circle's plan. Offline the thing-to-web-end bearing went from mean 45.8 / max 161 to
2.2 / 55 deg, but live the forearm-to-line angle in the throw went UP (table), the thing's bearing steps 22.7 deg a frame (13.9 before) and the vehicle's path reverses in the whip. So the web end's bearing is not
what puts the forearm on the line (the arm swings behind and the hand is not on the web end's side of the body in the whip). Reverted; the code and its harness switch are deleted. Not tried: moving the release to
where the web end's motion points along the aim (the release time is the clip's; the web end is on the left at it, the thing would leave from his left instead of right, which only changes the side); an IK on the arm.
Result: B is NOT fixed. The phase-4 arm numbers are unchanged from round one's (the spin's: ped 38.7 mean, car 26.7). The hero's facing steps stayed at 17.8 deg a frame (round one's number) in every run.

## C. The rig against the game on the vehicle's spin [run]
faceTarget switched off (temporary harness switch, deleted), same scene live and offline (webthrow_host WEBTHROW_NOFACE, also deleted):
| | hero's facing steps (max deg / frame) | total turned over spin + throw | forearm to the line in the spin |
|---|---|---|---|
| ped, game | 1.4 (mean 1.0) | 1 deg | 103.8 mean / 175 max |
| ped, rig | 1.4 | -- | 108.6 mean / 125 max (rig proxy: shoulder-to-hand against hand-to-thing, not the bone forearm) |
| car, game | 5.1 (mean 3.7) | -354 deg | 98.1 mean / 167.5 max |
| car, rig | 5.1 (-2.9 deg/frame in the spin, -5.1 after) | | 109.4 mean; thing-to-web-end bearing 99 mean, up to 178 |
Neither side was wrong: without faceTarget the rig and the game turn the vehicle's hero the same (5.1 deg / frame at most, the clip's 11.6 deg/frame root turn applied at a quarter) and the web end is 98 .. 178 deg off the
thing in both. Round one's "in the game it was already right" came from its before table: its car rows (28.3 / 101.9) are the same to the decimal before and after, i.e. both measured with faceTarget in. With it
out the car's forearm is 98 deg off in the spin live (with it 26.7). The rig's vehicle scenes are meaningful as they are.

## Tests and mutants [run]
- webthrow_host (ctest): PASS, 225 checks. New: scenarios 7 / 8 / 10 replaced by 15 aim cases (camera still at 5 headings, camera turning during the spin and the whole hold, walls at 30 / 45 / 8 m, a vehicle with a body in
  the line, a ped 3 m to the side, turning plus a wall): aim point = the wall hit on the centre ray or the default point (0.6 m), launch heading within 0.5 deg of release place -> aim point, the flight (gravity + drag
  of its kind) within 1 m of the aim point, and for the plain case that it leaves from 2.1 / 4.8 m beside the camera's line (where the parallel rule misses by that); releaseHeading unit cases; throwaim::point cases (looks through
  the carried vehicle; stops at another one; a vehicle at 9 m is under the minimum). webwhip_host, webstrike_host, enemy_host (ctest) pass; webwhip_host's circle checks now expect the heading to the aim point.
- Hand mutants (each built, run, restored): freeze the aim at the first frame: 5 FAIL; round one's rule (aim parallel to the camera): 30 FAIL; vehicle launched at the fixed pitch: 7 FAIL; no minimum distance: 3 FAIL;
  releaseHeading without iteration: 4 FAIL; person's pitch without drag: 8 FAIL; the steeper arc instead of the flatter: 8 FAIL; the carried vehicle not skipped by throwaim::point: 1 FAIL.
  Not covered: that webwhip.cpp passes the carried vehicle to the ray (a mutant of the call site passes: at the release the vehicle is at the side of the circle, never in the camera's line; only the
  unit case covers the function).
- Live: 9 cases x 2 rules above; ctl web_throw readouts in the session directories.

## Not done / unsure
- B: the arm in the throw is not on the line (59 / 57 deg mean in the last 37 rows, 100 max); one fix tried, worse. The user's "hands move weird" in the spin is the round-one number (ped 39, car 27 mean).
- The person's landing is 1.6 .. 1.7 m short of a 30 m aim point (the ragdoll's drag is a fit: 0.47/s from three flights); far aims (> ~40 m) are out of reach for a person and he lands short (the longest throw's angle).
- A throw with the camera turning is up to one camera frame stale (aim 3.5 deg x distance); C ended 6 m short (met something).
- The thing is thrown at what the ray hits in the map or a vehicle; a ped in the middle of the picture is not an aim point (World::ray has no peds).
- Not tried by hand: the camera on the user's pad; his own pitch habit decides how often the ray's hit (a wall) rather than the default point is used. In the usual view it is the default point (30 m, flat).
- The launch speeds, the person's 1.5 x power, the car's two turns, the armed whip, the held-Triangle rule, the web ends on the thing and one web a hand are untouched.

## Lead review of round two (claude, 2026-10-14)

- Stacked on main 71cb27194 (11 commits, no conflict); the tree and the plugin build; [run] webthrow_host, webwhip_host, webstrike_host, enemy_host,
  synced_guest_host, webshooter_host, takedown_press_host, finisher_press_host pass. Nothing under port/.
- Live by the lead on the stacked build [run, th-ped-20261014-023132 and th-car-20261014-023209, the camera turning during the hold, throw_check.py]:
  the person: MISS 0.53 m from the aim point (the default, 30.2 m from the release), the flight passes the screen centre's plane at 0.0 m (the release place is
  2.2 m beside it), lands 3.9 m from the point, 33.9 m from the release; 3 iterations, residual 0.00003 degrees. The car in the lead's run met a plaza wall
  0.20 s after the release, 14.1 m on (the heading the lead picked): no measure of the rule; the worker's open-ground car cases (0.21, 1.18, 0.09 m) are the
  evidence for the car.
- Sheets of the worker's two clips looked at: the person ends as a small figure in the middle of the picture; the car leaves the picture at its left edge beside
  him and is not seen again (it is 80 m on within a second): the clip does not show the car arriving, only the numbers do. A car goes on past the 30 m point
  and crosses the centre line beyond it.
- No lead mutant (the worker's eight cover the rule's branches; the one gap it names, the carried vehicle passed to the ray at the call site, stays a gap).
- B stays open: the arm in the throw's last half second (forearm to line 59 degrees mean, 100 max; the spin 39 for a person, 27 for a car). The worker's
  finding: in the throw the clip's web end goes round his left to behind him and whips forward along his left, while our circle brings the thing forward on his
  right. Round three.
- Not built, to remember: a ped under the screen's centre is no aim point (World::ray has no peds); a person does not reach an aim beyond about 40 m.

# Round three (claude-webthrow3, 2026-10-14): the arm through the spin and the throw (not fixed), a person or vehicle in the picture's middle is an aim (built)

Branch claude-webthrow3 on main 476f2e457. Tags: [run] ran, [read] read in code, [ours] our rule. No port changed. Files: gta/plugin/src/msm2host/throwaim.h, webwhip.{h,cpp}, main.cpp (ctl web_throw: `target=`),
tests/host/webthrow_host.cpp, gta/harness/combat_check.py (`--aim-ped DIST/SIDE[/WALK]`).

## Task 1. The arm: what was measured, what was tried, what is NOT done
(a) Why round two's offline and live arm numbers disagreed [run]: webthrow_host's "forearm" was shoulder -> igLoc_RT_Hand_Center; that locator is not in the pose (the rig gave a zero vector, the hand stuck at
bearing 0.8 / -178) and its hero frame sat 1.0 m (kPedOrigin) above MSM2's feet-origin frame while the thing was in the feet frame. Now the probe (WEBTHROW_FOREARM, WEBTHROW_FRAMES, WEBTHROW_LOCAL) uses the pose's joints RT_loarm -> RT_wrist
in the feet frame and the ped's pelvis; offline against live, mean / max deg: spin ped 34.7 / 48.2 against 28.6 / 53.5 (live, this round's baseline), car 21.9 / 43.6 against 26.8 / 46.5; throw ped 64.4 / 107 against 67.9 / 117,
car 60.2 / 105.6 against 57.0 / 98.4. The rig and the game now agree within about 10 degrees.
(b) What the clip does [run, offline per frame]: **in the throw the clip's own forearm is 90 degrees (mean, max 129) off the line to its own web end** (igLoc_RT_webEnd, where MSM2's weapon sits); in the spin it is 32 / 46. In the
last 30 frames before the release the clip's right arm is raised straight overhead (wrist 2.0 .. 2.5 m over his feet, forearm vertical) and the web end circles below it at 2 m, from the front round the left to behind him
(local bearing 9 -> -168 deg in 32 frames) and whips forward along the left (-168 -> -72 at the release, 20 deg a frame). So the forearm-to-line target (mean < 25, max < 60) cannot be met by the thing's path at all in the
throw: the thing on the web end gives the clip's own 90 / 129 (round two's follow-the-web-end result, 87.6 live, was this, not a path error); the thing along the forearm would be above his head. Only the arm can change.
(c) Arm IK, tried [run]: `SET_IK_TARGET(hero, 4, 0, 0, T, 0, 100, 100)` every frame, T 25 m along shoulder -> thing (docs/anim.md 7.2). It does turn the right arm in the picture (screenshot idle with and without it; in the throw
sheets the right arm reaches out toward the line with a bent elbow), but: GET_PED_BONE_COORDS does not include the IK (idle: the hand bone moved 0.002 m with the target 25 m away while the screenshot shows the arm moved), so
the live forearm numbers and the web's near end (made from the hand bone + locator, host.cpp handLocators) stay on the CLIP's hand: in the sheets of the throw the web starts overhead at the animated hand while the IK'd fist is
out to the side, the web detached from the hand. Both hands hold a web in the throw (two lines), so an IK on one arm is half of it. Measured with it on: identical numbers to off (ped 27.9 / 45.1 spin, 67.3 / 116 throw;
car 26.1 / 46.3, 56.3 / 98.5), as expected since the bones are blind to it. Removed (commit "the arm IK removed"). Making it work would need the IK'd hand's place for the rope's near end (not readable)
and both arms; not attempted.
(d) Nothing was changed for the arm. Live baseline of this round (main, plaza, camera 320, [run, throw_check.py], forearm-to-line mean / max deg):
| | spin | throw (last 37 rows) | facing step max deg/row | miss |
|---|---|---|---|---|
| person, camera still | 28.6 / 53.5 | 67.9 / 117.1 | 15.2 | 0.50 m |
| person, camera turning (rx 1.0 for 1 s) | 27.2 / 45.1 | 67.0 / 114.9 | 19.6 | 0.55 m |
| car, camera still | 26.8 / 46.5 | 57.0 / 98.4 | 17.9 | 0.73 m |
| car, camera turning | 26.8 / 46.4 | 52.9 / 90.7 | 17.9 | 11.2 m (met something: same before the rule change) |
The facing step exceeds the brief's 18 degrees once (19.6, camera turning); the thing's bearing step offline is 13.9 deg/frame (the spin's rate). Targets for the arm are NOT met (forearm to line: throw 53 .. 68 mean).
Ideas not tried: arm IK with the rope near end moved to a modelled IK hand and both arms; moving the thing to the web end's side only for the last 12 frames of the whip (rate limited: it would lag the hand; the car would pass
Trevor's left side at 84 m/s); a different throw clip.

## Task 2. A person or vehicle in the middle of the picture is an aim [ours] (throwaim.h pick)
Rule as built: among World::peds (not the carried one, not dead, not ragdoll, line clear) and the vehicle volumes of World::gather (not the carried one, line clear by World::ray to the box centre), 6 .. 60 m from the hero
horizontally, the one with the smallest HORIZONTAL angle between the camera's heading and the direction from the camera to him, within 4 degrees (+ atan(box radius / distance) for a vehicle), and inside the picture vertically (the
elevation within 25 degrees of the camera's pitch), is the aim point: a person's chest (feet + 1.3), a vehicle's box centre, led by its horizontal velocity times the flight time (flight time over the distance with the
thing's launch speed and drag: person 29 m/s, drag 0.47; vehicle 84 m/s, 0; two passes). It wins over the ray's hit unless that hit is nearer; otherwise the plain rule.
Why 4 degrees: a standing person at 25 m is 1.8 / 25 = 4.1 degrees tall: the centre line is on him or within a body's height of him. Why not the 3D angle the brief names [run]: the camera looks 10 .. 13 degrees down in
these runs, the centre ray lands on the street about 9 m ahead of the camera, and a person standing 25 m away is 12 degrees above the centre of the picture: a strict 3D angle of 4 degrees picked nobody (first live run: target 0).
Two live findings built in: (1) GTA's line of sight to a ped 25 m out flickers from frame to frame (the pick was there for frames and gone at the release): the entity picked the frame before is kept when its line fails
and within twice the angle; (2) the camera follows the hero's turn, 3.5 degrees in a person throw (yaw -40.4 -> -36.9 between the press and the release), so a ped 2 degrees off at the press was 5.5 off at the release: same keep.
Tests (webthrow_host, 225 + the new ones, PASS): 22 pick checks (ped on the centre / 1 m off / 4 m off, walls at 40 and 20 m, dead / ragdoll / unseen, 5 m and 70 m, the carried one, two peds in both orders, a walking ped
led (3.35 m for 3 m/s, expected 3.35), a vehicle's lead, vehicle on the centre, vehicle behind a wall, a camera 13 and 35 degrees down, the keep cases) and two full throws (a person and a car at a person 25 m ahead, 1 m off the centre:
the flight passes his chest at 0.02 / 0.04 m; the plain point would be 5.1 m from it). Hand mutants (each built, run, restored): pick never used 11 FAIL; no lead 3; angle 4 -> 10 degrees 1; ray wins always 1; dead / ragdoll /
unseen allowed 1; carried one not skipped 1; last-found instead of nearest 1 (needed the second listing order); no line test for vehicles 1 (needed the wall at 12 m); no vertical limit 1; keep ignored (ped / vehicle) 1 each;
twice the angle removed 1. webwhip_host, webstrike_host, enemy_host not rerun this round (nothing they use changed beyond throwaim.h's signature default arguments).
Live [run, plaza, camera yaw 320, throw_check.py + combat_check --aim-ped; the aim ped 25 m ahead along the camera's centre line, 1 m right unless said]:
| case | aim | miss to the aim point (3D) | the ped |
|---|---|---|---|
| car (blista 7 m), standing ped | the ped (target = his handle), 24.3 m | 0.94 m (0.98 in the clip run, 28 m) | hit, dead, thrown to 30 m beyond |
| car, ped walking across the centre line at 1.7 m/s (3 m right -> 9 m left) | the ped, led | 0.33 m (0.53 in an earlier run) | hit, dead, thrown |
| person at a standing ped | the ped | 0.41 m, lands 0.5 m from him | hit (health 200 -> 184) |
| person, other peds about (ambient) | an ambient walking ped nearer the centre line than my aim ped | 0.54 m | that ped hit: nearest approach 0.25 m, he stopped at 0.3 m/s |
A standing ped with a walking-away (right) target did not move (an obstacle 2.7 m on: discarded). Plain cases with nothing in the middle are unchanged: person 0.50 .. 0.55 m, car 0.21 .. 0.73 m (default point).
Contact sheets looked at (data/scratch/claude-webthrow3/out/sheet_car.jpg, car_arrival.jpg, sheet_person.jpg): the car clip: Trevor stands, fires, the car is lifted on two webs, goes round him with the arms overhead, leaves
along the aim; in car_arrival.jpg (rows +8 .. +32 after the release) the car flies down the plaza to a small figure standing at the far opening (about 28 m), tumbles at him, and the figure is gone; Trevor ends upright after a
crouch. The person clip: the standing figure is visible at the top centre of the plaza in the first tiles; the ped is thrown up the plaza at him, and he is flattened; Trevor stands again.
Clips with sound (data/scratch/claude-webthrow3/out/, not copied to the Desktop): web_throw_car_hits_person_av.mp4 (9.9 s), web_throw_person_hits_person_av.mp4 (8.0 s), both trimmed to start 1.5 s before the Y press.
The target in both is small at the far end of the picture (25 .. 28 m); the car crosses the distance in 0.3 s.

## Not done / unsure
- The arm (Task 1): targets not met, nothing changed; see (b) and (c). The hand that holds the line, in the clip, is overhead in the throw's wind-up.
- The pick is horizontal + inside the picture, not the 3D 4 degrees of the brief (reason above). In a crowd the nearest to the centre line wins, which can be an ambient ped, not the one meant.
- The person-throw landing is 0.5 .. 1.7 m short of the point (the ragdoll drag is a fit). The car-turn case's 11 m miss (something in the way) is the same as before.
- Not tried by hand: the user's pad. kPickAngleDeg / kKeepFactor are the numbers to change if it picks too much or too little.

## Lead review of round three (claude, 2026-10-14)

- Stacked on main 476f2e457 (12 commits, no conflict); the tree and the plugin build; [run] webthrow_host, webwhip_host, webstrike_host, enemy_host,
  synced_guest_host, webshooter_host pass. Nothing under port/.
- Task 2 live by the lead on the stacked build [run, t3-car-20261014-032832 and t3-ped-20261014-032913: `--cam-yaw 320 --aim-ped 25/1`, throw_check.py]:
  the car: the aim is the ped's place (24.3 m from the release), MISS 0.81 m, the flight passes the screen centre's plane at 0.0 m (released 4.4 m beside it),
  the aim ped dead and carried 54 m on. The person: aim 24.9 m, MISS 0.43 m, lands 0.5 m from the point; the aim ped's health stayed 200 (not hit, or
  touched without damage; the worker's run took 16). throw_check.py still prints "default point" for a picked entity: its label, not the rule.
- Task 1: the worker's finding corrects the lead's own target. The whip clip holds the right arm overhead with the web end circling below it: the clip's own
  forearm is 90 degrees (mean) off the line to its own web end, so "forearm along the line" was never what MSM2's animation does, and the numbers of rounds one
  and two for it measured the wrong thing (and round two's rig forearm was a zero vector). What round one fixed stands (he turns with the circle). What is
  still open by eye, not by that number: in the throw the web end whips forward along his left while the thing comes forward on his right; and the facing step
  of 19.6 degrees a row with the camera turning (the lead's limit was 18). Arm IK is out: GTA's bones do not see it and the web is built from the bones.
- Sheet of the worker's car clip looked at (30 frames): the car is lifted on the web, goes round him with the web from his raised hands, leaves; he ends upright.
  At 3 frames a second the arm's motion cannot be judged: the user's eye on the clips is the check.

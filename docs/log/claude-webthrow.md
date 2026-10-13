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

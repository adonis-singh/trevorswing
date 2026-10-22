# claude-helicam (2026-10-22): the camera of a far or high grab (the helicopter pull, clip 19)

Branch claude-helicam on main adbb5a843. The user, on clip 19 (docs/feedback/2026-10-22-clips.md): "I can't fucking see anything in 19 because the camera angle is god awful. idk if its good."
and (play session, docs/feedback/2026-10-13-play-session.md): "i cant really do it on helis in the real game since they're so high up. make it easier to get helis with this and think about
how it looks when i'm on the ground and it do that to something so high above me".
Tags: [run: session] a live GTA session in data/gta/sessions, [test] an offline test, [IDA] / [exe] read from the exe, [ours] our rule (MSM2 has no original). Nothing under port/ changed (no oracle).

## 1. What MSM2 does with the camera in a yank: nothing of its own

- [IDA, re/ida.sh xrefs ba5b4d0] The camera callback of a hero state is a registration for StateUpdateCameraCallbackEvent (HeroCameraManager::Update 0x10665a0 dispatches it before the camera
  target update; jump_camera.h is one). The event's key (.data 0xba5b4d0) is read in 30 places of 29 functions: Death 0x11c54d0, ScaledAnimToLedge 0x121f490, the Melee*Local family 0x124a8c0
  (vtable slot 22), ParkourPivot 0x12512c0, the web line fire's Local 0x128bb20, HeroStateWebYankCollectibleLocal 0x12ab5e0 (a collectible's yank), the jump / fall family 0x12e7c20, the web zip
  0x1394260, the launch states 0x13a9650, swim 0x1323c80, vault dismount 0x133de80, and 16 + 2 more (0x13cbc90 .. 0x14325b0, 0x21ebe60 / 0x21ec7d0) whose classes I did not name. **None is in the
  yank family's code (0x1276ab0 .. 0x12a4f70: the manager, the processor, the Local, the base): HeroStateWebYankAndThrow has no camera callback.** (Written to docs/re/web-yank.md "Round fifteen".)
- The state's OnEnter "camera / aim call" 0x1053810 on [cache+0x228] [IDA decompile]: a call on the ranged-target processor's record (+0x60 .. +0x7c words, a list lookup), not a camera.
  The yank's OnEnter / OnExit only start and end the combat camera's hit effects (docs/re/web-yank.md "The camera around a yank"). The WebWhip perk (skill_web_whip_pitch.config) has no camera field.
- So MSM2's camera in a throw is whichever camera the manager has selected: the follow camera (the player's), or the combat camera that frames a fight (its target place takes a yanked bot,
  docs/re/combat-camera.md; **not hosted**). For a vehicle MSM2 has no yank at all. There is nothing to host exactly; the camera of a far or high vehicle on the web is [ours].

## 2. Why the clip showed nothing

[run: agheli2-20261022-175748, hbase1-20261022-182621; csv cam_* against the world csv] At the press the player's camera is what he pushed the right stick up to: pitched +45.3 degrees (the follow camera's pitch limit), and the
boom, 4.5 m behind him on the level, meets the ground at that pitch: the camera stands 1.5 m behind his back and 0.1 .. 0.2 m over the ground (z 13.81, his pelvis 14.57, 0.88 m over the ground), lens 39.4 degrees
vertical. Trevor is below the picture's bottom edge, nothing in MSM2 moves the follow camera in the state, the helicopter falls from 36 degrees up to his head's height and leaves the picture through the bottom. That is
the pitched-up follow camera's boom in MSM2's own collision, not a bug of the host's. (My first number for this, both on the picture 3.6 %, was wrong: the harness's world csv listed vehicles only within 80 m, so the helicopter
was missing for the half of the state that it was farther. Since 4cfc7a621 the csv lists vehicles to 250 m.)

## 3. What it is now [ours] (grabcam.h, ported.cpp grabCameraFrame / grabCameraHandBack, webwhip.h carryView)

Who gets it (grabcam::wanted): an aircraft always; a car or truck from 25 m (3-D); a person, and a car nearer, keep the follow camera exactly as before (checked live, section 5).
What it shows, from the web throw's entry to 0.35 s after the release (the state's end at the latest):
- A camera behind him on the line from the thing through him, at least the orbit's room back (circle 11.7 + half 9.2 / 2 + 5 m = 21.3 m for a Maverick, 11 m for a car), the least back that holds the subjects in a
  60 degree vertical lens, at most 40 m; the height 2 m + 0.1 of the back. Subjects (grabcam::points): his feet and head, the thing's box, the thing's centre at four bearings of the orbit round him (top and bottom; an
  orbit point nearer the camera than 7 m is not held: a thing passing there is momentary). Pitch = the middle of their elevations, lens = what the farthest needs plus 3 degrees, 38 .. 80 degrees.
- The three numbers (back, pitch, lens) are critically damped springs (2.5, 5, 4 per second), so a thing that falls at 170 m/s moves the camera no faster than they allow.
- In: the camera system's own node blend (CameraBlend_Update, as the finisher's anim camera) from the player's view over 0.7 s, with the aim and lens leading it (arrived by 35 % of the blend, from the position the blend
  has reached: a straight blend of the two directions swung Trevor out below the picture for 0.3 s from the sky-looking camera). Out: HostCamera::activateFrom from the last view over 0.9 s (the same hand-back as the
  finisher camera and every camera that gives the player's back; it seats the follow camera behind him looking where this one looked, so the pitched-up camera is gone after the throw).
- The world holds it: a sweep from his chest to the wanted place on the follow camera's preset (11), the carried vehicle ignored; held short the camera comes in at 25 m/s at most and goes out again at 8 m/s, the lens
  widens; for want of the orbit's room (the thing near) it goes up 0.8 m a metre short, at most 10 m, so what swings round him passes under it.
- The right stick turns it about him, 40 degrees a second, at most 25 degrees off the thing's bearing, and the throw goes where it looks. Found on the way: the hero reads the camera ACTOR's matrix (cameraRemoveEffects: the
  follow camera, not the shown view), so the web throw's aim (throwaim.h) would have come from the player's hidden follow camera; WebWhipHooksImpl::camera() answers the grab camera's aim while it is on.
- The yank's jerk and catch shakes (HostShakes) ride on it as before (not looked at).
Tuning numbers in grabcam.h with their reasons. Files: grabcam.h (new, the framing, springs, Shot); ported.cpp (grabCameraFrame, hand-back, the aim hook, the fin_cam row; the camera frame only, nothing of the line paths);
webwhip.h / .cpp (HostWebWhip::carryView: the orbit and the release for the camera; the line code untouched); traversal.h (a comment); main.cpp (the world csv lists vehicles to 250 m); harness: gta/harness/grabcam_report.py
(both on screen, steps), grabcam_sheet.py (contact sheet of the web throw's rows), grabcam_clip.py (a compact clip), grab_check.py (--frozen for a plane, GRABCHECK_SPOT); tests/host: grabcam_host.cpp (new), webthrow_host.cpp (camera checks).
combat.csv's fin_cam column holds "grabcam/back/lens/weight/half/circle/orbit height" while the camera is on.

## 4. Before / after [run: hbase* before = plugin 4cfc7a621 (main + the 250 m csv); f1_* after = plugin 2c43761c4; gta/harness/grabcam_report.py]

"Both on screen" = Trevor (pelvis or head) and the thing's centre inside the shown picture (cam_* of the csv, lens cam_fov, 16:9, 4 % margin) on the frames from the web throw's entry to its release
(release = the thing 15 % beyond its circle). Camera steps are per game frame (60 / s).
| case | both on screen to the release | longest stretch without the thing (frames) | camera from Trevor (m) | largest step per frame (m / deg) |
|---|---|---|---|---|
| helicopter 60 up / 80 ahead, camera pitched up 0.8 s first (hbase1 / f1_h60) | 41 % -> 100 % | 131 -> 0 | 1.4 .. 1.7 -> 1.5 .. 25.5 | 0.04 / 0.5 -> 0.85 / 3.5 |
| helicopter 100 up / 120 ahead, pitched up 0.8 s (hbase_h100 / f1_h100) | 50 % -> 100 % | 111 -> 0 | 1.4 .. 1.8 -> 1.5 .. 25.1 | 0.04 / 0.9 -> 0.85 / 3.4 |
| plane (luxor frozen in the air) 70 up / 100 ahead, pitched up 0.5 s (hbase_plane / f1_plane) | 56 % -> 100 % | 49 -> 0 | 2.6 .. 3.0 -> 2.7 .. 28.1 | 0.04 / 1.0 -> 0.87 / 1.3 |
| car 50 m ahead, Y held 3 s (hbase_car50-185433 / f1_car50-192938) | 68 % -> 100 % | 21 -> 0 | 3.0 .. 4.6 -> 4.6 .. 11.3 | 1.58 / 0.7 -> 0.28 / 1.2 |
| helicopter 60 / 80, camera not pitched up (hbase_h60np) | 7 % (157 frames without it) -> not measured: Triangle did not pick the helicopter in either of two runs (the pick's 40 degree cone, as before) | | | |
The "before" 1.58 m step of the car at 50 m is the follow camera's boom meeting the car as it circles at 5 m.
MSM2's own follow camera steps for comparison [run: msm2limits.py camera on 5 recordings of data/recordings/limits, per recorded frame at 15 .. 38 fps]: position at most 0.78 .. 3.59 m (web_zip 1.79,
swing_launch 2.69, peter_zip_wings 3.59, peter_slingshot 1.95, peter_swing_launch 0.78), direction at most 4.9 .. 9.7 degrees (0.6 for the slingshot); MSM2's yank (dev/yank-1) 1.32 m. The grab camera's 0.85 m and 3.5 degrees a
60 Hz frame are inside that. The largest angle step is the first 0.25 s of the blend from the sky-looking camera (45 degrees of pitch); from a level camera it is 1.2 .. 2.5.
Frame by frame [run: f1_h60 --table]: the camera goes from 1.5 m to 21 m behind him in 36 frames with Trevor at the bottom and the helicopter at the top of the picture from the 6th frame on (before: his back in a picture of sky); it holds
while the line strains; the helicopter falls through the picture to his head's height, goes round him with the rotor beside him (the sheet: data/scratch/claude-helicam/out/sheet_after_h60.jpg), is thrown away from the camera and
explodes in the picture 40 m beyond him; 0.35 s later the camera comes back to 4.5 m behind him over 0.9 s (the pitch the player had set is gone).
Trevor's size: 6.6 .. 8 % of the picture's height in a helicopter's orbit (the orbit is 23 m across and the helicopter 18 m long), 11 % at the start, 27 % with a car. A wide shot; the helicopter is the star of it.

Clips with sound (compact mp4, from the _av.mkv; not copied to the Desktop), data/scratch/claude-helicam/out/: before_heli_60up_80ahead.mp4 / after_heli_60up_80ahead.mp4, before_heli_100up_120ahead.mp4 / after_..., before_plane_70up_100ahead.mp4 /
after_..., before_car_50m.mp4 / after_car_50m.mp4, after_heli_urban_wall_behind.mp4 (Legion Square, a wall behind him), after_air_car_30m_up.mp4 (a car grabbed in the air). Contact sheets (looked at):
sheet_before_h60.jpg / sheet_after_h60.jpg (every 24 rows through the throw), sheet_before_h100 / after_h100, sheet_before_plane / after_plane, sheet_before_car50 / after_car50, sheet_after_urban270, sheet_after_air_car30.
What is in the pictures: before, Trevor's back and the sky, the helicopter a dot above his head for a second, then his shoulder / head against the sky while it circles out of the picture; after, the helicopter far above with the web line down to him,
dropping and swinging round him with the rotor visible, thrown away across the airfield. (Sheet tiles are the video frame of the csv row plus the video's 0.64 s lag: the camera's start of move is that much later in the video than in the csv.)

## 5. People and cars on the ground are as before [run: hbase_ped30 / f1_ped30, hbase_car10 / f1_car10, Y held 3 s]
Person 30 m: states web_line_fire 50, web_whip 227, idle (identical), camera 4.53 .. 4.67 m, step 0.03 m, lens 39.4, no grab camera row. Car 10 m: web_whip 306 / 286 rows, camera 2.7 .. 4.6 m, lens 39.4, no grab camera row.
Noted, not touched: a car 10 m away already snaps the follow camera 1.8 m in one frame before and after (hbase_car10 1.825 m, f1_car10 1.809 m): the car circling at 5 m passes through the boom (World sweeps include the
carried vehicle's box). The grab camera does not cover a car nearer than 25 m; if the lead wants that closed, wanted() takes every vehicle (11 m back for a car) or the follow camera's sweeps ignore the carried vehicle.

## 6. A wall behind him [run: u3_urban270 / 90 / 180, Legion Square, the helicopter 50 up / 50 ahead, pitched up 0.6 s]
Held short to 9.2 m (270) and 15.9 m (90) the camera goes up to 9.8 / 6.9 m over him, the lens to 80 / 74 degrees: both on screen on 100 % of the frames to the release in all three, steps 0.55 .. 0.87 m. Before the raise (u1) the
helicopter passed through the camera in the 270 case (depth < 0.1 m at two frames). Offline with a wall at 40 % in every direction (no side with room) the camera is inside the orbit all the time and the helicopter's centre leaves
the picture on 16 % of the frames (its passes under the camera): the test allows 60 of 300.
A car grabbed in the air, 30 m up, 40 m away [run: air_car30b]: the camera is on (11 m back), 184 rows of web_whip, largest step 0.35 m; sheet_after_air_car30.jpg: he hangs, the car comes up to him.

## 7. Tests and mutants
- ctest [run] combat_camera_host, camera_seed_oracle, webwhip_host, webthrow_host, vehiclepick_host, ground_host, handback_host, webstrike_host, ranged_target_host, air_host, jump_to_air_host, grabcam_host: 12 of 12 pass
  (build of the whole tree at 3fedcc7dc + the last test commit); and weblineend_host, webshooter_host, enemy_host, synced_guest_host, finisher_press_host, takedown_press_host, stairs_host: 7 of 7 pass.
- New: tests/host/grabcam_host.cpp (no install): who gets the camera (aircraft always, car from 25 m); Trevor and the helicopter at 60 / 80, 100 / 120, 60 / 60 in the 60 degree lens, the camera behind him and back at least
  the orbit's room; 72 of 72 bearings of the orbit in the picture and never nearer than the clearance; a car 30 / 50 m: 11 m back, Trevor 27 % of the height; the springs (no overshoot; a subject that needs 10 m more:
  0.16 m a frame); a pull and a spin 5 s: step at most 0.08 m, 0.28 degrees, 0 frames missed (with a wall at 40 %: 0.42 m, 1.1 degrees, 48 of 300 missed); the wall (25 m/s in, 12 m/s out, the lens widens, raised so the orbit passes
  10 m away); the stick (40 degrees a second, 25 at most, both ways, the helicopter still in the picture); the Shot (weight 0 -> 1 in 0.7 s and never back, one hand-back with the last view); from the sky-looking follow camera Trevor
  is out for at most 9 frames. tests/host/webthrow_host.cpp: per helicopter / car case the shown camera through the whole traversal (offline rig, camera not aimed at the press): both in the picture on 96 .. 99.6 % of the frames,
  after the blend in never without the vehicle, Trevor at least 6 % of the height, step < 1.3 m and < 2.5 degrees, the camera on for aircraft and cars from 25 m and the follow camera untouched for a car 10 m (farthest 4.6 m, step
  0.035 m), the hold after the release (23.5 of 24.2 m at +21 frames, back to 5.5 m at +60, 4.5 m at +150), the hand back at most 0.63 m and 0.05 degrees a frame, and the stick turning the throw 25 degrees each way (test 7c).
- Mutants [run: data/scratch/claude-helicam/mutants.py, each must make grabcam_host or webthrow_host fail; FAIL counts grabcam_host / webthrow_host]: wanted ignores aircraft 1 / 1; every car framed 1 / 3; only aircraft framed 1 / 1; no orbit
  points 3 / 0; no orbit room 9 / 2; no spring 3 / 5; no wall 3 / 0; wall instant 2 / 0; lens capped at 40 4 / 6; no lead of the aim 1 / 1; no hand back 2 / 6; blend in 4 s 2 / 7; blend out instant 0 / 6; camera off in the host 0 / 16;
  no hand back in the host 0 / 6; cars never framed in the host 0 / 1; hold after the release 3.5 s 0 / 3; no lift 2 / 0; stick ignored 0 / 1; aim from the follow camera 0 / 1; turn 10 times faster 1 / 0; turn unlimited 3 / 1; wrong turn
  sense 3 / 1; no slow release after a wall 1 / 0. All 24 caught (four of them only after a test was added: no spring, wall instant, cars never framed in the host, hold after the release, and the slow release).

## 8. Not checked / unsure
- Trevor is small (6.6 .. 8 % of the picture) in a helicopter's orbit; the user may want him larger at the price of the helicopter leaving the picture on its near passes. Not asked.
- A helicopter or plane in motion (not hovering / frozen) was not tried; a plane could only be held frozen in the air. A pick of the helicopter without the camera pitched up still fails (the 40 degree cone, unchanged).
- The first 0.25 s of the blend in from a level camera that does not look at the helicopter (the offline rig's case: both on screen 96 %, not 100 %) was not run live; live runs had the camera pitched up as a player does.
- The camera shakes at the jerk and the catch (HostShakes) and the hero's own sounds were not looked at / listened to; the clips have the game's sound as recorded and I did not play them.
- The grab camera with 20+ peds / traffic (frame time of the sweep per frame, one sweep) was not measured. Hero in the air: one run (air_car30b).
- The urban case with a wall on every side is only offline; the helicopter's own collision with the buildings round Legion Square (it exploded on the monument in u3_urban270) is the throw's, not the camera's.
- The branch's history has a TEMP debug print commit (49f26cb74) and its removal (7066adaf1).

## Lead review (2026-10-22)

- Read: grabcam.h (ours: a sprung camera behind the hero on the thing's bearing, framing feet, head, the thing and its orbit; blended in from the
  follow camera through CameraBlend_Update, handed back through activateFrom over 0.9 s), the ported.cpp wiring, webwhip's aim on the grab camera,
  docs/re/web-yank.md "Round fifteen" (no camera callback in the yank: the StateUpdateCameraCallbackEvent readers). Stacked on main adbb5a843 (no conflicts).
- Built (ninja, plugin b8e1faa0e). The four compiler warnings in ported.cpp predate the branch (blame). ctest: grabcam_host, combat_camera_host,
  camera_seed_oracle, webwhip_host, webthrow_host, vehiclepick_host, ground_host, handback_host, weblineend_host, webstrike_host, enemy_host: 11 of 11 pass.
- Looked at (own sheets, 4 / s): after_heli_60up_80ahead: the helicopter hangs high, drops, swings round him, is thrown into a fireball on the airfield,
  in the picture throughout; Trevor is a small figure in the middle (the worker's 6.6 .. 8 % of the height) from 1.75 to 5.75 s; the camera flies out
  from behind his back to the wide shot within about 0.25 s of the blend. after_car_50m: Trevor pulling the line, the car tumbling in, round him and away,
  readable. Not live-run by the lead (the worker's live runs, the sheets and the tests).
- Open for the user: Trevor's size in the helicopter's orbit (the worker's design question).

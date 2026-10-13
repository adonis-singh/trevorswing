# claude-fincam: the finisher camera clip, bar 5, three near misses (2026-10-13 night)

Worker claude-fincam (Claude Sonnet 5.5), worktree data/worktrees/claude-fincam, branch claude-fincam (on main d4237893b). Scratch data/scratch/claude-fincam.
Tags: [run] I ran it, [read] I read it. Round one: docs/log/claude-finbatch.md. Ours = `[ours]`.

## What was built
- Host, combat.csv column `fin_cam` (main.cpp, host.h, traversal.h `Traversal::finisherCameraRow`, ported.cpp): `<camera clip file name>/<clip time>/<lens deg>/<own|forced>` while the anim camera runs, `-` otherwise.
- HARNESS ONLY, labelled in code like force_variety: ctl `force_camera_clip <substring of the clip's file name | ->` (`msm2host::g_forcedCameraClip`; the pick takes the first of the move's clips whose
  path contains it, else MSM2's own best-facing pick) and `combat_check.py --camera-clip <name>`. Default off. [ours] (a test switch, not behaviour).
- finisher_bar.py: the take's camera clip per move (`moves <take>` prints it), bar 5 rewritten, bar 4 on each side's own clock, bar 6 scene filter, reference choice by camera clip; see below.

## Which camera clip a take move played [run: 12 takes, hooks cc_animstate + install]
The camera actor's clip state (hook cc_animstate 0x28cba80, finisher_feel.spec) shows the clip's start pose (second transform: quat at +0x24, vec3 at +0x34) bit for bit; the same numbers are in the clip's motion
section header (quat at +4, translation at +0x24: anim_camera.h). `camera_index()` reads the 948 camera clips of the install (0.9 s) and `take_camera_clip` matches exactly (error 0 in every recorded case). The identity pose
(0,0,0,1 / 0,0,0) is shared by 18 clips and is what other clip states show too, so it is dropped. finisher-feel-3 predates the hook: its clips are the take's own (section 12 of docs/re/finisher-feel.md) in KNOWN_CAMERA.
Camera clips by move (take moves, count): Kill_v6 cam1 x4, cam2 x2, cam3 x1; v13 cam01 x3, cam02 x2, cam03 x3; v14 webpull camera1 x3, camera2 x1; v11 camera2 x2, camera3, camera4; v20 camera4 x2, camera2; v15 camera03, camera05;
v16 camera2; v17 camera1, camera3; v26 camera3; v23 cam3; Heavy_v1 headslam cam1 x2, cam2 x3; Heavy_v2 webslam02 camera x1 [the name Kill_Heavy_v2 is a guess from the file name]; v25 camera1..4; v28 camera3; A2G cam1, cam3, cam4; Beast_v1 cam4 x2.
Also found: round one's variety label (wam_mkmove, the newest in 40 frames) is stale when a move comes by another route: five 5.7 s moves read Kill_v14 / v6 / v20 while the camera clip is Kill_Heavy_v1's `aggro_kill_hit_webface_headslam`.
`CAMERA_STEMS` names the variety from the clip when it is unique, so those moves are no longer references for v14 / v6 / v20.
Which clip MSM2 picks: the best dot of each clip's start facing against the follow camera's forward (HostAnimCamera::pick, ported in an earlier round); the host's own pick differs from a take's when the follow camera stood differently.

## Bar 5 (the finisher camera), as it stands
Same camera clip on both sides is required (else UNKNOWN with the two names; a take of a different clip is not a reference: `check` takes references with the host's clip first). Compared, time aligned in seconds since the move's first frame, over 0.45 s
(the blend in, 0.35 s) .. the host's camera end or the take's last mover update less 1.02 s (BlendToGameplayTime), in the hero's frame:
- position: the take's camera actor pose **before vf14's wall pull** (hook cc_vf13's post transform, `camraw`) against GTA's final rendered camera, p95 <= 0.5 m; frames where the take's own street pulled the camera in by more than 0.05 m are left out (counted in the line);
- direction: the angle between the two forwards in the hero's frame, p95 <= 15 deg;
- picture: hero and enemy (chest height) in the 16:9 view on the same frames: the host's share >= the take's own share - 10 points (the take's view: the mover's lens +0x294, horizontal radians, converted to the vertical fov the check uses).
**Why metres off before (round one's 6.5 m)**, measured [run]:
1. Different clips: the host drew cam1 where the take played cam3 (v23), other clips in v13 / v14.
2. The wall pull: MSM2's camera is pulled toward the hero by its street's walls (vf14, ray 0x99f7c0 / 0x2c00950). finb-9's Kill_v11 camera2 is 1.8 m from the unpulled pose for the first 1.5 s (vf13 post vs vf14 post), 0 after; the host's plaza has no such wall.
   MSM2 against MSM2 on one clip differs by the same: pairs of take moves of one clip show median 0.0 .. 1.7 m and p95 0.0 .. 3.3 m between each other (tt.py; e.g. launch_slam_cam03 finb-4#3 vs finb-10#17 1.7 / 2.3 m, popup_spinkick_camera2 finb-3#15 vs finb-9#2 0.63 / 2.2 m).
   So a position bar against the shown camera could not hold a host to anything; against the unpulled pose it does.
3. The clip pose chain itself needs no fix: with the same clip the host matches the unpulled pose within 0.12 .. 0.28 m p95 (table). Nothing under port/ was changed this round; the unported 0x99f7c0 offset / ray and 0x99f6f0 joint only matter beside a wall (and the host does cast its own ray in GTA's world).
**Tolerance from the accepted finishers** (same clip, host forced to the take's; p50 / p95 / max m, direction p95 deg, picture host / take):
| run | clip | frames | place | direction | picture |
|---|---|---|---|---|---|
| Kill_v11 fc-v11-c3 | camera3 (finb-2) | 137 | 0.10 / 0.20 / 0.28 | 8.6 | 82 / 87 % |
| Kill_v11 fc-v11-c3b | camera3 | 137 | 0.09 / 0.12 / 0.14 | 5.1 | 82 / 87 % |
| Kill_v11 fc-v11-c2 | camera2 (finb-9) | 89 | 0.11 / 0.17 / 0.20 | 1.4 | 93 / 100 % |
| Kill_v23 fc-v23-c3 | cam3 (feel-3) | 68 | 0.06 / 0.26 / 0.38 | 1.0 | 100 / 100 % |
| Kill_v23 fc-v23-c3b | cam3 | 68 | 0.06 / 0.26 / 0.39 | 1.0 | 100 / 100 % |
Worst accepted p95: 0.26 m (limit 0.5: 1.9x) and 8.6 deg (limit 15: 1.7x); the picture margin 10 points against a worst difference of 5. Others on the same bar: v13 cam01 0.15 m / 0.8 deg, v14 camera1 0.25 / 0.9 (picture 31 % host, 31 % take: MSM2's own camera
shows both on a third of the frames), v14 camera2 0.20 / 2.2, v16 camera2 0.27 / 6.6, v6 cam1 0.15 / 9.4, v6 cam2 0.18 / 4.8, v20 camera4 0.28 / 2.0. Fails: v6 cam3 (direction p95 33.7 deg: 22 .. 37 deg for 0.2 s at t = 1.75 .. 2.0 s,
the throw's end, position 0.48 m; v6 cam1 shows the same moment at 11 deg; not diagnosed: a clock or hero-yaw offset in the slow motion's tail), v15 camera03 (0.75 m), camera05 (13.8 deg).
Not UNKNOWN-free: v11 camera4 (finb-11: every frame pulled by the take's wall), v26 / v24 (no reference).

## Bar 4: a frame count is not a time (found on the way)
The takes run at 30 .. 60 frames a second (finb-2 at 31 fps), the host at 60; round one divided window starts and lengths by 60 on both sides. Now each side's windows are in seconds on its own clock (host rows' qpc, take frames' qpc).
Kill_v16's "late slow motion (+0.98 s host, +0.57 s take)" was this: the take's window starts at real +1.00 s. What was left was the camera clip: the host drew camera1 (event at 0.930 s, Duration 0.01) where the take played camera2 (0.951 s, TimeScale 0.3, Duration 0.05
game time, blends 0.25): the plateau at 0.3 lasts Duration / 0.3 real = 0.17 s on camera2 and 0.03 s on camera1 [read: clip_events.py; run: host plateau 0.04 s, take 0.16 s]. Forced to camera2 the host's window is (+0.98 s, 0.67 s) against the take's (+1.00, 0.81) before the fix of the units
and passes now with the same clip. No time scale code was changed.
Artifact seen again: the first session after a plugin reload has a window of 0.07 s at scale 0.5 at the move's start (fc-v11-c3); run one throwaway after every reload (fc-v11-c3b was clean).

## Bar 6: the street's props [ours]
SCENE_AUDIO (`^PHYS_Material_|OBJ_`) is left out of the take's posts: props and bodies landing on MSM2's street (Kill_v20's take has 39 of 71 such posts near the pair; GTA's world plays its own). Kill_v20 camera4 34 % -> 75 %. It applies to bars 3 and 6 for every move.

## Runs [run: GTA headless, one boot, 22 sessions fc-*, 25 s each, `data/gta/sessions/fc-*`]
`combat_check.py --sound --peds 1 --presses 1 --button Y,B --hold 0.15 --dist 1.8 --shot-gap 0.2 --tail 4 --variety <class> --camera-clip <the take's clip>`, hud 0 sent before each run, then `finisher_bar.py check --takes finb-1..11,finisher-feel-3`.
See the hand-back table (docs/log/claude-fincam.md "Table") for the final state.

## Kill_v17: measured, not fixed
Reference finb-1#14 (camera1): the take's enemy starts 2.86 m ahead and 0.74 m right of the hero and slides to 4.0 m ahead over 0.36 s (the clip's start offset); the host's ped stands at 1.9 m (the run's --dist 1.8) until the join at 0.29 s and
jumps to 4.0 m (2.10 m step: bar 7). Both then agree to the frame (place p50 0.12 m). Facing p95 150 .. 171 deg is the other part of bar 2: the host's ped faces the other way before / at the join. Open: a [ours] slide from the ped's place to the
join's place from the move's first frame (the join's place is the clip's start offset in the hero frame, 4.0 m ahead, known at the move start), or MSM2's own SyncedAnimConnectEvent blend of the guest's anchor (not read). Not started.

## Not done
- Kill_v15 (web zip start: hero step 0.54 m, sounds), Kill_v26, Kill_v24: no clean reference recorded (no MSM2 lock taken this round); v26's host run places the ped 4.8 m off the only reference (finb-7#12: gunfire in that take).
- Kill_v17's slide / facing (above).
- v6 camera3's direction blip; v20 camera2 (bars 2, 4, 6 against finb-7#19, whose take has bullets).
- `moves` names Kill_Heavy_v2 by a file-name guess.
- The plugin's unit tests were not run (nothing under port/ changed; the plugin builds from HEAD).

## Table (final script, 2026-10-13 23:40; P = PASS, U = UNKNOWN; host forced to the take's camera clip)
| finisher | session (clip) | bars 1..8 | side by side (data/scratch/claude-fincam/out/) |
|---|---|---|---|
| Kill_v6 | fc-v6-c1 (webwhip cam1; c2 also all PASS; c3 fails 5, 6) | P P P P P P P P | kill_v6_sbs.mp4, _sheet.jpg, _bars.txt |
| Kill_v13 | fc-v13-c01 (launch_slam cam01) | P P P P P P P P | kill_v13_* |
| Kill_v14 | fc-v14-c1 (webpull camera1; camera2 also all PASS) | P P P P P P P P | kill_v14_* |
| Kill_v16 | fc-v16-c2 (necktoss camera2) | P P P P P P P P | kill_v16_* |
| Kill_v20 | fc-v20-c4 (v20 camera4; camera2 fails 2, 4, 6) | P P P P P P P P | kill_v20_* |
| Kill_v11 (accepted) | fc-v11-c3b (camera3; c2 also all PASS) | P P P P P P P P | kill_v11_* |
| Kill_v23 (accepted) | fc-v23-c3b (cam3) | P P U P P U P P | none (feel-3 has no audio) |
| Kill_v17 | fc-v17-c1 / c3 | fails 2, 4, 7 | |
| Kill_v15 | fc-v15-c03 / c05 | fails 5, 7 / 4, 5, 6, 7 | |
| Kill_v26 | fc-v26-c3 | fails 2, 4, 6; 3, 5 U | |
Contact sheets looked at (12 frames, 0.45 s apart, MSM2's sound half): v13, v6 (plus 6.7 per second zoom of the whole throw), v14, v16, v20: both sides play the same move, the camera is the clip's in both, no radar in the host picture, no earlier body in front of the camera;
the hero is in the host picture through v6's flip (the zoom), v13's flight and landing; v20's host shows Trevor small at the top of the frame during the throw (MSM2's has the tree there). v11's sheet was made, not looked at (accepted finisher).

## Lead review (claude, 2026-10-13 night)

- Stacked on main d4237893b (5 commits, no conflict); the tree and the plugin build; [run] synced_guest_host, finisher_press_host, finisher_feel_host,
  finisher_camera_host, takedown_press_host, melee_manager_host, enemy_host, webstrike_host, stairs_host, hit_audio_host, combat_camera_host pass. The plugin's
  changes are the fin_cam column and the harness-only force_camera_clip; nothing under port/; no behaviour of play changes (the forced clip is off by default).
- Looked at the sheets of kill_v14 and kill_v20 (12 frames a side): with the take's camera clip forced, the two sides show the same shot frame for frame (v14: the
  low shot up at the hero in the air past the enemy's arm, the landing, the stand over the body). No radar, nothing lying in front of the camera. In v20's last
  three frames the host shows Trevor alone; where the ped's body is at the end was not checked.
- No lead mutant: the round changed the script and logging only; the check of the script is that both accepted finishers pass it and that round one's wrong
  variety labels and the frame-count slow-motion comparison were found by it.
- Held back from the user until claude-finsound's posts are in and the five are recorded again with them.

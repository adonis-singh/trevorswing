# gta-host log

GTA side: the in-game harness (gta/harness), the plugin's control channel and per-frame log (gta/plugin/src/main.cpp),
the demo scripts and the GTA reference recordings for the exit video.

## Handoff (Codex, 2026-10-03 11:17)

- Session provenance merged as 60662121 (branch 0d22c02f): session.json now retains built plugin commit + core SHA1.
- Reset claim closed: same-plugin `rt140 clean :: charge_jump :: rt140 after` in
  `data/gta/sessions/reset_compare-20261003-110203`, 6d733c32 / core 7de2c52a0967. Both checks + sbs_diff pass,
  420 states/classes equal, max position delta 6.3 cm; both nine-frame sheets inspected. See reset_result.json.
- gta5 released; tmux gta-host-reset/gta-host-exit/gta-host-exit-render finished. No game or render owned now.
- Exit diagnostic complete on pinned build-head 6d733c32, same clean take. 420 states/classes equal, max pivot
  7.2 cm. Main launcher rendered successfully; worktree launcher failed metadata relative_to(ROOT).
  Handed the one-line shared-data path fix to sidebyside; do not redo the engine frames.
- Anim-blend has the transient pose-gap/timing evidence below; native hero/ground movement integration and
  vehicles are other active claims. Full exit13 driving replay waits on those plus the open driving decision.
- Next useful work: after those interfaces land, rerun the existing exit pipeline against their shared head and
  regenerate the GTA reference if its player control changed. GTA remains the oracle, Peter/Miles the final player.

## 2026-10-01

- Second GTA instance gta5b (254cb758, user 22:05, docs/EFFICIENCY.md item 2). `GTA_INSTANCE=gta5b` (default gta5)
  selects everything through `gtalock.py`: game dir ~/Games/GTAVb, prefix ~/Games/prefixes/gta5b, tmux session,
  lock data/locks/gta5b (+ .want), control dir data/gta/gta5b/ctl, run state data/gta/gta5b/run. gta.sh reads them
  with `gtalock.py paths`; run-gta5.sh takes GTA_GAME/GTA_PREFIX. Both copies are btrfs reflinks
  (`cp -a --reflink=always`, 0.05 s, no extra space until written), so .asi installs and the RageOpenV pack
  (anim/pack.py uses gtalock.GAME) stay per instance. gtalock's prefix test is exact or "/"-suffixed, and tmux
  targets use "=name", since "gta5" is a prefix of "gta5b". build.sh takes data/locks/plugin_build (flock) and
  renames the DLLs into place.
  - First boot demo14-20261001-221442: free roam as Trevor in 132 s while engine-vehicle's gta5 ran. GPU memory
    20.5 -> 27.2 GB of 32.6 GB with both games, two MSM2s and the renders; RAM 29 GB available before the boot.
  - Read-only users of ~/Games/GTAV (dumps, volumes/run.sh, tse_game --gta) need no change; the copies are equal.
    gta-re/session.py and engine/tools/vehicle/session.py install their .asi into ~/Games/GTAV and so run on gta5
    only (they take the gta5 lock), which is consistent.
- Oracle recorder (85a061c0): `log <name>` writes <name>.csv (+ clock_h/m/s, weather_from/to/mix),
  <name>_bones.csv (all GET_ENTITY_BONE_COUNT bones: world position + rotation) and <name>_world.csv (vehicles and
  peds within 80 m). demo14: 282 bones x 2,266 frames, 0 ragged rows, 32 MB; world 119,344 rows (86,024 peds,
  33,320 vehicles).
- demo14 segments: street, air_zip and launch pass. Truck fails: the host entered in swing_release at
  swing_drop offset y = -3.3 + 0.2 x 12.18 = -0.86 and exited grounded on its first frame with an impulse on the
  truck at the start point (ctl_out 885833291-885833293).
  - truckprobe-20261001-222737 (parked flatbed, swing_drop 0 oy oz): from oz 4 the host exits grounded on its first
    frame at all 10 offsets oy -5..+3; from oz 6 at oy -3.3 and -0.8 it falls (state fall) and lands on the bed,
    ped local z 1.40. So demo13's "over the cab" diagnosis (3b22a2c3) was wrong: the host grounds 2.6 m above the
    bed. Handed to swing-host; demo_video drops from 6 m.
- TrevorSwingRE per instance: TrevorSwingRE.ini gets dir=<instance dir> (gtalock RE: data/gta-re for gta5,
  data/gta-re/gta5b for gta5b) holding hook.log and ctl/. gta-re/hook/Makefile install, gta-re/ctl.py and
  gta-re/session.py follow GTA_INSTANCE. Test: `GTA_INSTANCE=gta5b gta-re/session.py start --menu`, ctl.py ping and
  frame answered, hook.log in data/gta-re/gta5b, stop removed the .asi from ~/Games/GTAVb.
- tse_game writes <out>/bones.csv on rendered frames: b<i>_x/y/z world positions by skeleton index, the plugin's
  bones columns without rotations. peds.tsc's Trevor has 282 bones, as GET_ENTITY_BONE_COUNT in GTA. Check: street.pad
  1,204 frames every 120 -> 11 rows; standing frame vs demo14's first GTA frame, per-bone distance to bone 0 differs
  by median 0.004 m (a different bone order would not). The sbs_host compare (bone_pose_diff_m in the engine
  render json, copies of sbs_<name>_bones/_world.csv) is data/scratch/gta-host/sbs_bones.patch, for sidebyside to
  apply with its uncommitted sbs_host.py work.

## 10-02 01:22 demo18 on gta5 (main 83354663)

camera mode 2 (TCT2) is in main, so the full demo ran: demo_video all four segments :: fall_swing :: demo_host,
data/gta/sessions/demo18-20261002-012225. demo.mp4 41.6 s; states per segment in demo.json, street includes
wall_run, truck is fall -> gta on the flatbed (contact sheet shows him riding it). Capture gaps p50 16.8 ms,
p90 23.1, p99 38.0, max 116 ms.

fall_swing: legion_drop/high/short, roof_jump swing; gta_drop and trav_drop land. heli_bail: swing_release from
98 m, Fall at vz -55..-57; frame 15211 height 0.288 with 0.95 m per frame, no landing, 15212 below the street
(height column = z, the ray misses). Falls at vz -100 to z -211, GTA's below-world rescue puts him at z 26.4
(frame 16455), host stays in Fall with vz -100 and never exits. terminal then starts with the host still active:
its 300 m tp is overridden by coords mode, wait_below returns at once, RT gives fall -> airdive -> fall and the
assert fails. Root cause is the missing swept landing (swing-host's area).

## 10-02 01:38-02:20 demo20, demo_host, clips.tsc

- demo20-20261002-013850 (main 012291b0, HostMover from bc84ea75): demo_video 4/4; fall_swing all 6 swing,
  heli_bail lands (gta), terminal fall swing wall_run jump fall gta. perch-issue: MSM2's mover probes from
  min(target + 1 m, box centre), never from the old position; Peter lands at 1.3-2.4 m per frame.
- demo_host's air step was timed for a ped that moved less than commanded. With the real velocity: host20 wall-ran
  into a 41 m roof (GTA cam faced 140 after the tp; stick is camera-relative), host21 (cam behind) ended in glide
  for 20 s (Y in the air is now the wingsuit glide), host22 landed before the swing jump (30 m of altitude leaves
  no room for release + reswing). a34277e7: the air step uses demo_video's air_zip inputs (gamecam 0 0, RT 3 s, A
  with RT, two A taps); release is checked on the ground step. host23 passes it: fall swing swing_jump zip
  swing_jump fall gta.
- host23's Swing_Time clip phase check failed on 245/248 frames: the graph blends up to 3 clips and times them
  itself (371a60fe). Removed (a24f4a43); clip presence checks stay.
- data/engine/cache/clips.tsc re-imported 01:55 (data/engine/bin/tsimport --clips, move_m@generic,
  move_p_m_two, move_p_m_two_idles@generic and the 10 data/anim/ycd/trevorswing@*.ycd): 88.4 MB. The 19:39 one
  lacked 371a60fe's classes; tse_game aborted on trevorswing@class/webzip_jump_autolaunch.

## 10-02 02:25-03:00 host24-26

- host24 (a94abdba): fatal 'air: not hosted: air dodge button' at frame 4284 (Fall after airdive, RT, no button),
  then fault; the TransitionJump port reaches it (lead claimed AirDodge). The same run's ground step swung west
  into a hole in GTA's collision at 134.48,-851.26: with the mod off GTA's own ped falls through (rayhole2, z -55
  after 4 s) and a plain ray from 40 to -150 hits nothing. Not the host.
- demo_host aims every swing with gamecam 0 0 (the stick is camera-relative). Offline tse_game host_ground.pad from
  170,-835: headings 160/180 never attach, 200 attaches late (host25 in GTA did not), 120/140/220 attach at frame 47.
  Ground step and side view face 220, air step 200.
- host26-20261002-025809: demo_host passes end to end (ground, air with three zips, clips, traffic rays).

## 10-02 03:10-03:55 feelcheck, demo21

- User rule 01:55: every render/session RESULT shows a contact sheet the poster looked at; demo_video and sbs_host
  fail a session on: anim_playing (frame + 1) < 90% of traversal frames, a root-bone yaw step > 60 deg, a fall line
  starting outside a fall or playing on the ground. gta/harness/feelcheck.py holds the checks (from sbs_host's
  gta_checks) and the 3x3 contact sheet; demo_video runs them per segment from demo.csv / demo_bones.csv, writes
  demo_sheet.png and exits 1 on a fail.
- Re-render of demo20 with it: all four segments fail (anim 0/692, 0/579, 0/247, 0/34; root yaw steps ~180 deg);
  the sheet shows the bind pose in every traversal frame. demo18 is the same: my 01:30 "looks right" was wrong.
- demo21-20261002-034536 (main 2aac05fc, after the T-pose fix): street ran, air_zip died at frame 4943 on
  'air: not hosted: air dodge button' (Fall's driver asks the dodge button every frame after a dive or jump,
  air.cpp ButtonPressed stub; lead 02:37). demo22 waits for the stub to leave main.

## 10-02 04:37-05:05 demo22, demo23

- demo22-20261002-043724 (e4ca5a96): no air-dodge fatal (32d8589d). Truck: Fall seeded at the flatbed's velocity
  (-11.43, 3.80) turns to (+6.5, -2.2) the next frame and he lands 21 m behind; perch-issue: the truck's
  displacement / previous dt subtracted once at Fall entry, the air path's PlatformUpdate (zip-port).
  feelcheck: air_zip pass; street and launch fail on the clip switch, which started at phase 0 (anim_gta.cpp
  playBlend slot 3 = 0.0; fixed in 968f23dd) and on the air_toland stand-in in point_launch (removed, 968f23dd).
- feelcheck's root check is the bone's true per-frame rotation (Rz Rx Ry from GET_ENTITY_BONE_ROTATION): rz alone
  flips 180 near rx +-90 while the bone barely turns.
- demo23-20261002-045759 (3711a741; street, air_zip, launch, no truck): real poses on the sheet. anim 773/793,
  550/568, 248/257; root fails in all three: mid-clip flips with one clip at weight 1 and the ped's rotation steady
  (web_swing_sling_high_2h 177.8 at 5212 and stays, web_swing_release_high_x0 91 at 3774), hard cuts at 4839 (zip ->
  webzip_jump_airpose_lh, 80) and 5300 (handspring entry, 112). Camera inside a bush at demo.mp4 8.4 s.

## 10-02 05:24 demo23 root flips are kick cross-fades (clipflip-20261002-051554)
- GTA alone (TASK_PLAY_ANIM, anim_hold at 0.0025 phase steps, heading 200): web_swing_sling_high_2h 0.15-0.26 turns at most
  5.4 deg per step, web_swing_release_high_x0 0-0.06 at most 8.5. The clip data and GTA's decoding do not flip.
- demo23 rigid fit of the whole skeleton (bone positions, residual 5 cm): 5212->5213 173.9 deg, 3774->3775 86.1, so the
  pose really turns. Both frames sit inside the 0.25 s blend-in from a swing kick: 5206 kick_lh_spin_x50_l25 ->
  sling_high_2h, 3769 kick_rh_side_x50_l100 -> release_high_x0 (pose matches the pure clip only ~7 frames in).
- Outgoing kick root vs incoming clip root at the same ped heading: 165-178 deg (5205 vs sling 0.15-0.25),
  157-175 (3768 vs release 0-0.04). The shortest-arc blend switches sides when the difference crosses 180: one ~175 jump.
- Ped heading stays 200 through both kicks (host.cpp sets heading from o.forward only), so a kick's spin stays in the
  root and the next clip starts ~180 deg off. Probe: data/scratch/gta-host/clip_flip.py.

## 10-02 06:25 engine vs GTA, rt140 (row 156)
- Today's tse_game on sbs-20261002-045202: equal to frame 92, split after the jump at 93 (engine 1 m, back on the roof at 140).
  Causes, all in the pipeline: no takeoff seed (the GTA side runs swing_enter_jump 93), 1/60 steps instead of the pad's
  MSM2 dt, the ped stepped from (o.pos - obs.pos)/dt instead of Host's o.pos/o.vel, and the stand-in camera along the ped
  heading (67.5) where GTA's was at 83.7 (16 deg turns the camera-relative air stick).
- d25f7029: --enter-jump ROW HEX, --camera RX RZ (GTA's camera on the frame before the hand-over), pad dt, Host placement.
  pivot_diff_m 0 to 120, 0.04 at 150, 1.09 at 210, 3.4 at 300, 1.66 at 390; camera_eye_diff 0.22-2.7 m after the hand-over.

## 10-02 07:00 demo24 truck (zip-port's rider motion, main cfa6fba6)
- demo_video truck only. swing_drop onto flatbed 220698 (~19 m/s, 6 m above, -3.0 + 0.33 v ahead of the bed middle).
  Frame 3192, the first host step: vx/vy/vz NaN; drift NaN from 3193; the ped stays at 174.71,-813.12 sinking 37.25 -> 36.3
  over 800 frames in state fall; the scripted camera goes black. until_grounded asserts. Handed to zip-port.

## 10-02 08:20 two sessions of one owner on gta5 (collq + demo25)
- session.py kept a lock it found held by its own owner, so collq (worktree) ran while my demo25 waiter (main)
  held gta5. demo25 released the lock at its end, engine-ambient took it, collq's commands went to engine-ambient's
  game (main's DLL: "unknown command hostcapsule", prefix temp copy 18,200,228 bytes = main's build) and collq's
  gta.sh stop killed its gamescope. demo25 itself timed out at the story menu.
- Fix b5ecf21e: session.py exits 3 when the owner already holds the lock and the instance's game is running.

## 10-02 08:30 collq: GtaWorld collision in GTA = tse_game (merged bd9b5b79)
- collq-20261002-081957: 120 queries (data/scratch/gta-host/collq/queries.txt, seed 7, Legion x 150-240, y -960..-800),
  hostcapsule r 0.35 axis 1.2 m + hostoverlap r 0.5-3: 120/120 replies byte-identical to the offline tool on
  EngineWorld (14 capsule hits, 19 non-empty overlaps). Boot 93.6 s, 120 queries 2.6 s.
- CollisionWorld::overlap lists a shared triangle corner once per triangle (query 2: 3 of 8 contacts identical).

## 10-02 08:33 demo25 truck (main with ddee1c04, the seeded-entry dt fix)
- demo25-20261002-082217: no NaN now. swing_drop at 3928 (177.44,-814.07,37.25, vel -11.50,3.66,-0.14 = truck's).
  3929 vel 1.35,-0.24; 3930-3949 7.6,-2.4 (reversed: ~19 m/s backward relative to the truck). fall_land from 3937
  at 5.6 m above the road. 3950 vel flips again to -3.44,1.11. GTA lands on the road at 3968, relpos local
  0.16,-17.63,-0.06: "not on the truck". anim_playing 1 from the frame after each clip start.

## 10-02 09:05 demo23's two hard cuts vs MSM2 (no host edits)
- Visible change measured as the best rigid fit (Kabsch) of the 39 mapped body joints, frame to frame. GTA demo23:
  4840 58 deg (root bone 80), 5301 99 + 5302 48 deg (root 112, 56). The retargeted clips give the same change at
  those phases in Peter's source poses (web_zip_fwd@0.098 -> webzip_jump_airpose_lh@0.42: src 68 / tgt 60;
  handplant_toperch@0.06 -> handspring@0: src 153 / tgt 141), so the bake is faithful; the clip pairs are the issue.
- MSM2 actor (hero_update xform, testset web_zip): pitch 0, < 1 deg/frame at WebZip -> SwingJump, so no actor turn hides it.
- Cut 1, MSM2 testset web_zip 5105/5141 (anim_request + anim_blendin, data/scratch/gta-host/cuts/requests.py):
  the zip's clips are graph requests (0x3714320), and JumpOnEnter 0x12db620 requests WebZip_Jump_AirPose[_LH] with
  blend 1 -> 0.050 s blend-in. Host: Move::Zip plays web_zip_fwd as a one-shot outside the graph (anim.cpp
  entryClip, the last stand-in clip), so airEnter finds no layer-0 instance and requests with 0 -> cut.
- Cut 2, MSM2 testset point_launch: Handspring (6836) follows HandPlant (0x139d2b0, 7-frame clip; HandPlant end ->
  Handspring@0 25 deg) and is a 0 s cut there too. HandPlant_ToPerch (0x139d570) is followed by the perch
  (5879, 6468). demo23 (3711a741) took HandPlant_ToPerch and then launch_jump handspring: 150 deg.

## 10-02 09:35 gtaControls: walk + drive from one pad (row 156 input)
- gta_controls.h (patch to swing-host, data/scratch/gta-host/patches/gta_controls.patch): pad row -> GTA control values;
  foot 30/31/1/2/24/25/23, vehicle 59/60/1/2/71/72/76/75. Plugin injects them; tse_game is to fill CControl from it.
- 09:08 every gta.sh start failed after 48d52328 (systemd-run execs /usr/bin/gamescope, gta.sh matched ^gamescope):
  fixed f3838704. My orphaned game stopped by its PID, lock released.
- drive-20261002-091037 (pad drive.pad; sheet data/scratch/gta-host/drive/sheet.png: Trevor walks to the parked
  tailgater, opens the door, gets in; the car turns right and stops): Y entered; RT phase did not move the car,
  RT+steer moved it 4.5 m / 61 deg; Y did not exit, so the walk did not run.
- probe-20261002-091934 (held `pad` states, read back every 0.25 s): the engine is off until RT; RT 1.0 -> 2.5, 7.4,
  11.6, 16.2, 19.3 m/s at 1-4 s (c71 = 1). RT+right turns (c59 = 1) into an obstacle. Y held 1.5 s / tapped: c75 = 1,
  still in the vehicle. probe2-20261002-092639: SET_CONTROL_VALUE_NEXT_FRAME 75 or 23, group 0 or 2, 3 or 20 frames,
  after SET_PED_INTO_VEHICLE: no exit in 4 s. Asked gta-re which check starts the player's exit.

## 10-02 09:52 exit pass 1 (exit1-20261002-093433)
- Pad data/scratch/gta-host/exit/exit1.pad from the demo street start (170,-835,30.5 h146): 60 still, 90 walk,
  jump, 3 RT swings, release, fall, land at pad frame ~711 (29.7,-766.0,44.1), then 400 frames of half stick.
- Landing: GTA ragdoll flat (in_air 1 until pad frame ~811, ragdoll column 0), get-up, ~1 m of walk at 0.9 m/s,
  then stopped at 30.23,-766.12 h59.7 to the end with ly 0.5 injected. The first walk at full stick worked.
- feelcheck on all frames: anim_playing 541/557, root step max 24.2 (3532), no fall line issues: pass.
- Pass 2 (exit2.pad) tests still / half / full stick after the get-up, then Y into a tailgater at
  21.7,-761.2 h150 (driver door toward the walk line), RT, RT + steer, LT.

## 10-02 10:05 demo26 truck, exit2 fall-through
- demo26-20261002-094357 (head 28c08f27+): truck landing local -0.04,0.32,1.44, rides 400 frames. feelcheck failed
  only on 3070-3071 (74 + 104 deg): swing_drop teleports from the streaming spot and the root bone lags one frame.
  From 3072: anim 27/29, step 3.4: pass. demo_video marks the truck segment 3 frames after the drop (7f9d744a).
- exit2-20261002-094805: the boot camera was at ~240 deg, so the same pad went the other way (exit1: 61.8).
  exit_gta.py now arms padscript_camera 0 61.8. Fall at 208.4,-855.1 at -30 m/s passed the ground (29.45) between
  3412 and 3414 and never landed; EngineWorld ray there hits 29.452 (data/scratch/gta-host/fallthru/ray.cpp).

## 10-02 11:00 exit3-6, jump1, GtaWorld map rays
- Pinned camera (padscript_camera 0 61.8 -11.6): exit3 and exit5 land within 1 m (50.5,-755.7 / 49.6,-755.4).
  Half stick does not start GTA's walk (stick 16000 gives MBR 0, docs/re-gta/locomotion.md); full stick walks
  1.85 m/s. Landings from ~30 m/s: Trevor lies flat ~1.5 s, then gets up (sheets exit3/exit5).
- exit5: Y jacked a traffic car stopped beside him; its driver pulled him out. exit6 parks a tailgater at
  45.9,-753.1 h150 from the start.
- Ground-jump speed (exit4 5b6597d6, exit6 c72413ee): the jump's first frame has 150 m/s along the facing, the
  velocity then turns at that speed; exit5 and jump1-20261002-103636 (standing and walking A) are normal.
  Handed to swing-host / perch-issue. exit6 then swung to z -24 under the street. Sheets exit/exit4_sheet.jpg,
  exit/exit6_sheet.jpg.
- GtaWorld ray/sweep map part now tse::hostRay (EngineWorld::ray's function), GTA shape test vehicles only
  (fefe7ada); exit2's fall-through came from GTA's map shape test.

## 10-02 12:15 demo28, demo29
- demo28-20261002-115307 (d0669d4c): street PASS 486/501 root 50.1; air_zip PASS 517/529 root 38.9 with the start
  heading 210 (3cd57294; at 200 the line to the anchor passes oak branches, swing-host). Launch: perch A without stick
  is perch_jump straight up and lands back on the beam; root 83.5 at swing->point_launch (frame 4722).
- demo29-20261002-115940 (45559e0f, launch truck): A + stick forward from the perch is ledgeperch_leap_toair onto the
  plaza (c09e57c2); launch PASS 547/558 root 34.4, truck PASS 27/29.
- Plugin qpc_us is CLOCK_MONOTONIC_RAW + the wav offset; video frames map through render()'s conversion, not by
  qpc_us against mono_ns directly (a direct match is ~130 frames off).

## 10-02 13:00 demo30, exit8-11
- demo30-20261002-120701 (cefdcfa, all 4): air_zip, launch pass; street fails on crawl_towallrun_r (heading 71 -> 160
  in one frame at 3895; perch-issue's HostWallCrawl MovePose per swing-port); truck on the fall's velocity alternating
  6.5 / -0.3 m/s after swing_drop, heading 72 <-> 255 (swing-host).
- exit8 (845f2780): 150 m/s ground jump again. exit9/exit10 (0c29a885, vf14 record clear): jump normal, landing
  -3.0,-775.4 / -3.5,-775.2. exit10's sidewalk car was against the planter wall; Y did nothing.
- exit_gta.py now parks the car on the road node nearest x y z (exit11: 0.25,-765.75 h248.7).
- exit11 (b1d51d72) walked 1.9 m/s before A: stand_jump sank to height 0.09 without landing, swing in the road,
  5 swing/release cycles, a 150 m/s release at 3848, then under the street through an engine collision hole
  (x 105-140, y -845..-825: no hit z 60..-60). 4034: fall started 0.6 m above ground and passed it on a 67 ms frame;
  the engine capsule cast there hits at t = 0 also when started inside (fallthru/cap.cpp).

## 14:45 land4, landing check

- feelcheck landing check (user rule b) merged 647f758f: for 2 s after a hand-back no GTA falling/ragdoll flag and root bone z axis . up >= 0.5; a window that ends sooner fails. demo30 flags 4120, 5004, 5677; land2 launch passes.
- land4-20261002-143108 (main 075ff7fb): street/air_zip/launch hand-backs at 4571, 5278, 6077, root up 0.84-1.0, flags 0, Trevor stands. Landing z = engine ground + 1 (inst 230 z 30.498, inst 634 z 28.23, fallthru/ray), so the fall-through tops were not on these paths. Street root step 91.8 at 4028 (wall_run -> jumpoff).

## 15:20 camera check, exit12-13

- feelcheck camera check (45f5dbb8, 9008f50a): offset-from-ped and view rates per frame within MSM2's per-state max (camlimits.py -> data/gta/cam_limits.json, 62 states, testset.1002-1015; family prefixes for wall_run/wall_crawl/point_launch/air_trick); state-change and hand-back frames within the larger of both states (GTA after a hand-back = HeroStateJumpLand*). Per-pair MSM2 limits were tried and dropped: 1-11 frames per pair, view often exactly 0. MSM2's maxima include real one-frame collision pull-ins (swing_dive 1649, 3 m). Ped row n pairs with cam row n+1 (rendered camera, camera-port 15:03). land4 after that: launch beam_idle 8/7 deg/s is the launch shake (MSM2 reference has none; asked camera-port for unshaken hcam_* columns), street 4549 a 66 ms hitch.
- exit12 (1b8b1e43): the arc now lands at -147,-791, 150 m past the old car. exit_gta.py parks the car at the given x y z with the nearest road node's heading. exit13: tailgater at -153.4,-791.0 h340; Y at 3987 enters, drives to -140,-784.

## 16:05 hcam, host_dt, demo31-32, truck hang

- feelcheck camera (1b4b3c73): host rows use hcam_* (camera-port 7260abba, the follow camera without shake or row lag), GTA rows the rendered cam of row n+1; host rows' rates per host_dt (new CSV column, Host::last().dt = MSM2's frame clock; GTA's dt runs 7-10 ms after a 64 ms hitch while the host steps the 6-frame mean).
- demo31 (dd70f924): street, launch pass; truck hung GTA. truck1 reproduced it: core stack core_tick > Host::tick > Ported::step > airMotion > mover::FacingTurn .cold, port/mover/standard.cpp:641 std::abort (riding without flags2 0x200). Lead took it.
- demo32 (a2726c64): launch passes; street wall_crawl 3623 ped z -2.42 m in one frame (ry -90, same x,y); air_zip root 82.7 at 4727 on webzip_jump_airpose's first frame.

## 16:50 truck fix, warm-up, demo33, per-frame camera check

- truck2 (lead a9e4a4c5, FacingTurn riding branch): lands 0.06 m off the bed middle, rides, all checks pass.
- demo_video runs each segment once unmarked first (8700191c): demo33 air_zip frames > 30 ms 86 -> 3. demo33-20261002-162342: all 4 segments pass every check.
- Camera check per frame, as the user's rule says (a4257293): MSM2 runs ~38 fps, GTA 60, so per-second rates scored a one-frame collision pull-in 1.6x higher (demo33 6847: 3.9 -> 1.3 m, 153 m/s vs 95). MSM2's state changes include its own camera snaps (into JumpLand 2.5 m off a wingsuit, into WallRunMove 4.5 m), so per-state and per-pair maxima cannot see demo30's 1.3-2.0 m hand-back cuts. Hand-over/back: cut_excess = |camera position second difference| - |hero's| over three frames, on the change frame and the next, <= MSM2's p99 of it in the states either side (Fall 0.96, JumpLand 0.69, Swing 0.23). demo30's four hand-backs 1.29-2.04 fail; demo33, truck2 pass.
- camlimits.py takes the test set dir (pinned); data/gta/cam_limits.json is 1002-1015; the 1002-1507 run is unit gta-host-camlimits.

## 10-02 17:30 rt140_perch row 222 drift (lead's item 4)
- Plugin CSV: interior, room (deda31cd); collided, hit_material, hit_nx/ny/nz (6d1b3d92, merging).
- perch2-20261002-170843 (head 6fa39be8): the path changed; closest to the spike point 6.25 m, no drift spike, root step max 33 deg; entity interior 0 on every row.
- driftprobe-20261002-171331: at (87.76,-746.14,57.41) LOS probes with flags -1 on a 0.5 m grid (+-2 m, down and both sides) hit nothing, host World overlap r 2 empty; screenshots data/scratch/gta-host/probe/spot{0,1}.png: open air beside the FIB facade. GET_INTERIOR_AT_COORDS = 112386.
- pathint-20261002-171701: GET_INTERIOR_AT_COORDS on every row 150-300 of 164322 and perch2 is 112386 throughout (perch2 leaves it at 242): no box crossing at the spike row.
- Not a hitch: dt 0.017 at the spike in all three runs. Normal hosted rows: drift = v(s-1) * dt(s) to 1 mm (p50 residual 2.6 mm over 19.5k rows).
- Residual > 0.3 m elsewhere is mostly contact (wall crawl, landings, height < 3.5 m). Free-air ones: rt140_perch 222 (h 12.9, +1.23 z) and demo32 3732 (h 10, +0.61 z); in both GTA reports in_air 0 while 10+ m up, and demo32 3732 is the frame in_air flips 1 -> 0. Suspect a ped-only (mover) bound that LOS probes miss; the collided/material columns will say on the next spike.

## 10-02 17:45 demo34
- demo34-20261002-172344 (main b85e5a3d, perch-issue's crawl fix): all 4 segments pass every feelcheck check (street root 48.7, air_zip 44.7, launch 39.6, camera 0 over). Sheet looked: street swing and wall run, air_zip zips and crouch landing in the alley, launch to a perch, truck ride.
- Street fix in GTA: the warm-up pass crawled and turned to a wall run at 3922 with z 46.07, 46.01, 45.95, 46.01 (no drop). The marked street pass has no crawl (swing, wall run 77, jump, swing, release).
- Warm-up street (not shown): after the crawl, ~20 bounces of wall_run 1 frame / jump ~12 frames, then one-frame hand-backs and ground jumps: A held against the wall.
- air_zip hand-back at 6828 at vz -52.5: Trevor stands upright ~0.2 s, then drops into land_tocrouch (data/scratch/gta-host/d34/landing_seq.png, every 3rd video frame 1452-1523).

## 10-02 17:50 land clip cut-in, demo35
- The upright ~0.2 s after a grounded hand-back: CLEAR_PED_TASKS_IMMEDIATELY (cc52a434) puts the ped in GTA's idle pose and land_tocrouch blended in from it over 0.25 s. The clip is at the impact on frame 0 (pelvis 0.83 m over the ground) and crouched by frame 2 (30 fps). 17b4bcae cuts it in (blend 0; swing-host's file, OK'd 17:38).
- demo35-20261002-173846 (69ffd3a0, air_zip only): lands from the fall straight into the crouch (data/scratch/gta-host/d34/land35.png; land34.png is demo34 on the old build). Fails root step 65.5 at zip -> swing_jump 4513 (webzip_jump_airpose, the zip pose snap). The marked pass never swung: RT held from 4199 through 78 frames of fall from 30 m, hand-back on the plaza at 4277; the warm-up pass on the same build swung 14 frames after RT, demo34 24.
- data/scratch/gta-host/frames_at.py: plugin rows -> demo.mkv frames (as demo_video.render maps marks), tiled.

## 10-02 18:50 demo36, pad after landing, swing body facing
- demo_video: a segment ends LANDING_S + 0.2 s after its landing; pad() sends nothing once the segment is back in GTA after a hosted state (demo34 street stood 5 s on the remaining RT script; demo36's A taps after the air_zip landing became ground jumps), until_grounded sends pad off then (52b47211). Truck segment removed (lead 17:50).
- demo36-20261002-181254 (d172f6ea) fails: air_zip and launch have no swing (fall + RT; swing-host's claim), street root 114 at 4451 (jump -> wall_run 1 frame -> wallrun_jumpoff_horz, no A).
- zip-port's air_zip 109: the CSV position is the host placement (logTick after the set); in the zip the host's step falls short of its own vz * host_dt by 2-16 mm per frame.
- feelcheck swing_body_backward (user 18:31): chest facing (neck - pelvis) x (right hip + shoulder - left) vs horizontal velocity on swing frames, > 90 deg fails; skipped under 2 m/s or with the chest > 60 deg from horizontal (air_todive at the swing start, demo34 7936: 3 frames at 164). Bone indices from anim/retarget's player_two names, checked on demo34 6950. demo34 street 75 frames (4651-4725, max 179), demo36 street 54, demo33 none.
- H1: NVRM NO_MEMORY bursts ~30-40 s after GTA boots (16:24, 17:24) on both GPUs (GPU1 36 lines in 24 h), from system_mem.c; no Vulkan errors in the sessions, which pass. data/scratch/gta-host/h1/watch.sh logs /dev/nvidia1 holders (unit gta-host-h1, 90 min); none since 18:08.

## 10-02 18:55 H1 closed
- Boot-only session h1boot-20261002-184344 with MESA_VK_DEVICE_SELECT=10de:2b85, FORCE_DEFAULT_DEVICE=1 and
  PROTON_USE_XALIA=0: xalia did not start, but explorer.exe and GTA still opened /dev/nvidia1, and 8 NVRM NO_MEMORY
  lines came at 18:44:04. MSM2's boot at 18:46:48 gave 8 more. The burst comes with every Wine game boot. Reverted the
  env, EFFICIENCY H1 marked closed. Monitor unit gta-host-h1 stopped.
- demo37 queued: waits for TSAG0003 peter.tsag (anim-blend regen after swing-host's 0xC9305508 events).

## 10-02 19:45 demo37/38, GTA host leads tse_game (launch-port 18:50 (2))
- demo37 (84a46de0): gamescope's PipeWire stream froze 8 s in (after "pipewire: out of buffers"); the mkv alternates
  two stale buffers for 83 s while the game ran on (final.png fine). Checks on the log alone are meaningless there.
- demo38 (73652f8e): street PASS, launch PASS, air_zip FAIL root_step 67.1 at 6380 (zip air_sling cut to
  webzip_jump_airpose, anim_time -1 on the cut frame: anim-blend's zip snap). Video fine.
- sbs-175741 peter_swing_launch: GTA leads tse_game from the first swing row (0.05 m/s at 122, 1.5 m at 180).
  Ruled out with tse_game runs from GTA's start (data/scratch/gta-host/lead): FloorPoint off (identical), mover
  contact (0 on all swing frames), camera (0.00 deg to 144, then follows the hero), dt/stick/RT (equal per row),
  InitAnim RNG (changes the class only), 1 cm start shift (4 cm at 200).
- Plugin answers (data/gta/ctl/sbs_peter_swing_launch_answers.bin) vs tse_game --answers: the tracker differs
  before the take. Single-take session sbslaunch-20261002-191804: at row -41 (standing, GTA control) +0x76f is
  0x30 (air + exertion), exertion time +0x400 24.9 s, +0x730 55 (tse 35), +0x334 8.5 (tse 0). tse_game with GTA's
  0x780-byte tracker copied in at frame 93 follows GTA to 1.6 cm through 212 (fresh tracker: 1.7 m).
- Cause: macro() fell through to 0x20 (Jump/Fall) on ground() frames. The tracker's air mask 0x10001020 and its
  sticky exertion mask 0x10183024 both take 0x20, so a standing ped stayed in exertion. MSM2's Run/Idle macro is 0
  (dropoff-hunter.md, dev/dropoff-1). Fix: macro() is 0 on ground() frames.
- The macro fix alone (9a0ad29c) was not enough: sbslaunch2-20261002-193455 still had +0x76f 0x30 on the standing
  ped and the same 1.7 m lead. The tracker frame host's StateFlag(8) (landing) is true for a Jump/Fall move_ that is
  grounded(), and on ground() frames move_ still holds Fall. StateFlag and FallLocal now answer false on ground()
  frames. tse_game without the takeoff seed (ground() from row 0): 9a0ad29c +0x76f 0x30 from row 1, exertion 2.1 s by
  row 90; the fix 0x0 and 0.
- Both fixes removed the exertion latch (sbslaunch3-20261002-194345: +0x76f 0x0 standing) but the 1.7 m lead stayed.
  What is left at the take start is momentum: +0x334 (fall) 8.5 = cap, +0x338 1.0, stage 3, +0x730 55. The tuning
  snapshot has +0x76e 0x10 (hold) with momentum 0; with hold set, update.cpp keeps fall = max(+0x334, fall), and
  only a swing entering mode 3 clears the bit. trkprobe-20261002-195456: already 8.5/1.0/0x10 on the first logged
  frame after boot, all velocities 0; neither sbs-style `tp` changes it. So a fast downward GTA velocity during boot
  (switch or streaming teleport) pins it for the session; tse_game never sees one.
- Teleports reached the tracker as motion. trkprobe2-20261002-202313 (core reloaded: 0/0): on the frame after a
  `tp` the mover speed is distance/dt (~1e5 m/s) because the ped stays grounded and ground() never restarts; a
  short tp set +0x338 1.0, a downward one +0x334 8.5 (held by the snapshot's +0x76e 0x10). Fixes: `tp` calls
  Host::teleported() (729e0bf9), and no ground frames while IS_PLAYER_SWITCH_IN_PROGRESS (0d3f67bf): sbslaunch5 had
  tp and ped-swap hooks and still 8.5, the boot's sky-cam switch moves the peds. A distance threshold (2803660f) was
  replaced at the lead's request (explicit paths only).
- sbslaunch7-20261002-214004: hand-over tracker fresh; tse_game from the same start within 1-5 cm to 228, same states.
- feelcheck swing facing: MSM2's test set has no chest poses; the chest's turn from the actor is the clip's (equal on
  both sides), so the host's entity facing vs velocity is held to MSM2's actor's per swing class and Swing_Time tenth
  (anim_swing_update xform row 2, msm2limits.py). sbs-202927 rt140 (94 rows over the old 90 deg) and launch pass.
- Frozen capture: share of frames equal to one of the 6 before (160x90 grey, < 1 of 255), -fps_mode passthrough
  (without it ffmpeg duplicates frames to a constant rate and every video looks frozen). demo37 1.0, demo38 0.08-0.40.

## 10-02 23:15 Driving on Peter (GOAL 20:25 open decision), what MSM2 has

data/msm2/asset_list.txt, characters\*\animations\vehicle\*.animclip:
- Peter (hero_spiderman) 1,318 vehicle clips: none seated or driving. They are vehicle combat and riding on the
  outside: car/sedan/suv/apc/boxtruck/boat/jetski/heli takedowns, landing on a car (vehicle_land_front_suv),
  idles and moves between roof slots (vehicle_car_idle_*, vehicle_car_front/rear/left, truck_rear_*), knocked
  off, car ski stop, web the car to a building (vehicle_stopcar_webbuidling).
- Seated and door clips exist only for NPCs: enm_thug_street 176 (carthugsarrive_* door enter/exit car front and
  back, vehicle_car_driver_idle/pistolfire_thug, vehicle_car_driver_idle_civ_male, boxtruck_front_passenger_exit).
  No steering loop (21 asset names contain "steer", none a driver clip), no bikes, no aircraft.
Options posted on the board 23:15.

## 10-02 23:55 Exit side-by-side on the accepted fall_rt140 take (row 166, diagnostic)

GTA sbs-20261002-215521 (user ACCEPTED 22:46) vs tse_game fadfea89 (head 23:13) on the same pad and logged start:
`sbs_host.py engine` then `render --left engine` -> sbs_peter_fall_rt140_engine.mp4, _engine_render.json, _sheet.png.
- States and frames identical: jump 93, fall 114, swing 141, swing_release 310, fall 372; speeds equal; checks pass.
- Pivot difference 0 to 120, then grows 1 cm per ~30 frames to 0.12 m at 390. Entity heading within 0.1 deg (300-345).
- Camera eye: 7.0 m at 0-30 (the engine's on-foot camera is the stand-in), 0.12-0.72 m in traversal.
- Bone pose (relative to bone 0): the json's max is IK_L_Foot / IK_R_Foot (GTA's leg IK targets, 1.2-1.8 m), not
  the pose. Median bone: 0.27 m at 0 (feet: engine's on-foot stand-in vs GTA's idle), 0.033 at 100-150, 5-14 mm at
  200-300, then the release: same class 0xD2D6F17C and clip web_swing_release_high both sides, the host at x100
  weight 1 (X 1.00); p90 0.15 m at 310 -> 1.46 m at 325 -> 0.08 m at 349. Body up axis (pelvis->head) within 24 deg,
  hand line (L hand - R hand) up to 139 deg apart at 321-327: the engine's Trevor turns about his long axis
  differently in the release flip and ends in the same place (frames 312/318/324/330: data/gta/sessions/sbs-20261002-215521/
  sbs_peter_fall_rt140_engine_release.png; engine shows his back where the host shows his front). tse_game logs no clip weights, so which X it
  plays is not visible.

## 10-03 02:50 Host reset at padscript start (lead 00:40)
sbs-20261003-003232 (rt140 after charge_jump): fatal "InitAnim 1: MSM2 ran it 1 times" at row 232. Rows 0-140 track
the clean run sbs-20261003-004239 to 0.6 mm; at the attach (row 141) the anchor is 304.12,-69.54,84.58 instead of
303.28,-62.07,111.72 (also in sbs-133809, 215521, 002051), then an unprompted swing_jump at 175 and a second InitAnim.
answers.bin (data/scratch/gta-host/ansdiff.py): the first TrackerUpdate (row 93) differs at +0x1c88 = tracker +0x58,
which holds (7.82, 120.61, 939.58), charge_jump's start in MSM2 space; the clean run has 0. rt140 after wallrun_side
(002051) also carried wallrun's position (tracker +0xe4) but picked the same point. The tracker lives in the tuning
blob and, with drv/proc/counters, rng, camera, perch, launch, charge, zip and webs, is built once in Ported's
constructor, so Host::restart (on every `padscript`) rebuilds the traversal; it also stops the hand-back clip
(land_tocrouch still played over rt140's rows 0-93) and clears the host's per-run fields.

## 10-03 11:00 Recovered reset2; camera failure still visible

- `reset2.log` only showed boot/session status. `script.log` and the CSVs show both charge_jump and rt140 completed
  under ec091726, rc=0. rt140 has all 420 requested rows, one InitAnim, attach at 141 to
  (303.2831, -62.0665, 111.7175), rather than the contaminated anchor (304.12, -69.54, 84.58).
- Through attach, state matches clean sbs-20261003-004239 on 142/142 rows; maximum position difference 3.4 mm.
  Later the runs differ (1.05 m in z at 204), so a same-plugin clean/after pair is still required to rule out
  residual state. The existing clean reference was recorded under an older build.
- feelcheck on 0-419: 318/327 anim_playing, root max 25.6 degrees, no fall speech/landing/facing failures.
  FAIL camera at row 204: offset step 2.794 m vs MSM2 Swing max 0.832 m. The camera moves from 3.94 m to about
  1.10 m behind the pivot. Clean 004239 and accepted 215521 have a 0.035 m step here. Handed to camera-port.
- sbs_diff PASS with the configured split at 131; its post-split differences remain reported. This is diagnostic,
  not READY. `data/scratch/gta-host/reset/result.json` stores the checks and baseline comparison.
- Inspected `data/gta/sessions/sbs_reset-20261003-062534/sbs_peter_fall_rt140_reset_sheet.png`
  (rows 0,93,114,141,180,204,255,310,419): Trevor stands on the roof, jumps, drops, arcs up on the web, releases,
  and descends. At 204 the camera is visibly close to his back.
- session.py now retains its built plugin commit and full core SHA1 in session.json after boot, for oracle
  provenance without searching launcher stdout. Python compilation passes.

## 10-03 11:10 Reset repeat and same-build engine diagnostic

- GTA session `reset_compare-20261003-110203`, source 6d733c32, core 7de2c52a0967:
  clean rt140, charge_jump, after rt140. The two rt140 runs use the same plugin, input/dt, seed and InitAnim RNG.
  420/420 states and graph classes equal, every host_dt equal. Max position difference 0.062667 m at 419;
  attach 141 = (303.2831,-62.0665,111.7288) clean / (303.2831,-62.0665,111.7221) after.
- Both feelcheck and sbs_diff PASS; anim 318/327 both; root max 22.9 / 30.4 degrees; no camera/fall-speech/
  landing/facing failures. Video repeats 0.07177 / 0.07857. Captured display latency 87.9 / 70.8 ms.
  `reset_result.json` contains the full reports. This verifies the reset regression, not a new Feel acceptance.
- Inspected both `clean/` and `after/sbs_peter_fall_rt140_reset_sheet.png` (nine mapped rows each): same roof
  jump, downward web catch, upswing, release and descent. The recovered reset2 row204 camera failure does not recur.
  No camera fix is claimed. Initial placement varies millimetres; this comparison is not a bit-exact port test.
- Pinned standalone executable `data/build-head/6d733c323b0509e1388b6f3d1e3f93c00f2a5700/build/engine/tse_game`
  replayed clean rt140 through 420 frames with render every frame. States AND graph classes agree on all rows:
  Jump93, Fall114, Swing141, SwingRelease310, Fall372. Max position difference 0.0722 m (final row).
- `sbs_peter_fall_rt140_engine.mp4`, `_engine_render.json`, `_engine_sheet.png` in the clean directory.
  Host feelcheck PASS. The inspected sheet shows matching web arcs/releases; the engine's on-foot pose/camera and
  outfit are still stand-ins, and its late fall pose differs. This is diagnostic only, not an exit acceptance.
- Worktree render failed only at metadata writing: session.resolve() follows data to main, outside worktree ROOT.
  Requested sidebyside fold in `str(Path("data") / lsrc.resolve().relative_to((ROOT / "data").resolve()))`.
  Rerender with the main launcher succeeded. Existing engine frames were retained.
- All-bone max is dominated by IK_L_Foot/IK_R_Foot helpers, so measured visible SKEL_ bones separately.
  Comparing engine f to GTA f+1 reduces steady-body p90 at 255 from 9.7 to 1.2 mm, release324 from 165 to 9 mm,
  release330 from 137 to 6 mm. Consistent with pose publication lag; no oracle comparison timing was changed.
  Gaps remain at intro141-143 (~1.1 m), early release312 (~0.55 m), late fall419 (~0.40 m), even with that shift.
  Engine fixed 1/60 ClipPlayer fades vs GtaClipSink startNow/blendIn+native-dt are a hypothesis to trace, not a fix.
  `engine_peter_fall_rt140/pose_diag.json` and `pose_timing_diag.json` contain the measurements. Handed to anim-blend.

- The intervening charge_jump is a regression setup, not a passing Feel reference: 259/266 anim, root31.2,
  feelcheck FAIL on two camera cuts and a short final landing window at346. Only the clean/after rt140 pair is
  reported passing. Its existing camera/ground requirements remain with their active owners.

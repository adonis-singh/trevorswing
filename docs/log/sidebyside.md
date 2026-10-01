# sidebyside log

## Handoff

- Claim (board 10-01 01:40): GOAL "Feel" side-by-side video, real MSM2 (left) vs Trevor in the host build (right),
  same pad script, frame-synced.
- Works: plugin command `padscript <linux path>` (`gta/plugin/src/msm2host/padscript.{h,cpp}`, dispatch in
  `main.cpp`, commit e1ec0bf): one MSM2 `.pad` row per GTA frame through the existing pad injection; MSM2's A also
  presses GTA's INPUT_JUMP while GTA drives the ped; event `padscript_start frame=` names the GTA frame on which
  row 0 is read. `gta/harness/sbs_spot.py`: LS rooftops matching the Peter opening (collision heightmap).
  `gta/harness/sbs_host.py run|render`: GTA session + composite. Config `gta/harness/sbs/high_swings.json`.
  `padfile.{h,cpp}`: native-free .pad parser (shared with tse_game).
- Tested: sessions sbs_high_swings-20261001-015909 (rendered, sync checked), -021109, -021639 (bad boot),
  -031027 (PortedTraversal, opening ends on a parapet), -032007 (ray-measured start: opening matches to the
  first swing; `sbs_high_swings.mp4` 0-419, `sbs_high_swings_full.mp4` 0-3421).
- Also tested: sbs_corners_turns-20261001-034027 (`sbs_corners_turns.mp4` 0-599), sbs_swing_jump_chain-20261001-034537
  (`sbs_swing_jump_chain.mp4` 0-559, wall-free MSM2 reference, Miles).
- Batch: `session.py --owner sidebyside --name sbs sbs_host.py run sbs/swing_jump_chain.json :: sbs_host.py run
  sbs/high_swings.json :: sbs_host.py run sbs/corners_turns.json`, then `sbs_host.py render <dir> <cfg>` per config.
  Outputs are per config (`sbs_<cfg>.{json,csv,mkv}`); sbs_<cfg>.json records the plugin core hash/build time.
  All four runs so far used the core built 02:19 (traversal msm2swing+standin_air).
- Batch on the ported-air build (core bde666775b29, 04:37): sbs-20261001-045233. On later builds GTA crashed twice
  in ported air states (sbs-20261001-053236 swing_jump_chain f3369 Jump landing; sbs-20261001-055126 corners_turns
  f158 Fall), posted for swing-host; high_swings of 055126 rendered (new test set recording).
- Test set swapped 05:14 (recordings from 03:47): MSM2 timelines changed (high_swings Fall 115, Swing 131, WallRun
  206); the export cache is keyed by the recording's session.json hash. Crashed runs now still render (capture
  frame times line-buffered, run copies the plugin log and writes meta with `crash`).
- Watcher: `data/scratch/sidebyside/watch.sh` (one cycle per run; restart it after each CYCLE_DONE): waits for a commit
  to msm2host/{ported,air,zip,camera,host}.cpp, 15 min debounce, runs the 3 configs in one memory-gated session, renders.
- Watcher without the commit wait: `NOW=1 bash data/scratch/sidebyside/watch.sh`.
- GTA plugin faults in Motion (core+0xa18d6, addr -1; sbs-20261001-103532 and likely the 05:3x/06:0x crashes) were
  aligned AVX stack stores under mingw; fixed by the lead in 108ef68. Symbolize a fault stack against the session's
  DLL copy with `x86_64-w64-mingw32-nm -C` (nearest symbol below ImageBase + offset).
- Render panels: state, speed, camera distance to the hero pivot (host: cam_* columns to feet + 0.02 m; MSM2:
  `sbs_host.py msm2cam`, mover_frame_b eye on the FollowCameraMover to fc_pivot_m, cached per recording in
  data/scratch/sidebyside, run through tools/heavy.sh), host graph class/X/Lean.
- Test set re-recorded 08:12: high_swings MSM2 Jump 93, Fall 120, Swing 130, WallRunMove 209, TopCrest 298.
- Spots: `sbs_spot.py sbs/<cfg>.json` places the recording's hero path on the GTA heightmap and prints the config
  `spot` (6cc766e); all three configs use its best spot. The host is Peter-only, so every config uses a Peter
  recording (swing_jump_chain: dev/peter_swing_jump_chain until the test set has it). render takes the MSM2
  reference from the current config.
- Next: the first GTA cycle on the matched spots waits for camera-port's wall-run camera (camera_world.cpp:157
  unhosted); then compare events and post the gaps. Switch swing_jump_chain to testset/peter_swing_jump_chain once
  the 14:01 test set publishes. The lead owns `sbs/fall_rt170.json`.
- Lock: gta5 only through `session.py --owner sidebyside`.

## 2026-10-01 01:40 — Pipeline

- MSM2 Peter sessions (`high_swings`, `corners_turns`, save peter_tower) open the same way: 20 idle frames, a 60
  frame full-right camera turn, A + stick at script frame 90 (HeroStateJump 93), RT at 128, HeroStateSwing at
  130/131, attach (151.2, 116.2, -31.0): 26.5 m ahead, 22.5 m above the roof (y 93.7); facade reached (wall run)
  at 209. After the first swing the two cities differ, so the matched part is the opening.
- `sbs_spot.py --rise 20 --drop 40` best downtown match: roof (74.5, -829.5) z 88.5, 59.5 m above the ground,
  facade 26 m ahead at heading 191.2 rising 46 m.
- Heading: the script's rows before the first stick/button row are played once to measure GTA's camera yaw change;
  Trevor then starts with the heading that puts the first stick row's direction (23.1 deg right of the camera for
  high_swings) on the spot heading.
- Sync: MSM2 video_map.csv (script frame -> video frame). GTA: plugin row frame = padscript_start + script frame,
  qpc_us (= CLOCK_MONOTONIC_RAW) + display latency -> capture frame; latency measured on the video from the
  script's first camera turn row.

## 2026-10-01 02:30 — First GTA runs (sessions sbs_high_swings-20261001-015909, -021109, -021639)

- 015909 (stand-in traversal): the whole 3422-row script replayed (padscript_start GTA frame 3207, done 6628).
  Render `sbs_high_swings.mp4` (script frames 0-419). Sync check on the render: the script's camera turn (row 20)
  moves MSM2's image from output frame 21 and GTA's from 20 (MSM2 answers a stick row one frame late, GTA's
  camera reads it on the frame it is read), so the panels agree within one frame. GTA display latency from the
  same turn: 79 ms (MSM2 18 ms). ffmpeg's "non monotonically increasing dts" warnings on the select decode drop
  nothing (1000/1000 frames for 0-999, 3503/3503 whole file, ffprobe counts).
- GTA refuses a jump from standstill (gta-re, docs/re-gta/locomotion.md): MSM2's A + stick on the same frame
  (script frame 90) gives no GTA jump; Trevor walks.
- Ground entry while GTA's motion task climbs (Trevor stepping onto the roof ledge, z +1 m over frames 98-128):
  RT enters `jump` for 1 frame, exits `grounded` (script frames 128, 332). Posted for swing-host.
- GTA turns a moving ped towards the stick direction gradually, so starting with the heading that the camera
  turn would correct made Trevor curve into rooftop structures. Now: start facing the spot heading, camera
  relative heading = stick angle - measured turn (-119.5 deg for high_swings' 60 rows of full right stick),
  read back and corrected (`camera_yaw_error`).
- 021109: ground entry worked (jump 128, swing 142); Trevor turned to heading 250 and stepped onto a parapet the
  1 m heightmap misses (z +0.3 m by 128).
- 021639 (PortedTraversal `msm2swing+standin_air`): bad boot: boot.png shows an interior with the loading
  spinner (the character switch), and after the teleport GTA rendered a fixed camera on a street, not the
  gameplay camera (the turn measured 0 deg, the video shows Trevor only while the host camera is active).
  sbs_host now checks IS_GAMEPLAY_CAM_RENDERING and the camera distance after placing and fails.

## 2026-10-01 03:20 — First PortedTraversal run (sbs_high_swings-20261001-031027)

- Good boot (switch at -437.7, 1595.5). Latency 82.1 ms, camera yaw error -0.14 deg. Videos
  `sbs_high_swings.mp4` (0-419), `sbs_high_swings_500_1300.mp4`.
- Opening: fall 128 -> swing 142 -> grounded 144 on top of a ~1 m roof-edge parapet (GTA vaults it on row 90's A);
  repeats at 332. From 536 swing/swing_jump chains (56-74 m/s low over the street; Peter 25-52 m/s), from 1226 a
  gta -> jump -> swing -> gta loop of ~200 frames to the end.
- Host findings posted for swing-host: one frozen frame (velocity 0, position held) at every swing_jump entry
  (707, 1115, 1523, 1727, 2747); vz -44 -> 0 in one frame at swing 947.
- Fix: `run` measures the surface along the heading with 250 downward GTA rays (0.1 m apart, `ray` command) and
  starts `edge_back` m (0.2) before the first drop of > 5 m, on the parapet; `edge` (profile, drop, start) in sbs.json.

## 2026-10-01 03:30 — Ray-measured start (sbs_high_swings-20261001-032007)

- Edge profile (GTA rays): roof 88.5 to 7.0 m, parapet 89.32 (7.0-7.7), coping 89.15 (7.7-8.2), outer ledge 88.5
  (8.2-8.5), drop at 8.5 m. Start 0.2 m before the drop = outer ledge, beyond the parapet.
- Events (render json): MSM2 Jump 93, Fall 120, Swing 130, WallRunMove 209, TopCrest 298, WallGrasp 338; host fall
  128, swing 142, swing_jump 299, gta 388. Speeds track through the first swing (182: 25.5 vs 21.9 m/s).
- One boot attempt before it failed boot.py's camera check (switch at 292, 191); the retry loop now retries on that.

## 2026-10-01 03:45 — corners_turns (sbs_corners_turns-20261001-034027)

- Same roof and start. Events: MSM2 Swing 131, WallRunMove 209, WebZip 296, SwingJump 311; host swing 142,
  swing_release 211, swing 248, swing_jump 279, swing 310, gta 340 (lower roof). Frame 203: 27.4 vs 14.8 m/s.
- GTA display latency 30.5 ms in this boot vs 79-82 ms before; the onset step is clean in both (diff 0.3 -> 6.7),
  so it is a per-boot property, measured per run.

## 2026-10-01 03:50 — Wall-free comparison (sbs_swing_jump_chain-20261001-034537)

- swing_jump_chain (Miles, save midtown) starts on the same roof as peter_tower (182.0, 93.7, -26.1) with the same
  opening; MSM2 frames 0-519 are swing/swing-jump only. Same GTA roof and start.
- Events MSM2/host: Swing 130/154, SwingJump 192/189, Swing 215/215, SwingJump 291/296, Swing 331/321,
  SwingJump 423/410, Swing 451/none (host swing_jump to 535). Speeds 256: 30.4/24.7, 386: 41.5/34.1 m/s.

## 2026-10-01 05:05 — Ported air build (sbs-20261001-045233)

- Core bde666775b29 (built 04:37, msm2swing+msm2air), all three configs in one boot.
- First attach: high_swings 130/131, corners_turns 131/131 (was 142); swing_jump_chain 130/165: Trevor did not
  leave the ledge (GTA no standstill jump, 0.1 m/s until RT) and fell along the facade at 1.5 m/s horizontal.
- Host zips ~12 frames into every swing_jump with no input (swing_jump_chain 189 -> 201 with rows 196-211 empty);
  posted for swing-host / zip-port. The frozen swing_jump entry frame is gone.
- padscript change (f710653): a held MSM2 A presses INPUT_JUMP on rows 1, 3, 5, ... of the hold, so GTA's jump
  fires on the first frame GTA accepts it (fresh press + moving ped). Plugin rebuilt from HEAD (build.sh).

## 2026-10-01 05:05 — Ported air build (sbs-20261001-045233)

- Core bde666775b29 (built 04:37, msm2swing+msm2air), all three configs in one boot.
- First attach: high_swings 130/131, corners_turns 131/131 (was 142); swing_jump_chain 130/165: Trevor did not
  leave the ledge (GTA no standstill jump, 0.1 m/s until RT) and fell along the facade at 1.5 m/s horizontal.
- Host zips ~12 frames into every swing_jump with no input (swing_jump_chain 189 -> 201 with rows 196-211 empty);
  posted for swing-host / zip-port. The frozen swing_jump entry frame is gone.
- padscript change (f710653): a held MSM2 A presses INPUT_JUMP on rows 1, 3, 5, ... of the hold, so GTA's jump
  fires on the first frame GTA accepts it (fresh press + moving ped). Plugin rebuilt from HEAD (build.sh).

## 2026-10-01 06:00 — Crashes on the ported-air builds, test set swap

- sbs-20261001-053236 (build f710653): swing_jump_chain died at script frame 3369 on the landing of a ported ground
  Jump (32.19, -902.15, 30.77, vz -10.3). A pulse works: GTA jump fired ~105, hsp 8.0 at the RT row (Miles 8.0 at
  his Fall); first attach 158 vs MSM2 130 (camera 23 deg right of the motion here, other GTA buildings in view).
- Two boots failed on `bad zip tuning magic` (zip.tzt regenerated as TSZIP004 at 05:44, plugin built 05:46 from a
  HEAD before a0dc234); rebuilt from HEAD 892a868.
- sbs-20261001-055126: high_swings ran (MSM2 new recording: Jump 93, Fall 115, Swing 131; host fall 128 hsp 8.6,
  swing 131 at 8.1 m/s vs 13.7, swing_release 257, gta 277); corners_turns died at script frame 158 in Fall
  (76.42, -843.51, 87.75) right below the roof edge.
- The old export cache would have paired pre-swap exports with post-swap videos (the render showed MSM2 WallGrasp at
  frame 0); renders before 05:14 were consistent.

## 2026-10-01 07:45 — PipeWire down 05:56-06:40, reruns under a memory gate

- 05:56 earlyoom killed pipewire/wireplumber (mem and swap <= 10%, parallel difftests + both games); captures failed
  until the user restarted it at 06:40. Rule (user): one heavy difftest at a time, check memory before booting. My
  loops wait for MemAvailable >= 16 GB. Killed two orphan capture.py of my crashed runs.
- sbs_swing_jump_chain-20261001-071626 and sbs_corners_turns-20261001-073753 ran to the end (no crash), so the
  earlier GTA deaths were likely memory. swing_jump_chain: Swing 131/163, SwingJump 193/189, Swing 215/216,
  SwingJump 292/288, Swing 330/none, no-input zips 409/504. corners_turns: Swing 131/131, WallRunMove 207 vs host
  swing_release 208.

## 2026-10-01 08:30 — Auto cycle on HEAD 08:12 (sbs-20261001-081235)

- No no-input zips any more; graph-driven clips (web_swing_kick_2rh_a_x50_l50); host camera much closer than MSM2's.
- Regression: swing_jump_chain has no attach 128-186 (airdive 154), first swing 186 for 13 frames, release 199
  where MSM2 swing-jumps 193. high_swings release 191 (was 257), corners_turns 216.

## 2026-10-01 10:55 — Plugin fault, camera distance

- sbs-20261001-103532 (build f698722): high_swings faulted at script 191 on the first air-motion frame after the
  swing (msm2::state Motion+0x1e36 <- AirMotion <- JumpLocalMotion <- AirDriver::motion <- Ported::airMotion).
  Root cause (lead): aligned 32-byte AVX stack store, fixed in 108ef68. Rerun of the 3 configs queued.
- 47daa4a host graph label; cd11311 host camera distance (4.84 m standing, 4.3 m in the swing at script 180).

## 2026-10-01 12:25 — Cycle on HEAD 0fb4a88 (sbs-20261001-120916)

- Boots failed 10:52-11:11 on anim-blend's TSROOT02 data before its reader was committed (b61756a).
- All 3 configs ran to the end. high_swings Swing 130/131, WallRunMove 209 vs release 191, TopCrest 298 vs
  swing_jump 303. swing_jump_chain (Miles) first attach 186 (MSM2 130), release 255 (MSM2 SwingJump 291), lands in
  the street 283. corners_turns Swing 130/130, release 219 (MSM2 WallRunMove 187), SwingJump 395/390.
- Host camera 4.84 m standing, 3.5-4.5 m in swings, 1.59 m at high_swings 306 by the facade.

## 2026-10-01 12:50 — MSM2 camera distance (1e4e7bd)

- Eye from mover_frame_b (camera-port 11:37). sbs-20261001-120916 re-rendered: MSM2 4.43 m standing, ~5.1 m in
  swings; host 3.5-4.5 m in swings, ~1.6-1.9 m after high_swings' swing_jump by the facade.

## 2026-10-01 15:10 — Peter reference, path-matched spots

- a636f08: swing_jump_chain against dev/peter_swing_jump_chain. On this pad (stick left-forward) Peter drops 12.7 m
  onto a lower roof (155), sprints, jumps at 291, swings at 321: the RT at 128 attaches for nobody there.
- 6cc766e: sbs_spot.py path matcher; new spots high_swings (-337.5, -809.5), corners_turns (-327.5, -615.5),
  swing_jump_chain (76.5, -599.5). sbs-20261001-135123 died at the camera's wall-run check (script 169).

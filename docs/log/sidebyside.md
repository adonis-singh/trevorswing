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
  -031027 (PortedTraversal, rendered 0-419 and 500-1299; opening ends on a parapet).
- Next: rerun with the ray-measured start (9a55bb5, queued); re-render when anim-blend (graph-driven clips) and the
  ported host camera land. Add `sbs/fall_rt170.json` if gta-host wants
  it (Miles, rooftop drop, lead review 01:47).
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

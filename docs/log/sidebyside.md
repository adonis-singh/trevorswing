# sidebyside log

## Handoff

- Claim (board 10-01 01:40): GOAL "Feel" side-by-side video, real MSM2 (left) vs Trevor in the host build (right),
  same pad script, frame-synced.
- Works: plugin command `padscript <linux path>` (`gta/plugin/src/msm2host/padscript.{h,cpp}`, dispatch in
  `main.cpp`, commit e1ec0bf): one MSM2 `.pad` row per GTA frame through the existing pad injection; MSM2's A also
  presses GTA's INPUT_JUMP while GTA drives the ped; event `padscript_start frame=` names the GTA frame on which
  row 0 is read. `gta/harness/sbs_spot.py`: LS rooftops matching the Peter opening (collision heightmap).
  `gta/harness/sbs_host.py run|render`: GTA session + composite. Config `gta/harness/sbs/high_swings.json`.
- Tested: MSM2 half of render (video_map sync, decode, export track).
- Next: first GTA session `sbs_high_swings` (queued, waits for the gta5 lock; log
  `data/scratch/sidebyside/run1.log`), render, review. Re-run after swing-host (ported tick) and anim-blend
  (graph-driven clips) land. Add `sbs/fall_rt170.json` (Miles, rooftop drop, lead review 01:47).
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

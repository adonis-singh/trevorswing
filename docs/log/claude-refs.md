# claude-refs

Workstream: hole-free MSM2 references for the perched side-by-sides (every script row has its own encoded image, so
sbs_host can render). Tool harness/present_reference.py; scratch data/scratch/claude-refs/ (run_refs.py: takes in
order under the msm2 lock, one lock per take; update_config.py: points a perch config at a new take;
spot_pipeline.py: claude-sbs's perch pipeline on this worktree; sheet.py: contact sheet through the map).

## Handoff

- Tool works: `MSM2_OWNER=<you> harness/present_reference.py record dev/<name> <session json> [--seconds S]
  [--like <old reference> --window N]`, `finish`, `map --out DIR` (a dry run of `map` on dev/peter_fall_answer_1004
  reproduces its video_present_map.json images, unavailable suffix and recording end exactly).
- Specs: hook/specs/present_reference/answer.spec (dev/peter_fall_answer_1004's 37-hook union), testset/perch.spec,
  testset/input.spec, present_reference/input.spec (at_input 0x113d250 TM + clock, ia_axis 0x348aad0 every caller),
  testset/camera.spec (claude-airfix's perched camera idle time): 326 hooks, the game runs at ~58 fps.
- Holds no lock. All 11 perch configs (and peter_fall_landing_perch) point at present-mapped takes (table below);
  the old references stay. Unchosen and failed takes were deleted. Open: claude-sbs re-runs these configs (GTA).

## 2026-10-05

Takes run at ~58-60 fps; the old test-set references ran at 37-41 fps, so a window in rows covers less game time.
Each config's window becomes the new take's rows over the old window's game time, a `split` row likewise.
Replays drift (testset.1005-0709/high_swings wall-runs where testset.1004-0159's swing-jumps), so run_refs.py takes up
to 5 per pad and keeps the first whose hero states over that game time equal the old reference's (else the latest
first difference). Failed takes seen: a dropped image inside the script (EOS-unrelated, load), and two tail cases the
map contract (presentation.py) rejects: the last input's image not encoded before EOS, and the first post-recording
Present's NVAPI log millisecond overlapping the recorder's last QPC. Both are retaken, not relaxed.

Peter's perch tangent and facing are measured from his path's first 2 m; a take whose jump leaves the perch a few
degrees differently turns both together (perch and facing unchanged in the world). update_config.py then re-orients
the same perch with sbs_spot's formula, which keeps Trevor's start facing; it fails if they do not turn together.

### References so far (0 script rows without an image; only EOS rows after the script lack one)

| config | reference | script rows | states vs old reference over the old window's game time | window | heading |
|---|---|---|---|---|---|
| peter_fall_landing_perch | dev/peter_fall_answer_ref_1005d | 882 (+2 s neutral line) | equal to 11.32 s (old: Fall -> BeamMove at the end, new: JumpLand -> Run; the accepted landing segment is before) | 874 -> 868, split 169 -> 163 | 163.1 -> 226.0 |
| peter_jump_zips_perch | dev/peter_jump_zips_ref_1005b | 622 | equal | 420 -> 611, split 312 -> 403 | 188.7 -> 185.7 |
| high_swings_perch | dev/high_swings_ref_1005 | 809 | equal to 8.59 s (wall run where 1004-0159 swing-jumps; 0 of 5 takes matched, testset.1005-0709 wall-runs there too) | 420 -> 641 | 272.3 -> 272.7 |
| swing_jump_chain_perch | dev/swing_jump_chain_ref_1005d | 1124 | equal to 9.32 s (best of 4 good takes, 7.3-9.3 s: the chain after a wall run is not reproducible) | 560 -> 878 | 254.0 -> 258.4 |
| corners_turns_perch | dev/corners_turns_ref_1005c | 1103 | equal to 6.79 s on all 5 takes (Run after the roof landing where 1004-0159 SprintMounts; systematic at ~60 fps) | 600 -> 935 | 26.5 -> 31.9 |
| peter_zip_wings_perch | dev/peter_zip_wings_ref_1005c | 870 | equal to 7.68 s (SwingJump -> JumpLand where the old take falls first; best of 2 good takes) | 340 -> 545 | 289.1 -> 287.6 |
| peter_swing_launch_perch | dev/peter_swing_launch_ref_1005d | 579 | equal to 5.40 s (a brief Idle after the perch Run on all 3 good takes) | 360 -> 568 | 225.9 -> 226.1 |
| peter_charge_jump_perch | dev/peter_charge_jump_ref_1005 | 901 | equal | 470 -> 842 | 322.9 -> 322.8 |
| peter_slingshot_perch | dev/peter_slingshot_ref_1005 | 913 | equal | 440 -> 827 | 322.8 -> 322.8 |
| web_wings_perch | dev/web_wings_ref_1005c | 957 | equal to 8.98 s (WebZip after the wall-run jump where the old take wall-runs again; best of 5) | 560 -> 726 | 128.3 -> 128.9 |
| peter_wallcrawl_perch | dev/peter_wallcrawl_ref_1005 | 569 | equal | 380 -> 539 | 286.6 -> 278.5 (his jump leaves the perch 8.1 deg differently; perch tangent and facing turned together) |
| peter_air_tricks_perch | dev/peter_air_tricks_ref_1005c | 896 | equal (second take) | 700 -> 809 | 257.4 -> 256.2 |

peter_fall_landing_perch: dev/peter_fall_answer_1004 had no pc_bil_check, so its heading was the older tangent +
perch_takeoff_deg 73.14 (Trevor faced along the perch line, 89.9). With the new take's perch tangent sbs_spot orients the
same perch at 226.0 (Trevor faces 153.6, as on high_swings' same perch). Perch choice re-run (sbs_spot top 40 +
spot_follow + rerank): the best of the 40 holds 0.5 m to 182; the old perch at 226.0 holds 0.5 m to 186, 2 m to 203,
so it stays. Perched camera idle time (msm2_perch_camera_idle) reads 5.5 s on these from-load takes.

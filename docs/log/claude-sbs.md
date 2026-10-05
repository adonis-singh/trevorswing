# claude-sbs

Workstream: Phase 1 side-by-sides with perched starts (GOAL Feel), configs gta/harness/sbs/*_perch.json, scratch
data/scratch/claude-sbs/ (spot_follow.py, pipeline.py, rerank.py, checks.py, kind9.py, dv.py, out/).

## 2026-10-05 perched starts, batch 1

Tools: sbs_spot.py treats BeamIdle as ground and knows the wall-run ledge/entry/mount, corner sling, crawl corner,
trick, wings and dodge states; sbs_diff maps the host's slingshot (SlingshotPlant) and scaled_ledge.
`spot_follow.py` plays sbs_spot's spots with tse_game as sbs_spot does and reports how long the path follows Peter's
(first row > 0.5 m / 2 m) and, through `sbs_diff.engine_report`, the first row any diagnostic channel fails.
perch_takeoff_deg per recording = Jump OnEnter +0x34 direction from Peter's forward at the takeoff
(takeoff_deg.py): fall_answer_1004 73.14, high_swings 118.69, corners_turns 52.85, jump_zips 35.11, swing_jump_chain
(dev) 67.18, charge_jump (dev) -10.59, slingshot (dev) -10.69, swing_launch 72.3, air_tricks -76.19, zip_wings
-44.53, wallcrawl 133.02. The older peter_charge_jump.json / peter_slingshot.json use rt140's 72.9.

**peter_fall_landing_perch** (dev/peter_fall_answer_1004, perch 100.44,-702.54 h 163.1; 41 perches played, this one
follows longest: 0.5 m to 192, 2 m to 203). GTA sbs-landing-perch-20261005-041130 (main aa03effe0 + configs).
Rows 0..168 equal: position offsets 0.00 m through 150, camera Follow request length equal to native on every row
(the seed_takeoff run's 4.479 vs 4.10 hand-over difference is gone). Split 169 (tracked config): the Fall landing
predictor requests fall_land at 169 (host timeToLand 0.4315 at 169, 0.448 at 168, gdb on the standalone replay,
frames.csv byte-identical) over dt1_05_0.ybn concrete 11.10 m below the perch; Peter's request at 173 needs a
surface 12.68-13.19 m below his (claude-landing). Camera: no host query compressed; native compressed 176-195
(Manhattan) -> cam_dist 178. Swing attach 186 rope 48.63 vs 48.06. scratch/claude-sbs/split-169-evidence.json.
sbs_diff with the split: diagnostic channels PASS; answer checks FAIL (host 30547 numerical, see defects).
Feel checks FAIL: root_step_max 118.7 deg at 549 (after the split): at 548 the host's baked fall_land clip switches
from the fall-mode variant f46a67755 to f2236b6d6 (anim_playing 0 on 548) while still falling at 45 m/s, and the root
bone pitches -26 -> -64 -> 53 deg. render refuses (checks failed): no video.

Batch 1 (sbs-perch-b1-20261005-042506, main 1856ba6d6 + configs): jump_zips, slingshot, wallcrawl, high_swings perched.
None can render: their MSM2 references have no video_present_map.json and video holes inside the window
(jump_zips 27, slingshot 16, wallcrawl 48, high_swings 12; render refuses missing paired rows). Every Peter
recording except dev/peter_fall_answer_1004 and dev/peter_fall_present_remap_1004 has such holes (survey.log).
Raw-Follow camera check at row 0 fails on all four (cut gta>beam_idle 0.94-1.0 m vs 0.2): the perched start hands
GTA's camera to the port's Follow with a cut; with a present-mapped reference the displayed-stage check is used
and passes (landing perch).
- jump_zips_perch: class/clip/rope within to the end; state 375 (hand-back vs JumpLand); cam_dist 70 = host Follow
  query meets dt1_12_0.ybn ROOF_FELT around the perch (map-query-witness, 0 differences), Peter's clear (4.43);
  velocity 196 (|dv| 0.69), stepping up at 147 before zip 2; zip points differ from zip 1 (host right point up
  -19.3 m = GTA hit, Peter's 0.9 default) and zip 2's hand (host R, no left point; Peter L). landing_falls 375-380.
- slingshot_perch: takeoff 113 velocity: Jump +0x34 host -0.53 deg from forward, Peter -10.69; hunter stick yaw at
  110 host -13.58 vs -0.11. State 255: Peter AimModeIdle, host stays JumpLandIdle, hands back 297, slingshot 306 vs
  plant 287. Root step 101.8 at 350, landing_falls 297-327.
- wallcrawl_perch: zip 1 (104) left point 25.69,6.67 vs 25.39,6.60 (LS building), swing-jump gravity 22.35 vs 21.67
  at 114, velocity 134, state 168 (no wall where Peter grasps). Root step 90.9 at 286.
- high_swings_perch: class/clip 87 (Peter fall_land, host still ledgeperch_leap_toair), rope 91 (host attaches a row
  later), best of 40 perches holds the path only to 101.

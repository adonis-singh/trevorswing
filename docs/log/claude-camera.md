# claude-camera

## 2026-10-05 Peter fall_landing camera failures (6484 reference, host 003511, main fc192fe96)

Question: are the camera failures from 168 on (cam_dist first 169, cam_pitch first 594, raw Follow cut at entry)
caused by world geometry or by the camera port? All offline on the existing capture; no game run. Scratch:
`data/scratch/claude-camera/` (scripts, outputs, `split-168-evidence.json`).

Native queries: `native-query-lineage.py` (host-integration's reader, output path changed) on
dev/peter_fall_answer_1004 (rec 6484fac6): 1202 Follow query pairs, 0 lineage errors, one query per script row
0..873, all enabled, radii .25/.15, margin .13. Host queries: `host-query-audit.py` reads the 491 Kind9 answers of
phase1-fall-gravity-20261005-003511 (488 rows, two at 117); query config equal to native on every row.

- 117..167: both sides' queries clear (target = requested). The requested length differs: host 4.479241 from the
  first row, native 4.101811 at 117 easing to 4.446 at 167 (difference 0.377 -> 0.033 m). Native eases from its
  BeamIdle perch settings (4.095560) to the airborne ones; the host activates a new Follow camera from GTA's view at
  the hand-over (snap to the airborne settings; the displayed camera blends from GTA's view). Not geometry and not a
  camera-port defect; it is the hand-over's camera starting state. Max cam_dist difference 0.455 m at 117, within 0.5.
- 168: first compressed host query (target 2.2377 of 4.4792). `map-query-witness` (CameraCollision_Query of the
  port over the installed GTA map, tse CollisionWorld) replays all 491 host queries with 0 target/limit/count
  differences; the 168 sweep hits prop_wall_light_02a (entity 94083, METAL_HOLLOW_MEDIUM, GTA 276.43,-52.33,83.49)
  and hw1_07_0.ybn concrete. Native at 168 is clear (4.4479); native first compression 176 (Manhattan).
- Counterfactual `native-direction-in-gta.py`: the host's origin with the native query's own direction and length
  (turned onto the spot heading) over the same GTA map is clear 160..167 with the native targets and hits the same
  wall light at 168 (target 2.2315). The obstruction does not depend on the hand-over difference above.
- The camera follows its answer: host |hcam - query origin| equals the requested length 117..167, then 4.109 (168)
  and 2.279 (169, the limit). Port checks on the test set from data/build-head/latest (1aa48a3): camera_position,
  camera_step, camera_frame, camera_ctrl, camera_chain, camera_collquery, camera_blend_oracle,
  camera_activate_oracle, state_jump_camera_oracle 9/9 PASS.
- cam_dist 169 (3.25 vs 5.28): the 168 obstruction. Later rows: host pulled in 168..185 (wall light, then hw1_07
  metal/concrete), native 176..195 (Manhattan), host 294..296 (prop_streetlight_01), native 591..602.
- cam_pitch 594 (-7.35 vs -12.35): the host hands back at 557 (state channel), GTA's camera then owns the view
  (-7.8 held) while Peter still falls to 610; the difference grows from 557 and crosses 5 deg at 594. Downstream of
  the trajectory split at 186, not a camera-port defect.
- Raw Follow cut at the entry (117/118, 0.5 vs 0.24 m): the raw check compares the host's pre-blend Follow (which
  snaps on activation, 0.72 m from GTA's view) with GTA's displayed camera of the row before: two stages. The
  displayed-source check already exists (sbs_host.script_checks camera_source 'displayed': SET_CAM validated against
  the next GET_FINAL, GTA getter on hand-back) and passes on 003511 (camera_over_msm2 0); the raw result stays as a
  diagnostic. sbs_diff's cam channels compare the same stage on both sides (host hcam_* raw Follow, MSM2
  mover_frame_b post Follow camera).
- Swing attach 186 (rope 43.37 vs 48.06): after the split. The attach hunter's selection already differs from 118
  (host valid, native none) and its points from 129: LS generated volumes vs Manhattan's; its camera input (yaw)
  is equal through 186.

Split: tracked `gta/harness/sbs/peter_fall_landing.json` = the run's config + `split` {row 168, why}. sbs_diff now
applies a tracked config's split to a capture whose frozen inputs equal every other field of it (frozen captures
untouched; a differing frozen split raises). sbs_diff channels on 003511 with it: PASS (all first failures >= 168,
swing_clip within over the whole window). Before 168 (117..167) state, class, clip, position, height, rope, cam_dist,
cam_yaw, cam_pitch 51/51 rows and velocity, energy 50/50 within; X/Lean/Swing vars have no rows there. The full
report still fails its answer checks (host 30818 / standalone 30164 numerical differences from 116, claude-answers).
Open after the split, owned elsewhere: clip 173 fall_cycle vs fall_land (claude-landing), hand-back 557/805.

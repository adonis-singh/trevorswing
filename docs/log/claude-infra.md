# claude-infra log

Workstream: feel lint in feelcheck (the user's 10-05 complaints as automatic checks), `msm2.shot` PNG wait, offload of the
CPU-heavy differential tests to workhorse. Scratch: data/scratch/claude-infra/.

## Feel lint (gta/harness/feelcheck.py `lint`, wired into sbs_host.script_checks)

Runs on host rows of a plugin log + bones csv, held to MSM2's own limits in `data/gta/msm2_limits.json` key `lint`
(`msm2limits.py lint <test set dir>`: from the test set's exports and camera csv, and the MSM2 hero clips). Part of the
render's `checks.pass`, so `render` labels `[FEEL CHECKS FAIL]` and `--diagnostic` still renders. CLI on any session:
`gta/harness/feelcheck.py lint <session dir> <cfg> [limits.json]`. Output per check: `[row, ...]` findings.

Limits (`msm2limits.py lint data/recordings/testset.1005-0709`, 34 sessions; export + camera csv made on workhorse in
406 s, 68 runs of ~6 s, then `msm2_limits.json` key `lint`: 60 states, 16 clip categories). Existing keys are untouched
(backup data/scratch/claude-infra/msm2_limits.backup.json). Rows are script frames; "host rows" = host != gta.

| check | rule (threshold) | MSM2 reference |
|---|---|---|
| camera_lag | follow-camera eye to feet > MSM2's largest in the host state (JumpLand 5.35 m, ZipToPointLaunch 9.05); or growth over LAG_ROWS=30 host rows in a row > MSM2's largest (JumpLand 3.1 m) | camera csv + export, all frames of the state |
| foot_slide | (a) ground speed > MSM2's largest after ENTRY_ROWS=8 rows in the state for 3 rows (JumpLand 11.0 m/s); (b) SLIDE_STATES (landing, mount, wall, beam states), 15-row mean speed >= 3 m/s and the feet's travel relative to the pelvis < 0.3 of the pelvis's travel | (a) export; (b) MSM2 poses are not recorded: 0.3 sits between the bad runs (0.01 phase1, 0.21 c1) and every other window (>= 0.34, accepted landfix 0.43) |
| pose_snap | a POSE_BONES bone's parent-relative rotation rate > 1.5 x the fastest MSM2 clip rate of that bone in the state's clip categories (POSE_CATEGORIES; the state before's too for 12 rows); not on the first rows after a hand-over from GTA | per category the max over data/msm2/anim non-additive clips (the all-clips max is 5400 deg/s = 180 deg per 30 fps frame, combat finishers; the traversal categories reach 1000-4500 deg/s) |
| hand_back_snap | the same pose rule on the 2 rows from a host -> GTA row, state before's categories; speed change over the hand-back (v(b+1) - v(b-1)) > MSM2's largest change into Idle/Run/AlertedIdle from the state before (JumpLand 8.1 m/s, SprintMount 10.2) | export; MSM2 has no hand-back |
| penetration | trunk/head/thigh/upper-arm bone or the camera eye (radius 0.18) closer to a non-floor tse_ray surface than its radius minus 8 cm, or 4 of 26 rays leaving through back faces, for 2 rows in a row; floors excluded (rolls and lying poses sink into them) | none: MSM2's hero is never in its collision; radii are the skin half thickness (trunk 0.15, head/thigh 0.10, upper arm 0.06) |

Pose bones come from the bones csv (GET_ENTITY_BONE_ROTATION, one row behind the displayed pose: a hand-back snap shows on
the row after the first GTA row, so both rows are tested). Penetration needs no logging change: tse_ray
(data/build-head/latest/build/engine/tse_ray, the engine's collision world: 2.4 s to load, ~10 s per session) reads the
bones csv and the camera columns offline.

Results on the sessions of the user's complaints (flagged rows):

- phase1-fall-landing-032434 (parked camera): camera_lag 587-645 (eye 5.4 -> 8.8 m from the hero), foot_slide 601-635 (legs,
  stride ratio 0.19 -> 0.07 at 4.8 m/s), pose_snap 417-422 (swing release), 535, 542, 559, hand_back_snap 647.
  035414: camera_lag 579-645, foot_slide 601-626.
- landfix-fall-landing-092422 (accepted): camera_lag, foot_slide, penetration all empty. It is NOT clean for pose: pose_snap
  416, 418-419 (swing_release: R_Calf 8000, L_Calf 10700 deg/s against 4300 allowed, the legs turn 100-178 deg in one row,
  the "animation bugs out at the start of the swing" of the user's feedback), 533 and 558 (R_Clavicle), and hand_back_snap
  646 (spine/neck 72 deg in one row when GTA's standing pose takes over). These are real glitches in an accepted session,
  not threshold noise; they flag the same on every landing session (swing release at its start, hand-back).
- sbs-perch-c1 air_tricks: foot_slide 311-312, 392-396 (jump_land 9.1-9.7 m/s, legs 0.21-0.3 of his travel), hand_back_snap
  166-167, 407 (speed 0 -> 13.8 and 18.3 m/s over the hand-back), 655. c1 slingshot: hand_back_snap 414.
- wall crawl (c2, c3): penetration at the grasp, rows 166 (Spine3 1 cm from the wall surface, head and upper arms too), 247-251,
  273 (c2); 250 (c3). web_wings (c5): penetration 357 (pelvis and Spine1 2-4 cm from a building face), camera_lag 478-505
  (glide, growth 0.85-1.3 m per 30 rows against 0.66). c3 air_tricks: penetration 162 (pelvis), camera inside collision 518.
- other pose/hand-back findings: zip_wings 340-344, swing_jump_chain 263/267/326 (clavicle flips 3000-4300 deg/s against
  1300-1500), high_swings hand-back 422-423, corners_turns hand-back 258/557, charge_jump 279/459.
- Not flagged: c3/c4/c5 jump_land slides at 9.4-9.7 m/s (stride ratio 0.34-0.39, MSM2's JumpLand also reaches 11 m/s after
  8 rows); the first-frame fall snap at 118 (hand-over from GTA, excluded); point_launch 9.37 m is flagged by 0.3 m over
  MSM2's 9.05 (swing_launch_perch 208-213).

Wiring: `sbs_host.script_checks` loads the bones, trims them like the rows (seeded entry) and merges `lint` into both the
follow-camera and the displayed-camera result, `checks.pass` includes `lint.pass`; the render JSON carries the findings
under `checks.lint`, and a failing lint labels the video `[FEEL CHECKS FAIL]` (renders without `--diagnostic` refuse).
demo_video.py is unchanged (its segments call feelcheck.checks only).

## msm2.shot

`harness/msm2.py shot()` waits until the gamescope PNG decodes (PIL `load()`, retrying on OSError "image file is truncated"
and SyntaxError "broken PNG file", 120 s) instead of reading it 0.2 s after it first has a size. Tested against a PNG
written half and completed 1.5 s later (returns after 1.6 s). The testset log's `record_patched.py` wrapper is no longer
needed.

## Workhorse offload (tools/offload_tests.sh)

Workhorse (`ssh workhorse` from adipc works, direct LAN 192.168.178.x, ~85-100 MB/s with aes128-gcm): CachyOS, 12 cores,
31 GB, no sudo, no cmake/ninja/pip/numpy, clang 23 (adipc: 22.1.8). Everything lives in `~/trevorswing-offload`:

- `toolchain/`: cmake 4.1.2 and ninja 1.13.1 (official release tarballs, user space); `venv/`: python with numpy, Pillow,
  scipy, capstone, unicorn (pip in a venv; the system python has no pip).
- `repo/`: clone of the repo (git bundle from adipc; no remote, `refs/offload/tip` marks the last synced commit), `build/`
  configured with clang, Ninja, `-DVulkan_INCLUDE_DIR=sysroot/include` (vulkan-headers copied from adipc; the package is not
  installed there), `-DTSE_MINGW_INCLUDE=sysroot/mingw-include` (d3d12.h, d3d12sdklayers.h, d3dcommon.h), the venv's python
  for TSE_LIFT_PYTHON and the fixtures. A second configure is needed once (the render shader rules use `GLSLC`, which
  engine/CMakeLists.txt defines after tests/): done.
- `home/`: what the tests read below `$HOME` (they run with `HOME=~/trevorswing-offload/home`): `Games/MSM2/Spider-Man2.exe`
  (the oracles load the PE image; nothing runs under wine), the prefix DLLs the oracles read (ucrtbase, ntdll, xinput1_4,
  l_intl.nls from `Games/prefixes/{msm2,gta5}`), `Games/tools/dxil-spirv` (headers and libdxil-spirv-c-shared), DXVK and
  vkd3d-proton native installs (engine/CMakeLists.txt checks them).
- `data/`: `recordings/testset.1005-0709` (rec.bin, session.json, spec, script, csv; no video.mp4/audio.wav), `gta/tuning`,
  `gta/ledgepaths`, `anim/graph`, `msm2/ledgepaths`, `engine/cache` without textures.tsc/drawables.tsc (12 GB of render
  data), `engine/ipl_active.txt`, `re/vtables.tsv`.
- Does not build there: `stos_test` (tests/simd/stos_emit.py imports `gta5`, the GTA exe lift). Not synced: GTA-side data
  (data/gta-re GTA5_Enhanced dump, data/engine/vehicles, data/scratch/engine-traffic ...), so GTA/traffic/vehicle oracles
  and tests/render's GPU tests do not run there; the MSM2 differential tests and exe oracles do.

Build: full build of 2991 targets, 525 s on the 12 cores (no ccache); incremental builds only the changed files.

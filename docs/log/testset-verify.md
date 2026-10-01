# testset-verify log

Swarm agent that runs every differential test on the current test set at one commit, publishes the per-test
table, and sends each failure to its owner. A system is verified only when all of its tests are 0 mismatches
with checks on the test set (`PENDING.md`); this log is the evidence for that column.

## Handoff

- Tools: `tools/verify_run.sh [commit] [-j N]` builds the commit in a detached worktree
  (`data/scratch/testset-verify/src`, `data/` symlinked, the repo's working `tests/testset.txt` copied in) and runs
  `ctest -V` into `data/scratch/testset-verify/<short>/`; `tools/verify_table.py <dir> [--md]` prints the table and
  writes `table.json`. A full run takes about 31 min at `-j 6` (each test reads the 31 GB test set).
- Run 1 done (below). Next: run 2 at a later HEAD once the owners' fixes are committed, and a run after every
  test set re-record (msm2-harness posts when it swaps one in).
- No game lock used.

## Verdicts

VERIFIED: ctest passed, 0 mismatches, checks in at least one test set session. FAIL: ctest failed or any
mismatch. OTHER: passed, but the output attributes its checks to recordings outside the test set. TOTALS: passed,
the output names no session (oracle sweeps, or tests that print only totals), so the table cannot show which
sessions contributed. "Sessions with checks" counts sessions whose own output lines report checks; a test that
lists its sessions and then prints only a total shows 1/18 (`swing_motion_shadow`).

## 2026-10-01 02:10 — Run 1: commit 8f200c1 (01:36), test set of 01:36 (18 sessions)

Build: `build-verify/` from the working tree at 8f200c1 (clang, Release, the top-level flags
`-ffp-contract=off -mavx2 -mno-fma -O2`). `ctest -V -j 6`: 60 of 65 passed, 1883 s. Log
`data/scratch/testset-verify/run1.log`, table `data/scratch/testset-verify/table.json`.
Test set: the 18 sessions recorded 00:50-01:36 with the union of the 22:58 specs
(`data/recordings/testset/union.spec`, `summary.json` `sessions_failed` empty).

FAIL 5, OTHER 5, TOTALS 10, VERIFIED 45 of 65.

| Test | Verdict | Checks on test set | Mismatches | Sessions with checks | Notes |
|---|---|---|---|---|---|
| abilities_charge_jump | VERIFIED | 308975 | 0 | 18/18 |  |
| abilities_dive | VERIFIED | 44566 | 0 | 18/18 |  |
| abilities_slingshot | FAIL | 2268 | 504 | 2/18 | mismatches in abilities_ground 267, zip_wall 237 |
| abilities_swing_corner | VERIFIED | 114402 | 0 | 18/18 |  |
| anim_swing | OTHER | 0 | 0 | 0/18 | 133689 checks not on the test set: dev/anim3-fall_rt130 |
| anim_vars | OTHER | 0 | 0 | 0/18 | 287040 checks not on the test set: dev/anim2-swing_jump_chain |
| anim_zip | OTHER | 0 | 0 | 0/18 | 1562 checks not on the test set: dev/anim3-fall_rt130 |
| attach_oracle | VERIFIED | 261364550 | 0 | 18/18 |  |
| attach_rec | VERIFIED | 12754182 | 0 | 18/18 |  |
| camera_cfg | VERIFIED | 61693 | 0 | 18/18 |  |
| camera_chain | VERIFIED | 185459 | 0 | 18/18 |  |
| camera_ctrl | VERIFIED | 326645 | 0 | 18/18 |  |
| camera_follower | VERIFIED | 184635 | 0 | 18/18 |  |
| camera_frame | FAIL | 441386 | 2 | 18/18 | mismatches in zip_wall 2 |
| camera_integrate | VERIFIED | 185090 | 0 | 18/18 |  |
| camera_mods | VERIFIED | 132921 | 0 | 18/18 |  |
| camera_mover | VERIFIED | 61693 | 0 | 18/18 |  |
| camera_position | FAIL | 185101 | 1 | 18/18 | mismatches in zip_wall 1 |
| camera_step | VERIFIED | 194614 | 0 | 18/18 |  |
| camera_stick | VERIFIED | 61693 | 0 | 18/18 |  |
| camera_swingcam | VERIFIED | 592067 | 0 | 18/18 |  |
| camera_tfacing | VERIFIED | 150909 | 0 | 18/18 |  |
| camera_turn | VERIFIED | 61693 | 0 | 18/18 |  |
| gta_io_norm | OTHER | 0 | 0 | 0/18 | 173568 checks on the GTA set (tests/gta/testset.txt) |
| gta_mbr_set | OTHER | 0 | 0 | 0/18 | 287296 checks on the GTA set (tests/gta/testset.txt) |
| launch_enter | VERIFIED | 133116 | 0 | 4/18 |  |
| launch_flight | VERIFIED | 1182 | 0 | 4/18 |  |
| launch_motion | VERIFIED | 1656 | 0 | 4/18 |  |
| launch_select | VERIFIED | 63274386 | 0 | 18/18 |  |
| launch_tm | VERIFIED | 269043 | 0 | 18/18 |  |
| launch_velocity | VERIFIED | 130 | 0 | 4/18 |  |
| math_oracle | TOTALS | 0 | 0 | 0/18 | 2299441632 inputs, oracle sweep (no recordings) |
| math_rec | VERIFIED | 19675226 | 0 | 18/18 |  |
| smoke_dt | FAIL | 0 | 0 | 0/18 | aborted: `no frame 3132 in testset/peter_zip_wings` |
| state_air_exit | VERIFIED | 1749977 | 0 | 18/18 |  |
| state_air_motion | VERIFIED | 2288845 | 0 | 18/18 |  |
| state_fall_enter | VERIFIED | 12880 | 0 | 18/18 |  |
| state_fall_proc | FAIL | 384108 | 4 | 18/18 | mismatches in low_swings 1, swing_dive 1, swing_jump_chain 1, zip_wall 1 |
| state_fall_update | VERIFIED | 748316 | 0 | 18/18 |  |
| state_init_vel | VERIFIED | 179 | 0 | 18/18 |  |
| state_release | VERIFIED | 79366 | 0 | 18/18 |  |
| state_swing_enter | VERIFIED | 4655 | 0 | 18/18 |  |
| state_swing_exit | VERIFIED | 422993 | 0 | 18/18 |  |
| state_swing_jump | VERIFIED | 4347 | 0 | 17/18 |  |
| state_swing_onexit | VERIFIED | 4227 | 0 | 18/18 |  |
| state_swing_proc | VERIFIED | 9959 | 0 | 18/18 |  |
| state_swing_start | VERIFIED | 33006 | 0 | 18/18 |  |
| state_swing_update | VERIFIED | 45604 | 0 | 18/18 |  |
| state_transition_fall | VERIFIED | 50495 | 0 | 18/18 |  |
| swing_motion | VERIFIED | 5221811 | 0 | 18/18 |  |
| swing_motion_oracle | VERIFIED | 5392673 | 0 | 18/18 |  |
| swing_motion_shadow | VERIFIED | 10739742 | 0 | 1/18 | prints only a total after listing the 18 sessions |
| swing_motion_variants | VERIFIED | 83445413 | 0 | 18/18 |  |
| swing_physics | VERIFIED | 5153252 | 0 | 18/18 |  |
| swing_physics_oracle | VERIFIED | 5153252 | 0 | 18/18 |  |
| swing_shadow | VERIFIED | 1495159989 | 0 | 18/18 |  |
| zip_check | TOTALS | 0 | 0 | 0/18 | 20112 checks, only totals printed |
| zip_driver | TOTALS | 0 | 0 | 0/18 | 4317 checks, only totals printed |
| zip_enter | TOTALS | 0 | 0 | 0/18 | 2421 checks, only totals printed |
| zip_exit | TOTALS | 0 | 0 | 0/18 | 730 checks, only totals printed |
| zip_motion | TOTALS | 0 | 0 | 0/18 | 26883 checks, only totals printed |
| zip_oracle | TOTALS | 0 | 0 | 0/18 | 8000900 checks, oracle sweep |
| zip_probes | TOTALS | 0 | 0 | 0/18 | 168096 checks, only totals printed |
| zip_target | TOTALS | 0 | 0 | 0/18 | 5510051 checks, only totals printed |
| zip_td | TOTALS | 0 | 0 | 0/18 | 506 checks, only totals printed |

Failures and gaps, with owner:

- `abilities_slingshot` (abilities): every charge frame, `port calls in_down, recording has no more calls`.
  The union spec has `in_down` only with swing corner's callers filter (0x111a870-0x111affe), so the slingshot's
  own 0x13129f0 calls are not recorded. Already fixed in the test by 9859499 (01:49, after this build) and the
  slingshot callers added to `abilities_slingshot.spec` for the next re-record.
- `camera_position`, `camera_frame` (camera-port): one frame, zip_wall frame 4502. FollowCameraMover
  mv+0x30c..0x320 (two vec3): port (-1.1e-07, 0.15, -2.5) and (-1.1e-07, -0.75, -3.0), game (-0.00887, 0.15143,
  -2.46449) and (-0.00887, -0.72410, -2.95089); camera translation follows (248.040 vs 248.043). The port has
  round values where the game has a partly blended one, so a blend that starts on that frame is missing.
- `state_fall_proc` (state-port): `HeroStateFall_OnEnter` anim_request graph +0x74 got 0x300, want 0x304, once
  each in low_swings (frame 6925), swing_dive (7675), swing_jump_chain (6882), zip_wall (6440).
- `smoke_dt` (lead owns the reader, msm2-harness the recorder): peter_zip_wings has a `hero_update` call at
  frame 3132 and frame records from 3133. The other 17 sessions start their calls on their first frame record.
  The recorder enabled call recording before writing the first frame record.
- anim_swing, anim_vars, anim_zip (no current owner on the board; anim-blend nearest): `anim_vars` reads only
  `dev/anim2-swing_jump_chain`; `anim_swing` and `anim_zip` list the test set and dev/anim* sessions and print one
  total, so it is unknown whether the test set contributed any checks. `anim_varwrite` and `anim_q28cc260` are
  never called in the test set (lead's coverage list).
- zip_* (zip-port): the tests iterate only the test set (`ts::testset`) but print only totals. Not a failure; a
  per-session line (`<test> <session>: N checks, M mismatches`) would let the table show coverage.
- launch_velocity/motion/flight/enter (launch-port): checks in 4 of 18 sessions, the sessions with launches.

## 2026-10-01 02:20 — Anim tests on the test set alone; recorder start cause

- The anim binaries from run 1, run with a recordings root that holds only `testset/` (symlink in
  `data/scratch/testset-verify/tsonly/`, so their `dev/anim*` scan finds nothing): `anim_swing` 9 checkers,
  102,788 checks, 0 mismatches (11,401 calls per driver, 11,580 for vars); `anim_zip` `anim_zip_vars` 296 and
  `anim_dive_pitch` 687 checks, 0 mismatches. Logs `data/scratch/testset-verify/tsonly_anim_*.log`.
- `anim_vars`: 0 checks on the test set. `vars_test.cpp` skips any session whose spec has a `callers` filter on
  `anim_setvar` or `anim_varwrite`; the test-set `anim.spec` has one, so the test runs only on
  `dev/anim2-swing_jump_chain`.
- `smoke_dt` cause: `harness/hook/src/recorder.cpp` `rec_start()` sets `g_active` in the middle of a frame, and
  `rec_call()` records calls with the current `g_frame` before `on_frame_tick()` writes the first FRAME record.
  Proposed to msm2-harness: activate in `rec_frame()` right before the first FRAME record.

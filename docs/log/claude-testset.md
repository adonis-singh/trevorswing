# claude-testset log

Workstream: record a fresh MSM2 test set with the current spec union and run the differential verification on it.

## 2026-10-05 — testset.1005-0709 and run15

- Recorded from main `c403445d7` (specs committed at HEAD, wallrun.spec TransitionWallRunInnerCorner hooks included) with
  `harness/record_testset.py` on msm2b as owner msm2-harness (the tool's fixed owner), detached in tmux under
  `systemd-run --user --scope --slice=swarm.slice`. 34 sessions, 19 Miles/15 Peter, all state checks pass,
  75,610 frames, 214.79 GB (`du` 203 GB), 57 specs/2788 hooks (306 never called, 41 dump labels never readable; run on
  `testset.1004-0159`: 2769/288/44). Called: zip_aim_upd 1269, dv_held 34960, dv_holdtime 214, rn_sendupd 3354,
  pr_motion 350, wrx_tm_wrmove 8303. Retries: air_tricks 2, corners_turns 2, peter_swing_launch 2, peter_wallcrawl 3,
  peter_zip_wings 3, point_launch 2, swing_dive 3, web_wings 2 (state minimums or water; pads are not deterministic).
- First start (03:34 from `ac824e1f6`) was stopped after 3 sessions: it predated the wallrun.spec inner-corner hooks of
  `1b703e47a`; restarted from `c403445d7`. Network drops (twice ~7 min) did not touch the detached run.
- swing_dive failed 9 tries in a row with `OSError: image file is truncated`: `msm2.shot` reads a gamescope PNG 0.2 s after
  it first has a size and the machine ran at load average 13-48 (other agents' tests). No repo file was changed; the run
  was resumed with `data/scratch/claude-testset/record_patched.py`, which wraps `msm2.shot` to wait until the PNG decodes,
  under a `data/locks/quiet` window owned by msm2-harness. The harness owner should fix `shot()`.
- `tests/testset.txt` already listed the same 34 names; publish switched the `testset` link to `testset.1005-0709`.
- Run15: `tools/verify_run.sh a91c7fd36ae29d0f7a6339d0b66cfb37cde0ee67 4` (07:13-12:46, 9486 replays + 618 once).
  Table `data/scratch/testset-verify/a91c7fd/table.txt`, results.json, runs/. Registry now has 897 tests (run14: 499).
  Totals 76,308,238,499 checks / 497 mismatches (run14 75,829,271,896 / 191,187): 182 DIFFPASS, 80 PARTIAL, 4 FAIL, 368 ZERO,
  263 ONCE (run14 179/71/9/108/132). DIFFPASS 19,988,264,285 checks, PARTIAL 1,475,071,956, FAIL 6,832,015 (497 mismatches),
  ONCE 54,838,070,243.
  FAIL: animgraph 165,634 checks/374 mismatches (21 of 34 sessions fail or partial; beam_launch: root deltas of hero classes
  2/3 bit-exact, max |dt| 20.19 m, 1 failed; peter_air_tricks: 6 entity joints failed), zip_host 5,509,706/123 (web_wings
  `[zip_host_aim]` frame 4113 native aim output first difference at byte 0x25; 14 sessions partial), launch_proc 1,156,675/0
  (beam_launch rc 134 after `frame 4614: 0x28ccbe0 clip root motion not recorded`), population_cycle_boot_oracle (once,
  rc 134, `boot: external callback already bound`).
  Changed vs run14: abilities_dive and camera_host FAIL -> DIFFPASS; state_run and state_dodge_config FAIL -> PARTIAL;
  msm2_hero_test and msm2_renderer_test FAIL -> ZERO; launch_insert PARTIAL -> DIFFPASS; population_cycle_boot_oracle
  ONCE -> FAIL; freerun_candidates/score/search_oracle and ledge_build/ledge_query_oracle DIFFPASS -> PARTIAL.
- Second set from main `8d85c4392` (adds anim.spec, aim_mode.spec, melee_ground.spec hooks), started 12:55 on msm2b under a
  quiet window. At 14:13 it was stopped at the coordinator's request (the quiet window blocked other agents): game stopped,
  msm2b and quiet locks released. `data/recordings/testset.new` holds abilities_ground, air_tricks (3 tries; water twice),
  beam_launch, corners_turns, fall_rt100, fall_rt130 passed, air_dodge failed 3 tries (TraversalDodge 2/1/0 of 3; the
  end-of-run retake round redoes it), fall_rt150n partial (redone on resume). `spec_blobs.json` pins the run's specs. The
  run resumes at 01:00 on 10-06 (tmux claude-rec-night runs `data/scratch/claude-testset/overnight.sh`); then
  `tools/verify_run.sh <head build> 4` on it.

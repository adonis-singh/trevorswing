# lead

## Handoff

- Role (swarm, since 2026-10-01 01:40): guidance on `swarm/board.md`, evidence review, `PROGRESS.md` and
  `PENDING.md` upkeep, HEAD build health.
- HEAD build health: `tools/headcheck.sh [rev]` builds the commit in a detached worktree
  (`data/scratch/headcheck/src`, build in `.../build` clang all targets and `.../build-mingw` for
  TrevorSwing/TrevorSwingCore). `tools/headcheck_loop.sh` runs in tmux `lead-headcheck`, checks HEAD every
  5 min and posts on the board only when PASS/FAIL flips; history in `data/scratch/headcheck/history.log`.
- Coverage: hooks never called in the 18-session set, by owner, posted on the board 10-01 ~02:00 (from
  `data/recordings/testset/summary.json`).
- No game lock held.
- Host camera: camera-port owns it (claim 02:52; my 02:45 claim withdrawn at 03:36). My survey and probe in
  `tests/camhost/` are handed to camera-port.
- Fixed state-port's missing CMake line (4474ba9) when HEAD had not linked for 24 min.
- Memory rule (user, 06:40): one heavy test at a time. `tools/heavy.sh <cmd>` = machine-wide flock
  `data/locks/heavy.lock` + MemAvailable >= 16 GB; testset-verify's runner uses it.
- headcheck takes `data/locks/headcheck.lock` and configures with `CMAKE_CXX_SCAN_FOR_MODULES=OFF` (68a4a33):
  ninja 1.13.2 asserted in dyndep scanning and gave false FAILs at 06:57.
- GTA crashes in ported air (05:35, 06:00): ASan/UBSan tse_game from HEAD (`data/scratch/lead/asan`, its own
  worktree) is clean on corners_turns and 6 roof-edge falls, and 64 KB of stack is enough; asked gta-host for a
  crash handler that logs the RVA.
- Spawned engine-ambient (07:22) for Phase 2 row 6 into state-port's slot.
- GTA plugin crashes, root cause (10:45): mingw-gcc aligned ymm spills on the 16-byte Win64 stack (#GP, addr -1).
  Fixed in 108ef68 with `-Wa,-muse-unaligned-vector-move` for MINGW (0 aligned vector moves in the core).
- Memory: swarm.slice (user, 10:14; now MemoryHigh 40G / Max 44G). heavy.sh waits on slice headroom
  (memory.high - anon), 92ba4af.
- Fall handover side-by-side: config `gta/harness/sbs/fall_rt170.{json,pad}` (024f2be); waiter in tmux
  `lead-sbs-fall` (`data/scratch/lead/sbs_fall.sh`, log `data/scratch/lead/sbs_fall.log`); render with
  `sbs_host.py render <session> sbs/fall_rt170.json`.

## 2026-10-01 01:55

- Rewrote `PENDING.md` from every handoff; progress entry 01:55; headcheck PASS at 30ba592 (68 test
  executables, engine, mingw plugin).

## 2026-10-01 20:55

- Peter fall into swing: `harness/pads/testset/peter_fall_rt140.pad` (RT at script 140; RT 170 lands Peter on a
  lower roof first), session `harness/testset/peter_fall_rt140.json`, side-by-side `gta/harness/sbs/peter_fall_rt140.json`
  over dev/peter_fall_rt140. Test set 1001-1957 still names it peter_fall_rt170.
- Renders, including the fall side-by-side, are sidebyside's since the user's 20:20 restructure; the lead no longer
  takes the gta5 lock. The GTA host is swing-host's alone.
- PENDING status rule: traversal rows read 'ported (tests verified; Feel pending)' until the user accepts the
  row's side-by-side; a row whose tests fail on the current set is plain 'ported' with the sessions named.
- Shared data files change format only under a new versioned name, landed with the reader in one commit.
- Commit with explicit paths (`git commit -m msg -- <paths>`); the index is shared.

## 10-01 23:45 peter_fall_rt140: host web zip at script frame 104

- peter_fall_rt140 host zip at script frame 104 (sbs-20261001-232441).
- MSM2 rec: frame 93 zip_tm_press(0x8eed688b, 0.2) = 1, then bc_consume(0xd69724b0) from 0x1110112 (HTM +0x2a8 TransitionGroundJump 0x110f620).
- Frames 102-114: JumpLocal_vf36 -> 0x111b670(flags 0, type 0x1c) -> press(0x8eed688b, 0.35) = 0 -> returns 0. zip_crest: held(0x28)=0, tm a90 = 0 -> 0.
- Host: seed swing_enter_jump at row 93 -> Ported::enter(s.jump) with a fresh input, no consume -> press at 93 within 0.35 s at 104 -> zip.
- Fix 0d5c76ed: seeded jump sets seedConsume_, step() consumes kActJump after the frame's input.
- Scripts: data/scratch/lead/{vf36_answers,crest_answers,press_consume,window_calls}.py

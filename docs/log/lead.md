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
- Host camera (claimed 02:45, offered to state-port / camera-port at 03:12): survey and probe in
  `tests/camhost/` (`camera_survey`, `camera_inputs_probe`; build with the top-level CMake), outputs in
  `data/scratch/lead/`. Findings and the suggested CameraWorld design are in the board post of 03:12. If
  nobody takes it, continue from there: HostCamera in `gta/plugin/src/msm2host/camera.{h,cpp}`, replay test
  `tests/camhost/camera_host.cpp` against `cam_final` on the 18 sessions.
- Fixed state-port's missing CMake line (4474ba9) when HEAD had not linked for 24 min.

## 2026-10-01 01:55

- Rewrote `PENDING.md` from every handoff; progress entry 01:55; headcheck PASS at 30ba592 (68 test
  executables, engine, mingw plugin).

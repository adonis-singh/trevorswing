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

## 2026-10-01 01:55

- Rewrote `PENDING.md` from every handoff; progress entry 01:55; headcheck PASS at 30ba592 (68 test
  executables, engine, mingw plugin).

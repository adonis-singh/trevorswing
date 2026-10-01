# perch-issue: HeroPerchTargeting sweep issue and target change update

## Handoff

State (10-01 04:00): ported; oracle 0 mismatches; recorded-session tests not run yet (lock queue).
- Port: `port/launch/issue.cpp`, `port/include/msm2/launch_issue.h` (commits 31e60c5, 1014206, 3aa7baf): 0x10c0f70
  IssueSweeps, helpers 0x1457040 SweepOrigin, 0x1458040 StepToward, 0x10bf850 AimSample, 0x10c1e40
  LiftSample, 0xf97c90 CustomLaunchPoint, 0x1457130/0x1457440/0x1457590/0x14578a0, 0x10c5520
  UpdateTargetChange, batch update tail ResolveFrame (0x10be6c0 / 0x10c59e0), 0x10c5a60 SetupTargeting,
  0x10c00d0 MarkupCandidates (ZipToPerchMarkup, MarkupQueries), SetupFrame (0x10be790 / 0x10c5a30),
  IssueFrame (0x10be550 / 0x10c5900), PerchTargetingFrame over a PerchWorld (all six query interfaces).
  HeroPerchTargeting ClassInfo 0xb221e50: +0x00 update 0x10be6c0, +0x10 setup 0x10be790, +0x20 issue 0x10be550.
- Oracle MarkupCandidates: 200,000 cases (134,259 records inserted, 30,426 cases with several), 0 mismatches;
  mutations (>= best, Adjusted operand order + facing NaN test) 3,526 / 124.
- Chained test `tests/launch/frame_test.cpp` (`launch_frame`, e8ced8d): carries the port's targeting through
  the three batch updates; lists the words written outside them (host inputs) and by the gather (resync
  point). Shared replays: `tests/launch/issue_replay.h`. Needs hooks ptf_* and pm_* (scratch spec).
- Build: port/launch/post.cpp (launch-port, uncommitted at 03:20) did not compile; `data/tmp/pi/link.sh`
  links launch_issue / launch_frame / the oracle against msm2port without it.
- Oracle `launch_issue_oracle` (tests/launch/issue_oracle.cpp): originals from the exe with only world
  queries / collision requests / messages patched to a fake world, random states. Default run (3 s):
  helpers 2,000,000 cases each, IssueSweeps 200,000 cases (708,492 records, 5,169,655 requests),
  UpdateTargetChange 200,000 (245,132 messages), SetupTargeting 200,000: 0 mismatches. Mutations (one
  operand order in AimSample, one step flag, one break copy target, one >= in setup): 329 / 12,621 /
  5,477 / 3,068 mismatches.
- Hooks: `data/scratch/perch-issue/perch_issue.spec` (moves to `harness/hook/specs/testset/` once a dev
  recording shows the four mid-function payload hooks in 0x10c5520 are safe). Merges with testset/*.spec
  (828 hooks, max 3 per address); shares launch-port's pb_comp/pb_comp2 by name (adds caller ranges).
- Test: `tests/launch/issue_test.cpp` (`launch_issue`).
- Recording: `data/tmp/rec_issue1.sh` -> dev/perch-issue-1 (point_launch pad, frame + launch + perch_issue specs).

- Build: post.cpp compiles since 12f2163; the shared CMake builds msm2port again (link.sh no longer needed).
- Host perch targeting (86bc85d): `gta/plugin/src/msm2host/perch.{h,cpp}` HostPerch (resolve, setup, hunter
  frame, issue; sweeps answered at issue time from World, read by the next resolve; STAND-INs in perch.h),
  tuning tool `gta/plugin/tools/perch_tuning.py` -> `data/gta/tuning/perch.tpt` (needs dev/perch-issue-1:
  pi_range/pi_angle/ptf_* hooks), check `tests/launch/perch_host_test.cpp` (target perch_host, LS roof edges,
  no collision). Not run yet: no tuning file.
- 0x11414b0 numeric part (6dda1d3, handed over by zip-port, they keep the file): ContextHead / ContextTail in
  `port/zip/webzip_context.cpp`. Consistency check on dev/launch-12 gt_gather view dumps
  (`data/tmp/pi/ctxhead_l12.cpp`): 3,518 frames, 0 differences, 115 side-plane frames; the XZ->3D blend
  weight is 0 on all of them. Difftest `tests/zip/zip_ctxnum_test.cpp` needs the dumps committed in testset
  zip.spec (0faf76b) and in the scratch spec (so dev/perch-issue-1 has them).
- The recorder died once with my earlier shell; restarted detached (setsid) at 03:36.

Next: on dev/perch-issue-1: launch_issue, launch_frame, zip_ctxnum (list file with the session name), then
perch_tuning.py and perch_host; move the scratch spec into testset/. Then HostZip/HostPerch wiring with zip-port
and swing-host (the view is the zip context +0x54).

## Notes

- 0x10c5520 is not a reset. Batch update per targeting: Resolve 0x10c4190, 0x10c5520(T, dt) (target id
  +0xfa0, TargetTime +0xfa4, PriorityPosted +0xfa8, messages 0xba97209d / 0xe6500e4c / 0xca101019 /
  0xbcb32d6a through 0x2a3eea0; while TargetTime < BreakTime the break limits are copied over the outer
  ones, including f70 -> f68 i.e. DownBreak -> DownInner, as in the binary), memset(T+0x1e8, 0, 0xbe0),
  Count = 0.
- Batch issue 0x10be550 / 0x10c5900: CollRequest init 0x2bcdee0(req, 5), 0x2bce000(req, 5, 1), exclusions
  0x2bd6cd0(req, processor+0x3bc) and 0x2bd6bc0(req, T+0x10), origin 0x1457040(view, F1e3||F1e4 ? 0.55 : -1),
  gather 0x10bfbd0, issue 0x10c0f70(T, &origin, &req), 0x2bd6b90.
- The debug byte r15b (0xb223da3 && (0x99e7b04 < 0 || == record index)) goes into an argument slot that
  0x1457130 / 0x1457440 / 0x1457590 never read; SweepFlags bit 4 is always 0 from this caller.
- Constants that are not their decimal values: 0x536b74c = 0x3e4cccce, 0x533aaf8 = 0x3e999998.

# perch-issue: HeroPerchTargeting sweep issue and target change update

## Handoff

State (10-01 04:15): perch targeting ported and host-verified; now porting the ZipToPointLaunch driver side
(claimed from launch-port at 04:03).
- Perch port: `port/launch/issue.cpp`, `port/include/msm2/launch_issue.h`: 0x10c0f70 IssueSweeps and helpers
  (0x1457040, 0x1458040, 0x10bf850, 0x10c1e40, 0xf97c90, 0x1457130/0x1457440/0x1457590/0x14578a0), 0x10c5520
  UpdateTargetChange, ResolveFrame (0x10be6c0), 0x10c5a60 SetupTargeting, 0x10c00d0 MarkupCandidates,
  SetupFrame (0x10be790), IssueFrame (0x10be550), PerchTargetingFrame over a PerchWorld.
- Oracle `launch_issue_oracle`: all 0 mismatches. Recorded on dev/perch-issue-1 (list data/scratch/perch-issue/
  dev1.txt): launch_issue 11,131,545 checks, launch_frame 13,242,752, zip_ctxnum 17,625, all 0 mismatches.
  perch_issue.spec is in testset/ (02d5e04) for the next re-record.
- Frame order: [TM resolve] update, LedgePathHunter update (0xfa24f0), setup, TM resolve, issue. Only
  +0xf98 LockDelay / +0xf9c Lock are written outside the chain (the launch state).
- Host `gta/plugin/src/msm2host/perch.{h,cpp}`: HostPerch::frame (resolve, hunter, setup, issue),
  resolvedTarget(frame) for HostLaunch, targeting() for the lock writes. STAND-INs in perch.h. Tuning
  data/gta/tuning/perch.tpt from dev/perch-issue-2 (`gta/plugin/tools/perch_tuning.py <out> <session>`);
  `perch_host` 1,294 of 1,294 LS scenarios get a target, deterministic.
- Range/angle lookup 0x107d590/0x107d480: override list [cfg+0x48]+0x530, region actors (none in LS),
  default list +0x510; entry with +8 == mode, else the last mode-0 entry. 1,844 of 1,844 recorded calls match.
- 0x11414b0 numeric part (zip-port's file): ContextHead/ContextTail in port/zip/webzip_context.cpp,
  tests/zip/zip_ctxnum_test.cpp. c1c0 false, floor -1e30 / id 0, lock true. XZ->3D blend weight 0 always.
- Driver side (in progress): `port/launch/driver.cpp`, `port/include/msm2/launch_driver.h`: CheckExits
  (CheckTransitions 0x13a5ae0 up to the launch jump block) and PathBlocked 0x13aa810 behind ExitQueries.
  Test `launch_driver` (tests/launch/driver_test.cpp) replays pl_check with the callee hooks of
  harness/hook/specs/testset/launch_driver.spec (uncommitted until dev/perch-issue-3 shows every hook
  installs; data/tmp/rec_issue3.sh, log data/scratch/perch-issue/rec3.log). Driver RE notes below.
- Build: when msm2port does not build because of someone else's file, build the test object with ninja and
  link it by hand against build/port/libmsm2port.a and build/tests/libtsrec.a (data/tmp/pi/).

Next: launch_driver on dev/perch-issue-3, commit launch_driver.spec; then port Update 0x13aa320, PathClear
0x13a9b50, ExitProbe 0x13ab030, the batch B dodge sphere, 0x13abba0, 0x13aae70, OnExit 0x13a6ba0.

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

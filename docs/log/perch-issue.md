# perch-issue: HeroPerchTargeting sweep issue and target change update

## Handoff

State (10-01 04:20): ported; oracle and recorded-session tests 0 mismatches on dev/perch-issue-1; not on the
test set yet (perch_issue.spec committed to testset/ at 02d5e04, waits for the next re-record).
- Port: `port/launch/issue.cpp`, `port/include/msm2/launch_issue.h`: 0x10c0f70 IssueSweeps and helpers
  (0x1457040, 0x1458040, 0x10bf850, 0x10c1e40, 0xf97c90, 0x1457130/0x1457440/0x1457590/0x14578a0), 0x10c5520
  UpdateTargetChange, ResolveFrame (0x10be6c0), 0x10c5a60 SetupTargeting, 0x10c00d0 MarkupCandidates,
  SetupFrame (0x10be790), IssueFrame (0x10be550), PerchTargetingFrame over a PerchWorld.
- Oracle `launch_issue_oracle` (tests/launch/issue_oracle.cpp, originals from the exe on a fake world): all
  0 mismatches, mutations caught. MarkupCandidates oracle 200,000 cases, 0 mismatches.
- Recorded tests on dev/perch-issue-1 (list file data/scratch/perch-issue/dev1.txt):
  launch_issue 11,131,545 checks; launch_frame (tests/launch/frame_test.cpp, d46ac4e: update, setup, issue
  and the launch TM's resolves 0x10c0f10 chained) 13,242,752 checks; zip_ctxnum 17,625 checks; all 0
  mismatches. Only +0xf98 LockDelay / +0xf9c Lock are written outside the chain (the launch state).
- Frame order per frame: [TM resolve] update, LedgePathHunter update (0xfa24f0), setup, TM resolve, issue.
- Host (gta/plugin/src/msm2host/perch.{h,cpp}): HostPerch::frame (resolve, hunter, setup, issue; sweeps
  answered at issue time), resolvedTarget(frame) for HostLaunch, targeting() for the lock writes. STAND-INs
  in perch.h (SphereOk, LedgeSnap, hit kind 0, no message listener). Tuning `gta/plugin/tools/perch_tuning.py`
  -> data/gta/tuning/perch.tpt needs the range/angle list dumps: dev/perch-issue-2 (data/tmp/rec_issue2.sh,
  queued for the msm2 lock, log data/scratch/perch-issue/rec2.log) or the next test set. Then run
  `perch_host` (tests/launch/perch_host_test.cpp).
- Range/angle lookup 0x107d590/0x107d480: override list [cfg+0x48]+0x530, region actors (none in LS),
  default list +0x510; in a list the entry with +8 == mode, else the last mode-0 entry.
- 0x11414b0 numeric part (6dda1d3, zip-port's file): ContextHead/ContextTail in port/zip/webzip_context.cpp,
  difftest tests/zip/zip_ctxnum_test.cpp, dumps in testset zip.spec (0faf76b). Host inputs: c1c0 false
  ([cache+0x1c0] is 0 on all 3,525 perch-issue-1 frames), floor -1e30 / id 0, lock true with no locks.
  The XZ->3D blend weight was 0 on every recorded frame so far.
- Build: when msm2port does not build because of someone else's file, build the test object with ninja and
  link it by hand against build/port/libmsm2port.a and build/tests/libtsrec.a (data/tmp/pi/).

Next: perch.tpt + perch_host after perch-issue-2; launch_issue/launch_frame/zip_ctxnum on the re-recorded
test set; HostPerch/HostZip wiring with zip-port, swing-host and launch-port (the view is zip ctx +0x54).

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

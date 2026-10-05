# claude-testfail log

Workstream: the seven Phase-1 labels that failed in Run14 (d52d622, testset.1004-0159, 34 sessions):
abilities_dive, animgraph, camera_host, launch_proc, state_dodge_config, state_run, zip_host.
Original Run14 logs stay under data/scratch/testset-verify/d52d622; mine are under data/scratch/claude-testfail.

## Handoff

- Rerun on main 07ff5275c (data/scratch/claude-testfail/main-07ff527, tools/verify_sessions.py --no-once, all 34).
- Fixed in tests (branch claude-testfail): state_run replay env, state_dodge_config coverage reporting.
- Merged as e7ada41db; verified there on all 34 sessions (data/scratch/claude-testfail/main-e7ada41).
- Remaining: capture gaps listed below need the next daily test set (specs already merged); animgraph numeric.

## 2026-10-05 02:16 — The seven labels on current main 07ff5275c

| label | Run14 (d52d622) | main 07ff527 | first remaining failure, class |
|---|---|---|---|
| camera_host | FAIL 3,662,771/175,942 | DIFFPASS 34/34, 3,662,771/0 | fixed on main by 0af649b10 (selector roles) |
| zip_host | FAIL 5,761,645/380 | PART 34/34, 5,761,645/0 | zip_host_aim 0 checks: hook zip_aim_upd 0x11618c0 (zip.spec, 51af4bbde) absent from the set; capture gap |
| abilities_dive | FAIL 95,001/7,790 | FAIL 95,071 checks, 1 per session | "Fall Held callers383c/3867 unavailable": dv_held callers 12d383c-12d3868 (abilities_dive.spec, 44c7b1831) absent; capture gap. No numeric mismatch |
| launch_proc | FAIL 1,378,712/0+139 | FAIL 1,883,805/32 (beam_launch) | "motion graph-root velocity input missing": pr_motion `pre gvel [[rcx+0xf0]+0x50]+0x54c 12` (launch.spec, 9a63e5d13) absent; capture gap. 28 sessions have no launch (EMPTY) |
| state_dodge_config | FAIL 2,499/33 | same | test defect: a session without AirDodge calls got a synthetic frame-0 "coverage" mismatch |
| state_run | FAIL 845,075/5,242+134 | FAIL 1,012,574/1,156 | test defects (below) plus capture gaps |
| animgraph | FAIL 52,310/1,800 | FAIL 54,704/2,045, 28 sessions | numeric: entity joints, fall mode events, sync windows; open |

## 2026-10-05 02:50 — state_run replay env fixes (5d2792570)

Uncapped diff dump (scratch patch diffdump.patch) on all 34 sessions found three test-env defects:
- driver +0x138 bits 0/1: TimersStarted calls 0x119f570 / 0x119f540 (set [cache+0xd0]+0x744 bit 0 / 16 and the
  driver bit when [cache+0xd0] exists), TimersEnded 0x11a12d0 / 0x11a12a0 and BaseExit 0x119f330 clear them. The
  env consumed the calls but did not apply the driver bits. Found by raw call scan: RunEnter 0x1302a14/0x1302a1c,
  RunFrame 0x1309776/0x130977e.
- ActorXform answered every read with the call's last rn_xform; the actor moves inside RunFrame (zip_back frame
  5996: transform changes after the processor message), so RunInput's straight blend (+0x258/+0x25c) took the
  wrong branch. Now the latest rn_xform recorded before the next unconsumed kid.
- Exit driver +0x34: the component's slot in the engine's active-component list, moved when 0x29ba570
  deactivates another component (0x29bd730 drift release calls it). Taken from the recording as air_onexit does;
  16 moves, always to a lower slot.
After: 1,012,574 checks; every remaining mismatch is a capture-gap marker: 1,073 "recording lacks update
packet/type inputs" (rn_sendupd `pre packet rdx 0x438`, `pre type [rdx] 0x2c8`, `pre clock img+0xc10e6e0 8`,
ground_move.spec 6aa5dbc15/f128e9c8b) and 15 "recording lacks avoidance points" (swing_jump_chain 6476+, 17-19
points need 612-684 B, recorded 576; points bound 0x900 from 1e2cd173c). 0 numeric differences. swing_kick
PASS; peter_wallcrawl, peter_charge_jump, peter_slingshot have no Run calls.
Host defect (not fixed here): gta/plugin/src/msm2host/run.cpp TimersStarted/TimersEnded are STAND-INs.

## 2026-10-05 02:55 — state_dodge_config (ac15f2fed)

Sessions without AirDodge calls have no checks (verifier EMPTY) instead of a synthetic mismatch; calls whose hook
lacks the entry dump fail explicitly. air_dodge 2,466/0 PASS (274 entries, all "fromAir"; strafe and away entries
are never exercised by the set). Label PARTIAL 1/34: only air_dodge dodges.

## 2026-10-05 03:40 — Merged main e7ada41db, all 34 sessions

camera_host DIFFPASS 3,662,771/0. zip_host PARTIAL 5,761,645/0 (aim 0 checks). state_dodge_config PARTIAL
2,466/0 (1 PASS, 33 EMPTY). state_run FAIL 1,012,574 checks, 1,088 gap markers only (swing_kick PASS, 3 EMPTY).
abilities_dive FAIL 95,071 checks, 36 coverage-only (34 Held, 2 HoldTime). launch_proc FAIL 1,883,805 checks,
32 beam_launch gvel gaps (5 PASS, 28 EMPTY). animgraph FAIL 54,704/2,045 (6 PASS).

animgraph notes (not fixed): every session's hero graph is advanced twice a frame (flags 0x1 on a worker,
0x203b on the main thread); 11-30 early frames per session advance with flags 0x3c (bit 4 only: 0x28d4560's
retained-tree phase shift through 0x28dbb30 and 0x291f4a0, not ported, counted "unsupported"). Fall mode events
differ by generation frame, e.g. hitches port 4719 vs native fme_event at 4722 (generated 4721); entity joints
diverge in runs of frames (fall_rt130 4334-4370, sign flips in element 8). Owner: anim-blend.

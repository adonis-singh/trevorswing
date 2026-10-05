# claude-wallrun

PENDING row "Wall run" (was swing-port's). Worktree data/worktrees/claude-wallrun, scratch data/scratch/claude-wallrun.

## Handoff

- Done: the steering assistant (component 0xb1f4dc0) ported with an exe oracle and a recorded test, hosted in
  HostWallRun; InPhase 0x3673dc0 and the TM assist bits hosted from their sources; TryAnimToVaultable shown
  unreachable in Los Santos. Snapshot TSWR0008 (data/gta/tuning/wallrun.tswr8, TSWR0007 without the assistant).
  TransitionWallRunInnerCorner 0x1128a70 (was unported, host declined) ported, oracle, recorded test on
  dev/claude-wallrun-ic1, hosted; the probe basis now carries the move stick (lane fan B was never issued on the
  host). wallrun.spec: wrx_tm_wrmove inputs + wric_* hooks for the next test set.
- Left (host, outside this row's own code): HeroMoverManager lifts are not hosted (port/mover/lift.cpp exists):
  the wall states' Feet / ManagerFeet / ManagerVelocity (+0xd24) and the assistant's +0xd24 / +0xd98 stand in. The
  MSM2 mover wall attach 0x119f190 (MovingSurfaceRider attach to the wall's entity) needs wall hits with entity
  handles and transforms for vehicles. WallRunOnEvent 0xd6f66c29 is not posted. TryRun / TryIdle from the wall run
  decline (TransitionRun 0x1103340 / TransitionIdle 0x1103080 are ported and hosted in HostGround, not reachable from
  HostWallRun). RootHold (graph +0x48 bit 1) in RangedEntry. Sounds, rumble.
- No game lock held.

## 2026-10-05 What the row lacked

- Run14 (d52d622, testset.1004-0159): every wall run test 0 mismatches. wallrun_replay DIFFPASS 34/34; the sub-state
  replays PARTIAL: states/statecounts (harness/states.py --count) show that every session with 0 checks has 0
  entries of that state, and every session with entries has checks (scratch statecounts.txt; topmount 8 entries in 6
  sessions, cornersling 3/3, rangedentry 2/2, animto 9/5, cornerhook 11/9, leap 16/9, animentry 7/6, idle 14/4,
  toledge 9/7, jump 2/2, WallRunMove 259/26).
- Unported: SyncRelativeAnim and its TM entry TryAnimToVaultable 0x112a780. Host stand-ins: steering assistant
  (snapshot bytes, f364 forced 0), InPhase false, HMM feet / velocity, mover wall attach, event, assist bits.

## 2026-10-05 Steering assistant ported, hosted

- port/wallrun/assist.cpp, msm2/wallrun_assist.h; the component layout in gen_layout.py (ASSIST 0x378 with the
  candidate and sweep records; the generator also gets the hand-added WallRunMover f70, WallRunProbe wall_handle and
  top_gap so it reproduces the header). docs/re/wallrun.md "WallRunSteeringAssistant".
- wallrun_assist_oracle: phase 0 0xf64e80, phase 3 0xf64f10, vf0 0xf64d70, wake 0xf65ad0 vs the exe, 200,000 cases
  each, 1,600,000 checks, 0 mismatches. Mutants 16/22; survivors equivalent (side weights never NaN/negative, gaps
  never NaN, the first normalize's sum order with one NaN at most). Exact cases (whole-metre heroes, axis boxes at
  dyadic offsets) were needed for the four boundary mutants.
- wallrun_assist_replay on testset.1004-0159: 152,251 checks, 0 mismatches (26 sessions with wall runs; the 8
  without have no reads). Every Motion read: nothing issued, the pull recomputed from the records (or the cleared
  block), the copy recomputed, and the copied vel_dir / normal equal the driver's +0x240 / +0x350 after the previous
  frame's batch. So phase 0 runs before the states and phase 3 after them. 0 candidates on every read.
- Host: phase 0 in hunterFrame, phase 3 in probeFrame, sweeps on World::sweep, wake when the probe's wall state turns
  on, no database entries. wallrun_host 123/0 (new: collects on every wall frame, nothing over the plain face, the up
  sweep meets the overhang, a one-sided overhang pulls the run to the clear side).
- InPhase 0x3673dc0 = graph NearEnd(0, 0) (+0xa0 bit 0 set on the host, +0xa8 bit 0 layer 0's clip ended, as
  Ported::CharacterByte). AssistLocked 0x1138980 / AssistSelector 0x11389b0 / AssistHeld 0x1138df0 are TM +0x7ff bit
  5 / bit 2 / +0x802 bit 7 (all 0 in every recorded call); AssistActive 0x1138d30 is game setting 0x59 (off).
- TryAnimToVaultable: both its inputs come only from the sphere database 0x99e9e78 (docs/re/wallrun.md); LS has no
  entries, so false is exact. SyncRelativeAnim / AnimToVaultable are not ported (unreachable, 0 entries recorded).

## 2026-10-05 Inner corner ported, hosted

- TransitionWallRunInnerCorner 0x1128a70 (TM +0x5e0) was neither ported nor listed: the host answered false, MSM2
  takes it 10 times in 6 sessions of testset.1004-0159 (wrx_tm_wrmove true; scratch tmexits_all.txt).
- port/wallrun/innercorner.cpp, msm2/wallrun_innercorner.h (with the swing camera reset 0xf74430). Oracle
  wallrun_innercorner_oracle: 200,000 cases, 1,000,000 checks, 0 mismatches; mutants 21/30, 9 equivalent.
- wallrun.spec: wrx_tm_wrmove gets its inputs (normal, vel_dir, TM +0x710..+0x77f, +0xab4..+0xac7, now; post
  +0xab4..), new wric_fan / wric_ray / wric_hitpos / wric_var / wric_cam (callers 1128a70-112923b). The request is
  SSM_RequestState's (every caller). Hook call counters are per hook: the replay orders calls by record position.
- dev/claude-wallrun-ic1 (msm2 lock 03:29-03:34, abilities_ground pad, frame + state + wallrun.spec, 10,775 frames):
  wallrun_innercorner_replay 1,968 checks, 0 mismatches (960 calls, 4 inner corners, 2 sharp, 6 rays); on it
  wallrun_replay 326,617, assist 17,300, helpers 9,781, cornersling 1,352, idle 9,725, all 0 mismatches.
- Host: HostWallRun::Impl::TryWallRunMove runs the port (fan B from HostWallProbe, World::ray, graph WallRun_Angle,
  HostCamera swingcam, TM fields); a granted request re-enters WallRunMove after OnExit. probeFrame now sets the
  basis' laneAngle / x84 from the move stick (0x144db50 at the start of 0xf56fe0); before, laneAngle 0 put the lane
  direction straight up and fan B was never issued. wallrun_host 126/0 (new inner corner box: the run turns onto
  the second face, frame 11, and climbs it).

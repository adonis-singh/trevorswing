# abilities: perch landing chain (MSM2 side)

## Handoff (10-03 03:00)

Row 10 ground locomotion (Run/Idle). Merged or queued: ground_move.spec, RunSpeed/RunFacing/RunMotion, RunFrame
(phase A), RunStick 0x1309840, RunAvoid 0x1306c60, RunWall 0x1306610, RunInput (speed table vf98 0x1302e50, called
by vf20 0x1302df0). Every Run port has an exe oracle at 1M cases, 0 mismatches, with mutants: RunFrame 19/19,
RunStick 31/31, RunAvoid 22/22, RunWall 16/16, RunInput 28/28 non-equivalent (equivalent survivors: unreachable
branches, NaN-free operands of commutative min/max). The Run oracles' special values include -NaN / -inf; that
found plain float adds in RunSpeed whose operands clang may swap (NaN sign), now sf.
state_run_frame_oracle runs the exe phase A with the real 0x1309840, 0x1306c60, 0x1306610, vf20/vf98, vf22, vf23.
Mutation script: data/scratch/abilities/ground/mut.py <oracle target> <mutants file> (old@new lines, \n escapes).
Since then: vf148/vf198/vf24 and vf140+0x1307f40 (RunPhaseEvents, state_run_phase_events_oracle) in RunFrame.
vf110 0x1304ca0 is the Run phase machine (not crowd). Ported so far, state_run_phase_oracle 1M/0, 16/16 mutants:
SetPhase 0x3676910, RunStopEnded vf190, RunGaitSwitch 0x1308390, RunWalkRunSwitch vf160, RunStopClip 0x1308250.
Then turn-around start 0x13084c0 and start vf170 0x1305c20 (+ 0x1301da0), oracle 1M/0, 33/33 non-equivalent
mutants (equivalent: exactly 45 deg is unreachable, Atan2 never returns float pi/4; |1-q| never equals 0.2f; NaN
order in the dot products only feeds comparisons). Then vf110 itself (RunPhaseStep): oracle 1M/0, 49/49
non-equivalent mutants. RunFrame now calls it (frame oracle with the exe vf110: 1M/0, call removal / move /
mover clear mutants caught); PhaseTimerAge is one RunStateEnv call. Then CheckTransitions vf28 0x1304730 and the
Update message 0x1307c20 (state_run_transition_oracle 1M/0, 43/43 non-equivalent mutants; TM requests are
RunTransitionEnv). The obstacle push 0xf31e30 is the path constraint 0xf31740, false in free roam: stays env.
Then phase B 0x130a1d0 (RunPhaseB, same oracle, 28/28 mutants). Then the Run processor 0xb248790 message handler
vf15 0x12ff8e0 (RunProcMessage, port/state/run_proc.cpp) with vf21 / vf22 / vf24 / vf28: state_run_proc_oracle
1M/0, 42/42 mutants. The swing oracle library patches 0x29ba730 and 0x2a3eea0 in every oracle; re-patch them.
Then vf23 0x1300360 (RunProcGraphVars) with lean vf20 and stop rate vf25: state_run_proc_oracle 1M/0
(exe vf23 with its real vf20 / vf21 / vf25), mutants 91 + 37 + 12, all non-equivalent caught. SpringStep's CRT
exp / pow reach a missing error handler with non-finite spring constants or dt: keep those finite in oracles.
Then vf26 / vf27 (slope), vf29 (turn, with AngleExpDecay 0x3113170 in port/math) and vf30 (pins), the exe's own
inside vf23: 1M/0, 57/57 non-equivalent mutants (equivalent: operand order of a two-term sum). vf31 / vf32 stay env
(AnimGraph_Request, shared config +0xd98). Then one env (RunProcEnv : RunProcGraphEnv; RunProcMessage calls
RunProcGraphVars) and one oracle, state_run_proc_oracle, running the exe vf15 with its real vf23. Then init vf10
0x12ff520, OnEnter vf11 0x12ff7a0, OnExit vf13 0x12ff6f0 and the event handler 0x1301e60 (RunProcInit / Enter /
Exit / Event) in the same oracle (six modes): 1M/0 (8M checks), 55/55 mutants. The Run processor is ported whole.
Then the Run driver's rest: refresh vf25 (RunRefresh), processor copy vf26 (RunSyncProc), activation vf10
(RunActivate, RunRestart for the Run-to-Run momentum globals 0xb248891 / 0xb248898), OnEnter vf11 (RunEnter; one
RunEnterData for the processor's and driver's OnEnter block) and OnExit vf13 (RunExit, RunNext): RunLifeEnv, modes
in state_run_frame_oracle, 400k/0 (3.6M checks), 150/150 mutants (phaseFlags fully random in activation; vf170's current-clip
path avoided in OnEnter as in the frame). Ground exits vf 0xd8 0x1304320 (RunGroundTransitions, RunGroundEnv; Run
vf37 0x13054f0 and 0x1307bd0 inside) and vf12 0x1302b90 (RunTransitions): state_run_transition_oracle 1M/0 (4M
checks), 42/42 mutants. The Run driver is ported whole. Idle is zip-port's.
Replay (10-03 01:00): ground_move.spec has the Run driver's engine callees as rn_* hooks (callers 0x12ff6f0-0x130a500)
and the memory they read on run_dmotion / run_denter / run_dcheck / run_dphaseb / run_dexit (cache slots, graph +0xa0,
avoid list, tracker, globals, restart globals). tests/state/run_test.cpp (state_run) replays RunMotion, RunFrame,
RunTransitions, RunPhaseB, RunEnter and RunExit from them in recorded call order. Tonight's set (old spec) has only
run_motion's callees: RunMotion on abilities_ground, air_dodge, air_tricks, corners_turns: 2,209 calls, 4,421
checks, 0 mismatches; one call needs rn_movervel. The replay found that SteerCfg is 0x107c820, then walk 0x107cfe0,
then sprint 0x107ccc0 (the port already used the right result). The rest needs a recording with the new spec
(dev session after the set ends, or tomorrow's set). Then the processor's callees (40 more rn_* hooks; state_run
replays run_paction / run_penter / run_pexit with ProcReplay). My own dev take was cancelled for the lead's combined
take after the set (msm2-harness, ~05:00; I asked for the peter_ground pad). The spec now also dumps the whole
speed enum table (574 entries, 0x900) and its count (enumn).
HostRun (10-03 02:10, bfee2dea): gta/plugin/src/msm2host/run.{h,cpp} runs the whole Run (driver + processor) on
the host graph and mover; gta/plugin/tools/run_tuning.py writes data/gta/tuning/run.tsrn (TSRN0001) from a
ground_move.spec recording; tests/host run_host (flat floor: forward, sprint, turn, stop; checks in its header)
builds but has no add_test until run.tsrn exists (needs the take). Smoke run on a scratch tsrn (real gm_* configs,
zero table): no host query throws, the turn ends facing the TM's world stick, the stop requests Idle 3 frames after
the release, two runs equal. 0x28db0d0 was reached: PinValue = HandleInstance + SetInstanceFlag (the same exe
function). Every RunHost exit is a TM request whose TM function checks its own conditions (TransitionFall unforced:
-0.07 > mover +0x6dc; vf17 0x1103a90(1, 0): stick < 0.02 and TM +0x7c0 bit 4 clear); GroundHost has to apply them.
Since: AllowIdle +0x148 = payload field 0xb095e675 (default 1); TmBusy is a declined TM transition; WalkStickFull
from macro flags 0x3000000 and ability lock 0x14 (RunFrame carries the lock; HMM walk modes STAND-IN 0); RunSpeedCut
STAND-IN 0 (0x10a7a00 is 0 below its threshold; Run subtracts it); Graph::Release 0x28cadb0 and SetInstanceVar
0x28dafe0 (animgraph whole set identical to head), so the twist release and the start-direction enum run.
RunSpeedCut is the melee drag: [cache+0x98] is the hero health, +0x4c its melee hit count, the config
SharedHeroHealthConfig (SharedHeroConfig +0x880) MeleeMoveDrag* (class defaults, heroconfigshared.config leaves
them). eecdecc7 records rn_cut hits, rn_full modes (HMM +0xec4/+0xec8/+0xecc) and rn_shared drag (+0x8b0, 0x18);
rn_stats prints them. HostRun inside HostGround is zip-port's (its worktree, 10-03 02:40; it added
HostRun::tuning()).
Next on the take: data/scratch/abilities/ground/on_take.sh <sessions> (run.tsrn, rn_stats, state_run, run_host),
then add_test run_host; drop the two STAND-INs when rn_stats shows HitsMin > 0 and the modes 0 while running.

## State (10-02 00:30)

Ported in `port/state/beam.cpp` / `port/include/msm2/state_beam.h`, RE notes in `docs/re/abilities/perch.md`:
- BeamIdleLocal CheckTransitions 0x120a530 with JumpDir 0x1203da0: `state_beam_idle`, dev/abilities-perch1 + perch3
  (23:17 takes, list data/scratch/abilities/perch.txt) 2,441 checks, 0 mismatches.
- HTM vf218 0x112e110 TransitionPerch and TransitionBeamIdle 0x112e540: `state_perch_transition`, same takes 3,704
  checks, 0 mismatches (1,741 vf218 calls, 101 perch records, all rejected: the takes have no perch landing).
- PerchEnterLocal CheckTransitions 0x134e2e0 and jump-out 0x134e780: replayed in `state_perch_transition`
  (pc_pel_check); no recording has the callee hooks yet (perch.spec 9cfd7e27 came after the 22:53 set started).
- PerchEnter target 0x134d2e0, AtTarget 0x134d5d0 and update 0x134d700: `state_beam_oracle` (was state_perch_enter_oracle), 1,000,000
  random cases each against the exe, 0 mismatches; six mutations caught (perch.md).
- PerchEnter OnEnter 0x134ca10 + setup 0x134cda0: same oracle, 1,000,000 cases, 0 mismatches; eight of nine
  mutations caught (the ninth, > vs >= in the +0x1d6 test, needs exact float equality).

Dev takes of swing_hang / low_swings from the midtown save do not reliably reach a perch: the test set's
low_swings reaches BeamMove at frame 4229 and PerchEnter at 4595 near its pad's end, the 23:17 take never did. Test
set sessions with a PerchEnter: air_tricks, low_swings, peter_zip_wings, swing_dive, swing_hang (one each).

- Near-ledge gather 0x11429c0 (type 3 0x1150860, type 0xc 0x11504f0, slots 0x114ff00), IssueOverTest 0x1457670
  and the type-3 selection 0x11486e0: `port/zip/near_ledge.cpp`, exe oracle `zip_near_ledge_oracle` 1,000,000
  cases each, 0 mismatches. 22 mutations caught (thresholds, kind filters, standing skip, slot keep test, crawl
  cap, tilt offset, 1e-15 straight-back case, issued flag). docs/re/webzip.md 3.4.
- BeamIdle motion 0x12099b0 (`BeamIdleMotion`): `state_beam_oracle` 1,000,000 cases, 0 mismatches, 16/17
  mutations (survivor NaN-only). perch.md "BeamIdle motion".
- RefreshSides 0x1203c30 (`BeamRefreshSides`): `state_beam_oracle` 1,000,000 cases, 0 mismatches, 10/10
  mutations (the walk runs the port WalkLength on both sides; neighbours at both ends make the direction count).

Next: HANDOFF to swing-host: HostZip::target runs GatherNearLedges (hunter list 5, NearLedgeWorld::Handle) before
GatherPerches, clears NearLedges and the slots with the pool, runs IssueNearPerchSweeps; Tm6d0 in air_exit.cpp ->
TransitionPerch with SelectNearPerch. Then the BeamIdle processor (OnEnter 0x1208350, vfb8 0x1208ab0).

## 10-02 01:2x  perch path point
PerchPathPoint 0x1203340 / PerchPathFrame 0x1203420 (port/state/beam.cpp): the PerchEnter target's point and world
tangent at ref.t (curve 0x310f440 / 0x310f410 through the path transform), perch mode 2's flattened side direction and
the LedgePath component's vf+0x58 / +0x60 adjust (false for the base LedgePath 0xf98f20, the only class in LS).
state_beam_oracle section (exe 0x1203340 bytes swapped back in for the section): 1M cases, 0 mismatches, 14/14
mutations (data/scratch/abilities/path_mut.sh). Needed by the host PerchEnter (env PathPoint).

## 10-02 01:4x  BeamIdle processor OnEnter
BeamIdleOnEnter 0x1208350 + BeamIdleRequestClip 0x1209140 (port/state/beam.cpp, BeamIdleEnterEnv): request flags,
anim phase and clip, event times, fallSpeed, perch mode. New oracle tests/state/beam_enter_oracle.cpp: every engine
call stubbed into a call log compared with the port env's; 1M cases, 0 mismatches; 23/24 mutations
(data/scratch/abilities/beam_enter_mut.sh; survivor: `!direct` in the plain branch, where direct is always false).

## 10-02 01:31  Local lifecycles
BeamBaseLocal (0x1c8) is now the shared head of PerchEnterLocal and BeamIdleLocal. Ported (port/state/beam.cpp,
BeamLocalEnv): BeamBase OnEnter 0x12039b0 with Inputs 0x1203a40 (it also find-or-creates HeroBeamCollision via
0x28a42c0), PerchEnter OnEnter 0x134e190 / batch 0x134ea20 / OnExit 0x134e570 with the "Perch Entry Impact" camera
effect 0x134eaa0, BeamIdle OnEnter 0x120a330 / batch A 0x1204d00 / batch B 0x120b370 with the camera look 0x1204d70
(aim yaw / pitch springs into graph and layer-instance floats) / OnExit 0x120afd0. New oracle
tests/state/beam_local_oracle.cpp (step runs with fresh answers, call logs + direct writes): 1M cases, 0 mismatches,
48/48 mutations (data/scratch/abilities/beam_local_mut.py). The decompile showed batch A's RefreshSides inlined and
the f1c0 test as `0.5 < x ||`; the asm tail-calls 0x1203c30 and tests `0.5 >= x &&` (NaN resets).

## 10-02 02:05 HostBeam

- Local +0x1b0 / +0x1b4 are the hero's BeamPathFinder (0xb1f87f0) sides, not config: 0xf952b0 points the finder at
  the Local's ref and runs 0xf96a30 (0xfa9740 / 0xfa9610, 5 m, static, 45 degrees, loops whole). Renamed
  finderAhead / finderBehind, shortTime; `BeamFinderSides` (8a334542).
- HostBeam (25e24728): msm2host/beam.{h,cpp}, ledgesnap.h (the walkers' SnapWorld over LedgeWorld), beam_tuning.py,
  tests/host/beam_host (numbers in perch.md). PhaseDone false (the wall crawl's stand-in) left PerchEnter waiting
  forever on the short clip (no 0x3bff28c9 event); 0x3673dc0 is HostLaunch's LayerDone.
- LedgeWorld::query was a scan of all 23,843 bounds (92% of beam_host's time): XZ grid, same paths in path order
  (ledge_world: 13,628 queries, 1.93M paths, 0 mismatches; half-radius insert mutation 36,544 mismatches). beam_host
  118 s -> 6.8 s; perch_host and launch_host unchanged (bb0f69fa).


## 10-02 03:10 Perch jump gate and walk-off
- PerchEnter's jump gate: PressedIn (0x29deee0) on a jump Track started at entry (window TimeInState - 0.05, at most
  0.75 s, never reaches before entry). beam_host: 1,417 shallow entries jump type 0x1e / 5 with A on frames 20-21, 1,417
  charge 0x1c without; a press on frames 2-3 is out of the window (ready at frame 34).
- Walk-off: HeroBeamCollision side sweeps 0xf11820, results 0xf11e00, SideInput 0xf116a0 and 0x1204a40 (HeroStateRun
  type 0x17 / 0x18, speed 0.5 / 0.4, zip skip 1.25 s, lock 0x21 for speed s). state_beam_walk_oracle 1M cases, 0
  mismatches, 31/31 mutations. Two NaN cases found by the oracle: `jbe` / `jae` / `setbe` pass unordered.
- HostBeam: results before CheckTransitions, sweeps after the batches; BeamHost::run / skipPerched; BeamFrame::world.
  beam_host walk scenario 2,942 / 2,942.
- BeamMove tree located (vtables, batches; ~2,650 decompiled lines): docs/re/abilities/perch.md "Not ported".

## 10-02 03:40 HostBeam wired into the host (d230da12, on main 0403d6ca)
- zip: ZipLedges + list 5, ZipLedgeWorld is a NearLedgeWorld (Handle = serial); target() clears the near counts and
  the slot records as 0x114d500, then GatherNearLedges, IssueNearPerchSweeps, GatherPerches, IssueAltSweeps in one
  PerchLines generation; nearPerchTarget() = SelectNearPerch. ZipState PerchEnter 0xb24d180 / BeamIdle 0xb237840.
- air: AirHooks::perch (Tm6d0), Result::Perch. ported.cpp: Move::Perch, perchFrame (Jump / Fall / Zip / Ground exits),
  LaunchHost::LedgePerch -> idleEntry on driver +0x1d4, BeamHostImpl, GroundEnvImpl types 0x1c (air perchMotion /
  perchSpeed, from attach-port's TSAIR011) and 0x1e (stand, 0xf3c0d0/0xf3c610 default case), StickInput.
- BeamHost::groundJump takes the jump data by pointer (null and zero differ: Override and the 0x4c direction).
- Camera: beam macro bits select mode 6/7 0xf71640 (no config on the host) -> perch macro stays 0x20 (STAND-IN).
- Checks: zip_host on testset.1001-1727 = main's (query 4,308,834 / start 104,053 / zip 52,672 / target 992,783, 0
  mismatches); air_host 23 sessions 78,764 / 0; crest_host, launch_host, wallrun_host, beam_host pass; mingw DLL builds.
  tse_game launch_swing / launch_pulse from (170, -835, 80) 200: the point launch now perches (beam_idle from frame
  159 / 143 to the end; main took launch_jump) as MSM2 does without A (dev/swing-launch-1). Sheet
  data/scratch/abilities/tg/render/sheet.jpg.

## 10-02 03:55 BeamIdle move request 0x1204860 (b93b167a)

- `state::BeamMove` / `BeamStickAlong` in port/state/beam.cpp (msm2/state_beam.h). 0x1138380 = stick magnitude +0x7d4
  above 0.02 and 0x144ec00 (HeroEnvironmentManagerLocal 0xb220880: true without an active entity).
- state_beam_move_oracle 1M cases (721,863 stick tests true, 567,867 requests, 151,023 dynamic spline), 0 mismatches;
  mutations 12/14 via data/scratch/abilities/mut_move.sh (survivors: the m max order and the sum order, equivalent
  without two different NaN payloads). Queued alone: the branch was reordered so the HostBeam commits stay behind it.

## 10-02 06:00 BeamMove Local complete except CheckTransitions (dd17a11e and before)

- Batch A 0x12101d0 (`BeamMoveBatchA`), batch B driver 0x120dc70 (`BeamMoveBatchB`: BeamLook, the update message
  0x120f370 when since > 0.1 s, time in state 0 / NaN or +0x2ae bit 3), OnEnter 0x120cf90, vf20 0x120d950, vf21
  0x120d990, OnExit 0x120d920. OnEnter's facing branch inverts by the ref's flag ([r8+0x40] with r8 = ref), not the
  request's +0x40; the oracle found it. BeamMoveRequest +0x42 / +0x43 named.
- state_beam_move_local_oracle 1M cases, 0 mismatches in every section (batch A 33.0M engine calls, batch B 904,818
  updates, OnEnter 188,196 stick directions). Mutations batch A 17/19, batch B 11/11, lifecycle 25/27 (equivalents:
  NaN turnTime, exact 0.35 / -4 boundaries, t = 0.5 inside 0.03..0.97). Generator widened: config angle up to 180,
  stick near +/- tangent, negative time in state, since exactly 0.1 / 100.
- Rebased on main (TSAIR011 e8902e7c): HostBeam reads perchMotion / perchSpeed from AirTuning; beam.tsbm is TSBM0001
  (walk config and type ids only). Conflicts with main's hero mover / parkour launch resolved by keeping both.
- Next: CheckTransitions 0x120d250 (reuses BeamIdleCheckEnv; new: 0x1138aa0, 0xf0bfe0, mover +0x45d, finder 0xf97850 /
  0xf93de0, 0x3673dc0, 0x1204780, 0x1204730), then the processor (0x120b7f0 / 0x120ccd0 / 0x120b820) and hosting.

## 10-02 06:40 BeamMove CheckTransitions and processor ported (15cd7662 and after)

- CheckTransitions 0x120d250 (`BeamMoveCheckTransitions`); BeamIdle's env split into `BeamCheckEnv` (shared calls,
  Tm113b9a0 now takes the clip) and `BeamIdleCheckEnv`. The charge jump 0x1204780 and BeamIdle 0x1204730 requests
  are ported (`BeamMoveChargeJump`, `BeamMoveToIdle`). state_beam_move_check_oracle 1M cases, 0 mismatches,
  mutations 30/30 (two survivors of the first run fixed by generating finderAhead = 0.3 and a frame dt with bits
  below float). state_beam_idle after the split: dev/abilities-perch1+3 2,441 checks, 0 mismatches.
- Processor (`state_beam_move_proc.h`): vf11, OnEnter, OnExit, vf16 (graph message: the Local's move vector to
  MoverStandard_Move 0x35145b0), 0x120c410 (the Local's processor message), clip play 0x120c860 with the event fold
  0x120bec0, rates 0x120ccd0, update 0x120cc40, vf24, stop clip 0x120c230 (by foot step). state_beam_move_proc_oracle
  1M cases, 0 mismatches; mutations 35/38 (3 equivalent; the first run's 4 generator gaps fixed: gaitHold == clock,
  +inf anim time, instance time exactly 0.4, layer clip equal to the message clip so the walking restart shows).
- Host checks on the rebased branch: zip_host counts equal to head (start 2 mismatches on both), beam_host passes,
  mingw DLL builds.
- Next: host BeamMove in HostBeam (Local batches, CheckTransitions, processor; the mover move as HostBeam's move()).

## 10-02 07:30 BeamMove hosted in HostBeam

- Local init vf10 0x120cdf0 (`BeamMoveLocalInit`) found when the host walked with gait 0: the Local's gait starts at -1
  there, not in OnEnter. Oracle op in `state_beam_move_local_oracle`: 1M cases, 0 mismatches; mutations 32/33
  (mut_init.py + mut_init2.py; survivor equivalent). BeamIdle and PerchEnter Locals have only the base vf10 0x1218fb0
  (+0x140 = the hero's ledge ref).
- HostBeam: IdleCheckQ::Move -> st::BeamMove; BeamMove processor env (messages delivered when sent, gait pair from the
  speed enum's names 0x17..0x19, clip events with DriverName / BeamAction kinds), Local envs (stick through
  HostTmInput::stickWorld with BeamFrame::inputHost), MoveCheckQ sharing BeamCheckEnv answers with IdleCheckQ
  (CheckQ<Env>). Requests: charge jump and dynamic spline decline, unknown classes throw.
- Tuning TSBM0002 = beam.tsbm2 (+ kBeam speeds). Graph::SetInstancePhase for 0x120c860's loop/phase set.
- beam_host move scenario: 1,525 line perches, 1,134 walk 0.05-5.12 m and return to BeamIdle; 389 short (<= 0.255 m
  both sides, finder sides) stay; 2 drops. Path 2245 trace: start clip 0x3311fa8, walk 0xc3cac8ca, stop 0xb693a96 at
  the path end, BeamIdle 15 frames after the release.
- Checks: full build, ctest beam/perch/state_beam*/zip_perch* 13/13, mingw TrevorSwing + Core built.

## 10-02 08:10 BeamPathFinder ported

- Hero component 0xb1f87f0 (0x240 bytes) in `port/state/beam_finder.cpp` / `state_beam_finder.h`: activate 0xf95290,
  Inputs 0xf96a30, Entry 0xf95670, Distances 0xf937b0, Issue 0xf94030, Hop 0xf96cc0, Results 0xf953f0, results pass
  0xf96510, update 0xf93640 / refresh 0xf97800, queries 0xf93c60 / 0xf93d70 / 0xf97850 / 0xf93de0.
- `state_beam_finder_oracle`: 1M cases over the twelve functions, 0 mismatches; mutations 59/61 (2 equivalent).
  Found by the oracle: vucomiss + je "first" tests treat NaN as equal (C++ != does not), and the previous control
  point index wraps from INT_MIN (signed overflow folded by the compiler).
- All 0xf93d70 callers pass strict 1 (BeamIdle 1.25, BeamMove batch A 0.66, inputs 3).
- Not ported: 0xfa9840 (path reached walking 8 m: 0xfa9900 recursion over 0xfa5f60 connected ledges, dynamic search
  0xfa6410 with 0xf9de30); the hop filter needs it.
- data/gta/tuning/beam.tsbm (TSBM0001) deleted; nothing read it.

## 10-02 08:40 BeamPathFinder hosted in HostBeam

- HostBeam owns the finder: activated by RefHandle (0xf952b0), results pass after BeamCollisionResults, update pass
  after the side sweeps (perch and idle entries too). FinderQ answers from the ledge world, hunter list 6 of HostPerch's
  hunter, MoverStandard +0x78 and World::capsuleCast / sweep through a 64-slot cast table read the next frame.
- Replaced stand-ins: F93d70 (1.25), FinderAhead (3), FinderNext (0.66), FinderEnd (hop target 2), FinderPastEnd,
  FinderForward; BeamFinderSides removed (RefreshSides takes the finder's sides). STAND-IN: Reaches (0xfa9840) false.
- beam_host: 15 short-ledge drops (was 2), all with both finder sides <= 0.5 m. 13 are on nearly vertical paths: the
  samples rise ~3 m over ~0.3 m horizontally and Distances is horizontal, so BeamBaseLocalBatchA's short timer runs.
  The test now fails a drop with a side over 0.5 m. Move: 494 back in BeamIdle (91 turn onto the next entry), 634 walk
  off the end (side ahead < 0.3 m), 389 short. Byte-identical over two runs, ~110 s.
- state_beam_idle / state_perch_transition abort on the current test set ("pc_b0d0: no regs regs at frame 8484"),
  same on head d67b1f35: the 02:56 set predates perch.spec's dumps (testset-verify, board 10-02 run 9).

## 10-02 09:25 Walking reach test 0xfa9840 ported

- `launch::ReachesWalking` (0xfa9840 / 0xfa9900), `ConnectedLedges` (0xfa5f60 with the dynamic search 0xfa6410) and
  `LedgePathsNear` (0xf9de30) in port/launch/ledge_snap.cpp (launch-port's file; additions only).
- launch_snap_oracle extended (roots in gen_snap_sites.py, stubs for 0xf9de30's scope allocator 0x2af35d0 /
  0x3132ba0 / 0x2af3660): 100k cases per set (MSM2 i22, LS) for 0xfa9840, 0xfa5f60, 0xf9de30, 0 mismatches.
  Component +0x86 bit 6 (no connections) is set on 80 % of i22 and 76 % of LS paths; the oracle clears it on 60 %.
- Mutations 31/33 (2 equivalent). Two mutants (target never matched, radius never shrinking) explore every
  connection and run for minutes; mut.py now has a 300 s timeout.
- HostBeam's Reaches = ReachesWalking(ref, 0, handle, 8, dynamic): beam_host 495 moves (92 turns), 633 end
  walk-offs, 15 drops, byte-identical.

## 10-02 11:00 BeamIdleChargeJump hosted; BeamIdle anim phases 0x1208ab0 and intro test 0x1209050 ported

- Port: `BeamIdleIntroDone` (0x1209050) and `BeamIdleAnimUpdate` (0x1208ab0, BeamIdle vf23) in port/state/beam.cpp;
  `BeamIdleUpdateEnv` replaces BeamChargeJumpUpdateEnv; +0x1a0 is the fidget timer.
- state_beam_enter_oracle: after OnEnter, the intro test, ChargeJump's update and BeamIdle's vf23 on a random phase,
  entry bit, flags, timer, dt and answers; SetPhase stubs write the id (0x1208ab0 re-reads it after the combat block).
  1M cases, 0 mismatches; mutations 0x1209050 5/5, 0x1208ab0 8/8 (data/scratch/abilities/anim_mut.py).
- HostCharge (msm2host/charge.{h,cpp}): 0xf34cb0 / 0xf30f00 / 0x1135770 on Ported's tracker and TM; setups from
  data/gta/tuning/charge.tscj (charge_tuning.py, TSCJ0001, testset/abilities_ground). ported.cpp: charge_ member,
  Charge(dt), chargeStates() (STAND-IN Idle/Run by stick on the ground, BeamBase perched, SprintMount), ground env
  InputBuffered = TmInput::jumpReleased (0x29df0e0 on 0xd69724b0), ChargeReady / ChargeLaunch, ComboModes24 false,
  ChargeState STAND-IN false; beamFrameIn charge = tracker +0x2fc; perchPose/stateName for ChargeJump.
- HostBeam: ChargeJump state (enter, batches with 0x1209e10, CheckTransitions 0x120a0d0, back to BeamIdle);
  BeamIdle runs 0x1208ab0 after the motion; a request switches state even when CheckTransitions returns false;
  TimeInPhase = LayerTime(0); SetPhase / PhaseClock emulate the StateValue; Random on Ported's rng_ (new ctor arg).
  STAND-INs: CameraBusy, 0xa8e4d0 false; Fidget 0x119e380 not run; combat stance throws.
- beam.tsbm3 (TSBM0003): + ChargeJump type id 0x82272a41 (global 0xb2379bc) from testset.1002-1015/swing_jump_chain
  (pc_bi_enter on ChargeJump's vtable, image-base relative). zip.*: ZipState::BeamIdleChargeJump (rva 0xb237940).
- beam_host crouch (260 frames, charge 40-74 and 100+, jump from 230): 2,932 of 2,942 enter ChargeJump twice, play
  0xbe7e406b, return to BeamIdle once, jump 0x1c / 0x104 (the ChargeJump request sets flags bit 3). Other kinds as
  before; pose bytes equal over two runs, ~130 s.

## 10-02 11:25 Perched start; tracker standing ledge from the beam states

- HostBeam batches: 0x1218f10 (start of BeamIdle 0x1209580 and BeamMove 0x120cc40 updates) -> tracker::SetLedge(ref,
  now) (launch-port's handoff; 0x12065f0 = BeamEnterLocal OnEnter, 0x1206fe0 = BeamHop OnEnter, neither hosted).
  BeamFrame carries the tracker; Tracker +0x2fc charge named. beam_host checks the stamp every BeamIdle / ChargeJump /
  BeamMove frame.
- Openings: the five Peter takeoff requests (data/scratch/sidebyside/*_takeoff.txt) are type 0x1c, gravity 32.65, vy
  11.43, hspeed 6.82 (7.0 corners_turns), with no ChargeJump before them: BeamIdle's jump on a point perch.
- Seed::perch / tse_game --enter-perch ROW: BeamIdle on the nearest LS point perch (HostBeam::nearestPointPerch, 5 m).
  The swing_jump_chain spot has none within 5 m (nearest 13.7 m, path 7882; data/scratch/abilities/pointperch.py lists
  them). From path 7882: jump row 93 (MSM2 93), hspeed 6.82, heading 270 -> 271.3, then fall 123, swing 130.

## 10-02 12:20 BeamIdle OnExit, answer_diff JumpEnter, perched start fixes

- BeamIdle / ChargeJump processor OnExit 0x12088c0 (ChargeJump vf13 0x1209e00 jumps to it): `BeamIdleOnExit`,
  state_beam_enter_oracle 1M cases 0 mismatches, mutations 7/7 (data/scratch/abilities/exit_mut.py). Hosted in
  HostBeam exitState; BeamHost::webZip returns Zip{None, Web, PointLaunch} so a PointLaunch exit skips the tag reset.
- vfa0 0x12089a0: ref move to another path (0x1202f20 -> 0x1218620 -> 0xfaa0a0) + perch mode re-read; no caller in the
  beam code, needs beam links (none in LS). Not ported.
- Test set 1002-1015 state counts: no BeamHop anywhere; ScaledLedge exits only to JumpOverLedge (12x), so its
  STAND-IN exits are not exercised.
- answer_diff kind JumpEnter (7): every host HeroStateJumpLocal OnEnter 0x12e82d0 request (Jump, Fall, dismount)
  vs the recorded one within 3 script frames. Perched sjc run (path 7882): takeoff at 93 = MSM2 93, type 0x1c, every
  field equal except the direction (host along the LS perch tangent, MSM2 37.3 deg from his forward).
- Perched start: the hero keeps the seed facing (camera yaw from forward -1.4 vs MSM2 -2.1; with the tangent facing
  it was -152). The point-perch jump follows the perch tangent turned toward the stick (JumpDir 0x1203da0), so the
  sbs heading must put the LS tangent where MSM2's was relative to the hero: MSM2 swing_jump_chain jumps 37.3 deg
  from his forward.
- Pops on frames 1 and 3 of a perched start (0.4 / 0.6 m): HostMover collided the perched capsule with the LS perch
  geometry and Ported's output (obs + disp) carried the push. Fixed: HostMover::posed (crawl and perch seated without
  collision; STAND-IN), the processors' mover +0x154 bit 2 written (HostMover::ActorBody implemented for it).
- mover_host on head 9d5f143a: 3 one-ulp mismatches (position +0x110, frames 7246 / 12308 / 8715), same on my branch.

## 10-02 13:10 Slingshot: transition, driver, processor ported; host wiring

- Ported with exe oracle `abilities_slingshot_oracle` (random cases against the mapped exe): TransitionSlingshot
  0x111bd60, driver OnEnter 0x1311330 / update 0x1312880 (charge 0x13129f0, aim 0x1312420, drift > 8 along / > 4
  across lets go) / OnExit 0x1311690, processor OnEnter 0x130fab0 / update 0x1310b20 / OnExit 0x130ff80, and the
  tracker rewards of the launch: MomentumBoost 0xf37bf0 (FallMomentum gated by +0x360) and AeroReward 0xf2d830 (meter
  +0x398, delay +0x39c, cap HeroSwingConfig +0x1028). 200,000 cases, 0 failed (driver 600k updates, processor 699k
  updates, 30k requests incl. 12k zip-to-perch and 4k zip point). Stubbed on both sides: web line visuals
  0x13111f0 / 0x1310fa0, anchor follow 0x13106b0, line event 0x3256dd0 (returns none).
- 0x111b670 hands its ZipTarget (0x111b85e) to +0x3e8 after the point launch +0x400; TransitionSlingshot calls the
  target entry 0x1148ac0 (fallback target, RNG) on every frame its early gates pass, so the host makes that call on
  every ground frame too. Ground caller passes td type 0 (r8 of 0x111b670).
- Processor clip names (peter_classes.tsv): +0x144 Stand_Pivot_ToSling_2H (rate = length / 0.35), +0x148
  Slingshot_Charge_Ground, +0x14c Slingshot_Charge_Idle_Ground, +0x150 Slingshot_ChargeToJump_Ground (perch:
  Slingshot_Sling_Perch, _Charge_Perch, _Charge_Idle_Perch, _ChargeToJump_Perch). Ready 0x1310850 = the sling clip
  finished. Launch clip Slingshot_Jump_FromGround 0x4087addd. All ground ones are baked (trevorswing@class).
- zip_td split: ZipTargetBuild (the ZipTarget init and flags of 0x111b85e) and ZipPointWorld out of BuildWebZipTD /
  SetZipPoint (zip-port's files); zip_td and zip_host pass.

## 10-02 14:10 camera modes 6/7 (beam/perch camera), user 13:05 item 11-15 perch part (e0755966)

- `cam::Mode6_Queries` (port/camera/mode6.cpp) = the module inputs of FollowController +0x4c0 0xf71640 (v68, v74,
  target, camera matrix, e8): actor row 2 / -row 0, tracker standLedge (+0x88) tangent +0x70 / side +0x64,
  BendableLine 0xae9d900 direction (+0x138 - +0xf8, signed by the tangent), the setters 0xf715e0 (+0x98/+0xa4, e6)
  and 0xf715c0 (+0xb0, e7), BeamMoveLocal +0x2ad bit 5 flips v68, e8 from BeamBase/BeamIdle +0x1a8 bit 3/BeamEnter.
  camera_mode6_oracle 1M cases, 0 failed; mutations 11/12 killed (survivor: dot product sum order).
- Mode6Game::cfg[2]: mode 6 = holder +0xc80 (0x107d0c0), mode 7 = [HeroConfigManager +0x48] +0x900 +0x4a8
  (0x107daa0). Tuning TCT4 = TCT3 + m7_cfg (224 bytes, from testset.1001-1957/point_launch); data/gta/tuning/
  camera.tct4 differs from camera.tct3 only in the magic and that block.
- Host: BeamMoveCamera writes the controller (m6_set_* and ebd/m6_active, 0x120fde0) instead of the stand-in note;
  perch macro 0x100002, 0x180002 while BeamIdle/ChargeJump has proc flags bit 3 (0x80000, BeamIdle proc), in place
  of macro 0x20. camera-port's m6_e7 (launch OnExit 0xf714b0) is m6_set_68_on.
- tse_game launch_swing (170,-835,80) 200: perches at 167 (same as head); perch camera eases back to 4.1 m, 0.6 m
  above the hero (head's stand-in closes to 2.8 m). MSM2 point_launch 5350: 3.97 m. Sheet
  data/scratch/abilities/cam/sheet.jpg. camera_host still skips mode 6/7 frames (world_mode).

## 10-02 14:45 facing: perch leap, slingshot, perch states; slingshot lines; Peter takes

- Perch leap (sbs rt140_perch 73 deg root step at 92): Peter's hero_update xform holds 120.1 to Jump enter (93), then
  turns 3.3 deg/frame easing to 0.8 (+60 by 125): the mover facing spring 0x3511d80. Host airMotion snaps forward_.
  lead routes the air facing through zip-port's FacingTurn spring. data/scratch/abilities/leap/yaw.txt.
- Slingshot: HeroState_Move 0x119e880 = MoverStandard_Move 0x35145b0(disp, facing, turn = face, snap 0). The
  processor's faceOn (+0x164) is set to 1 in OnEnter and never cleared, so MSM2 snaps to RequestFacing's facing each
  frame as the host does; no change.
- BeamIdle motion 0x12099b0 calls 0x119e880 with face 0 (0x1209d6d), so MSM2's perched hero turns by the spring
  toward the beam facing; BeamMove passes the graph's turn flag (0x7a248ff0). No perch state sets the rates
  (+0x5c8 setter 0x3514e50 has 36 call sites, none in 0x1202000-0x1211000 or PerchEnter 0x134c000-0x134f000): the
  perch turns with the previous state's rates. HostBeam still snaps (STAND-IN); the launch-to-perch arrival in
  tse_game turns over 4 frames before BeamIdle, so it is not visible there.
- Slingshot web lines: Output::hands = processor +0x12c left / +0x120 right anchors while Move::Slingshot (f7f19877).
  The line fire time (LineEvent on the sling clip) is not hosted: the lines show from the state's first frame.
- Peter dev takes queued (msm2 waits for the test set to publish): dev/peter_slingshot, dev/peter_charge_jump (rt140
  opening without RT onto the lower roof, then the ability). Pads/json untracked in this worktree until they pass.

## 10-02 15:20 wings snapshot; perch facing spring

- abilities_wings_host aborted on testset.1002-1015/web_wings: AnimGraph_Request picked a 4th variant of 0xe959fe1e
  (vars 0x3f1998ab). data/gta/tuning/wings.twt = the 10-01 13:42 file + that variant (configs, params, ranges
  byte-identical; clip 0x78502754 is in no session on disk, so a regeneration would drop it). Test passes on the
  10:15 set (226 s). Old file: data/scratch/abilities/wings/wings_1001.twt.
- HostBeam: BeamIdle HeroMove (turn 0) and BeamMove MoverMove (graph turn flag) turn through BeamHost::turn =
  Ported::moverFacing (spring with the previous state's +0x5c8 rates). tse_game rt140_perch (stick pushed while
  perched) and launch_swing arrival: heading per frame identical to head (the host never asks BeamIdle for a
  different facing there). beam_host passes (also fixed: BeamFrame::camera was unset since 22331d5c, a segfault in
  BeamMove's CameraAlign).

## 10-02 16:50 Peter slingshot / charge jump side-by-side configs

- Tracker setter 0xf32d20 (+0x3f0 = x) ported (`tracker::SetF3f0`); TransitionGroundJump's type 0x28 / charged
  branch aborted tse_game.
- gta/harness/sbs/peter_slingshot.json (row 104, window 284-400) and peter_charge_jump.json (row 105, window 170-360,
  spot 7.82,-939.58,120.61 h 162.9 from sbs_spot: matched to 360, path 2.97 m mean). Offline tse_game on game-time pad
  rows: every state on MSM2's frame except the charge jump's Jump->Fall (host 251, MSM2 264) and landing (352 / 346).
- That drift is JumpVf27's flags474 0x40 gate: host clip t 0.673 > wait 0.667 and left (1.7 - t) / 0.5 = 2.05 s <
  timeToLand 2.20 s (GTA ground 47 m below). Frame dt identical to MSM2's. Batch A's maxTime is 1e30 under gravity in
  the exe as well, so the host's 1e30 is exact here. MSM2 holding Jump to 264 needs timeToLand < left: a predicted
  surface about 14 m above where Peter lands. World difference.
- beam_host on the corrected clip events: PerchEnter's minPhaseTime 0.234 s hands over at frame 8, so the jump
  scenario's press moves to frames 2-3 (branch abilities-perch-press, for anim-blend's tsag merge).

## 10-02 IK

- Ported bit-exact: write-back 0x28eb360, chain solve 0x28ea350, actor pass 0x28eada0 (tests/ik/solve_oracle.cpp:
  1M chains, 250k skeletons, 0 mismatches). 2-joint chains read past the exe's own buffer (rest[1]); the oracle
  compares chains of 3 or more joints, and every rig chain has 3.
- anim/ik_rig.py: Trevor's rig from Peter's section 0x9a434b29, vectors carried through retarget's rest alignment;
  construction check on Peter 2e-6.
- Chain hashes are crc32 of locator names (igLoc_foot_l/r, igLoc_LF/RT_gunAttach). Anim output table 0x28cbff0:
  anim component +0x6a4 count, +0x6a8 hashes (129 max), +0x8ac 16-byte values. No clip has a channel with the
  locator names (only sound-event TriggerLocator fields; scan data/scratch/abilities/ik/clipscan.py).
- 0x325e410 makes an entry driven (callers: BeamWalkIKTarget vf7 0x1445e00 for legs; 0xf3ac40 / 0xf3af20 / 0xf3ce40
  for arms); 0x325e670(mgr, hash, time) blends an entry off.
- ik.spec dev take dev/abilities-ik1 (peter_swing_launch): no IK on the roof-edge BeamIdle perch; legs in Run, Idle
  and 11 frames after JumpLand entry, undriven kind 1, on in 0.15 s, off in 0.05 s. Reader
  data/scratch/abilities/ik/ikrec.py.

## 10-02 launch perch hands (sbs-20261002-175741)

MSM2 runs no IK on this perch (dev/abilities-ik1 8450-69), so the floating hands are geometry, not a missing IK.
Host end (rows 270-300, beam_idle, clip handplant_toperch, bones b0/b4/b14/b40/b71 of player_two): feet at
(-883.6, -190.1, 48.30), within 3 cm of the start vertex of roof-edge path 3661 (gta_ledgepaths.npz: (-883.58,
-190.08, 48.10) -> (-881.68, -190.84), 2.05 m). Path 3654 seg 1 runs parallel 0.32 m away (the parapet's other
side). Trevor faces off that end of the path (hands - feet = (-0.13, +0.20), path direction (+0.93, -0.37)); the
clip puts the hands 0.2 m ahead of the feet, so they sit 0.16-0.21 m past the end vertex, outside the
perpendicular wall's top, at z 48.23 over no support. Peter's target is kind 2 (a railing), the host's kind 3
(answer_diff perch gather: target kind host 3, msm2 2 from row 94). Spot fix: the host's perch target at least
~0.5 m from both ends of its ledge path, and the same kind as MSM2's.

## 10-02 18:35 wall crawl IK measured; perch foot IK rename

- 0x12031f0 (port HandIk) enables perch foot IK: both leg records via 0x325e780 (useLocator, locator 0 = actor,
  align, probes 0.45 / 0.45), pelvis state on 0x3260850 (0 -> 1, 2/3/5/6 -> 4), leg entries +0x5e = 0 via
  0x3260310; once per state (proc +0x160). Renamed FootIk / footIkOn (swing-host OK 18:32); beam oracles 1M/0 each.
- dev/abilities-ik4 (crawl_dev3 pad, ik + comp specs) and dev/abilities-ik5 (ik + pose spec
  data/scratch/abilities/ik/pose.spec: 0x2cf61a0 post from 0x28eada0, obj 0x40, pose [rax+0xd8] 0xd000). Peter
  crawls 3484-3658 (ik5 frame numbers differ by the boot). Script data/scratch/abilities/ik/ikpose.py: weighted
  |slot target - world * pose[end joint]|. Numbers in docs/re/ik.md. Sheet data/scratch/abilities/ik/ik5_sheet.jpg:
  Peter grasps the facade, crawls up, pushes off.

## 10-02 18:50 perch mover bit 18 (HostBeam BaseInit / BaseExit stand-ins)

- Mover +0x154 bit 18 (0x40000) is on in every recorded standing frame (0x2060010 / 0x3060010). Beam base init
  0x1202d00 moves it into proc +0x161 and clears it; beam exit 0x1202e50 restores it (with &= ~0x800000, macro
  0x100000 off, and 0x1203140 = foot IK off unless the next class is b237140 but not b237640/b237940). Launch
  (0x139a271 / 0x139a803, F50f) and wall run (0x14211bc / 0x1422fbe, +0x459) keep it the same way; the only setter
  outside these is the mover's 0x1804fd0. The host does not run the mover on the perch and leaves the bit on, which
  is the state MSM2 restores at the exit, so the two stubs change nothing after the perch.

## 10-02 19:05 user FEEL 18:37 (2): upside down after the swing jump (demo34 air_zip)

- demo34-20261002-172344 rows 6444-6556: swing_jump then fall on web_swing_jump_high_x0/x100 (x = SwingRelease_Mirror).
  anim_time per frame 0.00266 in swing_jump, 0.00532 in fall: the swing jump plays the clip at 0.500. Sheet
  data/scratch/abilities/feel/demo34_sj.jpg: Trevor head down, legs in a V, from +22 to +86 frames.
- MSM2 (testset.1002-1507/peter_swing_jump_chain 7392-7446, anim_setrate from 0x12df7a8): 1.016 rising to 1.070 in
  SwingJump, 1.0 in Fall. HeroStateJump_UpdateA proc dump: type 0x11, f3c0 1.333 (0x4ca735f3 of web_swing_jump_high),
  f3b8 31.09, vy 40.8 -> apex 1.31 s, rate 1.333 / 1.31 = 1.016. Sheet data/scratch/abilities/feel/peter_sj_zoom.jpg:
  tucked flip, upright with arms spread by +60 frames.
- Host (tse_game on the demo air_zip pad, data/scratch/abilities/feel/airzip.pad; debug prints, reverted): every
  SwingJump has f3c0 0.566658, f3b8 28.59 (vy 25.7 -> rate 0.61). AirDriver::begin copies kind_->proc (snapshot
  processor) and jumpProcEnter does only mover flags + predictor, not HeroStateJump OnEnter 0x12db620 (port
  st::JumpOnEnter, which HostFallProc runs for Fall only). 0.566658 is the 0x4ca735f3 time of Web_Swing_Jump_Low
  (0x34910153), the clip of the snapshot's take. loadCfg39 likewise copies the driver's entity config.

## 10-02 19:35 swing jump processor OnEnter hosted (b1a9e06a)

- AirDriver::jumpProcEnter now runs st::JumpOnEnter (HeroStateJump_OnEnter 0x12db620, which every Jump state's vf11
  calls first) through HostFallProc::jumpEnter, with the state class's virtuals as st::JumpClass: vf40 entry anim,
  vf45 (+0x474 bit 6), vf46 (playing instance counts). HeroStateJump (also SwingJump, JumpOverLedge, JumpDismount):
  JumpVf40 0x12de130 ported, 1, 1. Fall: FallVf40, 0, 1. AirTrick2: 0, 0, 0 (0x12c2780/90/a0). MeleeAir: [proc+0x4dc]
  0x1243bd0, 1, 1. Deleted: the hand-copied mover flags / predictor reset and SwingAnim::airEnter (Fall's vf40 used
  for jumps).
- tse_game (debug print, reverted) f3c0 per clip: Web_Swing_Jump_Low 0.567, Web_Swing_Jump_Mid_Long 0.900 (rate 0.85),
  Web_Swing_Jump 0.833 on the air_zip pad (rate 0.87, was 0.61 on the snapshot's 0.567), point launch 0.833, perch
  0.433. f3b8 now from the request (26.86 instead of the snapshot's 28.59).
- air_host, airtrick_host, state_swing_jump, state_fall_proc pass; state_jump_dismount_oracle 200000 cases 3000000
  checks 0 mismatches. Its ctest entry (difftest) passes the recordings path as the case count, so ctest runs 0 cases
  and reports FAIL.
- Still a stand-in: loadCfg39 copies the driver's vf39 entity config (+0x268 apex key etc.) from the snapshot.
- TSAG gap (handed to anim-blend 19:50): the config events the Jump/Fall processor OnEnter and driver vf39 read are
  mostly not in graph_data.py EVENT_TYPES (30c3cdb8 6d366ecc 71677b99 85074850 9bae7439 a47e6834 a47f1d9e ae16face
  bbdfd32d bdcdbce5 de88296f f02c7cd5 f1342eac 793a8e68), so the host reads -1. MSM2 testset.1002-1507
  peter_swing_jump_chain (HeroStateJump_UpdateA proc): f3c8 (a47f1d9e) 1.267 high swing jump, 0.735 / 0.733 zip
  jumps, 1.367 b291b5a0, 1.329 point launch; f3ec (ae16face) 0.667 / 0.931 ground jumps; f3c4, f3d0, f3d4, f3d8 -1.
  f3c8 >= 0 makes JumpVf30's falling landing-fit rate 1 when it would be <= max(lo, 0.33); the snapshot had a value,
  the clip lookup now gives -1 until the TSAG has the key. vf39 hosting waits for the same keys (f298 = -1 would
  make jump_exit's late test pass at once).

## 10-02 19:55 vf39 entity config hosted (05203794)

- AirDriver's FrameEnv answers the driver vf39 0x12eac20 (JumpLocalLoadEntityConfig) from the hero graph's playing
  layer-0 class: Entity() id / phase / duration / rate, Config(hash) = the clip's first event time or -1,
  ReswingConfig (HeroReswingEvent f1342eac string fields at +4+0x10i, flags at +0x78+i), WingConfig
  (JumpToWingsuitEvent 793a8e68 TransitionType, IntroDriver), EntityRange (c9305508). Deleted loadCfg39 (the
  snapshot's cfg39 copy). Kind::cfg39 / entityId in TSAIR are now unread by the host (swing-host's format).
- Needs anim-blend's 43ff7a81 TSAG (14 config event types). tse_game swing_jump_chain: Web_Swing_Jump_Low vf39 equals
  MSM2's recorded cfg39 (f268 .567 f294 .600 f298 .333 f29c .333 f2d8 .509992, rest -1); reswing differs only in the
  hand variant (MSM2's take RH, host LH). States equal main's run until 1274 (host falls after the release instead
  of the GTA hand-back at 1294).
- Processor OnEnter config with the new TSAG (debug print, reverted): f3c8 zip 0.733 (MSM2 0.735 / 0.733), point
  launch bbf6fd08 1.329 (MSM2 1.329), Web_Swing_Jump_Low 0.600; f3ec ground jumps 0.667 / 0.931 (MSM2 same). The
  chain does not pick Web_Swing_Jump_High, so its 1.267 is not compared here.

## 10-03 Codex resume: Run tuning and replay

- Preserved clean worktree and reconciled 3651913f through tools/merge.sh: GraphU -> Tag was already merged.
- Repaired dev/post0005-ground, dev/post0005-peterground and dev/post0005-dodge contain recordings. Their Run
  tuning is constant across all calls: run_tuning.py wrote data/gta/tuning/run.tsrn (2,836 bytes, 574 gait hashes,
  3 variants, momentum 1.5/7/110/180, slope rate 90). Evidence: data/scratch/abilities/ground/take/tuning.txt.
- Published 4c6d995e run_host passes: forward 25.90 m, sprint 46.31 m, turn/reverse align to the stick; release
  at 60 requests Idle at 63; both runs' hero matrices byte-equal. run_host is now registered with CTest. zip-port
  reports ground_host passes with this tuning (data/scratch/zip-port/ground-host.log); its wiring remains its claim.
- rn_stats on the three repaired takes: 2,433 rn_cut calls have health hits 0 and return 0; 2,433 rn_full calls
  have mover-manager modes (1,0,0) and return false. rn_shared drag constant on 4,760 calls: health HitsMin/Max
  1.95/4 and amount Min/Max 0.5/1.75. HostRun's full-stick predicate now uses the existing InputMode == 2,
  equivalent to 0x10badb0 per 0x10bac40's disassembly. No melee-health object exists in this host, so its drag is 0.
- state_run first repaired-take run fails; not verified. Call-tree evidence (take/tree.txt) exposed pure reads,
  tail-dispatched run_paction siblings, the driver-to-processor local Action in OnEnter, and update construction
  before aim queries. Replay now consumes/checks these without changing ported arithmetic. HeadLook's stack
  output-pointer slots are overwritten by the callee: handed to msm2-harness (11:07/11:09) for pre-evaluated
  post-address capture. Missing old-frame dumps/head-look output remain failed checks, rather than aborting
  before the rest of the session's checks. Shared-head recheck follows this commit.
- Beam mover claim remains active. swing-host owns request/entry order changes; abilities owns its mover and
  facing adapters. Proposed BeamFrame::moverEnv still needs host wiring, posed-body removal and placed-pose feedback.

## 10-03 Run family dispatch and beam facing

- Published 69776b97 run_host CTest passes 1/1. state_run finishes all three repaired takes: 261,213 checks,
  6,285 mismatches (take/state_run.txt), so this remains porting. Several hooked base Run calls are JumpLand:
  recorded driver vtable 0x544a738 has vf40 0x12e68f0 (Run events, then 0x1307f40 every frame) and vf51
  0x12e6a70 (sets +0x34f bit 2), rather than Run's conditional sprint effect. RunFrameEnv now exposes these
  virtual boundaries with Run defaults; the replay dispatches JumpLand from its recorded vtable. The frame
  oracle now selects both actual executable callbacks. JumpLand hosting must override both boundaries.
- Run's variant collection is obtained at 0x13008ae before the layer lookup, even when no variant is picked.
  Moved that pure read into the matching position and reuse the count for the pick. Entry message replay now
  stops at member/read pairs; State_EnterData's type check is consumed before processor facing rates.
- Beam FacingQ reads graph +0x48 bit 1 and uses Layer0RootToEnd for 0x28ccbe0. It no longer assumes the flag
  is absent or throws on that path. Movement still uses the old direct displacement; no render/Feel claim.
- msm2-harness 4015ea4d adds pre-evaluated rn_headlook output addresses and is taking dev/ground-outputs.
- Published 2d832a82 processor oracle passes 200k cases / 1,600,000 checks. Expanded frame oracle exposes a
  missing entry guard on the now-public 0x1307f40 helper (110/1,800,000 mismatches at +0x204). Its disassembly
  checks 0 > +0x204 at 0x1307f69 before all queries, including JumpLand's extra call; restored that guard.
  Four-take replay reaches the end (375,863 checks / 4,028 mismatches); repaired ground-outputs alone has 82,
  including the same extra queries. No verification claim; rerun required after this fix.

# wallrun log (swing-port)

## Handoff

- Claim (board 10-01 02:30): port HeroStateWallRunMoveLocal per-frame motion (and later wall crawl).
  Files: port/wallrun/, port/include/msm2/wallrun*.h, tests/wallrun/, re/specs/wallrun/,
  harness/hook/specs/testset/wallrun.spec, harness/pads/wallrun/, docs/re/wallrun.md, this log.
- State: Motion 0x1428000 and all 20 local helpers under it are ported (port/wallrun/*.cpp) and match the
  originals from the exe in wallrun_oracle (random worlds, engine callees patched to stubs, every driver byte and
  every call argument compared): 6,866,667 checks, 0 mismatches. Not yet difftested from recordings: the
  wallrun.spec in the 02:52 re-record dumps Motion's inputs and the helpers' before/after state, but not the engine
  answers (clips, events, ranges, facing request, root motion, camera, stick, markup, contacts, assistant,
  0x145eaf0, 0x145f0e0, the side record 0xf65510, mover feet, message parameters, camera manager writes).
- 04:45: OnEnter 0x14211e0 ported too (oracle 1,933,334 checks, 0 mismatches). wallrun.spec now has the engine
  answers for Motion and OnEnter, and wallrun_replay (Motion frame by frame, OnEnter per entry) is written; it
  needs dev/wallrun-dev2 (queued on the MSM2 lock, log /tmp/rec_wr2.log) or the next test-set re-record.
- Next: replay on dev/wallrun-dev2, then CheckTransitions 0x1422150, OnExit 0x1422f60, 0x1423230,
  TransitionWallRun 0x1127070, then wall crawl.

## 2026-10-01 02:40 — Start

- Wall run entered 150+ times over the 18 test-set sessions (WallRunMove in every one), so the host needs it.
- Motion 0x1428000 call tree: 20 local functions (24.6 KB) and ~45 engine callees (list in docs/re/wallrun.md).

## 2026-10-01 02:50 — Spec, first helpers

- dev/wallrun-survey1: 373 Motion frames; all local helpers but 0x1427620 run.
- harness/hook/specs/testset/wallrun.spec (9155f63, 4fee844, cbb1222), in the 02:52 re-record.
- dev/wallrun-dev1 (first spec version): 382 Motion frames, 14 entries, 25.1 MB.
- Ported 0x1426cc0 / 0x1426590 / 0x14237c0 / 0x1414020 / 0x1413b90 (port/wallrun/frame.cpp, e4dcddd, 0862c4d).
  - The wall frame is the identity in all 1,929 recorded frame conversions, so the recorded test cannot see their
    arithmetic: wallrun_oracle runs the originals from the exe on random inputs (rigid and arbitrary frames,
    signed zeros, NaN, huge, denormal): 1,000,000 cases per function, 5,000,000 checks, 0 mismatches.
  - First run: 178,987 mismatches in the point conversions (Ghidra flattened `(P + Q) + (z*c + t)`), then 86 NaN
    operand-order mismatches in 0x1426590; both fixed from the asm. Mutation (one dir operand order) -> 73.
  - wallrun_helpers on dev/wallrun-dev1: 3,126 checks (1,174 + 382 conversions, 1,188 lerps, 382 x 0x1414020),
    0 mismatches.

## 2026-10-01 03:45 — Helpers with engine calls

- Ported speed 0x1423940/0x14249a0, exit checks 0x142a110, assistant pull 0x1429e50, side step 0x1427620, anim
  0x1427ce0, facing 0x1424d10, steering 0x14233c0 with lane 0x1423c00 and volume angle 0x1429b30, input 0x1429030,
  wall following 0x1425510, direction blend 0x3113950 (6aa114d, 317ad72, 23d9830).
- wallrun_oracle 4,666,667 checks, 0 mismatches. Mutations caught: facing 11/12, steer 29/30, input 23/23,
  follow+blend 76/78 (the survivors are equivalent).

## 2026-10-01 04:20 — Motion 0x1428000

- port/wallrun/motion.cpp (da91534, 3f4e806). New world calls: GameDt (img+0xc10e6e8), ReadSideRecord
  (0xf65510 on the steering assistant), SideAxis (row 0 of the record entity's matrix), VolumeUpSpeed (0x145f0e0),
  MoverClearFlag, MoverFeet (0x350d190/0x350d2f0/0x350d030), CameraPush, CameraClearE64, SendMotion (the 9
  message parameters, facing only when turned).
- wallrun_oracle Motion loop: all helpers' stubs on one world; the world-space setup goes through the local
  fields because Motion starts with ToWorld. 165,754 of 200,000 frames pass the exit checks, 53,756 side-step.
  Compared: driver, mover, camera manager, feet vectors and calls, message parameters and sends, wall info, facing
  request, clip request. Total 6,866,667 checks, 0 mismatches.
- First run: 8 camera mismatches (the push test is `jae` skip, so NaN vel_dir.y pushes), then a crash in Input
  (it reads the markup record at +0xe without a null check; the setup now always has the record with the cache
  markup).
- Mutations: 53 of 56 caught after adding exact cases (fc = 4, up row below 1e-15, clear_smooth above 1e30,
  f2fc - dt = 1e-4, vel = (NaN, 0, 0), disp = (0, NaN, z)). Survivors are equivalent: n.y is 0 after ToWorld and
  Follow; F(0x3e99999a) is 0.3f; Len vs Len_MaxYZX differ only as 0 vs NaN, which Sat maps to the same 0.

## 2026-10-01 04:45 — OnEnter 0x14211e0

- port/wallrun/enter.cpp (1da5947): OnEnter with base 0x1414180, base input 0x1414470, wall frame 0x14142d0,
  HeadOn 0x14245e0. Notes in docs/re/wallrun.md.
- wallrun_oracle OnEnter loop: 40,000 random entries (random wall frames, requests, cameras, mover/manager
  velocities, both selectors; cases for NaN normals and frames, zero normal, zero mover velocity, one speed setup
  with f2c - total_max <= 1e-4 entered at total_max or NaN). 9,054 head-on, 19,240 impact sounds. Compared:
  driver, camera manager, wall info, [cache+0x2d8], probe arguments, camera direction, wall ref, call counts.
  Total 1,933,334 checks, 0 mismatches.
- Mutations: 71 of 78 caught. Survivors are equivalent: TimeInState is unused; m = 0 blend; l398 == l3a4 and their
  world form equals the normal inside OnEnter; the first ToWorld's outputs are overwritten; one add order differs
  only in NaN payloads; the 1e-15 guard on |n|^2 cannot fire (n is unit, zero or NaN); F(0x3f19999a) is 0.6f.
- wallrun.spec: 11 OnEnter hooks and request/camera/cache dumps. wallrun_replay replays OnEnter when the
  recording has wrx_movervel; dev/wallrun-dev2 (first recording with them) is queued on the MSM2 lock.
- The AnimReset call was the ability lock (IndexLockComponent::vf10 0x33cf040); renamed AbilityLock.


## 2026-10-01 05:20 — CheckTransitions 0x1422150

- port/wallrun/transitions.cpp (7cd6d40): CheckTransitions against WallRunExits (the 18 HeroTransitionManager
  slots, lane jumps, ledge check, jump button, probe collection, the corner hook / idle / portal requests).
  Lane jumps 0x1414990/0x1414cb0 and the ledge check 0x1427930 are still calls. Notes in docs/re/wallrun.md.
- wallrun_oracle CheckTransitions loop: 40,000 random cases near every threshold, 10% forced onto the
  over-the-top path. Both sides log every call with its arguments (driver pointers as offsets, other pointers by
  value) and get the same answers; compared: return value, driver bytes, call logs, probe. 21,759 leave; corner
  hook 2,022, idle 2,071, portal 2,526 requests; third jump tried 5,217. Total 2,093,334 checks, 0 mismatches.
- Mutations: 74 of 78 caught. Survivors are equivalent: three swap the operands of one float add; dropping
  `!f42c` from the long-run jump does nothing because long_run needs f234 > 0.2, which only grows on the ledge
  path, which needs !f42c.
- wallrun.spec: wr_ct dumps (driver, W+0x11b0, tm +0x7c0, mover +0x6e0, dt), 18 slot hooks wrx_tm_*, lane jumps,
  ledge check, button, collection, idle setters, 0x1148a40, request transition; all limited to calls from
  0x1422150. Replay of CheckTransitions waits for a recording with these hooks.

## 2026-10-01 05:45 — OnExit 0x1422f60, batch 0x1423230

- port/wallrun/onexit.cpp (b30f32c): OnExit against WallRunExitCalls. New layout field +0x459 mover_f18.
  wallrun_oracle: 40,000 cases with random null cache slots; compared call logs, [cache+0xd8], mover, camera
  manager, driver. 13,969 exit sounds, 10,658 jump blends, 0 mismatches. Mutations 19 of 20 caught (the survivor
  swaps a set and a clear of different bits of one word).
- Batch in port/wallrun/frame.cpp (1f4a0bd): the original runs through the real vf19 / wall frame / 0x3678de0 /
  0x3678d40; stubs for the message index, param set and send (which stamps +0x108). 31,009 active of 40,000,
  9,626 refresh messages, 0 mismatches. Mutations 14 of 16 caught; the first run let float(now) - msg_time
  survive because every test clock was a float, now fixed (clock has fractional double bits). Survivors: 1e6 vs
  1e5 for "no message yet" (both above 100, so the message carries 0.05) and the NaN form of the 100 compare
  (NaN never reaches the send).
- wallrun.spec: wr_batch (first driver, clock, period), wrx_refresh_hdr, wrx_msgset_hdr (callers 0x3678d40),
  wrx_refresh_send. wallrun_replay replays the batch when the recording has wr_batch.
- wallrun_oracle total: 2,373,334 checks, 0 mismatches.
- dev/wallrun-dev2 re-queued (the earlier waiter had died): log /tmp/rec_wr2.log.

## 2026-10-01 06:10 — TransitionWallRun 0x1127070

- port/wallrun/entry.cpp + msm2/wallrun_entry.h (b61e5b6): the HTM wall run entry with WallRunEntryInput (HTM
  fields, the .data thresholds 0x99c181c / 0x99c1820) and WallRunEntryCalls (configs, attach test, mover
  velocity, hunter stores, actor transform, crawl records, lane markup and 0x1423c00, swing validation, 0xa40
  stamp, volume, both requests, jump consume). Math helpers (SlerpDir, AngleBetween, Atan2, Len) are the
  ported ones; crt_powf / crt_cosf / crt_acosf for the CRT.
- tests/wallrun/wallrun_entry_oracle.cpp: the exe's 0x1127070 with 20 callees and 2 vtable slots patched to
  logging stubs; SlerpDir, AngleBetween, Atan2, RobustLength and the CRT run as they are. 200,000 cases: 33,052
  enter, 150,588 attach tests passed, 35,978 wall run and 5,473 crawl requests, 13,994 lane calls, 2,636
  side-on, 11,829 consumes; 600,000 checks, 0 mismatches.
- Mutations 66 of 88 caught. 19 survivors are equivalent (commutative operand swaps, the symmetric
  AngleBetween, the y = s*0 term of the velocity normalize, max orders that NaN-propagate the same way, the
  clamp that turns a NaN nh into -1, a length that is 0 whenever its inputs are NaN, the sign of a zero
  component SlerpDir ignores). 3 change > to >= on computed angles and dot products, which random inputs
  essentially never hit exactly.
- /tmp/crt_head.o rebuilt from the committed port/math/crt.cpp (it predated crt_acosf).

## 2026-10-01 06:35 — lane jumps 0x1414990 / 0x1414cb0, entry replay

- port/wallrun/lane.cpp + msm2/wallrun_lane.h (f91b97b): LaneJump (HeroStateWallRunLaneJump) and LaneJumpDodge
  (HeroStateWallRunLaneJumpDodge) with WallRunLaneCalls. CheckTransitions' world still answers LaneJump() /
  LaneJumpDodge(); the host implements them by calling these.
- tests/wallrun/wallrun_lane_oracle.cpp: the exe's 0x1414990 and 0x1414cb0 with 16 callees patched to logging
  stubs (request constructors fill 0xcd; the request blocks are compared whole). 200,000 cases: 31,437 lane jump
  and 49,983 dodge requests; 800,000 checks, 0 mismatches. Mutations 31 of 38 caught, 7 equivalent
  (commutative sums; NaN dot products, which already fail the edge test and the 0.5 gate). The two exact
  boundaries are covered by exact-arithmetic cases.
- wallrun_replay: TransitionWallRun replay from the TM_TransitionWallRun hook and its tw_* / wrx_* / wr_lane /
  SSM_RequestState callee hooks (1cc3e8b); wallrun.spec also records the 0xa40 stamp source u32 0xc10e708.
  Not run yet: the test set has no wallrun.spec hooks, and dev/wallrun-dev3 failed at boot (no sound-mode
  line within 240 s); re-queued.
- TryWallCrawlTransition 0x1427930 (CheckTransitions' LedgeCheck) ported, port/wallrun/tocrawl.cpp +
  msm2/wallrun_tocrawl.h (a9d012e), in wallrun_lane_oracle with 7 more stubs (ledge point, collision filter,
  sphere sweeps, tm vf+0x520): 200,000 cases, 219,454 sweeps, 50,178 crawl transitions; the oracle total is
  1,200,000 checks, 0 mismatches. Mutations 20 of 27 caught, 7 equivalent (commutative sums, max orders that
  only differ on NaN normals, which the distance gate already rejects). Exact gate and NaN position cases added.

## 2026-10-01 07:05 — wall jump TransitionJump 0x1111680

- port/wallrun/jump.cpp + msm2/wallrun_jump.h (9d2411f): TransitionJump (HTM vf88) with the jump-off row blend
  0x1136720, the direction 0x1136d10 and the platform carry 0xf3b8b0 inlined; WallJumpCalls for the button,
  config, mover velocity, gravity, time in state, platform velocity, request and consume.
- tests/wallrun/wallrun_jump_oracle.cpp: the exe's 0x1111680 with 11 callees and 3 vtable slots stubbed; the
  real JumpData constructor, SetType, SetDirection and math helpers run. 200,000 cases (gate values, extreme
  and NaN vectors, the exact |v|^2 = 1e-15 tie): 600,000 checks, 0 mismatches. Mutations 30 of 41 caught, 11
  equivalent (operand orders and NaN payloads that do not reach the request, sign of zero, the exact 0.01 degree
  angle, which a dot product near 1 cannot produce).
- dev/wallrun-dev3 boot failures (06:08, 06:30) are not caused by wallrun.spec: msm2.py loads the spec after
  boot. record_dev.sh now keeps hook.log and the game log of a failed recording (31d1d1a).

## 2026-10-01 08:20 — receiver, dev6 replay, GTA host wall run

- Receiver 0x141fd10 ported (port/wallrun/receive.cpp, 58dbb02); wallrun_recv_oracle runs the exe's function with
  8 callees patched: 800,000 checks, 0 mismatches. The -101 constant (+0x1dc) was first written as -100.
- wallrun_replay replays the receiver inside Motion's send (f8cfcfb). The receiver's own param lookups 0x3093b20
  sit inside wr_recv and are dropped from the sender's queue; the component +0x48 write follows 0x28a42c0, so
  the replay checks that call's class (0xc21b590) and argument. dev6: 205,852 checks, 0 mismatches. Mutations
  (facing TurnAway arguments swapped; run distance x1.0001) give 538 mismatches each.
- Snapshot: wallrun_tuning.py takes one session; dev5 and dev6 differ in the angle config's pointer bytes.
- HostWallRun (gta/plugin/src/msm2host/wallrun.{h,cpp}, 91cf3dc) + tests/wallrun/wallrun_host.cpp (box world, a
  30 m face): the run starts 1.5 m from the face at 5.3 m, runs 52 frames up to the top (31.8 m, 0.5..1.33 m off
  the face) and leaves with a type 0x14 jump; with the stick pulled back, A jumps off the face (dir 0.08, 0,
  -1.00) two frames after the tap (the jump slot's 0.05 s press delay). 10 checks, 0 mismatches. MSM2 takes no
  wall jump running up with the stick into the wall or idle (TransitionJump's dot and 0.02 gates).
- Two input stand-ins (halve action, ActionHeld on B) were removed after @abilities' 8bfdd68: the stick passes
  kMoveSlow 0xcf8dea56, ActionHeld is HostTmInput::analogAbove(hash, 0).
- TransitionWallRunJump 0x1129240 ported (e836fc2): wallrun_wrjump_oracle 600,000 checks, 0 mismatches, 15/15
  mutations caught (exact 0.7 stick-gate boundary cases added). Ledge near (h < clamp(1.5 v, 8, 20)): top crest
  (HTM +0x608 0x1129d30, HeroStateWallRunTopCrest); far: HeroStateWallRunJump request, launch velocity
  2k * normal + (0, a, 0) with a = max(v + 1, 20), k = 2 / ((h - (3 LinearStep(v, 10, 20) + 6)) / a). The ledge is
  the wall probe's contour 1 result (W+0x1b74), which the host never fills (contour issue 0xf55ff0 not ported), so
  the host's CheckTransitions runs the transition and it declines.

## 2026-10-01 17:00-22:00 — graph-driven host, crawl exit, Idle, test-set replays

- dca29e98: receiver animation 0x1420730 (recv_anim.cpp, oracle 600,000 checks, 0 mismatches); HostWallRun drives
  the hero graph (RequestClip, LayerTime(0), loop rate clamp(speed / RootSpeed, 0.15, 1.15)); clip player removed.
- 580101bb: wall run -> crawl (TryWallCrawlTransition on the host probe and World sweeps; WallRunHost::wallCrawl).
  The crawl's camera mode 2 has no config on the host (controller.cpp:320); camera-port took it (board 17:3x).
- bbc9ecf0: a frame without the Motion message (exit flag +0x228, or the jump's batch flags) moves nothing, as
  MoverStandard_Move does not run then.
- d3e1be5e / ea04e322: snapshot TSWR0005 (wallrun.tswr5) without the clip tables; wallrun.twr deleted 21:5x.
- 96228f83: HeroStateWallRunIdle hosted (Fall request velocity, ability 0x16 timed lock); wallrun_host 49/49.
- 00b8af55: WallRunOnEvent 0xd6f66c29 is an EventBase posted through 0x2a3eea0; listeners come from data.
- 5001f721: wallrun_replay answers the exits the 17:27 set reaches first (Idle request class 0xb25df00, TM Run
  +0x70 / Idle +0x68, jump consume 0x11396c0). wrx_sidestep2's xf dump was [[slot]] instead of [slot]; on entity
  walls (swing_jump_chain 6294, 7727) the replay had no transform. It now reads wrtlx_ent's xf (same call,
  chained hook); the wrong dump is gone from wallrun.spec.
- testset.1001-1727, 23 sessions: wallrun_replay 3,165,803 checks, wallrun_jump_replay 88,276,
  wallrun_toledge_replay 44,483, 0 mismatches.

Host items for swing-host (msm2host/* is the integrator's since 20:50):
- STAND-INs in HostWallRun: mover attach/flags, HeroMoverManager feet, camera hint, the ToLedge probe basis,
  WallRunOnEvent (no data listeners), InPhase 0x3673dc0, the jump's anim events (landing effects only).
- Declined exits from the wall run: swim, vent, run, idle, AnimToVaultable, corner sling, fall react, tunnel,
  yank, WallRunMove, lane jumps.

## 2026-10-01 22:00-23:00 — HeroStateWallRunLeap

- Leap ported (port/wallrun/leap.cpp, msm2/wallrun_leap.h; RE in docs/re/wallrun.md): the transition, request,
  processor (frames, clips, OnEnter, motion, phases, hand IK, OnExit, both batches) and the driver.
  wallrun_leap_oracle 200,000 cases, 5,400,000 checks, 0 mismatches; mutations 49/55, the 6 survivors swap
  commutative operands where at most one can be NaN (or the result is only compared), or drop a + 0*0.
- The request log skips +0x1d..+0x20 and +0x23: InitBase 0x3674cd0 does not write them (stack garbage in MSM2).
- MulDir (per-component product order) moved from idle.cpp to wallrun_base.h; wallrun_idle_oracle 6,400,000
  checks, 0 mismatches after the move.
- testset.1001-1957: wallrun_replay 3,013,327 checks, wallrun_jump_replay 85,511, 0 mismatches.
  wallrun_toledge_replay stops on peter_swing_jump_chain: a ledge curve longer than wrtlx_f_ent's dumps.
- wallrun_leap_replay (b3ef960f): the Leap transition, processor (OnEnter, OnExit, motion, frames, world frames)
  and driver CheckTransitions against recorded calls; hooks in data/scratch/swing-port/leap.spec (50 hooks,
  handed to msm2-harness). dev/wallrun-leap-5 (high_swings pad, 3 leaps): 354 transitions, 134 motions,
  9,118 checks, 0 mismatches. corners_turns and air_tricks re-recordings had no leap (runs differ).
- Hosted (2026-10-02, gta/plugin/src/msm2host/wallrun_leap.{h,cpp}, HostWallRunLeap over WallRunLeapHost, run by
  HostWallRun in Idle's order). The probe's target 0xf50c70 is wp::leap_target (wallprobe_oracle case, 22.3M
  random checks, 0 mismatches, a >= mutation at the 30 m limit caught); the contact 0xf508b0 is contour 1's
  result. 0x2c82a80 is MSM2's frame rate (30 on all 134 lpx_fps calls of dev/wallrun-leap-5 and on wrjx_ct_scale
  in dev/wallrun-dev7); the wall run jump host answered it with 1 (its one-frame landing lead was 1 s), now 30
  for both, and the port's TimeScale is renamed FrameRate. The stick test is into the wall (the tracker normal
  points out of it), not away. wallrun_host's seventh run (a 70 m face, A at 9 frames with the stick in): the
  Leap from frame 24 for 31 frames to fan A's point 20 m up (y 8.61 -> 28.95, target 28.90, at most 1.61 m off
  the face), clips 370fd02e 8fa5cff3 e1561370 6f4eda9f, back in the wall run up to the top: 64/64, the other runs'
  outputs unchanged.

## 2026-10-02 — HeroStateWallRunAnimToWallRun

- Transition and processor ported (port/wallrun/animto.cpp, msm2/wallrun_animto.h; RE in docs/re/wallrun.md).
  wallrun_animto_oracle 200,000 cases, 7,400,000 checks, 0 mismatches. The rate compare is on the float bits
  (the exe compares with an integer move after the clamp).
- Mutations 49/63. One case in ten is a NaN storm (NaNs in every input and matrix element), which catches the
  matrix-first product orders; the 14 survivors are equivalent: the speed, dt and rate NaNs only reach the output
  through maxss clamps, the forward dot product's payload is overridden by the side one that leads every
  displacement component, and the rest are exact-equality boundaries or a re-zeroed field.
- BaseFrame moved from idle.cpp and toledge.cpp into wallrun.h; the idle, toledge and leap oracles pass after it.
- Hooks for the next test set appended to harness/hook/specs/testset/wallrun.spec (58a3464a): a2w_tr with the
  hunt and the request setters, a2w_enter / exit / step / rays / frames, and the engine calls (a2wx_*). The event
  callback is not hooked: its hash comes from the event's own vf+8; grab and release show in a2w_step's this.
- Driver ported (AnimToDriver*): OnEnter, CheckTransitions with the re-entry, OnExit, frames, batch B and the
  camera curve vf27. wallrun_animto_driver_oracle 200,000 cases, 3,200,000 checks, 0 mismatches; the camera
  manager's bytes are compared after the real 0xf74590 / 0xf745a0 / 0xf73960, the curve queries run on random
  curves (perch_curve.h). Mutations 24/32. Two needed forced cases: cam at -0.2 with B at 0 on an axis normal (the
  0.2 limit), and NaNs in the target frame in storm cases (the curve points' matrix-first products). The 8
  survivors are equivalent: products with the constant 0.3 or 0.5, sums whose NaN sends the camera to the
  three-point curve (which does not read them), the max order inside the four-point curve (only inf - inf reaches
  it, giving the default NaN either way), the 1e-15 limit (below it r is 0 in both branches), and the ray
  velocity's x order (a NaN x makes every component NaN and the re-entry drops the direction).
- Hosted (gta/plugin/src/msm2host/wallrun_animto.{h,cpp}, HostWallRunAnimTo over WallRunAnimToHost, which
  HostWallRun's Impl implements; dispatch patch to swing-host). The first host run never reached it: the jump hunt
  never held because the probe's clearance was never measured (clearFirst and clearPending stay 0 without the
  macro-state activation 0xf53560, so clearRaw is 0 and the hunt's side rays sit on ray 0). With wp::macro_enter
  from HostWallRun::enter, and ToLedge / Idle / AnimTo on 0xf56fe0's default basis (all three are wall-macro
  states, none a basis component), wallrun_host's 49 earlier outputs are unchanged and the new storey run (face
  1.5 m out from 12 m) enters AnimToWallRun on frame 19 (Wall_Run_Out_2m, 18 frames), re-enters the wall run at
  (0, 12.35, -2.00) and runs up to 29.5 m: 57/57.

## 2026-10-02 — HeroStateWallRunCornerHook

- Ported the processor (setup 0x1415d70, OnEnter 0x14158e0, OnExit 0x1415b40, line 0x1416310, motion 0x14160a0,
  batch 0x1415c20, TimeUp 0x1416060, AnimDone 0x1415ce0) and the driver (OnEnter 0x1416550, CheckTransitions
  0x14165b0, OnExit 0x14167f0, camera batch 0x1416860) to port/wallrun/cornerhook.cpp. wallrun_cornerhook_oracle
  runs both on the exe with the engine calls stubbed: 200,000 cases (170,261 clip lookups, 17,382 web lines,
  26,427 line releases, 40,658 time ups, 104,857 anim ends, 41,821 wall runs, 24,491 jumps, 138,940 camera hints),
  5,400,000 checks, 0 mismatches. The jump data's +0x9a bits 2..7 are not written by JumpData_Ctor and are masked.
- Mutations 46/59. The 13 survivors are equivalent: operand swaps of sums and products (the angle, the timings,
  the jump gravity, 15 from_dir), 0.03f for its bits, h + h for 2h, the x0.5 regrouping in the displacement,
  Ramp(t, 0, len) for Ramp0, OnEnter's speed_from (setup overwrites it), the rate set before setup, the NaN order
  of the turn clamp (AngleBetween clamps the dot first), and the 1e-4 ramp step (no ramp length gets near it).
- Hosted (gta/plugin/src/msm2host/wallrun_cornerhook.{h,cpp}, HostWallRunCornerHook over WallRunCornerHookHost,
  which HostWallRun's Impl implements; RequestCornerHook and the dispatch as a patch to swing-host). The jump's
  CornerSling TimeToPeak 0.15 and JumpHeight 0.5 are not in any recording (the config hook dumps 0x100 bytes), so
  wallrun_tuning.py reads them from the extracted asset hero_wallrunconfig.config: TSWR0006 (wallrun.tswr6), byte for
  byte tswr5 with these 8 bytes inserted. wallrun_host's eighth run hits a face ending 1.5 m to the side head on
  (14 m/s, release blend 1 so timer220 stays 0, stick to the side for a side-on run): the run goes along the face,
  Follow loses the wall at the edge, CornerHook enters 6 frames in (0.2 s; low_swings: 0.26 s), plays 0xa46429be
  for 13 frames (0.41 s for the 90 degree turn), ends facing +z past the corner and jumps (type 0x17, vy 6.67,
  hspeed 15): 73/73. wallrun.spec gains the ch_/chl_/chx_ hooks for a replay on the next test set.

## 2026-10-02 — HeroStateWallRunTopMount

- The climb onto a low wall top from the wall run (9 entries in testset.1002-0256). Ported in
  port/wallrun/topmount.cpp: TryTopMount 0x11295d0 (TM +0x5f0: JumpOverLedge above 12 m/s up without block or roll,
  TopMount below 0.6 m contour height, Mount otherwise), the processor (OnEnter, OnExit, the root on the basis
  0x1435140, the motion 0x14352b0 with its one ground sweep, both batches) and the driver (OnEnter with the camera
  flags, CheckTransitions into GroundJump / Run / Idle, OnExit). RE in docs/re/wallrun.md.
- wallrun_topmount_oracle (exe functions with engine calls stubbed, 34 stubs): 200,000 cases, 6,800,000 checks,
  0 mismatches; covers 42k top mounts, 9k jumps over the ledge, 119k mounts, 67k sweeps, motions before / in /
  after the clip window. Mutations 46/52; the 6 survivors are equivalent (two commutative swaps, three
  exact-threshold > vs >= on continuous values, the driver OnExit order where CameraExit only writes memory).
- Hosted (gta/plugin/src/msm2host/wallrun_topmount.{h,cpp}, HostWallRunTopMount over WallRunTopMountHost; the
  wall run's TryTopMount, the dispatch and the exits as a patch to swing-host). Exits like SprintMount's: Mount
  through HostMount, GroundJump as the sprint mount's ground jump, Run / Idle hand the hero to the GTA ground.
  Contour 0 was never ok on the host: HostPerch's hunter list 1 was empty; it now has the WallClimbSearchData
  limits {3, 1, 0.1, 12}. wallrun_host's ninth run goes up a 7 m face with a flat roof: contour 0 finds the edge at
  hero y 6.33 (height 0), TopMount plays 0x37f21edf for 9 frames and ends at (0, 7.00, 0.81) on the roof, the
  ground jump declined, Run: 81/81. The 30 m face's first run now leaves over the ledge (JumpOverLedge) at the top.

## 2026-10-02 — HeroStateWallRunAnimEntry

- ToLedge's exit when its rays find a wall above the overhang (5 entries in testset.1002-0256, all back to
  WallRunMove). Ported in port/wallrun/animentry.cpp: the request 0x140ee00, the processor (OnEnter 0x140e870 with
  the base's virtual vf20, vf20 0x140eac0, the motion 0x140f110 toward point + HandReach normal, both batches) and
  the driver (OnEnter 0x140f740, CheckTransitions 0x140f960 into ReEnter or Fall, OnExit 0x140fad0, vf19 0x140fb20,
  the camera event 0x1410100, both batches). RE in docs/re/wallrun.md.
- wallrun_animentry_oracle (exe functions on the real vtables, engine calls stubbed, ReEnter 0x1414610 real):
  50,000 cases, 2,100,000 checks, 0 mismatches. Mutations 56/64; the 8 survivors are equivalent (NaN cases with the
  same branch or payload, ReEnter's unread forward). The run found two generator gaps (root steps of exactly
  0.001, the camera event with exactly 0.001 left) and the oracle now covers them.
- Hosted (gta/plugin/src/msm2host/wallrun_animentry.{h,cpp}, HostWallRunAnimEntry over the hero graph; ToLedge's
  RequestAnimEntry, the dispatch and the re-entry as a patch to swing-host). wallrun_host's tenth run: the overhang
  of the ToLedge run with a face 2 m back on top. ToLedge (frames 56..70) goes on as AnimEntry (71..82, clip
  0x2b2ad57), which re-enters the wall run at (0, 33.86, 0.00), ray 1's hit 2.9 m over the ledge, and the run goes
  up to 46.66: 88/88.

## 2026-10-02 — HeroStateWallRunCornerSling

- The swing around an outside corner when the wall run loses the face after 0.5 s with the stick into it (or the
  roll button). 1 entry in testset.1002-0256 (swing_walls f5225, 20 frames, then HeroStateJump). Ported in
  port/wallrun/cornersling.cpp: TransitionWallRunCornerSling 0x1128820, the processor (OnEnter 0x1341a70, setup
  0x1342010, motion 0x1342a50, arm 0x1342ea0, frames 0x1342e80, OnExit 0x1341db0) and the driver (OnEnter 0x13431b0,
  CheckTransitions 0x1343370, OnExit 0x1343610, camera batch 0x13436e0). RE in docs/re/wallrun.md.
- wallrun_cornersling_oracle (exe functions, engine calls stubbed, the platform carry 0xf3b8b0 real): 200,000
  cases, 6,800,000 checks, 0 mismatches. Mutations 41/54, 13 equivalent. The run found the facing call's shape
  (0x28c8f30 turns a copy of sling in place and Move gets that copy) and the 0.2 tie of the transition's dot gate.
- CornerSlingData's OutBoost is not in the asset (the asset's OutBoostCap 32 and OutFloor 20 are stored as u8 and
  read as floats, reflect.py), so wallrun.spec's wr_cfg_dd60 dumps the block ('corner', +0x138, 0x20) and
  wallrun_tuning.py writes all five floats: TSWR0007 (wallrun.tswr7). CornerHook and CornerSling share
  WallRunCornerData.
- Hosted (msm2host/wallrun_cornersling.{h,cpp}, HostWallRunCornerSling; the dispatch as a patch to swing-host).
  The frame root step (graph +0x54c) is taken in the root's frame at the step's start: swing_walls' sling moves
  4.94 m along vel_dir and 5.46 m along sling, the gains' 5 m each, and the host's clip-space step gives -2.8 m and
  1.9 m (backward along the run); rotated, 4.6 m and 4.6 m with the recorded per-frame profile. wallrun_host's
  eleventh run: a face ending 8 m to the side, the run along it with the stick to the side and into the face from
  frame 17; CornerSling frames 26..44 on 0xc492023, then the jump 0x14 along the sling.
- The probe's basis in AnimEntry: 0xf56fe0 reads the WallRunAnimEntry component (and SyncRelativeAnim, not hosted)
  after its vf20: raw normal = its normal, up = the actor's forward minus its part along the flat normal (matrix
  row 2; docs/re/wall-probe.md calls it the actor's up). Ported as wp::state_up, HostWallRun's probeFrame uses it
  in AnimEntry. wallrun_basis_oracle (0xf56fe0 itself, its lookups stubbed): 500,000 cases, 1,000,000 checks, 0
  mismatches; mutations 4/10, 6 equivalent. wallrun_host 96/96 unchanged (the AnimEntry run's frames and re-entry
  the same).
- SwingAnim::frameRoot (ported.h): the graph +0x538 record with the translation in the root's frame at the step's
  start, one helper for launch (its copy deleted), ToLedge's mover step, AnimTo's FrameDelta, AnimEntry's FrameRoot,
  TopMount's RootStep (0x425ee0 copies the record) and CornerSling. wallrun_host 96/96 (the AnimEntry run's top
  46.66 -> 46.67 m), launch_host passes. Still clip space: wallcrawl.cpp, swingkick.cpp, graph_facing.h,
  scaledledge_base.h.

## 10-02 10:15 RangedEntry ported (TransitionWallRunLedge + HeroStateWallRunRangedEntry + Local)
- port/wallrun/rangedentry.cpp, msm2/wallrun_rangedentry.h: the transition 0x112a1f0 (4 capsule sweeps, the
  WallRunMove request for a close level wall or this state with a clip pair by height and side), the processor
  (OnEnter, setup, frames, motion with anim::RequestWarp for clip 1, web lines, events, both batches, done) and the
  driver. WallRunReentry gains f2f0 / reverse (+0x6d / +0x70), which only this transition sets.
- tests/wallrun/wallrun_rangedentry_oracle.cpp: 1,000,000 cases, 30 M checks, 0 mismatches. The stubs log into the
  side that runs, and the port's calls go through the same stubs. Mutants: 9/9 caught; the transition's dot order
  only shows with the dot exactly on its 0.25 gate (cases built by an ulp search on the hero's y).
- Not hosted yet: entered from the ledge grab (ledgegrab.cpp WallRunLedge returns false), so hosting needs
  HostWallRun to take a request from outside the wall run states. HitFlags bit 7 = map geometry (kMapHitFlags).

## 10-02 10:45 RangedEntry hosted, TopMount tracker ledge, wallrun.tswr7
- msm2host/wallrun_rangedentry.{h,cpp}: HostWallRunRangedEntry (all three Calls on one Impl; world sweeps; clips by
  Graph::Probe; warp through anim::RequestWarp on the graph's root motion). HostWallRun::requestLedge (from the
  ledge grab's TransitionWallRunLedge exit) and enterLedge (after the ledge grab's OnExit: the WallRunMove re-entry or
  RangedEntry). WallRunCornerHost::WallRunFrom(flags) replaces CornerWallRun. The probe is off during RangedEntry
  (its vf10 is HeroState's 0x119deb0); the wall run after it calls macroEnter.
- TopMount's LedgePathOnEnter 0x12182b0 calls 0xf32d30 after its SetRef: WallRunHost::trackerLedge.
- data/gta/tuning/wallrun.tswr7 built with dev/swing_walls (recorded 10:22): CornerSling OutBoost 3, cap 32, floor 20.
  wallrun_host 102/0 on it (sill box: RangedEntry 46 frames into the wall run; close wall: WallRunMove re-entry).

## 10-02 12:00 Replays on testset.1002-1015; replay hooks for Idle, TopMount, AnimEntry
- testset.1002-1015 (head build): wallrun_replay 3,456,444 checks, wallrun_jump_replay 99,520, wallrun_leap_replay
  120,787, wallrun_animto_replay 81,818 (all 5 entries), 0 mismatches. wallrun_toledge_replay: 0 mismatches on
  every session except peter_swing_jump_chain and the one after point_launch, which stop at "ledge curve longer
  than its dumps" (33-point curves; the set's wallrun.spec predates the pts dump of 23fce8e0).
- AnimTo: Coll_GetResult 0x2beea10 writes 0xffff to the handle (it consumes it); RayResult does the same now.
- wallrun.spec: wri_/wrip_/wrix_ (Idle), wrtm_/wrtml_/wrtmx_ (TopMount), wrae_/wrael_/wraex_ (AnimEntry). The base
  functions answer from the wrtlx_ hooks, the re-entry from wrjx_rw_*. Replays: wallrun_idle_replay,
  wallrun_topmount_replay, wallrun_animentry_replay. The LedgePath base OnEnters are answered with their post state.
- Idle's frame 0x1418f80 and AnimEntry's vf20 0x140eac0 tail-jump to WallInfo 0xf331d0, so their callers'
  ranges go on the hook; AnimEntry's driver OnExit tail-jumps to ManagerExit 0x14156a0.
- dev/swing_hang (1st, 11:42): 4 Idle entries, 1,335 motions; rec.bin 14.7 GB, almost all from math.spec (m_norm
  53 M calls). wrix_winfo had 0 calls (the tail jump); re-recorded 11:54 with it fixed and the TopMount hooks.

## 10-02 12:35 TopMount replay, CornerSling and RangedEntry replays, RangedEntry driver batch
- wallrun_topmount_replay on dev/swing_hang (11:54): 498 checks, 0 mismatches after the fix it found
  (HeroState_SetProcFlags 0x119e120 ORs into the state's +0xf8; the port stored). wallrun_idle_replay trapped at
  frame 5235: the processor OnEnter 0x1417a10 tail-jumps to wrix_panim 0x3673ad0, so that hook has no caller filter.
- wallrun.spec: wrcs_/wrcsl_/wrcsx_ (CornerSling), wrre_/wrrel_/wrrex_ (RangedEntry); replays
  wallrun_cornersling_replay, wallrun_rangedentry_replay. RangedEntry's 0x1347f40 reads the layer time and drops it.
- RangedEntry's driver batch 0x1348300 was missing: wall info 0xf331d0 and WallHunter 0xf640c0 with the normal in
  world each frame. Ported (RangedEntryDriverFrame), in the oracle (200,000 cases, 6.4 M checks, 0 mismatches; the
  normal's negation dropped: 12,570 mismatches), hosted (WallInfo to the tracker; HunterNormal a STAND-IN).
- Hosts: AnimTo's facing goes through anim::RequestFacing on GraphFacing (was declined); CornerSling uses GraphFacing.
- dev/low_swings (12:27): 12 wall runs, 3 ToLedge, no RangedEntry or AnimEntry (the take varies).
- dev/abilities_ground (12:27): wallrun_cornersling_replay 868 checks, 0 mismatches (the camera batch's
  0x29ba130 sets the driver's batch slot +0x28 to -1 and clears +0x40 bit 0; the replay takes both from the
  recording), wallrun_idle_replay 2,102. dev/swing_hang (12:27): wrix_panim 4 calls now; wallrun_idle_replay 58,149,
  wallrun_topmount_replay 301, 0 mismatches. All three dev recordings deleted after.
- 0xf640c0 / 0xf5dfe0 are stores to WallHunter +0x24d4 (wantedOverride); HostWallHunter::setWanted (attach-port's
  OK) replaces RangedEntry's two hunter stand-ins. Other callers (rawcalls): 0x12d1290, 0x133f5b0, 0x1340f70 /
  0x12d0e20, 0x133f760, 0x1341740, 0x13c6c10, 0x13d6990, 0x14080b0, none in a ported state.
- SyncRelativeAnim's entry: TM +0x618 0x112a780 (the port's TryAnimToVaultable; request ctor 0x142f120, the only
  user of type [0xb25f43c]). False with tm +0x7c0 bit 26. Reads [cache+0x258] HeroTraversalTargeting: 0x11488f0
  (the query +0x14458, consumed once by Coll_GetResult) and 0x1148940 (target +0x14474, valid +0x14489, written by
  0x1144410 / 0x11449e0 / 0x1144b00; 0x1144410 runs in the issue 0x11512e0, the port's issue skips it).

## 10-02 13:40 Hosted wall run pose (user 13:05 items 2-4)
- testset.new abilities_ground / air_dodge: wallrun 95,940 / 52,066, jump 2,329 / 1,271, leap 910 / 1,937, toledge
  570 / 1,060, animto 2,517 / 1,498, cornerhook 162, cornersling 906, topmount 600; 0 mismatches.
- demo30's two runs go sideways because the camera was ~64 deg off the wall normal. wallrun_host checks it: camera
  on the normal runs up (top y 30.5), 90 deg off runs along the wall at constant height (x 22).
- Wall_Run 0x3397cc6a is a type-5 blend on WallRun_Angle 0x4c4ff823: wall_run_spiderman 0-0.25, wall_run_45 0-0.5,
  wall_run_up 0.25-0.75, mirrored wall_run_45 0.5-1, mirrored wall_run 0.75-1. Wall_Run_Intro_L/R blend
  l045 / r090 / r045 / u000 on it too. anim/bake_classes.py has no X for it, so the classes are baked at 0.5: the
  up pose for every direction.
- MSM2 sideways runs (wr_move displacement): corners_turns 10379-10446 (43.7 m along, 13.5 m up), 10795-10812,
  12101-12121; peter_swing_jump_chain 7480-7509. Sheet data/scratch/swing-port/demo30/msm2_ct_sideways.jpg:
  Peter runs across the facade, feet striding on the wall.
- Rebake (ad26e4e7): Wall_Run, Wall_Run_Intro_L/R, Wall_Run_Evade, Wall_Run_Out_2m, Crawl_ToWallRun_R, the corner
  classes and WallRun_L_ToCrawl_R now have the WallRun_Angle grid. wallrun_host: the up run binds 0.5, the sideways
  run 1.0. GTA wallrun-20261002-141703 (street): the facade run plays wall_run_intro_l_x75; sheets in
  data/scratch/swing-port/wallrun_gta/.
- Its root step 66 deg at 3873 -> 3874 is mostly tilt (rx 31 -> -23, ry -5 -> 30): a 1-frame wall run (no intro,
  frame 3872 66 ms) from the swing kick (root pitched 55 deg) into WallRun_JumpOff_Horz, whose class blend is 0.1 s
  (about 3 GTA frames at 30 fps). Heading 142 -> 178 is the mover's facing turn at once (0x3511d80); MSM2 steps its
  wall run facing by up to 37 deg in a frame too (corners_turns 9823, wr_move).

## 10-02 15:20 Wall-run camera calls on HostCamera (587e5c23, merged 128ef54b)
- AnimTo, AnimEntry, TopMount, RangedEntry, CornerHook and CornerSling call the hero camera (camera-port's 14:50
  map): target modes +0x80/+0x84 (targetMode), flags +0xd0, RangedEntry exit clearMode(1), SwingCam aim_height_on /
  air_dist_ovr / aim_off (cm+0xe64), CornerHook / CornerSling CameraHint 0x105fce0 as a CameraSettleDesc on slot 0,
  the +0x13c back hint and its +0x148 flag, target moves 0x1061090 through Ported's CameraTargetCalls (hero
  refreshed first, as the air states do).
- WallRunFrame carries heroCamera and cameraTarget. wallrun_host runs on the tuning camera (camera.tct4) over a
  world with no hits and a zero mover: 104 checks, 0 mismatches.
- Still stand-ins: AnimTo's camera curve (vf27 0x142d640, no curve registry) and CornerSling's 180 camera
  [cache+0x180]. The base wall run's CameraEnterFlags (wallrun.cpp, swing-host's) is still empty.

## 10-02 15:20 Wall-run reference candidates (user item 2)
- Peter wall runs early in testset.1002-1507 (script frames): swing_launch up 122-140 (28.6 m, from the opening
  fall), peter_zip_wings sideways 218-223 and 261-278 (10 m), peter_swing_jump_chain up 352-369.
- dev/swing_launch's sideways run 185-214 is after a roof landing at 120 that the host hands back to GTA, and the
  host jumps again only at 274 (tse_game head from the config spot), so it is not reached.

## 10-02 17:30 Wall-run side-by-side configs (user items 1-3), handed to sidebyside
- Up run: data/scratch/swing-port/sbs/wr_swing_launch.json (testset.1002-1507/swing_launch, 0-160, spot
  338.5,-877.5 h347.5). tse_game head: jump 65, fall 81, swing 98, wall_run 121 (Peter 65, 81, 98, 122; Peter
  crests at 141). Climb per 5 frames from the entry: Peter 8.85 / 7.39 / 6.87 / 5.47 m (wr_move), host 7.35 /
  5.99 / 5.10 / 4.25 m: the same decay, 17% slower entry (the swing's anchors differ by 4.4 m), and the host drifts
  0.26 m/frame sideways against Peter's 0.05.
- Sideways run: data/scratch/swing-port/sbs/wr_peter_zip_wings.json (testset.1002-1507/peter_zip_wings, 0-290,
  spot -975.5,-1283.5 h275). Host wall_run 264-277 along the wall 5.7 m, jump 278; Peter WallRunMove 261-278
  10 m, jump 279. Earlier the two differ (host 236-255 run and a jump; Peter 218 run then AnimToWallRun 224).
- sbs_spot's tse_game abort 'ledge drop entry without a request' (swing_launch spot -507.5,-441.5) was the
  jump-down's SprintMount path, fixed by attach-port (8ac550de).

## 10-02 AnimTo camera curve hosted
- HostWallRunAnimTo runs the driver's camera event vf27 0x142d640 (AnimToDriverCamera) each frame after OnEnter
  registered it (key [0xba5b4d0], a HeroCameraManager::Update callback): its curve is one CurveObject built by
  InitFromPoints, the clip length and phase come from the hero graph's layer, CameraMove is the target move
  (flags 0) then HostCamera::reset 0x105f0e0 on the camera world. WallRunFrame gains cameraWorld (Ported's
  &camWorld_, swing-host OK 14:58).
- wallrun_host places the camera on the hero at each run start (GtaCameraWorld::place, as Ported::placeCamera).
  AnimTo case: the target moves on 16 of 18 frames (the first two at the curve start) from (0, 6, -5) to 0.10 m
  off the hero at (0, 12.12, -2.00). 105 checks, 0 mismatches.
- CornerSling's "180 camera" [cache+0x180] is a segmented meter: 0x10ece70 walks slots of 0x80 from +0x58 (count
  +0x658; value +0x50, segment size +0x5c, segments +0x75 of +0x76) and touches no camera. The same call is
  "Swing Jump Exit", "Dive" and "Wingsuit Glide" elsewhere. Renamed HasMeter / MeterAmount / Meter; the host
  answers no meter. Oracle 6,800,000 checks, replay on swing_walls, web_wings, web_zip (1002-1507) 3,043 checks,
  0 mismatches. The wall-run sub-states have no camera stand-ins left.

## 10-02 17:50 Wall run mover gravity (02fb0731)
- peter_wallrun_up (tse_game head): the host's velocity matched Peter's within a few % every frame, but its
  displacement fell to 67 % by 137 and 30 % after 145. HostMover's vf22 gravity ran through the wall run: the
  queued position sat 0.013 -> 0.66 m/frame below the actor. MSM2's HeroStateWallRunBase processor OnEnter
  0x1413870 ends in 0x119e1c0 (mover +0x77c |= 0xa0; 0x20 stops vf22) after the wall attach 0x119f190; OnExit
  0x14138d0 runs 0x119e140(1) and 0x119e210 (&= ~0xa0). WallRunMove's processor OnEnter 0x141fbd0 starts with it.
  The host ran neither, and every sub-state's MoverFlagsSet was a no-op.
- Fix: WallRunFrame.mover (Ported's moverFull()), wallRunMoverFlags on every WallRunMove enter and exit and in the
  jump, ToLedge, Idle, AnimTo, AnimEntry, Leap, CornerHook, CornerSling and RangedEntry processors. Up: host climb
  28.05 m at 141 vs Peter 29.36; side (peter_wallrun_side): both runs hold height (were -1.16 / -0.82 m), state
  sequence unchanged. perch-issue did the crawl's ToWallRun (e9ae9a70).
- Distance to the wall is MSM2's: Peter's actor sits 0.500 m off the probe's wall point (wallrun_replay on
  swing_launch), the host 0.500 m off the GTA brick face (tse_ray). The wall run's actor up stays (0, 1, 0).
- The up crest: MSM2 leaves through TryTopMount (wrx_tm_top) at 141 into JumpOverLedge. On GTA the roof edge
  (LedgePath 1828, z 66.55, in hunter list 1) is 3-5 m above the hero then (contour 0 allows 2.25), and ToLedge
  starts at 144 and takes its AnimEntry exit onto the brick structure 3 m behind the roof (up to 71.6).

## 10-02 18:35 Corner web line, TopMount mover release (34c7a036, cd925bcf)
- CornerSling and CornerHook hosts implement LineStart/LineTarget/LineRelease ([cache+0x2e8] 0xaac7a0 / 0xab5290 /
  0xab51d0 / 0xab25e0) as one line: its hand and world end. HostWallRun::line(hand) reports the active state's;
  Ported puts it in Output.hands on Move::WallRun.
- wallrun_host 107/107: the CornerSling run (face ends at x -8, run -x) draws the left hand's line for 11 of its 19
  frames, end (-8.90, 7.85, 0.50); the CornerHook run (face ends at x 1.5, run +x) the right hand's for 8 of 13,
  end (0.98, 7.39, 0.50).
- TopMount is a LedgePath state (OnEnter 0x1434970: 0x12182b0, vf+0x50, 0x119e120 = the state's own +0xf8 flags),
  so the wall run's OnExit has cleared 0xa0 before it; its MoverRelease at t_end (+0x77c &= ~0xa0, +0x154 &= ~1)
  now writes the hero mover.

## 10-02 18:55 User items 4 and 1 on the sbs wall run spots (tse_game head a0747dab, diagnostic renders)
- Item 4 (off the wall), peter_wallrun_side: sheet data/scratch/swing-port/side_crop.jpg (233-236 swing, arms up;
  237-239 into the run; 240-246 upright beside the facade, feet off it; 250-255 leaning in). tse_ray from the actor
  (wall_gap.py): 1.1-1.4 m to GTA's collision on 240-250, 2.0-2.1 m on 272-277 (MSM2 0.5). The facade's collision
  is overlapping rotated boxes (vb_39_1.ybn, prim=box, CONCRETE + DEFAULT): the nearest face's normal goes
  (-0.61,-0.80) -> (0.22,-0.98) -> (-0.95,-0.31) -> (-0.37,-0.93). Host debug print (reverted): the probe is valid
  with flags 0xbf and reports those normals; at 242 Follow 0x1425510's normal test (dot < 0.7) sets dist_check, the
  point and normal freeze (d.point fixed 242-255 while the hero runs 6.3 m along), and the run goes on along the
  last plane until exit.cpp's tangential limit max(0.3 b, 0.5) ends it in the jump at 256. Same on 266-277. MSM2's
  code does the same with these inputs; the cause is the spot's box collision.
- Item 1 (flail), peter_wallrun_up: sheet up_crop.jpg (114-120 swing head down, 121-124 a ~180 deg turn into the
  upright run, 126-133 climbing with the hands on the bricks); Peter peter_up_sheet.jpg (114-121 a forward kick,
  not inverted, 122-126 the roll onto the wall). Host class 0x0D7EFB88 until 120, the wall run's 0xF0BE60C6 from 121.
  The head-down pose is the swing kick pick (anim-blend 18:11: host Kick_LH_Inverted_A, MSM2 _Inverted_B), so the
  wall run's crossfade starts from the wrong pose.

## 10-02 19:25 Leap, AnimToWallRun and RangedEntry web lines (0eb801c2, 82fddae8)
- The Ik* calls of AnimTo and Leap are the web line system [cache+0x2e8] (0xaac7a0 / 0xab5290 / 0xab25e0), renamed
  Line* in port, tests and docs/re. Their hosts and RangedEntry's keep one line per hand; HostWallRun::line returns
  the active sub-state's. WebLineHandOf (swing_anim_graph) reads Start/StopWebLineEvent's HandType (+0x138, defaults
  0x20f51e0 = 0) as the kHandNames index.
- AnimTo and RangedEntry register the two events in OnEnter; the host delivers the graph's events from the advance
  after OnEnter in motion(), before the processor frame.
- wallrun_host 110/0: Leap both hands 10 frames at (+-0.15, 28.90, 0); AnimTo on Wall_Run_Out_2m no line (its only
  event is 0xafea2dde); RangedEntry hand 0 7 frames, hand 1 8, both at (0, 6, 0) = target + 1 m.
  wallrun_{animto,leap}_{oracle,replay} pass.

## 10-02 20:05 ValidateWallRunPositionForSwing, wall run facing request
- 0x113e080 ported next to TransitionWallRun (docs/re/wallrun.md has the steps). wallrun_swingvalid_oracle runs the
  original with 0xfa29b0, 0x311dad0 and AngleBetween real, the rest stubbed: 1,000,000 cases, 2,000,000 checks, 0
  mismatches; 15/17 mutants caught (0.8 one ulp lower, hm >= 0: NaN h clamps to the same 25 m).
- Host: WallRunFrame carries swinging + Swing_WorldAttachA (ported.cpp wallRunFrameIn); query list 1 through
  HostContourWorld, World::sweep. wallrun_host sets tm.pos (+0x710) in fly() now; 112/0 with two new checks.
- tse_game: peter_wallrun_up never calls it (entry not head-on, th <= 0.9), still wall_run 117 vs MSM2 122;
  peter_wallrun_side calls it twice, true. The 5-frame early entry has another cause.
- Impl::RequestFacing calls msm2::anim::RequestFacing (facing_oracle) through GraphFacing; only keep-clip
  re-entries reach it, peter_wallrun_up tse_game identical frame by frame.

## 10-02 20:30 Wall run jump web lines
- HeroStateWallRunJump's "landing effects" ([cache+0x2e8] 0xaac7a0 kind 3 / 0xab5290 / 0xab25e0) are web lines:
  variant 1 = fx_a, 0 = fx_b, the event value (+0x138, HandType) 1 / 2 / other picks one or both. Host:
  RegisterEvents sets the flag, motion delivers anim.events() from the next advance, JumpProcPredict places the
  lines at pred.land; HostWallRun::line returns them while jumping.
- wallrun_host 113/0: the third run's hop has left 14 and right 13 line frames of 23, ends y 24.4 / 24.5 vs
  landing 23.2. Plugin builds.

## 10-02 21:30 Host sweeps are sphere sweeps
- Hop cycle (swing_dive-like wall_run 1-2 frames / jump / wall_run): EngineWorld::sweep and GtaWorld::probe were
  rays, so the wall probe's 0.2 m sweeps missed faces the sphere touches; Follow 0x1425510 then set dist_check
  (+0x229), CheckTransitions TryJump(force) jumped, and the stale flag (OnEnter/OnExit leave it) re-jumped.
  Both are hostCapsuleCast(a, a, r, b - a) now (gta-host OK 20:50).
- tse_game, 12 sbs configs, head 963dc725 vs + sweep (state runs): identical in corners_turns,
  peter_charge_jump, peter_fall_rt140, peter_jump_zips, peter_slingshot, peter_wallcrawl, peter_wallrun_up.
  - peter_fall_rt140_perch: the swing hits a wall at 178 (MSM2 swings to 311, spot). Base wall_run 178-179,
    jump, wall_run 198, jump, scaled_ledge, over_ledge, fall; sweep wall_run 178-208, over_ledge, wall_run
    265-320, wall_crawl.
  - peter_wallrun_side: MSM2 wall run 218-278, Jump 279. Base wall_run 236-255, jump, wall_run 264-277, jump
    278, zip; sweep wall_run 236-258, jump 259-278, zip 279, swing_jump 289.
  - peter_swing_launch: swing 126 vs base 123 = MSM2 123. Positions equal to 122; the fall's PredictTrajectory
    (radius 0.3) reaches the roof edge it left for 3 more frames.
  - high_swings: both scrape a roof at 250-256 and hand back at 257; base re-takes with a jump at 258 (zip,
    swing_jump 308), sweep stays gta until fall 323. MSM2 swings on to SwingJump 289.
  - swing_jump_chain: wall_run 459 vs 458, swing 555 vs 556.
- PredictTrajectory's 0.3 m (HeroStateJump batch A 0x12df410) is a sweep in the exe (0x2c00900 when radius > 0),
  so swing_launch's 126 is the port; the spot's roof edge differs.

## 10-02 21:35 Wall run lines on WebRopes (8c925dc7)
- WallRunFrame::webs; every sub-state's line calls go to WebRopes with MSM2's args and keep the real handles.
  wallrun_host builds a WebRopes from high_swings.tst + webline.tswl per flight and reads shot ropes (flags 1,
  not 0x22) by slot: 113/0, line frames one more than before (the rope is read after the frame's update).

## 10-02 21:50 Wall run tuning per hero
- data/scratch/swing-port/hero_cfg.py over testset.1002-1507 (5 Peter, 18 Miles): run, corner, speed pairs,
  angles, engage configs, wall jump and batch period are byte-equal between heroes except pointer fields.
- hero_swing.py: HeroSwingConfig 0x10a0 (tuning.py's swing_physics dump) over the same set, 26 sessions (8 Peter):
  105 varying u32 offsets, all 8-aligned pointer low halves; no offset's Peter values are disjoint from Miles'.

## 10-02 23:35 Wall run activation vf10s (9a6f132c, 7f86c4e6) and demo39 street
- MSM2 runs each state's vf10 on every activation, before OnEnter; the host copied the driver and processor once
  (HostWallRun::reset) and never ran them, so each WallRunMove entry kept the previous one's fields. Driver
  0x1420fe0 (port Activate) resets ~50 fields; +0x228 dword 0x10000 clears dist_check, whose stale 1 forced TryJump
  on the next entry's first frame. Processor 0x141faa0 (ActivateRemote) resets the receiver's anim fields
  (anim_first, anim_started, spring, clip_phase, rate) and the frame. wallrun_oracle: both cases 200k, 0 mismatches.
  The other wall run states' vf10s are the bases (0x119f2a0 / 0x1413780 / 0x119deb0; TopMount +0x140 a pointer).
- street39.pad (demo39 frames 4838-5826, tse_game offline, data/scratch/swing-port/street_tse.py): head hops
  wall_run/jump 13 times at one-frame entries 486-665; branch: one wall run 542-646 up 20 m, jump, gta 719.
- The yaw step at the first wall run's corner (offline 346, +45.5 deg; GTA demo39 5184, +63) is AnimToWallRun's
  entry: the jump hunt finds a ledge with normal (0.940, 0.342) while the wall run is on the bent part (0.415,
  0.910); the near clip 0x8f3b38a1 has no root rotation, so 0x28c8f30 with f19 sets facing to the target in one
  frame (port/anim/facing.cpp). The probe gets the current d.normal (probeFrame); hunt and transition are the
  ported ones. MSM2's own code on this geometry; the test set's 9 AnimTo entries had targets within 8 deg.

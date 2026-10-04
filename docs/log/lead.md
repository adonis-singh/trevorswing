# lead

## Handoff

- Codex lead resumed 2026-10-03, current AGENTS.md and shared board rules apply. No game lock held.
- Existing swing seed cf184154 already merged as 30050df6; clean worktree reconciled through merge.sh.
  `swing_enter_swing ROW HEX(0x84) pos3 vel3 FX FZ camera12`, all in MSM2 space. Sidebyside owns the
  corresponding tse_game CLI and seed extraction (d0d66a9d queued 11:06).
- Continuing seeded wallrun: `swing_enter_wallrun ROW TMHEX(0x420) FLAGS DIRHEX-or-- ANIM MINSPEED
  point3 normal3 pos3 vel3 FX FZ camera12`. Flags/anim accept 0x-prefixed integers. World hit only; the
  ported TransitionWallRun builds the request, then normal host OnEnter/motion/probes/graph/camera run.
- Dodge replay on published 08dbd6c2, dev/post0005-dodge: vf25 122, vf39 123, vf30 124 completed calls;
  1,206 checks, 3 missing ad_rate callees (4944/5640/6118). 0x12be815 tail-jumps 0x28ce590, so its
  callers filter drops the fall-rate write. HANDOFF to msm2-harness to remove that filter and retake;
  do not weaken the test. Log data/scratch/lead/resume/dodge-dev.log.
- Wallrun seed merged 3f4108aa, shared wallrun_host 118 checks/0 mismatches. Scripted first-frame velocity
  merged 56dad6ad. Predecessor graph seed parser/data boundary implemented; waits on anim-blend's
  seedPredecessor API (8115c32b) and sidebyside's recorded graph extraction/replay. No READY yet.
- Next: finish seeded attach replay and all dodge override recording replays, then HeroDodgeManager/hosting.
  Keep PENDING status ported until full tests and explicit Feel acceptance.
- Driving choice remains user-blocked in BLOCKED.md; do not choose it. Root STOP/DONE stops work.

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

## 10-02 04:00 HeroStateJumpDodge (in progress)
- Classes: processor HeroStateJumpDodge 0xb2464b0 (0x4b8, base HeroStateJump 0xb245e90), driver HeroStateJumpDodgeLocal
  0xb2467b0 (0x3e0). Also HeroStateJumpDodgeLand 0xb2465b0 / Local 0xb2466b0 (vf28 transitions to it); not in row 123 yet.
- Driver overrides: 11 12 13 22 23 25 26 27 28 33 39 41 46 52 56 57 59 60 61 63 64 67 68 70 (new slot, +0x230).
  Processor: 11 13 15 22 23 24 25 28 30 38 39.
- OnEnter 0x12e1ff0: entry 0x1086810(mgr, type) +0x3b8; JumpLocal OnEnter; +0x3b0 1.0, +0x3b4 1, +0x3a4..+0x3af 0;
  +0x3c0..2 = request +0xa4 bits 0..2, +0x3df bit 6; +0x150 = +0x198 = request dir; +0x3d4 = 0x7149f2ca (u64), +0x3dc u16 1,
  +0x3de 0; 0xafa480(actor); +0x3c4 = request +0x9c, +0x3c8..+0x3d0 = 0x1086c10(mgr) +0x128..; forward to +0x144 unless
  FaceDodgeDirection; 0xfb7150(c1e8), 0xfc6630(c208, 1, 0, 0), [cache+0x138] +0x1000c |= 1, +0x274 = -1.
- vf12: AnimTime >= +0x3a0 (vf39: actor value 0xf7b9026f) && vf70 && TM vf26 -> true; else CheckTransitions.
- vf25: entry +0xdd -> true; c178 0x10b7f30 -> +0x3c0 = 0, false; +0x3c0 && time in state < 0.35 -> true (the component
  lookup 0xb245e90 there is unused). vf27: graph +0xa0 bit 0 && !(+0xa8 bit 0) -> false, else base vf27.
- vf28: TM vf+0x6d0(1) -> true; else JumpDodgeLand request (0x12e15a0) with type, Norm(+0x15c), +0x3a4..+0x3b3, the
  clip's HeroParkourTransitionEvent (as sprint mount), [this+0x48] vf+0x50(0xb2465b0, &req).
- vf33: !+0x36a && [cache+0xb8] vf+0x678. vf39 (once, +0x360 clear): LoadEntityConfig, +0x3a0 = actor value 0xf7b9026f.
- 04:15 driver outside the motion ported (jump_dodge.cpp, state_jump_dodge.h; DodgeJumpEntry now the full 0x100
  layout). vf22 sits with the motion (Speeds is air_motion.cpp's). vf63 = base no-op; vf23 const; vf70 true.
  vf27's AnimTime result is unused (oracle logs it for the port side). state_jump_dodge_oracle 1M x 12 fns, 60M
  checks, 0 mismatches; mutations 32/32 (data/scratch/lead/mut_jumpdodge.txt). Next: motion branch `jd` in
  air_motion.cpp (vf22, vf41 align + root message, vf52 speed (needs dir; exe passes the stick dir in rdx), vf56,
  vf57 target, vf59, vf60 lift, vf61), then vf28, processor, JumpDodgeLand.
- 05:00 JumpDodge motion ported: vf22, vf41 (align + root-motion message), vf52 (JumpDodgeSpeed), vf57
  (JumpDodgeFacing), vf59, vf60 (lift undo/add + cushion), vf61; air_motion.cpp `jd` branch (Speeds moved to
  state_air_motion.h, mover +0x2e0 named). vf61's final SetLen is inline sf (shared SetLen's v*s let GCC flip a
  NaN sign). Oracle 1M x 19 fns, 95M checks, 0 mismatches; mutations 48/49 (data/scratch/lead/mut_jdmotion.txt;
  survivor `0 <= m.dt` equivalent). state_air_motion 26 sessions 3,170,192 checks 0 mismatches (no session has
  JumpDodge frames: it is counted in kUnported, and nothing records its tail). Next: vf28, processor.
- 05:15 vf28 ported (JumpDodgeVf28, JumpDodgeLandRequest 0x6c: the quat copy covers the ctor's +0x60 1.0; event
  +0x154 via ParkourIdleClip). Oracle stubs the sprint-mount event chain; 1M x 20 fns, 100M checks, 0 mismatches;
  mutations 9/9 (mut_jd28.txt). Next: JumpDodge processor, then HeroStateJumpDodgeLand.
- 05:40 JumpDodge processor ported (JumpDodgeProc 0x4b8 from ClassInfo reg 0x14d050; OnEnter, OnExit, vf15, vf28
  time-to-land quadratic, vf30 rate clamp, vf38, vf39) + DirectionTagNorthSouth 0x119ef80. New
  state_jump_dodge_proc_oracle: 1M x 7, 14M checks, 0 mismatches; mutations 54/55 (mut_jdproc.txt; survivor
  fmax(|z|, 0) equivalent). OnEnter does not null-check [cache+0xa8]. Next: HeroStateJumpDodgeLand.
- 05:09 Dodge scope: JumpDodgeLand derives from HeroStateIdle (ground) = handover to GTA; SplineDodge needs a
  tracker target the host never sets (both recorded in PENDING 124, decode in dodge.md). HeroDodgeManager
  (0xb220470) is the blocker for hosting any dodge: its update 0x108dde0 calls 0x108cb90, 0x108b1f0, 0x108c620,
  0x108ceb0 (495 insns), 0x1088a70, 0x108a940, 0x1086b40 (attackers, perfect dodge, takedown) and only that chain
  writes +0x1d96, which TransitionJump reads. Not started; dodges stay unhosted.
- 05:20 HeroStateJumpDismount ported (port/state/jump_dismount.cpp): proc OnEnter 0x12dff40 / OnExit 0x12e0070,
  driver OnEnter 0x12e02e0 (macro object not null-checked) / OnExit 0x12e0360 / vf64 0x12e03e0, activation inline.
  state_jump_dismount_oracle 1M cases, 15M checks, 0 mismatches; mutations 25/28 (mut_jdis.txt; survivors: NaN-only
  `!(t < 0.01)` and `!(r < 0)` with r never NaN, and the add order which differs only between two NaN payloads).
- 05:40 HeroStateParkourPivotToDismountJump ported (port/state/pivot_dismount.cpp): proc OnEnter 0x12f63a0 (mover
  not null-checked) / OnExit 0x12f6520, driver OnEnter 0x12f6730 ([cache+0x108] not null-checked) /
  CheckTransitions 0x12f6830 (-> TM vf100 with force). The clip-rate formula shared with JumpDismount is
  GraphStateRate. state_pivot_dismount_oracle 1M, 20M checks, 0 mismatches; mutations 29/30 (mut_pivot*.txt).
- 05:45 Where the ledge drops come from (SSM_RequestState scan, data/scratch/lead/find_states.py): every
  JumpDismount request in the test set follows HeroStateSprintMount (its +0x320 TransitionJumpDownFromLedge) or
  HeroStateJumpLand; types 8 (5x) and 10 (1x) in swing_jump_chain, 8 in corners_turns and peter_swing_jump_chain,
  no type 9 (those 4 sessions only; the whole set has the pivot 11 times in 7 sessions, see 07:55).
- 05:55 Pivot motion step 0x12f6b30 ported (the driver's only batch, ClassInfo +0x00 0x12f69a0): oracle extended,
  1M cases, 25M checks, 0 mismatches; mutations 14/14 (mut_pivot_motion.txt). Lock calls renamed (the driver's
  "macros" are HeroAbilityLock vf10/vf11 on [cache+0x60]).
- 06:00 JumpDismount host in AirDriver (msm2host/dismount.h): enterDismount wraps JumpOnEnter and the hosted
  HeroStateJump OnEnter with the dismount OnEnters (locks 0x1f/0x1c on the host's HeroAbilityLock, graph variables,
  clip rate from layer 0's instance, TM +0x9c), CheckEnv vf38 12 / vf64, OnExit releases the locks on every way out
  of the state (and on reset). Needs the type 8/10 kinds in TSAIR012 (swing-host). air_host passes, clang + mingw build.
- 06:20 rt140 swing energy (sbs-20261002-053840). The host steps from its own state (`state_ = {o.pos, o.vel}`),
  so GTA's drift (~v*dt, the physics step after the draw) does not feed back. Rope to the web anchor (tse_game's
  ax/ay/az, data/scratch/lead/rt140_rope.py): Trevor 50.8 m at attach, reeled to 40.3 by row 200; Peter 47.7 to
  43.1. Line work T*dr over rows 141-180 is ~255 J/kg for Trevor and ~86 for Peter, against energy gains of +253
  and +69, so the gap is the reel-in from a farther anchor (sidebyside got the same at 06:36). The swing physics
  is exact per call on the test set (full driver state compared), so with the same world answers it is exact
  closed-loop too; the remedy is a spot whose anchor matches (sbs_spot --engine). A sphere fit to the swing path
  is no measure of the line: the arc is near planar and fits many spheres.
- 07:55 HostPivotDismount (msm2host/pivot_dismount.{h,cpp}): driver OnEnter, processor OnEnter (mover +0x154 / +0x77c
  flags on Ported's mover image, the request's clip on the hero graph at the rate GraphStateRate gives from the
  previous clip), CheckTransitions (vf47 0x11097d0 is `xor al, al`; vf224 is Swim 0x112ede0; vf223 0x112eb90 a
  STAND-IN false) and the motion step on the graph's layer 0 with the shared GraphFacing (graph_facing.h; wallcrawl's
  FacingW and launch's FacingQ are the same code). pivot_host reads the test set's 11 pivot requests (corners_turns 3,
  swing_hang 4, air_tricks, hitches, peter_zip_wings, zip_fan): all leave through jumpDown in 5-8 frames with the
  request's parameters and face its direction. With a looping clip before the request the rate is 0 and the clip
  never ends: the pivot follows SprintMount's clip at its end. The three pivot clips have no baked root track.

## 10-02 08:55 rt140 reel-in: attach point push and lift
- MSM2 swing A1 -> A2 at frame 142 (sidebyside 08:20) is SwingHand 0x132ea40 writing proc+0x1ac (handLocal), which
  Swing_UpdateMotion copies to driver attach A each frame; the line is clamped to the distance to A, so A2 pulls it in.
- SwingHand blends from pointA = data.localP toward pointB = data.localA. 0xf475b0 sets pivot = selected.p (no
  volume has anchorMode, gta-host 08:40), then pushes point along the face (<= 1 + 5 setting5b) and adds
  selected.lift. Peter rt140 OnEnter 4356: pointA (157.2, 126.46, -47.2), pointB (151.2, 122.0, -47.2): 6 m push,
  4.46 m lift. tse_game's A never moves, so its push and lift are 0 at that spot.

## 10-02 09:45 rt140 one-hand side clips (user FEEL 09:15)
- InitAnim 0x132b040 takes the side branch (one hand, web_swing_lh_side_intro 0x5b2a54e0, kick_lh_side 0xd76e4935)
  when tracker +0x700 is set. 0xf37100 writes +0x700 from the setup byte +0x368: low/high 0, fixed 1 (both in
  high_swings.tst and in Peter's rt140 trk_update dumps). The fixed setup applies when mover +0x448 (heightC) < 8.
- Peter 4350-4356: +0x440 (ground) 9.08 -> 5.50, +0x448 9999999, tracker +0x700 0, InitAnim 96d8236f / ea6ee521 /
  fd91b795. The host fed +0x440, so tse_game at sbs-20261002-083821's spot (ground 7.07) took the fixed setup.
- 5063821c: trackerFrame passes moverFull().heightC. tse_game: 96d8236f web_swing_intro_2lh, ea6ee521
  web_swing_2rh_a, release 6498e62f kick_2rh_a (Peter fd91b795 kick_2rh_b: the weighted pick, rng state).

## 10-02 10:30 answer_diff (user GUIDANCE 09:38), tracker update and InitAnim
- msm2host/answers.{h,cpp}: Ported logs the answers it gives the ported code (tracker update 0xf2f120 UpdateIn by
  value + tracker + mover image; InitAnim 0x132b040 InitAnimHero). tse_game --answers <file> opens the log and
  stamps the pad row (= script frame). tests/host/answer_diff <recording> <answers>: per answer, the first script
  frame it differs from the recorded call's inputs (tracker by script frame, InitAnim by call order); vectors as
  (|xz|, y) because tse_game's world is GTA's turned onto the MSM2 path. The recording side of the tracker inputs is
  tests/tracker/update_in.h, shared with tracker_update.
- rt140 (093906 start, dev/peter_fall_rt140, frames 93-419): mover +0x2d4 is 0 on every host frame (MSM2: the
  frame's actor displacement, 0.21 m up at 93), so every MoverVelocity is 0 (MSM2 6.8 m/s xz, 11.3 up); the
  tracker's dt and mover +0x44c are the previous frame's (moverDt_); tm740 (1, 0) vs (0.98, -0.17);
  tmNoSpeedMomentum 0 vs 1 at the swing entry 141; InitAnim trackerState 0 vs 3 is the seeded run's: 0xf348e0
  (batchFrame) sets fall mode 3 after 0.05 s on the ground (mover +0x6dc), and --enter-jump skips ground(). Same:
  config, setups, mover716, moverHeight, tm760, tm7d4, tracker700, chase, indoors, axis.

## 10-02 11:50 Ledge drop type 9 on swing-host's freerun run.pad

- tse_game (main 7c074f56 + debug prints) on data/scratch/swing-host/freerun/run.pad (start -8.139, -748.442,
  43.123, heading 160.1; 60 rows still, then RT + full stick): the ground free-run check (Run's TM vf102, run on
  the stick's first frame by the ground-state STAND-IN) reaches TransitionJumpDownFromLedge on RT's first frame.
  At RequestDismount: ActionPressed 0, Setting59 0, TM +0x802 0xe8, TM +0x7d0 0x20 (the host macro has no
  0x180000). The sprint slot 0x83646ce7 (index 25) is not blocked and nothing consumes it (no consume call in the
  run); down = now, hold 0, so ButtonHeld(0.2 s) is false and the type is 9. Air has no type-9 template, so it
  throws. swing-host found the same (board 11:25) and asked msm2-harness for a walk-off dev take; I asked for
  run.pad's own input too, to see whether MSM2 drops 9 there or mounts first.

## 10-02 12:55 peter_jump_zips: SwingJump -> Fall at 200 (host) vs 212 (MSM2)

- Both sides request clip 0x19541c34 at 164 and JumpVf27 0x12e9f30 waits for clip time 0.733. MSM2 plays it at
  rate 0.685 from 164 to 199, then 1.0 (anim_setrate from batch A 0x12df410, ret 0x12df7a8): HeroStateJump vf30
  0x12dd030 fits the clip to the apex while rising and to the landing on the way down. The host ran no vf30.
- Ported as JumpVf30 (state_jump_exit.h, oracle 0x12dd030 1M cases / 0). Hosted in AirDriver::jumpRate after the
  prediction, per processor class (vtables read from the TSAIR013 snapshots, image base per kind):
  Jump/SwingJump 0x5446ac8/0x5462b00 (vf22 0.5, vf24 JumpProcessorRate), Dismount 0x5455ca8 (vf22 1.0, vf24 0.1),
  OverLedge 0x5457660 (vf24 0.25), AirTrick2 0x5453038 (vf30 0x12c2760: rate 1), MeleeAir 0x5448fb0 (vf30 ret).
  ExitEnv's vf24 now uses the same per-class answer. vf27's graph bits come from the host graph (+0xa0 bit 0 set,
  +0xa8 bit 0 = layer-0 clip ended) instead of the snapshot.
- Offline run (run.py, main + this): host rates 0.6847 164-199, 1.0 from 200, clip time equal to MSM2's to 3
  decimals through 210 (0.714). Fall request now at 211, MSM2 212.
- The frame left: MSM2 reads layer time in vf27 before the frame's advance (211: vf27 0.714, then vf30 0.739;
  212: vf27 0.739 -> exit). Order in MSM2: CheckTransitions, layer advance, batch A. The host advances the graph
  in frameStart before every state (ported.cpp 513), so host checks read one frame ahead.
- air_host, airdive_host, airtrick_host, state_jump_exit_oracle pass.

## 10-02 13:20 rt140 GTA-only Jump->Fall at 109 (sbs-20261002-122358)

- GTA answers (data/gta/ctl/sbs_peter_fall_rt140_answers.bin, copied to data/scratch/lead/rt140) against the
  session's offline tse_game answers: mover image equal on every frame 93-115 (+0x6dc contact time, +0x154),
  tracker differs only in fallMode (+0x130: GTA 3 as MSM2, offline 0 from the seeded start) and +0x300 positions.
  The Fall requests (JumpEnter kind 7) are equal but for vy and trk97: both come from vf27 -> vf29.
- With mover, thresholds (cfg39 snapshot) and graph bits equal, vf27 can only exit earlier on a larger clip time.
  GTA csv anim_time (layer-0 phase): 0.1891 at 94 in 122358, 0.0211 in 113101, then the same step per frame.
- The lead pass (sbs_host 25990432, 11:38: runs to the traversal entry) now ends 7 frames into the jump with
  ledgeperch_leap_toair at phase 0.131 (lead csv 4113). Host::exit keeps the GraphSwingAnim (made once in
  Host::init), the main run's JumpOnEnter requests the same class, and Graph::Request clocks the new instance with
  sync from the layer's existing one (Clock(in, 0, existed)). In 113101 the lead pass ran to Fall, so the leap
  instance had been replaced.
- Proposed: reset the hero graph (and the swing-anim select rng) in Host::enter, as tse_game starts each run.

## 10-02 13:50 rt140 GTA after the graph reset; MSM2's frame order

- sbs-20261002-133809 (gta5b, main c0f70f4d: GraphSwingAnim::reset on Host::enter, CLEAR_PED_TASKS before the
  land clip): leap clip phase 0.021 at 94 (122358: 0.189), Jump->Fall 113 (MSM2 114), swing 141, release 305,
  hand-back 438 at the window end (no landing check). Sheet data/scratch/lead/rt140/sheet.jpg.
- dev/peter_jump_zips hooks per frame (210, 211): HeroStateJumpLocal_CheckTransitions (vf27, anim_ltime ret
  0x12e9fb1) -> ~95 anim_advance (every entity's graph) -> anim_ltime from vf41 0x12ebac6 and vf30 0x12dd0ad/0cb/
  4eb -> anim_setrate 0x12df7a8 -> one more anim_advance. So the hero's CheckTransitions reads the layer clock
  before the frame's advance and its motion after it. The host advances in GraphSwingAnim::frameStart before
  every state (ported.cpp step), so every host check reading clip time is one frame ahead: rt140 113 vs 114,
  peter_jump_zips 211 vs 212.

## 10-02 14:10-15:00 step-down kind 9 (TSAIR014), air facing spring

- 'air: no snapshot for jump type 9' (launch-port, sidebyside 133352): airtuning.scan only keeps KINDS; the 10:15
  set's swing_jump_chain enters type 9 at 6284 (vt 0x5455e50, data +0x91 = 9). Kind 9 appended to KINDS; its block
  (13 Motion frames, vf20/vf21/f3c540 1 distinct each) spliced after kind 0xa of TSAIR013 (data/scratch/lead/step9/
  splice9.py), so the other kinds and the tail are TSAIR013's bytes. launch-port's spot repro no longer reaches type 9
  on head (jump 93, fall 117, point_launch 180).
- Perch-leap 73 deg snap: MSM2 (dev/peter_fall_rt140 hero_update xform) turns 120.1 -> 179.7 over 93-124. The
  processor's message handler vf15 0x12dc5e0 calls vf41 (rates, Mover_SetF5c8 0x3514e50) then MoverStandard_Move
  (disp, facing, turn = message 0x7a248ff0). vf41: Jump family 0x12de4a0 (swing jump (-1.2, -33, 5pi/2), else
  (-1.18, -18, 10pi/3)); HeroStateFall 0x12d2510 (vf15 0x12d1840 ends in 0x12dc5e0): diving +0x4d6 scales
  (-0.35, -40, 1.2217) by max(x, 0.1), x = message 0x71e819a6 (1 without it); MeleeAir 0x1243c00 (-10, -50, 1440).
  Host: airMotion = rates + moverFacing (zipMotion's lines). tse_game rt140_perch per-frame turn +1.62, 2.62, 3.11,
  3.29, 3.44 ... 0.84 vs MSM2 1.6, 2.7, 3.1, 3.3, 3.4 ... 0.9 (data/scratch/lead/facing/new3).
- Item 6: CLEAR_PED_TASKS_IMMEDIATELY on grounded hand-backs (cc52a434), from gta-host's land2.

## 10-02 15:00-15:21 seeded swing on the fall clip; setting 0x59

- sbs-20261002-144240 rt140 (seeded) kept fall_land through the swing; its perched run, first in the session, ended
  by a grounded hand-back mid-intro on 0x96D8236F. proc_ (+0x1f8, SwingRequest's last request) survives entries while
  Host::enter resets the graph (b68f7f92), so the next swing's start 0x96D8236F was never requested. The snapshot's
  +0x1f8 is 0; offline tse_game (one entry) plays intro 141. swing-host ports vf10 0x1328370 (it stores +0x1f8 at
  0x132853a) on every entry.
- state_swing_start reads 0x59 from TS_setting: testset.1002-1507, 27 sessions, 61,233 checks, 0 mismatches.
- Deleted data/gta/tuning/high_swings.tsair13 (notice 14:33).

## 10-02 15:30-15:35 clip event table with two groups

- launch-port 15:16: HandPlant_ToPerch leaves the launch 13 frames early on the host; peter.tsag has no events for
  its clips 0xd0a85eda / 0x86c51f75. Only spiderman_traversal.animset exists for Peter's traversal (asset_list), so
  no set is missing from the stack. Both clips have 9 events; the reader started the table 4 bytes late.
- Event section 0x6962F7DE: the group hashes, then one -1 when there are groups, so the table starts at
  toff + 4 x groups + 4 (0 groups: toff). Over Peter's stack (data/scratch/lead/handplant/survey.py): 0 groups
  1,409 of 1,424 clips parse with either start, 1 group 1,025 of 1,050 both, 2 groups 0 of 40 old, 40 of 40 new.
  The 40 regain 37 AllowEarlyTransition, 21 0xafea2dde, 5 StopWebLine, 0xc2b52c3b and others.
- 0x86c51f75: AllowEarlyTransition 0x3bff28c9 at 4681 (Miles' 0x96aaf654 the same, 0.200 s in MSM2).
- peter.tsag 3,186 -> 3,257 events; the installed file equals main's output.

## 10-02 15:50-16:30 mover riding branches (truck hang)

- gta-host's truck drop hung in FacingTurn's abort (riding, +0x77c 0x200 clear). 0x35137d0: identity without a
  rider; else the yaw 0x3534300 of QuatMul(rider +0x70, +0x54), replaced by RiderTurn 0x35342e0 when +0x624 <= 1
  and the surface resolves (and its +0x21b is set, or +0x624 == 1).
- FacingTurn 0x3511d80: +0x680 = RotateVector(+0x680, q); the rows it turns from = 0xdec1d0(0x8a2460(a = QuatToMat(q),
  b = actor rows)), not set on the actor. 0x8a2460 is (rcx a, rdx out, r8 b).
- MovePose 0x3514690: rows = 0x8a2460(a = normalized pose rows, b = QuatToMat(q)), no orthonormalize; the facing and
  +0x438 still use the unrotated row 2. Its +0x69c test is `dt > 1e-4 ? ang/dt : 0` (NaN dt gives 0).
- mover_oracle: facing turns 150,272 (28,505 ridden), pose moves 99,786 (19,198 ridden), 1M cases, 0 mismatches.
  Mutants: facing (no whole turn, swapped product), pose (swapped product, yaw only, skipped) 10/10 each.
- truck2-20261002-161534 (gta-host): no hang, rides the flatbed, feelcheck passes.

## 2026-10-03 Codex resume: seeded entries and dodge recording coverage

- Preserved worktree state (clean) and reconciled cf184154 through merge.sh: main already contained it.
  Confirmed the command frame/hex sizes with sidebyside; no game used, no existing jobs presumed alive.
- WallRunStart holds recorded TransitionWallRun input fields and the remapped world hit. requestSeeded
  overrides only ImmediateWallRunAttachTest for the duration of that call; its pointer is cleared on return
  and exceptions. Crawl transitions are rejected because they request another state. Main command uses
  wallrun.spec's tm+0x700 overlay; 0x99c181c/0x99c1820 are the same 0.04/0.02 as normal host transitions.
- Extended wallrun_host with an entry without hunter history, ability-mask and wall-distance rejection,
  followed by live motion/probes to exit. Shared build/test results follow before any RESULT or READY.
- The repaired dodge take exposes the previously untested rate fall-phase tail call. Exact disassembly:
  0x12be7bf sets flags bit 2; 0x12be7f6 divides (fallEnd-animTime) by entry+0x48; 0x12be815 tail-jumps
  AnimGraph_SetRate. Three first fall phases are absent from ad_rate in the filtered take; vf25 and vf39
  have no mismatches. Sent the fix to the sole harness writer on the board.

### Shared checks and entry velocity (11:16)

- Wallrun seed 770a9dda merged as 3f4108aa. Headcheck built Linux/all targets and Windows plugin.
  Published wallrun_host: 118 checks, 0 mismatches; seed starts at frame 0 without hunter history,
  rejects 2 gates, runs 43 wall frames up to y=29.91, exits at 43 and releases its lock. Log
  data/scratch/lead/resume/wallrun-host.log. CTest fixture path lacked the untracked volumes venv;
  generated the fixtures with the existing main venv into lead scratch and ran the published binary.
- Sidebyside found seeded Swing OnEnter reading reset/stale mover history. The fix feeds exactly
  Seed::vel through moverVel for scripted Swing/WallRun OnEnter and the first state frame, clearing
  it at that frame's own mover job. It does not reconstruct velocity from rounded LS positions.
- Seeded Swing still needs the recording's predecessor graph pose before OnEnter's joint reads;
  fresh reset has no layer-0 pose. Coordination with anim-blend/sidebyside ongoing. No READY claimed.

### Recorded predecessor graph boundary (11:27)

- `swing_seed_graph CLASS TIME NV NT [VARHASH TYPE BITS]*NV [TAGHASH VALUE]*NT` arms the next entry.
  Integer words accept decimal or 0x prefixes; variable type 0 is integer and 1 float, with raw 32-bit
  values. `GraphStart` on `Seed::graph` shares the representation with standalone `--seed-graph`.
- Host retains the seed across padscript restart and consumes it after entry. Traversal applies the
  variables and tags after reset, then calls GraphSwingAnim::seedPredecessor before the state's OnEnter.
  Anim-blend owns that API: real graph Request/SetLayerTime and native InstancePose, with the predecessor
  in entity/queued/prior poses for the real crossfade. No made-up clip or pose. Sidebyside owns extraction.
- Build and recorded seeded replay remain pending until the dependent API/extractor commits are merged.

### AirDodge recording coverage (11:33)

- Extended state_air_dodge for vf27 (entry, mover +0x6dc, graph +0xa0/+0xa8, returned bool), vf33
  (recorded TimeInState/AnimTime and HTM vf207 0x112cac0 result), and vf56's displacement/driver at
  the recorded vf60 entry before gravity. dt is original rsp+0x40 (0x12bf7ee).
- Legacy spec versions are counted separately when the added dump labels or returned registers are
  absent. A current-spec unreadable dump or missing callee is still a failure. vf56 checks the entire
  0x3d8-byte driver at its gravity boundary, restoring only the relocated entry pointer before comparing.
- Syntax check passes. These three replay branches need msm2-harness's short dodge take with the
  requested added inputs and unfiltered ad_rate; no recorded or full-set PASS claimed for them yet.

### Consolidated native ground and landing (12:43)

- Shared beabcfae Linux/all targets and Windows plugin headcheck PASS. Ground's Idle/Run states use the
  real graph, RunDriver jump inputs and MoverWorld. Beam's Move/MovePose/Hold now receive that same mover
  environment and placed actor; posed Perch seating removed. Earlier shared3689284d ground_host/beam_host
  both passed (beam 123.4s; data/scratch/lead/ground/{integrated,beam}.log).
- HostGround now runs JumpLandIdle over Idle and JumpLand over Run, preserving the AirDriver LandRequest
  and transform after its real OnExit. Native layer-root motion, transition windows, ability locks and
  landing macro40 run until the state's actual exit. Running landing retains derived clip/stop-rate
  virtuals; expanded state_run_proc_oracle on6a6cceda passes200k cases/2.2M checks/0, including random
  overridden vf21/vf25 plus direct stop-rate return/output/state (ground/run-proc-derived.log).
- Published ground_host/run_host on beabcfae PASS. Soft/hard JumpLandIdle: Idle58; soft/hard JumpLand:
  Run16 then Idle63; all180frames upright and locks released. Full Traversal: Run30, Jump72,
  JumpLandIdle94, Idle154. Evidence build's Testing/Temporary/LastTest.log and
  data/scratch/lead/ground/traversal-landing.log. RollLand and charged Idle hosting remain open.
- TSRN0002 records the actual FlavorAnim.LandData fall/speed thresholds; shared run.tsrn was published
  after harness cleared old verifier readers. Every prior locomotion payload byte stayed identical.
- Fresh dev/ground-boundaries state_idle_driver:368147 checks/0 across5 VF families, resolving the derived
  capture gaps in the older ground take. Fresh dev/dodge-rate state_air_dodge:1896 checks/0, including
  vf27/vf33 and vf56 driver/displacement at vf60 entry. Legacy sets still have missing inputs; no full-set
  verification or Feel acceptance claimed. Logs ground/idle-replay.log and dodge/rate.log.
- Seeded wall-run search exposed the stale crawl FacingWorld::RootToEnd throw. That callback now uses
  Layer0RootToEnd, the existing native root interpreter plus ported0x28ccbe0 rigid product also used by
  Beam/Launch. Shared crawl regression and the exact failed search point are next.
- GTA launcher provenance issue found by harness means newer mislabeled worktree sessions do not prove
  these changes in GTA. Harness now validates the actual loaded DLL; no new GTA evidence claimed here.

### Charged Idle and crawl hosting (13:04)

- Shared01bbd62b ground_host PASS (0.46s). The full native Ground/tracker scenario enters IdleChargeJump42,
  plays38 crouch-loop frames, launches180 on release, reaches50.00m, lands JumpLandIdle291 and settles Idle308.
  The actor stays upright without GTA hand-back. The native intro is3.333333s at rate1; the scenario holds140frames
  to cover its real loop transition. No playback rate change. Evidence data/scratch/lead/ground/charge-full.log
  and the published build's Testing/Temporary/LastTest.log. RollLand hosting and full-set/Feel acceptance remain.
- Crawl FacingWorld::RootToEnd shared8a01ed3b: wallcrawl_host48/0 and facing_oracle1M root-to-end/0 PASS.
  Exact formerly aborting wall-run search point(-347.5,-45.5,89.91,358.1) now completes0–289, including
  WallRun218, Jump220, WallRun228, Fall233, WallCrawl261, Jump283. Path still fails9.92m mean/24.01m max;
  camera5.02/5.21m at first attach. Harness has the handoff; no READY or render result.

### Per-hero tricks and exact Zip inputs (13:49)

- Shared4848d8d5 airtrick_host on pinned1003-0354:32 sessions,15577 checks/0, Peter479/0.
  LoadHeroTrickConfig reads each installed hero_trickconfig through the existing asset Config reader;
  selected GraphSwingAnim passes its config to HostAirTrick. NameCRC includes the native empty-string0
  boundary. The old Miles-only tuning caused71 Peter clip mismatches. Linux/Windows headcheck PASS.
  Evidence data/scratch/lead/tricks/all32.log. The row remains ported pending user Feel acceptance.
- Shared e00fd03e swingkick_host pinned32:17079/0; dev/swingkick-3/4:73763/0. Native RequestFacing
  replaces the phase0 forward-only stand-in. Peter air_tricks368/0 includes18/18 bit-exact motion floats.
  Existing combat/native pose/root gaps stay open; no wider full-state or Feel claim.
  Evidence data/scratch/lead/kick/{peter,all32,dev}.log; Linux/Windows headcheck PASS.
- Shared d9dc453d zip_host on dev/zip-graph-inputs and dev/initanim-graph-inputs:4 exact pre-entry
  graph snapshots,0 legacy entries; query70608,start7280,zip1679,target19998 checks/0. Replay uses each
  session's hero and restores only external graph writes/exact PRE inputs, excluding writes made inside
  the hosted processor entry. Legacy DirectionPitch writes were incomplete: applying the last observed
  setter alone leaves launch4858 at .166407 vs recorded .165652. Its missing snapshot remains a failure.
  Evidence data/scratch/lead/zip/entry-replay.log. Short prefixes prove these entries, not the whole route.
- RollLand inherited state overrides omit shared AnimMotionLocal phases12c5ba0/12c62d0. Located both
  ClassInfo batches12fc8c0/12fc930 and ported their root-to-message math plus timed update boundary.
  Shared6f334565 small oracle initially4000 checks/99 mismatches; unordered drop-edge comparison and
  root Y operand order corrected, new shared run pending. RollLand is still not hosted.


### 2026-10-03 14:18 — native RollLand hosting

Shared38e063a9 AnimMotion frame oracle:200,000 cases/800,000 checks/0,
600,000 field writes,75,144 rescaled clip clocks,46,239 timed updates. Tests include
random/special floats and missing actor transforms; native294fa0 initializes the
fallback identity. The earlier small-run failures remain recorded above; subsequent
fixes preserve exact unordered comparisons/NaN operand order.

RollLand hosting uses the inherited driver/processor and the new native phases,
real graph events/root motion, mover messages, camera mode1/blend2, Idle/Run/jump/fall
requests and RollLand state classification. The duplicated Layer0FrameRoot helper
now calls the existing SwingAnim::frameRoot so its translation uses the step's
starting root frame. Loop-wrap behavior remains explicitly incomplete in that API.

Shared9aa7af67 Linux/Windows headcheck PASS; ground_host + wallcrawl_host PASS.
Fastfall_Land_Roll41553f1f, native prior-fall tags kSpeed and kFallModeFastFall:
Peter Idle39/Miles Idle34 after1.54m; both Run44 after8.01m, then Idle63.
All four roll scenarios stay upright/on the floor180 frames, clear macro400 and
request camera1/2 exactly once. Existing soft/hard standing/running landing,
full Traversal jump and50m charged-jump scenarios pass. wallcrawl_host48/0.
Evidence: data/build-head/9aa7af676eb159c7eb9f2387da11fc1b52d7107b/build/Testing/Temporary/LastTest.log.

The fallback roll hash629b87a0 is absent from every installed traversal/base animset;
no runtime class substitution was added. Initial test class5cd5161f Roll_ToHandspring
has a genuine launch arc (+.423m Y/+.677m Z on frame1 in both installed tracks),
so it cannot test a grounded roll. The native grounded class is tested separately.
AllowRunTransitionEvent1f2f2bea is missing from graph_data.py's export filter;
handoff to anim-blend posted14:17. Native Handspring launch/unused default path,
full recorded RollLand replay and user Feel acceptance remain open.

### 2026-10-03 14:39 — JumpDodgeLand Idle-derived callbacks

Seven native callbacks12e11e0/12e13a0/12e14a0/12e1670/12e1750/12e17f0/12e1870
are now ported in state_jump_dodge_land.{h,cpp}. Base Idle remains its own port.
Processor handles explicit/default clip choice, macro40, mover limits, optional target
focus/start/end and target component flags. Driver handles request direction/alignment,
entry-config hold, aiming, transition mask and graph root-to-mover messages.

Shared626139d6 Linux/Windows headcheck PASS. state_jump_dodge_land_oracle200k cases x7,
11,200,000 checks/0; targetStart66,613, entry queries266,454, motion fields400,000,
transition masks100,164. The first shared run found20 exact-facing failures: the native
identity gate uses abs(quat.w)>1.0001, including negative w. Restoring that comparison
resolved all failures without tolerance or NaN masking. State images, optional component
writes and ordered external calls compare byte-for-byte. Evidence:
data/build-head/626139d644c821d1606be6d005fea5e069a8b6dc/build/Testing/Temporary/LastTest.log.

AllowRun event export handoff is closed by anim-blend01ee194c: Peter9/Miles8 added events,
every prior graph payload unchanged. Sharedcd097965 ground_host PASS with those caches.
Dodge landing is ported, not yet hosted; native constructor/window setup and request
integration are the next dependency. No recording replay or Feel acceptance claimed.

### 2026-10-03 15:12 — dodge landing frame and ground edge dependencies

Shared1a1453df Linux/Windows PASS; state_jump_dodge_land_oracle expanded to200k
cases x13 paths/20,800,000 checks/0. Native window1456350, loader12e1e80, phaseA12e1f00
and gated clock-scaled batches12e1c90/12e1dc0 retain all object writes/call order.
450222 phaseA,49902 phaseB,325099 window fills and151419 length fallbacks.
Recovery time uses layer length for a negative or unordered actor value; alignOn
is cleared after IdlePhaseA, and the loader does not set f1cc.

Sharedceba3a96 state_ground_motion_oracle200k cases/600k checks/0: exact1458ce0
actor/component lookup order, default distances/heights, synced-animation height
queries, ground/contact correction and DropoffHunter edge test.37399 height
ownership calls,18649 height queries and30643 edge queries. f0cb30 only requests
the next probe direction (+438/+444), now named RequestDirection. Both shared
CTests and Linux/Windows headchecks passed; no hosting or Feel claim.

DodgeLand host dependencies: current cache omits native e055d1ac/821d6807 land
classes (anim-blend active animset work). IdleDriver1363450 directly indexes gait
tags with request stance=-1; existing tuning omits the preceding table word.
Future natural capture handoff posted; do not replace stance or clip. Native Idle
ability lock vf11 Release(1,3) was a host noop; adapter and selective-release
regression queued6b19cdf4. WaitForDodgeRecovery is now named at entry+19.

### 2026-10-03 15:57 — native gait prefix and scripted Swing entry

Shared4da690f9 ground_host PASS (0.33s), including native constructor stance-1
landing scenarios for Peter and Miles. RunTuning::gaitHash preserves the native
preceding word0 instead of converting the signed index to an invalid vector index.
Live dev/ground-boundaries idle_denter frames6054/7046/8258 (AimModeIdleLocal)
request stance-1 and all return driver+174=0. Captured enum address matches static
9e9c6c0; all574 hashes match the executable's table and prefix9e9c6bc=0.
Native Idle ability Release(1,3) is also hosted on148434a4: selective-lock regression,
ground_host and both native landing/ground-motion oracles pass. DodgeLand still
needs active combat clips/configuration and request integration.

Shared917f6d77 wires existing native Swing camera follower roll and target up
blender callbacks. Same fresh native142-200 candidate remains byte-identical in
all200 output rows; those callbacks do not explain its path/camera failure.
Shared48441a2a defers scripted Swing OnEnter until the first row clock/input are
ready. GDB native/host first physics both age0, stick_ref-0.453464; last_dt now
0.016635 vs native0.016635317 (padscript precision). ground_host/wallcrawl_host
2/2 PASS and Linux/Windows builds PASS. Same91.2 candidate camera first failure
moves149->153; path max1.9208m vs prior1.9218m remains FAIL. No tolerance change.

Raw native/host velocity differs0.02-0.04m/s over the first16 frames; floor lift
causes the position error. Native first floor maps(-544.594,47.380,-42.372),
reset host has no previous probe result. Next host floor is11m farther/2.218m
lower. Native attach142 starts above a sloping stepped roof, so arbitrary flat
GTA roofs do not reproduce its geometry. Harness owns bounded native row364
reader/check; request+30vars+19tags valid, but predecessor9675a569 is absent
from the current cache. Anim-blend owns the active-animset dependency. No READY.
Evidence data/scratch/lead/swing/{entry-order.log,entry-order-snapshots,
 native142-157.json}, data/scratch/sidebyside/resume/native-second-candidates.log.

### 2026-10-03 16:27 — installed dodge config and seeded Swing velocity

Shared46f53230 Linux/Windows PASS. Native defaults1f1ee30/1f1ec80/1f1e1d0,
nested motion1939290/1939810/19392e0, entry offsets10862e0 and name CRC307b620
match2,200,000 executable-oracle checks/0. Dirty object bytes, unchanged padding
and ordered allocator/string calls are compared. Installed HeroDodgeConfig reader
loads all8 Jump/3 Air entries; dev/dodge-rate captures414 FromAir entries and3726
reflected-field checks/0. Strafe/away/Jump config coverage remains open; next natural
capture handoff107db10 returns the entire native entry arrays. Shared ground_host
and state_jump_dodge_land_oracle2/2 PASS. Numeric/name reader lives in port/assets
and port/state; native manager and dodge request hosting are still open.
Evidence data/scratch/lead/ground/dodge-config-{oracle,replay,host}.log.

Shared3166ec40 routes the Swing motion's native mover-velocity query through the
existing world boundary. Its default remains the exact350f0e0 body; standalone
uses the recorded first-frame seed velocity for both collider and entry blend.
OnEnter already matched native within5e-6 and Physics within0.02m/s, but entry
blend was reading reset actorDelta0 and zeroing horizontal displacement. No tuning
or geometry change. Same seeded row668/heading91.2 offline run: path mean3.906
->0.123m/max5.254->0.349m; bounded position0.5m/height0.3m/camera-distance0.5m
all pass. Full Feel/diff/render acceptance remains harness-owned and pending.
Fresh dev/swing-binding-inputs swing_motion194656/0; ground_host/wallcrawl_host
2/2 PASS, Linux/Windows PASS. Evidence data/scratch/lead/swing/{third-velocity.log,
third-velocity-snapshots,third-velocity/91.2,velocity-motion-replay.log}.

### 2026-10-03 16:51 — actual standalone character diagnostics

Sharede469410a Linux/Windows PASS. Game exposes read-only native graph snapshots,
current/prior Pose and actual current/prior actor placement in MSM2 axes, feet
origin, row vectors. Traverse contact +6dc now updates the former stale grounded
flag. Motion/camera output otherwise unchanged. Clip-playing reads ClipPlayer's
live adapter request after update; pose_source remains gta_clip_adapter until
native Renderer integration. Native graph and pose readiness are separate fields.
Voice/ragdoll answer cells stay blank with availability0; no fabricated pass.
Rendered bones retain position columns and add actual GTA world3x4 matrices.
Native pose CSV includes current/prior local QST, masks, hashes and entity4x4;
graph CSV logs exact typed variable bits and tags, sorted. Full schema is in
 docs/engine/ARCHITECTURE.md4.4. Game::characterFrame is also Renderer's pose feed.

Same scripted Swing668/91.2 offline check:726 frames,58 native traversal frames,
clip-playing58/58,234 joints/27,144 current+prior pose rows,4526 variable/tag rows.
Every pose/root float finite, unit root quaternion, prior actor equals last actor,
actor translation agrees with feet, unknown status cells blank. Every previous
motion/camera/graph-class column agrees byte-for-byte (grounded corrected).
Shared ground_host/wallcrawl_host2/2 PASS. No render or Feel/READY claim.
Evidence data/scratch/lead/game-logger/{check.log,host.log,run/invocation.json}.


### 2026-10-03 17:43 — dodge manager, Dive coverage and native hero selection

Shared7b26a0c8 ports native DodgeType selector1087060, all eight entry kinds and
ordered state/tracker/mode queries. Extended dodge_config_oracle2,600,000 checks/0;
Linux/Windows PASS. Native NaN/contact/stick behavior retained. State classes are
JumpBase and DodgeToWall; no invented fall-type shortcut. Live entry/config coverage
is still the previously captured FromAir414/3726; other entry captures remain open.

Sharedc387a35a ports DodgeManager Start1088d40, Continue1089220, hint1087220 and
active-target dispatch1085810. Oracle200k dirty cases/1.4M comparisons/0 checks
whole1da0 bytes and ordered callback snapshots, including optional queries and
mode writes made by DirectionNotify. Start180191/Continue99763,direction90401,
target152929,cooldown22493. Native reaction/damage/CooldownComponent boundaries
are explicit; manager configuration reader and gameplay request hosting remain open.
Naming correctionc8250f97 merged75ecef4d: masked component is HeroWAMUser+ec,
not damage flags. Evidence scratch/lead/ground/dodge-manager-oracle.log and start.txt.

Sharededc373d5 Dive replay selects only aliases whose spec caller range covers the
native query. Fresh dev/swing-contexts396 comparisons/0 incl9Pressed; pinned
1003-0354 all32 sessions122489 comparisons/0 incl10353Pressed. Restricted legacy
in_held is not counted as Dive coverage. Held/HoldTime remain explicitly absent;
msm2-harness added both hooks to union2766 for the next natural take. Linux/Windows
PASS. Evidence scratch/lead/game-logger/dive-{replay,full-replay}.log. No Feel claim.

Shared593a592d adds GameSetup/--hero peter|miles and uses saved/confirmed SuitMenu
hero for the native graph/rig, preserving player placement/velocity across a switch.
Peter180-frame native Idle/Run run:playing180,234 joints,6.196676m,ground contact
passes. Miles native graph/rig loads, then Game's current GTA clip adapter aborts
on absent miles_clips.tsv; actual single-run returnSIGABRT is recorded. Adapter
replacement belongs with the real native Renderer integration; no stand-in fallback.
Linux/Windows builds PASS. Evidence scratch/lead/game-hero/{check.log,miles-check.log,
peter/invocation.json,miles/invocation.json}. No rendering or Miles gameplay pass.

Harness full exact row668/91.2 on edc373d5 confirms position/height/rope/graph/camera
spacing within tolerances, but velocity first695(23/56 over),energy711(14/56),camera
pitch689(31/57) FAIL. Pose57/57 ready/playing,234 joints,priorPose/actor exact,
root-step max11.08deg. Historical4.1-degree facing limit is from old testset1507;
fresh MSM2 itself has9.64->6.11deg during wall-run-to-swing668-678,host10.04->8.23.
Do not present the stale bound as a fresh native failure. Extending same-candidate
physics/camera trace to the full58 frames; no tuning/heading/tolerance changes.
Evidence scratch/sidebyside/resume/{native-third-full/91.2,native-third-full-diff.log,
native-third-fresh-facing.csv}. Diagnostics only; no READY.

### 2026-10-03 18:52 — seeded Swing context and native camera entry order

The frozen edc373d5 inputs reproduce all726 frame rows exactly under GDB.
Native prior tracker667/trk_update post1036 carries momentum1.333631,
TruePivot0.90/0.66/0.66 and exertion9.02568; reset host0/0.95/0.75/0.75/0.
This explains initial cap37.417 vs35.922. Shared7553e4b4 adds explicit
--seed-swing-tracker HEX / swing_seed_swing_tracker HEX (1920B), consumed
once after the initial tracker update/before SwingOnEnter. Only documented
numeric ranges are copied; pointers/targets/clock history stay host-owned.
The CLI exactly matches the scratch context experiment all726 common rows.
Energy is within tolerance; velocity/pitch remain failures. Harness selects
actual paired/readable prior-owner snapshots, no new recording requested.

Shared7fd7536e first preserves scripted camera state edge. Shared2b2a5a01
replaces that late entry with the real SwingOnEnter callback: native132fe71
calls105ea30 before physics and processor OnEnter. The host callback was
empty and cameraFrame ran it after movement. Shared cameraHero supplies
pre-motion actor/velocity/current Swing macro at the actual callback; the
late duplicate is removed. GDB order enter/initvel/SwingCam0/Physics0/
SwingCam1 agrees with native668. Linux/all-targets+Windows PASS and
shared ground_host/wallcrawl_host2/2 PASS(0.75s).

Same frozen668/heading91.2 full58-row numeric diff: state/class/clip/four
variables/position/height/rope/camera-spacing/yaw within, energy57/57
within; velocity first69517/57 over, camera pitch first69029/58 over.
Native SwingCam internal pitch differs only0.02deg at689; controller/
mover initial history still differs (base blend, Z override, elapsed time).
No context guesses, geometry search or tolerance changes. Old57-row
counts are labeled separately. Diagnostic only, no render/Feel/READY.
Evidence data/scratch/lead/swing/{third-full-trace,third-tracker-seed,
third-camera-entry,third-camera-order}/{invocation,host,analysis,diff}.logs
and manifests. Runtime seed interface docs/engine/ARCHITECTURE.md4.5.

### 2026-10-03 19:24 — native standalone character feed and manager config

Shareda28fecd80 exposes the native graph Rig and adds the eight numeric manager
configuration fields consumed by Start/Continue, with native defaults from the
1f1e2f0 prefix through the real PersistTimes1f1ef30 virtual. Expanded original
config oracle4,400,000/0, manager oracle1,400,000/0; installed Air entry replay
414/3726/0 unchanged. Linux/Windows PASS. No manager live configuration capture
or gameplay hosting claim. Evidence scratch/lead/ground/dodge-manager-config-*.log.

Shared4830bea44 replaces Game's GTA ClipSet/Sink/AnimDriver/PedModel with native
Renderer input: source Rig, current/prior entity poses and MSM2 actor placement,
selected installed SuitLook and actual simulation dt. The obsolete clip_sink.h
and GTA bones.csv output are removed; native_pose.csv remains the entity log.
Suit menu saved/confirmed hero, suit and material variant feed Game. Renderer
owns the source Rig/bindings/assets across hero changes. main renders before
logging same-frame native_character_draws; headless/unrendered frames count0 and
source unrendered. Source msm2_native_pose requires actual native draws>0.

Published no-clips.tsc cache check: Peter/Miles180 Idle/Run frames each,playing178,
234/240 joints,6.196676/6.024861m,ground contact/source0 gates PASS. Linux/Windows
PASS; ground_host/wallcrawl_host2/2 PASS. Actual native render/Feel still pending,
including renderer's null-material binding source correction. No READY.
Evidence scratch/lead/game-native/{check.log,regressions.log,peter,miles}.

The frozen726-frame Swing check matches every motion/camera/current+prior native
pose/graph output byte-for-byte; only adapter diagnostics change. It exposed new
Current at weight0 while its predecessor still supplies the pose. Sharedf0316075b
fixes playback selection to the newest positive-weight Layer0 instance without
baked lookup, recording actual class/handle/weight separately from requested
Current fields. Fresh numeric reader verification belongs to harness; existing
velocity695/pitch690 failures remain. No camera history or physics approximation.


### 2026-10-03 19:40 — actual native Game render exposes held Run

Shared f0316075b actual Peter/Miles180-row Idle/Run/stop scripts,6 PNGs each;
cache excludes clips.tsc. Native draws10/13 on rows30/60/90/120/150,same-frame
source gates and actual positive-weight played handles pass. Correct playing is
179 per hero (requested Current can be weight0 while predecessor renders).
Viewed12-frame scratch/lead/game-native/render/sheet.jpg: characters translate
with arms held out and no running leg cycle,then Idle; first VM frame empty.
VisualFAIL,no Feel/READY. Full native pose/graph/CSV and exact binary/input hashes
in scratch/lead/game-native/render/{peter,miles}/invocation.json.

Run makes Move at30,Walk_ToJog76742f5b at32; handle3 stays through122,
non-loop phase1,time0.033333335 after34. No repeated graph reset. Native
32580f0 probes then checks28d7b40; HostRun currently returns class presence and
ClipReady=true. GraphRunning=true also lacks the real grapha0/a8 masks.
Anim-blend found missing kAwareness tag5398d53b required by the installed
Walk_ToJog group; native OmniAwareness vf7 initializes it. Lead owns Run adapter
repair; anim-blend owns exact probe API and actor component initialization.
Do not add a tag only to force this group or label numeric playing as visual PASS.

Shared e87ff3a94 --frames-from ROW defaults0; with --frames-every1 image names
retain actual rows,all physics/CSV remain full script. Harness actual Swing668
render completes58 images/nativeDraw10/playing58,prior pose exact; velocity695
17/57 and pitch69029/58 still FAIL. Viewed harness sheet exposes dropped camera
roll: Game.view sends eye/target only,renderer uses world up. Lead Game/log
native up-axis feed and renderer-owner basis fix now claimed. No repeat/READY.


2026-10-03 20:20 — native camera basis and Run readiness

Camera feed4960b6e9b keeps actual Output.camera row1 through MSM2→GTA axes into Camera.up; CSV appends ux/uy/uz. Shared Linux/Windows PASS. Frozen726-row Swing check preserves98 old common columns exactly; all up axes finite/unit (scratch/lead/game-native/camera-up/check.log). Renderer owner independently checked12 rolled native frames. Harness later confirmed sampled native Follow/effects roll is zero; the visual-roll suspicion was withdrawn, while measured pitch failures remain.

Run adapter7d4e578c1 now probes actual native clip readiness and reads layer presence/ended instead of unconditional true. Native graph query oracle is anim-blend-owned (3,022,049/0). Shared build PASS; ground_host PASS, run_host reverse-facing FAIL (forward/sprint/turn/stop still meet assertions). Peter/Miles180-row Game script now retains advancing Move instead of unresolved Walk_ToJog. Actual6 PNGs each,draw10/13 on rows30/60/90/120/150,played179 rows and source gates pass. Viewed12-frame scratch/lead/ground/graph-ready/render/sheet.jpg: arms/legs change through Run then Idle; first VM frame empty. Diagnostic only,no reference/READY. Native Hero::Attitude initialization/phase is next prerequisite (anim-blend owns port/oracle, lead hosting); don't insert a passive tag as a substitute.

Frozen Swing numerical isolation (scratch/lead/swing/physics-frame/check.cpp): original EXE run on58 recorded Physics calls transformed to the fixed LS frame matches the port26,042 checks/0, including driver words, displacement, and query sequence. First transformed original velocity differs0.0194506m/s from rotating the original-frame result; host with exact native Physics dt differs0.0194616. Thus the first-step drift largely reproduces in native float arithmetic under translation/rotation; this does not establish the whole-run695 velocity failure's cause or justify changing tolerances. Exact-dt scratch injection alone leaves first-step error and changes final drift0.706→0.568; no runtime dt or physics change made.


2026-10-03 20:46 — native hero Attitude lifecycle restores locomotion transitions

Shared91e7fac75 Linux/Windows PASS. HeroEnvironmentManager1094d38 creates Hero::Attitude dynamically; native Init/phaseA/phaseB and graph-tag helper come from anim-blend's oracle-checked port. HostAttitude retains component state over traversal changes, reads installed UniqueHeroConfig550 profile (native default0 if absent), and passes current TM/control inputs. Native phase-B graph write is performed at initial setup and each phaseB; no unconditional tag assignment. Combat/goto/Vehicle components are explicitly absent in current host and must be supplied by future integration.

run_host/ground_host/wallcrawl_host3/3PASS; explicit Miles run_hostPASS including reverse-facing and deterministic matrices. No assertions changed. Actual Peter/Miles180-row scripts each playing179,234/240 joints,6.244393/6.024948m. Walk_ToJog76742f5b now advances through0.466667s at60 then Move by90, instead of a missing one-frame group or fallback-only Move. Draw10/13 on30/60/90/120/150; source/positive played handle+weight gatesPASS. Viewed12-frame scratch/lead/ground/attitude/render/sheet.jpg: both run with changing arms/legs then settle Idle; row0 remains empty during graph initialization. Diagnostic only; no matching MSM2 side/no READY. Logs host.log,miles-host.log,render/check.log and per-hero invocation.json pin executable and inputs.


2026-10-03 20:55 — recorded Swing camera history isolates seeded pitch failure

Frozen row668/heading91.2 diagnostic only: restoring native first SwingCam0xf74650 pre-call local spring/offset/duration history removes29/58 pitch failures but leaves one distance failure. Including recorded override flags0x12 (host0) restores the native delayed Z spring: all58 camera distance/yaw/pitch within existing bounds. Velocity69517/57 still fails; no tolerance/geometry/dt change. Evidence scratch/lead/swing/camera-history{-flags}/{diff.log,analysis.log}. This is entry history, not a change to the ported camera math or proof of the whole playable loop.

Shared7dbbd66a6 Linux/Windows PASS implements standalone --seed-swing-camera HEX (776-byte first pre-update image), requires --enter-swing. Ported owns a copy and consumes it once immediately before CameraEnter105ea30 calls the first controller update. Restores328 bytes: cc/14,108/4,124/38,1d0/50,230/14,250/5,258/16,270/18,2a0/61 (hex offsets/sizes). Host pointers/handles, absolute sub_time, actor/camera/world direction/aim data and padding remain untouched. There is no Phase1 plugin command change. Parser rejects duplicate/wrong length/malformed bytes/no Swing entry.

Actual production seed on frozen726-row script matches the scratch history+flags experiment in all10 checked motion/camera/FOV columns. First-update328 restored bytes equal native input;308 checked world/clock/nonrestored bytes match the unseeded host. Camera gates all58 within; velocity remains17/57. ground_host/wallcrawl_host2/2PASS. Logs scratch/lead/swing/camera-history-port/{whitelist-check.json,diff.log,host-tests.log}, snapshots and invocation preserve evidence. No images were produced; no render/Feel/READY claim.

Final5293f7c5d shared Linux/Windows PASS; four CLI guard cases reject wrong length, nonhex, duplicate and absent Swing entry (parser-check.log). Combining the camera seed with exact recorded Physics dt in scratch still fails velocity16/57 (first696), all camera gates remain within. Thus clock precision alone is not the remaining cause; runtime dt is unchanged. scratch/lead/swing/camera-history-dt/diff.log.

2026-10-03 21:40 — Follower entry history and city collision divergence

Frozen668/91.2 entry camera matrix, stick magnitude and stick angle match the native recording. The next frame loses camera yaw motion: native FollowModifierFollower tf.vel_yaw is0.247898743rad/s, host0. Once restoring its two angular speeds reduces camera/stick yaw error before native avoidance begins from3.10deg to0.14deg. Recorded collider distances differ from the LS clear40m probes from669; native LookAhead begins a lateral nudge at686, reaching1.54m/s. No wall-scale difference was observed. Native ahead sweeps hit a Manhattan building; the runtime continues using LS geometry.

Controlled GDB experiments: native collider distances alone leave velocity19/57 failures starting707; native world-stick alone leaves23/57; both pass all58 numeric gates. Replacing the per-frame stick injection with only two angular speeds restored once also passes all58 gates when paired with native distances. This establishes the two input differences; these counterfactual world answers are not runtime fixes or acceptance evidence. Corrected an initial scratch offset error (ahead array is140+9c=1dc, not23c); earlier collider/both outputs were invalid and replaced. No production collider layout/math changed.

Shared2b0b5b1bf Linux/Windows PASS adds standalone --seed-follow-turn YAW PITCH (radians/s), requiring --seed-swing-camera. The native Follower's +11c/+120 are restored once before CameraEnter, preserving other fields and all clock/reference/world state. Actual production command exactly reproduces scratch motion/camera:726 rows,105 common columns,0 differences;8 restored bytes equal native and1288 other Follower bytes preserved. Without the new option all726 rows/105 columns remain identical to the previous production camera-seed run. ground_host/wallcrawl_host2/2PASS; five malformed/missing/duplicate/nonfinite/dependency CLI guardsPASS. Logs scratch/lead/swing/follower-history-port/{headcheck,host-tests,parser-check,diff}.log and seed-check/default-check.json; provenance identifies the native source bytes and executable.

Production still fails position3/58 and velocity27/57, first694, because its probes use LS geometry. Controlled native-distance injection with the production turn seed reproduces its scratch counterpart across726 rows/105 columns exactly and passes all58 numeric gates (follower-collider-port/diff.log). No new images, renderer result, tolerance change, geometry search or READY claim. Harness owns the rate reader and any documented world-query split; retain the full frozen diagnostic.

2026-10-03 22:10 — native landing contact gate

Actual unseeded Game on unchanged peter_ground.pad, Peter and Miles2031 frames each,
exposed a standing jump landing1580 predecessor bug: the former height<0.3 proxy entered
JumpLandIdle1578 while mover contactTime was-0.7166666, then alternated Fall/JumpLandIdle
until actual floor contact1656. This was integration behavior, not accepted traversal.

Ported complete JumpLocal vf26 0x12e9dc0 in state/jump_exit.cpp: layer0 clip phase/duration,
driver clip threshold, vertical/surface-normal sign change, processor474 landing-animation
flag, held clip/type/gravity gates, and final actual mover6dc contact. Preserves native
unordered float edges and does not change the contact/height thresholds. CheckEnv::Vf26
now calls that port using actual clip, processor and full mover storage; remaining kick
grounded() proxy stays separate. Host-integration ACKed air.cpp ownership22:00.

Shared68db5bda9 Linux/WindowsPASS; original200k vf26 cases/1.2M checks0, including47391
landed outcomes,95794 negative contacts and unchanged driver/processor/mover/entity/query
order. Expanded existing state_jump_exit_oracle totals4,000,001/0. Source disassembly and
logs scratch/lead/ground/jump-contact/{native.txt,oracle.log}; actual same unseeded script
now2030playing/finite for both heroes,25 state changes instead of107,one standing landing
1580 with no subsequent Fall until movement resumes1692,no negative-contact landing rows.
Running jump lands1829 and returns through Run1852→Idle1853. No entry seed/history override.

Sharedca41aa749 includes stable-after-landing regression assertions; Linux/WindowsPASS,
ground_host/wallcrawl_host2/2PASS. Native charge42/jump180/handback291, Bcancel80 and RT
unwind85 remain unchanged. Scratch game/{peter,miles}/invocation.json pins executable and
unchanged pad hashes. Same-call vf26 body capture requested at12e9e0a (resolved processor,
entity and mover inputs), harness ACKed next daily set only. Whole-set recorded verification
and Feel remain pending. Bounded render onca41aa749 keeps all2031 physics/playback rows
exactly identical to headless68db5bda9 and draws17 PNGs per hero from1530 at30-row intervals.
Same-frame actual draws/source/positive playback gates pass. Viewed12-frame render/sheet.jpg:
both jump, crouch after the standing landing, stand, then running jump and final Idle;
running landing1830 shows arms out, so its pose/graph input still needs diagnosis. No MSM2
reference/Feel/READY claim. Render provenance and check.log retain the exact invocation.

2026-10-03 22:35 — actual unseeded Game loop and native web hand slots

Scratch playable.pad uses the existing plaza start, native ground, both installed heroes,
and no entry/graph/tracker/camera history seeds. Sharedca41aa749:1160 rows each,1159playing,
finite motion,walk→charge262→Jump540(max49.997m)→Fall648→AirDive685→Fall715→natural hunter
Swing725→release742→JumpLandIdle755→Idle788→Run920→Idle1045. Physics/animation source only;
no rendered/Feel claim. Exact argv/exe/pad fingerprints in game-loop/playable/{peter,miles}.

Found standalone Game never advances Output.webs; Phase1 host.cpp does after pose. Added
Game-only per-step update with six native igLoc LF/RT webStart/gunAttach/webAttach hashes,
Pose::Locator from installed model tables and exact Mul(local,actual actor). Matches native
hand refreshaab480→2b15fe0→31151c0; missing locators still fail, no GTA offsets or straight
line substitute. Animator owns original-wrapper locator coverage and confirms existing
recorded coverage, extending the six specific hash checks. No rope math/core edits.

Shared6ccade76b Linux/WindowsPASS; webropes_host,ground_host,wallcrawl_host3/3PASS. Both
unchanged1160-row scripts complete with1159playing/finite and every old CSVcell unchanged.
Logs game-loop/web-{headcheck,check,host-tests}.log; out web-update/{peter,miles}. Queued
9e0d2bbf0. Renderer owns checked NativeWeb/Draw API; Game live snapshots and same-frame
native_web_draws counters follow its publication. No image/READY yet.

The sampled running landing1830 is a real transition, not unresolved clip groups:
anim-blend isolated class98901568 clip228ad936 at .0500000007 and actual current1832
match3744/3744 words. Current exposed pose trails graph next_ by one step;1830 still shows
preceding transition blend. No forced tag/class/timing change from the diagnostic image.

2026-10-03 22:55 — real live rope snapshots and Game render

The initial17-frame Swing725..741 ends before native SwingProc webTimer0.35s expires;
read-only GDB confirms no UpdateRope calls. Extending only held RT by120 frames at the
same start/heading, no state/history seeds or geometry changes, yields1280 rows each:
1279playing/finite, unchanged first740 rows, Swing725..825→SwingJump826→landing1062→
Run/Idle return. Native UpdateRope returns202 times each with11..80 finite points and
positive width. Initial GDB probe attempted missing release DWARF and stopped; corrected
read-only SystemV argument/layout probe observes the actual rope without injecting state.
Raw points/native-layout logs remain under game-loop/web-points/web-playable/{peter,miles}.

Game feeds live Rope points/count,width,f870,fixed_count and generation/index to checked
NativeCharacter.webs. The spans are refreshed each simulation step and cleared before
hero/traversal replacement; Renderer retains submitted GPU resources. Same-frame actual
native_web_draws plus simulation rope/point counts are appended to CSV. No replacement
straight line, web math/shader change or invented draw/source label.

Shared53da4a616 Linux/WindowsPASS,ground_host/webropes_host/wallcrawl_host3/3PASS. Both
headless1280-row scripts preserve every previous CSVcell; live snapshots745..945, max1
rope/80points, draw0 and source unrendered. Actual37 PNGs each from540/every20 preserve all
old motion/playback cells and have10/13 native suit mesh draws on each shown frame plus
1native web on760/780/800/820/840/860/880/900/920/940. Unrendered rows have0actual draws.
Vulkan clean. Viewed12-frame web-render/sheet.jpg: both heroes launch from the plaza,
reach the apex, swing along the pavement on a thin dark web, land thenIdle. Peter1080 is
still in rolling JumpLand; Miles has already returned to Run there. No matching MSM2
reference/Feel/READY claim. Exact exe/pad hashes/argv and check.json retain provenance.
Logs game-loop/web-feed-{headcheck,check,host-tests}.log and web-render-check.log.

Renderer confirms NativeWeb first/static spline only; prior spline/knots/cones remain.
Next Game milestone is simulation-owned native SuitPose: installed PhysicsConfig and
ModelsPlaced creation gravity, per-step current/prior matrices even with skipped renders.
Gravity/Wind messages and bit2 mirror must use actual hosted producers, not inferred values.

2026-10-03 23:20 — Game simulation-owned suit poses and real cape

Game constructs SuitPose once from its actual native rig/ready entity pose/actor,installed
animgraph::HeroActor PhysicsConfig and native ModelsPlaced creation gravity. It advances
once every simulation step (headless and skipped-render rows included), preserves prior
part output and resets ownership on hero/suit changes. NativeCharacter.suit feeds the
renderer after engine-render removed its private binding/pose history. Unhosted per-step
Gravity/Wind messages stay absent; cloth_controls_available is explicitly0. Actor is not a
mirror matrix: native Flip uses thread-static Euler{0,pi_bits40490fdb,0},anim-blend confirms
all installed skin bools omit/default0. Normal Game parts require no guessed mirror.

Shared961e7dc2c Linux/WindowsPASS. Default Peter/Miles each1280rows,1279playing,3parts,
3837actual part rows/3834 prior-hash chains0; every previous motion/playback cell unchanged.
Actual37PNG each preserves all3837part hashes versus headless and everyPNG byte-identical
to previous53da4a616. Viewed12-frame suit-render/sheet.jpg: native jump,web swing,landing,
Idle unchanged. Default suits have0cloth parts/tasks; this is part-pipeline evidence only.
A test runner initially reused the former web-feed output path; moved the new961 artifacts
to suit-default with explicit artifact_moved_to metadata and restored53web-feed from the
same pinned command. Older render/physics provenance is retained; future runs name outputs.

Scripted --suit-choice FILE reuses the existing native menu LoadSuitChoice/ResolveSuit;
missing/duplicate/wrong-hero/unknown-suit4guardsPASS. It never changes SDL menu preferences.
Cached authored progression names SUIT_ARACH_KNIGHT; runtime resolves it from the install.
Sharedee5ba016d Linux/WindowsPASS. Actual Arachnight same unseeded1280-row script runs1
cloth part/1287native tasks (creation warmup included),3834 prior-hash chains0,1279playing,
finite motion and every previous gameplay/playback cell unchanged. Controls unavailable0.
Actual37PNG native render leaves every3837part hash identical to headless;body/web positive
draws on shown rows,Vulkan clean. Viewed12-frame suit-cloth-render/sheet.jpg: cape folds on
ascending jump and apex,swings over the plaza,flips with SwingJump,rolls after landing then
settles atIdle. No matching MSM2 reference/Feel/READY claim. Game-only body pipeline complete;
native Gravity/Wind producers,actor/entity/world/voice and acceptance remain pending.
Logs game-loop/{suit-headcheck,suit-default-check,suit-render-check,suit-choice-headcheck,
suit-cloth-check,suit-cloth-render-check}.log;choice guards.json,actual argv/exe/pad/choice
hashes,per-part hashes and checks preserve the source. No private whole-tree build.

2026-10-03 23:52 — Actual gravity frame hosting and live swap audit

Shared626850586 initializes HeroGravity106bdf0, then runs106c260 with the actual
traversal TM+801 byte exported by Output. Default root-space gravity needs neither
actor-scaled axes nor controller flags; those remain absent until their actor-message
producer exists. ModelsPlaced remains the native creation command. Hero swap resets
manager lifecycle; suit swap retains it. The frame CSV records optional command/joint
space/joint/source including negative-zero bits expressed as -0. Full controls remain0.
Arachnight1280 rows:1279 commands at root0b11bab9{-0,-9.8,-0},1279playing/finite,
old physics/playback exact,3834 prior chains0. Every cape current matrix hash changes
versus creation-only gravity; non-cloth hashes unchanged.37 actual PNGs preserve all
3837 part rows versus headless,Vulkan clean. Viewed12-frame cloth-gravity-render/sheet.jpg:
jump,cape out at apex,Swing,flips,rolling landing,Idle. ground_host,wallcrawl_host,
cloth_gravity_cycles,suit_part_pose4/4 PASS. No reference/Feel/READY.

Game swap probe compiles only its scratch entry and links every Game/library object
from published ee5ba016d; no private whole-tree build. Its956 observations include two
explicit suit changes and four Peter/Miles swaps during Run/Swing. The calls preserve
all16 placement/velocity/camera/FOV cells exactly; cape103 allocations release to0 on
each hero replacement and both Game destructions leave0. Suit changes have actual
current/prior/native SuitPose on the next step. Each hero swap's first actual step has
no current/prior pose or suit: retained visual failure, animation owner provides checked
initialization API. Ground swaps enterIdle; air swaps enterFall and reacquire Swing via
their own hunter when RT remains held. No state/pose/history copied between heroes.
Evidence game-loop/swap-baseline/{invocation,check}.json and frames.csv/run.log; earlier
unqualified scratch swap.csv usedDAZ9fc0 and is superseded by canonical9f80 baseline.

play.cpp audit found display frame n advancing during paused menu frames while Game
uses its frame argument as translated timer QPC.375e659e8 separates simulation frame
counter; shared build and actual SDL virtual-gamepad menu proof are pending. Old ee5
actual80-frame presented trace confirms three return steps at dt0.06666667 instead of
0.0166666,while the pause itself retains timer. Input-only preload captures real SDL
presented pixels and redirects menu preference into scratch; no native pose/physics
overrides. The probe keeps frozen input/presentation and shared executable hashes.

2026-10-04 00:12 — Native menu clock and hero swap presentation proof

Shared375e659e8 Linux/WindowsPASS. Old ee5 actual80 SDL presentation frames call Game
with display indices0..9,31..39,45..59,65..79; native timer returns after each pause at
dt0.0666666701. New simulation-only counter gives49 contiguous calls0..48. All31 paused
rows retain timer; all80 presented rows report dt~0.0166667. Actual menu-clock-fixed
12-sheet viewed: Peter/Miles Idle and native suit menu; pose first45/65 still empty on
this clock-only pin. No player preferences changed: isolated scratch SDL_GetPrefPath.

Native initializePose9292e49f6 API is animator-owned. First Game placement2209780d9
after OnEnter fails: Idle requests no layer0 until its first state frame. Actual swap,
script and live menu failures retained in hero-initialize logs. Corrected ce614759d
calls after actual traversal step,before hands/suit/render,at current native clock.
No extra graph Advance,physics frame,request,event or cross-hero pose copy. Animator
has agreed to prefer actual queued full command-tree output when available in the next
API bundle; current shared current-instance path already preserves tested outputs.

Sharedce614 Linux/WindowsPASS; ground/crawl/part/live-pad/menu5/5PASS. Swap API956
observations: two suit changes/four Run/Swing hero swaps preserve all16 call placement,
velocity,camera/FOV cells,all six next steps have entity/prior/suit ready,old cape103
allocations release0 and both Game destructions0. Three unchanged1280-row loops for
Peter/Miles/Arachnight:1280playing/pose-ready,all37 checked gameplay/graph/camera columns
exact,3840part rows/3837history chains0 and all old non-cloth current hashes identical.
Arachnight1288 native tasks now includes its first actual initialized pose step.

Actual same80-frame live menu+hero sequence on ce614: all49 Game steps draw actual
10 Peter/13 Miles meshes,including firstPeter0,firstMiles display45/step19,and Peter
return65/step34.98 actual Renderer::lastStats returns occur because Game reads it once
for character and once for webs; each pair exactly agrees. First reader expected only
49getter returns and failed; corrected reader validates both per-frame reads against
all49 step IDs,without rerunning/altering captured data. The initial reader failure is
retained hero-initialize-after-frame/menu-check.log; corrected menu-hero-after-frame
reader-check.log/check.json stores current reader hash. All timer pause/resume gates
pass,Vulkan clean. Viewed12-sheet menu-hero-after-frame/sheet.jpg: native Peter remains
visible at0,menu opens on his suit,first Miles and first Peter return both visible.
This is actual presented-image evidence,not an offscreen replacement. No MSM2 reference,
Feel/READY. NativeWeb producer also copies actual Rope878/87c..89c/8a0; count0 remains
absent list,not guessed default knots. Renderer requires actual listAssetId on nonempty.
Artifacts game-loop/{swap-after-frame,hero-initialized-after-frame,menu-hero-after-frame}
retain shared binaries/input/probe hashes,frames/current-prior matrices and actual draws.

2026-10-04 00:50 — Native frame-root and queued first pose in Game

Clean lead fast-forward to published9bd4d05517c7d0919db2d15288ad24ee6416ebfb after
status inspection. Animator's frameRoot2938e10/local28cb50e and queued-tree promotion
are now exercised by Game,not merely independent trees. frame_root_check.py compares
same unseeded1280-row Peter/Miles/cape inputs with hero-initialized-after-frame:
1280 playing/poseReady each,all32 motion/graph/camera fields identical,all non-cloth
current hashes exact,3840 part rows/3837 prior chains per hero0 mismatches. Swap
probe956 observations,two Wear/four hero switches:all16 call position/velocity/camera
cells exact,all six next steps ready,current/prior/suit source retained;old cloth103
allocations release0 and both destructors0. run_host,ground_host,wallcrawl_host,
suit_part_pose,live_pad,suit_menu6/6PASS. Sources and exact invocation hashes live in
game-loop/native-frame-root/{peter,miles,cape},swap-native-frame-root;no unchanged
render rerun/Feel promotion.

2026-10-04 00:50 — Dodge gates, fresh replay and native manager decision

Actual B665 pilot uses same1280-row natural walk/charge/hunter Swing route and both
heroes' own graph;all1280 play/pose-ready/finite but no dodge. Correct installed Roll
binding is5f911068/button6=B. Read-only GDB on Peter648..684:37 general TM Jump calls
returnfalse via unhosted CheckEnv::Jump. Actual FallActionTrackerMode at665 is3,
which native FallAction rejects before RollPressed. Initial DodgeCount0 hypothesis
was incorrect;that query is not reached. Do not force tracker mode/state or search
other timing to hide the entry gap. air-dodge-gates/{probe.gdb,run.py,queries.json}
retains exact probes; raw BoolFinish upperRAX bits are not a bool (AL is zero).

Fresh completed daily1004 air_dodge read from its frozen completed rec.bin,with one
scratch session list and published9bd4 binary:1537frames,1265 checks/0;vf25/27/33/39/
56/30 completed67/66/67/68/68/73,missing entry0/missing added inputs0. Corpus remains
unpinned; this is bounded recorded coverage,not full verifier. Exact binary hash,
record size/mtime and argv are ground/dodge-daily-1004/{invocation.json,replay.log}.

f7ffa8d71 ports full1088a70 target aggregation/type flags/event lifecycle. Required
services keep235dc60/2365a00 constructor/reset,settings107db10,per-target1088650,
actual actor29ba730/event29ba890,clear2363190/destructor235e510. No fake sender or
per-target reaction. Native2ffddb0 stays real in the original-block comparison;
dirty event bytes/output flags,live mutated manager type/count/target flags,null
output,unsigned max and clear/output/destructor order are checked. Shared Linux/
WindowsPASS. First oracle2M/0 counter report was zero because it counted native
callbacks while that cache query is inlined in the native body;the branch was
already exercised. a174c0092 corrects reporting and adds deterministic coverage for
all23 switch types and all three cache cases. Expanded200k Decision+old200k
Continue/Hint/Direction/Start suite:2,000,026 checks/0,target reactions1,395,512,
events183,210,null cases100,023,counter queries8,431 (4284/2111/2036). Native body
1088a70 restored from saved original12bytes after Start's controlled boundary;
no output/state injection. Logs ground/dodge-decision{,-coverage}-{headcheck,oracle}.log.
This is a dependency port,not standalone Dodge hosting or whole-test-set verification.


2026-10-04 01:31 — SDL native input/provider lifetime

25c4ef2ee provider draft rebased to8cfb/f645;canonical raw-axis/Enable/capability and
boot binding are vehicle-runtime/ambient-owned. d751ee319 sharedLinux/WindowsPASS,
live_pad92/0 and ground/crawl/menu4/4PASS. Existing actualSDLvirtual fixture tests14
buttons,raw extremes,Guide retained/masked,readonly Get,controlled identical SDK
UpdateComplete events,real changed axes,focus,actual rumble callback,no-cap NULL,
suspend/pending cancellation/resume/detach. No synthetic device slots. Native scalar
Y/trigger helpers use the published installed-driver oracle;MSM2 Pad floats retain
same sampling/signs. Real SDL properties define motor capability.

Initial shared f645 failed one test-only comparison of raw Guide vs standard masked
Get;44d057e0f fixes expected output,89/89PASS. Separate shared-object initial-cache
probe then exposed real heldA/X12345 before open:Pad saw input but native cache
remainedneutral1 for3reads. Vehicle-runtime ACK actualfirstSDKcache/connection1 as
explicit platform adapter policy;d751 transfers that sample once and tests it.
No fabricated HID report,clock or display/read tick. SDL3.4.16 suppresses unchanged
axis/button reports and coalesces UpdateComplete;Wine neutral-open1→firstHIDreport2
and complete hardware packet parity remain unavailable. First failed logs retained.
Primary source: https://raw.githubusercontent.com/libsdl-org/SDL/release-3.4.16/src/joystick/SDL_joystick.c
and SDL_gamepad.c in the same source directory.

GameSetup::nativeInput borrowed through scoped Game::Boot binding,actuallive window
focus provided before startup and each loop;provider outlives Game/guestcallbacks.
Existing guestimport2/3 services queried byactualSDLfixture;Game-lifetime scratch
probe links exclusively published d751 objects:Peter/Miles45actualSDLsteps each,
90playing/pose/prior,275 cachedIAT/herochange/no-manufacturedpacket/lifetime checks0.
Missing binding rejects before and after eachGame. No fullnativeboot/worldframe,
physical HID/motor hardware,render or Feel claim. native-input/revision.txt,
headcheck.log,checks.log,game-lifetime-invocation.json/game-lifetime.log containexact
SHA/argv;initial-cache.cpp/log retains causal failure. No owned jobs stillrunning.


2026-10-04 01:49 — Native actor identity/pool prerequisite

Lead owns actor pool and runtime allocation;animator owns metadata/rig readers,
audio owns source registry. Complete resource contract is anim-blend/actor-creation/
contract.md:creation40B retains ACTUAL manager record,record38/40 are runtime resources,
not AssetId/raw unrelated pointer. Actor capacity comes from native Scene config
c144bc0+4c;registered descriptora0031d0/1d8/1e0,not a chosen reduced capacity.
Actual resource manager/bootstrap/placement remains open;no Game identity yet.

4654e3cf0 adds actor.h/lifecycle and same originalPE loader oracle. Native nine roots:
28a7060 builder (last4bytes untouched),28a8a60 destruction (owned callbacks required,
not asset release),2960c60 actualvalid record atomicretain/flags,28a48a0 reset,
28a5a40 initialize,29ba730 actualactor ID,28a8970 bounds/generation lookup,
2ce5240 acquire,2ce9260 free. Actor0xc0,IDgen11/index20,mgr pool1910/cap192c,
free1918/1920/live1928,active1930/1938/inverse1940,extra79e0/bitsets7a20/28.
Free is numeric reset/enqueue ONLY;caller must actual component/asset teardown first.
The port does not invent ownership services or fill missing native runtime records.

Initial original-block320k calls8,916 fails only aliasID+14:common resetcleared14 before
secondIDread while native reads first. 6e91074fb moves read before clear,shared Linux/
WindowsPASS and20k retainedchains/320k calls0 whole pool/actor/creation/asset/output/
callee-order differences. Counts perroot35637/35307/35764/35391/35698/35465/35782/
52809/18147;warnings3181,scene18432,owned36978,empty1671. Clockrawbits,dirty bytes,
fullgeneration/lookup mismatches,referencewrap/invalid/null,aliasID/src and warning
mutations preserve native results. All native helpers remain intact except actual
external scene/owned-data deletion and warning boundaries. Initial failed logs kept.

Headcheck contained transient missing old pack-index warnings during shared repack;
pack is nowgone,no gc/repack process,no error on currentgit commands. Own published
source hashes compare exact to worktree for actorheader/source/oracle;all targets
compiled and originalcall oracle finished0. No Git object/maintenance edits made.
Artifacts actor-pool/{revision,headcheck,oracle,initial-oracle}.log/txt. Puredependency
port;no actualGame actor/wind/audio/wholecorpus/Feel or native resource-placement claim.


2026-10-04 02:03 — Stored actor pool reset

2cef7f0 nowuses required28a4ea0 actor teardown and3096df0 UID-map clear services,
rebuilds theactualalreadyconfigured free queue,clears bitsets/extra/active+inverse
lists/counts in native order, rereads capacity after each lifecycle callback.
Zero capacity clears onlylive/free/scheduled counters and leaves active/map/flags
state asnative (4090 controlledcases). No guessedcapacity/allocateddummyactor.

Sharedda1fbb3d5 Linux/WindowsPASS;sameoracle20k retainedchains/320k calls,10roots,
0 wholeRoot-state/order diffs. Callsroot0..9=32095/31794/32024/32134/31839/32126/
31904/51190/12712/32182;warning2179/scene16333/owned32954/empty1160/destroy403187/
UIDclear28092. OriginalReset/Initialize/tableCtor/retain/ID/lookup/acquire/free and
poolreset remainreal;required scene/owned/warning/actor destructor/map boundaries
are controlled and mutate state/capacity,not implemented runtime substitutes.
Firstf18 attemptstopped unbound vcruntime!memset (exit134,no comparisonclaim);
installed Wineucrtbase export now bound directly with existingPEloader,original
memory tree otherwise unchanged. reset-unbound-crt-* artifacts retained.

ActorScene settings ctor2ff7490 zeroswhole0x70 schema;it supplies NO nonzeroactor
capacity. Reflectiontablea003090 typeSceneSettings,generalreader30a38f0 magic3150044
writesfield descriptors; actual configuredprofile/source remainsunlocated. Metadata
field audit underactor-scene-* and installed DAG pathaudit findsno namedmemorybudget
asset. Do notbootstrap empty/defaultcapacity or invent a live sender. Actorresource
38/40 placement/componentstartup/release remain required before Game actorhosting.

## 2026-10-04 02:21 — Fall Dive replay caller coverage

`tests/abilities/dive_test.cpp` selected native Jump's DiveButton return sites while replaying
Fall12d3750, which inlines the input calls at3811,383c,3867,3878. The reader now requires both
Held sites and counts actual requested/checked queries. Missing caller coverage fails once at
the first reached query; never-reached optional queries do not invent a failure. Runtime Dive
and frozen daily/pinned run14 are unchanged. Shared e782240d7 Linux/WindowsPASS. Saved fresh
peter_wallcrawl:119 Fall updates,149 TransitionAirDive,119/119 Pressed checks;238 missing Held
calls explicitly unavailable,0 HoldTime calls reached.1163 checks/1 coverage mismatch; the old
reader's119 per-frame order failures are not port evidence. First38d3 shared compile stop from
missing diagnostic frame arguments retained; fixed by labeling first actual query frames.
Evidence data/scratch/lead/dive-reader, pinned daily testset.1004-0159; no retake/Feel promotion.

Native actor Scene storage RE: installed settings bootstrap322dfa0 decrypts91265 bytes from
RVAa0282f0 with mutable32B keya0282d0,then registers Windows/final/nixxes/prod/game/i30 profiles
through30f7ef0 before3154060 parses. Scratch decoder vs actual original322e077..d0 slice:
201 original/random cases,18,350,697 output+key bytes0. Installed i30 Scene.ActorMax=110K is
located,units/profile application not yet differential checked. Scene constructor zeros0x70;
there is no authored capacity default there. No reduced runtime pool/resource pointer created.
Evidence data/scratch/lead/game-loop/actor-{embedded-settings.txt,settings-decode.*}.

## 2026-10-04 02:35 — Camera replay recording-local asset identity

Fresh run14 Petercrawl's recorded-world camera pass was exact; only the GTA-world pass failed,
starting at4080 with an extra settings apply, then pointer/FOV/offset differences. The fixed
camera.tct5 snapshot retained another session's heap addresses. Its comment that those addresses
stay fixed no longer holds. `camera_host` now matches address identity through actual cam_sel
asset roles, mv_sel stick roles and ms_b holder slots. It retains all tuning configuration bytes,
maps no address by a guessed heap delta, and rejects inconsistent role presence/identity.
No runtime camera math or camera_world code changed; whole numerical/pointer checks remain.

Shared efa6b01b2 Linux/WindowsPASS. Four saved sessions: fresh1004-0159 Peterwallcrawl/Peterground/
Swingwalls and old1002-1507 air_tricks;33 populated total counters/262632 checks/0 mismatches.
Fresh sessions each relocate17 typed native addresses; the old session relocates0. Freshcrawl
alone removes all924 previous failures. Scratch probe precedes the shared run; first frozen
run14 log stays unchanged. This is replay correctness, not Feel/whole-set verification.
Evidence data/scratch/lead/camera-selector/{revision.txt,headcheck.log,regression.log,check.sh}.

Run14 fall_rt150n4336 audit (read-only): inherited Run hooks run JumpLand driver544a738 and
processor544a000. BaseEnter reader currently consumes3678b70 without its3673ab0 writes:
statee8|=4, statee9=request21, driver100=request21. Native pre/post shows220103->220307 and
processor3->307. Derived vf21/vf25 are12e5ef0/12e5ec0; their capture/reader nesting still needs
audit. The13 saved mismatches remain unresolved; no runtime fix is claimed from this audit.

2026-10-04 02:59 — Fresh Run replay inherited boundaries and phase capture

Reader-only a5cc30894/43130fe65; both shared Linux/Windows headchecks PASS.
JumpLand processor vf21 uses its actual jl_panim result, checked separately by
state_jump_land_oracle. Its vf25 runs the existing checked JumpLandProcVf25 with
RunProcStopRate; inline capture flattening retains the native subcall order.
Base enter applies actual3673ab0 e8|4/e9=request21 and driver3678b70 +100.
29bd730 releases and clears the drift handle on every branch. No runtime host edits.

rn_setphase's legacy post expression incorrectly reads timer+148, although
3676910 takes driver+144 and writes timer+4. Existing statevalue_set captures
the correct8B for the same invocation; the reader consumes both aliases,
requires their timer addresses to match, then supplies that callee clock to the
already checked SetPhase body. Missing/misaddressed legacy inputs fail explicitly.
phase-alias-audit.json retains exact TID/order/address provenance at4336.

Fresh1004-0159 fall_rt150n/Peter_ground/abilities_ground/air_dodge on43130fe65:
104059checks/118mismatches, zero call desync. Counts697/2,41632/8,51973/87,
9757/21 respectively. Run14 originals retain fall13, Peter45, dodge92 failures;
the first reader patch had104016checks/160, then43 phase-address guards reduced
to118. Remaining fall/Peter differences are messageTime108. Other takes retain
straightBlend258 and frame flag138 differences plus sender timestamps; no masks,
whole-root output feeding, corpus mutation or verified/Feel claim.
3678e20 only updates108 from the clock when type1c1+packet434<=125. Existing
rn_sendupd lacks these PRE inputs, so no inferred timestamp write is introduced.
Harness next-natural schema now includes packet438/type2c8/clock8 and correct
rn_setphase timer+4. No retake or full34 duplication requested.
Evidence data/scratch/lead/run-boundaries/{check.sh,regression.log,phase-alias-audit.json,
phase-clock/check.sh,phase-clock/headcheck.log,phase-clock/regression.log}.

Scene settings prerequisite: scratch original314f7a0 unit parser200k cases/
800k whole-parser/value/return/order checks0, including null value, aliased value,
overflow and rejected lowercase tokens. 506fc2f is native memcmp, not casefold.
Authored i30 Scene ActorMax110K becomes112640; no hardcoded allocation/default.
Embedded decode201cases/18.35M bytes0 retained. Profile application and actual
asset manager resource38/40 producer remain unhosted; no live actor/sender claim.
Evidence game-loop/actor-settings-{decode,units}.{cpp,log} under lead scratch.

2026-10-04 03:07 — Launch Fly replay input coverage

Inherited launch-port full372-line handoff read before editing tests/launch.
Harness reproduced run14 d52d622 beam_launch rc139 once: GraphRootVelocity
dereferenced null froot at first Fly4594. Native13a29a0 reads graph+54c directly;
it does not call FollowRoot13a4310, the sole old recorded source. No runtime port
or host change follows from that missing schema.

ba06661c4 shared Linux/WindowsPASS. Replay retains nested FollowRoot input,
supports direct pr_motion PRE gvel when captured, and rejects missing/unreadable
input with a typed per-call coverage failure. Motion loop continues independently
from each actual PRE state; no zero vector/post-state substitute or numerical mask.
Fresh beam121 motion calls now finish:89 checked,32 explicit input failures;
505093checks/32FAIL. FreshPeter_swing_launch188674/0 andpoint_launch931920/0,
old1003-0354 swing_launch223821/0 retained. All4 total1849508checks/32FAIL.
Old pinnedrc139 is preserved; no full34 rerun/recording mutation/Feel claim.
Harness requested next-natural pr_motion PRE gvel[[rcx+f0]+50]+54c12 only.
Evidence data/scratch/lead/launch-root-inputs/{check.sh,revision.txt,headcheck.log,
regression.log}; original audit data/scratch/testset-verify/launch-proc-crash.

2026-10-04 03:22 — Native actor storage allocation step

4ff7b6a09 shared Linux/WindowsPASS; actor_pool_oracle and actor_storage_oracle
2/2PASS. Storage runs original2ceb145..2ceb3bf from EntityManager2ce9f90,
including native ResetPool2cef7f0,3133b60 and installed Wine UCRT memset.
Allocator, direct large clears and UID-map services are required boundaries.
12k cases/72k whole-pool/heap/order/result/allocator/config comparisons0;
6023 callback capacity changes,4863 active-array aliases,8983 failure paths,
1197 final-allocation-null successes preserved,one authored112640 capacity case.
Partial allocation writes and the original final-allocation no-check remain exact.

Initial oracle replaced3133b60 globally, adding three internal ResetPool clear
log entries absent from the inline numeric port; memory and pool already matched.
It now routes only the two new storage service calls through a test trampoline,
leaving the real reset/clear intact. Initial and corrected scratch logs retained.
Active-array field is reread after the inverse-array allocator callback, matching
native aliased/mutated manager state rather than caching the first result.

This is the actor-storage step, not complete EntityManager initialization.
Actual Scene profile/parser assignment, allocator/UID service implementation,
asset resource38/40 loading/placement/release and component startup remain needed
for Game identity; no metadataAssetId sender or manufactured actor is installed.
Evidence data/scratch/lead/game-loop/actor-storage/{revision.txt,headcheck.log,
checks.log}; full oracle counts in the published build Testing/Temporary/LastTest.log.

2026-10-04 03:31 — Run motion's current-clip lookup before early return

Native13031ed resolves graph+70 through Handle_Get/28b6720 before testing
flags150bit1. The result is unused, including phase3's mover-velocity return.
RunMotion omitted this boundary; the replay only consumed it in GraphTime,
causing fresh zip_back6301 to desync. MotionClipLookup now runs at the native
point, its reader consumes rn_cliplookup explicitly, and HostRun uses actual
graph.Current(0), retaining missing/current semantics. Host-integration approved
this one-method transfer03:27; other host/graph work remains with its owner.

Shared4e5970e6a Linux/WindowsPASS; Run motion/frame original oracles20M checks0
(11M/9M), including new current-lookup counts and handle/lookup/time/velocity
order, plus run_host/ground_host:4/4PASS. No movement arithmetic changed.
Fresh five-session replay158226checks/188FAIL,zero desync. zip_back54167/70
(old pinned54103/330 withtwo6301 desyncs; prior phase repair also contributes);
fall697/2,Peter41632/8,ground51973/87,dodge9757/21 unchanged from43130.
Remaining message timestamp108,straight blend258,frame flag138 are explicit.
No post-state input, masks, frozen recording edits, full34 repeat or Feel claim.
Evidence data/scratch/lead/run-boundaries/motion-lookup/{headcheck.log,oracles.log,
regression.log}; zip-back-input-audit.json retains actual6301 native call order.

2026-10-04 03:51 — Native Scene settings input stages

43800105e shared Linux/WindowsPASS; settings_input_oracle1/1PASS. Original
322e077..322e0d0 decrypt:201 cases/18,350,697 output+key bytes0. Profile native
307b5c0/3154650 hash+sorted lookup60k/120k comparisons0. Full314ff30 lexer
with native31516f0 numbers/31518f0 strings/314f7a0 units/31521f0 filters:
1,198,221 lexer calls +60k numbers/60k strings/60k units/20k filters,
4,275,175 whole-reader/value/return comparisons0. Includes both aliased and
separate token outputs across the complete installed embedded text, dirty
retained bytes, number wrap/sign/decimal accumulation, quoted/multiline and
reference strings, comment/file directives, unit overflow/null/alias behavior
(16k accepted/2284 null/2285 alias), and8k required fatal filter boundaries.
No game content or installed settings token text is printed or committed.

First oracle stopped before comparisons in Wine isctype's Windows TLS provider.
Fixture now supplies explicit C-locale info backed by installed Wine class table;
original isctype and string imports remain intact, classification domain512
comparisons0. Runtime locale changes are outside this C-locale port contract.
First stopped log retained. Actual profile discovery/container/DDL assignment,
allocator/UID/resource/component initialization and live Game actor remain open;
these input stages do not manufacture Scene settings or identity.
Evidence data/scratch/lead/game-loop/settings-input/{revision.txt,headcheck.log,
checks.log,fault.log}; exact counts in published Testing/Temporary/LastTest.log.

2026-10-04 04:01 — Native settings reader/bootstrap lookup

0754cd4ea shared Linux/WindowsPASS; settings_input_oracle1/1PASS. Added full
reader31514a0 (including bounded filename30822a0 and initial real lexer), profile
3154000 C-string hash/disabled/initialized/duplicate append gates, and registry
31546e0 sorted table lookup.16k initialization cases include942 filename and1231
input aliases;60k profile calls include12528 unreadable-name gating paths and
15388 duplicate suppressions;60k registry calls include8572 object aliases and
8572 count/output aliases,32560 hits. Native count snapshot before output zero
and table/descriptor read order preserved; duplicate hashes select the original
binary-search midpoint, not a generic first-match lookup. Complete input-stage
oracle now4,683,175 whole-reader/value/return checks0; decoder18.35Mbytes0 and
profile120k0 unchanged. Original imported Ctype/string numerics retained.

Actual registry initialization/sorting/DDL descriptors, native Scene default
initializer and profile-driven assignment remain required. SceneSettings is not
merely its zero-storage constructor: SettingsInit calls native reset2ff7460,
which jumps2ff7500. No shipped capacity or synthetic Game identity installed.
Evidence data/scratch/lead/game-loop/settings-bootstrap/{revision.txt,
headcheck.log,checks.log}; published Testing/Temporary/LastTest.log has counts.

2026-10-04 04:17 — Native Scene defaults and typed integer assignment

3a4d48d22 shared Linux/WindowsPASS; settings_input_oracle and
settings_input_portable2/2PASS. Original Scene zeroctor2ff7490 and registered
default callback2ff7460 ->2ff7500 compared100k calls; ActorMax default16384,
not the authored110K override. Full70-byte constructor and retained default
padding preserved.314f240 assignment covers eight integer widths/signs,
float/double conversion from signed64, zero-only bitfields and unsupported types.
Each native/portable path300k assignments/6,383,175 combined whole-reader,
destination,return and error checks0, including124756 fatal paths,2462 actual
DIV/IDIV faults,27002 null targets and82090 alias destinations. Byte/word min/-1
division widens32bits; DWORD/QWORD overflow requires an explicit fault service.
Float NaN/order,DAZ/FTZ and conversions use shared simd.h; exception flags are not
part of the portable SIMD contract. Profiles/selector/statement/other assignment
kinds, actual registry/allocator/resource/component startup still required.
Game still has no native actor identity or wind/audio producer.
Evidence data/scratch/lead/game-loop/settings-assignment/{revision.txt,
headcheck.log,checks.log}; authoritative counts in published LastTest.log.

b858e2fba fixes wallrun fixture interpreter: shared source snapshots omit the
ignored volumes/.venv. CMake resolves the existing installed interpreter through
the common git repository, permits a configured interpreter and keeps the same
fixture writer. PATH Python failed importing contourpy; installed provider
generated all three fixtures. Shared Linux/WindowsPASS, wallrun_box_ledge +
wallrun_host2/2PASS. No interpreter/package installation or fixture encoder copy.
Evidence data/scratch/lead/wallrun-fixture/shared; not a traversal Feel claim.

2026-10-04 04:24 — Floating-token DDL assignment

a2698d7de shared Linux/WindowsPASS, native+portable settings input2/2PASS.
Actual314ec70 widths, CVTT indefinite conversions, unsigned64 conditional2^63
split, scalar arithmetic order, null/group/type gates and bitfield UCOMISD-ZF
behavior ported. NaN writes zero to bitfields exactly as native; it is not
normalized to an ordinary nonzero value. Each path300k double assignments/
121017 fatal paths/13143 actual DIV faults/27002 null targets/82090 aliases,
combined7,883,175 retained reader/value/error comparisons0. Existing300k integer
assignments/100k Scene callbacks still pass, native floating masks DAZ/FTZ matched
through simd.h. Unmasked FP exception parity remains outside portable SIMD contract.
Reader/profile/DDL selector/statement/registry startup remains needed before
actual Scene profile loading and native Game actor creation. No settings/profile
values manufactured. Evidence settings-double/{revision.txt,headcheck.log,
checks.log} under scratch/lead/game-loop; published LastTest.log holds counts.

2026-10-04 04:34 — Native settings selector and DDL fields

f71a57941 shared Linux/WindowsPASS,native+portable settings2/2PASS. Native
3153360 selector,307b020 case-sensitive name hash,30bd000 field index and
30bcac0 address are ported. Each path120k direct field calls/60k selectors,
combined8,363,455 retained reader/metadata/object/error/notice comparisons0;
3961 fatal paths/17726 warnings/1907 required struct lookups/8572 name aliases.
Zero/unknown parents, skip gate, mutable warning/struct callback effects, group
0..4 scalar/fixed/dynamic/shape writes and enum/bitfield descriptor retention
match original. Installed Scene descriptora003090 all28 names/hashes/offsets/
types bound through56 actual native+ported root/field selections; no fabricated
Scene schema.30bd000 actually reads hash array+58,names+60 (earlier scratch
field-table annotations had these reversed). Struct registry lookup and warnings
remain required actual services, controlled only in selector oracle. Native
path copy limits are preserved, not redesigned; overflowing path-length misuse
is outside the controlled finite-name fixture.

Full profile discovery/registry initialization/statement and nonnumeric
assignment grammar still required before Scene settings/actor creation in Game.
No live actor or wind/audio identity claim. Evidence settings-select/{revision.txt,
headcheck.log,checks.log} under scratch/lead/game-loop; original tests/recordings
not rewritten or repeated.

2026-10-04 04:40 — Actual DDL type-table query

537f7dc90 shared Linux/WindowsPASS,native+portable settings2/2PASS.
Native30bc390 readiness gate and3093b20 key-zero/null-array gates, multiply/XOR
hash, signed wrap probing, modular32 stride and row pointer read ported. Each
path60k direct original queries/11329 hits/975 actual DIV faults/21399 gates,
combined8,723,455 full reader/registry/keys/rows/return comparisons0. Original
query restored after selector-service test; lookup/probing arithmetic and
return contents are not replaced by controlled query answers. Registry
construction/type registration and actual allocator remain required; current
Game identity unchanged. Evidence settings-type/{revision.txt,headcheck.log,
checks.log} under scratch/lead/game-loop; published LastTest.log has counts.

Read-only Run14 handoff audit: frozen camera_host zip_wall/air_tricks recorded-
world counters allPASS; GTA-world first entries fail apply count+cfg identity
(0x100000 difference),then angles/offsets. Frozen d52d pin predates own checked
selector-identity2b2ff4e8c. New air_tricks/zip_wall/corners roles were not in the
4-session camera regression; no whole-pin promotion or replay performed here.
Run Peterwings first driver138/148 and phaseB108 retain prior packet/schema/
phase gaps. Original log files stay unchanged; next natural inputs harness-owned.

2026-10-04 04:53 — Registration/prefix grammar and changed-reader cameras

5f36ef1e9 native settings RegisterContainer3154750 shared Linux/Windows+
settings native/portable2/2PASS. Each60k calls/8664 disabled/initialized gates/
34224 count-head aliases,8,843,455 combined retained-state checks0. Actual
Scene staticctor2927c0 registers a0031d8 (nameScene,objectc144bc0,metadata
a003090); a0031d0 is the separate serialized-DDL callback2ff74b0. Native head
captured before counter update, node next written before head update. Actual
registration/init/metadata heap/profile parser remains needed in Game.

070e3f420 native3153af0 SkipFilters consumes inactive/alias profile prefixes
through the actual314ff30 lexer;60k calls/21999 fatal branches/16000 unreadable-
input gated cases per native/portable path,combined9,143,455 buffer/error
checks0. Linux/Windows+2/2PASS. These numeric/bootstrap steps do not claim whole
statement grammar or initialize a Game actor. settings-{register,skip} under
scratch/lead/game-loop have exact revision/headcheck/CTest logs.

Shared5f36 camera changed-reader regression3 complete fresh sessions after own
2b2ff4e8c identity fix:zip_wall166751/0,air_tricks164731/0,corners_turns172895/0,
total504377/0 (96 populated per-session counters;33 aggregate counters). These
three were absent from previous4-session regression. Frozen Run14 original
d52d622 logs had24369 mismatches here; original pin/logs remain unchanged.
Actual cam_sel/mv_sel/ms_b identity roles only; all tuning data bytes retained.
No game/image/Feel claim. Exact native inputs SHA256 captured before launch,
tuning+published-source fingerprints unchanged afterwards.
Evidence scratch/lead/camera-nightly-roles/{revision.txt,recording-sha256.txt,
input-sha256.txt,input-after.txt,check.log,results.json}; no full-suite rerun.

2026-10-04 05:18 — Native type registration and repaired Run inputs

4bc27964f implements native3093290 map constructor,3095330 fixed-storage setup,
3093cf0 matching/empty-slot search,3093350 insertion/retained growth and30bc4c0
DDL type registration. Each native/portable path checks240k map calls plus2000
type registrations (667 first-use),5227 original division faults,4119 allocation
and3589 release callbacks;10,049,455 combined retained-buffer/error/order checks0.
Actual Scene metadata a003090 is registered into the native0x4b000 backing
store;ready-byte/no-key/full-table/allocation-failure and callback mutation
branches preserve native write/read order. Original map and registration bodies
remain unmodified; external heap allocation/free services are required. Shared
Linux/Windows build and settings_input_oracle/settings_input_portable2/2PASS.
No Settings heap/profile statement parser/Game Actor hosting claim.
Evidence scratch/lead/game-loop/settings-registry and published CTest LastTest.log.

7c003be4e RunFrame/RunEnter reader validates recorded positive avoidance count
against actual captured bytes at36-byte native stride, with no16-entry limit.
Missing/unreadable headers or points report failed input coverage before any
replay;each independent subsequent call still starts from its own recorded PRE.
Frozen testset.1004-0159/swing_jump_chain now completes166960checks/112FAIL,
instead of aborting at6476. Fifteen captures (14motion+1enter) contain17..19
points but only576 bytes;those remain explicit failures. Original Run14 pin
and abort logs are unchanged. Shared Linux/WindowsPASS.
Evidence scratch/lead/run-avoid-coverage/{revision.txt,headcheck.log,check.log}.

ae1497b82 uses repaired rn_sendupd PRE packet/type/clock to reproduce the native
3678e20 driver+108 timestamp write after its unsigned serialized-size<=125 gate.
Clock conversion uses portable simd.h;missing required input remains failed
coverage,never POST-state substitution. Shared Linux/WindowsPASS. Actual repaired
Miles dev/miles_retained_graph_1004 passes8637checks/0 across all9populated
counters,69frame/8phaseB calls and0desync. All16native packet sizes33 and clocks
are readable;69count-sized point captures complete (counts0). No full-suite
repeat/render/Feel claim. Evidence scratch/lead/run-boundaries/send-inputs.

2026-10-04 05:30 — Native Settings initialization caller

f7f5f9a5f ports whole31543f0 settings initializer plus actual307b620 NUL
container-name hash. Initialized byte is set before HeapInitialize;allocation
uses signed native container count,then head/table/count are read in native
order. Table padding remains retained;container/profile Sort receives exact
count,stride,and comparator role. Callback traversal retains its count while
reloading the table and native metadata+100/custom or+d8/default callbacks.
Heap initialization/allocation,exact sorting and metadata callbacks remain
mandatory providers;no Scene-only table or final capacity is manufactured.

Shared Linux/Windows+settings native/portable2/2PASS21.55s. Each20k retained
lifetimes/2625 empty-or-negative callback lists,41805 custom+106041 default
calls,14479 callback-mutated lifetimes,10,189,455 combined checks0. Oracle
compares whole64KiB global/heap memory,table,profiles,nodes,metadata,objects
and service order. Original307f6a0 sorting and3153fe0/ff0 comparators remain
real;3080580 service boundary reconstructs its two native context records.
Actual Scene metadata uses original2ff7500 defaults under the callback
boundary. Actual heap/sort production providers,profile discovery/full
statement/assignment/resource/component startup remain required in Game.
Evidence scratch/lead/game-loop/settings-system and published LastTest.log.

2026-10-04 05:38 — Native Settings hash sort

913806d6b implements3080580/307f6a0 for the native4/16-byte tables with
exact median/pseudomedian pivots,equal-key partitioning,insertion fallback,
swap order and signed64 key comparison. Nonpositive counts perform no reads;
aligned DWORD and unaligned byte swaps preserve full entry padding.
Shared Linux/Windows+settings native/portable2/2PASS24.96s. Each100k tables/
23,631,754 entries,7827 gated calls/69130 unaligned tables match unchanged
original code byte-for-byte,including duplicates and UINT_MAX keys.
The20k initializer lifetimes now use this ported sort provider,retaining the
actual original comparison path. Combined10,289,455 checks0 per SIMD path.
Actual heap/profile/statement/resource/component startup remains required;
this supplies sorting,not a live Game Actor. Evidence settings-sort logs
and published CTest LastTest.log.

2026-10-04 05:51 — Native Settings statement grammar

18fc12652 ports3151dc0 and314ec40:active/inverted profile prefixes,skipped
filters,nested statement scopes,selector unwind and command alias chains.
Original reader skip byte is restored only on native normal return. Alias
hash/source pointers and record40-byte layout retain padding;two allocations
reload the heap and recompute path copy length after callback mutations.
Generic3093b20 map lookup is shared with existing type lookup;map insertion
retains its actual checked implementation. SelectExpression/Assignment and
alias heap remain mandatory services,so this is not full buffer parsing.

Shared Linux/Windows+nativeportable2/2PASS25.51s. Each40k direct/whole-parser
roots,46860 selector calls/31860 assignments,15284 fatal prefixes,6122 alias
allocations/2180 callback-mutated lifetimes and30000 retained-map cases match
original whole reader/heap/map/alias chains/service order. Original3151dc0,
real lexer/profile queries/hash/copier/map bodies are unchanged;selectors,
assignment and heap are explicit controlled boundaries. Combined10,609,455
checks0 per SIMD path. Actual profile startup/remaining grammar+assignments,
heap/resource/component/Game Actor producer remain open.
Evidence scratch/lead/game-loop/settings-statements and shared LastTest.log.

2026-10-04 06:03 — Native selector expressions and string keys

644c70ed1 ports3152290 expression selection and314f8c0 token hash:actual
Name/dot Select,quoted/raw string map keys,native cache copying/push count,
bracket path offsets and skipped map no-read branches. Escaped hash preserves
the native decoded-length accounting,including unknown escapes and raw signed
length gates. Named index3152fe0 and expected-token3151c00 remain mandatory
providers;native map insertion is reused. No placeholder selector values.

Shared Linux/Windows+nativeportable2/2PASS27.30s. Each120k hash queries with
14466 null-empty gates/23151 raw strings,60k retained expression roots with
35214 fatal edges/13332 named-index calls/7635 expected-token errors/12988
notices match original hash and3152290 caller,real3153360/lexer/map bodies.
Whole reader/token/input/map/return and ordered service/error state compared;
named-index and expected-token services are explicitly controlled in oracle.
Combined11,389,455 checks0/path. Actual indexed allocation/other assignments,
profile/heap/resources/components/Game actor startup remain required.
Evidence scratch/lead/game-loop/settings-expressions and shared LastTest.log.

2026-10-04 06:12 — Native named array selector lifecycle

0624b9a2f ports whole3152fe0:nullable-parent zero/push order,required string
find keys,field lookup,existing-element hash search,append/cache placement,
DDL constructor/initializer and new key string write. Cached parent/depth/type
and live reloads match native callback mutation order;negative wrapped append
offsets preserve the original signed addressing. Array/context/DDL/string
services remain mandatory,not allocator or initialization substitutes.

Shared Linux/Windows+nativeportable2/2PASS29.70s. Each100k retained calls with
77477 fatal edges/11929 notices,2534 appended and5077 found elements,9091 skip
inputs;whole reader/name/array data/header/metadata/ordered lifecycle0.
Callbacks exercise stride/storage/metadata/target/initializer/depth/field-offset
changes and wrapped append indices. Original3152fe0,field lookup/addressing,
lexer/hash stay unchanged;required external services controlled explicitly.
Combined12,689,455 checks0/path. Actual DDL context/array allocation/string
writer and full assignments/profile/heap/Actor resources still required.
Evidence scratch/lead/game-loop/settings-named-index and shared LastTest.log.

2026-10-04 06:30 — Native DDL context lookup

c9aed30af ports30bc7d0 struct-local context and30a47d0 default context with
original308e490 four-key search. Actual thread identity30836f0 and live
c14df68/70/7c/80 tables/fallback are required; local nonnull context avoids
the identity call, matched null context is returned without fallback, and
callback mutations are read in native order. No fabricated heap/context.

Shared70a01665e Linux/Windows+nativeportable2/2PASS30.56s. Each100k default+
100k struct queries,13333 local shortcuts/112294 table hits/74373 fallback
returns/160000 callback-mutated states; whole globals/metadata/objects/tables/
returns and identity call order0. Combined14,489,455 checks0/path. Initial
original SIGSEGV was fixture c0: count1 retained protected key pointer from
count0 branch.70a01665e corrects only fixture pointer, port unchanged; failed
logs/GDB preserved. Actual context table/heap/bootstrap, assignment services,
Actor resources/components/Game identity remain required. Evidence
scratch/lead/game-loop/settings-context/recheck and shared LastTest.log.

2026-10-04 06:42 — Native full assignment and input substitution

8a84333f1 ports31525b0 literal routing,typed-string special handling,numeric/
boolean assignment,skipped names/arrays,command alias arguments and exact
normal-return parser restoration. Native3153d40 saves input prefix+token before
substitution;3153b80 uses the existing installed C-locale whitespace rules.
Integer/double assignment and unit reader are actual previously checked bodies;
string/select/array writers and variadic errors remain explicit required services.
Original grammar and input helpers remain unchanged in the oracle.

Shared Linux/Windows+nativeportable2/2PASS30.78s. Each120k retained roots/15061
skips/83528 fatal edges/371 actual DIV faults/24203 writer callbacks/5982
argument state changes,plus10k substitutions+10k whitespace restarts. Whole
Reader/destination/input snapshot and ordered writer/error arguments0. Native
error unwinds do not restore input; normal alias returns restore only native
prefix+token while keeping DDL/service state. Combined15,149,455 checks0/path.
Actual heap/context/profile startup,string/array/enum writers,Actor resource
manager/component/Game identity remain pending. Evidence
scratch/lead/game-loop/settings-assignment-router and shared LastTest.log.

2026-10-04 06:53 — Native enum/bitfield writer in full assignment

f4557f67d ports whole3150f70 and30bcfd0/30bc9a0 metadata lookups. Enum index
assignment preserves first-match and reserved -1 hash; bitfield chains retain
name/pipe consumption,mask accumulation/set/or/clear,unknown-name and invalid
operator errors. AssignmentEnv now defaults to this real writer; the controlled
name writer was removed and full31525b0 composes original/ported name bodies.

Shared84315f1c7 Linux/Windows+nativeportable2/2PASS31.17s. Each100k lookups/
87520 hits/75000 output aliases plus50k retained writers/43366 fatal edges;
whole metadata/hash/mask/Reader/destination/error state0. Full120k assignment
now has86007 fatal edges/21114 required string/array callbacks,all0. Combined
15,799,455 checks0/path. Original lookup/name/lexer/hash functions unchanged.
Initial shared SIGSEGV did not reproduce under GDB; audit found fixture depth0
metadata placement overlaps140/144, leaving ASLR-dependent uncontrolled depth.
84315f1c7 establishes requested error depth after placement; port unchanged.
Failed/GDB logs retained in settings-name-writer,passing recheck separately.
Actual string/array/heap/profile startup and Actor resources/components still
required; no Game identity/Feel claim.

2026-10-04 07:08 — Native string/asset assignment and raw/escaped copy

e12880387 ports whole31511a0:parent struct search,context before argument
resolution,raw/quoted alias values,string CRC or capped asset text,actual
asset hash and string/reference writes.3153ed0 raw copy and3153f40 escape
copy preserve byte order/nullable gates/unknown escape expansion. AssignmentEnv
now defaults to the actual writer; controlled String substitute removed.
Context/storage/reference/hash services remain mandatory,not heap adapters.
Original3075160/307b1e0 hashing is intact; only writer CALL31513ea is observed.

Shared Linux/Windows+nativeportable2/2PASS33.31s. Each100k raw/escaped copies/
3902 no-write nullable gates/6596 overlapping-buffer cases plus80k writers/
70823 fatal edges/11355 ordered terminal calls; whole buffer/Reader/token/
destination/services0. Full120k assignment composes real string and enum
writers,89210 native errors/371 DIV faults/18730 required callbacks,all0.
Combined16,319,455 checks0/path. No runtime Actor or heap/bootstrap claim.

Raw-key oracle audit found wrong raw callback address3153ee0(interior) and
correlated input/existing-key choices that never appended raw keys. Corrected
entry3153ed0 and decoupled presence from token kind; named-index100k now3083
appends/4528 found/848 raw writes,whole reader/array/lifecycle0. Added explicit
nonzero raw-write coverage guard. This changes oracle coverage/API comment,
not native selector runtime behavior. Source+logs settings-string-writer and
actor-settings-string-{writer,copy,copy-hash}.asm under scratch/lead/game-loop.

2026-10-04 07:24 — Native scalar string storage lifecycle

827433ca2 ports30986a0 clear and30c9440 SetString. Clear frees positive owned
pointers,skips high-bit borrowed/null pointers,and writes pointer0 after Free
returns. Set then allocates signed32(length+1),writes pointer/length/hash and
uses the exact checked raw/escape copy; length0 still writes the allocation's
first byte. No allocation-failure or wrapping-size substitution was added.

Shared Linux/Windows+nativeportable2/2PASS35.80s. Each100k clears+100k sets/
120k frees/100k allocations/80k aliases/1031 wrapping lengths; whole scalar
field/source/allocation and ordered heap calls0. Original clear/set/copy intact;
only heap allocate/free are controlled required services. Combined17,319,455
checks0/path. Actual heap/profile/array/asset-reference storage/resources/Actor
startup remain required; no Game identity/Feel claim. Evidence
scratch/lead/game-loop/settings-string-storage and shared LastTest.log.

ScalarFile30c8730 source is located but not ported: copies input length+1 after
allocating length+1;31511a0 passes capped text capacity rather than raw token
length. Its exact caller buffer extent/padding must be proved before integration.
Do not silently replace the extra source byte or invent native caller spill data.

2026-10-04 07:43 — Native heap initialization312cc30

9f6b06916 ports the complete heap initializer. Optional reserve callbacks run
before the live mode0 limit; mode4 uses signed64 cap then unconditional signed32
extension. Alignment is retained full64 at4d8 but +40 follows native signed32
truncation. Onlyd8..4d7 is zeroed. OS critical-section/thread identity and
backend initialize/snapshot remain required providers; callbacks can replace
the backend before each native reload. Failed initialization leaves70/78 alone.

Shared Linux/Windows+nativeportable2/2PASS36.60s. Each200k lifetimes/171428 reserve
calls/99056 critical sections/100944 actual identity boundaries/200k backend
initializes/32036 snapshots/50001 failed inits/2017 mode4/76923 aliases/199813
mutated chains; whole heap+guards+memory+metadata+globals+ordered services0.
Original312cc30 and platform wrappers are unchanged, required OS/backend services
controlled. Combined18,719,455 checks0/path. Actual installed mode1 backend is
31310e0/3131310/3131320 over allocator3136100/3136430/3136300, not a generic heap.
These bodies are now located; full allocator source is read. No live heap/Actor
startup claim. Evidence settings-heap-init/{headcheck,checks}.log and shared
LastTest.log; job ended. Array3150510 entire524lines now read, no port yet.

2026-10-04 07:56 — Actual Settings mode1 TLSF arena

793007be6 ports whole3136100 initialization,3136430 aligned allocation,
3136300 free and3135cd0 size with actual3135790/3135830/3135a20/3135ac0 bin
insertion/search/split/removal.25x32 retained bins,bit masks,ordered block tags,
signed32 search rounding and coalescing match original; no generic allocator.
Only diagnostic741160 is controlled, all native allocator bodies stay intact.

Initial shared793 native/portable bothSEGFAULT in original3135a20. GDB shows
its size header replaced with its own previous-block pointer. Fixture sent
zero/oversize requests through alignment>8 despite the positive adjusted-size
precondition (outer312bd60 rejects0). A zero split aliases those two fields.
abb380238 only sets alignment8 for these malformed-size no-allocation probes;
port/source/ordinary lifetime inputs unchanged. Failed logs+GDB retained;
second GDB input breakpoint attempt preceded image mapping and did not observe
its requested argument boundary. The causal corrected test is the evidence.

Shared abb380238 Linux/Windows+nativeportable2/2PASS39.81s. Each10k dirty init
cases/18174 diagnostics+2k retained160-step chains,320k allocation/free calls,
whole arena/guards/free-lists/user data/returned pointers/sizes0. Native161703
allocations/67001 failures/158297 frees; portable161532/66734/158468. Address-
dependent alignments and conditional live-slot RNG consumption explain distinct
path totals:19,396,861 native/19,396,519 portable comparisons0. Both variants
compare original and port at the same retained addresses inside their process.
No live heap/Actor claim; mode1 backend wrappers and real platform/registry/
profiles/resources/components stillneeded. Logs settings-arena/{initial,recheck}.


2026-10-04 08:21 — Native mode1 backend and complete heap allocation

1aebcc4f6 composes31310e0 initialize,31311e0 reset,3131190 teardown,
3131320 snapshot,3131210 allocate and3131260 free with the actual TLSF core.
312c720/312c170 accounting preserves wrapped counters and signed peaks.
The original backend/core bodies remain intact. Required OS backing is
controlled at312bfa0/312c3e0 only. Shared Linux/Windows and native/portable
2/2PASS44.23s: each10k initializes/5k whole312cc30 roots/304 backing failures/
9696 resets/10k destroys/3334 OS backings/3958 releases/10k snapshots/7500
output aliases/64k retained operations/100k accounting cases,whole state and
ordered services0. Evidence settings-tlsf-backend and its shared LastTest.log.

111d9cfdf ports whole312bd60/312c2f0/312c640/312ce60 allocation/free/size/
contains,including native child/pool priority,live flags,ordered critical
sections,debug prefix/footer fills and failure reporting. Successful child/
pool Contains returns before parent unlock in the original; that behavior
is preserved. OS locks,pool operations,RNG,pattern and failure reporting
remain required providers. The oracle uses unchanged outer heap bodies and
unchanged TLSF backend/core; only those provider boundaries are controlled.
Shared Linux/Windows and native/portable2/2PASS45.25s: each28k allocations/
36k frees/3k NULL returns/28k real size queries/20k routing cases,whole heap/
arena/user bytes/guards/returns/ordered services0. Combined20,091,787 native
and20,092,027 portable comparisons0; address-dependent arena paths account
for differing totals. Logs settings-heap-allocation and shared LastTest.log.
No live Actor/system initialization claim: actual OS/context/profile/array/
resource/component providers remain required. Game still has no native Actor.


2026-10-04 08:35 — Native DDL context lifecycle

064fdd2a5 ports whole30a40a0 initialize and30a44e0 destroy. Entry/spin/scope
helpers30f9700/3083330/30f9850 remain native in the oracle. Capacity is cached
before page allocation; table/fallback/ownership globals stay live at native
reads. Static fallback uses actual GS TLS[c349cf0]+160 and required CRT
begin/end/destructor registration. Required page allocation and heap constructor/
configuration/destruction are controlled services, not fabricated context IDs.

Initial shared native/portable each failed at entry+c0: my linear allocator
pointer was eight bytes early. Source MOV[RBX+38] with RBX=entry+90 requires
entry+c8.1fd709e95 corrects production only; original bodies and inputs unchanged.
The recheck passed2/2 in46.32s.6fb019d90 independently adds the peer-completed
static initialization case; final Linux/Windows+2/2PASS46.40s. Each30k init/
30k destroy/310 DIV faults/705 static begins/565 constructors/2969 fallback
configurations/20k owned releases/2728 argument aliases; whole globals/entries/
TLS/heap/guards/ordered services0. Combined20,632,027 native/20,631,607 portable
comparisons0; arena alignment produces the differing path totals.
Evidence settings-context-lifecycle/{initial,recheck,guard-coverage} and shared
LastTest.log. Actual platform pages/CRT, configured fallback heap/profile/type
registry/resources/components remain required; Game has no native Actor.
Next bootstrap30f7ef0 IAT529a530 is GetModuleFileNameA (confirmed PE import),
not a machine-name query; its extension/basename/lowercase profile needs actual
platform input. No live startup or Feel claim.


2026-10-04 08:44 — Native Settings module/profile bootstrap

d356f0d0a ports full30f7ef0 in the existing settings source. It adds the
3074b30(2) Windows data profile,final/nixxes/prod,then the actual process module
basename with native30d0c60 extension trimming/30cfaf0 trailing slash semantics/
3081050 locale-aware signed-byte lowercase. Caller profiles remain ordered and
live. System initialization precedes LoadBuffer(text,bytes,embedded,0,0,1,0);
completion is written even if the parser reports failure. No i30/ActorMax or
filename substitution is provided. ModuleFileNameA/UCRT/system/parser services
are mandatory. Existing checked AddProfile is reused, not another hash/parser.

Original30f7ef0/3154000/3074b30/30d0c60/30cfaf0/3081050 stay intact. Native
lowercase executes installed Wine UCRT tolower, observed at its IAT only. Required
module/system/parser boundaries are controlled. Linux/Windows+nativeportable
2/2PASS47.69s: each60k roots/12k failed filename queries/216k actual UCRT lowercase
bytes/378931 supplied profiles/13247 initial gates; whole profile table/caller
array/flags/completion/ordered services0. Combined21,052,117 native/21,052,389
portable comparisons0. Logs settings-module-bootstrap and shared LastTest.log.
Native Settings initialization/LoadBuffer and actual Actor resources/component
startup still require concrete providers; no Game/live/Feel promotion.


2026-10-04 09:04 — Native embedded Settings caller

b1746d2ff composes322e066..322e0ea via BootstrapEmbedded: original mutable
91265-byte decode and32-byte key, then actual30f7ef0 with game/installed profile.
The sole322dfa0 caller37329f supplies the installed i30 label52f48e8; this is
source-derived input, not a chosen ActorMax/profile. Required module/system/
parser services remain explicit; whole322dfa0/372ef0 startup is not claimed.

Initial Linux/Windows build passed; both original oracle variants faulted. GDB
RIPa03e771 equaled the decoder end pointer saved by30f7ef0 into caller shadow
[rsp]. My artificial CALL into the middle slice placed its return there.
Fixture-only4ab7f77dd uses an aligned native shadow frame and JMP entry/exit,
patching only the return boundary. Decoder and bootstrap bodies unchanged.
Failed logs and GDB retained under settings-embedded-bootstrap/diagnostic.

Final shared4ab7f77dde061d025df486c906a4ebac3b07b524 Linux/Windows and native/
portable2/2PASS46.70s. Each201 caller slices/18,350,697 text+key bytes/whole
profile table/flags/ordered required services0; combined21,053,926 comparisons
0 in both variants. Actual Settings parsing/type registration/resource/Actor
startup remains open; no Game/live/Feel claim. Evidence recheck/checks.log and
shared LastTest.log.


2026-10-04 09:11 — Native Settings array element writer

65404fd4f ports314f9c0 in existingassign.cpp, with canonicalSIMD helper-name
correction200dce9f8. Actual installed jump tables read before port; signed
indices, integer width truncation/signed64→float, double→u32 viaint64 versus
signed32, unsigned64 threshold conversion, string TokenHash and boolean
writes preserve original order. Unsupported token/type pairs preserve memory.
Only the required string storage service is controlled. No extra parser.

The initial fixture initialized32 of64 token length bits. GDB proved original
314f911 walked the dirty upper extent through TokenHash314f8ce. Fixture-only
75218e587 initializes the complete nativeuint64 extent; body/port unchanged.
Failed logs and original fault trace retained under settings-array-element.

Shared75218e5876841800c4b0b45271d8f88bd5cb4973 Linux/Windows+nativeportable
2/2PASS47.79s. Each120k calls/455 strings/24k aliased tokens/100891 unsupported
pairs; whole array+token+Reader+service order0 across all four FTZ/DAZ modes.
Combined21,772,862 comparisons0/path. Array3150510 orchestration and actual
backing/context/parser/Actor providers still required; no live/Feel claim.


2026-10-04 09:26 — Native Settings array assignment

4ab8f3f59 ports3150510 using canonical lexer/unit/input substitution and
314f9c0 element writer. Initial nonnull selected array is a native precondition
provided by31525b0; unsupported mode guards precede context lookup. Context,
typed reset/append and string clear/store backends remain mandatory. Fixed
arrays zero at authored width, ignore excess writes, then warn; dynamic arrays
use returned append index and reread storage/type after the callback. Argument
substitution restores only native0x140 Reader prefix; max argument persists.

First original comparison exposed my omitted boolean literal (mask accepts
5/9/10); productionaff36810a fixes it with native/fixtures unchanged. Next
comparison exposed numeric reset adapter reading an unused third register.
495938c6c restricts context to actual string-reset calls in the public contract
and fixture adapter. Failed logs retained; no range/tolerance/source patch.

Shared495938c6c5718de298e8fcd92802fa66ebacd27d Linux/Windows+nativeportable
2/2PASS47.85s. Each30k parent calls/27300 fatal edges/715 resets/1636 appends/
171 warnings/475 substitutions/15 string stores,whole Reader/buffers/owner/
service order0. Combined21,954,058 native/21,952,790 portable comparisons0;
address-dependent allocator stream differences explain totals. Existing120k
element calls and201 embedded caller roots retained. Source typed backends/
actual parser error boundary/resource/component/Actor hosting remain open.
Evidence settings-array-assignment/{boolean,reset-contract} and LastTest.log.


2026-10-04 09:41 — Native Settings load and parse failure boundary

0e28b6753 ports3153f00 RunParser,3151c30 map/heap binding and full3154060
Reader initialization/0-success result. Failure catches only the explicit
ParseFailure emitted by the required diagnostic provider; ordinary exceptions
remain visible. Partial parser/heap writes persist and failure restores FP
control through the canonical portable SIMD header. Native division faults
remain distinct; no Windows SEH/unwind implementation is claimed.

Original oracle runs installed ntdll _setjmp/longjmp/register restore and
unchanged3153f00/3151c30/3154060 bodies. Required RtlUnwind provider validates
actual saved Frame/TargetIP/result before native restore; selector/assignment/
diagnostic services are controlled. First portable comparison read the SIMD
shadow after native restore instead of hardware; fixture-only ecadfb9f4 reads
the installed _setjmp save, then checks both portable and actual control.
Native port unchanged. Initial failure and corrected logs retained.

Shared ecadfb9f4882bdc1bc4f9b2329fa1102859fa4d1 Linux/Windows +nativeportable
2/2PASS48.72s. Each10000 callback roots/10000 bound roots/10000 loads,13998
failure/native-restores, ordered calls/results/diagnostic text/FP control0;
whole Reader checked for observable callback/bound roots, LoadBuffer local
Reader deliberately not claimed. Combined22,163,786/22,163,966 checks0.
All15 texts cover each of3 roots, four FTZ/DAZ combinations retained. Actual
platform/metadata/type/backing/diagnostic/resource/Actor hosting still open.
Evidence settings-parse-boundary/{headcheck.log,checks.log,fp-observer}.


2026-10-04 09:58 — Complete installed Settings stream with Scene registry

f38a72266 compares original3154060→314ec40→3152290→31525b0 with the
complete decoded91265-byte installed stream and actuala003090 metadata.
The intentionally single registered Scene container uses native warning/null
selection for all other containers; no text extraction, settings edits, chosen
ActorMax or fabricated objects. Scene's28 authored fields are numeric/bool
scalars with group0. Required storage/DDL/error providers stay explicit.

8fdff91ac moves six canonical composition defaults into public ParserEnv:
profile query, expression, assignment, named index, map insert, string setter.
Actual table/count references remain borrowed and reread; all storage and
diagnostic virtuals remain required. New installed test uses this production
composition. Original full parser/selector/assignment/index/array bodies stay
unpatched; only native diagnostics and Windows jump-unwind services controlled.

Shared8fdff91acd6e6491e2c8f6ac72483024a125cd65 Linux/Windows+nativeportable
2/2PASS48.37s. Each16 complete-buffer parses,whole112-byte Scene+6354 notice
records+failure/result0. Seven source profiles include installed37329f i30
LEA; removing each separately preserves actual counterfactual filtering.
Both input string modes parse fully without fatal; actual ActorMax resolved by
metadata index19/+4c is112640. Removing only i30 retains native default16384.
Initial display erroneously called Scene+0 TransformMax ActorMax; whole-state
comparison was exact, corrected observation now metadata-derived. Combined
22,163,960 native/22,163,450 portable checks0.

This closes parser composition/profile causality for Scene; the installed PE
data reader/runtime registration/actual Actor resource and components remain
open. Requested shared InstalledRenderData reader transfer from engine-render
to avoid duplicating PE readers; no renderer hunk edited before ACK. Evidence
settings-installed-scene/{checks.log,canonical}; no Game Actor/Feel claim.


2026-10-04 10:19 — Actor Scene creation and placement

Port f8719a90b adds native2cf4380 CopyScene,28a8cf0 PlaceScene and28a8c00
SetCreationTransform. Creation's actual retained record+40 supplies its Scene
and source+7c supplies the cached allocation extent. The required allocator
receives the native purpose/alignment; existing scenes skip allocation. Copy
clears ownership bit31, placement reuses canonical3116f10 MatrixClass and
preserves the original two ordered32-byte load/store pairs. Type2 Scene bit5
clear follows the native reread. No Actor asset ID is cast into a pointer.

Shared f8719a90b2543707654ff400bb1f4833abf92493 Linux/Windows headcheck and
actor_pool/storage/scene native+portable4/4PASS4.70s. Each Scene implementation
runs180k roots/360k whole-state+allocation-order checks0:60k each copy/place/
create,157500 alias cases,42799 allocators,6115 allocation failures,12000
retained scenes and24342 type2 outcomes. Original Scene bodies/classifier and
installed UCRT copy stay intact; only allocator controlled. Source/template/
allocator changes inside callbacks and partial overlap/FP controls covered.
Actual resource loader/placed Scene provider/component startup remain required;
no live Game Actor or Feel claim. Evidence game-loop/actor-scene.


2026-10-04 10:20 — Shared data-only installed PE reader

Renderer ACK10:04 authorized only its private InstalledRenderData class,
include and three caller-name substitutions. Original class SHA256
1cdf0d85be17952ccb98d9809388218d51ecd452e760811cbfe4326252593bd2 identical in
both source trees. 93d968484 moves it to public msm2::assets::InstalledImage;
requested bytes/raw-section bounds unchanged. Added actual PE base and checked
VA-to-RVA conversion for placed data pointers. No executable mapping, native
execution or renderer algorithm changes. Renderer voxel-selector WIP untouched.

First headcheck found portable Settings target missing the new source unit;
0fbda009b corrects only that target dependency. Shared
0fbda009b3160f19975869d666656316593270a6 Linux/Windows +Settings2/2PASS48.24s.
Each implementation compares six actual installed ranges/92065 bytes (Scene
DDL,dither,BRDF,encrypted Settings,key,profile caller), actual base/address
conversion and four bad address/section rejections. Existing native Settings
whole-state suites retained. Initial failed build retained. Evidence
settings-installed-image/portable-link; actual Settings producer/registry/
Actor still pending. Data-only move needs no new visual acceptance claim.


2026-10-04 10:29 — Owned installed Settings input and Scene scalar tables

181cb76cb loads actual encrypted91265B/key32 through shared InstalledImage,
decodes with canonical322e077..d0 and resolves project profile from original
37329f LEA. Five owned arrays populate a scalar selector prefix only; all28
fields validated group0/primitive/type extent, unsupported native pointers
absent. No full DDL type/callback or resource record is implied. Move retains
allocation/table addresses. ActorMax uses actual metadata lookup; bootstrap
uses canonical30f7ef0 with platform/registry/parser providers still required.

Initial original/port compares failed only raw notice-name addresses in
separate text allocations: whole Scene112B/result/fatal exact. Fixture-only
d4bb3fd8c compares exact source offset/extent/content then normalizes that
owned allocation address. No production change. Shared
d4bb3fd8c8fc660dcc2dc1088155a70ca2ffdf4b Linux/Windows+nativeportable2/2PASS
47.16s. Each16 full parses/6354 exact notice source offsets/28 fields/five
rebased tables/64 bootstrap roots0; complete decoded91265B and retained move
pointers exact. Installed ActorMax112640, removed i30 counterfactual16384,
other earlier Settings checks retained. Failed logs preserved. Runtime
registry/Actor pool/resource/component hosting still open; no live/Feel.
Evidence settings-owned-source/notice-address. Next canonical UID-map backend
3094670/3095570/3096df0/3096e80 closes four controlled storage dependencies.


2026-10-04 10:38 — Canonical UID storage and composed Actor allocation

2c62c7df7 ports3094670 size,3095570 setup,3096df0 clear and3096e80 marker.
Full64-bit stride/wrapped signed capacity calculations match native; setup
false preserves unused bytes, successful two fills retain pointer rereads,
Clear's zero-count gate and32-bit row-size multiplication retained. Division
by wrapped stride+8 remains an explicit required native-fault service.

Initial fixture coverage failed because family1 and c%9==0 could never coincide;
c71da057c fixes only test selection to(c/3)%9. All compared states were exact,
failed logs retained. 61f1b2a6a restores all four original UID bodies in6000
storage roots, replacing controlled numeric answers with canonical port calls
only on the C++ side. The earlier12000 controlled-service mutation/failure
cases remain. Original2ceb actor step/ResetPool and installed UCRT intact.

Shared61f1b2a6ad3e1051096c284342baafd2a1e9b54a Linux/Windows+five testsPASS
4.18s. Native+portable direct UID each60000 size/100000 retained map roots,
460000 whole-state/result/fault checks0,14284 aliases/2565 DIV/4442 false
setups/3704 zero-count gates. Actor storage each18000 roots/108000 whole-pool/
heap/order/result/config checks0,6000 actual UID compositions,13477 failures/
8632 callback config changes/7284 active-list aliases/1796 final-null outcomes.
Two112640-capacity cases retained per path; complete Settings-derived capacity
proof remains independentlyd4bb3fd8c. Actual allocators/resource loading/other
manager storage/components/Game identity remain required; no full runtime or
Feel claim. Evidence actor-{uid/count-gate,storage-uid}. Next actual manager
lookup/release uses canonical64-bit-key lookup, never a metadataID as a pointer.


2026-10-04 10:44 — Actual asset-record lookup and retained release boundary

ca50d34f7 ports30942e0 raw UID slot/3093c20 row lookup,28a7760 asset-record
lookup and29618e0 release. Slot preserves full64-bit hash and signed wrap;
find rejects key0/null table. Manager lookup returns actual record base+row
index*stride; no AssetId cast or invented valid byte. Release uses the entry
snapshot of native debug flag, unsigned manager range, atomic decrement/
underflow undo and real last-owner vf26 followed by295f610. Out-of-range
nonnull references returntrue without decrement, as native; null/invalid
records and underflow(debug0) returnfalse. Finish callbacks stay mandatory.

Sharedca50d34f7 Linux/Windows+Actor9/9PASS9.07s. Each nativeportable resource
suite120k raw-slot/find/manager queries+80k retained releases,880k whole-
manager/storage/result/fault/ordered callback checks0. 76628 hits/17143key0/
7872DIV/7095lastowners/31645underflow inputs/22570 invalid outcomes. Last-owner
callbacks mutate resource/refcount/manager base/stride/debug before final
service snapshot; original parents and lookups stay intact. Only required
vf26/295f610 services controlled. Earlier storage/UID/Scene/pool checks retained.
No actual loading/residency/components/Game Actor/Feel claim; next2961000
acquire +295f800 producer still needs true loader/dispatch/storage services.
Source read completely, logs actor-resource; prior UID queue append conflict
will be resolved retaining peer entries before requeue.


2026-10-04 10:57 — Full native2961000 acquire orchestration

0f730c65c ports original resident/new record branches: live filter, canonical
manager/UID lookup, parent manager priority, signed record-index range, unsigned
priority minima, conditional vf23 activation, parent/origin linkage, atomic
reference increment/flags, required actual record creation, consumer table,
sequence wrap, deferred/failure/load order. No new-record extra retain or asset
ID cast. Creation295f800 and placement/storage/loader callbacks stay required.

Native event auditcd1a2efbb exposed a production error invisible in final memory:
2960500 third argument is new-record index R12d (case1=5), not zero. Corrected
67c6abab8 public contract/call; native code and oracle outputs unchanged. Failed
pins and exact first-event diagnostics retained. Shared
67c6abab8919bca0d497eca7e81a74ed7a61d997 Linux/Windows+acquire nativeportable
2/2PASS1.05s. Each50k roots/400k whole manager/parent/memory/globals/result/
callback-order checks0:37729 create/5386 activate/22697 load/5900 failed/37363
parent-manager/42857 filter/1767 sequence wrap events. Original2961000 and
UID/query helpers unpatched; required callbacks controlled and mutate key
maps, record validity/refcount/origin, parent stride, manager base/priority/
consumer aliases, warning flag/name and sequence. Previous nine Actor tests
passed on0f730c65c alongside the failing initial acquire, no unchanged repeats.

Actual295f800 record production/312af80 free slots/native UID insertion/name
ownership and resource+38/+40 placement still needed before Game live Actor.
Full295f800 source127lines and295bd70/295bdf0/30cfb30 names read. Next producer
will reuse canonical UID and required metadata/allocator services; no full
runtime/whole-set/Feel claim. Evidence actor-acquire/{event-audit,load-index}.

2026-10-04 11:08 — Native asset creation295f800 and name ownership

9464b078fd54a579c27f99269372ff2f801aa674 Linux/Windows headcheck PASS;
actor_create native/portable and Settings regression4/4PASS48.27s. Each
100k mixed roots (33334 producer, owned/borrowed setters)/900k whole manager,
record storage, output, copied strings, callback globals and ordered service
comparisons0;2550 output aliases/4626 rejections/18510 notifications/33305
owned-name deletes. The original parent295f800, setters295bd70/295bdf0 and
basename30cfb30 remain unpatched. Required free-slot/catalogue/allocator/
format/UID insertion/immediate/created callbacks are controlled and mutate
manager base/count/stride, output and ownership state at native boundaries.
Final output7bytes remain untouched. Shared basename is one implementation
for byte-identical30cfb30/30cfaf0 and Settings regressions remain exact.

Public AssetResult/CreateAssetRecord+owned/borrowed names preserve status,
reference initialization, signed free-slot index, high-water writes, parent/
origin links and publication-before-notification order. Actual free-slot
312af80, UID insertion3093650 and their retained storage producers are next;
actual catalogue/name heap/typed resource38/Scene40/loader/component startup
remain required before live Game Actor. No resource residency/Feel claim.
Evidence data/scratch/lead/game-loop/actor-create/{headcheck,checks}.log.

2026-10-04 11:16 — Full retained UID insertion3093650

d28bfa5de881f6378ae2f9bd636b72ede4e791bc Linux/Windows+UID native/portable
insertion and prior storage4/4PASS3.57s. Each90000 roots/630000 whole header,
32KiB storage, result, fault, retained row-chain and allocator-order checks0;
1765 nativeDIV/57849 growth requests/40737 releases/24326 found/3909 missing/
5101 rejected/30000 retained chains. Original3093650, bounded two-pass slot
3093e00, setup3095570 and installed UCRT memset/memcpy remain intact. Only
required heap alloc/free are controlled; callbacks change entry size/row base/
heap/count at native boundaries, recursive rehash preserves actual row copies.
Public UidInsertServices allocator remains required, no runtime fabricated pool.
Initial shared8067402a3 rejected compile: fixture Free wrapper conflicted with
actor::Free overload. Corrected wrapper name only; failed pin retained.

Actual312af80 already exists in partial cloth lift with17 unreached branches.
Requested owneranim-blend canonical shared complete helper+recipe integration
(or narrow transfer); restarted that existing roster owner for this specific
independent work after checking its own STOP, absent tmux/jobs and root stops.
No extra worker or duplicated bitmap implementation. Resource catalogue/name
heap/loader/typed38/Scene40/component startup still mandatory before Game Actor.
Logs actor-insert/release-name; no loading/live/Feel claim.

2026-10-04 11:25 — Native catalogue/name allocation and creation composition

46113ce92b7d9d32e8819779f64e6b946e28f6b6 Linux/Windows+6/6PASS5.22s.
Each native/portable newname120k/480k whole-buffer/result/fault/order0;2334DIV/
28704found/48962missing/35732allocations/40000releases. Original29673b0+
308dd70 sorted lookup and2af3e60/2af3ee0 copy/release execute intact against
actual borrowed catalogue fields and required heap boundaries. Allocator
changes source text after native extent capture; exact copied tail checked.

Creation now200k mixed roots/1.8M whole-state+order0 perpath:old100k controlled
inputs retained,additional100k restore original catalogue/name-copy/UID
insertion bodies. Public canonical APIs compose the same chain. 66667 total
producer roots/5098 output aliases/9251 rejected/36998notifications/66845
ownershipdeletes. Required free-slot/name heap/format/notification providers
still controlled; no installed catalogue registration or live resource claim.
Existing fullacquire2checks remainPASS, no further unchanged tests repeated.

Located actual ActorAssetManager vf22→28a6e30 placement:record+30DAT1,
+38model-path pointer (not a separately constructed object),+40Scene data,
+48reflection-built component index,+80 asset refs. Full161-line placement
and52-line unload28a7080 read. Native manager init28a7220/72lines allocates
0x90-byte record array and delegates2960ce0 storage; not yet hosted. Actual
reflection/component/loader/storage lifecycle remains required before Game
Actor. Next port this actual placement/unload using canonical DAT1/name
readers and required native component/ref services. No Feel promotion.
Evidence actor-names/{headcheck,checks}.log; native sources actor-asset-*.asm.

2026-10-04 11:42 — Actual Actor asset placement and retirement

4fba07d89 ports full28a6e30/28a7080/28a7150 with canonical borrowed-name
lifetime and DAT1 header search3099fa0. Both common-reader ownersanim-blend
andengine-render ACK narrow assets.h/assets.cpp transfer; existing Has/Find
now use one native sorted search, other readers untouched. Source161/52/19
lines completely read; no loader/resource/component answer substituted.
Required reflection component/asset-reference/compiled-release/allocation
services preserve live pointer/count rereads and mutation order. Scene40 and
modelpath38 point into the actual retained DAT1; version521beeb8 gate exact.

Initial4fba shared native test crashed in ReleaseReference(0): retained fixture
placed dirty, unconstructed record; allocation failure storesNULL80 while old
positive88 survives. Corrected only fixture chain8a1045de1 to initialize using
the real native/ported constructor before placement/unload, keeping all80k
seeds and direct branches. Exact GDB/failed pin retained. Shared
8a1045de157945aab949452abd62f82f5998a26b Linux/Windows+2/2PASS1.88s:each
80k/880k whole record/DAT1/component/ref/service-order checks0;31647placed/
8353rejected/13185allocations/37087refreleases/1504physics/20kretainedchains.
Additional160k deep/duplicate/missing native header queries0;actual installed
Peter+Miles ctor/place/unload8 placements/64 state/order checks0. External
component/ref services remain controlled, not actual component factories.

Three installed-reader regressions passed on4fba:msm2_assets_test,
msm2_suits_test,suit_pose_test;fixture-only change does not repeat them.
Native component29bf5a0/29bf720 and base asset storage2960ce0 fully located/read;
actual metadata registry/providers/loader/pool/component startup remain required
before Game Actor. Bitmap Init312b720 belongs anim owner; backing mandatory.
No live/reference/Feel claim. actor-assets/{native-crash.log,constructed}.


2026-10-04 11:59 — actual resource manager storage and full Actor manager initializer

Original2960ce0 storage (145-line source) now composes common bitmap::Init
312b720 and actual UID sizing/setup, sharing canonical integer bodies rather
than treating them as answers. Actual record array/stride/capacity and required
2af4460 allocator remain caller-provided. Exact unsigned wrapping/aligned
partitions, short lists, UID, three index arrays, consumer pointers, optional
0xe8-byte job storage and native class byte in each record preserve original
ordering and failure partial state. The allocator may mutate the manager.

Full28a7220 (72 lines) initializes actual default recordba9c820, allocates the
three replacement tables with live capacity rereads, allocates/clears0x90-byte
records, calls the actual per-record constructor, then full2960ce0. Replacement
NULL results remain published without premature failure, as native does. Only
record/backing failures return false. Default28a6d40 shares partial-reset fields
with constructor28a7150 but preserves its extra flag/write order. No fallback
record, AssetId cast, malloc provider or chosen resource capacity introduced.

Shared ee527b2c52d24034c4d5d3ae310475a1c0a067f8 Linux/all-targets and Windows
plugin PASS; six tests PASS6.70s: manager native+portable, prior actor storage
native+portable and ActorAsset native+portable. New each30000 storage roots/
180000 whole-state/result/order checks0:25713 success/4287 rejected/10000
mutating allocation callbacks/12907 optional jobs/six large boundary inputs/
4287 overlapping strides. Full native constructor each20000 roots/140000
whole-state/order checks0:13825 success/6175 failure/8294 successful retained
NULL replacement tables/9927 owned-default-name branches. Original whole
parents, default/name/record constructors, bitmap and alternate native UID
3094630/30954b0 remain unpatched; only mandatory alloc/free boundaries controlled.
Prior storage/ActorAsset outputs retained. Evidence actor-manager/checks.log and
exact pin Testing/Temporary/LastTest.log; no failure/tolerance correction.

Startup295dae0 fully read (249 instructions): static manager table9efd0a0 has
Actor entry at9efd0e0/class2, real manager9efbfa0, capacity pointerc143118;
initialization publishes registered managerbaa0dd0[index], class+7a and metadata
5d28df0+12*index before vf0(capacity). Scene.ActorMax is a different capacity.
Actual registered capacity/allocator/metadata/loader/component lifecycle remains
required before live Game Actor. Anim owner continues component29bf5a0/720/510.
No live frame/reference/Feel claim.


2026-10-04 12:23 — installed AssetManager configuration and Actor resource capacity

Native AssetTypeSettings constructor/default callbacks2fdfe30/2fdfd30/2fdfd10
and full AssetManagerSettings2fdfe50/2fe0880/2fdfe80 now preserve partial
writes, context+168 and two owned string clears. ClearScalarString30c9170
shares canonical string lifetime30986a0. Required context/heap remain explicit;
callbacks may mutate the retained context or second string. No chosen capacity.

SettingsSource now owns actual AssetManager9ffca60 and AssetType9ffc910 selector
data as well as Scene. It rebases nested type hashes and each enum wrapper/hash
table, validates native kinds/groups/field extents, and reads Actor.MaxCount
through both metadata field lookups. These selector prefixes are not callable
runtime DDL or a replacement for actual registered metadata initialization.
Startup295dae0's capacity pointerc143118 matches installed global AssetManager
c143090 +native Actor field offset; Scene.ActorMax configures a separate pool.

Shared67815c319a32bd9440ed155ec97ed40ae02826a1 Linux/all-targets and Windows
plugin PASS; four tests PASS48.01s. Native and portable each:60000 settings
roots/300000 whole-state/result/context/free-order checks0;8075 context calls/
7796 owned frees/10000 retained initialization/12000 NULL context cases. Each
settings input path adds16 full unedited91265B AssetManager parses, all0x170
bytes/result/6266 notices/fatal outcomes exact0 using original full parser,
nested registry/map and selector/enum/numeric bodies. Actual parsed Actor
resource count3072 differs from Scene.ActorMax112640. Prior16 full Scene parses
and whole settings regression remain positive22.16M checks0 per path. Only
required registry/context providers in this fixture; real Game hosting remains
required. Initial4d3846c20 build lacked defaults unit in portable oracle only;
CMake corrected, production unchanged. Failed build and new proof retained in
asset-settings/source and asset-settings/source-linked; no tolerance changes.

Next actual initialized resource manager→record→placement→creation→Actor pool
composition, with canonical bitmap/components rather than answer stubs. Actual
metadata class-table/factory, heap/reference providers, startup and clock still
required before native Game Actor; no live frame/Feel claim.


2026-10-04 15:50 — Actor asset reference placement/lifetime, resumed saved proof

Complete2964f50/2964de0 (79/48 instructions) in actor/references.cpp. Ordinary
references require high bit, actual ManagerByKind295d6f0, and exclusion of native
manager identities9f9ace0/9f103f0. Success retains manager, acquired record and
its live ID after publication; failure clears id/record/manager in native order.
Bundle IDs have top bytee0, require global9f740e8 ready4 and actual2d54400 entry,
then2965440/29655c0. Bundle success keeps authored id only. Destruction releases
ordinary records only when their complete retained identity still matches. All
manager/bundle/record providers remain explicit; no guessed loader result.

Saved pre-shutdown65f2c0ee6c72eb46ea3517be46f8680623e68d43 Linux/Windows and
four reference/resource tests PASS2.13s. Nativeportable each150000 roots/600000
whole-memory/result/provider-order checks0:15586 bundle/28849 ordinary acquire/
59684 failed/46613 release/15751 stale/no-release/16254 overlapping references/
50000 retained chains. Original parents unpatched, only required services
controlled and allowed to mutate reference, record and bundle global. Prior
resource200000 roots/880000 checks0 preserved. Saved PID3245251 dead after
reboot; build/test exits0 read, no unchanged job restarted.

New shared ece517006ef2a61d79ad1e0f60b796c6dddeafd0 Linux/Windows and both
acquire tests PASS1.16s. Each adds20000 complete reference→original acquire→
original UID/record lookup→original release chains/160000 full-manager/memory/
globals/ordered checks0,16067 successes/2284 last-owner calls/2858 stale probes.
Second destruction retains the native cleared-state edge. Whole2961000/29618e0
and numeric helpers stay unpatched; only existing creation/loader/manager/
last-owner providers controlled. Prior50000 acquire roots/400000 checks0 and
inputs retained. Actual bundle loader/type mapping/heap/metadata startup still
required. Logs actor-references and actor-references/composition; no new image/
live Actor/Feel claim. Initial fixture Acquire name ambiguity corrected before
commit/syntax; production unchanged.

2026-10-04 16:14 — permanent allocation below Actor manager

Actor storage wrapper2af4460 (5 instructions) calls permanent linear3131670
(86 instructions), while owned name/replacement2af3e10/ee0 uses TLSF. Added
complete linear allocate and commit3131a10 (48) to canonical settings/heap.cpp;
actual page sizes837c948/837c938 and unknown-name asset remain required inputs.
Signed alignment/min/max, unsigned wrapped rounding/capacity, DIV fault,
mutable commit count and native log/failure call order retained. Commit3133f50,
allocation-failure callback+40 and exhausted-log307e3b0 remain explicit services.
No backing allocation/reserve default or real Game heap startup claim.

Shared2bfd2656310ea5261f224979779a4dd4a79b001a Linux/Windows and both direct
native/portable tests PASS0.88s. Each120000 roots/192000 retained operations/
1344000 whole-header/log/page/result/fault/order comparisons0;86257 successes/
94924 rejected/10819 DIV faults/51367 commit calls/71473 failure callbacks/
3774 log exhaustions/48296 negative log indices/24000 retained chains. Original
3131670/3131a10/2af4460 bodies unpatched, required platform/observer services
may mutate current/base/log/count/flags/page state. No tolerance/output masking.

New shared7eb99b731ea8fa9f5dc484aceeecb280655be6a5 Linux/Windows+4/4PASS3.42s
retains direct proof and adds each20000 original complete ActorManager→
original permanent wrapper→original linear allocate/commit constructor chains/
180000 whole-memory/default/header/log/result/order comparisons0;11029 success/
8971 rejected/9677 commit-enabled. Prior30000 storage/180000 and20000 manager/
140000 inputs/RNG/counts unchanged. Authored log purpose string bytes compared
across PE .rdata and C++ literal addresses; every other log byte exact. Separate
owned-replacement/name allocator still required and controlled; platform commit
remains required. Actual manager capacity/settings available, but native heap
initialization/backing, class/registry/startup/Actor/clock hosting still required.
Logs linear-heap/{checks,headcheck}.log and linear-heap/composition. No images/
live Actor/Feel claim. Next native permanent heap initializer and configured
manager/resource→Create→Place→BuildCreation→Actor pool composition.

2026-10-04 16:26 — permanent heap initialization and teardown

Complete3131ab0 (134 instructions)/3131960 (46) added to the same canonical
heap unit. Alignment rounds to power-of-two after signed64 minimum then32-bit
truncation; reserve/initial-commit counts wrap as native. Failed reserve calls
original teardown; failed commit uses the same ordered release/partial clear.
Decommit success rereads base before release, preserves selected page despite
callback mutations, and clears only native fields; retained callback+40 remains.
Actual page sizes and Reserve/Commit/Decommit/Release are required services.
Full2af3fa0 startup source read: actual first call reserves0x7fc00000 with
large-page byte1/alignment8/InitAllocator. This is a native startup argument,
not a chosen Scene/resource count or a backed live heap. Multiheap startup
settings/configured backend/type registry remain required.

Shareda245b64dd66cc429808e0f62a653889e1c1a1aec Linux/Windows+4/4PASS3.99s.
Each appends80000 lifecycle roots/640000 full-header/log/page/result/fault/order
checks0:44790 initialized/8395 DIV faults/40000 teardown cases/47991 nonzero
initial-commit inputs/53332 reserves/20697 decommits/30071 releases/20000 actual
startup argument tuples. Original3131ab0/3131960 plus allocate/commit parents
remain intact; only platform/log/failure services controlled, including state
mutations. Prior120000 allocation roots/1.344M checks and all50000+20000
manager/storage inputs unchanged. Evidence linear-heap/lifecycle. No new image/
live Actor/startup/Feel claim. Next reuse312cc30 port for native312cb60 DDL
configuration path, then actual configured manager/resource/Actor composition.

2026-10-04 16:42 — DDL fallback heap reuses canonical constructor

Complete312cb60/312d3b0 sources read. The null-memory path of existing
InitializeHeap312cc30 has the same reserve/mode/limit/critical-section/backend/
snapshot behavior; reuse it rather than introduce a duplicate constructor.
Header documents this checked binding for ContextLifecycleEnv.ConfigureHeap.
Actual platform identity, critical section and backend providers remain required.

Shared70b42dba805062ae934917062ad15d7245195903 Linux/Windows+settings2/2PASS
45.52s. Each adds20000 original configure→original constructor roots/140000
whole-heap+guards+memory+metadata+types+globals+ordered-service checks0,5001
failures/17022 reserves. Original312cb60/312d3b0 bodies unpatched, lower OS/backend
services controlled as prior oracle. New test group restores prior RNG and all
retained fixture/provider state before existing TLSF/heap checks. All prior
200000 heap roots,10000 TLSF roots and28000 whole allocation cases retain prior
inputs; combined settings tests still pass. No duplicate port/API or actual
Context/heap startup claim. Logs heap-configure/{headcheck,checks}.log.

Next actual configured heap312c7b0 and native manager/resource/Actor startup;
permanent platform backing requested from engine-render, not a literal capacity
or emulated successful allocation. Graph actor identity/time plus actual world
producers remain prerequisites for audio/cloth and Game integration.

2026-10-04 17:06 — native virtual page wrappers and original heap composition

Complete31341e0/3133f50/3134020/3134190 source read. Canonical heap unit now
ports wrapped64 page multiplication, protection flags, exact commit-address
equality (including NULL==NULL), signed32 OS BOOL success, low32 diagnostic
sizes, LastError only on failed reserve/free and native unused-name arguments.
PageMemoryEnv requires actual AllocateVirtual/FreeVirtual/LastError and typed
diagnostics. No OS implementation or allocator substitute lives in the port.

Shared2712a72662448a7f530937da2702a109953103e5 Linux/Windows+2/2PASS1.06s.
Nativeportable each100000 direct roots+2000 original Init→Allocate→Destroy→
original platform→OS chains/816000 whole-state/result/allocation/import/order
checks0. 40250 failures/2500 NULL-equality cases/45435 wrapped products, every
wrapper has success+failure coverage. Original wrappers restored in oracle; only
OS imports and diagnostic boundary replaced. All prior200000 roots and retained
operations/counts unchanged. Logs linear-heap/pages/{headcheck,checks}.log.

Installed837c948/837c938 both4096 and PE .rdata characteristics40000040:
all found direct/absolute xrefs read, no stores/address registration. Earlier
board64k/writable-field inferences corrected. Values remain explicit inputs
while actual startup is bound. Engine-render PlatformMemory actual backing
b8bacba69 positive independently; next adapter owns guest flags/diagnostics
and canonical heap calls, platform owner retains OS implementation. Actual
configured manager/resource/Actor/time/Game remains required; no live/Feel.

2026-10-04 17:24 — Dodge reuses canonical Component constructor

Anim-blend's published Construct29ba280/2d695d0 now replaces four duplicated
base-prefix writes in DodgeManagerConstruct1084130. Native metadata validation
and remaining manager writes untouched; no component implementation copy.
Shared175f8f0fbce33ca77070ac67c63823eca6f6bd25 Linux/Windows+dodge_binding
1/1PASS2.03s:8072266 checks0,including original100000 full manager+100000 packed
target constructor guards/4000030. Existing initialization/lifecycle/mutable
terminal-service cases retained. Actual Actor/cache/metadata providers remain
required. Evidence game-loop/dodge-component/{headcheck,checks}.log.

2026-10-04 17:31 — real portable memory binding for native heap services

engine/src/game/msm2_memory.{h,cpp} owns guest flags/error adaptation and
delegates all backing to renderer's sole PlatformMemory owner. Native page
quantum and diagnostic/failure callback provider are required. Physical host
page incompatibility and unported raw allocation types stop explicitly; native
reserve/commit/free flags are supported, including NULL commits, address
rounding and whole-reservation decommit via owner's reservationBytes query.
Actual OS errors retain numeric value/category per thread across successful
calls; portable diagnostics do not claim Win32 error-number equivalence.
VirtualAlloc/VirtualFree contract checked against Microsoft memoryapi docs.

Shared7b83d61451acad9ca0c7996501e6a964d4d41c13 Linux/Windows+2/2PASS2.42s:
MSM2 actual backing64 original/runtime InitAllocator chains/7039447 field/
offset/payload/error checks0,7008256 real payload bytes. Original3131ab0/
3131670/3131960 and four3134* wrappers intact, only OS imports+diagnostic bound
to actual runtime provider. Independently owned reservations normalize ONLY
base field+8; all other bytes exact, allocations compared by offset. NativeOS
1671 allocations/129 frees/5 errors. Original protection/default-name failure,
unaligned commit, whole-reservation decommit, zero-recommit and thread error
cases positive. Canonical platform_memory_test passed separately. Physical
page4096 queried from host in fixture, not supplied as Game-ready state.
Logs physical-memory/{headcheck,checks}.log; actual manager/config/component/
resource/time/Game hosting still pending, no live Actor or Feel claim.

2026-10-04 17:40 — actual MemoryConfig budget lookup

MemoryBudget30f7cc0 searches initializedc1c4858 array/count32B rows using
canonical NameHash, then original316cb90 relative-data reread. Common
msm2::RelativeData3098730 preserves full64 sign test and CDQE low32 relative
offset; raw arbitrary pointers are compared without dereference in oracle.
Actual settings/profile/array producer is still required, no budget literal.

Shared785fdbc57c9c7f9369fa1188406dbc64b9d6c656 Linux/Windows+4/4PASS1.78s.
Nativeportable each100000 budget roots/300000 whole-array/result/reference
checks0 +100000 full-width raw reference returns0. Original CRC/relative-data/
index helper and budget parent all intact, no service patch. Duplicates select
first match; signed nonpositive counts, missing names, random64 values and both
absolute/relative arrays covered. Existing linear200000 roots unchanged.
Logs heap-budget/{headcheck,checks}.log. Next configured312c7b0 orchestration
with required actual backend/bookkeeping/pool/profile providers.

2026-10-04 18:05 — configured heap and full bookkeeping parent

InitializeConfiguredHeap312c7b0 now composes actual named MemoryBudget,
native percentage rounding and small-block fraction conversion, cached size
count and live config rereads, tracking selection and required pool service.
InitializeHeapWithBookkeeping312d3b0 preserves the full pointer passed in R9;
non-NULL bookkeeping selects native mode2. Existing plain InitializeHeap uses
the same field/backend/snapshot body, with its HeapEnv contract unchanged.
Backend, bookkeeping allocation, pool31323b0, profile and thread providers
remain explicit; this does not create a Game Actor or install a heap profile.

Shared ed4c5e743b004307d73146a2610c3d6a2805f425 Linux/Windows builds and
configured_heap_oracle/portable + settings_input_oracle/portable4/4PASS48.00s.
Each new path60000 configured+40000 bookkeeping roots/600000 whole heap,
config, pool, state and ordered service checks0;88112 success/11888 failure,
30000 percentages/20000 non-NULL bookkeeping bodies/19958 pool calls.
Original configured/initialize/MemoryBudget/CRC/reference parents remain intact;
only mandatory backend/pool/allocator/platform services are controlled. Both
MXCSR modes and callback-mutated config covered. Shared-body refactor retains
all prior settings tests and their original input/RNG sequences unchanged.
Evidence game-loop/configured-heap/{headcheck,checks}.log. Native multiheap
startup, actual profile/registered metadata/component/Actor/time/Game pending.

2026-10-04 18:18 — actual heap backing and native mode1 physical chains

Complete312bfa0 page rounding/protection/output gates and312c3e0 release now
reuse canonical heap functions. AllocateMemoryPages3133e00 composes existing
Reserve/Commit/Release, including failed-commit rollback without an extra error
query. Release3134090 is byte-identical in behavior to3134190, so no duplicate
port/API was added. Native heap argument and selected free page/name are unused.
Required actual small/large quanta and OS/diagnostic services stay explicit.

Shared6929c938760488af2a822663a1e62c6e8126161e Linux/Windows+6/6PASS5.17s:
new nativeportable each160000 roots/960000 output/page/error/import-order0,
5599 original DIV faults/8000 output aliases/33029 failed-commit rollbacks.
Original backing/platform parents remain intact; only OS imports+diagnostic
are controlled. Callback-mutated page sources, names/output words, signed BOOL,
NULL gates, protection priorities and wrapped products remain compared exactly.
Prior linear nativeportable/platform regression retained.

Msm2Memory now implements HeapBackingEnv over the sole owned PlatformMemory;
caller supplies both native quanta and mandatory arena diagnostic service.
Actual original mode1 Init/Allocate/Free/Destroy→original backing/platform→OS
chains64 vs portable API64 compare10560 whole heap/offset/size/payload checks0,
1560064 real payload bytes/704 reuse frees. Only three owned pointer fields are
normalized across independent physical reservations; remaining header bytes and
allocation offsets/sizes/payloads match. Original UCRT memset remains native.
Prior64 InitAllocator physical chains7039447/7008256 bytes unchanged. Logs
heap-backing/{headcheck,checks}.log. Actual authored profile/pool/settings/type/
component/Actor/time/Game startup remains open; no live Actor or Feel claim.

2026-10-04 19:17 — actual Actor settings synchronization

PlatformSync supplies native3083310/3083150/3083340/30836f0 with real
recursive OS locks and actual range-checked native32 thread identities. Section
addresses key provider-owned opaque OS state. No sampled or synthetic ID is
used. This enables the actual SettingsHeap adapter; it does not create an Actor.

Shared619ac7aa33e895a620e58cc86f20a2f25566ead0 Linux/Windows builds PASS;
platform_sync_test1/1PASS0.39s. Original four game thunks retain their bodies and
call the provider through OS imports. Four real workers perform48000 protected
updates/checksum120000; recursive exclusion, distinct kernel IDs, held-section
delete rejection and address reuse pass. Initial failed test used uppercase DLL
keys despite PeImage's lowercase map and stopped before comparison; the fixture
lookup alone was corrected. Failed evidence runtime-sync retained; changed
proof game-loop/runtime-sync-import. Msm2Heap runtime consumer stays vehicle-owned;
lead next binds settings bootstrap/registered inputs to real allocations.

2026-10-04 19:44 — Actor settings runtime consumer

Msm2Settings composes checked installed4-container registration,7-type registry,
InitializeSystem/Bootstrap/fullstream Parser and mutable Limits allocation
over Msm2Heap. All native descriptor object/metadata/name pointers are owned
and rebased from installed data; callback identities dispatch only to checked
C++defaults. Actual capacities/budgets come from parsed metadata, no literals.
This Actor-only scope preserves parser notices for other settings containers;
it is not the whole engine settings registry. Runtime Context/alias/copy/module/
teardown services remain required. Shared4828a864b Linux/Windows build PASS;
actual real-backing startup/original comparison transferredphysics-runtime.
No live Actor/playable promotion. Lead continues resource/creation/pool consumer.

2026-10-04 20:01 — resource-manager constructor before actual acquisition

Existing InitializeActorAssetManager assumed native24ec80 static-manager fields.
Complete constructor now composes canonical30932d0 UID ctor and retains all other
header bytes; actual vtable/immediate/destructor/initializer-scope identities and
CRT destructor registration remain required. Native28a74a0 is a complete AL=1
leaf with no argument reads; its true result is implemented from source.
Shared56fc10723ec950a470200e0de6d046c71b413e8c Linux/Windows+new2/2PASS0.68s.
Each nativeportable20000 original UID roots+5000 intact manager roots/100000
whole-state/result/registration-order checks0,5000 immediate results0. Only
caller-home-slot address is normalized across independent call stacks. Original
parent/UID/immediate instructions unchanged; mandatory CRT registration controlled.
Evidence actor-manager-static. This supplies actual resource-manager construction
for lead's pending Actor consumer; no Game Actor or playable promotion.

2026-10-04 20:26 — actual settings startup consumed by Game

Game now owns Msm2SettingsHost, initializes full installed Actor-scope settings
 before creating GraphSwingAnim, and keeps the heap/context owner alive through
Game teardown. Runtime source capacities/budgets are ready for native resource
creation. Actual manager-backed Actor is still absent; no playable promotion.
Shared1ad98e877 Linux/WindowsPASS, preserved unseeded1160-row pad Peter/Miles
rc0/playing1160 each. Peter's12 motion/state columns match old trace exactly.
Miles oldtrace307 differences start at lateStop1051; same exact script against
immediateparent6d83f3b49 has0 differences over all1160 rows/12columns, so this
startup change preserves behavior. Both reachJump/Fall/Swing/upright landing
andresumeground movement; headless only, no image/Feel claim.
Evidence game-loop/settings-game with exactarguments/hash/source/columns;
parent run isolated the saved baseline's older implementation. No unchanged
fullsuite repeat. Next actual resource allocator gate: checked Actor manager
AllocateReplacement2af3e10 requires real DynamicHeapbd523b0; normal memory
startup2af3fa0 source actor-permanent-boot.asm, narrow runtime transfer requested
vehicle owner. Class/DDL producers available, actor creation/pool/component
activation remain required.

2026-10-04 20:58 — actual descriptor registration for Actor resource startup

The resource consumer now has the original295dae0 registration step
295db20..295dbb1 and live KeepLoaded policy295dc2f..295dd85. All25 mutable
32-byte installed descriptors are walked with the caller mask; kind and
manager publication, descriptions, vf0 callback/capacity and success byte are
read/written at native points. Failure returns its descriptor index. Parent
FP/loader policy, diagnostics and worker startup remain required separately;
this is not a claim that whole295dae0 or Actor/Game creation has completed.
Shared99690a659 Linux/Windows+2/2PASS0.90s. Each nativeportable adds12000
original25-entry roots/79684 whole-state/result/order checks0,4316 failures,
388 empty masks,11612 positive roots and27272 config aliases. Existing25000
UID/constructor roots/100000 checks0 remain unchanged. Only manager vf0 is
controlled for the new descriptor test; registration/policy instructions intact.
First3a1a fixture hung because the cropped step wrote RBP, omitted from my
trampoline clobbers. Stopped only owned PIDs, retained original logs and parent
GDB trace; corrected fixture preserves RBP and source port is unchanged.
Evidence game-loop/actor-manager-register{-rbp}; no unchanged fullsuite repeat.
Vehicle owns actual DynamicHeap stage; physics owns required native pool. Lead
continues real manager/Create/Place/BuildCreation/Pool consumer after those
providers publish. No captured manager, chosen capacity/budget or Actor ID.

2026-10-04 21:50 — actual registered resource storage and pending records

Game now constructs real authored SettingsHost→ActorHeaps→ActorResources.
The actual installed Actor descriptor supplies capacity3072, kind2, native
manager vtable and retained initializer/destructor identities. Heap storage
is produced by the checked Dynamic/permanent startup, not a captured manager
or chosen capacity. Shared3db86c3b7 Linux/Windows passed; unchanged unseeded
Peter and Miles1160-row inputs each rc0/playing1160 and all13 motion/state
columns exactly match the saved settings-game run. No images rerun.

New Create/record/discard methods consume canonical295f800/UID/bitmap/name
ports and physics98fd active Cancel/Remove/FreeBase. Actual path names allocate
from DynamicHeap. The native status2 remains pending; no loaded flags,
Actor ID or activation are fabricated. PE TLS directory8ce1380/90639f0..9063b55
provides actual profile defaults, owned per host thread with native null
substitutions. Pending records have no asset backing allocation, so canonical
FreeHeap's null path precedes backend reads; nonzero backing/loaded release
still require the actual asset heaps/unload providers. Cold missing name
catalogue preserves native description fallback; a populated catalogue
requires its real loader. No alternate resource path or ID-pointer cast.

Shared dab1e81c7 Linux/Windows +msm2_actor_resources_test1/1PASS0.03s verifies
actual installed Peter/Miles DAT1 version/components,16 Create/discard cycles,
manager-backed identity/ref/status/name bytes,UID removal,bitmap slot reuse
and manager shutdown with a final owned pending record. This is runtime
resource proof, not a real Actor/playable/Feel result. ComponentRegistry normal
scratch startup/placement, loaded asset completion, Actor Pool activation and
live graph binding remain next. Source6a97c9511 queued. Evidence
data/scratch/lead/game-loop/actor-resources-{game,create}/{headcheck,checks}.log.

2026-10-04 22:32 — actual Engine settings, Scratch and registry in Game

Game now constructs the fifth native Engine settings container from installed
metadata/defaults and whole91265B text parsing. ScratchSize/Persistent fields
are read from that actual object; DebugScratch comes from authored Allocator.
Normal backing is borrowed InitAllocator storage, debug backing uses real page
reservations. Actual PE module TLS+b0 supplies thread identity; explicit main
registration preserves native counter/query behavior and per-host-thread TLS.
Worker selection still requires its real scheduler/table instead of a fallback.
Game then initializes actual29-class ComponentRegistry over normal Scratch.

Shared6bf557e07 Linux/Windows passed. Settings/Scratch/resource/registry4/4PASS
1.13s: Settings213 checks/93964 bytes/38 strings0; new intact original configured
Scratch/module TLS/scopes/capacity +actual registry97 checks0; prior resource411
and registry209 unchanged. The native Scratch startup test skips unrelated heap
stages only; original allocator/Dynamic/Scratch bodies use independent physical
OS mappings. One missing strings.h test include caused first compile failure;
failed source/log retained, production unchanged.

Same unseeded1160-row Peter and Miles playable.pad each rc0/playing1160; all13
motion/state columns exactly match prior actor-resources-game baseline. This
removes normal Scratch/registry startup prerequisites in Game, not real Actor
loading/activation. Actual BODY references are50 Peter/38 Miles; model kind
A4070B70 maps native manager9F16630 and needs its real resource load producer.
No loaded status/Actor identity or captured manager seed. No images/Feel claim.
Evidence data/scratch/lead/game-loop/actor-scratch/{header-fix,game} and
actor-ref-inventory.log. Next actual resource completion→Place→Actor creation.


2026-10-04 22:58 — actual archive availability for native Acquire

Source24b25007b/42fc26a91 published9366e7698/946763996. Shared17fd0a447
Linux/Windows +archive_lookup native/portable and retained actor_acquire
native/portable4/4PASS2.64s. Each archive path210373 checks0 across60000
signed-span/independent installedTOC trials,2543 positive/57547 absent and90
actual BODY+hero positives (88 authored references,2 Actor assets). Original
2a43bb0/2a40e10/308dd70 plus both language getters retain whole-body guards.
Canonical signed-stride name search is shared, not copied. Lookup language/
flags3 order and live primary/secondary/localizedID reads match the parent.

Existing Acquire inputs unchanged: each50000 roots/400000 whole-manager,
memory/globals/result/order checks0 plus20000 actual reference→acquire chains/
160000 checks0 including2284 lastowners/2858 stale references/doubleDestroy.
Only misleading service names were corrected to CanLoad/QueueLoad/LoadFailure;
LoadFailure retains native R8 record index into vf17. No fixture/schema relaxed.
First a50b hot-header actor-namespace exposure broke an existing graph fixture
name. Owned archive fault interface was isolated in assets namespace; no peer
fixture/source edits. Failed build/syntax evidence retained.

Actual runtime languages/locale, queue/completion, asset backing heaps and
Model manager defaults/GPU providers remain required before real Actor loading.
This removes an archive lookup prerequisite; Game still has no loaded Actor or
native Actor identity. No images/Feel claim. Evidence
 data/scratch/lead/game-loop/archive-lookup/header-fix/{headcheck,tests}.log
and shared17fd Testing/Temporary/LastTest.log. Concrete next blockers transferred:
Vehicle actual mode4 AssetHeap wrappers, Character physical private-heap,
Physics actual DAT1/load/queue/failure, Renderer Model default/GPU producers,
Anim actual RenderSettings source; lead owns their runtime composition.


2026-10-04 23:10 — owned Actor Acquire and complete answer coverage reporting

Normal Actor resource consumer243bb8938 published48d6ecd65; shared Linux/
Windows+msm2_actor_resources_test1/1PASS0.02s,442 runtime checks0. Existing16
Create/discard lifetimes are retained. Added actual installed Peter/Miles BODY
Acquire→availability→native c0 queue→resident reacquire→cancel/discard checks,
real UID/bitmap/owned names/priority sequence/refcounts and '*' deferred path.
The caller supplies Archives and ArchiveLanguageState explicitly. Actual parsed
AssetManager warning storage and installed filter/sequence are retained; no
implicit language or loaded state/Actor identity. Future live locale startup
must use295dae0's authored language setters, not the test's cold fixture.

Physics completion writer identified at whole29606f0→2960330; LoadAssetRecord
returns4/5 but never publishes ready state. The completed load/DAT1/queue/failure
API482576 checks0 perpath is reused; the same Physics owner now owns complete
HandleLoad/state producer. Actual AssetHeap mode4 wrappers and physicalheap,
Render container and Model default/GPU providers remain the runtime blockers.

Harness23:03 transferred answer_diff missing-hook reader. Sourcee23f84c7b
shared Linux/Windows passed. Both exact frozen15ab matched-host/standalone files
now print available tracker/hunter/InitAnim/Zip/Jump comparisons to the end:
6 missing-hook coverage failures each,18027 host/18305 standalone numerical
differences; both rc1 instead of abort134 on tm_pointlaunch. Existing tolerances,
frame pairing, raw fields and first differences are unchanged. Missing children
are explicit unavailable coverage; absent roots are skipped without answers.
All numeric differences also contribute rc1. No defaults or acceptance claim.

Controlled scratch-only reflink of the same reference adds only a zero-call
launch hook definition: absence6 becomes coverage5, recorded launch0 explicit,
available tracker/hunter output byte-identical and rc1 retained. Original source
and answer files untouched. Unreadable/size/schema errors still fail normally.
Evidence scratch/lead/game-loop/actor-acquire-runtime and answer-coverage
{headcheck,host,standalone,controls,captured-zero-launch}.log. No game/render
rerun. Returned available first differences to Harness/Host owners.


## 2026-10-04 23:27 — actual sixth settings container and Asset/device startup

Game's reached Model manager needs Render's authored GPU inputs before any BODY
load. Msm2Settings now registers the actual Render container a002608/metadata
a000690 plus owned Vector2/3 selectors; constructor/init/reset/clear use canonical
ported callbacks and retain title/context/mask lifetime. Public render(),
renderEnable() and modelSubsetGpuRegistrySize() read the real parsed object.
No enabled/capacity replacement is supplied. Shared d6581b66f7b9eedd1d7ee8b6ac2bdc421c9301f6
Linux/all targets + Windows plugin PASS. Original embedded Bootstrap, registered
initializer/parser and independent physical TLSF heaps remain intact in the
runtime test: 221 whole-state/string/budget checks, 94696 bytes, 39 strings,
0 differences; prior five containers retained. Settings/Scratch/registry/resources
4/4 PASS1.13s. Same 1160-row Peter and Miles scripts each rc0/playing1160,
13 motion/state columns identical to actor-resources-game. Logs
`data/scratch/lead/game-loop/actor-render-settings/{headcheck,tests}.log`,
`game/checks.log` and per-hero invocation/check JSON.

Game now calls the published actual Small/Large AssetHeap startup immediately
after Scratch, then owns GraphicsDevice before resource managers/scene, including
headless simulation. Renderer borrows this same physical device and dies before
it. Resource FreeBase delegates to initialized ActorHeaps::releaseAsset; the
old copied cold heap/range twins are removed. Shared
931c4d936e5f71c0aaec4e84014f98e4af643e32 Linux/Windows PASS, affected
Settings/AssetHeap/resources3/3 PASS0.72s. Vehicle's broader retained suite first
failed its obsolete negative guard for now-ported mode4 Size, not a numerical
difference; Vehicle preserves/fixes that guard separately.

Actual Game Peter/Miles1160 frames each rc0/playing1160 and the same13 numerical
columns0 differences, now using real private Asset heaps plus the shared device.
Four PNGs per hero at rows0/300/600/900; same-frame native draw10/13, native pose
source and positive actual played class/weight pass. Viewed eight-frame
`data/scratch/lead/game-loop/actor-asset-device/game/sheet.jpg`: both heroes stand,
crouch for charge, jump high over the plaza, then stand on the pavement after
landing. No Vulkan errors in run logs. Initial scratch sheet assertion used
`msm2_native` instead of the documented CSV value `msm2_native_pose`; corrected
only the scratch reader, outputs untouched. All logs, invocations and checks in
`actor-asset-device/`. This is diagnostic integration, not matched-reference or
Feel acceptance. Game still has no loaded resource-backed Actor.

Next actual blockers remain Model GPU resource/cache/default geometry services
(renderer + narrowly transferred Physics CPU allocation), authored archive
language setters (character-audio transfer), and normal load-job/Place/completion
consumer. Completion17a389's canonical state4 writer is delivered; no manual
loaded status, captured Actor identity, disabled GPU or cold locale substitute.


## 2026-10-04 23:49 — native queue and normal archive-language consumer

AssetManagerBase2961410 is ported as GatherAssetLoads with live admission and
sequence references, exact mutable queue/count rereads, EventBank/localization
identity gates, aliased output stores and native EventBank post-decrement.
Actual requests retain authored kind/index/padding, timestamps and negative
consumer records; no load job, loaded status or Actor is synthesized. Original
parent0x2be/hashba4668da5eb693a5 remains intact in the native wrapper oracle.
First shared3fa3513b0 pin faulted before comparison: a controlled getter reduced
c0 to0 then the original EventBank decrement wrapped toFFFF. GDB trial38 proved
that invalid fixture extent. Only the fixture retains at least1 before that
decrement; unchanged40k RNG inputs and production parent remain. First logs and
cores remain in asset-queue/. Final shared00dd84931008e496a565b563566a6403ba8d3d52
Linux/all-targets +WindowsPASS; each native/portable40k original roots/240004
whole-state/order checks0,33563 emissions/11816 retained queues/4445 empty
roots/5660 output aliases/168262 getter calls. Identity getters remain mandatory.
Native cold admissionbaa0ee4=0 is retained; no caller for2961d80 is yet proven.

Game now owns ArchiveLanguages and applies actual AssetManager authored Audio
then Text selectors before resource startup. The resource test retains its cold
locale case and adds actual parsed-locale Acquire of both BODY assets, UID and
queue identity/refcount/null placed-data checks and normal teardown:457 checks0.
Queue2+resource1 =3/3PASS0.92s on the same shared00dd pin. Same unseeded Game
Peter/Miles1160rows each rc0/playing1160, all13 motion/state columns identical to
actor-resources-game; no repeated images for this startup-only change. Logs
actor-language-runtime/{headcheck,tests}.log and game/{checks.log,per-hero
invocation/check JSON}. Current native graph/render is diagnostic, not a loaded
resource-backed Actor or Feel acceptance. Next bind actual identity producers,
queue/FileSystem load jobs and canonical Place/completion; Model manager's real
GPU/default geometry services remain assigned to Renderer/Vehicle.


## 2026-10-05 00:21 — actual manager update and physical runtime consumer

Full295e1e0 now counts the25 live registered managers before scratch begins,
allocates native byte extents, rereads the registry during2961410 gathers,
initializes the exact loader request fields and submits before scope teardown.
Native loader return is ignored. Intact parent+intact queue composition oracle
keeps scratch/identity/loader boundaries explicit, including callback registry
mutations and request/array ordering. Shared81acc9257e0c86ec2cdd9cee819748e85eb5e270
Linux/Windows+newupdate2/oldqueue2=4/4PASS3.17s. Each5000 original parents/
496529 whole-state/order/typed-request checks0,10000 submissions/324 empty/2340
registry changes/375292 identity calls. Both native source hashes retained.

Msm2ActorResources now owns actual installed queue identities and cold admission
byte and delegates update through caller-owned real Msm2ActorScratch scopes.
The loader is a required submission service. Existing component scratch scopes
delegate to the same overloads; no second allocator. First73bc shared link
failed because the resource library lacked its new scratch dependency; corrected
CMake link only, failed log retained. Shared34a4ca8c9a10f552fdf0705fafd974275de563ed
Linux/Windows+update2/resources/Scratch=4/4PASS2.79s; eachupdate4965290, resource
482 checks0, intact actual Scratch startup97 checks0. Two actual BODY Acquire
records remain pending2 under real cold admission0, submit0 requests twice,
preserve manager bytes and restore physical scratch front/scope counters. This
uses a labeled loader observer, no loaded buffers/results/Actor substitution.
Same unseeded1160-row Peter/Miles Game eachrc0/playing1160/all13motion-state
columns0diff after installed identity owner lifetime change. No new images.
Evidence asset-update/{headcheck,tests}.log, runtime/linked/{headcheck,tests}.log
and game/{checks.log,per-hero invocation/check JSON}.

Cold admission producer2961d80 has no confirmed E8/E9/RIP reference or absolute
VA64/RVA32 literal in any installed section; only its8B writer and queue reader
reference baa0ee4. Data-reference scan of the flag is also empty. Preserve0,
never choose1. Source audits saved actor-admission-{references,data-references}
logs and actor-loader-request-source.asm. Fullnormal frame295f010 calls
295e540→2966760 priority query before this submission, then canonical29606f0
completion; sources saved actor-blocking-{loader,startup-caller}-source.asm.
Normal loader/worker/commit/time and Model GPU/default services remain required.
Physics2a42210 parent proof delivered55bed216k0 each; runtime binding follows
actual provider initialization. No loadedActor or Feel promotion.

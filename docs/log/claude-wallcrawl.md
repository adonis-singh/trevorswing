# claude-wallcrawl: wall crawl and HeroStateScaledAnimToLedge to "ported (tests verified; Feel pending)"

## Handoff

- Worktree data/worktrees/claude-wallcrawl, branch claude-wallcrawl. No game lock held.
- Done: HeroStateWallCrawlPerch + PerchLocal + TM +0x570/+0x590 + WallCrawlPerchClearanceChecker ported with the exe
  oracle `wallcrawl_perch_oracle` (port/wallcrawl/perch.cpp, msm2/wallcrawl_perch.h).
- Perch port merged (c59b149e5). Perch hosted (HostWallCrawl State::Perch; wallcrawl_host 53/53).
- Open on Perch: the jumps off it (+0x2d8 / +0x2e0, jump type 0x19) need an AirTuning kind 0x19 (airtuning.py from
  testset/swing_hang frame 2124 + HeroTraversalConfig's type 0x19 configs; air.h/air.cpp are claude-answers' area).

## Log

### 10-05 Perch
- Found what kept the row partial: crawl Idle's TM +0x570 0x11257f0 -> +0x590 0x1125d20 requests
  HeroStateWallCrawlPerch after 8 s idle on any wall (.data 0x99e8374 = 1, 0x99e8370 = 8.0). swing_hang shows it:
  Idle at frame 1892 (62.80 s), Perch at 2084 (70.82 s), Jump on A at 2124. The doc had only the stealth prompt
  route. ToZip is requested only from the tunnel slot +0x450 (no WebTunnel actors in LS): unreachable.
- Ported Perch shared (OnEnter 0x13ef880, setup 0x13f04c0, feet 0x13f00a0, batch A 0x13f10c0, batch B, pre-update
  0x13f0f30, done 0x13f0030, OnExit 0x13efbc0), PerchLocal (OnEnter 0x13f19f0, CheckTransitions 0x13f2080, batch A
  0x13f27d0 + aim 0x13f2de0, batch B 0x13f28c0, camera callback 0x13f2bd0, line 0x13f2d80, OnExit 0x13f2670),
  +0x570 (with 0x1137db0), +0x590 (request 0x13efea0 / 0x13db530) and the clearance checker 0x13f1700.
- wallcrawl_perch_oracle (seed 7): 100,000 state cases / 800,572 steps and 100,000 transition cases, 0 mismatches;
  mutations 20/25 (5 equivalent). util.h now holds the request fill 0x13db530 (Fill) and RotRows that
  transitions.cpp and corner.cpp had as copies; BaseLocal +0x1e0 named (f1e0, 1.0 from the ctor).

### 10-05 Perch hosted
- HostWallCrawl State::Perch with PerchW / PerchTransW / ClearanceW; Idle and Move's TM +0x570 run the port.
  ZipState::WallCrawlPerch added (zip.h/zip.cpp/ported.cpp one line each). wallcrawl_host perch run: Idle at 74,
  Perch at 315 (8.03 s), 67 Perch frames 0 off the face, stick up at 375 -> Enter at 382 -> climb to y 29.2; 53/53.
- PerchSharedMessage (0x13da300 -> 0x13da520) ported and in the oracle (100,000 cases, 0 mismatches).

### 10-05 GTA run: crawl loop on a step, FOV step at the re-entry (coordinator report)
- Session phase1-fall-landing-20261005-035414 (c403445d7), 4373..4498: after the landing roll, stick (0.427, 1.0)
  held, the host loops Enter (0xe3c0e76b) -> Idle (0x942cec71) -> ToFall (0x1b7ed1bf) -> Fall -> JumpLand -> Enter.
  Reproduced offline: tse_game from (321.0471, -127.5842, 68.2147) heading 168.04, --ground 1, stick held
  (scratch lw1: crawl at 17, 76, 135, 194, 253, the same cycle).
- The obstacle is not 0.7 m (that was the ped centre's z): GTA map collision (record 154) has a step 0.35 m in front
  of Trevor, face 0.87 m high then a lip 6 cm back up to 1.02 m, a panel rising from the step's top 0.72 m behind
  its face, and a canopy 1.85 m above the floor. No LedgePath within 4 m (so Run's PerchEnter +0x6b0, a host
  STAND-IN, would decline anyway).
- MSM2's own logic on it (all exe-checked ports): the ground engage 0x112b6c0 -> 0x112baf0 needs the hunter's crawl
  surface within 0.66 m (CrawlGroundConfig), the fan sweeps (0.4 m) hit the lip and the panel, the 1 m crawl sweep
  the lip, ValidatePointForWallCrawl's sweep 0.47 m higher the panel; 0.2 s of hold -> Enter. Enter's stand clip
  lifts the root 1.06 m, past the 1.02 m top; the mover's contact time drops below -0.07 and the first crawl check
  (TM +0x5a0) takes ToFall; the fall lands and JumpLand's own TM +0x640 takes the step again. A 0.7 m box is never
  taken: the crawl sweep at 1 m (radius 0.25) passes over it. No host defect in the crawl path; the host-side inputs
  are GTA's collision shape and the constant map hit flags 0x6bf (every GTA map surface crawlable, msm2host/wallprobe.h).
- wallcrawl_host: ground runs (hero on the floor, stick held, 0x112b6c0 every frame): 3 m wall taken at frame 7
  and climbed over through Corner; 0.7 m box at 0.5 / 0.35 m never; GTA's step with and without the canopy taken,
  ToFall at 31, fall. 58/58.
- FOV step (4439: 46.80 -> 39.45) was a host defect, not MSM2's camera: a state requested from the host's own ground
  (nativeGroundFrame) went through Ported::enter, which placed the camera again from GTA's (placeCamera: a new
  HostCamera at the Follow lens 65 deg = 39.4 vertical, no activation blend), so the crawl's cut push blended from
  that fresh node. The first entry (from GTA's ground, 4380) is the real hand-over and stays. Fix: the request part
  of enter() is enterRequested(s, place); nativeGroundFrame calls it with place false. tse_game lw3: crawl entries
  at 17 and 76 now keep 47.9 / 46.8; largest FOV step over the run 0.8 deg (the ToFall's lens ease).

### 10-05 Ledge grab: scaledledge_host on testset.1004-0159
- FAIL: runs part passes; clip reads exact in lengths and 30/30 events; 3 of 8 TransitionLedgeGrab sync-bone samples
  off: 8753d1dc (f495b198 wall_mount_jump_up_low_intro) at 0.166665 by 0.021 m (low_swings 6273,
  peter_swing_jump_chain 6258), 8fd9a45b (bb6cf20f ledge_overhang_attach_fwd1m_up2m) at 0.200608 by 0.19 m (7170).
- The sync joint is parentless and takes the clip's track; the host's InstancePose equals msm2lib's AnimClip decode at
  every frame (scratch syncdump.py), and with the modifier off nothing changes. MSM2's values lie on no time of the
  track (scan of t over the clip, and of the clip node's sync fields +0x5c/+0x60: best 0.016 m). 0x28da300 ->
  0x28da520 -> 0x28da330 -> 0x28db610(instance, cmds, 0, t0 0, t, 0, 1, 1) -> AnimOps_Run, the same chain as
  0x28da620 that graph_test checks bit-exact, so the difference is the instance (a9722480, from sal_proc_lookup),
  which the spec does not dump. Not fixed; needs the instance blob at sal_proc_sample or an exe call of 0x28da300.

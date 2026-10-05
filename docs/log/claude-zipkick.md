# claude-zipkick

Workstream: the web zip's point/hand on perched side-by-sides (claude-sbs defect 3) and the swing kick's ground
contact (claude-aim's open item). Offline only. Scratch data/scratch/claude-zipkick (run.py: one sbs config through
tse_game + answer_diff + sbs_diff's engine report, as claude-perchcam's; tq.py: the recording's zip target queries).

## 2026-10-05 A. Zip 2's hand on peter_jump_zips_perch: geometry

MSM2's two zips take hits of the fallback fan 0x114c900 (no +0x246: rows 0 / 11 / 22 deg down, three yaw pairs) at
row 0, horizontal at the fan origin's height: zip 1 a right point 104 m ahead (up 0.90 m in the hero's frame = the
origin's height), zip 2 a left point 112 m ahead, 22 m to the left (tq.py: entry +0x120/+0x121 L 1 R 0 at 150, the
point's y = the fan origin's y at 149). Both are Manhattan walls. The host's fan at the same frames (ZK_DBG prints of
every query, data/scratch/claude-zipkick/dbg.log): zip 1 row 0 misses everywhere, row 1 pair 1 hits on the right only
(the host's right point -19.3 m down); zip 2 row 0 pair 1 hits on the right only (-127.1, 129.0, 959.1, an LS tower
122 m away), its left rays all miss. FallbackTarget takes the side that hit (no random draw: one side), so the host's
left point stays unset ((0,0,0) in answer_diff is the cleared flag) and the hand is right. Nothing is missing:
the hunter/zip-point inputs are the fan's, the hand logic ran (zip_target 0 mismatches below), the difference is the
city. Velocity steps at 147 (0.18 m/s) and 196 (0.69 m/s) were in the batch-1 run's build (main 1856ba6d6: the old
offline run of that session shows them too) and are gone on the current head: claude-perchcam's stick latency fix
(the hunter before the input update) moved them; now |dv| <= 0.02 m/s to 163, 0.07-0.1 m/s from zip 2's exit (its
swing jump anim is the right hand's e51aa00c, MSM2's left 19541c34), first channel over tolerance 312.

zip_hands removed (coordinator, after claude-sbs's "zip 2: MSM2 zipped 2 times" abort): the hand draws (0x307ec20 in
0x114d3c0 / 0x114e8b0 / the td's two-sided pick) take the host's generator. MSM2's is the global Xorshift128 at .data
0xc149df8, drawn by every game system between two zips, so its state at a zip is not computable from an earlier one;
where both hands hit, the host's hand is its own draw. Plugin command, Seed::zipHands, HostZip::hands, tse_game
--zip-hands and sbs_host's feed are gone; sbs_host.zip_hands only reads MSM2's hands (sbs_spot compares them).
initanim_rng stays: InitAnim 0x132b040 draws from the same global generator (anim_initanim.h: rng 0xc149df8), not the
graph's own generator (runtime +0x410) that claude-animgraph ported, so it cannot be computed natively either; the
feed gives the host MSM2's recorded state at each InitAnim (fn_132b040 pre 'rng'). Offline jump_zips_perch without the
hands: the same zip td differences, 7,479 numerical answer differences (was 7,481).

Checks (worktree build): zip_target (zip_aim / zip_fan / zip_fallback on testset.1005-0709, 34 sessions, 0
mismatches), zip_td, zip_oracle PASS; zip_host query 4,079,366 / start 371,509 / zip 62,566 / target 986,377 checks 0
mismatches, zip_host_aim 9,888 checks 123 mismatches (web_wings; the same on the published head, not this change).

## 2026-10-05 B. Swing kick ground contact: the melee driver's check every kick frame

Ported (exe oracles):
- 0x119fb80, the air side of the anim transition window (`msm2/transition_window_air.h`, port/state/
  transition_window_air.cpp): `state_transition_window_air_oracle` 500,000 cases, 1,000,000 checks (results and call
  logs with the requests' bytes), 0 mismatches; mutants (combat kind, slot order, lock range, fall projection bound
  4.0, dot regrouping, kind 4) fail it. 0x11a0420 was already ported (transition_window.cpp).
- The dodge-to-wall probes and TM +0xd0 TransitionDodgeToWall (`msm2/dodge_to_wall.h`, port/state/dodge_to_wall.cpp):
  arming 0x1142eb0 (targeting +0x14ec0 config, +0x1503e), fan 0x114a9b0 (18 sweeps, 0.4 m, rows 2 / 1.65 / 1.35 m up),
  candidates 0x114add0 (wall hits |n.y| <= 0.6 facing the probe, 4 verification probes each), evaluation 0x114d8f0,
  getter 0x1148660, 0x11050c0 with HeroStateDodgeToWall's data 0x12cfc60. `state_dodge_to_wall_oracle` 100,000
  cases, 929,849 checks (block bytes, results, call logs), 0 mismatches; mutants fail it.
- The WAM attack picker's lock-on words 0xfc9d20 / 0xfc8c30 / 0xfcabf0 (`msm2/wam_picker.h`):
  `state_wam_picker_oracle` 600,000 checks, 0 mismatches.

Hosted (`gta/plugin/src/msm2host/kickcheck.{h,cpp}`, HostKickCheck; ported.cpp kickFrame): every kick frame,
before the step, MeleeCheckTransitions 0x1249e80 on the kick state's window (+0x100, from the snapshot) and the
TweakSyncLocal driver's words (no-target SwingKick: no targets, no web, no UseLandingState, no outro: checked in
spiderman_default.wam.nodegraph, the SwingKick action has no outro driver and no WAMHeroFinishedOutroDriver exists
in either nodegraph); vf27 0x125c110 runs TransitionDodgeToWall over HostZip's block +0x14d10 (armed at the kick's
start as vf21 0x12565b0 does, cleared at its exit, probed in HostZip::target) and TransitionWallGrasp(0.5, 1, 0.8, 1)
through HostWallCrawl; then 0x11a0420 on the ground or 0x119fb80 in the air over the host's states (Idle / Run /
AimModeIdle requests through HostGround, the fall, ground jump and web zip through NativeGroundHost, the air web zip,
perch, TransitionJump (dodge) and TransitionSwing through the AirDriver's CheckTransitions answers, TM +0x170 through
the existing windup STAND-IN). The kick's old Fall-at-1.7 s STAND-IN and the ground throw are gone.
The WAM picker is held as constructed: the host starts the kick without WAM's 0xfca200 (the windup / kick picks are
AirHooks::meleeWindup / meleeHeld, STAND-IN), so its move +0x68 is 0 and the windows skip the attack query 0xfc7740
(in MSM2 +0x68 is the SwingKick move and 0xfc7740 walks the WAM graph: not ported).
Not hosted, named: HeroStateDodgeToWall (processor OnEnter 0x12cf4b0, driver 0x12d0ce0 / 0x12d0ed0): its request
throws "HeroStateDodgeToWall is not hosted"; block +0x14b60 (dodge button, TM +0xd8 0x1105280); the
AnimImpactEventManager, HitPause +0x60, the melee manager [cache+0x178] 0x10b85f0 / 0x10b8180, the slow-motion
controller [cache+0xb0] channel 4 (0x10b7f30) — nothing is hit, so none of them changes the check; kCombatLocation
(0x3b8958d4, the air window's fall force) is not recorded during kicks: the check throws where it would decide the
fall (within 0.07 s of the ground). The host's hits carry no MSM2 +0x38 attribute (0 into the unhosted request).

Host test `kick_host` (tests/host, half spaces, X held until the kick starts):
```
kick_ground: fall@0 melee_air@2 swing_kick@8 idle@69; kick ground contact @29, lowest feet -0.000 m
kick_air: fall@0 melee_air@2 swing_kick@8 fall@59; kick ground contact none, lowest feet 45.868 m
kick_wall: fall@0 melee_air@2 swing_kick@8; threw at 11: swing kick: HeroStateDodgeToWall is not hosted
```
(the wall 7 m ahead: at 11 the hero is at z 5.67 m, 14.7 m/s: the probe range 1.23 m + 0.4 m sweep reaches it).

Regressions (worktree build, 49 tests): every host test (air, airdive, overledge, airtrick, wings, tminput, attach,
camera, freerun, padscript, surface, mover, beam, run, melee_land, ground, aim, perch_takeoff, groundexit, webropes,
perch, launch, predict, pivot, sprint_mount, wallcrawl, wallprobe, wallrun, crest), swingkick_integrate /
motion_oracle / replay / host / host_testset, state_transition_window_oracle, state_melee_land_oracle,
dodge_binding, answer_words, zip_target / td / oracle PASS; zip_host (zip_host_aim, above) and scaledledge_host (clip
lengths / roots of f57f8c6e, the same on the head) fail as before. Linux and mingw builds.

Shared-file hunks: ported.cpp (kick section: kickEnter arms the probes, kickFrame / kickCheckFrameIn / KickHostImpl;
groundLeft() factored out of nativeGroundFrame; airGrasp's explicit arguments; the zip hands seed line), air.h / air.cpp
(AirDriver::transitionJump / transitionSwing returning the request, enterWindup public, CheckEnv::jump(window,
flags)), zip.h / zip.cpp (the dodge-to-wall block in HostZip::target, frameStart's frame count; the hands removed),
wallcrawl.h / wallcrawl.cpp (airGrasp's p3 / p4 / p5), ground.h / ground.cpp (requestAimIdle), swingkick.h / .cpp
(transitionAllowed removed: unused), engine/CMakeLists.txt (kickcheck.cpp), engine/src/game/{game.cpp,game.h,main.cpp}
and gta/plugin/src/{main.cpp,msm2host/host.*,msm2host/traversal.h} (zip hands removed), gta/harness/sbs_host.py.

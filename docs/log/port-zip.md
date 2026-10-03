# port-zip log

## Handoff

- Swarm agent `zip-port` (was workstream `port-zip`): MSM2 web-zip port, the HeroTraversalTracker functions the
  zip calls, and the GTA host web zip. Owns `port/zip/`, `port/include/msm2/zip*.h`, `tests/zip/`,
  `harness/hook/specs/testset/zip.spec`, `harness/pads/testset/zip_*`, `harness/testset/zip_*.json`,
  `docs/re/webzip.md`, this log, `gta/plugin/tools/zip_tuning.py`, and
  `port/include/msm2/tracker.h`, `port/tracker/{fall_mode,momentum}.cpp`, `tests/tracker/tracker_test.cpp`,
  `harness/hook/specs/testset/tracker.spec`, the moving surfaces (`port/moving_surface`, `msm2/moving_surface.h`,
  `docs/re/moving-surface.md`, `tests/surface`, `msm2host/surface.{h,cpp}`, `tests/host/surface_host.cpp`) and
  HostZip (`msm2host/zip.{h,cpp}`). swing-host integrates `ported.cpp` / `air.cpp`: small call-site lines go in
  with its review, larger ones as patches on the board.
- Lock: none held. Recording: `data/scratch/port-zip/record_when_free.sh <session> <pad> <hero> [<spec> ...]`
  (waits for the lock; start it as a background shell job, nohup does not survive). Pads:
  `harness/pads/testset/zip_wall.pad`, `zip_fan.pad`, `web_zip.pad`.
- Worktree `data/worktrees/zip-port` (branch zip-port, since the 23:00 cutover): build and commit there, queue with
  `tools/merge.sh`. Host patches for swing-host: `data/scratch/port-zip/*.patch`.
- Tests: zip_enter, zip_driver, zip_check, zip_exit, zip_motion, zip_probes, zip_target, zip_td, zip_oracle,
  zip_mgr, zip_ctx, zip_ctxnum, zip_perch, zip_lcrest, zip_platform (platform callbacks; sessions with zip.spec
  `zip_pbatch`, after 9b03fe03), zip_host (HostZip chained over a session), zip_stick_lock (HostStickLock; sessions with zip.spec `stk_*`, dev/zip_back and later), crest_host (LS scenarios), tracker
  (tests/tracker). All run on `tests/testset.txt` except crest_host (LS files).
- dev/tracker-1 (web_zip pad, Miles, 04:20) is the only session with tracker.spec and the first with both the
  manager hooks and the context head/tail dumps: zip_host and tracker pass on it with 0 mismatches.
- zip_host tuning `data/gta/tuning/zip.tzt` (TSZIP004: no camera values, they are ZipFrame inputs now) from
  `gta/plugin/tools/zip_tuning.py data/gta/tuning/zip.tzt port-zip-13 port-zip-11`.
- Host inputs still taken from the recording (the GTA host must produce them): macro bits of unhosted states,
  the AirTrick2 driver flag (HostAirTrick), wall plane, mover plane, mover mode 1, slingshot aim, registered zip points (cone), ability locks, the camera
  modes at entry (ZipFrame camD4/camMode), vf129's swing held query, perch record and point launch (CrestHost).
- vf129 0x111d9d0 (ledge crest / AutoLaunchSling / point launch): port `CrestTransition`, host `HostZip::crest`
  (returns the transition taken) with a `CrestHost`; `enterSling` starts the sling from a td. zip_host replays
  vf129 on the 09:54 test set (26,719 calls, 13 perch records, 5 slings, 0 mismatches).
- Not ported: the zip-point list ranking (0x11512e0/0x114df80/0x1457670/0x14582a0, never used in free roam),
  zip point curve 0x310f440, the perch-entity lookup of the fan (0 occurrences), the vf+0xb0 entity dispatch
  0x13954d0, the animation side of the processor (anim_time, attach events +0x12e/+0x1b8..+0x1ba).
- HeroStateLedgeCrest (webzip.md 1.3): port `port/zip/ledge_crest.cpp` / `msm2/zip_ledge_crest.h`, host
  `HostLedgeCrest` (zip.h). zip_oracle runs the original 0xf3ba10, 0x1216e50 and 0x12171e0 with 0xfa5300,
  MoverStandard_Move and 0x28ce590 redirected to stubs. Replay test `zip_lcrest` reads the zip.spec lc_* hooks
  (3 ledge crests on the 09:54 test set, 631 checks).
- Perch candidates (webzip.md 3.3): port `port/zip/webzip_perch.cpp` / `msm2/zip_perch.h`. Oracles
  `zip_perch_oracle` (curve chain, PickLedgePoint, bounds, insert, swing reach) and `zip_perch_issue_oracle`
  (the exe's gather 0x1142750 with both builders and the issue 0x1149db0; 0xfa1470/0xfaa060 and the world calls
  redirected to the port's LedgeAtRef/UpdateRef on one fake world). Replay `zip_perch` on dev sessions recorded
  with `harness/hook/specs/testset/zip_perch.spec` (dev/zperch-1 swing_dive Miles, dev/zperch-2 point_launch Peter).
- HostZip::target runs the perch gather + issue over HostPerch's hunter list 2 (`ZipLedgeWorld` over the LS
  LedgePaths); ported.cpp calls perch_.update, zipTarget, perch_.issue in that order (19bda9f).
- Crest host side: `ZipCrestLedges` (zip.h) answers CrestHost/LedgeCrestHost from HostZip and the LS paths;
  `tests/zip/crest_host_test.cpp` drives it over HostPerch with a block world per roof edge. swing-host wired it
  into ported.cpp / air.cpp (3a97736). Offline crest starts: `data/scratch/port-zip/crest-pad/search.py` (tse_game
  from 0.6 m outside each LS roof edge near peter_tower, facing out) and `recheck.py` (the 10 crest runs twice).
- Next: every zip test, zip_platform, zip_stick_lock, tracker and surface on the next test set (the first with the
  platform and stick-lock hooks); the crawl platform calls; the wall run idle platform (CentreDisplacement is ready);
  a session riding a moving car; a side-by-side candidate for the crest. Uncovered tracker branches: the +0x76c fall-mode lock, FallMomentum's long branch
  (+0xc04/+0xc0c).

## 2026-10-02 14:25 — The zip turns the hero: mover facing spring (user 13:05 items 7-10)

- MSM2: batch A 0x1392450 moves the hero with MoverStandard_Move(disp, vf26 facing = proc +0x150, +0x1bc = 0), so
  FacingTurn 0x3511d80 takes its spring branch. peter_jump_zips (hero_update xform row 2): zip 1 turns 105-117 from
  -43.1 to -58.3 deg toward -61.5, zip 2 150-163 from -58.5 to -49.4 toward -47.3. The host held the pre-zip
  facing for the whole zip.
- The rates come from the zip's OnEnter: its last call vf21 0x1391600(p, min(layer 0 duration, 0.35)) jumps to
  0x3514e50 with (-2x/T, -30, 4 pi x/T) (consts .rdata 0x530d7d0, 0x5367974, 0x53655e0). Before it the mover has the
  jump's (-5, -40, 26.18). A Python spring with vf21's rates from MSM2's own yaw each frame lands within 0.1-0.4 deg
  of MSM2's next yaw (data/scratch/port-zip/facing_sim2.py).
- Ported: FacingTurn's spring branch (port/mover/standard.cpp; side flip by +0x68c/+0x698, AngleSpringStep of the
  signed angle clamped to 3.11 with +0x5c8 times min(+0x18, 1), dt 0x29ba820 = g_dt * +0x18, AxisAngle about up,
  0x8a2460 row product in its operand order; MoverStandard +0x18 timeScale). mover_oracle got a facing-turn step
  (exe 0x3511d80 with 0x3967b0, 0x29ba820, 0x2cf6980 answered): 200,000 cases on seeds 1, 0x1234567, 0xdeadbeef01,
  about 30,000 turns each (19,800 sprung), 0 mismatches. Mutations caught: no side flip, no time scale, clamp pi,
  0 < along for 0 <= along; not caught: ang >= +0x698 for ang > +0x698 (equality is not generated).
- Host: zip OnEnter writes FacingRates to the mover (HostZip::facingRates, both entries); zipMotion = SetFacing(proc
  +0x150) + FacingTurn on the hero xform with the frame's dt.
- Offline tse_game on peter_jump_zips: the host now turns 3.0 deg in zip 1 (MSM2 15.2) and 6.4 in zip 2 (MSM2 9.1).
  The rest is the facing the host enters with: answer_diff JumpEnter `+0x34 dir yaw from forward` is 35 deg in MSM2
  at 93 and 0 in the host, and MSM2 keeps turning 1.2 deg a frame in the jump (98-104) where the host holds. The
  host's airMotion sets forward_ = the air facing at once; whether MSM2's jump turns by the same spring (Move with
  turn 0) is not checked yet.

## 2026-10-02 12:50 — answer_diff ZipExit, the zip hand seed, class bake

- answer_diff ZipExit: the host's SwingJump request from the zip (vel, SwingJumpData words, flags) against the
  recorded TM_TransitionSwingJump calls whose return address is in the zip (0x1394750..0x1394ae3,
  0x1395940..0x13959e8, 0x1380170..0x1380400). Offline peter_jump_zips: both requests equal (117, 164).
- GTA sbs-20261002-114033 answer_diff: both zips' td equal to MSM2's except +0x83 (host 0x1000 left, MSM2 0x2000
  right on zip 0, and the other hand on zip 1). Where both hands attach and tracker +0x60 is 0, BuildWebZipTD drops
  one by `(Random() >> 15) & 1` from the game RNG 0x307ec20; the host draws from its own xorshift.
- Hand seed (45094800): `HostZip::hands` (Seed::zipHands; plugin `zip_hands`, tse_game `--zip-hands`) makes the
  n-th zip's draw keep MSM2's hand. sbs_host's msm2rec writes `_hands.txt` from zip_p_enter pre td +0x83 (peter_jump_zips:
  `RL`) and every run arms it. Offline the draw never runs on peter_jump_zips (gdb: 29 BuildWebZipTD calls,
  0 Random calls: one hand attachable each time), so offline both hands already equal MSM2's; the seed shows in GTA.
- anim/bake_classes.py (12:12): 627 classes, 2022 clips, the 5 zip classes baked (webfire_perch,
  jumpreleasehigh_sling_2h/_lh, webzip_sling_wingsuit_lh/_rh); anim-blend's clips.tsc import (12:11) carries them.

## 2026-10-02 11:45 — zip_enter on the zip_anim hooks, answer_diff ZipEnter

- dev/peter_jump_zips (2 zips): zip_anim first gave layer duration 1/30 s vs MSM2 0.5 s (so rate 1 vs 1.4). The
  Air_Sling clip nodes are groups keyed on the fall-mode tag 0xcf48f8a7 (c2b934e1 / 0e53ce1d / 46a67755, 0.5 or
  0.33 s clips); the fresh test graph had no tags, so they resolved to no clip. The tracker sets the tag to AirPose
  at frame 9070, 8 frames before the first zip. zip_enter now applies the anim_setvari writes on the hero graph
  recorded before each enter: dev 24/0; whole set (testset.1002-1015) zip_p_enter 3467/0, zip_anim 532/0.
- answer_diff kind ZipEnter (5): HostZip logs the td, hero xform and mover velocity before ProcEnter; answer_diff
  compares the n-th host zip with the n-th zip_p_enter (target relative to the hero, handles by set/unset).
  Offline tse_game from the sbs spot (no GTA hand-over camera) vs dev/peter_jump_zips: zips at script 105 and 150
  on both sides, all td fields same, entry speed 6.9994 vs 7.0001 m/s on the first.

## 2026-10-02 11:00 — Ledge crest class request; Zip and LedgeCrest play from the graph

- RE: HeroStateLedgeCrest processor OnEnter 0x12161a0 requests its class unconditionally after the clip probe:
  0x28c7080(graph, &h, +0x160 (td+0x34), 0, -1, 0) at 0x12164b9 (return 0x12164be), then SetRate(+0x16c, 0).
- Port: LedgeCrestWorld::Request, called in LedgeCrestProcEnter before ClipRate. zip_lcrest checks the class (r8)
  and the blend (stack 0xbf800000) against anim_request at that return address: whole test set (25 sessions),
  5 ledge crests, 1,365 checks, 0 mismatches. zip_oracle traps on Request (the oracles never reach it): PASS.
- Host: ZipCrestLedges' Clip/ClipRange/ClipDuration/Request/ClipRate go to the hero graph (Probe, FirstEvent,
  Instance duration, Request, SetRate). anim.cpp onGraph() has Move::Zip and Move::LedgeCrest; the one-shot
  `trevorswing@zip/web_zip_fwd` (entryClip) is deleted, per swing-host. crest_host output unchanged.
- Dev recording dev/peter_jump_zips (zipdev.union.spec, the zip_anim_* hooks): 2 zip enters with restart, layer
  duration, rate and tag; zip_enter results in the next entry.

## 2026-10-02 10:10 — Web zip class request on the hero graph

- RE (processor OnEnter 0x1390520): vf20 0x13913b0 runs after the attach points. It restarts layer 0 (0x28cb150),
  sets tag 0x3b8958d4 = td+0x9f when set (0xfbb0a0 -> [cache+0x50] graph), sets the web-line side (0x1160dc0),
  computes the line target (0x1393a70, not the graph) and, unless +0x1b5, requests the class at the graph's default
  blend (0x28c7080, r9 0, blend -1, return 0x139153b). Class: td+0x87 if set, else td+0x83 bit 7 WallPerch_Sling_2H,
  bit 4 WebFire_Perch, bit 3 0xc4e9885e, else by kind td+0x93 and the attach sides (Air_Sling[_LH|_2H],
  JumpReleaseHigh_Sling_*, WebZip_Sling_Wingsuit_*, kind 5 0x3bea90e8). After it the instance transform
  0x28ccad0 sets anim_align +0x1bc when not identity. After vf23 OnEnter sets the layer-0 rate
  max(min(duration, 0.35) / T, 1) when HeroSlingData +0x6c and tag 0xb7f0930d (td+0x83 bit 11 ? 0x5d36fbe1 :
  0xfac72791).
- Port: msm2::zip::AnimClass, RequestAnim, AnimRate (webzip_enter.cpp). anim_align is not ported: 0 in every
  recorded enter.
- Host: HostZip takes SwingAnim and calls them on heroGraph() in both entries (zip, AutoLaunchSling). The clip the
  plugin plays for the zip is still anim.cpp's entryClip (swing-host's), not the graph's class.
- Tests: zip_enter matches each enter's anim_request by frame (seq is per hook). Test set 1002-0256: 140 enters,
  zip_anim 560 checks 0 mismatches (requested, class, r9, blend), zip_p_enter 3643/0, anim_align 0 everywhere.
  zip_host checks the host's request too: web_zip zip_host_start 4285 checks (head 4249), 0 mismatches.
  crest_host unchanged (1350 slings). zip.spec gains zip_anim_restart/rezip/ldur/rate/tag (dev recording queued).
- tse_game air_zip.pad (head f30bbdea vs branch): identical to frame 382; after the second zip the swing jump now
  lasts 44 frames like after the first (head: 3, then fall), because the jump's AnimDuration/AnimTime read layer 0,
  which head left on the previous jump's instance.

## 2026-10-02 08:57 — demo25 truck: the hero was never carried

- demo25 (gta-host): Trevor landed on the road 17.6 m behind the flatbed. Reproduced offline by
  data/scratch/port-zip/truck/truck_sim (tse_game's traversal on the engine world plus one moving 2.6 x 9.2 x 2 m
  box, demo25's flatbed at 13.77 m/s, the same swing_drop seed): landing 7.1 m behind the centre, past the bed end.
- Cause 1: traffic surfaces are parent mode (0xc0), so MSM2 moves a rider with its vehicle through the actor link
  0x28a6300, not through vf27 (its follow part is 0). HostSurfaces' Link/Unlink were no-ops and the air motion's
  velocity is relative to the linked platform, so the hero hung still in the air while the truck drove on, until
  the ground entity under him became the road (frame 18) and the unlink added the truck's velocity back. Now
  Link stores the surface, carry() moves the actor by its last Move (vf10) before the mover step, and the host
  output adds that carry (ported.cpp: o.pos = obs.pos + carry_ + disp_, the velocity likewise).
- Cause 2: a seeded entry (swing_drop) resets HostSurfaces, so the truck was first seen on the link frame with a
  zero Move: PlatformVel 0 was subtracted and the seeded world velocity stayed in the relative one (2x the truck
  with the carry). MSM2's surfaces exist while a vehicle is in range of the hero, so on the first frame after a
  reset a vehicle is placed one frame back along World::entityVelocity (GtaWorld: GET_ENTITY_VELOCITY).
- truck_sim after both: fall from 6 m, carried, drifts 0.5 m back as the air velocity decays, grounded at frame 25
  on the bed (local 0.00, 0.80) with the truck's velocity. surface_host 370 checks (60 new carry checks), 0
  mismatches. tse_game launch_swing frames.csv byte-identical to head 653fd182 (map only: carry_ is exactly 0).
  TrevorSwingCore.dll builds. Not checked in GTA yet.

## 2026-10-02 07:30 — demo24 truck NaN, web-zip side-by-side session

- demo24 (gta-host, truck only): vx/vy/vz NaN on the first host frame after swing_drop. reset() sets moverDt_ = 0,
  so the first step ran HostSurfaces::frame and HostMover with dt 0; the truck's surface velocity 0x352f6f0 is
  move / dt = 0 * inf, and the air motion subtracts it when it links the truck on that frame. demo22 (before the
  surface velocity) linked on the second frame and had no NaN. Fix 3ef24683 (ported.cpp, swing-host review): the
  first step after reset() uses this frame's dt. tse_game rt140 (seeded jump entry) and launch_swing frames.csv
  byte-identical to head 5ab6a308.
- Web-zip side-by-side: GOAL's Peter/Miles rule rules out the zip test-set pads (all Miles) and peter_zip_wings
  zips first at 641 after wall runs. dev/peter_rt140_zip (rt140 + swing jump + two zips) was recorded twice and
  the takes differ from frame 117: the 60-frame camera turn ends at a different heading under load, so Peter
  lands on the lower roof at 117 or 125 and RT at 140 is a ground sprint in one take. Deleted; the new pad
  peter_jump_zips zips at 102 (inside the Jump, before any landing), 140 and 178. tse_game from rt140's spot:
  jump 93, zip 105, swing_jump 117, zip 143, swing_jump 152, fall 154, ground 272 (no third zip).
- tse_game on head: the host camera position is a few metres from the world origin in jump, fall and swing_jump
  (rt140 f96 cam 4.40,-1.92,4.34 with the hero at 387.97,-7.28,108.27); swing and zip frames are right. Posted for
  camera-port.

## 2026-10-02 06:35 — Truck carry (vf27), slingshot lockout, ReZipCount

- demo22 truck: the air motion subtracts the new surface's velocity on attach (MSM2 does too); MSM2 then carries
  the hero by vf27 0x3510e30 (queued += rider disp, +0x134 = disp, +0x128 = rider rest). Ported as mv::RiderMotion
  (mover_oracle ride step: 24,777 cases, 6,731 carried, 0 mismatches; mutants 3/3). HostMover::queue runs it after
  vf25 and adds the queued change to the target, since the body step 0x35235b0 that moves the hero to the queued
  position is not hosted (perch-issue is porting it). MSM2 also rides off vehicles (+0x744 with ~1e-3 rest
  displacements in falls_landings, swing_dive, swing_hang, swing_kick); mover_host takes +0x128/+0x134 from the
  recording after the queue: 25,459 pairs, 1,094,737 checks, 0 mismatches (same as head).
- zip_wall start 6096-6097: the slingshot launch 0x1311f20 sets the zip lockout 1.0 (0x1162150, recorded through
  abilities_slingshot.spec), which zip_host did not apply. HostZip::lockout; zip_host applies lockouts from callers
  outside the zip. zip_host on testset.1002-0256 (26): query 4,642,545, start 113,774, zip 67,666, target 1,073,838,
  0 mismatches.
- ReZipCount 0x1161fe0 returned the sum below 2; the exe returns +0x48 (testset-verify: air_dodge 5133/5602).
  zip_td 834 checks, 0 mismatches.

## 2026-10-02 03:30 — MovingSurface Move, swing and air platform calls

- Swing: 0x145d7f0 / 0x145e2e0 query MSM2's platform volumes (.data 0xb261c20 / 0xb261d10), not MovingSurfaces;
  with none around p0: velocity 0, displacement unchanged. Test set: 10,150 recorded calls each, all so
  (swing_motion instrumented, 4,649,840 checks, 0 mismatches). cache+0x2f8 is set on every swing frame, so the host
  runs with platforms on. Processor enter without an attach component = Drop (0x3533c80 + 0x3533cd0).
- MovingSurface: Move 0x352f7a0 (called by the batch 0x352eb00 with dt * +0x18), vf0's placement, velocity
  0x352f6f0. The old field names were wrong (+0x188 is the last local turn, +0x1a4 the update's turn, +0x114 /
  +0x1b4 the previous orientation and the centre motion). surface_oracle: place / move / velocity_surface / drop
  200,000 cases each, 0 mismatches; 9/10 mutations. surface_rec on dev/surface-street-2: 6,130 checks, 0.
- HostSurfaces keeps each vehicle's surface and runs Move; the air motion's platform calls read it (0x3512df0 is the
  same rider step as vf25). vf27 0x3510e30 (riding: queued += rider disp) is not in HostMover.
- Checks: surface_host 310/0, mover_host 20,819 pairs 645,389/0, crest_host as before, tse_game frames.csv
  identical to head 8773d9a0, plugin DLL builds.

## 2026-10-02 02:15 — Zip exit shake, the mover's rider step

- The web zip's only camera shake is vf21's "Web Zip Exit": CameraConfig.ShakeWebZipTrigger (SharedHeroConfig
  +0xe28 +0x260) = camerashake_webzip_trigger 0x8B5C2011E9ED6036, stopPrev 0, flag 1, never stopped. HostZip calls
  ZipCameraHost::shake; ported.cpp spawns it on HostShakes (53b938ac, reviewed by swing-host).
- vf25 0x350fb60 runs in MoveSubmit (0x3515f60 -> vf20 0x350f1a0), after the states and before the mover job
  (dev/vf25-order-1, moving-surface.md "Frame order"). HostMover::step runs HostSurfaces::step first, Velocity is
  the rider displacement, HostSurfaces::frame gathers vehicles within 30 m; the zip, the swing yaw and the swing's
  release read the rider (1e810797, bc4d035d). mover_host 644,180 checks, 0 mismatches; surface_host 310 / 0;
  tse_game launch_swing.pad frames.csv identical to main 783ca41a; the plugin DLL builds.
- zip_host on the 17:27 set after the rebase: query 4,061,785 / start 100,883 / zip 53,432 / target 998,664, only
  the known web_wings 22 query + 8 zip mismatches (it predates the platform hooks); crest_host passes.

## 2026-10-01 23:00 — Water hits, platform callbacks

- corners_turns zip_host frame 8044 was a water hit: MSM2 hit flags bit 8 (0x120, no entity). The probe
  0x114d3c0 skips it and the 36-ray FallbackTarget grid takes it; the host stored every hit as 0x43f.
  water.patch (traversal.h RayHit::water, zip.cpp flags 0x120) fixes it: corners_turns 0 mismatches.
- The web_wings remainder (query 22, zip 8) is the platform callbacks: processor batch 0x1392610 and driver
  batch 0x1395ad0 move the target by Platform_TransformPoint 0x3533c10 and rotate the directions by the
  platform yaw 0x3534300 (webzip.md "Platform callbacks"). Ported as ProcPlatformMoved / DriverPlatformMoved
  (9b03fe03); zip.spec hooks zip_pbatch, zip_dbatch, zip_plat_yaw, zip_plat_pt.
- zip_oracle_platform: both exe batches on 400,000 random states (324,880 live), 0 mismatches; dropping the
  driver dir0 or the processor vel rotation gives about 157,700 mismatches.
- dev/web_wings (22:41, union spec with the platform hooks): zip_platform 336 checks, 0 mismatches (28 + 28
  batches, all live, identity platform). zip_host with water.patch + platform.patch: query 194,691, start
  4,884, zip 2,924, target 41,681 checks, 0 mismatches, 28 platform callbacks replayed. The 19:57 web_wings
  keeps its 22 / 8: it predates the hooks.

## 2026-10-01 19:45 — Zip camera on the host, stick lock HeroInputWorldLockToAngle

- HostZip drives the zip camera through `ZipCameraHost` (zip.h; ported.cpp's ZipCameraImpl over ZipCamera):
  vf19 entry and re-aim (0x105e270 true on the host), vf21 exit with the ported tweak test. zip_host no longer
  masks `+0x310` / `+0x28c`; it answers the camera from the recorded vf19 matrix (RecCamera).
- Stick lock (class 0xb2620d0): port `msm2/zip_stick_lock.h` (set 0x145f1f0, read 0x145e9d0, batch update
  0x145c210), exe oracle `zip_oracle_stick_lock` 1,000,000 cases. Recorded with zip.spec `stk_*` on
  `zip_back.pad` (dev/zip_back 19:08, dev/zip_back2 19:18, Miles). The swing's renewal (weight 500, remove 1)
  is removed by the update or at the first hero state change after its frame (4 of 4 swing exits in zip_back2),
  not at frame end. Host `HostStickLock`, owned by HostZip (`stickLock()`, run by `stateChanged`).
- Tests: zip_stick_lock (HostStickLock over both sessions) 17,620 checks, 0 mismatches; arming the removal at the
  set gives 18. zip_host on the 17:27 set + both: query 4,679,277 / start 112,299 / zip 56,750 / target
  1,053,138, 0 mismatches, 122 re-aims and exits, 15 exit stick locks (dir and angle) equal.
- ported.cpp / air.h / air.cpp / air_host.cpp hunks (swing-host's): `data/scratch/port-zip/lock/host.patch`.

## 2026-10-01 13:05 — HTM +0xa7c / +0x801 / +0xae0 as zip inputs

- ported.cpp leaves ZipFrame tm801 and tmA7c at 0. Recorded values at the zip starts of the 20-session set (private
  zip_host build printing them): +0xa7c = 1 at 115 starts, all in HeroStateSwingJump 0xb2544a0 with flags 0x10
  (hitches 39, falls_landings 29, swing_hang 26, swing_walls 21; hitches: frames 6726-6764 of a swing jump entered
  at 6703); +0x801 = 0x08 at 80 starts, all in web_wings in state ClassInfo 0xb24c740 with flags 0x100. All other
  starts have 0 in both. The kind only feeds JumpAnimId 0x1392d20 (exit jump anim) and the kind-4 lockout.
- Writers found with re/fieldrefs.py over the whole .text: +0xa7c only zero stores on the HTM (reset 0x1101920,
  state change 0x11396f0 at 0x1139b18); the other hits are other classes (copy constructors 0x1f45ee0 /
  0x3da5f90, slot tables 0x9cdc20, the 0x84-byte array at 0x108aec0 with a ymm store over +0xa64..+0xa83).
  `fieldrefs.py -w` drops vector stores (capstone gives no write access on them); grep its unfiltered output.
  +0xae0: state change 0x11396f0 (3 -> 2; IsA HeroStateJump 0xb245e90 -> decrement; else 0), HTM input update
  0x113d250, TM_TransitionWingsuitGlide 0x1120960 (0), reset. +0x801: 0x11022e0 and HTM vf12 0x1102720.
- The writer of +0xa7c = 1 needs a write watchpoint in a recording; the harness has none. A wider scan (14:30)
  rules out the other static forms: no store of any width covering +0xa7c in 0x10f0000-0x1170000 except the two
  zero stores, no `lea` of +0xa7c anywhere, no indexed store in that range with a displacement 0x800-0xa7c (one,
  +0x824). The `lea rcx, [rsi+0xa70]` in 0x11381b0 only feeds the handle lookup 0x28a8970 (no store). Outside
  the range the non-zero stores belong to other classes (SandmanFocusTrackingManager vf0 0x7d3890's
  `mov word [rbx+0xa7c], 1`; the config copy 0x46d2c0).

## 2026-10-01 18:30 — 17:27 test set (23 sessions)

- All zip, perch, ledge crest and tracker tests 0 mismatches (numbers in PENDING). zip_perch's first test-set run:
  gather 12,576,899 / issue 360,024 / select 44,008 checks; 1,115 of 75,037 gathers exceed the spec's dump sizes.
- zip_fallback had 5 'rng' mismatches (abilities_ground 8703/8734, swing_jump_chain 5704/6281/7095) with entry and
  flags equal: the game's post state is the port's advanced by 1-6 Xorshift steps; at 5704 the port draws 0 and
  the fallback can draw at most 4, so another thread drew from the shared RNG during the call. The test counts
  those (game post = port post + k steps, 0 < k < 64) instead of comparing; one extra port draw still fails (390).
- The tests now load only the hooks they read: RssAnon on swing_hang 3.3 GB -> 8-269 MB, outputs byte-equal. All but
  tracker (anim_setvari, 3.4 GB) run without heavy.sh.

## 2026-10-01 17:30 — Zip camera exit vf21 0x1395370

- Ported as `ZipCameraExit` over a `CameraExitWorld` (webzip.md 2.2), which `ExitWorld` now extends. zip_oracle_exit
  runs the real vf21 (in the driver vtable and called alone with full 0 / 1) with its six camera callees stubbed
  and HTM +0x7ff, cm+0x788 and [cache+0x80] random: 200k cases, 8,923 Z overrides, 4,523 shakes, 0 mismatches.
  Mutations caught: no mode-8 test (2,277), no +0x301 test (657), HTM bit ignored (9,036), no target release
  (18,540). zip_host unchanged on the 13:06 set (CameraActive false stops vf21 before the tweak).

## 2026-10-01 17:00 — Offline crests at HEAD ff433806

- With the TSWR0004 loader and the wall-run camera (59dc080f) in HEAD: 248 runs, 2 aborts (both 'wall run: Motion
  sent no displacement' at the wall-run re-entry from a fall, p1372_a_chain and p1562_a_hold, sent to swing-port),
  9 ledge crests (p1374_a hold+chain, p1730_b chain, p1756_a hold, p1756_b chain, p1785_b chain, p2064_b
  hold+chain), all via launch_jump. No run aborts in the zip or its OnExit.

## 2026-10-01 16:15 — Driver OnExit 0x1394af0, sling OnExit 0x1380400

- Ported as `DriverExit` / `SlingExit` over an `ExitWorld` (webzip.md 2.2). zip_oracle_exit runs the original
  with its callees redirected to logging stubs, on 200k random drivers (flags from {0, 1, 0x80, random}, cache
  components and the camera randomly absent, half through 0x1380400): 0 mismatches in the call log and the
  whole driver. Mutations caught: an unconditional stick clamp (37,500), a sling exit without SwingCam (49,953).
- The only visible effect after an exit jump: with +0x310 (the zip turned the camera > 135 deg) the stick
  override component 0x145f1f0 holds the stick to the zip direction. Not ported anywhere; HostZip throws there.
- `DriverEnter` now clears +0x30c as OnEnter does (0x139461d, r15b = 0); it kept the tuning snapshot's byte.
- HostZip runs the exit when `check()` ends the zip. Stand-ins: base exit, camera exits, exit event (no-ops);
  the two cache components and the stick clamp throw (the host never turns them on, and never sets +0x310).

## 2026-10-01 15:05 — vf19 +0x310 (13:06 test set)

- zip_driver failed at air_tricks 4162 and falls_landings 6380: driver +0x310 was 1 after vf19 0x1394c10. vf19 runs
  inside OnEnter; on its re-aim path (no +0x309, 0x105e270 true, no +0x30d) it stores +0x310 = (wrapped yaw from
  the camera forward, vf16 row 2, to the zip direction > 135 deg) at 0x139508d, then decides on 0x105fce0. The
  09:54 set had no zip started with the camera turned that far.
- EffectsWorld split into EntityModifier / CameraActive / CameraReaim {f310, called, handle} (camera_world.h
  ZipCamera::Reaim has the same fields). zip_driver answers CameraActive from the one cam_matrix call inside vf19
  and computes +0x310 with camera::WebZip_CameraReaim. In the set all 94 vf19 calls take the re-aim path (none
  with +0x309 or +0x30d), so the host throws on +0x309.

## 2026-10-01 14:30 — Offline crests at HEAD 943674d

- bae8837 (swing-host) took both ported.cpp lines: TargetAlt returns `zip_.perchTarget()`, zipFrameIn copies
  tracker +0x104..+0x11b into trackerWall.
- search.py now clears each run's output directory and passes absolute pad paths (a failed run had left the
  previous frames.csv, and tse_game opens the pad relative to its own working directory).
- 248 runs: the two TargetAlt runs go swing 41, point_launch 81, launch_jump 114, fall, handed back on the roof at
  z 138.3, exit 0. 126 runs abort, all in the wall run: 64 'wall run speed configs 0/1 not in the snapshot', 62
  'GtaCameraWorld: SwingCam airborne sub-state (wall run) is not hosted'. 7 runs reach ledge_crest, 3 of them
  exit 0 (p1756_a_hold, p1756_b_chain, p1785_b_chain); the other 4 abort on the wall run after the crest.

## 2026-10-01 12:25 — Offline ledge crests in tse_game

- Built tse_game from HEAD after swing-host's wiring commit 3a97736. HEAD did not configure, because 43f6bb3 lists
  the untracked `tests/state/air_crest_camera_test.cpp`; my private copy has an empty file in its place (posted
  to state-port).
- The high_swings pad never comes within reach of a roof edge, so `crest-pad/search.py` tries starts instead:
  0.6 m outside the longest segment of 124 LS roof edges (both sides) within 150 m of peter_tower, facing out,
  with two pads (RT held 450 frames; RT with two swing jumps). 248 runs, about 1 s each (650 MB).
- 10 runs reach ledge_crest: 6 from the swing (p1374, p1598, p1756, p1785) and 4 after an AutoLaunchSling
  (p1628, p1756_b, p2064). Each crest lasts 12-39 frames, rises to the edge (p1374: z 78.5 to 89.7, edge 86.6)
  and leaves in the type-0x2c exit jump. All 10 rerun twice with byte-equal frames.csv.
- 2 runs (start 124.555 -885.967 133.786, heading 69.6, both pads) abort in vf129's point-launch tail
  (0x111cb10(0x601, 0)): with flags bit 10 TransitionPointLaunch reads 0x1148210 through TargetAlt, which the
  host throws on. `return o->zip_.perchTarget();` makes the run go swing, point_launch, launch_jump and land on a
  roof (tested privately; ported.cpp is swing-host's, fix sent).
- Removed the wiring overlay (`data/scratch/port-zip/wiring/`, mybuild.sh's WIRING step) now that HEAD has it.

## 2026-10-01 12:00 — zip_lcrest and zip_host on the 09:54 test set, wiring checked offline

- zip_lcrest had never run on recorded data: it located MoverStandard_Move (pre dumps only) by its post record
  and trapped; it now matches by the pre record (16efcf9). Its driver comparison after CheckTransitions read the
  next driver call's state, where +0x144..+0x14f and +0x170 have been changed by code outside the state's vtable;
  it now compares the fields the port keeps. 20 sessions: 631 checks, 0 mismatches (3 crests).
- zip_host at 2e6a2a9 on the 20 sessions: query 4,086,216 / start 93,492 / zip 48,373 / target 890,417, 0
  mismatches.
- tse_game with the crest wiring on the high_swings pad: 3422 frames, frames.csv byte-identical to the unwired
  build (no crest fires on that pad). swing-host applied the patch on 554b987 and runs its offline pads.
- c5d0dc3: the three exe oracles set MXCSR through ts::set_game_mxcsr (no intrinsics left in my tests).

## 2026-10-01 11:20 — Crest host side, crest_host, wiring patch

- 8db17a3: RE of the near-ledge gather 0x11429c0 (webzip.md 3.4); not ported, its readers (HTM vf213-218) are
  states the host does not run.
- c57bd9e: `ZipCrestLedges` (PerchTarget = HostZip::perchTarget, PerchZipPoint 0x1393920, Ledge 0xfa5300 via
  ledge::SetRef, Clip false) and crest_host: every 7th LS roof edge, both sides, ledge 1 or 4.5 m up, early
  release or not; 5176 scenarios / 67,511 frames: 690 ledge crests from vf129, 1350 slings (683 end in a ledge
  crest, 667 in the exit jump), all 1373 ledge crests reach their Jump within 0.365 m of the end height, every
  crested record on its path, bytes equal over two runs. With HTM +0x7d0 bit 12 and no early release vf129
  offers only the ledge crest (> 2 m up) or the point launch (< 4 m), so a low ledge never slings then.
- The perch builder 0x114f6c0 runs only with tracker +0x76f bit 5 (tracker frame "exert", HTM +0x7d0 bits);
  the issue's wall sweeps (flag 4) must hit, so a world without geometry never yields a type-2 record.
- 2e6a2a9: ZipState::LedgeCrest (0xb2383e0; parent HeroStateJumpBase 0xb245fb0, so the re-zip manager takes
  its default branch).

## 2026-10-01 10:30 — Context inputs from the host, skipped entity, perch wiring

- 3cf9c6b: context velocity/stick section and component values of 0x11414b0 (zip_ctxnum 528,381 checks,
  zip_ctx 269,434, 0 mismatches).
- 19bda9f: skipped entity 0x114f520 (+0x25c/+0x260, set only by the beam exit 0x1204a40, 1.25 s); the HTM
  queries 0x11387d0/0x11389b0/0x1138620 and the AirTrick2 driver (+0x241) as ZipFrame inputs; zip points
  attached to an entity (td+0x33/+0x47 handle) are entity-local in the game, world points on the host.
  HostPerch split into update/issue (launch-port agreed); ported.cpp produces the new inputs.
- zip_host: air_tricks query 276,761 / start 5,373 / zip 2,708 / target 67,403; web_wings 282,983 / 4,006 /
  2,628 / 41,957; peter_zip_wings target 54,116 (1 beam-exit skip), 0 mismatches. These were the two sessions
  that failed on the 09:54 set. perch_host and launch_host unchanged (1294 scenarios each).

## 2026-10-01 08:50 — Perch candidates

- Ported the gather 0x1142750 with builders 0x1150be0 (type 1) and 0x114f6c0 (type 2), the ranked insert
  0x1141450, the ledge point 0xfa1470/0xfa1530/0xfa0670 with the curve arc chain, bounds 0x39c130, swing reach
  0x1152e20, the alt sweep issue 0x1149db0 and the selection 0x1148210.
- Oracle vs exe: gather 100k generated cases (17,152 records, 2,750 type 2), issue 100k (1.16M sweeps), 0
  mismatches. The first generator reached the type-2 flip branch twice in 30k cases and never the low ballistic
  window (positive gravity only); the second one puts the eye behind the hero and uses negative `+0x1fc`.
  55 mutations: survivors are equality-only, commutative operand swaps, kind-4 t = 0.5 inside 0x114f6c0 (mask
  0x24e excludes kind 4) and |d| > 12 -> 11 (horizontal <= 10 and dy in [-2, 6] already bound |d| by 11.66).
- Replay: dev/zperch-1 + dev/zperch-2, gather 1,075,796 / issue 25,234 / selection 5,135 checks, 0 mismatches.
  Found while replaying: 0x28a8970 takes &Id (rcx = record + 0x9c) at both issue sites; `+0x15038/+0x15039`
  change during the issue because the sibling issues on other threads write them; zperch-1's tp_ledgeat cap
  (32 per frame, up to 70 calls) and 32-point curve dumps (paths up to 81 points) were too small (spec fixed).
- Not covered by either session: the type-2 flip (0xfaa060 from 0x114f6c0, 0 calls), CustomPointLaunch ignores.

## 2026-10-01 07:30 — HeroStateLedgeCrest

- Decoded processor (OnEnter, end point 0x1216d30, arc solve 0xf3ba10, TimeToEnd 0x1216e50, motion 0x12171e0) and
  driver (OnEnter, CheckTransitions with the HeroStateJump data, OnExit release blend). The clip only sets the
  clip rate; the motion does not read it.
- Oracle vs exe, 4M generated cases each, 0 mismatches: JumpArcSolve, TimeToEnd, motion (1.5M clip-rate resets).
  The first runs differed only in NaN payloads where clang commuted multiplies; the arithmetic is in `sf` now.
  Mutations of 12dt, 0.98 and the two 1e-4 guards fail the motion oracle (658k, 232k, 60, 44 mismatches).

## 2026-10-01 06:10 — vf129 and the AutoLaunchSling in HostZip

- Ported HTM vf129 0x111d9d0 (webzip.md 1.2) as `CrestTransition` (port/zip/webzip_crest.cpp, zip_crest.h); public
  `ZipTargetInit`/`SetZipPoint` in zip_td.h. LedgeCrestTD takes the type id constant 0x813f2053 (CRC-32 of the
  class name); zip_check checks the recorded .data value against it.
- HostZip runs the sling on its driver/processor (SlingCheckTransitions in check()). Two findings from the 5
  recorded slings: the sling processor's vf10 0x137fee0 sets +0x1b6 = 1 (SetupMotion then caps the distance by the
  hero position; port `ProcInit`), and the camera +0xd4 at entry is 1 after a swing (3 at every web-zip entry),
  so the camera modes became ZipFrame inputs.
- The host launch velocity takes the boosted setup (+0x90) with TraversalChargeBoost (Perks()), per volumes.

## 2026-10-01 04:35 — Tracker port, context head/tail in HostZip, final camera

- HostZip runs perch-issue's ContextHead/ContextTail (c4a156f). New ZipFrame inputs: `cameraFinal`, `fovRad`;
  config words +0x22c/+0x230 (3.0, 40.0) in zip.tzt (TSZIP003).
- The context camera +0x94 is HeroCameraManager vf17 0x1059220 with flag 1: 0x2985240 takes the camera
  system's final camera (list +0x78 of .data 0x9efee10, with shake and roll) when set; vf16 takes the base list
  and the override handles. It is not the previous frame's vf16 matrix (3167 of 3258 frames differ on
  dev/tracker-1). Renamed to `cameraFinal` (cbd84fe); the host passes its camera.
- Tracker port (0af53b0, a6a74b2): SetFallMode 0xf329f0, JumpState 0xf2fcd0, SetReleaseBlend 0xf33110,
  FallMomentum 0xf2d8d0 with 0xf2fe00/0xf30000, momentum reward 0xf37ca0. `tracker::Tracker` overlays the
  0x780 tracker bytes. tracker.spec extends existing hook names (merge) plus `trk_bonus` 0x15969b0.
  dev/tracker-1: tracker_fall_mode 691, tracker_release 216, tracker_momentum 1320 checks, 0 mismatches.
- The zip's 0xf33110 calls pass (ratio/2, ratio) (7241b70); zip_ct 1283 / 0 on testset.new.
- zip_host on dev/tracker-1: query 298,380 / start 1,527 / zip 3,437 / target 38,792 (head/tail on all 3,258
  frames; 241 frames with an ability lock held masked), 0 mismatches. Driver +0x317 is never written (masked).
- HostZip uses the ported tracker (a1d7674): ported.cpp passes `tun_->trk`, `tun_->cfg + 0xc00` and a
  TrackerHost (FallModeTag stand-in, BonusSum 1.0).

## 2026-10-01 03:35 — HostZip, constructors, host inputs

- HostZip (gta/plugin/src/msm2host/zip.{h,cpp}): manager update/state change, TM_TransitionWebZip prelude
  (HTM +0x7d3 bit 0, ZipInputGate 0xf3c840 press window, HTM +0x7c0 bit 28), TD build, driver/processor entry,
  CheckTransitions, probes + motion, targeting (fallback, context, aim, fan). RNG external (MSM2 shares one).
- The driver and processor are constructed on every zip entry (0x13805e0 sets every probe handle to 0xffff and
  +0x28c = 0; 0x1392b30 sets only the vtable and +0x108/+0x110). Before: outstanding vert_h handles and stale
  attach points at the next entry. Port: DriverConstruct.
- MoverStandard +0x716 = vf18 0x350ec00: 0 standing, 1 touching ground that is not standable, 2 airborne
  (3 frames before a landing in abilities_ground). [cache+0x128]+0x68: 24 frames per ground slingshot aim.
- Plane +0x214 keeps the wall-crawl mover plane after the crawl ends; the host now takes the mover plane.
- CheckTransitions reads the tracker state once for the exit anim id; a second read inside
  TM_TransitionSwingJump sees the state after 0xf329f0.
- corners_turns: 34 frames where the cone search 0x146c570 finds a registered zip point; HostZip asks
  ZipPoints::cone (the GTA world has none yet).
- Results: port-zip-13 query 342,976 / start 1,651 / zip 2,437 / target 22,574; testset.new (4 sessions)
  query 647,020 / start 6,815 / zip 479 / target 78,764; 0 mismatches.

## 2026-10-01 00:20 — port-zip-8: ground config and wall zips

- `port-zip-8` (zip_wall.pad, filtered spec, 63 MB, 4 zips), all 0 mismatches: zip_exitvel 32 (all 4 exits with
  the ground config getter 0x107d390, first coverage of td bit 23); zip_launchvel 21 (3 slingshots, charge-boost
  perk); zip_aim 11190 (326 with +0x246); zip_fan 291954 (326 with +0x246); zip_fallback 94132; zip_ct 869 (61
  calls, 4 swing-jump requests); zip_p_enter 104; zip_d_enter 60; zip_check 126; zip_effects 8; zip_setup 56;
  zip_duration 4; zip_motion 1098; zip_probes 5185; zip_td 16.

## 2026-09-30 23:30 — port-zip-10: ledge crest request verified

- `port-zip-10` (zip_fan.pad, 57 MB, 23 zips), all 0 mismatches: zip_ct 4923 (346 calls, 12 AutoLaunchSling, 22
  swing-jump requests, 1 ledge crest request with its td compared byte for byte); zip_probes 74834 (334 of 346
  with the fan, 6 steered); zip_p_enter 598; zip_d_enter 345; zip_check 690; zip_effects 46; zip_exitvel 176;
  zip_setup 322; zip_duration 23; zip_motion 6228; zip_aim 9201; zip_fan 294494; zip_fallback 97673; zip_td 90.
- Negative control: 0.45 -> next float in LedgeCrestTD gives 1 mismatch (td byte +0x48).

## 2026-09-30 23:15 — Caller filters, fan probes reached, ledge crest request, sling oracle

Commits 1806d96 .. c9f69f6.

- Caller filters in zip.spec (collision queries widened to the whole fallback builder 0x114e8b0..0x114f310, camera
  matrix, stick direction, CheckTransitions world calls, SSM_RequestState, camera mode hooks; ranges from the
  exe's chained .pdata entries and the call sites). Kept call counts in port-zip-7 with the new filters:
  fn_f2fcd0 8155 -> 22, zip_cam_mode 1536 -> 22, SSM_RequestState 104 -> 22, fn_112ede0 1183 -> 338.
- `port-zip-7` (web_zip.pad, frame+state+zip specs, 106 MB, 3069 frames, 22 zips), all 0 mismatches:
  zip_p_enter 578; zip_d_enter 330; zip_check (gate) 698; zip_effects 44 (22 camera modifier handles, the fixed
  dump); zip_ct 3798 (338 calls, 22 swing-jump requests); zip_exitvel 176; zip_setup 308; zip_duration 22;
  zip_motion 6084; zip_probes 28730; zip_aim 9207; zip_fan 294768; zip_fallback 109517; zip_td 114 (35 builds,
  22 requests, 24 attach points).
- `port-zip-9` (new `zip_fan.pad`, filtered spec, 56 MB, 23 zips): zip_probes 69734 checks, 0 mismatches, with
  the fan on in 299 of 342 probe calls and 17 steered by it (first coverage of 0x1396d00); zip_p_enter 598,
  zip_d_enter 345, zip_check 682, zip_effects 46, zip_exitvel 176, zip_setup 322, zip_duration 23, zip_motion 6156,
  zip_aim 9192, zip_fan 292088, zip_fallback 95786, zip_td 88, all 0 mismatches. zip_ct stopped at frame 3261:
  AutoLaunchSling with `+0x31c` (ledge crest), not recorded then.
- Ported the ledge crest request (`LedgeCrestTD`, 0x54-byte td, request 0x119fac0 with 0xb2383e0) and the force
  return request replay; zip.spec records hero_request_transition (filtered to 0x1380170 and 0x1395940), the
  entity handle round trip 0x34d2d20/0x34d2ea0 and the td type ids. Needs `port-zip-10` (queued).
- zip_oracle: SlingExitVelocity 0x1380750 against the port, 4,000,000 inputs: 989 NaN payload mismatches in
  vel.x with plain float code (operand order of f * dir.x), 0 after the rewrite with sf arithmetic;
  JumpAnimId 0x1392d20, 900 inputs (types/states 0..9, 16 and the wrap edges, all flag pairs), 0 mismatches;
  StickCone 4,000,000, 0 mismatches.
- Ground config (td bit 23, 0x107d390): 0 calls in port-zip-7/9; only 0x107d430 is used in free roam so far.

## 2026-09-30 22:25 — Probes, launch solver, CheckTransitions, sling, vf19, td build, +0x1503f cone

Commits bcd9165 .. cb72f90. Dev sessions (Miles, midtown, `zip_wall.pad`): `port-zip-4` (433 MB, 2857
frames, no zip), `port-zip-5` (483 MB, 2983 frames, 2 zips, 3 slingshot launches).

- port-zip-5, all 0 mismatches: zip_p_enter 52; zip_d_enter 30; zip_check (gate) 62; zip_ct 338 (30 calls, 2
  swing-jump requests); zip_exitvel 16; zip_launchvel 21 (3 calls, all with the charge-boost perk); zip_setup
  28, zip_duration 2, zip_motion 540; zip_probes 2550 (30 calls; the fan was not active); zip_aim 8946 (321 with
  +0x246); zip_fan 213509; zip_fallback 70629. zip_effects 4 checks, 1 mismatch: the camera modifier handle,
  from a spec bug (`[rax]` dereferences); fixed in the spec, needs port-zip-6.
- port-zip-4: zip_launchvel 21, zip_aim 8571 (298 with +0x246), zip_fan 235619, zip_fallback 72832, 0 mismatches.
- Dev session 3 and the 9-session test set rerun after replacing the local F/sqrt/neg/HLen copies and inline
  normalize idioms with the math.h helpers (docs/re/math.md): unchanged counts, 0 mismatches.
- zip_oracle: 0x1457950 vs StickCone, 4,000,000 generated inputs (NaN, denormal, zero, axis, large mixed in),
  0 mismatches; negative control (one-bit change of the 2/pi constant) 1,658,517 mismatches.
- Fixed in tests: zip_check kept pointers into temporaries (segfault); zip_probes looked for the old hook
  name zip_vol.

## 2026-09-30 20:25 — Targeting (aim, fan, fallback) and exit timing verified

- Recorded `dev/port-zip-3` (20 zips, 3214 frames, 371 MB) with frame/state/zip specs and the collision query
  hooks. `zip_target` on it: zip_aim 9645 checks (3215 calls), zip_fan 296017 checks (3215 calls), zip_fallback
  115676 checks (3562 calls, 1789 with a target); all 0 mismatches.
- Session 3, other tests: zip_p_enter 523, zip_setup 280, zip_duration 20, zip_motion 5022, zip_d_enter 300,
  zip_check 578 (20 exit jumps, 259 closed-gate frames), zip_exitvel 160; all 0 mismatches. zip_check on
  session 1: 663, session 2: 756, 0 mismatches.
- The aim mismatches of session 2 came from the camera: the context copy (+0x94, vf17 0x1059220) is one frame
  behind; the aim reads vf16 0x1059030 (hook `cam_matrix`).
- Fan length is 128 m, 150 m with +0x246 (vblendvps picks 128 when +0x246 == 0).
- Fan flags +0x15038..+0x1503a change during some fan calls (20 in session 3) without the fan writing them
  (writers 0x114b750/0x114b8f0 are pointer-called, 0x114bd20 is called from 0x11520c0); the test takes them from
  the post dump.
- Files: `port/zip/webzip_target.cpp`, `port/include/msm2/zip_target.h`, `tests/zip/zip_target_test.cpp`,
  `webzip_driver.cpp` (ExitAirTime), `zip_driver_test.cpp`, `zip.spec`, `docs/re/webzip.md`.

## 2026-09-30 20:05 — Motion, entry and exit velocity verified on dev sessions

- Recorded `dev/port-zip-1` (21 zips) and `dev/port-zip-2` (24 zips) with frame/state/zip specs.
- Results on `dev/port-zip-2`: zip_enter 633 checks, zip_setup 336, zip_duration 24, zip_motion 6588 (366 frames),
  zip_driver 360, zip_exitvel 192 checks; all 0 mismatches. `dev/port-zip-1` the same except zip_exit (hero
  position dump expression was `[[rcx]]+0x30`, fixed to `[rcx]+0x30`).
- Only the outdoor WebZipSetupConfig getter (0x107d430) ran in both sessions; the indoor, ground-cfg and combat
  configs are untested. No frames with root motion (+0x1bd).
- Driver fields written by the entry effects vf19 0x1394c10 (+0x28c, +0x2e0, +0x313, +0x314) are not ported;
  they feed only web-line visuals (0x13959f0, 0x1397370, 0x1397b90).
- Session 2 also has world-query hooks (collision issue/result, stick direction) for the target tests: 331 MB.
  They are too heavy for the test set as is (about 1.4 M calls per session); see the targeting entry.

## 2026-09-30 19:26 — Incident: stopped msm2-harness's game

- I ran `msm2.py lock port-zip && ...; msm2.py record ...; msm2.py stop; msm2.py unlock` as one line. The lock was
  held by msm2-harness, so `lock` failed, but `stop` and `unlock` still ran: they stopped the game of
  msm2-harness's `record_testset.py --dev high_swings` (gamescope 260532) and removed its lock. port-attach then
  took the lock. msm2-harness's `record_testset.py` (pid 260527) was still running afterwards.
- From now on every lock use is `set -e` guarded: nothing runs unless `lock port-zip` succeeded.

## 2026-10-02 01:30 — HTM +0xa7c write watch (dev/a7c-watch-1, -2)

- The harness has a hardware write watch now (`watch <expr> <len>`, harness/hook/README.md). Two hitches takes
  (Miles, midtown, same pad and stalls as the test set): -1 armed on the first HTM input update 0x113d250, -2 on
  TransitionWebZip 0x111b670's tm. Both caught only the state-change zero store 0x1139b18 (100 and 93 writes) and
  read +0xa7c = 0 at every transition (-2: 1,160). The test-set takes of the same pad have it 1 at 55 (19:57) and
  32 (testset.new) transitions, so the value depends on the take; its writer is still unknown. It only picks the
  exit jump anim (JumpAnimId 0x1392d20) at those starts.

## 2026-10-02 15:45 — Zip mover up

- The host entered the zip with up (0, 1, 0) instead of MSM2's mover +0x600 (zip_enter compares up0 against
  +0x600), and skipped batch A 0x1392450's SetUp 0x3509be0(mover+0x5f4, SlerpDir 0x3129880(+0x138, Y,
  clamp(TimeInState * 4, 0, 1))) between vf25 and MoverStandard_Move. Ported as `zip::BatchUp`; the host's
  ZipFrame carries `moverUp` and zipMotion sets it before the facing.
- New zip.spec hooks zip_up_tis (0x3673d70 from 0x1392514, post xmm0) and zip_up (0x3509be0 from 0x1392569, up)
  and test zip_up. Dev session dev/zip_wall (record_testset --dev zip_wall zip.spec, game-time pads):
  132 checks, 0 mismatches, 44 zip frames. Call seq numbers are per hook, so the test pairs by frame.
- No zip in the test set enters with a tilted up (zip_p_enter mover +0x600: zip_wall 2, web_zip 24, zip_fan 25,
  zip_back 3, swing_walls 4, hitches 5 enters, all y >= 0.999), so the lerp is the identity on everything
  recorded. zip_up reports 0 checks (FAIL) at head until the next test set records the hooks.
- Offline tse_game peter_jump_zips after the change: ZipEnter / ZipExit / swing jump requests unchanged.

## 2026-10-02 16:30 — Seeded takeoff facing

- MSM2 often jumps off at an angle to its facing: peter_jump_zips at script frame 93 faces -30.1 deg (JumpLocal
  OnEnter pre xform row 2, atan2 z x) and jumps toward -65.2 (request +0x34). The seed turned only the request's dir
  onto the spot heading and the ped faced the spot heading, so the host jumped facing its dir: 35 deg off, and at
  zip 1 (105) its target sat on the other side of its facing (host +11 deg, MSM2 -17).
- swing_enter_jump / tse_game --enter-jump now take FX FZ, the hero's forward at the takeoff, turned with the dir;
  sbs_host's msm2rec writes it as the takeoff file's third line (the cached _takeoff.txt files are regenerated).
- Offline tse_game peter_jump_zips (answer_diff, angles in MSM2 yaw, host turned by the path rotation -92.2):
  takeoff facing -30.16 vs -30.13; zip 1 entry -41.3 vs -44.17; zip target relative to the facing -9.7 vs -17.3
  (LS geometry), the zip turns 7.9 of it (81 %) vs MSM2 14.1 (82 %); zip 2 +9.4 vs +11.1, turns 80 % vs 80 %.
  JumpEnter '+0x34 dir yaw from forward' at 93: 35.11 both (was 0 vs 35).

## 2026-10-02 17:20 — Recorded zip hands in every hand draw

- sbs-20261002-163023 peter_jump_zips: both GTA zips attached with the other hand than MSM2 (td +0x83 0x1000 vs
  0x2000 at 105, 0x2000 vs 0x1000 at 150), offline tse_game matched. answer_diff now prints the attach points in
  the hero's frame (td +0x3b / +0x4f minus hero position, on rows 0-2): GTA zip 1 had one point, side +37.5,
  forward 43.6, taken by the left hand; MSM2 took a point at side +32.5, forward 104 with the right.
- The fan's one-point cases pick the hand with their own RNG draws (0x114d3c0 forward probe: a random side;
  0x114e8b0: one of two columns, or both above 15 deg), which drew from the RNG, not from zip_hands. FanQueries
  gains SideRandom(); with recorded hands every hand draw returns MSM2's hand of the next zip (0 keeps right,
  1 << 15 left). Cases where the geometry gives one side and no draw keep the geometry's hand.
- Fail-fast: a host zip past the recorded count throws ("MSM2 zipped N times") at the entry.
- Offline peter_jump_zips: hands RL same as before (td +0x83 same 2 of 2); forced LR: zip 1 stays R (one-sided,
  no draw), zip 2 follows the seed (R).
- GTA sbs-20261002-180950 then took both hands (0x3000): 0x114e8b0's draw above 15 deg with both columns hit
  chooses both points or one, and it got the hand bit (R -> both; the rezip byte +0x60 then skips the td pick).
  That draw is FanQueries::PairRandom now: one point when MSM2 attached one hand, both for '-'. On 180950's fan
  zip 1 takes B (R, side -12.8 forward 123; MSM2 R at +32.5, 104).

## 2026-10-02 18:45 — Zip mover flags (no mover fall in the zip)

- gta-host (18:21) saw the host's zip position step fall short of its own vz * dt. Offline tse_game too: against
  MSM2's position steps the shortfall grew 1.7, 5, 8.6 ... 66 mm over zip 1's 12 frames, ~9.8 m/s^2: the mover's
  own fall vf22 0x350f230 ran in the zip.
- HeroStateWebZip OnEnter 0x1390520 (0x13906a7, unless td +0x83 bit 3) sets MoverStandard +0x77c |= 0xa0 and
  +0x154 |= 0x10; its OnExit 0x1391040 (0x139110a) clears them and sets the up to (0, 1, 0) (0x3509be0, constant
  .data 0x52f5cb8 = 1.0). Ported as ProcEnterMover / ProcExitMover; the jump's OnExit (leaveFall) had cleared
  0xa0 at the zip start and nothing set it again. The enter waits for the left state's OnExit (zipEnterMover_,
  applied at the zip's first motion).
- Offline peter_jump_zips after: position steps equal MSM2's to 0.1 mm on every zip row of both zips (105-116,
  150-163); before: 2-66 mm short.

## 2026-10-02 21:25 landing choice (row 10, 1dcdca65)

- Ported HeroStateFallLocal vf28 0x12d3d70 with its landed step 0x12d4b40, and HeroStateJumpLocal vf28 0x12ea100,
  as FallLanding / FallLanded / JumpLanding (port/state/landing.cpp, msm2/state_landing.h). They pick RollLand
  (processor anim 0xa261b622), JumpLand (stick held ahead, soft landing, short drop) or JumpLandIdle and build
  the transition data from the ctors 0x12c4920 / 0x12e5f60 / 0x1365e90.
- state_landing_oracle runs the exe functions against the port on fake drivers: 200000 cases each, 1.2M checks,
  0 mismatches. Requests of the original (RollLand/JumpLand/JumpLandIdle): fall 59898/4615/135487, jump
  0/19122/150813. Unwritten ctor bytes masked: +0x1d..+0x20 all, RollLand +0x23 +0x82..83, JumpLand +0x3b..3e
  +0x5b, Idle +0x3e..3f +0x52..53.
- One finding from the oracle: Jump's run landing takes the parkour event's +0x144, its idle landing +0x154.
- Not hosted yet: air.cpp Landing() still hands the landing to GTA.

## 2026-10-02 22:30 JumpLand and JumpLandIdle states (row 10)

- Ported every JumpLand / JumpLandIdle override except JumpLand vf40 (Run's): processors (enter, reset, exit, anim,
  vf25, JumpLandIdle's root-motion move and vf28) and drivers (reset, enter, transitions, exit, vf23, jump vf45,
  vf51, vf52, event handler). JumpLandIdle's TM calls share LandTmEnv with JumpLand.
- state_jump_land_oracle 10.8M checks, state_jump_land_idle_oracle 12M checks, 0 mismatches. Mutants caught: 6/6
  on JumpLandIdle once the transform and root motion got 15 % special values (the add-order mutant needs two NaN
  products in one sum).
- land_states.spec (cfee6e74) adds the callees the replays answer from: TM +0x68, time in state, 0x115e000,
  tracker mode, 0x3471260, anim transition request, driver vf37 / vf20, mover velocity, clip lookups, window reset.
  JumpLandIdle's check had been left out of the callers of TM 6f8/b0/70/2a8. Replays state_jump_land and
  state_jump_land_idle wait for a recording with it.
- GTA sbs-20261002-214403 peter_jump_zips (diagnostic): checks pass, sbs_diff fails: the host lands at 290 on the
  GTA street, Peter falls to 333; zip 2 takes the other attach point (td +0x83 0x2000 vs 0x1000).

## 2026-10-02 22:40 HeroStateAnimMotion and RollLand (row 10, b3d2efb4)

- RollLand overrides only the processor reset / exit and the driver reset / enter / exit / vf19..vf23; the work is
  in HeroStateAnimMotion: processor enter 0x12c4760 (graph variables from the data, the anim request or rate 1,
  mover flags), driver enter 0x12c4bc0 (the clip's variables, vf19 on it, camera mode, subscriptions), check
  0x12c4ee0 (Death, Swim, vf21, JumpLand with the speed along the mover's up, Fall, vf22 jump, Run in mode 1/2/6,
  then vf23 Idle / StrafeStand from the clip's 0x372bbe14 range), vf19 0x12c53a0 (the clip's end, run and idle
  ranges with their AllowJump/AllowIdleTransitionEvent payloads). port/state/anim_motion.cpp,
  msm2/state_anim_motion.h. RollLandData became AnimMotionData (the 0x12c4920 data is AnimMotion's).
- state_anim_motion_oracle: 22 functions, 200k cases, 30.8M checks, 0 mismatches; stub constructors and decoders
  give the clip events. Found by it: RollLand vf23 passes its own dl through to TM +0x68, TM +0x68's +0x176 byte is
  raw (LandTmEnv::Tm68 takes bytes now), 0x1134e30 leaves +0x15..+0x17 and +0x99's high nibble unwritten. Mutants
  5/8 fail; the 3 survivors (add and max order in the speed) only differ on NaNs, where the speed is 0.
- land_states.spec: AnimMotion check callers on TM 70 / b0 / 68 / 2a8 / 6f0 and the mover velocity, hooks ld_apos
  0x29ba760 and ld_indoors 0x11389b0, so a RollLand replay can run when a set has RollLand landings.


## 2026-10-03 00:50 HeroStateIdle processor and driver (row 10)

- Processor 0xb2503d0 (port/state/idle.cpp) and driver 0xb2507c0 (port/state/idle_driver.cpp), msm2/state_idle.h.
  IdleData is the shared base of JumpLandIdleData (TransitionDataInitBase in msm2/state.h).
- state_idle_oracle 100k cases 13.3M checks, state_idle_driver_oracle 100k cases 7.7M checks, 0 mismatches.
  Found by them: vf23 is a tail call to SetGraphFloat (Ghidra had inlined 0x28cebc0's body), OnEnter calls vf32,
  played = played || ok (a byte), and three NaN compares (setbe in 0x1361d70, setae in vf31, cmovb in phase A).
  vf19's facing normalize multiplies v*k: NormVK_MaxZYX, math_oracle idiom 16.7M/0.
- Mutants 16/17 at 20k cases; the Norm order one needs an inf and a NaN component (found at case 76,890).
- sbs_spot zip and land rejects (a9544f01, queued 00:20).

## 2026-10-03 02:40 Landing choice hosted, ground driver started (row 10)

- AirDriver::land: the driver's vf28 (FallLanding 0x12d3d70, JumpLanding 0x12ea100) on LandingCalls, every TM
  request accepted and kept in AirDriver::landing() (RollLand / JumpLand / JumpLandIdle data and FallLanding's
  turn). Perch from the landing is TransitionPerch(force 1). Camera land leveling 0x1062590: LandCameraSettle
  (port/state/landing.cpp) on HostCamera::settleSlot(0), air_crest_camera_oracle 12M checks 0 mismatches.
  Unknown answers throw: RunLandMaxFall (read only with [cache+0x1c0], null on every frame) and the tracker
  prediction reset. TSAIR015 adds DiveImpact.DiveImpactTime (+0x1ce0); high_swings.tsair15 is the tsair14 with
  that field inserted (checked against dev/ground_jump). air_host 27 sessions 93460 checks, airdive_host 56101
  checks, 0 mismatches.
- falls_landings (testset.new) has 19 JumpLand landings, 0 JumpLandIdle, 0 RollLand; Idle is entered 12 times, from
  JumpLand's TM +0x68. Recorded order on the Idle entry frame: the old state's check and TM +0x68, its processor
  exit, Idle driver OnEnter, processor OnEnter (vf27 plays), phase A (vf19, message -> processor vf28), phase B
  (look message -> vf28). Later frames: CheckTransitions (vf20, vf21 -> vf22), phase A, phase B. The processor's
  update vf20 0x1360910 has no hook in that set: idle.spec idle_pupdate added, and idle_global for the fidget gate
  0xa8e4d0(0x9937b60).
- MSM2's Idle data from JumpLand: base +0x05 the position, +0x22 the packed yaw (flags bit 4 clear, so the
  processor's facing is 0x3674d60's). YawToByte 0x3505fa0 / ByteToYawDir 0x35064d0 in msm2/math.h, math_oracle
  16.7M / 256 inputs 0 mismatches. TransitionIdle 0x1103080 (the Idle request every state makes) is not ported yet.

## 2026-10-03 03:10 Idle and Run hosted as one ground driver (row 10, queued c803c32d)

- Ported with exe oracles (idle_request_oracle): TransitionIdle 0x1103080, PathBlockedStop 0x1103a90 (TM +0x88);
  TransitionRun 0x1103340 (run_request_oracle); mover Face 0x35144f0 / Hold 0x3514aa0 (mover_oracle picks 50-53).
  The TransitionIdle gate 0x1138320 is stickMin 0x99c1820 < TM +0x7d4 && StickGate 0x144ec00 (true on the host).
- msm2host/ground.{h,cpp} HostGround: Idle's driver and processor on the host, HostRun as a member. Internal
  transitions complete in the same frame: a TM request (TransitionIdle / TransitionRun / PathBlockedStop) only
  records the next state; the current state's OnExits run, then the next one's activation, OnEnters, graph advance,
  phase A and B. Run's idle and blockedStop stay inside; its other exits go to GroundHost.
- Idle's env answers: the request stamps base +0x05 = actor position and +0x22 = YawToByte(actor row 2) (4 of 4
  falls_landings entries); IdleData type id 0x8099d5a6. FidgetData {3, 8, 10, 18} at block +8 (class defaults vf10
  0x1f03050 = 3/5/30/60 under heroconfigshared FlavorAnim.FidgetData; only Venom overrides). Look limits 0x99c191c
  30 deg, 0x99c1918 65 deg. Vf20's TM slots: 0xb0 fall, 0x3e0 zip(2), 0x6b0 perch, 0x2a8 groundJump(3, 0x22, 0.2),
  0xc8 roll(0.2), 0x6b8 beamMove(0), 0x640 wallEngage. MessageBase 0x3674ba0: Motion+Facing -> mover::Move(turn =
  snap), Facing -> Face, else Hold. MoverTurn 0x35137d0 = mover::RiderRotation (now public). 0xf0c660 is drop_edge
  on the DropoffHunter (env renamed DropEdge).
- STAND-INs: fidget gate 0xa8e4d0(0x9937b60) true (fidget mode 2 never occurs in falls_landings or abilities_ground;
  idle_global in the 05:00 take decides), processor update vf20 placed after the graph advance (idle_pupdate),
  graph +0x74 / +0x48, forced graph update 0x28ce350, look clamp 0x1459690, tracker path probe 0xf31740, camera hint,
  ability lock writes. Throws: 0x28ce770 (random start), fidget picks, combat, leg IK, forced run direction.
- tests/host/ground_host (stand 120 frames; push after 30, release at 90: Run within 10 frames, >= 1 m, Idle within
  1.5 s; two runs identical) builds; it needs data/gta/tuning/run.tsrn (run_tuning.py on ground_move.spec, 05:00).
- HostRun bug: ProcEnv::GraphU (0x28cc260) reads graph.Var, but 0x28cc260 is the tag read (Idle's GraphTag) and
  Run's 0x28ce990 writes go to SetTag, so GaitIndex (0x6341694) and the 0x557e5c21 slope reads see 0.

## 2026-10-03 Codex continuation: transition windows and ground checks

- Preserved all seven transition-window WIP paths, committed bbdf4b2b and fae7e649. Shared headchecks passed
  the Linux tree and Windows plugin for both commits. TransitionWindow init/fill/flags and the complete
  0x11a0420 exit chain are exe-oracled. Fill's return is checked as well as the window and call log.
- fae7e649 `state_transition_window_oracle`: 300k cases, 1,800,000 checks / 0 mismatches
  (`data/scratch/zip-port/window-oracle-final.log`). `state_jump_land_idle_oracle`: 300k cases,
  12,000,000 / 0 (`landing-oracle.log`). Repaired landing captures: 3 sessions, 6,500 / 0
  (`repaired-landings.log`); dev/post0005-ground 340 calls, peterground 145 calls, dodge none. Replay
  accepts the actual recorded window size, 0x20 or 0x30; it does not hide the old truncated-capture failures.
- bbdf4b2b `ground_host` with abilities' generated run.tsrn: Idle 120 frames with no drift, Run at frame 30
  after input at 30, Idle at 93 after release at 90, 8.61 m travelled at release, and two runs byte equal.
  Evidence `data/scratch/zip-port/ground-host.log`. Host integration belongs to swing-host, handoff posted.
- IdleLocal vf21 0x1363f40 runs allow-idle 0x1361c60, clip-ended 0x1361c20 (unused result), and exit-ready
  0x1361ca0. In clip modes each reads TimeInPhase separately. Fixed the cached single read and extended
  idle_driver_oracle to log and vary all three answers. New `state_idle_driver` replays vf12/vf20/vf21/vf22/
  vf23 from idle.spec and ground_move.spec, checking nested call order, TM arguments, result and driver bytes.
  Shared 3b7b6ba2 oracle: 100k cases, 7,700,000 / 0 (`idle-driver-oracle.log`). Replay then exposed derived
  dispatch: AimModeIdleLocal vt 0x545ddf8 vf20/21 0x1357600/0x1357640, IdleChargeJumpLocal vt 0x545f1c8
  vf22 0x1362f40, JumpLandIdleLocal vf23 0x1366840. 4d12b338 follows those boundaries and applies the callee's
  recorded driver writes. Existing jli_dvf23 now supplies the landing override; the other three hooks are
  requested from msm2-harness. It reports missing old inputs rather than aborting the set.
- Shared 4d12b338 replay: dev/post0005-peterground 79,679 / 0, dev/post0005-dodge 13,720 / 0;
  dev/post0005-ground 391,689 / 500 (188 AimModeIdle and 312 charged-Idle boundary calls not recorded).
  Whole pinned testset.1003-0354: 32 sessions, 67,924 checks / 29,153 mismatches, mainly absent helper and
  hold/stance dumps in its old Idle spec. Evidence `idle-driver-{dev,set}.log`. This is not verified.

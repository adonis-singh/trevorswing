# claude-landstate: the ported landing state in the GTA host

User feedback on phase1-fall-landing-20261005-025004 (gta/harness/sbs/peter_fall_landing.json, main 7a9e6b3d5): the
landing after the swing release plays `trevorswing@land:land_tocrouch` and should be a roll. Scratch:
data/scratch/claude-landstate/.

## 2026-10-05 what the port and MSM2 chose

**Port (standalone replay).** tse_game with the session's own argv (answers_peter_fall_landing/invocation.json, my
build of main 60a931a6e plus a temporary print in `Ported::airFrame` on `AirDriver::Result::Land`; replay0/). Touchdown
at script row 557 (GTA log 5246, same row): FallLanding 0x12d3d70 requests **HeroStateJumpLand** with anim
**0x41553f1f Fastfall_Land_Roll**, fallDist 45.71 m (driver +0x300 start y minus hero y), vy -49.22, planar mover speed
12.82, type 0xb, +0x45 = 1, f59 0, no transform. Inputs: stick magnitude 0.9671 (>= 0.04: moving), stick direction
(-0.077, 0, 0.997) against actor forward (0.010, 0, 1.000) (ahead), hardLand 0, Fall +0x3ac clear, [cache+0x1c0] null
(no run-landing fall limit), processor landing anim +0x4b4 = fall_land 0xf7d9c7f9 (not 0xa261b622, so not RollLand),
tracker fall mode 2 (FastFall), which sets the JumpLand anim to 0x41553f1f. The task's "16 m, vz -17.8" is the height
under the takeoff roof and an early-fall speed; at touchdown the GTA log has v = (-1.04, -13.96, -49.06) m/s.

**MSM2 (dev/peter_fall_answer_1004).** states.py: HeroStateFall 483, **HeroStateJumpLand 610** (pad lx 14000, ly
32767 held), HeroStateFall 621, HeroStateBeamMove 623. The hero graph's layer-0 request at 610 is **0x41553f1f**
(Fastfall_Land_Roll; anim_request on the swing graph 0x22805720, scratch native_req2.py), i.e. JumpLandData.anim with
tracker mode 2: the same branch and the same roll clip as the port. Soft although the fall lasted 127 rows (4.2 s >
3.5 s in mode 2) means Fall processor +0x4d0 (vf27) was clear. The recording's state_enter dump holds only 0x28 bytes of
the JumpLand data, so native fallDist/vy/speed are not available. MSM2 left JumpLand 11 rows later into Fall (rolled off
its roof edge); the host's roof is different geometry after the split (168).

## Why the host played land_tocrouch

`nativeGround_` is true only for a `Seed::ground` start (standalone Idle/Run, tse_game --ground 1) and is cleared by
every `reset()`. In Phase 1 GTA owns Idle/Run, so on `Result::Land` the host discarded `air_.landing()` and set
`grounded_`; Host::exit then played land_tocrouch (STAND-IN). The landing states were already hosted (HostGround:
JumpLand on HostRun, JumpLandIdle, RollLand) and Phase 1 already hands back from a hosted ground state when it reaches
Idle/Run (the charged-Idle path).

## Change

- ported.cpp: `Result::Land` always runs `nativeLanding(air_.landing())`; HostRun/HostGround are made in `reset()`
  (every entry passes it) instead of at two entries. The landing state runs until it exits into Idle/Run, which hands
  back to GTA (velocity: the state's move); its other exits (Fall, jump, wall, zip, mount) stay in the traversal. The two
  GTA-ground stand-ins (forced jump request +0x9a bit 0, Move on layer 0 before a mount) no longer apply while a hosted
  ground state holds layer 0 (`move_ == Move::Ground`).
- host.cpp: the landing grunt fires at touchdown (first hosted ground frame), not at the later hand-back.
- anim.h: land_tocrouch stays only as the STAND-IN for the ground exits with no hosted landing state (zip, wings, wall
  run/crawl, perch, mount, vault, swing kick, slingshot).
- sbs_diff.py: HOST_STATE maps idle, run, jump_land (HeroStateJumpLand), jump_land_idle, roll_land; the engine map
  had jump_land as HeroStateJumpLandIdle.

Replay after the change (replay1/): jump_land 558..645 playing 0x41553f1f (fastfall_land_roll, baked in
trevorswing@class), 9.1 -> 4.6 m/s, then Run (Move 0xdfaef7c8, baked) and hand-back at 646 at 5.1 m/s.

RollLand from a fall: FallLanding requests it only when the Fall processor's landing anim is 0xa261b622
(Vehicle_Car_knockedOff_Fail, FallRequest +0x04 of a vehicle knock-off TransitionFall); no hosted transition makes
that request, and its default roll class 0x629b87a0 is in neither hero's animset. HostGround's RollLand stays covered by
ground_host's landingScenario.

Tests (worktree build): ground_host adds gta_fall_landing (Phase 1 fall from 40 m onto the floor): stick forward ->
jump_land at 51, class 0x98901568 (land, tracker mode 3), hand-back 96 in run at 5.03 m/s; released -> jump_land_idle
at 51, hand-back 68 in idle at 0. gta_charge's hand-back moved from the landing (291) to Idle 308 (its landing now runs
JumpLandIdle). ground_host, perch_takeoff_host, dodge_binding, camera_seed_oracle, clip_events_test: 5/5 PASS.

GTA confirmation (not run here): `session.py --owner <o> --name phase1-fall-landing sbs_host.py run
sbs/peter_fall_landing.json`, then sbs_diff/feelcheck. Expect host states fall -> jump_land at ~5246 with anim
fastfall_land_roll, hand-back from run ~89 rows later. Watch landing_falls: with the stick still held GTA's Trevor
runs on after the hand-back.

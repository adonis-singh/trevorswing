# claude-groundexit: the traversal states' ground exits in the GTA host

Task: remove the ground-exit stand-ins (GOAL "Mode switch": a landing becomes a GTA run or roll), so every traversal
state reaches the ground through the MSM2 state it requests, then hands back from Idle/Run as claude-landstate's
Jump/Fall landings do. Worktree data/worktrees/claude-groundexit, scratch data/scratch/claude-groundexit.

## 2026-10-05 Ground exits

**Before.** Wall run TryRun / TryIdle answered false; TopMount's run / idle, SprintMount's idle / move / jumpLand,
VaultDismount's exits, LedgeVault's run / idle, the perch walk-off, the wings and swing landings and the slingshot's
idle answered true without a request, set `grounded_` and handed back with land_tocrouch (STAND-IN).

**Native next state per exit** (port headers, docs/re, decomp; counts: transition pairs over testset.1004-0159):

| Exit | Native request | Test-set pairs | Host now |
|---|---|---|---|
| WallRunMove TryRun / TryIdle (CheckTransitions 0x1422150, under 0.2 m, not running up, after 0.1 s) | TM +0x70 TransitionRun(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, ...) / +0x68 TransitionIdle(0, 0, 0, 0, -1, 0, 1.0, ...) | WallRunMove->Run 3 (low_swings 1, swing_walls 2) | hosted |
| WallRunTopMount at its clip's end | TransitionGroundJump, TransitionRun(1, ...), TransitionIdle(1, 0, 0, 1, -1, ...) | top in 25 sessions | hosted |
| SprintMount | TransitionIdle(0, 0, 0, anim != 0, anim, ...), TransitionRun(type, 0, 1, anim != 0, anim, anim, 0x6c5e4010, 0.01, ...), JumpLand data (+0x46 \|= 0x40, anim, var, speed, type 8) | ->Run 9, ->Idle 1 | hosted |
| VaultDismount 0x133e050 | TransitionRun(type, 0, 0, 0, anim, anim, ...), TransitionIdle(0, 0, 0, anim != 0, anim or -1, ...), JumpLandIdle (-5, 1, anim, type 1, +0x33), JumpLand (+0x46 \|= 0x40, anim, 1, -5, type 1, +0x45) | ->JumpLand 2 | hosted; StrafeStand stays a STAND-IN false |
| LedgeVault 0x121a080 | TransitionRun(1, ...), TransitionIdle(1, 0, 0, 0, -1, ...) | 0 | hosted |
| Perch walk-off 0x1204a40 | RequestTransition HeroStateRun: ctor 0x1301d00, 0x1302190 (+0x33 speed, dword +0x37 type), +0x3f speed, +0x43 packed stick | BeamMove->Run 2, BeamIdle->Run 1 | hosted |
| Wings landing 0x143d9d0 | JumpLandIdle (two forms) or JumpLand (+0x43 packed velocity direction, +0x3f 0.35, anim 0xe2b1d3ad) | Glide->JumpLand 1 | hosted |
| Swing step 8 (0x1330070) | JumpLand (40, -40, 40, type 0x11, +0x45 1); JumpLandIdle only with LandingEnabled (0 in every recording) | Swing->JumpLand 2 | hosted |
| Slingshot 0x1311540 | TransitionIdle(1, 0, 0, 1, 0x1e6e13d8, 0, 1.0, 0, 0, 0, 1, 0.0, 0) | 0 | hosted |
| Zip 0x1394750 | never a ground state (SwingJump 134 of 134) | | no change (anim.h comment) |
| Swing kick (MeleeTweakSync, melee CheckTransitions 0x1249e80) | on the ground (+0x6dc >= 0) after the clip / proc +0x444: GroundJump, HeroStateMeleeLand 0xb23b6c0 or MeleeLandIdle 0xb23b7c0, then AnimTransition | ->Fall 4, ->WallGrasp 1, never ground | NOT PORTED: 0x1249e80, MeleeLand, MeleeLandIdle; the host throws on ground contact |
| Wall crawl ground() | (claude-wallcrawl) | | land_tocrouch STAND-IN kept for it alone |

**The packed direction.** TransitionRun's forced direction, the walk-off's and the wings landing's +0x43 go through
0x13020c0 -> 0x36fd9c0 -> [.data 0xc258ae0] vf3, the `UnitVector` type serializer (UnitVectorSerializer, vtable
0x83803f8, registered by 0x36fd9f0): sign bits 0x8000/0x4000/0x2000, 126/(|y|+|x|+|z|) scaled x (6 bits, folded
past 0x40) and y (7 bits), stored byte-swapped (0x3079930); unpack vf4 0x314e6f0 scales by the constructor
0x314e5f0's 0x2000-entry table and renormalizes. Run's OnEnter 0x13027c0 decodes +0x43 (0x1301e00) and keeps it when
0x35365e0 resolves no entity. Ported: msm2::UnitVectorPack / UnitVectorUnpack (port/math/unit_vector.cpp);
math_oracle UnitVectorPack 16,777,216 inputs and UnitVectorUnpack all 65,536 words, 0 mismatches. The host's mover has
no platform entity (0x28a8970 of [cache+0x100] +0x88 and the walk-off's 0x35135e0 resolve none), so no frame turns the
direction. Observation: natively Run's +0x280 is unpack(0) = (0, 0, 1) for unforced entries; the port's RunEnterData
keeps 0 then (read only while the timer runs).

**Code.** HostGround: requestIdle / requestRun (the ported TransitionIdle / TransitionRun, private Requests made
public as requests), request(RunEnterData | JumpLandData | JumpLandIdleData | AnimMotionData), enterRequested; the
old enterIdle / enterLanding are this pair. Ported: groundRequestIdle / groundRequestRun (actor as at the call),
groundEnter (after the requesting state's OnExits) and groundHandBack (Phase 1: Idle/Run hands back, the rule
nativeGroundFrame had); every exit above calls them. HostRun's landRunData decodes +0x43 while the timer runs.
WallRunHost::run / idle take the request arguments.

**Tests** (worktree build): groundexit_host (new, fixture groundexit_world: box regions far from LS with their own
ledge paths), 7/7 PASS:

```
wall_topmount: fall@0 wall_run@6 run@27; class dfaef7c8 move_l0, hand-back 27 in run at 9.36 m/s
wall_tryrun: fall@0 wall_run@1 run@4; hand-back 4 in run at 6.54 m/s
wall_tryidle: fall@0 wall_run@1 idle@4; class ecb475a5 idle, hand-back 4 at 0.00 m/s
mount_run: fall@0 sprint_mount@5 run@22; hand-back 22 in run at 9.36 m/s
mount_idle: fall@0 sprint_mount@5 idle@22; hand-back 22 at 0.00 m/s
perch_walkoff: beam_idle@0 run@39; hand-back 39 in run at 0.67 m/s
wings_land: fall@0 glide@7 jump_land@66 (e2b1d3ad wingsuit_to_land) run@110; hand-back 110 at 4.71 m/s
```

Not driven in a box world: the swing landing (the ported swing keeps the hero off the floor in every low swing tried),
VaultDismount and LedgeVault (no vault reached from the air), the slingshot's Idle (0 in the test set). They run the
same request / groundEnter path.

Also: ground_host, wallrun_host 126/0, run_host, air_host, perch_takeoff_host, beam_host, launch_host,
wallcrawl_host, crest_host, sprint_mount_host, state_run_request_oracle, math_oracle PASS; zip_host fails on
zip_host_aim (0 checks: the test set has no aim hook), unrelated to this change.

## 2026-10-05 HeroMoverManager lift channels hosted

`HostMover::lifts` (msm2::mover::MoverLifts, manager +0xd18..+0xdb3): liftReset at the mode entry (the constructor
block 0x350a950 with the standing mover's radius and push speed), liftUpdate (0x350daf0) at the top of every
non-crawl frame, before the hero states (mover_lift.spec: hmm_upd precedes hero_update). Callers hosted, with the
arguments the port headers / disassembly give:

| Caller | Call |
|---|---|
| WallRunMove Motion, Idle, ToLedge, Leap, AnimEntry feet | WallFeet: 0x350d190 / 0x350d2f0 / 0x350d030 (v, world 1, rate 0, b1 1) |
| WallRunMove ManagerVelocity, Idle ManagerFeet | 0x10ba910 then +0xd24 |
| Wall states' OnExit / ToLedge / AnimEntry ManagerExit(4) | vf14 0x350ada0's channel part: four targets to zero at 4/s |
| Jump/Fall motion (0x12f05c3) LiftFeet | 0x350d190(v, 1, 2.0, 1, 0) |
| Jump/Fall OnExit (o.moverManager now set) | 0x350c8e0(0) |
| Run motion LiftFeet / Run OnExit | 0x350d190(v, 0, 2.0, 1, 0) / 0x350c8e0(0) |
| Point launch processor OnEnter with +0x500 (0x1399e70 at 0x139a5ed) | 0x350d190, 0x350d2f0, 0x350d030, 0x350d4b0 (v = +0xd24, world 1, rate 0, b1 1) |
| Point launch MoverTimeScales (+0x500) | zero forms 0x350c8e0 / cab0 / c7e0 / cbb0 at 3.0 |
| Steering assistant | reads +0xd24 and +0xd98 |

Not hosted, named: the radius block's target (native: the body size vf15 0x10b9ff0 selects from the hero config
0x107c610 with scale 0x107e0a0, times the hero actor's scale 0x350c760; recorded radius targets per session
0x3ecccc88..0x3ecccccd; recorded body-size requests in swing_walls / peter_wallcrawl: standing (0.86, 1.3, 0.4, 1, 50,
0.18) 1703 times from 0x10ba1e5, crawl (0.3, 0.775, 0.025, 0.3, 50, 0.12) 87 from 0x10ba14b); vf14's body selection
and ground / turn defaults (manager config +0x30..+0x5f; no hosted state changes those mover fields); the joint
lift, capsule blend 0x10bc630 and settle 0x10bcb40 (nothing hosted arms them); the generic root mover BotBase vf48
(0x32813c6 / 0x328142d zero forms) and the unidentified batch 0x12cfbf0 -> 0x12d0700 feet (ground 117, dodge 28
calls); the crawl's callers (Grasp, Enter, LeaveCrawl, ToJump, FromWallRun body size / radius snap / HeroMove,
OnExits; claude-wallcrawl), so the update pauses while crawling (the crawl's settings own those mover words) and a
wall run that hands over to the crawl leaves its last feet in the mover until the crawl ends.

Tests: wallrun_host 128/0 (new: the wall run's feet lift the capsule 0..0.45 m, in the mover, world; its OnExit
zeroes every channel at 4/s), lift_oracle 30,000 chains 0 mismatches, groundexit_host 7/7 (same hand-backs),
ground_host, run_host, air_host, perch_takeoff_host, beam_host, launch_host, wallcrawl_host, crest_host,
sprint_mount_host, dodge_binding PASS.

## 2026-10-05 JumpLandIdle -> AimModeIdle (claude-sbs defect 4, peter_slingshot_perch)

dev/peter_slingshot: JumpLandIdle 215, LT held from script 217, HeroStateAimModeIdle 255, A -> SlingshotPlant 287. The
host stays in JumpLandIdle, hands back from Idle at 297 and GTA's ground starts the slingshot at 306. The native path,
none of which the host runs yet:

1. HeroAimManagerLocal (the [cache+0x128] component; its activation 0x10455e0 sets the slot) update 0x104c100 sets
   AimType, SyncField +0x58 / value +0x68 (the word every hosted "Alerted / Lock128 / HunterF68" STAND-IN answers 0
   for): 1 once kAimMode 0x514d1888 (0xff5f38cd with [cache+0x78] mode 4) has been held longer than +0xc994's
   threshold 0.35 s (0.11 s variant), behind game setting 0x54, ability lock 0x26, 0x10471a0, the camera checks
   0x105e270 / 0x105e100 and the aim control setting 0x99e7514 (hold / analog / toggle 0x80cf9ef5 / 3); entering it
   runs 0x1047450, the camera aim 0x105bf70 and events. 443 decompiled lines plus helpers (0x1045390, 0x10471a0,
   0x1047340, 0x104b180, 0x1047450); not ported.
2. JumpLandIdle CheckTransitions 0x1366330 -> AnimTransition 0x11a0420 slot 0x1 AimIdle = TM +0x298 0x110f3c0
   (ported AnimTransition; host's LandTransitions::AimIdle answers false): with AimType != 0, TM +0x801 bit 4,
   +0x7c4 bit 6, +0x84 bit 2, +0x800 bit 1 clear, no [cache+0xd0] combat vf+0x3d8, stick <= 0.02 unless forced, not
   already in 0xb24ed40: RequestTransition HeroStateAimModeIdle 0xb24ed40, data 0x13571d0 (+0x2f anim, flag 8).
   Idle's TransitionIdle reaches the same slot through Alerted() && TmA298. Not ported.
3. HeroStateAimModeIdle = HeroStateIdle with overrides: processor vf11 0x1356ed0, vf13 0x1356f10, vf25 0x1356fd0,
   vf26 0x1357060; driver vf11 0x13572f0, vf13 0x1357330, vf19 0x1357560, vf20 0x1357600 (AimType still set via
   0x115e000([cache+0xd8]), then 25 TM slots, among them +0x3e0 TransitionWebZip(2, 0) -> 0x111b670 -> the ported
   TransitionSlingshot 0x111bd60 on kAimMode + kJump), vf21 0x1357640 (TransitionRun(2, ...) or, AimType 0 for over
   1 s, TransitionIdle), vf24 0x1357340. About 450 decompiled lines; they read [cache+0xd0], [cache+0xd8],
   [cache+0x208] components the host does not have. Not ported.

What it takes: port 1 (with an exe oracle and a mover/aim spec for recordings), 0x110f3c0 and 3 with oracles, host
AimModeIdle in HostGround (Idle machinery) and answer AimIdle / Alerted / Lock128 / HunterF68 from the hosted
AimType. Until then the host's AimType is 0 (a STAND-IN in every reader).

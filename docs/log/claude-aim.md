# claude-aim

Workstream: the slingshot's aim path (side-by-side defect 4: MSM2 enters HeroStateAimModeIdle after a landing with LT
held, the host handed back to GTA) and the swing kick's ground contact. Worktree data/worktrees/claude-aim, scratch
data/scratch/claude-aim.

## 2026-10-05 Aim mode: ported, oracles, hosted

**Ported** (RE: docs/re/abilities/slingshot.md "Aim mode"):
- HeroAimManagerLocal's update 0x104c100 with 0x10471a0, 0x1047340, 0x104b180, 0x1047450 / 0x1047780 and the
  activation's words (0x10455e0, the +0x1d8 block's 0x10410c0 for +0xb9e0): `port/aimmode/manager.cpp`,
  `msm2/aim_manager.h`. Exe oracle `aim_manager_oracle` (every callee a logging stub, the helpers and 0x1045390 /
  0x10c0f60 real): 200,000 cases, 600,000 checks (call log, the whole 0xcab0-byte manager, the LookCameraMover byte),
  0 mismatches; 10,157 entries, 118,415 exits, type 1 32,308 / type 2 6,413. Mutants: the 0.11 / 0.35 s swap and the
  slow-motion state test fail it.
- TM +0x298 0x110f3c0 and HeroStateAimModeIdle's overrides: processor vf11 0x1356ed0, vf13 0x1356f10, vf25 0x1356fd0,
  vf26 0x1357060, the batch 0x13570e0's rate; driver vf11 0x13572f0, vf19 0x1357560, vf20 0x1357600, vf21 0x1357640,
  vf24 0x1357340 (vf13 0x1357330 jumps to Idle's): `port/state/aim_mode_idle.cpp`, `msm2/state_aim_mode_idle.h`.
  Exe oracle `state_aim_mode_idle_oracle`: 200,000 cases, 3,401,905 checks, 0 mismatches (18,170 requests). The
  identity .data 0xa019980 must be set (a static initializer fills it).

**Recorded replay** `aim_mode_replay` (tests/aim): testset.1004-0159 has only the AimModeIdle vf20 calls
(idle_dground_override, its Idle vf20 tail-jumped inside): 256 checks, 0 mismatches. The rest waits for
`harness/hook/specs/testset/aim_mode.spec` (added, merged b83d22132): aimm_upd (manager words, globals, components,
HeroAimModeConfig) with its callees (aimm_setting .. aimm_target, aimm_consume; al_* are ability_lock.spec's),
aimm_tm298 (TM bits, aim type, current state), aimm_penter / pexit / panim / prate / denter, aimm_dvf21 with
aimm_weapon / drun / didle / dtime / dhas. Note for readers: a recording's seq counts per hook; nesting is record order.

**Hosted:**
- `msm2host::HostAimManager` (aimmanager.{h,cpp}): activated at the mode entry (Ported::reset), updated every
  traversal frame before the hero states (after the events, before HostAim). Its type goes to GroundFrame::aimType,
  RunFrame::aimType, AirFrame::aimType: TransitionIdle's Alerted / TM +0x298, Idle's vf20 slot +0x298, JumpLandIdle's
  AnimTransition AimIdle / Alerted, RollLand's Lock128, Run's Alerted / Lock128, the swing start's HunterF68 and the
  landing's Lock128F68 (all answered 0 before).
- HostGround::State::AimModeIdle (ground.cpp): requested by TM +0x298 (type id 0xc709d38d from peter_slingshot's
  idle_denter at the AimModeIdle entry), entered with Idle's resets and the AimModeIdle OnEnters, framed as its batches
  are (check, graph advance, rate, Idle's phase B). Ported names it "aim_mode_idle", ZipState::AimModeIdle (zip.cpp
  maps it to 0xb24ed40 on Idle). NativeGroundHost::webZip now runs 0x111b670's TransitionSlingshot +0x3e8 between
  the point launch and the zip (slingshotCheck), so AimModeIdle's vf20 slingshots.
- Answers (aimmanager.h): lock, macro, bindings and HeroButtonCache are the host's; camera active = the host camera
  once GTA's entry view is handed over; the cut is HostCamera::cut + cutPush, +0x282 the host mover's gyro_on; perch
  lock = PerchTargeting +0xf9c. Evidence-backed: selector 0x1069280 in {0, 1} on every recorded call; setting 0x53 test
  0xbbc910 0 on all 106,129 recorded calls. Image values: control 0x99e7514 = 3 (its writers 0x117dc80 / 0x117dd20 are
  a debug component's), game time scale 1 (camera_world's). HeroAimModeConfig = hero_aimmode.config
  (MinAimModeDuration 0, TimeScaleData 0.2 / 0.25 / 8 / 0); AimingRequiresRepress is not set there and the
  constructor 0x1eefc70 does not write it: taken as 0, the next set's aimm_upd cfg dump checks it (it changes only
  when the latch +0xc9ad clears).
- Not hosted, named: game setting 0x54 (not in buttons.tbc; +0xca5c keeps 0, read only by unhosted 0x1047c70 /
  0x1047ce0 / 0x104eaa0); RemoteHackManager / InvestigationScannerControl (+0xba78 / +0xba7c resolve to nothing);
  combat actions; the [cache+0x208] lock-on; the aim target behind +0xb9e0 (0x10434b0); the slow motion's countdown
  (TimeScale throws if reached); the aim events (MSM2 audio); HeroWeaponManager's aim words (+0x87c / +0x884 / +0x888,
  no hosted reader); the batch order of 0x10461a0 against the hero states (aimm_upd's place in the next set). The
  camera's mode select still reads aim = false (camera_world.cpp, claude-perchcam's file): MSM2 takes mode 0xf there.

**Host test** `aim_host` (tests/host, Phase 1 over a floor, high_swings.tst):
```
aim_slingshot: fall@0 jump_land_idle@51 aim_mode_idle@56 slingshot@72; AimModeIdle class a75c7bf0
aim_release: fall@0 jump_land_idle@51 aim_mode_idle@56 idle@87; AimModeIdle class a75c7bf0
```
LT from 52: 4 frames at 30 Hz pass 0.11 s, type 1 at 55, JumpLandIdle's window takes AimIdle at 56; A at 66 slings at
72; LT let go at 66: vf21's TransitionIdle after 1 s (87) hands back. Regressions (worktree build): groundexit_host
7/7 (same lines), ground_host, run_host, air_host, airdive_host, overledge_host, airtrick_host, abilities_wings_host,
abilities_tminput_host, beam_host, perch_host, perch_takeoff_host, launch_host, sprint_mount_host, swingkick_host,
wallcrawl_host, wallrun_host, mover_host, crest_host, pivot_host, freerun_host, dodge_binding PASS.

Shared-file hunks: ground.h (GroundFrame::aimType, State::AimModeIdle), ground.cpp (the readers, TM +0x298, the
AimModeIdle envs and lifecycle), ported.cpp (HostAimManager member / frame / activation, the frames' aimType,
stateName, groundZipState, NativeGroundHost::webZip), run.h / run.cpp (RunFrame::aimType, Alerted / Lock128),
air.h / air.cpp (AirFrame::aimType, HunterF68 / Lock128F68), zip.h / zip.cpp (ZipState::AimModeIdle),
engine/CMakeLists.txt (aimmanager.cpp in tse_traversal), port/include/msm2/state.h (TM +0x84, +0x801),
tests/host/{ground_host,run_host}.cpp (the new frame field).

## 2026-10-05 Swing kick ground contact: melee landings ported and hosted

**Ported** (RE: docs/re/abilities/swing-kick.md "Landing"; merged 3da7101f6): the melee CheckTransitions 0x1249e80,
TweakSyncLocal vf27 0x125c110, HeroStateMeleeLand (driver vf10-13 0x124fe90 / 0x124fed0 / 0x1250000 / 0x12500e0, vf52
0x1250120, processor vf11 0x124f500) and HeroStateMeleeLandIdle (driver vf11-13 0x124f930 / 0x124fa90 / 0x124fc40,
processor vf10 / 11 / 25 / 32 0x124f690 / 0x124f6c0 / 0x124f760 / 0x124f730): `port/state/melee_land.cpp`,
`msm2/state_melee_land.h`. The other slots are JumpLand's / JumpLandIdle's (vtables compared slot by slot). Exe oracle
`state_melee_land_oracle`: 200,000 cases per part, 6,000,000 checks, 0 mismatches (0x1249e80 true 119,391, vf52
requests 94,415, 0x125c110 true 37,364). Spec `harness/hook/specs/testset/melee_ground.spec` (mel_check, mel_move with
the asset / outro dumps, mel_vf19, mel_vf27, mel_tmd0, mel_tm668, mel_window, mel_animtr, ml_penter, mli_penter,
ml_dcheck, mli_dcheck).

**Finding:** the swing kick never reaches MeleeLand / MeleeLandIdle. 0x1249e80 requests them only with the driver's
+0x180 bit 2, the move's UseLandingState; spiderman_default.wam.nodegraph's SwingKick HeroStateType
(WAMHeroStateType_TweakSync) sets only SpeedControls, and UseLandingState is never written false (true on 3 Synced
nodes), default false. The kick's ground contact is vf27 (TM +0xd0 DodgeToWall 0x11050c0 with [cache+0x258]'s
candidate 0x1148660, TM +0x668 WallGrasp(0.5, 1, 0.8, 1)), then AnimTransition 0x11a0420 on the ground and 0x119fb80
in the air.

**Hosted:**
- JumpLand's CheckTransitions calls vf52 through the vtable (+0x1a0 at 0x12e6679 / 0x12e68a2): `JumpLandCheckEnv::Vf52`
  (port/state/jump_land.cpp, default JumpLand's 0x12e69f0). HostRun overrides it with MeleeLand's 0x1250120.
- HostRun::enterMeleeLanding (run.cpp): MeleeLand's driver / processor images extend JumpLand's in the same storage;
  reset, OnEnter, CheckTransitions and OnExit are MeleeLand's, everything else JumpLand's. Its vf52 requests
  MeleeLandIdle through RunHost::meleeLandIdle.
- HostGround State::MeleeLand / MeleeLandIdle, request(MeleeLandData / MeleeLandIdleData) (ground.cpp): MeleeLandIdle is
  framed as JumpLandIdle with its overrides (processor vf25 / vf32 dispatch, driver vf11-13). Its check reads the
  actor's HeroStateIdle component +0x110: HostGround keeps Idle's mode from its last exit (throws before Idle ran).
  Ported names them melee_land / melee_land_idle, ZipState::MeleeLand (0xb23b6c0) / MeleeLandIdle (0xb23b7c0, base
  Idle), MeleeLand is Run for chargeStates.
- Answers: image values 0.5 (.data 0x99e8018), 1 (byte 0x99e8014), type ids crc32_name (MeleeLand 0xce4e34fc,
  MeleeLandIdle 0xa0a6ac58, from the static initializers' strings). No melee moves on the host: only the empty move
  handle is answered (null), so targets, the lock-on target and the target actor are 0; a move, a target, TM +0x148 or
  the effects throw. The lock-on [cache+0x208] is not hosted: with target 0 0xfc6630 writes only its +0x2f8..+0x308
  and +0xf0 bit 1, cleared by 0xfc5da0, read by no hosted code. No goto ([cache+0x2c8]).
- Not hosted, named: 0x1249e80 itself on the kick (it needs the melee driver run every kick frame for its latches,
  0x119fb80, DodgeToWall and the lock-on), so the host kick still throws at ground contact (ported.cpp kickFrame).

**Host test** `melee_land_host` (tests/host, ground_host's floor and data; Idle for 30 frames, A on 30 leaves it, the
request as 0x1249e80 builds it with the empty move):
```
melee_land_idle: idle@0 melee_land_idle@30 idle@46; hero at 0.000 m
melee_land_stop: idle@0 melee_land@30 melee_land_idle@36 idle@45; hero at -0.084 m
melee_land_run: idle@0 melee_land@30 run@36 idle@73; hero at 4.852 m
```
Regressions (worktree on main ddd0b1c73): state_jump_land_oracle, state_jump_land, state_landing_oracle,
state_melee_land_oracle, run_host, ground_host, aim_host (same lines), groundexit_host 7/7 (same lines), air /
airdive / overledge / airtrick / wings / tminput / beam / perch / perch_takeoff / launch / sprint_mount / swingkick /
wallcrawl / wallrun / mover / crest / pivot / freerun / surface / padscript / webropes hosts, dodge_binding PASS.
zip_host fails on zip_host_aim with 0 checks (query / start / zip / target PASS, 0 mismatches): no aim records in the
current test set, not this change.

Shared-file hunks: port/include/msm2/state_jump_land.h + port/state/jump_land.cpp (JumpLandCheckEnv::Vf52), run.h /
run.cpp (RunHost::meleeLandIdle, HostRun::enterMeleeLanding, MeleeEnv, the MeleeLand storage), ground.h / ground.cpp
(State::MeleeLand / MeleeLandIdle, the requests, MeleeProcEnv / MeleeDriverEnv, the HeroStateIdle mode), ported.cpp
(stateName, groundZipState, chargeStates), zip.h / zip.cpp (ZipState::MeleeLand / MeleeLandIdle),
tests/host/run_host.cpp (the new RunHost call), tests/host/CMakeLists.txt.

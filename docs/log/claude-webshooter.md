# claude-webshooter log

Owner: claude-webshooter (Claude), worktree data/worktrees/claude-webshooter (branch claude-webshooter), scratch
data/scratch/claude-webshooter. Task: port, bit-exactly, the hero side of MSM2's RB web shooter, each piece proven by an exe oracle.
Recon: docs/re/web-shooter.md. Offline only (no game, no harness).

## Handoff

Branch claude-webshooter. First review (accepted by the lead): 6d37199e3..bee63a993 (rebased onto main as ea5dbff04..d94a5e149). Second and third rounds: after d94a5e149 up to 975634c77. Round four (the hit): 06eb35974 .. HEAD of that round. Round six (the enemy's reaction: take dev/webshot-4, recon and spec only, see "Round six"). Round five (what the hit does to the enemy: the damage packet, the web status tracker): the commits after the take notes (git log on branch claude-webshooter, `shot damage packet` .. `status config`).
Round eight (2026-10-11, the air shot: a replay of the AirFire functions on dev/airfire-1, HeroStateAirFire hosted in the air driver, an offline host test): see "Round eight" below, commits 4e1b1eb1b .. the last on the branch; headcheck PASS (clang tree and the mingw plugin) at e1c42f670.
All oracles are the original from Spider-Man2.exe next to the port, callees stubbed and logged; every run 0 mismatches.

| function | RVA | oracle | cases | checks | mutants |
|---|---|---|---|---|---|
| TransitionWeapon / TransitionStationaryFire / TransitionAirFire (TM +0x688 / +0x690 / +0x698) | 0x112d0b0 / 0x112d2d0 / 0x112d360 | state_weapon_fire_tm_oracle | 1M each | 7M | 14/14 |
| HeroStateAirFire processor + Local (14 functions) | 0x1221130 .. 0x1222150 | state_air_fire_oracle | 1M | 37M | 23/23 |
| HeroStateStationaryFire processor (OnEnter, OnExit, vf15, clip test, batch) and Local (vf10, OnEnter, OnExit, vf12, batch A 0x1372400, batch B 0x13726d0) | 0x13710e0 .. 0x13726d0 | state_stationary_fire_oracle (11 functions per case) | 1M | 68M | 22 + 18 + 15 (B1 and B16 equivalent, see below) |
| WeaponWebShooter vf92 (fire input word, tap hold) | 0x1886a60 | state_web_shooter_input_oracle | 1M | 3M | 7/7 |
| HeroWeaponManagerLocal accessors: mode 0x115c140, set mode 0x115cb90, override 0x115cbb0 / 0x115b440, state 0x115ca20, 0x115d990, fire done 0x115e0e0, ready 0x115dd50, can-fire vf+0x108 0x115ab10, slot select 0x115db00, firing component tests 0x115c720 / 0x115dfb0 / 0x115e000 (+0x146f8c0) | as listed | state_weapon_manager_oracle (13 functions per case) | 1M | 35M | 15/15 |
| BasicShotMotion::IssueCollision (the flight's ray + sweeps; vtable slot 46) | 0x361a0a0 | shot_collision_oracle | 1M | 2M | 26/30 (C15, C17, C20, C30 equivalent: the value is only compared against 1e-4, NaN payloads and operand orders cannot reach it) |
| HomingShotMotion vf53 (ShotMotionWebShooter's per-frame step: homing aim point, speed, steering, breakoff) | 0x3624b50 | shot_homing_oracle (Normalize, AngleBetween, SlerpDir, LinearStep real) | 1M | 2M | 33/50 (17 not caught, see Round three: 15 equivalent by reachability, H21 / H43 need an exact float boundary not reachable by sampling) |
| ShotMotionWebShooter vf60 (aim offset in the target's frame, 3x3 inverse real) | 0x1666be0 | shot_aim_offset_oracle | 1M | 2M | 18/20 (A18 equivalent: the unused matrix w; A19 invalid) |
| ShotWebShooter vf48 0x1692700 (the hit's bookkeeping around the damage action) + ShotActionDamage tier pick 0x364b010 | 0x1692700, 0x364b010 | shot_hit_oracle (first half of each case) | 1M | 7M | 47/49 (H30 / H31: `inv * v` operand order, inv is never NaN, equivalent) |
| ShotWebShooter vf27 0x1691d40 (message dispatcher: kick, alert) with BasicBullet vf27 0x36076c0 (real in the original; the port composes ShotWebShooterMessage + BasicBulletMessage) | 0x1691d40, 0x36076c0 | shot_hit_oracle (second half of each case) | 1M | 7M | 33/34 (M9 `-20 * n` operand order, equivalent; M32 and M35 crash the oracle: counted caught) |
| ShotWebShooter vf48 replay on dev/webshot-2 | | shot_hit_replay | 8 hits, 72 recorded lookups | 40 | |
| IssueCollision replay on dev/webshot-1 | | shot_collision_replay | 33 flight frames, 66 queries | 297 | |
| ShotActionDamage vf2 0x364a600 (the message decode) + vf1 0x364aa20 (queue and fill, refresh, tuner, weak spot) + the event fill 0x364b440 + the status entry 0x3426110 (+ the refresh 0x364b750 / 0x364b230 and the shot-field leaves 0x3610520 .. 0x3610560 real in the original) | 0x364a600, 0x364aa20, 0x364b440, 0x3426110, 0x364b750, 0x364b230 | shot_damage_oracle (4 entry points per case: 0x3426110, 0x364b440, vf2, vf1) | 1M | 20M | 57 of 64 caught; 7 equivalent (see Round five) |
| ShotActionDamage vf2 -> vf1 replay on dev/webshot-3 | | shot_damage_replay | 21 hits (18 with an event), 408 recorded lookups | 693 | |
| StatusEffectTrackerBase vf10 (damage event handler) + vf19, base vf11, vf18, batch update; StatusEffectTrackerWebbed vf11 and vf18 | 0x16ae070, 0x16ae560, 0x16ae270, 0x16ae4e0, 0x16ae690, 0x16e5d60, 0x16e6a80 | status_tracker_oracle (7 entry points per case) | 1M | 42M | 40 of 49 caught (T7 crashed the oracle: counted); 9 equivalent (see Round five) |
| Webbed / base tracker adds replay on dev/webshot-3 | | status_tracker_replay | 13 Webbed + 3 base adds (5 re-webbed) | 180 | |
| The Webbed tracker's config from the install (BotConfigStatusEffects of the Kraven melee hunter) | configs/statuseffectsconfig/kraven_base_enemy_statuseffectsconfig.config | status_webbed_config_replay (needs the game files; no oracle: nothing computed) | 2 of 3 trackers of the take match | 20 | |
| RB web shooter weapon / trigger / shot / ammo configs from the install | configs/equipment/wpn_web_shooter_weapon.config, ...wpn_web_shooter_ammoitem.config | state_weapon_config (prints them; no oracle: nothing recorded to compare) | | | |
| AirFire step rows from the install | HeroGadgetConfig.AirFireData | state_air_fire_config (prints the rows) | | | |
| HeroStateAirFire functions replayed on dev/airfire-1 (vf10, OnEnter, OnExit, CheckTransitions, vf25, vf60, batch A, step row, listener, processor OnEnter / OnExit) | | state_air_fire_replay (needs the game files) | 5 AirFire entries, 310 batches | 5394 | per field in "Round eight" |
| HeroStateAirFire on the host: jump / fall / low fall with RB taps through makePorted | | airfire_host (needs the game files) | 3 runs | states, shots, thrust speed vs the take | |
| BotStateWallStuck (round seven): joint matrix 0x8970c0, plane 0x8971c0, directions 0x8960f0, vf7 0x896270, peel-off 0x897670, placement 0x898750, push-off cast 0x898100, held body 0x898430, update vf10 0x897b80, warp start 0x897740, OnEnter vf2 0x896610, leave vf4 0x897640, position refresh vf11 0x898090, arm checks 0x8962d0, late update vf12 0x897d60 (the event vec3 setter 0x2ffddb0 and the mover getter 0x32e90c0 run real beside them; callees are WallEnv virtuals) | as listed | botstate_wall_oracle (15 functions per case) | 1M | 86M | 207 mutants: 196 caught, 9 equivalent (reasons in Round seven), 1 boundary not reachable by sampling (the 0.707 gate at exactly 0.707), 1 constant checked against the image |
| same, replays | | botstate_wall_replay (webshot-5, webshot-4: 2530 joint matrix + 2530 plane calls, 5262 update states), botstate_wall_enter_replay (the 2 recorded OnEnters) | | 10322 + 22 | |

Equivalent mutants: B1 (the forward's `inv * z` operand order cannot differ: inv is NaN only when scale is NaN, which fails the `scale > 0` gate, and then no second NaN is in the product);
B16 (a no-op edit).

Rerun (worktree, `ulimit -c 0` first; targets state_weapon_fire_tm_oracle state_air_fire_oracle state_stationary_fire_oracle state_web_shooter_input_oracle
state_weapon_manager_oracle state_weapon_config state_air_fire_config): `build/tests/state/<target> data/recordings tests/testset.txt <cases>` with 3000000 for
state_weapon_fire_tm_oracle (= 1M of each function) and 1000000 for the others (the two path arguments are unused: exe oracles); state_weapon_config and
state_air_fire_config take no arguments (state_weapon_config <path> dumps any config).

Round five rerun (worktree, `ulimit -c 0` first): `build/tests/shot/shot_damage_oracle data/recordings tests/testset.txt 1000000` (4 s), `build/tests/shot/shot_damage_replay data/recordings tests/testset.txt`,
`build/tests/status/status_tracker_oracle data/recordings tests/testset.txt 1000000` (13 s), `build/tests/status/status_tracker_replay data/recordings tests/testset.txt`, `build/tests/status/status_webbed_config_replay data/recordings tests/testset.txt`
(game files; `MSM2_DIR` overrides ~/Games/MSM2); targets `shot_damage_oracle shot_damage_replay status_tracker_oracle status_tracker_replay status_webbed_config_replay`. All the take replays default to dev/webshot-3 (session as optional third argument).
The tool `status_actor_config <actor> [component | --deps]` lists, dumps or shows the dependencies of an actor of the install.

Round four rerun (worktree, `ulimit -c 0` first; targets shot_hit_oracle shot_hit_replay): `build/tests/shot/shot_hit_oracle data/recordings tests/testset.txt 1000000` (3.3 s: 1M cases, 14M checks,
both functions) and `build/tests/shot/shot_hit_replay data/recordings tests/testset.txt` (data/recordings/dev/webshot-2; session as optional third argument).

NOT DONE at the end of round eight (the air shot), exactly:
- The shot's slow motion. dev/airfire-1 shows it: from the shot's event the world's time scale (global 0xc10e6a0) ramps from 1 to 0.5 over six frames, holds, and ramps back (the sim dt 0xc10e6e8 halves: 16.7 -> 8.3 ms), and the hero's own scale (the Local's +0x18, [actor+0x90]) goes to 1.7 on top (0.85 net); vf60's time-scale test (0x1100990 channel 4) and actor scale are what undo it for the vertical motion. The host runs the state at full speed (AirFireCalls::Cache0xb0 false, ActorTimeScale 1, world scale 1): no bullet time. GTA's SET_TIME_SCALE would be the host-side hook if the lead wants it.
- HeroStateAirFire from the other Jump-derived states (the dodges, the air hit reaction, over-ledge and dismount jumps, the melee air windup, the air trick): their checks decline TM +0x688 (CheckEnv::airFireOk). Plain Jump, Fall and SwingJump ask.
- The Firing component (HeroWeaponStateFiring + Local, 0x146ec80 .. 0x14719e0) and the manager tests that read it (0x115e000, 0x115c720): the host's lifetime and firing-over delay are measured constants (kAirFiringSeconds 0.48, kAirOverSeconds 0.263). Open: why the first Firing of a chain is over 27 frames after its entry and the single one 21 (a per-shot +0x17c, not located), and why the fire is 3 frames after the entry once in five.
- HeroWAMUser's counter window (+0x11c / +0x120, listener 0xfba320) is the host's: +1 per Firing entry, restarted 2 s window; the decay in MSM2 is not located. The result matched the take's five entries (rows 1, 2 (, 3)).
- The tap latency: MSM2 enters Firing 4-5 frames after the press (the weapon's try-fire and tap hold), the host at the press (the ground host's stand-in, unchanged).
- AirFireConfig / AirFireSpeed come from constants (the class defaults the HeroTraversalConfig dump shows), the drag profile config 0xf3c540 from the plain jump's; the install does not author them, so there is nothing to read.
- Not hosted objects the state touches: the lock-on picker [cache+0x208], the camera group [cache+0x110], the combat component [cache+0x178], the camera's focus entities (the listener's focus 0.3), the HeroAirFireDataOverrideArray component. All named in air.cpp's AirFireCalls.
- TM +0x698's request bytes are not replayed against the take's recorded requests (the mover words are not in the take): the host's request matches the take's fields by construction of the port's oracle only; the host test compares its first frames' thrust speed instead.
- Hooks the next take needs to close the circular answers of the replay are in re/specs/gadgets/air_fire.spec (0x115e000, 0x115c720, 0x3673d70, 0x1100990, 0xf2fcf0, vf26 / vf27 / vf29, the two time globals, the actor scale, the counter): written and validated (merge_specs), not recorded.

NOT PORTED (what remains, exactly) - round seven ports BotStateWallStuck (all of it) and nothing else of this list; round six added, all read from the disassembly and the take, none ported (reasons in "Round six"): the ReactContext packer BotReactGraphComponent vf12 0x4c58c0 (+ 0x4cb4a0, 0x4ca7f0, 0x4ca340; ~800 instructions, ~40 bot / component queries), the damage event processor 0x4c8df0 (the damage mod nodes, the kill flag 0x160), the custom data container (0x3426570 lookup, 0x3426610 read, 0x3426850 exists, 0x3425e70 / 0x3425ec0 set; array at event +0x180, count +0x1b0, 0x40-byte entries {+0x28 hash, +0x30 data, +0x38 size}), 0xbe08d0 (the special react: the CustomDamageSpecialReact entry or 0), BehaviorBotReactGraph vf4 / vf15 and 0x4b2810 / 0x4bd5f0 (the wall stick request), StatusEffectWebbed (vf0 0x16c62c0, vf3 0x16c6660), BotStateHitReactGame, the weapon's try-fire / charge input (WeaponBase vf22, WeaponGame vf92) and HeroWeaponStateFiring's refusal of taps 2 and 3 of a volley.
- Weapon decision path: WeaponWebShooter vf22 0x1886870 (486 B; the "try fire" decision, tail-jumps into WeaponBase vf22 0x3732fd0, 1196 B, which switches on the
  weapon type (vf +0x1f0) and the trigger inputs read by vf92, and calls vf +0x2b8 0x1857a80 (can fire / ammo), +0x190 0x1857c40 (charge test with 1.0), +0x2a8 0x1859ed0,
  +0x2c8 0x1859800, +0x260 / +0x268 / +0x278 / +0x280 / +0x288), WeaponGame vf92 0x1859a30 (589 B, the base input read), vf32 0x1886b80 (362 B), vf42 0x1886cf0, vf43 0x1886dd0
  (811 B: the fire), vf95 0x18872a0 -> WeaponBase vf95 0x37351d0 -> 0x37362e0 (builds and posts WeaponFiredEvent).
- HeroWeaponStateIdleReady / Firing (processor and Local; OnEnter 0x146ec80 814 B, OnExit 0x146ea70 527 B, batch 0x146eff0 with 0x1470ff0 / 0x14702a0 1774 B / 0x1470990 1173 B, Local 0x14713b0 /
  0x1471710 / 0x14712b0, IdleReady 0x1471cd0 / 0x1471e30): read for the recon only.
- The ammo / charge bookkeeping (GadgetItemComponentAmmoPrius: MaxAmmo 8, recharge): the component and its recharge update were not located; the config values are in state_weapon_config.
- The shot stack except the flight step, the hit and the damage packet (rounds three to five): not ported are ShotWebShooter vf0 / vf10 / vf26 / vf29 0x16921c0 (post-hit events and splat) / vf30, the damage action's vf3 0x364ae00 (a no-op for the web shot: gated by action +0x3c > 1e-4; an env call in the port), the damage tuner's vf +0x50, the weak-spot test 0x342b650 / its vf +0x88, RegisterHit 0x159f8a0 (the WebShooterSplashZonePerk: counts consecutive hits on one target, window 4 s, builds a status 0x15 amount 20 duration 4 event on the third; read in the take, not in the exe), SimpleShot vf27 0x36152c0, ShotMotionWebShooter vf18 / vf27 0x16671e0 (read: a collision filter) / vf31 0x1666ea0 (read: rewrites the message's HitVelocity) / vf51,
  HomingShotMotion vf18 / vf20 / vf59 / vf60 / vf61 and its update fn_3625d60, VariableSpeedShotMotion vf51 / vf58, BasicBullet vf10, the batch 0x361c210 (a loop: vf46 per motion), fn_362aa10, fn_362a770.
- The enemy side of a web hit (round five): not ported are the tracker's vf16 0x16e6510 (CreateEffect, ~300 instructions: adds the StatusEffectWebbed, builds the StatusWebbedImpact event), vf15 0x16e5790 (the duration factor, perk components 0xb6afef0 / 0xb6b07f0), vf23 0x16e63a0, vf0 / vf1 / vf2 / vf7 / vf3 (init, config load), the shell functions 0x16e7120 / 0x16e8160 / 0x16e8010 / 0x16e7830 / 0x16e79e0 / 0x16e7b70, the threshold query 0xbeac40 (the identity in the take), the effect calls 0x16c6f90 / 0x16e6f30, StatusEffectWebbed (class 0xb87a500: vf0 0x16c62c0 ...), the dispatcher that hands the queued DamageEvents to the components (not located), HitReactGame 0x69b780 / 0x6995d0 and what it calls (0xbe08d0, 0x69c4d0, 0xb645a0, 0x342a450), BotReactionGraphManager vf20 0x695ec0, BotReactGraphComponent 0x4c8330 / 0x4c8df0, BehaviorBotReactGraph vf4 0x4a84d0 / vf15 0x4a9080, the wall stick (0x4b2810, 0x4bd5f0, 0x4c1640, BotStateWallStuck OnEnter 0x896610 and its Update / exit), the web graph nodes' BotState motions.

## 10-10 TM +0x688 / +0x690 / +0x698

- Port: port/state/weapon_fire_tm.cpp, msm2/state_weapon_fire.h. Every MSM2 call is a virtual on WeaponTransitionEnv /
  StationaryRequestEnv / AirFireRequestEnv.
- Oracle: tests/state/weapon_fire_tm_oracle.cpp. The data constructors (0x1371950 + TransitionData_InitBase, 0x12213b0 +
  JumpData_Ctor 0x12dec80), JumpData_SetDirection 0x12ded50, Normalize 0x38a3d0 and JumpData_SetType 0x12df2d0 run for real; the manager,
  weapon lookups, 0xfb9650, 0xf2fcf0, 0x1138d30, TM vf +0x70 / +0x690 / +0x698 / +0x6a0 and the state machine's request are logging stubs.
  The requests' data bytes are compared with the bytes the constructors leave to the stack cleared (+0x1d..0x20, +0x23, +0x93, +0x9b,
  +0x9a high bits).
- Float ops from the disassembly: 1/dt blended with 0 for dt <= 0 (vcmpltss + vblendvps), the scale-by-max norm with vmaxss operand order,
  the unordered `ja` after vcomiss vy, 0 and `ja` after vcomiss 0.5, mover+0x6e0 (a NaN continues).
- Mutants (all caught, 300,000 cases each, data/scratch/claude-webshooter/mut_tm.txt): vy >= 0; 0.5 >= f6e0; assist flag bit 0x80;
  slot +0x74 test dropped; vf108 gated on ready; slot index >> 1; max operand order (NaN); hspeed = length; stance `||` -> `&&`;
  dt != 0; ManagerDone dropped on the TM +0x70 path; direction y = vy; the q.hi check dropped; mode >= 3.

## 10-10 HeroStateAirFire and HeroStateAirFireLocal

- Port: port/state/air_fire.cpp, msm2/state_air_fire.h. AirFire is a HeroStateJump (the vtable differs from HeroStateJump's in 11 slots) and
  AirFireLocal a HeroStateJumpLocal (0x3a0 bytes) plus a 0x40-byte tail; the port is only the overrides. Ghidra's decompile of tail-jumping functions
  merges the callee into the caller: 0x1221130, 0x12211e0, 0x1221990, 0x1221d10, 0x1221d50 and 0x1222150 decompiled to something else; everything here
  is from the disassembly.
- Config: the step row (HeroAirFireData: maxSpeed, startThrust, endThrust, thrustTime, startGravity, gravityTime, timeScaleUndo) comes from
  HeroGadgetConfig.AirFireData (`configs/hero/hero_gadgetconfig.config`, 11 rows in this install, one per charge count) or from the actor's
  HeroAirFireDataOverrideArray component (0xb1f6700); LoadAirFireSteps (port/assets/air_fire_config.cpp) reads the first through assets::ConfigNode,
  missing fields keep the constructor defaults (vf10 0x1f2a2b0). The component override is the host's StepCount / Step.
- Oracle: tests/state/air_fire_oracle.cpp: random drivers, caches, callee answers, 14 functions per case; MoveTowards 0x3113c10, vf25, vf66 0x1221d40 and
  the step row 0x1222630 run for real, the thread block (gs:[0x58]) is set up for batch A's static default position. Things the originals do not check and
  the oracle therefore always provides: [cache+0xd8] in vf25 and its callers, [cache+0x208] in OnEnter, [cache+0xd0] outside the processor's OnExit,
  [cache+0x108] and [cache+0x178] in the listener.
- Found by the oracle: NaN payloads. Plain float arithmetic compiled to `vmulss` with the operands swapped in batch A's final normalisation (a NaN in
  both operands returns the first source's payload); every float operation in air_fire.cpp and weapon_fire_tm.cpp now goes through sf in the asm's
  operand order. Unordered compares: vf27 (`0 > f6dc` strict, an unordered f3cc continues), vf25 (`setb`: unordered counts as below 0.3), vf60 (`jae` on
  vy >= maxSpeed and on the gravity timer), the OnEnter zero test (`vucomiss; jne`: NaN counts as zero).
- Mutants, 30,000 cases each (data/scratch/claude-webshooter/mut_af.txt, all 23 caught): vf25 `t < 0.3`; vf27 f3cc `>` for `>=`; vf27 f6dc `>=`; step
  without force; gravity without abs; slope for thrustTime `>= 0`; vf60 type `!=`; vf60 `vy < max`; vf60 gravity timer `<`; vf60 max operand order;
  batch fireTime not reset; batch normalisation operand order (1 mismatch in 30,000: a NaN case); event flag test; OnEnter zero test without NaN;
  OnExit next-class test; OnExit flag clear dropped; processor f474 mask; vf29 writes +0x24c; Check inverted; batch dt scale dropped; step index clamp
  dropped; vf60 q `>=`; vf60 boosted inverted.

## 10-10 HeroStateStationaryFire

- Port: port/state/stationary_fire.cpp, msm2/state_stationary_fire.h: processor OnEnter 0x13710e0, OnExit 0x13715a0, vf15 0x1371660 (message: the aim
  pitch / yaw to the graph's blend vars), the clip test 0x1371980 and batch 0x13717b0; Local vf10 0x1371ed0, OnEnter 0x1371fb0, OnExit 0x1371f30 and
  CheckTransitions 0x13720e0. Not ported: the Local's batches 0x1372400 (the aim vector message to the graph, 707 bytes) and 0x13726d0 (463 bytes).
- Oracle: tests/state/stationary_fire_oracle.cpp, 9 functions per case, 1,000,000 cases, 56,000,000 checks, 0 mismatches. The clip test 0x1371980, the owner state
  0x115bf00 and the request constructors 0x14563b0 / 0x1134ec0 run for real; the rest are logging stubs; the objects the originals write (the graph, the IK
  chain target component [cache+0x318], [cache+0x98]) are snapshotted and compared after both runs.
- Mutants (30,000 cases each, data/scratch/claude-webshooter/mut_sf.txt, mut_se.txt, all caught): clip test `>`; second IK target; IK2 on flag; yaw constant;
  graph var order; clamp order (NaN); restore condition `&&`; restore clip kept; time `>=`; owner state `!=`; batch dt scale; enter normalisation operand order
  (needs an infinity beside a NaN: both oracles sample it deliberately now); exit class; mode `state == 2`; timer 0.25; busy `== 0`; restore gate; query flag; idle
  test; init names; anim compare; over mode. OnEnter: anim source +0x27; restore not cleared; owner mode 2; aim choice swapped; fourth pin dropped; slot lookup
  `||`; owner mode 2 gate inverted; graph var compare; character test; restore flag; range unordered; range default; IK gate `||`; IK tail; IK gain; IK enable
  dropped; IK disable order; stance.
- Ghidra's decompile of 0x13710e0 / 0x1371660 matched the disassembly here (they are not tail-jumping); 0x1371980's ownership: the processor's clip test is
  also used by the Local's CheckTransitions through 0x1371980(processor).

## Host interface (what the host has to answer to run the ported hero side)

Nothing is wired into gta/plugin/src/msm2host/. Every virtual below is one MSM2 call; the oracles show the exact arguments.

TM +0x688 / +0x690 / +0x698 (msm2/state_weapon_fire.h):
- [[cache+0x250]+0x770] & 2 (traversal tracker flag), the hero's weapon owner object [cache+0xd0] (+0x878 / +0x87c mode, 3 = ready; +0x880; the calls
  0x115ca20 / 0x115cbb0 / 0x115cb90 / 0x115c720 / 0x115b440 / 0x115c140), the weapon manager [cache+0xd8] (HeroWeaponManagerLocal: +0x910 slot, +0x914 kind 1 or 9,
  +0x918 weapon handle, +0x888 state byte, +0x920; ready 0x115dd50, vf +0x108 (0x115ab10), 0x115db00 slot select, 0x115dfb0, 0x115e000, 0x115bf00, 0x115d990,
  0x115e0e0), the stance component [cache+0x1f0] (0xfb9650 / 0xfbb0a0 / 0xfb9780 / 0xfbb0e0; +0x11c is the row index of the AirFire step: its writer is not
  located), the weapon lookup 0x3747290(owner, handle) giving a WeaponWebShooter and 0x185a9b0(weapon, slot) giving the slot (+0x74 clip class, +0x60 kind).
- The aim query weapon vf +0x418 (WeaponGame vf131 0x1858a20): the direction from the hero toward the weapon's target for the slot. In the host this is the ranged
  target pick (HeroRangedTargetProcessor result) turned into a world direction; MSM2 normalises its x and z.
- The mover [cache+0xf8] (+0x2d4 position, +0x304 platform displacement, +0x3c4 last position, +0x44c dt, +0x6dc, +0x6e0), the jump gravity 0xf2fcf0, the assist
  mode 0x1138d30, TM virtuals +0x70 / +0x6a0, and the state machine's request (sm vf +0x50) with the data blocks the port builds.

HeroStateAirFire / Local (msm2/state_air_fire.h): the anim graph ([cache+0x50]: tags 0x6db5aa73, speed 0x28ce590), the Jump family it inherits, the step rows
(LoadAirFireSteps or the actor's HeroAirFireDataOverrideArray component), the driver's entity handle resolution (0x34d2e50, 0x28a8970), the target's transform
(+0x30), the actor position (0x29ba760), [cache+0x108]'s two camera entities and their focus component (0xc1fe940: 0x33336a0, 0x3333fe0, 0x33341a0), [cache+0x178]
(0x10b9400, 0x10b6c30), [cache+0x110] (0x103b840, 0x10390a0), [cache+0x208] (0xfc6630, 0xfc5da0), the weapon-firing test 0x115e000, and the message listener
0x1222150 registered for the event type in global 0xc277718 (its type 0x31 handling needs the weapon's fire event delivered to the Local: the sender is not
located). The weapon's own timers (HeroAirFireData thrust / gravity) run in vf60 / batch A from MSM2's numbers.

HeroStateStationaryFire / Local (msm2/state_stationary_fire.h): the graph (tags 0xe2e03384 / 0x4548da6 / 0x3b8958d4 / 0x5398d53b pinned on the layer entity,
vars 0x6341694 / 0x557e5c21, AnimGraph_Request 0x28c7080, flags +0x48 / +0xa0 / +0xa8), the clip entity (0x28b6720(0xba9da60, handle) +0x3f4 / +0x400, its config
range 0x3257000(actor, entity, 0x3bff28c9)), the IK chain target components [cache+0x310] / [cache+0x318] (0x325e780, 0x325e720, 0x3260310, 0x3260820, 0x3260850,
0x32607f0), [cache+0x98] +0x6c, [cache+0x2c8] (0x1098170), the direction tag 0x119ed90 (ported), the shared ground checks 0x11a0420, the TM virtuals +0x68 (idle with
fire flags), +0x6f0, +0x6f8, +0x700, the tracker timer object (0x14563e0, 0x1456b20).

The shot (not ported): the host will need the weapon's fire path to create a shot (WeaponWebShooter vf32 / vf95 / vf42 / vf43), the shot's flight (60 m/s, range
200: a swept test against the world and peds), the hit on a ped (a damage packet with the web status: kWebImpact, StatusAmount 10; the charged shot kSuperFlyBack with
WallStickDistance 2.5 probing for a wall to stick the target to) and the events the hit raises.

## 10-11 Round two: Stationary Local batches, the two open items, weapon config, web shooter input, weapon manager accessors

- Stationary Local batch A 0x1372400 (the actor's forward = row 2 / [+0x78], and the graph's aim [[cache+0x50]+0x54c] in the actor frame, as the Action message's fields
  0xb37847ee / 0xcb86ef8f) and batch B 0x13726d0 (+0x188 = (double)(float)[0xc10e6e0] when 0x115dfb0, the tracker's yaw / pitch as fields 0x3cb31d7d / 0x3ecc7218, the graph's +0x48 bit 1
  around the send) ported into port/state/stationary_fire.cpp; oracle cases added (the NaN scale and NaN-payload pairs are sampled deliberately). Mutants B1..B15.
- The two open items are located (docs/re/web-shooter.md, "The two open items"): the AirFire row index is HeroWAMUser +0x11c, a count of HeroWeaponFiringStateStartedEvents inside a 2 s window; the type
  0x31-listener is registered for WeaponFiredEvent, sent by WeaponBase vf95.
- [cache+0xd0] and [cache+0xd8] are the same object (the HeroWeaponManagerLocal): the accessors 0x115c140 / 0x115ca20 / 0x115cb90 / 0x115cbb0 / 0x115b440 / 0x115c720 / 0x115d990 work on the +0x87x / +0x88x /
  +0x92x fields of the manager that +0x914 / +0x918 / +0x910 (0x115db00) also belong to. Ported with state_weapon_manager_oracle.
- configs/equipment/wpn_web_shooter_item.config -> WeaponConfig configs/equipment/wpn_Web_Shooter_Weapon.config (type WeaponConfigGame; Prius.Obj WeaponWebShooterPrius: MaxCharge 3, MaxChargeUpLevel 3,
  RechargeDelay 2 (min / max ammo 1), RechargeRate 1, ChargeUpDelay 0.5 (initial / repeated 0.6), ChargeUpRate 2; TargetingRange 40; ShotList of 3; TriggerList of 6; AmmoList -> configs/weapondragonpistol_ammoitem/
  wpn_web_shooter_ammoitem.config MaxAmmo 8, recharge delay 1, rate 1). Loader: port/assets/web_shooter_config.cpp (msm2/web_shooter_config.h); test state_weapon_config prints every value.
- WeaponWebShooter vf92 0x1886a60 ported (state_web_shooter_input_oracle): while the tap hold (+0x6d8) is set and not 0.25 s old (+0x6d0 vs the game time global 0xc10e6e0) and the HeroWeaponManager component's
  vf +0x108 holds, the fire input word is 0x1000001 for the trigger values 0, 1 and 9 (bits other than 0 and 3 clear, and not 8) and 0 otherwise; without a held tap WeaponGame vf92 answers.

## Host interface, round two (adds to the section above)

Weapon config values the host must use (all read from the install by LoadWebShooterConfig):
- Weapon: MaxCharge 3, MaxChargeUpLevel 3, charged shot after ChargeUpDelay 0.5 s (first 0.6 s, repeated 0.6 s), ChargeUpRate 2, recharge 1 per second after RechargeDelay 2 s (ammo item: MaxAmmo 8, delay 1,
  rate 1 in and out of combat), targeting range 40, alternate hands (emitters igLoc_webShooter_R / L, triggers 0 / 1 default, 2 / 3 charged, 4 / 5 perfect dodge), RoundsPerSecond 15, trigger button kInputFire, tap type kSingleShotTap,
  charged left trigger ChargeTime 1.
- Normal shot (ShotWebShooterPrius, motion ShotMotionWebShooterPrius): flight speed 60 m/s fixed (ForceFixedSpeed, Min 60 / Max 240), flight time 0.5 s, range 200 m, MustHitTarget, BreakoffIfUntargetable,
  StopOnGroundHit 0, FaceVelocityOrientation, OffsetReductionDistance. Hit packet: DamageType kWebImpact, DamageHashString "WebShooter", StatusAmount 10 (web build-up per hit), knockback tier 0 amount 0 level kTwitch.
- Charged web blast (ShotWebBlastPrius): speed 60, range 40, StopOnGroundHit 1, shot-level StatusAmount 100 and DamageData StatusAmount 80, DamageHashString "WebBlast", kWebImpact, knockback tier amount 1 level
  kSuperFlyBack, ReactType WebBlast, KineticMultiplier 1, PercentImpactFX 0.35, WallStickDistance 2.5 (the probe distance for sticking the target to a wall; its direction was not determined offline).
- Perfect dodge shot (kShot02): StatusAmount 30, speed 60, range 200, HitWaterCollision 1, ammo consumption 0.
- The sweep (ray or sphere, radius, surface mask): CollRadius / CollRadiusImpact are not authored in these configs (class defaults not read), HitMoveCollision / HitWaterCollision / HitThrowables are VariableSpeedShotMotion
  flags (reflect.tsv); the world query itself is behind virtual calls in the shot stack and was not located: NOT FOUND offline.
- Webbed to a wall: the enemy side must accumulate StatusAmount per hit (10 normal, 80 / 100 charged) into its web status; the charged blast's kSuperFlyBack knockback plus WallStickDistance 2.5 sticks it to a wall within that
  distance of the hit. The status build-up threshold, the status effect (StatusEffectWebbed / TrackerWebbed hooks in gadgets-1 were never called) and the wall probe direction are NOT FOUND.
- HeroWeaponManagerLocal fields the host owns (msm2/weapon_manager.h): +0x744 / +0x82c fire blockers, +0x858 / +0x85c slot cooldowns, +0x878 / +0x87c / +0x880 / +0x884 / +0x888, +0x910 / +0x914 / +0x918 selected slot, kind, weapon
  handle, +0x920 last fire time, +0x928, +0x8d8 context with +0x60 (vf +0x70(0x13) blocks firing) and +0x120 (+0x68); calls 0x3747290 (weapon of handle), 0x185a9b0 (slot, +0x60 kind), 0x3737980 (slot count), weapon vf +0x440
  (are two slots interchangeable).
- The tap hold of vf92: the weapon's +0x6d0 / +0x6d8 and the manager component 0xb2240a0 (vf +0x108).

## 2026-10-11 Reference take for the shot (lead): dev/webshot-1

harness/fight.py dev/webshot-1 --plan "rb*3,wait:2,rbhold,wait:3,rb*4,wait:2,rbhold,wait:3" with
re/specs/gadgets/shot.spec + the state spec, peter_motorpool, 7386 frames at 60 fps; the first rb*3 was out of range
(17 m), the later steps 7.6 m from a hunter.

- Four shots (shot_vf0 / vf10 / vf26, motion_vf18 / vf51, homing_vf18, bullet_vf10, weapon_fired at frames 9447, 9464,
  9483, 9501), each hit 8-9 frames later (shot_vf27, shot_vf48, motion_vf27, motion_vf31 at 9455, 9472, 9491, 9510).
  weapon_fired and bullet_vf10 ran 14 times (the others from 9952 on: the held RB). shot_vf29, homing_vf60 and the
  VariableSpeed vfuncs did not run.
- The flight: motion_vf60 33 calls and homing_vf53 37, one per frame of flight. Each flight frame issues ONE async ray
  (q_ray 0x2c006d0, return address 0x361a2a6) and ONE async sphere sweep (q_sweep 0x2c00900, return 0x361a342), 33
  each; ten more pairs come from 0x36226d8 / 0x3622739. Their arguments (the request, from, to, the radius) are in
  the hooks' register dumps. The weapon itself issues two rays every frame while it is up (returns 0x3734928 and
  0x3734a16, in WeaponBase).
- hit_packet (0x69bdc0, the melee manager's packet to a target's HitReactGame) never ran: the shot's hit does not go
  through it. Where the web status goes is in shot_vf48's dumps (this 0x200, its argument 0x300, pre and post).

## 2026-10-11 Round three: the flight (claude-webshooter, after the take dev/webshot-1)

Commits 3de0e6417 .. (this branch). Files: port/include/msm2/shot_motion.h, port/shot/{shot_collision,homing_step,aim_offset}.cpp, tests/shot/*.

What the take showed about the flight (all from data/recordings/dev/webshot-1, hooks of re/specs/gadgets/shot.spec; python scratch extract in data/scratch/claude-webshooter/take.pkl):
- One web shot is ONE pooled shot object + ONE pooled motion object (the addresses repeat shot after shot). Per shot: bullet_vf10 / shot_vf0 / shot_vf10 / shot_vf26, motion_vf18, homing_vf18, motion_vf51,
  homing_vf53 (first step, spawn frame), then every flight frame: motion_vf60, homing_vf53, then the batch 0x361c210 (a job-thread loop: for each motion with +0x25 bit 0 and not bit 1, vf +0x170 = IssueCollision(dt * [motion+0x18]))
  issues the ray (return 0x361a2a6) and the sphere sweep (0x361a342). The hit frame: motion_vf60, motion_vf27 (xmm1 -0.054, the hit time), motion_vf31 (xmm1 0.1), shot_vf27(this, 0xd930bcb2, payload)
  (SimpleShot::vf27 0x36152c0 is a message dispatcher: hash 0xd930bcb2 / 0x98901568 tail-jump to vf +0x78, 0xf22f9cd1 calls vf +0x168, 0x54f0dd06 calls vf +0x170), shot_vf48, homing_vf53.
- IssueCollision: BasicShotMotion::IssueCollision(float) (the string is in the binary). radius (+0x18c) is 0 and radiusImpact (+0x190) 0.1 for the web shot: the main query is the RAY (-> +0x164), the impact query the SPHERE
  SWEEP radius 0.1 (-> +0x160); the +0x178 "extra" pair (+0x180 / +0x184) is off. Replay: shot_collision_replay (below).
- The handles the batch writes (+0x160 / +0x164) are consumed and reset to 0xffff between motion_vf60 and homing_vf53 of the next frame (homing_vf53's image has 0xffff, vf60's has the handles): the consumer (HomingShotMotion's
  update fn_3625d60 -> vf59 / vf60 / vf61, fn_362af10) is not ported.
- Corrections: the spec hook "shot_vf29 1692540" is ShotWebShooter vf30 (vf29 is 0x16921c0); homing_vf53's 0x300-byte dump does not cover the fields it uses (+0x328 .. +0x3ca) and motion_vf60's output (+0x338) is outside it too.
  vf53 changes only +0x19c / +0x1a0 / +0x1a4 inside the dump (the steered velocity, 29-31 of 37 calls).

Ported, each with an exe oracle (the original from Spider-Man2.exe mapped beside the port, every MSM2 callee a logging stub answered identically on both sides, arguments compared by bits, the whole motion block compared):
- IssueCollision 0x361a0a0: shot_collision_oracle, 1,000,000 cases, 2,000,000 checks, 0 mismatches. Sampling: the 1e-4 gates exactly and one ulp either side, pools of vectors where two sum orders disagree on the gate,
  inf / NaN with different payloads, the vtable calls that rewrite their arguments (the port must use the rewritten values). Mutants (30): caught 26; C15 (max order of the extra length), C17 (aim + from), C20 (blend of the length)
  and C30 (s * z) are equivalent because that length is only compared with 1e-4 (a NaN fails the compare either way) and the aim is finite when it passes. Rerun: build/tests/shot/shot_collision_oracle data/recordings tests/testset.txt 1000000.
- HomingShotMotion vf53 0x3624b50: shot_homing_oracle, 1,000,000 cases, 2,000,000 checks, 0 mismatches, plus a NaN storm (6 % of cases: random NaN payloads and signs in the inputs). Mutants (50): caught 33. Not caught, and why: H3, H7, H12, H13, H20, H24,
  H26, H31, H32, H34, H36, H42 (a commutative operation or a max whose NaN operand cannot reach the result: after the `dist >= 1e-4` gate the aim vector is finite; LinearStep never returns NaN), H29 ((d*d)*d = d*(d*d)), H35
  (m2 > 0 always after the gate), H44 (the angle is never NaN: AngleBetween clamps through vmaxss), and two that need an exact float coincidence: H21 (the tiny-length branch `q < 1e-15` is unreachable after the 1e-4 gate) and H43 (the
  angle exactly 0.001).
- ShotMotionWebShooter vf60 0x1666be0: shot_aim_offset_oracle, 1,000,000 cases, 0 mismatches. Mutants (20): 18 caught, A18 equivalent (the identity's unused w), A19 not a real mutant (needs joint == 7).
- Replay shot_collision_replay on dev/webshot-1 (build/tests/shot/shot_collision_replay data/recordings tests/testset.txt): for each of the 33 flight frames the motion image after that frame's homing_vf53 goes through IssueCollision; the recorded queries of the frame (q_ray 0x361a2a6,
  q_sweep 0x361a342, in order by qpc) must be a ray then a sweep, and the bytes +0x160 +0x164 +0x180 +0x184 +0x1cc..+0x1d4 +0x235 must equal the next frame's motion_vf60 pre image. 957 bytes compared, 0 mismatches. What the next image supplies (circular, not independent):
  the handles the world returned and the vf40 answer (+0x1cc); the shot's position (the queries' from) is not recorded. Not replayed: vf53 and vf60 (their inputs live beyond the 0x300 dump: +0x328..+0x3e0), 4 hit frames (no next image).
  The pre/post images of homing_vf53 are therefore only usable for +0x19c..+0x1a4 and only if +0x358.. were known; the config values the step reads (HomingShotMotionPrius Breakoff* / HomingSpeedScale*) are loadable from the install but the motion's copy is unrecorded.

Env semantics the host must supply (shot_motion.h): see "Host interface, round three" below.

## Host interface, round three (the flight; adds to the sections above)

Per flight frame, in MSM2's order, for one web shot (shot object + motion object are MSM2's; the host owns the answers):
1. UpdateAimOffset (vf60): the target actor from the motion's handle (+0x328; the ped), its animated object (+0x5f flag, skinned / rigid joint matrices for the target's joint index +0x350: the host answers a joint's world translation),
   else a named point of the actor (0x36b0b70(actor, hash +0x3d4)) with the optional +0x3dc lift, and the actor's world matrix ([actor]; null = identity). Output: the aim point in the ped's frame (+0x338). For a GTA ped: joint = the targeted bone, matrix = the ped's.
2. HomingStep (vf53, xmm1 = dt): the target's matrix again, vf62 (AdjustTarget: a hook to change the aim point), the camera frustum test of the target (component 0xc2211e0 -> the camera table 0xa1967f0 -> 0x2c6e280 with the ped's bounds: "is the target on camera"), the shot's current position
   (0x362aa10), the travel vector (vf45: -speed * direction, used for gravity compensation), and the actor / shot order stamps (0x28a6300, 0x29ba730: scheduling order). It steers +0x19c (the velocity) toward the aim point with the config's speed / turn rate / breakoff angle
   and breaks off when the target leaves the camera for offCameraLimit seconds.
3. IssueCollision (the batch, after the above): vf45 travel, shot owner (vf25) and the filter (vf28: layers, exclusions) for the request, vf40's segment end (position + velocity * dt), the Coll_IssueRay(from, end, kind 2) handle (-> +0x164) and the
   Coll_IssueSweep(from, end, radius 0.1, kind 2) handle (-> +0x160); the host answers the two handles with the world's result next frame (Coll_GetResult 0x2beea10 -> hit list: position, normal, fraction, body, entity).
The hit (not ported): motion_vf27 / vf31 and ShotWebShooter vf27 (message 0xd930bcb2) / vf48 on the hit frame; vf48 (1723 bytes) looks up 14 components of the hit actor (classes at .data 0xadf8f90, 0xc24ffc0, 0xb1eff90, 0xb87d740, 0xc205e40, 0xc1e5a70, 0xae64540, 0xad6ec60, 0xb6b9900),
reads the config's 'Attack Delay' and builds messages with the hashes 0x21eb297b, 0x7ead9064, 0x216ac58e, 0x94edad0f, 0x5e8211fa, 0xc3272bc7 through 0x3093b20; the status build-up is in there, unread.

## 2026-10-11 Second reference take (lead): dev/webshot-2

re/specs/gadgets/shot.spec rewritten for what round three found missing: the shot 0x300 and the motion 0x400 bytes
before and after every hooked vfunc (the motion's fields run to +0x3e0), shot_vf29 (0x16921c0) and shot_vf30
(0x1692540) named as they are, the homing update 0x3625d60 with 0x362af10 / 0x362aa10 / 0x362a770 and IssueCollision
0x361a0a0, the weapon's fire path (vf22 0x1886870, WeaponBase vf22 0x3732fd0, vf32, vf42, vf43 0x1886dd0, vf95, the
fired event), HeroWeaponStateFiring (0x146ec80 / 0x146ea70 / 0x146eff0), the shot library's own rays and sweeps with
their request and endpoints (callers 0x361a0a0-0x361a400 and 0x3622600-0x3622800), and, recorded only inside
shot_vf48 (hooks h48_<rva>), the message builder 0x3093b20 and the lookups 0x29bd7b0 / 0x29bd860 / 0x29bea20 /
0x28a8970 with their arguments and results.

Take: harness/fight.py dev/webshot-2 --plan "rb*4,wait:2,rbhold,wait:3" x3 at 7.6 m from a hunter, 11698 frames at 60
fps. Eight shots: shot_vf0 / vf10 / vf26 / vf29, motion_vf18 / vf51, weapon_vf32 / vf42 / vf43 / vf95, firing_enter /
exit 8 calls each; eight hits (shot_vf27, shot_vf48, motion_vf27, motion_vf31), inside them 102 message builds, 58 +
16 component lookups and 76 entity lookups; 68 flight frames (motion_vf60), 79 homing updates and IssueCollision
calls with 89 rays and 89 sweeps; weapon_vf22 runs every frame (68316 calls). shot_vf30, SimpleShot vf27 (0x36152c0)
and the batch 0x361c210 did not run under their hooks.

## 2026-10-11 Round four: the hit (claude-webshooter, take dev/webshot-2)

Commits 06eb35974 (vf48), 892316b86 (replay), 5bde09d41 (vf27 + BasicBullet vf27), 43e31cf26 (class names), 114ae1434 / 5380ecee3 / (HEAD) (docs). Files: port/include/msm2/shot_hit.h, port/shot/shot_hit.cpp,
tests/shot/hit_oracle.cpp, tests/shot/hit_replay.cpp, their CMakeLists, docs/re/web-shooter.md ("Round four" sections). No bake or import step ran (the wall-clock rule: none to record).

What was found (details and tables: docs/re/web-shooter.md, "Round four"):
- vf48 is the shot's bookkeeping around the damage action, not the packet builder. The packet (a DamageEvent, DamageEventBase fields mapped from reflect.tsv) is built by ShotActionDamage vf2 0x364a600 -> vf1 0x364aa20 ->
  0x364b440 / 0x3426110 and queued in the global damage queue (.data 0xa053210); the hit_packet 0x69bdc0 is not on the path (confirmed by the take: it never ran).
- The component class .data 0xb87d740 is StatusEffectTrackerWebbed, the web status accumulator (+0x54 amount, +0x58 limit). The other class ids the hit uses were named (data/re/classinfo.tsv):
  InvestigateStimulusComponent, VenomBossBot, TargetData, HeroLocal, CooldownComponent ("Attack Delay"), AwarenessBase, Bot, WebShooterSplashZonePerk, BreakableComponent, KickableComponent.
- The shot flags are config: bit 1 DoHeadshotReacts, bit 2 AlertEnemies, bit 3 HitPassiveIsQuiet (bits 0 / 5 are set by the hit; bit 4 elsewhere).
- Ported with oracles: vf48 (49 mutants), vf27 + BasicBullet vf27 (34 mutants), the tier pick. Oracle notes: Oracle::get stubs 0x29ba730 (the actor handle, zeroed) for the swing tests; hit_oracle puts the first
  12 bytes of the original back; the exe's global 0x9f57530 is set to a fake world value; the sampling puts the 1e-4, 0.65 and 0 gates, NaN payloads, a ratio of exactly 0.65 +- 1 ulp, headshots (6 % of cases) and
  every presence / absence of a component or field on the paths (counts printed: 92 % applied, 7.7 % hit registered, 22 % template writes, 15 % blackboard sets, 6 % headshots; vf27: 7 % alert events, 25 % kicks,
  62 % destroys, 14 % shooter notices). Mutant lists: data/scratch/claude-webshooter/mut_hit.txt, mut_hit2.txt, mut_msg.txt, mut_msg2.txt (not committed).
- Replay: for each of the eight hits the port, given the recorded shot bytes and message fields and the recorded depth-1 lookups of vf48, makes exactly the recorded lookups in order (field hashes with their slots,
  component classes found / not found, owner, weapon), reads the recorded slots, applies the action once, registers the hit with the message's HitNormal, and leaves the shot's bytes as recorded. 40 checks, 0 mismatches.
  What it cannot prove (not in the take): the action's own bytes (shot +0x170), the actor / component objects behind the handles, the values the component calls return; the oracle covers those on the exe's code.

Host interface, round four (what the GTA host answers / receives; adds to the sections above). The port functions: ShotWebShooterMessage(shot, hash, msg, MessageEnv) for a message to the shot (it composes
BasicBulletMessage) and ShotWebShooterHit(shot, msg, HitEnv) (called by BasicBulletMessage through BulletEnv::Hit). A host that does not run MSM2's own shot objects can skip them and do directly what they do:
1. On the shot's contact with a ped: build the "Collision" message with HitPosition, HitNormal, HitVelocity (= the shot's velocity), JointIndex (the bone hit), the target handle, FalloffFactor 1, the travelled
   distance (0x866571f), and send it to the shot.
2. The ped receives one damage packet with: attacker = the shooter, Type kWebImpact (the DamageData's DamageType), Amount = Damage * the falloff (Damage is not authored in the install's config for the
   web shot or the blast: the class default, not read), knockback tier by travelled distance (normal shot: kTwitch, amount 0; blast: kSuperFlyBack, amount 1), StatusData one entry {type 0x15 (set by the
   shot's vf0; 0x2d with amount 100 for a headshot), amount = StatusAmount (10; blast 80 / 100; perfect dodge 30) * the falloff (the config's Falloff.ApplyToStatus = 1) * action +0x38}, KineticMultiplier
   (blast 1), the template fields WallStickDistance (0xe4844dab, 2.5 for the blast), ReactType (WebBlast for the blast), HitPauseDuration when above 1e-4, for a headshot field 0x216ac58e, for a passive
   target 0x5e8211fa; plus HitPosition / HitNormal / HitDirection and the joint.
3. Around it (vf48): the target's StatusEffectTrackerWebbed +0x439 = 1 when amount / limit > 0.65 and the shooter has the web shooter out; "Attack Delay" = max(current, AttackDelay) in its CooldownComponent;
   the shot is flagged 0x20 on a Venom boss; the hit register (WebShooterSplashZonePerk) with the target, the shot, its position and HitNormal.
4. Around it (vf27): a Kickable target is pushed with the impulse -20 * HitNormal (unless its investigate stimulus is flagged), a Breakable ends the shot; with AlertEnemies, nothing absorbed and not a Bot:
   GadgetAlertEnemiesEvent. After the hit: WebProjectileHitEvent (or ...InvestigateStimulusEvent) and the splat. The shot is destroyed (vf15) after the hit unless OnlyDestroyOnTarget is set and the
   target has no TargetData; the config's shot lifetime / DelayDestroyBullet apply otherwise.
5. What the receiver does with the status (not ported, docs/re/web-shooter.md "The receiving side"): StatusEffectTrackerWebbed vf11 AddStatus(amount) clamps +0x54 to the limit +0x58, posts
   StatusEffectBuildupEvent (percent = +0x54 / +0x58 * 100) and applies the StatusEffectWebbed at the limit (global Duration 4 s, per-enemy Threshhold / DecayRate / DecayDelay / BlockoutDuration /
   RefreshMode); the wall stick is the BotStateWallStuck state the react graph enters (probe and WallStickDistance consumer not located).

Not done this round (be plain): item 2 (the receiving side) is located and read in part, nothing of it is ported or oracle-checked; item 3 (creation and fire) is read only for vf0 / vf10 and the take facts
(no port); item 4 (try-fire decision, charge / ammo) was not started. The dispatcher that hands the event's status entry to the tracker's vf11, the decay (tracker vf16), the wall probe and what reads
WallStickDistance are open. Hooks wanted for them are listed at the end of docs/re/web-shooter.md.
## 2026-10-11 Third reference take (lead): dev/webshot-3, what the hit does to its target

re/specs/gadgets/shot_target.spec (round four's wanted hooks) + shot.spec + enemyreact/health.spec + testset/state.spec;
harness/fight.py dev/webshot-3 --plan "rb*3,wait:1.5,rb*3,wait:1.5,rb*4,wait:3,rbhold,wait:4,rb*6,wait:3,rbhold,wait:4,
rb*6,wait:3,rbhold,wait:4", 3976 frames at 60 fps, the hunters 0.9 to 9 m away in the yard. 21 shots (weapon_vf43)
and 21 hits (shot_vf48); ShotActionDamage vf2 / vf1 46 calls each, the event 0x364b440 39, the status entry 0x3426110
328, StatusEffectTrackerWebbed vf11 13 and the base 0x16ae270 3, HitReactGame 0x69b780 6, BotStateWallStuck OnEnter
1, the splash perk 0x159f8a0 16, the shot's bus posts 47, the queue allocators 31 / 31 / 1.

## 2026-10-11 Round five: what the web shot does to the enemy (claude-webshooter, take dev/webshot-3)

Commits f58231f41 (damage packet), 7cb0dcba4 (its replay), 1c9aa95a7 (status tracker), 03821cd97 (its replay), 01b09f450 (status config, spec), and the docs commit. Files: port/include/msm2/shot_hit.h (DamageAction / HitShot grown to their
real fields), shot_damage.h, port/shot/shot_damage.cpp, status_tracker.h, port/status/status_tracker.cpp, status_config.h, port/assets/status_config.cpp, tests/shot/{damage_oracle,damage_replay}.cpp,
tests/status/{tracker_oracle,tracker_replay,webbed_config_replay,actor_config}.cpp, re/specs/gadgets/shot_target2.spec, docs/re/web-shooter.md ("Round five"). Outside the allowed list: none. No bake or import step ran (nothing to time).

Results per item (details and tables in docs/re/web-shooter.md, "Round five"):
1. **Timeline**: written (21 hits, the three tracker histories, hunter A's full sequence hit -> wall stuck -> killed, the splash perk, the DamageEvent fields). Gaps, plainly: no charged shot exists in the take (the three `rbhold`
   steps fired nothing); the hunters' bot-state enters were not recorded (the hook was the hero's machine); the event's custom data values were not recorded. shot_target2.spec asks for them.
2. **ShotActionDamage vf2 / vf1 / 0x364b440 / 0x3426110 (+ the refresh)**: ported, shot_damage_oracle 1,000,000 cases, 20,000,000 checks, 0 mismatches (call logs by bits, the action, the event, the status entries compared after both
   runs); replay 21 hits / 693 checks / 0 mismatches. Mutants: 64, caught 57. Equivalent (7): S4 (`type == 0` retest: the type is the event's own, already the same), B2 (`>= 0` vs `> 0` on the status amount: the entry's own 1e-4 gate decides), B3
   (`f18 == 0` vs `== -1`: both map to the event's type, which 0x364b440 just set to the action's), B12 / R9 / A14 / A15 (operand order of a multiply whose NaN result cannot reach an output: every consumer is a `>` gate, an fmax / fmin that
   returns its second operand on NaN, or an unordered return). V5 (`joint >= 0` for `!= -1`) was missed until the sampling got negative joints other than -1; caught since.
   Found by the oracle's design, not by luck: the compares of the event builder are `vucomiss; je` (equal AND unordered skip the write) and `vcomiss; jb` (unordered takes the branch), the port's `Differs` / `>=` forms follow that.
3. **StatusEffectTrackerWebbed** (vf11, vf18), the base's vf10 / vf11 / vf18 / vf19 / batch update: ported, status_tracker_oracle 1,000,000 cases, 42,000,000 checks, 0 mismatches; replay 13 Webbed + 3 base adds, 180 checks, 0 mismatches.
   Mutants: 50, 49 valid (T43 matched no text), caught 40 (T7 crashes the oracle: counted), equivalent 9 (T12 / T22 / T23 / T35 / T38 / T39 / T42 / T46 / T49: operand orders and a `+ 0` whose NaN / -0 cannot reach a stored value). The oracle caught one
   wrong constant while I wrote it: the blockout jitter's scale is 0x34000001 (2^-23 plus an ulp), not 2^-23. The **decay is located and ported** (the base batch 0x16ae690, per-tracker form 0x16aebe0; vf16 was a wrong guess: it is
   CreateEffect). The **config** is read through assets::ConfigNode (status_config.cpp): an actor's ThugBot > BotConfigData.StatusEffectsConfig names a BotConfigStatusEffects whose Webbed* fields Bot::vf105 0x3e88d0 copies into the
   tracker's Prius. It reads the Kraven melee hunter's values (30 / 10 / 2) and trackers A and C of the take match it; tracker B (20 / 0 / -1) matches no config of the install and the class defaults are not in the install's data
   (said exactly in docs/re/web-shooter.md). StatusEffectWebbed (the effect) and vf16 are **read only**: what the effect does to the bot is its StatusWebbedImpact event (frame +2) and the state requests below.
4. **From the event to the reaction**: recon only (docs/re/web-shooter.md, last section). Located exactly: HitReactGame 0x69b780 forwards the event to BotReactionGraphManager vf20 -> BotReactGraphComponent 0x4c8330 -> 0x4c8df0 (the
   existing react graph machinery; `ReactContext::kPacket` is a DamageEvent), the web graph nodes by class and what feeds them, the wall stick's request chain (BehaviorBotReactGraph vf4 -> 0x4b2810 -> 0x4bd5f0 -> BotStateWallStuck)
   and its one recorded sequence (3 taps -> full web -> StatusWebbedImpact event -> BotStateWallStuck -> a kill event with Amount 100 four frames after the hit). Not found: the dispatcher from the queue to the components, the reader of
   WallStickDistance, the wall probe's inputs. What the existing bot react port covers: the graph run itself and the hosted full-body reaction classes including all the web ones (enemy.cpp, by driver clips: a stand-in); not the
   context for an event without a melee move, the special-react / custom-data tables for the web values, or the states' own motions.

What contradicts round four: the tracker's vtable (0x535beb8), vf16 (CreateEffect, not the update), the buildup event's +0x138 (the status type), the claim that HitReactGame is the first stop (the tracker also takes the event and most
targets had no HitReactGame call), and "the status entry reaches vf11 through the event's dispatcher": it does, through vf10 0x16ae070, whose own caller is still unlocated.

Replay honesty (what each replay does not prove): the damage replay supplies the motion's velocity (the message's HitVelocity: the speed differs from the recorded +0x54 by up to 3e-4 relative, checked within 1e-3), the weapon
component's id / hash / macro (taken from the recorded action), the shot's actor handle (taken from the bus post of the same frame), the weak-spot lookup (none), the player test (true); the tracker replay supplies the game time, the
threshold query (the identity, which the recorded limits then confirm), the positions (placed to give the recorded share), the effect objects, and only compares the fields the port owns plus the bus posts' hashes and senders.

Host interface: the target side (what the GTA host does, in MSM2's order, from a shot's hit to the ped's reaction)

Per hit, with the functions above (all in MSM2 space, inside GameMxcsr):
1. **The hit** (round four's `ShotWebShooterHit` / `ShotWebShooterMessage`): the host builds the "Collision" message and calls it. `ShotWebShooterHit` calls `HitEnv::Apply` = **`ShotActionApply(action, shot, ApplyEnv)`**.
   The host answers: `FindField` / `ReadField` (the nine message fields above), `ResolveEntity` (the 8-byte handle: a GTA ped is found through the 32-bit form in the take, so `ResolveEntity` may answer null and
   `ResolveActor32` the ped's actor), and implements `ApplyEnv::Build` by calling **`ShotActionBuild(action, shot, target, position, normal, direction, joint, falloff, scaled, BuildEnv)`**.
2. **`BuildEnv`** answers, in this order: `ResolveActor32` x2 + `FindComponentTable` (the weapon actor's WeaponBase: hash, id, `WeaponMacroType`), the shot's own component by its actor, `LookupComponent` (the shot's motion: its velocity),
   `ResolveActor32` (the shooter: `DamagerIsPlayer` must answer true for Peter), the weapon actor's DamageTunerBase (**stand-in: none**, the take had none), `QueueWithJoint` / `QueueWithPosition` / `QueueBare` (the host's event queue:
   it returns a zeroed **DamageEvent** of 0x4d0 bytes, the host decides its delivery), `NewStatus` / `StatusEntry` (a 0x38-byte entry array on the event), `TemplateAt` / `TemplateData` / `SetTemplate` (custom data by hash:
   WallStickDistance 0xe4844dab, the ReactType; **stand-in: the host stores them as a small hash map**), `FindWeakspot` / `JointRecord` / `WeakspotHit` (**stand-in: the ped's head joint = the weak spot; GTA's bone ids to MSM2's**), `Post`
   (vf3: nothing for the web shot). The result is the DamageEvent of the table above: type 22, amount 0, kTwitch, one status entry {0x15, 10, 0}, impulse 22, ImpactVelocity = the shot's speed, the WebShooter hashes.
3. **Delivery, next frame** (MSM2 consumes the queue in the following frame: do the same, one frame later): to each component of the target that handles damage events. For the web the host calls
   **`HandleDamageEvent(tracker, event, TrackerEnv)`** on the target's `Tracker`. The host answers: the damager's actor chain (`ResolveActor32`, `ParentActor`, `FindComponent*` for the source id: Peter's HeroCharacter +0x1c),
   `StatusEntryAt`, `RemapType` (identity), `IsBlocked`, `GameTime`, and the effect machinery. It ends in `AddStatusWebbed(tracker, amount, source)`: posts the **StatusEffectBuildupEvent** (the host may feed its own UI /
   audio from it), keeps the front / behind shares by the source's position (`ActorPosition`), and at the limit asks the host for `CreateEffect` (**stand-in: a webbed state the host owns: the ped is wrapped (a shell mesh: `CreateShell`) and
   stays so for the effect's duration (the tracker's +0x6c = 4.0 s in the take x `DurationFactor`)**), `RefreshEffect` / `SetEffectDuration` + `PostReWebbed` for further hits on a webbed ped.
   `ResolveThreshold(threshold)` = identity (the take). Per frame the host calls **`UpdateBatch`** on the trackers (decay, idle clock, the effect's end -> `EffectEnded` = `WebbedEffectEnded`).
   The tracker's Prius values come from **`LoadWebbedConfig(archives, StatusEffectsConfigOf(archives, actor))`** (the Kraven melee hunter: threshold 30, decay 10 / s after 2 s); a GTA ped that is not one of MSM2's actors takes the
   hunter's. Unknown values (tracker B's) stay stand-ins.
4. **The reaction** (nothing ported): a ped that the effect webbed plays a web struggle (the graph's BotReactWebStruggle / FaceWeb / WebBlanket nodes by their driver clips: already hosted in enemy.cpp by class), a ped that is webbed
   next to a wall (the probe: **stand-in: a raycast along the web's travel direction and the hunter's facing within about 2 .. 2.5 m**, the take's request carries the wall point and normal) is stuck to it (BotStateWallStuck's pose:
   not ported; **stand-in: GTA's own web-stuck pose is absent, the host freezes the ped in its baked struggle pose against the wall**) and, as MSM2 does four frames later, **killed** (a Type-22 amount-100 kKill event: in the host
   GTA's health to 0, the ragdoll and death by GTA). For a plain hit (not full) the take shows, for hunter B, no HitReactGame call at all; the first add starts the initial web shell (`CreateShell("_webImpact_initial")`). The hunter A's per-hit HitReactGame
   events (frames 3858, 3876) did not start a visible state change in the recorded sequence (no state enter was recorded: unknown).
5. **Still stand-ins in total**: the damage tuner (none), the weak spot, the template storage, the effect / shell, the wall probe, BotStateWallStuck and the kill, the splash perk (nobody builds its event: the splash's
   second webbing of a neighbour is missing), the charged shot's path (kSuperFlyBack, WallStickDistance; no recording), and every reaction beyond what enemy.cpp hosts.


## 2026-10-11 Fourth reference take (lead): dev/webshot-4, the bot's side with states

re/specs/gadgets/shot_target2.spec (round five's) + shot_target.spec + shot.spec + enemyreact/health.spec +
testset/state.spec; harness/fight.py dev/webshot-4 --plan "rb*3,wait:3,rb*3,wait:3,rbhold@1.5,wait:4,rbhold@2.5,wait:4,
rb*3,wait:3,rbhold@1.0,wait:4,rb*4,wait:4" (rbhold@S holds RB S seconds), 3822 frames at 60 fps. Ten shots
(weapon_vf43, shot_vf0 / vf48 10 each) for thirteen taps and three holds of 1.0, 1.5 and 2.5 s: which presses fired is
in the take's pad records and firing_enter (10); no hold is known to have fired a charged shot. The target's side:
sad_vf1 / vf2 / event 54 each, sad_status 104, webbed_add 6, webbed_try 1, tracker_add 2, tracker_effect 2,
effect_enter 2, shell_create 5, hitreact_event 7, react_event 7, react_run 18, react_exec 3, bot_hitreact_enter 2,
wallstuck_request 1, wallstuck_enter 1, wallstuck_update 2737, splash_hit 7, cd_set 409, bot_setstate 11890.

## 2026-10-11 Round six: the reaction of a webbed enemy (claude-webshooter, take dev/webshot-4)

Commits: the timeline / recon commit (docs/re/web-shooter.md "Round six" + re/specs/gadgets/shot_target3.spec) and this log. **No port and no oracle this round**: the lead asked for four ports in order; item 1 (the timeline) was done completely, and
the reading for items 2 to 4 showed each of them is an order of magnitude larger than a round-five port (the context packer alone 0x4c58c0 + helpers is about 800 instructions with some 40 queries of the bot's components; BotStateWallStuck OnEnter 604 instructions with 25 callees; the
request builder 0x4bd5f0 500). I chose to establish what the host needs to know from the take and the code, write down everything exactly, and ask for the missing recordings, instead of porting one of them incompletely. Plainly: items 2, 3, 4 are **located and read, not ported, not oracle-checked**; the facts below are
from the recording or the disassembly as stated. Files touched: docs/re/web-shooter.md, docs/log/claude-webshooter.md, re/specs/gadgets/shot_target3.spec (nothing in port/ or tests/).

Item by item:
1. **Timeline**: done (docs/re/web-shooter.md): the 16 presses and what each fired; the weapon's try-fire per trigger (the holds: all six triggers returned 0 for the whole hold, the weapon object does not change: no charge ever started; the cause is not in the take), the hits, the trackers (A: 3 taps webbed it; the splash webbed a neighbour of the
   other tracker type at once), and A's frames: tap 1 -> BotStatePlayAnim `StandToTense`; taps 2 -> nothing; tap 3 (3996) -> effect (4 s), BotStateHitReactGame twice (frames 3996, 3997: keys chest / kAny / kRangeMedium / no weak spot), 3998 webbed_try -> wallstuck_request -> BotStateWallStuck, 3999 the kill event, then the state's
   update every frame to the end of the take (2737 frames): the corpse stays pinned.
2. **From the event to the reaction**: HitReactGame 0x69b780 (+0x330 component vf +0xa0) -> BotReactionGraphManager vf20 0x695ec0 -> BotReactGraphComponent::OnDamage 0x4c8330 -> 0x4c8df0 (vf +0x60 builds the context, 0x4c76e0 the Impact run, then the damage-mod candidates, the kill flag), read. The context of the 18 runs: the DamageEvent is **copied whole into the context at +0x28**
   (host stand-in: only three scalars), the flags / names / stamps at +0x2b0 .. +0x2e4 decoded from the take (docs). The special react of the events (`0xbe08d0`): web shot -> 3 WebShooter, StatusWebbedImpact event -> 5, everything else 0; the host's SpecialReact throws on any such entry. The existing ReactGraph has handlers for every check these events reach; the graph's own picks could not be
   read (the candidates are beyond the 0x300-byte dumps): shot_target3.spec dumps the whole context after the run.
3. **BotStateWallStuck**: read in full except the probe helpers and the request builder: the clips by kind (kind 5: React_Webbed_ToWall_Low -> React_Webbed_Wall_Low; 6: ToWall -> Wall; 8 / 9 no intro; end clip React_Webbed_Partial, requested when the wall plane is lost), the offset event, **OnEnter queues the kill (Type 22, flags 0x160, IsWebBlanket 1)**, the bus event, the update's wall plane test (0.25 m)
   and that nothing in the state ends it. Request values of the take (wall point, normal, kind 5, probe 1.5; template WallStickDistance 1.0) and the geometry (the wall 1.3 - 1.5 m behind the hit, in the shot's direction).
4. **StatusEffectWebbed**: 4 s, listeners, no state request of its own; the effect's end ported (round five). Away from a wall: no example in the take.
5. Not started (the weapon side) beyond the finding that no hold charges (above).

What contradicts round five: (a) round five said the wall stick follows a plain third tap "because the hunter stood near a wall (probe)": confirmed and sharpened: the request carries a wall point 1.3 - 1.5 m behind the hit; (b) round five's "the kill event ... Amount 100" is queued by BotStateWallStuck OnEnter itself, not by the graph; (c) round five said BotStateWallStuck "queues its own damage event" and the host stand-in kills: right,
and it is a **kill with flags 0x160 and the template IsWebBlanket**, so the corpse stays pinned (never released in 2737 frames); (d) the take shows B-type enemies (limit 20) are webbed at once by the splash's amount 20: the splash event is the only way B-type trackers got filled here; (e) a charged shot is still unreachable: the holds do not start a charge at all (the try-fire returns 0 for the charged triggers), so "rbhold" is not the right input or a precondition is missing.

Rerun: nothing new to run (no port). The round-five targets are unchanged and still pass.

Host interface: the reaction (what the GTA host calls and answers, in MSM2's order, from the queued event to the ped's react node, the wall stick and the effect's end)

Per web event delivered to a ped (frame after the hit; round five's tracker steps first):
1. **Tracker** (round five): `HandleDamageEvent` -> `AddStatusWebbed`; at the limit `CreateEffect` (host: a webbed state of 4.0 s (tracker +0x6c x DurationFactor), shell `_webImpact_full` / `_webImpact_initial`) and a second event of type 0 / DamageHash `StatusWebbedImpact` 0xda8cf860 / RequestFlags 0x4000 queued for the same ped (delivered the next frame).
2. **HitReactGame handler** (0x69b780): for every event the ped's HitReactGame is also called (host: for peds MSM2 drives): damager -> +0x3c8; kind = special react (3 for the shot's event, 5 for StatusWebbedImpact, 0 else); kinds 3, 4, 0x38 stamp +0x3a8, 0x27 stamps +0x3b0; hit count; bus event 0x2847fe63 with the kind; the headshot / quiet template fields mark the react; then the event goes to the react component.
3. **React graph** (BotReactGraphComponent::OnDamage 0x4c8330): the host builds the ReactContext as MSM2 does: the whole DamageEvent copied at +0x28 (type, status entries, custom data: the container must be a real one: `FindCustom(hash)` for CustomDamageSpecialReact 0xb99a12e5 (value 3 or 5), kCdMove absent, WallStickDistance 1.0, ReactType), +0x20 the bot, +0x2c0 flags (4 aware, 0x10 reacting), +0x2cc the react name = the damage hash of the reaction in progress, +0x2e4 = the damager's WAM bits (2). Then `ReactGraph::Incoming(ctx, world)` (the DamageIncoming run) and `Impact` (the second run; MSM2 runs both on the same frame for an event with no synced move);
   the world answers `SpecialReact` (3 / 5 / 0), `CustomData`, `PacketMove` null. The pick for the web events in the take is **BotStateHitReactGame** (not a graph web node): the host plays the hit-react clip of the bot's HitReactConfig for (hit zone from the joint: chest, direction kAny, range kRangeMedium, weak spot false). The first tap of a volley on an unaware bot starts BotStatePlayAnim **StandToTense** (not from the graph).
4. **Wall stick**: the request builder 0x4b2810 / 0x4bd5f0 is still the host's stand-in (below); **BotStateWallStuck itself is ported** (round seven, the section after this one: OnEnter, the per-frame update, the arm probes, the late update).
5. **Effect end**: after 4 s without refresh (`UpdateBatch` -> `EffectEnded` = `WebbedEffectEnded`): the shell resets, the blockout (adds refused for +0x84 s) starts, the amount returns to 0; for a ped not killed by a wall stick MSM2 requests no state of its own (not recorded: unknown what the web struggle shows).
Anim classes of the hunter to bake (present in `data/anim/graph/hunter_classes.tsv`): `StandToTense` (cf81507a), `React_Webbed_ToWall` (cbdf4a0c), `React_Webbed_Wall` (a8b8dd7f), `React_Webbed_ToWall_Low` (fb278de1), `React_Webbed_Wall_Low` (84f6e164), `React_Webbed_Partial` (5ebf400e); the BotStateHitReactGame clips come from configs/BaseODHitReactConfig/StandardEnemyHitReactConfig.config (the class of (chest, kAny, kRangeMedium) was not recorded: `anim_request_bot` in shot_target3.spec); the web shell actors are `objects/fx/i20/ig_webshell_impactweb.actor` and `characters/enemy/enm_webrap/enm_male/enm_male_webwrap_anim.model` (the config's CocoonImpactWebTorso / FullShell).
What the host still stands in for after round six: the context packing (most of it), the graph's picks, the wall probe and the kind choice, BotStateWallStuck's body placement (the mover), the effect, the web struggle, and everything on the weapon side. Round seven replaced the wall stick state's part of that (below).

## 2026-10-11 Round seven: BotStateWallStuck (claude-webshooter, takes dev/webshot-5 and dev/webshot-4)

Commits on branch claude-webshooter (after the rebase onto main): 84bd405e5 (joint matrix, plane, directions), d676a3426 (vf7, peel-off, placement, push-off cast, held body, update), 52cfa9ec0 (replay of the plane code), 34ab00e6e (OnEnter and the warp start), efbe4b375 (arm checks, late update), 4f901174c (NullEnv), 9b3763900 (vf4, vf11) and this log.
New directories (the lead's rule: new bot-state code in `port/botstate` + `tests/botstate`): `port/botstate/` (CMake `target_sources(msm2port PRIVATE wall_stuck.cpp)`), `port/include/msm2/wall_stuck.h`, `tests/botstate/` (`wall_oracle.cpp`, `wall_replay.cpp`, `wall_enter_replay.cpp`, `null_env.h`). The state is `msm2::botstate::WallStuck` (0x1e0 bytes); the game around it is `WallEnv` / `WallPatchEnv` / `WallEnterEnv` (one virtual per callee, RVA in the comment).

**Item by item (honest status)**
1. **BotStateWallStuck: DONE, ported and proven.** Pieces: joint matrix 0x8970c0, plane 0x8971c0, directions 0x8960f0, vf7 0x896270, peel-off 0x897670, placement 0x898750, push-off cast 0x898100, held body 0x898430, update vf10 0x897b80 (the end-clip request and the plane test), warp start 0x897740, OnEnter vf2 0x896610 (copy, clips by kind, the kill event, the bus event 0x5534a09, the mover notifications), vf4 0x897640 (leave), vf11 0x898090 (position refresh), arm checks 0x8962d0, late update vf12 0x897d60; OnExit (vtable slot 5) is `0x3bc780`, the shared base OnExit (a bare `ret`): **the hook `wallstuck_exit` fires for every bot state, it is not this state's own exit**.
   Oracle: `botstate_wall_oracle`, 1M cases, 86M checks, 0 mismatches (15 functions per case on one random state, the same answers for the original and the port, the call logs by bits and the state, both events, the mover body and the filter bytes compared); 207 mutants, 196 caught, 9 equivalent (A5, A7, A8: a constant is never NaN; L3 of the first batch, X14, U8, S8, S14, S15: the other operand order / gate cannot change a result), 1 not reachable by sampling (S10: the dot gate `>` vs `>=` at exactly 0.707), 1 (S11, the constant's last bit) checked by the constant table against the image.
   Replays: `botstate_wall_replay` (webshot-5 + webshot-4: 2530 calls each of 0x8970c0 and 0x8971c0 with the recorded state before / after: 0 mismatches; 5262 update states: the world point and axes the update holds equal the plane code's result from the same state's request and matrix), `botstate_wall_enter_replay` (the 2 recorded OnEnters: the request copy, the clips, the matrix and world plane, the state bits, the own handle, the speed, the phase: 0 mismatches; the values the take cannot give (the bot's actor, the entity config's offset, the graph tag, the mover position, the config float 0xfaac5e2) are supplied and answered back, so they are not checks).
   **Not testable by the oracle** (the original crashes there): a null root object in the arm checks (the web patch's sphere for a null object, the constant (0, -1048576, 0, 0), is ported from the disassembly but unchecked), a null mover in OnEnter's bus event, and a null target with a joint in the request. **Composite env calls**: the AnimWallStuckOffsetEvent (ctor, data parse, destructor) and the CustomDamageOriginalDamageCause entry are one env call each; the test emulates the callee sequence of the original for them, so what is proven is that the port makes that call at the same point with the same data, not the callee sequence itself.
   The exact placement formula for every kind (offset, pivot scale, directions, clips) is in docs/re/web-shooter.md "Round seven".
2. **The request (0x4bd5f0 with 0x4b2810, probe 0x4c1640): LOCATED, NOT PORTED.** Read this round: 0x4bd5f0 (501 instructions) resolves the bot (rcx+0x48 via 0x28a8970), its webbed tracker (class 0xb87d740, `0x16e7b70`), initialises the request (`0x895ea0`), takes the shot's direction vectors from the damager's object (rows at +0x10 / +0x20 scaled by 1 / [+0x74 / +0x78]), calls the probe `0x4c1640` once or twice (the vector `rsp+0x58` or `rsp+0x68` chosen by `[rsi+0x34] - 7 > 1`, i.e. by the event kind 7 / 8), builds the request on the stack, runs the matrix code (Mat4_Mul, Mat4_InverseAffine for the target joint), reads the custom data `0x73874e82` (0x3426610), the bot's HitReactGame flags (+0x438 / +0x43a) and finishes with the queue (0x327c590 / the slot table at 0xc1e3d80) and the behavior call `0x4b1ad0(this, 0x15, 0, 6)`. The 1.5 of the request (+0x6c) was NOT found as a constant in 0x4bd5f0 (no `1.5` in its instructions), so it comes from a callee or the template; 0x4b2810 and 0x4c1640 were not read this round. Replay of webbed_try / wallstuck_request / wallstuck_probe_query: not done.
3. **React context packer (0x4c58c0, 0x4cb4a0, 0x4ca7f0, 0xbe08d0): NOT STARTED this round** (the order forced item 1 first and it took the whole session; the packer is ~800 instructions with ~40 component queries).
4. **Recon**: done in part. (a) **What a webbed bot away from a wall does**: webshot-5's effects at 4676 and 5171 (the same hunter): no state change and no wall stick; the effect itself (return address 0x16c702c, StatusEffectWebbed) requests `React_Webbed_Partial` (5ebf400e) through `AnimGraph_Request(graph, clip, 0, -1.0)` at its start, for every webbed bot (the two at 4117 too); the AI's later states (BotStateGoto 4713, BotStateFace 5174) are its own. (b) **Who requests StandToTense at the first add**: the bot_setstate record shows BotStatePlayAnim at 4083 / 4668 but the requester is not in the take (the hook has no caller dump): not determined. A hook `bot_setstate` with `pre stk rsp 0x40` in a `shot_target4.spec` would give it; not written (nothing else was missing).
5. Weapon side: not started.

**What contradicts round six** (details in docs/re/web-shooter.md "Corrections"): the helpers 0x8970c0 / 0x8971c0 are the joint matrix and the plane, the probes are issued by 0x8962d0 (IssueArmChecks, vf12); the offset-by-config path exists (0x3256dd0), the takes show 0.165; the request's second joint is 0 in both takes, so the contact event never posts and the web patch is created instead; React_Webbed_Partial is requested in the take at the first probe read (frame 4121), not "when the wall is lost" later: the arm sweeps start off the plane while the body warps in.

Rerun: `cmake --build build --target botstate_wall_oracle botstate_wall_replay botstate_wall_enter_replay -j6`, then `ulimit -c 0; build/tests/botstate/botstate_wall_oracle data/recordings tests/testset.txt 1000000` (about 7 s), `build/tests/botstate/botstate_wall_replay data/recordings tests/testset.txt` and `build/tests/botstate/botstate_wall_enter_replay data/recordings tests/testset.txt`. Mutants: scratch `mutants4.py` (not in the tree) with the lists in data/scratch/claude-webshooter/wm*.txt. No wall time of a bake or import was added (no new data).

## Host interface: the reaction, after round seven (what the host calls, in order, for a webbed ped; replaces point 4 and the wall-stick part of the previous section)

For a ped MSM2 drives that the third tap webbed (point 1 to 3 of the previous section unchanged: tracker, HitReactGame handler, react graph with BotStateHitReactGame):
1. **At the effect's start** (every webbed ped, wall or not): `AnimGraph_Request(graph, React_Webbed_Partial 5ebf400e, 0, blend -1.0)` (StatusEffectWebbed, return 0x16c702c).
2. **Wall stick** (the host decides until 0x4bd5f0 is ported: a wall within about 1.5 m behind the hit along the shot's direction, kind 5 or 6): the host fills the 0x7c-byte request {+0x24 target handle, +0x30 damager, +0x34 hash 0xda8cf860, +0x38 point, +0x44 normal, +0x50 up, +0x5c joint -1, +0x60 second joint 0, +0x64 kind, +0x6c 1.5, +0x74 attach 0 or 1 or 2, +0x78 flags 1} and calls `OnEnter(state, env, request)`. The env answers, in the order of the original (`tests/botstate/wall_oracle.cpp` is the executable list): the base enter (0x32e8060), the target and own actor lookups, the animation graph (tags kDirection, the intro / loop clip requests, `WarpQuery`, `WarpTime`, `WarpDone`), the bot's hit react component, the mover (position, flags +0x154 / +0x77c edited by the port), the entity config (offset event, config float 0xfaac5e2), the event queue (the kill event Type 22 flags 0x160 with IsWebBlanket, then the bus event 0x5534a09) and the mover notifications.
   `OnEnter` writes everything the host needs into the state: the clips, `+0x1d8` offset, `+0x148`, and queues the kill: **the ped's GTA health goes to 0 with the corpse pinned** (the kill's damager is the request's damager).
3. **Every frame** (MSM2 order): `Update(state, env, dt)` (vtable slot 10) -> plane, then the placement (phase 0: warp query, `MoveBody(delta, F, G, dt)`, at the end of the warp `PeelOff`) or the held body (phase 1: `MoveBody(T - Q, F, G, dt)`, the push-off cast `CastRay` / `CastSweep` with mode 2, radius 0.35) and the end clip request when an arm probe leaves the plane; `LateUpdate(state, env)` (slot 12): plane, arm checks (two `CastSweep` of radius 0.1), the web patch once within 1.5 m, `LeaveState` once patched and the end clip was requested; `RefreshPosition` (slot 11) when MSM2 calls it.
4. **Leave**: `OnLeave` (slot 4); OnExit is nothing.
The host's `MoveBody` is the GTA ped's pose: position = the ped's root + the delta the state gives, forward F, up G (BasisFromDirection(F, G)); the delta is `T - Q` (see the formula), so in GTA terms the ped's pivot (root + s * its up axis, s = 1.0 kind 5, 1.25 kind 6 and others, 0 kind 7 / 8) ends at wall point + offset * normal, facing along the wall normal (F = N, G = U) in the takes.
Still the host's stand-in: the request builder (which ped sticks, kind, wall point and normal: 0x4b2810 / 0x4bd5f0 / 0x4c1640), the graph's warp itself (`WarpQuery` is the animation graph's root warp: the host moves the ped along its intro clip to the target and answers the delta; `WarpTime` is the clip time), the collision casts (the host answers `CollResult` / `CollHitPosition` from GTA's collision), the web patch entity (cosmetic), the kill's consequences beyond health 0.

### Lead review of round seven (2026-10-11)
Reran botstate_wall_oracle (1M cases, 86,000,015 checks, 0 mismatches), botstate_wall_replay (10,322 checks, 0) and
botstate_wall_enter_replay (22 checks, 0). Five mutants of my own at 300k cases, all caught: offset 0.165 one bit off
(91,519 mismatches), the 0.1 offset of kinds 7 / 8 replaced (53,247), the warp hold test > for >= (8), probe B on the
normal instead of the up axis (7,330), the web patch condition && for || (69,094).

## 2026-10-11 Round eight: HeroStateAirFire replayed and hosted (claude-webshooter, take dev/airfire-1)

Wall-clock: the replay builds in under a minute and runs in 0.08 s; airfire_host runs in 0.2 s; the full tree build (cmake --build build -- -j 6 -k 0) took 26 s on the cached build, headcheck (clang tree and mingw plugin) 22 s. No bake or import step was added.

### A. The replay (tests/state/air_fire_replay.cpp, target state_air_fire_replay, `ulimit -c 0; build/tests/state/state_air_fire_replay data/recordings tests/testset.txt`)

dev/airfire-1 has five AirFire entries (frames 3803, 4254, 4723, 5157, 6384), 310 batches; every recorded call of the Local and the processor goes through the port on the recorded pre image and the post image is compared.

| function | calls | checks | mismatches | real checks | supplied from the recording (so circular where it is compared) |
|---|---|---|---|---|---|
| vf10 0x1221660 | 5 | 5 | 0 | the four fields it writes (+0x3d0 1.0, +0x3d4 0, +0x3d8 low bits, +0x3cc 0), poisoned before the call | the base init (the image) |
| OnEnter 0x1221690 | 5 | 15 | 0 | aim = request +0xa4 (all five requests carry one), the step row copied from the install's AirFireData by index max(1, charges) - 1 (maxSpeed, thrust, slope, thrustTime, gravity, gravityTime, timeScaleUndo), the engine call order | the Jump part (JumpLocal OnEnter), the entity id, Charges ([[cache+0x1f0]+0x11c], from the post image) |
| OnExit 0x1221800 | 5 | 5 | 0 | the flags (bit 1 cleared; all five exits had it set) | the Jump part |
| CheckTransitions 0x1221990 | 310 | 1240 | 0 | TM +0x688 asked exactly when the take's vf25 said no (173 of 310 asked, the recorded nested calls), the tail untouched, three nested vf25 calls (four on the 5 exits) | the result of the Jump checks (the take's result), the firing-over answer (from the first nested vf25 result) |
| vf25 0x1221c70 | 935 | 1870 | 0 | the 178 false results have a derived time in state >= 0.3 (the recorded frame dts, each scaled by the batch's +0x18); the image untouched | firing over (from the result). **The take never has over with a time under 0.3, so the 0.3 boundary is not exercised here; the oracle covers it** |
| vf60 0x1221a60 | 310 | 1294 | 0 | thrust, thrustTime, gravityTime, vyRate, flags, +0x250, fin; 256 calls bit-exact on the two plateaus of the time scale (1 and 0.5), 54 on the ramps with the scale derived from the recorded vyRate (vyRate to 4 ulp, everything else exact) | the base gravity's result (vy, +0x24c, fin), the channel-4 test (from the flags), the actor scale (= +0x18, the hypothesis the thrustTime arithmetic confirms), the world scale on the ramps, the hero gravity (the request's +0x64) |
| batch A 0x1221dc0 | 310 | 625 | 0 | aim (unchanged: entity 0 on all entries), the fire timer (reset by the owner flag else + dt x +0x18: the recorded value is pre + dt x scale bit for bit when not reset), the step row, a recorded vf60 inside each batch | the owner flag (from the recorded timer being 0), Charges, the vf60 result |
| step row 0x1222630 | 315 | 315 | 0 | force inside OnEnter, else the charges compare: the rows of the install by index | Charges |
| listener 0x1222150 | 10 | 10 | 0 | the flags (bit 0, bit 1) | none |
| processor OnEnter 0x1221130 | 5 | 10 | 0 | +0x474 bits 0 and 6 cleared after a base that sets them, the call order | the base's part of the image |
| processor OnExit 0x12211e0 | 5 | 5 | 0 | the engine call order only (no field of the image is the port's) | |

Findings from the replay: (1) the shot's slow motion (see NOT DONE). (2) The Charges counter is 1 at the entry (the Firing entry comes after the Local's OnEnter in the same frame) and +1 at each re-entry, in the frame of the entry (the batch that frame already sees it): rows 1; 2 (3803, 3820); 1, 2, 3 (4254, 4271, 4289). (3) vf25 is false (TM +0x688 is asked) from 27 frames after the first Firing entry of a chain (21 for the single shot) while the Firing component lives 44 frames from its last entry, in all five episodes. (4) The first shot leaves 2 frames after the Firing entry (4 of 5 entries) and 3 after a re-entry (5 of 7 re-entries; 2 for two).
Mutants (the port edited, the replay rerun, by hand): thrustTime decremented by dt instead of the scaled step: 227 mismatches; vf25's firing-over negated: 210 + 635; **not caught** (the take does not reach them): the gravity timer test `>= 0` against `> 0` at exactly 0, the fire timer sum (the timer is 0 at every recorded batch: the Firing component is alive until the exit), an offset on the time in state (no recorded vf25 has over with t < 0.3). Those boundaries are the oracle's.

### B. The host (frame order and files)

The order in dev/airfire-1 (hook timestamps), entry frame E: the Jump / Fall CheckTransitions -> TM +0x688 -> TM +0x698 (request) -> the previous state's OnExits -> afl_vf10 -> afl_enter (state_enter, the step row inside) -> af_enter (processor) -> firing_enter -> hero_update -> **batch A** (afl_batch: afl_step, then vf60 inside the DriverUpdate) -> firing_batch. Frames after E: afl_check (vf25 first; with vf25 false TM +0x688 twice: the state's own and the Jump check's) -> hero_update -> afl_batch (step, vf60) -> firing_batch (at the fire frame: weapon_vf32, vf95 -> WeaponFiredEvent -> afl_event, vf42, shot_vf0, vf43). Exit: firing_exit (in the firing batch of frame X) -> next frame's afl_check takes the Jump check's fall -> afl_exit -> af_exit.
The host, same order: `Ported::step`: `HostWebShooter::weapon()` (the press) -> `AirDriver::check` -> CheckEnv::Tm688 -> `AirHooks::weaponFire(2)` -> `HostWebShooter::transitionAir` (TransitionWeapon flags 2, TransitionAirFire, the request in `airRequest()`) -> `AirDriver::enterAirFire` (begin(): the old driver's and processor's OnExits; AirFireLocalInit, OnEnter around the Jump driver's; AirFireProcOnEnter around HeroStateJump_OnEnter; then `AirFireWeapon::entered()`: the Firing entry) -> `airMotion()` -> `AirDriver::motion`: batch A (`AirFireLocalBatchStep`: aim, fire timer, step row, DriverUpdate = the Jump motion with AirFire's vf60 in the vf60 slot, `AirMotionAirFire` in port/state/air_motion.cpp) -> `HostWebShooter::shots` (the shot, `WebShooterHooks::weaponFired` -> `AirDriver::airFireEvent` = the listener). Later frames: `check` (AirFireLocalCheck over the Jump check, whose vf25 / vf26 / vf27 / vf29 are AirFire's), then the same motion. The exit is the Jump check's Fall / landing request: exitDriver (AirFireLocalOnExit), leaveFall (AirFireProcOnExit), then the new state.
Files: port/include/msm2/state_air_fire.h (narrow Envs AirFireVf60Env and AirFireEventEnv so the air motion and the host's weaponFired need not implement the whole Local env; `AirMotionAirFire`), port/state/air_fire.cpp, port/state/air_motion.cpp (Ctx.af / afc / afg; Vf60 slot); gta/plugin/src/msm2host: air.h / air.cpp (kJumpAirFire 0x31, AirTuning::airFire, `AirFireWeapon`, AirHooks::weaponFire / airFireRequest / airFireWeapon, AirDriver::enterAirFire / airFireEvent / airFire, AirFireCalls, CheckEnv::airFire / airFireOk / Tm688, the exits), fallproc.{h,cpp} (kStateAirFire), webshooter.{h,cpp} (`transitionAir`, `airWeapon`, the stand-ins), ported.{h,cpp} (the AirHooks, the frame's mover words, state "air_fire", the zip manager state), swing_anim_{graph,standin}.* and ported.h (`SwingAnim::airFireSteps`, LoadAirFireSteps from the install), tests/host/dodge_binding.cpp (the three new AirHooks).

**STAND-INs** (each also named in the header comment of webshooter.h / air.h and at the method):
1. The jump kind (type 0x31): the plain jump's images (driver, processor, drag config 0xf3c540) with the configs of AirFireConfig (HeroTraversalConfig +0x1608) and AirFireSpeed (+0x1b30) set to their class defaults, which the install does not author; the 0x70 and 0x28 bytes are those of dev/ground_jump's dump of the whole HeroTraversalConfig at +0x1608 / +0x1b30 (+8). The method was checked for the motion config only: the melee air kind's 0x70 bytes equal the dump's at +0x17d0 and the plain jump's at +0x7c8; the speed config (cfg2) was read from the dump by the same offset rule (0xf3c610 case 0x31) and not checked against a recorded kind. The drag profile name of AirFireConfig was not read: guess, the jump's profile.
2. No shot slow motion (above). vf60's first call after the event gives the vertical speed back (vy = vyRate with the world scale 1).
3. HeroWeaponStateFiring: it lives kAirFiringSeconds = 0.48 s from its last entry; the manager's firing-over test (0x115e000) is true without the component or kAirOverSeconds = 0.263 s after the state's entry; the shot leaves 2 frames after the entry, 3 after a re-entry by a later tap (kAirReFireFrames).
4. HeroWAMUser's counter (+0x11c): +1 per Firing entry, restarted 2 s window.
5. Weapon vf +0x418 (the aim direction): the ranged target / the camera's forward from the hero, as the ground (WeaponAim).
6. No lock-on picker, no camera focus, no combat component, no HeroAirFireDataOverrideArray; the entity of the request is null, as TM +0x698 writes it.
7. Which states ask TM +0x688 in the air: plain Jump, Fall, SwingJump, and the state itself.
Nothing of the working air states was switched: every new branch is guarded by the new flags (airFire_, airFireOk, airFire) which are false unless the weapon requested the state; the 23 existing host and replay tests I ran pass with the oracle, the replay and airfire_host (below).

### C. The offline host test (tests/host/airfire_host.cpp, target airfire_host)

`ulimit -c 0; build/tests/host/airfire_host data/gta/tuning/high_swings.tst data/anim/graph data/recordings/dev/airfire-1` (or `ctest -R airfire_host` in build/). Three runs through makePorted on a flat floor at 60 Hz, RB tapped twice as the take does; each fails on an exception, a missing or wrong state, a wrong shot count or timing. Output:
```
airfire_host jump: idle@0 jump@33 air_fire@54 fall@102 jump_land_idle@110 idle@225; first shot at entry+2, second shot 3 frames after its tap, 2 shots
  frame E+0: host 0.77500, take 0.77473
  frame E+1: host 0.77500, take 0.77311
  frame E+2: host 0.77500, take 0.77199
airfire_host fall: fall@0 air_fire@20 fall@68 jump_land_idle@143 idle@176; first shot at entry+2, second shot 3 frames after its tap, 2 shots
airfire_host low: fall@0 air_fire@13 jump_land_idle@53 idle@168; first shot at entry+2, second shot 3 frames after its tap, 2 shots
the take's first-shot offsets per entry: 2 2 2 2 3; later taps: 3 3 3 3 2 2 3
```
Compared with the take: the state sequence (jump -> air_fire -> fall -> land, and the landing during the state), the first shot at entry + 2 (the take: 4 of 5), the later tap's shot 3 frames after its Firing entry (a member of the take's set), the mean vertical speed of frames E..E+2 within 0.01 of the take's vf60 vyRate (host 0.775 each; the take 0.7747, 0.7731, 0.7720 at its dt of 16.7 ms: the thrust clamps the speed to the row's maxSpeed 1 whenever the entry speed is above 0.0167 m/s, so the first frames do not depend on the entry; 1 - 27 x dt gives the take's 0.5495 post-gravity speed as well). Not comparable: the state's length (host 48 frames, 29 of them after the second tap; the take 62 frames of its slowed time), the later speeds.
The fall runs have entry speeds (-8, -5 m/s) unlike the take's second entry (-3.9): not compared.
Regression: air_host, airdive_host, ground_host, dodge_binding, kick_host, dodge_host, groundexit_host, melee_land_host, enemy_host, perch_takeoff_host, crawl_perch_host, finisher_press_host, webropes_host, webdraw_host, sprint_mount_host, scaledledge_host, pivot_host, launch_host, perch_host, beam_host, run_host, aim_host, state_air_fire_oracle (ctest: 100,000 cases; 1,000,000 cases rerun after the Env split: 36,999,479 checks, 0 mismatches, 22 s), state_air_fire_replay, and the new airfire_host: 26 of 26 pass in the worktree (ctest -R, 173 s).

### Guesses
The actor time scale in vf60 equals the Local's +0x18 (confirmed by the thrustTime arithmetic on all 310 calls); the world scale classification on the ramps; the drag profile of AirFireConfig; kAirOverSeconds is the chain value; the Firing lifetime is time, not a clip (the host's fire clip is the graph's); whether the hero graph of the host plays an AirFire clip for the tags set (0x6db5aa73 = 0x434dc07 and the stance 0x17ea5606) is not verified (no game).

### Lead review of round eight, and the air shot live (2026-10-11)
Rebased on main. Reran state_air_fire_replay on dev/airfire-1 (every row 0 mismatches), airfire_host (rc 0, three
runs), state_air_fire_oracle (1M cases, 36,999,479 checks, 0 mismatches). No mutants of my own this round: the port's
logic is unchanged (the Env was split), and the host's new code is checked by the offline test and the live run.
Live in GTA (session airshot-20261011-*, `combat_check.py --peds 1 --presses 2 --gap 0.3 --button RB --dist 6 --jump
0.3`, new option --jump): `idle:29 jump:24 air_fire:58 fall:7 jump_land_idle:116 idle:115`, the clip
dual_aim_full, no fatal. Sheet and a zoom looked at: he jumps, tucks his knees with one leg out and both arms
forward, hangs for the state's length, then falls and lands. Not MSM2 here (the round's list stands): no slow
motion (MSM2 ramps the world's time scale to 0.5 during the shot), the firing lifetime and firing-over times are the
take's measured constants, the jump kind's configs are class defaults. Not checked live: that the two shots hit (the
ped was under him and out of the frame; two hits do not web a ped).

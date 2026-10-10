# claude-webshooter log

Owner: claude-webshooter (Claude), worktree data/worktrees/claude-webshooter (branch claude-webshooter), scratch
data/scratch/claude-webshooter. Task: port, bit-exactly, the hero side of MSM2's RB web shooter, each piece proven by an exe oracle.
Recon: docs/re/web-shooter.md. Offline only (no game, no harness).

## Handoff

Ported (oracle = the original from Spider-Man2.exe next to the port, callees stubbed and logged, 0 mismatches each; branch claude-webshooter, commits
6d37199e3..0f9dbabaf):

| function | RVA | oracle | cases | checks | mutants |
|---|---|---|---|---|---|
| TransitionWeapon (TM +0x688) | 0x112d0b0 | state_weapon_fire_tm_oracle | 1,000,000 | 3,000,000 | 14/14 (with the next two) |
| TransitionStationaryFire (TM +0x690) | 0x112d2d0 | same | 1,000,000 | 2,000,000 | |
| TransitionAirFire (TM +0x698) | 0x112d360 | same | 1,000,000 | 2,000,000 | |
| HeroStateAirFire OnEnter / OnExit | 0x1221130 / 0x12211e0 | state_air_fire_oracle (14 functions per case) | 1,000,000 | 37,000,000 | 23/23 (all functions below too) |
| AirFireLocal vf10 / OnEnter / OnExit / vf12 / vf25 / vf26 / vf27 / vf29 | 0x1221660 / 0x1221690 / 0x1221800 / 0x1221990 / 0x1221c70 / 0x1221d10 / 0x1221cc0 / 0x1221d50 | same | 1,000,000 | | |
| AirFireLocal vf60, step row, batch A, listener | 0x1221a60, 0x1222630, 0x1221dc0, 0x1222150 | same | 1,000,000 | | |
| AirFire step rows from the install | HeroGadgetConfig.AirFireData | state_air_fire_config (prints the 11 rows) | | | |
| HeroStateStationaryFire OnEnter / OnExit / vf15 / clip test / batch | 0x13710e0 / 0x13715a0 / 0x1371660 / 0x1371980 / 0x13717b0 | state_stationary_fire_oracle (9 functions per case) | 1,000,000 | 56,000,000 | 22 + 18 caught (S1..S23 without S2, E1..E18) |
| StationaryFireLocal vf10 / OnEnter / OnExit / vf12 | 0x1371ed0 / 0x1371fb0 / 0x1371f30 / 0x13720e0 | same | 1,000,000 | | |

Not ported: StationaryFireLocal batches 0x1372400 (707 bytes: the aim vector message to the graph) and 0x13726d0 (463 bytes); the weapon manager's fire path,
WeaponWebShooter's charges and the shot (ShotWebShooter, ShotMotionWebShooter and the stacks below them): recon only (docs/re/web-shooter.md). The
Jump-family callees of AirFire (0x12e82d0, 0x12e8050, 0x12e8950, 0x12e9dc0, 0x12ea620, 0x12eea60, 0x12db620, 0x12dc930) are the already ported Jump code;
the oracle stubs them, so AirFire is proven for its own overrides only.

Rerun (worktree, `ulimit -c 0` first): `cmake --build build --target state_weapon_fire_tm_oracle state_air_fire_oracle state_stationary_fire_oracle
state_air_fire_config -- -j 8`, then `build/tests/state/state_weapon_fire_tm_oracle data/recordings tests/testset.txt 3000000`,
`build/tests/state/state_air_fire_oracle data/recordings tests/testset.txt 1000000`,
`build/tests/state/state_stationary_fire_oracle data/recordings tests/testset.txt 1000000` (the recordings arguments are unused: exe oracles) and
`build/tests/state/state_air_fire_config`.

Next steps: the Local batches of StationaryFire; then the weapon manager's fire path (what calls WeaponWebShooter vf32 / vf95 / vf42 / vf43 at the shot:
start from HeroWeaponStateFiring's batch 0x146eff0 -> 0x1470ff0 / 0x14702a0 / 0x1470990 and the manager's vf +0x120 0x1896740), then the shot.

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

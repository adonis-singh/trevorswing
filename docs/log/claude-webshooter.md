# claude-webshooter log

Owner: claude-webshooter (Claude), worktree data/worktrees/claude-webshooter (branch claude-webshooter), scratch
data/scratch/claude-webshooter. Task: port, bit-exactly, the hero side of MSM2's RB web shooter, each piece proven by an exe oracle.
Recon: docs/re/web-shooter.md. Offline only (no game, no harness).

## Handoff

Ported (oracle = the original from Spider-Man2.exe next to the port, callees stubbed and logged, 0 mismatches each):

| function | RVA | oracle | cases | checks | mutants |
|---|---|---|---|---|---|
| TransitionWeapon (TM +0x688) | 0x112d0b0 | state_weapon_fire_tm_oracle | 1,000,000 (of 3,000,000 total) | 3,000,000 | 14/14 (with the two below) |
| TransitionStationaryFire (TM +0x690) | 0x112d2d0 | same | 1,000,000 | 2,000,000 | |
| TransitionAirFire (TM +0x698) | 0x112d360 | same | 1,000,000 | 2,000,000 | |
| HeroStateAirFire OnEnter / OnExit | 0x1221130 / 0x12211e0 | state_air_fire_oracle | 1,000,000 each | 37,000,201 checks over all 14 functions | 23/23 (with the rest) |
| AirFireLocal vf10 / OnEnter / OnExit / vf12 / vf25 / vf26 / vf27 / vf29 | 0x1221660 / 0x1221690 / 0x1221800 / 0x1221990 / 0x1221c70 / 0x1221d10 / 0x1221cc0 / 0x1221d50 | same | 1,000,000 each | | |
| AirFireLocal vf60, step row 0x1222630, batch A, listener | 0x1221a60, 0x1222630, 0x1221dc0, 0x1222150 | same | 1,000,000 each | | |
| AirFire step rows from the install | HeroGadgetConfig.AirFireData | state_air_fire_config (prints the rows; no recording to compare with) | | | |

Not ported / not proven: HeroStateStationaryFire (processor 0x13710e0 OnEnter, 0x13715a0 OnExit, vf15 0x1371660, batch 0x13717b0; Local
0x1371ed0 vf10, 0x1371fb0 OnEnter, 0x1371f30 OnExit, 0x13720e0 CheckTransitions, batches 0x1372400 / 0x13726d0: all read, none ported), the weapon
manager's fire path and WeaponWebShooter charges, the shot (ShotWebShooter, ShotMotionWebShooter): recon only (docs/re/web-shooter.md). The
AirFire processor's inherited Jump code and the Local's JumpLocal callees (0x12e82d0, 0x12e8050, 0x12e8950, 0x12e9dc0, 0x12ea620, 0x12eea60) are the
already ported Jump family; the oracle stubs them, so AirFire is proven only for its own overrides.

Rerun (from the worktree, `ulimit -c 0` first): `cmake --build build --target state_weapon_fire_tm_oracle state_air_fire_oracle -- -j 8`, then
`build/tests/state/state_weapon_fire_tm_oracle data/recordings tests/testset.txt 3000000` and
`build/tests/state/state_air_fire_oracle data/recordings tests/testset.txt 1000000` (the recordings argument is unused: they are exe oracles);
`build/tests/state/state_air_fire_config` prints the install's AirFire rows.

Next steps: HeroStateStationaryFire (Local first: OnEnter 0x1371fb0 and OnExit 0x1371f30 are short; CheckTransitions 0x13720e0 has ~25 calls), then the
weapon manager's fire path (who calls WeaponWebShooter vf32 / vf95 / vf42 / vf43 at the shot: start from HeroWeaponStateFiring's batch 0x146eff0 ->
0x1470ff0 / 0x14702a0 / 0x1470990 and the manager vf +0x120 0x1896740), then the shot.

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

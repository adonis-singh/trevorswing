# claude-webshooter log

Owner: claude-webshooter (Claude), worktree data/worktrees/claude-webshooter (branch claude-webshooter), scratch
data/scratch/claude-webshooter. Task: port, bit-exactly, the hero side of MSM2's RB web shooter, each piece proven by an exe oracle.
Recon: docs/re/web-shooter.md. Offline only (no game, no harness).

## Handoff

Ported (oracle = the original from Spider-Man2.exe next to the port, callees stubbed and logged):

| function | RVA | oracle | cases | checks | mismatches | mutants |
|---|---|---|---|---|---|---|
| TransitionWeapon (TM +0x688) | 0x112d0b0 | state_weapon_fire_tm_oracle | 1,000,000 | 3,000,000 | 0 | 14/14 (with the two below) |
| TransitionStationaryFire (TM +0x690) | 0x112d2d0 | same | 1,000,000 | 2,000,000 | 0 | |
| TransitionAirFire (TM +0x698) | 0x112d360 | same | 1,000,000 | 2,000,000 | 0 | |

Half done: none. Next steps: HeroStateAirFire processor OnEnter 0x1221130 / OnExit 0x12211e0, AirFireLocal overrides (vf10, vf25, vf26,
vf27, vf29, vf60, batch A, OnEnter, OnExit, CheckTransitions), then HeroStateStationaryFire (processor and Local), then the weapon
manager's fire path and the shot (recon only so far).

Rerun: `cmake --build build --target state_weapon_fire_tm_oracle -- -j 8 && ulimit -c 0 && build/tests/state/state_weapon_fire_tm_oracle
data/recordings tests/testset.txt 3000000` (3,000,000 = 1,000,000 of each function).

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

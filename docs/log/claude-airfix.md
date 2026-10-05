# claude-airfix

Workstream: HeroStateDodgeToWall (the swing kick into a wall) and the side-by-side defects claude-sbs listed on the
perched configs (docs/log/claude-sbs.md): swing_jump_chain_perch's late takeoff (2), peter_jump_zips_perch's row 312
velocity step (1), peter_charge_jump_perch's stick yaw from row 134 (3). Offline only. Scratch data/scratch/claude-airfix
(asm/ disassembly, d2w_calls.py / ltime.py / order.py read dev/air_dodge's DodgeToWall frames, t2/ t3/ t4/ the defect
runs).

## 2026-10-05 1. HeroStateDodgeToWall ported and hosted

RE notes docs/re/abilities/dodge-to-wall.md. Ported (msm2/state_dodge_to_wall.h, port/state/dodge_to_wall_state.cpp):
processor OnEnter 0x12cf4b0 (local frame 0x12cfd10, rate 0x12d0080), OnExit 0x12cfa80, motion 0x12d0700, entity follow
0x12d02a0; driver OnEnter 0x12d0ce0, batch 0x12d1290, CheckTransitions 0x12d0ed0, OnExit 0x12d0e20; the combat location
0xfb9650 (TransitionDodgeToWall's Stance(), so far a throw). HeroMoverManager vf27 0x350b910 with vf23 0x350b700
(`msm2::mover::AverageDirection`, the OnEnter's speed toward the wall). HeroDodgeConfig's DodgeOnWallData.MaxTimeOnWall
(+0x1140, default 0.33 from HeroDodgeOnWallData vf10 0x1f1efa0) loaded by LoadDodgeConfig; SwingAnim::heroDodgeConfig.

0x28c7f70 (RequestWarp): the motion calls it while the clip runs, also past t1, where 0x28cbf10 leaves the remaining
root motion unwritten and the engine reads stack. dev/air_dodge has 12 such frames (5201-5204, 5364-5371); the warp
returned false on all (HeroState_Move r9 0). The port now returns false there (outside the window only the return value
depends on it) instead of throwing; inside the window (a wrap) it still throws. warp_oracle compares everything else
in that case.

Frame order (dev/air_dodge hooks by qpc): the old state's check requests it, both OnEnters (driver first) run before
HeroLocal's update; then each frame the driver batch (its TimeInPhase) and the processor's motion. The host
(HostDodgeToWall, gta/plugin/src/msm2host/dodgewall.{h,cpp}; Ported Move::DodgeToWall, macro 0x20000, ZipState
DodgeToWall 0xb244c70) runs: CheckTransitions, then the graph advance, the driver batch, the motion, the follow. Exits
hosted: TM +0x2b0 ledge grab, +0x5c8 wall run, +0x170 windup, +0xb0 fall (via the ground fall request, as the kick's);
TM +0x158 throws where it would request HeroStateJumpDodge (jump press, DodgeJumpFromWall enabled); combat / gadget /
roll exits decline as the kick's and WallGrasp's do. Not on the host, named in dodgewall.h: the HeroDodgeManager (unbound
binding), the web line visual, CVC scale, body size override, camera manager 0x9d89b0/0x9d87f0, [cache+0x110],
[cache+0x1e8], [cache+0x138] +0xa1e4, render z bias, HeroTargetTrackerGame.

Checks: state_dodge_to_wall_state_oracle 200,000 cases, 8,000,001 checks, 0 mismatches (combat location included at
3,000 cases first); history_oracle 1,000,000 cases per query (vf27 direction new), 0 mismatches; warp_oracle 1,000,000
cases, 0 mismatches (176,642 unwritten-stack cases); kick_host:
```
kick_wall: fall@0 melee_air@2 swing_kick@8 dodge_to_wall@11 fall@37 jump_land_idle@81 idle@98; kick ground contact none,
lowest feet 29.766 m; dodge held 0.300 m off the wall @14..@36, fall off it at 3.000 m/s
```
TM +0xd8 / block +0x14b60 (the dodge button's probe) is not needed: no hosted state calls TM +0xd8 (its callers are
the dodge roll paths the host declines).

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
Merged 2e3a87aa1.

## 2026-10-05 2. swing_jump_chain_perch takeoff a row late: the input clock's dt

Not the frame order: the recording runs bc_update 0x10573b0, the input update 0x113d250, BeamIdle's check 0x120a530,
TransitionGroundJump 0x110f620 and the press query 0x1056720 (window 0.2) in the host's order. The jump's press delay
is 0.05 s: A goes down at row 117 (input time 72.191728), still pending at 118 (+0.024874), recorded as a press at 119
(+0.054684). MSM2's input clock 0xc10e6f8 steps by its raw frame time f64 0xc10e700, not the game dt 0xc10e6e8 (new
= previous + raw frame time bit for bit over all 4,429 recorded steps); the host stepped it by the game dt (0.0241966 +
0.0252682 = 0.049464 < 0.05 at 119), so the press came at 120. The raw frame time is recorded on every frame
(hero_update pre g_dt_raw). Fix: sbs pads carry it as a 9th column (input dt; 8 columns refused), padScriptInputDt,
Traversal::ground / step take inputDt, and Ported's input clock, button cache and axis histories, input update, mount,
aim manager, sprint mount, beam, wings and the air frame clock read it (every host place labelled 0xc10e700).

## 2026-10-05 3. peter_jump_zips_perch row 312: a Manhattan wall

Not a port defect. MSM2's MoverStandard reports a body contact from recording frame 9285 to 9291 (rows 312-318):
+0x1a8 1, normal (0,0,1) (+0x16c, +0x3f4, +0x45d), the step's z clipped to the plane z -75.255; the Fall's requested
velocity (processor +0x40c, swing_platvel) continues the host's (row 312 host -12.198,-10.355, Peter requested
-12.231,-10.315, stepped -13.202,-8.805). JumpLocal Motion's contact correction (+0x1a4 / +0x1bc, ported) folds the
clipped step into +0x1b0 afterwards. No GTA spot has a wall there. The config's split is now row 312 with that evidence.

## 2026-10-05 4. peter_charge_jump_perch stick yaw from 134: the follow camera's Follower start

Stick minus camera was equal on every row (-13.66; TM +0x760 equal on all 469 frames): the camera differed. MSM2's
perched openings activated the follow camera at level load, 21.5-31.3 s before row 0 (mod_follower +0x4f8 = +0x4fc =
45.8573 at clock 67.3836, charge_jump); the host activated it at row 0, so the Follower 0x9aa660's 4 s post-input delay
held the camera still through the jump while MSM2's turned from takeoff row 125 (mover yaw -0.63 deg by 140). The
activation frame's 0x9aa660 also ran under the reset's block time and cleared the turn accelerations (+0x104 /
+0x110). Recorded (camera.spec), so the perched start takes it: Seed::perchCameraIdle (sbs_host.msm2_perch_camera_idle,
tse_game --enter-perch ROW IDLE, plugin swing_enter_perch ROW IDLE). Charge_jump rows 125-152: yaw_acc / vel_yaw equal,
stick yaw within 0.06 deg over 125-151 (was 2.27). Left: the 0.06-0.10 deg row-0 drift in the camera target
(claude-perchcam), and from 152 the airborne camera switch (host 152, MSM2 174: city geometry). dev/peter_fall_answer_1004
has no camera.spec hooks: peter_fall_landing_perch refuses to play until re-recorded with camera.spec.

## Offline counts (tse_game --enter-perch + answer_diff --tuning-source; base = head 9bd172bcf, after = this branch)

| config | numerical base -> after | notes |
|---|---|---|
| swing_jump_chain_perch | 18459 -> 18242 | takeoff 120 -> 119 (Peter 119); velocity first 124 -> 157, state 161 -> 158 (perch vs JumpLand on a roof: geometry) |
| peter_charge_jump_perch | 8333 -> 8276 | velocity / position first 158 / 184 -> 245; class 153 (Peter fall_land) |
| peter_jump_zips_perch | 8893 -> 8883 | velocity 312 (the wall, split) |
| peter_slingshot_perch | 8780 -> 8937 | stick yaw first 122 -> 139; more after 132, where the host's airborne camera starts over GTA's ground |
| peter_fall_landing_perch | 30663 -> refused | no camera.spec in its recording |
| high_swings_perch | 14115 -> 14072 | takeoff 65 both |

Tests (worktree build, rebased on main): kick_host, padscript_host, perch_takeoff_host, beam_host, perch_host, aim_host,
ground_host, groundexit_host, dodge_binding, melee_land_host, abilities_tminput_host, air_host, airdive_host,
airtrick_host, swingkick_host, launch_host, wallcrawl_host, wallrun_host, freerun_host, sprint_mount_host, camera_host,
state_dodge_to_wall_state_oracle, warp_oracle, history_oracle: 26/26 pass. mingw TrevorSwing / TrevorSwingCore build.

# Landings: the landing choice, JumpLand, JumpLandIdle, RollLand

Status: landing choice ported (zip-port, 10-02, `port/state/landing.cpp`, state_landing_oracle 0 mismatches); the
three states located. Phase 2 row 10 (ground locomotion), split with abilities (Idle / Run). Hooks:
`harness/hook/specs/testset/land_states.spec`.

## The landing choice

HeroStateFallLocal and HeroStateJumpLocal pick the landing state in their check-transitions slot when the hero
lands. The host runs it (`air.cpp` `AirDriver::land`, the env `LandingCalls`) and keeps the chosen state's data
in `AirDriver::landing()`.

HeroStateFallLocal 0x12d3d70 (`FallLanding`):

1. Fall distance = driver +0x300 (start y) minus the hero's y (transform +0x34; -1048576 with no transform).
2. Stick direction and magnitude (0x144e060); "ahead" = the stick points along the actor's forward (row 2).
3. Tracker jump state 0xf2fcd0 three times: swingMode = first is 4 or second is 5; mode = third.
4. Processor (HeroStateFall, 0x119f3f0): vf27 = +0x4d0, vf49 = +0x4d3, vf50 = +0x450 not in {+0x4b4, +0x4ac,
   0x2eb2f752}, vf51 = +0x450 == 0xaeed5231.
5. +0x3b8 = (+0x3ac == 0x1fc77309); vf51 sets +0x3ac = 0x1fc77309.
6. Hard landing +0x3b7: +0x3ac == 0x1fc77309; else without a dive (+0x3a8) or vf27: (mode 2 or swingMode) and
   vf27 and time in state > 3.5; else not (config +0x1ce0 > dive time +0x3a0).
7. moving = stick magnitude >= 0.04 (0x99c181c) and not TM +0x7c0 bit 4; pastFall = [cache+0x1c0] set and the fall
   above the run-landing height 0x144c000.
8. RollLand when the processor's anim +0x4b4 is 0xa261b622; JumpLand when moving, ahead, soft, +0x3ac clear and not
   pastFall; else JumpLandIdle. The transition data come from ctors 0x12c4920 (RollLand, 0x84), 0x12e5f60 (JumpLand
   on the Run data, 0x5c), 0x1365e90 (JumpLandIdle on the Idle data, 0x54); fields in `msm2/state_landing.h`.
9. JumpLandIdle with +0x3bb turns the hero to the planar velocity +0x144 (BasisFromDirectionPos, 0x2cf66b0);
   accepted with +0x3b8 posts event 0x168483f6.
10. Accepted: the landed step 0x12d4b40 (`FallLanded`): the dive impact query 0x3409f30 (mode 2 or 4 after a dive),
    the tracker's prediction reset, the camera land 0x1062590, event 0xb47a06a through driver vf37 and the fall
    distance stat 0x2d38870, once (+0x377).

HeroStateJumpLocal 0x12ea100 (`JumpLanding`): TM +0x6d0 (perch) first; then JumpLand when moving, ahead, not
timed (+0x278 > 0 or NaN) and not pastFall, else JumpLandIdle. The clip's HeroParkourTransitionEvent (0x3256dd0
key 0x91a6e23c) gives the anim: its +0x144 for JumpLand, +0x154 for JumpLandIdle.

## The states

| State | processor (ClassInfo, vtable, size) | driver Local (ClassInfo, vtable, size) | base |
|---|---|---|---|
| JumpLand | 0xb246af0, 0x544a000, 0x1a0 | 0xb246c10, 0x544a738, 0x378 | Run |
| JumpLandIdle | 0xb250bc0, 0x544a350, 0x188 | 0xb250cc0, 0x544a588, 0x1c8 | Idle |
| RollLand | 0xb248310, 0x54583d0, 0x100 | 0xb248410, 0x5458490, 0x190 | state base |

JumpLand is Run with overrides: processor enter 0x12e5cf0 (type +0x18c, fall +0x190, anim +0x188, graph variable
0x7e41973b = 0x3b482ae0 when the fall or the speed is above the run-landing limits 0x144c000, else 0xbe49abbe),
reset 0x12e5cb0, exit 0x12e5e80, anim vf21 0x12e5ef0, vf25 0x12e5ec0; driver reset vf10 0x12e6010, enter 0x12e6080
(type +0x358, vertical speed +0x360, sprint +0x375, clip ranges +0x364 / +0x36c read at the first check, 1e30 until
then), transitions vf12 0x12e61d0 (TM chain, then Run +0x70 or Idle +0x6e8 at the clip's end), input vf40 0x12e68f0
(Run's vf40 0x13055c0, then 0x1307f40 on the clip's 0x372bbe14 range: abilities' RunPhaseEvents), jump vf45
0x12e6910, vf51 0x12e6a70 (+0x34f |= 4), vf52 0x12e69f0 (TM Idle), event handler 0x12e6e70.

JumpLandIdle is Idle with overrides: processor enter 0x1365b40 (soft landing as JumpLand's, graph rate 0.001 until
the first vf28), reset 0x1365b20, exit 0x1365cc0, move vf20 0x1365d00 -> 0x1365f20 (with +0x184 the graph root
motion +0x538 through the actor matrix into MoverStandard_Move, none while the stick 0xf0c660 is below 0.4; else
the mover stops 0x3514aa0), anim vf25 0x1365d10, vf28 0x1365dd0 (graph rate back to 1, then Idle's on the message);
driver enter 0x1366250, transitions vf12 0x1366330 (the clip's run 0x4e54fa8f / jump 0x1f2f2bea ranges gate Run and
GroundJump; hard landings hold the [cache+0x60] lock for 0.1 s and may go to TM +0x398), exit 0x13667d0, vf23
0x1366840.

All of these are ported (port/state/jump_land.cpp, jump_land_idle.cpp) and checked against the exe by
state_jump_land_oracle and state_jump_land_idle_oracle (random objects and callee answers, 0 mismatches), except
vf40, which is Run's.

RollLand is HeroStateAnimMotion with overrides: processor reset 0x12fc160 (flag 0x400, land effect 0xaf820ebb,
graph restart, 0x16753237 = 1.0), exit 0x12fc340 (Strafe / StrafeStand next: anim 0x79a7f509 at the graph's time,
event 0x9cb6188b); driver reset 0x12fc530, enter 0x12fc560 (camera mode 1, subscriptions 0x12fc9e0 / 0x12fca00),
vf19 0x12fc6c0 (+0x189: the clip has the 0x2d62526c range), vf20..vf23 0x12fc710..0x12fc810 (the 0x2d62526c event's
jump type 0x33, WebYank, Idle). The AnimMotion base: processor enter 0x12c4760 (data graph variables, the anim or
rate 1, mover flags), driver enter 0x12c4bc0, transitions vf12 0x12c4ee0 (Death, Swim, vf21, JumpLand with the
speed along the mover's up, Fall, vf22, Run mode 1/2/6, vf23 Idle or StrafeStand from the 0x372bbe14 range), vf19
0x12c53a0 (end 0x3bff28c9, run 0x4e54fa8f and idle 0x372bbe14 ranges with their transition events). Ported in
port/state/anim_motion.cpp, checked by state_anim_motion_oracle (0 mismatches).

## Animation transition window

JumpLandIdleLocal +0x180 is a 0x30-byte `TransitionWindow`, not just its seven starts and end time. The last
0x10 bytes hold the lock/unlock interval, combo time and allowed-transition mask. `TransitionWindowInit`
0x1456b20 preserves the lock interval; `TransitionWindowFill` 0x1456490 (called by reset 0x14563e0) reads the
clip's AllowHeroTransitionEvent entries in order, plus Early/Lock/Unlock/Combo event ranges. It returns false
without a clip or without an early end and hero-transition events. With no events, the previous mask stays.

`TransitionWindowFlags` 0x14568e0 applies the kind times and lock interval. `AnimTransition` 0x11a0420 then
tries the allowed TM exits in their exe order, including the combat query, action-held gates, jump flags,
Run/Idle tail and stamp. Interfaces and layouts are in `msm2/transition_window.h`; the clip's decoded event
list and TM environment are provided by the caller. The fill and flags handle ModeB's kind-6 timing.

Shared build fae7e649: `state_transition_window_oracle`, 300,000 cases, 1,800,000 checks, 0 mismatches;
`state_jump_land_idle_oracle`, 300,000 cases, 12,000,000 checks, 0 mismatches. Recorded JumpLandIdle checks
on dev/post0005-ground, dev/post0005-peterground and dev/post0005-dodge: 6,500 checks, 0 mismatches (the
dodge take has no such calls). `ld_winreset` now dumps all 0x30 bytes. Older 0x20-byte captures leave the
last fields unknown and retain the +0x1a0 replay failures; this does not verify the old full test set.

## Next

The replays state_jump_land / state_jump_land_idle run on recordings with the 22:30 land_states.spec; RollLand's
(rl_dcheck) once a set has RollLand landings. Hosting: JumpLandIdle, Idle and RollLand in
`gta/plugin/src/msm2host/ground.{h,cpp}` (HostGround); JumpLand once Run is hosted (HostRun).

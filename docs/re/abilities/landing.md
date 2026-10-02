# Landings: the landing choice, JumpLand, JumpLandIdle, RollLand

Status: landing choice ported (zip-port, 10-02, `port/state/landing.cpp`, state_landing_oracle 0 mismatches); the
three states located. Phase 2 row 10 (ground locomotion), split with abilities (Idle / Run). Hooks:
`harness/hook/specs/testset/land_states.spec`.

## The landing choice

HeroStateFallLocal and HeroStateJumpLocal pick the landing state in their check-transitions slot when the hero
lands; today the host skips it (`air.cpp` `Landing()` returns Result::Land and GTA takes the ground).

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
exit 0x12e5e80, anim vf21 0x12e5ef0; driver enter 0x12e6080 (type +0x358, vertical speed +0x360, sprint +0x375,
clip ranges +0x364 / +0x36c read at the first check, 1e30 until then), transitions vf12
0x12e61d0 (TM chain, then Run +0x70 or Idle +0x6e8 at the clip's end), input vf40 0x12e68f0 (Run's plus the clip's
0x372bbe14 range), jump vf45 0x12e6910.

JumpLandIdle is Idle with overrides: processor enter 0x1365b40, exit 0x1365cc0, move vf20 0x1365f20 (graph root
motion through MoverStandard_Move when +0x184), anim 0x1365d10, update 0x1365dd0 (head yaw / pitch); driver enter
0x1366250, transitions vf12 0x1366330, exit 0x13667d0, vf23 0x1366840.

RollLand: processor enter 0x12c4760, exit 0x12fc340, reset 0x12fc160; driver enter 0x12fc560, transitions vf12
0x12c4ee0 (requests JumpLand at the roll's end), exit 0x12fc6b0, vf19..vf23 0x12fc6c0..0x12fc810.

## Next

Port the three states' overrides with exe oracles (JumpLand after abilities' Run frame, JumpLandIdle after Idle),
difftests on the test set once land_states.spec is recorded, then host FallLanding / JumpLanding in place of
Result::Land.

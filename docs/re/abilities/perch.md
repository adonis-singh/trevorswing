# Perch: PerchEnter, BeamIdle, BeamIdleChargeJump, BeamMove

Static RE of Spider-Man2.exe v1.131.0.0 plus the dev recordings `dev/abilities-perch1` (swing_hang.pad, Miles,
midtown) and `dev/abilities-perch3` (low_swings.pad, Miles, midtown), spec `harness/hook/specs/testset/perch.spec`.
Every Peter test-set opening starts perched and takes off with the BeamIdle jump.

## States (from the recordings' hero_states)

| State | Processor (class, size) | Local (class, size) | Local CheckTransitions |
|---|---|---|---|
| PerchEnter | 0xb24d180, 0x1e0 | 0xb24d280, 0x1e0 | vf12 0x134e2e0 (vf11 0x134e190, OnExit 0x134e570, batch A 0x134eaa0, batch B 0x12193c0) |
| BeamIdle | 0xb237840, 0x1b0 | 0xb237b40, 0x1d8 | vf12 0x120a530 (vf11 0x120a330, vf13 0x120afd0, batch A 0x1204d00, batch B 0x120b370) |
| BeamIdleChargeJump | 0xb237940, 0x1b8 | 0xb237a40, 0x1d8 | vf12 0x120a0d0; vf11 / vf13 are BeamIdle's |
| BeamMove | 0xb237d90, 0x1b8 | 0xb237e90, 0x2b0 | vf12 0x120d250 (OnEnter 0x120cf90, OnExit 0x120d920, batch A 0x12101d0, batch B 0x1204d70) |

BeamEnter (0x1d0 / Local 0x148) and FlyToPerch (0x110 / Local 0x150) exist but are in no recording.
BeamIdle processor: OnEnter 0x1208350, OnExit 0x12088c0, update 0x1209580, vfa0 0x12089a0, vfb8 0x1208ab0.
BeamMove processor: OnEnter 0x120b7f0, OnExit 0x120b820, vf78 0x120b8c0, vfb8 0x120bb00.

Requesters of PerchEnter: HTM vf213-215 (0x112d740 / 0x112d910), vf217 0x112e020, vf218 0x112e110 (+0x6d0) and
0x1125130. vf218 takes the entry from 0x11486e0([tm+0x658]+0x258), which must be type 3 (kind at entry +0xb8,
LedgeRef at +0x58); kinds 1 and 3 need button 0x10e38fe within 0.2 s; it requests BeamMove (kind 2, stick > 0.04),
BeamIdle (kind 2, stick <= 0.04) or PerchEnter.

## Perch mode

BeamIdle vfa0 0x12089a0 copies byte +0x87 of the perched entity's component 0xb1f8b70 into processor +0x1a4 (the
mode). Modes 1 and 4 set processor +0x1a8 bit 3 (charge: clip 0xee09575, jump type 0x1c, flags 0x104); other modes
clear it (clip 0xf0d04aa7, jump type 3, flags 0x106). Bit 8 of the same component's +0x78 forbids side exits.
Modes 1, 4 and 9 are "along" modes (mask 0x212): the beam continues only through NextBeam. Both dev sessions
perch on mode 4 with flags 0x69.

## BeamIdleLocal CheckTransitions 0x120a530 (ported, `port/state/beam.cpp`)

Order: Local vf+0x98 0x1203a40 (copy of the actor's 0x40-byte block to +0x14c, TM stick direction 0x1136c70 to
+0x18c and magnitude 0x1136cb0 to +0x198), RefreshSides 0x1203c30, then the HTM transitions (+0x688, +0x1c0,
+0x1f8, +0x4c0, +0x170, +0x260, +0x278, +0x3e0), NextBeam 0x1203f70 (0.6 m), JumpDir 0x1203da0, the jump
TransitionGroundJump +0x2a8 (scale from the LedgePath component 0xae9d900 via 0xba4780 into SwingJumpData +0x28),
then +0xe0, +0x728, 0x113b9a0, +0x650, perch target + button 0x10e38fe + +0x528, 0x1219210, the drop, the moves
0x1204860 (next beam, other side, plain), the side walk-off 0x1204a40 (BeamWalkConfig +0x170 seconds of side
input), 0x12045f0, and the side exits (0x1204be0 within BeamWalkConfig +0x164 deg of the beam's side, else +0x340
with the perched entity, +0x318). The 0xb1f8b70 lookup on that path runs before the stick test.

JumpDir 0x1203da0: the beam tangent flattened (max-abs normalize with m = max(max(|0|, |z|), |x|)), turned toward
the stick, slerped (0x3129880) toward the stick by Sat(acos|d| / 10 deg - 1) and normalized (0x38a3d0); true while
that weight is below 0.99.

NextBeam 0x1203f70: 0xf98810 walks the pool of component 0xb1f8a50 (global 0xc0bd340), link entities whose +0x4c
and +0x54 handles both carry 0xb1f8b70, for a beam connected within 0.6 m; the candidate's direction must agree with
the stick (0.3 / 0.2 tests). Los Santos has no such links, so in the host NextBeam is false and a mode-4 perch takes
the along-end path: no jump direction, no move, only the side exits.

## Tests

`state_beam_idle` (tests/state/beam_idle_test.cpp) replays every recorded callee of each CheckTransitions call
(arguments, results, the whole Local after) and checks JumpDir against the recorded output. dev/abilities-perch1 +
perch3: 2,195 checks, 0 mismatches (37 checks, 37 TransitionGroundJump calls; no jump direction or move yet).

## Not ported

RefreshSides 0x1203c30 (ledge walks 0xfa9740 / 0xfa9610 -> 0xfa91e0), NextBeam, vf218, PerchEnter, the BeamIdle
processor (OnEnter, update, vfb8), BeamMove, BeamIdleChargeJump vf12.

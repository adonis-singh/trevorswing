# Pole swing

Status: unused in MSM2 as far as code and recordings show. States, per-frame function, exit and config are
located; nothing requests the state (see "Entry"). Spec: `re/specs/abilities/pole_swing.spec` (records the return address
of the state's OnEnter to find the requester at runtime).

The hero grabs a horizontal pole (flag pole, scaffold bar), swings around it and releases over or under.

## States

| Class | ClassInfo | vtable | notes |
|---|---|---|---|
| HeroStatePoleSwing | 0xb238be0 | 0x54463d8 | child of HeroStateLedgePathBase, size 0x1b0 |
| HeroStatePoleSwingLocal | 0xb238ce0 | 0x54464b0 | child of HeroStateLedgePathBaseLocal, size 0x160 |

| RVA | role |
|---|---|
| 0x121a700 | processor OnEnter (560 B) |
| 0x121a970 | processor phaseA batch → 0x121acb0 |
| 0x121acb0 | processor per-frame (1.9 KB): rotation around the pole |
| 0x121b460 | driver OnEnter |
| 0x12193c0 | driver phaseB (LedgePathBaseLocal, shared with Slipstream) |
| 0x121b4e0 | driver CheckTransitions: `kJump` → RequestTransition HeroStateJump with release anim `PoleSwing_Under_ReleaseHorz` 0xdbfa31f5, `_Under_ReleaseVert` 0x8113b988, `_Over_ReleaseHorz` 0x332930f7, `_Over_ReleaseVert` 0x69c0b88a (HorzLaunch or VertLaunch data); otherwise HTM +0xb0 Fall |

## Entry (not found)

- No HTM slot names HeroStatePoleSwing, and no function outside the state itself references its
  ClassInfo (`statedump.py into HeroStatePoleSwing` only finds registration, 0x121a970, 0x121ac70).
- No pointer to the ClassInfo in .data/.rdata, and no code uses the name hashes of
  "HeroStatePoleSwing" (0x9c50bf96) or "Hero::HeroStatePoleSwing" (0xcc0c1629).
- `HeroPoleSwingConfig` is referenced only by reflection registration.
- Recordings (2026-09-30 23:04): HeroStatePoleSwing was never entered in the 63 readable sessions in
  `data/recordings` (test set and dev, 11792 hero state entries over 118 distinct states; scan
  `data/scratch/port-abilities/polescan.py`). `re/specs/abilities/pole_swing.spec` hooks SSM_RequestState
  with the return address, so any recording in which it happens names the requester.
- So the state is either requested from data (a LedgePath asset naming the state class, resolved at
  runtime) or unused in MSM2. The swing physics doc (`docs/re/swing-physics.md`) calls swing field
  `+0x674` "pole-swing active", but that byte is set from TransitionData flag 0x200, which is the
  SwingLoopPerk loop flag (see `loop-de-loop.md`), not this state.
- The LedgePath query with the pole type test (`+0x5f == 4`) is 0xf9e500. Its only HTM caller, 0x113ed30,
  requests HeroStateFlyToPerch 0xb24cf80 and HeroStateBeamIdle 0xb237840, not HeroStatePoleSwing
  (2026-10-01). With no requester in code and 0 entries in 63 recordings, pole swing is treated as unused
  in MSM2: nothing to port unless a recording with `pole_swing.spec` shows an entry.

## Config

HeroTraversalConfig `PoleSwingConfig` +0xd8 (HeroPoleSwingConfig): PoleSwingDistanceForward 8,
PoleSwingDistanceSide 0.5, PoleSwingHeightMax 4, PoleSwingHeightMin -2, HorzLaunch (HorzSpeed 22,
JumpHeight 4, TimeToPeak 0.6), VertLaunch (HorzSpeed 4, JumpHeight 25, TimeToPeak 1.25).

## World data

`LedgePath` actors (LedgePathHunter 0xf9de30 / 0xf9e500 / 0xfa24f0 picks the best path in range) with a
pole type. These are authored markup in MSM2.

## What Los Santos must provide

Pole markup: GTA has no LedgePath data, so poles would have to be authored (positions and axes of flag
poles, scaffolds). Low value for the demo; skip unless the requester turns out to be simple.

## Port size

`ability HeroStatePoleSwing`: 19 functions, 8.8 KB, plus the LedgePath hunter if poles are authored.

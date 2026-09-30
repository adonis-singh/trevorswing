# Loop-de-loop (SwingLoopPerk)

Status: located. The loop motion itself is part of the core swing physics (owned by the swing port);
this ability only adds an entry flag and an initial velocity. Spec: `re/specs/abilities/loop_de_loop.spec`.

Player text: "While diving, continue holding [SWING] to perform a super-kinetic loop and generate a
boost of speed."

## How it works

1. The hero is diving: HeroStateFall (or Jump) with jump type `+0x354 = 0xc`, set by the player dive
   (`docs/re/abilities/dive.md`).
2. The shared air CheckTransitions `HeroStateJumpLocal::vf12` 0x12e8950 builds the swing request
   parameters `p` and sets `p+0x32 = (jump type == 0xc)`, then calls HTM +0x3b8 TransitionSwing 0x1119d70.
3. TransitionSwing (0x1119d70):
   - With `p+0x32` and pointer-cache+0x250 tracker 0xf30f70 true, the minimum height above ground for a
     swing becomes `8 - LinearStep(setting 0x5b, 0.1, 0.5) * 4` instead of 0.5 m.
   - `p+0x32` sets TransitionData flag 0x40 (swing driver copies it to `+0x72b`).
   - If `p+0x32` and SwingPointHunter `+0xfbc9` (= `fbc8 && vy < -40`, see `docs/re/attach-points.md`)
     and `SwingLoopPerk` (ClassInfo 0xb6b7810) is on the hero (or debug byte 0xb223c43): flag 0x200 and a
     velocity override `(v*HTM+0x79c, v*HTM+0x7a0 + y0, v*HTM+0x7a4)` in the TransitionData.
4. HeroStateSwingLocal OnEnter 0x132f260 copies flag bit 9 into `+0x674` (loop swing active) at
   0x132f56f.
5. The swing physics 0x1334640 runs the loop: `docs/re/swing-physics.md` mode 2 "loop over the top", the
   12°/frame stick clamp when `+0x674 && !+0x675`. 0x1332c90 (called from 0x1334729) clears `+0x674` and
   sets `+0x675` (loop done) at the end.

So vertical speed below -40 m/s while diving is the physical condition, and the perk decides whether the
dive turns into a loop.

## Config

- `configs/equipment/skill_perk_swingloop.config` (PerkItemConfig "SwingLoop"): no tuning values.
  `PerkPrius.Type = SwingLoopPerkPrius`; oddly `PerkLevels[0].PerkPrius.Type = CornerTetherPerkPrius`,
  so this skill item may also grant corner tether (check by recording which perk components exist).
- The HTM floats `+0x79c..+0x7a4` are the velocity scale; where they are written is not traced (the spec
  dumps them).

## What Los Santos must provide

Nothing extra: tall enough drops to reach -40 m/s and an anchor for the swing (the swing port's attach
volumes).

## Port size

Entry logic only, inside TransitionSwing (already ported by port-state) and the swing OnEnter/physics
(port-swing). New code for this ability: about 40 instructions. Needs the dive (jump type 0xc) first.

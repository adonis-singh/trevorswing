# claude-swap: weapon -> fists on the wheel takes effect at once

User (2026-10-07): "swapping from sniper back to fists takes longer than it should. I select fists and the weapon stays
there for like a few seconds, or I can swap to fists twice quickly to do it fast. fix."
Worktree data/worktrees/claude-swap, scratch data/scratch/claude-swap (drv.py, swaptest.py, gtaref.py, clip.py, ana2.py,
ana3.py, snap.py).

## What GTA does (gta5, per-frame log, wheel driven by the injected pad)

New log columns: weapon_current (GET_CURRENT_PED_WEAPON), weapon_object (GET_CURRENT_PED_WEAPON_ENTITY_INDEX),
weapon_switching (IS_PED_SWITCHING_WEAPON), wheel (IS_HUD_COMPONENT_ACTIVE 19), wheel_pick
(HUD_GET_WEAPON_WHEEL_CURRENTLY_HIGHLIGHTED). The test pad now also drives the wheel's stick (weapon wheel UD 12 / LR
13 from the right stick, gta_controls.h); on the 100 % save the Unarmed / melee slot is straight down. Inside a slot,
INPUT_WEAPON_WHEEL_NEXT (14) steps to the next weapon.

Plain GTA (control=off), frames after LB's release:
- the wheel stays shown for frames 0-2; the pick is applied on frame +3 (selected and current weapon change together)
  and IS_PED_SWITCHING_WEAPON goes 1;
- sniper rifle -> fists: rifle object gone +22, switch over +24; RPG -> fists: +22 / +24;
- fists -> sniper rifle: object +18, switch over +22; fists -> RPG: object +23, switch over +46.

The bug (main 24cc6d2f2, logs old_*): the host entered MSM2 mode on frame +3, when GET_SELECTED_PED_WEAPON read
unarmed, and enter()'s CLEAR_PED_TASKS ended GTA's holster task. The weapon object stayed attached in his hand for
as long as he stayed in MSM2 mode (all 7 weapons: object unchanged to the end of each 3 s log; screenshot: MSM2 Idle
holding the pistol). A second fists pick went through the wheel hand-back and GTA's switch, which removed it.

## Fix (host.cpp)

- enter(): after CLEAR_PED_TASKS, SET_CURRENT_PED_WEAPON(unarmed, true), GTA's instant switch: MSM2 hosts him with fists
  and the object goes with it.
- Host::tick, MSM2 mode's entry: LB released this frame with the wheel shown and its highlighted weapon unarmed is the
  fists pick; it enters on that frame instead of waiting for GTA to apply the pick on +3 (the `!armed && !wheel`
  conditions are replaced by the pick on that frame). The tick's GtaPlayer gets armed = false after the entry so the
  same tick's ground take-back does not hand him straight back.

## Checks (gta5, commit e256e1657, logs new_* standing and run_* holding forward)

Weapon -> fists via the wheel, frames from LB's release: MSM2 mode, selected and current weapon unarmed, object 0, all
on frame +0, for the sniper rifle, RPG, minigun, pistol, bat (slot stepped to Unarmed with 14), grenade and carbine
rifle, standing (Idle) and moving (Run; one ran off a step into jump_land). Object stays 0 to the end of each log.
Ped position step 0.00-0.02 m and heading 0 deg across the entry. GTA's slow motion from the wheel is still easing out
on the first hosted frames (dt 0.0017 -> 0.016 over 14 frames); Run keeps the speed through it.

Fists -> weapon (sniper rifle, RPG) via the wheel: GTA mode from LB's press (the wheel hand-back), pick applied +3,
object +18 / +23, switch over +22 / +46: the same frames as plain GTA, the rifle drawn; in the clip LT aims through the
scope.

Not changed and still there: 2 frames after every entry the whole pose goes to MSM2's first clip in one frame (right
hand 0.40 m from the rifle hold, 0.2 m on an unarmed re-entry through the wheel, new_fists_fists); moving entries show
no such step (Run blends). It is the same before and after this fix.

Clip: ~/Desktop/trevorswing-videos/swap/sniper_to_fists.{mp4,txt} and _sheet.jpg on the Mac (diagnostic: wheel ->
fists standing, MSM2 run, wheel -> sniper rifle and scope aim, wheel -> fists while running).

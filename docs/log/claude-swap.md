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

## 2026-10-07 (2): the entry pose jump

Coordinator: 2 frames after every standing MSM2 entry the whole pose went to MSM2's Idle in one frame (right hand
0.4 m from the rifle hold, 0.2 m fists -> fists). Logs b1_* (cause) and b2_* (fixed) in the gta5 ctl dir, scratch
blendtest.py, entrysum.py, snapd.py; new log columns anim_task_blend (the blend the last GTA task started with) and
graph_blend (the layer-0 instance's blend seconds).

Cause (AnimDriver): MSM2 mode's first frame is composed before the entered state sets the graph's variables, so Idle
played at grid X 0 / Lean 0 (idle_v97db1e9e_x0_l0) with the 0.25 s entry blend; the next frame the grid was X 0.5 /
Lean 0.7, different clips, so a new GTA task started, and a new task cut (blend 0). The cut replaced the entry task after
one frame of its blend: the pose became MSM2's Idle at full weight on the frame GTA shows a new task (2 frames in).
GTA itself does not jump: with the host off, CLEAR_PED_TASKS, the instant unarmed switch, FREEZE_ENTITY_POSITION and
SET_PLAYER_CONTROL(false) all leave the arms moving at 0.024 m per frame (g_*, g2_*). Each GTA task start does jump on
its first blend frame (plain GTA, one TASK_PLAY_ANIM of Idle over the rifle hold at 0.25 s: 0.145 m on the first frame,
then easing out; a second task 4 frames later: another 0.152 m, g3_*).

Running entries: Run's class blends in over 0.6 s (graph_blend) and GTA's run pose is near MSM2's, so the same cut
was much smaller there.

Fix (anim.cpp):
- MSM2 mode's first graph frame starts no task: GTA's pose stays one more frame (MSM2 would show ~5 % of that frame's
  grid).
- The first task blends in over the newest graph instance's own blend time (ClipPlay::blendIn: MSM2's Idle 0.35 s, Run
  0.6 s), instead of the fixed 0.25 s.
- A task started while that entry blend runs blends over what is left of it (AnimDriver::entryLeft_, counted down in
  GTA's frame time, which is what GTA's task blends run on); after it new tasks cut as before.
- animdriver_host: new `entry` case (no task on the first frame, then Idle's 0.35 s, a task inside it over at least the
  rest); `cut` holds Land past the entry blend first. All three cases pass.

GTA checks (gta5), largest bone step / right-hand step per frame in the 30 frames after the entry:

| entry | before (cut) | after |
|---|---|---|
| sniper rifle -> fists, wheel | 0.52 m in one frame (+2) | 0.042 / 0.031 m, hand down over ~22 frames |
| pistol -> fists, wheel | 0.20 m in one frame | 0.045 / 0.039 m |
| fists -> fists, wheel | 0.21 m in one frame | 0.013 / 0.009 m |
| sniper rifle -> fists, no wheel (native, real time) | 0.187 / 0.138 m (+2, 0.25 s entry fix) | 0.121 m (finger bones letting go of the grip) / 0.041 m on the first blend frame, then 0.057, 0.054 ... down |
| phone hand-back re-entry | 0.118 / 0.050 m | 0.077 / 0.030 m (GTA's own motion before the entry: 0.088 / 0.022) |
| sniper rifle -> fists, running | Run, no jump | Run, 0.6 s blend, no jump |

Video: ~/Desktop/trevorswing-videos/swap/entry_blend.{mp4,txt} and _sheet.jpg (Mac): the arms lower from the rifle hold to
MSM2's Idle over several frames at both swaps.

Left as is (out of scope): in hosted runs bones 6 and 16 (the bones after the toes) jump about 0.3 m for one frame once
per log (run_*, b2_sniper_run, clip.csv); same before this change. The wheel in mid-air (tp 40 m up with the rifle)
picked nothing (GTA stayed armed); not looked into.

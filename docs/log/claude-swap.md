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

## 2026-10-07 (3): the foot IK helper jump, the wheel in the air

### Helper bones (anim/retarget.py, anim/ycdxml.py; class bake installed 13:15)

The bones past the toes are IK_L_Foot (6) and IK_R_Foot (16) (GET_PED_BONE_INDEX of tags 65245 / 35502): GTA's leg IK
targets, children of SKEL_L/R_Foot with rest local (0.102, -0.064, 0), 0.120 m from the foot. The baked clips had no
track for them (retarget writes the mapped SKEL_ bones and the root), so under our clip they took GTA's own motion task:
0.413 m off the foot while GTA's run under the frozen ped lasted, 0.120 m once it settled to idle. The switch was the
one-frame 0.3 m jump (b2_sniper_run 24972, run_* logs); the visible feet did not move. The same held for the other
helpers whose distance to their parent varied while hosted: PH_R_Hand 0.054-0.380 m (the weapon grip point), IK_L_Hand /
PH_L_Hand 0.054-0.116 m.

Fix: retarget.HELPERS (IK_ and PH_ of both hands and feet) get constant tracks at their rest local in every clip;
ycdxml writes a constant track as Rockstar's StaticQuaternion / StaticVector3 (raw, 8 more bones would have pushed
trevorswing@class3 past 128 MiB; it is 113.6 MB, was 113.3), with w kept positive (CodeWalker rebuilt IK_R_Foot's rest
w -0.404 as +0.404). test_retarget's roundtrip checks the positions and the helpers' rest values (6 pass). Class bake from
46c8aa310 (data/scratch/claude-swap/bake.sh, 9115 clips, init errors 0): class0 95.3 MB, class1 81.3, class2 53.8,
class3 113.6, class4 37.9.

GTA (gta5 rebooted on the new pack): IK_L/R_Foot stay 0.120 m from the foot on every hosted row (b3_sniper_run,
b3_sniper_holster, ik_run: 800 rows of runs, stops, turns, a vault); the left hand helpers are at rest except in the
entry's first frames (GTA's pose before our task). Not fixed, seen on the way: at a stop (move_outro) and a vault start
the visible feet move 0.28-0.36 m in one frame, on the frame the new GTA task first shows (anim_playing 0 for two
frames before it): a new task cuts (AnimDriver) and GTA shows it two frames late.

### The wheel in the air (host.cpp)

What happened: MSM2 mode turns GTA's player control off and disables its controls, so GTA's wheel never opened over
MSM2 mode. On the ground LB handed Trevor to GTA at once (intent weapon_wheel), so the wheel was GTA's; in the air
the intent waited for the landing and was dropped on LB's release, so a pick in the air did nothing. My earlier mid-air
test (the sniper rifle, teleported 40 m up) was GTA's own skydive: there GTA's wheel does not move even with the mod off
(HUD_FORCE_WEAPON_WHEEL shows it, the stick does nothing, the selection stays).
Tried: HUD_FORCE_WEAPON_WHEEL over MSM2 mode shows the wheel but its stick does nothing and its highlighted value stays
stale; enabling the wheel's controls alone opens nothing. GTA's wheel opens and works over MSM2 mode with player control
on.

Now: while LB is held in MSM2 mode the host gives GTA player control and enables INPUT_SELECT_WEAPON 37 and the wheel's
12-15 (after DISABLE_ALL_CONTROL_ACTIONS; the ped stays frozen and every other control disabled), and MSM2 gets no right
stick; on release control goes off again. GTA applies the pick itself 3 frames after the release: a weapon makes him
armed and groundTakeBack hands him to GTA (on the ground at once, in the air on landing, as for a weapon a script
gives); fists change nothing, so MSM2 mode stays (also on the ground: no hand-back for the wheel any more; Intent
WeaponWheel and the weapon_wheel exit are deleted). In GTA's skydive an LB press enters MSM2's fall (enter puts the
hidden weapon away) and the wheel opens over it.

GTA checks (gta5, wheeltest.py, logs w6_*), all as wanted:

| case | result |
|---|---|
| MSM2 fall, rifle / sniper rifle picked | stays MSM2 in the air, selected +3, no object; at landing GTA (+78 rows), drawn +10 |
| MSM2 fall, fists | MSM2 fall, MSM2 landing, Idle |
| MSM2 Idle, sniper rifle / rifle | GTA at +3 (GTA's pick), object +17 (GTA from its own wheel: +18) |
| MSM2 Idle, fists | stays Idle, never handed back |
| GTA skydive with the sniper rifle, LB, fists | MSM2 fall on the press, MSM2 landing, Idle |
| GTA skydive with the sniper rifle, LB, rifle | MSM2 fall, GTA with the rifle at landing |
| GTA Idle with the sniper rifle, fists | MSM2 Idle on the release frame (unchanged) |

Video: ~/Desktop/trevorswing-videos/swap/wheel_in_air.{mp4,txt} and _sheet.jpg (Mac).

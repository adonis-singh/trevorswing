# claude-ground: MSM2 always on, on foot with fists (Phase 1 step 1)

Workstream: AGENTS.md "Phase 1: MSM2 always on, on foot with fists", work order item 1: MSM2's ground movement hosted
fully, the fists/weapon switch and the phone / vehicle / death hand-backs; the grounded hand-back deleted.
Worktree data/worktrees/claude-ground, scratch data/scratch/claude-ground.

## 2026-10-06 Mode switch (host.cpp, host.h, main.cpp)

MSM2 mode is entered by the host itself whenever all of these hold (Host::tick `ready`):

| GTA state | native |
|---|---|
| Trevor | GET_ENTITY_MODEL == player_two (0x9B810FA2) |
| fists | GET_SELECTED_PED_WEAPON == WEAPON_UNARMED |
| on foot (or parachute free fall) | IS_PED_ON_FOOT, IS_PED_IN_PARACHUTE_FREE_FALL |
| not in or getting into a vehicle | IS_PED_IN_ANY_VEHICLE(p, true), IS_PED_GETTING_INTO_A_VEHICLE |
| alive, not arrested | IS_PED_DEAD_OR_DYING, IS_PLAYER_PLAYING, IS_PLAYER_BEING_ARRESTED |
| GTA gives the player control | IS_PLAYER_CONTROL_ON |
| no phone, no weapon wheel | IS_PED_RUNNING_MOBILE_PHONE_TASK, IS_HUD_COMPONENT_ACTIVE(19) |
| no switch, no cutscene | IS_PLAYER_SWITCH_IN_PROGRESS, IS_CUTSCENE_ACTIVE |
| no ragdoll or get-up | IS_PED_RAGDOLL, IS_PED_GETTING_UP |
| not swimming (shallow water is MSM2's) | IS_PED_SWIMMING (+ the WaterEntry hold until IS_ENTITY_IN_WATER clears) |
| GTA's rendered camera within 15 m of the ped | GET_FINAL_RENDERED_CAM_COORD |
| inside the streamed map collision | GtaWorld::covers |

On the ground it enters Idle; moving faster than 0.5 m/s it enters Run through TransitionRun with the wall run's
TryRun arguments, the mover's last motion seeded with GTA's velocity (Ported::enter, step's first frame); in the air
HeroStateFall.

GTA takes the ped back at once (exit without the held clip) on: dead, arrested, vehicle, switch, cutscene, another
character, mod off (`swing 0`), uncovered. From a settled Idle / Run (Output::settled: Idle or Run, mover contact,
layer 0 holding the class alone, the old groundHandBack test) it takes him with the held-clip hand-back
(FORCE_PED_MOTION_STATE by speed, the graph's heaviest clip held and blended out) for: a weapon in hand (a script),
the phone (a call), and the pad intents GTA's control would have acted on (MSM2 mode keeps player control off so the
story scripts leave the frozen ped alone, claude-freeplay): LB held (weapon wheel), D-pad down held (character
wheel), D-pad up (phone), Y within 3 m of a vehicle's model box (enter). The phone and enter presses are passed on to
GTA's controls after the hand-back: released for one frame, then held for five (the pad's own press began while GTA's
control was off, so GTA never saw it start: modes3), and MSM2 mode stays off for 0.5 s so GTA's task can start.

Other: a teleport (`tp`) ends MSM2 mode at its start and waits 0.5 s after it (entered at once the mover kept Trevor
0.68 m inside the Galileo Observatory's floor); the swing_enter_* commands call Host::holdOff (MSM2 mode off, own
entries off until the scripted row); new commands swing_hold, swing_own, swing_enter_ground ROW; boot.py places
Trevor in GTA mode (swing_hold ... swing_own). The CSV log has health, weapon, phone, settled, last_exit.

Bugs found on the way: MSM2 mode seeded from GTA's camera while it still sat at the pre-teleport place kept the
traversal camera 1 km away (fixed by the camera gate); IS_ENTITY_IN_WATER is true in Legion Square's fountain (fixed:
swimming only); the hero mover's facing +0x680 came from the snapshot (a fixed world direction: every Idle entry
turned Trevor 70 deg in 3 frames toward it; fixed: the seed's forward).

## Deleted (the grounded hand-back and what only existed for it)

Traversal::ground (GTA's ground with MSM2's jump check), Output::grounded / cancelled (Back no longer cancels),
Observed::hostGround, Ported::groundHandBack, kHandBackGround, nativeGround_, groundEntry_, groundJumpCheck,
groundLaunchCheck, groundRunLayer, the RequestJump +0x9a stand-in, the charge-cancel bookkeeping, onGround_,
HostMover::posed, the host's RT-press entry and GTA fall ragdoll hold (gtaImpactHeight), the "grounded" branch of
Host::exit (CLEAR_PED_TASKS_IMMEDIATELY, anim_.land), AnimDriver::land and trevorswing@land in retarget.py's DICTS
(data/anim/ycd/trevorswing@land.* is no longer loaded; delete it once this is on main), tse_game's --ground
(always MSM2 mode), sbs native_ground (now start_ground with a GTA side), the library's MSM2T_CFG_KEEP_GROUND,
MSM2T_OUT_HANDBACK_GROUNDED / CANCELLED and host_ground (MSM2T_OUT_SETTLED added).

## Ported

- The wall crawl's ground exits (they handed back with a land_tocrouch stand-in): Idle's and Move's TM +0x68 / +0x70,
  ToStand's end, the corner's end with TM +0x2a8 ground jump (3, 0x22) and TM +0xc8 roll, with the arguments
  msm2/wallcrawl*.h document, into HostGround's TransitionIdle / TransitionRun, the ground jump and HeroStateRoll /
  DodgeToWall.
- HeroMacroState +0x78 (GroundFrame::macroTime): seconds since macro bit 0 was set (batch 0xf1b930: zeroed while the
  bit is set, else + dt; 100 at construction 0xf1b250). Run's activation 0x13022e0 plays its start clip only above 0.1
  (`vcomiss xmm0, [rdx+0x78]` at 0x130268b, rdx = [cache+0xa8]); the host answered 0, so every Run started in the
  loop. MSM2's macro word is 0 on the whole ground take (tm_pointlaunch tm +0x7d0). tse_game on the flat pad now
  plays Move_Intro (0xccf0abb4) at every Run start on Peter's frames (374, 558, 704, 851, 998, 1134, 1219; MSM2 the
  same), then Move at 398/596/720/885/1034/1160 (MSM2 the same).

## MSM2 reference

dev/peter_ground_flat_ref (msm2b, save peter_street, pad harness/pads/ground/peter_ground_flat.pad, specs as
dev/peter_roll_ref, video): drop off the fence pole, Idle, walk (stick 9000), jog, run, sprint, stops, a 180 while
running, a 90 left off the curb across the road (0.15 m down), back up the curb, a turn on the spot. 1863 frames;
the video map lost 307 frames under load (diagnostic renders only). Peter lands on a pedestrian and AlertedIdle
follows (62-225).

Stairs and slopes: no MSM2 reference. No Peter save stands near stairs or a slope (peter_street, peter_tower,
peter_motorpool are a sidewalk, a tower and a hunter base) and the harness has no teleport for MSM2.

## GTA checks (gta5, play.sh-like boot, main + this branch)

- modes1 / modes2 / modes3 (scratch modes*.py): pistol given by a native -> exit "weapon" from Idle, GTA run with the
  pistol, fists -> MSM2 Run continues at speed; LB held -> exit "weapon_wheel", the wheel opens, released -> MSM2;
  D-pad up -> exit "phone", phone up, B closes it -> MSM2; Y 4 m from a car -> exit "enter_vehicle", Trevor gets in;
  leaving it (TASK_LEAVE_VEHICLE) -> MSM2 as soon as the weapon is fists again; 23 m drop (tp in the air) -> MSM2
  Fall, JumpLandIdle, health 200 before and after (no fall damage); SET_ENTITY_HEALTH 0 -> exit "dead", Wasted,
  hospital respawn -> MSM2.
- freeroam (fr1, fr2): Legion Square walk / jog / run / sprint / turns, Elgin Ave's 7 % slope up and down, the 7 m
  staircase at 285,-300 (z 48.9 -> 53.0) up and down, the Mission Row PD steps, a run into two swings and a landing
  onto a roof (wall crawl at its parapet). Entries mid-run keep the speed (moving-20261006 rows 223-240: 1.8 -> 2.5-3
  m/s, no stop).
- Not tested in GTA: an arrest (natives in place), script control taken while hosted (IS_PLAYER_CONTROL_ON is ours
  while hosted; cutscene and switch natives cover the free-roam cases).

## Entry blend (anim.cpp)

The first task after MSM2 mode starts blended in over 0 s: root steps of 26-90 deg in one frame at the entries after
the wheel, the phone, a car and a respawn (modeswitch-20261006 first take). It now blends in over kBlend (0.25 s);
second take (ms2): 27, 20, 17, 18 deg over 1-2 frames, then nothing; the hand-backs stay under 4 deg.

## Bake

Move_Intro_ToOutro (0x99e7ea4c, Move_Intro's AllowIdleTransition value) added to bake_classes.py CONFIGURED; the
plugin had stopped with "class 99e7ea4c has no baked clip" at a stop once Run's start played (sbs2). Baked from the
branch and installed 15:58 (data/scratch/claude-ground/bake.sh, install.sh, under data/locks/bake): class0 95.3 MB,
class1 81.0, class2 53.7, class3 113.7 (the largest, under 128 MiB), class4 34.1.

## Side-by-side (diagnostic, ~/Desktop/trevorswing-videos/ground on the Mac)

peter_ground_flat (Legion Square 210,-905 heading 150, start_ground at 330, rows 330-1290), session
data/scratch/claude-ground/sbs3 (61b51208b + the bake): state within 2 rows on all 960 rows; class equal to Peter's
through 499 (sbs1, before the macro timer: from 374, Move vs Move_Intro); from 500 the stop's Idle class (open below);
Lean 0 vs 0.5 from 398; position from 589 (the plaza is not Peter's street); cam_dist and cam_pitch within on all
rows, cam_yaw except 1237-1290. Feel lint passes (sbs1 had camera lag at 798); feel checks: root step 50.8 deg at 926
(the 180), camera 0.48 m vs MSM2's 0.43 at the entry; no dropped clip (sbs1: 4 rows at 959).

## Open

- Run's AllowIdleTransition value: with the start clip now playing, Run keeps Move_Intro's event value
  (Move_Intro_ToOutro 0x99e7ea4c) after the start, so later stops enter Idle with Move_Intro_ToOutro where MSM2 uses
  0xc4a88e8a. MSM2's driver (dev/peter_ground run_dmotion, +0x210) holds 0x99e7ea4c only for the first ~26 frames of
  each start, then 0, with f204 unchanged: a second reader of the clip's events that RunAllowIdleTransitions (it
  returns once f204 >= 0) does not model. Baked Move_Intro_ToOutro so it plays.
- MSM2's pushes against peds: Run's avoid list [cache+0x2c0] (RunAvoid: points, push, slow-down) is empty on the host;
  its builder is not reverse engineered. Peds bump the frozen ped (GTA's physics) as before.
- AlertedIdle (after landings near peds / combat) is declined: host Idle where Peter is in AlertedIdle.
- JumpDown's LocomotionState (the hero graph's +0x70 state) is a STAND-IN 0.
- The engine cache has no collision at Rockford Hills City Hall's plaza (-544,-190): a hosted Fall there is the
  "below all geometry" fatal (hard fatal outside play mode).
- Test injection only: Y does not exit a vehicle through gtaControls (TASK_LEAVE_VEHICLE used), the weapon wheel's
  stick pick is not injected (SET_CURRENT_PED_WEAPON used while LB holds the wheel open).
- beam_host fails on the gta_ledgepaths.tslp written at 14:59 today (path 2720 "BeamMove on a short path"); it passed
  at 14:12 on this branch and the test links no file this branch changes but mover.cpp's dead `posed`.

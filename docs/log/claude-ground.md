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

- AlertedIdle comes with the combat component (see 2026-10-06 (2)).
- JumpDown's LocomotionState (the hero graph's +0x70 state) is a STAND-IN 0.
- MSM2 stairs / slope references: none yet.
- The avoid list's bump byte (+0x22) and AvoidBump ([cache+0x2b0] reaction and sound) are not hosted; the bump
  stays 0 as on MSM2's flat take.
- The engine cache has no collision at Rockford Hills City Hall's plaza (-544,-190) (claude-interiors).
- Test injection only: Y does not exit a vehicle through gtaControls (TASK_LEAVE_VEHICLE used), the weapon wheel's
  stick pick is not injected (SET_CURRENT_PED_WEAPON used while LB holds the wheel open).

## 2026-10-06 (2): instant swap, settings menu, avoid list, AllowIdle, respawn walk-out

User feedback: the weapon / fists swap must be instant; a settings menu with the old traversal-only way as a choice.

- Instant swap: on MSM2's ground (any ground state, not only a settled Idle / Run) GTA's wants (weapon, phone, car,
  wheels) hand Trevor back at once (Host groundTakeBack); fists put him in MSM2 at once (moving entries continue in
  Run). GTA check (gta5, swap.csv, settings_test.py): weapon picked while running or standing: host -> GTA on the
  pick's frame, GTA's free aim on frame +2 with LT held (the injected LT reaches GTA the next frame); fists picked:
  hosted Run / Idle on the pick's frame, moving from it; ped position steps 0.03-0.17 m per frame across both
  swaps, heading unchanged (no snap).
- Settings menu (main.cpp menuTick, msm2host/settings.{h,cpp}, docs/menu.md for the user): L3 + R3 or F8 opens and
  closes it, drawn with DRAW_RECT / text natives; D-pad up/down moves, left/right or A changes, B closes; GTA's pad
  is disabled while it is open and MSM2 sees a released pad. Rows: Control (MSM2 on foot with fists | MSM2 for
  traversal only | Off), Traversal perks (recorded save + WingsuitDrag | all), Web wings mesh (on | off), Error
  messages (on | off), Close. Play builds read and write TrevorSwing.ini next to the game exe; harness sessions use
  the defaults and the `settings key=value | menu` ctl command. play.sh no longer sends its perks line.
- Traversal-only mode is the deleted hand-back path restored as it was accepted (user's explicit exception to one
  codepath): GTA walks and runs, A on the ground (Traversal::ground) or RT in the air enters, GTA's fall ragdoll held
  off above its impact height, the traversal hands back once a ground state settles with the host's ground under the
  feet (Output::grounded), Back cancels (Output::cancelled). ground_host's gtaChargeScenario passes for all three
  modes again.
- GTA checks of the menu (gta5): L3+R3 opened it (screenshot), Down + A set all_perks=1 (`perks` replied all 18),
  Right / Left toggled wings_mesh, Up Up Right set control=traversal, B closed it, F8 (gta.sh key) opened and closed it.
  control=traversal: GTA running, A -> MSM2 jump, landed -> last_exit=grounded; A then Back -> cancelled; A + RT swing
  -> grounded. control=off: A and RT left GTA in control. control=fists: MSM2 Idle at once. wings_mesh (main's ped
  drawable): glide from a 90 m fall with Y: Trevor's wings drawable 8 on all 162 glide rows with the row on, 0 on
  all 193 with it off. Repeated on this branch rebased on main (6e0a8aee7) with the same results.
- Hero (Peter / Miles moveset) is left out: only Peter's classes are baked. Miles needs his classes baked with all
  variants, the boot check passing with them, his traversal tuning, and his moves checked against MSM2 Miles takes.

Ground items:
- Wrong idle after a stop: MSM2's second writer of Run +0x210 is Run's update subscription 0x1307b90 (registered in
  vf10 at 0x130275f on key 0xba46060 = AllowIdleTransitionEvent): every clip AllowIdleTransitionEvent sets +0x210 to
  its DriverName and +0x34f bit 3 to its flag (watch take dev/claude_ground_watch_allowidle2: writes at 0x1307b9c of
  0x99e7ea4c, then 0). Ported in HostRun::frame (every graph event of the last advance), so Move_Intro's second event
  clears Move_Intro_ToOutro and stops idle with 0xc4a88e8a as MSM2 does.
- Ped avoidance: MSM2's avoid list [cache+0x2c0] is filled every frame by fn_1095540: an entity query within 10 m of
  the hero (0x52f9bec), at most 64 (+0x180 = 0x40 at 0x1094d99), each entry {id +0, position +4, velocity +0x10,
  distance +0x1c, +0x20 a contact flag, +0x21 AI state 2, +0x22 bump}, then a second list (0x2cf8190) appended. On
  MSM2's flat take it held 1-9 pedestrians, flags 0, bump never set (dev/claude_ground_watch_avoid). The host now
  fills it from GTA's living peds on foot within 10 m (GtaWorld::crowd); Run's RunAvoid steers and slows for those
  within 2 m ahead. Vehicles are not in it (MSM2's entries on the flat take are all pedestrians).
- AlertedIdle: TransitionIdle requests it when Hero::Attitude's mode (+0x50 of [cache+0x2a8]) is 1 or 2. MSM2's
  attitude goes there from combat inputs (combat720 / combat770, the attitude message counts +0x5c / +0x60, the
  combat timer) that the host does not have: on the flat take Peter lands on a pedestrian (a hit) and AlertedIdle
  follows. It comes with the combat component (claude-combat's area), not with locomotion; left open.
- The 50.8 deg root step in the 180: the actor's per-frame yaw steps match MSM2's (MSM2 36.7 / 35.4 deg peaks at the
  two turns, host 35.7 / 35.3); the extra on the root bone is the baked clip's pose. MSM2-correct as far as the
  actor goes; the recordings have no root bone track to compare the pose part.
- The 0.48 m camera step at the entry (MSM2's largest one-frame step in the state 0.43 m): it is the hand-over from
  GTA's rendered camera to MSM2's follow camera, which MSM2 itself never has; 0.05 m over MSM2's own largest step.
  Left as is.
- Stairs / slope references in MSM2: still none (no Peter save near stairs; travelling there in a take needs a
  route found on MSM2's map first). Not done.
- Respawn walk-out (claude-interiors): MSM2 mode no longer starts while a GTA script task drives the ped
  (GET_SCRIPT_TASK_STATUS(SCRIPT_TASK_ANY) waiting or performing; the host's own clip tasks read 3). GTA checks:
  Pillbox (death in Legion): walk-out task performing 12.2-16.9 s with control off, A pressed throughout, MSM2 Idle
  only at 17.4 s after the walk-out, outside. Mount Zonah (death at -447,-343 in GTA mode): walk-out 12.2-14 s,
  MSM2 Idle at 14.3 s at -451.1,-345.3 z 34.50 on a floor, jumps there landed at 34.50, no fatal.
- Class bake: my 15:58 bake ran from this worktree's anim/bake_classes.py before 580e7ffc5 and put Trevor head-down
  in the glide again. Rebaked from main HEAD c1200b7e8 and installed 17:09 (class0 95.3 MB, class1 81.0, class2 53.7,
  class3 113.7, class4 34.1). sbs wings_climb_d150_perch rows 468-591: Trevor level, belly-down, back to the camera,
  arms spread, like Peter. Move_Intro_ToOutro still in (class4). Mac: ground/glide_pose_after_rebake.*
- Side-by-side again (gta5, peter_ground_flat, sessions data/scratch/claude-ground/sbs4 and sbs5, 6e0a8aee7 + the
  17:09 bake): state within 2 rows on all 960 rows; class within 2 rows to 775 (was 499), 3/439 rows over; Lean,
  position from 591 and cam_yaw 1236-1290 as before. Feel: root step 50.8 deg at 926, entry camera 0.48 m; the
  camera lag lint now flags row 798 (Idle after a stop, now MSM2's Idle class): 5.12-5.14 m vs MSM2's largest Idle
  follow distance 5.09 m, while cam_dist matches Peter's within 0.5 m on every row. Each take had one 4-row run clip
  restart by GTA at a different row (796, then 653 and 959). Mac: ground/peter_ground_flat_DIAGNOSTIC.*
- Host tests on the rebased branch (6e0a8aee7): all 44 `_host` / groundexit tests pass (ground_host's three
  traversal-only scenarios, beam_host and scaledledge_host included).
- Play-build settings (merged main 9ee173e9c, gta5 booted with TREVORSWING_PLAY=1 through gta.sh twice): no ini at
  the first start (defaults); `settings control=traversal notices=0` wrote ~/Games/GTAV/TrevorSwing.ini with those
  values; the second start replied control=traversal notices=0 (read at start). Error messages row: moving the hosted
  ped to Sandy Shores (outside the streamed collision) logged the "Left the map collision" notice both times; on
  screen with notices=1, not drawn with notices=0 (shots data/scratch/claude-ground/out/play). The test ini was
  removed afterwards, so the next play.sh starts on the defaults.

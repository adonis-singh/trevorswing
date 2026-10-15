# claude-grab (2026-10-15): the web grab's reach, the grab in the air, helicopters

Branch claude-grab (on main c37aa1a5e). The user's note (play session, PS5 pad), verbatim: "two things: the range for grabbing and swinging is still too low. also when I do that
in the air, lets say I jump off a ledge and then do the swing thing, it should play it mid air, frozen for a moment. also i cant really do it on helis in the real game since
they're so high up. make it easier to get helis with this and think about how it looks when i'm on the ground and it do that to something so high above me".
Tags: [run] ran in a test or the game, [read] read in code, [ours] our rule (MSM2 has no original). No port changed (no oracle needed).

## Part 1: the reach

What limited it [read, then run in the rig]:
| limit | where | before | now |
|---|---|---|---|
| the peds the host lists for the WAM and the pick | ported.cpp kWamPedRadius, `world.peds(pos_, ...)` | 32 m (16 m x kWebStrikeReachScale) | 64 m (rangedtarget.h kWebPedListRadius = 30 m x scale 2 + 4 m) |
| the pick's range (type 1, WebStrikeRange XZ and Y) | HostRangedTarget, install 30 m x kWebStrikeReachScale | 60 m | 60 m (unchanged) |
| the enemy list the pick also demanded | ported.cpp rangedFrame: a ped had to be in `enemies_` (kEnemyRadius 50 m) | 50 m | a listed ped past 50 m is a candidate too (`far`; the list holds no rider) |
| the pick's angle (35 / 70 degrees of the picture) | MSM2's | unchanged | unchanged |
| vehicles: CrossGame::aimedVehicle | crossgame.cpp | 45 m from the camera, 20 degrees (cos 0.94) of its axis | vehiclepick.h: 60 m from the hero (cars), 170 m and 40 degrees (aircraft) |

Rig (tests/host/webstrike_host.cpp test 6, PedWorld honours the list and enemy radii as GtaWorld does): a standing ped up to 58 m ahead (0 and 30 degrees off the camera, aware
and unaware, tap and hold) is picked, 62 m is not; the list is 64 m. Mutants: the list at 32 m: 48 FAIL; the `far` allowance removed: 32 FAIL (the pick demanded the 50 m enemy list).

Live [run] (gta/harness/grab_check.py reach, new; Los Santos airport apron, a standing skater / a frozen Sultan on flat ground, Y held 0.6 s, states from the per-frame csv; sessions data/gta/sessions/reach*, before*):
| | before (main c37aa1a5e, its plugin built and loaded) | after (this branch) |
|---|---|---|
| person, straight ahead, hold | 31 m swing, 34 m nothing (also 45, 58 nothing) | 30, 40, 45, 50, 58, 60 m swing; 64, 70 nothing |
| person, 20 degrees right of Trevor's heading, hold | (not measured) | 30 and 58 m swing |
| person, 35 degrees right, hold | (not measured) | 30 m swing, 58 m nothing (MSM2's 35 degree pick angle) |
| person, tap | (the earlier log: strike at 28 m) | 30 m and 58 m: strike (web_line_fire 26, web_rush_to_melee 73 / 85 frames, the ped dead) |
| car, straight ahead, hold | 30, 38 m grabbed; 42, 46, 55 m nothing | 30, 45, 55 m grabbed; 62 m nothing |
| car, 15 / 25 degrees off | (cone unchanged, 20) | 15 degrees: 30 and 55 m grabbed; 25 degrees: nothing |
So the person's reach went 31 -> 60 m (the list radius and the enemy-list demand were what stopped it), the car's 38 -> 55+ m (60 m from the hero by the code; 62 refused). The tap stays on the same pick
as the hold (the pick is made at the press, before the hold is known): the zip at 58 m takes 85 frames of web_rush_to_melee against 73 at 30 m, the line fire 26 frames: it looks right in the csv, a long
tap zip was not looked at in a clip. Not separated: 20 degrees of cone for cars (unchanged).
The cost of the 64 m list: one synchronous shape test a ped a frame before; now the line of sight of peds past 32 m is tested every fourth frame and kept in between (world.cpp, losFar_) [read]; the frame
time with many peds in the list was not measured (the airport has none).

## Part 2: in the air

How it was [read + run in the rig]: the web line fire (MSM2's, exact) holds the hero in the air with mover flags2 0xa0 (0x20: the state owns the vertical move, no gravity; 0x80: the target's placement) from its entry to its exit,
which clears them (0xefffff5f). The web whip state (HeroStateWebYankAndThrow) keeps no hold: its Local only OnExit-clears 0xffffff5f, and its entry sets 0xa0 only when its flags2 tests (data +0x7d, a non-default stance) hold, which the ground request's
data does not. So after the line fire the hero fell on from rest under the mover's gravity (the rig: 4.55 -> 0.18 m in the swing), and ported.cpp's yank hook refused the swing above kAirYankHeight 10 m (the swing would have landed him).
Rule [ours, ported.cpp whipHang_, kWhipHangBits 0xa0]: a web throw that starts with the hero off the ground (mover contactTime < 0) re-asserts flags2 |= 0xa0 on every frame until the state's own OnExit clears them. His height is then what it was at the
state's entry (the mover's vertical move is the state's and the clip's root motion is horizontal in these clips: the rig's height varies by 0.0000 m, the game's by 0.0013 m). When the state ends in the air (the ground window answered Ground / GroundLeft) he enters
MSM2's Fall from rest (vel 0) instead of the ground state (webWhipFrame): no landing state, no ground snap; before, the hook's height limit is gone (kAirYankHeight removed): any height.
Vehicles from the air: the air states' Y asks the same request as the ground states' (requestVehicleWhip, shared), air webLineFire after the person's line fire declines; airFrame enters the web throw (airWebWhipReq_). In the air a car's
cone is 12 degrees (Triangle in the air is also the web wings; a car anywhere in a 20 degree cone of a camera that looks down at the street would take the wings' press; the person's strike has always done that) [ours].
What stays MSM2's: after the press the line fire (a person) slows the fall for about 0.25 s first (3.5 .. 4 m more of fall in the rig: 12.49 -> 8.55 m), then the hold. For a vehicle there is no line fire: the hold is at once (the fall speed is gone in a frame).

Rig [run]: webstrike_host 1f (hold in a jump / free fall 4 .. 18 m: the swing at every height, was a strike above 12 m) and 1g (fall from 12 / 20 / 40 m, a ped 12 / 20 / 50 m ahead on the floor: fall, web_line_fire, web_whip, fall, jump_land_idle, idle; the height
through web_whip 8.554 / 16.554 / 36.554 m, 0.000 m of change); webthrow_host 6 (a vehicle from a fall of 30 / 60 m: fall, web_whip, fall, jump_land_idle; height change 0.0000 m; the vehicle comes to within 0.12 / 0.21 m of his height). The rig's camera looks
about 45 degrees down in a fall (a ped nearer than the hero's height is not in the picture [run]), so the targets are placed ahead by about the height.
Mutants: the hang off (whipHang_ = false): webstrike 7 FAIL, webthrow 6 FAIL; the air vehicle request refused: webthrow 6 FAIL. The fall entry removed (back to meleeNext -> groundEnter): 0 FAIL: MSM2's ground state takes the fall in the same frame
(the sequence is the same); the explicit fall is kept for the fall's start velocity and animation (a ground fall starts as a walk-off), which the rig does not tell apart [not shown].

Live [run] (grab_check.py air / roof; the hero's z per row):
- Ped, Trevor teleported 20 m up above the apron, the host's fall taken on a short RT, camera pitched down, Y held: fall 51, web_line_fire 50, web_whip 119 rows, fall 32, jump_land_idle; z 22.2 at the press, 18.52 from the line fire's
  hold on, web_whip z 18.5176 .. 18.5176 (first = last), then the fall from 18.51 to the ground 14.54. Same at 40 m: z 38.01 constant through web_whip (123 rows), fall 78 rows, landing.
- A real ledge: Trevor runs off a Legion Square roof edge (roof z 74.7, street 28.8, a ped 14 m beyond the edge): run 359, fall 47, web_line_fire 26, web_whip 124, fall 97, jump_land_idle 33, idle: z 66.59 through web_whip (min = max), then falls to the street.
- A car, 30 m up above the apron, a Sultan 28 m ahead on the ground: fall 51, web_whip 255 rows at z 30.36 (min = max), fall 64, landing; the car was thrown (web_throw: person 0, pitch -36 degrees, aim on the ground).
Clips with sound (not copied to the Desktop), data/scratch/claude-grab/out/: roof_ped_air_grab_from_a_ledge.mp4 (the run to the edge, the fall, the grab, the ped swung round him and thrown, the fall on and the landing), car_grab_mid_air_30m.mp4,
ped_grab_mid_air_40m.mp4; sheets sheet_roof_overview.jpg (2 per second), sheet_aircar_a.jpg and sheet_air40_a.jpg (10 per second through the grab). Seen in the sheets: he stops in the air with the ground fixed under him for the whole grab (the camera does not move
away), the web from his hand to the thing, the ped / car rises to his height and goes round him on the circle, is thrown, and he drops from where he hung. Not good: for the car the stop from the fall speed is one frame (the sheet's frames 4 .. 6 of the first row go from
fast to still within one 0.1 s step).

## Part 3: helicopters

Pick [ours, vehiclepick.h, tests/host/vehiclepick_host.cpp]: a vehicle's score is the angle between the camera's forward and the line from the camera to its origin (an aircraft: less the angle its radius subtends, at most 10 degrees) over its cone: a car 20 degrees within 60 m
of the hero (12 degrees in the air), a helicopter or plane (IS_THIS_MODEL_A_HELI / _A_PLANE) 40 degrees within 170 m (3-D from the hero: a helicopter 100 m up and 120 m away is 156 m); the lowest score within 1 wins. The camera looks down at Trevor
(10 degrees on the ground), so a helicopter 45 degrees up is 55 degrees above the view axis: the player tilts the camera up (right stick) until it is in the upper part of the picture, which is 40 degrees of cone: the live trials below needed the camera
pitched up 18 .. 25 degrees (host_cam_rx +17.8 for a helicopter 49 m up and 60 m ahead). The aircraft's cone is not narrowed in the air.
Pull [ours, whipcarry.h kPullNear / kPullSpeed / kPullExtraMax]: the state's yank duration (0.5 s) plus 1/120 s per metre of distance past 20 m, at most 0.9 s more: 0.65 s from 42 m, 1.02 s from 85 m, 1.47 s from 156 m in the rig, whose pull is a straight line (the distance only
shrinks; at most 2.33 m a frame = 140 m/s at the peak from 156 m). The state goes on with its own phases meanwhile (the spin begins while the thing is still coming in); the circle begins when the pull ends. The circle is the old one: radius half its length + 2.5 m (a Maverick
about 8.5 .. 11 m), underside 0.8 m over his feet. In the air the circle is at his height (the hero's feet are the reference, so the pull goes to his height).
The state's own time before the pull, [run]: line (the hold for a large throwable) 83 frames, 1.4 s from the press; so a helicopter 78 m away arrives at the circle 2.3 s after the press.
Live [run] (grab_check.py heli: a Maverick with a pilot on TASK_HELI_MISSION hovering `up` m above the apron `ahead` m ahead; the camera pitched up by the right stick first; sessions heliA, heliB, heliC, heliD, heliV):
| up / ahead (3-D from Trevor) | grabbed | pull |
|---|---|---|
| 30 / 30 (37 m) | yes | from +90 to +122 frames of web_whip: 0.53 s, at most 54 m/s |
| 60 / 60 (78 m, camera pitch +17.8) | yes | 0.90 s, at most 95 m/s |
| 60 / 80 (100 m) | yes (the clip) | |
| 100 / 120 (156 m, it hovered at 105 m: sagged 8 m) | yes | seen from 59 m to 12 m in 0.4 s; the rig gives 1.47 s in all |
| 40 / 50 (the unhurt test) | yes | |
After the throw [run, --no-god, up 40 / ahead 50]: Trevor's health 500 all through the trial (min = max), the helicopter dead, body health 0, engine -452, on fire, the pilot dead, on the ground 12 s later; the rotor turned while it went round him
(the sheet: the blades pass beside and over him) and did nothing to him: the host drives him with no GTA collision (host.cpp enter), so the blades have nothing to hit [read] and nothing was seen. GTA's wreck: a thrown vehicle gets engine and body health 0 (CrossGame::carryThrow),
the helicopter falls out of the sky burning with its pilot; no explosion at its impact was looked for (dead, burning).
Clip with sound: data/scratch/claude-grab/out/helicopter_pulled_down_and_thrown.mp4 (60 up, 80 ahead, 1.5 s before the grab to 3 s after the swing; sheets sheet_heli_a.jpg, 10 per second through the pull and the swing, sheet_heli_b.jpg). Seen: Trevor on the ground, the
helicopter small at the top of the picture, the web from his hand straight up to it all the way down, the helicopter descending along it (rotor disc growing), Trevor crouched hauling, then it goes round him at head height with the rotor blurred beside him, the web
following it, and is thrown to the right and low (the aim: the default point 30 m ahead, since the camera looked at the sky); the pose at the end has his arms overhead for a moment. Not good: the throw's heading is a flat 30 m aim, not "where the camera looks" when the camera is
pitched up at the sky.

## Tests
`tools/capped.sh ctest --test-dir build -R '^(webshooter_host|enemy_host|synced_guest_host|takedown_press_host|finisher_press_host|webwhip_host|webthrow_host|webstrike_host|vehiclepick_host|ranged_target_host|air_host)$'`: 11 of 11 passed at the
state before the last two small commits (webthrow_host and vehiclepick_host rerun after them: pass). New: vehiclepick_host (cars 60 m / 20 and 12 degrees, aircraft 170 m / 40, winners; mutants: car reach 45: 2 FAIL, aircraft cone 20: 2 FAIL, aircraft as a car: 2 FAIL,
aircraft reach 60: 3 FAIL, air cone not narrowed: 1 FAIL). webstrike_host 6, 1f, 1g; webthrow_host 6, 7 (the pull's time from 42 / 85 / 156 m: 0.65 / 1.02 / 1.47 s; mutant without the extra: 2 FAIL).

## Files and what is ours
gta/plugin/src/msm2host: vehiclepick.h (new), crossgame.cpp / .h, world.cpp / .h (aimedVehicle takes `airborne`; the far peds' line of sight), traversal.h, ported.cpp (kWamPedRadius, the far enemies, whipHang_, the air vehicle request, kAirYankHeight removed), whipcarry.h (the pull), rangedtarget.h (list radius);
tests/host: vehiclepick_host.cpp (new), webstrike_host.cpp, webthrow_host.cpp, ped_world.h (enemies() honours the radius), CMakeLists.txt; gta/harness/grab_check.py (new); docs/play.md. Everything is [ours] (no port changed).

## Not done / unsure
- Before-numbers for a person at an angle and for a car's angle were not measured with the old build (the angle limits are unchanged in the code).
- The helicopter's pick needs the camera tilted up by the player; with the camera at its ground default (10 degrees down) a helicopter more than about 50 degrees above Trevor is out of the cone (a 60 up, 60 ahead one at 45 degrees is just in it at +0 pitch: not tried).
- The stop in the air for a vehicle grab is instant; a ramp over 0.1 .. 0.2 s was not added.
- The throw of a helicopter after tilting the camera up goes flat (the default aim), see above.
- No explosion of the helicopter at its impact was checked frame by frame; a plane was not tried; a helicopter in motion (not hovering) was not tried (only the pilot's hover mission); a ped list of 40+ peds (the frame time) was not tried.
- A person's grab in the air from the start of the jump (the line fire's slowing of the fall) is MSM2's own and was left.

## Lead review (claude, 2026-10-15)

- Stacked on main e29db2175 (12 commits, no conflict); the tree and the plugin build; [run] webshooter_host, enemy_host, synced_guest_host, takedown_press_host,
  finisher_press_host, webwhip_host, webthrow_host, webstrike_host, vehiclepick_host, ranged_target_host, stairs_host, ground_host pass. Nothing under port/.
- Sheets looked at: the helicopter (36 frames): the web goes up to it from his hand; it then HANGS in place high above for about two seconds while he holds the
  line (the whip state's own line and hold phase, 1.4 s, before the pull), then comes down along the web in under a second, goes round him with the rotor
  blurred and is thrown low. The wait at the top reads slow; to show the user and ask. The roof (15 frames): off the edge, falling, the ped comes up to him,
  is swung round, he hangs, then falls on to the street and lands.
- Not run live by the lead; the worker's live numbers stand. The lead's own concern for play: in the air, Triangle near a vehicle (12 degrees) or an aircraft
  (40 degrees) now grabs it instead of opening the wings; told the user.

# GTA V Enhanced 1.0.1158.13: notes for the Spider-Man traversal port

All results below were measured in this setup (story mode, ScriptHookV 3889.0, our plugin). Evidence paths are
under `data/` (gitignored) and dated entries are in `docs/log/gta.md`.

## Driving the ped

- A non-ragdoll ped in the air has its horizontal velocity braked by GTA at a constant ~31.6 m/s^2
  (12 -> 0 m/s in 23 frames, `data/gta/ctl/swing_demo.csv` of the first swing run); `IS_ENTITY_IN_AIR` stays 0 while
  it flies. Setting the velocity once is therefore not enough: the plugin keeps its own velocity (gravity 9.81,
  rope constraint), calls `SET_ENTITY_VELOCITY` every frame and lets GTA resolve collisions. A frame whose actual
  displacement differs from the set velocity by >4 m/s is treated as a contact and the measured velocity is taken
  over. Landing: driven vz <= 0 and `GET_ENTITY_HEIGHT_ABOVE_GROUND` < 1.3 m (the origin is ~1 m above the feet).
- Replaying the 525 rope frames of the swing demo offline from the first logged state, with the logged frame times,
  reproduces GTA's positions within 0.076 m, so GTA adds nothing of its own to a velocity set this way.
- Ragdoll while swinging: `SET_PED_CAN_RAGDOLL(false)` + `SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(false)` +
  `SET_PED_RAGDOLL_ON_COLLISION(false)`; `CAN_PED_RAGDOLL` was 0 and `IS_PED_RAGDOLL` 0 in all 1738 driven frames,
  back to 1 after landing.
- Kinematic moves (`SET_ENTITY_COORDS_NO_OFFSET` per frame) ignore collision; the demo raycasts the planned arc in
  segments first and raises the apex until the path is clear.

## (a) Animations on Trevor

### Built-in clips (works)

- `TASK_PLAY_ANIM` works on Trevor on the ground and during driven flight (`skydive@base/free_idle`, flag 1 = loop:
  `IS_ENTITY_PLAYING_ANIM`=1 for the whole flight and after landing). `launch` (a coordinate set plus GTA's fall
  task) clears a clip that was already playing, so the clip is started after the launch.
  Screenshot `data/screenshots/gta/anim_air_skydive.png`.
- Upper-body clips: flags 49 (loop + upper body + secondary) keep the legs on the locomotion
  (`mp_arresting/idle` on an NPC).
- Pose by phase: `SET_ENTITY_ANIM_CURRENT_TIME(ped, dict, clip, phase)` jumps to the phase immediately;
  re-applying it every frame (`anim_hold`) holds the phase exactly (0.42 read back 5 times over 2 s).
  `SET_ANIM_RATE(ped, 0, 0, false)` freezes the clip (0.000 phase change over 1 s). `SET_ENTITY_ANIM_SPEED(..., 0)`
  called once has no lasting effect (phase kept advancing at 1/5.83 per s). So a swing can pick the pose from
  the swing angle every frame.
- Arm IK: `SET_IK_TARGET(ped, part, 0, 0, x, y, z, 0, 100, 100)` every frame. Part 1 turns the head, 3 moves the
  left arm, 4 points the right arm at the world point, 2 had no visible effect (`data/screenshots/gta/ik_0..4.png`).
  With part 4 on the rope pivot Trevor reaches up along the rope while swinging
  (`data/screenshots/gta/swingik_20.png`, `swingik_23.png`).
- Dictionaries confirmed present with `DOES_ANIM_DICT_EXIST`: `skydive@base`, `skydive@freefall`,
  `skydive@parachute@`, `move_fall`, `move_jump`, `move_climb`, `swimming@base`, `missfbi1`, `ragdoll@human`,
  `nm@hands`, `mp_arresting`, `dead`, `veh@helicopter@rps@base`. Not present: `parachute@base`,
  `climb@climb_generic`.

### Custom clips (.ycd)

CUSTOM_YCD_SECTION

## (b) Vehicles, attachment, ped reactions

Scripts: `gta/harness/demo_vehicles.py` (log `data/gta/vehicles_demo.log`), `gta/harness/demo_peds.py`
(log `data/gta/peds_demo.log`).

### Impulses: `APPLY_FORCE_TO_ENTITY(e, 1 /*impulse*/, fx, fy, fz, 0,0,0, 0, false, true, massRelative, false, true)`

- Measured on vehicles in free fall (spawned 40 m up, so no ground or suspension contact in that step), velocity
  read one frame later and again after 0.1 s:
  - `massRelative=true`: the value is a velocity change (5 -> dv 5.000).
  - `massRelative=false`: dv = impulse / handling mass (10000 -> Sultan 7.142 m/s = 1400 kg, Mule 1.818 m/s =
    5500 kg).
  - In 13 of 32 trials the change was exactly half (2.500 instead of 5.000, Mule 0.909 instead of 1.818), still half
    0.1 s later, so the impulse itself was halved. The reported frame time does not predict it (half at dt 0.0167
    to 0.0169, full at 0.0161 to 0.0171). For a deterministic web-yank set the velocity directly
    (`GET_ENTITY_VELOCITY` + dv -> `SET_ENTITY_VELOCITY`) or check the result the next frame.
- An impulse on a ragdolled ped works the same way: mass-relative (8 toward Trevor, 4 up) gave dv
  (+0.5, -9.7, +5.3) and pulled the ped 5.3 m to Trevor's feet (`data/screenshots/gta/peds_yank.png`).

### Attaching to vehicles and helicopters

- Rigid: `ATTACH_ENTITY_TO_ENTITY(ped, heli, 0, 0.8, 0, -2.2, 0,0,0, false, false, false, true /*isPed*/, 2, true, 0)`;
  `IS_ENTITY_ATTACHED_TO_ENTITY`=1, distance held at 2.341 m (the offset length) for 4 s while the Maverick climbed
  and flew; clips still play while attached (`data/screenshots/gta/veh_heli_attached.png`).
  `DETACH_ENTITY(ped, true, true)` then `launch` with the ped's velocity gives a driven fall and a clean landing.
- Physical: plugin `rope_entity heli 0 0 -1 25` re-reads the pivot from `GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS`
  every frame. Trevor hung 25 m under a piloted Maverick (`TASK_HELI_MISSION`, mission 4) and swung behind it as it
  flew (distance 25.7 m at the end, `CAN_PED_RAGDOLL`=0 in all 533 rope frames; `veh_heli_rope_hang.png`,
  `veh_heli_rope_moving.png`). The rope is one-way: nothing pulls the helicopter.
- Car: `rope_entity car 0 -2.2 0.5 6` on an AI car (`TASK_VEHICLE_DRIVE_WANDER`) tows Trevor (up to 29.6 m/s), but he
  is dragged along the ground (origin 0.75 m above it) and the AI driver stopped after ~5 s. Towing needs a lift
  term or an attach offset above the road.
- Shape tests pass through traffic that GTA simulates as "dummy" vehicles (no collision); only nearby cars with real
  physics are hit (`data/gta/raycast_demo.log`). Web-attach to far traffic needs a test against the bounding box
  (`GET_MODEL_DIMENSIONS` + entity matrix).

### Ped reactions (all through natives, on spawned `a_m_y_business_01` peds with
`SET_BLOCKING_OF_NON_TEMPORARY_EVENTS`)

`GET_SCRIPT_TASK_STATUS(ped, joaat("SCRIPT_TASK_<NAME>"))` returns 1 (performing) for `TASK_HANDS_UP`,
`TASK_COWER`, `TASK_SMART_FLEE_PED` and `TASK_REACT_AND_FLEE_PED`; the two flee tasks also give
`IS_PED_FLEEING`=1 and the peds were 16 m and 9 m away after 2.5 s. `SET_PED_TO_RAGDOLL(ped, 4000, 4000, 0, ...)`
gives `IS_PED_RAGDOLL`=1. `TASK_PLAY_ANIM` on NPCs works (`IS_ENTITY_PLAYING_ANIM`=1). Screenshots
`data/screenshots/gta/peds_tasks.png`, `peds_yank.png`, `peds_flee.png`.

## (c) Findings from the host adapter sessions (2026-09-30)

- Pad: GTA reports stick and trigger axes as (|raw| - 0.25) / 0.75 (0.25 dead zone, linear rescale), the same
  for `GET_*_CONTROL_NORMAL` and `GET_*_CONTROL_UNBOUND_NORMAL`, measured on values injected with
  `SET_CONTROL_VALUE_NEXT_FRAME` (`gta/harness/padsweep.py`, session `host-20260930-201444/padsweep.csv`).
  `msm2host/input.cpp` inverts it.
- A velocity-driven non-ragdoll ped that hits a parked car at 20 m/s is stopped by GTA's collision but passes
  no momentum to the car (car stays at rest). A ragdolled ped thrown the same way rocks the car. A standing ped
  hit at 15 m/s is ragdolled by GTA itself.
- `APPLY_FORCE_TO_ENTITY` impulses on a parked vehicle are mostly absorbed by the tyres and the response is not
  linear in the impulse (Mule: 1000 kg m/s -> 0.02 m/s, 12000 -> 1.7 m/s); see docs/cross-game.md.
- During a traversal leap GTA registers `EVENT_SHOCKING_SEEN_WEIRD_PED` (eEventType 119) for the ped by itself;
  ambient peds watch (`TASK_SHOCKING_EVENT_WATCH`, task 80). Script-spawned peds did not react.
- Task ids (alloc8or eTaskType.txt): 80 shocking watch, 83 hurry away, 88 stop and stare, 89 nice-car picture
  (phone filming), 126 cower, 218 smart flee, 445 react and flee, 255/331/427 phone.

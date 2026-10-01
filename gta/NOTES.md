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

Proven by the anim workstream (docs/anim.md sections 1 and 4): generated `.ycd` files load in Enhanced
1.0.1158.13 and play on Trevor with `TASK_PLAY_ANIM` without modifying any game file.

- Loader: RageOpenV, built locally with our mingw patch (`anim/loader/build_rageopenv.sh`, the Enhanced
  `fiDevice` vtable has 48 slots; the resources are served by the game's own `fiDeviceRelative`). It mounts
  `~/Games/GTAV/newmods/` over `platform:/`, `common:/`, `dlcpacks:/` and allows OPEN (unencrypted) RPFs.
- Pack: `anim/pack.py install data/anim/ycd/trevorswing@*.ycd` writes `newmods/common/data/dlclist.xml` (the
  game's list plus `dlcpacks:/trevorswing/`), `newmods/dlcpacks/trevorswing/dlc.rpf` (setup2.xml, content.xml,
  `x64/anim/ingame/clip_trevorswing.rpf` with the ycds) and copies `RageOpenV.asi` + `.ini` next to the exe.
  `anim/pack.py remove` undoes it. **`gta/harness/boot.py` installs the pack on every boot**, so the host always
  has the clips (decision: RageOpenV and the pack stay installed whenever the host is used).
- Format: YCD resource version 46, written by `gta/ycdtool` (CodeWalker.Core). Tracks: 0 bone translation,
  1 bone rotation (x, y, z raw floats, w rebuilt, `QuatIndex` 3), 5/6 mover translation/rotation on bone 0 (our
  clips have none: the traversal moves the ped). Only `SKEL_ROOT` and IK/PH helpers carry translation.
- **Track-ordering rule: `BoneIds` must be sorted by (track, bone id)**, as in every stock clip. In skeleton order
  the game loads and plays the clip but silently drops some tracks (the web arm stayed down and the `SKEL_ROOT`
  translation was ignored); CodeWalker accepts either order. `anim/ycdxml.py` sorts them.
- Dictionaries (all 30 fps): `trevorswing@class` (the graph's baked classes, anim/bake_classes.py),
  `trevorswing@zip` web_zip_fwd (81 frames), `trevorswing@launch` webzip_tohandplant_fwd_short (11),
  `trevorswing@land` air_toland (14) / land_tocrouch (17).
- The clips keep the body offset relative to the MSM2 entity: the MSM2 origin is at the feet, the GTA ped origin
  about 1 m above them, so a swing pose shows the body up to about 1 m above the ped origin.

Runtime in the host (`gta/plugin/src/msm2host/anim.cpp`, docs/anim.md section 5):

- The dictionaries are requested at host init and every traversal frame until resident.
- Swing and every Jump / Fall state (SwingRelease, SwingJump, LaunchAir included): the ported hero graph's newest
  layer-0 instance plays as up to three baked grid clips of its class from `trevorswing@class`
  (TASK_SCRIPTED_ANIMATION with the graph's weights), crossfaded in over the instance's blend time and held at the
  instance's phase every frame. Jump and Fall get their class from SwingAnim::airEnter (HeroStateJump_OnEnter's
  request).
- One-shots on state changes, blended in over 0.25 s, running on time: Zip web_zip_fwd, LaunchPull
  webzip_tohandplant_fwd_short.
- air_toland: when falling and the ground is less than the clip length (0.47 s) away at the current speed; it holds
  until the next state. land_tocrouch: at the grounded handback. GTA locomotion takes over when it ends.
- A new anim task is forced to start on the frame it is requested (FORCE_PED_AI_AND_ANIMATION_UPDATE), so GTA's
  own pose never shows between two clips.

## (b) Vehicles, attachment, ped reactions

Scripts: `gta/harness/demo_peds.py` (log `data/gta/peds_demo.log`). The vehicle findings below came from the
pre-port plugin rope drive and `demo_vehicles.py`, both removed (log `data/gta/vehicles_demo.log`).

### Impulses: `APPLY_FORCE_TO_ENTITY(e, 1 /*impulse*/, fx, fy, fz, 0,0,0, 0, false, true, massRelative, false, true)`

- Measured on vehicles in free fall (spawned 40 m up, so no ground or suspension contact in that step), velocity
  read one frame later and again after 0.1 s:
  - `massRelative=true`: the value is a velocity change (5 -> dv 5.000).
  - `massRelative=false`: dv = impulse / handling mass (10000 -> Sultan 7.142 m/s = 1400 kg, Mule 1.818 m/s =
    5500 kg).
  - In 13 of 32 trials the change was exactly half (2.500 instead of 5.000, Mule 0.909 instead of 1.818), still half
    0.1 s later, so the impulse itself was halved. The reported frame time does not predict it (half at dt 0.0167
    to 0.0169, full at 0.0161 to 0.0171). For a deterministic web-yank set the velocity directly
    (`GET_ENTITY_VELOCITY` + dv -> `SET_ENTITY_VELOCITY`) or check the result the next frame. The time-warp flag
    (last argument) does not change it: 7/20 halved with it, 8/20 without (`impulse_halving.py`, session halve1).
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

## Mode switch entry: GTA ped -> MSM2 Jump/Fall -> Swing

MSM2 has no ground-to-swing transition. No ground state calls TransitionSwing (HTM +0x3b8, 0x1119d70). Idle and
Run leave the ground through TransitionGroundJump into HeroStateJump, or through TransitionFall into
HeroStateFall. The shared airborne CheckTransitions 0x12e8950 then starts the swing (docs/re/abilities/
ground-entry.md, docs/re/swing-state-machine.md "Airborne CheckTransitions"). The host follows the same path
(`msm2host/air.h`, `air.cpp`, `standin.cpp`):

1. GTA mode, on foot, not aiming and not ragdolled. The ped's position, velocity and facing seed the MSM2 side:
   - On the ground, `Traversal::ground` runs every frame: HTM input, mover and tracker update, then MSM2's ground
     jump check, then the HTM batch update and the tracker frame. With the stick out of the dead zone the check is
     Run's (vf45 0x1305920: RunJumpRequest, type 0, or 1 when sprinting), else Idle's (vf20 0x1363bf0, type 3).
     Both call the ported TransitionGroundJump 0x110f620 with flags 0x22 and window 0.2. Its request (A pressed)
     starts **HeroStateJump** with that data. GTA's own jump (INPUT_JUMP) is disabled on foot, and RT alone stays
     GTA's. Run's SprintJumpMomentum (+0x24c) is the ported motion-processor update (0x1309455) on GTA's step.
     STAND-INs: Idle or Run chosen by the stick, Run's sprint flag (+0x241) = the sprint action held, Run +0x144
     never 3, and the jump's anim request forced.
   - In the air, a fresh RT press (> 0.12) starts **HeroStateFall** with the GTA velocity unchanged.
2. Every airborne frame runs the ported CheckTransitions on a host `JumpLocal` (0x3a0) and the hero's
   `TransitionManager` (0xbc0): `AirCheckTransitions` 0x12e8950 for Jump, `FallCheckTransitions` 0x12d3260 for
   Fall. Its step 19b calls the ported `TransitionSwing` with the host `SwingStartEnv`, so the swing starts only
   when all of MSM2's own gates pass:
   - the state has settled (time in state > 0.2 s)
   - RT has been held > 0.12 for 0.05 s
   - the hero is at least 0.5 m above the ground (MoverStandard +0x440 = ground ray distance minus the 1 m ped
     origin offset)
   - the attach pick has a point
   - the rising-speed limit passes
3. The ported check also decides the landing: driver vf26 is the stand-in's ground probe (falling, ground within
   1.3 m) and vf28 Landing hands back to GTA.
4. A swing release or a swing jump goes back into an airborne state with jump type 0x11, and a point launch with
   type 0x12. A reswing goes through the same ported check.

Host choices (not MSM2 data):

- **swingHeld (+0x36d) = 0 at entry.** In MSM2 a swing trigger held from before the air state blocks
  TransitionSwing until it is released. Here the RT press is itself the mode-switch command, so the host clears the
  flag. Otherwise the player would have to press RT twice.
- TM +0x7d4 (the rising-speed limit is enabled above 0.1) is fed the left-stick magnitude. The field's meaning is
  unresolved; its other readers are the swing corner (needs >= 0.5) and the swing-jump data.
- Slots of abilities that are not ported return false: wall run, wall vault, wingsuit, web zip and yank,
  combat, pickup, ground jump, re-jump. The driver virtuals use the documented air-driver stubs (vf25 false,
  vf38 4, vf64/66/67/68 true).
- Air motion (HeroStateJumpLocal_Motion 0x12f0380, vf41 0x12eb300, Update 0x12f08d0) is ported and hosted
  (swing-host, 2026-10-01): one driver image per state from `tools/airtuning.py`, the tracker's fall speed update
  0xf34660 (terminal speed 55 growing toward 100). Differential test of the host answers: `tests/host/air_host`.

### Free fall into swing (roof jump, heli bail)

- **GTA's airtime counts as time in Fall.** The host counts how long GTA's ped has been falling (IS_PED_FALLING,
  IS_ENTITY_IN_AIR or parachute free fall). The MSM2 Fall state starts that long in the past (`Seed::airTime`,
  `AirDriver::begin(..., since)`). An RT press during a GTA fall therefore waits only for the 0.05 s hold, as a
  press during MSM2's own Fall does. MSM2 reference: `high_swings` has Jump at frame 93, Fall at 120 and Swing at
  130, about 2 frames after RT. In game (voice1), Legion drops of 31 m and 59 m swing 3 frames after the press.
- **Ragdoll hold.** With the mod enabled, GTA's ragdoll is held off (`SET_PED_CAN_RAGDOLL` false) while GTA's ped
  falls higher above the ground than GTA's own pre-impact ragdoll height (h = 4.86 + 0.093 v, see "Trevor's
  voice") plus 0.1 s of fall (`kHoldLead`). GTA ragdolls a falling Trevor on its own: 0.2 s into an 8-15 m drop,
  and at that height before impact on longer drops. Without the hold, a press would find a ragdoll instead of the
  animated fall pose the clips blend from. The hold removes only the early ragdoll of 8-15 m drops; GTA's fall
  task still screams (its trigger does not depend on the ragdoll). GTA decides the impact ragdoll once: in voice3 the hold ended on GTA's trigger
  frame (6.67 m, trigger 7.07 m), and the 45 m drop landed at 24 m/s with no ragdoll. Hence the lead.
- **GTA's fall task at entry.** At every entry from the air the host clears the ped's tasks (`CLEAR_PED_TASKS`).
  After the early ragdoll is refused (8-15 m drops), GTA's fall task keeps moving the ped and ignores
  SET_ENTITY_VELOCITY. In voice3 legion_short (14 m, RT 0.45 s in) Trevor kept falling at GTA's rate for 66
  frames while the stand-in rope commanded up to 63 m/s. On touching the ground that velocity was released and
  threw him 50 m up. With a parachute GTA turns a long fall into a skydive; IS_PED_ON_FOOT is false then, so the
  host also accepts parachute free fall, and the same clear ends the skydive task. While traversal is active,
  only a vehicle or death ends it.
- **Parachute pack.** The save's Trevor carries GADGET_PARACHUTE and REMOVE_WEAPON_FROM_PED /
  REMOVE_ALL_PED_WEAPONS do not take it (HAS_PED_GOT_WEAPON stays 1; the same calls remove a pistol). GTA shows
  the pack as ped component 8 (drawable 0 on foot, 3 while the parachute state is 0 or 3). In traversal mode the
  host puts component 8 back to its on-foot variation (sessions para3-20261001-180856, para4-20261001-181515, para5-20261001-181754).
- **Stand-in rope and collisions.** When GTA's collision moves the ped off the driven velocity (more than 4 m/s
  apart), the stand-in takes the measured velocity and the rope lengthens to the current distance instead of
  pulling back. In legion_short the fixed length built an inward pull of l minus length divided by 5 dt each
  frame.
- **Speed continuity.** At the mode switch the speed carries over: 9.42 then 10.0 m/s, and 16.6 then 17.2 m/s. The
  first Fall frames add MSM2's 27 m/s² instead of GTA's 9.8. The hitch in voice1 was one frame after the attach:
  the stand-in rope removed the whole outward radial velocity at once (6.2 and 10.9 m/s in one frame, against
  0.24 m/s in MSM2). The stand-in line now catches over 0.3 s (`kCatchTime`) until port-swing's swing start
  replaces it.

- **MSM2 references and the terminal-speed run (voice8, `fall_compare.py`).** MSM2's falls into swing in the test
  set: `fall_rt170` (Miles' rooftop drop, RT at 42.5 m/s down, swing 8 frames later) and `high_swings` (Peter,
  RT at 7.8 m/s, swing 2-3 frames later). In `fall_rt100` and `fall_rt130` (RT at 8.2 and 22 m/s) MSM2 does not
  swing on the press (air dive, then wall run). At 42.5 m/s MSM2's swing start turns the velocity in one frame by
  19.3 m/s, speed 46.2 to 41.4. GTA's fall reaches 31.4 m/s at most (terminal run: 300 m drop, RT 60 m above the
  ground), so it cannot match 42.5. Each GTA run is paired with the MSM2 reference nearest in fall speed at the
  press. voice8: press to swing 1-3 frames (roof_jump 16), 0 ragdoll frames; terminal 31.4 m/s, 3 frames, against
  fall_rt170 (`fall_terminal.mp4`).

## Trevor's voice (falls, landings, near misses)

Tools: `gta/harness/speech_probe.py` (renders plus native falls, GTA's audio stream recorded with
`gta/harness/audio.py`) and `speech_analyze.py`. Clips of every speech window go to `<session>/speech_clips/`.

- **Lines.** Trevor's fall lines are in his pain voice `WAVELOAD_PAIN_TREVOR`: HIGH_FALL (5 variations),
  SUPER_HIGH_FALL (3), DEATH_HIGH_LONG (7), DEATH_HIGH_MEDIUM (5). His ambient voice `TREVOR_NORMAL` has
  NEAR_MISS_VEHICLE (5), GET_UP_FROM_FALL (6), GENERIC_SHOCKED_HIGH and GENERIC_FRIGHTENED_HIGH. Names are from
  DurtyFree speeches.json, copy in ~/Games/tools/gta-data.
- **What plays (voice1 renders on Trevor).**
  - `PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE(ped, "HIGH_FALL", "WAVELOAD_PAIN_TREVOR", "SPEECH_PARAMS_FORCE",
    0)` plays: IS_ANY_SPEECH_PLAYING for 3.4 s, audible. SUPER_HIGH_FALL: 4.5 s.
  - DOES_CONTEXT_EXIST_FOR_THIS_PED is 0 for the pain-voice contexts and 1 for the TREVOR_NORMAL ones.
  - PLAY_PAIN 0-2, 4-7, 11 and 12 are silent. 8 (on fire) and 10 play and set the speech flag. 3 and 9 are audible
    without the flag.
  - STOP_CURRENT_PLAYING_SPEECH at 0.35 s clears the flag at once.
- **When GTA speaks (native falls on the LSIA tarmac, no mod; sessions voice1 and voice2).** The speech flag
  comes on exactly one frame after GTA ragdolls Trevor. Audio lag after the fix: 0.18 s.

  | drop | GTA | line (length; fingerprint) |
  |---|---|---|
  | 2 m | nothing | none |
  | 3, 4, 5, 6 m | no ragdoll | 23-24 frames, starting 2-4 frames after landing; matches no render |
  | 8, 10, 12, 15 m | ragdoll and line 12 frames (0.2 s) into the fall | ends 25-35 frames after impact, while the renders run 2.6-3.4 s; best matches HIGH_FALL (10 m, 12 m) |
  | 20, 25, 30, 45, 60, 100 m, 250 m heli bail, 400 m skydive | nothing in the air; ragdoll and line 15-22 frames before impact | 0.8-1.2 s (2.5 s at 100 m), plays past impact; best match DEATH_HIGH_MEDIUM (100 m), whose renders run 0.5-1.2 s |

  The height above the ground at the pre-impact ragdoll fits h = 4.86 m + 0.093 s x fall speed (8 falls, 18-34
  m/s, residuals within 0.6 m). That fits better than a fixed time to impact (0.25-0.37 s). The exact trigger,
  the line chosen and the cut: see gta-re's rules below.
- **GTA's rules (gta-re, `docs/re-gta/speech.md`, from the code).** These replace the rules above, which were
  measured from the outside:
  - The fall scream is a pain sound, not ambient speech. GTA's fall task requests pain type 1 11 frames after vz
    passes -1 m/s while the root is more than 8.0 m above the ground. Inside the pain code GTA picks HIGH_FALL
    (drop 3-15 m) or SUPER_HIGH_FALL (15 m or more, or no ground). This does not depend on the ragdoll.
  - Landing from 2.7 m or more: pain type 31 (MELEE_SMALL_GRUNT) 2-9 frames after touchdown, with an interrupt flag
    that ends the scream within a frame.
  - Screams leave the speech slots empty, so IS_ANY_SPEECH_PLAYING (the `speech_any` column) does not see them.
    The lines it saw in voice1/voice2 were GTA's ragdoll code, not the fall task. The plugin CSV now has a `pain`
    column: a pain sound slot on the speech entity is in use ([ped+0x10e0]+0x240..0x270).
  - PLAY_PAIN 1 on the ground is silent because GTA finds a drop under 3 m; in the air it screams. So the silent
    PLAY_PAIN results above say nothing about falls.
  - Drops from rest of about 18 m and more go into skydive: no scream, no landing grunt.
  - GTA has no on-foot near-miss line for the player. The driving one: NEAR_MISS_VEHICLE at 20 m/s or more, said
    with probability 0.15.
- **GTA's skydive state cuts PLAY_PAIN screams (voice6, pain1).** Dropped from rest above about 18 m, GTA puts
  Trevor in skydive (GET_PED_PARACHUTE_STATE 0, IS_PED_FALLING 0). It does so even while the traversal drives
  him (trav_drop_30m: 3 frames after entry), and the state stays through swings and releases. In that state a
  `PLAY_PAIN(ped, 1)` scream plays for 1 frame. pain1 (`pain_skydive.py`, 60 m drops): 1 frame with nothing
  else, after CLEAR_PED_TASKS and after CLEAR_PED_TASKS_IMMEDIATELY (the parachute state stays 0); the same call
  during a 14 m fall task (parachute state -1, falling 1) runs 113 frames. So the host does not go through the
  pain request. It makes the call GTA's pain code ends in: Say(HIGH_FALL or SUPER_HIGH_FALL,
  SPEECH_PARAMS_FORCE, WAVELOAD_PAIN_TREVOR) = `PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE`, with GTA's line choice.
  In voice6 the `pain` and `speech_any` columns switched on the same frames for every pain sound.
- **Host (`msm2host/voice.cpp`).** One fall tracker covers GTA's fall (mod enabled), the mode switch and the
  traversal's fall. The host speaks only while the traversal drives Trevor; in GTA mode GTA's fall task screams
  itself and the tracker only notes that it did, so an entry mid-fall does not scream twice. After GTA's skydive,
  which has no scream, the traversal screams on its first frame.
  - scream: 11 frames after vz passes -1 m/s when more than 8 m above the ground, once per fall: HIGH_FALL, or
    SUPER_HIGH_FALL when 15 m or more above the ground, through
    `PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE(ped, line, "WAVELOAD_PAIN_TREVOR", "SPEECH_PARAMS_FORCE", 0)`. A web
    release starts a new fall.
  - web attach: STOP_CURRENT_PLAYING_SPEECH if GTA or the host screamed in this fall (GTA's landing interrupt is
    the nearest GTA behaviour).
  - landing from 2.7 m or more: 2 frames later STOP_CURRENT_PLAYING_SPEECH and `PLAY_PAIN(ped, 31)`.
  - GTA's pain audio is off from entry (or from the end of a GTA scream playing then) to exit. GTA's fall task keeps requesting
    its scream during traversal (in voice4 it replayed the frame after the attach cut), and its impact watcher
    says DEATH_HIGH_SHORT about 1 s after a scream if Trevor stops falling without landing.
  - near miss: NEAR_MISS_VEHICLE with GTA's driving rule (20 m/s relative speed, p = 0.15) for a vehicle passing
    within 1 m of the traversal without touching.
- **In game (voice7, `fall_voice.py`, clips in `<session>/speech_clips/`, levels against the -31 dBFS street
  background).**
  - Every host scream plays until the web attach (stopped on the attach frame) or the landing grunt (2 frames
    after touchdown; the grunt starts the next frame). Scream clips -22 to -27 dBFS for 1.0-1.5 s.
  - legion_short (14 m, RT 0.52 s in): GTA's own fall-task scream from fall frame 20, stopped on the attach
    frame 39, silent after.
  - legion_drop, legion_high, roof_jump, heli_bail (GTA in skydive before the press, so no GTA scream): host
    SUPER_HIGH_FALL on the first traversal frame, stopped by the attach 3 frames later (17 on roof_jump); after
    the release a new SUPER_HIGH_FALL 11 frames into the descent, cut by the landing grunt.
  - trav_drop_6m: no scream (7.8 m up at the check), grunt. trav_drop_14m: SUPER_HIGH_FALL (15.3 m up at the
    check, 86 frames), grunt. trav_drop_30m: SUPER_HIGH_FALL (79 frames), grunt, and a second 22-frame pain sound
    100 frames after landing from GTA (also in voice6).
  - gta_drop_12m (mod on, no press): GTA's scream 79 frames, to landing; gta_drop_45m: GTA's impact ragdoll line
    at 6.32 m. The host says nothing in GTA mode.
  - fall_compare: press to swing 2-3 frames (roof_jump 17: the run-off takes that long to fall below the roof
    edge), 0 ragdoll frames, max_dv_attach 0.79-1.51 m/s against MSM2's 0.51.
- **In game with the earlier measured rules (voice5, `fall_voice.py`, clips in `<session>/speech_clips/`).**
  - legion_short (14 m, RT 0.45 s in): HIGH_FALL 12 frames after takeoff, cut by the web attach on frame 41, silent
    after that.
  - legion_drop: HIGH_FALL 25 frames after the swing release, at 13.8 m (the release apex starts a new fall).
  - legion_high: DEATH_HIGH_MEDIUM at 8.03 m, 34.1 m/s (fit 8.03 m). heli_bail: at 3.56 m, late (the height probe
    and the landing surface differ there; not investigated).
  - roof_jump: HIGH_FALL after the release, then DEATH_HIGH_MEDIUM once Trevor went over the roof edge (a
    moment of rising speed started a new fall, as in GTA).
  - gta_drop_12m (mod on, no press): HIGH_FALL 12 frames after takeoff, cut 30 frames after landing.
  - gta_drop_45m (mod on, no press): GTA's own impact ragdoll at 6.94 m and its line the next frame (native:
    6.72 m).
- **In game (voice2, mod enabled, no press).**
  - 12 m drop: the host line at fall frame 11 (GTA native: frame 13); no ragdoll; cut 23 frames after landing.
  - 45 m drop: the long line at 7.07 m up (GTA native: 6.37 m, frame 169; here frame 170). The hold then still
    ran to 3 m and GTA's impact ragdoll was lost. The hold now ends at GTA's impact height.

## Oracle shots (for engine-world)

`gta/harness/oracle_shots.py`, session cal1-20260930-233505: 132 PNGs, 1920x1080, in
`data/gta/oracle_shots/<camera>/<HHMM>_<WEATHER>.png`. Index: `data/gta/oracle_shots/oracle_shots.json`.
- Cameras: the 11 in `engine/tools/cameras.txt` (7 `persp_*` renders, 4 `gta_*` screenshot views). Each is placed
  with `oracle_cam look eye target vfov` (scripted camera, rotation order 2). The JSON keeps the rotation set and
  the camera GTA reports rendering (coord, rot, fov, near 0.15, far 800) plus the load-scene result.
- Times 08:00, 13:00, 19:30, 23:00 by weathers EXTRASUNNY, OVERCAST, RAIN. The clock is frozen, and each shot
  records the clock read back before and after capture (all 132 match) and the weather hash (one per weather).
- The world is static (`freeze 1`): no ambient peds or vehicles within 3 km of the player and the camera, no wind,
  the player hidden. HUD and radar are off. 90 settle frames after each time or weather change.
- Rotation convention: pitch, roll, yaw in degrees; forward = (-sin yaw cos pitch, cos yaw cos pitch, sin pitch);
  fov is vertical.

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

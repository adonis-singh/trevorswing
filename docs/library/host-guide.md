# Writing a host for the MSM2 traversal library

A host is the code that puts the library (`include/msm2trav.h`, spec `docs/library/api-spec.md`) into a game. The
worked example throughout is the GTA V host (`gta/plugin/src/msm2host/host.cpp` and the GTA files beside it, ScriptHookV
natives), with the offline host `tse_game` (`engine/src/game/game.cpp`, no game at all) as the smallest complete
one. Each section says what the host must do, then how GTA does it and why.

## 1. What a host does

| Job | API | GTA host |
|---|---|---|
| Answer collision queries | `msm2t_world` callbacks | `GtaWorld`: its own mirror of GTA's static collision (engine cache) + GTA shape tests and boxes for vehicles |
| Provide level data | `.tsvol`, `.tslp` at create | generated offline from GTA's geometry (volumes/) |
| List entities | `msm2t_frame_in.entities` | every vehicle within 150 m (`GtaWorld::beginFrame`) |
| Feed time and pad | `dt`, `input_dt`, `msm2t_pad` | `GET_FRAME_TIME` through MSM2's frame clock; pad from CControl before GTA's dead zone |
| Say when it may take over | `MSM2T_HOST_READY` / `GROUNDED` | on foot, not ragdolled, no switch, inside the covered map |
| Take the character | on `MSM2T_OUT_ENTERED` | freeze the ped, player control off, ragdoll off, clear tasks, scripted camera |
| Apply the output | `out.pos`, `up`, `front`, camera, fov | coords + velocity + quaternion on the ped; `SET_CAM_*` |
| Animate | `out.layers` or `msm2t_pose` | baked, retargeted clips through GTA's scripted animation tasks |
| Draw webs and wings | `msm2t_webs`, `msm2t_web_mesh`, `msm2t_wings` | `DRAW_POLY` triangles |
| Hand back | on `MSM2T_OUT_HANDBACK_*` | thaw, control on, velocity, locomotion state, held clip, camera ease |
| React | `out.pushes`, `out.events`, rumble | vehicle impulses; GTA's own voice lines; no rumble |
| Survive errors | statuses | live play: hand back, `msm2t_reset`, 3 s pause |

## 2. The smallest host

`tse_game` is a host with a stand-in ped, a fixed follow camera and the engine's copy of GTA's collision. Its frame
(`Game::step`) in API terms:

```c
msm2t_clock_init(&clock);
msm2t_create(&cfg, &ctx);                       /* cfg.world = callbacks over the host's collision */
for (;;) {
    in.dt = msm2t_clock_step(&clock, interval);
    in.input_dt = interval;
    in.pad = read_xinput();                     /* raw: no dead zone */
    in.host = (on_foot && inside_world ? MSM2T_HOST_READY : 0) | (grounded ? MSM2T_HOST_GROUNDED : 0);
    in.host_pos = feet_msm2(); in.host_vel = vel_msm2(); in.host_forward = facing_msm2();
    in.camera = shown_camera_msm2(); in.fov = shown_fov_msm2();
    in.entities = nearby; in.entity_count = n; in.request = MSM2T_REQUEST_NONE;
    if (msm2t_step(ctx, &in, &out) != MSM2T_OK) { fatal_handback(); continue; }
    if (out.handover & MSM2T_OUT_ENTERED) take_character();
    if (out.active || out.handover) { place(out.pos, out.up, out.front); set_camera(out.camera, out.fov); animate(&out); }
    if (out.handover & (MSM2T_OUT_HANDBACK_HOST | MSM2T_OUT_HANDBACK_STATE))
        hand_back(out.vel, out.camera, out.handback_blend);
    msm2t_webs(ctx, &hands_where_drawn, &ropes, &nropes);
    draw_ropes(ropes, nropes);                  /* or msm2t_web_mesh */
    run_own_frame();
}
```

Bring a new host up in this order; each step has a check (section 8):

1. Collision callbacks and the surface table, checked against the reference world (8.3).
2. `.tsvol` and `.tslp` for one area (section 6).
3. An offline run of recorded pad scripts over that area, without the game (the tse_game pattern).
4. In game: take the character, place it, camera. No animation yet (a T-pose that swings is the right first sight).
5. Hand-back, then animation, then webs and wings.
6. Side-by-side against MSM2 and the feel checks (8.4, 8.5).

## 3. Taking the character

Rule: while active, the library is the only thing that moves the character. The host's physics, AI, scripts and
animation tasks must not move or re-pose it.

GTA (`Host::enter`), each step with the bug it fixed:

- `FREEZE_ENTITY_POSITION(ped, true)`: a frozen ped is kinematic with collision kept. Dynamic, GTA's physics pushed the
  ped 0.5-1.3 m off the commanded position on 342 of 606 hosted rows of corners_turns_perch, and started its own fall
  task under the hosted air states, whose landing and stumble ran on after the hand-back.
- `SET_PLAYER_CONTROL(false, flags)` with SPC_LEAVE_CAMERA_CONTROL_ON, ALLOW_PLAYER_DAMAGE,
  DONT_STOP_OTHER_CARS_AROUND_PLAYER, PREVENT_EVERYBODY_BACKOFF, ALLOW_PAD_SHAKE: a frozen ped looks like an idle player
  to GTA's story scripts, and the drunk script replaced the host's clip task with its own (Trevor stood mid-air until
  the next clip). With control off the scripts leave him alone; the flags keep camera, damage, traffic and pedestrians.
- `CLEAR_PED_TASKS`: GTA's skydive, high-fall and on-foot tasks override `SET_ENTITY_VELOCITY`.
- Ragdoll off (`SET_PED_CAN_RAGDOLL`, `..._FROM_PLAYER_IMPACT`, `RAGDOLL_ON_COLLISION`).
- A scripted camera created at the camera GTA rendered, with GTA's FOV; the library's entry blends from it.
- `DISABLE_ALL_CONTROL_ACTIONS` and `STOP_CONTROL_SHAKE` every active frame.

Every active frame: `SET_ENTITY_COORDS_NO_OFFSET(ped, pos + 1 m up, keepTasks, keepIK)` (keepTasks 0 flushed the clip
task), `SET_ENTITY_VELOCITY(out.vel)`, `SET_ENTITY_QUATERNION` from `front` and `up`, `SET_CAM_COORD / ROT / FOV`. GTA
draws the ped where the set put it and moves it by its velocity only after drawing, so the next frame's drift is
measured (`Frame::drift`) but never fed back.

In host mode the GTA host also: disables GTA's aim, attack, jump and melee actions on foot inside the covered area (RT,
LT, A and X are MSM2's there); holds GTA's early ragdoll off during high falls above GTA's own pre-impact ragdoll
height (`4.86 + 0.093 * fall speed` m, fitted on 8 native falls) so an RT press always finds an animated fall pose to
blend the swing from; restores Trevor's parachute pack component; reports not ready during a character switch.

## 4. Input before dead zones

The library wants the XInput state (`msm2t_pad`). MSM2 applies its own radial dead zone; a dead zone the host applied
first changes the motion (GTA's per-axis 0.25 dead zone zeroed a light steer while pulling back).

GTA (`msm2host/input.cpp`): the host reads the player's CControl `rage::ioValue` array directly (`.data 0x3d7ec30`,
values from +0x9fe0, 0x48 bytes each: value x scale, before `ioValue::GetNorm`'s dead zone) for the sticks (actions
30/31 move, 1/2 look; UD negated), RT (24, INPUT_ATTACK) and LT (25, INPUT_AIM); the buttons through
`IS_DISABLED_CONTROL_PRESSED` on the frontend actions bound to the physical buttons (A 201, B 202, X 203, Y 204, LB 205,
RB 206, LS 209, RS 210, dpad 172-175, Start 199, Back 217) so they read while the host disables GTA's use of them.
GTA keeps XInput's high byte of each axis, so the host's sticks have 8-bit resolution; the library converts its floats
back to XInput ranges (`rawPad`). A host with real XInput or SDL access passes the device state directly.

## 5. Animation

Pick one output (api-spec.md 4.4).

### 5.1 Baked clips (what GTA does)

Offline, per hero and per target skeleton:

1. `anim/graph_data.py` extracts the hero graph from the user's MSM2 install (`<hero>.tsag`); `anim/swing_anim_list.py`
   the swing animation list.
2. `anim/retarget.py`: MSM2 clips (peter_spiderman, Y up) onto the target skeleton (GTA player_two, Z up) through a bone
   map (`anim/bonemap.tsv`): source FK to world rotations, the target rest with its root identity, a rest alignment Q
   per bone (aim and side vectors), transfer `target = source * source_rest^-1 * Q * target_rest`, the root translation
   scaled by leg length (Trevor: 0.9507), left-hand clips mirrored from the right-hand source.
3. `anim/bake_classes.py`: every hero-graph class the host plays is evaluated from its root over its duration on a grid
   of its variables (Y: Lean or Aim_Vertical; X: Twist, Swing_Angle, Flop, WallRun_Angle, Perch_Grip, Aim_Horizontal,
   Direction_Pitch or the mirror select) into one clip per grid point and variant, plus `<hero>_clips.tsv`, which the
   library reads to name `out.layers` clips.
4. `anim/pack.py` installs the dictionaries in GTA (an OPEN RPF DLC pack mounted by RageOpenV; no game file changed).

Per frame the host plays `out.layers`: each layer's three clips at its weights and phase, the layers blended by their
entry weights, a new handle started as a new request over `blend_in`. GTA's `AnimDriver` + `GtaClipSink`: up to three
clips go into the three priorities of one `TASK_SCRIPTED_ANIMATION`, held at the graph's shares and phases every frame
(crossfades and cuts are the graph's); more clips (a crossfade between two grid blends) start the newest instance's
blend as a new task over the playing one. The checks hold it to: a clip playing on at least 90 % of traversal frames, no
run of more than 3 frames asking for a clip the game does not play, root yaw at most 60 deg per frame.

### 5.2 Runtime pose

`msm2t_pose` each frame, retargeted per frame by the host's own retargeter onto its skeleton (or drawn directly with
MSM2's model, as tse_game draws the native hero and suit). No bake step, and IK (the wall crawl's) is included. The
retarget must be as faithful as the offline one (rest alignment, leg-length root scale).

### 5.3 Hand locators

`msm2t_webs` needs where the host drew the hands' web locators. tse_game reads MSM2's own locators from the pose
(`igLoc_LF_webStart`, `_gunAttach`, `_webAttach`, and RT_). GTA uses fixed offsets in Trevor's hand bones (SKEL_L_Hand
18905, SKEL_R_Hand 57005): MSM2's locators at rest expressed in the wrist frame through retarget.py's rest alignment,
times the leg scale (`kLocators`, host.cpp), read back with `GET_PED_BONE_COORDS`.

### 5.4 Hand-back animation

On a settled hand-back from MSM2's Idle/Run (`MSM2T_OUT_SETTLED`) the GTA host forces GTA's motion state nearest the hero's horizontal speed
(Trevor walk 1.85, run 4.65, sprint 6.39 m/s; midpoints between them), holds the graph's heaviest clip at its phase as a
single clip, and blends it out over `handback_blend` once GTA reports it playing (it must start within 5 frames, else
error: blending out a clip that had not started moved the pelvis 0.28 m and turned it 44 deg in one frame). Any other
hand-back stops the clip.

## 6. World data

### 6.1 Collision for the callbacks

The callbacks must be synchronous, exact against the host's geometry, and cover rays, sphere/capsule/convex casts and
closest-point overlaps with per-primitive surfaces (api-spec.md section 5). Most engines' script APIs give less.

GTA gives an asynchronous LOS probe answered a frame late, no synchronous capsule cast, no closest points, and its map
probe let a 30 m/s fall go through the street. So the GTA host answers from its own mirror of GTA's static collision:
the engine cache (`collision.tsc`, `world.tsc`, built by the engine importer from the user's GTA files), a BVH per bound
and over instances (`tse::CollisionWorld`), streamed as 1.5 km squares built on a worker thread (0.5-0.65 s, ~0.4 GB,
3-3.7 M primitives downtown), rebuilt when the ped is 300 m from the square's centre; the hero is kept 60 m inside the
built square (`covers`), and leaving it hands back ("uncovered"). Vehicles come from GTA: the LOS shape test for those
with collision, `MSM2T_ENTITY_BOX_HITS` boxes for dummy traffic. The same `EngineWorld` answers serve tse_game, so the
offline host and the game host see identical static geometry.

A new host either has an engine query layer that meets the contract (then the callbacks are thin) or builds such a
mirror from its geometry. The surface table (api-spec.md 5.4) is decided per material: GTA's is `kGtaMaterials` in
`engine/src/traversal/engine_world.cpp` (213 GTA materials to PhysicsAVMaterials entries and the five classes).

### 6.2 Swing volumes (.tsvol)

MSM2 finds swing points by attaching to the faces of baked SwingVolumes boxes; a level without them has nothing to
swing from. The GTA pipeline (`volumes/`):

1. Extract the geometry (CodeWalker, `volumes/cwextract`): collision heightmap at 1 m, entities.
2. `tiers.py`: building tiers from the heightmap.
3. `gen_volumes_v1.py`: volumes by the conventions measured on MSM2's baked Midtown volumes
   (`volumes/MSM2_CONVENTIONS.md`): 0.4 m facade panels per facade run of a tier, outer face on the wall, from 1 m below
   the street to the tier roof (flag +Z face only), rooftop stages, props; split above a maximum width.
4. `runtime.py` writes the `.tsvol` in MSM2 space with the transform in its header; `merge_world.py` merges areas.

### 6.3 Ledge paths (.tslp)

Perches, point launches, beams and the zip's points need MSM2 LedgePaths. `candidates.py` finds roof edges, pole and
light perches, props and railings; `gen_ledgepaths.py` turns them into MSM2 ledge-path records with the header values
of the dominant baked Midtown combination per kind (`volumes/MSM2_LEDGEPATHS.md`; roof edges PerchType 3, InteractType
1, flags 0xed), snapping each segment onto the edge it marks with the probe that measured MSM2's placement (edge 0.1 m
outside). The `.tslp` embeds the same paths as an MSM2 LedgePaths DAT1 body.

The generators read GTA formats; the conventions documents and the output formats are game-independent. A new host
writes the extraction step for its game and reuses the rules.

## 7. Camera, hand-back, the rest

- Camera takeover: the host shows `out.camera` with `out.fov` while active (GTA: a scripted camera,
  `RENDER_SCRIPT_CAMS`). Convert the FOV (MSM2's is horizontal at 16:9).
- Camera hand-back: MSM2 has none. GTA sets its gameplay camera's relative heading to the traversal camera's and its
  relative pitch (relative to GTA's current pitch bias, read from memory), then eases from the last traversal camera to
  its own over 1 s. The feel checks fail any camera cut at a hand-over or hand-back.
- When GTA gets the ped back (Phase 1 policy since 2026-10-06, AGENTS.md; docs/log/claude-ground.md): on foot with
  fists Trevor is always in MSM2 mode. At once (any state) for death (`IS_PED_DEAD_OR_DYING`, or not
  `IS_PLAYER_PLAYING`), arrest (`IS_PLAYER_BEING_ARRESTED`), a vehicle (`IS_PED_IN_ANY_VEHICLE` with getting in,
  `IS_PED_GETTING_INTO_A_VEHICLE`), a switch, a cutscene, another character, and on leaving the covered map. From a
  settled Idle/Run for a weapon in hand (`GET_SELECTED_PED_WEAPON`), the phone (`IS_PED_RUNNING_MOBILE_PHONE_TASK`), and
  the pad intents GTA's control would have acted on (player control is off while hosted): LB (the weapon wheel opens
  while it is held), D-pad down (character wheel), D-pad up (phone) and Y within 3 m of a vehicle's box (enter); the
  last two are pressed again on GTA's controls after the hand-back (released for a frame, then held for 5). MSM2 mode
  comes back once none of these hold, the player has control and GTA's rendered camera is within 15 m of the ped.
  Water: when the MSM2 code asks for HeroStateSwim or HeroStateWaterSkid (`MSM2T_OUT_HANDBACK_STATE`) GTA swims, and the
  host keeps `MSM2T_HOST_READY` clear until the ped is out of the water.
- Character hand-back (`Host::exit`): thaw, player control on, ragdoll on, `SET_ENTITY_VELOCITY(out.vel)`; the
  animation of 5.4. MSM2-mode landings never reach GTA's fall: no GTA fall damage, stumble or ragdoll.
- Entities: GTA's vehicles go in `entities` every frame; `out.pushes` become GTA impulses (`crossgame.h`: 80 kg x the
  approach speed along the normal, gain 9 at half the lever arm, calibrated against GTA's own ragdoll-vs-vehicle
  impacts). Peds need nothing: GTA ragdolls them itself.
- Voice and sound: GTA's own lines under GTA's own rules (`voice.h`: scream after vz passes -1 m/s more than a height
  above ground, HIGH_FALL / SUPER_HIGH_FALL by drop, landing grunt, near-miss lines), driven by `MSM2T_OUT_FREE_FALL`,
  `LINE` and the landing; GTA's pain audio off while active. MSM2's own sounds would come from `out.events`.
- Errors (live play): on any status the GTA host hands back, calls reset, pauses its entries for 3 s, shows the player
  the error and appends it to `play_fatals.txt`. Harness sessions abort instead, so a failure is never hidden in a test.

## 8. Verification kit

Exactness of the MSM2 code itself is proven once, independent of hosts (8.1, 8.2). A new host proves that it feeds and
answers the library correctly (8.3) and that the result feels like MSM2 (8.4, 8.5).

### 8.1 Reference recordings

`harness/msm2.py` runs MSM2 under Proton with the hook DLL (`harness/hook`), which records every call of the hooked
functions with their inputs and outputs (`rec.bin`, `harness/RECORDING_FORMAT.md`; 57 specs, 2788 hooks), the pad
script, frame clock and video. The test set (`tests/testset.txt`, today `testset.1005-0709`: 34 sessions, 19 Miles and
15 Peter, 75,610 frames, 215 GB) is recorded by `harness/record_testset.py`; pad scripts are in `harness/pads`.
Recordings contain game memory and video: they stay private.

### 8.2 Port exactness (host-independent)

- Differential tests (`tests/`): each ported function replayed on the recorded inputs of every test-set session, its
  outputs compared bit for bit. Run 15: 76.3 billion checks, 497 mismatches, 182 tests passing on every session.
- Executable oracles (316 files named `*oracle*`): `tests/math/pe.cpp` maps `Spider-Man2.exe` and runs the original
  function natively on the same random inputs as the port.
- Host answers (`tests/host`, 27 host tests): `answer_diff` compares the answers a host logged (`config.answers_log`)
  with the inputs MSM2 recorded for the same calls on the same pad script; `camhost` checks each camera answer against
  the recorded game.

### 8.3 World conformance (each new host)

`engine/tests/world_queries_host_test.cpp` is the model: it fires random queries (presets, hit limits 1 and 8) at 2000
places and compares two answerers record by record (16,000 query sets, 0 differences). For a new host the kit is (to
build in the split, split-plan.md step 8): export a test scene's triangles with their surfaces from the host, build the
reference `CollisionWorld` over the same triangles, fire the same random rays, sweeps, capsule and convex casts and
overlaps through the host's callbacks and through the reference, compare hits (entity, surface exactly; distance,
position, normal within float tolerance). This catches winding, normal direction, start-inside and mask mistakes before
any swinging.

### 8.4 Side-by-side

1. `gta/harness/sbs_spot.py` places the MSM2 hero path of a recording onto the host's 1 m collision heightmap: every
   flat roof cell, 64 headings, checked every third frame (ground states on ground, air states with nothing within 2 m,
   walls where MSM2 had walls, attach points reachable, perch targets of the right ledge kind). The best spots are
   replayed offline (tse_game) and compared with the MSM2 path.
2. `gta/harness/sbs_host.py run` plays the same pad script in the host at that spot (scripted entry, recorded dt and
   InitAnim generator states); `render` makes the video: real MSM2 left, the host right.
3. `gta/harness/sbs_diff.py`: channel by channel (position offsets, velocity, state, camera ...), the first script frame
   each leaves its tolerance. A side-by-side is shown only if its channels pass before the documented split.
4. `harness/sidebyside.py`: the 3D comparison view of a recording against any port track.

Configs: `gta/harness/sbs/*.json` (32 today: high swings, corners and turns, charge jump, fall and landing, air tricks,
perch variants ...).

### 8.5 Feel checks

`gta/harness/feelcheck.py` with MSM2's own limits (`gta/harness/msm2limits.py`, the largest value over every
reference): on traversal frames a clip plays on at least 90 % (read one frame late), no clip drop longer than 3 rows,
root yaw at most 60 deg per frame, in a swing the body faces off the velocity no more than MSM2's actor in that class
and phase, per-frame camera offset and view-direction steps no larger than MSM2's in that state, no camera cut at a
state change, hand-over or hand-back, no host fall / ragdoll within 2 s after a hosted landing, fall voice only in falls.
Every render carries a contact sheet that someone has looked at.

### 8.6 How a new host proves it matches

1. 8.2 passes on the library build the host links (the library's own CI; the host changes nothing there).
2. 8.3 passes: the host's callbacks answer like the reference on the host's geometry.
3. Offline replay of the test-set pad scripts over the host's geometry exported to the reference format gives the same
   output as the host in game (the host's integration adds nothing).
4. Side-by-sides at spots sbs_spot finds in the host's world pass sbs_diff before the split and the feel checks.
5. The user accepts the side-by-side (AGENTS.md "Feel acceptance").

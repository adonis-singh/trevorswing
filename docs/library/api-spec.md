# MSM2 traversal library: API spec

The ported Marvel's Spider-Man 2 traversal (swing, zip, point launch, perch, wall run, wall crawl, web wings, air
tricks, dodges, the swing kick, MSM2's ground states), its camera and its animation graph, packaged as one library
with a plain C API, so a host for any game can be written without touching the MSM2 code.

Status: design. Nothing here is built yet. The header is `include/msm2trav.h` (compiles standalone as C99 and C++20 with
clang, gcc and mingw-gcc at `-Wall -Wextra -Wpedantic -Werror`). The refactor that produces the library from today's
code is `docs/library/split-plan.md`; it starts after Phase 1 (PENDING.md, "After Phase 1"). How to write a host:
`docs/library/host-guide.md`.

Every rule below is taken from what the code does today: the interface between the ported code and its hosts is
`gta/plugin/src/msm2host/traversal.h` (`Traversal`, `World`, `Pad`, `Seed`, `Observed`, `Output`), driven by the GTA host
(`host.cpp`) and the offline host (`engine/src/game/game.cpp`, `tse_game`). Section 12 maps each C call to the C++ it
wraps.

## 1. Shape in one screen

```
create(config: MSM2 install, hero, graph data, tuning pack, .tsvol, .tslp, perks, world callbacks)
every frame:
  step(in: dt, input_dt, raw pad, host character (feet pos, vel, facing, grounded, ground height), host camera + fov,
           nearby entities (id, transform, box, velocity, flags), request)
    -> out: active?, entered/hand-back events, state, move, hero pos/vel/facing/actor matrix, camera + fov,
            anim layers (baked clip ids, weights, phase, rate, blend), MSM2 events, rumble, entity pushes
  host places its character at out.pos (frozen, no own physics), poses it, draws the camera
  webs(hand locators) -> rope polylines; web_mesh(view) -> MSM2's web triangles (optional)
  pose() -> MSM2-rig joint matrices (for hosts that retarget at runtime or draw MSM2's hero)
on demand: rig(), wings(), reset(), error()
the library calls the host: rays, sphere_casts, capsule_casts, convex_casts, overlap (synchronous)
```

The library is authoritative on the hero while active: the host moves its character to `out.pos` every frame and does
not let its own physics move it. The host is authoritative on everything else (the world, entities, its own
character while not active).

## 2. Conventions

- MSM2 space: Y up, metres, seconds, radians (unless a field says degrees). Right-handed: the camera rows are left, up,
  forward and the GTA conversion `p_msm2 = (x, z, -y)` is a proper rotation. MSM2's handedness is inferred from data
  (`msm2host/coords.h`, docs/re/attach-points.md), not read from MSM2 code; section 14 lists it as open.
- Matrices: row-vector 4x4 (`msm2t_mat4.m[row][col]`), rows 0..2 the X, Y, Z axes, row 3 the translation;
  `p' = p.x*row0 + p.y*row1 + p.z*row2 + row3`. This is MSM2's own layout (docs/re/codegen.md "Data layout").
- The hero's origin is at his feet. (GTA's ped origin is 1 m above the feet; that offset is the GTA host's.)
- Camera matrices: row 0 = left, row 1 = up, row 2 = forward, row 3 = eye.
- FOV: MSM2's lens FOV, horizontal, radians, at 16:9 (render_view 0x2c61a80: the projection's y scale is 16/9 of the
  x scale). Vertical v at any aspect: `h = 2 atan(tan(v/2) * 16/9)`; back: `v = 2 atan(tan(h/2) * 9/16)` (today's
  `verticalFov` / `horizontalFov`, ported.cpp:979).
- `forward` vectors are unit and horizontal (the facing about world up).
- Example host conversion (GTA, z up): `toMsm2(x, y, z) = (x, z, -y)`, `toGta(x, y, z) = (x, -z, y)`; camera Euler
  conversions in `msm2host/coords.h` (`cameraFromGta`, `camRotation`). These stay in the GTA host.

## 3. Lifecycle and data

### 3.1 Calls

| Call | What it does | Today |
|---|---|---|
| `msm2t_create(config, &ctx)` | checks `api_version`, loads all data, builds the hero graph and the traversal; on failure `ctx` is set and failed, `msm2t_error` says why | `Host::init`: `GraphSwingAnim(...)`, `checkBaked()`, `makePorted(tuning, ledges, anim)`, `WebRopes::assets`, `GtaWorld::load` |
| `msm2t_reset(ctx)` | rebuilds the traversal and graph as at create (data kept); clears the failed state; host mode afterwards | `Host::restart` / `Host::recover` |
| `msm2t_destroy(ctx)` | frees everything | `Host::shutdown` |
| `msm2t_error(ctx)` | last failure text | the exception message main.cpp prints |

One context per process (section 6). `msm2t_create` with a live context returns `MSM2T_E_USAGE`.

### 3.2 Data the library loads

All of it is game data, extracted by tools from the user's own copies. None of it ships with the library (split-plan.md
section 6).

| Data | Config field | Format / producer today | Read by |
|---|---|---|---|
| MSM2 install | `msm2_dir` | the game's archives (port/assets: `Archives`, `Dag`, `Dat1`) | hero rig and clips (`GraphSwingAnim`), suit model, web look, knot list, end cone (`WebDrawer`), wings mesh |
| Hero | `hero` | `peter` / `miles` | graph, rig, animation selection |
| Suit model | `suit_model` | a `.model` path in the install; NULL = the hero's body model (`HeroModel`) | pose helpers and bind translations |
| Hero graph | `graph_dir`/`<hero>.tsag` | `TSAG0004`, `anim/graph_data.py` from the install | port/animgraph |
| Swing anim list | `graph_dir`/`swinganims.tsal` | `anim/swing_anim_list.py` | InitAnim 0x132b040 |
| Baked clip table | `graph_dir`/`<hero>_clips.tsv` | the host's bake (`anim/bake_classes.py`) | `msm2t_anim_layer` names (only hosts that play baked clips) |
| Swing tuning | `tuning_dir`/`<set>.tst` | `TSTUNE02`, `gta/plugin/tools/tuning.py` from MSM2 recordings | tracker, swing config, first-entry images |
| Air tuning | `tuning_dir`/`<set>.tsair19` | `TSAIR019`, `airtuning.py` | Jump / Fall / SwingJump / zip exit / launch jump / air trick |
| Pack files | `tuning_dir`/ `zip.tzt wings.twt camera.tct5 buttons.tbc perch.tpt launch.tpl air_tricks.tstrick wallrun.tswr8 wallcrawl.twc5 swing_kick.tssk overledge.tsol camerashake.tcs freerun.tsfr ledgegrab.tslg hero_mover.tmv beam.tsbm3 charge.tscj webline.tswl2 run.tsrn` | one `gta/plugin/tools/*_tuning.py` each, from MSM2 recordings | each subsystem (`makePorted`, ported.cpp:5816) |
| Swing volumes | `swing_volumes` | `.tsvol` (`volumes/runtime/tsvol.h`): MSM2 SwingVolumes records (116 bytes) + XZ grid, MSM2 space | attach hunter (`VolumeDatabase`), zip, launch |
| Ledge paths | `ledge_paths` | `.tslp` (`volumes/runtime/tslp.h`) with an embedded MSM2 LedgePaths DAT1 body | perch, point launch, beam, zip point, web far-end entities (`tslp::LedgeWorld`) |
| Perks | `perks` | `PerkSet::parse`: `save`/`all`/`none`, then `,Name` / `,-Name` (18 perks, `msm2host/perks.h`) | perk getters 0x1590e40 ... |

The pack is fixed: the file names above, each with its magic and version. `msm2t_build()->pack_version` is the pack the
library reads; a file with another version is `MSM2T_E_VERSION`. (Today the versions are in the file names and magics:
`tct5`, `tswr8`, `twc5`, `tsbm3`, `tsair19`, `tswl2`.)

Every pack file except `webwings.tww` is MSM2-only data (no GTA content). `webwings.tww` holds the wings mesh mapped onto
GTA bones; the library instead reads the wings from the install and returns them skinned to MSM2's rig
(`msm2t_wings`, section 4.6). Wings drawn on another skeleton are the host's job.

### 3.3 Modes

```
            host mode  (the game owns its character)
   entry: MSM2's ground jump check, RT press in the air,      |  ^  hand-back: landed, Back pressed,
   or a host request (ENTER, PERCH, GROUND, SCRIPTED)          v  |  host TAKE_BACK / EXIT, unhosted state, or an error
                                                                  (the host's fatal hand-back)
            active mode (the library owns the hero)
```

- Host mode, every frame: the library tracks the host character's air time (from `MSM2T_HOST_GROUNDED`), the camera
  idle time (right stick above 1e-4 resets it), the RT edge, and runs dying web lines. With `MSM2T_HOST_READY` and no
  `MSM2T_REQUEST_NO_ENTRY`: on the ground it runs MSM2's ground states' jump check (`Traversal::ground`) and enters
  HeroStateJump when it fires; in the air a fresh RT press (rt > 0.12 after <= 0.12, as MSM2's swing trigger: pressed
  > 0.12, released < 0.09) enters HeroStateFall, whose airborne CheckTransitions then start the swing through
  TransitionSwing (`Host::tick`).
- Entry seeds the traversal from `host_pos`, `host_vel`, `host_forward`, the camera and FOV the host rendered (MSM2's
  camera activation blend 0x2987f60 eases from it), the air time and the camera idle time (`Seed`).
- Active mode: `host_pos` / `host_vel` are not read; the library's own position and velocity carry over between frames
  (host.cpp `state_`: GTA's physics step after the set falls ~0.5 m/s short horizontally on foot, and reading it back
  compounded that).
- Hand-back (`out.handover`): `MSM2T_OUT_HANDBACK_GROUNDED` when the traversal reaches a ground state (or, with
  host ground under the feet within 0.3 m, MSM2's Idle/Run with a single layer-0 instance: `groundHandBack`,
  ported.cpp:5021); `MSM2T_OUT_HANDBACK_CANCELLED` on Back; `MSM2T_OUT_HANDBACK_HOST` on `MSM2T_HOST_TAKE_BACK` or
  `MSM2T_REQUEST_EXIT`; `MSM2T_OUT_HANDBACK_STATE` when the MSM2 code requests a state the library does not run
  (today HeroStateSwim and HeroStateWaterSkidLocal from TransitionSwim: `Ported::swim` throws `WaterEntry`, the GTA host
  hands the ped to GTA's swimming, rebuilds the traversal and stays out until the ped leaves the water). With
  `MSM2T_CFG_KEEP_GROUND` the grounded hand-back never fires: the hero stays in MSM2's Idle/Run (the offline host's
  `nativeGround`; the GTA host's Phase 1 policy since 2026-10-06: on foot with fists Trevor is always in MSM2 mode, and
  GTA gets him back only for a weapon, a vehicle, the phone, cutscenes, death or arrest, menus, all through
  `MSM2T_HOST_TAKE_BACK`).
- `MSM2T_HOST_TELEPORTED` restarts the ground jump check's history (`Host::teleported`): without it the mover reads
  the teleport as ~1e5 m/s.

## 4. Per frame

### 4.1 Time

- `dt`: MSM2's game dt (f64 0xc10e6e8 converted to float). MSM2 makes it with its frame clock 0x315af50: the mean of
  the last 6 frame intervals, each capped at max(+0x78, 1/15 s), times the time scale 1 (`msm2host/frameclock.h`;
  6 fitted on testset/high_swings, 0.1 ms mean error). `msm2t_clock_step(clock, interval)` is that clock. A
  verification run passes the recorded dt instead (`padScriptDt`).
- `input_dt`: the raw frame interval (f64 0xc10e700): the step of MSM2's input clock 0xc10e6f8 and of the input
  histories and hold timers.
- The library steps once per host frame, at the host's frame rate, with MSM2's dt rule above.

### 4.2 Pad

- `msm2t_pad` is `XINPUT_GAMEPAD`: buttons with XInput's bits, triggers 0..255, sticks as signed shorts, +y up. No dead
  zone may be applied before it. The library runs MSM2's device conversion (GamepadXInput 0x3221970: radial stick dead
  zone with per-axis rescale, radius 7849 left / 8689 right; triggers zero at <= 30, full at 127; docs/re/input.md),
  the stick shaper 0x2a25780, the camera stick (`msm2::input::CameraStick`) and the ported HeroButtonCache
  (`HostTmInput`).
- Why raw: GTA's `GET_*_CONTROL_NORMAL` applies a 0.25 dead zone per axis, which zeroes a light steer; MSM2 has one
  radial dead zone on the raw stick. The GTA host reads GTA's control values before the dead zone from CControl
  memory (`msm2host/input.cpp`) and converts them back to XInput ranges (`rawPad`, ported.cpp:1151). A host with direct
  XInput (or SDL) access passes the device state as is.
- The MSM2 mapping: A jump, B dodge / roll, X melee (the swing kick in the air), Y web wings, LT aim (zip, point launch
  with RT), RT swing, Back cancels the traversal; the rest as MSM2's HeroButtonCache binds them. The host disables its own use of these buttons while the
  library could take them (on foot, inside the covered world) and all of its actions while active.

### 4.3 Hero output

- `pos`: feet, after this frame's move (the mover's placement). The host sets its character there before drawing.
- `vel`: the state's move plus a ridden surface's carry, m/s. The host gives it to its own physics at the hand-back.
- `forward` (heading), `up` and `front` (the drawn body's axes: crawl, perch and launch pull lay the body along them;
  else world up and forward), `actor` / `previous_actor` (the hero actor matrices), `mover_contact_time` (> 0 on ground).
- `move` and `state`: for the host's animation, audio and UI logic. `flags`: `LINE` + `line_anchor`, `FREE_FALL` (the
  GTA host drives its fall voice from it), `WINGS`, `RIGHT_HAND`, `KICK`.

### 4.4 Animation

Two outputs; a host uses one.

1. **MSM2-rig pose** (`msm2t_rig`, `msm2t_pose`): the hero graph's evaluated pose after IK (the wall crawl IK edits it
   in place), entity space, MSM2 axes, indexed by the rig's joints (helpers included). For a host that draws MSM2's own
   hero (tse_game does) or retargets per frame onto its skeleton. Locators (e.g. `igLoc_LF_webStart`) are joints of the
   rig.
2. **Baked clip layers** (`out.layers`): every layer-0 instance that pushed a pose this frame, oldest first, each as up
   to three clips of its class's baked (X, Y) grid with barycentric weights, its phase (Swing_Time for classes that
   follow it), clock rate, blend-in, variant (the clip group picks of its tags; a change under one handle is a
   crossfade into new clips) and layer entry weight (0x28d5050). For a host that plays prebaked, retargeted clips (GTA
   does: `GraphSwingAnim::layer()`; anim/bake_classes.py). The host decides how to realise the blend in its animation
   system. GTA's `AnimDriver` (3 task priorities; more clips stack as a task crossfade) is GTA host code.

The traversal moves the hero; the clips carry no root motion for the host to apply. At a grounded hand-back
`handback_blend` is the seconds over which the host blends its own locomotion in over the held last pose (the graph's
blend time for the last ground class, rule 0x28cff60; today `AnimDriver::handBack` / `release`).

IK targets for clip-playing hosts are not produced: the only hosted IK (wall crawl) edits the MSM2 pose. Open
(section 14).

### 4.5 Web lines

MSM2's HeroRopeManager (16 ropes) is the library's. Every frame, after `msm2t_step` and after the host has posed its
character, `msm2t_webs(hands)` gives it the hand locators where the host drew the hands, runs the manager update
(sway, splat cone, release dissolve), and returns the live ropes as polylines (`msm2t_rope`: points near end first,
tube radius, u tiling, linear or Catmull-Rom, dissolve). It runs in host mode too, so lines left dying at a hand-back
keep updating until gone (a stopped WebShooterLine's 2 s, released ropes' dissolve; `Traversal::handedBack`).

`msm2t_web_mesh(view)` builds MSM2's geometry for those ropes (render update 0xaaca50: core tube, knots inside the view
frustum within the fade distance, the end cone skinned on its splat joints; `msm2host/webmesh.h`) with the hero's web
look from the install. Triangles are counter-clockwise seen from outside, so a one-sided renderer culls by facing. The
GTA host draws them unlit with `DRAW_POLY` within a per-frame triangle budget (`SelectWebTris`, 40,000); that budget
rule is GTA's and stays in its host.

The rope sweeps and rays (splat cone placement) go through the world callbacks.

### 4.6 Web wings

`MSM2T_OUT_WINGS` says the wings are shown (HeroTraversalTracker +0x76e bit 2, set by 0xf33370 on its delays).
`msm2t_wings` returns the suit's wings mesh (characters/hero/hero_spiderman_webwings, its WingsuitLook; Peter: 528
triangles over 167 joints) skinned to `msm2t_rig`, with a flat colour and alpha per triangle. The host skins it on its
own skeleton through its bone map (GTA today: `webwings.py` segments onto Trevor's bones, `WingsDrawer`).

### 4.7 Camera

- Input: the camera the host rendered last and its FOV, read at entry (the activation blend starts from it) and every
  frame for the record of what was shown.
- Output: `camera` (the shown camera, roll and pitch effects and camera shakes applied), `camera_follow` (the follow
  camera after FollowCameraMover frame B, before effects and shakes: what MSM2 recordings give as its camera), `fov`.
- The camera's collision uses the world callbacks: sphere sweeps with mask preset 11 (0x20, `MSM2T_SURF_CAMERA`) and
  rays with preset 3 (7).
- Hand-back: MSM2 has no hand-back camera. The GTA host turns its gameplay camera to the traversal camera's heading and
  pitch and eases from the last traversal camera over 1 s (`Host::exit`). That is host policy.

### 4.8 Rumble, events, pushes

- Rumble: the traversal shaker's output (0xf812e0): `MSM2T_OUT_RUMBLE_MESSAGE` with `rumble_on` (message 0x532948e2),
  `MSM2T_OUT_RUMBLE_SET` with `rumble` (the "Swing_Rumble" value 0x2d38870 sets). MSM2's mapping from Swing_Rumble to
  motor speeds is not ported; until it is, the host maps the value to its pad. The GTA host stops GTA's pad shake while
  active and plays no rumble.
- Events (`out.events`): `MSM2T_EVENT_GAME`: every `Event(id)` call of the ported states (audio and effect event ids:
  today dropped in ported.cpp:5375, air trick, charge, ground, aim manager, updrafts); `MSM2T_EVENT_CLIP`: the hero
  graph's clip events delivered this frame (StartWebLine, HeroSetFallMode, AirTrick ..., by type hash). A host plays
  them with MSM2's sound banks (port/wwise evaluates the hero's Wwise events from the install) or maps them to its own
  sounds and effects.
- Pushes: each host entity the mover's body pushed this frame (0x3523060 -> 0x2a0aad0): entity, contact, normal from
  the entity toward the hero. The GTA host turns the first push of a contact episode into a GTA impulse (80 kg x the
  approach speed, gain 9 at half the lever arm; `crossgame.h`, calibrated against GTA's own ped impacts).

### 4.9 Frame order

The order the GTA host uses, and the one the library's exactness was established in (host.cpp `tick`):

1. Host: read the pad (raw); run its own frame; in host mode decide `MSM2T_HOST_READY`.
2. `msm2t_step`: host mode entry checks, or the traversal frame (inside: input update, mover job and tracker update,
   state CheckTransitions, OnEnter, graph frame start 0x28d4560, motion, Update, camera, aim; each subsystem's own
   measured order is in its msm2host header).
3. Host: place the character at `out.pos` with `up`/`front`; play `layers` or apply `msm2t_pose`; set the camera.
4. `msm2t_webs` with the hand locators of the pose just drawn; draw the ropes or `msm2t_web_mesh`.
5. On a hand-back event: the host's hand-back (host-guide.md section 7).

## 5. World queries

### 5.1 What asks

Every collision question the ported code asks goes through five callbacks (`msm2t_world`). The library turns their
answers into MSM2's native hit records itself (`msm2host/coll_answer.h`: fraction = dist / query length, the sync ray's
position recomputed from the fraction as 0x2befb30 does, body / entity id packing `(1 << 20) | id`, part -1, the
overlap collector), so a host never sees MSM2 layouts.

| Subsystem (msm2host file) | Queries | Mask preset (mask) |
|---|---|---|
| Mover body and ground (mover.cpp) | capsule casts, sphere casts, rays, overlap | the request's filter (preset, then the body processor's vf14), GroundMask |
| Swing point hunter (hunter.cpp, attach_world.cpp) | rays (line tests), volume sphere query | 10 (0x10) |
| Attach collider (ported.cpp) | sphere casts | 5 (0x404) |
| Landing predictor (predict.cpp) | sphere casts, rays | its profile's preset |
| Zip (zip.cpp) | rays (fan, target, perch lines), sphere casts | 3 (7) |
| Point launch (launch.cpp) | capsule and sphere casts, rays | exit probe / dodge sphere 3, floor sweep / sling validation 5 |
| Perch targeting, beam (perch.cpp, beam.cpp) | sphere casts, rays | perch 5, beam 3 |
| Wall run and corner (wallrun*.cpp, wallcorner.cpp) | rays, sphere and capsule casts | wall run 3, swing wall 15 (0x80) |
| Wall probe (wallprobe.cpp) | rays, sphere and capsule casts, multi-hit (1 and 8) | the filter's preset and addMask |
| Wall crawl (wallcrawl.cpp) | convex (cylinder) casts, rays, sphere casts, overlap | perch sweeps 3, ToFall floor 6, crawl body 0xffff as 0 \| 0x200, IK rays 9, surface rays 16 (0x200) |
| Web wings (wings.cpp) | sphere casts (look-ahead) | 5 |
| Free run, sprint mount, vault dismount, ledge grab, scaled ledge, overledge | rays, sphere and capsule casts | 3; scaled ledge 13 / 8 |
| Swing kick, kick web (swingkick.cpp, kickweb.cpp) | sphere casts, 24 rays | 1 (1) |
| Dodge to wall (dodgewall.cpp) | fan rays 3, verification 1 | |
| Dropoff (dropoff.cpp), aim (aimmanager.cpp) | rays, sphere casts | dropoff 3, aim 13 (8) |
| Camera (camera_world.cpp) | sphere casts, rays | sweep 11 (0x20), ray 3 |
| Web ropes (webropes.cpp) | sphere cast (splat), 4 rays (cone legs) | |

The preset table (PhysicsSystem vf1 0x35a6a80; `coll::presetMask`): `{5, 1, 5, 7, 2, 0x404, 4, 4, 4, 8, 0x10, 0x20, 0x40,
8, 8, 0x80, 0x200, 0x100, 0x104, 0xffff}`. Callers OR bits into some. The host only ever sees the final 16-bit mask.

### 5.2 Callback semantics

All callbacks are synchronous and answer against the host's world as it is in this frame. Common rules:

- A query meets a surface when `(mask & 0x7ff) == 0` or `(mask & surface.flags) != 0` (InsomniacCollisionFilter's any-
  common-bit test 0x2bd83c0; mask 0 skips the test). The hit limit applies to the surfaces that pass.
- Hits: `pos` the contact on the obstacle; `normal` unit, from the obstacle toward the query shape; `entity` 0 for
  anything static, level geometry and static props alike (MSM2's static world resolves to entity 0: every recorded
  wall corner hit has entity 0; GTA's props are static here), else the id of an entity listed in
  `msm2t_frame_in.entities` (GTA: a vehicle); `flags`, `material`, `key` the primitive's MSM2 surface (5.4).
- The host's own character is never hit.
- Return 0, or nonzero to fail the frame (`MSM2T_E_HOST`). `*count > max_hits` is `MSM2T_E_HOST`.
- No callback may call back into the library.

Per callback (the GTA answers: `EngineWorld` / `GtaWorld`, engine/src/physics/collision.cpp):

| Callback | Shape | `dist` | Contact rules |
|---|---|---|---|
| `rays(a, b)` | segment a -> b | from a to the contact | triangles one-sided: a segment hits a triangle only through its front face (counter-clockwise seen from the front; normal `(b-a)x(c-a)`). Hits at t in (0, 1]. Spheres, capsules, boxes: from outside only. |
| `sphere_casts(a, b, r)` | sphere of radius r from a to b | distance the centre moved | both sides of triangles; touching at the start and moving away is no hit; starting overlapped is no hit (overlap finds those) |
| `capsule_casts(a, b, r, move)` | capsule a-b, radius r, moved by `move` | distance moved | as sphere_casts |
| `convex_casts(pts, n, r, move)` | hull of n <= 128 points grown by r, moved by `move` | distance moved | as capsule_casts (GJK cast; the crawl body's hknpCylinderShape: 16 vertices, convex radius 0.015, msm2/cylinder.h) |
| `overlap(c, r)` | every primitive closer than r to c | distance from c to its surface, negative inside a sphere / capsule / cylinder primitive | all of them up to `capacity`; the library applies the query's hit limit with MSM2's collector rule |

### 5.3 Multi-hit queries

`max_hits` is the request's hit limit (MSM2 request +4). 1 is the plain nearest-hit query. Above 1 (the wall probe
asks for 8) the host returns the `max_hits` nearest hits, at most one per primitive, kept as the reference keeps them:
in the order the host's traversal finds them, the first `max_hits` appended, then each later hit whose distance is <=
the farthest kept replaces that one (`CollisionWorld::Nearest`). MSM2's own collector (hknp under 0x2bd5f50) keeps
them the same way except that only a strictly nearer hit replaces. Whether any MSM2 caller reads the kept hits by
index rather than by distance is not established (section 14); a host that sorts its kept hits by distance is the safe
choice until it is.

### 5.4 Surfaces

Each primitive the host answers with carries the MSM2 surface it plays:

- `flags`: MSM2's per-triangle flags (`MSM2T_SURF_*`): kMove 1, kHeroMove 2, kGround 4, kProjectile 8, kTargeting
  0x10, kCamera 0x20, kCamObstruct 0x40, kWallRun 0x80, kWater 0x100, kWallCrawl 0x200, kHeroAltMove 0x400. These are
  the triangle's, not the material's: one MSM2 material carries several flag sets in the recordings.
- `material`: an index into PhysicsAVMaterials (90 entries, descriptor .rdata 0x82e3020): kAsphalt 2, kConcrete 9,
  kGlassUnbreakable 26, kMetalMedium 45, ... It goes into MSM2's hit records (+0x3a, +0x3c); which states branch on it
  is not inventoried.
- `key`: the render .material asset id the surface plays (MSM2 hit +0x30), 0 for none.

MSM2's recorded static-world hits (165,519 on the test set): flags 0x6bf 81 %, 0x2bf, 0x43f, 0x6bb, 0xbf, 0x4e7,
0x4bf, 0x42f, 0x280, 0x3f. The GTA host classifies GTA primitives by class and GTA material
(`engine/src/traversal/engine_world.cpp`, `kGtaMaterials`, 213 materials):

| Host class | flags | What it allows |
|---|---|---|
| level geometry, solid | 0x6bf | everything incl. wall run and wall crawl |
| object / prop / vehicle, solid | 0x43f | no wall run, no crawl |
| fences, railings, grilles | 0x4e7 | no projectile, targeting or crawl |
| foliage | 0x42f | no targeting, camera obstruction, wall run or crawl |
| water surfaces (GTA: the MapRiver parts of static bounds, i.e. rivers, pools, fountains, and the ocean / lake quads of water.xml), whatever their material | 0x120 | camera and water only (the zip's water hits); the mover's water processor and TransitionSwim read it |

GTA's WATER and PUDDLE materials on other parts are ground (wet floors, puddles), as MSM2's kWaterPuddle* materials
are its ground's. A host for another game makes the same decision for its own surfaces: which walls the hero may run on and crawl on is
exactly the kWallRun / kWallCrawl bits. The material index is "the PhysicsAVMaterials entry closest by name and use";
the key is that entry's most recorded key.

### 5.5 Entities

The host lists, every frame, the entities within 150 m of the hero that the hero can meet and that are not static world
(GTA: vehicles). From each the library makes what GtaWorld makes today:

- `MSM2T_ENTITY_SWING`: a swing volume from the box, every face attachable (`kSixFaces`): local axes right, up, back,
  centre at the box centre, half extents, radius |half extents| (`GtaWorld::beginFrame`). Static volumes come first,
  in file order, then entity volumes in list order (MSM2's registry order is insertion order).
- `MSM2T_ENTITY_SURFACE`: an MSM2 MovingSurface (flags 0xc0: parent mode, apply first contact, camera adjust all) the
  hero's MovingSurfaceRider can ride within 30 m (DisableRange of MSM2's traffic). A surface first seen is placed one
  frame back along its velocity (`HostSurfaces::frame`).
- `MSM2T_ENTITY_BOX_HITS`: the host's callbacks cannot see it (GTA's dummy traffic has no collision): the library tests
  rays, sweeps and casts against its box and merges those hits with the host's answers under the same keep rule
  (`segmentBox`, `capsuleBox`, `GtaWorld::keep`). Box hits carry surface 0x43f / kMetalMedium (GTA's CAR_METAL).
- Entity hits from the host's callbacks carry the entity id; the library takes that entity's transform and velocity
  from the list (moving surfaces; `World::entityTransform` / `entityVelocity` today). Swing lines attach to entity
  volumes at world points (attach handle 0) and a web line's splat is not followed on a moving entity, as today.
- Pushes go back out as `out.pushes`.

### 5.6 Level data the library answers itself

| MSM2 lookup | Answer |
|---|---|
| Attach volumes (sphere database 0x3159a10 as GatherVolumes 0xf423e0 / 0xf430b0 call it) | `.tsvol` records + entity volumes; the database's own test `dx^2+dy^2+dz^2 <= (r+R)^2` |
| LedgePaths (spatial query 0x2cf93b0 type 4, handle -> component, flag test, joint offset) | `.tslp` (`tslp::LedgeWorld`), joint offset 0; entity handle = path index + 1 |
| Beam / perch links (NextBeam 0x1203f70) | false |
| Zip / launch markup (zip cone, ZipToPerch / ZipToWall markup, space reservation, WebTunnel) | none; zip point from `.tslp` |
| Wall markup (crawl cylinders, no-crawl volumes, WallVaultable, wall run lanes) | none |
| Terrain / water / nav (FloorHint, NoSwimVolume) | -1e30 / false; water is a surface (5.4): MoveProcessorWaterStandard and TransitionSwim run on water hits |
| Setup / camera / environment volumes (VolumeHunter, HeroSetupVolume) | none (MSM2's own code answers none with no level loaded) |
| Targets (aim targeting, combat attackers, counter-dodge volumes) | none: no MSM2 combatants (aim.h, dodge.h) |

The host makes `.tsvol` and `.tslp` from its own geometry once, offline (host-guide.md section 6). They are not
callbacks because MSM2's own code reads them as level data.

### 5.7 Timing

MSM2 issues most queries asynchronously and reads the results a frame later. The library evaluates each query at
issue time through the callbacks and keeps the result for the read (perch, zip, wings, landing predictor, hunter line
tests, `LineTestService`). The host therefore answers against its world at the time of the call. A moving entity is
where the host's list says it is this frame.

## 6. Threading

- One thread: every call on a context runs on the thread that created it; callbacks are called on that thread, inside
  `msm2t_step` and `msm2t_webs`.
- One context per process in v1. Process-wide state today: the perk set (`g_perks`), thread-local scratch in the pose
  evaluator (port/pose, port/actor), the answers log. Section 14 lists making them per context.
- The library starts no threads. (The GTA host streams its collision on worker threads; that is the host's business,
  as long as each callback answers from a consistent world.)

## 7. Determinism and exactness

Rule: the same data, the same `msm2t_frame_in` sequence and the same callback answers give bit-identical outputs, on
every supported platform. The port reproduces MSM2's float results exactly (tested function by function against the
MSM2 executable and against recordings); a host only affects results through its inputs and answers.

What that takes (docs/re/codegen.md; top-level CMakeLists.txt):

- Compile flags for every library file: `-ffp-contract=off -fno-fast-math -O2`; on x86-64 `-mavx2 -mno-fma` (MSM2's
  traversal code is VEX-encoded AVX scalar single precision with no FMA and no rcp/rsqrt approximations; every `a*b+c`
  stays two roundings). mingw-gcc also needs `-Wa,-muse-unaligned-vector-move` (Win64 gives 16-byte stack alignment
  only). GCC or Clang; MSVC is not supported (GNU builtins, `{vex3}` asm in simd.h).
- SIMD only through `engine/include/tse/simd.h`: x86 intrinsics, or the portable path (`TSE_SIMD_PORTABLE`, aarch64,
  web) that reproduces x86 results bit for bit, including NaN operand order, min/max on NaN and zeros, out-of-range
  conversions, DAZ/FTZ and the measured rcpps/rsqrtps tables.
- Transcendentals: MSM2 calls ucrtbase's powf/expf/cosf/sinf/tanf; under Proton that is Wine's builtin ucrtbase, i.e.
  musl's libm. The library carries that libm (port/math/wine, renamed symbols) and never calls the platform's.
- FP environment: MSM2 runs its simulation with MXCSR FTZ|DAZ (0x8040), round to nearest. Every API entry saves the
  host's MXCSR, sets FTZ|DAZ, and restores the host's value on return (today `GameMxcsr`, `msm2host/mxcsr.h`). Callbacks
  run under the library's environment; `msm2t_fpenv_host_begin/end` restore the host's around a call into the host's
  engine (today `HostMxcsr` around GTA natives). On non-x86 the portable path keeps DAZ/FTZ in its own state and sets
  the FPU's flush mode.
- Times: dt is computed in double and converted once (round to nearest), as MSM2 converts f64 0xc10e6e8.
- What is not exact by construction: anything a host answers. Two hosts with different geometry give different
  motion; that is expected. Two hosts with the same geometry answering by the rules of section 5 give the same
  motion (the offline host and the GTA host share `EngineWorld`'s answers for exactly this reason).

## 8. Errors

Fail fast, one path:

- Every call returns `msm2t_status`. Anything but `MSM2T_OK` puts the context in the failed state: only `msm2t_error`,
  `msm2t_reset` and `msm2t_destroy` work afterwards (the rest return `MSM2T_E_FAILED`). Nothing is retried or skipped
  inside the library.
- The C++ inside throws; the C boundary catches every exception, records the message with the MSM2 state name, and
  returns the status. Categories: `MSM2T_E_USAGE` (lifecycle misuse, NULL, a `size` field that does not match),
  `MSM2T_E_VERSION`, `MSM2T_E_DATA` (missing / short / malformed file, a wrong record size),
  `MSM2T_E_HOST` (a callback returned nonzero or broke its contract, or the host's world has a hole: a hosted fall
  with nothing under the hero, a 0.25 m sweep down to y = -1000 finding nothing, stops the frame instead of letting the
  hero fall forever), `MSM2T_E_UNHOSTED` (the MSM2 code reached a path
  with no port or no answer yet: today 218 `unhosted(...)` sites and the STAND-IN throws in msm2host),
  `MSM2T_E_INTERNAL` (an invariant failed). Today all of these are `std::runtime_error` / `std::logic_error`; the
  split gives them their own exception types (split-plan.md step 4).
- Callbacks must not unwind through the library (C ABI): a host in C++ catches inside its callback and returns nonzero.
- The play-mode fatal hand-back is host policy, built from these calls. The GTA host's (main.cpp `core_tick`, live play
  only; harness sessions abort): on an error, if the library was active, hand the character back with the last good
  output's velocity, `msm2t_reset`, keep the library's entries off for 3 s (`kFatalPause`: an error that repeats every
  frame then costs one rebuild per 3 s), show the player a line, append the error to a fatals file. A host does the
  same by sending `MSM2T_REQUEST_NO_ENTRY` for its pause.

## 9. Memory and ownership

- The library owns all its memory and uses the C++ runtime heap. v1 has no allocator hooks (section 14).
- Config strings and the world struct are read or copied during `msm2t_create`; the host may free them afterwards.
  The `user` pointer is the host's and must outlive the context.
- `msm2t_frame_in.entities` is read during the call only.
- Every pointer the library returns (`state`, `layers`, `events`, `pushes`, ropes, web triangles, pose) points into the
  context and is valid until the next `msm2t_step`, `msm2t_reset` or `msm2t_destroy`. Rig and wings stay valid for the
  context's life.
- Memory today: the hero graph data (56 MB on disk for both heroes), rig and clips from the install; the tuning pack
  under 1 MB; GTA's whole-map `.tslp` is 105 MB. The GTA host's own map collision (1.5 km squares, ~0.4 GB each) is host memory.

## 10. Versioning and verification hooks

### 10.1 Versions

- API: `MSM2T_VERSION` = major << 16 | minor. A host passes it in `config.api_version`; create refuses another major
  or a newer minor. Minor versions only add fields at the end of structs with a `size` member (`msm2t_config`,
  `msm2t_frame_in`, `msm2t_frame_out`, `msm2t_scripted_entry`) and new calls. Removing or changing a field is a major.
- Data: `pack_version` names the exact set of tuning file versions; graph data `TSAG0004`; `.tsvol` / `.tslp` version
  1. Any mismatch is `MSM2T_E_VERSION`.
- MSM2 build: the port, its addresses and the tuning layouts are tied to `Spider-Man2.exe` 1.131.0.0
  (`msm2t_build()->msm2_exe`). A tuning pack made from another build is refused (the pack records the build it came
  from).

### 10.2 Verification calls

These exist so a host can be compared with MSM2 recordings (host-guide.md section 8):

- `config.answers_log`: logs the answers the host gave the ported code per frame (`msm2host/answers.h`: tracker update
  inputs, InitAnim, launch start, hunter input, zip enter/exit, jump enter, perch gather, camera collision, jump rate
  and exit) for `tests/host/answer_diff`.
- `msm2t_set_scripted_entry` + `MSM2T_REQUEST_SCRIPTED`: start the traversal from a recorded state (a HeroStateJump
  request, a SwingEnterData, a TransitionWallRun input with its wall hit, the recorded graph predecessor, the swing
  tracker's numeric ranges, the SwingCam image with the Follower's turn speeds) so a side-by-side starts where MSM2's
  recording does. The wall run blob is today's `WallRunStart` (msm2/wallrun_entry.h); its C layout is fixed in the
  refactor.
- `msm2t_set_initanim_rng`: MSM2's InitAnim generator states from the recording, so a replay picks MSM2's swing
  animations.
- `MSM2T_REQUEST_NO_ENTRY`: no entry of the library's own while a scripted entry waits for its frame.

## 11. What a host never does

- Touch MSM2 types, addresses or layouts (the library converts everything at the boundary).
- Apply a dead zone to the pad, or smooth/filter `out.pos` (exactness and feel both depend on it).
- Read back its own physics position while active.
- Answer a query with state from another frame.

## 12. C API to today's code

| C | Today (msm2host unless noted) |
|---|---|
| `msm2t_create` | `Host::init`; `GraphSwingAnim`; `makePorted`; `WebRopes::assets`; `VolumeIndex::load`; `tslp::LedgeWorld` |
| `msm2t_reset` | `Host::restart` |
| `msm2t_step`, host mode | `Host::tick` (host mode part) + `Traversal::ground` + `Traversal::enter` + `Traversal::handedBack` |
| `msm2t_step`, active | `Traversal::step` + `AnimDriver` inputs + `Output` |
| `msm2t_frame_in.host_*` | `Seed` (entry) / `Observed::hostGround` |
| `msm2t_frame_in.entities` | `GtaWorld::beginFrame` (vehicle records, velocities, ray-box flags) |
| `msm2t_world` callbacks | `World::rays / sweeps / capsuleCasts / convexCasts / overlap` |
| `out.layers` | `GraphSwingAnim::layer()` |
| `msm2t_pose`, `msm2t_rig` | `GraphSwingAnim::nativePose / previousNativePose / nativeRig` |
| `msm2t_webs` | `WebRopes::update(hands, dt)` + `forEachLive` |
| `msm2t_web_mesh` | `WebMesh::build` |
| `msm2t_wings` | new (today `webwings.py` + `WingsDrawer`, GTA bones) |
| `out.events` | the `Event(...)` overrides and `SwingAnim::events()` |
| `out.rumble*` | `ShakerOut` (port/camerashake/traversal_shaker) |
| `out.pushes` | `World::pushEntity` |
| `msm2t_clock_step` | `FrameClock::step` |
| `msm2t_fpenv_host_*` | `HostMxcsr` |
| `msm2t_set_scripted_entry` | `Seed::jump / swing / wallRun / graph / swingTracker / swingCamera`, `Host::forceEnter` |
| `msm2t_set_initanim_rng` | `GraphSwingAnim::initAnimRng` |
| `MSM2T_OUT_HANDBACK_STATE` | `WaterEntry` (thrown by `Ported::swim`), `Host::waterEntry` |

## 13. Extensions being ported

AGENTS.md (2026-10-06): systems Phase 1 still lacks (combat, gadgets, ...) are hand-ported for Phase 1 and this
library, and on foot with fists the GTA host keeps Trevor in MSM2 mode (ground movement, combat, MSM2's hit reactions
and knockdowns). None of that is in the header yet; it adds, when the ported code exists:

- Targets in `msm2t_frame_in`: the host's characters the hero can fight or zip to (id, transform, velocity, capsule,
  alive / downed / attacking state), feeding MSM2's targeting, WAM picker, counter-dodge and combat selection (today
  answered "none": aim.h, dodge.h).
- Incoming hits: the host's attacks that hit the hero (attacker id, direction, strength), for MSM2's hit reactions.
- Outgoing hits in `msm2t_frame_out`: the hero's attacks that land (target id, contact, impulse, MSM2 attack class),
  which the host applies to its characters (GTA: ragdoll / damage, as the vehicle pushes are applied today).
- Gadgets: their spawned objects and effects as outputs.

## 14. Open questions

1. Tuning from recordings. Every pack file except the graph data is a snapshot of MSM2's memory taken from recordings
   (the hook, `gta/plugin/tools/*_tuning.py`). A user who wants to run a host needs either the recording harness and a
   few recorded sessions, or extractors that read the same configs from the install's `.config` assets. Which one?
2. Multi-hit order (5.3): does any MSM2 caller depend on the kept hits' order or the tie rule?
3. Handedness: MSM2 space is taken as right-handed from data; confirm from code before a host for a left-handed engine
   relies on it.
4. One context per process: make perks, pose scratch and the answers log per context, or keep the limit?
5. IK for clip-playing hosts: expose IK targets (wall crawl hand/foot placement) or require runtime retargeting from
   `msm2t_pose`?
6. Rumble: port MSM2's Swing_Rumble -> motor mapping, or leave it to hosts?
7. Sounds: ship port/wwise as part of the library (needs the user's banks from the install), or only emit event ids?
8. Streaming: `.tsvol` / `.tslp` are loaded once. Replacing them at runtime invalidates ledge entity handles held by
   web far ends and perch targets. Needed for worlds larger than one file?
9. Unhosted paths: 218 `unhosted()` sites and ~276 STAND-IN markers. Which must be closed before the library is offered
   to other games (combat and gadgets are being hand-ported per AGENTS.md "Phase 2 redirected")?
10. Allocator hooks and MSVC support: needed by any intended host?
11. Surface flags per primitive: MSM2's static world varies within one class (walls 0x2bf without kHeroAltMove, 0x6bb
    without kGround, ledges 0xbf without crawl). Which host surfaces should carry those is not established.
12. Name: `msm2trav` / `msm2t_` is a placeholder.

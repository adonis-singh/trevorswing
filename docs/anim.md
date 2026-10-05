# Animation: MSM2 swing clips on Trevor in GTA V Enhanced

Owner: `anim`. Code `anim/`, `gta/ycdtool/`; outputs `data/anim/` (gitignored). Log: `docs/log/anim.md`.

## 1. Custom clip route (proven)

A generated `.ycd` is loaded by GTA V Enhanced 1.0.1158.13 and played on Trevor with `TASK_PLAY_ANIM`, without
modifying any original game file. Evidence: `data/screenshots/anim/route_summary.png` (test clip `arm_sweep`,
phases 0 / 0.5 / 1), `DOES_ANIM_DICT_EXIST` 1, `HAS_ANIM_DICT_LOADED` 1, `IS_ENTITY_PLAYING_ANIM` 1.

### Pieces

- **Loader**: RageOpenV (github Chiheb-Bacha/RageOpenV at f742117, GPLv3; we build it locally and never
  redistribute the binary). `anim/loader/build_rageopenv.sh` clones it into `data/anim/src/RageOpenV`, applies
  `anim/loader/rageopenv-mingw.patch` and builds `data/anim/build/RageOpenV.asi` with mingw. It mounts
  `~/Games/GTAV/newmods/` over `platform:/`, `platformcrc:/`, `common:/`, `commoncrc:/` and `dlcpacks:/`,
  allows OPEN (unencrypted) RPFs and skips the `rpf.cache` integrity check.
- **Patch** (why each change is needed, found from the in-memory image dumped by `anim/loader/dump.cpp`):
  - Enhanced's `rage::fiDevice` vtable has 48 slots, not Legacy's layout. Slot 34 (`IsMemoryMappedDevice`)
    defaults to 0 (emulated with unicorn); new slot 35 takes a path and returns a device kind (Local 3,
    DStorage 2); SafeRead/SafeWrite moved to 36/37, then GetResourceInfo 38 ... GetDebugName 47.
    `fiDevice.h` gains `GetDeviceKind` at slot 35; GCC's two-slot virtual destructor is replaced by one
    placeholder slot; `__declspec(novtable)` removed.
  - The Enhanced streamer reads through real OpenBulk file handles, so RageOpenV's C++ device (which hands out
    `std::ifstream*`) cannot serve resources. `CustomDevice.cpp` instead constructs the game's own
    `fiDeviceRelative` (0x118 bytes, the game's vtable, `SetPath(path, true, nullptr)`, `Mount(point)`, as the
    game does at rva 0x4f8070) for each mount point.
  - mingw fixes: Windows.h shim, `set_call` as a template, `_snwprintf` instead of a wrong `wprintf_s`,
    `nullptr` for `0i64`, force-included `<mutex>` etc.
- **Pack** (`anim/pack.py install <dict.ycd>...`; `anim/pack.py remove` undoes everything):
  - `newmods/common/data/dlclist.xml`: the game's `update.rpf` dlclist plus `dlcpacks:/trevorswing/`.
  - `newmods/dlcpacks/trevorswing/dlc.rpf` (OPEN): `setup2.xml` (device `dlc_trevorswing`,
    `EXTRACONTENT_COMPAT_PACK`, order 100, change set `TREVORSWING_STARTUP` in `GROUP_STARTUP`),
    `content.xml` (RPF_FILE `dlc_trevorswing:/%PLATFORM%/anim/ingame/clip_trevorswing.rpf`, enabled by the change
    set) and `x64/anim/ingame/clip_trevorswing.rpf` (OPEN) holding the `.ycd` files.
  - `RageOpenV.asi` + `RageOpenV.ini` next to the game exe.
- **Clip files**: YCD resource version 46 (same as Legacy), written by `gta/ycdtool` (CodeWalker.Core):
  `ycdtool import <xml> <out.ycd>`, `ycdtool xml <file.ycd> <out.xml>` for round trips,
  `ycdtool rpf <out.rpf> OPEN name=path ...` for archives. `anim/ycdxml.py` reads and writes the XML.
- **Session**: `python3 gta/harness/gtalock.py lock anim; export GTA_OWNER=anim;
  python3 anim/pack.py install data/anim/ycd/*.ycd; python3 gta/harness/boot.py; gtactl.py anim <dict> <clip> 1;
  gtactl.py anim_hold <dict> <clip> <phase>; ...; gta/harness/gta.sh stop; python3 anim/pack.py remove;
  python3 gta/harness/gtalock.py unlock`. `anim/ingame_shots.py` automates the screenshots.

### Clip data conventions (from stock clips, `skydive@base`, `move_p_m_two_idles@generic`)

- Ped space: X right, Y forward, Z up. Stock clips set the `SKEL_ROOT` rotation track to about identity when the
  ped stands (the skeleton's bind has `SKEL_ROOT` rotated 180 degrees about Z, so the bind pose faces -Y).
- Tracks: 0 = bone translation, 1 = bone rotation, 5/6 = mover (root motion) translation/rotation on bone id 0.
  `Unk0` in BoneIds is the value type (0 vector, 1 quaternion). Only `SKEL_ROOT` and IK/PH helpers carry
  translation tracks; `SKEL_Pelvis` and `SKEL_Spine_Root` stay at bind.
- Sequences split the frames every `SequenceFrameLimit` frames and overlap by one frame. Rotations: either three
  float channels plus `CachedQuaternion1` with `QuatIndex` = the component rebuilt as +sqrt(1 - others^2) (the
  others stored in x, y, z, w order), or four channels x, y, z, w plus `CachedQuaternion2` (`QuatIndex` 0 in every
  stock clip; in `move_p_m_two_idles@generic` its 34 such tracks match the same bones' `CachedQuaternion1` frames
  within 1 deg read as x, y, z, w, 104-175 deg off in any other order). The game interpolates the stored channels,
  so with `CachedQuaternion1` a rebuilt component changing sign inside a sequence flips the others between two keys
  (a near-identity frame at a 180 deg yaw). We write hemisphere-continuous x, y, z, w RawFloat channels plus
  `CachedQuaternion2`.
- **BoneIds must be sorted by (track, bone id)**, as in every stock clip. With bones in skeleton order the game
  loads and plays the clip but silently drops some tracks (the web arm stayed down and `SKEL_ROOT` translation
  was ignored); CodeWalker accepts either order. `anim/ycdxml.py` sorts them.

## 2. Trevor's skeleton

`data/anim/gta_skeleton_player_two.json` from `ycdtool skeleton ~/Games/GTAV player_two.yft data/anim/...`
(`x64v.rpf/models/cdimages/streamedpeds_players.rpf/player_two.yft`): 282 bones with index, name, tag (the bone id
used in clips), parent, sibling, flags, local T/R/S and bind / inverse-bind matrices. Main tags: SKEL_ROOT 0,
SKEL_Pelvis 11816, SKEL_Spine_Root 57597, Spine0-3 23553/24816/24817/24818, Neck_1 39317, Head 31086,
L/R Clavicle 64729/10706, UpperArm 45509/40269, Forearm 61163/28252, Hand 18905/57005, Thigh 58271/51826,
Calf 63931/36864, Foot 14201/52301, Toe0 2108/20781, fingers L 26610.. / R 58866.. (see JSON).

## 3. Bone mapping (`anim/bonemap.tsv`)

57 GTA bones take their rotation from an MSM2 joint (the file has the full table with aim and side vectors):

| GTA | MSM2 | note |
|---|---|---|
| SKEL_ROOT | a_body | rotation, plus translation = scaled a_body offset |
| SKEL_Pelvis | pelvis | |
| Thigh / Calf / Foot / Toe0 | upleg / loleg / foot / ball | aimed at the next joint |
| Spine_Root / Spine0 / Spine1 / Spine2 / Spine3 | spine / spine_helper1 / spine_helper2 / spine_B_helper1 / chest | picked by height above the pelvis |
| Neck_1 / Head | neck / head | |
| Clavicle / UpperArm / Forearm | clavicle / uparm / loarm | aimed at the next joint |
| Hand | wrist | aim = middle knuckle, side = index to pinky knuckle |
| Finger00-02 (thumb) | thumb_A-C | |
| Finger10-12 / 20-22 / 30-32 / 40-42 | finger_A / B / C / D, segments B-D | A (metacarpal) folds into the hand |

MSM2 fingers: A = index, B = middle, C = ring, D = pinky (by rest length and position). MSM2 twist and helper joints
(`*_bind_*`, `*Twist*`, buttocks, collars) are not mapped; GTA's roll bones (RB_*) are driven by the game's
expressions, so the clips do not touch them.

## 4. Retargeting (`anim/retarget.py`)

`data/venv/bin/python anim/retarget.py [dict...]`, about 3 s for all dictionaries.

1. Source FK from the exported npz (local TRS per clip joint, bind for missing joints), world transforms in
   MSM2 character space (X left, Y up, Z forward), converted to GTA ped space with
   `M = [[-1,0,0],[0,0,1],[0,1,0]]` (a proper rotation). LH clips mirror the RH source: joints swap LF_/RT_,
   world rotations are conjugated by `S = diag(-1,1,1)`, positions reflected.
2. Target rest pose: player_two bind with `SKEL_ROOT` rotation identity.
3. Rest alignment: per mapped bone, `Q` rotates the target rest bone so that bone->aim joint is parallel to the
   source rest bone->aim joint (hands also align the knuckle line). Bones without an aim inherit the parent's Q.
   This absorbs the different rest poses (MSM2 arms 36 degrees below horizontal, GTA 57 degrees, etc.).
4. Transfer: `R_tgt(f) = R_src(f) R_src_rest^T Q R_tgt_rest` in world space, then a per-frame shortest-arc
   correction so each aimed bone points exactly along its source segment (matters for the spine, where GTA has
   fewer segments). Locals: `L = R_parent^T R`.
5. Root: `SKEL_ROOT` translation = bind + s * (a_body(f) - a_body_rest), s = GTA/MSM2 leg length = 0.9507. The
   clip keeps the body offset relative to the entity (for swings the body hangs up to about 1 m above the ped
   origin); the entity trajectory (MSM2 root motion) is not baked in (no mover tracks) and goes to
   `data/anim/rootmotion/<clip>.json` (GTA ped axes, MSM2 metres, per frame translation and quaternion).
6. Hand contact: where Peter's wrists are closer than 0.12 m (fading out at 0.2 m), Trevor's wrists get
   Peter's wrist-to-wrist offset times s, each moved half way about their midpoint by a two-bone IK on
   upper arm and forearm (elbow kept on its side, hand world rotation kept). In the 2-handed swing clips
   Peter's wrists are 0.093 m apart side by side around the web; step 4 alone left Trevor's 0.16-0.19 m apart
   (wider shoulders). MSM2 itself runs no hand IK in the swing: 0x132ee00 drives the web line, and the clips
   never animate RT_/LF_wristIK.
7. Each dictionary is written as XML, imported with ycdtool, exported back with `ycdtool xml` and re-read; the
   target pose used for checks and renders is rebuilt from that round-tripped data.

Checks printed per clip: round trip max 0.02 degrees on every bone (rebuilding w from float x, y, z); max
direction error between each aimed target bone and its source bone 0.003 degrees, except the arms in hand-contact
frames (up to 14 degrees). Foot heights over the ground match the scaled source within 3 cm on the landing clips,
so no foot IK is applied. Other hand positions follow the arm directions (Trevor's arms are proportionally shorter).

### Dictionaries

| dictionary | clip | MSM2 source | frames at 30 fps |
|---|---|---|---|
| trevorswing@zip | web_zip_fwd | web_zip/web_zip_fwd_spiderman | 81 |
| trevorswing@land | land_tocrouch | landing/land_tocrouch_spiderman | 17 |

Files: `data/anim/ycd/<dict>.ycd` (+ `.ycd.xml`, `.roundtrip.xml`).

### Renders

`anim/render_retarget.sh [frames]` runs headless Blender (`anim/render_retarget.py`) and writes one contact sheet
per clip, `data/anim/renders/<clip>.png`: 5 frames x (front, side) views, MSM2 source left, GTA retarget right,
left side blue, right side red.

### In game

`data/venv/bin/python anim/ingame_shots.py 5` plays every clip on Trevor (flag 1, looped), holds it at phases
0, 0.24, 0.48, 0.73, 0.97 with `anim_hold` and shoots from a script camera 4.5 m in front of and beside the ped.
Sheets: `data/screenshots/anim/<clip>_ingame.png` (single shots `<clip>_p<phase%>_{front,side}.png`).
All 11 clips of the first pack played (`anim_playing` 1 on 109 of 110 shots; the one miss was the last side shot
of `web_swing_rh_a`, which caught the ped back in idle, while the front shot at the same phase played). The swing,
release, kick and handspring clips have since been replaced by the graph's baked classes (section 5).

Reviewed against the Blender renders and an FK prediction from the same camera positions:
- `web_swing_rh_a` at phase 0.48: right arm straight up the web line, left arm out and down, knees bent back,
  body about 0.4 m above the ped origin, the same as predicted. The body goes from horizontal (phase 0) through
  vertical (0.48) to past vertical (0.73) as in the source. `web_swing_lh_a` is the exact mirror.
- Kicks: web arm stays up while the legs kick forward; `kick_lh` mirrors `kick_rh`.
- Release/zip/handspring: tuck and flip poses and the inverted phase match the renders.
- `land_tocrouch`: feet on the ground, hand plant and crouch as in the source.

## 5. Runtime selection and blending

### What MSM2 does

Swing animation is a driver class (named blend graph) in `spiderman_traversal.animset`. The swing state picks
the class hashes from its config (`SwingAnimList[type].{Left,Right}HandData.{IntroAnim,FlopAnim,...}`) and only
writes variables and requests classes; the graph does the blending. `anim/animset_nodes.py <hero> --parse
<Class>` prints a class's node tree and variable bindings, `--group <Group>` a clip group.

#### Class record and node blob (section 0x66CA6C6F records, 0x73CEE17F blobs)

- Record (80 bytes, u32 words): [0] CRC32 name, [1] node count, [3] blob size, [6] variable count, [7] variable
  table offset, [10] transition count, [11] transition table offset, [14..17] blend times in seconds.
- Transition table: sorted {u32 target class hash, f32 seconds}, looked up by 0x28d7da0 (binary search).
- Nodes (refs are u16 blob offset / 4), header {u32 name hash, u8 type, u8 flags, u16 index}. Node types come
  from the `AnimDriver*NodeDef` strings, dispatched in 0x28d75c0:
  - type 1 clip (0x68 bytes): +0x08 f32 phase (a bound variable writes it), +0x2c clip or group lookup key.
  - type 2 BiBlend (0x38): +0x28 u16 a, +0x2a u16 b, +0x2c mode (`kBiBlendNodeType`: 1 Default, 2 Additive,
    3 CombineAdditive, 4 Difference), +0x2d duration source (`kBlendDurationType`: 1 Interpolate, 2 BranchA,
    3 BranchB, 4 BranchC), +0x2e..0x30 aux (`kBlendAuxType`), +0x34 f32 weight.
  - type 5 1-D blend (0x3c): +0x28 u16 flags (bit 0 CombineAdditive), +0x2a u16 child count, +0x2c u16 child
    list, +0x2e u16 range list ({lo, hi} per child), +0x30 f32 input. Child i sits at position hi(i-1) (child 0
    at lo(0)); the two children around the input are lerped. Two children can share a position (a step).
  - type 10 mirror (0x2c): +0x28 u16 child; mirrors the child's pose left/right.
- Variable table (12-byte entries {u32 hash, u16 slot, u16 target, u8 is_list, ...}): the target is a field
  offset / 4 (a clip's +0x08 phase or a blend's +0x30 input), or with is_list a 0-terminated list of them.
- Clip groups (lookup kind 1 without a class record): the lookup's third field is an offset into section
  0x9FD19C20, an inner DAT1 whose entries are {n x (tag key, tag value), -1, -1, clip key}; the clip whose tags
  match the game's tags plays (tags `kFallMode` = AirPose / Skydive / FastFall / Fall, `kIndex`).

#### Blend maths (flattened op kernels, program 0x2921c50)

Poses are 48 bytes per joint (scale, quaternion xyzw, translation). The two lerp kernels (ops 5 and 7,
0x2930ce0 and 0x2931f50, identical code) do `q = normalize((1-u) qa + u qb')` (qb' sign-aligned to qa) and lerp
translation and scale. The additive kernel (op 6, 0x292fa70) applies b onto a with weight w (node weight times
the per-joint weight):

    q = normalize((1-w) qa + w (qb * qa)')     (Hamilton product, delta on the left)
    t = ta + w tb
    s = (1-w) sa + w sa sb

The difference kernel (op 8, 0x2933120) is the only one with conjugates. Additive clips (clip flag 0x40) store
deltas directly: every untouched joint is identity and the `twist_0` pose clips are exactly identity, so no
reference frame is subtracted at runtime. Additive onto additive (both inputs flagged additive) gives
`qb * qa`, a composed delta.

#### Web_Swing_RH_A (127 nodes, blend time 0.35 s)

    Node 55 = Additive(Node 23, wiggle)                    duration from branch B (the wiggle)
    Node 23 = Additive(main web_swing_rh_a @ Swing_Time, Node 47)
    Node 47 = Additive(Node 45, Mirror(lean @ Lean))
    Node 45 = Additive(bend(Swing_Angle2, Bend), twist(Swing_Angle2, Twist))

- twist(a, x): lerp over the five angle poses 000/045/090/135/180 at a = 0, 0.25, 0.5, 0.75, 1 of per-angle
  CombineAdditive blends `2rh_<angle>_twist_l / twist_0 / twist_r` at x = 0, 0.5, 1.
- bend(a, x): same over `2rh_<angle>_bend_r / twist_0 / bend_l` at x = 0, 0.5, 1 (`000_bend_*` are identity).
- lean: `web_swing_lean_2rh`, 11 frames, rolls `a_body` about the forward axis from -90 degrees (Lean 0) to +90
  (Lean 1), phase = Lean, mirrored inside RH_A.
- wiggle: CombineAdditive over `2rh_<angle>_wiggle` (182 frames, max 12 degrees) by Swing_Angle2. Its phase
  has no variable binding, so it runs on time (a 6 s loop).
- Per joint: `q = W * mirror(L) * T * B * M` (all weights 1). `Web_Swing_LH_A` uses the same clips with the lean
  unmirrored and a mirror node over the whole tree, so LH = mirror(RH tree with plain lean) and a given Lean
  value rolls the body the same way for both hands.

The graph interpreter is engine code; the swing state only writes variables with
`fn_28cebc0(anim_ctx, crc32(name), float)` (707 call sites in the exe). Swing writers:

| variable | writer | value |
|---|---|---|
| Swing_Angle | fn_132c290 (+0x2d8) | sat(arc angle +0x210 / 90), never decreases (max(prev + 0.05 dt, new)) |
| Swing_Angle2 and Swing_Time | fn_132c290 (+0x2dc) | sat(arc angle / 180); variants with +0x2ed/+0x2ee flags map [0, 360) to [0, 0.667] or [0.667, 1]; mode 3 clamps to <= 0.49, mode 5 to >= 0.51; kept monotonic (+0.002 minimum step) |
| Pitch_Offset | fn_132c290 (+0x2ac) | MoveTowards at rate 3 toward sat((signed angle between two vectors in degrees + 90) / 180) |
| Direction_Pitch / Direction_Yaw | fn_132c290 | from atan2 of a direction vector, normalised to [0, 1] |
| Lean, Lean_Inverted | fn_132c290 | lean input |
| 0xb26c1350 (name unknown) | fn_132c290 | xmm10 |
| Twist | fn_132d160, fn_132daf0 (+0x2a4) | SpringStep toward 0.5 +- 0.5 sat((abs(+0x288) - 5) / 55) sat(6.667 x) |
| Bend | fn_132d7d0 (called after Twist) | ported (`SwingBend`); 0.497..0.519 over the recorded swings |
| all five graph variables | fn_11b3510, fn_11b4bd0 | reset on (re)entry |
| Aim_Vertical, Aim_Horizontal, Direction_Pitch, 0x8f07d7bd | fn_139caf0 (web-zip states vf35) | aim at the zip target in the actor frame; arrival = Sat(distance / (Intercept + Speed)); ported (`ZipAnimVars`) |
| Direction_Pitch | fn_12d2800 (AirDive) | from the velocity pitch; ported (`DivePitch`) |

All nine swing animation functions are ported bit-exact in `port/anim/swing_anim.cpp` (test `anim_swing`).
Recorded ranges (anim1, 1509 frames): Swing_Time 0.066..0.676, Twist 0.30..0.50, Lean 0.10..0.78, Bend
0.497..0.519.

Key point: `Swing_Time` (the main clip's phase) is the normalised arc angle, not wall-clock time, and
`Swing_Angle2` (the pose axis) is the same value. So the clip timeline is indexed by the swing's position on its
arc, and the angle poses line up with the timeline.

### Plan for GTA

1. The ported swing state (swing workstream) computes the same variables from its own state: arc angle (+0x210),
   the twist input (+0x288), bend, lean. Port the writers listed above together with the swing processor (they sit
   in the same functions as the physics already being ported).
2. Main clip phase: play `trevorswing@swing web_swing_rh_a` (or `_lh_a`, picked from the swing hand) looped with
   rate 0 and set its phase to `Swing_Time` every frame with `SET_ENTITY_ANIM_CURRENT_TIME` (proven: the plugin's
   `anim_hold` does exactly this).
3. Pose layers (twist/lean): baked offline (done, `anim/bake_swing.py`). Because Swing_Angle2 equals the phase,
   each (Twist, Lean) pair becomes one full-body clip over the whole arc: Node 23 evaluated per frame with
   Swing_Time = Swing_Angle2 = frame / 180 and Bend = 0.5 (identity; the recorded Bend stays within 0.02 of it).
   Dictionary `trevorswing@swingvar` (2.4 MB): clips `web_swing_{rh,lh}_t<T>_l<L>` for T in {0, 50, 100} and
   L in {0, 25, 50, 75, 100} (percent), 181 frames each; `t50_l50` equals `web_swing_rh_a` within 0.05 degrees.
   Round trip 0.018 degrees, direction error 0.003 degrees. Runtime: split each grid cell (Twist step 0.5,
   Lean step 0.25) into two triangles and play the three variants of the triangle holding (Twist, Lean) with
   barycentric weights (`TASK_SCRIPTED_ANIMATION` takes three clips with weights), all at phase Swing_Time.
   `anim/bake_swing.py --check`: this blend is within 1.1 degrees (local joint rotation) of the exact tree at
   off-grid points. Renders: `data/anim/renders/swingvar/sheet_f090.png`. Twist moves Trevor's web hand by up
   to 1.07 m, Lean by 1.8 m at the extremes. The wiggle layer is not baked (time-based, 12 degrees max).
4. Transitions: swing, Jump and Fall states play the graph's layer-0 class (the release, jump and kick classes
   included); zip / launch pull / land clips are one-shots started on state changes, blended in over 0.25 s, their
   phase running on time.
5. Root motion: the port moves the ped (the swing is physics-driven in MSM2 too); clips stay in place. The
   rootmotion JSON is only needed for one-shots whose travel is authored (launch, handspring, zip ends).

## 6. Open problems

- The mapping from command mode to op kernel is inferred from the kernel maths (only op 6 multiplies without a
  conjugate); the op emitter that reads the command mode byte is reached indirectly and was not traced.
- Per-joint weights of the additive kernel are assumed 1 (no bone masks found in the swing classes).
- The baked variants play in game (below); the 3-clip barycentric blend still depends on
  `TASK_SCRIPTED_ANIMATION` accepting custom dictionaries (otherwise switch to the nearest variant), not tried.
- The 0xb26c1350 variable name is unknown. The intro groups have no `kFallModeFall` entry; which intro clip a
  plain fall gets is not known yet (section 8).
- Body origin and web arm IK: section 7.

## 7. Host conventions (for the gta workstream)

### 7.1 Body origin: port position vs ped origin

- The traversal's position (`Output.pos`, `Observed.pos`, every `pos` in the port) is the MSM2 actor origin. It is
  on the ground plane under the rest pose (at the feet), and it is the point the swing physics keeps at line length
  from the attach point (`docs/re/swing-physics.md`).
- The MSM2 actor frame stays upright while swinging: over the 946 recorded swing frames of
  `dev/anim1-swing_jump_chain` the actor up axis is within 0.044 degrees of world up. All body tilt comes from the
  clips, so the ped only needs the traversal's facing as heading, with no pitch or roll.
- The retargeted clips are posed relative to Trevor's rest pose. In ped space (x right, y forward, z up, metres)
  the MSM2 actor origin maps to `O = SKEL_ROOT bind - s * a_body_rest = (0, 0.0071, -0.0187) - 0.9507 * (0, -0.0519,
  1.0115) = (0, +0.0564, -0.9803)`.
- Rule: **GTA ped origin = P + 0.9803 * up - 0.0564 * forward**, with P the traversal position, up = world up and
  forward = the traversal facing (horizontal, unit). In GTA axes: `toGta(P) + (0, 0, 0.9803) - 0.0564 *
  toGta(forward)`. The same offset must be removed when observing: `Observed.pos = toMsm2(ped coords) - 0.9803 *
  up + 0.0564 * forward_prev`, and the commanded velocity is `(ped target - ped now) / dt`.
- The host does not apply this offset yet: `Host::tick` passes the ped coords straight through as the MSM2
  position, and only the stand-in subtracts 1.0 m in its ground query. As a result every clip body sits 0.98 m
  higher than MSM2 puts it (swing: hand above the rope end; landing: feet 0.98 m above the ground), and the ported
  ground and landing checks see the hero 0.98 m higher than it is.

### 7.2 Web arm IK (hand on the web line)

In game (2026-09-30, `anim/ingame_ik.py`): with `web_swing_rh_t50_l50` held at phase 0.48 (arm straight up),
`SET_IK_TARGET(ped, 4, 0, 0, T, 0, 100, 100)` re-applied every frame with T 25 m along the rise-phase rope
direction turns the right arm from vertical onto the line from the chest to T (side view), so the native arm IK
works on top of a custom clip held with `SET_ENTITY_ANIM_CURRENT_TIME`. Sheet
`data/screenshots/anim/ik_web_swing_rh_t50_l50.png`. Not measured numerically (the plugin has no bone query).

MSM2 does not put the hand on the line by IK. The line is drawn from the hand joint to the attach end
(0x132ee00, on the web-line system [cache+0x2e8]: 0.35 s after entry (+0x110, fn_1328600) 0xaac7a0 acquires
line +0x10c from hand +0x114, `0xab5290(line, attach, XfB(attachXf, pointB))` sets the far end, the near end
follows the hand), and
the swing poses (`Swing_Angle`, `Direction_Pitch`/`Direction_Yaw`, `Pitch_Offset`, `Twist`, `Lean`) aim the arm up
the rope. In the actor frame the rope direction changes with the phase (mean local direction (0.00, 0.57, 0.70) in
the rise, (-0.23, 0.83, 0.25) in the release phase; lines are 21-64 m long). Trevor's arms are shorter and the
baked variants only approximate the blend, so the host adds a two-bone IK on the web arm:

1. Web arm: `AnimState.rightHand` selects `SET_IK_TARGET` part 4 (right arm) or 3 (left arm); the hand bone is
   `SKEL_R_Hand` 57005 or `SKEL_L_Hand` 18905. The host currently always draws from the right hand.
2. Target: the line anchor B (`Output.lineAnchor`, the MSM2 `XfB(attachXf, pointB)`). The native solver is GTA's
   two-bone arm IK (upper arm and forearm, elbow bend in the plane of the animated pose). With a target 21-64 m
   away the arm points straight at B, so shoulder, hand and B are collinear.
3. Every frame while `Output.line`: `SET_IK_TARGET(ped, part, 0, 0, B.x, B.y, B.z, 0, 100, 100)` (blend in and
   out 100 ms). Not during release, jump, zip, launch or land clips (the line is gone, `Output.line` is false).
4. Line visual: from the IK'd hand bone to B. `GET_PED_BONE_COORDS` returns the pose of the last update, while the
   ped moves by the commanded velocity during this frame; draw from `hand + v_cmd * dt` so the line end stays on
   the hand at 30 m/s.

### 7.3 MSM2's IK on Trevor's skeleton (bone override, claude-bones)

GTA plays the baked clips through its anim tasks; the solved IK pose reaches GTA through a write into the ped's
skeleton after GTA composes it.

- Where GTA writes the skeleton: each of the ped's three motion trees (anim director +0x48 components 1-3, vtable
  0x2699d50; the tree is the component's +0x20, its frame state S the tree's +0x1e0) runs update 0x22de040, compose
  0x22ddad0 and finish 0x22ddfc0 as chained jobs on GTA's workers (0x22ddd10). The compose ends with toSkeleton
  0x22d6c00 when S +0xf1 is set (S +0x60 the skeleton's matrices, +0x80 parents, u16 +0xe6 bones); the finish job
  calls 0x22dd7c0(S, record) and only then signals the tree done. On the player (memory dumps veh-drive-19,
  vehicle-player-inputs-1004) the phase 0 and phase 2 trees have +0xf1, phase 1 not; all three share one skeleton.
  0x22dd7c0's creature calls (0x1d41a50 / 0x1d41970 / 0x1d41920, only with S +0xf2) do not rewrite the skeleton (the
  skeleton component's 0x1d43150 skips the frame with the flag GTA passes).
- The ped's skeleton: CPed +0x50 -> +0x30 crCreature -> +0x20 crSkeleton (+0x10 locals, +0x18 objects, u32 +0x20
  282 bones; `docs/re-gta/structures.md`). Matrices are 0x40-byte row-vector affines (object = local * parent object,
  root object = root local, checked to 1e-7 on a dump), ped space, the fourth lane of each row undefined (junk). The
  bone order is depth-first with contiguous subtrees, player_two.yft's (the indices of data/anim/ik/trevor.tsik).
- Hook (gta/plugin/src/bonehook.cpp): MinHook on 0x22dd7c0 in TrevorSwingCore.dll (the inline-hook mechanism of
  TrevorSwingRE.asi, safe in story mode per `docs/re-gta/protection.md`; removed at core unload after the workers
  leave it). After the original, when S +0xf1 is set and S +0x60 is the player's skeleton, it applies the host's
  latest BoneTargets with msm2host::BoneOverride (bones.h): twice a frame, each time on a freshly composed pose.
- What is applied: the wall crawl's IK (HostWallCrawl's pass on Peter's pose, `docs/re/ik.md`), per stored chain
  (legs, arms) the turn and shift Peter's end joint took in the solve, expressed in the ped's frame as the host sets
  it that frame, applied to Trevor's composed end joint; then msm2::ik::SolveActor on Trevor's rig over the composed
  objects with the slot's weight and flags, and the chain joints' locals rebuilt from the solved objects. Only the
  chains' joints (locals) and their subtrees (objects) change; outside the crawl (and on a perch, where MSM2 runs no
  IK: claude-perchik) nothing is written. tests/host/bones_host checks the selection, the kept junk lanes, object =
  local * parent object and the end joints on target.
- Retarget contact for the crawl hands (not MSM2): an arm whose chain has a wall contact gets its target moved along
  the contact normal so Trevor's lowest finger joint (anim/bonemap.tsv's 15 per hand) sits at Peter's lowest finger
  joint height above the contact plane after the solve, times s. MSM2's crawl IK keeps each limb's clip height above
  the wall, and the retargeted crawl clips put Trevor's fingers 1-7 cm into the face (docs/log/claude-crawl.md), so
  the IK alone leaves them there. Box world (wallcrawl_host): Peter's lowest finger joint 0.034 m above the face on
  average in Idle / Move.

## 8. Fall-to-swing handover (free fall into swing)

GOAL: on a free-fall RT press the swing animation blends from GTA's fall pose. This section is what MSM2 does
at that moment and what the host has to reproduce.

### 8.1 Blend-in rule (graph request 0x28c7080 -> 0x28d0580 -> 0x28d0620 -> 0x28cff60)

Every class change is a crossfade: the new instance blends in over `secs` (0x28dab40) while the previous
instances blend out over the same `secs` (0x28daba0(prev, secs, 1)).

    secs = T * scale
    scale = request blend, or graph+0x68 when the request passes a negative blend (the swing always passes -1);
            graph+0x68 is 1.0 (set in the graph constructor 0x28c6230)
    T = new class word 15                         if the layer has no current instance
        new class word 17                         if the current instance is the same class
        current class transition entry[new]       if the current class has one (0x28d7da0)
        new class word 14                         otherwise
    "current instance" = the layer's handle [graph+0xe0][layer] (the last request on that layer), not the
    other instances still blending out; all instances of the layer with flag 0x80000 then blend out over secs.

(class words 14..17 are copied to instance +0x41c..+0x428 by 0x28d8ef0; word 16 is not used by the chooser.
Word 16 is the time an overlay layer is released with: Air_Lean (words 0.25 / 0.25 / 0.05 / 0.25) is faded out
over 0.05 s by 0x28d1aa0 in the frame of every swing intro request.)

Checked on recordings by `anim/blend_rule_check.py`: for every request of the swing processor, the seconds the
engine passes to anim_blendin equal the rule (bit-exact). Sessions `dev/anim2-{swing_jump_chain,swing_dive}`,
`dev/anim3-{point_launch,web_zip,zip_wall,swing_dive,fall_rt130}` (all Miles, the test set hero): 0 mismatches
over 200 requests (intro, flop, swing, kick, grip and wall-run-to-swing classes). The "transition" branch is hit
by Web_Swing_Intro_From_FastFall_{RH,LH}_A after Web_Swing_Side_Jump_High / Stand_Sprint_Jump_Backflip (0.25),
Web_Swing_RH_A after a kick (0.25) and kick B after kick A (0.15). anim3-web_zip frame 3837 has two instances
with a transition into Web_Swing_Kick_2RH_A (0.35 and 0.15); the engine used the current one's (0.15). The "no
current instance" and "same class" branches were not hit (they are read from 0x28cff60 only).

In `dev/anim3-fall_rt130` the RT press did not give a free-fall swing entry: Fall_Cycle -> Air_ToDive (0.15),
then a wall (Wall_Run_Intro_R, Wall_Run) and the swing through Wall_Run_Jump_Spin_Rt_ToSwing_RH (word 14, 0.16)
and Web_Swing_Intro_Flop_RH (0.20). The free-fall entries below (Air_Lean + Fall_Land -> Web_Swing_Intro_*) are
from anim1/anim2.

### 8.2 What MSM2 plays (anim1 `dev/anim1-swing_jump_chain`, Miles, 60 fps, first swing from free fall)

| frame | request (hero graph) | T (s) | why |
|---|---|---|---|
| 2752-2757 | Air_Lean | | fall pose (class words 0.25 / 0.25 / 0.05 / 0.25) |
| 2786 | Fall_Land | 0.25 | requested 3 frames before the swing, still airborne; playing at the RT press |
| 2789 | Web_Swing_Intro_2LH (IntroAnim) | 0.15 | word 14; Air_Lean / Fall_Land have no transition to it |
| 2799 | Web_Swing_Intro_Flop_2LH (FlopAnim) | 0.20 | word 14; Intro_2LH has no transition table |
| 2799-2811 | Web_Swing_Grip_LH / _2LH / _2RH | | hand grip layer classes |

The requests come from the ported `SwingRequest` (0x132e260): phase 1 requests `animStart` (the swing type's
IntroAnim), the next phase `animRise`/`animSwing` (the FlopAnim here). The class hashes come from the swing
config `SwingAnimList[type].{Left,Right}HandData`: types 1 and 3 use Web_Swing_Intro_2LH / 2RH, types 12-14 use
Web_Swing_Intro_From_FastFall_{LH,RH,2LH,2RH}_A.

Blend times of the entry classes (word 14; Peter's animset, which the GTA clips come from; Miles differs only
where noted) and the classes with transitions into them:

| class | word 14 (s) | transitions into it |
|---|---|---|
| Web_Swing_Intro_{LH,RH,2LH,2RH} | 0.15 | Fall_AirPose_To_FastFall, Fall_Skydive_To_FastFall: 0.25 |
| Web_Swing_Intro_From_FastFall_{RH,LH}_A | 0.10 (Miles 0.15) | Miles: Web_Swing_Side_Jump_High, Web_Swing_Jump_High, Stand_Sprint_Jump_Backflip, Swing_Intro_to_Air, Trick_Style_*_Outro: 0.25; Trick_Kick_Style_*: 0.15 |
| Web_Swing_Intro_From_FastFall_{2RH,2LH}_A | 0.05 | same as above |
| Web_Swing_Intro_Flop_{LH,RH,2LH,2RH} | 0.20 | |
| Web_Swing_{RH,LH,2RH}_A | 0.35 | Web_Swing_Kick_{RH,LH}_{A,B}: 0.25 |

Recorded swing entries (anim2, Miles): Intro_2LH / LH / RH / 2RH 0.15 (previous Air_Lean + Fall_Land or a fall
class without transitions), then Intro_Flop_* 0.20 about 10-11 frames later, then Web_Swing_*_A 0.35;
From_FastFall_RH_A / LH_A 0.25 (previous Web_Swing_Side_Jump_High or Stand_Sprint_Jump_Backflip),
From_FastFall_2RH_A 0.05.

Intro_2LH (34 nodes):

    Additive(Additive(entry(Swing_Angle), fromair_lean @ Lean), twist)
    entry(a) = lerp of the groups Web_Swing_Intro_Fwd_2LH_Group / _Fwd_U045_ / _Fwd_U090_ at a = 0, 0.5, 1
    twist    = CombineAdditive blend of web_swing_intro_{high,mid,low}_2rh_twist @ Twist; its input is unbound
               (0), so only `high` plays, at phase Twist

Each entry group picks its clip by the hero's `kFallMode` tag (`anim/animset_nodes.py peter --group ...`):
AirPose -> `web_swing_intro_fromairaggro_fwd[_u045|_u090]_2lh`, Skydive -> `web_swing_intro_fromskydive_*`,
FastFall -> `web_swing_intro_fromfastfall_*` (24 frames at 30 fps). There is no entry for `kFallModeFall`. The
fall cycle itself uses the same tag (`Fall_Cycle_Group`: AirPose -> air_1..4 by kIndex, Skydive -> skydive,
FastFall -> fastfall, Fall -> fall_cycle).

Flop_2LH (33 nodes, 41-frame clips):

    Additive(Additive(flop(Flop), fromair_lean @ Lean, w 0.7), web_swing_pitch_2rh @ Pitch_Offset)
    flop(x) = 090_l -> 090_fwd_l for x in [0, 0.5], 090_fwd_r -> 090_r for x in [0.5, 1]

### 8.3 What the host needs

1. Implement `AnimGraph::Request(class, blend)` for the port's hero graph: map the class hash to the GTA clip
   and compute `secs` with the rule of 8.1 from the class table (blend words and transitions, printed by
   `anim/animset_nodes.py peter --parse <Class>`; the values the swing entry needs are in the table above).
2. At the handover the ped is in GTA's own fall task/clip, which has no MSM2 class. Treat it as the previous
   instance with no transition table: the intro blends in over its word 14 (0.15 s for Web_Swing_Intro_*,
   0.10 s for From_FastFall_{RH,LH}_A, 0.05 s for From_FastFall_{2RH,2LH}_A). `TASK_PLAY_ANIM` blend-in speed =
   1 / secs (6.67 for 0.15), and the fall anim blends out at the same rate. This is a full-pose crossfade from
   whatever pose GTA shows, which is what MSM2 does from Air_Lean + Fall_Land. If the ported fall state reports
   a FastFall transition class (Fall_AirPose_To_FastFall / Fall_Skydive_To_FastFall) as the previous class,
   the rule gives 0.25 s instead; the host applies the rule with that class, not a fixed number.
3. 10 frames later (0.167 s, driven by the port's phase change) crossfade to the Flop clip over 0.20 s, then
   the swing classes (Web_Swing_RH_A etc., 0.35 s) and their baked variants (section 5).
4. The intro clip must match the fall mode the ported fall state reports (AirPose / Skydive / FastFall) and the
   rope elevation (Swing_Angle: fwd 0, u045 0.5, u090 1, blended between).
5. Baked clips (`anim/bake_swing.py`, the trees above evaluated per frame, then retargeted):
   - `trevorswing@intro` (85 clips, 24 frames at 30 fps): `web_swing_intro_{2lh,2rh}_<mode>_a<A>_l<L>` for
     mode in airpose / skydive / fastfall, Swing_Angle A in {0, 50, 100} %, Lean L in {0, 25, 50, 75, 100} %,
     Twist 0.5 (the recorded entry has Twist 0.5). `2rh_skydive_a100_*` does not exist: MSM2's
     `Web_Swing_Intro_Fwd_U090_2RH_Group` has no Skydive clip.
   - `trevorswing@flop` (40 clips, 41 frames): `web_swing_flop_{2lh,2rh}_f<F>_l<L>` for Flop F in {0, 49, 50,
     100} % (49 and 50 are the two sides of the step at 0.5) and the same Lean values, Pitch_Offset 0.5.
   - Recorded entry values (anim1 frames 2789-2850): Swing_Angle 0.42-0.46 at the intro, Lean from 0.85 down to
     0.47, Flop 0.12, Pitch_Offset 0.42-0.50, Twist and Bend 0.5. The host blends the grid like the swing
     variants (3-clip barycentric) with phase = time since the request / clip length.
   - Renders: `data/anim/renders/intro/sheet.png`.
6. `SwingAnimList` is one config for both heroes (`configs/hero/hero_swinganimconfig.config`, no hero variants),
   so Peter requests the same classes as the Miles recordings; only the animset data differ (clips, and blend
   words such as From_FastFall_RH_A 0.10 vs 0.15). Still open: which fall mode (kFallMode) and fall class the
   port's fall state reports at the RT press (fall state workstream).

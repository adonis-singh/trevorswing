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
- Sequences split the frames every `SequenceFrameLimit` frames and overlap by one frame. Rotations: three float
  channels plus `CachedQuaternion1`/`2` with `QuatIndex` = the component rebuilt as +sqrt(1 - others^2). We
  write x, y, z as RawFloat channels and rebuild w (`QuatIndex` 3, quaternion flipped so w >= 0).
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
6. Each dictionary is written as XML, imported with ycdtool, exported back with `ycdtool xml` and re-read; the
   target pose used for checks and renders is rebuilt from that round-tripped data.

Checks printed per clip: round trip max 0.02 degrees on every bone (rebuilding w from float x, y, z); max
direction error between each aimed target bone and its source bone 0.003 degrees on all 11 clips. Foot heights over the ground match the scaled
source within 3 cm on the landing clips, so no foot IK is applied. Hand positions follow the arm directions
(Trevor's arms are proportionally shorter).

### Dictionaries

| dictionary | clip | MSM2 source | frames at 30 fps |
|---|---|---|---|
| trevorswing@swing | web_swing_rh_a | swing/web_swing_rh_a_spiderman | 181 |
| trevorswing@swing | web_swing_lh_a | same, mirrored | 181 |
| trevorswing@release | web_swing_release_mid | swing_release/web_swing_release_mid_spiderman | 81 |
| trevorswing@release | web_swing_jump_mid | swing_jump/web_swing_jump_mid_spiderman | 93 |
| trevorswing@kick | web_swing_kick_rh | swing_kick/web_swing_kick_rh_spiderman | 18 |
| trevorswing@kick | web_swing_kick_lh | same, mirrored | 18 |
| trevorswing@zip | web_zip_fwd | web_zip/web_zip_fwd_spiderman | 81 |
| trevorswing@launch | webzip_tohandplant_fwd_short | point_launch/webzip_tohandplant_fwd_short_spiderman | 11 |
| trevorswing@launch | handspring_fwd | point_launch/handspring_fwd_spiderman | 34 |
| trevorswing@land | air_toland | landing/air_toland_spiderman | 14 |
| trevorswing@land | land_tocrouch | landing/land_tocrouch_spiderman | 17 |

Files: `data/anim/ycd/<dict>.ycd` (+ `.ycd.xml`, `.roundtrip.xml`).

### Renders

`anim/render_retarget.sh [frames]` runs headless Blender (`anim/render_retarget.py`) and writes one contact sheet
per clip, `data/anim/renders/<clip>.png`: 5 frames x (front, side) views, MSM2 source left, GTA retarget right,
left side blue, right side red.

`web_swing_release_mid` and `web_zip_fwd` look alike: the two MSM2 source clips are identical from frame 20 on
(same flip), and differ only in the first 20 frames.

### In game

`data/venv/bin/python anim/ingame_shots.py 5` plays every clip on Trevor (flag 1, looped), holds it at phases
0, 0.24, 0.48, 0.73, 0.97 with `anim_hold` and shoots from a script camera 4.5 m in front of and beside the ped.
Sheets: `data/screenshots/anim/<clip>_ingame.png` (single shots `<clip>_p<phase%>_{front,side}.png`).
All 11 clips play (`anim_playing` 1 on 109 of 110 shots; the one miss is the last side shot of
`web_swing_rh_a`, which caught the ped back in idle, while the front shot at the same phase played).

Reviewed against the Blender renders and an FK prediction from the same camera positions:
- `web_swing_rh_a` at phase 0.48: right arm straight up the web line, left arm out and down, knees bent back,
  body about 0.4 m above the ped origin, the same as predicted. The body goes from horizontal (phase 0) through
  vertical (0.48) to past vertical (0.73) as in the source. `web_swing_lh_a` is the exact mirror.
- Kicks: web arm stays up while the legs kick forward; `kick_lh` mirrors `kick_rh`.
- Release/zip/handspring: tuck and flip poses and the inverted phase match the renders.
- `land_tocrouch`: feet on the ground, hand plant and crouch as in the source.

## 5. Runtime selection and blending

### What MSM2 does

Swing animation is a driver class (named blend graph) in `spiderman_traversal.animset`, e.g. `Web_Swing_RH_A`
(127 nodes, blob decoded partly in `docs/log/anim.md`):

- node records: 37 clip nodes (type 1, 104 bytes, clip lookup key at +44), 18 blend nodes (type 5, input count and
  u16 indices into the class parameter area), 4 type-2 nodes and one root (type 0xA) that declares the driver
  variables `Twist`, `Swing_Angle2`, `Bend`, `Swing_Time`, `Lean`, followed by transitions to the
  `Web_Swing_Kick_*` classes with blend times 0.15 / 0.25 s.
- parameter area: 1D blend-space sample positions in [0, 1]: five angle poses at 0, 0.25, 0.5, 0.75, 1 (clips
  000/045/090/135/180) with triangular weights, twist l/0/r at 0, 0.5, 1, bend l/r.
- the main clip `web_swing_rh_a` (non-additive), the 2RH pose clips (2 frames each, additive, 160 joints), the
  lean clip (`web_swing_lean_2rh`, 11 frames, additive) and five wiggle clips (182 frames, additive, 112 joints).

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
| Bend | fn_132d7d0 (called after Twist) | not read yet |
| all five graph variables | fn_11b3510, fn_11b4bd0 | reset on (re)entry |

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
3. Pose layers (twist/bend/lean): bake offline instead of blending additives in GTA. Because the angle axis equals
   the phase, each (twist, bend) combination becomes one full-body clip over the whole arc:
   main(p) + pose(angle = p, twist, bend) + lean. Retarget the baked MSM2 poses with the same pipeline. Blend the
   three nearest variants at runtime with `TASK_SCRIPTED_ANIMATION` / `PLAY_ENTITY_SCRIPTED_ANIM` 3-way blends and
   update weights and phase each frame with `SET_ANIM_WEIGHT` / `SET_ANIM_PHASE`; fall back to switching the
   nearest variant with `TASK_PLAY_ANIM` blend-in 0.15 s if those natives do not take custom dictionaries.
4. Transitions: release / jump / kick / zip / launch / land clips are one-shots started on state changes with the
   graph's blend times (0.15 s into kicks, 0.25 s otherwise); their phase runs on time.
5. Root motion: the port moves the ped (the swing is physics-driven in MSM2 too); clips stay in place. The
   rootmotion JSON is only needed for one-shots whose travel is authored (launch, handspring, zip ends).

## 6. Open problems

- Additive pose clips: the composition order MSM2 uses (base * delta or delta * base, and the reference pose) is
  not confirmed, so the baked twist/bend/lean variants of step 3 are not built yet.
- Type-2 and type-5 node fields are only partly decoded (input lists, weights by u16 index); `Bend` writer and
  the 0xb26c1350 variable name are not read yet.
- The swing clips keep the body offset relative to the MSM2 entity; the port must use the same entity origin
  (MSM2: at the feet in the rest pose; GTA ped origin is about 1 m above the feet), otherwise Trevor floats or
  sinks by the difference. The clips here map MSM2 rest to GTA rest.
- Hands: arm directions are exact, but Trevor's shorter arms put the hand a few cm lower on the web line; add a
  two-bone IK on the web arm at runtime if the web attach point must be exact.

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

MSM2 does not put the hand on the line by IK. The line is drawn from the hand joint to the attach end
(0x132ee00: `0xab5290(line, attach, XfB(attachXf, pointB))` sets the far end, the near end follows the hand), and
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

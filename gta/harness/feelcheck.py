"""The user's failure checks on a plugin log (board 10-02 01:50) and the contact sheet every RESULT shows.

On traversal frames a clip plays (anim_playing, read on frame + 1: it reports one tick late, anim-blend 14:59) on at
least 90%, and no run of more than ANIM_DROP_MAX_ROWS traversal rows asks for a clip GTA does not play (anim_dropped:
a new task starts within 3 rows on 148 renders of 10-05 / 10-06; hb2b-20261006-050013 air_tricks lost its fall clip
for 74 rows and Trevor stood upright in the air), and the root bone turns at most 60 deg per frame, the hand-over step included; a fall line (voice *FALL*
while speech_any or pain) starts only in a fall (host_fall: the host's fall-task flag the voice uses, bc9d8faa; or
GTA's own) and is not playing once Trevor is on the ground. In a swing the entity (the host's actor) faces off the
velocity no more than MSM2's actor in that swing class and phase (msm2limits.py; user 18:31). From the user's 13:05 rule: for LANDING_S after a hand-back GTA's ped neither falls
nor ragdolls and its root bone stays upright; and the camera's offset from Trevor and its view direction change per
frame no more than MSM2's camera in that state on the test set (msm2limits.py), on traversal frames and for LANDING_S
after a hand-back (held to the handing-back state), and on a frame where the state changes or hands back, no more
than the larger limit of the two states (GTA's side of a hand-back is a landing). No cut at a hand-over or
hand-back: there the camera's position changes its motion (cut_excess) no more than MSM2's 99th percentile in the
states on either side (MSM2 has no camera hand-over, and its maxima include its own snaps: 2.5 m into JumpLand off a
wingsuit, demo30's hand-back cuts 1.3-2.0 m).

lint (user's 10-05 complaints, each on host rows, held to MSM2's own limits in data/gta/msm2_limits.json "lint",
msm2limits.py lint): camera lag (the follow camera further from the hero than MSM2's for the state, or growing faster
over LAG_ROWS rows: the parked camera of a landing), foot slide (a hero on the ground faster than MSM2's ground speed
in the state after its entry rows, or legs standing still while he travels), pose snap (a bone turning faster than
MSM2's clips of the state turn it), hand-back snap (the same pose limit and MSM2's largest speed change into
an on-foot state, across a host -> GTA hand-back), penetration (the body or the camera inside GTA's collision, tse_ray).

Authored cuts (authored_cuts): a layer-0 class whose blend-in in MSM2's graph data is 0 s (Fastfall_Land_Roll,
Crawl_ToWallJump) cuts to its clip's first frame in one frame in MSM2 too (claude-feel 10-06); the pose step of that one
row is not held to a clip rate, neither by pose_snap nor by the root step. Every other row, and every class change with
a non-zero blend-in, is.
"""
import csv
import functools
import itertools
import json
import math
import struct
import subprocess
from pathlib import Path

import numpy as np

ANIM_PLAYING_MIN = 0.9
ANIM_DROP_MAX_ROWS = 3
ROOT_STEP_MAX = 60.0
LANDING_S = 2.0
UPRIGHT_MIN = 0.5  # root bone z axis . world up; crouch landing >= 0.85, lying after it <= 0.1 (demo30 4124: -0.13)
FACING_MIN_SPEED = 2.0  # m/s; slower has no heading to face
# share of a segment's video frames equal to one of the 6 before: a stalled PipeWire capture cycles through a few stale
# buffers (demo37-20261002-184959: 1.0 in every segment); live video 0.08-0.40 (demo38-20261002-185919, launch perched)
VIDEO_REPEATS_MAX = 0.8
ROOT = Path(__file__).resolve().parents[2]
MSM2_LIMITS = ROOT / "data/gta/msm2_limits.json"
SKELETON = ROOT / "data/anim/gta_skeleton_player_two.json"
TSE_RAY = ROOT / "data/build-head/latest/build/engine/tse_ray"
LAG_ROWS = 30  # camera lag window (rows = script frames)
ENTRY_ROWS = 8  # rows a state needs before its ground speed counts (MSM2's JumpLand brakes from 8-9 to 4.6 m/s in 4-8)
SLIDE_V_MIN, SLIDE_ROWS, STRIDE_MIN = 3.0, 15, 0.3  # legs standing still: travel m/s, window, foot-to-body travel ratio
RUN = 3  # rows in a row a speed or penetration finding needs
SNAP_MARGIN = 1.5  # a pose blend turns a bone up to this much faster than either clip does
BLEND_ROWS = 12  # rows after a state change MSM2's clips of the state before still count for a bone's rate limit
PED_ORIGIN_M = 1.0  # the host ped's origin is this far above its feet (sbs_diff.PED_ORIGIN)
CAMERA_RADIUS_M = 0.18  # the camera eye's clearance (near plane and collision margin) like a bone's BODY_RADIUS
PEN_DEPTH_M = 0.08  # the skin is inside collision when a surface is this much nearer than the bone's radius
FLOOR_NZ = 0.7  # a surface whose normal points this far up or down is a floor or ceiling
RAY_FLAGS = 19  # map, vehicles, objects: what the host's own queries test (sbs_host.RAY_FLAGS)
# bones that carry the retargeted pose (anim/bonemap.tsv without fingers and the entity root)
POSE_BONES = ("SKEL_Pelvis", "SKEL_Spine_Root", "SKEL_Spine0", "SKEL_Spine1", "SKEL_Spine2", "SKEL_Spine3", "SKEL_Neck_1",
              "SKEL_Head", "SKEL_L_Clavicle", "SKEL_L_UpperArm", "SKEL_L_Forearm", "SKEL_L_Hand", "SKEL_R_Clavicle",
              "SKEL_R_UpperArm", "SKEL_R_Forearm", "SKEL_R_Hand", "SKEL_L_Thigh", "SKEL_L_Calf", "SKEL_L_Foot",
              "SKEL_L_Toe0", "SKEL_R_Thigh", "SKEL_R_Calf", "SKEL_R_Foot", "SKEL_R_Toe0")
# bone -> body half thickness (m) around its centre: closer than that to collision and the skin is inside it (Trevor's
# trunk and thighs at the retarget's rest pose; hands and feet touch walls by design and are not tested)
BODY_RADIUS = {"SKEL_Pelvis": 0.15, "SKEL_Spine1": 0.15, "SKEL_Spine3": 0.15, "SKEL_Head": 0.10, "SKEL_L_Thigh": 0.10,
               "SKEL_R_Thigh": 0.10, "SKEL_L_UpperArm": 0.06, "SKEL_R_UpperArm": 0.06}
# host state -> MSM2 clip categories (data/msm2/anim/<hero>/<category>) whose rates bound its poses; states not listed
# take every traversal category (all but "other", which holds the combat finishers)
POSE_CATEGORIES = {"jump": ("fall", "landing"), "fall": ("fall", "landing"), "airdive": ("fall",), "glide": ("fall",),
                   "swing": ("swing", "swing_intro", "reswing", "corner_swing", "swing_kick"),
                   "swing_kick": ("swing_kick", "swing"), "swing_release": ("swing_release",),
                   "swing_jump": ("swing_jump",), "zip": ("web_zip",), "point_launch": ("point_launch",),
                   "launch_jump": ("point_launch",), "slingshot": ("sling",), "aim_mode_idle": ("sling",),
                   "jump_land": ("landing", "fall"), "jump_land_idle": ("landing", "fall"), "roll_land": ("landing", "fall"),
                   "wall_crawl": ("wall_crawl",), "wall_run": ("wall_crawl",), "air_trick": ("trick",)}
SLIDE_STATES = ("jump_land", "jump_land_idle", "roll_land", "melee_land", "melee_land_idle", "sprint_mount",
                "sprint_mount_vault", "wall_run", "wall_crawl", "beam_move")
# host states that are a family of MSM2 states, held to the family's largest camera steps
MSM2_FAMILY = {"wall_run": ("HeroStateWallRun", "HeroStateWallCrawlToWallRun"),
               "wall_crawl": ("HeroStateWallCrawl", "HeroStateWallRunToWallCrawl"),
               "point_launch": ("HeroStateZipToPointLaunch",), "air_trick": ("HeroStateAirTrick",)}

Mat = tuple[tuple[float, float, float], ...]


def euler_matrix(rx: float, ry: float, rz: float) -> Mat:
    """GET_ENTITY_BONE_ROTATION's degrees as a matrix, Rz Rx Ry (GTA rotation order 2). Its rz alone is no yaw: near
    rx +-90 it flips by 180 while the bone barely turns (demo21-20261002-034536: 7 'jumps' > 60, true steps <= 59.8)."""
    (cx, sx), (cy, sy), (cz, sz) = [(math.cos(math.radians(a)), math.sin(math.radians(a))) for a in (rx, ry, rz)]
    return ((cz * cy - sz * sx * sy, -sz * cx, cz * sy + sz * sx * cy),
            (sz * cy + cz * sx * sy, cz * cx, sz * sy - cz * sx * cy),
            (-cx * sy, sx, cx * cy))


def turn_deg(a: Mat, b: Mat) -> float:
    """Angle of the rotation from a to b."""
    tr = sum(a[i][j] * b[i][j] for i in range(3) for j in range(3))
    return math.degrees(math.acos(max(-1.0, min(1.0, (tr - 1) / 2))))


def facing_off(r: dict) -> float | None:
    """Degrees between the entity's horizontal forward (the host sets it from its actor) and the horizontal velocity;
    None under FACING_MIN_SPEED."""
    vx, vy = float(r["vx"]), float(r["vy"])
    m = euler_matrix(float(r["rx"]), float(r["ry"]), float(r["rz"]))
    fx, fy = m[0][1], m[1][1]
    if math.hypot(vx, vy) < FACING_MIN_SPEED:
        return None
    return math.degrees(math.acos(max(-1.0, min(1.0, (vx * fx + vy * fy) / (math.hypot(vx, vy) * math.hypot(fx, fy))))))


def load(log: Path, f0: int = 0) -> tuple[dict[int, dict], dict[int, Mat]]:
    """<log>.csv rows, and from <log>_bones.csv the root bone rotation, both by plugin frame - f0."""
    rows = {int(r["frame"]) - f0: r for r in csv.DictReader(open(log.with_suffix(".csv")))}
    root = {int(r["frame"]) - f0: euler_matrix(float(r["b0_rx"]), float(r["b0_ry"]), float(r["b0_rz"]))
            for r in csv.DictReader(open(log.parent / f"{log.name}_bones.csv"))}
    return rows, root


def camera_limits(path: Path = MSM2_LIMITS) -> dict[str, tuple[float, float]]:
    """Host state -> (offset m, view deg per frame, cut excess m), the largest of its MSM2 states in msm2_limits.json;
    "gta" after a hand-back is a landing (HeroStateJumpLand*)."""
    from sbs_diff import HOST_STATE  # sbs_diff imports sbs_host, which imports this module
    msm2 = json.loads(path.read_text())["states"]
    out = {}
    for host in set(HOST_STATE) | set(MSM2_FAMILY) | {"gta"}:
        hits = [msm2[s] for s in msm2_states(host, msm2)]
        if hits:
            out[host] = (max(v["offset_m"][0] for v in hits), max(v["view_deg"][0] for v in hits),
                         max(v["cut_p99_m"] for v in hits))
    return out


def camera_pose(rows: dict[int, dict], n: int) -> tuple[list[float], tuple[float, float, float]]:
    """The camera for row n's ped: on host rows the host's follow camera (hcam_*, no viewport shake: MSM2's reference
    camera has none), on GTA rows the rendered camera, which is the next row's cam_* (GET_FINAL_RENDERED_CAM_* is read
    after the host step, camera-port 15:03)."""
    r, k = (rows[n], "hcam") if rows[n]["host"] != "gta" else (rows[n + 1], "cam")
    rx, rz = math.radians(float(r[f"{k}_rx"])), math.radians(float(r[f"{k}_rz"]))
    return [float(r[f"{k}_{a}"]) for a in "xyz"], (-math.sin(rz) * math.cos(rx), math.cos(rz) * math.cos(rx), math.sin(rx))


def displayed_camera_pose(rows: dict[int, dict], n: int) -> tuple[list[float], tuple[float, float, float]]:
    """Validate active SET_CAM against its next rendered getter; GTA owns the hand-back view."""
    command, shown = rows[n], rows[n + 1]
    if not all(math.isfinite(float(shown[f'cam_{field}'])) for field in ('x', 'y', 'z', 'rx', 'ry', 'rz', 'fov')):
        raise RuntimeError(f'row {n}: nonfinite rendered camera')
    if command['host'] != 'gta':
        if command.get('camera_written') != '1':
            raise RuntimeError(f'row {n}: no actual host camera command')
        for field in ('x', 'y', 'z', 'rx', 'ry', 'rz', 'fov'):
            expected = float(command[f'host_cam_{field}'])
            actual = float(shown[f'cam_{field}'])
            if not math.isfinite(expected) or not math.isfinite(actual):
                raise RuntimeError(f'row {n}: nonfinite camera {field}')
            angle = field in ('rx', 'ry', 'rz')
            delta = abs((actual - expected + 180) % 360 - 180) if angle else abs(actual - expected)
            # main.cpp prints angles to .001 degrees; position/FOV matched exactly on all438 active rows.
            if delta > (0.001000001 if angle else 0):
                raise RuntimeError(f'row {n}: camera command does not match its rendered {field}')
    rx, rz = math.radians(float(shown['cam_rx'])), math.radians(float(shown['cam_rz']))
    return [float(shown[f'cam_{a}']) for a in 'xyz'], (-math.sin(rz) * math.cos(rx), math.cos(rz) * math.cos(rx), math.sin(rx))


def cut_excess(eye: list[list[float]], ped: list[list[float]]) -> float:
    """Over three frames: how much more the camera's position changes its motion than the hero's does (m). Near 0 when
    the camera follows (a landing stops both), large when it jumps while the hero moves on."""
    acc = lambda p: math.dist([b - a for a, b in zip(p[0], p[1])], [b - a for a, b in zip(p[1], p[2])])  # noqa: E731
    return acc(eye) - acc(ped)


def view_angle(a, b) -> float:
    """Angle without acos roundoff inventing a step for an unchanged camera (native Idle limit is zero)."""
    if math.hypot(*a) == 0 or math.hypot(*b) == 0:
        raise ValueError("camera view has zero length")
    cross = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
    return math.degrees(math.atan2(math.hypot(*cross), sum(x * y for x, y in zip(a, b))))


def camera_steps(rows: dict[int, dict], s: int, pose=None) -> tuple[float, float]:
    """From row s - 1 to s: the change of the camera's offset from the ped (m) and of its view (deg). Per frame, as the
    user's rule: a collision pull-in is one frame at any frame rate (MSM2 runs ~38 fps, GTA 60)."""
    pose = camera_pose if pose is None else pose
    (ea, fa), (eb, fb) = pose(rows, s - 1), pose(rows, s)
    off = [eb[i] - float(rows[s][k]) - ea[i] + float(rows[s - 1][k]) for i, k in enumerate("xyz")]
    ang = view_angle(fa, fb)
    return math.hypot(*off), ang


def swing_facing(rows: dict[int, dict], frames: list[int]) -> tuple[list, list[str]]:
    """Swing rows whose facing_off is over MSM2's largest in that class over the test set, and the classes MSM2 never
    swung in."""
    from sbs_host import graph_trace  # sbs_host imports this module
    names, msm2 = graph_trace.class_names(), json.loads(MSM2_LIMITS.read_text())["swing_facing"]
    over, unknown = [], set()
    for s in frames:
        if rows[s]["host"] != "swing" or (off := facing_off(rows[s])) is None:
            continue
        cls = names[int(rows[s]["graph_class"], 16)]
        if cls not in msm2:
            unknown.add(cls)
            continue
        if off > msm2[cls]["off_deg"][0]:
            over.append([s, cls, round(off), msm2[cls]["off_deg"][0]])
    return over, sorted(unknown)


def anim_dropped(rows: dict[int, dict], trav: list[int]) -> list[list]:
    """Runs of more than ANIM_DROP_MAX_ROWS consecutive traversal rows whose requested clip (anim_clip) GTA does not
    play on the next row: [first row, rows, host state, clip]."""
    runs = []
    for s in trav:
        if rows[s]["anim_clip"] == "-" or rows[s + 1]["anim_playing"] == "1":
            continue
        if runs and runs[-1][0] + runs[-1][1] == s:
            runs[-1][1] += 1
        else:
            runs.append([s, 1, rows[s]["host"], rows[s]["anim_clip"]])
    return [r for r in runs if r[1] > ANIM_DROP_MAX_ROWS]


def checks(rows: dict[int, dict], root: dict[int, Mat], frames: list[int], *, camera_source: str = 'follow') -> dict:
    if camera_source not in ('follow', 'displayed'):
        raise ValueError(f'unknown camera source {camera_source}')
    pose = camera_pose if camera_source == 'follow' else displayed_camera_pose
    trav = [s for s in frames if rows[s]["host"] != "gta" and s + 1 in rows]
    playing = sum(rows[s + 1]["anim_playing"] == "1" for s in trav)
    dropped = anim_dropped(rows, trav)
    cuts = authored_cuts(rows)
    steps = [(turn_deg(root[s], root[s + 1]), s) for s in frames
             if s + 1 in rows and (rows[s]["host"], rows[s + 1]["host"]) != ("gta", "gta") and s + 1 not in cuts]
    # voice keeps the last line's name after it ends (sbs-20261002-101652: SUPER_HIGH_FALL with speech_any 0)
    fall_line = lambda r: "FALL" in r["voice"] and "1" in (r["speech_any"], r["pain"])  # noqa: E731
    in_fall = lambda r: r["host_fall"] == "1" or (r["host"] == "gta" and r["falling"] == "1")  # noqa: E731
    bad_start = [s for s in frames if s - 1 in rows and fall_line(rows[s]) and not fall_line(rows[s - 1])
                 and not in_fall(rows[s])]
    landed = [s for s in frames if fall_line(rows[s]) and rows[s]["host"] == "gta" and rows[s]["in_air"] == "0"]
    worst = max(steps, default=(0.0, None))
    ms = lambda s: int(rows[s]["game_ms"])  # noqa: E731
    backs = [s for s in frames if s - 1 in rows and rows[s]["host"] == "gta" and rows[s - 1]["host"] != "gta"]
    held = {s: {rows[s]["host"]} for s in frames if s - 1 in rows and rows[s]["host"] != "gta"}
    landing, short = [], []
    for b in backs:
        after = [s for s in frames if s >= b]
        win = [s for s in after if ms(s) - ms(b) <= LANDING_S * 1000]
        for s in win:
            held.setdefault(s, {rows[b - 1]["host"]})
        if ms(after[-1]) - ms(b) < LANDING_S * 1000:
            short.append(b)
        # the hand-back frame still has GTA's falling flag from the hosted fall (demo30 4078, 5896: 1, then 0)
        fell = [s for s in win[1:] if "1" in (rows[s]["ragdoll"], rows[s]["falling"]) or root[s][2][2] < UPRIGHT_MIN]
        if fell:
            landing.append([b, fell[0]])
    for s in frames:
        if s - 1 in rows and rows[s]["host"] != rows[s - 1]["host"] != "gta":
            held[s] = {rows[s - 1]["host"], rows[s]["host"]}
    limits = camera_limits()
    over = []
    for s, hs in held.items():
        if hs <= limits.keys() and s + 1 in rows:
            pos, ang = camera_steps(rows, s, pose)
            lim = max(limits[h][0] for h in hs), max(limits[h][1] for h in hs)
            if pos > lim[0] or ang > lim[1]:
                over.append([s, "/".join(sorted(hs)), round(pos, 1), round(ang), round(lim[0], 1), round(lim[1])])
    for s in frames:
        if s - 2 not in rows or s + 2 not in rows or (rows[s]["host"] == "gta") == (rows[s - 1]["host"] == "gta"):
            continue
        hs = {rows[s - 1]["host"], rows[s]["host"]} - ({"gta"} if rows[s - 1]["host"] == "gta" else set())
        if not hs <= limits.keys():
            continue
        lim = max(limits[h][2] for h in hs)
        for g in (s, s + 1):
            eye = [pose(rows, n)[0] for n in (g - 2, g - 1, g)]
            ped = [[float(rows[n][k]) for k in "xyz"] for n in (g - 2, g - 1, g)]
            if (x := cut_excess(eye, ped)) > lim:
                over.append([g, "cut " + ">".join((rows[s - 1]["host"], rows[s]["host"])), round(x, 2), round(lim, 2)])
    turned, no_facing = swing_facing(rows, frames)
    c = {"anim_playing": f"{playing}/{len(trav)}", "anim_dropped": dropped, "root_step_max": [round(worst[0], 1), worst[1]],
         "fall_line_starts_outside_fall": bad_start, "fall_line_on_ground": landed[:1] + landed[-1:],
         "landing_falls": landing, "landing_window_short": short,
         "camera_over_msm2": [len(over), over[0] if over else None],
         "camera_no_msm2_state": sorted({h for hs in held.values() for h in hs} - limits.keys()),
         "swing_facing_over_msm2": [len(turned), turned[0] if turned else None], "swing_facing_no_msm2": no_facing}
    c["pass"] = (playing >= ANIM_PLAYING_MIN * len(trav) and not dropped and worst[0] <= ROOT_STEP_MAX and not bad_start
                 and not landed and not landing and not short and not over and not c["camera_no_msm2_state"]
                 and not turned and not no_facing)
    return c


def euler_matrices(e: np.ndarray) -> np.ndarray:
    """euler_matrix for an array of (rx, ry, rz) degrees: (..., 3) -> (..., 3, 3)."""
    rx, ry, rz = (np.radians(e[..., i]) for i in range(3))
    (cx, sx), (cy, sy), (cz, sz) = ((np.cos(a), np.sin(a)) for a in (rx, ry, rz))
    m = np.empty(e.shape[:-1] + (3, 3))
    m[..., 0, 0], m[..., 0, 1], m[..., 0, 2] = cz * cy - sz * sx * sy, -sz * cx, cz * sy + sz * sx * cy
    m[..., 1, 0], m[..., 1, 1], m[..., 1, 2] = sz * cy + cz * sx * sy, cz * cx, sz * sy - cz * sx * cy
    m[..., 2, 0], m[..., 2, 1], m[..., 2, 2] = -cx * sy, sx, cx * cy
    return m


def load_bones(log: Path, f0: int = 0) -> dict[int, np.ndarray]:
    """<log>_bones.csv: plugin frame - f0 -> (bones, 6) world x y z rx ry rz by skeleton bone index."""
    with open(log.parent / f"{log.name}_bones.csv") as f:
        r = csv.reader(f)
        next(r)
        data = np.array([[float(x) for x in row] for row in r])
    return {int(fr) - f0: v.reshape(-1, 6) for fr, v in zip(data[:, 0], data[:, 1:])}


@functools.cache
def skeleton() -> tuple[dict[str, int], list[int]]:
    """GTA player_two bone name -> index, and the parent index of each bone."""
    bones = json.loads(SKELETON.read_text())["bones"]
    return {b["name"]: b["index"] for b in bones}, [b["parent"] for b in bones]


@functools.cache
def class_blends() -> dict[int, tuple[float, dict[int, float]]]:
    """Layer-0 class hash -> (word 14: blend-in s from another class, {class: s} its transition table), from the hero
    graph (graph_trace.class_records: peter.tsag). Graph::Insert 0x28cff60 (port/animgraph/graph.cpp): the blend-in is
    the current class's transition entry for the new class, else the new class's word 14, times the request's blend."""
    from sbs_host import graph_trace  # sbs_host imports this module
    out = {}
    for w, blob in graph_trace.class_records():
        if w[12] == 0:
            out[w[0]] = (struct.unpack("<f", struct.pack("<I", w[14]))[0],
                         dict(struct.iter_unpack("<If", blob[w[11]:w[11] + 8 * w[10]])))
    return out


def authored_cuts(rows: dict[int, dict]) -> set[int]:
    """Rows whose pose step is a cut MSM2's graph data authors: the host's layer-0 class changes on row c to one whose
    blend-in from the class before is 0 s (class_blends); GTA starts the new clip on c or c + 1 (anim_time -1) and the
    bones show the cut on the row after that (wallcrawl 431 -> 432, slingshot 650 -> 651, jump_zips 453 -> 454)."""
    blends, out = class_blends(), set()
    for c in sorted(rows):
        if c - 1 not in rows or "gta" in (rows[c]["host"], rows[c - 1]["host"]):
            continue
        a, b = int(rows[c - 1]["graph_class"], 16), int(rows[c]["graph_class"], 16)
        if a == b or blends[a][1].get(b, blends[b][0]) != 0.0:
            continue
        start = next((g for g in (c, c + 1) if g in rows and float(rows[g]["anim_time"]) == -1.0), None)
        if start is None:
            raise RuntimeError(f"row {c}: 0 s class {b:08x} without a clip start on GTA on this row or the next")
        out.add(start + 1)
    return out


def lint_limits(path: Path = MSM2_LIMITS) -> dict:
    return json.loads(path.read_text())["lint"]


def msm2_states(host: str, states: dict) -> list[str]:
    """The MSM2 states of msm2_limits that a host state is held to (camera_limits' mapping)."""
    from sbs_diff import HOST_STATE
    family = MSM2_FAMILY.get(host, ("HeroStateJumpLand",) if host == "gta" else ())
    return [s for s in states if s == HOST_STATE.get(host) or s.startswith(family or ("\0",))]


def pose_limit(host: str, pose_dps: dict, bone: str) -> float:
    """The largest rate (deg/s) MSM2's clips of the host state's categories turn the bone."""
    cats = POSE_CATEGORIES.get(host) or tuple(c for c in pose_dps if c != "other")
    return max(pose_dps[c][bone] for c in cats if bone in pose_dps[c])


def local_steps(bones: dict[int, np.ndarray], frames: list[int]) -> dict[int, np.ndarray]:
    """Frame s -> the angle (deg) each POSE_BONES bone's parent-relative rotation turned from frame s - 1 to s."""
    names, parent = skeleton()
    idx = [names[b] for b in POSE_BONES]
    fs = [s for s in frames if s in bones and s - 1 in bones]
    pairs = sorted({g for s in fs for g in (s - 1, s)})
    rot = {g: euler_matrices(bones[g][:, 3:6]) for g in pairs}
    local = {g: np.stack([rot[g][parent[i]].T @ rot[g][i] if parent[i] >= 0 else rot[g][i] for i in idx]) for g in pairs}
    return {s: np.degrees(np.arccos(np.clip((np.einsum("bij,bij->b", local[s], local[s - 1]) - 1) / 2, -1, 1))) for s in fs}


def row_dt(r: dict) -> float:
    return float(r["host_dt"] if r["host"] != "gta" else r["dt"])


def ray_clearance(points: list[tuple[np.ndarray, float]]) -> list[tuple[float, int]]:
    """For each (point, reach m): the distance to the nearest GTA collision surface within reach that is no floor (a
    normal under FLOOR_NZ: rolls and lying poses sink into floors by design, a wall or a building is what the user saw
    clipped; reach if none) and how many of 26 rays found a back face of such a surface first (the point is inside a
    solid). tse_ray: the engine's collision world."""
    dirs = [np.array(d) / np.linalg.norm(d) for d in itertools.product((-1, 0, 1), repeat=3) if any(d)]
    lines = "".join(f"{p[0]:.4f} {p[1]:.4f} {p[2]:.4f} {q[0]:.4f} {q[1]:.4f} {q[2]:.4f} {RAY_FLAGS} 0\n"
                    for p, reach in points for q in (p + d * reach for d in dirs))
    out = subprocess.run([str(TSE_RAY), str(ROOT / "data/engine/cache"), str(ROOT / "data/engine/ipl_active.txt")],
                         input=lines, capture_output=True, text=True, check=True).stdout.splitlines()
    res = []
    for i, (_, reach) in enumerate(points):
        best, back = reach, 0
        for o in out[i * len(dirs):(i + 1) * len(dirs)]:
            if o.startswith("hit=1"):
                kv = dict(x.split("=", 1) for x in o.split()[1:])
                if abs(float(kv["normal"].split(",")[2])) < FLOOR_NZ:
                    best, back = min(best, float(kv["t"]) * reach), back + (kv["back"] == "1")
        res.append((best, back))
    return res


def runs(rows: list[int], length: int) -> list[int]:
    """The first row of each stretch of at least `length` consecutive rows."""
    out, start, prev = [], None, None
    for s in sorted(rows):
        if prev is None or s != prev + 1:
            start = s
        if s - start + 1 == length:
            out.append(start)
        prev = s
    return out


def lint(rows: dict[int, dict], bones: dict[int, np.ndarray], frames: list[int], path: Path = MSM2_LIMITS) -> dict:
    """The user's feel complaints as checks on host rows, each a list of findings (empty = pass), limits from `path`:
    camera_lag [row, state, eye to feet distance m, MSM2's largest in the state, "dist"]: the follow camera further from
      the hero than MSM2's camera ever is in that state; [row, state, growth over LAG_ROWS host rows in a row, MSM2's largest, "grow"].
    foot_slide [row, state, the feet's ground speed m/s, MSM2's largest in the state after ENTRY_ROWS rows, "speed"]:
      faster than that for RUN rows, in a SLIDE_STATES state; [row, state, the feet's speed, feet-to-pelvis travel over
      speed, "legs"]: over SLIDE_ROWS rows at SLIDE_V_MIN m/s or more, the feet move relative to the pelvis less than
      STRIDE_MIN of his travel.
    pose_snap [row, state, worst bone, deg/s, limit, bones over]: a POSE_BONES bone's parent-relative rotation turns
      SNAP_MARGIN times faster than MSM2's clips of the state (POSE_CATEGORIES, and of the state before for BLEND_ROWS
      rows) turn its source joint; not on an authored_cuts row.
    hand_back_snap [row, "pose", worst bone, deg/s, limit, bones over]: the same on the two rows from a host -> GTA
      hand-back, against the state before; [row, "speed", change m/s, limit]: the speed change over the hand-back against
      MSM2's largest change into an on-foot state from the state before (ground_dv).
    penetration [row, point, distance m, radius]: a BODY_RADIUS bone, or the camera eye (CAMERA_RADIUS_M), PEN_DEPTH_M
      nearer than its radius to a GTA collision wall or prop (not a floor), or inside a solid, for 2 rows in a row."""
    lim = lint_limits(path)
    states, pose_dps = lim["states"], lim["pose_dps"]
    host = [s for s in frames if s in rows and s - 1 in rows and rows[s]["host"] != "gta"]
    names, _ = skeleton()
    pos = lambda s: np.array([float(rows[s][k]) for k in "xyz"])  # noqa: E731
    speed = lambda s: float(np.linalg.norm(pos(s) - pos(s - 1))) / row_dt(rows[s])  # noqa: E731
    # camera lag
    lag = []
    dist = {s: math.dist(camera_pose(rows, s)[0], pos(s) - [0, 0, PED_ORIGIN_M]) for s in host
            if rows[s]["camera_written"] == "1"}
    for s in dist:
        hits = msm2_states(rows[s]["host"], states)
        if not hits:
            continue
        top, grow = max(states[h]["dist_m"][0] for h in hits), max(states[h]["grow_m"][0] for h in hits)
        if dist[s] > top:
            lag.append([s, rows[s]["host"], round(dist[s], 2), round(top, 2), "dist"])
        elif all(g in dist for g in range(s - LAG_ROWS, s)) and dist[s] - dist[s - LAG_ROWS] > grow:
            lag.append([s, rows[s]["host"], round(dist[s] - dist[s - LAG_ROWS], 2), round(grow, 2), "grow"])
    # foot slide, measured at the feet (the midpoint of the foot bones): the ped origin is PED_ORIGIN_M along the actor's
    # up and swings when the actor turns while its position holds (crawl_towalljump turns him upright off the wall)
    slide, since = [], {}
    for s in sorted(host):
        since[s] = since[s - 1] + 1 if s - 1 in since and rows[s - 1]["host"] == rows[s]["host"] else 0
    feet = [names["SKEL_L_Foot"], names["SKEL_R_Foot"]]
    pelvis = names["SKEL_Pelvis"]
    walk = {s: (bones[s][feet, :3].mean(axis=0) - bones[s - 1][feet, :3].mean(axis=0)) / row_dt(rows[s])
            for s in host if s in bones and s - 1 in bones}
    over = [s for s in host if rows[s]["host"] in SLIDE_STATES and since[s] >= ENTRY_ROWS and s in walk
            and (hits := msm2_states(rows[s]["host"], states))
            and math.hypot(*walk[s][:2]) > max(states[h]["ground_v"][0] for h in hits)]
    for s in runs(over, RUN):
        hits = msm2_states(rows[s]["host"], states)
        slide.append([s, rows[s]["host"], round(math.hypot(*walk[s][:2]), 1), round(max(states[h]["ground_v"][0] for h in hits), 1), "speed"])
    stride = {s: max(np.linalg.norm((bones[s][f, :3] - bones[s][pelvis, :3]) - (bones[s - 1][f, :3] - bones[s - 1][pelvis, :3]))
                     for f in feet) / row_dt(rows[s]) for s in walk}
    for s in host:
        win = range(s - SLIDE_ROWS + 1, s + 1)
        if rows[s]["host"] in SLIDE_STATES and since[s] >= SLIDE_ROWS - 1 and all(g in stride for g in win):
            v, st = np.mean([np.linalg.norm(walk[g]) for g in win]), np.mean([stride[g] for g in win])
            if v >= SLIDE_V_MIN and st < STRIDE_MIN * v:
                slide.append([s, rows[s]["host"], round(float(v), 1), round(float(st / v), 2), "legs"])
    # pose snap
    steps = local_steps(bones, frames)
    snaps, cuts = [], authored_cuts(rows)
    for s in host:
        if s not in steps or s in cuts:
            continue
        # the MSM2 clips of this state and, just after a state change, of the one before
        ago = next((k for k in range(BLEND_ROWS) if s - k - 1 in rows and rows[s - k - 1]["host"] != rows[s]["host"]), None)
        prev = rows[s - ago - 1]["host"] if ago is not None else None
        if prev == "gta":  # GTA's pose blending into the first traversal state is no MSM2 clip
            continue
        over = [(rate / limit, b, rate, limit) for b, a in zip(POSE_BONES, steps[s])
                if (rate := a / row_dt(rows[s])) > SNAP_MARGIN * (limit := max(
                    pose_limit(h, pose_dps, b) for h in (rows[s]["host"],) + ((prev,) if prev else ())))]
        if over:
            worst = max(over)
            snaps.append([s, rows[s]["host"], worst[1], round(worst[2]), round(worst[3]), len(over)])
    # hand-back snap
    back = []
    for b in (s for s in frames if s in rows and s - 1 in rows and rows[s]["host"] == "gta" and rows[s - 1]["host"] != "gta"):
        before = rows[b - 1]["host"]
        for s in (b, b + 1):
            if s in steps:
                over = [(rate / limit, bone, rate, limit) for bone, a in zip(POSE_BONES, steps[s])
                        if (rate := a / row_dt(rows[s])) > SNAP_MARGIN * (limit := pose_limit(before, pose_dps, bone))]
                if over:
                    worst = max(over)
                    back.append([s, "pose", worst[1], round(worst[2]), round(worst[3]), len(over)])
        hits = msm2_states(before, lim["ground_dv"])
        if hits and b + 1 in rows and b >= 2:
            dv, top = abs(speed(b + 1) - speed(b - 1)), max(lim["ground_dv"][h][0] for h in hits)
            if dv > top:
                back.append([b, "speed", round(float(dv), 1), round(float(top), 1)])
    # penetration
    points = [(s, p, bones[s][names[p], :3], r) for s in host if s in bones for p, r in BODY_RADIUS.items()]
    points += [(s, "camera", np.array(camera_pose(rows, s)[0]), CAMERA_RADIUS_M) for s in host
               if rows[s]["camera_written"] == "1"]
    found = [(s, p, d, r) for (s, p, _, r), (d, back_faces) in
             zip(points, ray_clearance([(q, r) for _, _, q, r in points])) if r - d >= PEN_DEPTH_M or back_faces >= 4]
    pen = []
    for p in {f[1] for f in found}:
        mine = {f[0]: f for f in found if f[1] == p}
        pen += [[s, p, round(float(mine[s][2]), 2), mine[s][3]] for s in runs(list(mine), 2)]
    c = {"camera_lag": lag, "foot_slide": slide, "pose_snap": snaps, "hand_back_snap": back, "penetration": sorted(pen)}
    c["pass"] = not any(c.values())
    return c


def engine_checks(directory: Path, frames: list[int]) -> dict:
    """Check actual Game logs. Playback is current-frame; native matrices are row vectors in MSM2 axes.

    Missing voice/ragdoll/rendered-native-pose answers keep acceptance incomplete. They are never false answers
    fed into the plugin checker. The numeric checks remain useful before those runtime boundaries are integrated.
    """
    rows = {int(r["frame"]): r for r in csv.DictReader(open(directory / "frames.csv"))}
    selected = {s: rows[s] for s in frames}
    native = [s for s, r in selected.items() if r["native_step"] == "1"]
    unavailable = []
    voice_ready = all(r["voice_available"] == "1" and "voice" in r for r in selected.values())
    ragdoll_ready = all(r["ragdoll_available"] == "1" and r["ragdoll"] in ("0", "1") for r in selected.values())
    if not voice_ready:
        unavailable.append("fall voice")
    if not ragdoll_ready:
        unavailable.append("ragdoll/landing")
    # Game logs actual same-frame nativeCharacterDraws after render (board 10-03 19:08).
    sources = sorted({r["pose_source"] for r in selected.values()})
    draws = {s: int(r.get("native_character_draws") or 0) for s, r in selected.items()}
    missing_draws = [s for s, r in selected.items() if r["pose_source"] != "msm2_native_pose" or draws[s] <= 0]
    if missing_draws:
        unavailable.append("native hero renderer (same-frame draws/source unavailable)")
    playing = sum(rows[s]["anim_playing"] == "1" for s in native)
    ready = sum(rows[s]["native_pose_ready"] == "1" for s in native)
    matrix = lambda r, name: np.array([float(r[f"{name}_m{i}{j}"]) for i in range(4) for j in range(4)]).reshape(4, 4)
    root, actors, bad_rotation = {}, {}, []
    for s in native:
        r = rows[s]
        actor, entity = matrix(r, "actor"), matrix(r, "root_entity")
        if not np.isfinite(actor).all() or not np.isfinite(entity).all():
            raise ValueError(f"nonfinite native actor/root at row {s}")
        actors[s] = actor
        rotation = (entity @ actor)[:3, :3]
        lengths = np.linalg.norm(rotation, axis=1)
        if np.any(lengths < 1e-6):
            raise ValueError(f"degenerate native root at row {s}")
        rotation = rotation / lengths[:, None]
        if not np.allclose(rotation @ rotation.T, np.eye(3), atol=1e-3, rtol=0) or np.linalg.det(rotation) < 0:
            bad_rotation.append(s)
        root[s] = rotation
    steps = [(turn_deg(root[s - 1], root[s]), s) for s in native if s - 1 in root]
    worst = max(steps, default=(0.0, None))
    history = [s for s in native if s - 1 in actors and
               not np.array_equal(matrix(rows[s], "previous_actor"), actors[s - 1])]
    poses = {}
    for r in csv.DictReader(open(directory / "native_pose.csv")):
        s = int(r["frame"])
        if s not in selected:
            continue
        values = tuple(v for k, v in r.items() if k not in ("frame", "sample"))
        if any(not math.isfinite(float(v)) for k, v in r.items()
               if k not in ("frame", "sample", "joint", "hash", "mask", "flags")):
            raise ValueError(f"nonfinite native pose at row {s} joint {r['joint']}")
        poses.setdefault((s, r["sample"]), {})[r["joint"]] = values
    counts = {s: len(poses.get((s, "current"), {})) for s in native}
    pose_history = [s for s in native if s - 1 in counts and
                    poses.get((s, "previous")) != poses.get((s - 1, "current"))]
    bad_start, voiced_landings, ragdoll = [], [], []
    if voice_ready:
        fall_line = lambda r: "FALL" in r["voice"] and "1" in (r["speech"], r["pain"])
        for s in native:
            if fall_line(rows[s]) and rows[s]["grounded"] == "1":
                voiced_landings.append(s)
            if s - 1 in selected and fall_line(rows[s]) and not fall_line(rows[s - 1]) and rows[s]["host_fall"] != "1":
                bad_start.append(s)
    if ragdoll_ready:
        ragdoll = [s for s in native if rows[s]["ragdoll"] == "1"]
    # Keep the full two-second native landing observation; a crop immediately after landing cannot pass.
    from sbs_host import msm2_dts
    cfg = json.loads((directory / "invocation.json").read_text())["config"]
    dts = msm2_dts(cfg)
    landings = [s for s in native if s - 1 in selected and rows[s]["grounded"] == "1" and rows[s - 1]["grounded"] == "0"]
    landing_bad, landing_short = [], []
    for s in landings:
        span, window = 0.0, []
        for n in frames[frames.index(s):]:
            if span > LANDING_S:
                break
            window.append(n)
            span += dts[n]
        if span < LANDING_S:
            landing_short.append(s)
        bad = [n for n in window if n not in root or rows[n]["grounded"] != "1" or
               root[n][1, 1] < UPRIGHT_MIN or (ragdoll_ready and rows[n]["ragdoll"] == "1")]
        if bad:
            landing_bad.append([s, bad[0]])
    limit_path = directory / "inputs/msm2_limits.json"
    if not limit_path.exists():
        limit_path = MSM2_LIMITS
    limits, over, unknown, facing = camera_limits(limit_path), [], set(), []
    from sbs_host import graph_trace
    graph_dir = directory / "inputs/anim/graph"
    names = graph_trace.class_names(graph_dir if graph_dir.is_dir() else graph_trace.GRAPH, cfg["hero"])
    limit_data = json.loads(limit_path.read_text())
    msm2_facing = limit_data["swing_facing"]
    camera = lambda s: (np.array([float(rows[s]["c" + k]) for k in "xyz"]),
                        np.array([float(rows[s]["f" + k]) for k in "xyz"]))
    for s in native:
        state = rows[s]["state"]
        if state not in limits:
            unknown.add(state)
        if s - 1 in selected and state in limits and rows[s - 1]["state"] in limits:
            (ea, fa), (eb, fb) = camera(s - 1), camera(s)
            pa, pb = (np.array([float(rows[n][k]) for k in "xyz"]) for n in (s - 1, s))
            pos = float(np.linalg.norm((eb - pb) - (ea - pa)))
            ang = view_angle(fa, fb)
            a, b = limits[state], limits[rows[s - 1]["state"]]
            if pos > max(a[0], b[0]) or ang > max(a[1], b[1]):
                over.append([s, state, pos, ang])
        if state == "swing":
            cls = names[int(rows[s]["graph_class"], 16)]
            if cls not in msm2_facing:
                unknown.add("swing facing " + cls)
                continue
            v = np.array([float(rows[s][k]) for k in ("vx", "vy")])
            f = actors[s][2, [0, 2]] * [1, -1]  # native actor row 2 -> GTA horizontal forward
            if np.linalg.norm(v) >= FACING_MIN_SPEED:
                off = math.degrees(math.acos(np.clip(v @ f / (np.linalg.norm(v) * np.linalg.norm(f)), -1, 1)))
                if off > msm2_facing[cls]["off_deg"][0]:
                    facing.append([s, cls, off, msm2_facing[cls]["off_deg"][0]])
    cuts, cut_short = [], []
    for s in frames:
        if s - 1 not in selected or rows[s]["state"] == rows[s - 1]["state"]:
            continue
        states = (rows[s - 1]["state"], rows[s]["state"])
        if not set(states) <= limits.keys():
            continue  # The missing-state guard already fails these inputs.
        lim = max(limits[state][2] for state in states)
        # Same cut_excess and recorded p99 bound as the plugin; Game cameras use the current frame.
        for g in (s, s + 1):
            triple = (g - 2, g - 1, g)
            if any(n not in selected for n in triple):
                cut_short.append([s, ">".join(states)])
                break
            eye = [camera(n)[0] for n in triple]
            ped = [[float(rows[n][k]) for k in "xyz"] for n in triple]
            excess = cut_excess(eye, ped)
            if excess > lim:
                cuts.append([g, ">".join(states), excess, lim])
    result = {"anim_playing_same_frame": f"{playing}/{len(native)}", "native_pose_ready": f"{ready}/{len(native)}",
              "native_joint_counts": sorted(set(counts.values())), "native_pose_history_failures": pose_history,
              "actor_history_failures": history, "root_step_max": [worst[0], worst[1]],
              "root_invalid_rotation": bad_rotation, "camera_over_msm2": over,
              "camera_cuts_over_msm2": cuts, "camera_cut_window_short": cut_short,
              "fall_line_starts_outside_fall": bad_start, "fall_line_on_ground": voiced_landings,
              "ragdoll": ragdoll, "landing_falls": landing_bad, "landing_window_short": landing_short,
              "swing_facing_over_msm2": facing, "missing_msm2_limits": sorted(unknown),
              "unavailable": unavailable, "pose_sources": sources,
              "native_rendered_frames": f"{len(frames) - len(missing_draws)}/{len(frames)}",
              "native_renderer_missing_frames": missing_draws,
              "native_character_draw_counts": sorted(set(draws.values())), "limits_testset": limit_data["testset"]}
    result["numeric_pass"] = bool(native) and (playing >= ANIM_PLAYING_MIN * len(native) and ready == len(native)
                              and all(counts.values()) and not pose_history and not history and not bad_rotation
                              and worst[0] <= ROOT_STEP_MAX and not over and not cuts and not cut_short and not facing and not unknown
                              and not bad_start and not voiced_landings and not ragdoll and not landing_bad and not landing_short)
    result["pass"] = result["numeric_pass"] and not unavailable
    return result


def video_repeats(video: Path, v0: int, v1: int) -> float:
    """Share of the capture's frames v0..v1-1 that equal one of the 6 before (mean difference under 1 of 255, grey
    160x90; the capture's own frames, no rate conversion)."""
    raw = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", str(video), "-fps_mode", "passthrough", "-vf",
                          f"select='between(n\\,{v0 - 6}\\,{v1 - 1})',scale=160:90,format=gray", "-f", "rawvideo", "-"],
                         check=True, capture_output=True).stdout
    v = np.frombuffer(raw, np.uint8).reshape(-1, 90, 160).astype(np.float32)
    least = np.min([np.abs(v[6:] - v[6 - k:len(v) - k]).mean(axis=(1, 2)) for k in range(1, 7)], axis=0)
    return float((least < 1).mean())


def contact_sheet(video: Path, n_frames: int, out: Path) -> None:
    """9 frames evenly across the video, 3 x 3."""
    picks = "+".join(f"eq(n\\,{int(i * (n_frames - 1) / 8)})" for i in range(9))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(video), "-vf",
                    f"select='{picks}',scale=640:-2,tile=3x3", "-frames:v", "1", "-fps_mode", "passthrough", str(out)],
                   check=True)


if __name__ == "__main__":
    import sys
    if sys.argv[1] != "lint":
        raise SystemExit("usage: feelcheck.py lint <gta session dir> <cfg> [msm2_limits.json]")
    gdir, name = Path(sys.argv[2]), sys.argv[3]
    f0 = json.loads((gdir / f"sbs_{name}.json").read_text())["padscript_start"]["frame"]
    rows, _ = load(gdir / f"sbs_{name}", f0)
    result = lint(rows, load_bones(gdir / f"sbs_{name}", f0), sorted(s for s in rows if s >= 0),
                  Path(sys.argv[4]) if len(sys.argv) > 4 else MSM2_LIMITS)
    for check, found in result.items():
        if check != "pass":
            print(f"{check}: {len(found)}")
            for r in found[:6]:
                print("   ", r)
    print("pass" if result["pass"] else "FAIL")

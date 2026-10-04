"""The user's failure checks on a plugin log (board 10-02 01:50) and the contact sheet every RESULT shows.

On traversal frames a clip plays (anim_playing, read on frame + 1: it reports one tick late, anim-blend 14:59) on at
least 90% and the root bone turns at most 60 deg per frame, the hand-over step included; a fall line (voice *FALL*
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
"""
import csv
import json
import math
import subprocess
from pathlib import Path

import numpy as np

ANIM_PLAYING_MIN = 0.9
ROOT_STEP_MAX = 60.0
LANDING_S = 2.0
UPRIGHT_MIN = 0.5  # root bone z axis . world up; crouch landing >= 0.85, lying after it <= 0.1 (demo30 4124: -0.13)
FACING_MIN_SPEED = 2.0  # m/s; slower has no heading to face
# share of a segment's video frames equal to one of the 6 before: a stalled PipeWire capture cycles through a few stale
# buffers (demo37-20261002-184959: 1.0 in every segment); live video 0.08-0.40 (demo38-20261002-185919, launch perched)
VIDEO_REPEATS_MAX = 0.8
MSM2_LIMITS = Path(__file__).resolve().parents[2] / "data/gta/msm2_limits.json"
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
        family = MSM2_FAMILY.get(host, ("HeroStateJumpLand",) if host == "gta" else ())
        hits = [v for s, v in msm2.items() if s == HOST_STATE.get(host) or s.startswith(family or ("\0",))]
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


def checks(rows: dict[int, dict], root: dict[int, Mat], frames: list[int], *, camera_source: str = 'follow') -> dict:
    if camera_source not in ('follow', 'displayed'):
        raise ValueError(f'unknown camera source {camera_source}')
    pose = camera_pose if camera_source == 'follow' else displayed_camera_pose
    trav = [s for s in frames if rows[s]["host"] != "gta" and s + 1 in rows]
    playing = sum(rows[s + 1]["anim_playing"] == "1" for s in trav)
    steps = [(turn_deg(root[s], root[s + 1]), s) for s in frames
             if s + 1 in rows and (rows[s]["host"], rows[s + 1]["host"]) != ("gta", "gta")]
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
    c = {"anim_playing": f"{playing}/{len(trav)}", "root_step_max": [round(worst[0], 1), worst[1]],
         "fall_line_starts_outside_fall": bad_start, "fall_line_on_ground": landed[:1] + landed[-1:],
         "landing_falls": landing, "landing_window_short": short,
         "camera_over_msm2": [len(over), over[0] if over else None],
         "camera_no_msm2_state": sorted({h for hs in held.values() for h in hs} - limits.keys()),
         "swing_facing_over_msm2": [len(turned), turned[0] if turned else None], "swing_facing_no_msm2": no_facing}
    c["pass"] = (playing >= ANIM_PLAYING_MIN * len(trav) and worst[0] <= ROOT_STEP_MAX and not bad_start
                 and not landed and not landing and not short and not over and not c["camera_no_msm2_state"]
                 and not turned and not no_facing)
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

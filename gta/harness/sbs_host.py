#!/usr/bin/env python3
"""Side-by-side video: an MSM2 test set session (left, the real game) and the same pad script played by Trevor in
the host build (right, GTA V with the plugin), frame-synced on the pad script (GOAL.md "Feel").
`render-engine` pairs real MSM2 with the standalone native hero on the same pad.

  session.py --owner O --name sbs sbs_host.py run sbs/<cfg>.json [:: sbs_host.py run sbs/<cfg2>.json ...]
                                                                           GTA side, needs the gta5 lock
  session.py --owner O --name probe sbs_host.py probe sbs/<cfg>.json <sbs_spot.py output>
                                     GTA collision on each spot's hero path up to the RT (run refuses a cut path)
  sbs_host.py engine <tse_game> <gta session dir> <cfg> [--to S]           engine side -> <session>/engine_<cfg>/
  sbs_host.py render <gta session dir> <cfg> [--from S] [--to S] [--out FILE]
                                                composite -> <session>/sbs_<cfg>.mp4
  sbs_host.py render-engine <engine output dir> [--out FILE]      real MSM2 / native standalone

Config (sbs/<cfg>.json): `msm2` session dir (recorded with video), `pad` (the session's pad script), `spot` (GTA
x, y, roof z, heading: where the hero path starts and the direction it leaves in, from sbs_spot.py), `clock`,
`weather`, `window` (default script frame range of the render), `seed_takeoff` (true: the host enters
HeroStateJump at the MSM2 hero's takeoff row with his recorded request and facing, plugin
`swing_enter_jump <row> <hex> <fx> <fz>`; lead ruling 10-01 21:37, for the perch jump the host does not have), or `start_perch` (true: the host starts in
HeroStateBeamIdle on the GTA point perch at the spot from script frame 0, plugin `swing_enter_perch 0 <idle>` with
msm2_perch_camera_idle; the spot is a
perch from sbs_spot.py, Trevor faces the spot heading turned as MSM2's hero faced from his path (msm2_perch_facing), and GTA's
camera waits at the port's own perch camera on that perch (perch_camera, tse_game's row 0), which the host's camera
continues: there is no turn calibration, the host plays the whole script). Every run gives the host's swing InitAnim
MSM2's state of the game's global generator (.data 0xc149df8) at each of its calls (plugin `initanim_rng`, from the
recording's fn_132b040), so the weighted pick of the swing's clips (kick A or B) is MSM2's: every game system draws
from that generator between two swings, so its state at a swing is not computable from an earlier one. The web zip's
hand draws use the host's own generator (where both hands can attach, MSM2 drops one by a draw; zip_hands below only
reports MSM2's hands).
Standalone seeds can also restore recorded tracker/SwingCam history and, with `seed_follow_turn`,
the selected entry's two native follower angular rates once. Follower history requires `seed_swing_camera`;
it supplies no per-frame input or world-query answers and has no plugin command.
`start_ground` (true): Trevor enters MSM2 mode standing on the spot at script frame window[0] (plugin
`swing_enter_ground <row>`, HeroStateIdle; the reference's opening, e.g. Peter's drop off his perch, plays before it
with Trevor held there), GTA's camera placed at MSM2's camera offset, pitch and distance of that row (the host's camera
starts from it). Every config's setup (placement, camera calibration) runs with the
host held out of MSM2 mode (`swing_hold`) until its entry.

run: Trevor stands on the spot facing its heading (GTA turns a moving ped towards the stick direction gradually, so
he must already face it). The MSM2 hero path up to the first RT row must be clear of GTA's collision there (rays at
0.5 and 1.5 m above the feet; the 1 m heightmap sbs_spot.py uses misses thin props: a hoarding at the roof edge cut
the rt140 jump in sbs-20261002-025204). The script's opening rows up to the first left-stick or button row (MSM2's camera turn) are
played once with the camera behind him to measure GTA's camera yaw change; the camera then starts at the relative
heading after which that turn leaves the camera as far from the spot heading as MSM2's camera is from the hero
path at that row (msm2_cam_off; a standing jump's direction is the snapped stick, not the stick). GTA turns its
camera by rate x frame time, so the turn differs with the frame rate (sbs-20261002-091544: 121 deg in the run, 160
in the dry run, Trevor jumped 39 deg off): the plugin also sets that yaw CAMERA_SET_ROWS rows before the first stick
row (padscript_camera), with MSM2's camera pitch there (the traversal's camera starts from GTA's), and GTA's orbit
distance is held where its camera is as far from the pivot as MSM2's at the hand-over (cam_orbit; standing still
GTA's was 0.55 m farther, sbs-20261002-202927). The run fails if the camera yaw or pitch is more than 1 deg or its
distance more than 0.1 m off at the hand-over. The MSM2 hero stands on the spot until his
takeoff (the hand-over row), and the plugin holds Trevor there until it (swing_enter_jump; GTA's own run start moved
him 0.13 m in the 3 stick rows before it, sbs-20261002-175741); the run fails if either moves more than TRAVEL_MAX_M
before the hand-over. Differences after the hand-over are the port's and stay in the video. Then the
script's rows up to the window end play through the plugin's `padscript` command (msm2host/padscript.h: one row per
frame; on the ground A is the host's jump, RT is the mode switch) while the plugin logs sbs_<cfg>.csv and capture.py
records GTA's gamescope (sbs_<cfg>.mkv). sbs_<cfg>.json: config, padscript_start (GTA frame of script frame 0), clock
pairs. Several configs can run in one session (session.py `::`); each waits until the previous traversal has ended.

engine: tse_game (through tools/heavy.sh, with the plugin's volumes, tuning and anim graph) plays the script's rows up
to the window end from Trevor's logged position and heading at script frame 0, at the config's clock and weather, and
renders every frame (engine_<cfg>/frames.csv row = script frame, frames/NNNNN.png). It takes the GTA run's takeoff
seed (--enter-jump) and GTA's camera rotation on the frame before the hand-over (--camera).

render: the MSM2 reference, hero and window come from the current config, so a GTA run renders against any MSM2
recording of the same pad. MSM2 frames come from its video_map.csv (video frame -> script frame). GTA frames: the plugin
row of script frame s is frame padscript_start + s; its qpc_us (Wine QueryPerformanceCounter = CLOCK_MONOTONIC_RAW)
plus the display latency gives the capture time, and the video frame is the first one captured at or after it
(capture stamps are CLOCK_MONOTONIC, mapped to RAW through the clock pairs). The latency is measured from the
probe's first turn row (before the placement, Trevor standing on the spot: PROBE_STILL rows, then the right stick
held for PROBE_TURN rows): the first video frame from which the image shifts sideways (phase correlation, in
the screen region with the strongest correlation peak) on three frames in a row. Overlays: script
frame, hero state (MSM2 state_enter; host: traversal state or "gta"), speed, camera distance to the hero's
pitch_pivot (host: the plugin's cam_* columns to the feet + 0.02 m; MSM2: msm2rec, hooks mover_frame_b / fc_pivot_m);
strip chart of both speeds. Missing paired rows reject encoding; output follows MSM2
recorded frame durations so the comparison preserves its simulation clock.
"""
import argparse
import atexit
import csv
import hashlib
import json
import math
import os
import shutil
import signal
import struct
import subprocess
import sys
import time
from collections.abc import Callable
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "anim"))
import graph_trace  # noqa: E402
import feelcheck  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
W, H = 1280, 720          # capture size of both harnesses
PW, PH = 960, 540         # panel size in the output
STRIP = 150


def pad_rows(cfg: dict) -> list[list[str]]:
    """Actual native PADs; recorded_tail includes observed source-0 rows after script completion.
    The hook plays pad lines by game time, so a line covers different frame counts in every take."""
    frames = list(csv.DictReader(open(msm2_rec(ROOT / cfg["msm2"])[2])))
    tail = cfg.get("recorded_tail", False)
    if tail and any("pad_source" not in r for r in frames):
        raise RuntimeError("recorded_tail requires source-tagged actual native PAD records")
    selected = [r for r in frames if r["buttons"] and (tail or r.get("pad_source", "1") != "0")]
    if [int(r["script_frame"]) for r in selected] != list(range(len(selected))):
        raise RuntimeError("native PAD rows are incomplete; do not synthesize missing controls")
    return [[r[k] for k in ("buttons", "lt", "rt", "lx", "ly", "rx", "ry")] for r in selected]


def write_pad(rows: list[list[str]], dts: list[float], input_dts: list[float | None], path: Path) -> None:
    """One line per row with the MSM2 recording's frame time (game dt) and input dt of that row as 8th and 9th
    columns: the host steps the row with them, so both games cover the same time per row and both input clocks
    advance alike."""
    if len(dts) < len(rows) or len(input_dts) < len(rows):
        raise RuntimeError(f"{path.name}: {len(rows)} rows, the recording has frame times for {len(dts)} and input dts "
                           f"for {len(input_dts)}")
    if None in input_dts[:len(rows)]:
        raise RuntimeError(f"{path.name}: no recorded input dt at row {input_dts.index(None)}")
    path.write_text("".join(f"1 {' '.join(r)} {dt:.17g} {idt:.17g}\n" for r, dt, idt in zip(rows, dts, input_dts)))


def msm2_dts(cfg: dict) -> list[float]:
    """The MSM2 recording's frame time per script frame from 0 (seconds)."""
    return [float(r["dt"]) for r in csv.DictReader(open(msm2_rec(ROOT / cfg["msm2"])[2]))]


def msm2_input_dts(cfg: dict) -> list[float | None]:
    """The MSM2 recording's input dt per script frame from 0 (seconds; None where it is not recorded)."""
    return [float(r["input_dt"]) if r["input_dt"] else None
            for r in csv.DictReader(open(msm2_rec(ROOT / cfg["msm2"])[2]))]


# ---------------------------------------------------------------- run (inside session.py)

RAY_FLAGS = 19  # map, vehicles, objects: what the host's own queries test (msm2host/world.cpp kRayFlags)
BODY_HEIGHTS = (0.5, 1.5)  # metres above the feet the path rays run at
FOLIAGE_FLAGS = 256  # GTA shape test flag for foliage
CAMERA_SET_ROWS = 3  # the plugin sets GTA's camera yaw this many rows before the first stick row (padscript_camera)
PIVOT_Z = -0.98  # the host's feet are kPedOrigin (1 m) below the ped origin; MSM2's pitch_pivot ~0.02 m above the feet
TRAVEL_MAX_M = 0.01  # hero travel before the hand-over: both stand on the spot until it


def gta_point(r: dict, k: str) -> np.ndarray:
    """Export point k ("p" feet, "a" swing attach) of row r in GTA axes (msm2host/coords.h toGta)."""
    return np.array([float(r[k + "x"]), -float(r[k + "z"]), float(r[k + "y"])])


def gta_turn(cfg: dict) -> tuple[dict[int, dict], Callable[[np.ndarray], np.ndarray]]:
    """The MSM2 export rows by script frame, and the turn of an MSM2 offset (GTA axes) onto the spot heading, as
    sbs_spot.py turns it: the hero's first 2 m of horizontal travel (from window[0] for start_ground, msm2_path_dir)
    point along the heading."""
    export, s0 = msm2_export(ROOT / cfg["msm2"])
    rows = {int(r["frame"]) - s0: r for r in csv.DictReader(open(export))}
    start = cfg["window"][0] if cfg.get("start_ground") else 0
    u = next(v[:2] / np.linalg.norm(v[:2]) for v in (gta_point(rows[s], "p") - gta_point(rows[start], "p")
                                                     for s in sorted(rows) if s >= start) if np.linalg.norm(v[:2]) > 2)
    h = math.radians(cfg["spot"]["heading"])
    f, r = np.array([-math.sin(h), math.cos(h)]), np.array([math.cos(h), math.sin(h)])
    return rows, lambda v: np.array([*((v[:2] @ u) * f + (v[:2] @ np.array([u[1], -u[0]])) * r), v[2]])


def gta_path(cfg: dict, s_to: int, s_from: int = 0) -> list[tuple[int, np.ndarray]]:
    """(script frame s, GTA offset of the MSM2 hero's feet after s from frame 0) every 3rd frame up to s_to, on the
    spot heading. After s is export row s + 1: the export's position is the frame's start (sbs_diff.py)."""
    rows, turn = gta_turn(cfg)
    return [(s, turn(gta_point(rows[s + 1], "p") - gta_point(rows[0], "p"))) for s in range(s_from, s_to + 1, 3)]


def wait_frames(send, parse, n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.01)


def spot_ground(send, parse, sp: dict, d: float) -> dict:
    """Trevor on the spot moved d m along its heading, on GTA's collision there (a downward ray, so parapets count)."""
    h = math.radians(sp["heading"])
    x, y = sp["x"] - math.sin(h) * d, sp["y"] + math.cos(h) * d
    send(f"tp {x} {y} {sp['z'] + 1} {sp['heading']}", 60)
    wait_frames(send, parse, 90)
    r = parse(send(f"ray {x} {y} {sp['z'] + 8} {x} {y} {sp['z'] - 40}"))
    send("clear_lines")
    if r["hit"] != "1":
        raise RuntimeError(f"no ground {d:.2f} m ahead of the spot {sp}")
    return {"x": x, "y": y, "z": float(r["pos"].split(",")[2]), "heading": sp["heading"]}


def start_facing(cfg: dict) -> float:
    """Trevor's heading on the spot: the path heading; for a perched start turned as MSM2's hero faced from his path on
    the perch (msm2_perch_facing). With a takeoff seed, the seed's forward (swing_enter_jump sets it on the takeoff frame:
    facing the spot heading until then turned Trevor 71 deg in one frame, sbs-20261002-163023)."""
    h = cfg["spot"]["heading"]
    if cfg.get("start_perch"):
        return (h + msm2_perch_facing(cfg)) % 360
    if cfg.get("seed_attach"):
        fx, fz = attach_seed(cfg)[8:10]
        return math.degrees(math.atan2(-fx, -fz)) % 360
    if cfg.get("seed_wallrun"):
        fx, fz = wallrun_seed(cfg)[18:20]
        return math.degrees(math.atan2(-fx, -fz)) % 360
    if cfg.get("seed_takeoff"):
        fx, fz = takeoff_seed(cfg)[2:]
        return math.degrees(math.atan2(-fx, -fz)) % 360  # MSM2 (x, z) is GTA (x, -y); GTA forward (-sin h, cos h)
    return h


def entry_row(cfg: dict) -> int:
    """Seeded traversal boundary, explicit native-ground window start, or the first RT row."""
    if cfg.get("seed_attach"):
        return int(attach_fields(cfg)[0])
    if cfg.get("seed_wallrun"):
        return int(msm2_wallrun(cfg).read_text().split()[0])
    if cfg.get("seed_takeoff") or cfg.get("start_perch"):
        return int(msm2_rec(ROOT / cfg["msm2"])[1].read_text().split()[0])
    if cfg.get("start_ground"):
        return cfg["window"][0]
    return next(i for i, r in enumerate(pad_rows(cfg)) if float(r[2]))


def probe(cfg_path: Path, spots: Path) -> None:
    """For each "spot" JSON line of `spots` (sbs_spot.py output): the first GTA collision on the hero path up to the
    traversal's entry, or none, and the script frames over the window where foliage hides the hero from MSM2's
    camera (`foliage`)."""
    import gtactl
    send, parse = gtactl.send, gtactl.parse
    cfg = json.loads(cfg_path.read_text())
    if cfg.get("seed_follow_turn"):
        raise RuntimeError("seed_follow_turn is a standalone seed; no GTA plugin command exists")
    entry = entry_row(cfg)
    send("god 1")
    for line in open(spots):
        if line.startswith("{"):
            sp = json.loads(line)["spot"]
            c = {**cfg, "spot": sp}
            start = spot_ground(send, parse, sp, 0)
            print(json.dumps({"spot": sp, "block": path_block(send, parse, start, gta_path(c, entry)),
                              "foliage": sight_block(send, parse, start, msm2_eyes(c, cfg["window"][1] - 1))}),
                  flush=True)


def msm2_eyes(cfg: dict, s_to: int) -> list[tuple[int, np.ndarray, np.ndarray]]:
    """(script frame, MSM2's camera eye, the hero's chest) every 3rd frame up to s_to, as GTA offsets from the hero's
    feet at frame 0 on the spot heading (_cam.csv distance, yaw and pitch; within 1.5 m of the host camera on
    sbs-20261002-152047's opening)."""
    sdir = ROOT / cfg["msm2"]
    s0 = msm2_export(sdir)[1]
    cam = {int(r["frame"]) - s0: r for r in csv.DictReader(open(msm2_rec(sdir)[0]))}
    rows, turn = gta_turn(cfg)
    out = []
    for s in range(0, s_to + 1, 3):
        y, p = math.radians(float(cam[s]["yaw"])), math.radians(float(cam[s]["pitch"]))
        chest = turn(gta_point(rows[s], "p") - gta_point(rows[0], "p")) + (0, 0, 1.0)
        fwd = turn(np.array([math.cos(y) * math.cos(p), -math.sin(y) * math.cos(p), math.sin(p)]))
        out.append((s, chest - float(cam[s]["dist"]) * fwd, chest))
    return out


def sight_block(send, parse, start: dict, eyes: list[tuple[int, np.ndarray, np.ndarray]]) -> list[int]:
    """Script frames where a ray from the camera eye to the hero's chest (msm2_eyes, from `start`'s feet) hits
    foliage, which GTA's camera does not collide with (the roof garden in sbs-20261002-152047)."""
    p0 = np.array([start["x"], start["y"], start["z"]])
    hit = []
    for s, eye, chest in eyes:
        r = parse(send(f"ray {' '.join(f'{v:.3f}' for v in (*(p0 + eye), *(p0 + chest)))} {FOLIAGE_FLAGS}"))
        if r["hit"] == "1":
            hit.append(s)
    send("clear_lines")
    return hit


def path_block(send, parse, start: dict, path: list[tuple[int, np.ndarray]]) -> tuple[int, str] | None:
    """First (script frame, hit position) where GTA's collision cuts the hero path from `start` (feet), else None."""
    p0 = np.array([start["x"], start["y"], start["z"]])
    for (_, a), (s, b) in zip(path, path[1:]):
        if np.linalg.norm(b - a) < 0.05:
            continue
        for dz in BODY_HEIGHTS:
            pa, pb = p0 + a + (0, 0, dz), p0 + b + (0, 0, dz)
            r = parse(send(f"ray {' '.join(f'{v:.3f}' for v in (*pa, *pb))} {RAY_FLAGS}"))
            if r["hit"] == "1":
                send("clear_lines")
                return s, r["pos"]
    send("clear_lines")
    return None


def first_stick_row(rows: list) -> int:
    """The script's first left-stick or button row (the rows before it are MSM2's camera turn)."""
    return next(i for i, r in enumerate(rows) if r[0] != "-" or int(r[3]) or int(r[4]))


def run(cfg_path: Path) -> None:
    cfg = json.loads(cfg_path.read_text())
    import gtactl
    send, parse = gtactl.send, gtactl.parse
    sdir = Path(os.environ["TS_SESSION_DIR"])
    rows = pad_rows(cfg)
    first = first_stick_row(rows)
    cam_off = msm2_cam_off(cfg, first)
    name = cfg_path.stem
    attach = attach_seed(cfg) if cfg.get("seed_attach") else None
    wallrun = wallrun_seed(cfg) if cfg.get("seed_wallrun") else None
    seeded = attach is not None or wallrun is not None
    if attach is not None and wallrun is not None:
        raise RuntimeError("choose one scripted traversal entry")
    seed = takeoff_seed(cfg) if cfg.get("seed_takeoff") and not seeded else None
    rngs = initanim_rng(cfg)
    perch = cfg.get("start_perch")
    ground = cfg.get("start_ground")
    dts = msm2_dts(cfg)
    turn_pad = sdir / f"turn_{name}.pad"
    input_dts = msm2_input_dts(cfg)
    write_pad(rows[:first], dts, input_dts, turn_pad)
    play_pad = sdir / f"play_{name}.pad"
    write_pad(rows[:cfg["window"][1]], dts, input_dts, play_pad)
    probe_pad = sdir / f"probe_{name}.pad"
    write_pad([["-", "0", "0", "0", "0", "0", "0"]] * PROBE_STILL + [["-", "0", "0", "0", "0", "32767", "0"]] * PROBE_TURN,
              [1 / 60] * (PROBE_STILL + PROBE_TURN), [1 / 60] * (PROBE_STILL + PROBE_TURN), probe_pad)

    frames = lambda n: wait_frames(send, parse, n)

    def cam_yaw() -> float:
        return float(send("native GET_GAMEPLAY_CAM_ROT v3 i:2").split(",")[2])

    def settled_yaw() -> float:
        """Wait for GTA easing and transient shake to finish before calibrating the script."""
        y = cam_yaw()
        for _ in range(90):  # 221610 still moved 0.172 degrees/10 frames at the former limit.
            frames(10)
            y, last = cam_yaw(), y
            # 224659: three small yaw steps occurred during native shake; it ended without intervention.
            shaking = send("native IS_GAMEPLAY_CAM_SHAKING b")
            if shaking == "0" and abs((y - last + 540) % 360 - 180) < 0.02:
                return y
        raise RuntimeError(f"camera not settled: shake={shaking}, yaw {y:.3f} deg ({last:.3f} 10 frames before), Trevor heading "
                           f"{parse(send('state'))['heading']}")

    def ahead(d: float) -> dict:
        return spot_ground(send, parse, cfg["spot"], d)

    def hold() -> None:  # GTA mode for the setup: MSM2 mode would keep the previous config's hero
        send("swing_hold")
        frames(10)
        if parse(send("swing"))["active"] != "0":
            raise RuntimeError("MSM2 mode still active after swing_hold")

    hold()
    s = ahead(0)
    entry = entry_row(cfg)
    block = None if seeded or ground else path_block(send, parse, s, gta_path(cfg, entry))  # ground: held until entry
    if block:
        raise RuntimeError(f"GTA collision on the hero path at script frame {block[0]} ({block[1]}); pick another spot "
                           f"(sbs_host.py probe)")

    def cam_dist(r: dict | None = None) -> float:
        """GTA's camera eye to the host's pitch pivot (sbs_diff cam_dist), now or on log row r."""
        if r is None:
            cam = [float(v) for v in send("native GET_GAMEPLAY_CAM_COORD v3").split(",")]
            x, y, z = (float(v) for v in parse(send("state"))["pos"].split(","))
        else:
            cam = [float(r[k]) for k in ("cam_x", "cam_y", "cam_z")]
            x, y, z = (float(r[k]) for k in ("x", "y", "z"))
        return math.dist(cam, (x, y, z + PIVOT_Z))

    def settled_dist() -> float:
        d = cam_dist()
        for _ in range(30):
            frames(10)
            d, last = cam_dist(), d
            if abs(d - last) < 0.005:
                return d
        raise RuntimeError(f"camera distance still moving at {d:.3f} m")

    def place(cam_rel: float, pitch: float | None = None, dist: float | None = None, keep_pitch: bool = True) -> float:
        """Trevor on the start, camera yaw at spot heading + cam_rel (read back and corrected), and the camera pitch
        if given (relative pitch is added to GTA's rest pitch). dist: at that pitch, GTA's orbit distance is held
        (cam_orbit, until the traversal takes over) where the camera is dist from the pivot; keep_pitch False then
        returns the camera to its rest pitch for padscript_camera to set. Returns the yaw error."""
        face = start_facing(cfg)
        send(f"tp {s['x']} {s['y']} {s['z'] + 1} {face}", 60)
        frames(90)
        for _ in range(21):  # the camera follows a long teleport over a few seconds
            rendering = send("native IS_GAMEPLAY_CAM_RENDERING b")
            cam = [float(v) for v in send("native GET_GAMEPLAY_CAM_COORD v3").split(",")]
            away = math.dist(cam, (s["x"], s["y"], s["z"] + 1))
            if rendering == "1" and away <= 15:
                break
            frames(10)
        else:
            raise RuntimeError(f"gameplay camera not on Trevor: rendering={rendering}, {away:.1f} m away")
        want = s["heading"] + cam_rel
        arg = (want - face + 540) % 360 - 180
        for _ in range(4):
            send(f"native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:{arg}")
            send("native SET_GAMEPLAY_CAM_RELATIVE_PITCH v f:0 f:1")
            err = (settled_yaw() - want + 540) % 360 - 180
            print(f"camera yaw error {err:.2f} deg after relative heading {arg:.2f}", flush=True)
            if abs(err) < 1:
                break
            arg -= err
        else:
            raise RuntimeError(f"camera yaw stays {err:.2f} deg off")
        if pitch is not None:
            rest = float(send("native GET_GAMEPLAY_CAM_ROT v3 i:2").split(",")[0])
            send(f"native SET_GAMEPLAY_CAM_RELATIVE_PITCH v f:{pitch - rest} f:1")
            frames(30)
            got = float(send("native GET_GAMEPLAY_CAM_ROT v3 i:2").split(",")[0])
            if abs(got - pitch) > 1:
                raise RuntimeError(f"camera pitch {got:.2f} deg, want {pitch:.2f} (rest {rest:.2f})")
        if dist is not None:
            orbit = dist
            for _ in range(6):
                send(f"cam_orbit {orbit}")
                got = settled_dist()
                print(f"camera {got:.3f} m from the pivot at orbit distance {orbit:.3f}, want {dist:.3f}", flush=True)
                if abs(got - dist) < 0.03:
                    break
                orbit += dist - got
            else:
                raise RuntimeError(f"camera stays {got:.3f} m from the pivot, want {dist:.3f}")
        if not keep_pitch:
            send("native SET_GAMEPLAY_CAM_RELATIVE_PITCH v f:0 f:1")
            frames(30)
        return err

    for c in ("swing 1", "god 1", "wanted 0", "maxwanted 0", "hud 0", f"time {cfg['clock'][0]} {cfg['clock'][1]} 0 1",
              f"weather {cfg['weather']}"):
        send(c)
    gs = subprocess.run([str(ROOT / "gta/harness/gta.sh"), "pid"], check=True, capture_output=True, text=True).stdout.strip()
    cap = subprocess.Popen([sys.executable, str(ROOT / "harness/capture.py"), gs, str(sdir / f"sbs_{name}.mkv"),
                            str(sdir / f"sbs_{name}_frames.csv")], stdout=subprocess.PIPE, text=True)
    assert cap.stdout.readline().strip() == "capturing"
    atexit.register(lambda: cap.poll() is None and (cap.send_signal(signal.SIGINT), cap.wait(30)))  # a placement that raises
    clocks = [(time.clock_gettime_ns(time.CLOCK_MONOTONIC), time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW))]
    send(f"log sbs_{name}")
    place(0)
    pos = gtactl.out_size()
    send(f"padscript {probe_pad}", 30)
    probe = int(parse(gtactl.wait_event("padscript_start", pos, 5))["frame"]) + PROBE_STILL
    if seeded:
        # Only the seeded segment is shown. Its own camera matrix starts the host camera; the held prefix is used
        # for pad history and the capture latency probe, not as a traversal comparison.
        hand, msm2_m = entry, None
        cam_row, cam_rel, turn = 0, 0.0, 0.0
        cam_yaw_want, cam_pitch_want, cam_dist_want = s["heading"], None, None
        place(0)
    elif ground:
        hand = entry
        # The prefix before the entry plays with Trevor held, and its right stick turns GTA's camera
        # (peter_ground_stairs turns MSM2's camera to the steps): the plugin sets the camera again CAMERA_SET_ROWS rows
        # before the entry (padscript_camera below).
        cam_row, cam_off, turn = hand - CAMERA_SET_ROWS, msm2_cam_off(cfg, hand), 0.0
        if any(int(r[5]) or int(r[6]) for r in rows[cam_row:hand]):
            raise RuntimeError(f"right stick in rows {cam_row}-{hand - 1}, where the camera is set")
        cam_rel = cam_off
        cam_yaw_want = (s["heading"] + cam_off + 540) % 360 - 180
        cam_pitch_want = msm2_cam(cfg, hand, "pitch")
        msm2_m = 0.0
        cam_dist_want = msm2_cam(cfg, hand, "dist")
        place(cam_rel, cam_pitch_want, cam_dist_want)
    elif perch:
        cam_row, cam_off, turn = 0, msm2_cam_off(cfg, 0), 0.0
        cam_rel = cam_off
        cam_yaw_want = (s["heading"] + cam_off + 540) % 360 - 180
        cam_pitch_want = msm2_cam(cfg, 0, "pitch")
        hand, msm2_m = 0, 0.0
        cam_dist_want = msm2_cam(cfg, 0, "dist")
        place(cam_rel, cam_pitch_want)
        eye, fwd, fov = perch_camera(cfg)
        send("cam " + " ".join(f"{v:.4f}" for v in (*eye, *(e + f for e, f in zip(eye, fwd)), fov)))
    else:
        place(0)
        y0 = cam_yaw()
        send(f"padscript {turn_pad}", 60)
        turn = (cam_yaw() - y0 + 540) % 360 - 180
        cam_rel = (cam_off - turn + 540) % 360 - 180
        print(f"camera turn over {first} rows: {turn:.2f} deg, MSM2 camera {cam_off:.2f} deg left of the path, camera "
              f"relative heading {cam_rel:.2f}", flush=True)
        cam_row = first - CAMERA_SET_ROWS
        if any(int(r[5]) or int(r[6]) for r in rows[cam_row:first]):
            raise RuntimeError(f"right stick in rows {cam_row}-{first - 1}, where the camera is set")
        cam_yaw_want = (s["heading"] + cam_off + 540) % 360 - 180
        cam_pitch_want = msm2_cam(cfg, cam_row, "pitch")
        hand = entry
        cam_dist_want = msm2_cam(cfg, hand, "dist")
        place(cam_rel, cam_pitch_want, cam_dist_want, keep_pitch=False)
        export, s0 = msm2_export(ROOT / cfg["msm2"])
        ex = {int(r["frame"]) - s0: r for r in csv.DictReader(open(export))}
        msm2_m = math.dist(*[(float(ex[f]["px"]), float(ex[f]["pz"])) for f in (0, hand)])
        if msm2_m > TRAVEL_MAX_M:
            raise RuntimeError(f"MSM2's hero moves {msm2_m:.3f} m before the takeoff at {hand}; swing_enter_jump holds "
                               f"Trevor on the spot until then")

    frames(30)
    if attach:
        send("swing_enter_swing " + " ".join(map(str, attach)))
    elif wallrun:
        send("swing_enter_wallrun " + " ".join(map(str, wallrun)))
    elif ground:
        send(f"swing_enter_ground {hand}")
        send(f"padscript_camera {cam_row} {cam_yaw_want} {cam_pitch_want}")
    elif perch:
        send(f"swing_enter_perch 0 {msm2_perch_camera_idle(cfg)!r}")
    else:
        if seed:
            send("swing_enter_jump " + " ".join(map(str, seed)))
        send(f"padscript_camera {cam_row} {cam_yaw_want} {cam_pitch_want}")
    graph_seed = predecessor_seed(cfg) if seeded else None
    if graph_seed:
        send("swing_seed_graph " + " ".join(map(str, graph_seed)))
    tracker_seed = swing_tracker_seed(cfg) if cfg.get("seed_swing_tracker") else None
    if tracker_seed:
        send("swing_seed_swing_tracker " + tracker_seed["hex"])
    if rngs:
        send(f"initanim_rng {rngs}")
    log = gtactl.CTL / f"sbs_{name}.csv"

    def landing_tail() -> None:
        """Keep logging until the last hand-back has feelcheck.LANDING_S of rows after it: a hand-back near the
        script's end still gets its whole landing window (003511 handed back at script row 805 and the log ended
        1.67 s later). The plugin flushes the log every frame; a row still being written is not read."""
        frames(30)
        while True:
            text = log.read_text()
            rs = list(csv.DictReader(text[:text.rfind("\n") + 1].splitlines()))
            backs = [i for i in range(1, len(rs)) if rs[i]["host"] == "gta" != rs[i - 1]["host"]]
            if not backs or int(rs[-1]["game_ms"]) - int(rs[backs[-1]]["game_ms"]) >= feelcheck.LANDING_S * 1000:
                return
            frames(10)

    pos = gtactl.out_size()
    crash = None
    try:
        done = parse(send(f"padscript {play_pad}", cfg["window"][1] / 30 + 60))
        landing_tail()
        send("log off")
    except (TimeoutError, gtactl.GtaError) as e:
        crash = e
    clocks.append((time.clock_gettime_ns(time.CLOCK_MONOTONIC), time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)))
    cap.send_signal(signal.SIGINT)
    cap.wait(300)  # the encoder flushes ~150 MB captures; 30 s cut later configs in the same session
    start = parse(gtactl.wait_event("padscript_start", pos, 5))
    for f in (log, gtactl.CTL / f"sbs_{name}_bones.csv", gtactl.CTL / f"sbs_{name}_world.csv"):
        shutil.copy2(f, sdir / f.name)
    script_answers(gtactl.CTL / f"sbs_{name}_answers.bin", sdir / f"sbs_{name}_answers.bin", int(start["frame"]))
    logged = {int(r["frame"]): r for r in csv.DictReader(open(sdir / log.name))}
    before_hand = logged[int(start["frame"]) + hand - 1]
    gta_m = math.dist(*[(float(r["x"]), float(r["y"])) for r in (logged[int(start["frame"])], before_hand)])
    cam_err = None if seeded else (float(before_hand["cam_rz"]) - cam_yaw_want + 540) % 360 - 180
    pitch_err = None if seeded else float(before_hand["cam_rx"]) - cam_pitch_want
    dist_err = None if cam_dist_want is None else cam_dist(before_hand) - cam_dist_want
    core = ROOT / "gta/plugin/build/TrevorSwingCore.dll"
    plugin = {"core_sha1": hashlib.sha1(core.read_bytes()).hexdigest()[:12],
              "core_built": time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(core.stat().st_mtime))}
    meta = {"config": str(cfg_path), **cfg, "plugin": plugin, "start": s, "handover_row": hand, "takeoff_seed_row": seed and seed[0], "msm2_travel_m": msm2_m,
            "attach_seed": attach,
            "wallrun_seed": wallrun,
            "graph_seed": graph_seed,
            "swing_tracker_seed": tracker_seed,
            "gta_travel_m": gta_m, "turn_rows": first, "camera_turn_deg": turn, "msm2_camera_off_deg": cam_off,
            "camera_relative_heading": cam_rel, "camera_set_row": cam_row, "camera_yaw_error": cam_err, "camera_pitch_error": pitch_err, "camera_dist_error": dist_err, "latency_probe_frame": probe, "padscript_start": {k: int(v) for k, v in start.items()},
            "clocks_mono_raw_ns": clocks}
    if crash:
        # the game died during the script: the rows logged up to then still render
        last = max(int(r["frame"]) for r in csv.DictReader(open(sdir / log.name)))
        meta |= {"crash": str(crash), "padscript_done": {"frame": last, "frames": last - int(start["frame"]) + 1}}
        (sdir / f"sbs_{name}.json").write_text(json.dumps(meta, indent=1))
        raise crash
    meta |= {"padscript_done": {k: int(v) for k, v in done.items()}, "final_state": parse(send("state")),
             "host": parse(send("swing"))}
    (sdir / f"sbs_{name}.json").write_text(json.dumps(meta, indent=1))
    print(json.dumps(meta, indent=1))
    if gta_m > TRAVEL_MAX_M:
        raise RuntimeError(f"Trevor moved {gta_m:.3f} m before the hand-over at {hand}")
    if not seeded and (abs(cam_err) > 1 or abs(pitch_err) > 1 or (dist_err is not None and abs(dist_err) > 0.1)):
        raise RuntimeError(f"camera yaw {cam_err:.2f}, pitch {pitch_err:.2f} deg, distance {dist_err:.3f} m off at the "
                           f"hand-over (padscript_camera row {cam_row}, cam_orbit)")


# ---------------------------------------------------------------- render

def decode(video: Path, wanted: list[int]):
    """Yields (index, HxWx3 array) for the sorted unique frame indices in `wanted`."""
    lo, hi = wanted[0], wanted[-1]
    # rawvideo warns about equal dts after select; every frame is still written (checked against ffprobe counts)
    p = subprocess.Popen(["ffmpeg", "-loglevel", "fatal", "-i", str(video), "-vf",
                          f"select='between(n\\,{lo}\\,{hi})',scale={W}:{H}", "-fps_mode", "passthrough",
                          "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE)
    want = set(wanted)
    try:
        n = lo
        while n <= hi:
            buf = p.stdout.read(W * H * 3)
            if len(buf) < W * H * 3:
                raise RuntimeError(f"{video}: ended at frame {n}, wanted up to {hi}")
            if n in want:
                yield n, np.frombuffer(buf, np.uint8).reshape(H, W, 3)
            n += 1
    finally:
        p.stdout.close()
        if p.poll() is None:
            p.kill()
        p.wait()


SCRATCH = ROOT / "data/scratch/sidebyside"
HEAVY = str(ROOT / "tools/heavy.sh")  # the exports load the whole rec.bin
HEAD_BUILD = ROOT / "data/build-head/latest/build"  # published by tools/headcheck.sh


def msm2_export(sdir: Path) -> tuple[Path, int]:
    """The recording's export, refreshed when its reader changes, and its script start frame."""
    rec = hashlib.sha1((sdir / "session.json").read_bytes()).hexdigest()[:10]
    export = SCRATCH / f"{sdir.name}_{rec}_game.csv"
    readers = [ROOT / "harness" / name for name in ("sidebyside.py", "states.py")]
    if not export.exists() or export.stat().st_mtime_ns < max(p.stat().st_mtime_ns for p in readers):
        SCRATCH.mkdir(parents=True, exist_ok=True)
        subprocess.run([HEAVY, sys.executable, str(ROOT / "harness/sidebyside.py"), "--export", str(sdir), str(export)],
                       check=True, cwd=ROOT / "harness")
    return export, json.loads((sdir / "session.json").read_text())["script_start_frame"]


def msm2_side(sdir: Path) -> tuple[dict, dict]:
    """script frame -> video frame, and script frame -> (state, speed, camera distance) from the recording."""
    sys.path.insert(0, str(ROOT / "harness"))
    from presentation import native_video_map
    vmap = native_video_map(sdir)
    if vmap is None:
        vmap = {}
        for r in csv.DictReader(open(sdir / "video_map.csv")):
            if r["script_frame"]:
                vmap.setdefault(int(r["script_frame"]), int(r["video_frame"]))
    export, s0 = msm2_export(sdir)
    camf = msm2_rec(sdir)[0]
    cam = {int(r["frame"]): float(r["dist"]) for r in csv.DictReader(open(camf))}
    track = {}
    for r in csv.DictReader(open(export)):
        if not r["vx"]:  # last frame: no finite difference
            continue
        v = [float(r[k]) for k in ("vx", "vy", "vz")]
        f = int(r["frame"])
        track[f - s0] = (r["state"] or "-", math.sqrt(sum(x * x for x in v)), cam.get(f))
    return vmap, track


FOLLOW_MOVER_VT = 0x537ff18  # FollowCameraMover vtable RVA (camera-port, board 10-01 11:37)
FALL_DATA_SIZE = 0xb0  # state_fall_enter.h FallData, what swing_enter_jump takes
FALL_DATA_DIR = 0x34  # horizontal direction, MSM2 world
FALL_DATA_UNTURNED = (0x40, 0x4c)  # f40, f4c: zero in every recorded takeoff; their frame is not known
SWING_DATA_SIZE = 0x84  # msm2/state_enter.h SwingEnterData (HeroStateSwingLocal_OnEnter 0x132f260)


def msm2_rec(sdir: Path, attach_row: int | None = None) -> tuple[Path, ...]:
    """The recording's camera distance (_cam.csv), takeoff request (_takeoff.txt), frame time per script frame
    and pad state (_frames.csv), zip hands (_hands.txt), InitAnim RNG states (_initanim.txt) and swing entries
    (_attach.txt) and animation web endpoints (_line.csv), cached next to its export; one recording load
    through tools/heavy.sh writes them together."""
    export, _ = msm2_export(sdir)
    out = [export.with_name(export.name.replace("_game.csv", s))
           for s in ("_cam.csv", "_takeoff.txt", "_frames.csv", "_hands.txt", "_initanim.txt", "_attach.txt", "_line.csv")]
    fields = out[5].read_text().split() if out[5].exists() else []
    stale_attach = len(fields) % 22 != 0 or (attach_row is not None and
                                          str(attach_row) not in fields[::22])
    stale_frames = not out[2].exists() or out[2].stat().st_mtime_ns < max(
        export.stat().st_mtime_ns, Path(__file__).stat().st_mtime_ns)
    if not all(p.exists() for p in out) or stale_attach or stale_frames:
        subprocess.run([HEAVY, sys.executable, __file__, "msm2rec", str(sdir), *map(str, out)], check=True)
    return tuple(out)


def msm2rec(sdir: Path, camf: Path, takeoff: Path, dtf: Path, handsf: Path, initanimf: Path, attachf: Path,
            linef: Path) -> None:
    """camf, per recording frame: distance from MSM2's camera eye (mover_frame_b post 'cam' row 3 on the hero's
    FollowCameraMover) to the pitch_pivot joint the camera follows (fc_pivot_m pre 'm' row 3), camera.spec, and the
    camera's yaw (degrees, atan2 in (x, z) of the same matrix's row 2, its forward) and pitch (degrees up).
    takeoff: script frame and hex of the first HeroStateJumpLocal_OnEnter request (pre 'data', the FallData the
    Jump enters with, state-machine.spec) at or after script frame 0, and the hero's forward x z there (pre 'xform'
    row 2; MSM2 often jumps off at an angle to it).
    dtf, per script frame from 0: the game's frame time (the recording's per-frame dt, seconds), its input dt (the raw
    frame time f64 0xc10e700 its input clock 0xc10e6f8 advances by: hero_update pre 'g_dt_raw', boot.spec; empty if
    unrecorded) and actual PAD state/source, including source-0 rows after completion (buttons '-' or hex; empty only
    if unrecorded).
    handsf: per web zip entry from script frame 0 (zip_p_enter pre 'td', zip.spec), the hand it attached with: L
    (td +0x83 bit 0x1000), R (0x2000), - (neither or both).
    initanimf: per swing InitAnim from script frame 0 (fn_132b040 pre 'rng', anim.spec), the game's RNG state 0xc149df8
    it draws its weighted pick from, hex, comma-separated; the plugin's initanim_rng.
    attachf: each swing OnEnter script row, 0x84-byte data, pre xform position/forward, fn_13371b0's pre mover
    velocity (0x350f0e0, excludes platform displacement) and the previous frame's
    follow camera matrix (before this frame's camera update), in MSM2 space. Empty if the recording has no swing.
    linef: post-update world endpoint matching Traversal::Output::lineAnchor: Swing processor handLocal+0x1ac
    through attachXf+0x160 (0x132daf0), or launch WorldPoint+0x190 while Lines+0x518 are held (0x139c090).
    The driver's f510 is a physics anchor; after entry it differs from the animation-controlled web endpoint."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    s0 = json.loads((sdir / "session.json").read_text())["script_start_frame"]
    rec = recording.load(sdir, {"mover_frame_b", "fc_pivot_m", "HeroStateJumpLocal_OnEnter", "zip_p_enter",
                                    "fn_132b040", "HeroStateSwingLocal_OnEnter", "fn_13371b0",
                                    "anim_swing_update", "pr_motion", "hero_update"})
    for need, spec in (("zip_p_enter", "zip.spec"), ("fn_132b040", "anim.spec")):
        if need not in {h.name for h in rec.hooks.values()}:
            raise RuntimeError(f"{sdir}: no {need} hook ({spec})")
    label = {d.id: (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    m4 = lambda b: np.frombuffer(b[:64], np.float32).reshape(4, 4).astype(float)
    follow, eye, piv, jump, hands, rngs, attaches = set(), {}, {}, None, "", [], []
    lines = {}
    velocities = {}
    input_dts = {}
    for c in rec.calls:
        dumps = {label[d.id]: d for d in c.dumps}
        hook = rec.hooks[c.hook].name
        if hook == "hero_update":
            if c.phase == 0:
                idt = struct.unpack("<d", dumps[(0, "g_dt_raw")].data)[0]
                if input_dts.setdefault(c.frame, idt) != idt:
                    raise RuntimeError(f"{sdir}: two input dts in frame {c.frame}")
        elif hook == "fc_pivot_m":
            piv[c.frame] = m4(dumps[(0, "m")].data)[3, :3]
        elif hook == "HeroStateJumpLocal_OnEnter":
            if jump is None and c.phase == 0 and c.frame >= s0:
                fwd = m4(dumps[(0, "xform")].data)[2, :3]
                if abs(fwd[1]) > 0.01:
                    raise RuntimeError(f"{sdir}: hero not upright at the takeoff (forward {fwd})")
                jump = (c.frame - s0, dumps[(0, "data")].data, fwd[[0, 2]] / np.linalg.norm(fwd[[0, 2]]))
        elif hook == "HeroStateSwingLocal_OnEnter":
            if c.phase == 0 and c.frame >= s0:
                xf = m4(dumps[(0, "xform")].data)
                if abs(xf[2, 1]) > 0.01:
                    raise RuntimeError(f"{sdir}: hero not upright at the attach (forward {xf[2, :3]})")
                attaches.append((c.frame, dumps[(0, "data")].data[:SWING_DATA_SIZE], xf))
        elif hook == "zip_p_enter":
            if c.phase == 0 and c.frame >= s0:
                hand = struct.unpack_from("<I", dumps[(0, "td")].data, 0x83)[0] & 0x3000
                hands += {0x1000: "L", 0x2000: "R"}.get(hand, "-")
        elif hook == "fn_132b040":
            if c.phase == 0 and c.frame >= s0:
                rngs.append(dumps[(0, "rng")].data.hex())
        elif hook == "fn_13371b0":
            if c.phase == 0:
                m = dumps[(0, "mover")].data
                vec = lambda off: np.frombuffer(m, np.float32, 3, off)
                dt = np.frombuffer(m, np.float32, 1, 0x44c)[0]
                inv = np.float32(1) / dt if dt > 0 else np.float32(0)
                velocities[c.frame] = ((vec(0x2d4) - vec(0x3c4)) - vec(0x304)) * inv
        elif hook in ("anim_swing_update", "pr_motion"):
            if c.phase == 1 and c.frame >= s0:
                d = dumps[(1, "proc")]
                if not d.ok:
                    raise RuntimeError(f"{sdir}: unreadable {hook} processor at frame {c.frame}")
                if hook == "anim_swing_update":
                    local = np.r_[np.frombuffer(d.data, np.float32, 3, 0x1ac), 1.0]
                    lines[c.frame] = (local @ m4(d.data[0x160:0x1a0]))[:3]
                elif any(struct.unpack_from("<2I", d.data, 0x518)):
                    lines[c.frame] = np.frombuffer(d.data, np.float32, 3, 0x190).astype(float)
        elif c.phase == 0:
            if struct.unpack_from("<Q", dumps[(0, "mv")].data)[0] - rec.image_base == FOLLOW_MOVER_VT:
                follow.add(c.seq)
        elif c.seq in follow:
            eye[c.frame] = m4(dumps[(1, "cam")].data)
    with open(camf, "w") as f:
        f.write("frame,dist,yaw,pitch\n")
        for fr in sorted(eye.keys() & piv.keys()):
            m = eye[fr]
            f.write(f"{fr},{np.linalg.norm(m[3, :3] - piv[fr]):.4f},{math.degrees(math.atan2(m[2, 2], m[2, 0])):.3f},"
                    f"{math.degrees(math.asin(m[2, 1] / np.linalg.norm(m[2, :3]))):.3f}\n")
    with open(linef, "w") as f:
        f.write("frame,x,y,z\n")
        for fr, point in sorted(lines.items()):
            f.write(f"{fr}," + ",".join(f"{v:.9g}" for v in point) + "\n")
    if jump is None:
        raise RuntimeError(f"{sdir}: no HeroStateJumpLocal_OnEnter after script frame 0")
    takeoff.write_text(f"{jump[0]}\n{jump[1].hex()}\n{jump[2][0]:.6f} {jump[2][1]:.6f}\n")
    handsf.write_text(hands + "\n")
    initanimf.write_text(",".join(rngs) + "\n")
    with attachf.open("w") as f:
        for fr, data, xf in attaches:
            cam = eye[fr - 1]
            f.write(f"{fr - s0} {data.hex()} " +
                    " ".join(f"{v:.9g}" for v in (*xf[3, :3], *velocities[fr], *xf[2, [0, 2]],
                                                   *cam[:, :3].flat)) + "\n")
    pads = {p.frame: p for p in rec.pads}
    with open(dtf, "w") as f:
        f.write("script_frame,dt,input_dt,buttons,lt,rt,lx,ly,rx,ry,pad_source\n")
        for fr in rec.frames:
            if fr.index >= s0:
                p = pads.get(fr.index)
                pad = (f"{f'{p.buttons:#x}' if p.buttons else '-'},{p.lt},{p.rt},{p.lx},{p.ly},{p.rx},{p.ry}"
                       if p else ",,,,,,")
                idt = f"{input_dts[fr.index]:.17g}" if fr.index in input_dts else ""
                f.write(f"{fr.index - s0},{struct.unpack('<d', fr.dt)[0]:.17g},{idt},{pad},{p.source if p else ''}\n")


def msm2_path_dir(cfg: dict) -> float:
    """Angle (radians, atan2 in MSM2 (x, z)) of the hero's first 2 m of horizontal travel from script frame 0 (a
    start_ground config: from window[0], where Trevor enters; the reference's opening before it can leave in another
    direction, peter_ground_stairs' drop off the post), the direction sbs_spot.py turns onto the spot heading."""
    export, s0 = msm2_export(ROOT / cfg["msm2"])
    s0 += cfg["window"][0] if cfg.get("start_ground") else 0
    pos = [(float(r["px"]), float(r["pz"])) for r in csv.DictReader(open(export)) if int(r["frame"]) >= s0]
    u = next((x - pos[0][0], z - pos[0][1]) for x, z in pos if math.dist((x, z), pos[0]) > 2)
    return math.atan2(u[1], u[0])


def msm2_cam_off(cfg: dict, s: int) -> float:
    """MSM2's camera yaw at script frame s, degrees left of the hero path (GTA heading sense: MSM2 (x, z) maps to
    GTA (x, -y), so its atan2 angles turn the other way)."""
    sdir = ROOT / cfg["msm2"]
    s0 = msm2_export(sdir)[1]
    yaw = {int(r["frame"]): float(r["yaw"]) for r in csv.DictReader(open(msm2_rec(sdir)[0]))}
    return (math.degrees(msm2_path_dir(cfg)) - yaw[s0 + s] + 540) % 360 - 180


def msm2_perch_facing(cfg: dict) -> float:
    """MSM2's hero forward on his perch, degrees from the hero path (GTA heading sense, as msm2_cam_off): his forward at
    the takeoff (msm2rec takeoff), which perched in charge mode (BeamIdle processor +0x1a8 bit 3, every Peter opening)
    BeamIdle never turns; the mode-4 perch's jump goes along the stick (no JumpDir)."""
    sdir = ROOT / cfg["msm2"]
    fx, fz = map(float, msm2_rec(sdir)[1].read_text().split()[2:4])
    return (math.degrees(msm2_path_dir(cfg)) - math.degrees(math.atan2(fz, fx)) + 540) % 360 - 180


def msm2_perch_tangent(cfg: dict) -> float:
    """MSM2's hero's perch tangent at script frame 0, degrees from the hero path (GTA heading sense), from the first
    HeroStateBeamIdleLocal CheckTransitions 0x120a530 from script frame 0 (perch.spec pc_bil_check, LedgeRef +0x1c)."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    sdir = ROOT / cfg["msm2"]
    s0 = msm2_export(sdir)[1]
    rec = recording.load(sdir, {"pc_bil_check"})
    if "pc_bil_check" not in {h.name for h in rec.hooks.values()}:
        raise RuntimeError(f"{sdir}: no pc_bil_check hook (perch.spec): the perch tangent is not recorded")
    label = {d.id: (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    c = next(c for c in rec.calls if c.phase == 0 and c.frame >= s0)
    if c.frame != s0:
        raise RuntimeError(f"{sdir}: first BeamIdle check at recording frame {c.frame}, script frame 0 is {s0}")
    t = np.frombuffer({label[x.id]: x.data for x in c.dumps}[(0, "ref")], np.float32, 3, 0x1c)
    return (math.degrees(msm2_path_dir(cfg)) - math.degrees(math.atan2(t[2], t[0])) + 540) % 360 - 180


def msm2_perch_camera_idle(cfg: dict) -> float:
    """Seconds from MSM2's follow camera Follower input time to the start of script frame 0 (Seed::perchCameraIdle):
    the clock 0x14c10e6e0 of frame 0's FollowCameraMover vf 0xe8 0x999ae0 (camera.spec mover_mods 't') less frame 0's
    dt, less the Follower's +0x4f8 before its frame-0 update 0x9aa660 (mod_follower). The openings' camera was
    activated at the level load (its reset 0x999f60 set the block time +0x4fc = +0x4f8), 21-31 s before frame 0."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    sdir = ROOT / cfg["msm2"]
    s0 = msm2_export(sdir)[1]
    rec = recording.load(sdir, {"mod_follower", "mover_mods"})
    missing = {"mod_follower", "mover_mods"} - {h.name for h in rec.hooks.values()}
    if missing:
        raise RuntimeError(f"{sdir}: no {sorted(missing)} hook (camera.spec): the perched camera's Follower input time "
                           "is not recorded")
    label = {d.id: (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    first = {}
    for c in rec.calls:
        if c.frame == s0 and c.phase == 0:
            first.setdefault(rec.hooks[c.hook].name, {label[x.id]: x.data for x in c.dumps})
    t = np.frombuffer(first["mover_mods"][(0, "t")], np.float64, 1)[0]
    dt = np.frombuffer(first["mover_mods"][(0, "dt")], np.float32, 1)[0]
    since = np.frombuffer(first["mod_follower"][(0, "mod")], np.float32, 1, 0x4f8)[0]
    return float(t - float(dt) - float(since))


def perch_camera(cfg: dict) -> tuple[list[float], list[float], float]:
    """The port's camera of a perched start on the spot: tse_game (the published head) plays script row 0 perched
    from where sbs_host puts Trevor; its eye, forward (GTA) and vertical FOV after the row. GTA's camera waits there,
    so the host's camera (the same port on the same perch and facing) continues it at the hand-over."""
    sp = cfg["spot"]
    out = SCRATCH / f"perch_camera_{Path(cfg['msm2']).name}"
    out.mkdir(parents=True, exist_ok=True)
    pad = out / "script.pad"
    write_pad(pad_rows(cfg)[:1], msm2_dts(cfg)[:1], msm2_input_dts(cfg)[:1], pad)
    run_tse_game([str(HEAD_BUILD / "engine/tse_game")], cfg, pad, out, [sp["x"], sp["y"], sp["z"] + 1, start_facing(cfg)],
                 (0.0, sp["heading"]), [])
    r = next(csv.DictReader(open(out / "frames.csv")))
    return [float(r[k]) for k in ("cx", "cy", "cz")], [float(r[k]) for k in ("fx", "fy", "fz")], float(r["fov"])


def msm2_cam(cfg: dict, s: int, col: str) -> float:
    """MSM2's camera column at script frame s: pitch (degrees up) or dist (eye to pitch_pivot, m)."""
    sdir = ROOT / cfg["msm2"]
    s0 = msm2_export(sdir)[1]
    return next(float(r[col]) for r in csv.DictReader(open(msm2_rec(sdir)[0])) if int(r["frame"]) == s0 + s)


def zip_hands(cfg: dict) -> str:
    """MSM2's hand per web zip of the script (msm2rec handsf), for comparing with the host's."""
    return msm2_rec(ROOT / cfg["msm2"])[3].read_text().strip()


def script_answers(src: Path, dst: Path, start: int) -> None:
    """The plugin's answers log (msm2host/answers.h records: kind, GTA frame count, size, data) from GTA frame `start`
    on, with script frames, for tests/host/answer_diff."""
    b, i, out = src.read_bytes(), 0, bytearray()
    while i < len(b):
        kind, frame, n = struct.unpack_from("<III", b, i)
        if frame >= start:
            out += struct.pack("<III", kind, frame - start, n) + b[i + 12:i + 12 + n]
        i += 12 + n
    dst.write_bytes(out)


def initanim_rng(cfg: dict) -> str:
    """MSM2's RNG state at each swing InitAnim of the script (msm2rec initanimf), which the host's InitAnim draws from."""
    return msm2_rec(ROOT / cfg["msm2"])[4].read_text().strip()


def takeoff_seed(cfg: dict) -> tuple[int, str, float, float]:
    """(script frame, request hex, forward x, forward z) of the MSM2 hero's takeoff with its direction and the hero's
    forward turned about the up axis the way sbs_spot.py turns the path: its first 2 m of horizontal travel onto the
    spot heading."""
    sdir = ROOT / cfg["msm2"]
    row, hexdata, fx, fz = msm2_rec(sdir)[1].read_text().split()
    h = math.radians(cfg["spot"]["heading"])
    a = math.atan2(-math.cos(h), -math.sin(h)) - msm2_path_dir(cfg)  # GTA forward (-sin h, cos h) in MSM2 (x, z)
    b = bytearray.fromhex(hexdata)[:FALL_DATA_SIZE]
    for o in FALL_DATA_UNTURNED:
        if any(struct.unpack_from("<3f", b, o)):
            raise RuntimeError(f"{sdir}: takeoff request +{o:#x} is set; its frame is not known")
    x, y, z = struct.unpack_from("<3f", b, FALL_DATA_DIR)
    struct.pack_into("<3f", b, FALL_DATA_DIR, x * math.cos(a) - z * math.sin(a), y, x * math.sin(a) + z * math.cos(a))
    fx, fz = float(fx), float(fz)
    return int(row), b.hex(), round(fx * math.cos(a) - fz * math.sin(a), 6), round(fx * math.sin(a) + fz * math.cos(a), 6)


def seed_transform(cfg: dict) -> tuple[Callable, Callable]:
    """Turn MSM2 directions and world points onto the spot, relative to the recording's row-0 feet."""
    ex, turn = gta_turn(cfg)
    origin = gta_point(ex[0], "p")
    spot = np.array([cfg["spot"][k] for k in ("x", "y", "z")])
    to_gta = lambda v: np.array([v[0], -v[2], v[1]])
    to_msm2 = lambda v: np.array([v[0], v[2], -v[1]])
    return (lambda v: to_msm2(turn(to_gta(v))),
            lambda v: to_msm2(spot + turn(to_gta(v) - origin)))


def attach_fields(cfg: dict) -> list[str]:
    """Select an actual recorded entry; seed_attach_row defaults to the first entry for existing configs."""
    sdir = ROOT / cfg["msm2"]
    row = cfg.get("seed_attach_row")
    if row is not None and (type(row) is not int or row < 0):
        raise RuntimeError(f"{sdir}: seed_attach_row must be a nonnegative integer")
    fields = msm2_rec(sdir, row)[5].read_text().split()
    records = [fields[i:i + 22] for i in range(0, len(fields), 22)]
    selected = records[:1] if row is None else [r for r in records if int(r[0]) == row]
    if len(selected) != 1 or len(selected[0]) != 22:
        raise RuntimeError(f"{sdir}: expected one recorded Swing entry at {row}, found {len(selected)}")
    return selected[0]


def attach_seed(cfg: dict) -> list:
    """swing_enter_swing / --enter-swing args: ROW HEX P V FX FZ C0..C11, in MSM2 axes at the GTA spot.
    The static attach's entity-local points are world points (identity AttachTransform in SwingOnEnter); the host
    keeps no MSM2 entity reference. Position/camera translations move relative to the recording's row-0 feet."""
    sdir = ROOT / cfg["msm2"]
    fields = attach_fields(cfg)
    row, data = int(fields[0]), bytearray.fromhex(fields[1])
    p = np.array(list(map(float, fields[2:5])))
    v = np.array(list(map(float, fields[5:8])))
    f = np.array([float(fields[8]), 0.0, float(fields[9])])
    cam = np.array(list(map(float, fields[10:]))).reshape(4, 3)
    direction, point = seed_transform(cfg)
    if any(data[0x24:0x2c]):
        raise RuntimeError(f"{sdir}: selected Swing attaches to an entity; its local points need the entity transform")
    for off in (0x2c, 0x38):
        struct.pack_into("<3f", data, off, *point(np.array(struct.unpack_from("<3f", data, off))))
    struct.pack_into("<3f", data, 0x6c, *direction(np.array(struct.unpack_from("<3f", data, 0x6c))))
    velocity = direction(v)
    forward = direction(f)
    camera = np.vstack([*(direction(r) for r in cam[:3]), point(cam[3])])
    return [row, data.hex(), *map(float, point(p)), *map(float, velocity), float(forward[0]), float(forward[2]),
            *map(float, camera.flat)]


def msm2_wallrun(cfg: dict) -> Path:
    """The recorded TransitionWallRun arguments and entry state of the first wall run from the config's window start,
    cached beside its export."""
    sdir, row = ROOT / cfg["msm2"], cfg["window"][0]
    export, _ = msm2_export(sdir)
    out = export.with_name(export.name.replace("_game.csv", f"_wallrun{row}.txt"))
    if not out.exists():
        subprocess.run([HEAVY, sys.executable, __file__, "msm2wallrun", str(sdir), str(out), str(row)], check=True)
    return out


def msm2wallrun(sdir: Path, out: Path, row: int) -> None:
    """Read only through the first wr_onenter frame at or after script frame `row`. Match the successful transition,
    its wall hit, and the mover velocity inside OnEnter by thread and call times, rather than a frame's unrelated last
    query."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    s0 = json.loads((sdir / "session.json").read_text())["script_start_frame"]
    stream = recording.stream(sdir, {"mover_frame_b", "TM_TransitionWallRun", "tw_attach", "wr_onenter",
                                      "wrx_movervel"})
    rec = next(stream)
    pairs, eyes, follow, enter = {}, {}, set(), None
    m4 = lambda b: np.frombuffer(b[:64], np.float32).reshape(4, 4).astype(float)

    def dump(c, name):
        ids = {d.id: d.label for d in rec.hooks[c.hook].dumps if d.phase == c.phase}
        d = next(d for d in c.dumps if ids[d.id] == name)
        if not d.ok:
            raise RuntimeError(f"{sdir}: unreadable {rec.hooks[c.hook].name} {name} at frame {c.frame}")
        return d.data

    for c in stream:
        if enter is not None and isinstance(c, recording.Frame) and c.index > enter.frame:
            break
        if not isinstance(c, recording.Call):
            continue
        hook = rec.hooks[c.hook].name
        if hook == "mover_frame_b":
            if c.phase == 0:
                if struct.unpack_from("<Q", dump(c, "mv"))[0] - rec.image_base == FOLLOW_MOVER_VT:
                    follow.add(c.seq)
            elif c.seq in follow:
                eyes[c.frame] = m4(dump(c, "cam"))
                follow.remove(c.seq)
            continue
        # stream's data are mmap views and stay valid while the iterator is alive.
        pairs.setdefault(hook, {}).setdefault(c.seq, {})[c.phase] = c
        if hook == "wr_onenter" and c.phase == 0 and c.frame >= s0 + row and enter is None:
            enter = c
    if enter is None:
        raise RuntimeError(f"{sdir}: no wr_onenter after script frame {row}")
    regs = lambda c: recording.regs(dump(c, "regs"))
    inside = lambda pair, outer: (pair[0].tid == outer[0].tid and pair[0].qpc >= outer[0].qpc and
                                  pair[1].qpc <= outer[1].qpc)
    ent = pairs["wr_onenter"][enter.seq]
    transitions = [p for p in pairs.get("TM_TransitionWallRun", {}).values()
                   if 0 in p and 1 in p and p[0].frame == enter.frame and p[0].qpc <= enter.qpc and
                   regs(p[1])["rax"] & 0xff]
    if not transitions:
        raise RuntimeError(f"{sdir}: wall entry {enter.frame} has no successful TransitionWallRun")
    tm = max(transitions, key=lambda p: p[0].qpc)
    hits = [p for p in pairs.get("tw_attach", {}).values()
            if 0 in p and 1 in p and inside(p, tm) and regs(p[1])["rax"] & 0xff]
    velocities = [p for p in pairs.get("wrx_movervel", {}).values()
                  if 0 in p and 1 in p and inside(p, ent)]
    if len(hits) != 1 or len(velocities) != 1:
        raise RuntimeError(f"{sdir}: wall entry {enter.frame}: {len(hits)} wall hits, {len(velocities)} velocities")
    r = regs(tm[0])
    xf = m4(dump(enter, "xform"))
    if abs(xf[2, 1]) > 0.01:
        raise RuntimeError(f"{sdir}: hero not upright at wall entry (forward {xf[2, :3]})")
    vec = lambda c, name: struct.unpack_from("<3f", dump(c, name))
    data = bytes(dump(tm[0], "tmf"))
    override = bytes(dump(tm[0], "ovr")).hex() if r["r8"] else "-"
    args = [enter.frame - s0, data.hex(), hex(r["rdx"] & 0xffffffff), override,
            hex(r["r9"] & 0xffffffff), struct.unpack_from("<f", dump(tm[0], "stk"), 0x28)[0],
            *vec(hits[0][1], "p"), *vec(hits[0][1], "n"), *xf[3, :3],
            *vec(velocities[0][1], "v"), *xf[2, [0, 2]], *eyes[enter.frame - 1][:, :3].flat]
    out.write_text(" ".join(str(v) if isinstance(v, (str, int)) else f"{v:.9g}" for v in args) + "\n")


def wallrun_seed(cfg: dict) -> list:
    """swing_enter_wallrun / --enter-wallrun args, with the TM's vectors and its wall hit in the host frame."""
    fields = msm2_wallrun(cfg).read_text().split()
    tm = bytearray.fromhex(fields[1])
    direction, point = seed_transform(cfg)
    # TM_TransitionWallRun's tm+0x700 overlay, matching wallrun_replay's WallRunEntryInput.
    for off in (0, 0x40, 0x84, 0xa8, 0x404):
        struct.pack_into("<3f", tm, off, *direction(np.array(struct.unpack_from("<3f", tm, off))))
    struct.pack_into("<3f", tm, 0x10, *point(np.array(struct.unpack_from("<3f", tm, 0x10))))
    override = fields[3]
    if override != "-":
        override = struct.pack("<3f", *direction(np.array(struct.unpack("<3f", bytes.fromhex(override))))).hex()
    v = np.array(list(map(float, fields[6:])))
    forward = direction(np.array([v[12], 0, v[13]]))
    cam = v[14:].reshape(4, 3)
    camera = np.vstack([*(direction(r) for r in cam[:3]), point(cam[3])])
    return [int(fields[0]), tm.hex(), fields[2], override, fields[4], float(fields[5]),
            *map(float, point(v[:3])), *map(float, direction(v[3:6])), *map(float, point(v[6:9])),
            *map(float, direction(v[9:12])), float(forward[0]), float(forward[2]), *map(float, camera.flat)]


def seeded_entry(meta: dict) -> tuple[int, str, np.ndarray] | None:
    """Shown entry row/label/feet in GTA axes, from recorded attach or wall-run metadata."""
    seed = meta.get("attach_seed")
    label, off = "attach", 2
    if seed is None:
        seed, label, off = meta.get("wallrun_seed"), "wall-run", 12
    if seed is None:
        return None
    return int(seed[0]), label, np.array([seed[off], -seed[off + 2], seed[off + 1]])


def predecessor_seed(cfg: dict) -> list[str]:
    """Recorded predecessor class/time and entry variables/tags for the native pose VM."""
    export, _ = msm2_export(ROOT / cfg["msm2"])
    row = entry_row(cfg)
    out = export.with_name(export.name.replace("_game.csv", f"_seedgraph_{row}.txt"))
    if not out.exists() or out.stat().st_mtime < Path(__file__).stat().st_mtime:
        hook = "wr_onenter" if cfg.get("seed_wallrun") else "HeroStateSwingLocal_OnEnter"
        subprocess.run([HEAVY, sys.executable, __file__, "msm2seedgraph", str(ROOT / cfg["msm2"]), str(row), hook,
                        str(out)], check=True)
    return out.read_text().split()


def swing_tracker_seed(cfg: dict) -> dict:
    """Exact trk_update post on entry row - 1. Cache identity proves ownership across native worker threads."""
    if not cfg.get("seed_attach"):
        raise RuntimeError("seed_swing_tracker requires a recorded Swing attach")
    export, _ = msm2_export(ROOT / cfg["msm2"])
    row = entry_row(cfg)
    out = export.with_name(export.name.replace("_game.csv", f"_swingtracker_{row}.json"))
    if not out.exists() or out.stat().st_mtime < Path(__file__).stat().st_mtime:
        subprocess.run([HEAVY, sys.executable, __file__, "msm2swingtracker", str(ROOT / cfg["msm2"]),
                        str(row), str(out)], check=True)
    data = json.loads(out.read_text())
    blob = bytes.fromhex(data["hex"])
    source, entry = data["source"], data["entry"]
    s0 = json.loads((ROOT / cfg["msm2"] / "session.json").read_text())["script_start_frame"]
    if (data["row"] != row or data["hook"] != "trk_update" or source["frame"] != s0 + row - 1 or
            not source["cache"] or source["cache"] != entry["cache"] or
            not source["pre_qpc"] <= source["post_qpc"] < entry["qpc"] or
            len(blob) != 0x780 or hashlib.sha256(blob).hexdigest() != data["sha256"]):
        raise RuntimeError(f"invalid recorded Swing tracker context at row {row}")
    return data


def swing_camera_seed(cfg: dict) -> dict:
    """First native SwingCam update input at the selected entry; runtime restores local history only."""
    if not cfg.get("seed_attach"):
        raise RuntimeError("seed_swing_camera requires a recorded Swing attach")
    export, _ = msm2_export(ROOT / cfg["msm2"])
    row = entry_row(cfg)
    out = export.with_name(export.name.replace("_game.csv", f"_swingcamera_{row}.json"))
    if not out.exists() or out.stat().st_mtime < Path(__file__).stat().st_mtime:
        subprocess.run([HEAVY, sys.executable, __file__, "msm2swingcamera", str(ROOT / cfg["msm2"]),
                        str(row), str(out)], check=True)
    data = json.loads(out.read_text())
    blob = bytes.fromhex(data["hex"])
    frame = json.loads((ROOT / cfg["msm2"] / "session.json").read_text())["script_start_frame"] + row
    if (data["row"] != row or data["frame"] != frame or data["hook"] != "swingcam" or
            data["qpc"] < data["entry_qpc"] or len(blob) != 0x308 or
            hashlib.sha256(blob).hexdigest() != data["sha256"]):
        raise RuntimeError(f"invalid recorded Swing camera history at row {row}")
    return data


def swing_follow_turn_seed(cfg: dict) -> dict:
    """First native follower input at the selected entry; only two angular rates are restored once."""
    if not cfg.get("seed_attach") or not cfg.get("seed_swing_camera"):
        raise RuntimeError("seed_follow_turn requires recorded Swing camera history")
    export, _ = msm2_export(ROOT / cfg["msm2"])
    row = entry_row(cfg)
    out = export.with_name(export.name.replace("_game.csv", f"_followturn_{row}.json"))
    if not out.exists() or out.stat().st_mtime < Path(__file__).stat().st_mtime:
        subprocess.run([HEAVY, sys.executable, __file__, "msm2followturn", str(ROOT / cfg["msm2"]),
                        str(row), str(out)], check=True)
    data = json.loads(out.read_text())
    blob = bytes.fromhex(data["hex"])
    frame = json.loads((ROOT / cfg["msm2"] / "session.json").read_text())["script_start_frame"] + row
    if (data["row"] != row or data["frame"] != frame or data["hook"] != "mod_follower" or
            data["qpc"] < data["entry_qpc"] or len(blob) != 0x510 or data["offset"] != 0x11c or
            hashlib.sha256(blob).hexdigest() != data["sha256"] or
            list(struct.unpack_from("<2f", blob, 0x11c)) != data["rates"] or
            not all(math.isfinite(v) for v in data["rates"])):
        raise RuntimeError(f"invalid recorded follower angular history at row {row}")
    return data


def swing_entry_camera_input(sdir: Path, row: int, name: str, label: str, size: int) -> dict:
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    frame = json.loads((sdir / "session.json").read_text())["script_start_frame"] + row
    stream = recording.stream(sdir, {"HeroStateSwingLocal_OnEnter", name})
    rec = next(stream)
    entries, candidates = [], []
    for c in stream:
        if isinstance(c, recording.Frame) and c.index > frame:
            break
        if not isinstance(c, recording.Call) or c.frame != frame or c.phase != 0:
            continue
        hook = rec.hooks[c.hook]
        if hook.name == "HeroStateSwingLocal_OnEnter":
            entries.append(c.qpc)
            continue
        labels = {d.id: d.label for d in hook.dumps if d.phase == 0}
        d = next((d for d in c.dumps if labels[d.id] == label), None)
        if d is None or not d.ok or len(d.data) != size:
            raise RuntimeError(f"{sdir}: row {row}: missing/unreadable {name} input")
        candidates.append((c, d))
    if len(entries) != 1 or not candidates or len({d.addr for _, d in candidates}) != 1:
        raise RuntimeError(f"{sdir}: row {row}: ambiguous/missing Swing entry or camera")
    c, d = min(candidates, key=lambda v: v[0].qpc)
    if c.qpc < entries[0]:
        raise RuntimeError(f"{sdir}: row {row}: camera update precedes Swing entry")
    blob = bytes(d.data)
    return {"row": row, "frame": frame, "hook": name, "seq": c.seq, "tid": c.tid,
            "address": d.addr, "qpc": c.qpc, "entry_qpc": entries[0], "hex": blob.hex(),
            "sha256": hashlib.sha256(blob).hexdigest()}


def msm2swingcamera(sdir: Path, row: int, out: Path) -> None:
    data = swing_entry_camera_input(sdir, row, "swingcam", "m", 0x308)
    out.write_text(json.dumps(data, indent=2) + "\n")
    print(f"Swing camera row {row}: seq {data['seq']}, 776 bytes, sha256 {data['sha256']}")


def msm2followturn(sdir: Path, row: int, out: Path) -> None:
    data = swing_entry_camera_input(sdir, row, "mod_follower", "mod", 0x510)
    # Native FollowModifierFollower angular spring velocities +11c/+120 (9aa660).
    data.update(offset=0x11c, rates=list(struct.unpack_from("<2f", bytes.fromhex(data["hex"]), 0x11c)))
    if not all(math.isfinite(v) for v in data["rates"]):
        raise RuntimeError(f"{sdir}: row {row}: nonfinite follower angular history")
    out.write_text(json.dumps(data, indent=2) + "\n")
    print(f"Follower row {row}: seq {data['seq']}, rates {data['rates']}, sha256 {data['sha256']}")


def msm2swingtracker(sdir: Path, row: int, out: Path) -> None:
    """OnEnter drv+128 and trk_update trk+48 share the HeroPointerCache. Keep the last paired prior-frame post."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    frame = json.loads((sdir / "session.json").read_text())["script_start_frame"] + row
    stream = recording.stream(sdir, {"HeroStateSwingLocal_OnEnter", "trk_update"})
    rec = next(stream)
    pending, candidates, entries = {}, [], []
    for c in stream:
        if isinstance(c, recording.Frame) and c.index > frame:
            break
        if not isinstance(c, recording.Call) or c.frame not in (frame - 1, frame):
            continue
        hook = rec.hooks[c.hook]
        labels = {d.id: d.label for d in hook.dumps if d.phase == c.phase}
        ds = {labels[d.id]: d for d in c.dumps}
        if hook.name == "HeroStateSwingLocal_OnEnter" and c.phase == 0 and c.frame == frame:
            d = ds.get("drv")
            if d is None or not d.ok or len(d.data) < 0x130:
                raise RuntimeError(f"{sdir}: row {row}: missing/unreadable Swing entry driver")
            entries.append({"cache": struct.unpack_from("<Q", d.data, 0x128)[0], "qpc": c.qpc,
                            "tid": c.tid, "driver": d.addr})
        elif hook.name == "trk_update" and c.frame == frame - 1:
            d = ds.get("trk")
            if d is None or not d.ok or len(d.data) != 0x780:
                raise RuntimeError(f"{sdir}: row {row}: missing/unreadable prior tracker {c.seq}")
            if c.phase == 0:
                pending[c.seq] = {"frame": c.frame, "pre_qpc": c.qpc, "tid": c.tid, "tracker": d.addr,
                                  "cache": struct.unpack_from("<Q", d.data, 0x48)[0], "seq": c.seq}
            elif c.seq in pending:
                pre = pending.pop(c.seq)
                if (c.tid != pre["tid"] or d.addr != pre["tracker"] or c.qpc < pre["pre_qpc"] or
                        struct.unpack_from("<Q", d.data, 0x48)[0] != pre["cache"]):
                    raise RuntimeError(f"{sdir}: row {row}: tracker pair ownership/order changed")
                candidates.append(({**pre, "post_qpc": c.qpc}, bytes(d.data)))
    if len(entries) != 1 or not entries[0]["cache"]:
        raise RuntimeError(f"{sdir}: row {row}: expected one owned Swing entry, got {len(entries)}")
    entry = entries[0]
    matches = [(meta, blob) for meta, blob in candidates if meta["cache"] == entry["cache"]
               and meta["post_qpc"] < entry["qpc"]]
    if not matches or any(pre["cache"] == entry["cache"] for pre in pending.values()):
        raise RuntimeError(f"{sdir}: row {row}: missing/incomplete owned prior-frame tracker post")
    meta, blob = max(matches, key=lambda item: item[0]["post_qpc"])
    data = {"row": row, "hook": "trk_update", "source": meta, "entry": entry, "hex": blob.hex(),
            "sha256": hashlib.sha256(blob).hexdigest()}
    out.write_text(json.dumps(data, indent=2) + "\n")
    print(f"Swing tracker row {row}: prior row {row - 1}, seq {meta['seq']}, 1920 bytes, "
          f"cache {entry['cache']:#x}, post {meta['post_qpc']} < entry {entry['qpc']}, sha256 {data['sha256']}")


def msm2seedgraph(sdir: Path, row: int, enter_hook: str, out: Path) -> None:
    """Find the hero graph through SwingVars, then take its latest real layer-0 request before OnEnter and the
    recorded LayerTime before that layer's next request. Native entry snapshots supply variables/tags;
    older captures use the recorded setter history and actor tag baseline, explicitly reported as legacy.
    MSM2 advances the predecessor after driver OnEnter and before the processor's class request;
    use its last real time query after that advance, with no further advance before the new request."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    info = json.loads((sdir / "session.json").read_text())
    frame = info["script_start_frame"] + row
    names = {enter_hook, "anim_swing_vars", "anim_request", "anim_setvar", "anim_setvari", "anim_varwrite",
             "anim_ltime", "anim_advance", "fd_cfgctx", "fn_28f3b50"}
    stream = recording.stream(sdir, names)
    rec = next(stream)
    calls, entries, owners = [], [], []

    def dumps(c):
        ids = {d.id: d.label for d in rec.hooks[c.hook].dumps if d.phase == c.phase}
        return {ids[d.id]: d for d in c.dumps}

    for c in stream:
        if isinstance(c, recording.Frame) and c.index > frame:
            break
        if not isinstance(c, recording.Call):
            continue
        hook = rec.hooks[c.hook].name
        ds = dumps(c)
        if any(not d.ok for name, d in ds.items() if name in ("regs", "g", "val")):
            raise RuntimeError(f"{sdir}: unreadable graph input in {hook} at frame {c.frame}")
        r = recording.regs(ds["regs"].data) if "regs" in ds else None
        calls.append((c, hook, ds, r))
        if hook == enter_hook and c.phase == 0 and c.frame == frame:
            entries.append(c)
        if hook == "anim_swing_vars" and c.phase == 0:
            owners.append((c.qpc, r["r8"]))
    if len(entries) != 1 or not owners:
        raise RuntimeError(f"{sdir}: row {row}: {len(entries)} entries, {len(owners)} hero graph observations")
    boundary = entries[0].qpc
    graph = min(owners, key=lambda o: abs(o[0] - boundary))[1]
    entry_dumps = next(ds for c, _, ds, _ in calls if c is entries[0])
    native_bindings = any(d.phase == 0 and d.label == "seed_vhdr"
                          for d in rec.hooks[entries[0].hook].dumps)
    if native_bindings:
        for label in ("seed_vhdr", "seed_vtab", "seed_tags"):
            if label not in entry_dumps or not entry_dumps[label].ok:
                raise RuntimeError(f"{sdir}: row {row}: missing/unreadable {label}")
    layers = graph_trace.layers(ROOT / "data/anim/graph", info["hero"])
    pending, requests, queries, baselines, advances = {}, [], [], [], []
    variables, writes = {}, []
    for c, hook, ds, r in calls:
        if hook == "anim_request" and c.phase == 0 and r["rcx"] == graph:
            cls = r["r8"] & 0xffffffff
            if layers.get(cls) == 0:
                requests.append((c.qpc, cls))
        if hook == "anim_ltime":
            if c.phase == 0 and r["rcx"] == graph and r["rdx"] == 0:
                pending[c.seq] = c
            elif c.phase == 1 and c.seq in pending:
                pre = pending.pop(c.seq)
                queries.append((pre.qpc, c.qpc, struct.unpack_from("<f", r["xmm"][0])[0], pre.frame))
        if hook == "anim_advance" and ds["g"].addr == graph + 0x70:
            advances.append(c.qpc)
        if c.phase != 0 or c.qpc >= boundary:
            continue
        if hook == "fd_cfgctx" and "ent" in ds and ds["ent"].ok:
            ent = ds["ent"].data
            if struct.unpack_from("<Q", ent, 0x48)[0] == graph + 0xf8:
                n = struct.unpack_from("<H", ent, 0x5a)[0]
                baselines.append((c.qpc, dict(struct.unpack_from("<II", ent, 0x64 + 8 * i) for i in range(n))))
        if hook == "anim_setvar" and r["rcx"] == graph:
            variables[r["rdx"] & 0xffffffff] = (1, struct.unpack_from("<I", r["xmm"][2])[0])
        elif hook == "anim_varwrite" and r["rcx"] == graph + 0x70:
            typ = r["r9"] & 0xff
            if typ not in (0, 1):
                raise RuntimeError(f"{sdir}: unsupported graph variable type {typ}")
            variables[r["r8"] & 0xffffffff] = (typ, struct.unpack_from("<I", ds["val"].data)[0])
        elif ((hook == "anim_setvari" and r["rcx"] == graph) or
              (hook == "fn_28f3b50" and r["rcx"] == graph + 0x158)):
            writes.append((c.qpc, r["rdx"] & 0xffffffff, r["r8"] & 0xffffffff))
    before = [r for r in requests if r[0] < boundary]
    if not before or (not native_bindings and not baselines):
        raise RuntimeError(f"{sdir}: row {row}: no preceding layer-0 request or actor tag snapshot")
    request, cls = max(before)
    following = min((q for q, _ in requests if q >= boundary), default=math.inf)
    times = [q for q in queries if request <= q[0] < following and q[1] < following and
             q[3] == frame and not any(q[0] < a < following for a in advances)]
    if not times:
        raise RuntimeError(f"{sdir}: row {row}: no recorded predecessor time at the entry boundary")
    query_pre, query_post, time_value, _ = max(times)
    if native_bindings:
        # VarWrite 28d4340: header+20 points at 16-byte {hash,type,value} entries, count+28.
        header, table, tag_dump = (entry_dumps[n] for n in ("seed_vhdr", "seed_vtab", "seed_tags"))
        if (header.addr != graph + 0x70 or tag_dump.addr != graph + 0x158 or
                len(header.data) < 0x2a or len(tag_dump.data) < 0xc):
            raise RuntimeError(f"{sdir}: row {row}: entry snapshot does not belong to hero graph")
        nvars = struct.unpack_from("<H", header.data, 0x28)[0]
        ntags = struct.unpack_from("<H", tag_dump.data, 2)[0]
        if (struct.unpack_from("<Q", header.data, 0x20)[0] != table.addr or
                nvars > len(table.data) // 16 or ntags > (len(tag_dump.data) - 0xc) // 8):
            raise RuntimeError(f"{sdir}: row {row}: truncated native graph bindings")
        variables, tags = {}, {}
        for i in range(nvars):
            key = struct.unpack_from("<I", table.data, 16 * i)[0]
            typ = table.data[16 * i + 4]
            bits = struct.unpack_from("<I", table.data, 16 * i + 8)[0]
            if typ in (0, 1):
                if key in variables:
                    raise RuntimeError(f"{sdir}: row {row}: duplicate variable {key:#x}")
                variables[key] = (typ, bits)
        for i in range(ntags):
            key, val = struct.unpack_from("<II", tag_dump.data, 0xc + 8 * i)
            if key in tags:
                raise RuntimeError(f"{sdir}: row {row}: duplicate tag {key:#x}")
            tags[key] = val
    else:
        stamp, tags = max(baselines, key=lambda b: b[0])
        for qpc, key, val in writes:
            if qpc > stamp:
                if val:
                    tags[key] = val
                else:
                    tags.pop(key, None)
    args = [hex(cls), f"{time_value:.9g}", str(len(variables)), str(len(tags))]
    for key, (typ, bits) in sorted(variables.items()):
        args.extend((hex(key), str(typ), hex(bits)))
    for key, val in sorted(tags.items()):
        args.extend((hex(key), hex(val)))
    out.write_text(" ".join(args) + "\n")
    print(f"graph seed row {row}: class {cls:#x}, time {time_value:.9g}, "
          f"query {query_pre}..{query_post}, entry {boundary}, next request {following}, "
          f"bindings={'native entry snapshot' if native_bindings else 'legacy setter history'} "
          f"({len(variables)} variables/{len(tags)} tags)")


def engine(tse_game: Path, gdir: Path, name: str, s_to: int | None) -> None:
    meta = json.loads((gdir / f"sbs_{name}.json").read_text())
    cfg = meta
    s_to = cfg["window"][1] if s_to is None else s_to
    rows = {int(r["frame"]) - meta["padscript_start"]["frame"]: r for r in csv.DictReader(open(gdir / f"sbs_{name}.csv"))}
    r0, rh = rows[0], rows[meta["handover_row"] - 1]
    out = gdir / f"engine_{name}"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir()
    pad = out / "script.pad"
    write_pad(pad_rows(cfg)[:s_to], msm2_dts(cfg), msm2_input_dts(cfg), pad)
    run_tse_game([HEAVY, str(tse_game.resolve())], cfg, pad, out, [r0[k] for k in ("x", "y", "z", "heading")],
                 (rh["cam_rx"], rh["cam_rz"]), ["--frames-every", "1"])


def run_tse_game(cmd: list[str], cfg: dict, pad: Path, out: Path, start: list, camera: tuple, extra: list[str]) -> None:
    """tse_game (`cmd`) on `pad` from start (x, y, z, heading) with the plugin's volumes, tuning and anim graph, the
    config's clock, weather, start (takeoff seed or perch), and GTA's camera rotation (rx, rz) at the hand-over."""
    if cfg["hero"] not in ("peter", "miles"):
        raise RuntimeError(f"unknown native hero: {cfg['hero']}")
    cond = f"{cfg['clock'][0]:02d}{cfg['clock'][1]:02d}_{cfg['weather']}"
    seed = ["--enter-wallrun", *map(str, wallrun_seed(cfg))] if cfg.get("seed_wallrun") else \
        ["--enter-swing", *map(str, attach_seed(cfg))] if cfg.get("seed_attach") else \
        ["--enter-jump", *map(str, takeoff_seed(cfg))] if cfg.get("seed_takeoff") else \
        ["--enter-perch", "0", repr(msm2_perch_camera_idle(cfg))] if cfg.get("start_perch") else []
    if cfg.get("seed_attach") or cfg.get("seed_wallrun"):
        seed += ["--seed-graph", *predecessor_seed(cfg)]
    tracker_seed = swing_tracker_seed(cfg) if cfg.get("seed_swing_tracker") else None
    if tracker_seed:
        seed += ["--seed-swing-tracker", tracker_seed["hex"]]
    camera_seed = swing_camera_seed(cfg) if cfg.get("seed_swing_camera") else None
    if camera_seed:
        seed += ["--seed-swing-camera", camera_seed["hex"]]
    follow_seed = swing_follow_turn_seed(cfg) if cfg.get("seed_follow_turn") else None
    if follow_seed:
        seed += ["--seed-follow-turn", *map(str, follow_seed["rates"])]
    rngs = initanim_rng(cfg)
    seed += ["--initanim-rng", rngs] if rngs else []
    argv = [*cmd, "data/engine/cache", "data/engine/ipl_active.txt", "data/gta/volumes/gta_swing_volumes_v1.tsvol",
            str(pad), str(out), *map(str, start), "--gta", str(Path.home() / "Games/GTAV"), "--msm2", str(Path.home() / "Games/MSM2"),
            "--tuning", "data/gta/tuning/high_swings.tst", "--anim-graph", "data/anim/graph", "--hero", cfg["hero"], "--cond", cond, *seed,
            "--camera", *map(str, camera), *extra]
    # Record the actual seed and inputs before starting; aborted candidates also need reproducible evidence.
    paths = [Path(p) for p in cmd if (ROOT / p).is_file()]
    paths += [Path(__file__).resolve(), pad,
              ROOT / "data/gta/tuning/high_swings.tst", ROOT / cfg["msm2"] / "session.json",
              ROOT / "data/engine/ipl_active.txt", ROOT / "data/gta/volumes/gta_swing_volumes_v1.tsvol"]
    paths += sorted((ROOT / "data/anim/graph").glob("*"))
    fingerprints = {str(p): hashlib.sha256((ROOT / p).read_bytes()).hexdigest() for p in paths if (ROOT / p).is_file()}
    evidence = {"argv": argv, "cwd": str(ROOT), "config": cfg, "sha256": fingerprints, "started": time.time()}
    if tracker_seed:
        evidence["swing_tracker_seed"] = {k: v for k, v in tracker_seed.items() if k != "hex"}
    if camera_seed:
        evidence["swing_camera_seed"] = {k: v for k, v in camera_seed.items() if k != "hex"}
    if follow_seed:
        evidence["follow_turn_seed"] = {k: v for k, v in follow_seed.items() if k != "hex"}
    out.mkdir(parents=True, exist_ok=True)
    manifest = out / "invocation.json"
    manifest.write_text(json.dumps(evidence, indent=2) + "\n")
    result = subprocess.run(argv, cwd=ROOT, stdout=subprocess.DEVNULL)
    evidence.update(returncode=result.returncode, finished=time.time())
    manifest.write_text(json.dumps(evidence, indent=2) + "\n")
    result.check_returncode()


def engine_side(edir: Path) -> tuple[dict, dict]:
    """script frame -> rendered frame, and script frame -> (state, speed, camera distance, pivot, camera eye) from
    tse_game (pivot as on the host side)."""
    track = {}
    for r in csv.DictReader(open(edir / "frames.csv")):
        pivot = [float(r["x"]), float(r["y"]), float(r["z"]) + PIVOT_Z]
        eye = [float(r[k]) for k in ("cx", "cy", "cz")]
        track[int(r["frame"])] = (r["state"], math.hypot(*(float(r[k]) for k in ("vx", "vy", "vz"))), math.dist(eye, pivot),
                                  pivot, eye)
    return {s: s for s in track}, track


def pngs(d: Path, wanted: list[int]):
    for n in wanted:
        yield n, np.asarray(Image.open(d / f"{n:05d}.png").convert("RGB").resize((W, H)))


def shift_x(a: np.ndarray, b: np.ndarray) -> tuple[float, float]:
    """Horizontal shift of image b against a in pixels (phase correlation, parabolic sub-pixel peak) and the peak
    height (how much of the image moves by it)."""
    cross = np.fft.fft2(b) * np.conj(np.fft.fft2(a))
    r = np.fft.ifft2(cross / (np.abs(cross) + 1e-9)).real
    py, px = np.unravel_index(np.argmax(r), r.shape)
    lo, c, hi = r[py, px - 1], r[py, px], r[py, (px + 1) % r.shape[1]]
    curv = lo - 2 * c + hi  # 0 only for a flat surface (a uniform region), whose peak is 0
    dx = px + (0.5 * (lo - hi) / curv if curv else 0.0)
    return (dx - r.shape[1] if dx > r.shape[1] / 2 else dx), float(c)


def regions(f: np.ndarray) -> list[np.ndarray]:
    """Grey image parts that turn with the camera: the top band, the middle band without Trevor (centre columns),
    the bottom right (the minimap is bottom left)."""
    g = f.astype(np.float32).mean(axis=2)
    return [g[40:280], np.hstack([g[280:520, :440], g[280:520, 840:]]), g[520:700, 840:]]


def camera_shift(a: list[np.ndarray], b: list[np.ndarray]) -> float:
    """Image shift between two frames' regions, from the region with the strongest correlation peak."""
    return max((shift_x(x, y) for x, y in zip(a, b)), key=lambda t: t[1])[0]


def gta_side(sdir: Path, name: str, meta: dict, dts: list[float]) -> tuple[dict, dict, float]:
    rows = {int(r["frame"]): r for r in csv.DictReader(open(sdir / f"sbs_{name}.csv"))}
    f0 = meta["padscript_start"]["frame"]
    (m0, r0), (m1, r1) = meta["clocks_mono_raw_ns"][0], meta["clocks_mono_raw_ns"][-1]
    raw_of = lambda m: r0 + (m - m0) * (r1 - r0) / (m1 - m0)
    vf = [(int(r["video_frame"]), raw_of(int(r["mono_ns"])) / 1000) for r in csv.DictReader(open(sdir / f"sbs_{name}_frames.csv"))]
    vt = np.array([t for _, t in vf])
    # latency: the probe turn's first video frame, the first whose horizontal image shift (camera_shift) is
    # >= 0.5 px in the turn's direction with the next two in that direction and growing; frame differences fail
    # where the background moves (sbs-20261001-180244 high_swings)
    q_turn = int(rows[meta["latency_probe_frame"]]["qpc_us"])
    i0 = int(np.searchsorted(vt, q_turn - 100_000))
    idx = list(range(i0, i0 + 40))
    reg = {i: regions(f) for i, f in decode(sdir / f"sbs_{name}.mkv", idx)}
    sx = [camera_shift(reg[i - 1], reg[i]) for i in idx[1:]]
    turn = math.copysign(1, sum(sx))
    onset = next(idx[1 + k] for k in range(len(sx) - 2) if vt[idx[1 + k]] > q_turn - 20_000
                 and all(turn * sx[k + j] >= 0.5 for j in range(3)) and turn * sx[k + 2] > turn * sx[k])
    latency_us = vt[onset] - q_turn
    if not 0 < latency_us < 150_000:  # measured 76-101 ms (sessions 232441, 235632)
        raise RuntimeError(f"GTA display latency {latency_us / 1000:.1f} ms out of range (shifts {sx})")
    ss = [s for s in range(meta["padscript_done"]["frames"]) if f0 + s in rows]
    q = np.array([int(rows[f0 + s]["qpc_us"]) for s in ss])
    shown = int(np.sum((vt >= q[0] + latency_us) & (vt < q[-1] + latency_us)))
    if shown < CAPTURE_SHOWN_MIN * len(ss):  # capture.py under load
        raise RuntimeError(f"capture dropped frames: {shown} video frames for {len(ss)} rows")
    # the onset is good to a frame; within it, the phase at which consecutive rows land on distinct video frames
    # (at a frame boundary, presentation jitter puts pairs of rows on one frame and skips the next)
    repeats = lambda lat: int(np.sum(np.diff(np.searchsorted(vt, q + lat)) == 0))
    latency_us = min((latency_us + d for d in range(-8000, 8001, 500)), key=repeats)
    vmap, track = {}, {}
    for s in ss:
        r = rows[f0 + s]
        t = int(r["qpc_us"]) + latency_us
        vmap[s] = int(vf[min(int(np.searchsorted(vt, t)), len(vf) - 1)][0])
        prv = rows.get(f0 + s - 1)
        if prv is None:
            continue
        # the log's vx/vy/vz is the host's command, which GTA can brake (swing-host 23:38): speed from the motion,
        # the row's step (the log row is after it; the MSM2 export's v(s) is its row's step too, sbs_diff), over the
        # time the row was stepped with: the pad's MSM2 frame time in traversal, GTA's own while GTA drives
        p, q = ([float(x[k]) for k in ("x", "y", "z")] for x in (prv, r))
        entry = seeded_entry(meta)
        if entry and s == entry[0]:
            p = entry[2] + [0, 0, 1]
        speed = math.dist(p, q) / (dts[s] if r["host"] != "gta" else float(r["dt"]))
        graph = graph_trace.gta(r)
        anim = f"graph {graph_trace.label(graph)}" if graph else f"clip {r['anim_clip']}"
        pivot = [float(r["x"]), float(r["y"]), float(r["z"]) + PIVOT_Z]
        eye = [float(r[k]) for k in ("cam_x", "cam_y", "cam_z")]
        track[s] = (r["host"], speed, math.dist(eye, pivot), anim, pivot, eye, r["anim_playing"] == "1")
    return vmap, track, latency_us / 1000


PROBE_STILL, PROBE_TURN = 30, 30  # latency probe rows: still, then right stick full right (perch pads have no turn)
CAPTURE_SHOWN_MIN = 0.95  # video frames over the window's span per row
def script_checks(gdir: Path, name: str, meta: dict, ss: list[int]) -> dict:
    """feelcheck's checks on the window's host frames, rows keyed by script frame."""
    rows, root = feelcheck.load(gdir / f"sbs_{name}", meta["padscript_start"]["frame"])
    bones = feelcheck.load_bones(gdir / f"sbs_{name}", meta["padscript_start"]["frame"])
    entry = seeded_entry(meta)
    if entry:
        start = entry[0]
        # The setup teleport precedes the shown segment. Keep every subsequent state change and hand-back in
        # the checks; no camera/root step may be hidden inside the traversal segment.
        rows = {s: r for s, r in rows.items() if s >= start}
        root = {s: r for s, r in root.items() if s >= start}
        bones = {s: b for s, b in bones.items() if s >= start}
    # The rows logged after the shown window (run's landing tail) complete a late hand-back's landing window.
    ss = ss + [s for s in sorted(rows) if s > ss[-1]]
    # feel lint (camera lag, foot slide, pose and hand-back snaps, penetration) against MSM2's limits; part of "pass"
    lint = feelcheck.lint(rows, bones, ss)

    def labeled(c: dict) -> dict:
        return c | {"lint": lint, "pass": c["pass"] and lint["pass"]}
    raw = labeled(feelcheck.checks(rows, root, ss))
    sys.path.insert(0, str(ROOT / 'harness'))
    from presentation import native_video_map
    if native_video_map(ROOT / meta['msm2']) is None:
        return raw
    # The measured native Primary view is final; pair it with the proven host command/display stage.
    displayed = labeled(feelcheck.checks(rows, root, ss, camera_source='displayed'))
    displayed['camera_source'] = 'actual SET_CAM / next GET_FINAL; GTA getter on hand-back'
    displayed['raw_follow_checks'] = raw
    return displayed


def font(size: int):
    for p in ("/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf"):
        if Path(p).exists():
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def encode_pair(out: Path, ss: list[int], mv: dict, gv: dict, mframes, gframes, mt: dict, gt: dict,
                ltitle: str, rtitle: str, lshort: str, s_from: int, s_to: int, entry=None,
                dts: list[float] | None = None) -> int:
    """One SBS encoder; recorded script-row durations preserve the original simulation clock at 60 fps."""
    try:
        mcur, gcur = next(mframes), next(gframes)
    except BaseException:
        mframes.close()
        gframes.close()
        raise
    enc = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s",
                            f"{2 * PW}x{PH + STRIP}", "-r", "60", "-i", "-", "-c:v", "libx264", "-crf", "18", "-pix_fmt",
                            "yuv420p", "-threads", "4", str(out)], stdin=subprocess.PIPE)
    big, small = font(26), font(18)
    vmax = max(max(mt[s][1] for s in ss if s in mt), max(gt[s][1] for s in ss)) * 1.05 + 1
    written, elapsed = 0, 0.0
    try:
        for s in ss:
            while mcur[0] < mv[s]:
                mcur = next(mframes)
            while gcur[0] < gv[s]:
                gcur = next(gframes)
            img = Image.new("RGB", (2 * PW, PH + STRIP), (18, 18, 18))
            img.paste(Image.fromarray(mcur[1]).resize((PW, PH)), (0, 0))
            img.paste(Image.fromarray(gcur[1]).resize((PW, PH)), (PW, 0))
            d = ImageDraw.Draw(img, "RGBA")  # translucent label boxes: the hero can be behind them
            mstate, mspeed, mcam = mt.get(s, ("-", 0.0, None))[:3]
            gstate, gspeed, gcam, ganim = gt[s][:4]
            for x, title, st, sp, cd, extra in ((0, ltitle, mstate, mspeed, mcam, ""),
                                                 (PW, rtitle, gstate, gspeed, gcam, ganim)):
                d.rectangle([x + 10, 10, x + 560, 112 if extra else 84], fill=(0, 0, 0, 100))
                d.text((x + 20, 16), title, font=big, fill=(255, 255, 255))
                cam = "-" if cd is None else f"{cd:.1f} m"
                d.text((x + 20, 52), f"{st}   {sp:5.1f} m/s   camera {cam}", font=small, fill=(255, 220, 120))
                if extra:
                    d.text((x + 20, 80), extra, font=small, fill=(180, 200, 255))
            d.text((PW - 130, PH - 34), f"script frame {s}", font=small, fill=(255, 255, 255))
            if entry:
                d.text((20, PH - 34), f"Seeded {entry[1]}, row {entry[0]}", font=small, fill=(255, 220, 120))
            # strip chart: speed of both over the window, cursor at s
            y0, y1 = PH + 10, PH + STRIP - 20
            tx = lambda t: 60 + (t - s_from) / max(1, s_to - s_from) * (2 * PW - 80)
            ty = lambda v: y1 - v / vmax * (y1 - y0)
            d.text((8, y0), f"{vmax:.0f} m/s", font=small, fill=(150, 150, 150))
            for track, color in ((mt, (240, 240, 240)), (gt, (255, 150, 40))):
                pts = [(tx(t), ty(track[t][1])) for t in ss if t in track]
                d.line(pts, fill=color, width=2)
            d.line([(tx(s), y0), (tx(s), y1)], fill=(120, 200, 255), width=1)
            d.text((60, y1 + 2), f"speed: {lshort} white, host orange", font=small, fill=(150, 150, 150))
            elapsed += dts[s] * 60 if dts is not None else 1
            target = round(elapsed)
            payload = img.tobytes()
            for _ in range(max(0, target - written)):
                enc.stdin.write(payload)
                written += 1
    except BaseException:
        enc.kill()
        raise
    finally:
        try:
            enc.stdin.close()
        except BrokenPipeError:
            pass
        enc.wait()
        mframes.close()
        gframes.close()
    if enc.returncode != 0:
        raise RuntimeError(f"ffmpeg failed writing {out}")
    return written


def render(gdir: Path, name: str, s_from: int | None, s_to: int | None, out: Path | None,
           diagnostic: bool = False) -> None:
    meta = json.loads((gdir / f"sbs_{name}.json").read_text())
    cfg = meta  # The capture freezes its actual source, controls, seed and window.
    lsrc = ROOT / cfg["msm2"]
    mv, mt = msm2_side(lsrc)
    ltitle, lshort = f"MSM2 (real game), {cfg['hero'].capitalize()}", "MSM2"
    gv, gt, latency_ms = gta_side(gdir, name, meta, msm2_dts(cfg))
    s_from = cfg["window"][0] if s_from is None else s_from
    entry = seeded_entry(meta)
    if entry:
        s_from = max(s_from, entry[0])
    s_to = cfg["window"][1] if s_to is None else s_to
    ss = list(range(s_from, s_to))
    if not ss:
        raise RuntimeError("no script frames with both videos")
    missing = {"msm2": [s for s in ss if s not in mv], "host": [s for s in ss if s not in gv]}
    if missing["host"] or (missing["msm2"] and not diagnostic):
        raise RuntimeError(f"incomplete paired reference/host frames: {json.dumps(missing)}")
    # A diagnostic render holds the previous reference image over a missing one and labels the row, so host
    # integration problems can be reviewed before a hole-free reference exists. Never a READY candidate.
    held = missing["msm2"]
    shown = sorted(mv)
    for s in held:
        prev = [t for t in shown if t < s]
        mv[s] = mv[prev[-1] if prev else next(t for t in shown if t > s)]
        if s in mt:
            mt[s] = (f"[REF FRAME MISSING] {mt[s][0]}",) + tuple(mt[s][1:])
    if held:
        ltitle += f" [{len(held)} missing frames held]"
    out = out or gdir / f"sbs_{name}{'_diagnostic' if diagnostic else ''}.mp4"
    def events(track: dict) -> list:
        ev = []
        for s in range(s_from, s_to):
            if s in track and (not ev or ev[-1][1] != track[s][0]):
                ev.append([s, track[s][0], round(track[s][1], 1)])
        return ev

    info = {"out": str(out), "msm2": str(Path("data") / lsrc.resolve().relative_to((ROOT / "data").resolve())),
            "frames": len(ss), "script_frames": [ss[0], ss[-1]],
            "gta_latency_ms": round(latency_ms, 1), "events": {"msm2": events(mt), "host": events(gt)},
            "checks": script_checks(gdir, name, meta, ss), "encoded_frames": 0,
            "camera_m": {k: [[t, round(tr[t][2], 2)] for t in ss[::30] if t in tr and tr[t][2] is not None]
                         for k, tr in (("msm2", mt), ("host", gt))}}
    import sbs_diff
    info["sbs_diff"] = sbs_diff.report(gdir, name)
    out.with_name(out.stem + "_render.json").write_text(json.dumps(info, indent=1))
    if not info["checks"]["pass"] and not diagnostic:
        raise RuntimeError(f"checks failed: {json.dumps(info['checks'])}")
    # A failing comparison only renders as a labeled diagnostic, never as a READY candidate.
    info["held_reference_rows"] = held
    info["diagnostic"] = not info["sbs_diff"]["pass"] or bool(held) or not info["checks"]["pass"]
    if info["diagnostic"] and not diagnostic:
        raise RuntimeError(f"MSM2 comparison failed; details in {out.with_name(out.stem + '_render.json')}")
    mframes = decode(lsrc / "video.mp4", sorted(set(mv[s] for s in ss)))
    gframes = decode(gdir / f"sbs_{name}.mkv", sorted(set(gv[s] for s in ss)))
    encoded = encode_pair(out, ss, mv, gv, mframes, gframes, mt, gt, ltitle,
                          "Host build: Trevor in GTA V" + (" [DIAGNOSTIC]" if info["diagnostic"] else "")
                          + ("" if info["checks"]["pass"] else " [FEEL CHECKS FAIL]"),
                          lshort, s_from, s_to, entry, dts=msm2_dts(cfg))
    info.update(encoded_frames=encoded, sheet=str(out.with_name(out.stem + "_sheet.png")))
    feelcheck.contact_sheet(out, encoded, Path(info["sheet"]))
    sbs_diff.sheet_band(Path(info["sheet"]), info["sbs_diff"])
    out.with_name(out.stem + "_render.json").write_text(json.dumps(info, indent=1))
    print(json.dumps(info))
    print("\n".join(sbs_diff.lines(info["sbs_diff"])))


def render_engine(directory: Path, out: Path | None) -> None:
    """Real MSM2 left, actual standalone frames right; no GTA session is required."""
    import sbs_diff
    launch = json.loads((directory / "invocation.json").read_text())
    argv, cfg = launch["argv"], launch["config"]
    if "--frames-every" not in argv or argv[argv.index("--frames-every") + 1] != "1":
        raise RuntimeError("standalone side-by-side requires actual --frames-every 1 output")
    report = sbs_diff.engine_report(directory)
    begin, end = report["rows"]
    ss = list(range(begin, end))
    reference = ROOT / cfg["msm2"]
    mv, mt = msm2_side(reference)
    missing = [s for s in ss if s not in mv or not (directory / "frames" / f"{s:05d}.png").is_file()]
    if missing:
        raise RuntimeError(f"incomplete paired reference/rendered frames: first row {missing[0]} ({len(missing)} absent)")
    if any(s not in mt for s in ss):
        raise RuntimeError("incomplete MSM2 reference track")
    gv, track = engine_side(directory)
    rows = {int(r["frame"]): r for r in csv.DictReader(open(directory / "frames.csv"))}
    if any(r.get("hero") != cfg["hero"] for s, r in rows.items() if s in ss):
        raise RuntimeError("rendered engine hero differs from the reference hero")
    gt = {s: (*track[s][:3], f"{rows[s]['pose_source']}, playback " +
              (rows[s]["native_playback_class"] if rows[s].get("anim_dict") == "msm2_graph" else rows[s]["anim_clip"]))
          for s in ss}
    out = out or directory / "sbs.mp4"
    out.parent.mkdir(parents=True, exist_ok=True)
    attach_label = "attach and tracker history" if cfg.get("seed_swing_tracker") else "attach"
    entry = (begin, attach_label) if cfg.get("seed_attach") else (begin, "wallrun") if cfg.get("seed_wallrun") else None
    diagnostic = "" if report["pass"] else " [DIAGNOSTIC]"
    encoded = encode_pair(out, ss, mv, gv, decode(reference / "video.mp4", sorted({mv[s] for s in ss})),
                          pngs(directory / "frames", ss), mt, gt, f"MSM2 (real game), {cfg['hero'].capitalize()}",
                          f"Standalone, {cfg['hero'].capitalize()}{diagnostic}", "MSM2", begin, end, entry,
                          msm2_dts(cfg))
    sheet = out.with_name(out.stem + "_sheet.png")
    feelcheck.contact_sheet(out, encoded, sheet)
    sbs_diff.sheet_band(sheet, report)
    info = {"out": str(out), "sheet": str(sheet), "msm2": str(reference), "engine": str(directory),
            "script_frames": [begin, end - 1], "source_rows": len(ss), "frames": encoded,
            "duration_s": encoded / 60, "checks": report["checks"], "sbs_diff": report,
            "diagnostic": not report["pass"], "pass": report["pass"]}
    out.with_name(out.stem + "_render.json").write_text(json.dumps(info, indent=2) + "\n")
    print(json.dumps(info))
    print("\n".join(sbs_diff.lines(report)))
    if not info["pass"]:
        raise RuntimeError(f"diagnostic standalone comparison failed; details in {out.with_name(out.stem + '_render.json')}")


def main() -> None:
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run")
    r.add_argument("config")
    e = sub.add_parser("engine")
    e.add_argument("tse_game", type=Path)
    e.add_argument("session")
    e.add_argument("config", help="config name (sbs/<config>.json)")
    e.add_argument("--to", dest="s_to", type=int)
    v = sub.add_parser("render")
    v.add_argument("session")
    v.add_argument("config", help="config name (sbs/<config>.json)")
    v.add_argument("--from", dest="s_from", type=int)
    v.add_argument("--to", dest="s_to", type=int)
    v.add_argument("--out", type=Path)
    v.add_argument("--diagnostic", action="store_true",
                   help="encode even when the MSM2 comparison fails, labeled DIAGNOSTIC (never a READY candidate)")
    n = sub.add_parser("render-engine", help="Real MSM2 left, standalone --frames-every 1 output right")
    n.add_argument("output", type=Path, help="tse_game output with invocation.json and actual frames")
    n.add_argument("--out", type=Path)
    p = sub.add_parser("probe", help="GTA collision on the hero path for sbs_spot.py's spots (a session script)")
    p.add_argument("config")
    p.add_argument("spots", type=Path)
    c = sub.add_parser("msm2rec", help="MSM2 camera distance, takeoff request, frame times, zip hands and InitAnim RNG (msm2_rec "
                                       "runs it via tools/heavy.sh)")
    c.add_argument("session")
    c.add_argument("cam", type=Path)
    c.add_argument("takeoff", type=Path)
    c.add_argument("dt", type=Path)
    c.add_argument("hands", type=Path)
    c.add_argument("initanim", type=Path)
    c.add_argument("attach", type=Path)
    c.add_argument("line", type=Path)
    w = sub.add_parser("msm2wallrun", help="First recorded wall-run transition and entry state from a script frame (msm2_wallrun cache)")
    w.add_argument("session", type=Path)
    w.add_argument("out", type=Path)
    w.add_argument("row", type=int)
    g = sub.add_parser("msm2seedgraph", help="Recorded native graph predecessor for a scripted state entry")
    g.add_argument("session", type=Path)
    g.add_argument("row", type=int)
    g.add_argument("hook")
    g.add_argument("out", type=Path)
    t = sub.add_parser("msm2swingtracker", help="Owned trk_update prior-frame snapshot for a scripted Swing entry")
    t.add_argument("session", type=Path)
    t.add_argument("row", type=int)
    t.add_argument("out", type=Path)
    c = sub.add_parser("msm2swingcamera", help="First native SwingCam input for a scripted Swing entry")
    c.add_argument("session", type=Path)
    c.add_argument("row", type=int)
    c.add_argument("out", type=Path)
    f = sub.add_parser("msm2followturn", help="First native follower angular-rate input for a scripted Swing entry")
    f.add_argument("session", type=Path)
    f.add_argument("row", type=int)
    f.add_argument("out", type=Path)
    a = ap.parse_args()
    if a.cmd == "run":
        run(Path(a.config).resolve())
    elif a.cmd == "probe":
        probe(Path(a.config).resolve(), a.spots.resolve())
    elif a.cmd == "msm2rec":
        msm2rec(Path(a.session).resolve(), a.cam, a.takeoff, a.dt, a.hands, a.initanim, a.attach, a.line)
    elif a.cmd == "msm2wallrun":
        msm2wallrun(a.session.resolve(), a.out, a.row)
    elif a.cmd == "msm2seedgraph":
        msm2seedgraph(a.session.resolve(), a.row, a.hook, a.out)
    elif a.cmd == "msm2swingtracker":
        msm2swingtracker(a.session.resolve(), a.row, a.out)
    elif a.cmd == "msm2swingcamera":
        msm2swingcamera(a.session.resolve(), a.row, a.out)
    elif a.cmd == "msm2followturn":
        msm2followturn(a.session.resolve(), a.row, a.out)
    elif a.cmd == "engine":
        engine(a.tse_game, Path(a.session).resolve(), a.config, a.s_to)
    elif a.cmd == "render-engine":
        render_engine(a.output.resolve(), a.out.resolve() if a.out else None)
    else:
        render(Path(a.session).resolve(), a.config, a.s_from, a.s_to, a.out, a.diagnostic)


if __name__ == "__main__":
    main()

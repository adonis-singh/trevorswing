#!/usr/bin/env python3
"""GTA start spots for a side-by-side config (sbs_host.py, GOAL.md "Feel"): places the MSM2 hero path of the
config's recording on GTA's 1 m collision heightmap (data/gta/collision/heightmap_1m.npz, volumes/).

  sbs_spot.py sbs/<cfg>.json [--top 40] [--refine 16]   (through tools/heavy.sh: it loads the recording's export)

The path (sidebyside.py export: feet position, state, swing attach point) over the config's window is taken relative
to the hero's position at script frame 0, mapped to GTA axes (msm2host/coords.h toGta) and turned so that its first
2 m of horizontal travel point along the GTA heading (sbs_host.py run aims the hero there). It is tried
on every flat roof cell (5x5 within 0.3 m, every 2 m) with 64 headings. Every 3rd frame is a check against the
heightmap around the hero's cell:
  ground states   one of the 3x3 cells within 1 m of the feet
  air states      every cell within 2 m (5x5) at most 1 m above the feet and the hero's cell in the heightmap: a
                  wall that close starts the host's wall run (sbs-20261002-021649 rt140, 2 m off at the RT)
  wall states     one of the 3x3 cells at least 1 m above the feet
  attach points   a cell within 3 m (7x7) reaching the attach height less 2 m (first frame of each swing)
  perch           with a ZipToPointLaunch in the window, a point of a GTA LedgePath of the kind of the target MSM2
                  launches to (gt_gather post 'tgt' on the frame before), at least PATH_END_M from the path's ends,
                  within 1-2 m of that target (2 m height bins); a miss counts three
The --top best spots by the script frame of their 3rd failed check (later is better), then fewer failed checks, then
more checks passed with tight tolerances (ground: the hero's own cell within 0.5 m; air: nothing within 3 m above the
feet; walls at least 3 m above the feet; attach height less 1 m within 1.5 m), are then played by tse_game (the port on
GTA's collision, as the host plays them: within 3.6 m of the GTA run over rt140's 420 frames, gta-host 06:22) and
compared with the MSM2 path. The --refine spots with the fewest rejects, then the smallest mean height error, are
played again turned by up to 15 deg (2.5 deg steps). Every played spot goes to data/scratch/sidebyside/spots/<cfg>.jsonl;
the spots no check rejects (engine_paths: tse_game's swing attaches within ATTACH_LAG rows of Peter's and its class
at each, its wall where Peter's is and its distance from it, its perch target and launch bearing, its camera within
CAM_DIST_M of MSM2's distance on the first host row (sbs_diff's first compared row), as
many point launches as Peter's over the played rows (a second launch from the perch: launch-port 21:45,
486.5,-919.5), with zips in the played rows Peter's hand per zip (td +0x83, which also counts the zips) and his
landing height after them within ZIP_LAND_M (lead 22:01); "abort" where tse_game stops on code not ported yet) are
printed by mean height error: the city picks the swing anchors and how far the
swing pulls in, and those set its height, energy and release (rt140: 1034 J/kg at the release, sbs-20261002-053840;
Peter 362; at 274.5,-49.5 turning 225 -> 222.5 deg moves the release from 298 to 314, Peter 312). A last line counts
the rejects. JSON lines: "spot"
for the config (x, y, roof z, heading), turned_deg, matched_to, misses, tight, checks (the heightmap's, at the
unturned heading), path_err_m, path_err_max_m, height_err_m, anchor_err_m (one frame after the first attach), states
(tse_game's state changes), launch (tse_game's first point_launch frame, with a perch check), perch (tse_game's
perched feet: ledge_m from the nearest LedgePath, its kind, end_m along it from an end), launch_bearing_deg
([tse_game, MSM2]: launch_bearing on the launch frame; a difference is the hero's turn onto the target at the plant), launches
([tse_game, MSM2] point launches over the played rows), zip_hands ([tse_game, MSM2] hand letters per zip), land_z
([tse_game, MSM2] feet height from frame 0 on the first landed row after the last zip),
wall_gap_m (tse_game's actor from the wall, median over its wall_run rows), cam_dist_m ([tse_game, MSM2] camera
to pivot on the first host row), rejects.
sbs_host.py probe still checks GTA's own collision on the chosen spots.

A start_perch config is tried on every LS point perch (data/gta/ledgepaths/gta_ledgepaths.tslp, perch type 4, first
point, on a heightmap cell within 1 m of it) instead of the roof cells, at the two headings that put the perch
tangent where MSM2's was from his path (sbs_host.msm2_perch_tangent, either way along it; no heading refinement), without the ground checks before MSM2's takeoff (the hero is on the perch), and
tse_game starts it perched (--enter-perch 0 with sbs_host.msm2_perch_camera_idle) with the camera at MSM2's row-0 pose.
"""
import argparse
import csv
import json
import math
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from numpy.lib.stride_tricks import sliding_window_view

import sbs_host
import graph_trace  # noqa: E402  (anim/, on the path sbs_host sets)

ROOT = sbs_host.ROOT
GROUND = {"", "Idle", "Run", "SprintMount", "JumpLand", "JumpLandIdle", "BeamEnter", "BeamIdle", "BeamMove", "BeamIdleChargeJump",
          "AimModeIdle", "SlingshotPlant", "IdleChargeJump", "AlertedIdle", "Roll", "LedgeCrest", "MeleeSynced", "JumpDodgeLand"}
WALL = {"WallCrawlEnter", "WallCrawlIdle", "WallCrawlMove", "WallCrawlToJump", "WallCrawlToWallRun", "WallGrasp",
        "WallRunAnimToWallRun", "WallRunCornerHook", "WallRunMove", "WallRunToWallCrawl", "WallRunTopCrest",
        "ScaledAnimToLedge", "WallRunToLedge", "WallRunAnimEntry", "WallRunTopMount", "WallRunCornerSling", "WallCrawlCorner",
        "DodgeToWall"}
AIR = {"Jump", "Fall", "AirDive", "JumpDismount", "JumpOverLedge", "ParkourPivotToDismountJump", "Swing", "SwingJump",
       "WallRunJump", "WallRunLeap", "WebZip", "ZipToPointLaunch", "ScaledAnimToLedgeJump", "AirTrick2", "WingsuitGlide",
       "TraversalDodge", "AirDodge", "JumpDodge", "WallCrawlToFall", "AutoLaunchSling", "MeleeAir", "MeleeTweakSync"}
KINDS = ("ground", "air", "wall", "attach", "perch")
HOST_WALL = {"wall_run", "wall_crawl", "scaled_ledge", "dodge_to_wall"}
HOST_PERCH = {"perch_enter", "beam_idle"}
WALL_LAG = 2  # rows tse_game may reach or leave a wall before or after Peter (swing-port 20:03: wallrun_up 117 vs 122)
PERCH_RUN = 30  # rows tse_game plays past the window for a point launch to perch
PATH_END_M = 0.5  # the perch target's least distance along its LedgePath from an end (abilities 18:20)
PERCH_LEDGE_M = 0.5  # tse_game's perched feet from that LedgePath (sbs-20261002-175741 launch: 0.03 m)
LAUNCH_BEARING_DEG = 2.0  # the plant's turn onto the target beyond Peter's (sbs-20261002-175741: 9.3 deg, root step 48.7)
ATTACH_LAG = 2  # rows between tse_game's swing attach and Peter's (sbs_diff's state tolerance; sbs-20261003-002051
# wallrun_side: GTA's buildings give the hunter a point at 135 and Trevor attaches at 146, Peter at 153)
CAM_DIST_M = 0.5  # tse_game's camera from the pivot vs MSM2's on the first host row (sbs_diff's cam_dist tolerance;
# sbs-20261002-232717 charge_jump perch: GTA's collision held the camera at 3.5 m, Peter's 4.43)
WALL_GAP_M = 1.0  # median actor-to-wall over the wall_run rows (wallrun_up 274.5,-49.5: 0.79, holding 0.5; swing-port
# 18:43 wallrun_side off GTA's rotated boxes: 1.1-2.1)
ZIP_LAND_M = 0.5  # tse_game's landing after the zips, height from Peter's (lead 22:01: jump_zips' street 1.6 m higher)
LAND = {"HeroStateJumpLand", "HeroStateJumpLandIdle", "HeroStateRollLand"}
ZIP_ENTER = 5  # msm2host/answers.h Kind::ZipEnter
NO_DATA = -1e9
BUILD = sbs_host.HEAD_BUILD.resolve()  # One published build for every spot, even when main advances mid-search.
TSE_GAME = BUILD / "engine/tse_game"
TSE_RAY = BUILD / "engine/tse_ray"
TURNS_DEG = [2.5 * i for i in range(-6, 7) if i]


def to_gta(m: np.ndarray) -> np.ndarray:
    return np.array([m[0], -m[2], m[1]])


def ledge_paths() -> list[tuple[int, np.ndarray]]:
    """(perch type, (n, 3) GTA points) of every LS LedgePath; layout as data/scratch/abilities/pointperch.py reads
    gta_ledgepaths.tslp (header, 3x4 GTA -> MSM2 transform at 36, path and point offsets at 96, paths 56 bytes,
    points 24)."""
    d = (ROOT / "data/gta/ledgepaths/gta_ledgepaths.tslp").read_bytes()
    paths_n, points_n = struct.unpack_from("<8sIIII", d, 0)[3:5]
    r = np.array(struct.unpack_from("<12f", d, 36)).reshape(3, 4)
    po, pto = struct.unpack_from("<II", d, 96)
    pts = np.frombuffer(d, np.float32, points_n * 6, pto).reshape(-1, 6)[:, :3].astype(float)
    g = np.linalg.solve(r[:, :3], (pts - r[:, 3]).T).T
    out = []
    for i in range(paths_n):
        _, _, fp, pc, _, _, pt = struct.unpack_from("<QQIIHBB", d, po + 56 * i)
        out.append((pt, g[fp:fp + pc]))
    return out


def point_perches() -> tuple[np.ndarray, np.ndarray]:
    """(n, 3) GTA positions of the first point of every LS point perch (perch type 4, at least 2 points) and the GTA
    heading of its first-to-last tangent."""
    pp = [p for t, p in ledge_paths() if t == 4 and len(p) >= 2]
    tangent = [math.degrees(math.atan2(p[0][0] - p[-1][0], p[-1][1] - p[0][1])) % 360 for p in pp]
    return np.array([p[0] for p in pp]), np.array(tangent)


def ledge_key(iy: np.ndarray, ix: np.ndarray, z: np.ndarray, width: int) -> np.ndarray:
    """Key of a padded heightmap cell and 2 m height bin."""
    return (iy.astype(np.int64) * width + ix) * 1024 + np.floor(z / 2).astype(np.int64) + 512


def ledge_keys(x0: float, y0: float, reach: int, shape: tuple[int, int], kind: int) -> np.ndarray:
    """Sorted ledge_keys of the cells and height bins next to (3x3x3) the points, at most 1 m apart, of the LedgePaths
    of `kind` from PATH_END_M after one end to PATH_END_M before the other (97 of GTA's 127 km are kind 3)."""
    s = []
    for k, p in ledge_paths():
        if k != kind or len(p) < 2:
            continue
        along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
        if along[-1] < 2 * PATH_END_M:
            continue
        t = np.linspace(PATH_END_M, along[-1] - PATH_END_M, int(along[-1]) + 2)
        s.append(np.column_stack([np.interp(t, along, p[:, i]) for i in range(3)]))
    s = np.concatenate(s)
    ix, iy = np.round(s[:, 0] - x0).astype(int) + reach, np.round(s[:, 1] - y0).astype(int) + reach
    inside = (ix >= 1) & (iy >= 1) & (ix < shape[1] - 1) & (iy < shape[0] - 1)
    ix, iy, z = ix[inside], iy[inside], s[inside, 2]
    return np.unique(np.concatenate([ledge_key(iy + i, ix + j, z + 2 * k, shape[1])
                                     for i in (-1, 0, 1) for j in (-1, 0, 1) for k in (-1, 0, 1)]))


def wall_gap(points: list[np.ndarray]) -> float:
    """Median distance of `points` (GTA) from the plane of the nearest collision hit of 72 horizontal 3 m rays from
    each (swing-port's data/scratch/swing-port/wall_gap.py on the actor), inf for a point with no wall within 3 m."""
    dirs = [(3 * math.cos(math.radians(5 * k)), 3 * math.sin(math.radians(5 * k))) for k in range(72)]
    rays = "".join(f"{p[0]} {p[1]} {p[2]} {p[0] + dx} {p[1] + dy} {p[2]} -1 0\n" for p in points for dx, dy in dirs)
    out = subprocess.run([str(TSE_RAY), "data/engine/cache", "data/engine/ipl_active.txt"], input=rays, cwd=ROOT,
                         capture_output=True, text=True, check=True).stdout.splitlines()
    gaps = []
    for j, p in enumerate(points):
        hits = [dict(x.split("=", 1) for x in s.split()[1:]) for s in out[72 * j:72 * j + 72] if s.startswith("hit=1")]
        if not hits:
            gaps.append(math.inf)
            continue
        h = min(hits, key=lambda d: float(d["t"]))
        q, n = (np.array([float(v) for v in h[k].split(",")]) for k in ("pos", "normal"))
        gaps.append(float(np.dot(p - q, n)))
    return float(np.median(gaps))


def launch_target(sdir: Path, s: int) -> tuple[np.ndarray, int]:
    """MSM2 world point and LedgePath kind of the target HeroPerchTargeting holds after its gather 0x10bfbd0 on script
    frame s (gt_gather post 'tgt', PerchRecord +0xc4 and +0xb8, launch.spec)."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    s0 = json.loads((sdir / "session.json").read_text())["script_start_frame"]
    rec = recording.load(sdir, {"gt_gather"})
    label = {d.id: (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    t = next(d.data for c in rec.calls if c.frame - s0 == s for d in c.dumps if label[d.id] == (1, "tgt"))
    if not t[0x123]:
        raise RuntimeError(f"{sdir}: no perch target selected on script frame {s}")
    return np.frombuffer(t, np.float32, 3, 0xc4).astype(float), t[0xb8]


def path_checks(cfg: dict) -> list[tuple[int, str, np.ndarray]]:
    """(script frame, kind, GTA offset from the frame 0 feet) for every check of the config's window."""
    export, s0 = sbs_host.msm2_export(ROOT / cfg["msm2"])
    rows = {int(r["frame"]) - s0: r for r in csv.DictReader(open(export))}
    vec = lambda r, ks: np.array([float(r[k]) for k in ks])
    p0 = vec(rows[0], ("px", "py", "pz"))
    out, attach = [], set()
    for s in range(cfg["window"][0], cfg["window"][1], 3):
        r = rows[s]
        st = r["state"].removeprefix("HeroState")
        kind = "ground" if st in GROUND else "wall" if st in WALL else "air" if st in AIR else None
        if kind is None:
            raise KeyError(f"script frame {s}: state {r['state']} has no check kind")
        out.append((s, kind, to_gta(vec(r, ("px", "py", "pz")) - p0)))
        if st == "Swing":
            a = vec(r, ("ax", "ay", "az"))
            if tuple(np.round(a, 1)) not in attach:
                attach.add(tuple(np.round(a, 1)))
                out.append((s, "attach", to_gta(a - p0)))
    launch = launch_frame(cfg)
    if launch is not None:
        out.append((launch, "perch", to_gta(launch_target(ROOT / cfg["msm2"], launch - 1)[0] - p0)))
        out.sort(key=lambda c: c[0])
    return out


def launch_bearing(track: dict[int, tuple[np.ndarray, np.ndarray]], s: int) -> float:
    """Signed angle (deg, GTA axes) on launch frame s from the horizontal velocity to the horizontal direction to the
    arrival point (the first later frame under 0.5 m/s, else the track's last). The launch faces that direction while
    the intro carries the velocity, and the plant turns the hero onto the target in one frame (sbs-20261002-175741:
    host 9.4 deg, a 48.7 deg root step at 217; Peter 0.2 deg, no turn)."""
    p, v = track[s]
    arrive = next((q for f, (q, u) in sorted(track.items()) if f > s and np.linalg.norm(u) < 0.5), track[max(track)][0])
    d = arrive - p
    return math.degrees(math.atan2(v[0] * d[1] - v[1] * d[0], v[0] * d[0] + v[1] * d[1]))


def msm2_launch_bearing(cfg: dict, launch: int) -> float:
    export, s0 = sbs_host.msm2_export(ROOT / cfg["msm2"])
    vec = lambda r, ks: to_gta(np.array([float(r[k]) for k in ks]))  # noqa: E731
    track = {int(r["frame"]) - s0: (vec(r, ("px", "py", "pz")), vec(r, ("vx", "vy", "vz")))
             for r in csv.DictReader(open(export)) if launch <= int(r["frame"]) - s0 < cfg["window"][1]}
    return launch_bearing(track, launch)


def launch_frame(cfg: dict) -> int | None:
    """The config window's first script frame in ZipToPointLaunch."""
    export, s0 = sbs_host.msm2_export(ROOT / cfg["msm2"])
    return next((int(r["frame"]) - s0 for r in csv.DictReader(open(export))
                 if cfg["window"][0] <= int(r["frame"]) - s0 < cfg["window"][1]
                 and r["state"] == "HeroStateZipToPointLaunch"), None)


def turned(checks: list, heading_deg: float, path_dir: float) -> np.ndarray:
    """(n, 3) cell offsets (dx, dy) and height offsets of the checks with the path's start direction on the heading."""
    g = np.array([c[2] for c in checks])
    # Use the recording's first 2 m of travel, just as gta_turn/attach_seed do. A window starting mid-swing has
    # already curved away from that direction; using its first check would rotate the search and replay differently.
    u = np.array([math.cos(path_dir), -math.sin(path_dir)])
    along, side = g[:, :2] @ u, g[:, :2] @ np.array([u[1], -u[0]])
    h = math.radians(heading_deg)
    f, r = np.array([-math.sin(h), math.cos(h)]), np.array([math.cos(h), math.sin(h)])
    xy = np.outer(along, f) + np.outer(side, r)
    return np.column_stack([np.round(xy).astype(int), g[:, 2]])


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("config")
    ap.add_argument("--top", type=int, default=40)
    ap.add_argument("--refine", type=int, default=16)
    a = ap.parse_args()
    print(f"build {BUILD.parent.name}", flush=True)
    cfg = json.loads(Path(a.config).read_text())
    checks = path_checks(cfg)
    path_dir = sbs_host.msm2_path_dir(ROOT / cfg["msm2"])
    if cfg.get("start_perch"):
        takeoff = sbs_host.entry_row(cfg)
        checks = [c for c in checks if c[0] >= takeoff or c[1] != "ground"]
    kind = np.array([KINDS.index(c[1]) for c in checks])
    frame = np.array([c[0] for c in checks])
    hm = np.load(ROOT / "data/gta/collision/heightmap_1m.npz")
    x0, y0 = float(hm["x"][0]), float(hm["y"][0])
    z = hm["z"].astype(np.float64)
    z = np.where(np.isfinite(z), z, NO_DATA)
    reach = int(max(np.linalg.norm(c[2][:2]) for c in checks)) + 5
    zp = np.pad(z, reach, constant_values=NO_DATA)
    win = lambda n: sliding_window_view(np.pad(zp, n // 2, mode="edge"), (n, n))
    zmax3, zmax5, zmax7 = win(3).max(axis=(2, 3)), win(5).max(axis=(2, 3)), win(7).max(axis=(2, 3))
    near = [(i, j) for i in (-1, 0, 1) for j in (-1, 0, 1)]
    w5 = win(5)
    ledges = ledge_keys(x0, y0, reach, zp.shape, launch_target(ROOT / cfg["msm2"], launch_frame(cfg) - 1)[1]) \
        if 4 in kind else None
    if cfg.get("start_perch"):
        pp, tangent = point_perches()
        cx, cy = np.round(pp[:, 0] - x0).astype(int) + reach, np.round(pp[:, 1] - y0).astype(int) + reach
        inside = (cx >= reach) & (cy >= reach) & (cx < zp.shape[1] - reach) & (cy < zp.shape[0] - reach)
        cx, cy, pp, tangent = cx[inside], cy[inside], pp[inside], tangent[inside]
        stand = np.abs(zp[cy, cx] - pp[:, 2]) <= 1  # GTA keeps Trevor there until the script starts
        cx, cy, start, tangent = cx[stand], cy[stand], pp[stand], tangent[stand]
        zc = start[:, 2]
        groups: dict[float, list[int]] = {}
        tangent_off = sbs_host.msm2_perch_tangent(cfg)
        for i, t in enumerate(tangent):
            for side in (0, 180):
                groups.setdefault(round((t + side - tangent_off) % 360, 1), []).append(i)
        groups = {h: np.array(ix) for h, ix in groups.items()}
        where = "point perches x 2 tangent sides"
    else:
        flat = (w5.max(axis=(2, 3)) - w5.min(axis=(2, 3)) < 0.3) & (zp > NO_DATA / 2)
        cy, cx = np.nonzero(flat[reach:-reach:2, reach:-reach:2])
        cy, cx = cy * 2 + reach, cx * 2 + reach
        zc = zp[cy, cx]
        start = np.column_stack([x0 + cx - reach, y0 + cy - reach, zc])
        groups = {k * 360 / 64: np.arange(len(cy)) for k in range(64)}
        where = "roof cells x 64 headings"
    print(f"{len(checks)} checks over script frames {cfg['window']}, {len(cy)} {where}", flush=True)
    best = []
    for heading, alive in groups.items():
        off = turned(checks, heading, path_dir)
        idx = alive
        misses = np.zeros(len(cy), int)
        tight = np.zeros(len(cy), int)
        fail3 = np.full(len(cy), cfg["window"][1])
        for (dx, dy, dz), kd, fr in zip(off, kind, frame):
            iy, ix, feet = cy[alive] + int(dy), cx[alive] + int(dx), zc[alive] + dz
            if kd == 0:
                ok = np.any([np.abs(zp[iy + i, ix + j] - feet) <= 1 for i, j in near], axis=0)
                tok = np.abs(zp[iy, ix] - feet) <= 0.5
            elif kd == 1:
                known = zp[iy, ix] > NO_DATA
                ok, tok = known & (zmax5[iy, ix] <= feet + 1), known & (zmax7[iy, ix] <= feet)
            elif kd == 2:
                ok, tok = zmax3[iy, ix] >= feet + 1, zmax3[iy, ix] >= feet + 3
            elif kd == 3:
                ok, tok = zmax7[iy, ix] >= feet - 2, zmax3[iy, ix] >= feet - 1
            else:
                ok = tok = np.isin(ledge_key(iy, ix, feet, zp.shape[1]), ledges)
            misses[alive[~ok]] += 3 if kd == 4 else 1
            tight[alive[tok]] += 1
            out = alive[misses[alive] >= 3]
            fail3[out] = fr
            alive = alive[misses[alive] < 3]
        order = idx[np.lexsort((-tight[idx], misses[idx], -fail3[idx]))][:200]
        best += [(int(fail3[i]), int(misses[i]), int(tight[i]), int(i), heading) for i in order]
    best.sort(key=lambda b: (-b[0], b[1], -b[2]))
    seen, spots = [], []
    for f3, m, t, i, heading in best:
        x, y, z = (round(float(v), 2) for v in start[i])
        if any(math.hypot(x - t[0], y - t[1]) < 40 for t in seen):
            continue
        seen.append((x, y))
        spots.append({"spot": {"x": x, "y": y, "z": z, "heading": round(heading, 1)},
                      "turned_deg": 0, "matched_to": f3, "misses": m, "tight": t, "checks": len(checks)})
        if len(seen) >= a.top:
            break
    launch = launch_frame(cfg)
    ranked = sorted(engine_paths(cfg, spots, launch, Path(a.config).stem), key=lambda r: r["height_err_m"])
    variants = [] if cfg.get("start_perch") else [  # a perched start's heading is set by the perch tangent
        {**r, "spot": {**r["spot"], "heading": round((r["spot"]["heading"] + d) % 360, 1)}, "turned_deg": d}
        for r in sorted(ranked, key=lambda r: (len(r["rejects"]), r["height_err_m"]))[:a.refine] for d in TURNS_DEG]
    found = sorted(ranked + engine_paths(cfg, variants, launch, Path(a.config).stem), key=lambda r: r["height_err_m"])
    every = sbs_host.SCRATCH / "spots" / f"{Path(a.config).stem}.jsonl"
    every.write_text("".join(json.dumps(r) + "\n" for r in found))
    for r in found:
        if not r["rejects"]:
            print(json.dumps(r), flush=True)
    print("rejected", {k: sum(k in r["rejects"] for r in found)
                       for k in ("abort", "class", "attach", "camera", "wall", "wall_gap", "perch", "bearing", "relaunch", "zip",
                                 "land")},
          f"of {len(found)}", flush=True)


def path_spot(paths: list[tuple[int, np.ndarray]], p: np.ndarray) -> tuple[float, int, float]:
    """The LedgePath segment nearest to GTA point p: distance to it, the path's kind, and the distance along the path
    from the nearest point on it to the closer end."""
    best = (math.inf, 0, 0.0)
    for kind, pts in paths:
        if len(pts) < 2 or np.min(np.linalg.norm(pts - p, axis=1)) > best[0] + 50:
            continue
        a, b = pts[:-1], pts[1:]
        seg = np.linalg.norm(b - a, axis=1)
        u = np.clip(np.einsum("ij,ij->i", p - a, b - a) / np.maximum(seg, 1e-9) ** 2, 0, 1)
        d = np.linalg.norm(a + (b - a) * u[:, None] - p, axis=1)
        i = int(d.argmin())
        if d[i] < best[0]:
            along = float(seg[:i].sum() + u[i] * seg[i])
            best = (float(d[i]), kind, min(along, float(seg.sum()) - along))
    return best


def host_zip_hands(answers: Path) -> str:
    """tse_game's hand per web zip from its answers log (ZipEnter td +0x83: 0x1000 L, 0x2000 R, else -), as
    sbs_host.zip_hands reads Peter's."""
    b, i, hands = answers.read_bytes(), 0, ""
    while i < len(b):
        kind, _, n = struct.unpack_from("<III", b, i)
        if kind == ZIP_ENTER:
            hands += {0x1000: "L", 0x2000: "R"}.get(struct.unpack_from("<I", b, i + 12 + 0x83)[0] & 0x3000, "-")
        i += 12 + n
    return hands


def engine_paths(cfg: dict, spots: list[dict], launch: int | None, name: str) -> list[dict]:
    """Each heightmap spot with tse_game's path from it, started as sbs_host.py run starts Trevor (feet on the spot,
    camera at the spot heading plus MSM2's camera offset, the takeoff seed): mean and max distance from the MSM2 path
    (every 3rd window frame, relative to frame 0) and of its height alone, and one frame after MSM2's first attach (the
    animation processor's post-update endpoint) the distance between the two swing web endpoints relative to
    the completed hero position (None if tse_game is not swinging then); tse_game's state changes ([frame, state]); with a
    point launch in the window, tse_game's first point_launch frame (None if it does not launch). "rejects" names the
    checks a spot fails (lead 18:21): "class" unless tse_game's graph class two rows after each of its attaches is
    Peter's two rows after his, "attach" unless it attaches as often as Peter, each within ATTACH_LAG rows of his,
    "camera" unless its camera is within CAM_DIST_M of MSM2's distance on the first host row, "wall" unless tse_game is on a wall within WALL_LAG rows of every row Peter is and
    gets onto one within WALL_LAG rows of each row Peter does,
    "wall_gap" unless its actor's median distance from the wall (wall_gap) over its wall_run rows is within WALL_GAP_M, "perch" unless tse_game's feet perch (within PERCH_RUN rows past the window) within PERCH_LEDGE_M of a LedgePath of the kind
    Peter's target has, at least PATH_END_M from its ends, "bearing" unless tse_game launches with launch_bearing within
    LAUNCH_BEARING_DEG of Peter's, "zip" unless its zips attach with Peter's hands (its answers log), "land" unless it
    lands (hands back to GTA) after its last zip within ZIP_LAND_M of the height Peter lands at (first JumpLand,
    JumpLandIdle or RollLand row after his last zip)."""
    out = sbs_host.SCRATCH / "spots" / name
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    run = out / "run"
    run.mkdir()
    rows = sbs_host.pad_rows(cfg)
    pad = out / "script.pad"
    rows = rows[:cfg["window"][1] + (PERCH_RUN if launch is not None else 0)]
    sbs_host.write_pad(rows, sbs_host.msm2_dts(cfg), sbs_host.msm2_input_dts(cfg), pad)
    ex, _ = sbs_host.gta_turn(cfg)
    s0 = sbs_host.msm2_export(ROOT / cfg["msm2"])[1]
    mgraph = {f - s0: cls for f, (cls, _) in graph_trace.msm2_graph(ROOT / cfg["msm2"]).items()}
    win = range(*cfg["window"])
    m_attach = [s for s in win if ex[s]["state"] == "HeroStateSwing" != ex[s - 1]["state"]]
    m_class = [mgraph[s + 2] for s in m_attach]
    m_wall = [s for s in win if ex[s]["state"].removeprefix("HeroState") in WALL]
    m_enter = [s for s in m_wall if s - 1 not in m_wall]
    m_kind = launch_target(ROOT / cfg["msm2"], launch - 1)[1] if launch is not None else None
    paths = ledge_paths() if launch is not None else []
    first = sbs_host.first_stick_row(rows)
    yaw_row, pitch_row = (0, 0) if cfg.get("start_perch") else (first, first - sbs_host.CAMERA_SET_ROWS)
    cam_off = sbs_host.msm2_cam_off(cfg, yaw_row)
    cam_pitch = sbs_host.msm2_cam(cfg, pitch_row, "pitch")
    msm2_bearing = None if launch is None else round(msm2_launch_bearing(cfg, launch), 1)
    played = range(1, len(rows))
    # A scripted entry already steps the host on its supplied row; check the same first row as sbs_diff.
    cam_row = (0 if cfg.get("start_perch") else sbs_host.entry_row(cfg))
    if not (cfg.get("seed_attach") or cfg.get("seed_wallrun")):
        cam_row += 1
    m_cam = sbs_host.msm2_cam(cfg, cam_row, "dist")
    m_launches = sum(ex[s]["state"] == "HeroStateZipToPointLaunch" != ex[s - 1]["state"] for s in played)
    line = {int(r["frame"]) - s0: np.array([float(r["x"]), -float(r["z"]), float(r["y"])])
            for r in csv.DictReader(open(sbs_host.msm2_rec(sbs_host.ROOT / cfg["msm2"])[6]))}
    m_zips = [s for s in played if ex[s]["state"] == "HeroStateWebZip" != ex[s - 1]["state"]]
    m_hands = sbs_host.zip_hands(cfg)[:len(m_zips)]
    m_land = next((s for s in played if m_zips and s > m_zips[-1] and ex[s]["state"] in LAND), None)
    m_land_z = None if m_land is None else round(float(
        sbs_host.gta_point(ex[m_land + 1], "p")[2] - sbs_host.gta_point(ex[0], "p")[2]), 2)
    for c in spots:
        c["build"] = BUILD.parent.name
        sp = c["spot"]
        cs = {**cfg, "spot": sp}
        ex, turn = sbs_host.gta_turn(cs)
        swing = next((s + 1 for s in range(*cfg["window"]) if ex[s]["state"] == "HeroStateSwing"), None)
        try:
            sbs_host.run_tse_game([str(TSE_GAME)], cs, pad, run, [sp["x"], sp["y"], sp["z"] + 1, sbs_host.start_facing(cs)],
                                  (cam_pitch, sp["heading"] + cam_off), ["--answers", str(run / "answers.bin")])
        except subprocess.CalledProcessError as e:
            print(f"abort {sp}: tse_game exit {e.returncode} (its message is above)", flush=True)
            c |= {"height_err_m": math.inf, "rejects": ["abort"]}
            continue
        q = {int(r["frame"]): r for r in csv.DictReader(open(run / "frames.csv"))}
        pos = lambda s, ks="xyz": np.array([float(q[s][k]) for k in ks])  # noqa: E731
        d = [pos(s) - pos(0) - o for s, o in sbs_host.gta_path(cs, cfg["window"][1] - 1, cfg["window"][0])]
        err = [np.linalg.norm(v) for v in d]
        anchor = turn(line[swing] - sbs_host.gta_point(ex[swing + 1], "p")) if swing in line else None
        c |= {"path_err_m": round(float(np.mean(err)), 2), "path_err_max_m": round(float(np.max(err)), 2),
              "height_err_m": round(float(np.mean([abs(v[2]) for v in d])), 2),
              "anchor_err_m": round(float(np.linalg.norm(pos(swing, ("ax", "ay", "az")) - pos(swing) - anchor)), 1)
              if anchor is not None and q[swing]["state"] == "swing" else None}
        c["states"] = [[s, q[s]["state"]] for s in sorted(q) if s == min(q) or q[s]["state"] != q[s - 1]["state"]]
        c["cam_dist_m"] = [round(float(np.linalg.norm(pos(cam_row, ("cx", "cy", "cz")) - pos(cam_row)
                                                      - [0, 0, sbs_host.PIVOT_Z])), 2), round(m_cam, 2)]
        h_attach = [s for s in win if s in q and q[s]["state"] == "swing" != q[s - 1]["state"]]
        h_class = [int(q[s + 2]["graph_class"], 16) for s in h_attach if s + 2 in q]
        rejects = [] if h_class == m_class else ["class"]
        if len(h_attach) != len(m_attach) or any(abs(h - m) > ATTACH_LAG for h, m in zip(h_attach, m_attach)):
            rejects.append("attach")
        if abs(c["cam_dist_m"][0] - m_cam) > CAM_DIST_M:
            rejects.append("camera")
        h_wall = {s for s in q if q[s]["state"] in HOST_WALL}
        h_enter = [s for s in h_wall if s - 1 not in h_wall]
        if any(not h_wall & set(range(s - WALL_LAG, s + WALL_LAG + 1)) for s in m_wall) or \
                any(all(abs(s - t) > WALL_LAG for t in h_enter) for s in m_enter):
            rejects.append("wall")
        run_rows = [s for s in sorted(q) if q[s]["state"] == "wall_run"]
        c["wall_gap_m"] = round(wall_gap([pos(s) for s in run_rows]), 2) if run_rows else None
        if run_rows and c["wall_gap_m"] > WALL_GAP_M:
            rejects.append("wall_gap")
        if launch is not None:
            c["launch"] = next((s for s in sorted(q) if q[s]["state"] == "point_launch"), None)
            perch = next((s for s in sorted(q) if q[s]["state"] in HOST_PERCH), None)
            c["perch"] = perch and dict(zip(("ledge_m", "kind", "end_m"),
                                            (round(v, 2) for v in path_spot(paths, pos(perch) - [0, 0, 1]))))
            if (not perch or c["perch"]["ledge_m"] > PERCH_LEDGE_M or c["perch"]["kind"] != m_kind
                    or c["perch"]["end_m"] < PATH_END_M):
                rejects.append("perch")
            c["launch_bearing_deg"] = None if c["launch"] is None else [
                round(launch_bearing({s: (pos(s), pos(s, ("vx", "vy", "vz"))) for s in q if s >= c["launch"]},
                                     c["launch"]), 1), msm2_bearing]
            if c["launch"] is None or abs(c["launch_bearing_deg"][0] - msm2_bearing) > LAUNCH_BEARING_DEG:
                rejects.append("bearing")
            c["launches"] = [sum(q[s]["state"] == "point_launch" != q[s - 1]["state"] for s in played if s in q), m_launches]
            if c["launches"][0] != m_launches:
                rejects.append("relaunch")
        if m_zips:
            c["zip_hands"] = [host_zip_hands(run / "answers.bin"), m_hands]
            if c["zip_hands"][0] != m_hands:
                rejects.append("zip")
            h_zip = max((s for s in q if q[s]["state"] == "zip"), default=None)
            h_land = next((s for s in sorted(q) if h_zip is not None and s > h_zip and q[s]["host"] == "gta"), None)
            c["land_z"] = [None if h_land is None else round(float(pos(h_land)[2] - pos(0)[2]), 2), m_land_z]
            if h_land is None or m_land_z is None or abs(c["land_z"][0] - m_land_z) > ZIP_LAND_M:
                rejects.append("land")
        c["rejects"] = rejects
    shutil.rmtree(out)
    return spots


if __name__ == "__main__":
    main()

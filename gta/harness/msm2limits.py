"""MSM2's own limits on the test set's recordings that feelcheck holds the host to.

Camera, per MSM2 hero state: the largest per-frame change of the camera's offset from the hero (m) and of its view
direction (deg) (user 10-02 13:05: no camera step larger than MSM2's own for that state), and the 99th percentile of
feelcheck.cut_excess, the limit at a hand-over or hand-back (no cut). The camera is the hero's FollowCameraMover eye
(mover_frame_b post 'cam', camera.spec) at the end of a frame, the hero position the next frame's start in
sidebyside.py's export (its state that frame's).

Swing facing, per swing class: the largest angle between the actor's horizontal forward
(anim_swing_update's actor matrix, row 2) and the horizontal velocity, at 2 m/s or more. The chest's turn from the
actor is the clip's own (kick_2rh_pull faces the camera in MSM2 too, lead 10-02 20:29), so the host is held to this
on its entity facing; the clip and phase are sbs_diff's to compare.

  msm2limits.py <test set dir>              every session in tests/testset.txt -> data/gta/msm2_limits.json
  msm2limits.py camera <session> <out>      one recording's per-frame camera (run through tools/heavy.sh)
  msm2limits.py facing <session> <out> [graph dir]  one recording's swing facing; optional retained graph metadata
"""
import csv
import json
import math
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np

import feelcheck
import sbs_host
import graph_trace  # on sys.path through sbs_host

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data/gta/msm2_limits.json"
SWING_TIME = 0xE47DA57F


def camera(sdir: Path, out: Path) -> None:
    """out, per recording frame with a FollowCameraMover eye: frame, dt, eye position and forward (MSM2 world)."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    rec = recording.load(sdir, {"mover_frame_b"})
    label = {d.id: (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    follow, eye = set(), {}
    for c in rec.calls:
        dumps = {label[d.id]: d for d in c.dumps}
        if c.phase == 0:
            if struct.unpack_from("<Q", dumps[(0, "mv")].data)[0] - rec.image_base == sbs_host.FOLLOW_MOVER_VT:
                follow.add(c.seq)
        elif c.seq in follow:
            eye[c.frame] = np.frombuffer(dumps[(1, "cam")].data[:64], np.float32).reshape(4, 4).astype(float)
    dt = {fr.index: struct.unpack("<d", fr.dt)[0] for fr in rec.frames if fr.dt}
    with open(out, "w") as f:
        f.write("frame,dt,ex,ey,ez,fx,fy,fz\n")
        for fr in sorted(eye.keys() & dt.keys()):
            m = eye[fr]
            fwd = m[2, :3] / np.linalg.norm(m[2, :3])
            f.write(f"{fr},{dt[fr]:.6f}," + ",".join(f"{x:.5f}" for x in (*m[3, :3], *fwd)) + "\n")


def facing(sdir: Path, out: Path, graph_dir: Path = graph_trace.GRAPH) -> None:
    """out, per swing processor frame with a swing class (Swing_Time set) and 2 m/s: frame, class name and the actor's
    facing off the velocity (deg, horizontal; MSM2 is y up)."""
    sys.path.insert(0, str(ROOT / "harness"))
    import recording
    rec = recording.load(sdir, {"anim_swing_update"})
    label = {d.id: (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    fwd = {}
    for c in rec.calls:
        if c.phase == 0:
            d = next(d for d in c.dumps if label[d.id] == (0, "xform"))
            fwd[c.frame] = np.frombuffer(d.data[:64], np.float32).reshape(4, 4)[2, :3].astype(float)
    export, _ = sbs_host.msm2_export(sdir)
    hero = {int(r["frame"]): r for r in csv.DictReader(open(export))}
    graph, names = graph_trace.msm2_graph(sdir, graph_dir), graph_trace.class_names(graph_dir)
    with open(out, "w") as f:
        f.write("frame,class,off_deg\n")
        for fr in sorted(fwd.keys() & hero.keys() & graph.keys()):
            cls, var = graph[fr]
            vx, vz = float(hero[fr]["vx"]), float(hero[fr]["vz"])
            ax, az = fwd[fr][0], fwd[fr][2]
            if SWING_TIME not in var or math.hypot(vx, vz) < feelcheck.FACING_MIN_SPEED:
                continue
            cos = (ax * vx + az * vz) / (math.hypot(ax, az) * math.hypot(vx, vz))
            f.write(f"{fr},{names[cls]},{math.degrees(math.acos(max(-1.0, min(1.0, cos)))):.2f}\n")


def session_facing(sdir: Path) -> list[dict]:
    export, _ = sbs_host.msm2_export(sdir)
    out = sbs_host.SCRATCH / f"{export.stem.removesuffix('_game')}_facing.csv"
    if not out.exists():
        subprocess.run([sbs_host.HEAVY, sys.executable, __file__, "facing", str(sdir), str(out)], check=True)
    return list(csv.DictReader(open(out)))


def session_steps(sdir: Path) -> list[tuple[str, int, float, float, float | None]]:
    """(state, frame, offset step m, view step deg, feelcheck.cut_excess or None) for each script frame whose camera and
    the one before it are known (the excess needs the two before)."""
    export, s0 = sbs_host.msm2_export(sdir)
    camf = sbs_host.SCRATCH / f"{export.stem.removesuffix('_game')}_camera.csv"
    if not camf.exists():
        subprocess.run([sbs_host.HEAVY, sys.executable, __file__, "camera", str(sdir), str(camf)], check=True)
    hero = {int(r["frame"]): r for r in csv.DictReader(open(export))}
    cam = {int(r["frame"]): r for r in csv.DictReader(open(camf))}
    out = []
    for f in sorted(cam):
        if f <= s0 or f - 1 not in cam or not hero.get(f, {}).get("state") or f + 1 not in hero:
            continue
        # the export's hero is the frame's start (pre-move), the eye its end: the eye of frame f goes with hero f + 1
        a, b, ha, hb = cam[f - 1], cam[f], hero[f], hero[f + 1]
        off = [float(b[e]) - float(hb[p]) - (float(a[e]) - float(ha[p])) for e, p in zip("ex ey ez".split(), "px py pz".split())]
        fa, fb = [float(a[k]) for k in ("fx", "fy", "fz")], [float(b[k]) for k in ("fx", "fy", "fz")]
        ang = math.degrees(math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(fa, fb))))))
        cut = None
        if f - 2 in cam and f - 1 in hero:
            eye = [[float(cam[g][k]) for k in ("ex", "ey", "ez")] for g in (f - 2, f - 1, f)]
            ped = [[float(hero[g + 1][k]) for k in ("px", "py", "pz")] for g in (f - 2, f - 1, f)]
            cut = feelcheck.cut_excess(eye, ped)
        out.append((hero[f]["state"], f - s0, math.hypot(*off), ang, cut))
    return out


def main(testset: Path) -> None:
    sessions = [l.strip() for l in open(ROOT / "tests/testset.txt") if l.strip() and not l.startswith("#")]
    limits: dict[str, dict] = {}
    cuts: dict[str, list[float]] = {}
    swing: dict[str, list] = {}
    for name in sessions:
        for state, f, pos, ang, cut in session_steps(testset / name.removeprefix("testset/")):
            lim = limits.setdefault(state, {"offset_m": [0.0, None, 0], "view_deg": [0.0, None, 0], "frames": 0})
            lim["frames"] += 1
            for k, v in (("offset_m", pos), ("view_deg", ang)):
                if v > lim[k][0]:
                    lim[k] = [round(v, 3), name, f]
            if cut is not None:
                cuts.setdefault(state, []).append(cut)
        for r in session_facing(testset / name.removeprefix("testset/")):
            lim = swing.setdefault(r["class"], {"off_deg": [0.0, None, 0], "frames": 0})
            lim["frames"] += 1
            if float(r["off_deg"]) > lim["off_deg"][0]:
                lim["off_deg"] = [round(float(r["off_deg"]), 1), name, int(r["frame"])]
        print(name, flush=True)
    for state, c in cuts.items():
        limits[state]["cut_p99_m"] = round(float(np.percentile(c, 99)), 3)
    OUT.write_text(json.dumps({"testset": testset.resolve().name, "states": limits, "swing_facing": swing}, indent=1)
                   + "\n")
    print(f"wrote {OUT}: {len(limits)} states, {len(swing)} swing classes")


if __name__ == "__main__":
    if sys.argv[1] == "facing":
        facing(Path(sys.argv[2]), Path(sys.argv[3]), Path(sys.argv[4]) if len(sys.argv) > 4 else graph_trace.GRAPH)
    elif sys.argv[1] == "camera":
        camera(Path(sys.argv[2]), Path(sys.argv[3]))
    else:
        main(Path(sys.argv[1]))

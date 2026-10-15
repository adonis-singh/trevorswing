#!/usr/bin/env python3
"""Stairs motion analysis of GTA runs recorded with `log NAME` (the plugin's per-frame csv family): the body and the camera as a viewer
sees them, GTA's own Trevor (control=off, "ref") against the hosted hero ("host").

  stairs_an.py SESSION_DIR RUN [RUN...]      RUN = <stair>_<dir>_<level>_<mode> (a file stem in SESSION_DIR)
  stairs_an.py --table SESSION_DIR...       every run of the sessions, one row each

Per run, over the frames on the staircase (the ped's y within the stair's span plus MARGIN m, GTA axis y: up is +y at heading 0):
  bones     head, pelvis, root, both feet, both toes: world position per frame -> vertical and forward velocity (m/frame), acceleration
            (frame to frame change of the velocity) and jerk (change of the acceleration), the numbers a 60 Hz viewer sees
  camera    the shown camera (cam_x..) position per frame -> the same, and its angles
  picture   the head bone projected with the shown camera's matrix and lens (1280x720): the screen position and its acceleration (pixels)
  events    frames on which the hosted state (host), the animation clip (anim_clip) or its blend changes
A "snap" is a frame whose acceleration is above SNAP_X times the run's own median absolute acceleration AND above SNAP_MIN (m or px);
a gait has accelerations of its own, so the check is made on the pelvis and the head after the stride's periodic part (a one-stride moving
mean along the path) is taken out: `resid`.
"""
import csv
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKELETON = ROOT / "data/anim/gta_skeleton_player_two.json"
MARGIN = 1.5
W, H = 1280, 720
# the stairs' spans along GTA y (low, high)
SPANS = {"legion": (-944.5, -943.5), "s285": (-300.0, -293.8), "long": (-619.3, -611.0), "flat": (-938.0, -930.0)}
BONES = ["SKEL_Head", "SKEL_Pelvis", "SKEL_ROOT", "SKEL_L_Foot", "SKEL_R_Foot", "SKEL_L_Toe0", "SKEL_R_Toe0"]


def euler_matrix(rx, ry, rz):
    (cx, sx), (cy, sy), (cz, sz) = [(math.cos(math.radians(a)), math.sin(math.radians(a))) for a in (rx, ry, rz)]
    return ((cz * cy - sz * sx * sy, -sz * cx, cz * sy + sz * sx * cy),
            (sz * cy + cz * sx * sy, cz * cx, sz * sy - cz * sx * cy),
            (-cx * sy, sx, cx * cy))


def bone_index():
    return {b["name"]: b["index"] for b in json.loads(SKELETON.read_text())["bones"]}


class Run:
    def __init__(self, sdir: Path, name: str):
        self.name = name
        self.stair, self.dir, self.level, self.mode = name.split("_")
        rows = list(csv.DictReader(open(sdir / f"{name}.csv")))
        idx = bone_index()
        with open(sdir / f"{name}_bones.csv") as f:
            r = csv.reader(f)
            next(r)
            bones = {int(row[0]): [float(x) for x in row[1:]] for row in r}
        self.rows = [x for x in rows if int(x["frame"]) in bones]
        self.frames = [int(x["frame"]) for x in self.rows]
        self.qpc = [int(x["qpc_us"]) for x in self.rows]
        self.pos = [(float(x["x"]), float(x["y"]), float(x["z"])) for x in self.rows]
        self.host = [x["host"] for x in self.rows]
        self.clip = [x["anim_clip"] for x in self.rows]
        self.blend = [x["anim_blend"] for x in self.rows]
        self.atime = [float(x["anim_time"]) if x["anim_time"] not in ("", "-") else float("nan") for x in self.rows]
        self.cam = [(float(x["cam_x"]), float(x["cam_y"]), float(x["cam_z"]), float(x["cam_rx"]), float(x["cam_ry"]), float(x["cam_rz"]), float(x["cam_fov"]))
                    for x in self.rows]
        self.bone = {n: [tuple(bones[f][idx[n] * 6:idx[n] * 6 + 3]) for f in self.frames] for n in BONES}
        lo, hi = SPANS[self.stair]
        self.sel = [i for i, p in enumerate(self.pos) if lo - MARGIN <= p[1] <= hi + MARGIN and self._moving(i)]

    def _moving(self, i):
        j = max(0, i - 3)
        k = min(len(self.pos) - 1, i + 3)
        return math.dist(self.pos[j][:2], self.pos[k][:2]) > 0.02

    def head_screen(self):
        out = []
        for i, c in enumerate(self.cam):
            m = euler_matrix(c[3], c[4], c[5])  # columns: right, forward, up in world
            d = [self.bone["SKEL_Head"][i][k] - c[k] for k in range(3)]
            right = m[0][0] * d[0] + m[1][0] * d[1] + m[2][0] * d[2]
            fwd = m[0][1] * d[0] + m[1][1] * d[1] + m[2][1] * d[2]
            up = m[0][2] * d[0] + m[1][2] * d[1] + m[2][2] * d[2]
            f = (H / 2) / math.tan(math.radians(c[6]) / 2)
            out.append((W / 2 + f * right / fwd, H / 2 - f * up / fwd) if fwd > 0.05 else (float("nan"), float("nan")))
        return out


def diff(a):
    return [a[i] - a[i - 1] for i in range(1, len(a))]


def series(vals):
    """value, velocity, acceleration, jerk, each aligned to the original index (None at the start)."""
    v = [None] + diff(vals)
    a = [None, None] + diff(v[1:])
    j = [None, None, None] + diff(a[2:])
    return v, a, j


def stat(xs):
    xs = sorted(abs(x) for x in xs if x is not None)
    if not xs:
        return dict(n=0, med=0.0, p95=0.0, p99=0.0, max=0.0)
    q = lambda p: xs[min(len(xs) - 1, int(p * len(xs)))]
    return dict(n=len(xs), med=q(0.5), p95=q(0.95), p99=q(0.99), max=xs[-1])


def resid(vals, win):
    """vals minus its centred moving mean over `win` frames (the stride's own periodic part and the slope go out)."""
    n, h = len(vals), win // 2
    out = []
    for i in range(n):
        a, b = max(0, i - h), min(n, i + h + 1)
        out.append(vals[i] - sum(vals[a:b]) / (b - a))
    return out


def analyse(run: Run):
    r = {}
    sel = run.sel
    if len(sel) < 10:
        return None
    lo, hi = sel[0], sel[-1] + 1
    ax = 1  # GTA y is the staircase axis
    r["frames"] = len(sel)
    for n in ("SKEL_Head", "SKEL_Pelvis", "SKEL_ROOT", "SKEL_L_Foot", "SKEL_R_Foot"):
        for comp, k in (("z", 2), ("f", ax)):
            v, a, j = series([p[k] for p in run.bone[n]])
            r[f"{n}.{comp}.vel"] = stat(v[lo:hi])
            r[f"{n}.{comp}.acc"] = stat(a[lo:hi])
            r[f"{n}.{comp}.jerk"] = stat(j[lo:hi])
    for comp, k in (("x", 0), ("y", 1), ("z", 2)):
        v, a, j = series([c[k] for c in run.cam])
        r[f"cam.{comp}.acc"] = stat(a[lo:hi])
        r[f"cam.{comp}.jerk"] = stat(j[lo:hi])
    for comp, k in (("rx", 3), ("rz", 5)):
        ang = [c[k] for c in run.cam]
        unwrapped = [ang[0]]
        for x in ang[1:]:
            unwrapped.append(unwrapped[-1] + (x - unwrapped[-1] + 180) % 360 - 180)
        v, a, j = series(unwrapped)
        r[f"cam.{comp}.acc"] = stat(a[lo:hi])
    scr = run.head_screen()
    for comp, k in (("x", 0), ("y", 1)):
        v, a, j = series([s[k] for s in scr])
        r[f"screen.{comp}.acc"] = stat(a[lo:hi])
        r[f"screen.{comp}.jerk"] = stat(j[lo:hi])
    return r


def phase_steps(run: Run):
    """The animation clip's phase step per frame (GTA's anim_time, a cycle fraction; the shorter way round) on the selected frames, hosted runs only."""
    out = []
    for i in run.sel:
        if i == 0 or run.host[i] == "gta" or run.clip[i] != run.clip[i - 1] or run.clip[i] in ("", "-"):
            continue
        if run.atime[i] < 0 or run.atime[i - 1] < 0:  # -1: GTA has no clip time (a task just started)
            continue
        d = (run.atime[i] - run.atime[i - 1]) % 1.0
        if d == d:
            out.append(min(d, 1.0 - d))
    return out


def speed(run: Run):
    v = sorted(math.dist(run.pos[i][:2], run.pos[i - 1][:2]) * 60 for i in run.sel if i)
    return v[len(v) // 2] if v else 0.0


def table(dirs):
    """One row per run: speed, frames on the stairs, and the p99 / max of the acceleration (frame to frame change of the per-frame step, mm and px) of the pelvis
    height and the head's screen y, the camera's height, and the clip's phase step."""
    print(f"{'run':26s} {'m/s':>5s} {'n':>4s} | {'pelvis z acc mm p50 p99 max':>28s} | {'pelvis z jerk p99':>17s} | {'head screen y px acc p99 max':>28s} | {'head y jerk p99':>15s} | {'cam z acc max mm':>16s} | {'phase step p99 max':>18s}")
    for d in dirs:
        for f in sorted(Path(d).glob("*.csv")):
            if f.stem.count("_") != 3 or f.stem.endswith(("_bones", "_webs", "_world", "_pedbones", "_stairs")):
                continue
            try:
                run = Run(Path(d), f.stem)
                r = analyse(run)
            except Exception as e:  # noqa: BLE001
                print(f"{f.stem:26s} {e}")
                continue
            if not r:
                print(f"{f.stem:26s} (no frames on the stairs)")
                continue
            ps = stat(phase_steps(run))
            a, h, c = r["SKEL_Pelvis.z.acc"], r["screen.y.acc"], r["cam.z.acc"]
            pj, hj = r["SKEL_Pelvis.z.jerk"], r["screen.y.jerk"]
            print(f"{f.stem:26s} {speed(run):5.2f} {r['frames']:4d} | {a['med']*1e3:7.1f} {a['p99']*1e3:7.1f} {a['max']*1e3:7.1f}       | {pj['p99']*1e3:17.1f} | {h['p99']:14.2f} {h['max']:13.2f} | {hj['p99']:15.2f} | {c['max']*1e3:16.1f} | {ps['p99']:8.3f} {ps['max']:8.3f}")


def events(run: Run):
    ev = []
    for i in run.sel:
        if i == 0:
            continue
        if run.host[i] != run.host[i - 1]:
            ev.append((run.frames[i], "host", f"{run.host[i - 1]}->{run.host[i]}"))
        if run.clip[i] != run.clip[i - 1]:
            ev.append((run.frames[i], "clip", f"{run.clip[i - 1]}->{run.clip[i]}"))
    return ev


def main():
    if sys.argv[1] == "--table":
        return table(sys.argv[2:])
    sdir = Path(sys.argv[1])
    for name in sys.argv[2:]:
        run = Run(sdir, name)
        r = analyse(run)
        print(f"== {name}: {len(run.sel)} frames on the stairs")
        if not r:
            continue
        for k, s in r.items():
            if isinstance(s, dict):
                print(f"  {k:28s} med {s['med']:.4f}  p95 {s['p95']:.4f}  p99 {s['p99']:.4f}  max {s['max']:.4f}")
        for e in events(run)[:30]:
            print("  event", e)


if __name__ == "__main__":
    main()

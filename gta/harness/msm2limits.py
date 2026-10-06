"""MSM2's own limits on the current MSM2 references that feelcheck holds the host to.

References (references()): every session of tests/testset.txt in the given test set, every dev recording a
side-by-side config names as its MSM2 side (gta/harness/sbs/*.json "msm2" under data/recordings/dev: the references
the renders are compared with) and every take under data/recordings/limits (harness/record_limits.py: the test set's
sessions at MSM2's normal frame rate; the test set's union runs it at ~15 fps). Each limit is the largest over all of
them, with the recording it came from. One test set alone is not MSM2's range: testset.1005-0709 swing_jump_chain gave
SwingJump dist_m 7.06 m while the slingshot's own reference dev/peter_slingshot_ref_1005 reaches 7.79 m (claude-feel
10-06).

Camera, per MSM2 hero state: the largest per-frame change of the camera's offset from the hero (m) and of its view
direction (deg) (user 10-02 13:05: no camera step larger than MSM2's own for that state), and the 99th percentile of
feelcheck.cut_excess, the limit at a hand-over or hand-back (no cut). The camera is the hero's FollowCameraMover eye
(mover_frame_b post 'cam', camera.spec) at the end of a frame, the hero position the next frame's start in
sidebyside.py's export (its state that frame's).

Swing facing, per swing class: the largest angle between the actor's horizontal forward
(anim_swing_update's actor matrix, row 2) and the horizontal velocity, at 2 m/s or more. The chest's turn from the
actor is the clip's own (kick_2rh_pull faces the camera in MSM2 too, lead 10-02 20:29), so the host is held to this
on its entity facing; the clip and phase are sbs_diff's to compare.

  msm2limits.py <test set dir>              every reference -> data/gta/msm2_limits.json
  msm2limits.py lint <test set dir>         adds the "lint" limits (feelcheck.lint) over every reference
  msm2limits.py camera <session> <out>      one recording's per-frame camera (run through tools/heavy.sh)
  msm2limits.py facing <session> <out> [graph dir]  one recording's swing facing; optional retained graph metadata

Lint limits (feelcheck.lint), per MSM2 hero state: the largest distance from the follow camera's eye to the hero's feet
(dist_m) and the largest growth of it over LAG_ROWS frames (grow_m), the largest ground speed after the state's first
ENTRY_ROWS frames (ground_v), all on the recordings' export and camera csv; per state, the largest change of the hero's
speed from one frame to the next where it changes into an on-foot state (ground_dv: MSM2 has no hand-back to GTA's ped
on foot, this is the nearest thing). Pose, per clip category of data/msm2/anim (the hero clips by the bake's own
categories): per GTA bone of anim/bonemap.tsv, the largest rate (deg/s) its MSM2 source joint's parent-relative
rotation turns anywhere in a non-additive clip of the category (pose_dps).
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
SBS_CONFIGS = ROOT / "gta/harness/sbs"
DEV = ROOT / "data/recordings/dev"
LIMITS = ROOT / "data/recordings/limits"
SWING_TIME = 0xE47DA57F
ON_FOOT = ("HeroStateIdle", "HeroStateRun", "HeroStateAlertedIdle")  # what GTA's ped is after a hand-back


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
            f.write(f"{fr},{names[cls]},{math.degrees(math.acos(max(-1.0, min(1.0, cos)))):.17g}\n")


def session_facing(sdir: Path) -> list[dict]:
    export, _ = sbs_host.msm2_export(sdir)
    out = sbs_host.SCRATCH / f"{export.stem.removesuffix('_game')}_facing.csv"
    if not out.exists() or out.stat().st_mtime < Path(__file__).stat().st_mtime:
        subprocess.run([sbs_host.HEAVY, sys.executable, __file__, "facing", str(sdir), str(out)], check=True)
    return list(csv.DictReader(open(out)))


def session_inputs(sdir: Path) -> tuple[dict[int, dict], dict[int, dict], int]:
    """The recording's export rows and camera csv rows by recording frame, and its script start frame (the files
    session_steps reads, written through tools/heavy.sh when missing)."""
    export, s0 = sbs_host.msm2_export(sdir)
    camf = sbs_host.SCRATCH / f"{export.stem.removesuffix('_game')}_camera.csv"
    if not camf.exists():
        subprocess.run([sbs_host.HEAVY, sys.executable, __file__, "camera", str(sdir), str(camf)], check=True)
    return ({int(r["frame"]): r for r in csv.DictReader(open(export))},
            {int(r["frame"]): r for r in csv.DictReader(open(camf))}, s0)


def session_steps(sdir: Path) -> list[tuple[str, int, float, float, float | None]]:
    """(state, frame, offset step m, view step deg, feelcheck.cut_excess or None) for each script frame whose camera and
    the one before it are known (the excess needs the two before)."""
    hero, cam, s0 = session_inputs(sdir)
    out = []
    for f in sorted(cam):
        if f <= s0 or f - 1 not in cam or not hero.get(f, {}).get("state") or f + 1 not in hero:
            continue
        # the export's hero is the frame's start (pre-move), the eye its end: the eye of frame f goes with hero f + 1
        a, b, ha, hb = cam[f - 1], cam[f], hero[f], hero[f + 1]
        off = [float(b[e]) - float(hb[p]) - (float(a[e]) - float(ha[p])) for e, p in zip("ex ey ez".split(), "px py pz".split())]
        fa, fb = [float(a[k]) for k in ("fx", "fy", "fz")], [float(b[k]) for k in ("fx", "fy", "fz")]
        ang = feelcheck.view_angle(fa, fb)
        cut = None
        if f - 2 in cam and f - 1 in hero:
            eye = [[float(cam[g][k]) for k in ("ex", "ey", "ez")] for g in (f - 2, f - 1, f)]
            ped = [[float(hero[g + 1][k]) for k in ("px", "py", "pz")] for g in (f - 2, f - 1, f)]
            cut = feelcheck.cut_excess(eye, ped)
        out.append((hero[f]["state"], f - s0, math.hypot(*off), ang, cut))
    return out


def session_lint(sdir: Path) -> tuple[dict[str, dict[str, float]], list[tuple[str, float, int]]]:
    """Per state: dist_m, grow_m and ground_v maxima (see the module docstring) over the recording's script frames; and
    (state before, change of the speed, script frame) at each frame the state changes into an on-foot state."""
    hero, cam, s0 = session_inputs(sdir)
    dist = {f: math.dist([float(c[k]) for k in ("ex", "ey", "ez")], [float(hero[f + 1][k]) for k in ("px", "py", "pz")])
            for f, c in cam.items() if f > s0 and hero.get(f + 1, {}).get("px")}
    speed = {f: [float(r[k]) for k in ("vx", "vy", "vz")] for f, r in hero.items() if f >= s0 and r["vx"] and r["state"]}
    out: dict[str, dict[str, float]] = {}
    changes, since = [], 0
    for f in sorted(speed):
        state = hero[f]["state"]
        since = since + 1 if f - 1 in speed and hero[f - 1]["state"] == state else 0
        lim = out.setdefault(state, {"dist_m": 0.0, "grow_m": 0.0, "ground_v": 0.0})
        if f in dist:
            lim["dist_m"] = max(lim["dist_m"], dist[f])
            if f - feelcheck.LAG_ROWS in dist:
                lim["grow_m"] = max(lim["grow_m"], dist[f] - dist[f - feelcheck.LAG_ROWS])
        if since >= feelcheck.ENTRY_ROWS:
            lim["ground_v"] = max(lim["ground_v"], math.hypot(speed[f][0], speed[f][2]))
        if since == 0 and f - 1 in speed and state in ON_FOOT:
            changes.append((hero[f - 1]["state"], math.dist(speed[f], speed[f - 1]), f - s0))
    return out, changes


def pose_rates() -> dict[str, dict[str, float]]:
    """clip category -> GTA bone -> the largest rate (deg/s) of its MSM2 source joint's local rotation in the category's
    non-additive clips (data/msm2/anim/<hero>/<category>/<clip>.npz, assets/extract_anims.py)."""
    bonemap = [l.rstrip("\n").split("\t") for l in open(ROOT / "anim/bonemap.tsv") if not l.startswith("#")][1:]
    source = {r[0]: r[1] for r in bonemap if r[0] in feelcheck.POSE_BONES}
    rates: dict[str, dict[str, float]] = {}
    for path in sorted((ROOT / "data/msm2/anim").glob("*/*/*.npz")):
        clip = np.load(path)
        if int(clip["flags"]) & 0x40 or len(clip["rot"]) < 2:  # additive clips are deltas
            continue
        q = clip["rot"].astype(float)
        step = np.degrees(2 * np.arccos(np.clip(np.abs(np.einsum("fjk,fjk->fj", q[1:], q[:-1])), 0, 1))) * float(clip["fps"])
        joint = {n: i for i, n in enumerate(clip["joint_names"])}
        cat = rates.setdefault(path.parent.name, {})
        for bone, src in source.items():
            if src in joint:
                cat[bone] = max(cat.get(bone, 0.0), float(step[:, joint[src]].max()))
    return rates


def references(testset: Path) -> dict[str, Path]:
    """Name ("testset/<session>", "dev/<recording>" or "limits/<take>") -> recording dir: the test set's sessions, the
    side-by-side configs' dev references and the normal-frame-rate takes."""
    out = {name: testset / name.removeprefix("testset/") for name in
           (l.strip() for l in open(ROOT / "tests/testset.txt")) if name and not name.startswith("#")}
    for cfg in sorted(SBS_CONFIGS.glob("*.json")):
        src = ROOT / json.loads(cfg.read_text())["msm2"]
        if src.parent.resolve() == DEV.resolve():
            if not (src / "rec.bin").is_file():
                raise FileNotFoundError(f"{cfg.name}: MSM2 reference {src} has no rec.bin")
            out[f"dev/{src.name}"] = src
    for take in sorted(LIMITS.iterdir()):
        if (take / "session.json").is_file():
            out[f"limits/{take.name}"] = take
    return out


def lint_main(testset: Path) -> None:
    states: dict[str, dict] = {}
    dv: dict[str, list] = {}
    refs = references(testset)
    for name, sdir in refs.items():
        per_state, changes = session_lint(sdir)
        for state, m in per_state.items():
            lim = states.setdefault(state, {k: [0.0, None] for k in m})
            for k, v in m.items():
                if v > lim[k][0]:
                    lim[k] = [v, name]
        for before, v, f in changes:
            if v > dv.setdefault(before, [0.0, None, 0])[0]:
                dv[before] = [v, name, f]
        print(name, flush=True)
    data = json.loads(OUT.read_text())
    data["lint"] = {"testset": testset.resolve().name, "references": sorted(refs), "states": states, "ground_dv": dv,
                    "pose_dps": pose_rates()}
    OUT.write_text(json.dumps(data, indent=1) + "\n")
    print(f"wrote {OUT} lint: {len(states)} states, {len(data['lint']['pose_dps'])} clip categories")


def main(testset: Path) -> None:
    limits: dict[str, dict] = {}
    cuts: dict[str, list[float]] = {}
    swing: dict[str, list] = {}
    refs = references(testset)
    for name, sdir in refs.items():
        for state, f, pos, ang, cut in session_steps(sdir):
            lim = limits.setdefault(state, {"offset_m": [0.0, None, 0], "view_deg": [0.0, None, 0], "frames": 0})
            lim["frames"] += 1
            for k, v in (("offset_m", pos), ("view_deg", ang)):
                if v > lim[k][0]:
                    lim[k] = [v, name, f]
            if cut is not None:
                cuts.setdefault(state, []).append(cut)
        for r in session_facing(sdir):
            lim = swing.setdefault(r["class"], {"off_deg": [0.0, None, 0], "frames": 0})
            lim["frames"] += 1
            if float(r["off_deg"]) > lim["off_deg"][0]:
                lim["off_deg"] = [float(r["off_deg"]), name, int(r["frame"])]
        print(name, flush=True)
    for state, c in cuts.items():
        limits[state]["cut_p99_m"] = float(np.percentile(c, 99))
    data = json.loads(OUT.read_text())
    data |= {"testset": testset.resolve().name, "references": sorted(refs), "states": limits, "swing_facing": swing}
    OUT.write_text(json.dumps(data, indent=1) + "\n")
    print(f"wrote {OUT}: {len(limits)} states, {len(swing)} swing classes")


if __name__ == "__main__":
    if sys.argv[1] == "facing":
        facing(Path(sys.argv[2]), Path(sys.argv[3]), Path(sys.argv[4]) if len(sys.argv) > 4 else graph_trace.GRAPH)
    elif sys.argv[1] == "camera":
        camera(Path(sys.argv[2]), Path(sys.argv[3]))
    elif sys.argv[1] == "lint":
        lint_main(Path(sys.argv[2]))
    else:
        main(Path(sys.argv[1]))

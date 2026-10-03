#!/usr/bin/env python3
"""Side-by-side video of a recorded MSM2 session (left) and a port's replay of it (right). See SIDEBYSIDE.md.

  sidebyside.py <session> <port.csv> [--out FILE] [--from F] [--to F]
  sidebyside.py --export <session> <game.csv>
  sidebyside.py --seed <session>        RT press frame and hero position/velocity/state there
"""
import argparse
import csv
import json
import math
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import recording
import states
import video

REPO = Path(__file__).resolve().parent.parent
W, H = 960, 540
HFOV = math.radians(75)
TRAIL_S = 4.0
GAME, PORT, ATTACH = (235, 235, 235), (255, 140, 0), (0, 220, 255)
COLS = ["frame", "px", "py", "pz", "vx", "vy", "vz", "state", "ax", "ay", "az", "cx", "cy", "cz", "fx", "fy", "fz"]


def session_dir(s):
    p = Path(s)
    return p if p.is_dir() else REPO / "data/recordings" / s


def game_track(sdir):
    """{frame: row dict in the CSV format} from the recording (see SIDEBYSIDE.md)."""
    meta = json.loads((Path(sdir) / "session.json").read_text())
    start = meta["script_start_frame"] if meta.get("from_load") else 0
    rec = recording.load(sdir, {"hero_update", "swing_motion", "state_enter"})
    byname = {h.name: h for h in rec.hooks.values()}

    def dump(c, hook, label, phase=0):
        ids = {d.id for d in byname[hook].dumps if d.label == label and d.phase == phase}
        return next(d.data for d in c.dumps if d.id in ids)

    dt = {f.index: struct.unpack("<d", f.dt)[0] for f in rec.frames}
    pos, fwd, attach = {}, {}, {}
    for c in rec.calls:
        if c.frame < start:
            continue
        h = rec.hooks[c.hook].name
        if h == "hero_update":
            m = np.frombuffer(dump(c, "hero_update", "xform"), np.float32).reshape(4, 4)
            pos[c.frame], fwd[c.frame] = m[3, :3].astype(float), m[2, :3].astype(float)
        elif h == "swing_motion" and c.phase == 0:
            attach[c.frame] = np.frombuffer(dump(c, "swing_motion", "attach"), np.float32).astype(float)
    entries = {}
    for f, cls in states.hero_states(rec, start, include_prior=True):
        name = cls.removeprefix("Hero::")
        if name.startswith("HeroState") and not name.endswith("Local"):
            entries[f] = name
    # From-load captures can observe this actor's locomotion entry before the pad script starts.
    prior = [f for f in entries if f < min(pos, default=start)]
    rows, state = {}, entries[max(prior)] if prior else ""
    for f in sorted(pos):
        state = entries.get(f, state)
        r = {"frame": f, "p": pos[f], "state": state, "a": attach.get(f), "c": None, "fwd": fwd[f]}
        nxt = pos.get(f + 1)
        r["v"] = (nxt - pos[f]) / dt[f] if nxt is not None and dt[f] > 0 else None
        rows[f] = r
    return rows


def vec(row, keys):
    vals = [row[k] for k in keys]
    return None if any(v == "" for v in vals) else np.array([float(v) for v in vals])


def read_csv(path):
    with open(path) as f:
        rd = csv.DictReader(f)
        assert rd.fieldnames == COLS, f"{path}: header must be {','.join(COLS)}"
        return {int(r["frame"]): {"frame": int(r["frame"]), "p": vec(r, ["px", "py", "pz"]),
                                  "v": vec(r, ["vx", "vy", "vz"]), "state": r["state"],
                                  "a": vec(r, ["ax", "ay", "az"]), "c": vec(r, ["cx", "cy", "cz"]),
                                  "cf": vec(r, ["fx", "fy", "fz"])} for r in rd}


def write_csv(path, rows):
    def g(v, n=3):
        return [""] * n if v is None else [f"{x:.9g}" for x in v]
    with open(path, "w") as f:
        f.write(",".join(COLS) + "\n")
        for fr in sorted(rows):
            r = rows[fr]
            f.write(",".join([str(fr), *g(r["p"]), *g(r["v"]), r["state"], *g(r["a"]), *g(None), *g(None)]) + "\n")


class Cam:
    """Perspective camera at `eye` looking at `target`, y up."""

    def __init__(self, eye, target):
        self.eye = eye
        f = target - eye
        self.f = f / np.linalg.norm(f)
        r = np.cross(self.f, [0.0, 1.0, 0.0])
        self.r = r / np.linalg.norm(r)
        self.u = np.cross(self.r, self.f)
        self.k = (W / 2) / math.tan(HFOV / 2)

    def project(self, pts):
        """(n,3) -> (n,2) screen points and a mask of points in front of the camera."""
        d = np.atleast_2d(pts) - self.eye
        x, y, z = d @ self.r, d @ self.u, d @ self.f
        ok = z > 0.3
        z = np.where(ok, z, 1.0)
        return np.stack([W / 2 + self.k * x / z, H / 2 - self.k * y / z], 1), ok


def polyline(dr, cam, pts, color, width):
    if len(pts) < 2:
        return
    s, ok = cam.project(np.array(pts))
    for i in range(len(pts) - 1):
        if ok[i] and ok[i + 1]:
            dr.line([tuple(s[i]), tuple(s[i + 1])], fill=color, width=width)


def dot(dr, cam, p, color, r):
    s, ok = cam.project(p)
    if ok[0]:
        x, y = s[0]
        dr.ellipse([x - r, y - r, x + r, y + r], fill=color)


def font(size):
    for f in ("/usr/share/fonts/TTF/DejaVuSansMono.ttf", "/usr/share/fonts/noto/NotoSansMono-Regular.ttf"):
        if Path(f).exists():
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


class Renderer:
    def __init__(self, game, port, frames):
        self.game, self.port, self.frames = game, port, frames
        self.ground = min(r["p"][1] for r in game.values()) - 1.0
        self.fnt, self.small = font(18), font(14)
        self.heading = None
        allp = np.array([r["p"] for r in game.values()] + [r["p"] for r in port.values() if r["p"] is not None])
        lo, hi = allp[:, [0, 2]].min(0), allp[:, [0, 2]].max(0)
        self.map_lo, self.map_scale = lo, 230 / max(hi - lo)

    def chase(self, f):
        g = self.game[f]
        v = g["v"] if g["v"] is not None else np.zeros(3)
        h = np.array([v[0], 0, v[2]]) if math.hypot(v[0], v[2]) > 2 else np.array([g["fwd"][0], 0, g["fwd"][2]])
        h = h / (np.linalg.norm(h) or 1)
        self.heading = h if self.heading is None else self.heading * 0.96 + h * 0.04
        hd = self.heading / (np.linalg.norm(self.heading) or 1)
        return Cam(g["p"] - 24 * hd + np.array([0, 7.0, 0]), g["p"] + np.array([0, 4.0, 0]))

    def strip(self, dr, f):
        """Last 8 s: height of both tracks (auto-scaled) and log10 |dp| from 1 um to 10 m (red)."""
        x0, x1, y0, y1 = 400, W - 12, 10, 150
        dr.rectangle([x0, y0, x1, y1], fill=(15, 15, 20), outline=(80, 80, 90))
        ks = [k for k in range(f - 480, f + 1) if k in self.game]
        ys = [self.game[k]["p"][1] for k in ks] + [self.port[k]["p"][1] for k in ks
                                                   if k in self.port and self.port[k]["p"] is not None]
        lo, hi = min(ys), max(ys) + 1e-3
        X = lambda k: x0 + (k - (f - 480)) / 480 * (x1 - x0)
        Y = lambda y: y1 - 6 - (y - lo) / (hi - lo) * (y1 - y0 - 12)
        E = lambda e: y1 - 6 - (math.log10(max(e, 1e-6)) + 6) / 7 * (y1 - y0 - 12)
        for track, col in ((self.game, GAME), (self.port, PORT)):
            pts = [(X(k), Y(track[k]["p"][1])) for k in ks if k in track and track[k]["p"] is not None]
            if len(pts) > 1:
                dr.line(pts, fill=col, width=1)
        err = [(X(k), E(np.linalg.norm(self.port[k]["p"] - self.game[k]["p"]))) for k in ks
               if k in self.port and self.port[k]["p"] is not None]
        if len(err) > 1:
            dr.line(err, fill=(255, 60, 60), width=1)
        dr.text((x0 + 4, y0 + 2), f"height {lo:.0f}..{hi:.0f} m, last 8 s; red: log |dp| 1 um..10 m",
                fill=(150, 150, 150), font=self.small)

    def trail(self, track, f):
        n = int(TRAIL_S * 60)
        return [track[k]["p"] for k in range(f - n, f + 1) if k in track and track[k]["p"] is not None]

    def grid(self, dr, cam, c):
        y, s, n = self.ground, 10.0, 12
        x0, z0 = math.floor(c[0] / s) * s, math.floor(c[2] / s) * s
        for i in range(-n, n + 1):
            polyline(dr, cam, [[x0 + i * s, y, z0 - n * s], [x0 + i * s, y, z0 + n * s]], (60, 60, 70), 1)
            polyline(dr, cam, [[x0 - n * s, y, z0 + i * s], [x0 + n * s, y, z0 + i * s]], (60, 60, 70), 1)

    def minimap(self, dr, f):
        ox, oy = W - 250, H - 250
        dr.rectangle([ox - 10, oy - 10, W - 5, H - 5], fill=(15, 15, 20), outline=(80, 80, 90))

        def m(p):
            q = (np.array([p[0], p[2]]) - self.map_lo) * self.map_scale
            return (ox + q[0], oy + q[1])
        gp = [m(self.game[k]["p"]) for k in sorted(self.game)]
        dr.line(gp, fill=(120, 120, 120), width=1)
        pp = [m(self.port[k]["p"]) for k in sorted(self.port) if self.port[k]["p"] is not None]
        if len(pp) > 1:
            dr.line(pp, fill=(150, 90, 20), width=1)
        for track, col in ((self.game, GAME), (self.port, PORT)):
            if f in track and track[f]["p"] is not None:
                x, y = m(track[f]["p"])
                dr.ellipse([x - 4, y - 4, x + 4, y + 4], fill=col)

    def draw(self, f, script_f, t):
        im = Image.new("RGB", (W, H), (25, 25, 32))
        dr = ImageDraw.Draw(im)
        g, p = self.game[f], self.port.get(f)
        cam = self.chase(f)
        self.grid(dr, cam, g["p"])
        polyline(dr, cam, self.trail(self.game, f), GAME, 2)
        polyline(dr, cam, self.trail(self.port, f), PORT, 2)
        for r, col, acol in ((g, GAME, ATTACH), (p, PORT, PORT)):
            if r is None or r["p"] is None:
                continue
            polyline(dr, cam, [r["p"], [r["p"][0], self.ground, r["p"][2]]], (90, 90, 100), 1)
            if r["a"] is not None:
                polyline(dr, cam, [r["p"], r["a"]], acol, 1)
                dot(dr, cam, r["a"], acol, 4)
            dot(dr, cam, r["p"], col, 6)
        if p is not None and p["c"] is not None and p["cf"] is not None:
            polyline(dr, cam, [p["c"], p["c"] + 3 * p["cf"]], PORT, 3)
            dot(dr, cam, p["c"], PORT, 3)
        self.minimap(dr, f)
        self.strip(dr, f)
        lines = [(f"frame {f}  (script {script_f}, {t:6.2f} s)", (200, 200, 200)),
                 (f"game  {g['state']}", GAME)]
        if p is None:
            lines.append(("port  inactive", PORT))
        else:
            lines.append((f"port  {p['state'] or '-'}", PORT))
            if p["p"] is not None:
                lines.append((f"|dp| {np.linalg.norm(p['p'] - g['p']) * 1000:.3f} mm", PORT))
            if p["v"] is not None and g["v"] is not None:
                lines.append((f"|dv| {np.linalg.norm(p['v'] - g['v']) * 1000:.3f} mm/s", PORT))
            if p["state"] and p["state"] != g["state"]:
                lines.append(("STATE MISMATCH", (255, 60, 60)))
        for i, (s, col) in enumerate(lines):
            dr.text((12, 10 + 22 * i), s, fill=col, font=self.fnt)
        dr.text((12, H - 24), "white: recorded MSM2   orange: port   cyan: game attach", fill=(150, 150, 150),
                font=self.small)
        return im


def render(sdir, port_csv, out, f_from=None, f_to=None):
    import json
    meta = json.loads((sdir / "session.json").read_text())
    start = meta["script_start_frame"]
    vmap = video.read_map(sdir)
    game = game_track(sdir)
    port = read_csv(port_csv)
    frames = recording.scan(sdir)["frames"]
    q0 = dict(frames)[start]
    rnd = Renderer(game, port, frames)
    fnt = font(20)
    out.parent.mkdir(parents=True, exist_ok=True)
    dec = subprocess.Popen(["ffmpeg", "-v", "fatal", "-i", str(sdir / "video.mp4"), "-fps_mode", "passthrough",
                            "-vf", f"scale={W}:{H}", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                           stdout=subprocess.PIPE)
    enc = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{2 * W}x{H}",
                            "-r", str(meta["video"]["fps"]), "-i", "-", "-c:v", "h264_nvenc", "-b:v", "8M",
                            "-pix_fmt", "yuv420p", str(out)], stdin=subprocess.PIPE)
    n_out, v = 0, 0
    qpc = dict(frames)
    while True:
        buf = dec.stdout.read(W * H * 3)
        if len(buf) < W * H * 3:
            break
        sf = vmap.get(v)
        v += 1
        if sf is None:
            continue
        f = sf + start
        if (f_from is not None and f < f_from) or (f_to is not None and f > f_to) or f not in game:
            continue
        left = Image.frombuffer("RGB", (W, H), buf)
        d = ImageDraw.Draw(left)
        d.rectangle([0, 0, 330, 30], fill=(0, 0, 0))
        d.text((8, 4), f"MSM2  frame {f}  (script {sf})", fill=(255, 255, 0), font=fnt)
        right = rnd.draw(f, sf, (qpc[f] - q0) / 1e7)
        both = Image.new("RGB", (2 * W, H))
        both.paste(left, (0, 0))
        both.paste(right, (W, 0))
        enc.stdin.write(both.tobytes())
        n_out += 1
    assert dec.wait() == 0 and v == len(video.video_frames(sdir)), \
        f"decoded {v} video frames, {len(video.video_frames(sdir))} timestamps"
    enc.stdin.close()
    assert enc.wait() == 0, "encoder failed"
    print(f"{out}: {n_out} frames")


def rt_seed(sdir):
    """The first scripted frame with RT pressed and the recorded hero state around it (fall handover seed)."""
    pads = recording.load(sdir, hooks=set()).pads
    f = next(p.frame for p in pads if p.source and p.rt)
    tr = game_track(sdir)
    rows = {o: tr[f + o] for o in (0, 1, 2) if f + o in tr}
    return {"rt_frame": f, "script_frame": f - json.loads((sdir / "session.json").read_text())["script_start_frame"],
            "rows": {o: {"frame": r["frame"], "state": r["state"], "p": [float(x) for x in r["p"]],
                         "v": [float(x) for x in r["v"]]} for o, r in rows.items()}}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--export", action="store_true")
    ap.add_argument("--seed", action="store_true", help="print the RT press frame and hero state (no csv)")
    ap.add_argument("session")
    ap.add_argument("csv", nargs="?")
    ap.add_argument("--out")
    ap.add_argument("--from", dest="f_from", type=int)
    ap.add_argument("--to", dest="f_to", type=int)
    a = ap.parse_args()
    sdir = session_dir(a.session)
    if a.seed:
        print(json.dumps(rt_seed(sdir), indent=1))
        return
    if a.export:
        write_csv(a.csv, game_track(sdir))
        return
    out = Path(a.out) if a.out else REPO / "data/sidebyside" / f"{sdir.name}-{Path(a.csv).stem}.mp4"
    render(sdir, a.csv, out, a.f_from, a.f_to)


if __name__ == "__main__":
    main()

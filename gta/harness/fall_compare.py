#!/usr/bin/env python3
"""Free fall into swing: GTA host runs (fall_swing.py session) against MSM2's rooftop drop (msm2-harness test set
session high_swings: HeroStateJump -> HeroStateFall -> RT -> HeroStateSwing, recording frames 93/120/130).

  fall_compare.py <gta session dir> [--msm2 data/recordings/testset/high_swings]

For each GTA run and for MSM2: frames from the RT press to the mode switch and to the swing, the speed change
across the handover frames (largest frame-to-frame |dv| within 5 frames of the switch and of the attach, next to
the fall's own gravity step), ragdoll frames and the clip playing. Writes fall_compare.json, a speed plot
(fall_speed.png, both games aligned at the attach) and one side-by-side video per run
(fall_<run>.mp4: MSM2 left, GTA right, 1.0 s before to 1.5 s after the attach).
"""
import argparse
import csv
import json
import math
import subprocess
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
BEFORE, AFTER = 1.0, 1.5
LATENCY_NS = 18_400_000  # capture latency measured on the msm2-harness gamescope (docs/log/msm2-harness.md)


def speed(r, keys):
    return math.sqrt(sum(float(r[k]) ** 2 for k in keys))


def max_dv(rows, i, keys, span=5):
    lo, hi = max(1, i - span), min(len(rows) - 1, i + span)
    return max(math.sqrt(sum((float(rows[k][c]) - float(rows[k - 1][c])) ** 2 for c in keys)) for k in range(lo, hi + 1))


def msm2_side(sdir: Path, export: Path) -> dict:
    if not export.exists():
        subprocess.run(["python3", str(ROOT / "harness/sidebyside.py"), "--export", str(sdir), str(export)], check=True,
                       cwd=ROOT / "harness")
    rows = list(csv.DictReader(open(export)))
    fall = next(i for i, r in enumerate(rows) if r["state"] == "HeroStateFall")
    sw = next(i for i in range(fall, len(rows)) if rows[i]["state"] == "HeroStateSwing")
    pad = [l.split() for l in open(ROOT / "harness/pads/testset/high_swings.pad") if l.strip() and not l.startswith("#")]
    t = 0
    press = None
    for f, _, _, rt, *_ in pad:
        if int(rt) > 30 and press is None:
            press = t
        t += int(f)
    vmap = {}
    for r in csv.DictReader(open(sdir / "video_map.csv")):
        if r["frame"]:
            vmap.setdefault(int(r["frame"]), int(r["video_frame"]))
    keys = ("vx", "vy", "vz")
    return {"rows": rows, "attach": sw, "keys": keys, "dt": 1 / 60,
            "summary": {"fall_frame": fall, "swing_frame": sw, "press_pad_frame": press,
                        "press_to_swing_frames": sw - press, "fall_to_swing_frames": sw - fall,
                        "speed_before": round(speed(rows[sw - 1], keys), 3), "speed_at": round(speed(rows[sw], keys), 3),
                        "max_dv_attach": round(max_dv(rows, sw, keys), 3),
                        "gravity_step": round(abs(float(rows[fall + 2]["vy"]) - float(rows[fall + 1]["vy"])), 3)},
            "video": sdir / "video.mp4", "video_frame": vmap[int(rows[sw]["frame"])]}


def gta_runs(sdir: Path) -> dict:
    meta = json.loads((sdir / "fall_swing.json").read_text())
    rows = list(csv.DictReader(open(sdir / "fall_swing.csv")))
    vf = [(int(r["video_frame"]), int(r["mono_ns"])) for r in csv.DictReader(open(sdir / "fall_swing_frames.csv"))]
    (m0, r0), (m1, r1) = meta["clocks_mono_raw_ns"][0], meta["clocks_mono_raw_ns"][-1]
    mono_minus_raw = ((m0 - r0) + (m1 - r1)) // 2
    off = meta["audio"]["offset_us"]
    keys = ("vx", "vy", "vz")
    marks = {m["name"]: m for m in meta["marks"]}
    out = {}
    for run in meta["runs"]:
        pf = marks[run + "_press"]["frame"]
        idx = {int(r["frame"]): i for i, r in enumerate(rows)}
        ip = idx[pf]
        press = next(i for i in range(ip - 30, len(rows)) if float(rows[i]["rt"]) > 0.12)
        enter = next(i for i in range(press, len(rows)) if rows[i]["host"] != "gta")
        attach = next(i for i in range(enter, len(rows)) if rows[i]["host"] == "swing")
        mono = (int(rows[attach]["qpc_us"]) - off) * 1000 + mono_minus_raw + LATENCY_NS
        vframe = min(vf, key=lambda v: abs(v[1] - mono))[0]
        pre = rows[enter - 1]
        left = max(i for i in range(press) if rows[i]["in_air"] == "0" and rows[i]["falling"] == "0")
        out[run] = {"rows": rows, "attach": attach, "keys": keys, "video": sdir / "fall_swing.mkv", "video_frame": vframe,
                    "summary": {
                        "airtime_at_press": round((int(rows[press]["game_ms"]) - int(rows[left]["game_ms"])) / 1000, 3),
                        "press_to_enter_frames": enter - press, "press_to_swing_frames": attach - press,
                        "enter_to_swing_frames": attach - enter,
                        "gta_state_before": {"falling": pre["falling"], "in_air": pre["in_air"], "ragdoll": pre["ragdoll"],
                                             "para": pre["para"], "height": pre["height"]},
                        "speed_before_enter": round(speed(pre, keys), 3), "speed_at_enter": round(speed(rows[enter], keys), 3),
                        "max_dv_enter": round(max_dv(rows, enter, keys), 3),
                        "speed_before_attach": round(speed(rows[attach - 1], keys), 3),
                        "speed_at_attach": round(speed(rows[attach], keys), 3),
                        "max_dv_attach": round(max_dv(rows, attach, keys), 3),
                        "gta_gravity_step": round(abs(float(rows[enter - 2]["vz"]) - float(rows[enter - 3]["vz"])), 3),
                        "ragdoll_frames_press_to_end": sum(r["ragdoll"] == "1" for r in rows[press:attach + 90]),
                        "clip_at_attach": rows[attach]["anim_clip"], "clip_2f_later": rows[attach + 2]["anim_clip"],
                        "voice": sorted({r["voice"] for r in rows[press - 120:attach + 200]})}}
    return out


def plot(series: dict, path: Path) -> None:
    W, H, pad = 1100, 520, 60
    img = Image.new("RGB", (W, H), (255, 255, 255))
    d = ImageDraw.Draw(img)
    vmax = 40.0
    tx = lambda t: pad + (t + BEFORE) / (BEFORE + AFTER) * (W - 2 * pad)
    ty = lambda v: H - pad - v / vmax * (H - 2 * pad)
    d.line([(tx(0), pad), (tx(0), H - pad)], fill=(160, 160, 160))
    for v in range(0, 41, 10):
        d.line([(pad, ty(v)), (W - pad, ty(v))], fill=(230, 230, 230))
        d.text((10, ty(v) - 6), f"{v} m/s", fill=(0, 0, 0))
    colors = [(0, 0, 0), (220, 60, 30), (30, 120, 220), (40, 160, 60), (160, 60, 200), (230, 150, 0), (0, 170, 170)]
    for k, (name, s) in enumerate(series.items()):
        rows, a, keys = s["rows"], s["attach"], s["keys"]
        dt = 1 / 60
        pts = []
        for i in range(max(0, a - int(BEFORE * 60)), min(len(rows), a + int(AFTER * 60))):
            t = (i - a) * dt if "dt" in s else (int(rows[i]["game_ms"]) - int(rows[a]["game_ms"])) / 1000
            pts.append((tx(t), ty(speed(rows[i], keys))))
        d.line(pts, fill=colors[k % len(colors)], width=2)
        d.text((W - 260, 20 + 16 * k), name, fill=colors[k % len(colors)])
    d.text((tx(0) + 4, H - pad + 8), "web attach (t=0)", fill=(0, 0, 0))
    img.save(path)


def video(msm2: dict, gta: dict, run: str, out: Path) -> None:
    def trim(s, fps):
        v0 = max(0, s["video_frame"] - int(BEFORE * fps))
        return f"trim=start_frame={v0}:end_frame={v0 + int((BEFORE + AFTER) * fps)},setpts=PTS-STARTPTS,fps=60,scale=960:540"
    font = "fontcolor=white:fontsize=28:box=1:boxcolor=black@0.5:x=16:y=16"
    fc = (f"[0:v]{trim(msm2, 60)},drawtext=text='MSM2 high_swings Fall->Swing':{font}[l];"
          f"[1:v]{trim(gta, 60)},drawtext=text='GTA {run} fall->swing':{font}[r];[l][r]hstack=inputs=2[v]")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(msm2["video"]), "-i", str(gta["video"]),
                    "-filter_complex", fc, "-map", "[v]", "-c:v", "libx264", "-crf", "20", str(out)], check=True)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session")
    ap.add_argument("--msm2", default=str(ROOT / "data/recordings/testset/high_swings"))
    a = ap.parse_args()
    sdir = Path(a.session).resolve()
    m = msm2_side(Path(a.msm2), sdir / "msm2_high_swings.csv")
    g = gta_runs(sdir)
    res = {"msm2_high_swings": m["summary"], **{k: v["summary"] for k, v in g.items()}}
    (sdir / "fall_compare.json").write_text(json.dumps(res, indent=1))
    print(json.dumps(res, indent=1))
    plot({"MSM2 high_swings": m, **{f"GTA {k}": v for k, v in g.items()}}, sdir / "fall_speed.png")
    for run, s in g.items():
        video(m, s, run, sdir / f"fall_{run}.mp4")


if __name__ == "__main__":
    main()

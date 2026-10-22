#!/usr/bin/env python3
"""A compact clip (mp4, H.264 + AAC, 1280 x 720) of a grab trial from the session's _av.mkv, from before the press to after the throw.

  grabcam_clip.py <session dir> <video basename, e.g. heli_60_80> <out.mp4> [--csv trial_01] [--pre 1.5] [--post 4.0] [--lag 0.64]

The window is the csv's web_whip rows in the video's time (csv qpc_us against the frames csv's mono_ns, the video showing a row `lag` seconds late: grabcam_sheet.py).
"""
import argparse
import csv
import subprocess
from pathlib import Path


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session")
    ap.add_argument("video")
    ap.add_argument("out")
    ap.add_argument("--csv", default="trial_01")
    ap.add_argument("--pre", type=float, default=1.5)
    ap.add_argument("--post", type=float, default=4.0)
    ap.add_argument("--lag", type=float, default=0.64)
    a = ap.parse_args()
    s = Path(a.session)
    rows = list(csv.DictReader(open(s / f"{a.csv}.csv")))
    mono0 = int(next(csv.DictReader(open(s / f"{a.video}_frames.csv")))["mono_ns"])
    whip = [i for i, r in enumerate(rows) if r["host"] == "web_whip"]
    t = lambda i: (int(rows[i]["qpc_us"]) * 1000 - mono0) / 1e9 + a.lag  # noqa: E731
    start, end = max(t(whip[0]) - a.pre, 0.0), t(whip[-1]) + a.post
    subprocess.run(["nice", "ffmpeg", "-y", "-loglevel", "error", "-ss", f"{start:.3f}", "-t", f"{end - start:.3f}", "-i", str(s / f"{a.video}_av.mkv"), "-vf", "scale=1280:720",
                    "-c:v", "libx264", "-preset", "medium", "-crf", "24", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "128k", a.out], check=True)
    print(f"{a.out}: {start:.1f} .. {end:.1f} s of the video")


if __name__ == "__main__":
    main()

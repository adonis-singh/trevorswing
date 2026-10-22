#!/usr/bin/env python3
"""A contact sheet of a grab clip at chosen rows of the web throw.

  grabcam_sheet.py <session dir> <video basename, e.g. heli_60_80> <out.jpg> [--csv trial_01] [--every 12] [--cols 4] [--from 0] [--to 999]

The rows are those of the csv's web_whip state (row 0 = its first row); each tile is the video frame whose capture time is the row's
(csv qpc_us against the frames csv's mono_ns: one clock; the raw <video>.mkv, whose frames are the frames csv's rows, not the re-timed _av.mkv). Prints the row of every tile, left to right, top to bottom.
"""
import argparse
import bisect
import csv
import subprocess
from pathlib import Path


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session")
    ap.add_argument("video")
    ap.add_argument("out")
    ap.add_argument("--csv", default="trial_01")
    ap.add_argument("--every", type=int, default=12)
    ap.add_argument("--cols", type=int, default=4)
    ap.add_argument("--from", dest="first", type=int, default=0)
    ap.add_argument("--to", dest="last", type=int, default=10**6)
    ap.add_argument("--width", type=int, default=480)
    ap.add_argument("--lag", type=float, default=0.64, help="seconds the video shows a row late (hafter1-20261022-183109: the camera starts to move away 0.64 s later in the video than in the csv)")
    a = ap.parse_args()
    s = Path(a.session)
    rows = list(csv.DictReader(open(s / f"{a.csv}.csv")))
    frames = list(csv.DictReader(open(s / f"{a.video}_frames.csv")))
    start = next(i for i, r in enumerate(rows) if r["host"] == "web_whip")
    end = max(i for i, r in enumerate(rows) if r["host"] == "web_whip")
    monos = [int(f["mono_ns"]) for f in frames]
    mono0 = monos[0]
    picks, labels = [], []
    for k in range(a.first, min(a.last, end - start + 1), a.every):
        t = int(rows[start + k]["qpc_us"]) * 1000 - mono0 + int(a.lag * 1e9)
        # the video frame whose capture time is the nearest to t
        picks.append(min(bisect.bisect_left(monos, t + mono0), len(frames) - 1)), labels.append(k)
    sel = "+".join(f"eq(n\\,{n})" for n in picks)
    rows_n = -(-len(picks) // a.cols)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(s / f"{a.video}.mkv"), "-vf",
                    f"select='{sel}',scale={a.width}:-2,tile={a.cols}x{rows_n}", "-frames:v", "1", "-fps_mode", "passthrough", "-q:v", "3", a.out], check=True)
    print("tiles (rows after the web throw's entry):", *labels)


if __name__ == "__main__":
    main()

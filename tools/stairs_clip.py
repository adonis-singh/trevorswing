#!/usr/bin/env python3
"""Cut a stairs run (gta/harness/stairs_rec.py: stairs.mkv + stairs_frames.csv + the plugin's per-run csv) into what a viewer sees.

  stairs_clip.py SESSION_DIR RUN strip  FRAME [N=12] [OUT.png]      N consecutive 60 fps video frames from the game frame FRAME, cropped on
                                                                    the hero (a window fixed over the strip, so the body's own motion in the picture shows)
  stairs_clip.py SESSION_DIR RUN slow   FRAME0 FRAME1 [OUT.mp4]     the same frames as a quarter-speed (15 fps) clip, 2x
  stairs_clip.py SESSION_DIR RUN worst  [K=3]                       the K frames of the run with the largest pelvis height acceleration: a strip of each

A game frame is the plugin's per-frame csv row (frame); its video frame is the capture frame whose CLOCK_MONOTONIC_RAW stamp is closest to the row's
qpc_us (Wine's QueryPerformanceCounter is that clock) plus LAG_US, the display's lag behind the row.
"""
import csv
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import stairs_an as sa  # noqa: E402

LAG_US = 0  # set by `stairs_clip.py ... lag` against a run's first motion; 0 until measured
CROP = 420  # window side in pixels


def video_frames(sdir: Path):
    return [(int(r["video_frame"]), int(r["raw_ns"]) // 1000) for r in csv.DictReader(open(sdir / "stairs_frames.csv"))]


def video_frame_of(vf, qpc_us: int, lag_us: int = LAG_US) -> int:
    t = qpc_us + lag_us
    lo, hi = 0, len(vf) - 1
    while lo < hi:
        mid = (lo + hi) // 2
        if vf[mid][1] < t:
            lo = mid + 1
        else:
            hi = mid
    best = lo if lo == 0 or abs(vf[lo][1] - t) < abs(vf[lo - 1][1] - t) else lo - 1
    return vf[best][0]


def window(run: sa.Run, i0: int, i1: int):
    scr = [s for s in run.head_screen()[i0:i1 + 1] if s[0] == s[0]]
    cx = sum(s[0] for s in scr) / len(scr)
    cy = sum(s[1] for s in scr) / len(scr) + 90  # the head is above the body's middle
    x = int(min(max(cx - CROP / 2, 0), 1280 - CROP))
    y = int(min(max(cy - CROP / 2, 0), 720 - CROP))
    return x, y


def rows_of(run: sa.Run, frame: int) -> int:
    return run.frames.index(frame)


def cut(sdir: Path, run: sa.Run, frame: int, n: int):
    vf = video_frames(sdir)
    i = rows_of(run, frame)
    v0 = video_frame_of(vf, run.qpc[i])
    x, y = window(run, i, min(i + n, len(run.frames) - 1))
    return v0, x, y


def strip(sdir: Path, run: sa.Run, frame: int, n: int, out: Path):
    v0, x, y = cut(sdir, run, frame, n)
    vf = f"select='between(n\\,{v0}\\,{v0 + n - 1})',crop={CROP}:{CROP}:{x}:{y},scale=240:-1,tile={n}x1"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(sdir / "stairs.mkv"), "-vf", vf, "-frames:v", "1", str(out)], check=True)
    return v0


def slow(sdir: Path, run: sa.Run, f0: int, f1: int, out: Path):
    vf = video_frames(sdir)
    v0, x, y = cut(sdir, run, f0, f1 - f0)
    v1 = video_frame_of(vf, run.qpc[rows_of(run, f1)])
    filt = f"select='between(n\\,{v0}\\,{v1})',setpts=N*4/(60*TB),crop={CROP}:{CROP}:{x}:{y},scale={CROP * 2}:-1,fps=60"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(sdir / "stairs.mkv"), "-vf", filt, "-an", "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", str(out)], check=True)


def main():
    sdir, name, cmd = Path(sys.argv[1]), sys.argv[2], sys.argv[3]
    run = sa.Run(sdir, name)
    if cmd == "strip":
        frame, n = int(sys.argv[4]), int(sys.argv[5]) if len(sys.argv) > 5 else 12
        out = Path(sys.argv[6]) if len(sys.argv) > 6 else sdir / f"{name}_strip_{frame}.png"
        print("video frame", strip(sdir, run, frame, n, out), out)
    elif cmd == "slow":
        out = Path(sys.argv[6]) if len(sys.argv) > 6 else sdir / f"{name}_slow_{sys.argv[4]}.mp4"
        slow(sdir, run, int(sys.argv[4]), int(sys.argv[5]), out)
        print(out)
    elif cmd == "worst":
        k = int(sys.argv[4]) if len(sys.argv) > 4 else 3
        _, acc, _ = sa.series([p[2] for p in run.bone["SKEL_Pelvis"]])
        ranked = sorted(run.sel, key=lambda i: -abs(acc[i] or 0))[:k]
        for i in ranked:
            f = run.frames[max(i - 6, 0)]
            out = sdir / f"{name}_worst_{run.frames[i]}.png"
            print(f"frame {run.frames[i]} pelvis acc {acc[i]:+.4f}", "video frame", strip(sdir, run, f, 12, out), out)
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()

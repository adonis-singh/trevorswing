#!/usr/bin/env python3
"""Side by side of a stairs run: GTA's own Trevor (left) and the hosted hero (right), 60 fps, each cropped on the hero.

  stairs_sbs.py OUT.mp4 REF_SESSION REF_RUN HOST_SESSION HOST_RUN [--lead 3.0] [--labels "left" "right"] [--slow 1]

Each side runs from LEAD metres before the staircase to LEAD metres after it (the hero's y along the stairs' axis, stairs_an.SPANS), as
captured (stairs.mkv of gta/harness/stairs_rec.py; the video frame of a plugin csv row: stairs_clip.video_frame_of). The shorter side
holds its last frame. --slow N plays N times slower (4: quarter speed).
"""
import argparse
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import stairs_an as sa  # noqa: E402
import stairs_clip as sc  # noqa: E402

W, H = 640, 720


def span(run: sa.Run, lead: float):
    lo, hi = sa.SPANS[run.stair]
    a, b = (lo - lead, hi + lead)
    inside = [i for i, p in enumerate(run.pos) if a <= p[1] <= b]
    return (inside[0], inside[-1]) if inside else (0, len(run.pos) - 1)


def side(sdir: Path, run: sa.Run, lead: float):
    i0, i1 = span(run, lead)
    vf = sc.video_frames(sdir)
    v0, v1 = sc.video_frame_of(vf, run.qpc[i0]), sc.video_frame_of(vf, run.qpc[i1])
    scr = [s for s in run.head_screen()[i0:i1 + 1] if s[0] == s[0]]
    cx = sum(s[0] for s in scr) / len(scr)
    x = int(min(max(cx - W / 2, 0), 1280 - W))
    return v0, v1, x


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("ref_session")
    ap.add_argument("ref_run")
    ap.add_argument("host_session")
    ap.add_argument("host_run")
    ap.add_argument("--lead", type=float, default=3.0)
    ap.add_argument("--labels", nargs=2, default=["GTA own Trevor", "hosted MSM2 hero"])
    ap.add_argument("--slow", type=int, default=1)
    a = ap.parse_args()
    rs, hs = Path(a.ref_session), Path(a.host_session)
    r, h = sa.Run(rs, a.ref_run), sa.Run(hs, a.host_run)
    (r0, r1, rx), (h0, h1, hx) = side(rs, r, a.lead), side(hs, h, a.lead)
    n = max(r1 - r0, h1 - h0) + 1
    hold = lambda k: f"tpad=stop_mode=clone:stop_duration={(n - k) / 60.0 + 1.0:.3f}"
    label = lambda t, tag: f"drawtext=text='{t}  ({tag})':x=12:y=12:fontsize=26:fontcolor=white:box=1:boxcolor=black@0.55:boxborderw=6"
    left = f"[0:v]select='between(n\\,{r0}\\,{r1})',setpts=N/(60*TB),crop={W}:{H}:{rx}:0,{hold(r1 - r0 + 1)},trim=end_frame={n},{label(a.labels[0], a.ref_run)}[l]"
    right = f"[1:v]select='between(n\\,{h0}\\,{h1})',setpts=N/(60*TB),crop={W}:{H}:{hx}:0,{hold(h1 - h0 + 1)},trim=end_frame={n},{label(a.labels[1], a.host_run)}[r]"
    slow = f",setpts=PTS*{a.slow}" if a.slow != 1 else ""
    graph = f"{left};{right};[l][r]hstack=inputs=2{slow},fps=60[v]"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(rs / "stairs.mkv"), "-i", str(hs / "stairs.mkv"), "-filter_complex", graph, "-map", "[v]",
                    "-an", "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p", a.out], check=True)
    print(a.out, f"{n} frames, left video frames {r0}..{r1}, right {h0}..{h1}")


if __name__ == "__main__":
    main()

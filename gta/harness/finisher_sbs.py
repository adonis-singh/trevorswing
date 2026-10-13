#!/usr/bin/env python3
"""One finisher as a side by side with sound: the MSM2 take left, the host run right, the same move (docs/log/claude-finbatch.md).

  finisher_sbs.py <gta session dir> [--out FILE]      reads <session>/finisher_bar.json (finisher_bar.py check --json) for the take and move

The clip plays twice, first with MSM2's sound (the take's audio.wav), then with the host's (the session's combat.wav), as
gta/harness/audio_sbs.py does.  Video frames are picked by index from video_frames.csv / combat_frames.csv (the capture's own
tables); a frame's place in the audio is its raw clock less the audio file's start.  The MSM2 move start is placed in the video
from fight.log's "step ... frame F video=V" lines and the take's frame clock.
"""
import argparse
import csv
import json
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import finisher_bar as fb  # noqa: E402

LEAD, TAIL = 0.5, 1.5  # seconds before the move's first frame and after its last


def frames_table(path: Path) -> list:
    return [(int(r["video_frame"]), int(r["raw_ns"]) / 1000.0, int(r["source_pts_ns"]) / 1e9) for r in csv.DictReader(open(path))]


def msm2_window(take: str, move: dict, e: dict) -> tuple:
    """(first video frame, last video frame) of the take's move with the lead and tail."""
    d = fb.take_dir(take)
    steps = [(int(m.group(1)), float(m.group(2))) for m in re.finditer(r"frame (\d+) video=([\d.]+)", (d / "fight.log").read_text())]
    f, v = min(steps, key=lambda s: abs(s[0] - move["start"]))
    q = e["frames"]
    vt = v + (q[move["start"]] - q[f]) / 1e7
    tab = frames_table(d / "video_frames.csv")
    i0 = min(range(len(tab)), key=lambda i: abs(tab[i][2] - (vt - LEAD)))
    i1 = min(range(len(tab)), key=lambda i: abs(tab[i][2] - (vt + (q[move["end"]] - q[move["start"]]) / 1e7 + TAIL)))
    return i0, i1, tab


def host_window(sdir: Path, host: "fb.Host", hm: tuple) -> tuple:
    tab = frames_table(sdir / "combat_frames.csv")
    t0 = host.t[hm[0]] * 1e6 - LEAD * 1e6
    t1 = host.t[min(hm[1], len(host.t) - 1)] * 1e6 + TAIL * 1e6
    i0 = min(range(len(tab)), key=lambda i: abs(tab[i][1] - t0))
    i1 = min(range(len(tab)), key=lambda i: abs(tab[i][1] - t1))
    return i0, i1, tab


def run(cmd: list) -> None:
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session", type=Path)
    ap.add_argument("--out", type=Path)
    a = ap.parse_args()
    info = json.loads((a.session / "finisher_bar.json").read_text())
    take, k = info["take"], info["move"]
    e = fb.cached(take)
    move = fb.take_moves(e)[k]
    host = fb.Host(a.session)
    hm = host.moves()[0]
    m0, m1, mt = msm2_window(take, move, e)
    g0, g1, gt = host_window(a.session, host, hm)
    n = min(m1 - m0, g1 - g0)
    td = fb.take_dir(take)
    maud = json.loads((td / "audio.wav.json").read_text())
    gaud = json.loads((a.session / "combat.wav.json").read_text())
    m_off = (mt[m0][1] - maud["start_raw_us"]) / 1e6
    g_off = (gt[g0][1] - gaud["start_raw_us"]) / 1e6
    if m_off < 0 or g_off < 0:
        sys.exit(f"audio starts after the first frame (MSM2 {m_off:.3f} s, host {g_off:.3f} s)")
    out = a.out or a.session / "finisher_sbs.mp4"
    tmp = out.parent / (out.stem + "_parts")
    tmp.mkdir(exist_ok=True)
    fps = 60
    dur = n / fps

    def seg(path: Path, a0: int, name: str) -> Path:
        o = tmp / name
        run(["ffmpeg", "-y", "-i", str(path), "-vf", f"select='between(n,{a0},{a0 + n - 1})',setpts=N/{fps}/TB,scale=640:360,setsar=1",
             "-r", str(fps), "-an", "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", str(o)])
        return o

    left = seg(td / "video.mkv", m0, "left.mp4")
    right = seg(a.session / "combat.mkv", g0, "right.mp4")
    sbs = tmp / "sbs.mp4"
    run(["ffmpeg", "-y", "-i", str(left), "-i", str(right), "-filter_complex",
         "[0:v]drawtext=text='MSM2':x=8:y=8:fontsize=20:fontcolor=white:box=1:boxcolor=black@0.5[l];"
         "[1:v]drawtext=text='GTA host':x=8:y=8:fontsize=20:fontcolor=white:box=1:boxcolor=black@0.5[r];[l][r]hstack",
         "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", str(sbs)])
    parts = []
    for name, wav, off in (("m", td / "audio.wav", m_off), ("g", a.session / "combat.wav", g_off)):
        o = tmp / f"{name}.mp4"
        run(["ffmpeg", "-y", "-i", str(sbs), "-ss", f"{off:.3f}", "-t", f"{dur:.3f}", "-i", str(wav), "-map", "0:v", "-map", "1:a",
             "-c:v", "copy", "-c:a", "aac", "-shortest", str(o)])
        parts.append(o)
    lst = tmp / "list.txt"
    lst.write_text("".join(f"file '{p.resolve()}'\n" for p in parts))
    run(["ffmpeg", "-y", "-f", "concat", "-safe", "0", "-i", str(lst), "-c", "copy", str(out)])
    print(f"{out}: {dur:.1f} s twice (MSM2's sound, then the host's); MSM2 {take} move {k} {move['name']} video frames {m0}..{m0 + n}, host frames {g0}..{g0 + n}")


if __name__ == "__main__":
    main()

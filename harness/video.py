#!/usr/bin/env python3
"""Video of a recorded session (`msm2.py record --video`) and its mapping to recording frames.

  video.py map <session dir>         rewrite video_map.csv from video_frames.csv, session.json and rec.bin
  video.py calibrate <session dir>   measure the display latency from the pad script's first camera turn

Files in the session directory:
  video.mp4          H.264 1280x720, one video frame per composited gamescope frame (~60 fps, variable)
  video_frames.csv   video_frame,mono_ns: CLOCK_MONOTONIC arrival time of each video frame (capture.py);
                     newer captures append raw_ns and mono_after_ns, bracketing the RAW clock read.
  video_map.csv      video_frame,qpc,frame,script_frame: the game frame each video frame shows
                     (frame = recording frame index, script_frame = frame - script_start_frame; empty
                     when the video frame is outside the recording)
session.json "video": {"clock_sync": [...], "latency_ms": ..., "frames": n, "fps": ...}

Clock: Wine's QueryPerformanceCounter counts 100 ns units with an offset (~575 ms) from CLOCK_MONOTONIC
and a small rate difference (~15 ppm). Both are measured before and after the recording with the hook's
`qpc` command (sample with the smallest round trip) and interpolated linearly. A game frame's image reaches the capture LATENCY_MS after its FRAME record (the
XInputGetState poll at the start of the frame); `calibrate` measures it.
"""
import csv
import json
import sys
from pathlib import Path

import recording

LATENCY_MS = 18.4  # median of calibrate() over 8 sessions (13.3..29.8 ms); see docs/log/msm2-harness.md


def clock_sync(ctl, n=9):
    """[mono_ns, qpc, rtt_ns] of the sample with the smallest round trip to the hook's `qpc` command."""
    import time
    best = None
    for _ in range(n):
        t0 = time.monotonic_ns()
        q = int(ctl.cmd("qpc"))
        t1 = time.monotonic_ns()
        if best is None or t1 - t0 < best[2]:
            best = [(t0 + t1) // 2, q, t1 - t0]
    return best


def mono_to_qpc(syncs):
    """CLOCK_MONOTONIC ns -> QPC, linear through the sync samples taken before and after the recording
    (the two clocks drift by ~15 ppm: 0.85 ms over 58 s in dev/high_swings)."""
    (m0, q0, _), (m1, q1, _) = syncs[0], syncs[-1]
    rate = (q1 - q0) / (m1 - m0)
    return lambda m: q0 + (m - m0) * rate


def video_frames(sdir):
    with open(Path(sdir) / "video_frames.csv") as f:
        return [(int(r["video_frame"]), int(r["mono_ns"])) for r in csv.DictReader(f)]


def build_map(sdir, latency_ms):
    """[(video_frame, capture qpc, frame index or None)]: the last recording frame whose FRAME record is
    at least latency_ms (minus half a frame) before the video frame arrived."""
    import bisect
    sdir = Path(sdir)
    meta = json.loads((sdir / "session.json").read_text())
    to_qpc = mono_to_qpc(meta["video"]["clock_sync"])
    frames = recording.scan(sdir)["frames"]
    qpcs = [q for _, q in frames]
    lat = (latency_ms - 8.3) * 1e4
    out = []
    for v, mono in video_frames(sdir):
        cq = round(to_qpc(mono))
        k = bisect.bisect_right(qpcs, cq - lat) - 1
        inside = 0 <= k and cq - lat <= qpcs[-1] + 17e4
        out.append((v, cq, frames[k][0] if inside else None))
    return out


def write_map(sdir, latency_ms):
    sdir = Path(sdir)
    meta = json.loads((sdir / "session.json").read_text())
    start = meta["script_start_frame"]
    rows = build_map(sdir, latency_ms)
    with open(sdir / "video_map.csv", "w") as f:
        f.write("video_frame,qpc,frame,script_frame\n")
        for v, q, fr in rows:
            f.write(f"{v},{q},{'' if fr is None else fr},{'' if fr is None else fr - start}\n")
    meta["video"]["latency_ms"] = latency_ms
    script_rows = {fr - start for _, _, fr in rows if fr is not None and fr >= start}
    missing = sorted(set(range(min(script_rows), max(script_rows) + 1)) - script_rows) if script_rows else []
    meta["video"]["mapping"] = {
        "method": "capture_arrival_minus_latency_half_frame",
        "half_frame_ms": 8.3,
        "script_span": [min(script_rows), max(script_rows)] if script_rows else None,
        "mapped_script_rows": len(script_rows),
        "missing_inside_span": missing,
    }
    print(f"video map: {len(script_rows)} script rows, {len(missing)} gaps inside mapped span")
    (sdir / "session.json").write_text(json.dumps(meta, indent=2) + "\n")
    return rows


def read_map(sdir):
    """{video_frame: script_frame} for video frames inside the recording."""
    with open(Path(sdir) / "video_map.csv") as f:
        return {int(r["video_frame"]): int(r["script_frame"]) for r in csv.DictReader(f) if r["frame"]}


def decode_gray(path, w=160, h=90):
    """All frames of a video as a (n, h, w) uint8 array (grayscale, downscaled), in decode order."""
    import subprocess
    import numpy as np
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-fps_mode", "passthrough",
                          "-vf", f"scale={w}:{h}", "-f", "rawvideo", "-pix_fmt", "gray", "-"],
                         check=True, capture_output=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, h, w)


def calibrate(sdir):
    """Display latency in ms from the onset of the first camera turn (a pad line with rx != 0 after idle
    lines): the first video frame whose image moves much more than during the idle frames before it."""
    import numpy as np
    sdir = Path(sdir)
    meta = json.loads((sdir / "session.json").read_text())
    to_qpc = mono_to_qpc(meta["video"]["clock_sync"])
    turn = next((p.frame for p in recording.load(str(sdir), set()).pads if p.source and p.rx), None)
    if turn is None:
        raise ValueError("pad script has no camera turn")
    # The camera consumes the stick one frame late: in dev/high_swings the pad record has rx on frame N, but
    # HeroCameraManager (cam_update post) first changes on N+1. So the first turned image is frame N+1's.
    turn_frame = turn + 1
    fq = dict(recording.scan(sdir)["frames"])
    t_turn = fq[turn_frame]
    vq = [to_qpc(m) for _, m in video_frames(sdir)]
    g = decode_gray(sdir / "video.mp4").astype(np.int16)
    assert len(g) == len(vq), f"{len(g)} decoded frames vs {len(vq)} timestamps"
    diff = np.abs(np.diff(g, axis=0)).mean(axis=(1, 2))  # diff[i]: frame i+1 vs i
    before = [i for i, q in enumerate(vq[1:]) if t_turn - 4e6 < q < t_turn]
    base = np.median(diff[before])
    assert base < 1.0, f"{sdir.name}: the image is not still before the turn (median difference {base:.2f})"
    after = [i for i, q in enumerate(vq[1:]) if t_turn <= q < t_turn + 3e6]
    onset = next(i for i in after if diff[i] > max(4 * base, base + 2))
    lat = (vq[onset + 1] - t_turn) / 1e4
    script_start = meta["script_start_frame"]
    print(f"{sdir.name}: turn at script frame {turn_frame - script_start}, idle diff {base:.2f}, onset video frame {onset + 1} "
          f"(diff {diff[onset]:.2f}), latency {lat:.1f} ms")
    return lat


def main():
    cmd, sdir = sys.argv[1], sys.argv[2]
    if cmd == "map":
        rows = write_map(sdir, LATENCY_MS)
        print(f"{sdir}: {sum(r[2] is not None for r in rows)}/{len(rows)} video frames inside the recording")
    elif cmd == "calibrate":
        calibrate(sdir)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()

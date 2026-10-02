#!/usr/bin/env python3
"""Write pad_ms into a session json (harness/testset/<name>.json): the ms of game time the hook holds each line of
the session's pad script (harness/hook/src/pad.cpp). For a new or rewritten pad; after an edit of a few lines,
edit their pad_ms entries instead, so the other lines keep the timing their takes were checked with.

  pad_ms.py SESSION_JSON FPS     each line's <frames> at FPS frames per second of game time (the test set's
                                 sessions ran at 20-40)
"""
import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent


def write(cfg_path, cfg, ms):
    cfg["pad_ms"] = "pad_ms"
    cfg_path.write_text(json.dumps(cfg, indent=2).replace('"pad_ms": "pad_ms"', f'"pad_ms": {json.dumps(ms)}') + "\n")


def main():
    cfg_path, fps = Path(sys.argv[1]), float(sys.argv[2])
    cfg = json.loads(cfg_path.read_text())
    frames = [int(l[0]) for l in (l.split("#", 1)[0].split() for l in (REPO / cfg["pad"]).read_text().splitlines()) if l]
    ends = [round(sum(frames[:i]) * 1000 / fps) for i in range(len(frames) + 1)]
    write(cfg_path, cfg, [b - a for a, b in zip(ends, ends[1:])])
    print(f"{cfg_path.name}: {len(frames)} lines, {ends[-1] / 1000:.2f} s game time")


if __name__ == "__main__":
    main()

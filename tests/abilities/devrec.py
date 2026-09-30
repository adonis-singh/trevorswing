#!/usr/bin/env python3
"""Dev recordings for the port-abilities workstream (MSM2 lock owner `port-abilities`).

  devrec.py record <name> <pad> <spec>... [--save S] [--hero H] [--video]
      waits for the MSM2 lock (FIFO queue), msm2.record into data/recordings/dev/port-abilities-<name>,
      stops the game and releases the lock
"""
import os
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "harness"))
import msm2  # noqa: E402

OWNER = "port-abilities"


def locked(fn):
    while not msm2.try_lock(OWNER):
        time.sleep(60)
    os.environ["MSM2_OWNER"] = OWNER
    try:
        for _ in range(60):  # the previous holder's tmux session can outlive its lock by a few seconds
            if not msm2.session_exists():
                break
            time.sleep(5)
        return fn()
    finally:
        if msm2.game_started():
            msm2.stop()
        msm2.unlock()


def main():
    a = sys.argv[1:]
    if not a or a[0] != "record":
        sys.exit(__doc__)
    opts = {"--save": "midtown", "--hero": "miles"}
    for k in list(opts):
        if k in a:
            i = a.index(k)
            opts[k] = a[i + 1]
            del a[i:i + 2]
    video = "--video" in a
    if video:
        a.remove("--video")
    name, pad, specs = a[1], a[2], a[3:]
    locked(lambda: msm2.record(f"dev/port-abilities-{name}", opts["--save"], Path(pad), [Path(s) for s in specs],
                               None, opts["--hero"], video))


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Dev recordings for the port-state workstream (MSM2 lock owner `port-state`).

  devrec.py probe <spec> <pad> [save]     boot, load a spec of count-only hooks, play the pad, print calls
                                          per frame for every hook (no recording)
  devrec.py record <name> <pad> <spec>... [--save S]
                                          msm2.record into data/recordings/dev/port-state-<name>
"""
import os
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "harness"))
import msm2  # noqa: E402

OWNER = os.environ.get("DEVREC_OWNER", "port-state")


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


def probe(spec, pad, save="midtown"):
    from ctl import Ctl, winpath

    def run():
        msm2.boot(save)
        c = Ctl()
        c.cmd(f"load {winpath(spec)}")
        f0 = int(c.cmd("frame"))
        before = dict(kv.split("=") for kv in c.cmd("stats").split(" | ")[1:])
        n, start = map(int, c.cmd(f"script {winpath(pad)}").split()[1:])
        c.cmd("wait_script")
        f1 = int(c.cmd("frame"))
        after = dict(kv.split("=") for kv in c.cmd("stats").split(" | ")[1:])
        frames = f1 - f0
        print(f"{frames} frames")
        rows = sorted(((int(after[k]) - int(before[k])) / frames, k) for k in after)
        for per, k in rows:
            print(f"{per:12.2f} {k}")
    locked(run)


def record(name, pad, specs, save="midtown"):
    locked(lambda: msm2.record(f"dev/port-state-{name}", save, Path(pad), [Path(s) for s in specs], None, "miles"))


def main():
    a = sys.argv[1:]
    if a[0] == "probe":
        probe(*a[1:])
    elif a[0] == "record":
        save = "midtown"
        if "--save" in a:
            i = a.index("--save")
            save = a[i + 1]
            del a[i:i + 2]
        record(a[1], a[2], a[3:], save)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()

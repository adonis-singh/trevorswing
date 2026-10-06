#!/usr/bin/env python3
"""Records the MSM2 references of gta/harness/msm2limits.py at MSM2's normal frame rate.

  MSM2_OWNER=<you> [MSM2_INSTANCE=msm2b] record_limits.py [SESSION ...] [--take N]

Each SESSION (default: every harness/testset/*.json and harness/limits/*.json, the takes made only for the limits:
camera turns in states no test-set session turns the camera in) is played with its save, pad, hero and stall into
data/recordings/limits/<SESSION>[_<N>] with only testset/frame.spec, testset/state.spec and limits.spec (the test set's
union runs MSM2 at ~15 fps; per-frame limits from it are a different frame rate than the renders). A finished take
(session.json present) is kept. The lock is taken and released per take, like record_testset.py.
"""
import argparse
import json
import os
import shutil
import time
from pathlib import Path

import msm2

SESSIONS = (msm2.REPO / "harness/testset", msm2.REPO / "harness/limits")
SPECS = [msm2.REPO / "harness/hook/specs/testset/frame.spec", msm2.REPO / "harness/hook/specs/testset/state.spec",
         msm2.REPO / "harness/hook/specs/limits.spec"]
OUT = msm2.RECORDINGS / "limits"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("sessions", nargs="*")
    ap.add_argument("--take", type=int)
    a = ap.parse_args()
    owner = os.environ["MSM2_OWNER"]
    for name in a.sessions or sorted(p.stem for d in SESSIONS for p in d.glob("*.json")):
        cfg = json.loads(next(d / f"{name}.json" for d in SESSIONS if (d / f"{name}.json").exists()).read_text())
        out = f"limits/{name}" + (f"_{a.take}" if a.take else "")
        if (msm2.RECORDINGS / out / "session.json").exists():
            print(f"{out}: recorded")
            continue
        shutil.rmtree(msm2.RECORDINGS / out, ignore_errors=True)  # a take that died before its session.json
        while not msm2.try_lock(owner, second=True):
            time.sleep(30)
        try:
            meta = msm2.record(out, cfg["save"], msm2.REPO / cfg["pad"], cfg["pad_ms"], SPECS, cfg.get("stall"),
                               cfg["hero"])
        finally:
            if msm2.game_started():
                msm2.stop()
            msm2.unlock()
        print(f"{out}: {meta['frames']} frames", flush=True)


if __name__ == "__main__":
    main()

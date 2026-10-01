#!/usr/bin/env python3
"""Clip phases of the player's tag synchronizer targets: GTA (mvsync recording) against the evaluator.

  mvsync_cmp.py <session> [tolerance]

Runs `MV_DEBUG=1 gta_mv_network trace` on gta/<session> and pairs each GTA target of the player's syncs at frame F
(gta-re/mvsync_rec.py) with the evaluator's targets of the same clip in update F-1 (the update fed by frame F-1's
parameters runs in GTA's frame F). Phases are compared before the synchronizer moves the clips. Prints per frame
the GTA targets whose closest evaluator phase is more than `tolerance` (default 1e-4) away, then a summary.
"""
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


def ours(session):
    # Debug blocks (stderr) of update f come before update f's trace line (stdout), so both go through one pipe.
    merged = subprocess.run(f"stdbuf -o0 data/build-gtare/tests/gta/gta_mv_network data/recordings trace gta/{session} "
                            f"0 {1 << 40} 2>&1", shell=True, cwd=REPO, env={"MV_DEBUG": "1", "PATH": "/usr/bin:/bin"},
                            capture_output=True, text=True).stdout
    by = defaultdict(lambda: defaultdict(list))  # update -> clip hash -> phases
    pending = []
    for l in merged.splitlines():
        m = re.match(r"(\d+) ", l)
        if m:
            for h, ph in pending:
                by[int(m[1])][h].append(ph)
            pending = []
            continue
        m = re.match(r"  ([0-9a-f]{8}) ph=(\S+)", l)
        if m:
            pending.append((m[1], float(m[2])))
    return by


def gta(session):
    out = subprocess.run([sys.executable, "gta-re/mvsync_rec.py", session], cwd=REPO, capture_output=True,
                         text=True, check=True).stdout
    by = defaultdict(list)  # frame -> (clip hash, name, pre phase)
    f = None
    for l in out.splitlines():
        m = re.match(r"(\d+) sync", l)
        if m:
            f = int(m[1])
            continue
        # Immutable targets were moved by an earlier synchronizer of the frame; they repeat its result.
        m = re.match(r"  ([0-9a-f]{8}) (\S+)\s+ph (\S+)->\S+ d \S+ w=\S+ (\S*)->", l)
        if m and "I" not in m[4]:
            by[f].append((m[1], m[2], float(m[3])))
    return by


def main():
    session = sys.argv[1]
    tol = float(sys.argv[2]) if len(sys.argv) > 2 else 1e-4
    o, g = ours(session), gta(session)
    n = bad = missing = 0
    for f in sorted(g):
        lines = []
        for h, name, ph in g[f]:
            n += 1
            cand = o.get(f - 1, {}).get(h)
            if not cand:
                missing += 1
                lines.append(f"  {name:28} gta {ph:.5f} ours -")
                continue
            d = min(abs(ph - x) for x in cand)
            if d > tol:
                bad += 1
                lines.append(f"  {name:28} gta {ph:.5f} ours {' '.join(f'{x:.5f}' for x in cand)}")
        if lines:
            print(f)
            print("\n".join(lines))
    print(f"{session}: {n} GTA targets, {bad} off by > {tol:g}, {missing} without an evaluator target")


main()

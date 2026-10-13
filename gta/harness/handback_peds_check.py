#!/usr/bin/env python3
"""A failure in the middle of a fight hands the peds MSM2 was driving back to GTA (crash safety, docs/log/claude-robust.md): spawns peds in front of Trevor, hits them (X, one_hit 0 so they
react instead of dying), injects a failure (`inject <kind>`, default throw) while their reactions run, and checks 4 s later that every ped that was frozen / taken is neither frozen
the time scale is 1 and Trevor is controllable. Needs a booted game with the caller's lock, Trevor on foot in MSM2 mode. Exit 1 on any failed check."""
import math
import sys
import time
from pathlib import Path

import gtactl as g

KIND = sys.argv[1] if len(sys.argv) > 1 else "throw"
PAD = Path(__file__).resolve().parents[2] / "data/scratch/claude-robust/handback_peds.pad"


def main() -> int:
    g.send("play 1")
    g.send("god 1")
    g.send("one_hit 0")
    g.send("maxwanted 0")
    for row in g.send("peds 60").split(";"):
        if row.split(":")[0].isdigit():
            g.send(f"delete {row.split(':')[0]}")
    for _ in range(40):
        if g.parse(g.send("swing")).get("active") == "1":
            break
        time.sleep(0.5)
    st = g.parse(g.send("state"))
    x, y, z = map(float, st["pos"].split(","))
    h = math.radians(float(st["heading"]))
    fx, fy = -math.sin(h), math.cos(h)
    peds = []
    for i in range(3):
        side = (i - 1) * 1.2
        peds.append(g.parse(g.send(f"spawn_ped a_m_y_skater_01 {x + fx * 1.6 - fy * side:.2f} {y + fy * 1.6 + fx * side:.2f} {z:.2f} {(float(st['heading']) + 180) % 360:.1f}", 60))["ped"])
    PAD.parent.mkdir(parents=True, exist_ok=True)
    PAD.write_text("# frames buttons lt rt lx ly rx ry\n30 - 0 0 0 0 0 0\n4 X 0 0 0 0 0 0\n20 - 0 0 0 0 0 0\n4 X 0 0 0 0 0 0\n200 - 0 0 0 0 0 0\n")
    since = g.out_size()
    cid = g.post(f"padscript {PAD}")
    time.sleep(1.1)  # the first hit's reaction is running (30 frames idle + the press + ~0.3 s)
    taken = lambda: int(g.parse(g.send("swing")).get("taken", "-1"))
    held = taken()
    g.send(f"inject {KIND}")
    time.sleep(4.0)
    bad = 0

    def check(ok: bool, what: str) -> None:
        nonlocal bad
        print(("ok   " if ok else "FAIL ") + what)
        bad += not ok

    lines, _ = g.out_lines(since)
    check(any("fatal_handback" in ln for ln in lines), "the failure was handed back (evt fatal_handback)")
    check(held > 0, f"MSM2 drove {held} peds when the failure came")
    check(taken() == 0, f"no ped is MSM2's after it (taken={taken()})")
    st = g.parse(g.send("state"))
    check(g.parse(g.send("swing")).get("active") == "1" or st.get("control") == "1" and st.get("ragdoll") == "0", f"Trevor controllable (control={st.get('control')} hosted again or control on; ragdoll={st.get('ragdoll')})")
    try:
        g.wait_event("padscript_done", since, 60)
    except Exception:
        pass
    for p in peds:
        g.send(f"delete {p}")
    g.send("one_hit 1")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

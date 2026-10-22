#!/usr/bin/env python3
"""Body-to-body clearance of the carried ped against the hero, from a session's <name>_pedbones.csv (main.cpp: the ped's bone tags then the hero's, h_*).

  body_clearance.py SESSION_DIR [--trial 1] [--state web_whip] [--csv out.csv]
  body_clearance.py --ctl                      (the live combat*.csv in the control directory)

Each body is capsules between the logged bones (CAPSULES below, the same radii as msm2host/bodyclear.h: metres); the clearance of a frame is the smallest gap between any capsule of the
ped and any of the hero's (negative: the surfaces overlap, by that depth). Also the per-frame step of the ped's pelvis. Prints the frames of the host state (default web_whip) where the clearance
is under --min, the worst frame, and the largest step. A person that never visibly goes through him has a clearance of at least 0 m on every frame (docs/log/claude-airbody.md).
"""
import argparse
import csv
import math
import sys
from pathlib import Path

import numpy as np

# (from, to, radius): a capsule over the segment between two logged bones. The torso's are the widest; the head is the segment neck-head with the skull's radius at the far end (a
# sphere at the head bone).
CAPSULES = [
    ("pelvis", "spine0", 0.17), ("spine0", "chest", 0.18), ("chest", "neck", 0.15), ("neck", "head", 0.10), ("head", "head_top", 0.12),
    ("chest", "r_clav", 0.08), ("r_clav", "r_upper", 0.07), ("r_upper", "r_fore", 0.06), ("r_fore", "r_hand", 0.05), ("r_hand", "r_hand_tip", 0.05),
    ("chest", "l_clav", 0.08), ("l_clav", "l_upper", 0.07), ("l_upper", "l_fore", 0.06), ("l_fore", "l_hand", 0.05), ("l_hand", "l_hand_tip", 0.05),
    ("pelvis", "r_thigh", 0.11), ("r_thigh", "r_calf", 0.10), ("r_calf", "r_foot", 0.07), ("r_foot", "r_toe", 0.06),
    ("pelvis", "l_thigh", 0.11), ("l_thigh", "l_calf", 0.10), ("l_calf", "l_foot", 0.07), ("l_foot", "l_toe", 0.06),
]
NAMES = ["pelvis", "chest", "head", "r_upper", "r_fore", "r_hand", "l_upper", "l_fore", "l_hand", "neck", "r_clav", "l_clav", "spine0", "r_thigh", "r_calf", "r_foot", "r_toe", "l_thigh", "l_calf", "l_foot", "l_toe"]


def segment_distance(p0, p1, q0, q1):
    """The smallest distance between segments p0-p1 and q0-q1 (Ericson, Real-Time Collision Detection 5.1.9)."""
    d1, d2, r = p1 - p0, q1 - q0, p0 - q0
    a, e, f = d1 @ d1, d2 @ d2, d2 @ r
    eps = 1e-9
    if a <= eps and e <= eps:
        return float(np.linalg.norm(r))
    if a <= eps:
        s, t = 0.0, min(max(f / e, 0.0), 1.0)
    else:
        c = d1 @ r
        if e <= eps:
            t, s = 0.0, min(max(-c / a, 0.0), 1.0)
        else:
            b = d1 @ d2
            den = a * e - b * b
            s = min(max((b * f - c * e) / den, 0.0), 1.0) if den > eps else 0.0
            t = (b * s + f) / e
            if t < 0.0:
                t, s = 0.0, min(max(-c / a, 0.0), 1.0)
            elif t > 1.0:
                t, s = 1.0, min(max((b - c) / a, 0.0), 1.0)
    return float(np.linalg.norm((p0 + d1 * s) - (q0 + d2 * t)))


def extend(a, b, by):
    d = b - a
    n = float(np.linalg.norm(d))
    return b + d * (by / n) if n > 1e-5 else b


def bones(row, prefix):
    out = {n: np.array([float(row[f"{prefix}{n}_{c}"]) for c in "xyz"]) for n in NAMES}
    out["head_top"] = extend(out["neck"], out["head"], 0.20)  # bodyclear.h: kHeadTop, kHandTip
    out["r_hand_tip"] = extend(out["r_fore"], out["r_hand"], 0.15)
    out["l_hand_tip"] = extend(out["l_fore"], out["l_hand"], 0.15)
    return out


def clearance(ped, hero):
    """(smallest gap in metres between the two bodies' capsule surfaces, the pair of capsules, the ped's side name, the hero's)."""
    best = (1e9, None, None)
    for a0, a1, ar in CAPSULES:
        for b0, b1, br in CAPSULES:
            gap = segment_distance(ped[a0], ped[a1], hero[b0], hero[b1]) - ar - br
            if gap < best[0]:
                best = (gap, f"{a0}-{a1}", f"{b0}-{b1}")
    return best


def analyse(rows, host_rows, state, limit=0.0):
    """Per frame of `state`: (frame, clearance, ped capsule, hero capsule, ped pelvis step)."""
    host = {int(r["frame"]): r["host"] for r in host_rows}
    out = []
    prev = None
    for r in rows:
        f = int(r["frame"])
        ped, hero = bones(r, ""), bones(r, "h_")
        step = 0.0 if prev is None or f - prev[0] != 1 else float(np.linalg.norm(ped["pelvis"] - prev[1]))
        prev = (f, ped["pelvis"])
        if state and host.get(f) != state:
            continue
        gap, pc, hc = clearance(ped, hero)
        out.append((f, gap, pc, hc, step))
    return out


def summary(res, limit=0.0):
    if not res:
        return "no frames"
    worst = min(res, key=lambda x: x[1])
    under = [x for x in res if x[1] < limit]
    return (f"{len(res)} frames; clearance under {limit:g} m on {len(under)}; worst {worst[1]:+.2f} m at frame {worst[0]} ({worst[2]} against the hero's {worst[3]}); "
            f"largest step of the ped's pelvis {max(x[4] for x in res):.2f} m")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("session", nargs="?")
    ap.add_argument("--trial", type=int, default=1)
    ap.add_argument("--state", default="web_whip")
    ap.add_argument("--min", type=float, default=0.0)
    ap.add_argument("--csv")
    ap.add_argument("--ctl", action="store_true")
    a = ap.parse_args()
    if a.ctl:
        import gtactl as g
        d, pre = Path(g.CTL), "combat"
        ped_f, host_f = d / "combat_pedbones.csv", d / "combat.csv"
    else:
        d = Path(a.session)
        ped_f, host_f = d / f"trial_{a.trial:02d}_pedbones.csv", d / f"trial_{a.trial:02d}.csv"
    rows = list(csv.DictReader(open(ped_f)))
    if "h_pelvis_x" not in rows[0]:
        sys.exit(f"{ped_f} has no hero columns (h_*): a plugin from before the body log")
    res = analyse(rows, list(csv.DictReader(open(host_f))), a.state, a.min)
    print(f"BODIES {d.name} {a.state}: {summary(res, a.min)}")
    if a.csv:
        with open(a.csv, "w") as fh:
            fh.write("frame,clearance,ped_capsule,hero_capsule,pelvis_step\n")
            for f, gap, pc, hc, st in res:
                fh.write(f"{f},{gap:.3f},{pc},{hc},{st:.3f}\n")


if __name__ == "__main__":
    main()

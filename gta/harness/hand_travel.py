#!/usr/bin/env python3
"""How far the firing hand travels per web-shooter tap, from a combat_check.py session's combat.csv / combat_bones.csv.

  hand_travel.py SESSION_DIR [--window 0.65]

Per RB press (a rising edge of the buttons column's bit 512) the hand of the tap (R L R ...: the host starts a burst with
the right hand and alternates) is followed from the Firing entry (press + 6 frames) for --window seconds as a position in the chest's frame
(SKEL_Spine3: the body turning does not count): its travel (the largest distance from its position at the entry), how
far it is from there at the end of the window (return), and the largest step between two frames. A tap whose hand
travels more than TRAVEL_MIN, comes back to within half of its travel and never steps more than STEP_MAX in a frame
passes: the arm moves through the shot instead of snapping.
"""
import argparse
import csv
import json
import math
import sys
from pathlib import Path

from feelcheck import euler_matrix

ROOT = Path(__file__).resolve().parents[2]
SKELETON = ROOT / "data/anim/gta_skeleton_player_two.json"
RB = 512
ENTRY_ROWS = 6  # the Firing state's entry (and the fire animation's request) is the press's frame + 6
TRAVEL_MIN, STEP_MAX = 0.15, 0.10  # metres (the task: more than 0.15 m and back, no frame step over 0.10 m)


def bone_index() -> dict[str, int]:
    return {b["name"]: b["index"] for b in json.loads(SKELETON.read_text())["bones"]}


def load(session: Path) -> tuple[list[dict], dict[int, list[float]]]:
    rows = list(csv.DictReader(open(session / "combat.csv")))
    with open(session / "combat_bones.csv") as f:
        r = csv.reader(f)
        next(r)
        bones = {int(row[0]): [float(x) for x in row[1:]] for row in r}
    return rows, bones


def relative(bones: dict[int, list[float]], frame: int, idx: dict[str, int], name: str) -> tuple[float, float, float]:
    v = bones[frame]
    h, c = v[idx[name] * 6:idx[name] * 6 + 3], v[idx["SKEL_Spine3"] * 6:idx["SKEL_Spine3"] * 6 + 6]
    m = euler_matrix(c[3], c[4], c[5])
    d = [h[i] - c[i] for i in range(3)]
    return tuple(sum(m[j][i] * d[j] for j in range(3)) for i in range(3))  # the chest frame: m^T d


def taps(session: Path, window: float) -> list[dict]:
    rows, bones = load(session)
    idx = bone_index()
    out, prev = [], 0
    for i, row in enumerate(rows):
        down = int(row["buttons"]) & RB
        if down and not prev:
            hand = "SKEL_R_Hand" if len(out) % 2 == 0 else "SKEL_L_Hand"
            start = rows[min(i + ENTRY_ROWS, len(rows) - 1)]
            t0 = int(start["game_ms"])
            frames = [int(r["frame"]) for r in rows[i + ENTRY_ROWS:] if int(r["game_ms"]) - t0 <= window * 1000 and int(r["frame"]) in bones]
            pos = [relative(bones, f, idx, hand) for f in frames]
            dist = [math.dist(p, pos[0]) for p in pos]
            steps = [math.dist(a, b) for a, b in zip(pos, pos[1:])]
            out.append({"tap": len(out) + 1, "hand": hand[5], "frame": int(row["frame"]), "travel": max(dist), "ret": dist[-1],
                        "step": max(steps, default=0.0), "fire_anim": rows[i + 8]["fire_anim"] if i + 8 < len(rows) else "-"})
        prev = down
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("session")
    ap.add_argument("--window", type=float, default=0.65)
    a = ap.parse_args()
    ok = True
    t = taps(Path(a.session), a.window)
    for x in t:
        good = x["travel"] > TRAVEL_MIN and x["ret"] < x["travel"] / 2 and x["step"] <= STEP_MAX
        ok &= good
        print(f"tap {x['tap']} hand {x['hand']} frame {x['frame']}: travel {x['travel']:.3f} m, return {x['ret']:.3f} m, "
              f"max frame step {x['step']:.3f} m, fire_anim at press+8 {x['fire_anim']}  {'ok' if good else 'FAIL'}")
    return 0 if ok and t else 1


if __name__ == "__main__":
    sys.exit(main())

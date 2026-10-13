#!/usr/bin/env python3
"""How far the firing hand travels per web-shooter tap, from a combat_check.py session's combat.csv / combat_bones.csv.

  hand_travel.py SESSION_DIR [--window 0.65] [--baseline SESSION_DIR]

Per RB press (a rising edge of the buttons column's bit 512) the hand whose fire animation starts on the graph (the fire_anim
column) is followed from the Firing entry (press + 6 frames) for --window seconds as a position in the chest's frame
(SKEL_Spine3: the body turning does not count): its travel (the largest distance from its position at the entry), how far it is
from there at the end of the window (return), and the largest step between two frames. A tap whose hand travels more than
TRAVEL_MIN and comes back to within half of its travel passes; a frame step over STEP_MAX is reported (MSM2's own fire animation
returns the hand 0.2 m per 30 fps keyframe, so a step above it can be the animation's).
With --baseline (a session of the same recipe before the change) the motion the body makes anyway (the aim hold's entry, a jump) is
taken out: `added` is the largest distance, over the window, between the hand and where the baseline's hand was at the same row
after the press.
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
TRAVEL_MIN, STEP_MAX = 0.15, 0.10  # metres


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


def tokens(fire_anim: str) -> dict[str, float]:
    """The status word fire_anim (R0.17@0.040;L1.00@0.310|R0.150 or -: the graph's instances with weight@phase, then the overlays' weights): {hand letter: the instance's weight}."""
    graph = fire_anim.split("|")[0]
    return {} if graph == "-" else {t[0]: float(t[1:].split("@")[0]) for t in graph.split(";")}


def firing_hand(rows: list[dict], i: int, last: str) -> tuple[str, bool]:
    """The hand whose fire animation starts within 24 rows of the press at row i (a letter that was not in the row before, or
    whose weight rose), and whether one did; `last` (the previous tap's hand) when none did."""
    for j in range(i, min(i + 24, len(rows))):
        before, now = tokens(rows[j - 1]["fire_anim"]), tokens(rows[j]["fire_anim"])
        for hand, w in now.items():
            if hand not in before or w > before[hand] + 1e-6:
                return hand, True
    return last, False


def series(session: Path, window: float, hands: list[str] | None = None) -> list[dict]:
    """Per press: its frame, the hand, and the hand's chest-frame position on every row of the window (`hands`: the hand of each
    press, instead of the one whose fire animation starts)."""
    rows, bones = load(session)
    idx = bone_index()
    out, prev = [], 0
    for i, row in enumerate(rows):
        down = int(row["buttons"]) & RB
        if down and not prev:
            letter, started = firing_hand(rows, i, out[-1]["hand"] if out else "R")
            if hands and len(out) < len(hands):
                letter = hands[len(out)]
            t0 = int(rows[min(i + ENTRY_ROWS, len(rows) - 1)]["game_ms"])
            win = [r for r in rows[i + ENTRY_ROWS:] if int(r["game_ms"]) - t0 <= window * 1000 and int(r["frame"]) in bones]
            out.append({"frame": int(row["frame"]), "hand": letter, "new_anim": started,
                        "fire_anim": rows[min(i + 8, len(rows) - 1)]["fire_anim"],
                        "pos": [relative(bones, int(r["frame"]), idx, f"SKEL_{letter}_Hand") for r in win]})
        prev = down
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("session")
    ap.add_argument("--window", type=float, default=0.65)
    ap.add_argument("--baseline")
    a = ap.parse_args()
    taps = series(Path(a.session), a.window)
    base = series(Path(a.baseline), a.window, [x["hand"] for x in taps]) if a.baseline else []
    ok = True
    for n, x in enumerate(taps):
        pos = x["pos"]
        dist = [math.dist(p, pos[0]) for p in pos]
        step = max((math.dist(p, q) for p, q in zip(pos, pos[1:])), default=0.0)
        good = max(dist) > TRAVEL_MIN and dist[-1] < max(dist) / 2
        ok &= good
        added = ""
        if n < len(base):
            added = f", added by the change {max(math.dist(p, q) for p, q in zip(pos, base[n]['pos'])):.3f} m"
        print(f"tap {n + 1} hand {x['hand']} frame {x['frame']}: travel {max(dist):.3f} m, return {dist[-1]:.3f} m, max frame step {step:.3f} m"
              f"{' (over ' + str(STEP_MAX) + ')' if step > STEP_MAX else ''}{added}, fire_anim at press+8 {x['fire_anim']}"
              f"{'' if x['new_anim'] else ' (no new fire animation on the graph for this tap)'}  {'ok' if good else 'FAIL'}")
    return 0 if ok and taps else 1


if __name__ == "__main__":
    sys.exit(main())

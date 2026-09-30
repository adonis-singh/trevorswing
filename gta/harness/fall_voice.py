"""Voice timeline of each fall_swing run: frames (from the run's first mark) where the host state, the voice
state, GTA's speech flag or the ragdoll change, plus landing. Writes fall_voice.json next to the session.

usage: fall_voice.py <session dir>
"""
import csv
import json
import sys
from pathlib import Path


def main():
    d = Path(sys.argv[1]).resolve()
    meta = json.load(open(d / "fall_swing.json"))
    rows = list(csv.DictReader(open(d / "fall_swing.csv")))
    by_frame = {int(r["frame"]): i for i, r in enumerate(rows)}
    marks = {m["name"]: m for m in meta["marks"]}
    out = {}
    names = [m["name"] for m in meta["marks"]]
    for name in [n[:-4] for n in names if n.endswith("_end")]:
        start = next(n for n in names if n.startswith(name) and not n.endswith("_end"))
        a = by_frame[marks[start]["frame"]]
        b = by_frame[marks[name + "_end"]["frame"]]
        f0 = int(rows[a]["frame"])
        events = []
        for i in range(a + 1, b + 1):
            p, r = rows[i - 1], rows[i]
            for k in ("host", "voice", "speech_any", "ragdoll", "in_air"):
                if r[k] != p[k]:
                    events.append((int(r["frame"]) - f0, k, p[k], r[k], float(r["height"]), float(r["vz"])))
        for m in ("press", "release"):
            if name + "_" + m in marks:
                events.append((marks[name + "_" + m]["frame"] - f0, "mark", "", m, 0.0, 0.0))
        events.sort(key=lambda e: e[0])
        out[name] = [dict(zip(("frame", "field", "from", "to", "height", "vz"), e)) for e in events]
        print(f"== {name} (fall frame {f0})")
        for e in events:
            print(f"  {e[0]:4d} {e[1]:10s} {e[2]:>13s} -> {e[3]:13s} h={e[4]:6.2f} vz={e[5]:7.2f}")
    json.dump(out, open(d / "fall_voice.json", "w"), indent=1)
    print("wrote", d / "fall_voice.json")


main()

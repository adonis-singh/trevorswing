"""Per-frame order of the SwingPointHunter hooks in a recording (docs/re/attach-points.md section 2).

  call_order.py <session dir>    counts of each distinct per-frame sequence; W = a thread other than the
                                 one running the first hook of the frame
"""
import collections
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "harness"))
import recording
names = ["sph_input","sph_slope","sph_gather","sph_generate","sph_issue","sph_select","sph_hunt","hero_update"]
rec = recording.load(sys.argv[1], set(names))
by = collections.defaultdict(list)
for c in rec.calls:
    n = rec.hooks[c.hook].name
    by[c.frame].append((n, "pre" if c.phase == 0 else "post", c.tid))
pats = collections.Counter()
for f, seq in by.items():
    pats[tuple(f"{n}:{p}:{'main' if t == by[f][0][2] else 'W'}" for n, p, t in seq if p == "pre")] += 1
for p, k in pats.most_common(8):
    print(k, " ".join(p))

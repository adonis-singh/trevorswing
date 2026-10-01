#!/usr/bin/env python3
"""GTA's full-screen quad draws (spec gta-re/hook/specs/quad.spec) in a GTA recording: per return site, technique and
pass, the source window uv0..uv1 its QuadTexCoords samples and the call count.

  quad_rec.py <recording dir under data/recordings/gta>
"""
import collections, struct, sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "harness"))
import recording as R  # noqa: E402

rec = R.load(str(REPO / "data/recordings/gta" / sys.argv[1]), {"quad"})
labels = {h.id: {d.id: d.label for d in h.dumps} for h in rec.hooks.values() if h.name == "quad"}
n = collections.Counter()
for c in rec.calls:
    if c.hook not in labels:
        continue
    d = {labels[c.hook][x.id]: x.data for x in c.dumps}
    r = R.regs(d["regs"])
    key = (struct.unpack("<Q", d["ret"])[0] - rec.image_base, r["rdx"] & 0xffffffff, r["r8"] & 0xffffffff,
           struct.unpack("<2f", d["uv0"]), struct.unpack("<2f", d["uv1"]))
    n[key] += 1
for (ret, tech, pas, uv0, uv1), k in sorted(n.items()):
    print(f"ret {ret:#x} technique {tech} pass {pas}: uv0 ({uv0[0]:.6f}, {uv0[1]:.6f}) uv1 ({uv1[0]:.6f}, {uv1[1]:.6f}) x{k}")

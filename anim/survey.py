#!/usr/bin/env python3
"""Lists the animation graph driver variables the hero's code sets (SetDriverVariable 0x28cebc0), grouped by
calling function, from sessions recorded with anim/specs/survey.spec.

Usage: python3 anim/survey.py data/recordings/dev/anim-survey-* [--all-graphs]
The hero's graph is the one the swing processor writes to (return address inside 0x132c290).
"""
import pickle
import struct
import sys
from collections import defaultdict
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "harness"))
sys.path.insert(0, str(REPO / "re"))
import recording  # noqa: E402
from msm2 import img  # noqa: E402

NAMES = {}
for line in (REPO / "data/re/hashnames.tsv").read_text(errors="replace").splitlines():
    h, _, name = line.partition("\t")
    NAMES[int(h, 16)] = name
NAMES.update(pickle.loads((REPO / "data/anim/animset_names.pkl").read_bytes())[0])
FUNC_NAMES = {}
for line in (REPO / "re/names.tsv").read_text().splitlines():
    if line.startswith("#") or not line.strip():
        continue
    rva, name = line.split("\t")[:2]
    FUNC_NAMES[int(rva, 16)] = name


def calls(path):
    rec = recording.load(path, hooks={"anim_setvar", "state_enter", "hero_update"})
    hid = next(h.id for h in rec.hooks.values() if h.name == "anim_setvar")
    labels = {d.id: d.label for d in rec.hooks[hid].dumps}
    for c in rec.calls:
        if c.hook != hid:
            continue
        d = {labels[x.id]: x.data for x in c.dumps}
        r = recording.regs(d["regs"])
        ret = struct.unpack("<Q", d["ret"])[0] - rec.image_base
        yield c.frame, r["rcx"], r["rdx"] & 0xFFFFFFFF, struct.unpack("<f", r["xmm"][2][:4])[0], ret


def main():
    paths = [a for a in sys.argv[1:] if not a.startswith("--")]
    table = defaultdict(lambda: [0, float("inf"), float("-inf"), set()])
    for p in paths:
        cs = list(calls(p))
        hero = {g for _, g, _, _, ret in cs if 0x132c290 <= ret < 0x132d160}
        assert len(hero) == 1, hero
        hero = hero.pop()
        for _, g, h, v, ret in cs:
            if g != hero and "--all-graphs" not in sys.argv:
                continue
            f = img().func_of(ret)[0]
            t = table[(f, h)]
            t[0] += 1
            t[1] = min(t[1], v)
            t[2] = max(t[2], v)
            t[3].add(Path(p).name)
    for (f, h), (n, lo, hi, sessions) in sorted(table.items()):
        print(f"{f:08x} {FUNC_NAMES.get(f, ''):28s} {h:08x} {NAMES.get(h, '?')[:40]:40s} n={n:6d} "
              f"[{lo:.3f}, {hi:.3f}] {len(sessions)} sessions")


if __name__ == "__main__":
    main()

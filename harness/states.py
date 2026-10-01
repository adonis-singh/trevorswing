#!/usr/bin/env python3
"""Hero state sequence of a recording made with harness/hook/specs/testset/state.spec.

  states.py data/recordings/<session>          one line per frame with state entries: frame, seconds, script
                                               frame, pad script line (index:buttons lt rt lx ly +frame in it), classes
  states.py data/recordings/<session> --count  how often each hero state class was entered
"""
import bisect
import json
import struct
import sys
from collections import Counter
from pathlib import Path

import recording as R

VTABLES = Path(__file__).resolve().parent.parent / "data/re/vtables.tsv"
HOOKS = {"hero_update", "state_enter"}  # recording.load(path, HOOKS) is enough for hero_states


def class_names():
    names = {}
    with open(VTABLES) as f:
        next(f)
        for line in f:
            vt, slot, _, cls, _ = line.rstrip("\n").split("\t")
            if slot == "0":
                names[int(vt, 16)] = cls
    return names


def hero_states(rec):
    """[(frame, class name)] for State::OnEnter calls on the hero's actor, in call order."""
    names = class_names()
    hooks = {h.name: h for h in rec.hooks.values()}

    def dump(c, label):
        ids = {d.id for d in rec.hooks[c.hook].dumps if d.label == label and d.phase == c.phase}
        return next(d for d in c.dumps if d.id in ids)

    hero = {struct.unpack("<Q", dump(c, "actor").data)[0]
            for c in rec.calls if c.hook == hooks["hero_update"].id}
    assert len(hero) == 1, f"hero actor changed during the recording: {[hex(a) for a in hero]}"
    out = []
    for c in rec.calls:
        if c.hook != hooks["state_enter"].id or struct.unpack("<Q", dump(c, "actor").data)[0] not in hero:
            continue
        vt = struct.unpack("<Q", dump(c, "vt").data)[0] - rec.image_base
        out.append((c.frame, names.get(vt, f"vt_{vt:x}")))
    return out


def main():
    rec = R.load(sys.argv[1], HOOKS)
    states = hero_states(rec)
    if "--count" in sys.argv:
        for cls, n in Counter(s for _, s in states).most_common():
            print(f"{n:5d} {cls}")
        return
    meta = json.loads((Path(sys.argv[1]) / "session.json").read_text())
    s0 = meta["script_start_frame"]
    lines = [l.split() for l in (Path(__file__).resolve().parent.parent / meta["pad"]).read_text().splitlines()
             if l.strip() and not l.startswith("#")]
    starts = [0]
    for l in lines:
        starts.append(starts[-1] + int(l[0]))

    def pad_at(f):
        i = bisect.bisect_right(starts, f) - 1
        return f"{i}:{' '.join(lines[i][1:6])} +{f - starts[i]}" if 0 <= i < len(lines) else ""

    f0 = rec.frames[0].index
    qpc = {f.index: f.qpc for f in rec.frames}
    by_frame = {}
    for f, cls in states:
        by_frame.setdefault(f, []).append(cls.removeprefix("Hero::"))
    for f, cl in by_frame.items():
        print(f"f{f - f0:5d} {(qpc[f] - rec.qpc_start) / rec.qpc_freq:6.2f}s  script {f - s0:5d}  "
              f"pad {pad_at(f - s0):32s}  {' '.join(cl)}")


if __name__ == "__main__":
    main()

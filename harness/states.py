#!/usr/bin/env python3
"""Hero state sequence of a recording made with harness/hook/specs/testset/state.spec.

  states.py data/recordings/<session>          one line per frame with state entries: frame, game seconds from the
                                               script start, script frame, pad script line (index:buttons lt rt lx
                                               ly +frame in it), classes
  states.py data/recordings/<session> --count  how often each hero state class was entered
"""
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


def hero_states(rec, start_frame=0, *, include_prior=False):
    """[(frame, class name)] on the script's hero actor. From-load takes also record the menu actor;
    pass script_start_frame to exclude it, while still rejecting actor changes during the script.
    include_prior retains earlier entries only for that same observed script actor."""
    names = class_names()
    hooks = {h.name: h for h in rec.hooks.values()}

    def dump(c, label):
        ids = {d.id for d in rec.hooks[c.hook].dumps if d.label == label and d.phase == c.phase}
        return next(d for d in c.dumps if d.id in ids)

    hero = {struct.unpack("<Q", dump(c, "actor").data)[0]
            for c in rec.calls if c.hook == hooks["hero_update"].id and c.frame >= start_frame}
    assert len(hero) == 1, f"hero actor changed during the recording: {[hex(a) for a in hero]}"
    out = []
    for c in rec.calls:
        if (c.frame < start_frame and not include_prior) or c.hook != hooks["state_enter"].id or struct.unpack("<Q", dump(c, "actor").data)[0] not in hero:
            continue
        vt = struct.unpack("<Q", dump(c, "vt").data)[0] - rec.image_base
        out.append((c.frame, names.get(vt, f"vt_{vt:x}")))
    return out


def main():
    rec = R.load(sys.argv[1], HOOKS)
    meta = json.loads((Path(sys.argv[1]) / "session.json").read_text())
    states = hero_states(rec, meta["script_start_frame"] if meta.get("from_load") else 0)
    if "--count" in sys.argv:
        for cls, n in Counter(s for _, s in states).most_common():
            print(f"{n:5d} {cls}")
        return
    if "pad_ms" not in meta:
        sys.exit("recorded before the pads played by game time: its pad records carry no line index")
    s0 = meta["script_start_frame"]
    lines = [l.split() for l in (Path(sys.argv[1]) / "script.pad").read_text().splitlines()[1:]]
    line = {p.frame: p.source - 1 for p in rec.pads if p.source}
    first = {}
    for f, i in sorted(line.items()):
        first.setdefault(i, f)

    def pad_at(f):
        i = line.get(f)
        return f"{i}:{' '.join(lines[i][1:6])} +{f - first[i]}" if i is not None else ""

    f0 = rec.frames[0].index
    game_s, t = {}, 0.0
    for fr in rec.frames:
        game_s[fr.index] = t
        if fr.index >= s0:
            t += struct.unpack("<d", fr.dt[:8])[0]
    by_frame = {}
    for f, cls in states:
        by_frame.setdefault(f, []).append(cls.removeprefix("Hero::"))
    for f, cl in by_frame.items():
        print(f"f{f - f0:5d} {game_s[f]:6.2f}s  script {f - s0:5d}  "
              f"pad {pad_at(f):32s}  {' '.join(cl)}")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""What a fight take holds: how often each hero state class was entered and each hook of the given prefixes was called,
and (with a frame range) the frames they happened on. states.py does the first for takes with one hero actor; a fight
take has several (it asserts), so this one takes every entry whose class is a hero's.

  take_calls.py data/recordings/<session> [--hooks jta_,ma_] [F0 F1]

The session needs state_enter (data/scratch/claude/fight_min.spec). For a hook with a `pre regs` dump the frame line
shows its edx (jta_wt_set(rdx=8): the WAMTarget's launched bit set).
"""
import struct
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import recording as R  # noqa: E402
import states as ST  # noqa: E402


def main():
    args = sys.argv[1:]
    prefixes = ("jta_", "ma_")
    if "--hooks" in args:
        i = args.index("--hooks")
        prefixes = tuple(args[i + 1].split(","))
        del args[i:i + 2]
    f0, f1 = (int(args[1]), int(args[2])) if len(args) > 2 else (None, None)
    names = ST.class_names()
    it = R.stream(args[0])
    rec = next(it)
    count = Counter()
    lines = defaultdict(list)
    for x in it:
        if not isinstance(x, R.Call) or x.phase != 0:
            continue
        h = rec.hooks[x.hook]

        def dump(label):
            ids = {d.id for d in h.dumps if d.label == label and d.phase == 0}
            return next((d for d in x.dumps if d.id in ids), None)

        if h.name == "state_enter":
            vt = struct.unpack("<Q", bytes(dump("vt").data))[0] - rec.image_base
            name = names.get(vt, f"vt_{vt:x}")
            if "Hero" not in name:
                continue
            what = name.replace("Hero::HeroState", "")
        elif h.name.startswith(prefixes):
            what = h.name
        else:
            continue
        count[what] += 1
        if f0 is not None and f0 <= x.frame < f1:
            d = dump("regs") if h.name != "state_enter" else None
            if d is not None:
                what += "(rdx=%x)" % (R.regs(bytes(d.data))["rdx"] & 0xffffffff)
            if what not in lines[x.frame]:
                lines[x.frame].append(what)
    for k, v in sorted(count.items()):
        print(k, v)
    for f in sorted(lines):
        print(f, " ".join(lines[f]))


if __name__ == "__main__":
    main()

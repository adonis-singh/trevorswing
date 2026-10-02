#!/usr/bin/env python3
"""The hero's Wwise calls in a recording (hook spec testset/hero_audio.spec), by name.

  hero_audio.py <session dir>     one line per call on the hero's game objects: frame, audio.wav time (s), call,
                                  object, names (data/msm2/wwise_names.tsv from assets/wwise_names.py)

The hero's objects are those RegisterGameObj names 'Spider-Man' during the recording. SetRTPCValue lines are left out
(two per object per frame); hero_calls() returns them too.
"""
import json
import struct
import sys
from pathlib import Path

import recording as R

REPO = Path(__file__).resolve().parent.parent
HOOKS = {"ak_post_event", "ak_set_switch", "ak_set_state", "ak_set_rtpc", "ak_register_obj"}


def names():
    with open(REPO / "data/msm2/wwise_names.tsv") as f:
        next(f)
        return {int(i, 16): n for i, n, _ in (line.rstrip("\n").split("\t") for line in f)}


def hero_calls(rec):
    """[(call, kind, obj, ids, rtpc value)] for the hero's objects, in call order. kind: post/switch/state/rtpc."""
    hook = {h.id: h.name for h in rec.hooks.values()}
    label = {d.id: d.label for h in rec.hooks.values() for d in h.dumps}
    dumps = [(c, hook[c.hook], {label[d.id]: d.data for d in c.dumps}) for c in rec.calls if hook[c.hook] in HOOKS]
    hero = {R.regs(d["regs"])["rcx"] for _, h, d in dumps
            if h == "ak_register_obj" and d["name"].split(b"\0")[0] == b"Spider-Man"}
    assert hero, "no RegisterGameObj 'Spider-Man' in the recording"
    out = []
    for c, h, d in dumps:
        r = R.regs(d["regs"])
        if h == "ak_post_event" and r["rdx"] in hero:
            out.append((c, "post", r["rdx"], [r["rcx"] & 0xffffffff], None))
        elif h == "ak_set_switch" and r["r8"] in hero:
            out.append((c, "switch", r["r8"], [r["rcx"] & 0xffffffff, r["rdx"] & 0xffffffff], None))
        elif h == "ak_set_state":
            out.append((c, "state", None, [r["rcx"] & 0xffffffff, r["rdx"] & 0xffffffff], None))
        elif h == "ak_set_rtpc" and r["r8"] in hero:
            out.append((c, "rtpc", r["r8"], [r["rcx"] & 0xffffffff], struct.unpack_from("<f", r["xmm"][1])[0]))
    return out


def main():
    sdir = Path(sys.argv[1])
    rec = R.load(sdir, HOOKS)
    start_us = json.loads((sdir / "audio.wav.json").read_text())["start_raw_us"]
    nm = names()
    for c, kind, obj, ids, _ in hero_calls(rec):
        if kind == "rtpc":
            continue
        t = c.qpc * 1_000_000 // rec.qpc_freq - start_us
        obj_s = f"{obj:#x}" if obj is not None else "-"
        print(f"f {c.frame:5d}  {t / 1e6:7.3f}s  {kind:6s} {obj_s:13s} {' / '.join(nm.get(i, f'{i:#010x}') for i in ids)}")


if __name__ == "__main__":
    main()

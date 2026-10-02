#!/usr/bin/env python3
"""The hero's Wwise calls in a recording (hook spec testset/hero_audio.spec), by name.

  hero_audio.py <session dir>             one line per call on the hero's game objects: frame, audio.wav time (s),
                                          call, object, names (data/msm2/wwise_names.tsv from assets/wwise_names.py)
  hero_audio.py <session dir> --objects   per game object: positioned calls, max distance to the hero, name

The hero's objects are the emitters whose position (objpos, at every PostEvent/SetSwitch on them, at least
MIN_CALLS) stays within HERO_M of the hero's root (hero_update xform). SetRTPCValue lines are left out of the
listing (two per object per frame); hero_calls() returns them too.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np

import recording as R

REPO = Path(__file__).resolve().parent.parent
HOOKS = {"hero_update", "ak_post_event", "ak_set_switch", "ak_set_state", "ak_set_rtpc", "ak_register_obj"}
HERO_M, MIN_CALLS = 2.5, 3


def names():
    with open(REPO / "data/msm2/wwise_names.tsv") as f:
        next(f)
        return {int(i, 16): n for i, n, _ in (line.rstrip("\n").split("\t") for line in f)}


def _calls(rec):
    hook = {h.id: h.name for h in rec.hooks.values()}
    label = {d.id: d.label for h in rec.hooks.values() for d in h.dumps}
    return [(c, hook[c.hook], {label[d.id]: d.data for d in c.dumps if d.ok}) for c in rec.calls
            if hook[c.hook] in HOOKS]


def objects(rec):
    """{obj: (positioned calls, max distance to the hero root, registered name or '')}."""
    calls = _calls(rec)
    hero = {}
    for c, h, d in calls:
        if h == "hero_update":
            hero[c.frame] = np.frombuffer(d["xform"], np.float32).reshape(4, 4)[3, :3].astype(float)
    frames = np.array(sorted(hero))
    reg, dist = {}, {}
    for c, h, d in calls:
        if h == "ak_register_obj":
            reg[struct.unpack("<Q", d["args"])[0]] = d["name"].split(b"\0")[0].decode(errors="replace")
        elif h in ("ak_post_event", "ak_set_switch") and "objpos" in d:
            obj = struct.unpack_from("<Q", d["args"], 8 if h == "ak_post_event" else 16)[0]
            f = frames[max(np.searchsorted(frames, c.frame, "right") - 1, 0)]
            dist.setdefault(obj, []).append(float(np.linalg.norm(np.frombuffer(d["objpos"], np.float32) - hero[f])))
    return {o: (len(v), max(v), reg.get(o, "")) for o, v in dist.items()}


def hero_objects(rec):
    hero = {o for o, (n, m, _) in objects(rec).items() if n >= MIN_CALLS and m <= HERO_M}
    assert hero, "no game object stays on the hero"
    return hero


def hero_calls(rec):
    """[(call, kind, obj, ids, rtpc value)] for the hero's objects, in call order. kind: post/switch/state/rtpc."""
    hero = hero_objects(rec)
    out = []
    for c, h, d in _calls(rec):
        a = d.get("args")
        if h == "ak_post_event":
            event, obj = struct.unpack("<QQ", a)
            if obj in hero:
                out.append((c, "post", obj, [event & 0xffffffff], None))
        elif h == "ak_set_switch":
            group, state, obj = struct.unpack("<QQQ", a)
            if obj in hero:
                out.append((c, "switch", obj, [group & 0xffffffff, state & 0xffffffff], None))
        elif h == "ak_set_state":
            group, state = struct.unpack("<QQ", a)
            out.append((c, "state", None, [group & 0xffffffff, state & 0xffffffff], None))
        elif h == "ak_set_rtpc":
            rtpc, value, obj = struct.unpack("<Qf12xQ", a)
            if obj in hero:
                out.append((c, "rtpc", obj, [rtpc & 0xffffffff], value))
    return out


def main():
    sdir = Path(sys.argv[1])
    rec = R.load(sdir, HOOKS)
    if "--objects" in sys.argv:
        for o, (n, m, name) in sorted(objects(rec).items(), key=lambda kv: kv[1][1]):
            print(f"{o:#x}  {n:5d} calls  max {m:8.2f} m  {name}")
        return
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

"""The hero's Wwise calls of a take (harness/hero_audio.py) as a table for wwise_take_render: one line per call,
time in its audio.wav (s), kind (post, switch, state, rtpc), game object, ids, rtpc value.
data/venv/bin/python tests/wwise/take_calls.py <session dir>  ->  data/audio/takes/<session name>.tsv"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "harness"))
import hero_audio  # noqa: E402
import recording as R  # noqa: E402

sdir = Path(sys.argv[1])
rec = R.load(sdir, hero_audio.HOOKS)
start_us = json.loads((sdir / "audio.wav.json").read_text())["start_raw_us"]
out = ROOT / "data/audio/takes" / f"{sdir.name}.tsv"
out.parent.mkdir(parents=True, exist_ok=True)
with open(out, "w") as f:
    f.write("t\tkind\tobj\ta\tb\tvalue\n")
    for c, kind, obj, ids, value in hero_audio.hero_calls(rec):
        t = (c.qpc * 1_000_000 // rec.qpc_freq - start_us) / 1e6
        a, b = (ids + [0])[:2]
        f.write(f"{t:.6f}\t{kind}\t{obj or 0}\t{a}\t{b}\t{value if value is not None else 0}\n")
print(out)

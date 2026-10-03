#!/usr/bin/env python3
"""Evidence montages for recorded sessions: for each state in the session's expect_states, the screenshots
taken soonest after up to 4 entries of that state, labelled with state and frame; plus all shots.

  evidence.py data/recordings/testset/<session> [...]   -> data/screenshots/testset/<session>.jpg
"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw

import recording
import states

REPO = Path(__file__).resolve().parent.parent
OUT = REPO / "data/screenshots/testset"
W, H = 480, 270


def tile(path, label):
    im = Image.open(path).convert("RGB").resize((W, H))
    d = ImageDraw.Draw(im)
    d.rectangle((0, 0, W, 16), fill=(0, 0, 0))
    d.text((4, 2), label, fill=(255, 255, 0))
    return im


def evidence(sdir):
    sdir = Path(sdir)
    meta = json.loads((sdir / "session.json").read_text())
    cfg = json.loads((REPO / "harness/testset" / f"{sdir.name}.json").read_text())
    shots = sorted((int(p.stem.split("_f")[1]), p) for p in (sdir / "shots").glob("*.jpg"))
    start = meta["script_start_frame"]
    entries = states.hero_states(recording.load(sdir, states.HOOKS), start if meta.get("from_load") else 0)
    tiles = []
    for want in cfg["expect_states"]:
        n = 0
        for f, cls in entries:
            if cls != f"Hero::{want}" or n == 4:
                continue
            off = f - start
            after = [(o, p) for o, p in shots if 0 <= o - off <= 240]
            if after:
                o, p = after[0]
                tiles.append(tile(p, f"{want.removeprefix('HeroState')} entered f{off}, shot f{o}"))
                n += 1
    tiles += [tile(p, f"f{o}") for o, p in shots]
    cols = 4
    m = Image.new("RGB", (W * cols, H * ((len(tiles) + cols - 1) // cols)))
    for k, t in enumerate(tiles):
        m.paste(t, ((k % cols) * W, (k // cols) * H))
    OUT.mkdir(parents=True, exist_ok=True)
    out = OUT / f"{sdir.name}.jpg"
    m.save(out, quality=80)
    print(out)


if __name__ == "__main__":
    for s in sys.argv[1:]:
        evidence(s)

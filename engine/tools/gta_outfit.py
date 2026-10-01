#!/usr/bin/env python3
"""Dump the player ped's model and component/prop variations from GTA (session script).

    session.py --owner X --name outfit engine/tools/gta_outfit.py

Writes $TS_SESSION_DIR/outfit.json: model hash, components 0-11 (drawable, texture, palette), props 0-12
(index, texture; -1 = none). Phase 2 loads Trevor with exactly these.
"""
import json
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "gta" / "harness"))
import gtactl as g  # noqa: E402


def native(name, ret, *args):
    return g.send(" ".join(["native", name, ret, *args]))


def main():
    ped = native("PLAYER_PED_ID", "i")
    p = f"i:{ped}"
    out = {
        "ped": int(ped),
        "model": native("GET_ENTITY_MODEL", "x", p),
        "components": [],
        "props": [],
    }
    for c in range(12):
        out["components"].append({
            "component": c,
            "drawable": int(native("GET_PED_DRAWABLE_VARIATION", "i", p, f"i:{c}")),
            "texture": int(native("GET_PED_TEXTURE_VARIATION", "i", p, f"i:{c}")),
            "palette": int(native("GET_PED_PALETTE_VARIATION", "i", p, f"i:{c}")),
        })
    for c in range(13):
        out["props"].append({
            "anchor": c,
            "index": int(native("GET_PED_PROP_INDEX", "i", p, f"i:{c}")),
            "texture": int(native("GET_PED_PROP_TEXTURE_INDEX", "i", p, f"i:{c}")),
        })
    path = Path(os.environ["TS_SESSION_DIR"]) / "outfit.json"
    path.write_text(json.dumps(out, indent=1))
    print(json.dumps(out))


if __name__ == "__main__":
    main()

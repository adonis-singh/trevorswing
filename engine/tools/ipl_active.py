"""Writes the active IPL groups of a Phase 1 IPL-state recording (gta/harness/ipl_state.py) as one name per line.
Usage: ipl_active.py [data/gta/ipl_state.json] [data/engine/ipl_active.txt]
"""
import json
import sys

src = sys.argv[1] if len(sys.argv) > 1 else "data/gta/ipl_state.json"
dst = sys.argv[2] if len(sys.argv) > 2 else "data/engine/ipl_active.txt"
groups = json.load(open(src))["groups"]
active = sorted(k for k, v in groups.items() if v["active"])
open(dst, "w").write("".join(k + "\n" for k in active))
print(f"{len(active)} active of {len(groups)} -> {dst}")

#!/usr/bin/env python3
"""Query IS_IPL_ACTIVE in the running game for every IPL group the volumes extraction knows about (all manifest
map-data groups (index.json map_groups), the groups that own in-region collision records, the scripted ymaps in the
region) and every one the engine caches gate (data/engine/cache and cache_host_world: their ymaps' and static bounds'
map groups, their scripted root ymaps). Writes data/gta/ipl_state.json; engine/tools/ipl_active.py turns it into
data/engine/ipl_active.txt. Run inside a session (session.py) or against a running game.
"""
import collections
import json
import sys
import time
from pathlib import Path

import gtactl

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "engine/tools"))
from tsc import Cache  # noqa: E402
SCRIPTED, MAP_GROUP = 1, 2  # fmt::YmapScripted, fmt::YmapMapGroup / fmt::BoundMapGroup (cache_format.h)


def main() -> None:
    index = json.load(open(ROOT / "data/gta/collision/index.json"))
    tris = collections.Counter()
    records = collections.Counter()
    scripted = collections.Counter()
    for r in index["records"]:
        if r.get("map_group"):
            tris[r["map_group"]] += r["tri_count"]
            records[r["map_group"]] += 1
        if r.get("scripted"):
            scripted[r["scripted"]] += 1
    names = {g["name"]: "map_group" for g in index["map_groups"]}
    for n in tris:
        names.setdefault(n, "record_map_group")
    for n in scripted:
        names.setdefault(n, "scripted_ymap")
    for cache in ("cache", "cache_host_world"):
        world = Cache(ROOT / f"data/engine/{cache}/world.tsc")
        ymaps = world["ymaps"]
        for y in ymaps:
            if y["flags"] & MAP_GROUP:
                names.setdefault(world.s(y["group"]).lower(), f"{cache}_ymap_group")
            elif y["flags"] & SCRIPTED and (y["parent"] == 0xFFFFFFFF or not ymaps[y["parent"]]["flags"] & SCRIPTED):
                names.setdefault(world.s(y["name"]).lower(), f"{cache}_scripted_ymap")
        coll = Cache(ROOT / f"data/engine/{cache}/collision.tsc")
        for b in coll["bounds"]:
            if b["flags"] & MAP_GROUP:
                names.setdefault(coll.s(b["group"]).lower(), f"{cache}_bound_group")
    st = gtactl.parse(gtactl.send("state"))
    groups = {}
    for n in sorted(names):
        active = gtactl.send(f"native IS_IPL_ACTIVE b s:{n.replace(' ', '%20')}") == "1"
        groups[n] = {"active": active, "source": names[n], "in_region_records": records[n] + scripted[n],
                     "in_region_tris": tris[n]}
    out = {
        "queried": time.strftime("%Y-%m-%d %H:%M:%S"),
        "game": "GTA V Enhanced 1.0.1158.13, story mode, 100% save lJ9Ss0, Trevor",
        "player_pos": st["pos"], "clock": st["clock"],
        "counts": {"queried": len(groups), "active": sum(g["active"] for g in groups.values()),
                   "in_region": sum(1 for g in groups.values() if g["in_region_records"]),
                   "in_region_active": sum(1 for g in groups.values() if g["in_region_records"] and g["active"])},
        "groups": groups,
    }
    (ROOT / "data/gta/ipl_state.json").write_text(json.dumps(out, indent=1) + "\n")
    print(json.dumps(out["counts"]))
    for n, g in sorted(groups.items(), key=lambda kv: -kv[1]["in_region_tris"]):
        if g["in_region_records"]:
            print(f"{n:40s} active={int(g['active'])} records={g['in_region_records']} tris={g['in_region_tris']}")


if __name__ == "__main__":
    main()

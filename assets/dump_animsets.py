"""Dump the hero traversal animsets' driver classes (named blend graphs) with the clips and sub-classes each
references, and resolve the animation names used by the swing config (SwingAnimList MainAnim/KickAnim/...).

Usage: python assets/dump_animsets.py
Outputs: data/msm2/anim/<hero>/animset_classes.json  {class: {nodes, clips: [clip base names], classes: [...]}}
         data/msm2/anim/config_anim_names.tsv       config field, alias, hero, clip count, clips
"""
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
from extract_anims import HEROES
from msm2lib.animset import AnimSet
from msm2lib.core import crc64_path, dag, extract_by_name

ROOT = os.path.join(os.path.dirname(__file__), "..", "data", "msm2")
SWING_TXT = os.path.join(ROOT, "configs", "core", "swing.txt")


def main():
    d = dag()
    aliases = []
    for line in open(SWING_TXT):
        m = re.match(r'(\S+(?:Anim|AnimName|Animation))\s*=\s*"([^"]+)"', line)
        if m:
            aliases.append((m.group(1), m.group(2)))
    rows = []
    for hero, (animset, _) in HEROES.items():
        ids = {crc64_path(d.names[j]): d.names[j] for j in d.dependencies(d.index_of(animset))}
        s = AnimSet(extract_by_name(animset))
        out = {}
        for name, c in sorted(s.classes.items()):
            out[name] = {"nodes": c["nodes"],
                         "clips": [ids[i].split("\\")[-1][:-len(".animclip")] for i in c["clip_ids"]],
                         "classes": [s.names[h] for h in c["class_hashes"]]}
        with open(os.path.join(ROOT, "anim", hero, "animset_classes.json"), "w") as f:
            json.dump(out, f, indent=1)
        n_clips = sum(len(v["clips"]) for v in out.values())
        print(f"{hero}: {len(out)} classes, {n_clips} clip refs, "
              f"{sum(len(v['classes']) for v in out.values())} sub-class refs")
        for field, alias in aliases:
            c = out.get(alias)
            rows.append((field, alias, hero, -1 if c is None else len(c["clips"]),
                         "" if c is None else ",".join(c["clips"])))
    with open(os.path.join(ROOT, "anim", "config_anim_names.tsv"), "w") as f:
        f.write("field\talias\thero\tclips\tclip_names\n")
        for r in rows:
            f.write("\t".join(map(str, r)) + "\n")
    found = sum(r[3] >= 0 for r in rows)
    print(f"config aliases: {len(rows)} (field, hero) pairs, {found} resolve to a class")
    for r in rows:
        if r[3] < 0:
            print("  unresolved:", r[2], r[0], r[1])


if __name__ == "__main__":
    main()

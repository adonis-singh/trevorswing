#!/usr/bin/env python3
"""Class names of a hero's animation graph (its actor's AnimSets, first animset wins), for labels.

usage: data/venv/bin/python anim/class_names.py <peter|miles> [out]   -> data/anim/graph/<hero>_classes.tsv
  (class hash hex, class name)
"""
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "anim"))
from graph_data import animsets  # noqa: E402
from animset_nodes import Blobs  # noqa: E402


def main():
    hero = sys.argv[1]
    names = {}
    for bl in (Blobs(a) for a in animsets(hero)):
        for name, (b, _) in bl.by_name.items():
            names.setdefault(b[0], name)
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, "data/anim/graph", f"{hero}_classes.tsv")
    with open(out, "w") as f:
        for h, name in sorted(names.items()):
            f.write(f"{h:08x}\t{name}\n")
    print(f"{out}: {len(names)} classes")


if __name__ == "__main__":
    main()

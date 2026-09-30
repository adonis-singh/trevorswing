#!/usr/bin/env python3
"""Native hash -> handler table for GTA5_Enhanced.exe 1.0.1158.13.

  gta-re/natives.py hashes              write data/gta-re/native_hashes.txt (input of the .asi `natives` command)
  gta-re/natives.py table               join data/gta-re/natives_resolved.txt with names -> data/gta-re/natives.tsv
  gta-re/natives.py find <regex>        name, hash, handler RVA

Names come from alloc8or's NativeDB (~/Games/tools/nativedb/natives.json, the file gta/plugin uses) and YimMenuV2's
gen9 native list. Enhanced mostly keeps the original hashes; YimMenuV2's crossmap.txt lists 6595 pairs
(original, Enhanced), a few of which differ. The runtime table is built by the game's own InitNativeTables, which
YimMenuV2 also uses (src/game/gta/invoker/Invoker.cpp).
"""
import json
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(REPO, "data", "gta-re")
NATIVEDB = os.path.expanduser("~/Games/tools/nativedb/natives.json")
YIM = os.path.join(DATA, "community", "YimMenuV2", "src", "game", "gta", "invoker")
HASHES = os.path.join(DATA, "native_hashes.txt")
RESOLVED = os.path.join(DATA, "natives_resolved.txt")
TSV = os.path.join(DATA, "natives.tsv")


def names():
    """Enhanced hash -> (namespace, name)."""
    out = {}
    for path in (NATIVEDB, os.path.join(YIM, "natives_gen9.json")):
        for ns, d in json.load(open(path)).items():
            for h, v in d.items():
                out[int(h, 16)] = (ns, v["name"])
    cross = {}
    for line in open(os.path.join(YIM, "crossmap.txt")):
        a, b = (int(x, 16) for x in line.strip().split(","))
        cross[a] = b
    for a, b in cross.items():
        if a != b and a in out and b not in out:
            out[b] = out[a]
    return out, cross


def main():
    cmd = sys.argv[1]
    if cmd == "hashes":
        _, cross = names()
        hs = sorted(set(cross.values()))
        with open(HASHES, "w") as f:
            f.writelines(f"{h:016x}\n" for h in hs)
        print(f"{len(hs)} hashes -> {HASHES}")
    elif cmd == "table":
        nm, _ = names()
        n = 0
        with open(TSV, "w") as f:
            f.write("hash\tnamespace\tname\thandler_rva\n")
            for line in open(RESOLVED):
                h, handler, in_img = line.split()
                if in_img != "1":
                    continue
                ns, name = nm.get(int(h, 16), ("?", "?"))
                f.write(f"{h}\t{ns}\t{name}\t{handler}\n")
                n += 1
        print(f"{n} handlers -> {TSV}")
    elif cmd == "find":
        pat = re.compile(sys.argv[2])
        for line in open(TSV):
            if pat.search(line):
                print(line.rstrip())


if __name__ == "__main__":
    main()

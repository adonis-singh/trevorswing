#!/usr/bin/env python3
"""The install's assets of given types whose bytes hold any of the given 32-bit values (an event key, a type hash). Run
from the repo root through tools/capped.sh.

  assets/scan_assets.py <type,type,...> <hex> ...    types as in data/msm2/asset_list.txt: conduit, config, animset, ...
"""
import os, struct, sys, collections
sys.path.insert(0, 'assets')
from msm2lib.core import extract_by_name
types = set(sys.argv[1].split(',')); pats = {h: struct.pack('<I', int(h, 16)) for h in sys.argv[2:]}
hits = collections.defaultdict(list); n = 0; bad = 0
for line in open('data/msm2/asset_list.txt'):
    p = line.rstrip('\n').split('\t')
    if len(p) < 2 or p[1] not in types: continue
    try: b = extract_by_name(p[0])
    except Exception: bad += 1; continue
    n += 1
    for h, pat in pats.items():
        c = b.count(pat)
        if c: hits[h].append((p[0], c, len(b)))
print(f'{n} assets read, {bad} unreadable')
for h in pats:
    print(h, len(hits[h]), 'assets')
    for path, c, size in hits[h][:60]: print(f'  {c:3d} x  {size:8d} bytes  {path}')

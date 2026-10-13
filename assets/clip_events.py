#!/usr/bin/env python3
"""Every event of the animclips whose asset path matches a regex, with its payload object (a record is {u32 hash, u32
group, u16 kind, u16 time, u16 payload offset / 4, u16 x}; time is the clip fraction x 65535). Run from the repo root
through tools/capped.sh. Prints the time scale family and the rate windows; edit the filter line for other types.

  assets/clip_events.py '<regex>' ...
"""
import json, re, struct, sys
sys.path.insert(0, 'assets'); sys.path.insert(0, 'anim')
from msm2lib import animclip, config
from msm2lib.core import extract_by_name, read_dat1_sections
names = {}
for l in open('data/re/hashnames.tsv'):
    p = l.rstrip('\n').split('\t')
    if len(p) >= 2:
        try: names[int(p[0], 16)] = p[1]
        except ValueError: pass
S_HEAD, S_DATA = 0xDBF17DE9, 0x6962F7DE
def events(path):
    asset = extract_by_name(path)
    _, _, pairs, extra = struct.unpack_from('<IBBH', asset, 0)
    body = asset[8 + pairs * 8 + extra:]
    d = body[:struct.unpack_from('<I', body, 8)[0]]
    _, secs = read_dat1_sections(d)
    o, _ = secs[animclip.S_BUILT]
    flags, fps, dur = struct.unpack_from('<Iff', d, o + 8)
    out = []
    if S_HEAD in secs:
        ng, ne, toff = struct.unpack_from('<HHI', d, secs[S_HEAD][0])
        o, z = secs[S_DATA]
        for i in range(ne):
            h, group, kind, time, pl, hi = struct.unpack_from('<IIHHHH', d, o + (4 * ng + 4 if ng else 0) + toff + 16 * i)
            p = o + pl * 4
            if p + 8 > o + z: out.append((time, kind, f'(no payload, hash {h:08x})', None)); continue
            zero, typ = struct.unpack_from('<II', d, p)
            obj = None
            if p + 16 <= o + z and struct.unpack_from('<I', d, p + 12)[0] == 0x03150044:
                try: obj = config.Reader(d, o, False).obj(p + 8)[0]
                except Exception as e: obj = f'(unparsed: {e})'
            out.append((time, kind, names.get(typ, hex(typ)), obj))
    return fps, dur, out
rx = [re.compile(a, re.I) for a in sys.argv[1:]]
for line in open('data/msm2/asset_list.txt'):
    p = line.split('\t')
    if len(p) < 2 or p[1] != 'animclip' or not any(r.search(p[0]) for r in rx): continue
    fps, dur, ev = events(p[0])
    print(f'{p[0].split(chr(92))[-1]}  fps {fps:g} duration {dur:.3f} s, {len(ev)} events')
    for time, kind, typ, obj in sorted(ev, key=lambda e: e[0]):
        if 'TimeScale' in typ or 'TimeScale' in json.dumps(obj, default=float) or 'RateWindow' in typ: print(f'   t={time} ({time / 65535 * dur:.3f} s?) kind={kind} {typ}: {json.dumps(obj, default=float)[:420]}')

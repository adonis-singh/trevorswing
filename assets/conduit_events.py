#!/usr/bin/env python3
"""The filters (selectors, responses) of the events whose name matches a regex, in the install's Conduits whose path matches a regex: which
Conduit answers an event, with which sounds. Run from the repo root through tools/capped.sh.

  assets/conduit_events.py '<conduit path regex>' '<event name regex>' [full]     full: the selectors as JSON
  e.g. assets/conduit_events.py 'enm_aud_thug_melee' '^Impact'    (the melee impact's sounds and haptics, docs/re/hit-effects.md section 3)
"""
import sys, struct, json, re
sys.path.insert(0, 'assets')
from msm2lib import config
from msm2lib.core import extract_by_name, read_dat1_sections
prx, erx = re.compile(sys.argv[1], re.I), re.compile(sys.argv[2], re.I)
full = len(sys.argv) > 3
def val(f):
    return f"{f.get('Type', '?').replace('kField', '')}:{f.get('Value', '')}"
def sel(s):
    return json.dumps(s, default=float) if full else ' '.join(str(v) if not isinstance(v, dict) else val(v) for v in s.values())
for line in open('data/msm2/asset_list.txt'):
    p = line.rstrip('\n').split('\t')
    if len(p) < 2 or p[1] != 'conduit' or not prx.search(p[0]): continue
    asset = extract_by_name(p[0])
    magic, _, pairs, extra = struct.unpack_from('<IBBH', asset, 0)
    d = asset[8 + pairs * 8 + extra:]
    _, secs = read_dat1_sections(d)
    if 0xCEB30E68 not in secs: continue
    off, sz = secs[0xCEB30E68]
    try: obj = config.Reader(d, off, False).obj(off)[0]
    except Exception as e: print(p[0], 'unparsed', e); continue
    evs = obj.get('Events', {})
    hit = [(k, e) for k, e in evs.items() if isinstance(e, dict) and erx.search(e.get('Name', ''))]
    if not hit: continue
    print('==', p[0])
    for k, e in hit:
        print(f" {e['Name']} ({int(k):08x}): {len(e.get('Filters', []))} filters")
        for f in e.get('Filters', []):
            sels = '; '.join(sel(s) for s in f.get('Selector', []))
            print(f"   [{f.get('Name')}] {f.get('ContinueType')} {f.get('Scope')} cd {f.get('CooldownTime')} IF {sels}")
            for r in f.get('Response', []):
                fm = ', '.join(f"{val(m['Dest']).split(':')[1]}={val(m['Source'])}" for m in r.get('FieldMap', []) if 'Id' not in m['Dest'].get('Value', ''))
                print(f"       -> {r.get('Type')} {fm}")

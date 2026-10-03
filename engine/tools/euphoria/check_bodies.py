#!/usr/bin/env python3
"""Compare GTA's five NM XML body tables with their loader-initialized captured state.

Layout and transform normalization: GTA Enhanced 1.0.1158.13 loader 0x2115b60;
engine [img+0x4f45dd8], definitions [engine+0x10], stride 0x90. No game runs.
"""
import argparse
import math
import sys
import pathlib
import struct
import xml.etree.ElementTree as X

parser=argparse.ArgumentParser()
inputs=parser.add_mutually_exclusive_group(required=True)
inputs.add_argument('--capture',type=pathlib.Path,help='held call directory with base.txt/pre.bin')
inputs.add_argument('--memory',type=pathlib.Path,help='complete TSMEM001 game memory dump')
parser.add_argument('--assets',type=pathlib.Path,default=pathlib.Path('data/scratch/euphoria/nm-assets'),
                    help='five common.rpf_data_naturalmotion_<name>.xml files from vehtool')
args=parser.parse_args()
cap=args.capture
raw = (cap / 'pre.bin').read_bytes() if cap else b''
pages = {struct.unpack_from('<Q', raw, i)[0]: raw[i+16:i+4112] for i in range(0, len(raw), 4112)}

def read(a, n):
    out = bytearray()
    while n:
        p = a & ~4095
        k = min(n, 4096 - (a-p))
        out.extend(pages[p][a-p:a-p+k])
        a += k
        n -= k
    return bytes(out)

def q(a):
    return struct.unpack('<Q', read(a, 8))[0]

def f(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]

def normalize(v):
    length = f(math.sqrt(f(f(f(v[0]*v[0]) + f(v[1]*v[1])) + f(v[2]*v[2]))))
    scale = f(1/length) if length else 0.0
    return [f(x*scale) for x in v]

def cross(a, b):
    return [f(f(a[(i+1)%3]*b[(i+2)%3]) - f(a[(i+2)%3]*b[(i+1)%3])) for i in range(3)]

base = int((cap/'base.txt').read_text(), 16) if cap else 0
if args.memory:
    sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
    from gta_memory import GtaMemory
    memory=GtaMemory(args.memory)
    base=memory.image_base
    def read(a,n):
        out=bytearray()
        while n:
            p=a&~4095;k=min(n,4096-(a-p));data=memory.page(p)
            if data is None:raise KeyError(hex(p))
            out.extend(data[a-p:a-p+k]);a+=k;n-=k
        return bytes(out)
engine = q(base+0x4f45dd8)
assets = q(engine+0x10)
diffs = []
words = bools = missing = 0

def compare(label, address, expected, boolean=False):
    global words, bools, missing
    try:
        actual = read(address, len(expected))
    except KeyError:
        missing += len(expected)
        return
    if boolean:
        bools += len(expected)
        if actual != expected:
            diffs.append((label, hex(address), expected.hex(), actual.hex()))
    else:
        for i in range(0, len(expected), 4):
            words += 1
            if actual[i:i+4] != expected[i:i+4]:
                diffs.append((label+f'+{i:x}', hex(address+i), expected[i:i+4].hex(), actual[i:i+4].hex()))

for name in ('fred', 'wilma', 'fred_large', 'wilma_large', 'alien'):
    start_words, start_bools, start_missing = words, bools, missing
    root = X.parse(args.assets/f'common.rpf_data_naturalmotion_{name}.xml').getroot()
    asset = assets + int(root.findtext('id'))*0x90
    compare(name+'/name', asset, root.findtext('name').encode().ljust(8, b'\0'))
    compare(name+'/counts', asset+8, struct.pack('<2i', len(root.findall('onedof')), len(root.findall('threedof'))))
    float_fields = ('BodyBuoyancyMultiplier', 'DragMultiplier', 'WeightBeltMultiplier')
    compare(name+'/body', asset+0x84, struct.pack('<3f', *[float(root.findtext(s)) for s in float_fields]))
    ordinal = 0
    for kind, stride, pointer in (('onedof', 32, 0x20), ('threedof', 68, 0x28)):
        for index, n in enumerate(root.findall(kind)):
            ordinal = int(n.findtext('jointNumber'))+1
            addr = q(asset+pointer) + index*stride
            compare(name+'/'+n.attrib['name']+'/indices', addr, struct.pack('<2i', int(n.findtext('parentIndex')), ordinal))
            if kind == 'onedof':
                fields = ('minangle', 'maxangle', 'defaultleanforcecap', 'defaultmusclestiffness', 'defaultmuscledamping', 'defaultmusclestrength')
                compare(name+'/'+n.attrib['name']+'/settings', addr+8, struct.pack('<6f', *[float(n.findtext(s)) for s in fields]))
            else:
                fields = ('minfirstleanangle', 'maxfirstleanangle', 'minsecondleanangle', 'maxsecondleanangle', 'mintwistangle', 'maxtwistangle', 'softlimitfirstleanmultiplier', 'softlimitsecondleanmultiplier', 'softlimittwistmultiplier', 'defaultleanforcecap', 'defaulttwistforcecap', 'defaultmusclestiffness', 'defaultmuscledamping', 'defaultmusclestrength')
                flags = ('reversefirstleanmotor', 'reversesecondleanmotor', 'reversetwistmotor')
                compare(name+'/'+n.attrib['name']+'/reverse', addr+8, bytes(n.findtext(s)=='true' for s in flags), True)
                compare(name+'/'+n.attrib['name']+'/settings', addr+12, struct.pack('<14f', *[float(n.findtext(s)) for s in fields]))
    for i, n in enumerate(root.findall('bodyPart')):
        compare(name+'/'+n.attrib['name']+'/buoyancy', asset+0x30+i*4, struct.pack('<f', float(n.findtext('PartBuoyancyMultiplier'))))
        rows = [[f(float(n.find('transform').find(f'r{r}').attrib[f'c{c}'])) for c in range(3)] for r in range(4)]
        rows[2] = normalize(rows[2])
        rows[0] = normalize(cross(rows[1], rows[2]))
        rows[1] = cross(rows[2], rows[0])
        expected = struct.pack('<16f', *[v for row in rows for v in (*row, 0.0)])
        compare(name+'/'+n.attrib['name']+'/transform', q(asset+0x10)+i*64, expected)
    print(name, words-start_words, bools-start_bools, missing-start_missing)
print(f'nm_bodies: {words} words, {bools} boolean bytes, {missing} missing bytes, '
      f'{len(diffs)} mismatches -> {"FAIL" if missing or diffs else "PASS"}')
for diff in diffs[:20]:
    print(diff)

raise SystemExit(1 if missing or diffs else 0)

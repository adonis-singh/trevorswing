#!/usr/bin/env python3
"""Disassembles the first instructions of every slot of a vtable in a GTA5_Enhanced.exe memory dump
(anim/loader/dump.cpp). Usage: vtdump.py <image.bin> <pattern with lea rax,[vtable] at +0> [slots]"""
import re
import struct
import sys

import capstone

d = open(sys.argv[1], 'rb').read()
pe = struct.unpack('<I', d[0x3c:0x40])[0]
BASE = struct.unpack('<Q', d[pe + 0x30:pe + 0x38])[0]
rx = b''.join(b'.' if t == '?' else re.escape(bytes([int(t, 16)])) for t in sys.argv[2].split())
off = [m.start() for m in re.finditer(rx, d, re.S)][0]
vt = off + 7 + struct.unpack('<i', d[off + 3:off + 7])[0]
print(f"base {BASE:#x} vtable rva {vt:#x}")
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
for i in range(int(sys.argv[3]) if len(sys.argv) > 3 else 80):
    f = struct.unpack('<Q', d[vt + 8 * i:vt + 8 * i + 8])[0]
    if not BASE <= f < BASE + len(d):
        print(i, 'end', hex(f))
        break
    r = f - BASE
    ins = list(md.disasm(d[r:r + 64], f))[:7]
    print(i, hex(r), ' ; '.join(f'{x.mnemonic} {x.op_str}' for x in ins))

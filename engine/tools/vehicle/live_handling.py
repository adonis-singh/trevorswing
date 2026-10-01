"""Dump every CHandlingData (and its sub-handling objects) from a running GTA (engine-vehicle session).

  python3 engine/tools/vehicle/live_handling.py <out.bin>
Format: u32 count, then per entry: u64 address, 0x170 bytes, u32 sub count, per sub: u64 address, u32 type (vf result
not read: raw), 0x100 bytes.
Handling list: atArray at img+0x4359470 (pointer) / +0x4359478 (u16 count), as 0xe1fd50 (handling by index, model info +0x4b8) reads it.
"""
import struct
import sys

sys.path.insert(0, __file__.rsplit("/", 1)[0])
from session import re  # noqa: E402

base = int(re("base").split()[1], 16)


def peek(addr, n):
    expr = f"img+{addr - base:#x}" if addr >= base else f"img-{base - addr:#x}"
    r = re(f"peek {expr} {n}").split()
    assert r[0] == "ok", r
    return bytes.fromhex(r[2])


arr, = struct.unpack("<Q", peek(base + 0x4359470, 8))
cnt, = struct.unpack("<H", peek(base + 0x4359478, 2))
ptrs = struct.unpack(f"<{cnt}Q", peek(arr, 8 * cnt))
out = [struct.pack("<I", cnt)]
for p in ptrs:
    h = peek(p, 0x170)
    sub, scnt = struct.unpack_from("<QH", h, 0x158)
    out.append(struct.pack("<Q", p) + h + struct.pack("<I", scnt))
    sp = struct.unpack(f"<{scnt}Q", peek(sub, 8 * scnt)) if scnt else ()
    for s in sp:
        out.append(struct.pack("<Q", s) + (peek(s, 0x100) if s else bytes(0x100)))
open(sys.argv[1], "wb").write(b"".join(out))
print(cnt, "handling entries")

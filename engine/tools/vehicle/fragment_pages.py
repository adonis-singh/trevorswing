#!/usr/bin/env python3
"""Recover a .yft's resource pages from a GTA dump for the fragment placement oracle.

  fragment_pages.py <memory.bin> <raw.yft> <system flags hex> <graphics flags hex> <out.tsfp>

The raw file and flags come from vehtool extract. TSFP0001 stores the live image base,
flags, page count and fragment-store slot, then {file address, size, live address,
raw bytes, live bytes} for each page. Game data stays under data/.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from bound_pages import pages  # noqa: E402
from gta_memory import GtaMemory  # noqa: E402

# FragmentStore, vtable 0x2612080: vf12 0x930010 reads this pool; slot +0 root, +0xc name hash.
STORE = 0x3ED6308


def main(memory, raw_path, system_flags, graphics_flags, output):
    m = GtaMemory(memory)
    raw = Path(raw_path).read_bytes()
    system_flags, graphics_flags = int(system_flags, 16), int(graphics_flags, 16)
    pg = pages(system_flags, 0x50000000) + pages(graphics_flags, 0x60000000)
    system_size = sum(size for file, size in pg if file < 0x60000000)

    def offset(file):
        return file - 0x50000000 if file < 0x60000000 else system_size + file - 0x60000000

    if not pg or pg[0][0] != 0x50000000 or sum(size for _, size in pg) != len(raw):
        raise ValueError("resource flags do not match the raw file size")

    def read(addr, size):
        result = bytearray()
        while size:
            page = m.page(addr & ~0xFFF)
            if page is None:
                raise ValueError(f"address {addr:#x} absent from {memory}")
            n = min(size, 0x1000 - (addr & 0xFFF))
            result += page[addr & 0xFFF:(addr & 0xFFF) + n]
            addr += n
            size -= n
        return bytes(result)

    def q(addr):
        return struct.unpack("<Q", read(addr, 8))[0]

    name_addr = struct.unpack_from("<Q", raw, 0x58)[0]
    name_start = offset(name_addr)
    if not 0 <= name_start < len(raw):
        raise ValueError("fragment name is outside the resource")
    name = raw[name_start:raw.index(b"\0", name_start)]
    pool, flags, count, stride = struct.unpack("<QQII", read(m.image_base + STORE + 0x40, 24))
    matches = []
    for i in range(count):
        if read(flags + i, 1)[0] & 0x80:
            continue
        root = q(pool + stride * i)
        if not root:
            continue
        try:
            if read(q(root + 0x58), len(name) + 1) == name + b"\0":
                matches.append((i, root))
        except ValueError:
            continue
    if len(matches) != 1:
        raise ValueError(f"{name!r}: expected one loaded fragment, found {len(matches)}")
    slot, root = matches[0]
    # pgBase's page map (0x127bce0..0x127bd46): counts at +8/+9, then
    # live address | log2(size >> 13), or 32 for a page smaller than 0x2000.
    page_map = q(root + 8)
    counts = read(page_map + 8, 2)
    expected = bytes((sum(file < 0x60000000 for file, _ in pg), sum(file >= 0x60000000 for file, _ in pg)))
    if counts != expected:
        raise ValueError(f"page map counts {list(counts)} do not match flags {list(expected)}")
    live = {}
    for i, (file, size) in enumerate(pg):
        desc = q(page_map + 0x10 + 8 * i)
        code = (size >> 13).bit_length() - 1 if size >= 0x2000 else 32
        if desc & 0x3F != code:
            raise ValueError(f"page {file:#x}: descriptor size class {desc & 0x3F} != {code}")
        live[file] = desc & ~0x3F
    if live[0x50000000] != root:
        raise ValueError("page map's first page is not the fragment root")

    # Read every page before creating output, so an incomplete dump cannot produce a fixture.
    captured = [read(live[file], size) for file, size in pg]
    path = Path(output)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as f:
        f.write(b"TSFP0001" + struct.pack("<QIIQQ", m.image_base, system_flags, graphics_flags, len(pg), slot))
        for (file, size), game in zip(pg, captured):
            f.write(struct.pack("<QQQ", file, size, live[file]))
            f.write(raw[offset(file):offset(file) + size])
            f.write(game)
    print(f"{name.decode()}: slot {slot}, root {root:#x}, {len(pg)} pages, {len(raw)} bytes -> {path}")


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    main(*sys.argv[1:])

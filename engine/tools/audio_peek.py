#!/usr/bin/env python3
"""Read-only snapshot of GTA's audio metadata stores (game objects 0x3f3de80, mixer 0x3fa0028) from a running game with
the TrevorSwingRE hook, for the chunk set and order tse::audio::loadMetadata should load (docs/re-gta/audio.md).
Touches nothing, so it can run inside anyone's GTA session.

  python3 engine/tools/audio_peek.py

Writes data/recordings/gta/audio_peek.json: per store the 0x80-byte manager, and per chunk its 0x78-byte record, path,
data block, index and bucket table, all hex.
"""
import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402

STORES = {"game": 0x3f3de80, "mixer": 0x3fa0028}
PIECE = 0x10000


def peek(base: int, addr: int, size: int) -> bytes:
    """size bytes at addr; the DLL's expressions take addresses relative to the image (img+/-offset)."""
    out = b""
    for o in range(0, size, PIECE):
        d = addr + o - base
        reply = ctl.send("peek", f"img+{d:#x}" if d >= 0 else f"img-{-d:#x}", str(min(PIECE, size - o))).split()
        if reply[0] != "ok":
            raise RuntimeError(f"peek 0x{addr + o:x}: {' '.join(reply)}")
        out += bytes.fromhex(reply[2])
    return out


def u(b: bytes, o: int, n: int) -> int:
    return int.from_bytes(b[o:o + n], "little")


def main():
    base = int(ctl.send("base").split()[1], 16)
    out = {}
    for name, rva in STORES.items():
        mgr = peek(base, base + rva, 0x80)
        count = u(mgr, 8, 2)
        records = peek(base, u(mgr, 0, 8), count * 0x78)
        chunks = []
        for i in range(count):
            r = records[i * 0x78:(i + 1) * 0x78]
            path = peek(base, u(r, 8, 8), 0x100).split(b"\0")[0].decode() if u(r, 8, 8) else ""
            chunks.append({
                "record": r.hex(), "path": path,
                "data": peek(base, u(r, 0x10, 8), u(r, 0x18, 4)).hex(),
                "index": peek(base, u(r, 0x20, 8), u(r, 0x1c, 4) * 8).hex(),
                "buckets": peek(base, u(r, 0x28, 8), 0x800).hex() if u(r, 0x28, 8) else "",
            })
            print(f"{name} {i}: {path} data {u(r, 0x18, 4)} objects {u(r, 0x1c, 4)}", flush=True)
        out[name] = {"manager": mgr.hex(), "chunks": chunks}
    path = REPO / "data/recordings/gta/audio_peek.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(out))
    print(f"wrote {path}")


if __name__ == "__main__":
    main()

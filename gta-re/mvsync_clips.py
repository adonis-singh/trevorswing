#!/usr/bin/env python3
"""Names the clips of an mvsync recording from the running game (same game run as the recording).

  mvsync_clips.py <session>

Writes data/recordings/gta/<session>/clips.txt: `<clip ptr hex> <name>` for every clip pointer in the sync_pf
node dumps. The name is the crClip's atString at +0x18 (pointer, u16 length), e.g. `pack:/walk.clip`; `-` when
empty (another clip class, vtable different from the dictionary clips').
"""
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "harness"))
import recording as R  # noqa: E402

sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402


def main():
    path = REPO / "data/recordings/gta" / sys.argv[1]
    rec = R.load(str(path), {"sync_pf"})
    hook = next(h for h in rec.hooks.values() if h.name == "sync_pf")
    label = {d.id: d.label for d in hook.dumps}
    clips = set()
    for c in rec.calls:
        for x in c.dumps:
            if x.ok and label[x.id].startswith("n"):
                clips.add(struct.unpack_from("<Q", x.data, 0)[0])
    base = int(ctl.send("base").split()[1], 16)

    def peek(addr, n):
        e = f"img+{addr - base:#x}" if addr >= base else f"img-{base - addr:#x}"
        return bytes.fromhex(ctl.send("peek", e, str(n)).split()[2])

    lines = []
    for p in sorted(clips - {0}):
        s, n = struct.unpack_from("<QH", peek(p + 0x18, 10))
        lines.append(f"{p:x} {peek(s, n).decode() if n else '-'}")
    (path / "clips.txt").write_text("\n".join(lines) + "\n")
    print(f"{len(lines)} clips -> {path / 'clips.txt'}")


main()

#!/usr/bin/env python3
"""Who writes the player's blended mover DOFs: hardware write watchpoints on the frame the mover extraction 0x15c7340
reads (docs/re-gta/locomotion.md), in a running gta-re session with gta-re/hook/specs/mover.spec loaded.

  python3 engine/tools/gta_framewatch.py [ms per watch, default 1500]

Records 5 frames to find the player's extractor (the mover_extract call whose out pointer r8 is [player+0x50]), then
for both frames of its frame table watches the mover translation and rotation DOFs (4 bytes each) and prints the
writers with their callers. Output also goes to data/engine/re/framewatch.txt.
"""
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "harness"))
import ctl  # noqa: E402
import recording  # noqa: E402


BASE = None


def at(addr):
    """Absolute address as a spec expression (expressions have no bare-number atom)."""
    d = addr - BASE
    return f"img+{d:#x}" if d >= 0 else f"img-{-d:#x}"


def peek(expr, n):
    _, addr, hexs = ctl.send("peek", expr, str(n)).split()
    return bytes.fromhex(hexs)


def main():
    global BASE
    ms = sys.argv[1] if len(sys.argv) > 1 else "1500"
    BASE = int(ctl.send("base").split()[1], 16)
    out_ptr = struct.unpack("<Q", peek("[[img+0x434a958]+8]+0x50", 8))[0]
    ctl.send("rec_start", "ew_framewatch")
    ctl.send("wait_frames", "5")
    ctl.send("rec_stop")
    rec = recording.load(REPO / "data/recordings/gta/ew_framewatch", hooks={"mover_extract"})
    hook = next(h for h in rec.hooks.values() if h.name == "mover_extract")
    regs_id = next(d.id for d in hook.dumps if d.label == "regs" and d.phase == 0)
    ex = None
    for c in rec.calls:
        if c.phase != 0:
            continue
        r = recording.regs(next(d for d in c.dumps if d.id == regs_id).data)
        if r["r8"] == out_ptr:
            ex = r["rcx"]
    if ex is None:
        sys.exit(f"no mover_extract call with r8 == [player+0x50] = {out_ptr:#x}")
    exb = peek(at(ex), 0x50)
    toff, roff = struct.unpack_from("<H", exb, 0x3c)[0], struct.unpack_from("<H", exb, 0x48)[0]
    table = struct.unpack("<Q", peek(f"[{at(ex)}+0x20]", 8))[0]
    frames = struct.unpack("<QQ", peek(at(table), 16))
    lines = [f"player extractor {ex:#x} out {out_ptr:#x} translation +{toff:#x} rotation +{roff:#x} frames "
             + " ".join(f"{f:#x}" for f in frames)]
    for i, f in enumerate(frames):
        if not f:
            continue
        buf = struct.unpack("<Q", peek(f"[{at(f)}+0x48]", 8))[0]
        for name, off in (("translation", toff), ("rotation", roff)):
            reply = ctl.send("watchw", at(buf + off), "4", ms, timeout=60)
            lines.append(f"frame{i} {name} {buf + off:#x}: {reply}")
    text = "\n".join(lines)
    print(text)
    (REPO / "data/engine/re").mkdir(parents=True, exist_ok=True)
    (REPO / "data/engine/re/framewatch.txt").write_text(text + "\n")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""The MSM2 process a host tuning snapshot's pointer words belong to, for tests/host/answer_diff --tuning-source.

  tuning_source.py <tuning .tst> <session>     writes <tuning .tst>.source

tuning.py copies HeroSwingConfig and the low / high / fixed swing setups from the first trk_update call of a recording,
pointer words included: they are addresses in that recording's MSM2 process. The first trk_update call of <session>
must hold exactly the .tst's config and setup bytes (tuning.py's selection), else this fails. The .source file keeps
that call's image base and its readable pre memory dumps, so answer_diff can say which object a host pointer word
names (an image RVA, or an offset in a dump with the same label).

File (text): "TSTSRC01", "recording <session> <rec.bin bytes>", "image_base <hex>", then per dump
"dump <label> <address hex> <bytes hex>".
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tuning  # noqa: E402

ENTRY_BYTES = sum(size for labels in tuning.ENTRY.values() for size in labels.values())


def tst_setups(b):
    """The three swing setups (0x3c0 bytes + drag records) of a TSTUNE02 file, in order low, high, fixed."""
    assert b[:8] == b"TSTUNE02"
    o = 8 + 0x780 + 0x10a0 + 9

    def counted(stride):
        nonlocal o
        (n,) = struct.unpack_from("<I", b, o)
        o += 4 + n * stride
        return b[o - n * stride:o]

    counted(0x20)
    counted(0x20)
    counted(0x18)
    o += ENTRY_BYTES
    for stride in (0x18, 0x18, 0x18, 0x18, 0x28):
        counted(stride)
    out = []
    for _ in range(3):
        s = b[o:o + 0x3c0]
        o += 0x3c0
        out.append((s, counted(0x30)))
    return b[8 + 0x780:8 + 0x780 + 0x10a0], out


def main():
    tst, session = Path(sys.argv[1]), sys.argv[2]
    src = Path(session) if Path(session).is_absolute() else tuning.ROOT / "data/recordings" / session
    cfg, setups = tst_setups(tst.read_bytes())
    upd = tuning.scan(src)["update"]
    alt = upd["pre swflag"][2][0] != 0
    if upd["pre swcfg1" if alt else "pre swcfg0"][2] != cfg:
        sys.exit(f"{session}: first trk_update HeroSwingConfig differs from {tst}")
    psp = upd["pre psp"][2]
    f28, f48 = struct.unpack_from("<Q", psp, 0x60)[0], struct.unpack_from("<Q", psp, 0x80)[0]
    flag = upd["pre psflag"][2][0] != 0
    for name, (s, drag) in zip(("ee8", "ec8", "f08"), setups):
        name = "f48" if f48 else "f28" if flag and f28 else name
        n = struct.unpack_from("<I", upd[f"pre ps{name}"][2], 0x1d0)[0]
        if upd[f"pre ps{name}"][2] != s or (n and upd[f"pre dr{name}"][2][:n * 0x30] != drag):
            sys.exit(f"{session}: first trk_update setup ps{name} differs from {tst}")
    out = Path(str(tst) + ".source")
    with open(src / "rec.bin", "rb") as f:
        head = f.read(32)
    image_base = struct.unpack_from("<Q", head, 8)[0]
    lines = ["TSTSRC01", f"recording {session} {(src / 'rec.bin').stat().st_size}", f"image_base {image_base:#x}"]
    for label, (ok, addr, data) in sorted(upd.items()):
        if ok and label.startswith("pre ") and label != "pre regs":
            lines.append(f"dump {label[4:]} {addr:#x} {data.hex()}")
    out.write_text("\n".join(lines) + "\n")
    print(f"{out}: {session} image base {image_base:#x}, {len(lines) - 3} dumps")


if __name__ == "__main__":
    main()

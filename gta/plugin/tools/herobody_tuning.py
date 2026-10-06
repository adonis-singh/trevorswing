#!/usr/bin/env python3
"""The hero's body sizes for the GTA host (msm2host/hitreact.h HeroBodyTuning).

  herobody_tuning.py <out> <session>   e.g. data/gta/tuning/herobody.tshb dev/hitref-body

From a recording of data/scratch/claude-hitreact/explore.spec: the first body_cfg call (0x107c610's HeroMoverConfig:
'mcfg' cfg +0x48 -> +0x3c0, 0x90 bytes: DefaultBodySize at +0x60, the BodySizeList's count at +0x88; 'list' its
0x30-byte items: +0x08 Type (the mode), +0x10 MoverBodySize) and the scale of the first hmm_vf16 call (xmm2).

File (little endian): "TSHB0001", scale (f32), DefaultBodySize (0x20 bytes, header zeroed), u32 count, then count x
(u32 mode, MoverBodySize (0x20 bytes, header zeroed)).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402


def size(b):
    return b"\0" * 8 + b[8:0x20]


def main():
    out, sess = Path(sys.argv[1]), sys.argv[2]
    src = Path(sess) if Path(sess).is_absolute() else ROOT / "data/recordings" / sess
    it = recording.stream(src, {"body_cfg", "hmm_vf16"})
    rec = next(it)
    cfg = scale = None
    for c in it:
        if not isinstance(c, recording.Call) or c.phase:
            continue
        h = rec.hooks[c.hook]
        lab = {d.id: d.label for d in h.dumps}
        d = {lab[x.id]: bytes(x.data) for x in c.dumps if x.ok}
        if h.name == "body_cfg" and cfg is None and "mcfg" in d and "list" in d:
            cfg = d
        if h.name == "hmm_vf16" and scale is None and "regs" in d:
            scale = struct.unpack_from("<f", recording.regs(d["regs"])["xmm"][2])[0]
        if cfg and scale is not None:
            break
    if cfg is None or scale is None:
        sys.exit(f"{sess}: no body_cfg / hmm_vf16 call")
    n = struct.unpack_from("<I", cfg["mcfg"], 0x88)[0]
    items = [(struct.unpack_from("<I", cfg["list"], 0x30 * i + 8)[0], size(cfg["list"][0x30 * i + 0x10:0x30 * i + 0x30]))
             for i in range(n)]
    blob = b"TSHB0001" + struct.pack("<f", scale) + size(cfg["mcfg"][0x60:0x80]) + struct.pack("<I", n)
    blob += b"".join(struct.pack("<I", m) + s for m, s in items)
    out.write_bytes(blob)
    for m, s in items:
        print(m, " ".join(f"{v:.3f}" for v in struct.unpack_from("<6f", s, 8)))
    print(f"wrote {out} ({len(blob)} bytes), scale {scale}, default",
          " ".join(f"{v:.3f}" for v in struct.unpack_from("<6f", cfg["mcfg"], 0x68)))


if __name__ == "__main__":
    main()

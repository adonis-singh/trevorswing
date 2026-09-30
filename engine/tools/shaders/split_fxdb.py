"""Splits GTA V Enhanced's shader database (update2.rpf common/shaders/fxdb/sga_win32_60_final.awc, "SGD2") into
DXIL containers. Each container is preceded by [u8 name length][name, NUL-terminated][u8 kind][u32 size]; the
metadata after each container is not decoded. Names repeat (one program per effect that uses it, 12,405 containers,
3,735 names), so files are named by container index: <out>/<index:05d>_<name>.dxil, plus <out>/index.tsv (name, kind,
size, offset; row = container index).
Usage: split_fxdb.py <sga_win32_60_final.awc> <out_dir>
"""
import struct
import sys
from pathlib import Path

src, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
b = src.read_bytes()
assert b[:4] == b"SGD2"
rows = []
o = b.find(b"DXBC", 8)
while o != -1:
    size = struct.unpack_from("<I", b, o + 24)[0]
    assert struct.unpack_from("<I", b, o - 4)[0] == size, f"size prefix mismatch at {o}"
    kind = b[o - 5]
    end = o - 6  # NUL of the name
    assert b[end] == 0
    name = None
    for L in range(2, 256):
        p = end + 1 - L - 1
        if p >= 0 and b[p] == L:
            name = b[p + 1:end].decode("latin1")
            if name.isprintable():
                break
            name = None
    assert name, f"no name at {o}"
    (out / f"{len(rows):05d}_{name}.dxil").write_bytes(b[o:o + size])
    rows.append(f"{name}\t{kind}\t{size}\t{o}\n")
    o = b.find(b"DXBC", o + size)
(out / "index.tsv").write_text("".join(rows))
print(f"{len(rows)} containers -> {out}")

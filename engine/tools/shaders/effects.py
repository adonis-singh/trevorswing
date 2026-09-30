"""Map GTA V Enhanced effects (shader names as used by materials, e.g. "normal_spec") to their programs.

The fxdb (`sga_win32_60_final.awc`) stores all program containers first, grouped by stage in this order:
vertex (count = the u32 after "SGD2"), pixel, domain, hull, compute. After them come the effects:
  [u8 len][name, NUL][u32 ?][u32 nVS][nVS x u32 VS index][u32 nPS][nPS x u32 PS index][u32 nCS]...
Indices are per stage (PS index i is the i-th pixel-shader container).

Usage: effects.py <fxdb.awc> <split_dir with index.tsv> <out.tsv> <effect> [<effect> ...]
Writes: effect, stage, list position, container index, program name. The deferred G-buffer program of an effect is taken to be
the first PS_Deferred* in its pixel-shader list (programs are listed in order of first use by the techniques,
and deferred_draw is the first deferred technique; inferred, not decoded from the pass records).
"""
import struct
import sys
from pathlib import Path


def main():
    fxdb, split, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    b = fxdb.read_bytes()
    assert b[:4] == b"SGD2"
    n_vs = struct.unpack_from("<I", b, 4)[0]
    rows = [l.split("\t")[0] for l in (split / "index.tsv").read_text().splitlines()]
    assert rows[n_vs - 1].startswith("VS_") and rows[n_vs].startswith("PS_"), (rows[n_vs - 1], rows[n_vs])
    lines = []
    for eff in sys.argv[4:]:
        key = bytes([len(eff) + 1]) + eff.encode() + b"\0"
        hits = []
        p = b.find(key, len(b) // 2)
        while p >= 0:
            hits.append(p)
            p = b.find(key, p + 1)
        if len(hits) != 1:
            raise SystemExit(f"{eff}: {len(hits)} effect headers")
        p = hits[0] + len(key) + 4
        n = struct.unpack_from("<I", b, p)[0]
        vs = struct.unpack_from(f"<{n}I", b, p + 4)
        p += 4 + 4 * n
        n = struct.unpack_from("<I", b, p)[0]
        ps = struct.unpack_from(f"<{n}I", b, p + 4)
        for k, i in enumerate(vs):
            lines.append(f"{eff}\tvs\t{k}\t{i:05d}\t{rows[i]}")
        for k, i in enumerate(ps):
            lines.append(f"{eff}\tps\t{k}\t{n_vs + i:05d}\t{rows[n_vs + i]}")
        deferred = [f"{n_vs + i:05d}_{rows[n_vs + i]}" for i in ps if rows[n_vs + i].startswith("PS_Deferred")]
        print(f"{eff:40s} {deferred[0] if deferred else '-'}")
    out.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()

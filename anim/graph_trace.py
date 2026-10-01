#!/usr/bin/env python3
"""The swing's graph request and its grid variables per frame, from both games, for side-by-side labels.

MSM2 (a recording with the anim.spec hooks): the swing processor's latest layer-0 Request class on the hero graph
(layers from peter.tsag, names from peter_classes.tsv, anim/class_names.py), and the values of that class's X and
Lean variables (peter_clips.tsv) after the frame's SetVariable calls.
GTA (a plugin CSV row): the clip set of anim_blend, and X and Lean as the weighted sum of its three corners' grid
values (the weights are barycentric, so this gives back the graph's values clamped to the grid).

  anim/graph_trace.py <msm2 session dir>   one line per frame: frame class X Lean
"""
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

SWING_LO, SWING_HI = 0x1329F00, 0x132F400  # HeroStateSwing processor code (tests/animgraph/graph_test.cpp)
CELL = re.compile(r"^(.*?)(?:_x(-?\d+))?_l(-?\d+)$")


GRAPH = ROOT / "data/anim/graph"


def baked() -> dict[int, tuple[int, int]]:
    """class hash -> (X variable hash or 0, Lean variable hash)."""
    out = {}
    for line in open(GRAPH / "peter_clips.tsv"):
        f = line.rstrip("\n").split("\t")
        out[int(f[0], 16)] = (int(f[4], 16), int(f[6], 16))
    return out


def layers() -> dict[int, int]:
    """class hash -> layer (class record words 0 and 12 in peter.tsag)."""
    b = (GRAPH / "peter.tsag").read_bytes()
    assert b[:8] == b"TSAG0002", b[:8]
    (n,) = struct.unpack_from("<I", b, 8)
    o, out = 12, {}
    for _ in range(n):
        w = struct.unpack_from("<20I", b, o)
        (size,) = struct.unpack_from("<I", b, o + 80)
        out[w[0]] = w[12]
        o += 84 + size
    return out


def msm2(sdir: Path) -> dict[int, tuple[str, float | None, float | None]]:
    """recording frame -> (class name lowercased, X or None, Lean or None), from the first layer-0 swing request on."""
    rec = recording.load(sdir, {"anim_request", "anim_setvar"})
    grid, layer = baked(), layers()
    names = {int(h, 16): n.lower() for h, n in (l.rstrip("\n").split("\t") for l in open(GRAPH / "peter_classes.tsv"))}
    dump = {h.id: {d.label: d.id for d in h.dumps if d.phase == 0} for h in rec.hooks.values()}
    name = {h.id: h.name for h in rec.hooks.values()}
    by_frame: dict[int, list] = {}
    for c in rec.calls:
        if c.phase:
            continue
        d = {x.id: x.data for x in c.dumps}
        r = recording.regs(d[dump[c.hook]["regs"]])
        ret = struct.unpack_from("<Q", d[dump[c.hook]["ret"]])[0] - rec.image_base
        by_frame.setdefault(c.frame, []).append((name[c.hook], r, ret))
    graph, cls, var, out = None, None, {}, {}
    for f in sorted(by_frame):
        for n, r, ret in by_frame[f]:
            if n == "anim_request" and SWING_LO <= ret < SWING_HI:
                graph = r["rcx"]
                if layer[r["r8"] & 0xFFFFFFFF] == 0:
                    cls = r["r8"] & 0xFFFFFFFF
            elif n == "anim_setvar" and graph is not None and r["rcx"] == graph:
                var[r["rdx"] & 0xFFFFFFFF] = struct.unpack_from("<f", r["xmm"][2])[0]
        if cls is None:
            continue
        xv, lv = grid.get(cls, (0, 0))
        out[f] = (names[cls], var.get(xv) if xv else None, var.get(lv) if lv else None)
    return out


def gta(row: dict) -> tuple[str, float | None, float] | None:
    """Plugin CSV row -> (clip set, X or None, Lean), or None when no graph blend plays."""
    if row["anim_blend"] == "-":
        return None
    cells = [CELL.match(c).groups() for c in row["anim_blend"].split("|")]
    w = [float(v) for v in row["anim_weights"].split("|")]
    x = None if cells[0][1] is None else sum(wi * int(c[1]) for wi, c in zip(w, cells)) / 100
    return re.sub(r"_f[0-9a-f]{8}$", "", cells[0][0]), x, sum(wi * int(c[2]) for wi, c in zip(w, cells)) / 100


def label(t: tuple[str, float | None, float | None]) -> str:
    name, x, lean = t
    return name + ("" if x is None else f"  X {x:.2f}") + ("" if lean is None else f"  Lean {lean:.2f}")


if __name__ == "__main__":
    for f, t in sorted(msm2(Path(sys.argv[1])).items()):
        print(f, label(t))

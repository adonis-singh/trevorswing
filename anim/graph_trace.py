#!/usr/bin/env python3
"""The swing's graph request and its grid variables per frame, from both games, for side-by-side labels.

MSM2 (a recording with the anim.spec hooks): the swing processor's latest layer-0 Request class on the hero graph
(layers from peter.tsag, names from peter_classes.tsv, anim/class_names.py), and the values of that class's X and
Lean variables (peter_clips.tsv) after the frame's SetVariable calls.
GTA (a plugin CSV row): the clip set of anim_blend, and X and Lean as the weighted sum of its three corners' grid
values (the weights are barycentric, so this gives back the graph's values clamped to the grid).

  anim/graph_trace.py <msm2 session dir>   one line per frame: frame class X Lean
"""
import mmap
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

SWING_LO, SWING_HI = 0x1329F00, 0x132F400  # HeroStateSwing processor code (tests/animgraph/graph_test.cpp)
CELL = re.compile(r"^(.*?)(?:_x(-?\d+))?(?:_l(-?\d+))?$")


GRAPH = ROOT / "data/anim/graph"


def baked(graph_dir: Path = GRAPH) -> dict[int, tuple[int, int]]:
    """class hash -> (X variable hash or 0, Lean variable hash)."""
    out = {}
    for line in open(graph_dir / "peter_clips.tsv"):
        f = line.rstrip("\n").split("\t")
        out[int(f[0], 16)] = (int(f[4], 16), int(f[6], 16))
    return out


def class_records(graph_dir: Path = GRAPH, hero: str = "peter"):
    """Native TSAG0003 words/node blobs (anim/graph_data.py); no GTA bake or clip cache."""
    if hero not in ("peter", "miles"):
        raise ValueError(f"unknown graph hero: {hero}")
    b = (graph_dir / f"{hero}.tsag").read_bytes()
    assert b[:8] == b"TSAG0003", b[:8]
    (n,) = struct.unpack_from("<I", b, 8)
    o = 12
    for _ in range(n):
        w = struct.unpack_from("<20I", b, o)
        (size,) = struct.unpack_from("<I", b, o + 80)
        if o + 84 + size > len(b):
            raise ValueError(f"truncated {hero} graph class {w[0]:08x}")
        yield w, memoryview(b)[o + 84:o + 84 + size]
        o += 84 + size


def layers(graph_dir: Path = GRAPH, hero: str = "peter") -> dict[int, int]:
    """class hash -> native layer (class record words 0 and 12)."""
    return {w[0]: w[12] for w, _ in class_records(graph_dir, hero)}


def native_grid(graph_dir: Path = GRAPH, hero: str = "peter") -> dict[int, tuple[int, int]]:
    """Native X/Lean bindings for comparison. X uses bake_classes.x_var's documented diagnostic priority."""
    # Name hashes from crc32_name; node sizes/binding targets from ClassDef and Graph::SetInstanceVar.
    priority = (0x31b78a49, 0x14049a0b, 0xfc348363, 0x4c4ff823, 0x76830dab, 0xe2320803, 0xe205dc76)
    lean = 0xf8d44865
    sizes = (0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68)
    out = {}
    for w, blob in class_records(graph_dir, hero):
        if w[12] != 0:
            continue
        off, axes, fields = 0, set(), {}
        for _ in range(w[5]):
            kind = blob[off + 4]
            if kind >= len(sizes) or not sizes[kind] or off + sizes[kind] > len(blob):
                raise ValueError(f"invalid {hero} class {w[0]:08x} node at {off:#x}")
            if kind in (5, 9):
                axes.add(off + (0x30 if kind == 5 else 0x2c))
            off += sizes[kind]
        for i in range(w[6]):
            h, _, target, flags = struct.unpack_from("<IHHB", blob, w[7] + 12 * i)
            targets = []
            if flags & 1:
                pos = target * 4
                while (target := struct.unpack_from("<H", blob, pos)[0]) != 0:
                    targets.append(target)
                    pos += 2
            elif target:
                targets.append(target)
            for target in targets:
                if target & 0x8000 or target * 4 + 4 > len(blob):
                    raise ValueError(f"unsupported {hero} class {w[0]:08x} binding target {target:#x}")
                fields[target * 4] = h
        blends = {h for field, h in fields.items() if field in axes}
        out[w[0]] = (next((h for h in priority if h in blends), 0), lean if lean in fields.values() else 0)
    return out


def pre_calls(sdir: Path, names: set[str]):
    """(hook name, frame, regs, return rva) of the pre records of the named hooks, in record order. The recording is
    memory-mapped (sessions are several GB) and only these records are decoded."""
    with open(sdir / "rec.bin", "rb") as fh, mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ) as b:
        assert b[:8] == b"TSREC001", b[:8]
        (base,) = struct.unpack_from("<Q", b, 8)
        hooks, o, n = {}, 32, len(b)  # hook id -> (name, regs dump id, ret dump id)
        while o + 8 <= n:
            typ, ln = struct.unpack_from("<II", b, o)
            o += 8
            if o + ln > n:
                break
            if typ == recording.HOOKDEF:
                p = b[o:o + ln]
                hid = struct.unpack_from("<I", p, 0)[0]
                name, q = recording._str(p, 13)
                (nd,) = struct.unpack_from("<H", p, q)
                q, ids = q + 2, {}
                for _ in range(nd):
                    did, phase, _, _ = struct.unpack_from("<HBBI", p, q)
                    label, q = recording._str(p, q + 8)
                    _, q = recording._str(p, q)
                    if phase == 0:
                        ids[label] = did
                if name in names:
                    hooks[hid] = (name, ids["regs"], ids["ret"])
            elif typ == recording.CALL:
                hid, phase = struct.unpack_from("<IB", b, o)
                if phase == 0 and hid in hooks:
                    name, regs_id, ret_id = hooks[hid]
                    (frame,) = struct.unpack_from("<Q", b, o + 20)
                    (nd,) = struct.unpack_from("<H", b, o + 36)
                    q, d = o + 38, {}
                    for _ in range(nd):
                        did, _, _, ln2, _ = struct.unpack_from("<HBBIQ", b, q)
                        d[did] = b[q + 16:q + 16 + ln2]
                        q += 16 + ln2
                    yield name, frame, recording.regs(d[regs_id]), struct.unpack_from("<Q", d[ret_id])[0] - base
            o += ln


def class_names(graph_dir: Path = GRAPH, hero: str = "peter") -> dict[int, str]:
    return {int(h, 16): n.lower() for h, n in (l.rstrip("\n").split("\t") for l in open(graph_dir / f"{hero}_classes.tsv"))}


def msm2_graph(sdir: Path, graph_dir: Path = GRAPH, hero: str = "peter") -> dict[int, tuple[int, dict[int, float]]]:
    """recording frame -> (class hash, every variable set so far on the swing's graph: hash -> float value), from
    the first layer-0 swing request on. The class is the latest recorded layer-0 request on the swing's graph (the
    swing processor's, or another state's entry request such as the jump OnEnter's release class); int variables
    (SwingRelease_Mirror) are absent."""
    layer = layers(graph_dir, hero)
    by_frame: dict[int, list] = {}
    for name, frame, r, ret in pre_calls(sdir, {"anim_request", "anim_setvar"}):
        by_frame.setdefault(frame, []).append((name, r, ret))
    graph, cls, var, out = None, None, {}, {}
    for f in sorted(by_frame):
        for n, r, ret in by_frame[f]:
            if n == "anim_request":
                if SWING_LO <= ret < SWING_HI:
                    graph = r["rcx"]
                # requests of hashes that are no class in peter.tsag (testset swing_launch 5540: 0xd1efb282) set none
                if graph is not None and r["rcx"] == graph and layer.get(r["r8"] & 0xFFFFFFFF) == 0:
                    cls = r["r8"] & 0xFFFFFFFF
            elif n == "anim_setvar" and graph is not None and r["rcx"] == graph:
                var[r["rdx"] & 0xFFFFFFFF] = struct.unpack_from("<f", r["xmm"][2])[0]
        if cls is not None:
            out[f] = (cls, dict(var))
    return out


def msm2(sdir: Path) -> dict[int, tuple[str, float | None, float | None]]:
    """recording frame -> (class name lowercased, X or None, Lean or None) of msm2_graph's class and variables."""
    grid, names, out = baked(), class_names(), {}
    for f, (cls, var) in msm2_graph(sdir).items():
        xv, lv = grid.get(cls, (0, 0))
        out[f] = (names.get(cls, f"class {cls:08x}"), var.get(xv) if xv else None, var.get(lv) if lv else None)
    return out


def gta(row: dict) -> tuple[str, float | None, float | None] | None:
    """Plugin CSV row -> (clip set, X or None, Lean or None), or None when no graph blend plays."""
    if row["anim_blend"] == "-":
        return None
    cells = [CELL.match(c).groups() for c in row["anim_blend"].split("|")]
    w = [float(v) for v in row["anim_weights"].split("|")]

    def axis(i):
        return None if cells[0][i] is None else sum(wi * int(c[i]) for wi, c in zip(w, cells)) / 100

    return re.sub(r"_f[0-9a-f]{8}$", "", cells[0][0]), axis(1), axis(2)


def label(t: tuple[str, float | None, float | None]) -> str:
    name, x, lean = t
    return name + ("" if x is None else f"  X {x:.2f}") + ("" if lean is None else f"  Lean {lean:.2f}")


if __name__ == "__main__":
    for f, t in sorted(msm2(Path(sys.argv[1])).items()):
        print(f, label(t))

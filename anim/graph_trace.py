#!/usr/bin/env python3
"""The hero's graph request and its grid variables per frame, for side-by-side labels.

MSM2: identify the graph from actor-matched Idle/Run state snapshots, or the Swing caller in legacy captures.
Read its latest layer-0 Request and float SetVariable calls. Native per-hero TSAG supplies layers/bindings;
the legacy GTA labels additionally use peter_clips.tsv.
GTA (a plugin CSV row): the clip set of anim_blend, and X and Lean as the weighted sum of its three corners' grid
values (the weights are barycentric, so this gives back the graph's values clamped to the grid).

  anim/graph_trace.py <msm2 session dir>   one line per frame: frame class X Lean
"""
import json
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
    """Native class words/node blobs (anim/graph_data.py); no GTA bake or clip cache. The class section is the same in
    TSAG0003 (frozen captures' copies), TSAG0004 (which only adds clip group weights after it), TSAG0005 (which changes
    the clip records after it) and TSAG0006 (which adds the event type lists at the end)."""
    if hero not in ("peter", "miles"):
        raise ValueError(f"unknown graph hero: {hero}")
    b = (graph_dir / f"{hero}.tsag").read_bytes()
    assert b[:8] in (b"TSAG0003", b"TSAG0004", b"TSAG0005", b"TSAG0006"), b[:8]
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


def recorded_hero_graph(sdir: Path) -> int | None:
    """Native graph pointer proven by hero_update actor and its Idle/Run driver's cache dumps.

    Driver +10 is the actor; groot/gflags/g48 addresses come from [cache+50] in the committed state specs.
    Neither class names nor graph-request frequency establish ownership.
    """
    sources = {"run_dmotion": {"groot": 0x540, "gflags": 0xa0},
               "idle_dvf19": {"groot": 0x540}, "idle_dupdate": {"g48": 0x48}}
    meta_path = sdir / "session.json"
    meta = json.loads(meta_path.read_text()) if meta_path.exists() else {}
    start = meta.get("script_start_frame", 0) if meta.get("from_load") else 0
    stream = recording.stream(sdir, {"hero_update", *sources})
    rec = next(stream)
    actors, candidates = set(), set()
    for call in stream:
        if not isinstance(call, recording.Call) or call.phase or call.frame < start:
            continue
        hook = rec.hooks[call.hook]
        labels = {d.id: d.label for d in hook.dumps}
        dumps = {labels[d.id]: d for d in call.dumps}
        if hook.name == "hero_update":
            actor = dumps.get("actor")
            if actor and actor.ok and len(actor.data) == 8:
                actors.add(struct.unpack_from("<Q", actor.data)[0])
            continue
        drv = dumps.get("drv")
        if not drv or not drv.ok or len(drv.data) < 0x18:
            continue
        actor = struct.unpack_from("<Q", drv.data, 0x10)[0]
        graphs = {dumps[label].addr - offset for label, offset in sources[hook.name].items()
                  if label in dumps and dumps[label].ok and dumps[label].addr > offset}
        # Check the independently captured cache pointer too, when the Run hook has it.
        cache = dumps.get("cache")
        if cache and cache.ok and len(cache.data) >= 0x58 and len(drv.data) >= 0x130:
            if cache.addr != struct.unpack_from("<Q", drv.data, 0x128)[0]:
                raise ValueError(f"{sdir}: Run graph cache does not belong to its recorded driver")
            graphs.add(struct.unpack_from("<Q", cache.data, 0x50)[0])
        if len(graphs) > 1:
            raise ValueError(f"{sdir}: conflicting recorded graph pointers for actor {actor:#x}")
        if graphs:
            candidates.add((actor, graphs.pop()))
    if len(actors) > 1:
        raise ValueError(f"{sdir}: hero actor changed during graph comparison")
    graphs = {graph for actor, graph in candidates if actor in actors and graph}
    if len(graphs) > 1:
        raise ValueError(f"{sdir}: multiple graphs belong to the recorded hero actor")
    return next(iter(graphs), None)


def msm2_graph(sdir: Path, graph_dir: Path = GRAPH, hero: str = "peter") -> dict[int, tuple[int, dict[int, float]]]:
    """frame -> (latest requested layer-0 class, float variables) on the recorded hero graph.

    This is the request timeline, not proof that the class played; standalone CSV must report actual playback.
    Int variables (SwingRelease_Mirror) are absent. Legacy captures begin at the first Swing caller.
    """
    layer = layers(graph_dir, hero)
    by_frame: dict[int, list] = {}
    for name, frame, r, ret in pre_calls(sdir, {"anim_request", "anim_setvar"}):
        by_frame.setdefault(frame, []).append((name, r, ret))
    graph, cls, var, out = recorded_hero_graph(sdir), None, {}, {}
    for f in sorted(by_frame):
        for n, r, ret in by_frame[f]:
            if n == "anim_request":
                if graph is None and SWING_LO <= ret < SWING_HI:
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

    # The grid of the heaviest clip's class: during a crossfade the other priorities may hold another class's clips, and
    # the first priority can be faded out to weight 0 (skweb1-20261006-021042 5330: fall_cycle 0, combo_air_1 1).
    lead = cells[max(range(len(w)), key=lambda k: w[k])]
    own = [(wi, c) for wi, c in zip(w, cells) if c[0] == lead[0]]

    def axis(i):
        if lead[i] is None:
            return None
        return sum(wi * int(c[i]) for wi, c in own) / sum(wi for wi, _ in own) / 10000  # basis points

    return re.sub(r"_v[0-9a-f]{8}$", "", lead[0]), axis(1), axis(2)


def label(t: tuple[str, float | None, float | None]) -> str:
    name, x, lean = t
    return name + ("" if x is None else f"  X {x:.2f}") + ("" if lean is None else f"  Lean {lean:.2f}")


if __name__ == "__main__":
    for f, t in sorted(msm2(Path(sys.argv[1])).items()):
        print(f, label(t))

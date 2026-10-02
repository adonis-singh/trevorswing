#!/usr/bin/env python3
"""GTA LOS probes as the oracle for engine collision queries (tse_ray).

  gta_rays.py gen [out.json]              ray set around downtown spots (ground z from the engine) -> data/engine/rays/
  gta_rays.py gen2 [out.json]             second set: 14 spots, the traversal's probe on short segments, option bits alone
  gta_rays.py gen3 [out.json]             third set: props with untyped collision, static and dynamic, flags 1/16/256 alone
  gta_rays.py run <rayset.json>           session script (gta/harness/session.py): tp to each spot, fire every ray through
                                          the plugin's `ray` command, write $TS_SESSION_DIR/rays_gta.tsv
  gta_rays.py compare <rayset.json> <rays_gta.tsv>   runs tse_ray on the same rays and reports the differences

Rays: per spot a fan from Trevor's chest (24 headings x 3 pitches, 150 m), the horizontal fan again without the
glass/see-through options, a 5x5 grid of vertical probes (25 m spacing, 280 m long) with include flags 1, 16 and
256, and 60 random segments within 60 m. Trevor is ignored by GTA's probe (the plugin passes the player ped).
"""
import json
import math
import os
import random
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "data" / "build-head" / "latest" / "build" / "engine" / "tse_ray"
CACHE = Path(os.environ.get("TSE_CACHE", ROOT / "data" / "engine" / "cache"))
IPL = ROOT / "data" / "engine" / "ipl_active.txt"

SPOTS = [
    ("legion", 195.0, -933.0), ("mazebank", -66.0, -802.0), ("pillbox", 300.0, -590.0), ("vespucci", -250.0, -1000.0),
    ("westdt", -600.0, -700.0), ("south", 100.0, -1300.0), ("east", 450.0, -1000.0), ("burton", -600.0, -300.0),
]


def tse_ray(rays):
    """rays: list of (a, b, flags, opts) -> list of dict per ray."""
    inp = "".join(f"{a[0]!r} {a[1]!r} {a[2]!r} {b[0]!r} {b[1]!r} {b[2]!r} {f} {o}\n" for a, b, f, o in rays)
    out = subprocess.run([str(BIN), str(CACHE), str(IPL)], input=inp, capture_output=True, text=True, check=True).stdout
    return [parse(line) for line in out.splitlines()]


def parse(payload):
    return dict(kv.split("=", 1) for kv in payload.split() if "=" in kv)


def vec(s):
    return tuple(float(v) for v in s.split(","))


def gen(out):
    rng = random.Random(20261001)
    ground = tse_ray([((x, y, 400.0), (x, y, -50.0), 1, 7) for _, x, y in SPOTS])
    spots = []
    for (name, x, y), g in zip(SPOTS, ground):
        z = vec(g["pos"])[2]
        chest = (x, y, z + 1.0 + 0.5)  # tp puts the ped root about 1 m above the ground; chest 0.5 m above the root
        rays = []
        for pitch in (-15.0, 0.0, 25.0):
            for k in range(24):
                h, p = math.radians(k * 15.0), math.radians(pitch)
                d = (-math.sin(h) * math.cos(p), math.cos(h) * math.cos(p), math.sin(p))
                rays.append((chest, tuple(chest[i] + d[i] * 150.0 for i in range(3)), 1, 7))
        for k in range(24):
            h = math.radians(k * 15.0)
            rays.append((chest, (chest[0] - math.sin(h) * 150.0, chest[1] + math.cos(h) * 150.0, chest[2]), 1, 0))
        for flags in (1, 16, 256):
            for i in range(5):
                for j in range(5):
                    px, py = x + (i - 2) * 25.0, y + (j - 2) * 25.0
                    rays.append(((px, py, z + 250.0), (px, py, z - 30.0), flags, 7))
        for _ in range(60):
            a = (x + rng.uniform(-60, 60), y + rng.uniform(-60, 60), z + rng.uniform(-2, 60))
            b = (x + rng.uniform(-60, 60), y + rng.uniform(-60, 60), z + rng.uniform(-2, 60))
            rays.append((a, b, 1 | 16, 7))
        rays = [(tuple(round(v, 3) for v in a), tuple(round(v, 3) for v in b), f, o) for a, b, f, o in rays]
        spots.append({"name": name, "tp": [x, y, round(z + 1.0, 3)], "rays": rays})
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"spots": spots}))
    print(f"{out}: {sum(len(s['rays']) for s in spots)} rays at {len(spots)} spots")


SPOTS2 = SPOTS + [
    ("canals", -1050.0, -1000.0), ("rockford", -800.0, -200.0), ("textile", 420.0, -750.0), ("mission", 250.0, -1450.0),
    ("hawick", 300.0, -50.0), ("seoul", -700.0, -900.0),
]


def gen2(out):
    """The traversal's probe (GtaWorld: flags 1|2|16, options 7) on short segments like the hunter and collider cast, plus
    down probes with each option bit alone."""
    rng = random.Random(20261002)
    ground = tse_ray([((x, y, 400.0), (x, y, -50.0), 1, 7) for _, x, y in SPOTS2])
    spots = []
    for (name, x, y), g in zip(SPOTS2, ground):
        z = vec(g["pos"])[2]
        chest = (x, y, z + 1.5)
        rays = []
        for _ in range(240):
            a = (x + rng.uniform(-50, 50), y + rng.uniform(-50, 50), z + rng.uniform(-1, 70))
            d = [rng.gauss(0, 1) for _ in range(3)]
            n, length = math.sqrt(sum(v * v for v in d)), rng.uniform(2, 40)
            rays.append((a, tuple(a[i] + d[i] / n * length for i in range(3)), 1 | 2 | 16, 7))
        for pitch in (0.0, 45.0):
            for k in range(24):
                h, p = math.radians(k * 15.0 + 7.5), math.radians(pitch)
                d = (-math.sin(h) * math.cos(p), math.cos(h) * math.cos(p), math.sin(p))
                rays.append((chest, tuple(chest[i] + d[i] * 60.0 for i in range(3)), 1 | 2 | 16, 7))
        for opts in (1, 2, 4):
            for i in range(5):
                for j in range(5):
                    px, py = x + (i - 2) * 20.0 + 3.0, y + (j - 2) * 20.0 + 3.0
                    rays.append(((px, py, z + 250.0), (px, py, z - 30.0), 1 | 256, opts))
        rays = [(tuple(round(v, 3) for v in a), tuple(round(v, 3) for v in b), f, o) for a, b, f, o in rays]
        spots.append({"name": name, "tp": [x, y, round(z + 1.0, 3)], "rays": rays})
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"spots": spots}))
    print(f"{out}: {sum(len(s['rays']) for s in spots)} rays at {len(spots)} spots")


def gen3(out):
    """Probes onto props whose collision is untyped (tse_untyped_props), static (archetype without flag 0x20000, GTA
    places them as buildings) and dynamic (objects): per prop a segment whose first engine surface (all flags) is that
    prop, fired with include flags 1, 16, 256 and 1|16|256 alone. 12 spots = the 90 m cells with the most distinct
    static untyped archetypes."""
    rng = random.Random(20261003)
    lines = subprocess.run([str(BIN.parent / "tse_untyped_props"), str(CACHE), str(IPL)], capture_output=True, text=True,
                           check=True).stdout.splitlines()
    props = [(int(d), n, float(x), float(y), float(z)) for d, n, x, y, z, *_ in (line.split() for line in lines)]
    cells = {}
    for p in props:
        cells.setdefault((math.floor(p[2] / 90), math.floor(p[3] / 90)), []).append(p)
    best = sorted(cells.items(), key=lambda kv: -len({p[1] for p in kv[1] if not p[0]}))[:12]
    spots = []
    for (cx, cy), ps in best:
        x, y = (cx + 0.5) * 90.0, (cy + 0.5) * 90.0
        chosen = []
        for dyn, limit in ((0, 30), (1, 8)):
            by_name = {}
            for p in ps:
                if p[0] == dyn:
                    by_name.setdefault(p[1], []).append(p)
            names = sorted(by_name)
            rng.shuffle(names)
            chosen += [rng.choice(by_name[n]) for n in names[:limit]]
        cands = []
        for _, n, px, py, pz in chosen:
            cands.append((n, [((px, py, pz + 6.0), (px, py, pz - 1.0))] +
                          [((px + 3.0 * dx, py + 3.0 * dy, pz + h), (px - 0.5 * dx, py - 0.5 * dy, pz + h))
                           for h in (0.3, 1.0) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))]))
        flat = [(a, b, -1, 0) for _, segs in cands for a, b in segs]
        hits = tse_ray(flat)
        rays, k = [], 0
        for n, segs in cands:
            pick = None
            for a, b in segs:
                if pick is None and hits[k].get("hit") == "1" and hits[k].get("bound") == n:
                    pick = (a, b)
                k += 1
            if pick:
                rays += [(pick[0], pick[1], f, 0) for f in (1, 16, 256, 1 | 16 | 256)]
        ground = tse_ray([((x, y, 400.0), (x, y, -50.0), 1, 7)])[0]
        z = vec(ground["pos"])[2]
        rays = [(tuple(round(v, 3) for v in a), tuple(round(v, 3) for v in b), f, o) for a, b, f, o in rays]
        spots.append({"name": f"u{cx}_{cy}", "tp": [x, y, round(z + 1.0, 3)], "rays": rays})
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"spots": spots}))
    print(f"{out}: {sum(len(s['rays']) for s in spots)} rays at {len(spots)} spots")


def run(path):
    sys.path.insert(0, str(ROOT / "gta" / "harness"))
    import gtactl as g
    sdir = Path(os.environ["TS_SESSION_DIR"])
    rs = json.loads(Path(path).read_text())
    with open(sdir / "rays_gta.tsv", "w") as f:
        for s in rs["spots"]:
            x, y, z = s["tp"]
            state = g.send(f"tp {x} {y} {z} 0", 60)
            f.write(f"#spot {s['name']} {state}\n")
            for i, (a, b, flags, opts) in enumerate(s["rays"]):
                r = g.send("ray {} {} {} {} {} {} {} {}".format(*a, *b, flags, opts))
                f.write(f"{s['name']}\t{i}\t{r}\n")
            f.flush()
            print(s["name"], len(s["rays"]), "rays", flush=True)


def compare(path, tsv):
    rs = json.loads(Path(path).read_text())
    gta = {}
    for line in Path(tsv).read_text().splitlines():
        if line.startswith("#"):
            continue
        name, i, r = line.split("\t")
        gta[(name, int(i))] = parse(r)
    rows = []
    for s in rs["spots"]:
        eng = tse_ray([tuple(r) for r in s["rays"]])
        for i, (r, e) in enumerate(zip(s["rays"], eng)):
            if (s["name"], i) in gta:
                rows.append((s["name"], i, r, gta[(s["name"], i)], e))
    both = miss_both = only_gta = only_eng = 0
    errs = []
    worst = []
    for name, i, r, g, e in rows:
        gh, eh = g.get("hit") == "1", e.get("hit") == "1"
        if not gh and not eh:
            miss_both += 1
        elif gh and not eh:
            only_gta += 1
            worst.append((1e9, name, i, r, g, e))
        elif eh and not gh:
            only_eng += 1
            worst.append((1e9, name, i, r, g, e))
        else:
            both += 1
            d = math.dist(vec(g["pos"]), vec(e["pos"]))
            errs.append(d)
            worst.append((d, name, i, r, g, e))
    errs.sort()
    n = len(rows)
    print(f"{n} rays: both hit {both}, both miss {miss_both}, GTA only {only_gta}, engine only {only_eng}")
    if errs:
        q = lambda p: errs[min(len(errs) - 1, int(p * len(errs)))]
        print(f"hit position error (m): median {q(0.5):.4f}  p90 {q(0.9):.4f}  p99 {q(0.99):.4f}  max {errs[-1]:.4f}")
        for lim in (0.001, 0.01, 0.05, 0.25):
            print(f"  within {lim} m: {sum(1 for d in errs if d <= lim)} / {len(errs)}")
    worst.sort(key=lambda w: -w[0])
    finite = [w for w in worst if w[0] < 1e9]
    for d, name, i, r, g, e in [w for w in worst if w[0] >= 1e9] + finite[:20]:
        gd = f"gta pos={g.get('pos')} ent={g.get('kind')}:{g.get('name', g.get('entity'))}" if g.get("hit") == "1" else "gta miss"
        ed = (f"eng pos={e.get('pos')} {e.get('material')} {e.get('bound')} {e.get('entity')} type={e.get('type')} "
              f"inc={e.get('include')} {e.get('prim')} back={e.get('back')}") if e.get("hit") == "1" else "eng miss"
        print(f"  {name}#{i} flags={r[2]} opts={r[3]} d={d if d < 1e9 else 'inf'}: {gd} | {ed}")


if __name__ == "__main__":
    cmd = sys.argv[1]
    if cmd == "gen":
        gen(Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "data" / "engine" / "rays" / "rayset1.json")
    elif cmd == "gen2":
        gen2(Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "data" / "engine" / "rays" / "rayset2.json")
    elif cmd == "gen3":
        gen3(Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "data" / "engine" / "rays" / "rayset3.json")
    elif cmd == "run":
        run(sys.argv[2])
    elif cmd == "compare":
        compare(sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)

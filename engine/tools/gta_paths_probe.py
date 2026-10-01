#!/usr/bin/env python3
"""GTA session that reads CPathFind's loaded path regions out of the running game and records a batch of path natives.

  engine/tools/gta_paths_probe.py <out_dir> [--positions N]

Takes the gta5 lock as engine-traffic, installs TrevorSwingRE.asi, boots Trevor downtown (gta/harness/boot.py), calls
LOAD_ALL_PATH_NODES(true), waits until the region table stops changing, then writes for every non-null region pointer
(CPathFind 0x4426e10 + 0x1640, the 1024 map slots; island slots past them hold unreadable pointers in story mode):
  <out>/region_<slot>.bin   the 0x70-byte CPathRegion header followed by its nodes, links, junctions, heightmap bytes
                            and junction refs, each array at the pointer and count the header holds
and <out>/natives.tsv with GET_CLOSEST_VEHICLE_NODE (flags 0, 1) and GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING
(n 1..3) on a grid of downtown positions (out vectors as raw float bits). Stops the game and releases the lock.
"""
import os
import random
import struct
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
HARNESS = REPO / "gta/harness"
GTA = Path.home() / "Games/GTAV"
OWNER = "engine-traffic"
ENV = dict(os.environ, GTA_OWNER=OWNER)
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(HARNESS))
import ctl  # noqa: E402
import gtactl  # noqa: E402

TABLE = "img+0x4428450"


def peek(expr, size):
    r = ctl.send("peek", expr, str(size), timeout=60).split()
    return bytes.fromhex(r[2]) if size else b""


def table():
    return struct.unpack("<1024Q", peek(TABLE, 1024 * 8))


def dump_regions(out):
    for i, p in enumerate(table()):
        if not p:
            continue
        reg = f"[{TABLE}+{i * 8:#x}]"
        h = peek(reg, 0x70)
        nodes, nn, nv, np_, _, links, nl, _, juncs, hm, _, _, jrefs, nj0, nj1, _, nju, nhm = struct.unpack_from(
            "<16xQIIIIQIIQQIIQHHIII", h)
        parts = [h]
        for off, size in ((0x10, nn * 0x28), (0x28, nl * 8), (0x38, nju * 12), (0x40, nhm), (0x50, nj0 * 8)):
            parts.append(peek(f"[{reg}+{off:#x}]", size) if size else b"")
        (out / f"region_{i}.bin").write_bytes(b"".join(parts))
        print(f"region slot {i}: {nn} nodes ({nv} vehicle, {np_} ped), {nl} links, {nju} junctions")


def natives(out):
    rnd = random.Random(1)
    pos = [(rnd.uniform(-1100, 700), rnd.uniform(-1500, 100), rnd.uniform(10, 80)) for _ in range(int(ARGS.get("--positions", 200)))]
    with open(out / "natives.tsv", "w") as f:
        f.write("native\tx\ty\tz\targ\tresult\n")
        for x, y, z in pos:
            for flags in (0, 1):
                r = gtactl.send(f"native GET_CLOSEST_VEHICLE_NODE b f:{x!r} f:{y!r} f:{z!r} o:24 i:{flags} f:3.0 f:0.0")
                f.write(f"GET_CLOSEST_VEHICLE_NODE\t{x!r}\t{y!r}\t{z!r}\t{flags}\t{r}\n")
            for n in (1, 2, 3):
                r = gtactl.send(f"native GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING i f:{x!r} f:{y!r} f:{z!r} i:{n} o:24 o:8 o:8 i:1 f:3.0 f:0.0")
                f.write(f"GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING\t{x!r}\t{y!r}\t{z!r}\t{n}\t{r}\n")


def main(out):
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "lock", OWNER], check=True)
    try:
        subprocess.run(["make", "-s", "-C", str(REPO / "gta-re/hook"), "install"], check=True)
        for f in ("in.txt", "out.txt"):
            (ctl.CTL / f).unlink(missing_ok=True)
        subprocess.run([sys.executable, str(HARNESS / "boot.py")], check=True, cwd=HARNESS, env=ENV)
        for _ in range(600):
            if (ctl.CTL / "out.txt").exists():
                break
            time.sleep(0.5)
        print("TrevorSwingRE:", ctl.send("base", timeout=60))
        before = sum(1 for p in table() if p)
        print("regions loaded at boot:", before, gtactl.send("native LOAD_ALL_PATH_NODES b b:1"))
        last, stable = -1, 0
        while stable < 5:
            time.sleep(1)
            n = sum(1 for p in table() if p)
            stable = stable + 1 if n == last else 0
            last = n
        print("regions loaded after LOAD_ALL_PATH_NODES:", last)
        flags = peek("img+0x442b9f5", 2) + peek("img+0x442bb38", 1)
        (out / "pathfind_flags.txt").write_text("4be5 %d\n4be6 %d\n4d28 %d\n" % tuple(flags))
        print("CPathFind +0x4be5 +0x4be6 +0x4d28:", list(flags))
        dump_regions(out)
        natives(out)
    finally:
        subprocess.run([str(HARNESS / "gta.sh"), "stop"], env=ENV)
        for f in ("TrevorSwingRE.asi", "TrevorSwingRE.ini"):
            (GTA / f).unlink(missing_ok=True)
        subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "unlock"], check=True)


if __name__ == "__main__":
    ARGS = dict(zip(sys.argv[2::2], sys.argv[3::2]))
    main(Path(sys.argv[1]))

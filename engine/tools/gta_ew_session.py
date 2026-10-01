#!/usr/bin/env python3
"""engine-world's GTA recording session with the TrevorSwingRE hook DLL (gta-re/session.py's start/reset/stop under
the gta5 lock owner engine-world): loads frame, loco, phys, mover, clipeval and pedphys specs, records the locomotion
pads of gta-re/pads/testset as data/recordings/gta/ew_<pad>, fetches the page snapshot, runs collider_watch and the
LOS ray set 2 (data/engine/rays/rays2_session/rays_gta.tsv), stops the game.

  python3 engine/tools/gta_ew_session.py [pad ...]     (default: walk_stop run_stop sprint_stop turns terrain)
"""
import os
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "engine/tools"))
import ctl  # noqa: E402
import gta_framewatch  # noqa: E402
import gtactl  # noqa: E402
import session  # noqa: E402

OWNER = "engine-world"
SPECS = ["frame", "loco", "phys", "mover", "clipeval", "pedphys"]
PADS = REPO / "gta-re/pads/testset"


def collider_watch():
    """Writers of the walking player's physics state: write watchpoints (1.5 s each, all threads) on the collider
    [[player+0x50]+0x50] position +0x70 / velocity +0x80 and the entity matrix position ped +0x90, while walk_stop
    runs. Output: data/engine/re/colliderwatch.txt."""
    session.reset()
    setup = PADS / "walk_stop.gtactl"
    if setup.exists():
        for line in setup.read_text().splitlines():
            gtactl.send(line)
    ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
    ctl.send("wait_frames", "30")
    ped = gta_framewatch.peek("[img+0x434a958]+8", 8)
    col = gta_framewatch.peek("[[[img+0x434a958]+8]+0x50]+0x50", 8)
    ped, col = struct.unpack("<Q", ped)[0], struct.unpack("<Q", col)[0]
    gta_framewatch.BASE = int(ctl.send("base").split()[1], 16)
    ctl.send("script", str(PADS / "walk_stop.pad"))
    ctl.send("wait_frames", "60")
    lines = [f"player {ped:#x} collider {col:#x}"]
    for name, addr in (("collider+0x70", col + 0x70), ("collider+0x80", col + 0x80), ("ped+0x90", ped + 0x90)):
        reply = ctl.send("watchw", gta_framewatch.at(addr), "4", "1500", timeout=60)
        lines.append(f"{name} {addr:#x}: {reply}")
    ctl.send("wait_script", timeout=600)
    text = "\n".join(lines)
    print(text, flush=True)
    (REPO / "data/engine/re/colliderwatch.txt").write_text(text + "\n")


SNAP = REPO / "data/recordings/gta/ew_snapshot.bin"
TRACER = REPO / "build/ew/engine/tse_ped_dump_trace"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"


def fetch_snapshot(names, rounds=40):
    """Pages ProcessPhysics and the write-back need beyond the recordings: run the recorded pp_process and pp_post
    calls on the original code
    (tse_ped_dump_trace), read every page it reports missing from the live game with peek, repeat until nothing new
    is missing. Heap addresses are this game process's, so this runs in the session that recorded them."""
    base = int(ctl.send("base").split()[1], 16)
    have = set()
    if SNAP.exists():
        SNAP.unlink()
    miss = REPO / "data/scratch/engine-world/miss.txt"
    miss.parent.mkdir(parents=True, exist_ok=True)
    for r in range(rounds):
        want = set()
        for n in names:
            for hook in ("pp_process", "pp_post"):
                p = subprocess.run([str(TRACER), str(REPO / f"data/recordings/gta/ew_{n}"), str(DUMP), "--hook", hook,
                                    "--snap", str(SNAP), "--missing", str(miss)],
                                   capture_output=True, text=True, errors="replace")
                if p.returncode != 0:
                    print(f"round {r} {n} {hook}: tracer failed ({p.returncode}): {p.stderr.strip()}", flush=True)
                    return
                print(f"round {r} {n} {hook}: {p.stdout.splitlines()[0]}", flush=True)
                want |= {int(x, 16) for x in miss.read_text().split()}
        want -= have
        if not want:
            break
        with SNAP.open("ab") as f:
            for p in sorted(want):
                d = p - base
                try:
                    data = bytes.fromhex(ctl.send("peek", f"img+{d:#x}" if d >= 0 else f"img-{-d:#x}", "4096").split()[2])
                    f.write(struct.pack("<QQ", p, 0) + data)
                except RuntimeError as e:
                    if "unreadable" not in str(e):
                        raise
                    f.write(struct.pack("<QQ", p, 1) + bytes(4096))
        have |= want
        print(f"round {r}: fetched {len(want)} pages, {len(have)} in the snapshot", flush=True)


def main():
    pads = sys.argv[1:] or ["walk_stop", "run_stop", "sprint_stop", "turns", "terrain"]
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        # the plugin from HEAD, built while this session holds the gta5 lock (no game has the DLL loaded): a DLL
        # older than the committed tuning files fails at boot
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in SPECS:
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        for n in pads:
            session.reset()
            setup = PADS / f"{n}.gtactl"
            if setup.exists():
                for line in setup.read_text().splitlines():
                    print(" ", line, "->", gtactl.send(line), flush=True)
            ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
            ctl.send("wait_frames", "30")
            ctl.send("rec_start", f"ew_{n}")
            ctl.send("script", str(PADS / f"{n}.pad"))
            ctl.send("wait_script", timeout=600)
            print(n, ctl.send("rec_stop"), flush=True)
        fetch_snapshot([n for n in pads if n in ("walk_stop", "turns", "terrain")])
        collider_watch()
        rays = REPO / "data/engine/rays/rays2_session"
        rays.mkdir(parents=True, exist_ok=True)
        subprocess.run([sys.executable, str(REPO / "engine/tools/gta_rays.py"), "run",
                        str(REPO / "data/engine/rays/rayset2.json")], check=True, cwd=REPO / "gta/harness",
                       env=dict(os.environ, TS_SESSION_DIR=str(rays), GTA_OWNER=OWNER))
    finally:
        session.stop()


if __name__ == "__main__":
    subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER], check=True)
    main()

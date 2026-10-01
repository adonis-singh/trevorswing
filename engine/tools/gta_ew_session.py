#!/usr/bin/env python3
"""engine-world's GTA recording session with the TrevorSwingRE hook DLL (gta-re/session.py's start/reset/stop under
the gta5 lock owner engine-world): loads frame, loco, phys, mover, clipeval and pedphys specs, records the locomotion
pads of gta-re/pads/testset as data/recordings/gta/ew_<pad> with the wanted level held at 0, fetches the page
snapshot, watches which code writes the walking player's collider forces, stops the game.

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
import gtactl  # noqa: E402
import session  # noqa: E402

OWNER = "engine-world"
SPECS = ["frame", "loco", "phys", "mover", "clipeval", "pedphys"]
PADS = REPO / "gta-re/pads/testset"


SNAP = REPO / "data/recordings/gta/ew_snapshot.bin"
TRACER = REPO / "build/ew/engine/tse_ped_dump_trace"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"


def fetch_snapshot(names, rounds=40):
    """Pages ProcessPhysics, the write-back and 0x1b50640 need beyond the recordings: run the recorded pp_process, pp_post and pp_ground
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
            for hook in ("pp_process", "pp_post", "pp_ground"):
                p = subprocess.run([str(TRACER), str(REPO / f"data/recordings/gta/ew_{n}"), str(DUMP), "--hook", hook,
                                    "--snap", str(SNAP), "--missing", str(miss)],
                                   capture_output=True, text=True, errors="replace", timeout=300)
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


COLLIDER = "[[[[img+0x434a958]+8]+0x50]+0x50]"


def watch_forces():
    """Which code writes the player collider's force accumulator (+0x1e0..+0x1e8) and velocity (+0x80) while Trevor
    walks: ProcessPhysics leaves +950.6 N z, the integration job sees 0 (gravity) and an x/y force nothing hooked
    adds."""
    session.reset()
    print("  wanted 0 ->", gtactl.send("wanted 0"), flush=True)
    ctl.send("live", "0", "0", "0", "0", "32767", "0", "0")
    ctl.send("wait_frames", "120")
    for off in (0x1e8, 0x1e0, 0x1e4, 0x80):
        print(f"watchw collider+{off:#x}:", ctl.send("watchw", f"{COLLIDER}+{off:#x}", "4", "1500", timeout=60),
              flush=True)
    ctl.send("live", "0", "0", "0", "0", "0", "0", "0")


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
        print("maxwanted 0 ->", gtactl.send("maxwanted 0"), flush=True)
        for n in pads:
            session.reset()
            print("  wanted 0 ->", gtactl.send("wanted 0"), flush=True)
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
        watch_forces()
    finally:
        session.stop()


if __name__ == "__main__":
    subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER], check=True)
    main()

#!/usr/bin/env python3
"""engine-world's GTA recording session with the TrevorSwingRE hook DLL (gta-re/session.py's start/reset/stop under
the gta5 lock owner engine-world): loads frame, loco, phys, mover, clipeval and pedphys specs, records the locomotion
pads of gta-re/pads/testset as data/recordings/gta/ew_<pad> with the wanted level held at 0, fetches the page
snapshot, puts write watchpoints on the ped physics inputs (WATCH, into data/engine/re/pedwatch.txt), stops the game.

  python3 engine/tools/gta_ew_session.py [pad ...] [rayset.json ...]
      pads default to walk_stop run_stop sprint_stop turns terrain; each rayset is fired after the snapshot
      (gta_rays.py run) into data/engine/rays/<rayset>_session/rays_gta.tsv
"""
import os
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "engine/tools"))
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402
import gtactl  # noqa: E402
import gta_rays  # noqa: E402
import session  # noqa: E402

OWNER = "engine-world"
SPECS = ["frame", "loco", "phys", "mover", "clipeval", "pedphys"]
PADS = REPO / "gta-re/pads/testset"


SNAP = REPO / "data/recordings/gta/ew_snapshot.bin"
TRACER = REPO / "build/ew/engine/tse_ped_dump_trace"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"


def fetch_snapshot(names, rounds=40):
    """Pages ProcessPhysics, the write-back and 0x1b50640 need beyond the recordings: run the recorded pp_process,
    pp_post and pp_ground calls on the original code (tse_ped_dump_trace), read every page it reports missing from
    the live game with peek, repeat until nothing new is missing or a round makes no more calls return (calls that
    hang end at a different point each round and keep asking for new pages). Heap addresses are this game process's,
    so this runs in the session that recorded them."""
    base = int(ctl.send("base").split()[1], 16)
    have = set()
    if SNAP.exists():
        SNAP.unlink()
    miss = REPO / "data/scratch/engine-world/miss.txt"
    miss.parent.mkdir(parents=True, exist_ok=True)
    returned = None
    for r in range(rounds):
        want = set()
        now = {}
        for n in names:
            for hook in ("pp_process", "pp_post", "pp_ground"):
                p = subprocess.run([str(TRACER), str(REPO / f"data/recordings/gta/ew_{n}"), str(DUMP), "--hook", hook,
                                    "--snap", str(SNAP), "--missing", str(miss)],
                                   capture_output=True, text=True, errors="replace", timeout=300)
                if p.returncode != 0:
                    print(f"round {r} {n} {hook}: tracer failed ({p.returncode}): {p.stderr.strip()}", flush=True)
                    return
                print(f"round {r} {n} {hook}: {p.stdout.splitlines()[0]}", flush=True)
                now[n, hook] = int(p.stdout.split()[2])
                want |= {int(x, 16) for x in miss.read_text().split()}
        want -= have
        if not want or now == returned:
            break
        returned = now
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


PED = "[[img+0x434a958]+8]"
# words the ped physics translations read that other GTA code writes between their calls (ped_dump_trace --loop
# and --access on the 08:29 recordings, docs/re-gta/ped-physics.md)
WATCH = [(f"ped+{o:#x}", f"{PED}+{o:#x}") for o in (0x8, 0xdc, 0x320, 0x564, 0x588, 0x5b0, 0x1090, 0x1134, 0x14a0,
                                                     0x15c0, 0x1638)] + \
        [("ped_50+0x0", f"[{PED}+0x50]"), ("ped_50+0x60", f"[{PED}+0x50]+0x60"),
         ("motion_task+0x38", f"[{PED}+0x1898]+0x38"), ("motion_task+0x2ac", f"[{PED}+0x1898]+0x2ac"),
         ("motion_task+0x2b0", f"[{PED}+0x1898]+0x2b0"), ("ped_inst+0x50", f"[{PED}+0x30]+0x50"),
         ("pp_1290+0x104", f"[{PED}+0x1290]+0x104"),
         # collider from the simulator's pool on activation, cleared when the ped sleeps; level entry inst | state
         ("p50+0x50", f"[{PED}+0x50]+0x50"),
         ("lvl_inst+0x20", f"[[img+0x44696b8]+0x50]+0x30*w[[{PED}+0x30]+0x18]+0x20")] + \
        [(f"g{a:x}", f"img+{a:#x}") for a in (0x28d4b60, 0x2e97268, 0x2e97274, 0x2e97278, 0x2e9727c, 0x4353a8c)]


def watch(ms="1500"):
    """Hardware write watchpoints (watchw) on each WATCH word while the player walks, runs and stops; writers with
    their callers go to data/engine/re/pedwatch.txt."""
    pad = REPO / "data/scratch/engine-world/watch.pad"
    pad.parent.mkdir(parents=True, exist_ok=True)
    cycle = ["120 - 0 0 0 32767 0 0", "60 - 0 0 0 0 0 0", "120 A 0 0 0 32767 0 0", "60 - 0 0 0 0 0 0",
             "120 - 0 0 23170 23170 0 0", "60 - 0 0 0 0 0 0"]
    pad.write_text("\n".join(["60 - 0 0 0 0 0 0"] + cycle * 25) + "\n")
    session.reset()
    print("  wanted 0 ->", gtactl.send("wanted 0"), flush=True)
    ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
    ctl.send("wait_frames", "30")
    ctl.send("script", str(pad))
    lines = []
    for name, expr in WATCH:
        try:
            reply = ctl.send("watchw", expr, "4", ms, timeout=60)
        except RuntimeError as e:
            reply = f"error {e}"
        lines.append(f"{name} {reply}")
        print(lines[-1], flush=True)
    ctl.send("wait_script", timeout=900)
    out = REPO / "data/engine/re/pedwatch.txt"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n")


def main():
    args = sys.argv[1:]
    rays = [Path(a) for a in args if a.endswith(".json")]
    pads = [a for a in args if not a.endswith(".json")] or ["walk_stop", "run_stop", "sprint_stop", "turns", "terrain"]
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
        for r in rays:
            out = REPO / "data/engine/rays" / f"{r.stem}_session"
            out.mkdir(parents=True, exist_ok=True)
            os.environ["TS_SESSION_DIR"] = str(out)
            gta_rays.run(str(r))
        watch()
    finally:
        session.stop()


if __name__ == "__main__":
    subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER], check=True)
    main()

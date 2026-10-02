#!/usr/bin/env python3
"""engine-traffic's GTA recording session (gta-re/session.py start/reset/stop under the gta5 lock owner engine-traffic):
loads frame.spec, traffic_ai.spec and population.spec, teleports Trevor to Legion Square with the wanted level held at 0,
waits for the ambient population, records SECONDS of traffic with the pad neutral as data/recordings/gta/<name>, then
holds the main thread in the last recorded vehicle population call (the hook's hold), writes the game's memory there
(the hook's dump_memory, <name>/memory.bin), releases it and stops the game. Then, offline, it builds <name>/snap.bin
from the dump: tse_traffic_replay --missing on veh_ai's first VEH_AI_CALLS calls and on the population hooks' last
call (the held one, whose memory the dump is), the missing pages and the heap pages they point to added, until nothing
new is missing.

  python3 engine/tools/traffic/gta_traffic_session.py <name> [seconds (90)]
"""
import os
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import session  # noqa: E402  (gta-re's; before ctl, which puts gta/harness and its session.py first on the path)
import ctl  # noqa: E402
import gtactl  # noqa: E402
sys.path.insert(0, str(REPO / "engine/tools"))
from gta_memory import GtaMemory  # noqa: E402

OWNER = "engine-traffic"
REPLAY = (REPO / "data/build-head/latest").resolve() / "build/engine/tse_traffic_replay"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"
VEH_AI_CALLS = 400


def fetch_snapshot(name, rounds=40):
    rec = REPO / "data/recordings/gta" / name
    snap = rec / "snap.bin"
    mem = GtaMemory(rec / "memory.bin")
    snap.write_bytes(b"")
    have = set()
    runs = {"veh_ai": ["--calls", str(VEH_AI_CALLS)], "veh_population": ["--last", "1"], "ped_population": ["--last", "1"]}
    for r in range(rounds):
        want = set()
        for hook, args in runs.items():
            miss = rec / f"missing_{hook}.txt"
            p = subprocess.run([str(REPLAY), str(rec), str(DUMP), hook, *args, "--missing", str(miss)],
                               capture_output=True, text=True, errors="replace")
            if p.returncode not in (0, 1):
                sys.exit(f"snapshot round {r} {hook}: replay failed ({p.returncode}): {p.stdout.strip()[-2000:]}")
            print(f"snapshot round {r} {hook}: {next(l for l in p.stdout.splitlines() if ' calls, ' in l)}", flush=True)
            want |= {int(x, 16) for x in miss.read_text().split()}
        want -= have
        if not want:
            break
        with snap.open("ab") as f:
            for hop in range(2):  # the missing pages, then the heap pages they point to
                pointed = set()
                for page in sorted(want):
                    data = mem.page(page)
                    f.write(struct.pack("<QQ", page, data is None) + (data or bytes(4096)))
                    if data is not None:
                        pointed |= {v & ~0xfff for v in struct.unpack("<512Q", data)
                                    if v % 8 == 0 and 0x10000 <= v < 0x800000000000 and not mem.in_image(v)}
                have |= want
                want = {q for q in pointed if mem.page(q) is not None} - have
        print(f"snapshot round {r}: {len(have)} pages in the snapshot", flush=True)


def main(name, seconds):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in ("frame", "traffic_ai", "population"):
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        print("maxwanted 0 ->", gtactl.send("maxwanted 0"), flush=True)
        session.reset()
        print("wanted 0 ->", gtactl.send("wanted 0"), flush=True)
        ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
        ctl.send("wait_frames", "600", timeout=120)
        print("rec_start", ctl.send("rec_start", name), flush=True)
        ctl.send("wait_frames", str(30 * seconds), timeout=30 + 4 * seconds)
        print("hold", ctl.send("hold", "veh_population", timeout=60), flush=True)
        print("rec_stop", ctl.send("rec_stop", timeout=300), flush=True)
        print("dump_memory", ctl.send("dump_memory", str(REPO / f"data/recordings/gta/{name}/memory.bin"), timeout=600),
              flush=True)
        ctl.send("release")
        print("stats", ctl.send("stats"), flush=True)
    finally:
        session.stop()
    fetch_snapshot(name)


if __name__ == "__main__":
    lock = [sys.executable, str(REPO / "gta/harness/gtalock.py")]
    if subprocess.run(lock + ["require"], env=dict(os.environ, GTA_OWNER=OWNER)).returncode != 0:
        subprocess.run(lock + ["lock", OWNER], check=True)
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 90)

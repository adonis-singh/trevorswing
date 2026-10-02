#!/usr/bin/env python3
"""Pages a recorded hook's calls need beyond their dumps, taken from the memory the drive's game process left
(data/recordings/gta/<name>/memory.bin, the hook's dump_memory right after the recording; no game needed).

  python3 engine/tools/vehicle/fetch_snapshot.py <recording name> [rounds (25)]

Runs the recorded calls of HOOKS on the original code (tse_vehphys_replay --missing), takes every page it reports
missing together with the heap pages they point to, appends them to data/recordings/gta/<name>/snap.bin and repeats
until nothing new is missing. The snapshot pages are later than the calls; the calls' own dumps are mapped over them.
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from gta_memory import GtaMemory  # noqa: E402

REPO = Path(__file__).resolve().parents[3]
TRACER = (REPO / "data/build-head/latest/build/engine/tse_vehphys_replay").resolve()
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"
HOOKS = {"veh_physics": ("db8a00", []), "veh_control": ("dbbf90", []), "veh_ai": ("dd2140", []), "veh_probe": ("ddd700", ["--calls", "2400"]),
         "veh_probe_prep": ("ddd050", ["--calls", "2400"]), "veh_contact": ("ea58a0", ["--calls", "2400"]),
         "veh_vel": ("10768f0", ["--calls", "2400"]), "veh_post": ("e0ad80", ["--calls", "2400"]),
         "veh_post2": ("df1920", ["--calls", "2400"])}  # 4 calls per frame or more: the first 600 frames

name = sys.argv[1]
rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 25
rec = REPO / "data/recordings/gta" / name
snap, miss = rec / "snap.bin", rec / "missing.txt"
mem = GtaMemory(rec / "memory.bin")
snap.touch()
old = snap.read_bytes()
have = {struct.unpack_from("<Q", old, o)[0] for o in range(0, len(old), 16 + 4096)}
for r in range(rounds):
    want = set()
    for hook, (rva, extra) in HOOKS.items():
        p = subprocess.run([str(REPO / "tools/heavy.sh"), str(TRACER), str(rec), str(DUMP), "--hook", hook, "--rva", rva, "--missing", str(miss), *extra],
                           capture_output=True, text=True, errors="replace")
        if p.returncode not in (0, 1):
            sys.exit(f"round {r} {hook}: replay failed ({p.returncode}): {p.stderr.strip()}")
        print(f"round {r} {hook}: {next(l for l in p.stdout.splitlines() if ' calls, ' in l)}", flush=True)
        want |= {int(x, 16) for x in miss.read_text().split()}
    want -= have
    if not want:
        break
    taken = unreadable = 0
    with snap.open("ab") as f:
        for hop in range(2):  # the missing pages, then the heap pages they point to (the next link of a chain)
            pointed = set()
            for page in sorted(want):
                data = mem.page(page)
                f.write(struct.pack("<QQ", page, data is None) + (data or bytes(4096)))
                if data is None:
                    unreadable += 1
                    continue
                taken += 1
                pointed |= {v & ~0xfff for v in struct.unpack("<512Q", data)
                            if v % 8 == 0 and 0x10000 <= v < 0x800000000000 and not mem.in_image(v)}
            have |= want
            want = pointed - have
    print(f"round {r}: took {taken} pages ({unreadable} unreadable), {len(have)} in the snapshot", flush=True)
print(p.stdout)

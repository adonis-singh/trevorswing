#!/usr/bin/env python3
"""Pages a recorded hook's calls need beyond their dumps, taken from the memory the drive's game process left
(data/recordings/gta/<name>/memory.bin, the hook's dump_memory right after the recording; no game needed).

  python3 engine/tools/vehicle/fetch_snapshot.py <recording name>

Runs the recorded calls of HOOKS on the original code (tse_vehphys_replay --missing --memory memory.bin: every page
the snapshot lacks holds memory.bin's bytes under the dumps, and the ones a call used are listed), appends the listed
pages to data/recordings/gta/<name>/snap.bin, then runs again to show nothing is missing. The snapshot pages are later
than the calls; the calls' own dumps are mapped over them.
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
rec = REPO / "data/recordings/gta" / name
snap, miss = rec / "snap.bin", rec / "missing.txt"
mem = GtaMemory(rec / "memory.bin")
snap.touch()
old = snap.read_bytes()
have = {struct.unpack_from("<Q", old, o)[0] for o in range(0, len(old), 16 + 4096)}
for r in range(2):
    want = set()
    for hook, (rva, extra) in HOOKS.items():
        p = subprocess.run([str(REPO / "tools/heavy.sh"), str(TRACER), str(rec), str(DUMP), "--hook", hook, "--rva", rva, "--missing", str(miss),
                            "--memory", str(rec / "memory.bin"), *extra],
                           capture_output=True, text=True, errors="replace")
        if p.returncode not in (0, 1):
            sys.exit(f"round {r} {hook}: replay failed ({p.returncode}): {p.stderr.strip()}")
        print(f"round {r} {hook}: {next(l for l in p.stdout.splitlines() if ' calls, ' in l)}", flush=True)
        want |= {int(x, 16) for x in miss.read_text().split()}
    want -= have
    if r == 1:
        if want:
            sys.exit(f"still missing after the fill: {len(want)} pages")
        break
    unreadable = 0
    with snap.open("ab") as f:
        for page in sorted(want):
            data = mem.page(page)
            f.write(struct.pack("<QQ", page, data is None) + (data or bytes(4096)))
            unreadable += data is None
    have |= want
    print(f"took {len(want)} pages ({unreadable} unreadable), {len(have)} in the snapshot", flush=True)

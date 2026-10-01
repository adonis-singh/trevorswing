#!/usr/bin/env python3
"""Pages a recorded hook's calls need beyond their dumps, read from the live game (engine-vehicle session running,
the same game process that made the recording: heap addresses are that process's).

  python3 engine/tools/vehicle/fetch_snapshot.py <recording name> [rounds (40)]

Runs the recorded calls of HOOKS on the original code (tse_vehphys_replay --missing), reads every page it reports missing with
the recorder's peek, appends them to data/recordings/gta/<name>/snap.bin and repeats until nothing new is missing.
Pages already in snap.bin (an earlier fetch from the same process) are kept. The snapshot pages are later than the
calls; the calls' own dumps are mapped over them.
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from session import REPO, re  # noqa: E402

TRACER = REPO / "build/engine-vehicle/engine/tse_vehphys_replay"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"
HOOKS = {"veh_physics": ("db8a00", []), "veh_probe": ("ddd700", ["--calls", "1200"]),
         "veh_probe_prep": ("ddd050", ["--calls", "1200"]), "veh_contact": ("ea58a0", ["--calls", "1200"]),
         "veh_vel": ("10768f0", ["--calls", "1200"]), "veh_post": ("e0ad80", ["--calls", "1200"]),
         "veh_post2": ("df1920", ["--calls", "1200"])}  # 4 calls per frame or more: the first 300 frames

name = sys.argv[1]
rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 40
rec = REPO / "data/recordings/gta" / name
snap, miss = rec / "snap.bin", rec / "missing.txt"
base = int(re("base").split()[1], 16)
snap.touch()
old = snap.read_bytes()
have = {struct.unpack_from("<Q", old, o)[0] for o in range(0, len(old), 16 + 4096)}
for r in range(rounds):
    want = set()
    for hook, (rva, extra) in HOOKS.items():
        p = subprocess.run([str(TRACER), str(rec), str(DUMP), "--hook", hook, "--rva", rva, "--missing", str(miss), *extra],
                           capture_output=True, text=True, errors="replace", timeout=1800)
        if p.returncode not in (0, 1):
            sys.exit(f"round {r} {hook}: replay failed ({p.returncode}): {p.stderr.strip()}")
        print(f"round {r} {hook}: {next(l for l in p.stdout.splitlines() if ' calls, ' in l)}", flush=True)
        want |= {int(x, 16) for x in miss.read_text().split()}
    want -= have
    if not want:
        break
    with snap.open("ab") as f:
        for page in sorted(want):
            d = page - base
            try:
                data = bytes.fromhex(re(f"peek {f'img+{d:#x}' if d >= 0 else f'img-{-d:#x}'} 4096").split()[2])
                f.write(struct.pack("<QQ", page, 0) + data)
            except RuntimeError as e:
                if "unreadable" not in str(e):
                    raise
                f.write(struct.pack("<QQ", page, 1) + bytes(4096))
    have |= want
    print(f"round {r}: fetched {len(want)} pages, {len(have)} in the snapshot", flush=True)
print(p.stdout)

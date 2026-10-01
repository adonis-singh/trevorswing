#!/usr/bin/env python3
"""Pages a recorded hook's calls need beyond their dumps, read from the live game (engine-vehicle session running,
the same game process that made the recording: heap addresses are that process's).

  python3 engine/tools/vehicle/fetch_snapshot.py <recording name> [rounds (40)]

Runs the recorded veh_physics calls on the original code (tse_vehphys_replay --missing), reads every page it reports missing with
the recorder's peek, appends them to data/recordings/gta/<name>/snap.bin and repeats until nothing new is missing.
The snapshot pages are later than the calls; the calls' own dumps are mapped over them.
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from session import REPO, re  # noqa: E402

TRACER = REPO / "build/engine-vehicle/engine/tse_vehphys_replay"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"

name = sys.argv[1]
rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 40
rec = REPO / "data/recordings/gta" / name
snap, miss = rec / "snap.bin", rec / "missing.txt"
base = int(re("base").split()[1], 16)
snap.write_bytes(b"")
have = set()
for r in range(rounds):
    p = subprocess.run([str(TRACER), str(rec), str(DUMP), "--missing", str(miss)],
                       capture_output=True, text=True, errors="replace", timeout=1800)
    if p.returncode not in (0, 1):
        sys.exit(f"round {r}: replay failed ({p.returncode}): {p.stderr.strip()}")
    print(f"round {r}: {next(l for l in p.stdout.splitlines() if ' calls, ' in l)}", flush=True)
    want = {int(x, 16) for x in miss.read_text().split()} - have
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

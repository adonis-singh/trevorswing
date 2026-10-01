#!/usr/bin/env python3
"""Writes data/engine/vehicles/<recording>.spec: gta-re/hook/specs/vehicle.spec plus a per-call dump in veh_physics of
every page the recording's complete veh_physics calls read from the snapshot (tse_vehphys_replay --touched, sources
snapshot and snapshot-data). The snapshot is later than the calls, so pages that change while driving (the player's
CControl, timers, the physics level) are stale there. Heap addresses are the recording game process's: record with
this spec only in that process.

  python3 engine/tools/vehicle/session_spec.py <recording name>
"""
import re as regex
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from session import REPO, re  # noqa: E402

name = sys.argv[1]
rec = REPO / "data/recordings/gta" / name
touched = REPO / "data/engine/vehicles" / f"{name}.touched"
subprocess.run([str(REPO / "build/engine-vehicle/engine/tse_vehphys_replay"), str(rec),
                str(REPO / "data/gta-re/GTA5_Enhanced.dump.exe"), "--touched", str(touched)], check=True,
               capture_output=True)
base = int(re("base").split()[1], 16)
lines = []
for l in touched.read_text().splitlines():
    page, _, _, source = l.split()
    if source in ("snapshot", "snapshot-data"):
        d = int(page, 16) - base
        lines.append(f"  pre p{int(page, 16):x} {f'img+{d:#x}' if d >= 0 else f'img-{-d:#x}'} 0x1000\n")
spec = (REPO / "gta-re/hook/specs/vehicle.spec").read_text()
last = list(regex.finditer(r"^  pre d4ef0000 img\+0x4ef0000 0x1000\n", spec, regex.M))[-1]
out = REPO / "data/engine/vehicles" / f"{name}.spec"
out.write_text(spec[:last.end()] + "".join(lines) + spec[last.end():])
print(f"{len(lines)} pages -> {out}")

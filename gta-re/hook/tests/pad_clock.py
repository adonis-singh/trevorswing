#!/usr/bin/env python3
"""Verify production recorded PAD/watch bytes and actual XInput returns against authored rows."""
import csv
import os
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording

scratch = ROOT / "data/scratch/msm2-harness/gta-pad-clock"
(scratch / "data/recordings/gta").mkdir(parents=True, exist_ok=True)
steps, rows = [], []
for i in range(64):
    n = 1 + i % 4
    p = (0x8000 if i % 3 == 0 else 0, i * 3, i * 4,
         -30000 + i * 200, 30000 - i * 300, i * 101, -i * 97)
    steps.append(f"{n} 0x{p[0]:04x} " + " ".join(map(str, p[1:])) + " 0.016667 # dt ignored by pad, consumed by plugin")
    rows.extend([p] * n)
assert len(rows) == 160
(scratch / "script rows.pad").write_text("# same authored file for recorder/device clock\n" + "\n".join(steps) + "\n")
(scratch / "empty.pad").write_text("# empty\n")
env = dict(os.environ, WINEDEBUG="-all")
env.setdefault("WINEPREFIX", str(Path.home() / "Games/prefixes/msm2-harness-tests"))
with open(scratch / "run.log", "w") as log:
    subprocess.run(["wine", str(ROOT / "build/gta-re/pad_clock.exe"),
                    "Z:" + str(scratch).replace("/", "\\")], env=env, stdout=log, stderr=log, check=True, timeout=60)

def pad_bytes(p):
    return (p.buttons, p.lt, p.rt, p.lx, p.ly, p.rx, p.ry)

rec = recording.load(scratch / "data/recordings/gta/scheduled")
native = {}
for c in rec.calls:
    assert rec.hooks[c.hook].name == "frame" and c.phase == 0
    assert len(c.dumps) == 1 and c.dumps[0].ok
    native[c.frame] = struct.unpack("<I", c.dumps[0].data)[0]
with (scratch / "returns.csv").open() as f:
    returned = list(csv.DictReader(f))
assert len(rec.pads) == len(rec.frames) == len(rec.calls) == len(returned) > 250
previous_native, previous_pad, previous_packet = None, (0,) * 7, 0
duplicates, gaps, checks = 0, 0, 0
for p, actual in zip(rec.pads, returned):
    n = native[p.frame]
    expected = rows[n - 1000] if 1000 <= n < 1160 else (0,) * 7
    assert pad_bytes(p) == expected
    assert p.source == int(1000 <= n < 1160)
    assert int(actual["poll_frame"]) == p.frame and int(actual["native_frame"]) == n
    assert tuple(int(actual[k]) for k in ("buttons", "lt", "rt", "lx", "ly", "rx", "ry")) == expected
    packet = int(actual["packet"])
    assert packet == previous_packet + (expected != previous_pad)
    if previous_native is not None:
        if n == previous_native:
            duplicates += 1
            assert pad_bytes(p) == previous_pad and packet == previous_packet
        elif n > previous_native + 1:
            gaps += 1
    previous_native, previous_pad, previous_packet = n, expected, packet
    checks += 1
assert duplicates > 100 and gaps > 0
legacy = recording.load(scratch / "data/recordings/gta/legacy")
assert len(legacy.pads) == len(legacy.frames) == 161
for i, p in enumerate(legacy.pads):
    assert pad_bytes(p) == (rows[i] if i < 160 else (0,) * 7)
    assert p.source == int(i < 160)
    assert all(not d.ok for c in legacy.calls if c.frame == p.frame for d in c.dumps)
print((scratch / "run.log").read_text().strip())
print(f"PASS TSREC001 native watch/PAD/returned XInput: {checks} exact rows, {duplicates} duplicates, {gaps} gaps; legacy161 polls exact")

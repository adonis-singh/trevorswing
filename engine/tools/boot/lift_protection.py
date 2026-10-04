#!/usr/bin/env python3
"""Decode the actual guard entry, including its checked self-decrypted RDTSC slot."""
from pathlib import Path
import os
import sys

root = Path(__file__).resolve().parents[3]
os.chdir(root)
sys.path.insert(0, str(root / "engine/tools"))
import lift

image = lift.img()
# 54f1edc..54f1eef writes this four-byte slot before jumping there. The original
# guard oracle remains unpatched; only this decoder view sees the decrypted code.
if image.bytes(0x54fac, 4) != bytes.fromhex("48230424"):
    raise SystemExit("protection RDTSC slot source changed")
image.mem = image.mem.copy()
image.mem[0x54fac:0x54fb0] = list(bytes.fromhex("90900f31"))
image.buf = memoryview(image.mem)
lift.img = lambda: image
sys.argv = ["engine/tools/lift.py", "d8c8c0", "liftedCycleGuard", "->void",
            "--follow", "--open-sites", "--return-rewrites", "--guard-stack",
            "--text-pool", "--rdata-global", "--rsp-arg", "--export", "d8c8c0",
            "--extern", "5906b63", "--dispatch-fallback", "cycleContinuation(c,target)",
            "--executed", "engine/tools/boot/protection.executed"]
for target in "13fd6a 734679 cd02c9 d6efe9 d751f9 11d513a 12e51ba 1774c2a 1c5fa49 1ce6229 1da9039".split():
    sys.argv.extend(("--root", target))
print("// Regenerate: python3 engine/tools/boot/lift_protection.py > engine/src/boot/protection.inc")
print("// Decoder-only54fac overlay; runtime validates either native decrypted RDTSC/NOP ordering.")
lift.main()

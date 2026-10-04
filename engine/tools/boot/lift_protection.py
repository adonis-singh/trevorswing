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
slots = {0x54fac: "48230424", 0x21e6f7: "488d0424", 0x278497: "488b0424"}
image.mem = image.mem.copy()
for slot, original in slots.items():
    if image.bytes(slot, 4) != bytes.fromhex(original):
        raise SystemExit(f"protection RDTSC slot {slot:x} source changed")
    image.mem[slot:slot+4] = list(bytes.fromhex("90900f31"))
image.buf = memoryview(image.mem)
lift.img = lambda: image
sys.argv = ["engine/tools/lift.py", "d8c8c0", "liftedCycleGuard", "->void",
            "--follow", "--open-sites", "--return-rewrites", "--guard-stack",
            "--text-pool", "--rdata-global", "--rsp-arg", "--export", "d8c8c0",
            "--extern", "5906b63", "--root", "d90a30", "--export", "d90a30",
            "--extern", "1a6db12", "--gs", "gTeb",
            "--site", "21e6f9=zoneRdtsc(c,0x21e6f9);",
            "--site", "278499=zoneRdtsc(c,0x278499);",
            "--site", "53df036=zoneCompare(c,cf,zf,sf,of,pf);",
            "--site", "59629f9=zonePushFlags(c);",
            "--site", "5973681=wr<uint64_t>(g[4]-8,G(0x5973683));zoneExport(c,g[0],g[4]-8);",
            "--dispatch-fallback", "cycleContinuation(c,target)",
            "--executed", "engine/tools/boot/protection.executed"]
for slot in "5121404 51213f4 5122974 51215b4 51214b4 51213dc".split():
    sys.argv.extend(("--icall", f"{slot}=zoneImport(c,0x{slot},{{entry_rsp}});"))
for target in "13fd6a 734679 cd02c9 d6efe9 d751f9 11d513a 12e51ba 1774c2a 1c5fa49 1ce6229 1da9039 2adf1a 672a9a 14a23fe 18057f9 1a9545a 1bed40f 1cf7e3c 1d1bb23 1dc70aa 217b99a 581971e 595eb9b".split():
    sys.argv.extend(("--root", target))
print("// Regenerate: python3 engine/tools/boot/lift_protection.py > engine/src/boot/protection.inc")
print("// Decoder-only54fac overlay; runtime validates either native decrypted RDTSC/NOP ordering.")
lift.main()

#!/usr/bin/env python3
"""Perch targeting tuning snapshot for the GTA host (HostPerch, msm2host/perch.h), taken from MSM2 recordings made
with the perch_issue and launch specs. Each item is the first one found over the sessions in the order given.

  perch_tuning.py <out> <session> [<session> ...]      e.g. data/gta/tuning/perch.tpt dev/perch-issue-1

File (little endian): "TSPCH001", ZipToPerchScoringPrioritySet 0x100 (targeting config +0x48, gt_gather), the byte
0xb221e40 (gather traverse flag), u32 [0xb2159f0] (setup OnlyFlag22), then for setup modes 1, 2, 3:
ZipToPerchTargetingRangeData 0x24 (0x107d590) and ZipToPerchTargetingAngleData 0x48 (0x107d480), then the first
recorded HeroPerchTargeting 0xfc0 (ptf_update entry) and its address u64 (rebases Ranked). The number of distinct range / angle data per mode over the
sessions is printed (MSM2 looks them up by position; the host uses the first).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"gt_gather", "pi_range", "pi_angle", "ptf_update", "ptf_setup"}


def calls(path):
    rec = recording.load(path, HOOKS)
    names = {h.id: h.name for h in rec.hooks.values()}
    labels = {(h.id, d.id): (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    for c in rec.calls:
        d = {}
        for x in c.dumps:
            if x.ok:
                phase, label = labels[(c.hook, x.id)]
                d[("post " if phase else "pre ") + label] = x.data
        yield names[c.hook], c.phase, c.tid, d


def main():
    out = Path(sys.argv[1])
    found = {}
    seen = {}
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        mode = {}
        for name, phase, tid, d in calls(src):
            def take(key, label, size):
                if key not in found and label in d:
                    found[key] = d[label][:size]
            if name == "gt_gather" and phase == 0:
                take("mset", "pre mset", 0x100)
                take("glob", "pre glob", 1)
            elif name == "ptf_setup" and phase == 0:
                take("flag22", "pre glob", 4)
            elif name == "ptf_update" and phase == 0 and "pre t" in d:
                if "t" not in found:
                    take("t", "pre t", 0xfc0)
                    take("tp", "pre tp", 8)
            elif name in ("pi_range", "pi_angle"):
                if phase == 0:
                    mode[(name, tid)] = recording.regs(d["pre regs"])["r8"] & 0xffffffff
                else:
                    m = mode.pop((name, tid))
                    size = 0x24 if name == "pi_range" else 0x48
                    key = f"{name[3:]}{m}"
                    take(key, "post d", size)
                    seen.setdefault(key, set()).add(d["post d"][:size])
    need = ["mset", "glob", "flag22"] + [f"{k}{m}" for m in (1, 2, 3) for k in ("range", "angle")] + ["t", "tp"]
    missing = [k for k in need if k not in found]
    if missing:
        raise SystemExit(f"not in the sessions: {missing}")
    for k in sorted(seen):
        print(f"{k}: {len(seen[k])} distinct")
    b = bytearray(b"TSPCH001")
    for k in need:
        b += found[k]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(b))
    print(f"{out}: {len(b)} bytes")


if __name__ == "__main__":
    main()

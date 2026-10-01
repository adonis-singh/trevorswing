#!/usr/bin/env python3
"""Perch targeting tuning snapshot for the GTA host (HostPerch, msm2host/perch.h), taken from MSM2 recordings made
with the perch_issue and launch specs. Each item is the first one found over the sessions in the order given.

  perch_tuning.py <out> <session> [<session> ...]      e.g. data/gta/tuning/perch.tpt dev/perch-issue-2

File (little endian): "TSPCH001", ZipToPerchScoringPrioritySet 0x100 (targeting config +0x48, gt_gather), the byte
0xb221e40 (gather traverse flag), u32 [0xb2159f0] (setup OnlyFlag22), then for setup modes 1, 2, 3:
ZipToPerchTargetingRangeData 0x24 and ZipToPerchTargetingAngleData 0x48, then the first recorded HeroPerchTargeting
0xfc0 (ptf_update entry) and its address u64 (rebases Ranked).

Range / angle data: 0x107d590 / 0x107d480 take the entry of the mode (else the last mode-0 entry) from the override
list [config+0x48]+0x530, then from the region at the hero position (0x14535e0: actors with component 0xb260fd0,
none in LS), then from the default list +0x510. The snapshot does the same without the region step, from the lists
the pi_range / pi_angle hooks dump (range entries 0x28 at list +0x30, count +0x38; angle entries 0x48 at list
+0x40, count +0x48; the array field is absolute or, with bit 63 set, a 32-bit offset from the field, 0x3098730).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"gt_gather", "pi_range", "pi_angle", "ptf_update", "ptf_setup"}
LISTS = {"pi_range": (0x30, 0x28, 0x24), "pi_angle": (0x40, 0x48, 0x48)}  # array field, stride, data size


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
        yield names[c.hook], c.phase, d


def entries(d, which, hook):
    """Entries (bytes) of the list `which` ('d' default, 'o' override) dumped on a pi_range / pi_angle call."""
    field, stride, _ = LISTS[hook]
    addr = struct.unpack_from("<Q", d[f"pre {which}p"])[0]
    if addr == 0:
        return []
    head = d[f"pre {which}l"]
    v, count = struct.unpack_from("<QI", head, field)
    if v >> 63:
        off = field + struct.unpack("<i", struct.pack("<I", v & 0xffffffff))[0]
        if not 0 <= off <= len(head) - count * stride:
            raise SystemExit(f"{hook} list {which}: array at list{off:+#x} is outside the dumped window")
        arr = head[off:off + count * stride]
    else:
        arr = d[f"pre {which}a"]
        if len(arr) < count * stride:
            raise SystemExit(f"{hook} list {which}: {count} entries, dump has {len(arr) // stride}")
    return [arr[i * stride:(i + 1) * stride] for i in range(count)]


def lookup(ents, mode):
    zero = None
    for e in ents:
        m = struct.unpack_from("<I", e, 8)[0]
        if m == mode:
            return e
        if m == 0:
            zero = e
    return zero


def main():
    out = Path(sys.argv[1])
    found = {}
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        for name, phase, d in calls(src):
            if phase:
                continue

            def take(key, label, size):
                if key not in found and label in d:
                    found[key] = d[label][:size]
            if name == "gt_gather":
                take("mset", "pre mset", 0x100)
                take("glob", "pre glob", 1)
            elif name == "ptf_setup":
                take("flag22", "pre glob", 4)
            elif name == "ptf_update" and "pre t" in d and "t" not in found:
                take("t", "pre t", 0xfc0)
                take("tp", "pre tp", 8)
            elif name in LISTS and "pre dl" in d:
                size = LISTS[name][2]
                lists = [entries(d, "o", name), entries(d, "d", name)]
                for m in (1, 2, 3):
                    key = f"{name[3:]}{m}"
                    if key in found:
                        continue
                    e = lookup(lists[0], m) or lookup(lists[1], m)
                    if e is None:
                        raise SystemExit(f"{name}: no entry for mode {m} and no mode-0 entry")
                    found[key] = e[:size]
    need = ["mset", "glob", "flag22"] + [f"{k}{m}" for m in (1, 2, 3) for k in ("range", "angle")] + ["t", "tp"]
    missing = [k for k in need if k not in found]
    if missing:
        raise SystemExit(f"not in the sessions: {missing}")
    b = bytearray(b"TSPCH001")
    for k in need:
        b += found[k]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(b))
    print(f"{out}: {len(b)} bytes")


if __name__ == "__main__":
    main()

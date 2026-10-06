#!/usr/bin/env python3
"""Peter's HeroMeleeConfig image (0xf88 bytes, reflected size) for the GTA host (msm2host/wam.cpp HostWam, and the web
strike's states through it): the object 0x10b7370([cache+0x178]) returns ([[[melee manager +0x48]+0x80]+0x48]+0x558),
which the WAM context's +0x18 points at (the graph's nodes read it: WAMStickInput +0x708, ...), HeroWAMTargetPicker
reads (ranges +0x58 / +0x80 / +0xf8 / +0x1c0, InputAccuracy +0x718..+0x737) and HeroStateWebLineFire /
HeroStateTraversalStrikeFlight read (+0x840 / +0x9a0 motion records, +0xa6c..+0xa94, the strike configs +0xaa0 /
+0xb08 / +0xb70, +0xbd8). Taken from dev/gadgets-cfg (hook mcfg on 0x10b7370's return, spec
data/scratch/claude-gadgets/take/mcfg.spec); it must equal dev/wam-5's graph-run `cfg` dump on 0..0x71f and
dev/wamtgt-3's rp_cfg `acc` (+0x718..+0x737) and `rng` (+0x58..+0x1e7) dumps. Every dump of a session must be the
same bytes.

  wam_config.py <out>     e.g. data/gta/tuning/hero_meleeconfig.bin
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

SIZE = 0xf88


def dumps(session, hook, label):
    rec = recording.load(ROOT / "data/recordings" / session, {hook})
    hd = next(h for h in rec.hooks.values() if h.name == hook)
    ids = {d.id: d.label for d in hd.dumps}
    out = set()
    for c in rec.calls:
        for d in c.dumps:
            if ids.get(d.id) == label and d.ok:
                out.add(bytes(d.data))
    if len(out) != 1:
        raise SystemExit(f"{session} {hook} {label}: {len(out)} distinct dumps")
    return out.pop()


def pointer(q):
    """A user-space pointer as the sessions' heaps place them (0x00006fff.. / 0x00007f..): differs per session."""
    return 0x6000 <= (q >> 32) <= 0x7fff


def same(img, at, other):
    """img[at:] equals other except 8-aligned words that are pointers in both."""
    for i in range(0, len(other), 8):
        x, y = img[at + i:at + i + 8], other[i:i + 8]
        if x == y:
            continue
        if len(x) == 8 and (at + i) % 8 == 0 and pointer(int.from_bytes(x, "little")) and pointer(int.from_bytes(y, "little")):
            continue
        return False
    return True


def main():
    out = Path(sys.argv[1])
    img = dumps("dev/gadgets-cfg", "mcfg", "cfg")
    a = dumps("dev/wam-5", "wam_eval", "cfg")
    acc = dumps("dev/wamtgt-3", "rp_cfg", "acc")
    rng = dumps("dev/wamtgt-3", "rp_cfg", "rng")
    assert len(img) == SIZE and len(a) == 0x720 and len(acc) == 0x20 and len(rng) == 0x190
    if not same(img, 0, a) or not same(img, 0x718, acc) or not same(img, 0x58, rng):
        raise SystemExit("dev/gadgets-cfg differs from dev/wam-5 / dev/wamtgt-3")
    out.write_bytes(img)
    print(f"{out}: {len(img)} bytes")


if __name__ == "__main__":
    main()

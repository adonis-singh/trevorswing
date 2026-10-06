#!/usr/bin/env python3
"""HeroStateAirHitReact's air kind for the GTA host (msm2host/air.h AirTuning::Kind, AirDriver::setHitReactKind).

  airhitreact_tuning.py <out> <session>   e.g. data/gta/tuning/airhitreact.tsahr dev/hitref-ahr

airtuning.py's scan over a recording of data/scratch/claude-hitreact/ahrtune.spec (its hooks under airtuning.py's
names, the drivers dumped to 0x408) for the kind (jump type 0xe, HeroStateAirHitReactLocal's vtable 0x5452cf8): the
driver at its first OnEnter (0x3c0), the transition data (0xb0), the vf39 entity config block and id after its first
Motion, the vf20 / vf21 / 0xf3c540 configs of its first vf41, the processor at its first Motion (0x4e8).

File (little endian): "TSAHR001" and that record in airtuning.py's order.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import airtuning  # noqa: E402
import recording  # noqa: E402

KIND = (0xe, "HeroStateJumpLocal_OnEnter", 0x5452cf8)


def scan(src):
    """airtuning.scan's kind parts (entry, vf39 block, first vf41 configs) for KIND alone."""
    import struct
    with open(src / "rec.bin", "rb") as f:
        (base,) = struct.unpack_from("<Q", f.read(16), 8)
    key = lambda drv: (struct.unpack_from("<I", drv, 0x354)[0], struct.unpack_from("<Q", drv, 0)[0] - base)
    want = (KIND[0], KIND[2])
    entry = cfgblock = None
    first41, counts = {}, {}
    it = recording.stream(src, {"HeroStateJumpLocal_OnEnter", "HeroStateJumpLocal_Motion", "JumpLocal_vf41",
                                *airtuning.VF41_CFG})
    rec = next(it)
    stacks = {}
    for c in it:
        if not isinstance(c, recording.Call):
            continue
        h = rec.hooks[c.hook]
        labels = {d.id: ("post " if d.phase else "pre ") + d.label for d in h.dumps}
        d = {labels[x.id]: bytes(x.data) for x in c.dumps if x.ok}
        st = stacks.setdefault(c.tid, [])
        if c.phase == 0:
            st.append((h.name, c.seq, d))
            if h.name == "HeroStateJumpLocal_OnEnter" and entry is None and (d["pre data"][0x91], key(d["pre drv"])[1]) == want:
                entry = (d["pre drv"][:0x3c0], d["pre data"][:0xb0])
            continue
        while st and st[-1][1] != c.seq:
            st.pop()
        if not st:
            continue
        _, _, pre = st.pop()
        enclosing = next((s for s in reversed(st) if s[0] in ("JumpLocal_vf41", "HeroStateJumpLocal_Motion")), None)
        if h.name == "HeroStateJumpLocal_Motion":
            post = d["post drv"]
            if entry and cfgblock is None and key(pre["pre drv"]) == want and post[0x360] == 1:
                cfgblock = post[0x268:0x2e4] + post[0x35c:0x360]
        elif h.name in airtuning.VF41_CFG and enclosing is not None and key(enclosing[2]["pre drv"]) == want:
            label, size = airtuning.VF41_CFG[h.name]
            v = d[label][:size]
            first41.setdefault(h.name, v)
            counts.setdefault(h.name, set()).add(v)
    return entry, cfgblock, first41, counts


def main():
    out, sess = Path(sys.argv[1]), sys.argv[2]
    src = Path(sess) if Path(sess).is_absolute() else airtuning.ROOT / "data/recordings" / sess
    entry, cfgblock, first41, counts = scan(src)
    missing = ([] if entry else ["entry"]) + ([] if cfgblock else ["vf39 config"])
    missing += [n for n in airtuning.VF41_CFG if n not in first41]
    if missing:
        sys.exit(f"{sess}: missing {missing}")
    drv, data = entry
    blob = b"TSAHR001" + drv + data + cfgblock + b"".join(first41[n] for n in airtuning.VF41_CFG)
    out.write_bytes(blob)
    spread = ", ".join(f"{n} {len(c)} distinct" for n, c in counts.items())
    print(f"wrote {out} ({len(blob)} bytes): {spread}")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""The haptic bake for the GTA host's rumble (docs/re/rumble.md): MSM2's Wwise Motion device output for each haptic
event played alone, from a bake recording (data/scratch/claude-polish/bake.py: each event posted on the hero's haptic
game object with the hook's ak_post while Peter stands, hooks rpost and rumble_consume).

  rumble_bake.py <bake recording dir> <out .tsrm>

Per event: the rumble sink's Consume inputs (0x4cf47b0: 512 samples per motion channel and the volume ramp) from the
first frame whose peak reaches 1 / 65535 (the smallest that moves a motor) to the last one. A loop event (_LP, played until its _STOP was posted) loops from the
middle of its frames; its _STOP event holds the frames after the STOP (the loop's fade). Events whose post gave no
motion output are left out. Format TSRM0001: u32 count, then per event u32 Wwise id, u32 crc32_name of its name (how
clip SoundEvents name it, payload field 0x9c64655a), u32 frames, u32 loop start (0xffffffff: none), then per frame
f32 volPrev, f32 volNext, f32 left[512], f32 right[512].
"""
import struct
import sys
from pathlib import Path

import numpy as np

import recording as R

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "assets"))
from msm2lib.core import crc32_name  # noqa: E402

REPO = Path(__file__).resolve().parent.parent


def main(rec_dir, out):
    names = {}
    for line in (REPO / "data/msm2/wwise_names.tsv").read_text().splitlines()[1:]:
        i, n, _ = line.split("\t")
        names[int(i, 16)] = n
    rec = R.load(rec_dir, hooks={"rpost", "rumble_consume"})
    hook = {h.id: h.name for h in rec.hooks.values()}
    label = {d.id: d.label for h in rec.hooks.values() for d in h.dumps}
    items = []
    for c in rec.calls:
        d = {label[x.id]: x.data for x in c.dumps if x.ok}
        if hook[c.hook] == "rpost":
            e = struct.unpack_from("<I", d["args"], 0)[0]
            if names.get(e, "").startswith("HAP_"):
                items.append((c.qpc, "post", e))
        else:
            buf, n = d["buf"], d["buf"][8]
            frames = struct.unpack_from("<H", buf, 0x10)[0]
            assert n == 2 and frames == 512, (n, frames)
            pcm = np.frombuffer(d["samples"], np.float32)
            items.append((c.qpc, "frame", (struct.unpack("<ff", d["args"]), pcm[:512].copy(), pcm[512:1024].copy())))
    items.sort(key=lambda x: x[0])
    seqs, cur = [], None
    for _, kind, x in items:
        if kind == "post":
            cur = (x, [])
            seqs.append(cur)
        elif cur:
            cur[1].append(x)
    baked = {}
    for e, frames in seqs:
        # frames whose peak is under 1 / 65535 give motor speed 0 (0x3222230 truncates)
        nz = [i for i, (_, l, r) in enumerate(frames) if max(np.abs(l).max(), np.abs(r).max()) >= 1 / 65535]
        name = names[e]
        if not nz or e in baked:  # no motion output, or the second play of a determinism check
            continue
        baked[e] = frames[nz[0]:nz[-1] + 1]
    with open(out, "wb") as f:
        f.write(b"TSRM0001" + struct.pack("<I", len(baked)))
        for e, frames in baked.items():
            loop = len(frames) // 2 if names[e].endswith("_LP") and names[e] + "_STOP" in names.values() else 0xffffffff
            f.write(struct.pack("<IIII", e, crc32_name(names[e]), len(frames), loop))
            for (v0, v1), l, r in frames:
                f.write(struct.pack("<ff", v0, v1) + l.tobytes() + r.tobytes())
            print(f"{names[e]:45s} {len(frames):4d} frames{'  loop from %d' % loop if loop != 0xffffffff else ''}")
    print(f"{out}: {len(baked)} events")


if __name__ == "__main__":
    main(*sys.argv[1:])

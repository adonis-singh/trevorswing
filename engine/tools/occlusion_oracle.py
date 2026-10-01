#!/usr/bin/env python3
"""Compares the engine's occlusion (tse_occlusion_dump) with GTA's.

depth <peek.json> <engine_dir> <out_dir>: the buffer. GTA's is read live by gta_lights_peek.py (shot["occlusion"]):
the pyramid [occl+0x19a8] holds 0x300 bytes, then 64 x 36 cells of 4 floats (x0y0, x1y0, x0y1, x1y1 of the 128 x 72
pixels, fn_1f07190 / fn_1f060e0), each 1 / (z k) with z the raster viewport's third matrix row and k its +0x6c
(fn_1ef9680, fn_1efc090). Prints both ranges and coverage and writes <out>/<shot>.png (GTA left, engine right, near
bright).

entities <visscan recording> <engine .entities>: the main view's entity test (fn_946680). GTA's list comes from
gta-re/hook/specs/visscan.spec; an entry whose view mask (the u32 above the alpha byte) lacks bit 15 is occluded in
the main view. Engine entities match GTA entries by position (within 2 cm); prints the agreement and the mismatches.
"""
import collections
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "harness"))
import recording  # noqa: E402
import tsc  # noqa: E402

W, H = 128, 72
MAIN_VIEW = 1 << 15


def gta_pixels(occ):
    b = bytes.fromhex(occ["hiz"])
    cells = np.frombuffer(b[0x300:0x300 + 64 * 36 * 16], dtype="<f4").reshape(36, 64, 2, 2)
    return cells.transpose(0, 2, 1, 3).reshape(H, W)


def viewport(hexs):
    f = struct.unpack("<28f", bytes.fromhex(hexs))
    return np.array(f[0:4]), np.array(f[4:20]).reshape(4, 4), np.array(f[24:28])


def depth(peek_path, eng, out):
    peek, eng, out = json.load(open(peek_path)), Path(eng), Path(out)
    out.mkdir(parents=True, exist_ok=True)
    for s in peek["shots"]:
        occ = s["occlusion"]
        name = f'{s["camera"]}_{s["time"]}_{s["weather"]}'
        g = gta_pixels(occ)
        pos, m, size = viewport(occ["raster_viewport"])
        e = np.fromfile(eng / f'{s["camera"]}.f32', dtype="<f4").reshape(H, W)
        print(f"{name}: raster viewport pos/w {pos.round(3).tolist()} size {size.round(6).tolist()}")
        print("  matrix as stored:\n" + "\n".join("   " + " ".join(f"{v:11.5f}" for v in r) for r in m))
        print(f"  GTA buffer min {g.min():.6g} max {g.max():.6g}, {np.count_nonzero(g > 1.0)} px above 1; "
              f"engine min {e.min():.6g} max {e.max():.6g}, {np.count_nonzero(e > 0)} px covered")
        img = np.concatenate([g, np.full((H, 4), g.max()), e / max(e.max(), 1e-9) * g.max()], axis=1)
        Image.fromarray((np.clip(img / max(img.max(), 1e-9), 0, 1) ** 0.25 * 255).astype(np.uint8)).resize(
            (img.shape[1] * 4, H * 4), Image.NEAREST).save(out / f"{name}.png")


def visscan(path):
    """(position, view mask) of every entity in GTA's visible list except light entities (type 11)."""
    r = recording.load(path)
    hook = next(h for h in r.hooks.values() if h.name == "vis_scan")
    labels = {d.id: d.label for d in hook.dumps}
    pre = next(c for c in r.calls if c.hook == hook.id and c.phase == 0)
    vis = next(d for d in pre.dumps if labels[d.id] == "vis")
    pages = {d.addr: d.data for d in pre.dumps if labels[d.id] == "ents"}
    end, = struct.unpack_from("<Q", vis.data, 0xbb800)
    out = []
    for i in range((end - vis.addr) // 0x18):
        ent, _, alpha_mask, flags = struct.unpack_from("<QfII", vis.data, i * 0x18)
        page = pages.get(ent & ~0xfff, b"") + pages.get((ent & ~0xfff) + 0x1000, b"")
        if (flags >> 27) & 0xf == 11 or len(page) < (ent & 0xfff) + 0x9c:
            continue
        out.append((struct.unpack_from("<3f", page, (ent & 0xfff) + 0x90), alpha_mask >> 8))
    return out


def entities(rec, verdicts):
    world = tsc.load("world")
    ents, archs = world["entities"], world["archetypes"]
    gta = visscan(rec)
    gpos = np.array([p for p, _ in gta])
    counts, wrong = collections.Counter(), []
    for idx, visible in np.loadtxt(verdicts, dtype=int, ndmin=2):
        d = np.linalg.norm(gpos - ents["pos"][idx], axis=1)
        j = int(np.argmin(d))
        if d[j] >= 0.02:
            continue
        gta_visible = bool(gta[j][1] & MAIN_VIEW)
        counts[(gta_visible, bool(visible))] += 1
        if gta_visible != bool(visible):
            wrong.append((idx, world.s(archs["name"][ents["archetype"][idx]]), gta_visible))
    agree = counts[(True, True)] + counts[(False, False)]
    print(f"{len(gta)} GTA entries; matched {sum(counts.values())}, agree {agree}")
    print(f"  GTA visible: engine visible {counts[(True, True)]}, occluded {counts[(True, False)]}")
    print(f"  GTA occluded: engine occluded {counts[(False, False)]}, visible {counts[(False, True)]}")
    for idx, name, gta_visible in wrong:
        print(f"  {idx} {name}: GTA {'visible' if gta_visible else 'occluded'}")


if __name__ == "__main__":
    {"depth": depth, "entities": entities}[sys.argv[1]](*sys.argv[2:])

#!/usr/bin/env python3
"""MSM2's web wings for the GTA host's wings drawer (msm2host/wingsdraw.h), from the player's MSM2 install.

  webwings.py <out.tww>      e.g. data/gta/tuning/webwings.tww

MSM2 draws the wings as their own actor: HeroWingsuitManager (0x1162e80 show / 0x1162e40 hide, called by the tracker's
0xf33370 on the delays of 0xf33320) spawns characters/hero/hero_spiderman_webwings/hero_spiderman_webwings.actor,
skinned to the hero's skeleton; the suit's WingsuitLook picks its look. Peter's look is the mesh with material
hero_spiderman_webwings_advanced (528 triangles over 167 joints: forearm and upper arm bind joints, chest, spine,
pelvis and its helpers, the RT/LF_wingsuit joints).

The host draws it with DRAW_POLY (unlit, flat colour per triangle) on Trevor's bones:
- Each vertex keeps its skin influences; an influence's joint belongs to one segment (SEGMENTS: an origin joint, an
  end joint and a reference joint, the MSM2 joints and Trevor's bones of anim/bonemap.tsv), and the vertex's bind
  position is stored in that segment's frame (x along origin->end in units of its length, y toward the reference,
  z = x cross y, in metres). Trevor's frames, built the same way from his bone positions, put it back.
- The colour texture's alpha holds the web: strands 255, the cells between them 161-250. Each triangle is split
  (4-way, up to DEPTH levels) while its texture samples span strand and cell, and each piece gets the mean colour
  and alpha of its samples (the SD mips' largest level, 1024 x 1024), the colour scaled so the brightest piece is white
  (DRAW_POLY is unlit).

File (little endian): "TSWW0001", u32 segments n, n x u16 bone tags {origin, end, reference}; u32 vertices n,
n x {u8 count, count x {u8 segment, f32 weight, f32 x, y, z}}; u32 triangles n, n x u16[3]; u32 pieces n,
n x {u16 triangle, 3 x {f32 b1, f32 b2} (barycentric, b0 = 1 - b1 - b2), u8 r, g, b, a}.
"""
import json
import struct
import sys
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "assets"))
from msm2lib import core  # noqa: E402
from msm2lib.model import Skeleton  # noqa: E402

MODEL = "characters\\hero\\hero_spiderman_webwings\\hero_spiderman_webwings.model"
TEXTURE = "characters\\hero\\hero_spiderman_webwings_advanced\\textures\\hero_spiderman_webwings_advanced_c.texture"
MATERIAL = "hero_spiderman_webwings_advanced"
DEPTH = 3
STRAND = 251  # colour alpha at or above: strand

# name: (origin, end, reference) MSM2 joints; Trevor's bones by anim/bonemap.tsv.
SEGMENTS = {
    "r_uparm": ("RT_uparm", "RT_loarm", "RT_upleg"),
    "r_loarm": ("RT_loarm", "RT_wrist", "RT_upleg"),
    "l_uparm": ("LF_uparm", "LF_loarm", "LF_upleg"),
    "l_loarm": ("LF_loarm", "LF_wrist", "LF_upleg"),
    "chest": ("chest", "neck", "RT_uparm"),
    "spine_b": ("spine_B_helper1", "chest", "RT_uparm"),
    "spine": ("spine", "chest", "RT_upleg"),
    "pelvis": ("pelvis", "chest", "RT_upleg"),
    "r_upleg": ("RT_upleg", "RT_loleg", "pelvis"),
    "l_upleg": ("LF_upleg", "LF_loleg", "pelvis"),
}


def segment_of(joint):
    """The segment whose frame carries a skin joint of the wings mesh (its helpers and bind joints follow the bone
    they sit on)."""
    for side, s in (("RT_", "r_"), ("LF_", "l_")):
        if joint.startswith(side):
            j = joint[3:]
            if j.startswith(("uparm",)):
                return s + "uparm"
            if j.startswith(("loarm", "wrist")):
                return s + "loarm"
            if j.startswith(("upleg",)):
                return s + "upleg"
            if j.startswith(("latissimus", "wingsuit", "clavicle", "scapula", "chest")):
                return "chest"
            if j.startswith(("pelvis", "upperButtock", "lowerButtock")):
                return "pelvis"
    if joint in ("chest", "spine_B_helper2"):
        return "chest"
    if joint in ("spine_B", "spine_B_helper1"):
        return "spine_b"
    if joint in ("spine", "spine_helper1", "spine_helper2"):
        return "spine"
    if joint in ("pelvis", "a_body"):
        return "pelvis"
    raise SystemExit(f"wings skin joint {joint} has no segment")


def frame(o, e, r):
    x = e - o
    length = np.linalg.norm(x)
    x = x / length
    t = r - o
    y = t - x * np.dot(t, x)
    y = y / np.linalg.norm(y)
    return o, x, y, np.cross(x, y), length


def gta_tags():
    bonemap = {}
    for line in open(ROOT / "anim/bonemap.tsv"):
        if line.startswith(("#", "gta\t")) or not line.strip():
            continue
        gta, msm2 = line.split("\t")[:2]
        bonemap[msm2] = gta
    tags = {b["name"]: b["tag"] for b in json.load(open(ROOT / "data/anim/gta_skeleton_player_two.json"))["bones"]}
    return lambda joint: tags[bonemap[joint]]


def dat1(asset):
    _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    d = asset[8 + pairs * 8 + extra:]
    _, secs = core.read_dat1_sections(d)
    return d, {k: d[o:o + s] for k, (o, s) in secs.items()}


def texture():
    """RGBA of the largest SD mip (assets.cpp LoadTexture: section 0x4EDE3593, the SD mips end the asset)."""
    asset = core.extract_by_name(TEXTURE)
    _, secs = dat1(asset)
    h = secs[0x4EDE3593]
    sd_len, hd_len = struct.unpack_from("<II", h, 0)
    w, ht = struct.unpack_from("<HH", h, 8)
    fmt, hd_mips = h[24], h[27]
    assert fmt in (98, 99), f"wings texture format {fmt} (BC7 expected)"
    w, ht = w >> hd_mips, ht >> hd_mips
    blocks = asset[len(asset) - sd_len:][:w * ht]
    dds = b"DDS " + struct.pack("<7I", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000, ht, w, w * ht, 0, 1) + b"\0" * 44
    dds += struct.pack("<8I", 32, 0x4, 0x30315844, 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0)
    dds += struct.pack("<5I", fmt, 3, 0, 1, 0)
    im = Image.open(BytesIO(dds + blocks))
    im.load()
    return np.asarray(im.convert("RGBA"))


def mesh(model):
    """Peter's look: positions (int16 x scale; the record's +0x30 offset is not part of the bind space, the skeleton's
    inverse binds place the mesh without it), triangles, half2 UVs (+0xc) and skin (msm2_skin.comp)."""
    d, secs = dat1(model)
    mats = secs[0x3250BB80]
    names = [d[o:d.index(b"\0", o)].decode() for o in (struct.unpack_from("<I", mats, 16 * i + 8)[0]
                                                         for i in range(len(mats) // 32))]
    geo, meshes = secs[0xF4EA9E18], secs[0x78D9CBDE]
    for mi in range(len(meshes) // 128):
        m = struct.unpack_from("<32I", meshes, 128 * mi)
        if names[struct.unpack_from("<H", meshes, 128 * mi + 0x1c)[0]] == MATERIAL:
            break
    else:
        raise SystemExit(f"no {MATERIAL} mesh in {MODEL}")
    ni, nv, base = m[0], m[1], m[0x58 // 4]
    scale = struct.unpack_from("<f", meshes, 128 * mi + 0x18)[0]
    raw = np.frombuffer(geo, np.uint32, nv * 4, base).reshape(nv, 4)
    xyz = np.stack([raw[:, 0] & 0xffff, raw[:, 0] >> 16, raw[:, 1] & 0xffff], 1).astype(np.uint16).view(np.int16)
    pos = xyz.astype(np.float64) * scale
    uv = np.frombuffer(raw[:, 3].tobytes(), np.float16).reshape(nv, 2).astype(np.float64)
    tris = np.frombuffer(geo, np.uint16, ni, base + m[0xc // 4]).reshape(-1, 3)
    clusters = np.frombuffer(geo, np.uint32, (nv + 31) // 32, base + m[0x50 // 4])
    weights = geo[base + m[0x4c // 4]:base + m[0x50 // 4]]
    skin = []
    for v in range(nv):
        cw, lane = int(clusters[v // 32]), v % 32
        n, at, joint = ((cw >> 21) & 15) + 1, (cw & 0xfffff) * 4, (cw >> 17) & 3840
        assert not (cw >> 20) & 1, "u16 skin joints"
        if n == 1:
            skin.append([(weights[at + lane] | joint, 1.0)])
            continue
        inf = []
        for i in range(n):
            b = at + (lane * n + i) * 2
            joint += weights[b]
            if weights[b + 1]:
                inf.append((joint, weights[b + 1] / 256.0))
        skin.append(inf)
    return pos, uv, tris, skin


def sample(tex, uvs):
    h, w = tex.shape[:2]
    x = np.clip((uvs[:, 0] % 1.0 * w).astype(int), 0, w - 1)
    y = np.clip((uvs[:, 1] % 1.0 * h).astype(int), 0, h - 1)
    return tex[y, x].astype(np.float64)


BARY = np.array([(i / 6, j / 6) for i in range(7) for j in range(7 - i)])  # 28 samples per piece


def pieces(tri_uv, tex, corners=((0.0, 0.0), (1.0, 0.0), (0.0, 1.0)), depth=0):
    """Barycentric corners (b1, b2) and RGBA of the pieces of one triangle."""
    c = np.array(corners)
    w = c[0] + BARY[:, :1] * (c[1] - c[0]) + BARY[:, 1:] * (c[2] - c[0])
    uv = tri_uv[0] + w[:, :1] * (tri_uv[1] - tri_uv[0]) + w[:, 1:] * (tri_uv[2] - tri_uv[0])
    s = sample(tex, uv)
    strand = s[:, 3] >= STRAND
    if depth < DEPTH and strand.any() and not strand.all():
        m = [(c[i] + c[j]) / 2 for i, j in ((0, 1), (1, 2), (2, 0))]
        out = []
        for sub in ((c[0], m[0], m[2]), (m[0], c[1], m[1]), (m[2], m[1], c[2]), (m[0], m[1], m[2])):
            out += pieces(tri_uv, tex, sub, depth + 1)
        return out
    return [(c, np.round(s.mean(0)).astype(int))]


def main():
    out = Path(sys.argv[1])
    model = core.extract_by_name(MODEL)
    sk = Skeleton(model)
    world = sk.world()
    at = {n: world[i][3, :3] for i, n in enumerate(sk.names)}
    tag = gta_tags()
    seg_names = list(SEGMENTS)
    frames = {s: frame(*(at[j] for j in SEGMENTS[s])) for s in seg_names}
    pos, uv, tris, skin = mesh(model)
    tex = texture()

    b = bytearray(b"TSWW0001")
    b += struct.pack("<I", len(seg_names))
    for s in seg_names:
        b += struct.pack("<3H", *(tag(j) for j in SEGMENTS[s]))
    b += struct.pack("<I", len(pos))
    for p, inf in zip(pos, skin):
        b += struct.pack("<B", len(inf))
        total = sum(w for _, w in inf)
        for j, w in inf:
            s = segment_of(sk.names[j])
            o, x, y, z, length = frames[s]
            d = p - o
            b += struct.pack("<Bffff", seg_names.index(s), w / total, np.dot(d, x) / length, np.dot(d, y), np.dot(d, z))
    b += struct.pack("<I", len(tris))
    for t in tris:
        b += struct.pack("<3H", *t)
    all_pieces = []
    for ti, t in enumerate(tris):
        all_pieces += [(ti, c, rgba) for c, rgba in pieces(uv[list(t)], tex)]
    # DRAW_POLY is unlit: the colour is scaled so that the texture's brightest piece draws white (MSM2 shows the sheet
    # lit near white; the web lines draw white too). Alpha stays the texture's.
    k = 255.0 / max(max(rgba[:3]) for _, _, rgba in all_pieces)
    all_pieces = [(ti, c, np.concatenate([np.minimum(np.round(rgba[:3] * k), 255), rgba[3:]]).astype(int))
                  for ti, c, rgba in all_pieces]
    b += struct.pack("<I", len(all_pieces))
    for ti, c, rgba in all_pieces:
        b += struct.pack("<H6f4B", ti, *c.ravel(), *rgba)
    out.write_bytes(b)
    strands = sum(1 for _, _, rgba in all_pieces if rgba[3] >= STRAND)
    print(f"{out}: {len(pos)} vertices, {len(tris)} triangles, {len(all_pieces)} pieces ({strands} strand), "
          f"{len(seg_names)} segments")


if __name__ == "__main__":
    main()

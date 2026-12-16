#!/usr/bin/env python3
"""MSM2's web wings as a GTA ped component of Trevor (player_two), from the player's MSM2 and GTA installs.

  webwings.py <gta_dir> <out_dir>      e.g. ~/Games/GTAVb data/gta/webwings

MSM2 draws the wings as their own actor: HeroWingsuitManager (0x1162e80 show / 0x1162e40 hide, called by the tracker's
0xf33370 on the delays of 0xf33320) spawns characters/hero/hero_spiderman_webwings/hero_spiderman_webwings.actor,
skinned to the hero's skeleton; the suit's WingsuitLook picks its look. Peter's look is the mesh with material
hero_spiderman_webwings_advanced (338 vertices, 528 triangles over 52 skin joints), an instance of
required\\materials\\basic_normal_gloss.materialgraph with four textures: _c colour (BC7 sRGB, alpha: strands 255, the
cells 166-250), _n normal (BC5), _g (BC1: r roughness, g specular), _m mask. Its forward-lit pass (program 10) blends
with alpha = the colour texture's alpha; the G-buffer pass (program 20) ignores alpha.

On Trevor it is the drawable player_two_trevorswing/task_000_u (component 9, task), written here:
- Geometry: each vertex's bind position is carried from MSM2's bind skeleton to Trevor's through bone segment frames
  (SEGMENTS: x along origin->end in units of its length, y toward a reference joint, z = x cross y; both skeletons are
  right = -x and have the same handedness), blended by the vertex's skin weights. Skin: each MSM2 joint is skinned to
  one of Trevor's bones (skin_bone), weights merged per bone, the 4 largest kept. Every triangle is written twice,
  once per winding with its own normals and tangents: GTA's ped shaders cull back faces, MSM2 draws the sheet from
  both sides.
- Skeleton: the bone set of Trevor's uppr_001_u (trevor_heist pack: pelvis, spine 0-3, clavicles, arms with their roll
  and elbow bones, thigh rolls), copied from the game with its signature words.
- Shader ped_alpha (alpha blended, lit, bucket 1): DiffuseSampler = task_diff_000_a_uni.ytd (MSM2's own _c mips from
  1024^2, decoded, alpha times OPACITY, A8R8G8B8), BumpSampler = the _n texture's blocks (BC5, as GTA's ped normal maps), SpecSampler from _g: rgb = g
  (MSM2's sqrt-encoded specular), alpha = 1 - sqrt(r) (gloss).
- player_two_trevorswing.ymt (CPedVariationInfo "trevorswing": one task drawable, propMask 9 as Trevor's alpha hair)
  and player_two_trevorswing_shop.meta (ShopPedApparel, SCR_CHAR_TREVOR), the route of mpheist's trevor_heist.
Binaries via data/gta/ycdtool (fromxml, Enhanced's gen9 layout). anim/pack.py puts them in the trevorswing pack.
"""
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "assets"))
from msm2lib import core  # noqa: E402
from msm2lib.model import Skeleton  # noqa: E402

import os

EXTRACT = Path(os.environ.get("TS_MSM2_EXTRACT") or (ROOT / "build/engine/tse_msm2_extract"))
_DOTNET = os.environ.get("DOTNET") or (
    str(ROOT / "data/tools/dotnet10/dotnet")
    if (ROOT / "data/tools/dotnet10/dotnet").exists()
    else (shutil.which("dotnet") or "dotnet")
)
YCDTOOL = [_DOTNET, os.environ.get("YCDTOOL_DLL") or str(ROOT / "data/gta/ycdtool/ycdtool.dll")]
MODEL = "characters\\hero\\hero_spiderman_webwings\\hero_spiderman_webwings.model"
TEXTURE = "characters\\hero\\hero_spiderman_webwings_advanced\\textures\\hero_spiderman_webwings_advanced_%s.texture"
MATERIAL = "hero_spiderman_webwings_advanced"
SKELETON_SOURCE = ("update\\x64\\dlcpacks\\mpheist\\dlc.rpf\\x64\\models\\cdimages\\trevor_outfits.rpf\\"
                   "player_two_trevor_heist\\uppr_001_u.ydd")
DLC = "trevorswing"
DRAWABLE = "task_000_u"
DIFFUSE = "task_diff_000_a_uni"
NORMAL = "task_normal_000"
SPEC = "task_spec_000"
# MSM2 shows the wings less opaque than their colour texture's alpha: in dev/wings_climb_d150 Peter's strands (alpha
# 255) over light and dark bands of the same facade (video 12.2 s, 10.0 s) solve to an opacity of 0.6, and the cells
# (alpha 166-250) show the facade through. GTA's ped_alpha blends with the texture's alpha alone, so it carries the
# factor (docs/log/claude-wingslook.md).
OPACITY = 0.6
DIFFUSE_MIP = 1  # MSM2's 1024^2 mip and down: the A8R8G8B8 chain from 2048^2 would be 22 MB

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
            if j.startswith("uparm"):
                return s + "uparm"
            if j.startswith(("loarm", "wrist")):
                return s + "loarm"
            if j.startswith("upleg"):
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


# MSM2 spine joints and their GTA bones (nearest by height fraction pelvis -> chest: MSM2 0.06 0.22 0.39 0.55 0.70
# 0.85 1.0, GTA Spine0 0.06 Spine1 0.34 Spine2 0.63 Spine3 1.0).
SPINE = {"pelvis": "SKEL_Pelvis", "a_body": "SKEL_Pelvis", "spine": "SKEL_Spine0", "spine_helper1": "SKEL_Spine1",
         "spine_helper2": "SKEL_Spine1", "spine_B": "SKEL_Spine2", "spine_B_helper1": "SKEL_Spine2",
         "spine_B_helper2": "SKEL_Spine3", "chest": "SKEL_Spine3"}


def skin_bone(joint):
    """Trevor's bone (in the uppr_001_u bone set) that a skin joint of the wings mesh follows. MSM2's upper arm twist
    chain uparm_bind_1..5 runs shoulder -> elbow, the forearm's loarm_bind_1..5 elbow -> wrist; GTA has one roll bone
    per segment (RB_*_ArmRoll at the shoulder, RB_*_ForeArmRoll halfway down the forearm)."""
    if joint in SPINE:
        return SPINE[joint]
    for msm2, gta in (("RT_", "R"), ("LF_", "L")):
        if not joint.startswith(msm2):
            continue
        j = joint[3:]
        if j in ("uparm_bind_1", "uparm_bind_2"):
            return f"RB_{gta}_ArmRoll"
        if j.startswith("uparm"):
            return f"SKEL_{gta}_UpperArm"
        if j in ("loarm_bind_3", "loarm_bind_4", "loarm_bind_5"):
            return f"RB_{gta}_ForeArmRoll"
        if j.startswith("loarm"):
            return f"SKEL_{gta}_Forearm"
        if j.startswith("wrist"):
            return f"SKEL_{gta}_Hand"
        if j.startswith(("clavicle", "scapula")):
            return f"SKEL_{gta}_Clavicle"
        if j.startswith(("latissimus", "wingsuit")):
            return "SKEL_Spine2"
        if j.startswith(("upleg", "upperButtock", "lowerButtock")):
            return f"RB_{gta}_ThighRoll"
        if j.startswith("pelvis"):
            return "SKEL_Pelvis"
    raise SystemExit(f"wings skin joint {joint} has no GTA bone")


def frame(o, e, r):
    x = e - o
    length = np.linalg.norm(x)
    x = x / length
    t = r - o
    y = t - x * np.dot(t, x)
    y = y / np.linalg.norm(y)
    return o, x, y, np.cross(x, y), length


def gta_skeleton():
    """Trevor's bones: name -> bind position in model space (the ped drawables' vertex space), from inv_bind."""
    data_dir = Path(os.environ.get("TS_DATA_DIR") or (ROOT / "data"))
    out = {}
    for b in json.load(open(data_dir / "anim/gta_skeleton_player_two.json"))["bones"]:
        m = np.array(b["inv_bind"], float).reshape(4, 4)
        m[:, 3] = (0, 0, 0, 1)
        out[b["name"]] = np.linalg.inv(m)[3, :3]
    return out


def bonemap():
    out = {}
    for line in open(ROOT / "anim/bonemap.tsv"):
        if line.startswith(("#", "gta\t")) or not line.strip():
            continue
        gta, msm2 = line.split("\t")[:2]
        out[msm2] = gta
    return out


def dat1(asset):
    _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    d = asset[8 + pairs * 8 + extra:]
    _, secs = core.read_dat1_sections(d)
    return d, {k: d[o:o + s] for k, (o, s) in secs.items()}


MIP_BYTES = {71: 8, 72: 8, 83: 16, 98: 16, 99: 16}  # bytes per 4x4 block: BC1, BC1 sRGB, BC5, BC7, BC7 sRGB


def texture_by_path(path):
    """(dxgi, width, height, mips, full mip chain bytes) from MSM2 install via tse_msm2_extract."""
    import tempfile

    asset = core.extract_by_name(path)
    _, secs = dat1(asset)
    h = secs[0x4EDE3593]
    sd_len, hd_len = struct.unpack_from("<II", h, 0)
    w, ht = struct.unpack_from("<HH", h, 8)
    fmt, sd_mips, hd_mips = h[24], h[26], h[27]
    if hd_len:
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td) / "hd.bin"
            subprocess.run([str(EXTRACT), core.GAME_DIR, path, "1", str(tmp)], check=True)
            hd = tmp.read_bytes()
    else:
        hd = b""
    assert len(hd) == hd_len, f"{path}: HD {len(hd)} bytes, header says {hd_len}"
    sizes = [max(1, (w >> m) // 4) * max(1, (ht >> m) // 4) * MIP_BYTES[fmt] for m in range(hd_mips + sd_mips)]
    assert sum(sizes[:hd_mips]) == hd_len and sum(sizes[hd_mips:]) == sd_len, f"{path}: mip sizes"
    return fmt, w, ht, hd_mips + sd_mips, hd + asset[len(asset) - sd_len:]


def texture(kind):
    """(dxgi, width, height, full mip chain bytes): the HD entry's mips then the SD part's (assets.cpp LoadTexture)."""
    return texture_by_path(TEXTURE % kind)


def dds(path, dxgi, w, h, mips, data):
    """DDS with a DX10 header (CodeWalker DDSIO reads BC5/BC7 from it)."""
    linear = max(1, w // 4) * max(1, h // 4) * MIP_BYTES[dxgi]
    hdr = struct.pack("<7I", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000, h, w, linear, 0, mips) + b"\0" * 44
    hdr += struct.pack("<8I", 32, 0x4, 0x30315844, 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000 | 0x400000 | 0x8, 0, 0, 0, 0)
    hdr += struct.pack("<5I", dxgi, 3, 0, 1, 0)
    path.write_bytes(b"DDS " + hdr + data)


def bc1_rgb(fmt, w, h, data):
    """The top mip of a BC1 texture as RGB (ImageMagick decodes a legacy DXT1 DDS)."""
    import tempfile

    n = (w // 4) * (h // 4) * 8
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td) / "bc1.dds"
        hdr = struct.pack("<7I", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000, h, w, n, 0, 1) + b"\0" * 44
        hdr += struct.pack("<8I", 32, 0x4, 0x31545844, 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0)
        tmp.write_bytes(b"DDS " + hdr + data[:n])
        png = tmp.with_suffix(".png")
        subprocess.run(["magick", str(tmp), str(png)], check=True)
        return np.asarray(Image.open(png).convert("RGB")).astype(np.float64) / 255


def spec_texture(path, size=512):
    """GTA spec map (A8R8G8B8, mips to 4x4) from MSM2's _g: rgb = g (sqrt-encoded specular), alpha = 1 - sqrt(r)."""
    fmt, w, h, _, data = texture("g")
    assert fmt in (71, 72), f"_g format {fmt}"
    g = bc1_rgb(fmt, w, h, data)
    im = Image.fromarray(np.round(g * 255).astype(np.uint8)).resize((size, size), Image.LANCZOS)
    g = np.asarray(im).astype(np.float64) / 255
    levels = []
    while True:
        s = g.shape[0]
        a = np.empty((s, s, 4), np.uint8)
        a[..., 0] = a[..., 1] = a[..., 2] = np.round(g[..., 1] * 255)
        a[..., 3] = np.round((1 - np.sqrt(g[..., 0])) * 255)
        levels.append(a)
        if s == 4:
            break
        g = np.asarray(Image.fromarray(np.round(g * 255).astype(np.uint8)).resize((s // 2, s // 2), Image.BOX)) / 255.0
    argb_dds(path, levels)
    return len(levels)


def argb_dds(path, levels):
    """A8R8G8B8 DDS (B G R A in memory = DXGI B8G8R8A8) from (s, s, 4) RGBA uint8 mips, largest first."""
    s = levels[0].shape[0]
    hdr = struct.pack("<7I", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x8, s, s, s * 4, 0, len(levels))
    hdr += b"\0" * 44 + struct.pack("<8I", 32, 0x41, 0, 32, 0xff0000, 0xff00, 0xff, 0xff000000)
    hdr += struct.pack("<5I", 0x1000 | 0x400000 | 0x8, 0, 0, 0, 0)
    path.write_bytes(b"DDS " + hdr + b"".join(np.ascontiguousarray(a[..., [2, 1, 0, 3]]).tobytes() for a in levels))


def diffuse_texture(path):
    """task_diff (A8R8G8B8): MSM2's own _c mips from DIFFUSE_MIP down to 8x8, alpha times OPACITY. Returns the
    width, height and mip count."""
    fmt, w, h, mips, data = texture("c")
    assert fmt in (98, 99), f"_c format {fmt}"
    levels, at = [], 0
    for m in range(mips):
        mw, mh = w >> m, h >> m
        n = (mw // 4) * (mh // 4) * MIP_BYTES[fmt]
        if m >= DIFFUSE_MIP:
            rgba = bc7_rgba(mw, mh, data[at:at + n])
            rgba[..., 3] = np.round(rgba[..., 3] * OPACITY)
            levels.append(rgba)
        at += n
    assert at == len(data), "_c mip chain size"
    argb_dds(path, levels)
    return levels[0].shape[1], levels[0].shape[0], len(levels)


def bc7_rgba(w, h, blocks):
    """One BC7 mip as stored values, (h, w, 4) RGBA uint8 (ImageMagick decodes a DX10 DDS)."""
    import tempfile

    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td) / "bc7.dds"
        dds(tmp, 98, w, h, 1, blocks)
        png = tmp.with_suffix(".png")
        subprocess.run(["magick", str(tmp), "PNG32:" + str(png)], check=True)
        rgba = np.array(Image.open(png).convert("RGBA"))
    assert rgba.shape == (h, w, 4), f"decoded {rgba.shape}"
    return rgba


def mesh(model):
    """Peter's look: positions (int16 x scale; the record's +0x30 offset is not part of the bind space, the skeleton's
    inverse binds place the mesh without it), triangles, uvs (i16 x 2^k / 16384, k = subset word 12 bits 0-3,
    docs/re/webline-render.md vertex decode) and skin (msm2_skin.comp)."""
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
    uv = np.frombuffer(raw[:, 3].tobytes(), np.int16).reshape(nv, 2).astype(np.float64) * (2 ** (m[12] & 15) / 16384)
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


def carry(pos, skin, names, msm2_at, gta_at):
    """Bind positions on Trevor: each influence's segment frame coordinates, rebuilt in Trevor's frame, blended."""
    bm = bonemap()
    fm = {s: frame(*(msm2_at[j] for j in SEGMENTS[s])) for s in SEGMENTS}
    fg = {s: frame(*(gta_at[bm[j]] for j in SEGMENTS[s])) for s in SEGMENTS}
    out = np.zeros_like(pos)
    for v, (p, inf) in enumerate(zip(pos, skin)):
        total = sum(w for _, w in inf)
        for j, w in inf:
            s = segment_of(names[j])
            o, x, y, z, length = fm[s]
            d = p - o
            lx, ly, lz = np.dot(d, x) / length, np.dot(d, y), np.dot(d, z)
            o, x, y, z, length = fg[s]
            out[v] += (w / total) * (o + x * lx * length + y * ly + z * lz)
    return out


def handedness(right, up, fwd):
    return np.sign(np.linalg.det(np.array([right, up, fwd])))


def vertex_normals(p, tris):
    n = np.zeros_like(p)
    c = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])  # area-weighted, GTA front = +cross
    for k in range(3):
        np.add.at(n, tris[:, k], c)
    return n / np.linalg.norm(n, axis=1, keepdims=True)


def tangents(p, uv, n, tris):
    t = np.zeros_like(p)
    b = np.zeros_like(p)
    e1, e2 = p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]]
    d1, d2 = uv[tris[:, 1]] - uv[tris[:, 0]], uv[tris[:, 2]] - uv[tris[:, 0]]
    r = 1.0 / (d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1])
    sdir = (e1 * d2[:, 1:] - e2 * d1[:, 1:]) * r[:, None]
    tdir = (e2 * d1[:, :1] - e1 * d2[:, :1]) * r[:, None]
    for k in range(3):
        np.add.at(t, tris[:, k], sdir)
        np.add.at(b, tris[:, k], tdir)
    t = t - n * np.sum(n * t, 1, keepdims=True)
    t /= np.linalg.norm(t, axis=1, keepdims=True)
    w = np.where(np.sum(np.cross(n, t) * b, 1) < 0, -1.0, 1.0)
    return t, w


def skin_weights(skin, names, bone_index):
    """Per vertex: 4 (index, weight byte) pairs, merged per GTA bone, the largest 4, bytes summing to 255."""
    out = []
    for inf in skin:
        acc = {}
        for j, w in inf:
            b = bone_index[skin_bone(names[j])]
            acc[b] = acc.get(b, 0.0) + w
        top = sorted(acc.items(), key=lambda kv: -kv[1])[:4]
        total = sum(w for _, w in top)
        q = [int(round(255 * w / total)) for _, w in top]
        q[0] += 255 - sum(q)
        pairs = [(b, qq) for (b, _), qq in zip(top, q)]
        pairs += [(0, 0)] * (4 - len(pairs))
        out.append(pairs)
    return out


def f(v):
    return f"{v:.7g}"


def ydd_xml(skeleton_xml, bones, p, n, t, tw, uv, weights, tris, normal_tex, spec_tex):
    lo, hi = p.min(0), p.max(0)
    centre = (lo + hi) / 2
    radius = float(np.linalg.norm(p - centre, axis=1).max())
    rows = []
    for i in range(len(p)):
        bw = " ".join(str(w) for _, w in weights[i])
        bi = " ".join(str(b) for b, _ in weights[i])
        rows.append(f"        {f(p[i,0])} {f(p[i,1])} {f(p[i,2])}   {bw}   {bi}   {f(n[i,0])} {f(n[i,1])} {f(n[i,2])}   "
                    f"255 0 0 255   0 0 0 0   {f(uv[i,0])} {f(uv[i,1])}   0 0   "
                    f"{f(t[i,0])} {f(t[i,1])} {f(t[i,2])} {f(tw[i])}")
    tex = []
    for name, usage, (w, h, mips, fmt) in ((NORMAL, "NORMAL", normal_tex), (SPEC, "SPECULAR", spec_tex)):
        tex.append(f"""    <Item>
     <Name>{name}</Name>
     <Unk32 value="0" />
     <Usage>{usage}</Usage>
     <UsageFlags>0</UsageFlags>
     <ExtraFlags value="0" />
     <Width value="{w}" />
     <Height value="{h}" />
     <MipLevels value="{mips}" />
     <Format>{fmt}</Format>
     <FileName>{name}.dds</FileName>
    </Item>""")
    vec = lambda tag, v: f'<{tag} x="{f(v[0])}" y="{f(v[1])}" z="{f(v[2])}" />'  # noqa: E731
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<DrawableDictionary>
 <Item>
  <Name>{DRAWABLE}</Name>
  {vec("BoundingSphereCenter", centre)}
  <BoundingSphereRadius value="{f(radius)}" />
  {vec("BoundingBoxMin", lo)}
  {vec("BoundingBoxMax", hi)}
  <LodDistHigh value="9998" />
  <LodDistMed value="9998" />
  <LodDistLow value="9998" />
  <LodDistVlow value="9998" />
  <FlagsHigh value="1" />
  <FlagsMed value="0" />
  <FlagsLow value="0" />
  <FlagsVlow value="0" />
  <ShaderGroup>
   <TextureDictionary>
{chr(10).join(tex)}
   </TextureDictionary>
   <Shaders>
    <Item>
     <Name>ped_alpha</Name>
     <FileName>ped_alpha.sps</FileName>
     <RenderBucket value="1" />
     <Parameters>
      <Item name="DiffuseSampler" type="Texture">
       <Name>{DIFFUSE}</Name>
      </Item>
      <Item name="BumpSampler" type="Texture">
       <Name>{NORMAL}</Name>
      </Item>
      <Item name="SpecSampler" type="Texture">
       <Name>{SPEC}</Name>
      </Item>
      <Item name="bumpiness" type="Vector" x="1" y="0" z="0" w="0" />
      <Item name="specularFresnel" type="Vector" x="0.96" y="0" z="0" w="0" />
      <Item name="specularFalloffMult" type="Vector" x="100" y="0" z="0" w="0" />
      <Item name="specularIntensityMult" type="Vector" x="1" y="0" z="0" w="0" />
     </Parameters>
    </Item>
   </Shaders>
  </ShaderGroup>
{skeleton_xml}
  <DrawableModelsHigh>
   <Item>
    <RenderMask value="255" />
    <Flags value="1" />
    <HasSkin value="1" />
    <BoneIndex value="0" />
    <Unknown1 value="{len(bones)}" />
    <Geometries>
     <Item>
      <ShaderIndex value="0" />
      <BoundingBoxMin x="{f(lo[0])}" y="{f(lo[1])}" z="{f(lo[2])}" w="0" />
      <BoundingBoxMax x="{f(hi[0])}" y="{f(hi[1])}" z="{f(hi[2])}" w="0" />
      <BoneIDs>{", ".join(str(i) for i in range(len(bones)))}</BoneIDs>
      <VertexBuffer>
       <Flags value="0" />
       <Layout type="GTAV1">
        <Position />
        <BlendWeights />
        <BlendIndices />
        <Normal />
        <Colour0 />
        <Colour1 />
        <TexCoord0 />
        <TexCoord1 />
        <Tangent />
       </Layout>
       <Data>
{chr(10).join(rows)}
       </Data>
      </VertexBuffer>
      <IndexBuffer>
       <Data>{" ".join(str(int(i)) for i in tris.ravel())}</Data>
      </IndexBuffer>
     </Item>
    </Geometries>
   </Item>
  </DrawableModelsHigh>
  <Lights />
 </Item>
</DrawableDictionary>
"""


def ytd_xml(w, h, mips):
    return f"""<?xml version="1.0" encoding="UTF-8"?>
<TextureDictionary>
 <Item>
  <Name>{DIFFUSE}</Name>
  <Unk32 value="0" />
  <Usage>DIFFUSE</Usage>
  <UsageFlags>0</UsageFlags>
  <ExtraFlags value="0" />
  <Width value="{w}" />
  <Height value="{h}" />
  <MipLevels value="{mips}" />
  <Format>D3DFMT_A8R8G8B8</Format>
  <FileName>{DIFFUSE}.dds</FileName>
 </Item>
</TextureDictionary>
"""


YMT = f"""<?xml version="1.0" encoding="UTF-8"?>
<CPedVariationInfo name="{DLC}">
 <bHasTexVariations value="false" />
 <bHasDrawblVariations value="false" />
 <bHasLowLODs value="false" />
 <bIsSuperLOD value="false" />
 <availComp>255 255 255 255 255 255 255 255 255 0 255 255</availComp>
 <aComponentData3 itemType="CPVComponentData">
  <Item>
   <numAvailTex value="1" />
   <aDrawblData3 itemType="CPVDrawblData">
    <Item>
     <propMask value="9" />
     <numAlternatives value="0" />
     <aTexData itemType="CPVTextureData">
      <Item>
       <texId value="0" />
       <distribution value="255" />
      </Item>
     </aTexData>
     <clothData>
      <ownsCloth value="false" />
     </clothData>
    </Item>
   </aDrawblData3>
  </Item>
 </aComponentData3>
 <aSelectionSets itemType="CPedSelectionSet" />
 <compInfos itemType="CComponentInfo">
  <Item>
   <pedXml_audioID>none</pedXml_audioID>
   <pedXml_audioID2>none</pedXml_audioID2>
   <pedXml_expressionMods>0 0 0 0 0</pedXml_expressionMods>
   <flags value="0" />
   <inclusions>0</inclusions>
   <exclusions>0</exclusions>
   <pedXml_vfxComps>PV_COMP_HEAD</pedXml_vfxComps>
   <pedXml_flags value="0" />
   <pedXml_compIdx value="9" />
   <pedXml_drawblIdx value="0" />
  </Item>
 </compInfos>
 <propInfo>
  <numAvailProps value="0" />
  <aPropMetaData itemType="CPedPropMetaData" />
  <aAnchors itemType="CAnchorProps" />
 </propInfo>
 <dlcName>{DLC}</dlcName>
</CPedVariationInfo>
"""

SHOP = f"""<?xml version="1.0" encoding="UTF-8"?>
<ShopPedApparel>
  <pedName>player_two</pedName>
  <dlcName>{DLC}</dlcName>
  <fullDlcName>player_two_{DLC}</fullDlcName>
  <nameHash />
  <creatureMetaData></creatureMetaData>
  <eCharacter>SCR_CHAR_TREVOR</eCharacter>
  <pedComponents />
  <pedProps />
  <pedOutfits />
</ShopPedApparel>
"""


def ycdtool(*args):
    subprocess.run([*YCDTOOL, *args], check=True, stdout=subprocess.DEVNULL)


def main():
    gta_dir, out = Path(sys.argv[1]), Path(sys.argv[2])
    shutil.rmtree(out, ignore_errors=True)
    xml = out / "xml"
    xml.mkdir(parents=True)

    ycdtool("toxml", str(gta_dir), str(xml / "source"), SKELETON_SOURCE)
    src = (xml / "source/uppr_001_u.ydd.xml").read_text()
    skeleton_xml = re.search(r"  <Skeleton>.*?</Skeleton>", src, re.S).group(0)
    bones = re.findall(r"<Name>([^<]+)</Name>", skeleton_xml)
    bone_index = {b: i for i, b in enumerate(bones)}

    model = core.extract_by_name(MODEL)
    sk = Skeleton(model)
    world = sk.world()
    msm2_at = {nm: world[i][3, :3] for i, nm in enumerate(sk.names)}
    gta_at = gta_skeleton()
    hm = handedness(msm2_at["RT_uparm"] - msm2_at["LF_uparm"], msm2_at["head"] - msm2_at["pelvis"],
                    msm2_at["RT_ball"] - msm2_at["RT_foot"])
    hg = handedness(gta_at["SKEL_R_UpperArm"] - gta_at["SKEL_L_UpperArm"], gta_at["SKEL_Head"] - gta_at["SKEL_Pelvis"],
                    gta_at["SKEL_R_Toe0"] - gta_at["SKEL_R_Foot"])
    assert hm == hg, "MSM2 and GTA skeletons differ in handedness: the segment frames' z would mirror"

    pos, uv, tris, skin = mesh(model)
    p = carry(pos, skin, sk.names, msm2_at, gta_at)
    weights = skin_weights(skin, sk.names, bone_index)
    # Both sides: the second copy has the other winding and the negated normal (tangent kept, bitangent sign kept).
    n = vertex_normals(p, tris)
    t, tw = tangents(p, uv, n, tris)
    nv = len(p)
    P, UV, W = np.vstack([p, p]), np.vstack([uv, uv]), weights + weights
    N, T, TW = np.vstack([n, -n]), np.vstack([t, t]), np.concatenate([tw, -tw])
    TRIS = np.vstack([tris, tris[:, ::-1] + nv])

    texdir = xml / DRAWABLE
    texdir.mkdir()
    fmt, w, h, mips, data = texture("n")
    assert fmt == 83, f"_n format {fmt}"
    dds(texdir / f"{NORMAL}.dds", 83, w, h, mips, data)
    normal_tex = (w, h, mips, "D3DFMT_ATI2")
    spec_mips = spec_texture(texdir / f"{SPEC}.dds")
    spec_tex = (512, 512, spec_mips, "D3DFMT_A8R8G8B8")
    (xml / f"{DRAWABLE}.ydd.xml").write_text(ydd_xml(skeleton_xml, bones, P, N, T, TW, UV, W, TRIS, normal_tex, spec_tex))

    (xml / DIFFUSE).mkdir()
    (xml / f"{DIFFUSE}.ytd.xml").write_text(ytd_xml(*diffuse_texture(xml / DIFFUSE / f"{DIFFUSE}.dds")))
    (xml / f"player_two_{DLC}.ymt.xml").write_text(YMT)

    ycdtool("fromxml", str(xml / f"{DRAWABLE}.ydd.xml"), str(out / f"{DRAWABLE}.ydd"))
    ycdtool("fromxml", str(xml / f"{DIFFUSE}.ytd.xml"), str(out / f"{DIFFUSE}.ytd"))
    ycdtool("fromxml", str(xml / f"player_two_{DLC}.ymt.xml"), str(out / f"player_two_{DLC}.ymt"))
    (out / f"player_two_{DLC}_shop.meta").write_text(SHOP)
    used = sorted({bones[b] for v in weights for b, q in v if q})
    print(f"{out}: {len(P)} vertices, {len(TRIS)} triangles (both windings), bones {used}; "
          f"bind extent x {P[:,0].min():.3f}..{P[:,0].max():.3f} y {P[:,1].min():.3f}..{P[:,1].max():.3f} "
          f"z {P[:,2].min():.3f}..{P[:,2].max():.3f}")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""spidersense_fx.py: trevorswing_fx.ytd, the textures GtaThreats draws MSM2's spider sense with (threats.h) and, with --web-dump, the web shell's (web_fx.py). Shapes and
colours are measured in MSM2's own footage (dev/spidersense-1, docs/log/claude-spidersense.md "The look as MSM2's"),
the install's VFX being procedural material graphs:

- ss_halo: the rings around the head (hero_danger_rings_marvel): a dark frosted disc, a ring and a band of slanted radial
  blades, white; the blades' tips at 0.89 of the texture's half size (the draw scales it, threat_look.h kHaloRadius).
- ss_glow: the red glow of the imminent danger, the profile sampled from the footage (alpha against the ring radius).
- ss_bead / ss_beadr: one drop of the ranged warning's chain (SpiderSenseRangedWarning), tip up (toward the shooter),
  rim down (toward the hero): white clear and red filled.

A8R8G8B8 with mips to 4x4, through ycdtool fromxml (Enhanced's gen9 layout). anim/pack.py puts the ytd in the
trevorswing pack's cdimage, where REQUEST_STREAMED_TEXTURE_DICT("trevorswing_fx") finds it."""
import argparse
import struct
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(Path(__file__).resolve().parent))

import os
import shutil

_DOTNET = os.environ.get("DOTNET") or (
    str(ROOT / "data/tools/dotnet10/dotnet")
    if (ROOT / "data/tools/dotnet10/dotnet").exists()
    else (shutil.which("dotnet") or "dotnet")
)
YCDTOOL = [_DOTNET, os.environ.get("YCDTOOL_DLL") or str(ROOT / "data/gta/ycdtool/ycdtool.dll")]
OUT = Path(os.environ.get("TS_FX_DIR") or (ROOT / "data/gta/spidersense"))
HALO_SIZE, GLOW_SIZE = 512, 256
BEAD_W, BEAD_H = 128, 256
HALO_EDGE = 1.12   # the halo texture's half size in ring radii (the outer ring is 1.0)
GLOW_EDGE = 2.2    # the glow texture's half size in ring radii
# the red glow's alpha against the radius in ring radii (measured: the ground's green channel in dev/spidersense-1 n=1090
# against the same ground without it: 0.66 inside (the head's red suit at n=1090 reads 0.74), 0.56 at 0.9, 0.50 at 1.15, 0.37 at 1.4, 0.16 at 1.65, 0.03 at 2.05)
GLOW_PROFILE = ((0.0, 0.66), (0.5, 0.66), (0.9, 0.56), (1.15, 0.50), (1.4, 0.37), (1.65, 0.16), (2.05, 0.03), (GLOW_EDGE, 0.0))
GLOW_RGB = (200, 18, 8)


def argb_dds(path, levels):
    """A8R8G8B8 DDS (B G R A in memory) from (h, w, 4) RGBA uint8 mips, largest first (webwings.py's writer)."""
    h, w = levels[0].shape[:2]
    hdr = struct.pack("<7I", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x8, h, w, w * 4, 0, len(levels))
    hdr += b"\0" * 44 + struct.pack("<8I", 32, 0x41, 0, 32, 0xff0000, 0xff00, 0xff, 0xff000000)
    hdr += struct.pack("<5I", 0x1000 | 0x400000 | 0x8, 0, 0, 0, 0)
    path.write_bytes(b"DDS " + hdr + b"".join(np.ascontiguousarray(a[..., [2, 1, 0, 3]]).tobytes() for a in levels))


def smooth(x, lo, hi):
    t = np.clip((x - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def over(layers):
    """Straight-alpha 'over' of (rgb 0..1 (3,), alpha) layers, bottom first: (h, w, 4) float."""
    rgb = np.zeros(layers[0][1].shape + (3,))
    a = np.zeros(layers[0][1].shape)
    for color, alpha in layers:
        color = np.asarray(color, np.float64)
        out = alpha + a * (1 - alpha)
        rgb = np.where(out[..., None] > 0, (color * alpha[..., None] + rgb * (a * (1 - alpha))[..., None]) / np.maximum(out, 1e-9)[..., None], rgb)
        a = out
    return np.dstack([rgb, a])


def halo():
    """White rings around the head as MSM2 draws them (dev/spidersense-1 n=3334..3358 from behind, n=1062 from the side): a
    dark frosted disc to 0.43 with a thin rim, a bright ring at 0.70 and a band of 64 short radial blades from 0.78 out to 0.98
    (some reaching 1.08), slanted, ragged in length and brightness, with the outer edge only faintly lined."""
    n = HALO_SIZE
    y, x = np.mgrid[0:n, 0:n].astype(np.float64)
    c = (n - 1) / 2
    r = np.hypot(x - c, y - c) / c * HALO_EDGE
    th = np.arctan2(y - c, x - c)
    # MSM2's halo sits on a darker translucent disc: the gaps between the blades and the band between the rings are darker than the ground
    disc = np.maximum(0.36 * (1 - smooth(r, 0.40, 0.44)), 0.22 * (1 - smooth(r, 0.98, 1.04)))
    line = lambda at, w, a: a * np.exp(-((r - at) / w) ** 2)
    rings = np.maximum.reduce([line(0.46, 0.008, 0.55), line(0.70, 0.016, 0.80), line(0.985, 0.010, 0.35)])
    count = 64
    pos = th * count / (2 * np.pi) + 0.6 * (r - 0.78) / 0.20
    across = np.abs(pos % 1.0 - 0.5)
    idx = np.floor(pos).astype(int) % count
    rng = np.random.default_rng(7)   # per blade: its length and brightness (MSM2's blades are ragged)
    length = rng.uniform(0.93, 1.08, count)[idx]
    bright = rng.uniform(0.7, 1.0, count)[idx]
    half = 0.30 + 0.10 * np.clip((r - 0.78) / 0.20, 0, 1)
    blade = (1 - smooth(across, half * 0.7, half)) * smooth(r, 0.775, 0.81) * (1 - smooth(r, length - 0.03, length))
    blade *= (0.60 + 0.40 * np.clip((r - 0.78) / 0.20, 0, 1)) * bright
    blade *= 0.85 + 0.15 * np.cos(th - 0.6)
    edge = 1 - smooth(r, 1.08, HALO_EDGE)
    white = np.maximum(rings, blade) * edge
    out = over([((0, 0, 0), disc), ((1, 1, 1), white)])
    out[..., 3] = np.asarray(Image.fromarray(np.round(out[..., 3] * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.1))) / 255.0
    return out


def glow():
    n = GLOW_SIZE
    y, x = np.mgrid[0:n, 0:n].astype(np.float64)
    c = (n - 1) / 2
    r = np.hypot(x - c, y - c) / c * GLOW_EDGE
    a = np.interp(r, *zip(*GLOW_PROFILE))
    return np.dstack([np.broadcast_to(np.asarray(GLOW_RGB) / 255.0, (n, n, 3)), a])


def bead(red):
    """One drop of the ranged warning's chain: tip (v = 0) toward the shooter, rim (v = 1) toward the hero. A narrow
    stem widening to the rim, a bright outline, a brighter rim band, and a fill (clear white; red when imminent)."""
    y, x = np.mgrid[0:BEAD_H, 0:BEAD_W].astype(np.float64)
    u = (x + 0.5) / BEAD_W * 2 - 1
    v = (y + 0.5) / BEAD_H
    v0 = 0.86
    h = 0.18 + 0.70 * smooth(np.minimum(v, v0), 0.30, v0)   # a neck, then the bowl widening to the rim
    cap = v > v0
    e = np.sqrt(((v - v0) / (1 - v0)) ** 2 + (u / 0.88) ** 2)
    inside = np.where(cap, e < 1, np.abs(u) < h)
    edge_dist = np.where(cap, (1 - e) * 0.88, h - np.abs(u))   # across-the-edge distance in half-widths
    thick = np.where(cap, 0.16, 0.055)
    outline = np.exp(-(np.maximum(edge_dist, 0) / thick) ** 2) * inside
    fill = np.where(inside, (0.62 if red else 0.20) + (0.0 if red else 0.12) * v, 0.0)
    soft = 1 - smooth(-edge_dist, 0.0, 0.03)  # anti-aliased silhouette
    alpha = np.maximum(outline * 0.95, fill) * np.clip(soft, 0, 1) * inside
    if red:
        body = np.array([255, 68, 38]) / 255.0
        rim = np.array([255, 232, 205]) / 255.0
        rgb = body + (rim - body) * np.clip(outline * 1.2, 0, 1)[..., None]
    else:
        rgb = np.ones((BEAD_H, BEAD_W, 3))
    return np.dstack([rgb, alpha])


def levels(rgba):
    out = []
    im = Image.fromarray(np.round(np.clip(rgba, 0, 1) * 255).astype(np.uint8), "RGBA")
    w, h = im.size
    while w >= 4 and h >= 4:
        out.append(np.asarray(im if (w, h) == im.size else im.resize((w, h), Image.LANCZOS)).copy())
        w, h = w // 2, h // 2
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--web-dump", type=Path, help="the textures dumped by tests/host/webshell_material_host (web_fx.py): adds web_shape")
    ap.add_argument("--web-from-msm2", action="store_true", help="extract web_shape directly from MSM2_DIR via webwings.texture_by_path")
    ap.add_argument("--out", type=Path, default=OUT, help="output directory")
    args = ap.parse_args()
    out_dir = args.out
    start = time.time()
    out_dir.mkdir(parents=True, exist_ok=True)
    xml = out_dir / "xml"
    tex = xml / "trevorswing_fx"
    tex.mkdir(parents=True, exist_ok=True)
    items = []
    textures = [("ss_halo", halo()), ("ss_glow", glow()), ("ss_bead", bead(False)), ("ss_beadr", bead(True))]
    if args.web_dump:
        import web_fx
        textures.append(("web_shape", web_fx.web_shape(args.web_dump)))
    elif args.web_from_msm2:
        import io
        import webwings as ww
        fmt, w, h, _mips, raw = ww.texture_by_path(r"textures\effects\i20\webs\webblanket\webblanket_fullshape_02.texture")
        assert fmt in (71, 72), f"web_shape expected BC1, got dxgi {fmt}"
        # Mip 1 (1024x1024)
        at = max(1, w // 4) * max(1, h // 4) * 8
        mw, mh = max(1, w >> 1), max(1, h >> 1)
        size = max(1, mw // 4) * max(1, mh // 4) * 8
        hdr = struct.pack("<4s7I44x", b"DDS ", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000, mh, mw, size, 0, 1)
        hdr += struct.pack("<8I", 32, 4, struct.unpack("<I", b"DX10")[0], 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0)
        hdr += struct.pack("<5I", 71, 3, 0, 1, 0)
        px = np.asarray(Image.open(io.BytesIO(hdr + raw[at : at + size])).convert("RGB"), np.float64) / 255.0
        shade = 0.78 + 0.22 * px[..., 0]
        textures.append(("web_shape", np.dstack([np.repeat(shade[..., None], 3, axis=2), px[..., 1]])))
    for name, rgba in textures:
        lv = levels(rgba)
        argb_dds(tex / f"{name}.dds", lv)
        Image.fromarray(lv[0]).save(out_dir / f"{name}.png")
        items.append(f""" <Item>
  <Name>{name}</Name>
  <Unk32 value="0" />
  <Usage>DIFFUSE</Usage>
  <UsageFlags>0</UsageFlags>
  <ExtraFlags value="0" />
  <Width value="{lv[0].shape[1]}" />
  <Height value="{lv[0].shape[0]}" />
  <MipLevels value="{len(lv)}" />
  <Format>D3DFMT_A8R8G8B8</Format>
  <FileName>{name}.dds</FileName>
 </Item>""")
    (xml / "trevorswing_fx.ytd.xml").write_text('<?xml version="1.0" encoding="UTF-8"?>\n<TextureDictionary>\n' +
                                                "\n".join(items) + "\n</TextureDictionary>\n")
    subprocess.run(YCDTOOL + ["fromxml", str(xml / "trevorswing_fx.ytd.xml"), str(out_dir / "trevorswing_fx.ytd")], check=True)
    print(out_dir / "trevorswing_fx.ytd", f"{time.time() - start:.1f} s")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""spidersense_fx.py: trevorswing_fx.ytd, the textures GtaThreats draws MSM2's spider sense with (threats.h):

- ss_halo: MSM2's hero_danger_rings as seen on Peter's head (dev/spidersense-1 3880-3905, the rings' material is
  procedural, hero_danger_rings_marvel.materialgraph): three concentric rings of short radial strokes around the
  head, white, the inner one densest; drawn screen-facing at the head, tinted red for the imminent danger.
- ss_glow: the red glow behind the rings during the imminent danger (a soft radial falloff, tinted at draw).

A8R8G8B8 256x256 with mips to 4x4, through ycdtool fromxml (Enhanced's gen9 layout). anim/pack.py puts the ytd in the
trevorswing pack's cdimage, where REQUEST_STREAMED_TEXTURE_DICT("trevorswing_fx") finds it."""
import struct
import subprocess
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[3]

YCDTOOL = [str(ROOT / "data/tools/dotnet10/dotnet"), str(ROOT / "data/gta/ycdtool/ycdtool.dll")]
OUT = ROOT / "data/gta/spidersense"
SIZE = 256


def argb_dds(path, levels):
    """A8R8G8B8 DDS (B G R A in memory) from (s, s, 4) RGBA uint8 mips, largest first (webwings.py's writer)."""
    s = levels[0].shape[0]
    hdr = struct.pack("<7I", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x8, s, s, s * 4, 0, len(levels))
    hdr += b"\0" * 44 + struct.pack("<8I", 32, 0x41, 0, 32, 0xff0000, 0xff00, 0xff, 0xff000000)
    hdr += struct.pack("<5I", 0x1000 | 0x400000 | 0x8, 0, 0, 0, 0)
    path.write_bytes(b"DDS " + hdr + b"".join(np.ascontiguousarray(a[..., [2, 1, 0, 3]]).tobytes() for a in levels))


def halo():
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(np.float64)
    c = (SIZE - 1) / 2
    r = np.hypot(x - c, y - c) / c
    th = np.arctan2(y - c, x - c)
    a = np.zeros_like(r)
    # (radius, stroke length, strokes around, stroke width in radians, weight)
    # bold as MSM2's (dev/spidersense-1 3880-3896): the ticks long and wide, the outer rings nearly as bright
    for radius, length, count, width, weight in ((0.46, 0.13, 72, 0.032, 1.0), (0.66, 0.11, 60, 0.034, 0.95),
                                                 (0.84, 0.09, 48, 0.038, 0.85)):
        phase = (th * count / (2 * np.pi)) % 1.0
        stroke = np.clip(1.0 - np.abs(phase - 0.5) / (width * count / (2 * np.pi)), 0, 1)
        radial = np.clip(1.0 - np.abs(r - radius) / (length / 2), 0, 1) ** 1.5
        ring = np.exp(-((r - radius) / 0.016) ** 2) * 0.75
        a = np.maximum(a, weight * np.maximum(stroke * radial, ring))
    a *= np.clip((1.0 - r) / 0.06, 0, 1)
    return a


def glow():
    y, x = np.mgrid[0:SIZE, 0:SIZE].astype(np.float64)
    c = (SIZE - 1) / 2
    r = np.hypot(x - c, y - c) / c
    return np.clip(np.exp(-((r - 0.45) / 0.28) ** 2) - 0.02, 0, 1) * np.clip((1.0 - r) / 0.1, 0, 1)


def levels(alpha):
    out = []
    im = Image.fromarray(np.round(alpha * 255).astype(np.uint8))
    s = SIZE
    while s >= 4:
        a = np.asarray(im.resize((s, s), Image.LANCZOS)) if s != SIZE else np.asarray(im)
        rgba = np.empty((s, s, 4), np.uint8)
        rgba[..., :3] = 255
        rgba[..., 3] = a
        out.append(rgba)
        s //= 2
    return out


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    xml = OUT / "xml"
    tex = xml / "trevorswing_fx"
    tex.mkdir(parents=True, exist_ok=True)
    items = []
    for name, alpha in (("ss_halo", halo()), ("ss_glow", glow())):
        lv = levels(alpha)
        argb_dds(tex / f"{name}.dds", lv)
        Image.fromarray(lv[0]).save(OUT / f"{name}.png")
        items.append(f""" <Item>
  <Name>{name}</Name>
  <Unk32 value="0" />
  <Usage>DIFFUSE</Usage>
  <UsageFlags>0</UsageFlags>
  <ExtraFlags value="0" />
  <Width value="{SIZE}" />
  <Height value="{SIZE}" />
  <MipLevels value="{len(lv)}" />
  <Format>D3DFMT_A8R8G8B8</Format>
  <FileName>{name}.dds</FileName>
 </Item>""")
    (xml / "trevorswing_fx.ytd.xml").write_text('<?xml version="1.0" encoding="UTF-8"?>\n<TextureDictionary>\n' +
                                                "\n".join(items) + "\n</TextureDictionary>\n")
    subprocess.run(YCDTOOL + ["fromxml", str(xml / "trevorswing_fx.ytd.xml"), str(OUT / "trevorswing_fx.ytd")], check=True)
    print(OUT / "trevorswing_fx.ytd")


if __name__ == "__main__":
    main()

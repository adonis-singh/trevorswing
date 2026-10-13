"""web_fx.py: the web shell's texture for trevorswing_fx.ytd (spidersense_fx.py builds the dictionary), from MSM2's own.

The hunter's web shell (characters/enemy/enm_webrap/enm_male/enm_male_webwrap_anim.model, 107 joints) has one material, gdgt_webblanket_blanket_01
(materialgraph .../enm_webshot_impact_growing_01/gdgt_webblanket_blanket_01.materialgraph); its slot abdad780 is textures/effects/i20/webs/webblanket/
webblanket_fullshape_02.texture: 2048 x 2048 BC1, the net as the model's UVs lay it over the suit (the green channel is the strands, the red channel the
strands' shading). tests/host/webshell_material_host.cpp reads the material from the install and dumps the texture's mips (NAME.raw, NAME.txt); this turns
mip 1 (1024 x 1024) into web_shape: white where the net is (alpha = the strands), shaded by the red channel. The draw (webdraw.cpp) colours and lights it.
"""
import io
import struct
from pathlib import Path

import numpy as np
from PIL import Image

SHAPE = "webblanket_fullshape_02"
BC1 = 71


def bc1_mip(dump: Path, name: str, mip: int) -> Image.Image:
    """Mip `mip` of a dumped BC1 texture, as an image (Pillow's DDS reader on the blocks with a DX10 header)."""
    w, h, mips, fmt, layers = map(int, (dump / f"{name}.txt").read_text().split())
    if fmt != BC1 or layers != 1:
        raise SystemExit(f"{name}: expected a BC1 texture of one layer, got dxgi {fmt} x {layers}")
    raw = (dump / f"{name}.raw").read_bytes()
    at = 0
    for m in range(mip):
        at += max(1, (w >> m) // 4) * max(1, (h >> m) // 4) * 8
    mw, mh = max(1, w >> mip), max(1, h >> mip)
    size = max(1, mw // 4) * max(1, mh // 4) * 8
    hdr = struct.pack("<4s7I44x", b"DDS ", 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000, mh, mw, size, 0, 1)
    hdr += struct.pack("<8I", 32, 4, struct.unpack("<I", b"DX10")[0], 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0)
    hdr += struct.pack("<5I", fmt, 3, 0, 1, 0)
    return Image.open(io.BytesIO(hdr + raw[at:at + size])).convert("RGB")


def web_shape(dump: Path) -> np.ndarray:
    """(h, w, 4) float RGBA 0..1: alpha the strands (green), colour white shaded by the red channel (0.78 .. 1)."""
    px = np.asarray(bc1_mip(dump, SHAPE, 1), np.float64) / 255.0
    shade = 0.78 + 0.22 * px[..., 0]
    return np.dstack([np.repeat(shade[..., None], 3, axis=2), px[..., 1]])

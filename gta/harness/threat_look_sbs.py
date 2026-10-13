#!/usr/bin/env python3
"""threat_look_sbs.py OUT LABEL MSM2_IMG mx my mh GTA_IMG gx gy gh [half_w half_h]: a still of MSM2's spider sense (left) next to
GTA's (right), both centred on the halo's middle (x, y) and scaled so that the head-sized reference length (mh / gh px, any
common unit such as 'Peter's hero height') becomes 400 px (docs/log/claude-spidersense.md "The look as MSM2's"). Stills of the
MSM2 take come from `ffmpeg -i video.mp4 -vf select=eq(n\\,N)` (video_map.csv gives the game frame), GTA's from a session's
threat.mkv."""
import sys

from PIL import Image, ImageDraw


def crop(path, x, y, h, hw, hh):
    im = Image.open(path).convert("RGB")
    s = 400.0 / h
    im = im.resize((int(im.width * s), int(im.height * s)), Image.LANCZOS)
    return im.crop((int(x * s - hw), int(y * s - hh), int(x * s + hw), int(y * s + hh)))


def main():
    out, label, m = sys.argv[1:4]
    mx, my, mh = map(float, sys.argv[4:7])
    g = sys.argv[7]
    gx, gy, gh = map(float, sys.argv[8:11])
    hw, hh = (int(sys.argv[11]), int(sys.argv[12])) if len(sys.argv) > 12 else (260, 200)
    sheet = Image.new("RGB", (4 * hw + 8, 2 * hh + 24), (20, 20, 20))
    sheet.paste(crop(m, mx, my, mh, hw, hh), (0, 24))
    sheet.paste(crop(g, gx, gy, gh, hw, hh), (2 * hw + 8, 24))
    d = ImageDraw.Draw(sheet)
    d.text((6, 6), f"MSM2 {m.split('/')[-1]}   {label}", fill=(255, 255, 255))
    d.text((2 * hw + 14, 6), f"GTA {g.split('/')[-1]}", fill=(255, 255, 255))
    sheet.save(out)


if __name__ == "__main__":
    main()

"""Side-by-side images: reference (left) and engine render (right) for every camera in engine/tools/cameras.txt.
Usage: side_by_side.py [renders_dir]   (default data/engine/renders; writes <renders_dir>/side_by_side/<name>.png)
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO = Path(__file__).resolve().parents[2]


def main():
    renders = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO / "data/engine/renders"
    out_dir = renders / "side_by_side"
    out_dir.mkdir(parents=True, exist_ok=True)
    font = ImageFont.load_default(size=28)
    for line in open(REPO / "engine/tools/cameras.txt"):
        if not line.strip() or line.startswith("#"):
            continue
        f = line.split()
        name, ref = f[0], REPO / f[10]
        ref_img = Image.open(ref).convert("RGB")
        eng = Image.open(renders / f"{name}.png").convert("RGB").resize(ref_img.size, Image.LANCZOS)
        w, h = ref_img.size
        canvas = Image.new("RGB", (w * 2 + 8, h + 44), (20, 20, 20))
        canvas.paste(ref_img, (0, 44))
        canvas.paste(eng, (w + 8, 44))
        d = ImageDraw.Draw(canvas)
        d.text((10, 6), f"reference: {f[10]}", fill=(255, 255, 255), font=font)
        d.text((w + 18, 6), f"engine: {name} (eye {f[1]} {f[2]} {f[3]}, fov {f[7]})", fill=(255, 255, 255), font=font)
        canvas.save(out_dir / f"{name}.png")
        print(out_dir / f"{name}.png")


if __name__ == "__main__":
    main()

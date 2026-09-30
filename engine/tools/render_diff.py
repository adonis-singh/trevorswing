"""Per-pixel comparison of engine renders against GTA oracle screenshots (docs/engine/RENDER_VERIFICATION.md).

Metrics over the compared pixels (mask excludes HUD and listed rectangles):
  psnr        PSNR of sRGB values in [0,1] (dB)
  ssim        mean SSIM of luma (Y from sRGB), Gaussian window sigma 1.5, K1 0.01, K2 0.03
  mae         mean absolute sRGB error, averaged over RGB
  p95         95th percentile of the per-pixel max-channel sRGB error
  lum_bias    mean(engine luma - reference luma): signed exposure / brightness offset
  grad_corr   correlation of Sobel gradient magnitudes of luma: geometry and texture alignment, insensitive to
              global lighting differences
  tiles       the same mae and ssim per tile of a cols x rows grid (per-region error map)
Outputs per pair: <out>/<name>.json and <out>/<name>.png (reference | engine / |difference| x4 | SSIM map).

Usage:
  render_diff.py pair <reference.png> <engine.png> <out_dir> <name> [--exclude x0,y0,x1,y1 ...]
  render_diff.py batch <manifest.json> <out_dir>
     manifest: [{"name":..., "reference":..., "engine":..., "exclude": [[x0,y0,x1,y1], ...]}, ...]
     writes <out_dir>/summary.json and <out_dir>/summary.md
"""
import argparse
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

GRID = (8, 6)


def load(p):
    return np.asarray(Image.open(p).convert("RGB"), dtype=np.float64) / 255.0


def luma(img):
    return img @ np.array([0.2126, 0.7152, 0.0722])


def ssim_map(a, b):
    g = lambda x: ndimage.gaussian_filter(x, 1.5, truncate=3.5)
    c1, c2 = 0.01 ** 2, 0.03 ** 2
    ma, mb = g(a), g(b)
    va, vb, cov = g(a * a) - ma * ma, g(b * b) - mb * mb, g(a * b) - ma * mb
    return ((2 * ma * mb + c1) * (2 * cov + c2)) / ((ma * ma + mb * mb + c1) * (va + vb + c2))


def grad_mag(y):
    return np.hypot(ndimage.sobel(y, 0), ndimage.sobel(y, 1))


def heat(x, vmax):
    """Scalar map in [0, vmax] to an RGB heat image (black, red, yellow, white)."""
    t = np.clip(x / vmax, 0, 1)
    rgb = np.stack([np.clip(3 * t, 0, 1), np.clip(3 * t - 1, 0, 1), np.clip(3 * t - 2, 0, 1)], -1)
    return (rgb * 255).astype(np.uint8)


def compare(ref_path, eng_path, exclude):
    ref, eng = load(ref_path), load(eng_path)
    if ref.shape != eng.shape:
        raise SystemExit(f"size mismatch {ref_path} {ref.shape} vs {eng_path} {eng.shape}")
    h, w, _ = ref.shape
    mask = np.ones((h, w), bool)
    for x0, y0, x1, y1 in exclude:
        mask[y0:y1, x0:x1] = False
    d = np.abs(eng - ref)
    dmax = d.max(-1)
    mse = (d[mask] ** 2).mean()
    yr, ye = luma(ref), luma(eng)
    sm = ssim_map(yr, ye)
    gr, ge = grad_mag(yr)[mask], grad_mag(ye)[mask]
    res = {
        "reference": str(ref_path), "engine": str(eng_path), "size": [w, h], "compared_pixels": int(mask.sum()),
        "psnr": float(10 * np.log10(1.0 / mse)) if mse > 0 else float("inf"),
        "ssim": float(sm[mask].mean()),
        "mae": float(d[mask].mean()),
        "p95": float(np.percentile(dmax[mask], 95)),
        "lum_bias": float((ye - yr)[mask].mean()),
        "grad_corr": float(np.corrcoef(gr, ge)[0, 1]),
    }
    cols, rows = GRID
    tiles_mae, tiles_ssim = [], []
    for r in range(rows):
        rm, rs = [], []
        for c in range(cols):
            sl = (slice(r * h // rows, (r + 1) * h // rows), slice(c * w // cols, (c + 1) * w // cols))
            m = mask[sl]
            rm.append(float(d[sl][m].mean()) if m.any() else None)
            rs.append(float(sm[sl][m].mean()) if m.any() else None)
        tiles_mae.append(rm)
        tiles_ssim.append(rs)
    res["tiles"] = {"grid": [cols, rows], "mae": tiles_mae, "ssim": tiles_ssim}
    return res, ref, eng, dmax, sm, mask


def panel(name, res, ref, eng, dmax, sm, mask, out_png):
    h, w, _ = ref.shape
    to8 = lambda x: (np.clip(x, 0, 1) * 255).astype(np.uint8)
    diff = heat(dmax * 4, 1.0)
    ssimimg = heat(1 - np.clip(sm, 0, 1), 1.0)
    for im in (diff, ssimimg):
        im[~mask] = (40, 40, 90)
    top = np.concatenate([to8(ref), to8(eng)], 1)
    bot = np.concatenate([diff, ssimimg], 1)
    img = Image.fromarray(np.concatenate([top, bot], 0))
    # per-tile mae numbers on the difference panel
    d = ImageDraw.Draw(img)
    font = ImageFont.load_default(size=max(12, h // 40))
    cols, rows = res["tiles"]["grid"]
    for r in range(rows):
        for c in range(cols):
            v = res["tiles"]["mae"][r][c]
            if v is not None:
                d.text((c * w // cols + 6, h + r * h // rows + 4), f"{v:.3f}", fill=(120, 255, 120), font=font)
    lab = ImageFont.load_default(size=max(14, h // 30))
    d.text((8, 8), "reference", fill=(255, 255, 255), font=lab, stroke_width=2, stroke_fill=(0, 0, 0))
    d.text((w + 8, 8), "engine", fill=(255, 255, 255), font=lab, stroke_width=2, stroke_fill=(0, 0, 0))
    d.text((8, h + h - h // 20), f"|diff| x4 (max channel)   {name}", fill=(255, 255, 255), font=lab, stroke_width=2, stroke_fill=(0, 0, 0))
    d.text((w + 8, h + h - h // 20),
           f"1-SSIM   psnr {res['psnr']:.2f} ssim {res['ssim']:.3f} mae {res['mae']:.3f} grad {res['grad_corr']:.3f}",
           fill=(255, 255, 255), font=lab, stroke_width=2, stroke_fill=(0, 0, 0))
    img.save(out_png)


def run_pair(ref, eng, out_dir, name, exclude):
    out_dir.mkdir(parents=True, exist_ok=True)
    res, *imgs = compare(ref, eng, exclude)
    res["name"] = name
    res["exclude"] = [list(e) for e in exclude]
    panel(name, res, *imgs, out_dir / f"{name}.png")
    (out_dir / f"{name}.json").write_text(json.dumps(res, indent=1))
    return res


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("pair")
    p.add_argument("reference")
    p.add_argument("engine")
    p.add_argument("out_dir")
    p.add_argument("name")
    p.add_argument("--exclude", action="append", default=[], help="x0,y0,x1,y1 in reference pixels")
    b = sub.add_parser("batch")
    b.add_argument("manifest")
    b.add_argument("out_dir")
    a = ap.parse_args()
    if a.cmd == "pair":
        ex = [tuple(int(v) for v in e.split(",")) for e in a.exclude]
        r = run_pair(Path(a.reference), Path(a.engine), Path(a.out_dir), a.name, ex)
        print(json.dumps({k: r[k] for k in ("psnr", "ssim", "mae", "p95", "lum_bias", "grad_corr")}))
        return
    out = Path(a.out_dir)
    rows = []
    for e in json.load(open(a.manifest)):
        r = run_pair(Path(e["reference"]), Path(e["engine"]), out, e["name"], [tuple(x) for x in e.get("exclude", [])])
        r.update({k: e[k] for k in e if k not in ("reference", "engine", "exclude", "name")})
        rows.append(r)
        print(f"{e['name']}: psnr {r['psnr']:.2f} ssim {r['ssim']:.3f} mae {r['mae']:.4f} p95 {r['p95']:.3f} "
              f"lum_bias {r['lum_bias']:+.3f} grad_corr {r['grad_corr']:.3f}")
    (out / "summary.json").write_text(json.dumps(rows, indent=1))
    md = ["| name | psnr dB | ssim | mae | p95 | lum bias | grad corr |", "|---|---|---|---|---|---|---|"]
    md += [f"| {r['name']} | {r['psnr']:.2f} | {r['ssim']:.3f} | {r['mae']:.4f} | {r['p95']:.3f} | {r['lum_bias']:+.3f} | "
           f"{r['grad_corr']:.3f} |" for r in rows]
    (out / "summary.md").write_text("\n".join(md) + "\n")


if __name__ == "__main__":
    sys.exit(main())

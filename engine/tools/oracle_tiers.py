"""Tier 1 / tier 2 pass counts of an oracle diff (docs/engine/RENDER_VERIFICATION.md, Tolerances) and the noise floor.

Reads <diff>/summary.json (render_diff.py batch). With --repeat <dir>, also diffs every repeated game capture
(gta/harness/oracle_shots.py --out <dir>) against the main capture of the same shot (render_diff.py pair) and prints
those metrics as the noise floor.

Usage: oracle_tiers.py [--diff data/engine/oracle/diff] [--repeat data/gta/oracle_shots_repeat]
"""
import argparse
import json
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def tier1(r):
    s = [v for row in r["tiles"]["ssim"] for v in row]
    return r["grad_corr"] >= 0.60 and sum(v >= 0.4 for v in s) >= 0.8 * len(s)


def tier2(r):
    return abs(r["lum_bias"]) <= 0.03 and r["ssim"] >= 0.70 and r["psnr"] >= 22 and r["p95"] <= 0.25


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--diff", default=str(ROOT / "data/engine/oracle/diff"))
    ap.add_argument("--repeat", default="")
    a = ap.parse_args()
    rows = json.loads((Path(a.diff) / "summary.json").read_text())
    print(f"tier 1 {sum(map(tier1, rows))}/{len(rows)}, tier 2 {sum(map(tier2, rows))}/{len(rows)}")
    for key in ("camera", "time", "weather"):
        g = defaultdict(list)
        for r in rows:
            g[r[key]].append(r)
        print(f"by {key}: " + ", ".join(f"{k} {sum(map(tier1, v))}/{sum(map(tier2, v))}/{len(v)}" for k, v in g.items()))
    if a.repeat:
        rep = Path(a.repeat)
        main_shots = ROOT / "data/gta/oracle_shots"
        for p in sorted(rep.glob("*/*.png")):
            ref = main_shots / p.parent.name / p.name
            out = subprocess.run([sys.executable, str(ROOT / "engine/tools/render_diff.py"), "pair", str(ref), str(p),
                                  str(Path(a.diff).parent / "floor"), f"{p.parent.name}__{p.stem}"],
                                 check=True, capture_output=True, text=True).stdout
            print(f"floor {p.parent.name} {p.stem}: {out.strip()}")


if __name__ == "__main__":
    main()

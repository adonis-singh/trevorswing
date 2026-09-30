#!/usr/bin/env python3
"""In-game check of the web arm IK (docs/anim.md section 7.2): holds a swing clip, draws a line from the chest to a
target 25 m along the rise-phase rope direction and shoots front and side views with SET_IK_TARGET off and on.

Needs a running game with the trevorswing pack (swingvar) installed.
Usage: data/venv/bin/python anim/ingame_ik.py [dict clip phase]
Writes data/screenshots/anim/ik_<clip>_{off,on}_{front,side}.png and ik_<clip>.png.
"""
import math
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "gta" / "harness"))
import gtactl  # noqa: E402

OUT = ROOT / "data" / "screenshots" / "anim"
VIEWS = [("front", "0 4.5 0.6 50"), ("side", "4.5 0 0.6 50")]
CROP = "[960x900+480+40]"
RIGHT_ARM = 4
ROPE_LEN = 25.0
ROPE_FWD, ROPE_UP = 0.70, 0.57  # mean actor-frame rope direction in the rise phase (section 7.2)


def shot(path: Path) -> None:
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(path)], check=True, capture_output=True)


def field(state: str, key: str) -> list:
    return [float(x) for x in state.split(f"{key}=")[1].split()[0].split(",")]


def main() -> None:
    d, clip, phase = (sys.argv[1], sys.argv[2], float(sys.argv[3])) if len(sys.argv) > 3 else (
        "trevorswing@swingvar", "web_swing_rh_t50_l50", 0.48)
    st = gtactl.send("state")
    px, py, pz = field(st, "pos")
    h = math.radians(field(st, "heading")[0])
    fwd = (-math.sin(h), math.cos(h))
    k = ROPE_LEN / math.hypot(ROPE_FWD, ROPE_UP)
    target = (px + fwd[0] * ROPE_FWD * k, py + fwd[1] * ROPE_FWD * k, pz + ROPE_UP * k)
    print(gtactl.send(f"anim {d} {clip} 1", timeout=60), flush=True)
    gtactl.send(f"anim_hold {d} {clip} {phase:.3f}")
    tiles = []
    for mode in ("off", "on"):
        gtactl.send(f"ik {RIGHT_ARM} {target[0]:.3f} {target[1]:.3f} {target[2]:.3f}" if mode == "on" else "ik 0")
        for view, cam in VIEWS:
            gtactl.send("clear_lines")
            gtactl.send(f"ray {px:.3f} {py:.3f} {pz + 0.5:.3f} {target[0]:.3f} {target[1]:.3f} {target[2]:.3f}")
            gtactl.send(f"cam rel {cam}")
            time.sleep(1.0)
            p = OUT / f"ik_{clip}_{mode}_{view}.png"
            shot(p)
            print(mode, view, p, flush=True)
            tiles += ["-label", f"IK {mode} {view}", str(p) + CROP]
    gtactl.send("ik 0")
    gtactl.send("anim_hold off")
    gtactl.send("clear_lines")
    gtactl.send("cam off")
    subprocess.run(["magick", "montage", "-font", "DejaVu-Sans", "-pointsize", "20", *tiles, "-tile", "2x",
                    "-geometry", "480x450+4+4", "-title", f"{clip} phase {phase:.2f}: right arm IK to a 25 m target",
                    str(OUT / f"ik_{clip}.png")], check=True)
    print(OUT / f"ik_{clip}.png", "target", target, flush=True)


if __name__ == "__main__":
    main()

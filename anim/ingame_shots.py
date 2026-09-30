#!/usr/bin/env python3
"""In-game check of retargeted clips: plays each clip on Trevor, holds it at several phases (anim_hold) and takes a
front and a side screenshot through a script camera attached to the player.

Needs a running game with the trevorswing pack installed (anim/pack.py install data/anim/ycd/*.ycd; boot.py).
Usage: data/venv/bin/python anim/ingame_shots.py [phases per clip, default 3] [dict ...]
Writes data/screenshots/anim/<clip>_p<phase%>_{front,side}.png and one sheet per clip, <clip>_ingame.png.
"""
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "gta" / "harness"))
sys.path.insert(0, str(ROOT / "anim"))
import gtactl
from retarget import DICTS

OUT = ROOT / "data" / "screenshots" / "anim"
# camera offset in the player's frame (x right, y forward, z up), fov
VIEWS = [("front", "0 4.5 0.6 50"), ("side", "4.5 0 0.6 50")]
CROP = "[960x900+480+40]"


def shot(path: Path) -> None:
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(path)], check=True, capture_output=True)


def main() -> None:
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    only = sys.argv[2:]
    OUT.mkdir(parents=True, exist_ok=True)
    for d, clips in DICTS.items():
        if only and d not in only:
            continue
        for clip, _, _ in clips:
            print(gtactl.send(f"anim {d} {clip} 1", timeout=60), flush=True)
            tiles = []
            for k in range(n):
                # a looped clip wraps phase 1.0 to 0
                phase = 0.97 * k / (n - 1)
                gtactl.send(f"anim_hold {d} {clip} {phase:.3f}")
                for view, cam in VIEWS:
                    gtactl.send(f"cam rel {cam}")
                    time.sleep(0.8)
                    p = OUT / f"{clip}_p{round(phase * 100):03d}_{view}.png"
                    shot(p)
                    playing = gtactl.send(f"anim_playing {d} {clip}")
                    print(clip, f"{phase:.2f}", view, playing, flush=True)
                    tiles += ["-label", f"phase {phase:.2f} {view} ({playing})", str(p) + CROP]
            gtactl.send("anim_hold off")
            subprocess.run(["magick", "montage", "-font", "DejaVu-Sans", "-pointsize", "20", *tiles, "-tile", "2x",
                            "-geometry", "480x450+4+4", "-title", f"{d} {clip} on Trevor",
                            str(OUT / f"{clip}_ingame.png")], check=True)
            print(OUT / f"{clip}_ingame.png", flush=True)
    gtactl.send("cam off")


if __name__ == "__main__":
    main()

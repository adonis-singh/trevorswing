#!/usr/bin/env python3
"""The spider sense textures against the numbers measured in MSM2's footage (gta/plugin/tools/spidersense_fx.py, docs/log/
claude-spidersense.md "The look as MSM2's"): ring radii, the glow's alpha profile and colour, the drop's shape. Needs no game data."""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gta/plugin/tools"))
import spidersense_fx as fx  # noqa: E402

fails = []


def check(ok, what):
    if not ok:
        fails.append(what)
        print("FAIL", what)


# the halo: the ring at 0.70 and its rim at 0.46, the blade band 0.74 .. 0.98, the disc dark inside 0.40
h = fx.halo()
n = fx.HALO_SIZE
c = (n - 1) / 2


def at(rho, ang=0.0):
    r = rho / fx.HALO_EDGE * c
    return h[int(round(c + r * np.sin(ang))), int(round(c + r * np.cos(ang)))]


check(at(0.2)[3] > 0.2 and at(0.2)[:3].max() < 0.05, "halo disc is dark and translucent inside 0.4 ring radii")
check(at(0.2)[3] < 0.40, "halo disc alpha under 0.40")
check(at(0.58)[3] > 0.2 and at(0.58)[:3].max() < 0.05, "darker translucent backing between the rings")
check(at(0.70, 0)[3] > 0.6, "halo ring at 0.70 ring radii is bright")
check(at(1.10)[3] < 0.05, "halo is clear beyond 1.10 ring radii")
# blade band at 0.88 ring radii: bright white blades alternating with dark translucent gaps (64 blades)
px = np.array([at(0.88, a) for a in np.linspace(0, 2 * np.pi, 400)])
check((px[:, 3] > 0.55).any() and (px[:, 3] > 0.55).sum() < 360, "blade band has blades")
check(((px[:, 3] > 0.2) & (px[:, :3].max(axis=1) < 0.15)).any(), "and dark gaps between them")
# the glow: the measured alpha profile at its sample radii, the colour
g = fx.glow()
gn = fx.GLOW_SIZE
gc = (gn - 1) / 2
for rho, a in fx.GLOW_PROFILE[:-1]:
    px = g[int(round(gc)), int(round(gc + rho / fx.GLOW_EDGE * gc))]
    check(abs(px[3] - a) < 0.03, f"glow alpha at {rho} ring radii is {a} (got {px[3]:.3f})")
check(np.allclose(g[int(gc), int(gc)][:3] * 255, fx.GLOW_RGB, atol=1), "glow colour")
# the drop: a narrow tip, widest at the rim, a closed bottom, white clear / red filled
for red in (False, True):
    b = fx.bead(red)
    width = (b[..., 3] > 0.05).sum(axis=1)
    check(width[10] < width[int(0.8 * fx.BEAD_H)], f"drop widens from tip to rim (red={red})")
    check(b[int(0.99 * fx.BEAD_H), fx.BEAD_W // 2, 3] > 0.5, f"drop's rim band closes the base (red={red})")
b0, b1 = fx.bead(False), fx.bead(True)
mid = (int(0.5 * fx.BEAD_H), fx.BEAD_W // 2)
check(b0[mid][3] < 0.3 and b1[mid][3] > 0.5, "white drop is clear inside, red drop filled")
check(b1[mid][0] > 0.9 and b1[mid][1] < 0.4, "red drop body is red")
print("spidersense_fx_check:", "FAILED" if fails else "ok")
sys.exit(1 if fails else 0)

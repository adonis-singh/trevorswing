#!/usr/bin/env python3
"""Where a web shot starts (gta/plugin/src/msm2host/webshot.h kShooterInHand, docs/log/claude-weblines.md round thirteen) against MSM2's rig and the plugin's own tables.
MSM2's emitter igLoc_webShooter_R / _L is the joint RT_ / LF_webShooter on the wrist; the host places the shot at the GTA hand bone plus the offset of webStart through the
wrist's rest alignment (host.cpp kLocators), so the two joints must be within a few millimetres of each other in the rig, on each side, and the plugin's constants must be
the ones host.cpp reads. Also the texture builder's inputs: web_fx.py's source texture is the BC1 shape texture of the web shell's material. Needs data/msm2/skeleton only."""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
fails = []


def check(ok, what):
    if not ok:
        fails.append(what)
        print("FAIL", what)


rig = {j["name"]: j for j in json.loads((ROOT / "data/msm2/skeleton/peter_spiderman.json").read_text())["joints"]}
for side in ("RT", "LF"):
    shooter, start = rig[f"{side}_webShooter"], rig[f"{side}_webStart"]
    d = sum((a - b) ** 2 for a, b in zip(shooter["world_position"], start["world_position"])) ** 0.5
    check(d < 0.005, f"{side}_webShooter is within 5 mm of {side}_webStart in the rig ({d * 1000:.1f} mm)")
    check(shooter["parent"] == start["parent"] and rig[f"{side}_loarm_bind_5"]["index"] == shooter["parent"], f"{side}_webShooter and {side}_webStart hang on {side}_loarm_bind_5, the wrist")

header = (ROOT / "gta/plugin/src/msm2host/webshot.h").read_text()
host = (ROOT / "gta/plugin/src/msm2host/host.cpp").read_text()
m = re.search(r"kShooterInHand\[2\]\[3\] = \{\{([^}]*)\}, \{([^}]*)\}\}", header)
check(m is not None, "webshot.h has kShooterInHand")
if m:
    left, right = ([float(x.rstrip("f")) for x in g.split(",")] for g in m.groups())
    check(abs(left[2] + right[2]) < 1e-6 and left[0] == right[0] and left[1] == right[1], "the two hands are mirrors (z flips)")
    check(all(abs(v) < 0.05 for v in left + right), "the offsets are a few centimetres from the wrist")
check("kShooterInHand[0][0]" in host and "kShooterInHand[1][0]" in host, "host.cpp's webStart locators are kShooterInHand (one table)")
check(re.search(r"kHandBones\[2\] = \{18905, 57005\}", header) is not None, "the hand bones are SKEL_L_Hand 18905 and SKEL_R_Hand 57005")
fx = (ROOT / "gta/plugin/tools/web_fx.py").read_text()
check("webblanket_fullshape_02" in fx and "BC1 = 71" in fx, "web_fx.py reads the shell material's BC1 shape texture")
print("fails:", len(fails))
sys.exit(1 if fails else 0)

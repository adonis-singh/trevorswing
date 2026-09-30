#!/usr/bin/env python3
"""Pad scripts for the traversal abilities (port-abilities, docs/re/abilities/). Edit here, then run this file.

Uses the test set Pad helper (harness/pads/testset/make_pads.py; Xbox names). Ability inputs from the code:
swing corner = B (kRoll) with the stick sideways to the velocity while moving >= 12 m/s near a building;
slingshot = LT (kAimMode) + A (kJump) on the ground; dive = LS (kFallDive) while falling.
"""
import sys
from pathlib import Path

OUT = Path(__file__).resolve().parent
sys.path.insert(0, str(OUT.parent / "testset"))
import make_pads as tp  # noqa: E402

F = tp.F


class Pad(tp.Pad):
    def write(self, name):
        self.lines.append(f"# total {self.frames} frames (~{self.frames / 60:.0f} s at 60 fps)")
        (OUT / f"{name}.pad").write_text("\n".join(self.lines) + "\n")
        print(f"{name}: {self.frames} frames")

    def corner(self, side, n=70):  # let go of RT, hold B with the stick sideways
        return self.hold(4, lx=side, ly=F // 3).hold(n, "B", lx=side, ly=F // 3)


def explore():
    p = Pad("Miles (save midtown, rooftop at y=94 facing +x): charge jump attempts on the roof (hold A; hold RT\n"
            "then RT+A), a slingshot attempt (hold LT, LT+A, release A), then swings with corner attempts\n"
            "(release RT, hold B with the stick sideways) and LS dives while falling.")
    p.hold(30)
    p.hold(90, "A").hold(150)
    p.hold(40, rt=255).hold(90, "A", rt=255).hold(150)
    p.hold(30, lt=255).hold(90, "A", lt=255).hold(10, lt=255).hold(200)
    p.tap("A").air(30)
    for i in range(14):
        side = F if i % 2 == 0 else -F
        p.swing(80, lx=side // 4).corner(side).air(10)
        if i % 4 == 3:
            p.hold(8, "LS").air(60)
    p.hold(30)
    p.write("explore")


if __name__ == "__main__":
    explore()

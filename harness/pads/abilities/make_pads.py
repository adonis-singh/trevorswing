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


def dives():
    p = Pad("Miles (save midtown, rooftop): swings; after each release LS (kFallDive) while falling: tapped right\n"
            "away, held 45 frames, or tapped late in the fall.")
    p.hold(30).tap("A").air(30)
    for i in range(12):
        p.swing(90, lx=(F if i % 2 == 0 else -F) // 4).air(15)
        if i % 3 == 0:
            p.hold(8, "LS").air(80)
        elif i % 3 == 1:
            p.hold(45, "LS").air(50)
        else:
            p.air(40).hold(8, "LS").air(40)
    p.hold(30)
    p.write("dives")


def street(p):  # midtown save: down to the street at y~1 near x=205 (as in the test set's low_swings)
    p.hold(10).tap("A").air(200).hold(60)
    p.hold(180, lx=F).tap("A", lx=F, ly=0).hold(150, lx=F).hold(40)
    return p


def ground():
    p = street(Pad("Miles (save midtown): down to the street (as low_swings), then standing charge jumps (hold RT,\n"
                   "add A, release), slingshots (hold LT, add A, release A) with camera turns between them, then\n"
                   "street swings with corner attempts (B held with the stick sideways while swinging).", bias=0))
    for _ in range(3):
        p.hold(20, rt=255).hold(90, "A", rt=255).hold(4, rt=255).hold(260)
    for i in range(4):
        p.hold(30, lt=255).hold(90, "A", lt=255).hold(10, lt=255).hold(300)
        p.hold(72, rx=F if i % 2 == 0 else -F).hold(10)
    for i in range(10):
        side = F if i % 2 == 0 else -F
        p.tap("A", ly=0).air(10).swing(30)
        for _ in range(3):
            p.hold(30, "B", rt=255, lx=side, ly=F // 3).swing(10)
        p.air(40).hold(40).hold(72, rx=F if i % 2 == 0 else -F).hold(10)
    p.hold(30)
    p.write("ground")


def testset_ground():
    p = street(Pad("Test set session abilities_ground. Miles (save midtown): down to the street (as low_swings),\n"
                   "two standing charge jumps (hold RT, add A, release), three slingshots (hold LT, add A, release A)\n"
                   "with camera turns between them, then six street swing cycles with corner attempts (B held\n"
                   "with the stick sideways while swinging).", bias=0))
    for _ in range(2):
        p.hold(20, rt=255).hold(90, "A", rt=255).hold(4, rt=255).hold(260)
    for i in range(3):
        p.hold(30, lt=255).hold(90, "A", lt=255).hold(10, lt=255).hold(300)
        p.hold(72, rx=F if i % 2 == 0 else -F).hold(10)
    for i in range(6):
        side = F if i % 2 == 0 else -F
        p.tap("A", ly=0).air(10).swing(30)
        for _ in range(3):
            p.hold(30, "B", rt=255, lx=side, ly=F // 3).swing(10)
        p.air(40).hold(40).hold(72, rx=F if i % 2 == 0 else -F).hold(10)
    p.hold(30)
    p.write("abilities_ground")


def corners():
    p = Pad("Peter (save peter_tower): the test set's corners_turns route (hard left/right steering), with\n"
            "corner attempts (B held with the stick sideways, swing trigger still held) at the end of each\n"
            "hard turn instead of the swing jump.", bias=0)
    p.turn_around().tap("A").air(30)
    for i in range(16):
        side = F if i % 3 != 2 else -F
        p.swing(60).swing(60, lx=side, ly=F // 3, rx=side // 2)
        for _ in range(2):
            p.hold(30, "B", rt=255, lx=side, ly=F // 3).swing(8, lx=side)
        p.swing(80, lx=side // 3).swing_jump().air(18)
    p.hold(30)
    p.write("corners")


def stall():
    p = Pad("Peter (save peter_tower): web wings stalls (Wingsuit_Stall ef0d1a69: pitch back past vy 7, then\n"
            "down to vy 6). Each glide dives (stick forward) for a different time, then holds the stick fully back\n"
            "for 200 frames without steering, then LS out of the glide and swings back up; circling right.",
            bias=12000)
    p.turn_around().tap("A").air(30)
    for dive in (0, 30, 60, 90, 45, 20):
        p.swing(120).swing_jump().air(15)
        p.tap("Y").air(10, lx=0)
        if dive:
            p.air(dive, lx=0, ly=F)
        p.air(200, lx=0, ly=-F)
        p.hold(8, "LS").air(40)
        p.swing(120).swing_jump().air(25)
    p.hold(30)
    p.write("stall")


if __name__ == "__main__":
    explore()
    ground()
    testset_ground()
    corners()
    dives()
    stall()

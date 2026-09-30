#!/usr/bin/env python3
"""Generates the test set pad scripts (harness/pads/testset/*.pad). Edit here, then run this file.

Gamepad (Xbox names): A jump / web zip in the air / swing jump while swinging, RT swing (hold),
LT+RT together zip to point (then A at the point = point launch), Y in the air web wings, LS dive,
left stick move (ly + forward), right stick camera.
"""
from pathlib import Path

F = 32767  # full stick
OUT = Path(__file__).resolve().parent


class Pad:
    def __init__(self, doc):
        self.lines = [f"# {l}" for l in doc.strip().splitlines()]
        self.lines.append("# frames buttons lt rt lx ly rx ry")
        self.frames = 0

    def hold(self, n, btn="-", lt=0, rt=0, lx=0, ly=0, rx=0, ry=0):
        self.lines.append(f"{n} {btn} {lt} {rt} {lx} {ly} {rx} {ry}")
        self.frames += n
        return self

    def swing(self, n, lx=0, ly=F, rx=0):  # hold RT while steering
        return self.hold(n, rt=255, lx=lx, ly=ly, rx=rx)

    def swing_jump(self, lx=0, ly=F):  # A while still swinging, then let go
        return self.hold(8, "A", rt=255, lx=lx, ly=ly).hold(4, lx=lx, ly=ly)

    def air(self, n, lx=0, ly=F):
        return self.hold(n, lx=lx, ly=ly)

    def tap(self, btn, lx=0, ly=F, n=8):
        return self.hold(n, btn, lx=lx, ly=ly)

    def write(self, name):
        self.lines.append(f"# total {self.frames} frames (~{self.frames / 60:.0f} s at 60 fps)")
        (OUT / f"{name}.pad").write_text("\n".join(self.lines) + "\n")
        print(f"{name}: {self.frames} frames")


def high_swings():
    p = Pad("Peter from the tower wall (save peter_tower): drop off, long high swings between Midtown towers,\n"
            "keeping height with swing jumps at the end of each long swing.")
    p.hold(20).tap("A", ly=0).air(40, ly=0)
    for i in range(16):
        p.swing(170, lx=(6000 if i % 4 == 1 else -6000 if i % 4 == 3 else 0)).swing_jump().air(22)
    p.hold(30)
    p.write("high_swings")


def low_swings():
    p = Pad("Miles from a Midtown street (save miles_street): jump and swing low along the street without\n"
            "swing jumps: hold RT, let go and drop, reswing close to the ground.")
    p.hold(20).tap("A").air(20)
    for i in range(18):
        p.swing(110, lx=(4000 if i % 2 else -4000)).air(35)
    p.hold(30)
    p.write("low_swings")


def swing_jump_chain():
    p = Pad("Miles from the Midtown rooftop (save midtown): chains of short swings with release + swing jump\n"
            "+ reswing, with varying swing lengths.")
    p.hold(20).tap("A").air(30)
    lengths = [60, 75, 90, 55, 70, 100, 65, 80]
    for i in range(34):
        p.swing(lengths[i % len(lengths)]).swing_jump().air(12 + (i % 3) * 8)
    p.hold(30)
    p.write("swing_jump_chain")


def corners_turns():
    p = Pad("Peter from the tower wall (save peter_tower): swings with hard left/right steering, camera\n"
            "turns and diagonal stick, to get sharp turns and corner swings (HeroStateSwingCorner).")
    p.hold(20).tap("A", ly=0).air(40, ly=0)
    for i in range(16):
        side = F if i % 2 == 0 else -F
        p.swing(60).swing(90, lx=side, ly=F // 3, rx=side // 2).swing_jump(lx=side, ly=F // 2).air(15, lx=side)
        p.swing(80, lx=-side // 2).swing_jump().air(18)
    p.hold(30)
    p.write("corners_turns")


def web_zip():
    p = Pad("Miles from the Midtown rooftop (save midtown): jump off and web zip repeatedly in the air\n"
            "(A while airborne and not swinging), mixed with short swings to regain height.")
    p.hold(20).tap("A").air(30)
    for i in range(12):
        for _ in range(3):
            p.tap("A").air(32)
        p.swing(90).swing_jump().air(20)
    p.hold(30)
    p.write("web_zip")


def point_launch():
    p = Pad("Miles from the Midtown rooftop (save midtown): zip to point (LT+RT together) then A at the\n"
            "point (point launch), turning the camera between attempts, with swings in between.")
    for i in range(11):
        turn = F if i % 3 != 2 else -F
        p.hold(20 + (i % 3) * 10, rx=turn).hold(10)
        p.hold(20, lt=255, rt=255).hold(40).tap("A", ly=0).air(55)
        p.swing(90).swing_jump().air(40, ly=0)
    p.hold(30)
    p.write("point_launch")


def falls_landings():
    p = Pad("Miles from the Midtown rooftop (save midtown): jump and run off roof edges without swinging,\n"
            "fall onto lower roofs and the street, dive (LS) during falls, run and jump again.")
    p.hold(10).tap("A").air(200).hold(60)
    p.hold(180, lx=F).tap("A", lx=F, ly=0).hold(150, lx=F).hold(60)
    for i in range(6):
        d = [(0, F), (F, 0), (0, -F), (-F, 0)][i % 4]
        p.hold(90, lx=d[0], ly=d[1]).tap("A", lx=d[0], ly=d[1]).hold(20, lx=d[0], ly=d[1])
        p.hold(8, "LS", lx=d[0], ly=d[1]).hold(120, lx=d[0], ly=d[1]).hold(40)
        p.swing(120, lx=d[0], ly=d[1]).swing_jump(lx=d[0], ly=d[1]).air(40, lx=d[0], ly=d[1])
        p.hold(8, "LS").hold(150)
    p.hold(30)
    p.write("falls_landings")


def hitches():
    p = Pad("Miles from the Midtown rooftop (save midtown): swings, swing jumps and web zips while the\n"
            "harness injects frame hitches (session stall option), so the recorded dt varies widely.")
    p.hold(20).tap("A").air(30)
    for i in range(18):
        p.swing(100 + (i % 4) * 20, lx=(5000 if i % 2 else -5000)).swing_jump().air(15)
        if i % 3 == 2:
            p.tap("A").air(30)
    p.hold(30)
    p.write("hitches")


def peter_zip_wings():
    p = Pad("Peter from the tower wall (save peter_tower): swings and web zips, then web wings glides (Y in\n"
            "the air), a dive (LS) out of the glide, and reswings.")
    p.hold(20).tap("A", ly=0).air(40, ly=0)
    for i in range(7):
        p.swing(120).swing_jump().air(15).tap("A").air(30)
        p.tap("Y").air(150, lx=(8000 if i % 2 else -8000)).hold(8, "LS").air(40)
        p.swing(120).swing_jump().air(25)
    p.hold(30)
    p.write("peter_zip_wings")


if __name__ == "__main__":
    for f in (high_swings, low_swings, swing_jump_chain, corners_turns, web_zip, point_launch, falls_landings,
              hitches, peter_zip_wings):
        f()

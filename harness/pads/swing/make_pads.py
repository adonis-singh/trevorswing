#!/usr/bin/env python3
"""Pad scripts for swing branch coverage (harness/pads/swing/*.pad, sessions harness/testset/swing_*.json).

Gamepad (Xbox names, see harness/pads/testset/make_pads.py): A jump / swing jump, RT swing (hold), LS dive
(click, held while falling), left stick move, right stick camera. Both Midtown saves start on a roof at
y~94 facing +x.

Targets (driver fields of HeroStateSwingLocal, docs/re/swing-physics.md):
- swing_hang: hold RT with the stick released so the swing reverses at its apex (swing animation stages,
  facing mode 1 -> 0, swing mode 3; facing mode 2 needs a pendulum at rest, covered by swing_motion_variants).
- swing_dive: dives from height into a held swing (loop-de-loop +0x674 needs vy < -40 and SwingLoopPerk;
  swing mode 2 over the top), swing jumps back up between dives.
- swing_walls: street-level swings with the stick hard sideways into the buildings along the street
  (mover contact, ContactDamp impact message), flicks left/right, full pull-backs, camera spins.
"""
from pathlib import Path

F = 32767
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

    def off_roof(self):  # jump forward off the starting roof; the next input must keep moving forward
        return self.hold(20).hold(8, "A", ly=F).hold(40, ly=F)

    def swing(self, n, lx=0, ly=F, rx=0):
        return self.hold(n, rt=255, lx=lx, ly=ly, rx=rx)

    def swing_jump(self, lx=0, ly=F):
        return self.hold(8, "A", rt=255, lx=lx, ly=ly).hold(4, lx=lx, ly=ly)

    def dive(self, n, ly=F):  # LS held while falling
        return self.hold(n, "LS", ly=ly)

    def write(self, name):
        self.lines.append(f"# total {self.frames} frames (~{self.frames / 60:.0f} s at 60 fps)")
        (OUT / f"{name}.pad").write_text("\n".join(self.lines) + "\n")
        print(f"{name}: {self.frames} frames")


def swing_hang():
    p = Pad("The swing_dive route, but the second swing of each cycle (after a swing jump, so no loop-de-loop and\n"
            "facing mode 0) is held 7 s with the stick released (the swing reverses at its apex: animation stage 1,\n"
            "facing mode 1, swing mode 3).")
    p.off_roof()
    for _ in range(6):
        p.dive(150).hold(4, "LS", rt=255, ly=F).swing(300)
        p.swing(90).swing_jump().hold(30, ly=F)
        p.swing(30).swing(420, ly=0).swing_jump().hold(30, ly=F)
        p.swing(90).swing_jump().hold(36, ly=F, rx=F)
    p.write("swing_hang")


def swing_dive():
    p = Pad("Dives from height into a held swing (loop-de-loop), swing jumps back up between dives. The camera\n"
            "turns ~90 degrees after each cycle so the route circles the start instead of reaching the river.")
    p.off_roof()
    for _ in range(6):
        p.dive(150).hold(4, "LS", rt=255, ly=F).swing(300)
        for _ in range(2):
            p.swing(90).swing_jump().hold(30, ly=F)
        p.swing(90).swing_jump().hold(36, ly=F, rx=F)
    p.write("swing_dive")


def swing_walls():
    p = Pad("Street-level swings steered hard into the buildings, stick flicks, pull-backs, camera spins.")
    p.off_roof().hold(200, ly=F)  # fall to the street
    for side in (F, -F, F, -F):
        p.hold(8, "A", ly=F).hold(10, ly=F).swing(120, lx=side, ly=F // 2).swing(60, lx=side, ly=0)
        for _ in range(4):
            p.swing(12, lx=F).swing(12, lx=-F)
        p.swing(60, ly=-F).swing(40, rx=F).swing_jump().hold(40, ly=F)
    p.write("swing_walls")


if __name__ == "__main__":
    swing_hang()
    swing_dive()
    swing_walls()

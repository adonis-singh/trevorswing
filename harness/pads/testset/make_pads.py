#!/usr/bin/env python3
"""Generates the test set pad scripts (harness/pads/testset/*.pad). Edit here, then run this file.

Gamepad (Xbox names): A jump / web zip in the air / swing jump while swinging, RT swing (hold),
LT+RT together zip to point (then A at the point = point launch), Y in the air web wings, LS dive,
left stick move (ly + forward), right stick camera.

Steering (measured in data/recordings/dev/cal): both Midtown saves start at (182.0, 93.7, -26.1) facing
+x, towards the East River ~800 m away, which straight-ahead sessions reach in ~20 s. 60 frames of full
right stick while standing turn the heading by ~150 degrees (to face west). While swinging, the camera
follows the hero, so a constant sideways stick bias makes him circle: lx=16000 with ly=full turns ~15
degrees/s (radius ~115 m at 30 m/s). Sessions start with the turn and circle with a bias.
"""
from pathlib import Path

F = 32767  # full stick
OUT = Path(__file__).resolve().parent


class Pad:
    def __init__(self, doc, bias=0):
        self.lines = [f"# {l}" for l in doc.strip().splitlines()]
        self.lines.append("# frames buttons lt rt lx ly rx ry")
        self.frames = 0
        self.bias = bias  # default lx while moving

    def hold(self, n, btn="-", lt=0, rt=0, lx=0, ly=0, rx=0, ry=0):
        self.lines.append(f"{n} {btn} {lt} {rt} {lx} {ly} {rx} {ry}")
        self.frames += n
        return self

    def _lx(self, lx):
        return self.bias if lx is None else lx

    def turn_around(self):  # standing: rotate the camera ~150 degrees
        return self.hold(20).hold(60, rx=F).hold(10)

    def swing(self, n, lx=None, ly=F, rx=0):  # hold RT while steering
        return self.hold(n, rt=255, lx=self._lx(lx), ly=ly, rx=rx)

    def swing_jump(self, lx=None, ly=F):  # A while still swinging, then let go
        lx = self._lx(lx)
        return self.hold(8, "A", rt=255, lx=lx, ly=ly).hold(4, lx=lx, ly=ly)

    def air(self, n, lx=None, ly=F):
        return self.hold(n, lx=self._lx(lx), ly=ly)

    def tap(self, btn, lx=None, ly=F, n=8):
        return self.hold(n, btn, lx=self._lx(lx), ly=ly)

    def write(self, name):
        self.lines.append(f"# total {self.frames} frames (~{self.frames / 60:.0f} s at 60 fps)")
        (OUT / f"{name}.pad").write_text("\n".join(self.lines) + "\n")
        print(f"{name}: {self.frames} frames")


def high_swings():
    p = Pad("Peter (save peter_tower, Midtown rooftop at y=94): long high swings between Midtown towers,\n"
            "keeping height with swing jumps at the end of each long swing, circling right.", bias=14000)
    p.turn_around().tap("A").air(30)
    for i in range(16):
        p.swing(170).swing_jump().air(22)
    p.hold(30)
    p.write("high_swings")


def low_swings():
    p = Pad("Miles (save midtown): get down to the street the way falls_landings does (off the roof to the east,\n"
            "then run right off the lower roof, street at y~1 near x=205; the street runs along x from ~151 to a\n"
            "T junction at ~268), then jump + short swing + release cycles from street level, shuttling: two\n"
            "cycles, stop, turn the camera 180 degrees (alternating right/left so turn errors cancel), repeat.")
    p.hold(10).tap("A").air(200).hold(60)
    p.hold(180, lx=F).tap("A", lx=F, ly=0).hold(150, lx=F).hold(40)
    for i in range(12):
        for _ in range(2):
            p.tap("A").air(10).swing(55).air(35)
        p.hold(40).hold(72, rx=F if i % 2 == 0 else -F).hold(10)
    p.hold(30)
    p.write("low_swings")


def swing_jump_chain():
    p = Pad("Miles (save midtown, rooftop at y=94): chains of short swings with release + swing jump\n"
            "+ reswing, with varying swing lengths, circling left.", bias=-14000)
    p.turn_around().tap("A").air(30)
    lengths = [60, 75, 90, 55, 70, 100, 65, 80]
    for i in range(34):
        p.swing(lengths[i % len(lengths)]).swing_jump().air(12 + (i % 3) * 8)
    p.hold(30)
    p.write("swing_jump_chain")


def corners_turns():
    p = Pad("Peter (save peter_tower): swings with hard left/right steering and camera turns, more to the\n"
            "right than the left so the path stays local (sharp turns, corner swings).", bias=0)
    p.turn_around().tap("A").air(30)
    for i in range(16):
        side = F if i % 3 != 2 else -F
        p.swing(60).swing(90, lx=side, ly=F // 3, rx=side // 2).swing_jump(lx=side, ly=F // 2).air(15, lx=side)
        p.swing(80, lx=side // 3).swing_jump().air(18)
    p.hold(30)
    p.write("corners_turns")


def web_zip():
    p = Pad("Miles (save midtown): jump off and web zip repeatedly in the air (A while airborne and not\n"
            "swinging), mixed with short swings to regain height, circling right.", bias=12000)
    p.turn_around().tap("A").air(30)
    for i in range(12):
        for _ in range(3):
            p.tap("A").air(32)
        p.swing(90).swing_jump().air(20)
    p.hold(30)
    p.write("web_zip")


def point_launch():
    p = Pad("Miles (save midtown): zip to point (LT+RT together) then A at the point (point launch),\n"
            "turning the camera between attempts, with swings in between.", bias=8000)
    for i in range(11):
        turn = F if i % 3 != 2 else -F
        p.hold(20 + (i % 3) * 10, rx=turn).hold(10)
        p.hold(20, lt=255, rt=255).hold(40).tap("A", ly=0).air(55)
        p.swing(90).swing_jump().air(40, ly=0)
    p.hold(30)
    p.write("point_launch")


def falls_landings():
    p = Pad("Miles (save midtown): jump and run off roof edges without swinging, fall onto lower roofs and\n"
            "the street, dive (LS) during falls, short swings to get height back, run and jump again.")
    p.hold(10).tap("A").air(200).hold(60)
    p.hold(180, lx=F).tap("A", lx=F, ly=0).hold(150, lx=F).hold(60)
    for i in range(6):
        d = [(0, F), (F, 0), (0, -F), (-F, 0)][i % 4]
        p.hold(90, lx=d[0], ly=d[1]).tap("A", lx=d[0], ly=d[1]).hold(20, lx=d[0], ly=d[1])
        p.hold(8, "LS", lx=d[0], ly=d[1]).hold(120, lx=d[0], ly=d[1]).hold(40)
        p.tap("A", lx=d[0], ly=d[1]).air(10, lx=d[0], ly=d[1])
        p.swing(120, lx=d[0], ly=d[1]).swing_jump(lx=d[0], ly=d[1]).air(40, lx=d[0], ly=d[1])
        p.hold(8, "LS").hold(150)
    p.hold(30)
    p.write("falls_landings")


def hitches():
    p = Pad("Miles (save midtown): swings, swing jumps and web zips while the harness injects frame hitches\n"
            "(session stall option), so the recorded dt varies widely; circling left.", bias=-12000)
    p.turn_around().tap("A").air(30)
    for i in range(18):
        p.swing(100 + (i % 4) * 20).swing_jump().air(15)
        if i % 3 == 2:
            p.tap("A").air(30)
    p.hold(30)
    p.write("hitches")


def peter_zip_wings():
    p = Pad("Peter (save peter_tower): swings and web zips, then web wings glides (Y in the air), a dive\n"
            "(LS) out of the glide, and reswings; circling right.", bias=12000)
    p.turn_around().tap("A").air(30)
    for i in range(7):
        p.swing(120).swing_jump().air(15).tap("A").air(30)
        p.tap("Y").air(150).hold(8, "LS").air(40)
        p.swing(120).swing_jump().air(25)
    p.hold(30)
    p.write("peter_zip_wings")


if __name__ == "__main__":
    for f in (high_swings, low_swings, swing_jump_chain, corners_turns, web_zip, point_launch, falls_landings,
              hitches, peter_zip_wings):
        f()

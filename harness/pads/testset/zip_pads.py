#!/usr/bin/env python3
"""Web-zip coverage pads (harness/pads/testset/zip_*.pad, test set entries harness/testset/zip_*.json).
Uses the Pad helper of make_pads.py. Run this file to regenerate.

zip_wall: the low_swings prefix (identical inputs up to frame 1332), then its two jump + swing cycles, each followed
by a wait and aim (LT held) + A: Miles reaches a wall crawl in the first or the second cycle (frames 1350 or 1463
in two runs), and LT + A on the wall is the web zip with targeting +0x246 (kAimMode held while perched / on a
wall). Then three slingshots from
the street (the launch solver 0x1396590 shared with the web zip), and four jumps from the street with a web zip
12 frames later (slow zip: td bit 23, ground config).

zip_fan: web_zip's air zips with the left stick fully sideways (zip direction ~90 degrees from the camera) and,
in every second cycle, the right stick turning the camera during the zip: camera XZ . zip direction < 0.5 turns
on the driver's fan probes 0x1396d00 (+0x289).
"""
from make_pads import F, Pad


def low_swings_cycles(p, n):
    for i in range(n):
        for _ in range(2):
            p.tap("A").air(10).swing(55).air(35)
        p.hold(40).hold(72, rx=F if i % 2 == 0 else -F).hold(10)


def zip_wall():
    p = Pad("Miles (save midtown): low_swings up to its wall crawl (frame ~1350..1550), with LT (aim) held + A\n"
            "after each of the two swing cycles: web zip from the wall (targeting +0x246). Then slingshots and\n"
            "jump + zip on the street.")
    p.hold(10).tap("A").air(200).hold(60)
    p.hold(180, lx=F).tap("A", lx=F, ly=0).hold(150, lx=F).hold(40)
    low_swings_cycles(p, 2)
    for _ in range(2):  # low_swings reaches the wall in the first or the second of these cycles
        p.tap("A").air(10).swing(55).air(35)
        p.hold(60).hold(20, lt=255).hold(8, "A", lt=255).hold(40, lt=255).hold(20)
    p.hold(240)
    for _ in range(3):  # slingshot on the ground (LT + A held, release): the launch solver 0x1396590
        p.hold(90, "A", lt=255).hold(150)
    for _ in range(4):  # slow zips just after a jump from the street: td bit 23 (ground WebZipSetupConfig 0x107d390)
        p.tap("A").hold(12).tap("A").hold(150)
    p.write("zip_wall")


def zip_fan():
    p = Pad("Miles (save midtown): air web zips with the left stick sideways (alternating right/left), every\n"
            "second cycle with the camera turning during the zip, then a short swing to regain height: the\n"
            "zip direction is far from the camera forward, which turns on the fan probes 0x1396d00.")
    p.turn_around().tap("A").air(30)
    for i in range(12):
        side = F if i % 2 == 0 else -F
        rx = side if i % 4 >= 2 else 0
        for _ in range(3):
            p.tap("A", lx=side, ly=0).hold(32, lx=side, rx=rx)
        p.swing(90).swing_jump().air(20)
    p.hold(30)
    p.write("zip_fan")


def zip_back():
    p = Pad("Miles (save midtown): air web zips with the left stick held back (zip direction more than 135 degrees\n"
            "from the camera: +0x310, and the stick lock 0x145f1f0 at the zip's exit), then while the lock lasts\n"
            "(weight 1, about 1 s): the stick kept back, a swing (its re-lock with weight 500 and scheduled removal)\n"
            "let go or jumped out of with the stick still back, the stick turned 90 degrees, or let go. A forward\n"
            "swing regains height after each.")
    p.turn_around().tap("A").air(30)
    for i in range(10):
        p.tap("A", lx=0, ly=-F).hold(40, ly=-F)
        after = i % 5
        if after == 0:
            p.hold(70, ly=-F)
        elif after == 1:
            p.swing(60, lx=0, ly=-F).hold(60, ly=-F)
        elif after == 2:
            p.swing(40, lx=0, ly=-F).swing_jump(lx=0, ly=-F).hold(60, ly=-F)
        elif after == 3:
            p.hold(30, lx=F)
        else:
            p.hold(30)
        p.swing(90).swing_jump().air(20)
    p.hold(30)
    p.write("zip_back")


if __name__ == "__main__":
    zip_wall()
    zip_fan()
    zip_back()

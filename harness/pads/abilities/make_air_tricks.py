#!/usr/bin/env python3
"""Air tricks pad (docs/re/abilities/air-tricks.md). Trick mode is X (kTrickMode, shared with melee): held in the
air for more than 0.07 s it requests HeroStateAirTrick2; the stick picks the trick chain."""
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


C, R, L, FW, BK = (0, 0), (F, 0), (-F, 0), (0, F), (0, -F)
SEQS = [  # stick while X is held, 25-30 frames each: the first picks the chain, the others chain tricks
    [C, R, L],
    [BK, FW, R],
    [R, L, BK],
    [L, FW, BK],
]


def air_tricks():
    p = Pad("Miles (save midtown, rooftop): swing jumps for height (the trick needs >= 4 m above ground); X (trick\n"
            "mode) held 80 frames while the stick moves through three directions (chain, then chain tricks), after\n"
            "a dive (LS), as a 3-frame tap (below the 0.07 s hold), with the stick centred, or with one chain\n"
            "trick held 70 frames. Last, four dives\n"
            "with X held 120 frames from 30..90 frames into the dive, so the trick is still on at the landing.")
    p.hold(30).tap("A").air(30)
    for i in range(16):
        p.swing(100, lx=(F if i % 2 == 0 else -F) // 4).swing_jump().air(8)
        k = i % 8
        if k == 7:  # one chain trick held past its clip: the loop phase
            p.hold(25, "X", lx=0, ly=-F).hold(70, "X", lx=-F, ly=0)
        elif k < 4:
            for j, (lx, ly) in enumerate(SEQS[k]):
                p.hold(30 if j == 2 else 25, "X", lx=lx, ly=ly)
        elif k == 4:
            p.hold(8, "LS", lx=0, ly=0).air(20).hold(25, "X", lx=F, ly=0).hold(30, "X", lx=-F, ly=0)
        elif k == 5:
            p.hold(3, "X", lx=0, ly=0).air(30)
        else:
            p.hold(80, "X", lx=0, ly=0)
        p.air(20)
    for wait in (30, 50, 70, 90):
        p.tap("A").air(10).swing(100).swing_jump().air(8)
        p.hold(8, "LS", lx=0, ly=0).air(wait).hold(120, "X", lx=0, ly=0).air(60)
    p.hold(30)
    p.write("air_tricks")


if __name__ == "__main__":
    air_tricks()

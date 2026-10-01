"""Bake the driver classes the swing processor requests into GTA clips, one clip per class, for the plugin's graph
playback (gta/plugin/src/msm2host/anim.cpp).

Usage: data/venv/bin/python anim/bake_classes.py

Each class is evaluated from its root node with anim/bake_swing.py's evaluator over the frames of its duration
clip, on a grid over Lean (every class) and the class's other blend variable X (Twist, Swing_Angle or Flop, when
it has one): one clip per grid point. Swing_Time and Swing_Angle2 follow the frame (as in trevorswing@swingvar);
every other variable is 0.5. The plugin blends the three clips of the grid triangle holding the graph's (X, Lean)
with barycentric weights; for classes whose clips follow Swing_Time it plays them at that graph variable, for the
others at the layer phase. Clip groups pick the entry whose tags all match kFallMode=kFallModeAirPose,
kIndex=kIndexOne (kAny matches anything), the most specific one first, else the group's first entry; variant 0.

Writes data/anim/ycd/trevorswing@class.ycd (clips <lower-case class>[_x<X%>]_l<Lean%>) and
data/anim/graph/peter_clips.tsv: class hash, clip prefix, phase variable hash (0 = layer time), frames, X variable
hash (0 = none), X grid values, Lean variable hash, Lean grid values (comma-separated).
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(__file__))
import retarget  # noqa: E402
from animset_nodes import HEROES, Blobs  # noqa: E402
from bake_swing import Graph, bake  # noqa: E402

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DICT = "trevorswing@class"
ACTOR_TAGS = {"kFallMode": "kFallModeAirPose", "kIndex": "kIndexOne"}

# Layer-0 classes requested by the swing processor (0x1329f00..0x132f400) in the test set and dev anim sessions.
CLASSES = """Web_Swing_Intro_2RH Web_Swing_Intro_2LH Web_Swing_Intro_LH Web_Swing_Intro_RH Web_Swing_Kick_2RH_A
Web_Swing_Intro_Flop_2RH Web_Swing_2RH_A Web_Swing_Kick_2RH_B Web_Swing_Intro_Flop_LH Web_Swing_Kick_LH_A
Web_Swing_Intro_Flop_2LH Web_Swing_Intro_Flop_RH Web_Swing_Kick_LH_B Web_Swing_Intro_From_FastFall_RH_A
Web_Swing_RH_A Web_Swing_Kick_RH_B Web_Swing_LH_A Web_Swing_RH_Side_Intro Web_Swing_LH_Side_Intro
Web_Swing_Kick_RH_Side Web_Swing_Kick_RH_A Web_Swing_Intro_From_FastFall_2RH_A Web_Swing_FastFall_Kick_RH
Web_Swing_Intro_From_FastFall_LH_A Web_Swing_Kick_LH_Side Wall_Run_Jump_Spin_Lf_ToSwing_LH
Web_Swing_FastFall_Kick_2RH Wall_Run_Jump_Spin_Rt_ToSwing_RH Web_Swing_Kick_RH_Spin Web_Swing_Kick_LH_Spin
Trick_Back_To_Back_ReSwing_Intro Trick_Back_To_Back_ReSwing_Kick Web_Swing_FastFall_Loop_1RH
Web_Swing_FastFall_Kick_LH Web_Swing_Intro_From_FastFall_2LH_A Web_Swing_Kick_RH_Splits Web_Swing_FastFall_Loop_1LH
Web_Swing_Kick_LH_Splits Web_Swing_Kick_2RH_Cross Web_Swing_Kick_LH_Inverted_B Web_Swing_Kick_LH_Spin_B
Web_Swing_Kick_2RH_Pull Web_Swing_Kick_RH_Spin_B""".split()


class ClassGraph(Graph):
    def members(self, group):
        entries = self.bl.group(group)
        fit = [(sum(v != "kAny" for _, v in tags), i) for i, (tags, _) in enumerate(entries)
               if all(v == "kAny" or ACTOR_TAGS.get(k) == v for k, v in tags)]
        return [entries[max(fit)[1] if fit else 0][1]]


FRAME_VARS = ("Swing_Time", "Swing_Angle2")  # equal to the swing's phase (docs/anim.md section 5)


# Grid values. Flop steps at 0.5 (the flop groups switch clips there), so both sides are baked.
LEANS = (0.0, 0.25, 0.5, 0.75, 1.0)
X_GRID = {"Twist": (0.0, 0.5, 1.0), "Swing_Angle": (0.0, 0.5, 1.0), "Flop": (0.0, 0.49, 0.5, 1.0)}


def variables(g, grid):
    """Binding name -> value: FRAME_VARS follow the frame, the grid variables take the grid point, every other
    variable sits at 0.5 (Twist, Lean, Bend, Pitch_Offset 0.5 are the neutral pose; the class blobs store 0)."""
    return {name: "phase" if name in FRAME_VARS else grid.get(name, 0.5) for name in g.binding.values()}


def x_var(g):
    """The class's blend variable besides Lean: the first of X_GRID bound to a 1-D blend input, else None."""
    blend = {name for (k, off), name in g.binding.items() if g.nodes[k]["type"] == 5 and off == 0x30}
    return next((v for v in X_GRID if v in blend), None)


def pct(v):
    return f"{round(v * 100):d}"


def phase_var(g):
    """Swing_Time if a clip phase is bound to it (the plugin then plays the clip at Swing_Time), else None."""
    bound = {name for (k, off), name in g.binding.items() if g.nodes[k]["type"] == 1 and off == 8}
    return "Swing_Time" if "Swing_Time" in bound else None


def main():
    rt = retarget.Retargeter()
    bl = Blobs(HEROES["peter"][0])
    tags = {f"{k}={v}" for k, v in ACTOR_TAGS.items()}
    inv = {v: k for k, v in bl.set.names.items()}
    sources, rows = [], []
    for name in CLASSES:
        b, _ = bl.blob(name)
        assert b[12] == 0, f"{name}: layer {b[12]}"
        g = ClassGraph(bl, name, rt.src, tags)
        assert "Lean" in g.binding.values(), name
        clip = name.lower()
        xv = x_var(g)
        xs = X_GRID[xv] if xv else (None,)
        for x in xs:
            for lean in LEANS:
                grid = {"Lean": lean} | ({xv: x} if xv else {})
                cname = clip + (f"_x{pct(x)}" if xv else "") + f"_l{pct(lean)}"
                baked = bake(g, g.root, variables(g, grid))
                sources.append((cname, baked, f"class {name} {grid}", False))
        pv = phase_var(g)
        rows.append((b[0], clip, inv[pv] if pv else 0, len(baked["rot"]), inv[xv] if xv else 0,
                     xs if xv else (), inv["Lean"]))
    retarget.build(rt, DICT, sources)
    out = os.path.join(REPO, "data/anim/graph/peter_clips.tsv")
    with open(out, "w") as f:
        for h, clip, pv, frames, xh, xs, lh in rows:
            xl = ",".join(f"{x:g}" for x in xs) or "-"
            f.write(f"{h:08x}\t{clip}\t{pv:08x}\t{frames}\t{xh:08x}\t{xl}\t{lh:08x}\t"
                    f"{','.join(f'{v:g}' for v in LEANS)}\n")
    print(f"{out}: {len(rows)} classes, {len(sources)} clips")


if __name__ == "__main__":
    main()

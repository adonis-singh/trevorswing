"""Bake the hero graph's layer-0 classes the host can play into GTA clips, one clip per class and grid point, for the
plugin's graph playback (gta/plugin/src/msm2host/anim.cpp).

Usage: data/venv/bin/python anim/bake_classes.py

Each class is evaluated from its root node with anim/bake_swing.py's evaluator over the frames of its duration
clip, on a grid over Lean (when the class binds it) and the class's other variable X (Twist, Swing_Angle, Flop or
WallRun_Angle blending, or the SwingRelease_Mirror / AirPose_Mirror select index, when it has one): one clip per grid point.
Swing_Time and Swing_Angle2 follow the frame (as in trevorswing@swingvar); every other variable is 0.5. The plugin blends the three clips of the grid triangle holding the graph's (X, Lean)
with barycentric weights; for classes whose clips follow Swing_Time it plays them at that graph variable, for the
others at the layer phase. Clip groups pick the entry whose tags all match the actor tags (kAny matches
anything), the most specific one first, else the group's first entry; variant 0. The actor tags are
kIndex=kIndexOne and the fall mode: classes with clip groups keyed by kFallMode are baked once per fall mode (the
game re-resolves the groups when the actor's fall mode changes), the others with kFallModeAirPose.

Writes data/anim/ycd/trevorswing@class.ycd (clips <lower-case class>[_f<fall mode hash>][_x<X%>][_l<Lean%>]) and
data/anim/graph/peter_clips.tsv: class hash, clip prefix, phase variable hash (0 = layer time), frames, X variable
hash (0 = none), X grid values, Lean variable hash (0 = none), Lean grid values, fall mode hashes ("-" = baked
with AirPose only), 1 if X is an int variable ("-" = empty list; values comma-separated, hashes hex). Then
re-imports data/engine/cache/clips.tsc (tse_game's clips) with the importer engine/importer/build.sh builds.
"""
import glob
import os
import re
import shutil
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(__file__))
import retarget  # noqa: E402
from animset_nodes import Blobs  # noqa: E402
from msm2lib.core import crc32_name  # noqa: E402
from bake_swing import Graph, bake  # noqa: E402
from graph_data import animsets  # noqa: E402

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DICT = "trevorswing@class"
ACTOR_TAGS = {"kFallMode": "kFallModeAirPose", "kIndex": "kIndexOne"}
FALL_MODES = {"kFallModeAirPose": 0xc2b934e1, "kFallModeAirPoseAggro": 0x1740f591, "kFallModeFall": 0x2236b6d6,
              "kFallModeFastFall": 0x46a67755, "kFallModeReverseFall": 0xcc0ac10d,
              "kFallModeReverseSkydive": 0xc09e8794, "kFallModeSkydive": 0x0e53ce1d}
# GTA clip sets in tse_game's clips.tsc besides the trevorswing@ dictionaries.
GTA_CLIP_SETS = ("move_m@generic", "move_p_m_two", "move_p_m_two_idles@generic")

# Layer-0 classes the swing processor (0x1329f00..0x132f400) requests: those in the test set and dev anim sessions
# (anim/graph_trace.py), the full class names of hero_swinganimconfig's SwingAnimList, and InitAnim's constants
# (port/anim/swing_initanim.cpp: the jerk-fall swings Web_Swing_FastFall_*). Then the release classes
# SwingChooseReleaseAnim 0x1338120 returns (port/state/swing_release_anim.cpp, and swing_exit.cpp's straight-down
# Web_Swing_Hang_ToFall), which the jump state's OnEnter requests after a release. Then the classes the other hosted
# Jump / Fall entries request (SwingAnim::airEnter: the air tuning's jump data, FallVf40's Fall_Cycle / Dive).
CLASSES = """Fall_Cycle Dive Air_ToDive Stand_Jump Handspring WebZip_Jump_AirPose WebZip_Jump_AirPose_LH
WebZip_Jump_Skydive Web_Swing_Release Web_Swing_Release_Low Web_Swing_Release_High Web_Swing_Release_Mid_Long
Web_Swing_Release_ToGround Web_Swing_Jump Web_Swing_Jump_Low Web_Swing_Jump_High Web_Swing_Jump_Mid_Long
Web_Swing_Fastfall_Loop_LH_Release_Back Web_Swing_Fastfall_Loop_RH_Release_Back Web_Swing_Hang_ToFall
Web_Swing_FastFall_RH Web_Swing_FastFall_LH Web_Swing_FastFall_2RH Web_Swing_Kick_2LH_Cross
Web_Swing_Kick_2LH_Pull Web_Swing_Kick_LH_Inverted_A Web_Swing_Kick_LH_Spin_C Web_Swing_Kick_RH_Inverted_A
Web_Swing_Kick_RH_Inverted_B Web_Swing_Kick_RH_Spin_C Web_Swing_Jump_Mid_8_ReSwing_Intro
Web_Swing_Jump_Mid_8_ReSwing_Kick Web_Swing_Jump_Mid_7_ReSwing_Intro Web_Swing_Jump_Mid_7_ReSwing_Kick
Web_Swing_Intro_2RH Web_Swing_Intro_2LH Web_Swing_Intro_LH Web_Swing_Intro_RH Web_Swing_Kick_2RH_A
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
# Then the other playable layer-0 classes testset.1001-1957 requests on the hero graph (anim_request 0x28c7080):
# hashes the states take from the animset and config data rather than from constants (wall-run leaps, corners and
# outros, wall-grasp entries, JumpOnEnter entry classes, ground and perch states).
REQUESTED = """AggroStand_To_Stand Air_Sling_2H Air_Sling_LH Beam_Idle Beam_Land Beam_Move Beam_Move_Intro
Beam_Move_Intro_FromPerch Beam_Move_Outro Corner_Swing_Intro Corner_Swing_Outro Crawl_ToLedgePerch_090 Dismount_Land
Fall_Land_Roll_ToHandspring Fastfall_Land_Roll Fastfall_Land_ToGroundPound Idle Idle_Fidget JumpReleaseHigh_Sling_RH
Jump_ToCeilingCrawl Jump_ToCeilingCrawl_Land Land Land_Roll_ToAggroCrouch LedgePerch_Idle
Ledge_Overhang_ToWallRunUp_Back1m_Up3m_Sling Ledge_Overhang_ToWallRunUp_Back1m_Up3m_Zip
Ledge_Overhang_ToWallRunUp_Back1m_Up6m_Sling Ledge_Overhang_ToWallRunUp_Back1m_Up6m_Zip Ledge_Perch_Idle_Fidget
Move_Outro Perch_ChargeJump_Intro Perch_Enter_AirPose_Over_Short Slingshot_Charge_Ground Slingshot_Charge_Idle_Ground
Sprint_VaultOver_Land Sprint_Vault_ToWallRun_Up_L Sprint_Vault_ToWallRun_Up_R Stand_ChargeJump_Intro
Stand_Pivot_ToSling_2H Stand_ToPerch WallCrawl_Enter_WallGrasp WallGrasp_Enter_AirPose WallGrasp_JumpUp
WallGrasp_ToFall WallRun_Corner_Glance WallRun_Corner_Glance_Release WallRun_Corner_Release WallRun_JumpOff_Corner
WallRun_Leap_Fly WallRun_Leap_Sling WallRun_Leap_ToRun WallRun_Leap_Yank WallRun_Up_Mount_R
Wall_Run_Corner_Int_ToHoriz Wall_Run_Corner_Int_ToUp Wall_Run_Corner_ToWallRun_4m Wall_Run_Out_2m Water_Slide
Web_Reswing_FromHighJump_RH Web_Swing_Jump_Mid_Long_8_ReSwing_Intro_Mirror
Web_Swing_Jump_Mid_Long_8_ReSwing_Kick_Mirror Web_Swing_Spin_Jump_Mid_Long_LH Web_Swing_Spin_Jump_Mid_Long_RH""".split()
# Then every layer-0 class of the stack in the trick and swing families that has nodes and no clip node with a key missing
# from the clip lookup (Trick_Fail_*, Trick_Mode, Trick_Mode_to_Air play no clip in the engine): the air trick clips
# (port/abilities/air_tricks.cpp: hero_trickconfig_peter's names and AirTrickTransitionOverride's combinations such
# as Trick_Right_Left_to_Down), and the jump/loop/reswing classes selected from data at natural Swing entries
# (dev/swing-binding-inputs row364: predecessor 9675a569, intro 83701a90).
CLASS_PREFIXES = ("Trick_", "Fastfall_Trick_", "Web_Swing_", "Web_Reswing_")
# Then every layer-0 class whose hash is a constant in the ported code (port/, gta/plugin/src/msm2host/): the classes
# the hosted states request (wall run and crawl jumps, zip exits, ground jumps, swing pivots, ...), any of which can
# be layer 0's newest instance when the host plays the graph's clip (msm2host/anim.cpp).
SOURCES = ("port/**/*.cpp", "port/**/*.h", "gta/plugin/src/msm2host/*.cpp")
# Then every layer-0 class whose hash is a 4-aligned word of a host tuning snapshot (data/gta/tuning/*, the .source
# text excluded): the jump data's entry classes (Combo_Air_1 of HeroStateMeleeAir, the wall run / wingsuit / trick
# names), which the host requests from data rather than from a constant in the code.
TUNING = "data/gta/tuning/*"


class ClassGraph(Graph):
    def __init__(self, bl, cls, sk, actor):
        super().__init__(bl, cls, sk)
        self.actor = actor

    def members(self, group):
        entries = self.bl.group(group)
        fit = [(sum(v != "kAny" for _, v in tags), i) for i, (tags, _) in enumerate(entries)
               if all(v == "kAny" or self.actor.get(k) == v for k, v in tags)]
        return [entries[max(fit)[1] if fit else 0][1]]


def fall_modes(g):
    """Every fall mode if a clip group of the class is keyed by kFallMode (groups without an entry for the mode
    resolve to their kAny entry or first entry, as in the game), else []."""
    keyed = any(k == "kFallMode" for n in g.nodes.values() if n["type"] == 1 and n["clip"].startswith("class ")
                for tags, _ in g.bl.group(n["clip"].removeprefix("class ")) for k, _ in tags)
    return sorted(FALL_MODES, key=FALL_MODES.get) if keyed else []


FRAME_VARS = ("Swing_Time", "Swing_Angle2")  # equal to the swing's phase (docs/anim.md section 5)


# Grid values. Flop steps at 0.5 (the flop groups switch clips there), so both sides are baked.
LEANS = (0.0, 0.25, 0.5, 0.75, 1.0)
X_GRID = {"Twist": (0.0, 0.5, 1.0), "Swing_Angle": (0.0, 0.5, 1.0), "Flop": (0.0, 0.49, 0.5, 1.0),
          "WallRun_Angle": (0.0, 0.25, 0.5, 0.75, 1.0), "Vault_Distance": tuple(float(m) for m in range(9)),
          "SwingRelease_Mirror": (0, 1), "AirPose_Mirror": (0, 1)}
INDEX_VARS = {"SwingRelease_Mirror", "AirPose_Mirror"}  # int variables selecting a child (type 9), set by JumpOnEnter


def variables(g, grid):
    """Binding name -> value: FRAME_VARS follow the frame, the grid variables take the grid point, every other
    variable sits at 0.5 (Twist, Lean, Bend, Pitch_Offset 0.5 are the neutral pose; the class blobs store 0)."""
    return {name: "phase" if name in FRAME_VARS else grid.get(name, 0.5) for name in g.binding.values()}


def x_var(g):
    """The class's blend variable besides Lean: the first of X_GRID bound to a 1-D blend input or a select index,
    else None."""
    blend = {name for (k, off), name in g.binding.items() if (g.nodes[k]["type"], off) in ((5, 0x30), (9, 0x2c))}
    return next((v for v in X_GRID if v in blend), None)


def pct(v):
    return f"{round(v * 100):d}"


def phase_var(g):
    """Swing_Time if a clip phase is bound to it (the plugin then plays the clip at Swing_Time), else None."""
    bound = {name for (k, off), name in g.binding.items() if g.nodes[k]["type"] == 1 and off == 8}
    return "Swing_Time" if "Swing_Time" in bound else None


HEX = re.compile(r"0x([0-9a-fA-F]{1,8})u?\b")


def ported_classes(stack, skip):
    """Layer-0 classes whose crc32 is a hex constant in SOURCES, except skip."""
    built = {crc32_name(n): (n, bl.by_name[n][0]) for bl in reversed(stack) for n in bl.by_name}  # first animset's
    found = set()
    for pattern in SOURCES:
        for path in glob.glob(os.path.join(REPO, pattern), recursive=True):
            with open(path) as f:
                found.update(int(h, 16) for h in HEX.findall(f.read()))
    return sorted(n for n, b in (built[h] for h in found if h in built) if b[12] == 0 and n not in skip)


def tuned_classes(stack, skip):
    """Layer-0 classes whose crc32 is a 4-aligned word of a TUNING file, except skip."""
    built = {crc32_name(n): (n, bl.by_name[n][0]) for bl in reversed(stack) for n in bl.by_name}
    found = set()
    for path in glob.glob(os.path.join(REPO, TUNING)):
        if path.endswith(".source"):
            continue
        with open(path, "rb") as f:
            data = f.read()
        found.update(struct.unpack(f"<{len(data) // 4}I", data[:len(data) // 4 * 4]))
    return sorted(n for n, b in (built[h] for h in found if h in built) if b[12] == 0 and n not in skip)


def main():
    rt = retarget.Retargeter()
    stack = [Blobs(a) for a in animsets("peter")]
    inv = {v: k for bl in reversed(stack) for k, v in bl.set.names.items()}
    def animset(name):  # the first animset of the hero's stack with the class
        return next(bl for bl in stack if name in bl.by_name)

    def playable(n):  # nodes, and every clip node's key in the clip lookup
        return animset(n).blob(n)[0][5] and all(
            node["clip"] for node in ClassGraph(animset(n), n, rt.src, ACTOR_TAGS).nodes.values() if node["type"] == 1)

    families = [n for n in sorted({n for bl in stack for n in bl.by_name if n.startswith(CLASS_PREFIXES)})
                if n not in CLASSES + REQUESTED and animset(n).by_name[n][0][12] == 0 and playable(n)]
    ported = [n for n in ported_classes(stack, CLASSES + REQUESTED + families) if playable(n)]
    print(f"{len(ported)} classes named in the ported code")
    tuned = [n for n in tuned_classes(stack, CLASSES + REQUESTED + families + ported) if playable(n)]
    print(f"{len(tuned)} classes named in the tuning snapshots: {' '.join(tuned)}")
    sources, rows = [], []
    for name in CLASSES + REQUESTED + families + ported + tuned:
        bl = animset(name)
        b, _ = bl.blob(name)
        assert b[12] == 0, f"{name}: layer {b[12]}"
        g = ClassGraph(bl, name, rt.src, ACTOR_TAGS)
        clip = name.lower()
        xv = x_var(g)
        xs = X_GRID[xv] if xv else (None,)
        leans = LEANS if "Lean" in g.binding.values() else (None,)
        modes = fall_modes(g)
        for mode in modes or (None,):
            if mode:
                g = ClassGraph(bl, name, rt.src, ACTOR_TAGS | {"kFallMode": mode})
            for x in xs:
                for lean in leans:
                    grid = ({"Lean": lean} if lean is not None else {}) | ({xv: x} if xv else {})
                    cname = (clip + (f"_f{FALL_MODES[mode]:08x}" if mode else "") + (f"_x{pct(x)}" if xv else "")
                             + (f"_l{pct(lean)}" if lean is not None else ""))
                    baked = bake(g, g.root, variables(g, grid))
                    sources.append((cname, baked, f"class {name} {mode or ''} {grid}", False))
        pv = phase_var(g)
        rows.append((b[0], clip, inv[pv] if pv else 0, len(baked["rot"]), inv[xv] if xv else 0,
                     xs if xv else (), xv in INDEX_VARS, inv["Lean"] if leans[0] is not None else 0,
                     leans if leans[0] is not None else (), [FALL_MODES[m] for m in modes]))
    retarget.build(rt, DICT, sources)
    out = os.path.join(REPO, "data/anim/graph/peter_clips.tsv")
    with open(out, "w") as f:
        for h, clip, pv, frames, xh, xs, xi, lh, ls, fm in rows:
            xl = ",".join(f"{x:g}" for x in xs) or "-"
            ll = ",".join(f"{v:g}" for v in ls) or "-"
            fl = ",".join(f"{m:08x}" for m in fm) or "-"
            f.write(f"{h:08x}\t{clip}\t{pv:08x}\t{frames}\t{xh:08x}\t{xl}\t{lh:08x}\t{ll}\t{fl}\t{int(xi)}\n")
    print(f"{out}: {len(rows)} classes, {len(sources)} clips")
    import_clips()


def import_clips():
    """data/engine/cache/clips.tsc from GTA_CLIP_SETS and every data/anim/ycd/trevorswing@*.ycd, put in place by a
    rename so running readers keep the old file."""
    cache = os.path.join(REPO, "data/engine/cache")
    tmp = os.path.join(cache, "clips_import")
    os.makedirs(tmp, exist_ok=True)
    ycds = sorted(glob.glob(os.path.join(REPO, "data/anim/ycd/trevorswing@*.ycd")))
    subprocess.run(["dotnet", os.path.join(REPO, "data/engine/bin/tsimport/tsimport.dll"), "--clips",
                    os.path.expanduser("~/Games/GTAV"), tmp, *GTA_CLIP_SETS, *ycds], check=True)
    os.replace(os.path.join(tmp, "clips.tsc"), os.path.join(cache, "clips.tsc"))
    shutil.rmtree(tmp)
    print(f"{cache}/clips.tsc: {len(GTA_CLIP_SETS)} GTA clip sets, {len(ycds)} trevorswing dictionaries")


if __name__ == "__main__":
    main()

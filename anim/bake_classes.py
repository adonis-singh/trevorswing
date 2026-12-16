"""Bake the hero graph's layer-0 classes the host can play into GTA clips, one clip per class and grid point, for the
plugin's graph playback (gta/plugin/src/msm2host/anim.cpp).

Usage: data/venv/bin/python anim/bake_classes.py [data dir]     default data dir: data (the shared one)

Reads <data dir>/anim/graph/peter.tsag; writes under <data dir> (a staging directory holding anim/graph/peter.tsag
keeps the shared outputs untouched).

Each class is evaluated from its root node with anim/bake_swing.py's evaluator over the frames of its duration
clip, on a grid over Y (Lean, else Aim_Vertical, when the class binds it) and the class's other variable X (Twist,
Swing_Angle, Flop, WallRun_Angle, Perch_Grip, Aim_Horizontal or Direction_Pitch blending, or the SwingRelease_Mirror / AirPose_Mirror select
index, when it has one): one clip per grid point. Aim_Horizontal / Aim_Vertical grids are the range ends of the
1-D blends bound to them (between them the graph's weights, 0x28dc4e0, are linear in the variable), plus AIM_PHASES
where Aim_Vertical is a clip phase (the pitch sweeps). Swing_Time and Swing_Angle2 follow the frame (as in
trevorswing@swingvar); the glide classes' Bend and Yaw_Bend are 0 (GLIDE_REST), every other
variable is 0.5. The plugin blends the three clips of the grid triangle holding
the graph's (X, Y) with barycentric weights; for classes whose clips follow Swing_Time it plays them at that graph variable, for the
others at the layer phase. A class whose clip nodes name clip groups is baked once per clip variant its groups can
resolve to (the groups' tags select an entry, the entry's variants a clip, data/anim/graph/<hero>.tsag): for every
combination of the groups' tag values (each key unset, kAny or one of its values), every group takes the entry
port/animgraph ResolveClip takes (group_entry), and each of that entry's variants. The plugin plays the variant
holding the clips the graph instance resolved (clipOf) in the clip nodes its last clock reached, so the clip shown is
the one MSM2's tags chose (kSpeed, kFallMode, kAwareness, ...); GraphSwingAnim::checkBaked fails the plugin at init
when a pick set the groups can resolve to has no baked variant.

Writes the dictionaries data/anim/ycd/trevorswing@class<n>.ycd (clips <lower-case class>[_v<variant>][_x<X>][_l<Y>],
grid values in basis points; a class's clips in one dictionary, classes in bake order, a new dictionary when the next
class would take one past DICT_FRAMES frames: GTA hangs on a 143 MB dictionary (anim/pack.py refuses 128 MiB), and
CodeWalker's ResourceBuilder.Build cannot pack 566k frames in one resource) and
data/anim/graph/peter_clips.tsv: class hash, clip prefix, phase variable hash (0 = layer time), frames, X variable hash
(0 = none), X grid values, Y variable hash (0 = none), Y grid values, clip variants ("-" = no clip group; else
";"-separated <suffix>:<group key>=<clip key>,... with the clips' prefix <clip prefix>_v<suffix>), 1 if X is an int
variable, the class's dictionary ("-" = empty list; values comma-separated, hashes hex). Then
re-imports data/engine/cache/clips.tsc (tse_game's clips) with the importer engine/importer/build.sh builds.
"""
import glob
import itertools
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib

sys.path.insert(0, os.path.dirname(__file__))
import retarget  # noqa: E402
from animset_nodes import NODE_SIZE, Blobs  # noqa: E402
from msm2lib.config import parse_config  # noqa: E402
from msm2lib.core import crc32_name, extract_by_name  # noqa: E402
from bake_swing import Graph, bake  # noqa: E402
from graph_data import animsets  # noqa: E402

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DICT = "trevorswing@class"  # dictionaries DICT0, DICT1, ...
DICT_FRAMES = 160000  # frames per dictionary: ~95 MB, under GTA's 128 MiB resource limit with headroom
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
# Then every layer-0 class of the stack in the trick and swing families that has nodes and no clip node the root reaches
# with a key missing from the clip lookup (Trick_Mode_to_Air plays no clip in the engine): the air trick clips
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
# Then the classes the hero's config assets name for hosted states: the entries port/assets/dodge_config.cpp
# LoadDodgeConfig reads (the jump dodges' JumpAnimName / LandAnimName, the air dodges' AnimName, HeroStateRoll's
# AnimName / RecoveryAnimName) and hero_trickconfig_<hero>'s names (port/assets/hero_tricks.cpp).
DODGE_CONFIG = "configs/hero/hero_dodgeconfig.config"
DODGE_ENTRIES = (
    (("JumpAnimName", "LandAnimName"), ("DodgeJumpDefault", "DodgeJumpFromPerch", "DodgeJumpFromWall", "DodgeJumpOver",
                                        "DodgeJumpOffTarget", "DodgeJumpOffTargetNeutralInput", "DodgeJumpOffTargetAir",
                                        "DodgeJumpOffTargetNeutralInputAir")),
    (("AnimName",), ("DodgeJumpFromAir", "DodgeCounterFromAirStrafe", "DodgeCounterFromAirAway")),
    (("AnimName", "RecoveryAnimName"), ("DodgeGround", "DodgeCounterStrafe", "DodgeCounterAway", "DodgeGroundHeroVenom",
                                        "DodgeCounterStrafeHeroVenom", "DodgeCounterAwayHeroVenom",
                                        "DodgeGroundRageMode", "DodgeGroundHeroMJ")),
)
TRICK_CONFIG = "configs/hero/hero_trickconfig_peter.config"
# and the Web Whip skill's clip overrides (gta/plugin/src/msm2host/webwhip.cpp LoadWebWhipPerk reads them at run time: the
# perked yank / throw classes are named there, not by a constant in the code).
WHIP_PERK_CONFIG = "configs/equipment/skill_web_whip_pitch.config"
# Then, transitively, every layer-0 class a field of a clip event (anim/graph_data.py EVENT_TYPES: the events the
# hosted states read) names in the clips a listed class's root reaches: HeroParkourTransitionEvent's land and outro
# classes (JumpDodge's land request +0x64 Crawl_ToJump_Land, the sprint mount's exits), AllowIdleTransitionEvent's idle
# (Run's TransitionIdle, Move_Intro_ToOutro), HeroReswingEvent's reswing intro and kick. GraphSwingAnim::checkBaked
# computes the config and event classes from the loaded configs and the graph data at plugin init and fails when one
# has no baked clip.


KANY = 0xfe3ea8d6  # tag value matching any
OTHER_TAG = 1  # a tag key no clip group entry names


def tsag_read(path):
    """({class hash: (record words, node blob)}, {clip group id: (default entry, [(tags {key: value}, [variant clip
    ids])])}, {clip id: [(event payload type, [(field hash, u32 value)])]}, {clip id: (lookup key, animset index)}) of a
    TSAG0006 file (anim/graph_data.py). A node's key is the id of its first animset's record; the groups of the key's
    later animsets (the record's next) are not read: no baked class resolves through one (docs/log/claude-animdata.md)."""
    b = open(path, "rb").read()
    assert b[:8] == b"TSAG0006", b[:8]
    o = 12
    classes = {}
    for _ in range(struct.unpack_from("<I", b, 8)[0]):
        words, (size,) = struct.unpack_from("<20I", b, o), struct.unpack_from("<I", b, o + 80)
        classes[words[0]] = (words, b[o + 84:o + 84 + size])
        o += 84 + size
    groups, events, source = {}, {}, {}
    (n,) = struct.unpack_from("<I", b, o)
    o += 4
    for _ in range(n):
        key, kind = struct.unpack_from("<II", b, o)
        o += 8
        if kind == 0:
            source[key] = struct.unpack_from("<II", b, o)
            o += 16
            sync, = struct.unpack_from("<I", b, o + 24)
            o += 28 + (sync + 3) // 4 * 4
            (ec,) = struct.unpack_from("<I", b, o)
            o += 4
            events[key] = []
            for _ in range(ec):
                (t,), (fc,) = struct.unpack_from("<I", b, o), struct.unpack_from("<I", b, o + 12)
                events[key].append((t, [struct.unpack_from("<II", b, o + 16 + 8 * i) for i in range(fc)]))
                o += 16 + 8 * fc
        elif kind == 1:
            default, count = struct.unpack_from("<II", b, o + 12)
            o += 20
            entries = []
            for _ in range(count):
                (tc,) = struct.unpack_from("<I", b, o)
                t = struct.unpack_from(f"<{2 * tc}I", b, o + 4)
                o += 4 + 8 * tc
                (vc,) = struct.unpack_from("<I", b, o)
                v = struct.unpack_from(f"<{vc}I", b, o + 4)
                o += 4 + 4 * vc + 8 + (vc + 3) // 4 * 4
                entries.append((dict(zip(t[::2], t[1::2])), list(v)))
            groups[key] = (default, entries)
    return classes, groups, events, source


def group_entry(group, tags):
    """The entry of a clip group under a non-empty tag set {key: value}, as port/animgraph MatchGroupEntry
    (0x28f7245) over the union of the set's and the entry's keys (a key the entry lacks is kAny there, one the set
    lacks is 0): the first of the highest scoring entries whose every position is equal or kAny on either side
    (score: the set's kAny values minus the entry's plus the positions), the last all-kAny entry while none scored,
    else the default entry. Without one the port resolves no clip; the bake then takes the first entry, which the
    plugin never chooses by (the node's clip is null)."""
    default, entries = group
    best, best_score = None, 0
    for i, (et, _) in enumerate(entries):
        keys = set(et) | set(tags)
        entry_any = sum(et.get(k, KANY) == KANY for k in keys)
        set_any = sum(tags.get(k, 0) == KANY for k in keys)
        match = all(KANY in (tags.get(k, 0), et.get(k, KANY)) or tags.get(k, 0) == et.get(k, KANY) for k in keys)
        score = set_any - entry_any + len(keys)
        if (len(keys) == entry_any and best_score == 0) or (match and score > best_score):
            best, best_score = i, score
    if best is None:
        best = 0 if default == 0xffff else min(default, len(entries) - 1)
    return entries[best]


class ClassGraph(Graph):
    """A class with its clip groups resolved to `picks` {group key: clip key}; clip labels from `label`."""
    def __init__(self, bl, cls, sk, picks, label, key):
        super().__init__(bl, cls, sk)
        self.picks, self.label, self.key = picks, label, key

    def members(self, group):
        return [self.label(self.picks[self.key[group]])]


def clip_variants(g, group_of):
    """[picks {group key: clip key}] the clip groups of the nodes the class's root reaches can resolve to under one
    tag set ([{}] without groups): every combination of the groups' tag keys, each unset, one of the values an entry
    names or kAny (the launch and beam states set kDirection to it), with a key none of them names unset or kAny,
    and every variant of the entries it selects.
    The plugin matches the clip nodes the instance's last clock reached, which all resolved under the instance's one
    set (GraphSwingAnim::checkBaked enumerates the same from the TSAG at boot). group_of(name): (key, (default
    entry, entries)) of the group a clip node names."""
    groups = dict(group_of(g.nodes[k]["clip"].removeprefix("class ")) for k in sorted(reachable(g))
                  if g.nodes[k]["type"] == 1 and g.nodes[k]["clip"].startswith("class "))
    keys = sorted(groups)
    dims = {}
    for k in keys:
        for et, _ in groups[k][1]:
            for t, v in et.items():
                if v != KANY:
                    dims.setdefault(t, set()).add(v)
    # A key no entry names holding kAny (kDirection after a launch or a beam exit): 0x28f7245 adds the set's wildcards
    # to every entry's score, so the first all-kAny entry wins instead of the last.
    dims[OTHER_TAG] = set()
    out, seen = [], set()
    for values in itertools.product(*(sorted(v) + [None, KANY] for v in dims.values())):
        tags = {t: v for t, v in zip(dims, values) if v is not None}
        for clips in itertools.product(*(group_entry(groups[k], tags)[1] for k in keys)):
            if clips not in seen:
                seen.add(clips)
                out.append(dict(zip(keys, clips)))
    return out


def variant_suffix(picks):
    return f"{zlib.crc32(','.join(f'{g:08x}={c:08x}' for g, c in sorted(picks.items())).encode()):08x}"


FRAME_VARS = ("Swing_Time", "Swing_Angle2")  # equal to the swing's phase (docs/anim.md section 5)


# Grid values; grid_of adds the left side of every step (STEP_SIDE). Aim_Horizontal's
# (None) come from the class's blends (grid_of).
LEANS = (0.0, 0.25, 0.5, 0.75, 1.0)
X_GRID = {"Twist": (0.0, 0.5, 1.0), "Swing_Angle": (0.0, 0.5, 1.0), "Flop": (0.0, 0.5, 1.0),
          "WallRun_Angle": (0.0, 0.25, 0.5, 0.75, 1.0), "Vault_Distance": tuple(float(m) for m in range(9)),
          "SwingRelease_Mirror": (0, 1), "AirPose_Mirror": (0, 1),
          # BeamIdle's grip: 0 hands on the surface (LedgePerch_Idle's flat grip, the ledge fidgets), 1 a point perch
          # (bend grip, point fidgets); 0x1209140 writes only 0 or 1 (flags bit 5, the hand-pose ray's hit). Before
          # Aim_Horizontal: a class binding both (Beam_Idle) keeps its grip on X and Aim_Horizontal at 0.5 (two grid axes).
          "Perch_Grip": (0.0, 1.0), "Aim_Horizontal": None,
          # The glide's dive pitch (Wingsuit_*: WingsPose 0x143ed00 moves it 0.5 -> 0.85 into a dive), the slingshot's
          # aim pitch, the hand plants and zip twists: the range ends of its 1-D blends, as for Aim_Horizontal.
          "Direction_Pitch": None}
INDEX_VARS = {"SwingRelease_Mirror", "AirPose_Mirror"}  # int variables selecting a child (type 9), set by JumpOnEnter
# Aim_Vertical as a clip phase (the pitch sweeps, 21..81 frames): sampled every 1/10, linear between (the sweep frames
# between grid points are within 0.65 deg of the line on the median sweep).
AIM_PHASES = tuple(i / 10 for i in range(11))

# Bend and Yaw_Bend in the glide's classes (Wingsuit_*, WingSuit_Updraft): the glide's pose update (WingsPose,
# port/abilities/web_wings.cpp) writes the fade-in weight times a spring toward PoseCounter 0x1438640, how far the pose
# blend is past its middle while the stick pushes against it: 0 at rest (0..0.13 over the glide of the
# wings_climb_d150 take). At 0.5 Peter is pitched head-down with his arms raised forward and in (feedback part 11).
GLIDE_REST = {"Bend": 0.0, "Yaw_Bend": 0.0}


def variables(g, grid, cls):
    """Binding name -> value: FRAME_VARS follow the frame, the grid variables take the grid point, the glide's classes
    GLIDE_REST, every other variable 0.5 (Twist, Lean, Bend, Pitch_Offset 0.5 are the neutral pose of the swings and
    jumps; the class blobs store 0)."""
    rest = GLIDE_REST if cls.lower().startswith("wingsuit_") else {}
    return {name: "phase" if name in FRAME_VARS else grid.get(name, rest.get(name, 0.5)) for name in g.binding.values()}


def x_var(g):
    """The class's blend variable besides Y: the first of X_GRID bound to a 1-D blend input or a select index, else
    None."""
    blend = {v for (k, off), v in g.binding.items() if (g.nodes[k]["type"], off) in ((5, 0x30), (9, 0x2c))}
    return next((v for v in X_GRID if v in blend), None)


def y_var(g):
    """Lean when the class binds it, else Aim_Vertical when it is a 1-D blend input or a clip phase, else Vault_Height
    when it is a 1-D blend input (the mounts and vaults blend their clips on Vault_Distance and Vault_Height, which
    the sprint mount processor (OnEnter 0x1318650, update 0x131a550), JumpDismount OnEnter 0x12dff40 and
    VaultDismount write: the ledge height over the actor), else None."""
    if "Lean" in set(g.binding.values()):
        return "Lean"
    aim = {(g.nodes[k]["type"], off) for (k, off), v in g.binding.items() if v == "Aim_Vertical"}
    if aim & {(5, 0x30), (1, 8)}:
        return "Aim_Vertical"
    height = {(g.nodes[k]["type"], off) for (k, off), v in g.binding.items() if v == "Vault_Height"}
    return "Vault_Height" if (5, 0x30) in height else None


# A 1-D blend steps where 0x28dc4e0 changes its pair of children at a range end (Flop's groups at 0.5, WallRun_Angle's
# mirrored half from 0.5 on): the grid also holds the value this far below the step, so that between the grid values on
# either side of it the plugin's interpolation stays on one side (cell(): v at the step takes the step's own value).
STEP_SIDE = 1e-4


def steps(g, var, xs):
    """The values e of xs at which a 1-D blend bound to var jumps (the children's weights just below e differ from those
    at e), each minus STEP_SIDE."""
    out = set()
    for (k, off), name in g.binding.items():
        if name != var or (g.nodes[k]["type"], off) != (5, 0x30):
            continue
        for e in xs:
            below, at = dict(g.blend1d(k, {name: e - 1e-7})), dict(g.blend1d(k, {name: e}))
            if any(abs(below.get(c, 0.0) - at.get(c, 0.0)) > 1e-3 for c in below.keys() | at.keys()):
                out.add(round(e - STEP_SIDE, 4))
    return out


def grid_of(g, var):
    """var's grid. Aim_Horizontal / Aim_Vertical / Direction_Pitch / Vault_Height: the range ends of the 1-D blends bound to it (0x28dc4e0 blends the
    first child whose [lo, hi) holds x with the next one when its range holds x too, at (x - lo[i+1]) / (hi[i] -
    lo[i+1]): between consecutive range ends every such blend holds one child or one pair at a weight linear in x),
    with AIM_PHASES when Aim_Vertical is also a clip phase."""
    if var == "Lean":
        xs = set(LEANS)
    elif var in INDEX_VARS:
        return X_GRID[var]
    elif var not in ("Aim_Horizontal", "Aim_Vertical", "Direction_Pitch", "Vault_Height"):
        xs = set(X_GRID[var])
    else:
        ends = {e for (k, off), name in g.binding.items() if name == var and (g.nodes[k]["type"], off) == (5, 0x30)
                for r in g.nodes[k]["ranges"] for e in r}
        phase = any(name == var and g.nodes[k]["type"] == 1 and off == 8 for (k, off), name in g.binding.items())
        xs = ends | (set(AIM_PHASES) if phase else set())
    return tuple(sorted(xs | steps(g, var, xs)))


def bp(v):
    """A grid value in basis points, as the clip names hold it (the plugin: std::lround(v * 10000.0))."""
    assert abs(v * 10000 - round(v * 10000)) < 1e-2, f"grid value {v} is not a whole basis point"
    return f"{round(v * 10000):d}"


def reachable(g):
    """The nodes the class's tree reaches from its root (a class may hold unreferenced nodes, Dodge_Jump's empty
    clip node 2)."""
    out, todo = set(), [g.root]
    while todo:
        k = todo.pop()
        if k not in out:
            out.add(k)
            n = g.nodes[k]
            todo += [n["a"], n["b"]] if n["type"] == 2 else n.get("children", []) + [n[c] for c in ("child",) if c in n]
    return out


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


def config_classes(stack, skip):
    """Layer-0 classes DODGE_ENTRIES, TRICK_CONFIG and WHIP_PERK_CONFIG name, except skip."""
    built = {n: bl.by_name[n][0] for bl in reversed(stack) for n in bl.by_name}
    dodge = parse_config(extract_by_name(DODGE_CONFIG), typed=False)["Content"]
    found = {dodge[e][f] for fields, entries in DODGE_ENTRIES for e in entries if e in dodge
             for f in fields if f in dodge[e]}

    def strings(o):
        if isinstance(o, dict):
            for v in o.values():
                yield from strings(v)
        elif isinstance(o, list):
            for v in o:
                yield from strings(v)
        elif isinstance(o, str):
            yield o
    found.update(strings(parse_config(extract_by_name(TRICK_CONFIG), typed=False)["Content"]))
    found.update(strings(parse_config(extract_by_name(WHIP_PERK_CONFIG), typed=False)["Content"]))
    return sorted(n for n in found if n in built and built[n][12] == 0 and n not in skip)


def event_classes(tsag, listed):
    """Layer-0 class hashes not in listed that a clip event field names in the clips a listed class's root reaches
    (both entries of a clip group: every variant), transitively."""
    classes, groups, events, _ = tsag
    layer0 = {h for h, (w, _) in classes.items() if w[12] == 0}
    out, todo = set(), list(listed)
    while todo:
        words, blob = classes[todo.pop()]
        for k in tsag_reachable(words, blob):
            key, = struct.unpack_from("<I", blob, k * 4 + 0x2c)
            for clip in ([v for _, vs in groups[key][1] for v in vs] if key in groups else [key]):
                for _, fields in events.get(clip, ()):
                    for _, v in fields:
                        if v in layer0 and v not in listed and v not in out:
                            out.add(v)
                            todo.append(v)
    return out


def tsag_reachable(words, blob):
    """The clip nodes (word offsets) a TSAG class's root reaches, as port/animgraph ReachableNodes."""
    if not words[5]:
        return []
    types = {}
    o = 0
    for _ in range(words[5]):
        types[o // 4] = blob[o + 4]
        o += NODE_SIZE[blob[o + 4]]
    seen, todo = set(), [words[4] // 4]
    while todo:
        k = todo.pop()
        if k in seen:
            continue
        seen.add(k)
        o, t = k * 4, types[k]
        if t == 2:
            todo += struct.unpack_from("<HH", blob, o + 0x28)
        elif t in (5, 7, 9):
            cnt, lst = struct.unpack_from("<HH", blob, o + (0x28 if t == 9 else 0x2a))
            todo += struct.unpack_from(f"<{cnt}H", blob, lst * 4)
        elif t == 10:
            todo += struct.unpack_from("<H", blob, o + 0x28)
        else:
            assert t == 1, f"node type {t}"
    return [k for k in seen if types[k] == 1]


def main():
    args = sys.argv[1:]
    actor = "peter"
    if args[:1] == ["--actor"]:
        actor, args = args[1], args[2:]
    data = args[0] if args else os.path.join(REPO, "data")
    retarget.OUT = os.path.join(data, "anim")
    rt = retarget.Retargeter(actor)
    stack = [Blobs(a) for a in animsets(actor)]
    inv = {v: k for bl in reversed(stack) for k, v in bl.set.names.items()}
    def animset(name):  # the first animset of the hero's stack with the class
        return next(bl for bl in stack if name in bl.by_name)

    tsag = tsag_read(os.path.join(data, f"anim/graph/{actor}.tsag"))
    groups, source = tsag[1], tsag[3]
    def label(clip):  # a clip id's label: its lookup key in its animset
        key, animset = source[clip]
        return stack[animset].label(key)

    def group_of(name):  # a clip group as the graph data has it
        k = inv[name]
        return k, groups[k]

    def exported(labels):
        return all(glob.glob(os.path.join(rt.clips, "*", c.removeprefix("clip ").removesuffix(".animclip")
                                          + ".npz")) for c in labels)

    def playable(n):  # nodes, and every clip node the root reaches has a key in the clip lookup
        if not animset(n).blob(n)[0][5]:
            return False
        g = Graph(animset(n), n, rt.src)
        return all(g.nodes[k]["clip"] for k in reachable(g) if g.nodes[k]["type"] == 1)

    if actor != "peter":
        return bake_enemy(data, rt, stack, animset, label, group_of, exported, playable)
    families = [n for n in sorted({n for bl in stack for n in bl.by_name if n.startswith(CLASS_PREFIXES)})
                if n not in CLASSES + REQUESTED and animset(n).by_name[n][0][12] == 0 and playable(n)]
    ported = [n for n in ported_classes(stack, CLASSES + REQUESTED + families) if playable(n)]
    print(f"{len(ported)} classes named in the ported code")
    tuned = [n for n in tuned_classes(stack, CLASSES + REQUESTED + families + ported) if playable(n)]
    print(f"{len(tuned)} classes named in the tuning snapshots: {' '.join(tuned)}")
    configured = [n for n in config_classes(stack, CLASSES + REQUESTED + families + ported + tuned) if playable(n)]
    print(f"{len(configured)} classes named in the config assets: {' '.join(configured)}")
    listed = CLASSES + REQUESTED + families + ported + tuned + configured
    named = {crc32_name(n): n for bl in stack for n in bl.by_name}
    evented = [n for n in sorted(named[h] for h in event_classes(tsag, {crc32_name(n) for n in listed})) if playable(n)]
    print(f"{len(evented)} classes named by the clip events: {' '.join(evented)}")
    rows, built, clips = bake_dicts(rt, DICT, listed + evented, animset, label, group_of, inv, exported)
    write_clips_tsv(os.path.join(data, "anim/graph/peter_clips.tsv"), rows, built, clips)
    import_clips(data)


def bake_dicts(rt, dict_name, names, animset, label, group_of, inv, exported):
    """Bakes the classes `names` into dictionaries <dict_name>0, 1, ... (see the module doc); returns the clips.tsv
    rows, the dictionary count and the clip count."""
    ycd = os.path.join(retarget.OUT, "ycd")
    for old in glob.glob(os.path.join(ycd, dict_name + "*.ycd*")) + glob.glob(os.path.join(ycd, dict_name + "*.roundtrip.xml")):
        os.remove(old)
    # The dictionary being filled ([(clip name, baked, label, mirrored)]); a full one is built and dropped.
    built, clips, current, rows = 0, 0, [], []
    length = lambda d: sum(len(c[1]["rot"]) for c in d)
    for name in names:
        bl = animset(name)
        b, _ = bl.blob(name)
        assert b[12] == 0 or name in ENEMY_PARTIALS, f"{name}: layer {b[12]}"
        clip = name.lower()
        g = Graph(bl, name, rt.src)
        variants = clip_variants(g, group_of)
        plain = [g.nodes[k]["clip"] for k in reachable(g) if g.nodes[k]["type"] == 1 and g.nodes[k]["clip"].startswith("clip ")]
        missing = [p for p in variants if not exported(plain + [label(c) for c in p.values()])]
        if missing:
            # Clips of animsets assets/extract_anims.py does not export (the combat sets' aggro_* clips): the plugin
            # throws if the graph resolves one of them.
            print(f"{name}: {len(missing)} of {len(variants)} variants need clips that are not exported")
            variants = [p for p in variants if p not in missing]
            if not variants:
                continue
        sources = []
        for picks in variants:
            g = ClassGraph(bl, name, rt.src, picks, label, inv)
            xv, yv = x_var(g), y_var(g)
            xs = grid_of(g, xv) if xv else (None,)
            ys = grid_of(g, yv) if yv else (None,)
            for x in xs:
                for y in ys:
                    grid = ({yv: y} if yv else {}) | ({xv: x} if xv else {})
                    cname = (clip + (f"_v{variant_suffix(picks)}" if picks else "") + (f"_x{bp(x)}" if xv else "")
                             + (f"_l{bp(y)}" if yv else ""))
                    baked = bake(g, g.root, variables(g, grid, name))
                    sources.append((cname, baked, f"class {name} {picks} {grid}", False))
        if current and length(current) + length(sources) > DICT_FRAMES:
            retarget.build(rt, f"{dict_name}{built}", current)
            built, clips, current = built + 1, clips + len(current), []
        current += sources
        pv = phase_var(g)
        rows.append((b[0], clip, inv[pv] if pv else 0, len(baked["rot"]), inv[xv] if xv else 0,
                     xs if xv else (), xv in INDEX_VARS, inv[yv] if yv else 0, ys if yv else (),
                     [p for p in variants if p], f"{dict_name}{built}"))
    retarget.build(rt, f"{dict_name}{built}", current)
    return rows, built + 1, clips + len(current)


def write_clips_tsv(out, rows, built, clips):
    with open(out, "w") as f:
        for h, clip, pv, frames, xh, xs, xi, lh, ls, fm, dn in rows:
            xl = ",".join(f"{x:.9g}" for x in xs) or "-"
            ll = ",".join(f"{v:.9g}" for v in ls) or "-"
            fl = ";".join(variant_suffix(p) + ":" + ",".join(f"{g:08x}={c:08x}" for g, c in sorted(p.items()))
                          for p in fm) or "-"
            f.write(f"{h:08x}\t{clip}\t{pv:08x}\t{frames}\t{xh:08x}\t{xl}\t{lh:08x}\t{ll}\t{fl}\t{int(xi)}\t{dn}\n")
    print(f"{out}: {len(rows)} classes, {clips} clips in {built} dictionaries")


# The GTA peds' MSM2 enemy (--actor hunter): its reaction classes, every class named React_* plus these (the hit
# react config's drivers and states outside that prefix: stun, float, pop up, get up, death; and the bot's own classes
# of the hero's web throw clips (the ground's WebSling_Spin_* and the air throw's WebSling_ThrowDown*, webwhip.cpp kAir*), which a bot on the web plays by its react node's MatchSourceAnim: enemy.cpp
# carryClass, docs/re/web-yank.md "Round twelve"; StandToTense, the turn to the shooter an unaware bot's first web hit
# starts: docs/re/enemy-react.md "Round thirty-one"). React_Webbed_Partial is layer 3 (an arm partial, not additive): ENEMY_PARTIALS.
ENEMY_DICT = "trevorswing@enemy"
ENEMY_CLASSES = """Stunned Stunned_Stumble DazedStanding_Idle GetUp_Back_Idle PopUp_Flail FullBodyPopUpFlail Float_Idle
Float_Prone_Idle ProneGround_Knockback Dodge_Under_Slam WebZipVictim KnockedOut_Breathe ShootoutGetUp Death
Parry_HeavyKnockback Idle Poison_Intro Poison_Loop Poison_Outro WebSling_Spin_Yank WebSling_ThrowDown WebSling_ThrowDown_Intro
WebSling_Spin_Spin StandToTense""".split()  # + the react graph's drivers
# Layer-3 classes that replace the joints they hold (not additive): baked like a layer-0 class (the joints they do not hold at the rest pose) and
# played on the ped through a bone mask over the body's clip (enemy.cpp: the webbed bot's arms, docs/re/enemy-react.md "Round thirty-three").
ENEMY_PARTIALS = ("React_Webbed_Partial",)


def bake_enemy(data, rt, stack, animset, label, group_of, exported, playable):
    inv = {v: k for bl in reversed(stack) for k, v in bl.set.names.items()}
    names = sorted({n for bl in stack for n in bl.by_name if n.startswith("React_") and n not in ENEMY_PARTIALS}) + ENEMY_CLASSES + list(ENEMY_PARTIALS)
    def additive(n):  # a class whose root pose is additive (FullBodyPopUpFlail's flail): no pose of its own
        g = Graph(animset(n), n, rt.src)
        picks = clip_variants(g, group_of)[0]
        return ClassGraph(animset(n), n, rt.src, picks, label, inv).eval(g.root, variables(g, {}, n) | {"time": 0.0}).additive
    def reason(n):  # why a class is left out: its layer, a clip node without a clip, or an additive root pose
        if animset(n).by_name[n][0][12] != 0 and n not in ENEMY_PARTIALS:
            return f"layer {animset(n).by_name[n][0][12]}"
        return "not playable (a clip node has no clip)" if not playable(n) else "additive" if additive(n) else ""
    why = {n: reason(n) for n in names}
    layer0 = [n for n in names if not why[n]]
    print(f"{len(layer0)} of {len(names)} enemy classes are layer 0, playable and not additive")
    print("left out: " + "; ".join(f"{n} ({why[n]})" for n in names if why[n]))
    rows, built, clips = bake_dicts(rt, ENEMY_DICT, layer0, animset, label, group_of, inv, exported)
    write_clips_tsv(os.path.join(data, "anim/graph/hunter_clips.tsv"), rows, built, clips)
    import_clips(data)


def import_clips(data):
    """<data>/engine/cache/clips.tsc from GTA_CLIP_SETS and every <data>/anim/ycd/trevorswing@*.ycd, put in place by a
    rename so running readers keep the old file."""
    if os.environ.get("TS_SKIP_CLIPS_TSC"):
        return
    cache = os.path.join(data, "engine/cache")
    tmp = os.path.join(cache, "clips_import")
    os.makedirs(tmp, exist_ok=True)
    ycds = sorted(glob.glob(os.path.join(data, "anim/ycd/trevorswing@*.ycd")))
    dotnet = os.environ.get("DOTNET") or (
        os.path.join(REPO, "data/tools/dotnet10/dotnet")
        if os.path.exists(os.path.join(REPO, "data/tools/dotnet10/dotnet"))
        else (shutil.which("dotnet") or "dotnet")
    )
    tsimport = os.environ.get("TSIMPORT_DLL") or os.path.join(REPO, "data/engine/bin/tsimport/tsimport.dll")
    gta_dir = os.path.expanduser(os.environ.get("GTA_DIR") or "~/Games/GTAV")
    subprocess.run([dotnet, tsimport, "--clips", gta_dir, tmp, *GTA_CLIP_SETS, *ycds], check=True)
    os.replace(os.path.join(tmp, "clips.tsc"), os.path.join(cache, "clips.tsc"))
    shutil.rmtree(tmp)
    print(f"{cache}/clips.tsc: {len(GTA_CLIP_SETS)} GTA clip sets, {len(ycds)} trevorswing dictionaries")


if __name__ == "__main__":
    main()

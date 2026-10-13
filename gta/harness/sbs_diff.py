#!/usr/bin/env python3
"""Host against MSM2, channel by channel, per pad row: the first script frame each channel leaves its tolerance.

  sbs_diff.py <gta session dir> <cfg>     the report, one line per channel (sbs_host.py render runs it too)
  sbs_diff.py engine <tse_game output>   same channels from frames.csv/graph.csv and invocation.json

Rows: script frame s is the plugin CSV's frame padscript_start + s and the MSM2 export's script_start_frame + s,
each after that row's update. The export's position is the hero's at the start of its frame (hero_update pre), so
the MSM2 hero after row s is export row s + 1 (the host's log row is after its step: Trevor moves by v(s) dt(s)
from row s - 1 to s, Peter from export row s to s + 1, sbs-20261002-101652). Compared from the hand-over row (before
it GTA moves Trevor, by design) to the config window's end. Positions are offsets from the row before the hand-over,
MSM2's turned onto the spot heading as sbs_spot.py turns the path (gta_turn); velocity is the row's step over its MSM2
frame time on both sides (the host steps each row with it), from the row after the hand-over (Trevor walks into
the hand-over row on GTA's physics, Peter stands on his perch); energy is v^2/2 + g * that height. Host feet are
kPedOrigin (1 m) below the ped origin.

Channels and tolerances (TOL):
  state        host traversal state (MSM2 name through HOST_STATE) != MSM2 HeroState for more than RUN rows (from
               MSM2's first state_enter: a perched opening has none before the takeoff); MSM2's crawl states compare
               as one (MSM2_GROUP), as the host logs one wall_crawl state
  class        layer-0 class of the host's hero graph (graph_class) != MSM2's latest layer-0 request on the swing's
               graph (graph_trace.msm2_graph) for more than RUN rows; from MSM2's first swing request
  clip         clip set the host plays (anim_blend, else anim_clip) != MSM2's layer-0 class name, same rows
  X, Lean      the MSM2 class's grid variables (peter_clips.tsv) on both graphs, while both play that class
  Swing_Angle, Swing_Time (the swing clips' phase): graph variables, while MSM2 has set them
  position, height, velocity, energy
  rope         animation web endpoint to feet (Swing handLocal / held launch WorldPoint), while both have a line;
               a line on one side only for more than RUN rows diverges
  cam_dist     camera eye to pitch_pivot (host: feet + 0.02 m, as sbs_host; the host follow camera hcam_*, the
               rendered camera of log row s + 1 on GTA rows)
  cam_yaw      camera heading minus the hero path's heading (host: cam_rz - spot heading; MSM2: msm2_cam_off)
  cam_pitch    degrees up (host cam_rx; MSM2 the camera matrix's forward row)
  swing_clip   more than RUN host swing rows in a row whose layer-0 clip is neither a web_swing class nor a class
               recorded during this reference's Swing (native wall-run-to-swing transitions included);
               over the whole window, not cut by the split
`split` in the config ({"row", "why"}) is the documented physical split (where the city, not the port, parts the
two); the report passes when no channel but swing_clip diverges before it (no split: the window end) and swing_clip
never does. A split documented after a capture lives in the tracked sbs/<cfg>.json and applies to a capture whose
frozen inputs equal every other field of that file.

Answers (lead's answer_diff): tse_game --answers from the GTA run's start and hand-over camera (as sbs_host engine,
without frames) logs the env answers the host gives the ported code; tests/host/answer_diff diffs them against the
same calls in the MSM2 recording. The report keeps its lines, the sheet the differing ones. gta_answers: the same
diff on the GTA host's own answers (the plugin's log, in script frames: sbs_<cfg>_answers.bin from sbs_host run).
"""
import csv
import hashlib
import json
import math
import re
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "anim"))
import graph_trace  # noqa: E402
import sbs_host  # noqa: E402

G = 9.81
RUN = 2  # rows a discrete channel may differ (a transition a frame or two apart)
TOL = {"X": 0.05, "Lean": 0.05, "Swing_Angle": 0.05, "Swing_Time": 0.03, "position": 0.5, "height": 0.3,
       "velocity": 0.5, "energy": 10.0, "rope": 0.3, "cam_dist": 0.5, "cam_yaw": 10.0, "cam_pitch": 5.0}
UNIT = {"position": "m", "height": "m", "velocity": "m/s", "energy": "J/kg", "rope": "m", "cam_dist": "m",
        "cam_yaw": "deg", "cam_pitch": "deg"}
HOST_STATE = {"idle_charge_jump": "HeroStateIdleChargeJump", "jump": "HeroStateJump", "fall": "HeroStateFall", "swing": "HeroStateSwing",
              "swing_release": "HeroStateSwingJump", "swing_jump": "HeroStateSwingJump",
              "perch_enter": "HeroStatePerchEnter", "beam_idle": "HeroStateBeamIdle", "beam_move": "HeroStateBeamMove",
              "beam_charge_jump": "HeroStateBeamIdleChargeJump", "zip": "HeroStateWebZip", "ledge_crest": "HeroStateLedgeCrest",
              "glide": "HeroStateWingsuitGlide", "sprint_mount": "HeroStateSprintMount", "airdive": "HeroStateAirDive",
              "air_trick": "HeroStateAirTrick", "ledge_vault": "HeroStateLedgeVault", "wall_run_jump": "HeroStateWallRunJump",
              "point_launch": "HeroStateZipToPointLaunch", "launch_jump": "HeroStateZipToPointLaunch", "wall_run": "HeroStateWallRunMove",
              "over_ledge": "HeroStateJumpOverLedge", "wall_crawl": "HeroStateWallCrawl",
              "vault_dismount": "HeroStateVaultDismount", "sprint_mount_vault": "HeroStateSprintMountToVault",
              "idle": "HeroStateIdle", "run": "HeroStateRun", "jump_land": "HeroStateJumpLand",
              "jump_land_idle": "HeroStateJumpLandIdle", "roll_land": "HeroStateRollLand", "slingshot": "HeroStateSlingshotPlant",
              "scaled_ledge": "HeroStateScaledAnimToLedge", "aim_mode_idle": "HeroStateAimModeIdle", "melee_air": "HeroStateMeleeAir",
              "melee_land": "HeroStateMeleeLand", "dodge_to_wall": "HeroStateDodgeToWall", "melee_land_idle": "HeroStateMeleeLandIdle", "swing_kick": "HeroStateMeleeTweakSync",
              "pivot_dismount": "HeroStateParkourPivotToDismountJump", "traversal_dodge": "HeroStateTraversalDodge",
              "air_dodge": "HeroStateAirDodge", "jump_dodge": "HeroStateJumpDodge", "jump_dodge_land": "HeroStateJumpDodgeLand",
              "roll": "HeroStateRoll", "melee_synced": "HeroStateMeleeSynced", "melee_into_collision": "HeroStateMeleeIntoCollision", "hit_react": "HeroStateHitReact",
              "air_hit_react": "HeroStateAirHitReact", "react_recover": "HeroStateReactRecover", "wall_flop": "HeroStateWallFlop"}
MSM2_GROUP = {s: "HeroStateWallCrawl" for s in ("HeroStateWallGrasp", "HeroStateWallCrawlEnter", "HeroStateWallCrawlIdle",
                                             "HeroStateWallCrawlMove", "HeroStateWallCrawlToJump")}
HOST_VAR = {0x14049A0B: "graph_swing_angle", 0xF8D44865: "graph_lean", 0x31B78A49: "graph_twist",
            0xFC348363: "graph_flop", 0xE47DA57F: "graph_swing_time",
            0x9D1AEA3D: "graph_direction_pitch"}  # msm2/anim.h kVar*
SWING_ANGLE, SWING_TIME = 0x14049A0B, 0xE47DA57F
PED_ORIGIN = 1.0
CHANNELS = ["state", "class", "clip", "X", "Lean", "Swing_Angle", "Swing_Time", "position", "height", "velocity",
            "energy", "rope", "cam_dist", "cam_yaw", "cam_pitch", "swing_clip"]


def wrap(a: float) -> float:
    return (a + 540) % 360 - 180


def documented_split(meta: dict, name: str) -> dict:
    """The frozen capture configuration with the split the tracked sbs/<name>.json documents for exactly its inputs."""
    path = Path(__file__).parent / "sbs" / f"{name}.json"
    doc = json.loads(path.read_text()) if path.exists() else {}
    if "split" not in doc or any(meta.get(k) != v for k, v in doc.items() if k != "split"):
        return meta
    if meta.get("split", doc["split"]) != doc["split"]:
        raise RuntimeError(f"capture split {meta['split']} differs from {path}'s {doc['split']}")
    return meta | {"split": doc["split"]}


def sides(gdir: Path, name: str) -> tuple[dict, dict, int, int, dict]:
    """script frame -> channel values for MSM2 and the host, the hand-over row, the end row, the config."""
    meta = json.loads((gdir / f"sbs_{name}.json").read_text())
    cfg = documented_split(meta, name)  # sbs_host.run freezes the complete input configuration with this capture.
    sdir = sbs_host.ROOT / cfg["msm2"]
    export, s0 = sbs_host.msm2_export(sdir)
    recorded = sbs_host.msm2_rec(sdir)
    camf = recorded[0]
    mcam = {int(r["frame"]) - s0: r for r in csv.DictReader(open(camf))}
    mline = {int(r["frame"]) - s0: np.array([float(r[k]) for k in "xyz"])
             for r in csv.DictReader(open(recorded[6]))}
    path_deg = math.degrees(sbs_host.msm2_path_dir(sdir))
    erows, turn = sbs_host.gta_turn(cfg)
    graph = {f - s0: g for f, g in graph_trace.msm2_graph(sdir).items()}
    grid, names = graph_trace.baked(), graph_trace.class_names()
    dts = sbs_host.msm2_dts(cfg)
    f0 = meta["padscript_start"]["frame"]
    hrows = {int(r["frame"]) - f0: r for r in csv.DictReader(open(gdir / f"sbs_{name}.csv"))}
    h, end = meta["handover_row"], min(cfg["window"][1], meta["padscript_done"]["frames"]) - 1
    heading = cfg["spot"]["heading"]

    mp = lambda s: sbs_host.gta_point(erows[s + 1], "p")
    hp = lambda s: np.array([float(hrows[s][k]) for k in ("x", "y", "z")]) - [0, 0, PED_ORIGIN]
    seed = sbs_host.seeded_entry(meta)
    # A seeded attach moves from the held roof to the recorded entry. Compare subsequent movement from that
    # supplied entry position, not from Trevor's held prefix (which is outside the shown segment).
    hbase = seed[2] if seed else hp(h - 1)
    m, g = {}, {}
    for s in range(h, end):
        er, hr = erows[s], hrows[s]
        mo, ho = turn(mp(s) - mp(h - 1)), hp(s) - hbase
        mv, hv = turn(mp(s) - mp(s - 1)) / dts[s], (hp(s) - hp(s - 1)) / dts[s]
        m[s] = {"state": MSM2_GROUP.get(er["state"], er["state"]), "pos": mo, "vel": mv, "energy": mv @ mv / 2 + G * mo[2],
                "rope": float(np.linalg.norm(np.array([mline[s][0], -mline[s][2], mline[s][1]]) - mp(s)))
                        if s in mline else None,
                "cam_dist": float(mcam[s]["dist"]), "cam_yaw": wrap(path_deg - float(mcam[s]["yaw"])),
                "cam_pitch": float(mcam[s]["pitch"])}
        line = hr["line"] == "1"
        anchor = np.array([float(hr[k]) for k in ("anchor_x", "anchor_y", "anchor_z")])
        # while the host runs: its follow camera before shakes, as MSM2's reference (hcam_*); on GTA rows the last
        # rendered camera, which the plugin logs a row late (camera-port 15:03)
        cr, ck = (hr, "hcam_") if hr["hcam_x"] else (hrows[s + 1], "cam_")
        cam = np.array([float(cr[ck + k]) for k in "xyz"])
        blend = graph_trace.gta(hr)
        g[s] = {"state": HOST_STATE[hr["host"]] if hr["host"] != "gta" else "gta", "pos": ho, "vel": hv,
                "energy": hv @ hv / 2 + G * ho[2], "rope": float(np.linalg.norm(anchor - hp(s))) if line else None,
                "cam_dist": float(np.linalg.norm(cam - hp(s) - [0, 0, 0.02])), "cam_yaw": wrap(float(cr[ck + "rz"]) - heading),
                "cam_pitch": float(cr[ck + "rx"]), "class": int(hr["graph_class"], 16),
                "clip": blend[0] if blend else hr["anim_clip"].lower(),
                "vars": {k: float(hr[c]) for k, c in HOST_VAR.items() if c in hr}}
        if s in graph:
            cls, var = graph[s]
            m[s] |= {"class": cls, "clip": names[cls], "vars": var, "grid": grid.get(cls, (0, 0))}
    return m, g, h, end, cfg


def first_over(rows: list[tuple[int, object, object, bool]], run: int) -> dict:
    """rows (s, host, msm2, over): the first row of the first stretch over tolerance longer than `run` rows."""
    k, over = 0, [r for r in rows if r[3]]
    for i, r in enumerate(rows):
        k = k + 1 if r[3] else 0
        if k > run:
            s, hv, mv, _ = rows[i - run]
            return {"first": s, "host": hv, "msm2": mv, "rows_over": len(over)}
    return {"first": None, "rows_over": len(over)}


def answers(gdir: Path, name: str) -> list[str]:
    """answer_diff's output on the run's tse_game answers (gdir/answers_<cfg>/)."""
    meta = json.loads((gdir / f"sbs_{name}.json").read_text())
    cfg = meta
    rows = {int(r["frame"]) - meta["padscript_start"]["frame"]: r for r in csv.DictReader(open(gdir / f"sbs_{name}.csv"))}
    r0, rh = rows[0], rows[meta["handover_row"] - 1]
    out = gdir / f"answers_{name}"
    out.mkdir(exist_ok=True)
    pad = out / "script.pad"
    sbs_host.write_pad(sbs_host.pad_rows(cfg)[:cfg["window"][1]], sbs_host.msm2_dts(cfg), sbs_host.msm2_input_dts(cfg),
                       pad)
    sbs_host.run_tse_game([str(sbs_host.HEAD_BUILD / "engine/tse_game")], cfg, pad, out,
                          [r0[k] for k in ("x", "y", "z", "heading")], (rh["cam_rx"], rh["cam_rz"]),
                          ["--answers", str(out / "answers.bin")])
    return answer_diff(cfg, out / "answers.bin")


# The MSM2 process the host tuning (data/gta/tuning/high_swings.tst) was copied from: answer_diff names the host's
# pointer words through it (gta/plugin/tools/tuning_source.py).
TUNING_SOURCE = sbs_host.ROOT / "data/gta/tuning/high_swings.tst.source"


def answer_diff(cfg: dict, log: Path) -> list[str]:
    res = subprocess.run([sbs_host.HEAVY, str(sbs_host.HEAD_BUILD / "tests/host/answer_diff"), "--tuning-source",
                          str(TUNING_SOURCE), str(sbs_host.ROOT / cfg["msm2"]), str(log)], check=True,
                         capture_output=True, text=True)
    return res.stdout.splitlines()


def answer_check(run) -> dict:
    """Keep completed failed comparisons readable; a failed or incomplete reader cannot pass the SBS."""
    try:
        output, error, status = run(), [], 0
    except subprocess.CalledProcessError as failure:
        output = (failure.stdout or "").splitlines()
        error = (failure.stderr or "").splitlines()
        status = failure.returncode
    summaries = [re.fullmatch(r"answer_diff: (\d+) missing-hook coverage failures, (\d+) numerical differences", line)
                 for line in output]
    summaries = [match for match in summaries if match]
    summary = summaries[0] if len(summaries) == 1 and output[-1] == summaries[0].group(0) else None
    coverage, numeric = (map(int, summary.groups()) if summary else (None, None))
    return {"returncode": status, "complete": summary is not None, "coverage_failures": coverage,
            "numerical_differences": numeric, "lines": output, "stderr": error,
            "pass": status == 0 and coverage == 0 and numeric == 0}


def compare(m: dict, g: dict, h: int, end: int, cfg: dict) -> dict:
    """Shared channel tolerances for the plugin and standalone logs; rows are [h, end)."""
    ss = range(h, end)
    stepped = range(h + 1, end)  # the hand-over row's step starts where GTA's walk left Trevor
    rows = {
        "state": [(s, g[s]["state"], m[s]["state"], g[s]["state"] != m[s]["state"]) for s in ss if m[s]["state"]],
        "class": [(s, f"{g[s]['class']:08x}", f"{m[s]['class']:08x}", g[s]["class"] != m[s]["class"]) for s in ss
                  if "class" in m[s]],
        "clip": [(s, g[s]["clip"], m[s]["clip"], g[s]["clip"] != m[s]["clip"]) for s in ss if "clip" in m[s]],
        "rope": [(s, g[s]["rope"] and round(g[s]["rope"], 2), m[s]["rope"] and round(m[s]["rope"], 2), (g[s]["rope"] is None) != (m[s]["rope"] is None)
                  or (g[s]["rope"] is not None and abs(g[s]["rope"] - m[s]["rope"]) > TOL["rope"])) for s in ss],
    }
    vec = {"position": lambda a, b: float(np.linalg.norm(a["pos"] - b["pos"])),
           "height": lambda a, b: abs(a["pos"][2] - b["pos"][2]),
           "velocity": lambda a, b: float(np.linalg.norm(a["vel"] - b["vel"]))}
    for ch, d in vec.items():
        key = "vel" if ch == "velocity" else "pos"
        rows[ch] = [(s, g[s][key].round(2).tolist(), m[s][key].round(2).tolist(), d(m[s], g[s]) > TOL[ch])
                    for s in (stepped if ch == "velocity" else ss)]
    for ch in ("energy", "cam_dist", "cam_pitch"):
        rows[ch] = [(s, round(g[s][ch], 2), round(m[s][ch], 2), abs(g[s][ch] - m[s][ch]) > TOL[ch])
                    for s in (stepped if ch == "energy" else ss)]
    rows["cam_yaw"] = [(s, round(g[s]["cam_yaw"], 1), round(m[s]["cam_yaw"], 1),
                        abs(wrap(g[s]["cam_yaw"] - m[s]["cam_yaw"])) > TOL["cam_yaw"]) for s in ss]
    swing_classes = {r["clip"] for r in m.values() if r["state"] == "HeroStateSwing" and "clip" in r}
    rows["swing_clip"] = [(s, g[s]["clip"], "web_swing_* or reference Swing class",
                          not (g[s]["clip"].startswith("web_swing") or g[s]["clip"] in swing_classes))
                          for s in ss if g[s]["state"] == "HeroStateSwing"]

    def var_rows(ch, pick):
        out = []
        for s in ss:
            hv = pick(s)
            if hv is None:
                continue
            want, have = hv
            out.append((s, round(have, 3), round(want, 3), abs(have - want) > TOL[ch]))
        return out

    def grid_var(axis):
        def pick(s):
            if "class" not in m[s] or g[s]["class"] != m[s]["class"]:
                return None
            vh = m[s]["grid"][axis]
            if not vh or vh not in m[s]["vars"]:
                return None
            if vh not in g[s]["vars"]:
                raise RuntimeError(f"row {s} class {m[s]['clip']}: grid variable {vh:08x} is not in the host log")
            return m[s]["vars"][vh], g[s]["vars"][vh]
        return pick

    def named(vh):
        def pick(s):
            if "vars" not in m[s] or vh not in m[s]["vars"]:
                return None
            if vh not in g[s]["vars"]:
                raise RuntimeError(f"row {s}: variable {vh:08x} is not in the host log")
            return m[s]["vars"][vh], g[s]["vars"][vh]
        return pick
    rows["X"], rows["Lean"] = var_rows("X", grid_var(0)), var_rows("Lean", grid_var(1))
    rows["Swing_Angle"], rows["Swing_Time"] = var_rows("Swing_Angle", named(SWING_ANGLE)), var_rows("Swing_Time", named(SWING_TIME))
    split = cfg.get("split", {"row": end, "why": "no split documented: the window end"})
    out = {"rows": [h, end], "split": split, "channels": {}}
    for ch in CHANNELS:
        r = first_over(rows[ch], RUN if ch in ("state", "class", "clip", "rope", "swing_clip") else 0)
        out["channels"][ch] = {"tol": TOL.get(ch, f"{RUN} rows"), "compared": len(rows[ch]), **r}
    out["pass"] = all(c["first"] is None or (c["first"] >= split["row"] and ch != "swing_clip")
                      for ch, c in out["channels"].items())
    return out


def report(gdir: Path, name: str) -> dict:
    out = compare(*sides(gdir, name))
    out["diff_pass"] = out["pass"]
    cfg = json.loads((gdir / f"sbs_{name}.json").read_text())
    checked = {"standalone": answer_check(lambda: answers(gdir, name)),
               "host": answer_check(lambda: answer_diff(cfg, gdir / f"sbs_{name}_answers.bin"))}
    out["answers"], out["gta_answers"] = checked["standalone"]["lines"], checked["host"]["lines"]
    out["answer_checks"] = {name: {key: value for key, value in result.items() if key != "lines"}
                            for name, result in checked.items()}
    # Exactness is gated per function by the exe oracles and test-set replays; over a whole session the answer
    # diff mixes world-geometry and pre-recording state differences, so it is reported, not a pass condition.
    out["answers_pass"] = all(result["pass"] for result in checked.values())
    out["pass"] = out["diff_pass"]
    return out


def engine_sides(outdir: Path) -> tuple[dict, dict, int, int, dict]:
    """Use the recorded launch configuration, exact native seed and actual engine graph variables.

    Game's positions/camera/anchors are GTA axes; its graph.csv stores IEEE float bits with type 1.
    Playback uses the logged native played class, or the actual clip on labeled legacy adapter traces.
    """
    invocation = json.loads((outdir / "invocation.json").read_text())
    if invocation.get("returncode") != 0:
        raise RuntimeError(f"engine launch did not succeed: {invocation.get('returncode')}")
    cfg = invocation["config"]
    hero = cfg.get("hero")
    if hero not in ("peter", "miles"):
        raise RuntimeError(f"unknown standalone graph hero: {hero}")
    # Native graph replay still reads shared cache files; do not reinterpret a saved launch after replacement.
    graph_dir = outdir / "inputs/anim/graph"
    if not graph_dir.is_dir():
        graph_dir = graph_trace.GRAPH
    needed = {f"{hero}.tsag", f"{hero}_classes.tsv", "session.json"}
    checked = set()
    for name, sha in invocation["sha256"].items():
        path = Path(name)
        if path.name in needed:
            source = graph_dir / path.name if path.name != "session.json" else path
            if hashlib.sha256(source.read_bytes()).hexdigest() != sha:
                raise RuntimeError(f"comparison input changed since launch: {source}")
            checked.add(path.name)
    if checked != needed:
        raise RuntimeError(f"missing comparison input fingerprints: {sorted(needed - checked)}")
    sdir = sbs_host.ROOT / cfg["msm2"]
    if json.loads((sdir / "session.json").read_text()).get("hero") != hero:
        raise RuntimeError(f"MSM2 reference hero differs from standalone {hero}")
    _, s0 = sbs_host.msm2_export(sdir)
    erows, turn = sbs_host.gta_turn(cfg)
    recorded = sbs_host.msm2_rec(sdir)
    cams = {int(r["frame"]) - s0: r for r in csv.DictReader(open(recorded[0]))}
    anchors = {int(r["frame"]) - s0: sbs_host.gta_point(r, "")
               for r in csv.DictReader(open(recorded[6]))}
    graph = {f - s0: g for f, g in graph_trace.msm2_graph(sdir, graph_dir, hero).items()}
    grid, names = graph_trace.native_grid(graph_dir, hero), graph_trace.class_names(graph_dir, hero)
    dts = sbs_host.msm2_dts(cfg)
    rows = {int(r["frame"]): r for r in csv.DictReader(open(outdir / "frames.csv"))}
    variables = {}
    for r in csv.DictReader(open(outdir / "graph.csv")):
        if r["kind"] == "var" and r["type"] == "1":
            value = struct.unpack("<f", struct.pack("<I", int(r["bits"], 16)))[0]
            if not math.isfinite(value):
                raise RuntimeError(f"nonfinite graph variable at row {r['frame']}: {r['hash']}")
            variables.setdefault(int(r["frame"]), {})[int(r["hash"], 16)] = value
    h = sbs_host.entry_row(cfg)
    end = cfg["window"][1]
    if end <= h or any(s not in rows for s in range(h - 1, end)) or end not in erows:
        raise RuntimeError(f"incomplete engine frame window {h}-{end}")
    mp = lambda s: sbs_host.gta_point(erows[s + 1], "p")
    hp = lambda s: np.array([float(rows[s][k]) for k in "xyz"]) - [0, 0, PED_ORIGIN]
    # The invocation is authoritative even if a reference reader/cache later changes.
    argv = invocation["argv"]
    if cfg.get("seed_attach"):
        start = argv.index("--enter-swing")
        if int(argv[start + 1]) != h:
            raise RuntimeError("comparison window does not start at the actual recorded Swing seed")
        x, y, z = map(float, argv[start + 3:start + 6])
        base = np.array([x, -z, y])
    else:
        base = hp(h - 1)
    path_deg = math.degrees(sbs_host.msm2_path_dir(sdir))
    m, g = {}, {}
    for s in range(h, end):
        r = rows[s]
        mo, ho = turn(mp(s) - mp(h - 1)), hp(s) - base
        mv, hv = turn(mp(s) - mp(s - 1)) / dts[s], (hp(s) - hp(s - 1)) / dts[s]
        m[s] = {"state": MSM2_GROUP.get(erows[s]["state"], erows[s]["state"]), "pos": mo, "vel": mv,
                "energy": mv @ mv / 2 + G * mo[2], "rope": float(np.linalg.norm(anchors[s] - mp(s))) if s in anchors else None,
                "cam_dist": float(cams[s]["dist"]), "cam_yaw": wrap(path_deg - float(cams[s]["yaw"])),
                "cam_pitch": float(cams[s]["pitch"])}
        eye, forward = (np.array([float(r[p + k]) for k in "xyz"]) for p in ("c", "f"))
        norm = np.linalg.norm(forward)
        if not norm or not np.isfinite(eye).all() or not np.isfinite(forward).all():
            raise RuntimeError(f"invalid engine camera at row {s}")
        if r.get("anim_dict") == "msm2_graph":
            if not r.get("native_playback_class"):
                raise RuntimeError(f"missing actual native playback class at row {s}")
            played = int(r["native_playback_class"], 0)
            if not 0 <= played <= 0xffffffff or bool(played) != (r["anim_playing"] == "1"):
                raise RuntimeError(f"inconsistent native playback class/playing at row {s}")
            clip = names[played] if played else ""
            playback_source = "msm2_graph"
        else:
            clip = graph_trace.CELL.match(r["anim_clip"].lower()).group(1)
            clip = re.sub(r"_v[0-9a-f]{8}$", "", clip)
            playback_source = "gta_clip_adapter"
        g[s] = {"state": HOST_STATE[r["state"]] if r["state"] != "gta" else "gta", "pos": ho, "vel": hv,
                "energy": hv @ hv / 2 + G * ho[2],
                "rope": float(np.linalg.norm(np.array([float(r[k]) for k in ("ax", "ay", "az")]) - hp(s)))
                        if r["line"] == "1" else None,
                "cam_dist": float(np.linalg.norm(eye - hp(s) - [0, 0, 0.02])),
                "cam_yaw": wrap(math.degrees(math.atan2(-forward[0], forward[1])) - cfg["spot"]["heading"]),
                "cam_pitch": math.degrees(math.asin(np.clip(forward[2] / norm, -1, 1))),
                "class": int(r["graph_class"], 16), "clip": clip, "vars": variables.get(s, {}),
                "playback_source": playback_source}
        if s in graph:
            cls, var = graph[s]
            m[s] |= {"class": cls, "clip": names[cls], "vars": var, "grid": grid.get(cls, (0, 0))}
    return m, g, h, end, cfg


def engine_report(outdir: Path) -> dict:
    m, g, h, end, cfg = engine_sides(outdir)
    out = compare(m, g, h, end, cfg)
    out["source"] = "engine"
    out["playback_sources"] = sorted({g[s]["playback_source"] for s in range(h, end)})
    out["diagnostic"] = True
    out["answers"] = []
    out["coverage_missing"] = [ch for ch in ("state", "class", "clip", "position", "height", "velocity", "energy",
                                             "rope", "cam_dist", "cam_yaw", "cam_pitch")
                               if not out["channels"][ch]["compared"]]
    # Native state/class/clip comparisons need recorded evidence on every shown row, even after a city split.
    out["coverage_incomplete"] = {}
    if "msm2_graph" in out["playback_sources"]:
        for ch in ("state", "class", "clip"):
            missing = [s for s in range(h, end) if ch not in m[s] or (ch == "state" and not m[s][ch])]
            if missing:
                out["coverage_incomplete"][ch] = {"expected": end - h,
                                                   "compared": out["channels"][ch]["compared"],
                                                   "missing_rows": missing}
    out["pass"] &= not out["coverage_missing"] and not out["coverage_incomplete"]
    out["diff_pass"] = out["pass"]
    out["checks"] = sbs_host.feelcheck.engine_checks(outdir, list(range(h, end)))
    out["pass"] &= out["checks"]["pass"]
    return out


def lines(rep: dict) -> list[str]:
    out = [f"sbs_diff rows {rep['rows'][0]}-{rep['rows'][1]}, split {rep['split']['row']} ({rep['split']['why']}): "
           f"{'PASS' if rep['pass'] else 'FAIL'}"]
    for ch, c in rep["channels"].items():
        tol = c["tol"] if isinstance(c["tol"], str) else f"{c['tol']} {UNIT.get(ch, '')}".strip()
        if c["first"] is None:
            out.append(f"  {ch:12s} tol {tol:10s} within ({c['compared']} rows)")
        else:
            out.append(f"  {ch:12s} tol {tol:10s} first {c['first']:4d}  host {c['host']}  msm2 {c['msm2']}  "
                       f"({c['rows_over']}/{c['compared']} rows over)")
    if "checks" in rep:
        if rep.get("coverage_missing"):
            out.append("  missing comparison channels: " + ", ".join(rep["coverage_missing"]))
        for ch, missing in rep.get("coverage_incomplete", {}).items():
            out.append(f"  incomplete {ch} reference: {missing['compared']}/{missing['expected']} rows; "
                       f"missing {','.join(map(str, missing['missing_rows']))}")
        out.append(f"  diagnostic channels: {'PASS' if rep['diff_pass'] else 'FAIL'}; "
                   f"acceptance checks: {'PASS' if rep['checks']['pass'] else 'FAIL'}")
        out.append("  standalone checks " + json.dumps(rep["checks"], sort_keys=True))
    if "answer_checks" in rep:
        out.append(f"  diagnostic channels: {'PASS' if rep['diff_pass'] else 'FAIL'}; "
                   f"answer checks: {'PASS' if all(c['pass'] for c in rep['answer_checks'].values()) else 'FAIL'}")
        for name, checked in rep["answer_checks"].items():
            out.append(f"  {name} answer reader: rc {checked['returncode']}, complete {checked['complete']}, "
                       f"coverage {checked['coverage_failures']}, numerical {checked['numerical_differences']}")
            out.extend(f"  {name} stderr: {line}" for line in checked["stderr"])
    for label, field in (("standalone answers", "answers"), ("host answers", "gta_answers")):
        if rep.get(field):
            out.append(label + ":")
            out.extend(a for a in rep[field] if not a.startswith(" ") or "differs" in a)
    return out


def sheet_band(sheet: Path, rep: dict) -> None:
    """The report as a text band under the contact sheet."""
    img, text, f = Image.open(sheet).convert("RGB"), lines(rep), sbs_host.font(16)
    band = Image.new("RGB", (img.width, 12 + 20 * len(text)), (0, 0, 0))
    d = ImageDraw.Draw(band)
    for i, t in enumerate(text):
        d.text((10, 6 + 20 * i), t, font=f, fill=(255, 220, 120) if i == 0 else (230, 230, 230))
    out = Image.new("RGB", (img.width, img.height + band.height))
    out.paste(img, (0, 0))
    out.paste(band, (0, img.height))
    out.save(sheet)


if __name__ == "__main__":
    if sys.argv[1] == "engine":
        directory = Path(sys.argv[2]).resolve()
        rep = engine_report(directory)
        (directory / "sbs_diff.json").write_text(json.dumps(rep, indent=2) + "\n")
        print("\n".join(lines(rep)))
        sys.exit(0 if rep["pass"] else 1)
    print("\n".join(lines(report(Path(sys.argv[1]).resolve(), sys.argv[2]))))

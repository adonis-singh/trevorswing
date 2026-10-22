#!/usr/bin/env python3
"""What a ped does when Trevor web-strikes it (Triangle tapped), for many ped models and situations in one session
(session.py [--attach] --owner X pedreact_check.py CASE...).

A CASE is MODEL[/TYPE][/SITUATION][/DIST][/FACING]: TYPE GET_PED_TYPE's number (4 civmale, 5 civfemale, 6 cop, 26 mission = the harness's default), SITUATION
one of stand, walk_away, walk_across, wander, scenario, FACING face (towards Trevor: aware by line of sight) or back. Defaults: 26/stand/10/face.
Per case: the ped is spawned DIST metres ahead, Trevor taps Y 0.1 s, the ped and the bot host are watched for --seconds. One line per case, then the verdict:
  OK        the ped played a MSM2 reaction clip (enemy column) and was dead or down within --late seconds of the reaction's first frame
  NO-REACT  the hero struck (or the ped died) and the bot host never drove the ped with a clip
  STANDS    the ped was driven by the bot host (taken) but no clip played on it for more than --stand frames in a row, or it died more than --late s after the
            last frame of a clip (the user, 2026-10-22: the ped stood, and a second later fell over with no feedback)
  ALIVE     nothing killed it
Writes pedreact_<n>.csv (the plugin's per-frame log of each case) to $TS_SESSION_DIR and pedreact.tsv (the lines).
"""
import argparse
import csv
import math
import os
import shutil
import sys
import time
from pathlib import Path

import gtactl as g

PHASES = ["Waiting", "Synced", "KnockUp", "HitReact", "Done", "Ragdoll", "Managed", "Carried", "Tense"]
STATUS = ("enemy_starts", "enemy_joins", "enemy_misses", "enemy_unreacted", "enemy_ragdolls", "enemy_replays")


def counters() -> dict[str, int]:
    st = g.parse(g.send("swing"))
    return {k: int(st.get(k, 0)) for k in STATUS}


def host_idle() -> None:
    for _ in range(60):
        if " state=idle " in g.send("swing") + " ":
            return
        time.sleep(0.5)
    raise RuntimeError("pedreact_check: the host did not take Trevor back")


def run_case(n: int, spec: str, a, out: Path) -> dict:
    parts = (spec.split("/") + [""] * 5)[:5]
    model = parts[0]
    ptype = int(parts[1] or 26)
    situation = parts[2] or "stand"
    dist = float(parts[3] or 10)
    facing = parts[4] or "face"
    g.send("maxwanted 0")
    for row in g.send("peds 60").split(";"):
        if row.split(":")[0].isdigit():
            g.send(f"delete {row.split(':')[0]}")
    g.send(f"tp {a.at.replace('/', ' ')} {a.heading}", 60)
    g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    host_idle()
    time.sleep(1.0)
    st = g.parse(g.send("state"))
    x, y, z = map(float, st["pos"].split(","))
    h = math.radians(float(st["heading"]))
    fx, fy = -math.sin(h), math.cos(h)
    px, py = x + fx * dist, y + fy * dist
    ped = int(g.parse(g.send(f"spawn_ped {model} {px:.2f} {py:.2f} {z:.2f} {(float(st['heading']) + (180 if facing == 'face' else 0)) % 360:.1f} {ptype}", 60))["ped"])
    time.sleep(0.5)
    if situation == "walk_away":
        g.send(f"native TASK_GO_STRAIGHT_TO_COORD v i:{ped} f:{px + fx * 40:.2f} f:{py + fy * 40:.2f} f:{z:.2f} f:1.0 i:60000 f:0 f:0")
    elif situation == "walk_across":
        g.send(f"native TASK_GO_STRAIGHT_TO_COORD v i:{ped} f:{px - fy * 40:.2f} f:{py + fx * 40:.2f} f:{z:.2f} f:1.0 i:60000 f:0 f:0")
    elif situation == "wander":
        g.send(f"native TASK_WANDER_STANDARD v i:{ped} f:10.0 i:0")
    elif situation == "scenario":
        g.send(f"native TASK_START_SCENARIO_IN_PLACE v i:{ped} s:WORLD_HUMAN_SMOKING i:0 b:1")
    elif situation != "stand":
        raise SystemExit(f"unknown situation {situation}")
    time.sleep(a.settle)
    watch0 = g.parse(g.send(f"pedwatch {ped}"))
    before = counters()
    g.send("log combat")
    t0 = time.time()
    g.send("pad buttons=Y")
    time.sleep(0.1)
    g.send("pad off")
    press = g.parse(g.send(f"pedwatch {ped}"))
    polls = []
    while time.time() - t0 < a.seconds:
        w = g.parse(g.send(f"pedwatch {ped}"))
        polls.append(w)
        time.sleep(0.03)
    g.send("log off")
    after = counters()
    rows = list(csv.DictReader(open(g.CTL / "combat.csv")))
    shutil.copy(g.CTL / "combat.csv", out / f"pedreact_{n}.csv")
    pf = int(press["frame"])
    # the ped's fate by frame
    dead_frame = next((int(w["frame"]) for w in polls if w["dead"] == "1"), None)
    ragdoll_frame = next((int(w["frame"]) for w in polls if w["ragdoll"] == "1"), None)
    # the bot host's rows
    taken, clip_frames, gap, longest_gap, last_clip_frame, first_clip_frame = None, 0, 0, 0, None, None
    clips = []
    hero = []
    notplay = 0
    for r in rows:
        fr = int(r["frame"])
        if fr < pf - 1:
            continue
        if not hero or hero[-1][1] != r["host"]:
            hero.append((fr - pf, r["host"]))
        cell = r.get("enemy", "")
        info = None
        for part in cell.split(";"):
            f = part.split(":")
            if len(f) >= 6 and f[0] == str(ped):
                sent_gta = f[-1].split("/") if "/" in f[-1] else ["-1", "-1"]
                info = (int(f[1]), f[2], float(sent_gta[0]), float(sent_gta[1]))
        if info is None:
            if taken is not None and last_clip_frame is not None:
                gap += 1
            continue
        if taken is None:
            taken = fr - pf
        phase, clip, sent, gta = info
        playing = clip not in ("", "-") and gta >= 0.0
        if clip not in ("", "-") and gta < 0.0:
            notplay += 1
        if playing:
            clip_frames += 1
            if first_clip_frame is None:
                first_clip_frame = fr - pf
            last_clip_frame = fr - pf
            if not clips or clips[-1][1] != clip:
                clips.append((fr - pf, clip))
            longest_gap = max(longest_gap, gap)
            gap = 0
        else:
            gap += 1
    dead_rel = None if dead_frame is None else dead_frame - pf
    fps = 60.0
    if dead_rel is not None and last_clip_frame is not None:
        quiet = (dead_rel - last_clip_frame) / fps
    else:
        quiet = None
    if dead_rel is None and ragdoll_frame is None:
        verdict = "ALIVE"
    elif first_clip_frame is None:
        verdict = "NO-REACT"
    elif quiet is not None and quiet > a.late:
        verdict = "STANDS"
    else:
        verdict = "OK"
    delta = {k: after[k] - before[k] for k in STATUS}
    line = {
        "case": spec, "verdict": verdict, "taken_f": taken, "clip_f": first_clip_frame, "dead_f": dead_rel, "ragdoll_f": ragdoll_frame - pf if ragdoll_frame else None,
        "quiet_s": None if quiet is None else round(quiet, 2), "clips": ",".join(f"{f}:{c}" for f, c in clips[:4]), "clip_notplaying": notplay,
        "hero": " ".join(f"{f}:{s}" for f, s in hero[:6]), "d": " ".join(f"{k.split('_',1)[1]}={v}" for k, v in delta.items() if v),
        "type": watch0.get("type"), "model": watch0.get("model"), "health0": watch0.get("health"),
    }
    g.send(f"delete {ped}")
    return line


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("cases", nargs="+")
    ap.add_argument("--at", default="195.0/-933.0/30.7")
    ap.add_argument("--heading", type=float, default=150.0)
    ap.add_argument("--seconds", type=float, default=7.0)
    ap.add_argument("--settle", type=float, default=1.0, help="seconds between the spawn's task and the press")
    ap.add_argument("--late", type=float, default=0.7, help="seconds a ped may lie between its last clip frame and its death")
    a = ap.parse_args()
    out = Path(os.environ["TS_SESSION_DIR"])
    g.send("play 1")
    g.send("god 1")
    g.send("one_hit 1")
    g.send("hud 0")
    lines = []
    for n, spec in enumerate(a.cases):
        try:
            ln = run_case(n, spec, a, out)
        except Exception as e:  # a case that fails to run is a line, not the end of the sweep
            ln = {"case": spec, "verdict": f"ERROR {e}"}
        lines.append(ln)
        print(" | ".join(f"{k}={v}" for k, v in ln.items() if v not in (None, "")), flush=True)
    with open(out / "pedreact.tsv", "w") as f:
        keys = sorted({k for ln in lines for k in ln})
        w = csv.DictWriter(f, keys, delimiter="\t")
        w.writeheader()
        w.writerows(lines)
    counts: dict[str, int] = {}
    for ln in lines:
        counts[ln["verdict"]] = counts.get(ln["verdict"], 0) + 1
    print("verdicts:", counts)
    sys.exit(0 if all(ln["verdict"] == "OK" for ln in lines) else 1)


if __name__ == "__main__":
    main()

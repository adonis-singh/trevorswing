#!/usr/bin/env python3
"""What a ped does when Trevor web-strikes it (Triangle tapped), for many ped models and situations in one session
(session.py [--attach] --owner X pedreact_check.py CASE...).

A CASE is MODEL[/TYPE][/SITUATION][/DIST][/FACING][/EXTRA]: TYPE GET_PED_TYPE's number (4 civmale, 5 civfemale, 6 cop, 26 mission = the harness's default), SITUATION
one of stand, walk_away, walk_across, wander, scenario, flee, cower, then EXTRA bystanders beside it, FACING face (towards Trevor: aware by line of sight) or back. Defaults: 26/stand/10/face.
Per case: the ped is spawned DIST metres ahead, Trevor taps Y 0.1 s, the ped and the bot host are watched for --seconds. One line per case, then the verdict:
  OK        the ped played a MSM2 reaction clip (enemy column) and was dead or down within --late seconds of the reaction's first frame
  NO-REACT  the hero struck (or the ped died) and the bot host never drove the ped with a clip
  STANDS    the ped was driven by the bot host (taken) but no clip played on it for more than --stand frames in a row, or it died more than --late s after the
            last frame of a clip (the user, 2026-10-22: the ped stood, and a second later fell over with no feedback)
  INVISIBLE the clip plays (OK by the numbers) but the ped's hands and head never move against his pelvis by --min-motion metres (combat_pedbones.csv)
  STAGGERS  the ped plays a reaction but stays on his feet (head over his pelvis) for more than --stagger seconds before he goes down: MSM2's knock back stagger of a ped the hit has killed
  ALIVE     nothing killed it
Writes pedreact_<n>.csv (the plugin's per-frame log of each case) to $TS_SESSION_DIR and pedreact.tsv (the lines).
"""
import argparse
import csv
import math
import os
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

import gtactl as g

HARNESS = Path(__file__).resolve().parent

PHASES = ["Waiting", "Synced", "KnockUp", "HitReact", "Done", "Ragdoll", "Managed", "Carried", "Tense"]
STATUS = ("enemy_starts", "enemy_joins", "enemy_misses", "enemy_unreacted", "enemy_ragdolls", "enemy_replays", "enemy_responses")


def counters() -> dict[str, int]:
    st = g.parse(g.send("swing"))
    return {k: int(st.get(k, 0)) for k in STATUS}


def host_idle() -> None:
    for _ in range(60):
        if " state=idle " in g.send("swing") + " ":
            return
        time.sleep(0.5)
    raise RuntimeError("pedreact_check: the host did not take Trevor back")


def start_video(path: Path) -> subprocess.Popen:
    gs = subprocess.run([str(HARNESS / "gta.sh"), "pid"], check=True, capture_output=True, text=True).stdout.strip()
    cap = subprocess.Popen([sys.executable, str(HARNESS.parent.parent / "harness/capture.py"), gs, str(path), str(path.with_suffix(".frames.csv"))],
                           stdout=subprocess.PIPE, text=True)
    if cap.stdout.readline().strip() != "capturing":
        raise RuntimeError("pedreact_check: the video capture did not start")
    return cap


def upright_frames(path: Path) -> dict[int, tuple[int, int]]:
    """Per ped the bot host drove (combat_pedbones.csv): the first and last frame in which his head is more than 0.45 m above his pelvis (he stands or staggers on his feet)
    after the first row; (-1, -1) when he never does. A ped kicked down is not upright again, one that staggers for seconds is (the user, 2026-10-22)."""
    out: dict[int, tuple[int, int]] = {}
    for r in csv.DictReader(open(path)):
        ped = int(r["ped"])
        if float(r["head_z"]) - float(r["pelvis_z"]) > 0.45:
            a, _ = out.get(ped, (int(r["frame"]), 0))
            out[ped] = (a, int(r["frame"]))
    return out


def pose_motion(path: Path) -> dict[int, float]:
    """Per ped the bot host drove (combat_pedbones.csv: the bones' world places each frame of the first bot): the largest move of a hand or forearm relative to the pelvis from the
    first row. A reaction that shows moves them by metres; a ped that stands in his pose while the clip is 'playing' by centimetres."""
    rows = list(csv.DictReader(open(path)))
    out: dict[int, float] = {}
    first: dict[int, dict] = {}
    for r in rows:
        ped = int(r["ped"])
        rel = {}
        for b in ("r_fore", "r_hand", "l_fore", "l_hand", "head"):
            rel[b] = tuple(float(r[f"{b}_{a}"]) - float(r[f"pelvis_{a}"]) for a in "xyz")
        base = first.setdefault(ped, rel)
        d = max(math.dist(rel[b], base[b]) for b in rel)
        out[ped] = max(out.get(ped, 0.0), d)
    return out


def pick_ambient(x: float, y: float, h: float, lo: float, hi: float):
    """The ambient ped (not spawned by this script) nearest to Trevor inside a 50 degree cone ahead, lo..hi metres away: (handle, distance) or None."""
    fx, fy = -math.sin(h), math.cos(h)
    best = None
    for row in g.send("peds 60").split(";"):
        f = row.split(":")
        if len(f) < 3 or not f[0].isdigit():
            continue
        px, py, _ = map(float, f[2].split(","))
        d = math.hypot(px - x, py - y)
        if not lo <= d <= hi or ((px - x) * fx + (py - y) * fy) / max(d, 0.01) < 0.64:
            continue
        w = g.parse(g.send(f"pedwatch {f[0]}"))
        if w.get("dead") == "1" or w.get("ragdoll") == "1" or w.get("type") == "28":  # type 28: animals
            continue
        if best is None or d < best[1]:
            best = (int(f[0]), d)
    return best


def run_ambient(n: int, spec: str, a, out: Path) -> list[dict]:
    """AMBIENT[/LO/HI]: the crowd's own ped nearest ahead in LO..HI metres (default 6..20), left as it is (its walk, its scenario, its own model)."""
    parts = (spec.split("/") + [""] * 3)[:3]
    lo, hi = float(parts[1] or 6), float(parts[2] or 20)
    g.send("maxwanted 0")
    ped = None
    for attempt in range(a.tries):
        # Trevor goes to a spot of the crowd and turns to the ped that is nearest ahead of him
        spot = a.spots[(n + attempt) % len(a.spots)].replace("/", " ")
        g.send(f"tp {spot} 0", 60)
        host_idle()
        time.sleep(1.0)
        st = g.parse(g.send("state"))
        x, y, _ = map(float, st["pos"].split(","))
        crowd = [r.split(":") for r in g.send("peds 40").split(";") if r.split(":")[0].isdigit()]
        if not crowd:
            continue
        target = min(crowd, key=lambda f: math.hypot(float(f[2].split(",")[0]) - x, float(f[2].split(",")[1]) - y))
        tx, ty, _ = map(float, target[2].split(","))
        head = (math.degrees(math.atan2(-(tx - x), ty - y)) + 360) % 360
        g.send(f"tp {x:.2f} {y:.2f} {st['pos'].split(',')[2]} {head:.1f}", 60)
        g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
        host_idle()
        time.sleep(0.6)
        st = g.parse(g.send("state"))
        x, y, _ = map(float, st["pos"].split(","))
        found = pick_ambient(x, y, math.radians(float(st["heading"])), lo, hi)
        if found:
            ped, dist = found
            break
    if ped is None:
        return [{"case": spec, "verdict": "ERROR no ambient ped ahead"}]
    crowd = [int(r.split(":")[0]) for r in g.send("peds 70").split(";") if r.split(":")[0].isdigit()]
    return press_and_watch(n, spec, a, out, crowd, f"ambient target-candidate d={dist:.1f}")


def run_case(n: int, spec: str, a, out: Path) -> list[dict]:
    if spec.startswith("ambient"):
        return run_ambient(n, spec, a, out)
    parts = (spec.split("/") + [""] * 6)[:6]
    extra = int(parts[5] or 0)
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
    elif situation == "flee":
        g.send(f"native TASK_SMART_FLEE_PED v i:{ped} i:{g.send('native PLAYER_PED_ID i')} f:200.0 i:-1 b:0 b:0")
    elif situation == "cower":
        g.send(f"native TASK_COWER v i:{ped} i:30000")
    elif situation == "wander":
        g.send(f"native TASK_WANDER_STANDARD v i:{ped} f:10.0 i:0")
    elif situation == "scenario":
        g.send(f"native TASK_START_SCENARIO_IN_PLACE v i:{ped} s:WORLD_HUMAN_SMOKING i:0 b:1")
    elif situation != "stand":
        raise SystemExit(f"unknown situation {situation}")
    others = []
    for i in range(extra):  # bystanders beside the target
        o = int(g.parse(g.send(f"spawn_ped {model} {px - fy * (1.2 + 0.8 * i):.2f} {py + fx * (1.2 + 0.8 * i):.2f} {z:.2f} {float(st['heading']) % 360:.1f} {ptype}", 60))["ped"])
        if a.wander_extras:
            g.send(f"native TASK_WANDER_STANDARD v i:{o} f:10.0 i:0")
        others.append(o)
    time.sleep(a.settle)
    lines = press_and_watch(n, spec, a, out, [ped] + others, "")
    for p in [ped] + others:
        g.send(f"delete {p}")
    return lines


def press_and_watch(n: int, spec: str, a, out: Path, watch: list[int], note: str) -> list[dict]:
    """Taps Y and watches the peds in `watch` for --seconds. One line per ped the bot host drove; when it drove none, one line saying what died."""
    w0 = g.parse(g.send("pedwatch " + " ".join(map(str, watch))))
    models = {}
    for p in watch:
        models[p] = g.parse(g.send(f"pedwatch {p}"))
    before = counters()
    cap = start_video(out / f"pedreact_{n}.mkv") if a.video else None
    g.send("log combat")
    t0 = time.time()
    if a.jump:  # the air strike: jump (A), then Triangle this many seconds later
        g.send("pad buttons=A")
        time.sleep(0.12)
        g.send("pad off")
        time.sleep(a.jump)
    g.send("pad buttons=Y")
    time.sleep(0.1)
    g.send("pad off")
    press = g.parse(g.send("pedwatch " + " ".join(map(str, watch))))
    pf = int(press["frame"])
    for _ in range(a.taps - 1):  # the next tap, at whoever is next (the user taps again while the hero is still in the last move)
        time.sleep(a.tap_gap)
        g.send("pad buttons=Y")
        time.sleep(0.1)
        g.send("pad off")
    fate: dict[int, dict] = {p: {} for p in watch}
    while time.time() - t0 < a.seconds:
        w = g.parse(g.send("pedwatch " + " ".join(map(str, watch))))
        fr = int(w["frame"])
        for cell in w["all"].split(";"):
            p, health, dead, ragdoll = (int(v) for v in cell.split(":"))
            f = fate[p]
            if health == -1:  # the entity is gone (the population culled the ambient ped): IS_PED_DEAD_OR_DYING answers 1 for a handle that is not there
                f.setdefault("gone", fr - pf)
                continue
            if dead and "dead" not in f:
                f["dead"] = fr - pf
            if ragdoll and "ragdoll" not in f:
                f["ragdoll"] = fr - pf
            if health < int(models[p]["health"]) and "hurt" not in f:
                f["hurt"] = fr - pf
        time.sleep(0.03)
    g.send("log off")
    if cap:
        cap.send_signal(signal.SIGINT)
        cap.wait(timeout=30)
    after = counters()
    rows = list(csv.DictReader(open(g.CTL / "combat.csv")))
    shutil.copy(g.CTL / "combat.csv", out / f"pedreact_{n}.csv")
    shutil.copy(g.CTL / "combat_pedbones.csv", out / f"pedreact_{n}_pedbones.csv")
    moved = pose_motion(g.CTL / "combat_pedbones.csv")
    upright = upright_frames(g.CTL / "combat_pedbones.csv")
    delta = " ".join(f"{k.split('_', 1)[1]}={after[k] - before[k]}" for k in STATUS if after[k] - before[k])
    hero = []
    for r in rows:
        fr = int(r["frame"])
        if fr >= pf - 1 and (not hero or hero[-1][1] != r["host"]):
            hero.append((fr - pf, r["host"]))
    herostr = " ".join(f"{f}:{s}" for f, s in hero[:6])

    def bot_info(ped: int):
        out_rows = []
        for r in rows:
            fr = int(r["frame"])
            if fr < pf - 1:
                continue
            for part in r.get("enemy", "").split(";"):
                f = part.split(":")
                if len(f) >= 6 and f[0] == str(ped):
                    sent_gta = f[-1].split("/") if "/" in f[-1] else ["-1", "-1"]
                    out_rows.append((fr - pf, int(f[1]), f[2], float(sent_gta[1])))
        return out_rows

    lines = []
    for ped in watch:
        bot = bot_info(ped)
        f = fate[ped]
        if int(models[ped]["health"]) <= 0 or (not bot and "dead" not in f):  # corpses of earlier runs are no case
            continue
        taken = bot[0][0] if bot else None
        clips, first_clip, last_clip, notplay = [], None, None, 0
        for fr, phase, clip, gta in bot:
            if clip in ("", "-"):
                continue
            if gta < 0.0:
                notplay += 1
                continue
            first_clip = fr if first_clip is None else first_clip
            last_clip = fr
            if not clips or clips[-1][1] != clip:
                clips.append((fr, clip))
        dead = f.get("dead")
        quiet = None if dead is None or last_clip is None else (dead - last_clip) / 60.0
        if dead is None and "ragdoll" not in f:
            verdict = "ALIVE"
        elif not bot:
            verdict = "DIED-UNDRIVEN"
        elif first_clip is None:
            verdict = "NO-REACT"
        elif quiet is not None and quiet > a.late:
            verdict = "STANDS"
        else:
            verdict = "OK"
        m = models[ped]
        pm = moved.get(ped)
        if verdict == "OK" and pm is not None and pm < a.min_motion:
            verdict = "INVISIBLE"
        # seconds the ped is on his feet from the clip's first frame to the last frame he is upright before he goes down
        up = upright.get(ped)
        upright_s = None
        if up is not None and first_clip is not None:
            upright_s = round((up[1] - pf - first_clip) / 60.0, 2)
        if verdict == "OK" and upright_s is not None and upright_s > a.stagger:
            verdict = "STAGGERS"
        lines.append({"upright_s": upright_s, "pose_move_m": None if pm is None else round(pm, 2), "case": spec, "ped": ped, "verdict": verdict, "taken_f": taken, "clip_f": first_clip, "dead_f": dead, "ragdoll_f": f.get("ragdoll"), "hurt_f": f.get("hurt"),
                      "quiet_s": None if quiet is None else round(quiet, 2), "clips": ",".join(f"{fr}:{c}" for fr, c in clips[:4]), "clip_notplaying": notplay,
                      "hero": herostr, "d": delta, "type": m.get("type"), "model": m.get("model"), "health0": m.get("health"), "note": note})
    if not lines:
        lines.append({"case": spec, "verdict": "NO-TARGET", "hero": herostr, "d": delta, "note": note})
    return lines


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("cases", nargs="+")
    ap.add_argument("--at", default="195.0/-933.0/30.7")
    ap.add_argument("--heading", type=float, default=150.0)
    ap.add_argument("--seconds", type=float, default=7.0)
    ap.add_argument("--settle", type=float, default=1.0, help="seconds between the spawn's task and the press")
    ap.add_argument("--taps", type=int, default=1, help="Y taps, --tap-gap seconds apart (the first starts the clock)")
    ap.add_argument("--tap-gap", type=float, default=1.0)
    ap.add_argument("--wander-extras", action="store_true", help="the bystanders wander instead of standing")
    ap.add_argument("--jump", type=float, default=0.0, help="tap A, then Y this many seconds later (the strike from the air)")
    ap.add_argument("--video", action="store_true", help="record each case (pedreact_N.mkv)")
    ap.add_argument("--tries", type=int, default=4, help="ambient: spots tried per case before giving up")
    ap.add_argument("--spots", default="195.0/-933.0/30.7,160.0/-985.0/30.1,230.0/-930.0/29.0,175.0/-880.0/31.0", help="ambient: where Trevor goes (X/Y/Z, comma separated)")
    ap.add_argument("--min-motion", type=float, default=0.25, help="metres a hand, forearm or the head must move against the pelvis during the reaction, else INVISIBLE (a clip that plays on no body)")
    ap.add_argument("--stagger", type=float, default=1.2, help="seconds a hit ped may stay on his feet after the reaction's first frame, else STAGGERS (the user, 2026-10-22: he stood, then fell over)")
    ap.add_argument("--late", type=float, default=0.7, help="seconds a ped may lie between its last clip frame and its death")
    a = ap.parse_args()
    a.spots = a.spots.split(",")
    out = Path(os.environ["TS_SESSION_DIR"])
    g.send("play 1")
    g.send("god 1")
    g.send("one_hit 1")
    g.send("hud 0")
    lines = []
    for n, spec in enumerate(a.cases):
        try:
            got = run_case(n, spec, a, out)
        except Exception as e:  # a case that fails to run is a line, not the end of the sweep
            got = [{"case": spec, "verdict": f"ERROR {e}"}]
        for ln in got:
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

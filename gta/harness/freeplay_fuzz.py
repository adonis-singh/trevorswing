#!/usr/bin/env python3
"""Free-play crash sweep: random but plausible pad scripts through the ported traversal, to find every way live input
can throw.

  freeplay_fuzz.py offline <tse_game> <out dir> [--count N] [--seed S] [--frames F] [--jobs J]
      each script runs in tse_game (the same msm2host traversal, collision cache, volumes and anim graph as the GTA
      plugin, without GTA) from one of STARTS; a run that throws or aborts is a finding. Writes <out>/pads/*.pad,
      <out>/findings.json (per finding: script, start, frame, state, message, the last 3 s of pad rows) and prints the
      findings grouped by message.
  freeplay_fuzz.py gta <out dir> [--count N] [--seed S] [--frames F]
      the same scripts in a booted GTA (GTA_INSTANCE, the caller holds the lock and has booted with boot.py) with
      `play 1`, so a throw hands back to GTA and is reported as `evt fatal_handback`; every one is a finding, as is
      the game ending and a hosted fall handed to GTA with nothing under it (last_exit below_all).
  Every script with a finding keeps its run in <out>/runs/<seed>_<start> (offline: tse_game's output and stderr.txt;
      gta: the plugin's fuzz_<seed>*.csv logs and ctl.txt, the ctl output of the script); findings.json names it ("run").
  --start NAME: every script from that start (reproduces a finding: --seed S --count 1 --start NAME).
  --world: the whole map (data/engine/cache_host_world, the world volumes) from WORLD_STARTS (hills, beaches and sea,
      the Alamo Sea shore, Paleto, the rivers) instead of downtown's STARTS.

Both modes also report hangs (kind "hang"): a hosted state other than REST that keeps the ped within HANG_M of one
point, with no state change, for more than HANG_S while the pad is idle (no button, trigger or left stick), like the
pole-top pivot_dismount that held Trevor until swing_exit (docs/log/claude-pivot.md). Scripts let go of the pad for
3.5-5.5 s at random so every state gets the chance to end on its own. And loops (kind "stuck"): hosted states, any of
them and whatever the pad, that keep the ped within STUCK_M of one point for more than STUCK_S (the jump_land / jump
loop at 267,-719 and the FIB facade's wall run / zip / swing jump loop, docs/log/claude-worldbugs.md).
"""
import argparse
import concurrent.futures
import csv
import json
import os
import random
import re
import shutil
import subprocess
import sys
import time
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
F = 32767
HANG_S = 3.0
HANG_M = 0.05
STUCK_S = 20.0
STUCK_M = 6.0
# Hosted states MSM2 holds without input: a point perch, the wall crawl and, since the hero on foot is always hosted
# (AGENTS.md Phase 1), standing idle. "gta" is GTA's own control.
REST = {"gta", "beam_idle", "wall_crawl", "idle"}
# x, y, z, heading: street level, a plaza, rooftops (ground z from GTA) and mid-air above downtown.
STARTS = {
    "legion": (195.0, -933.0, 30.7, 150.0),
    "mazebank_plaza": (-66.0, -802.0, 44.2, 330.0),
    "mazebank_roof": (-75.0, -819.0, 326.2, 0.0),
    "air_pillbox": (120.0, -880.0, 180.0, 250.0),
    "air_integrity": (130.0, -640.0, 262.0, 160.0),
    "air_alta": (-260.0, -720.0, 120.0, 90.0),
    "air_low_strawberry": (60.0, -1100.0, 60.0, 0.0),
}
# The whole map (--world): ground z from tse_ray on cache_host_world plus the ped origin's 1 m.
WORLD_STARTS = {
    # facing the 62 deg rock slope of wm-hang2 travel 4 from the flat ground below it (tse_game's stand-in ped falls
    # through ground steeper than 60 deg, so no start on the slope itself)
    "hills_rockface": (-485.2, 304.0, 83.3, 0.0),
    "air_hills_west": (-480.0, 400.0, 160.0, 0.0),
    "vinewood_hill": (700.0, 1200.0, 327.7, 0.0),
    "beach_vespucci": (-1500.0, -1200.0, 2.4, 240.0),  # facing the sea
    "air_sea_lsia": (-1816.0, -2540.0, 60.0, 180.0),
    "air_delperro_pier": (-1700.0, -1100.0, 40.0, 230.0),
    "alamo_shore": (2000.0, 3700.0, 33.3, 0.0),
    "air_alamo": (1900.0, 3860.0, 60.0, 0.0),
    "paleto": (-150.0, 6400.0, 31.6, 45.0),
    "air_paleto": (-200.0, 6350.0, 80.0, 45.0),
    "air_ls_river": (800.0, -470.0, 60.0, 180.0),
    "air_zancudo_river": (-1450.0, 2300.0, 50.0, 0.0),
    "loop_267": (267.0, -719.0, 81.7, 0.0),
    # 7 m in front of the FIB tower's north face, facing it (the old 119.7,-726.1,236.0 is inside the tower: on v_fib01's
    # floor at 233.95 under its slab at 236.55, the interior collision imported since)
    "air_fib_facade": (122.0, -716.0, 240.0, 160.0),
}


def stick(r: random.Random) -> tuple[int, int]:
    k = r.random()
    if k < 0.45:
        return 0, F
    if k < 0.55:
        return 0, 0
    if k < 0.8:
        return r.choice([(F, 0), (-F, 0), (0, -F), (F, F), (-F, F), (F, -F), (-F, -F)])
    return r.randint(-F, F), r.randint(-F, F)


def script(seed: int, frames: int) -> list[str]:
    """Moves a player makes, at random: A jump taps and holds (charge), RT swings, swing jumps, LT (slingshot / aim), A
    zips in the air, LT+RT point zips with an A launch, B dodges, X/Y melee, LS dive, RS, LB/RB, Back, the D-pad, with
    random stick directions and camera turns, and bursts of unrelated buttons on single frames."""
    r = random.Random(seed)
    rows: list[str] = []
    n = 0

    def hold(k: int, btn: str = "-", lt: int = 0, rt: int = 0, st: tuple[int, int] | None = None, cam: tuple[int, int] = (0, 0)) -> None:
        nonlocal n
        lx, ly = st if st is not None else stick(r)
        rows.append(f"{k} {btn} {lt} {rt} {lx} {ly} {cam[0]} {cam[1]}")
        n += k

    def cam() -> tuple[int, int]:
        return (r.choice([F, -F, F // 2, -F // 2]), r.choice([0, 0, F // 2, -F // 2])) if r.random() < 0.3 else (0, 0)

    hold(r.randint(5, 30), st=(0, 0))
    while n < frames:
        st = stick(r)
        m = r.random()
        if r.random() < 0.06:
            hold(r.randint(210, 330), st=(0, 0))  # let go of the pad
        elif m < 0.14:
            hold(r.randint(2, 10), "A", st=st)
            hold(r.randint(5, 40), st=st)
        elif m < 0.36:
            hold(r.randint(3, 200), rt=255, st=st, cam=cam())
            if r.random() < 0.5:
                hold(r.randint(2, 8), "A", rt=255, st=st)
            hold(r.randint(2, 30), st=st)
        elif m < 0.44:
            hold(r.randint(5, 90), "A", st=st)  # charge jump
            hold(r.randint(5, 30), st=st)
        elif m < 0.52:
            hold(r.randint(5, 60), lt=255, st=st, cam=cam())  # slingshot / aim
            if r.random() < 0.5:
                hold(r.randint(2, 8), "A", lt=255, st=st)
            hold(r.randint(2, 20), st=st)
        elif m < 0.62:
            hold(r.randint(2, 25), lt=255, rt=255, st=st, cam=cam())  # point zip
            hold(r.randint(5, 50), st=st)
            if r.random() < 0.7:
                hold(r.randint(2, 8), "A", st=st)
                hold(r.randint(5, 40), st=st)
        elif m < 0.70:
            hold(r.randint(2, 8), "B", st=st)
            hold(r.randint(3, 25), st=st)
        elif m < 0.78:
            for _ in range(r.randint(1, 4)):
                hold(r.randint(2, 6), r.choice(["X", "Y"]), st=st)
                hold(r.randint(2, 12), st=st)
        elif m < 0.82:
            hold(r.randint(2, 20), "LS", st=st)
            hold(r.randint(5, 60), st=st)
        elif m < 0.86:
            hold(r.randint(2, 10), r.choice(["BACK", "RS", "LB", "RB", "UP", "DOWN", "LEFT", "RIGHT", "LB+RB", "X+A", "Y+B", "A+B", "X+Y"]),
                 lt=r.choice([0, 0, 255]), rt=r.choice([0, 0, 255]), st=st)
            hold(r.randint(2, 20), st=st)
        elif m < 0.90:
            # mash: a different chord every frame
            for _ in range(r.randint(4, 30)):
                b = "+".join(sorted(set(r.sample(["A", "B", "X", "Y", "LS", "RB", "LB"], r.randint(1, 3))))) if r.random() < 0.7 else "-"
                hold(1, b, lt=r.choice([0, 255, r.randint(0, 255)]), rt=r.choice([0, 255, r.randint(0, 255)]), st=st)
        else:
            hold(r.randint(10, 150), st=st, cam=cam())  # run / fall / wall run / crawl on the stick alone
    return rows


def expand(rows: list[str]) -> list[str]:
    out = []
    for row in rows:
        k, rest = row.split(" ", 1)
        out += [rest] * int(k)
    return out


def write_pad(path: Path, seed: int, frames: int) -> list[str]:
    rows = script(seed, frames)
    path.write_text(f"# freeplay_fuzz.py seed {seed}\n# frames buttons lt rt lx ly rx ry\n" + "\n".join(rows) + "\n")
    return rows


def history(rows: list[str], frame: int, back: int = 180) -> list[str]:
    """Run-length rows of the `back` frames up to `frame`."""
    ex = expand(rows)[max(0, frame - back):frame + 1]
    out: list[list] = []
    for e in ex:
        if out and out[-1][1] == e:
            out[-1][0] += 1
        else:
            out.append([1, e])
    return [f"{k} {e}" for k, e in out]


def idle(pad: str) -> bool:
    """An expanded pad row (buttons lt rt lx ly rx ry) with no button, trigger or left stick; the camera may turn."""
    b, lt, rt, lx, ly = pad.split()[:5]
    return b == "-" and lt == rt == lx == ly == "0"


def hangs(frames: list[tuple[int, float, str, float, float, float, bool]]) -> list[dict]:
    """Spans of (frame, time s, state, x, y, z, pad idle) rows longer than HANG_S in one hosted non-REST state, with
    the pad idle and the ped within HANG_M of the span's first position."""
    out = []
    i = 0
    while i < len(frames):
        f0, t0, s0, x0, y0, z0, idle0 = frames[i]
        j = i
        while (j + 1 < len(frames) and frames[j + 1][2] == s0 and frames[j + 1][6] and idle0
               and ((frames[j + 1][3] - x0) ** 2 + (frames[j + 1][4] - y0) ** 2 + (frames[j + 1][5] - z0) ** 2) ** 0.5 <= HANG_M):
            j += 1
        if s0 not in REST and idle0 and frames[j][1] - t0 > HANG_S:
            out.append({"frame": f0, "state": s0, "seconds": round(frames[j][1] - t0, 2), "pos": [x0, y0, z0],
                        "message": f"hang: {s0} holds the ped still for {frames[j][1] - t0:.1f} s with the pad idle"})
        i = j + 1
    return out


def stuck(frames: list[tuple[int, float, str, float, float, float, bool]]) -> list[dict]:
    """Spans longer than STUCK_S of hosted (not "gta") frames within STUCK_M of the span's first position, any states
    and any pad."""
    out = []
    i = 0
    while i < len(frames):
        f0, t0, s0, x0, y0, z0, _ = frames[i]
        j = i
        while (j + 1 < len(frames) and frames[j + 1][2] != "gta" and s0 != "gta"
               and ((frames[j + 1][3] - x0) ** 2 + (frames[j + 1][4] - y0) ** 2 + (frames[j + 1][5] - z0) ** 2) ** 0.5 <= STUCK_M):
            j += 1
        if s0 != "gta" and frames[j][1] - t0 > STUCK_S:
            states = sorted({fr[2] for fr in frames[i:j + 1]})
            out.append({"frame": f0, "state": s0, "seconds": round(frames[j][1] - t0, 2), "pos": [x0, y0, z0],
                        "message": f"stuck: {'/'.join(states)} keep the ped within {STUCK_M} m for {frames[j][1] - t0:.1f} s"})
        i = j + 1
    return out


def key(msg: str) -> str:
    """A message without its numbers, hashes and addresses, to group findings."""
    return re.sub(r"\b(0x)?[0-9a-fA-F]{6,}\b|-?\d+(\.\d+)?(e-?\d+)?", "#", msg)[:200]


def run_offline(tse_game: str, out: Path, seed: int, start: str, frames: int, world: bool) -> dict | None:
    pad = out / "pads" / f"{seed}_{start}.pad"
    rows = write_pad(pad, seed, frames)
    run = out / "runs" / f"{seed}_{start}"
    x, y, z, h = (WORLD_STARTS if world else STARTS)[start]
    cache, volumes = (("data/engine/cache_host_world", "data/gta/volumes/gta_swing_volumes_world.tsvol") if world else
                      ("data/engine/cache", "data/gta/volumes/gta_swing_volumes_v1.tsvol"))
    p = subprocess.run([str(Path(tse_game).resolve()), cache, "data/engine/ipl_active.txt", volumes,
                        str(pad), str(run), str(x), str(y), str(z), str(h), "--gta", str(Path.home() / "Games/GTAV"),
                        "--msm2", str(Path.home() / "Games/MSM2"), "--tuning", "data/gta/tuning/high_swings.tst",
                        "--anim-graph", "data/anim/graph", "--hero", "peter", "--cond", "1200_EXTRASUNNY",
                        "--camera", "0", str(h)], cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                       stderr=subprocess.PIPE, text=True, timeout=600)
    pads = expand(rows)
    with open(run / "frames.csv") as fh:
        table = list(csv.DictReader(fh))
    if p.returncode != 0:
        table = table[:-1]  # an aborted tse_game leaves its last row cut off (11000-11063 offline2: x "-")
    frames = [(int(r["frame"]), int(r["frame"]) / 60.0, r["state"], float(r["x"]), float(r["y"]), float(r["z"]),
               int(r["frame"]) >= len(pads) or idle(pads[int(r["frame"])])) for r in table]
    found = [{"script": str(pad), "seed": seed, "start": start, "kind": "hang", "exit": p.returncode,
              "pad_history": history(rows, h["frame"]), **h} for h in hangs(frames)]
    found += [{"script": str(pad), "seed": seed, "start": start, "kind": "stuck", "exit": p.returncode,
               "pad_history": history(rows, s["frame"]), **s} for s in stuck(frames)]
    # A run with a finding keeps its tse_game output (frames.csv ...) and stderr in <out>/runs/<seed>_<start>.
    if p.returncode == 0 and not found:
        subprocess.run(["rm", "-rf", str(run)])
        return found
    (run / "stderr.txt").write_text(p.stderr)
    for f in found:
        f["run"] = str(run)
    if p.returncode == 0:
        return found
    err = [l for l in p.stderr.splitlines() if not l.startswith(("MSM2 component", "renderer:"))]
    m = next((re.match(r"throw frame=(\d+) host=(\S+) state=(\S+) what=(.*)", l) for l in err if l.startswith("throw frame=")), None)
    if m:
        frame, state, msg = int(m[1]), m[3], m[4]
    else:
        frame, state, msg = -1, "?", " | ".join(err[-3:]) or f"exit {p.returncode}"
    return found + [{"script": str(pad), "seed": seed, "start": start, "frame": frame, "state": state, "kind": "throw",
                     "message": msg, "exit": p.returncode, "run": str(run),
                     "pad_history": history(rows, frame) if frame >= 0 else []}]


def offline(a: argparse.Namespace) -> None:
    out = Path(a.out).resolve()
    (out / "pads").mkdir(parents=True, exist_ok=True)
    (out / "runs").mkdir(exist_ok=True)
    starts = [a.start] if a.start else list(WORLD_STARTS if a.world else STARTS)
    jobs = [(a.seed + i, starts[i % len(starts)]) for i in range(a.count)]
    findings = []
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        for found in ex.map(lambda j: run_offline(a.tse_game, out, j[0], j[1], a.frames, a.world), jobs):
            for f in found:
                findings.append(f)
                print(f"{f['seed']} {f['start']} frame {f['frame']} {f['kind']} state {f['state']}: {f['message'][:160]}", flush=True)
    (out / "findings.json").write_text(json.dumps(findings, indent=1) + "\n")
    throws = {f["seed"] for f in findings if f["kind"] == "throw"}
    hung = {f["seed"] for f in findings if f["kind"] in ("hang", "stuck")}
    groups = Counter(key(f["message"]) for f in findings)
    print(f"\n{len(throws)} of {a.count} scripts ended in a throw or abort, {len(hung)} had a hang; {len(groups)} distinct messages")
    for k, c in groups.most_common():
        states = Counter(f["state"] for f in findings if key(f["message"]) == k)
        print(f"{c:4d}  {k}   states {dict(states)}")


def gta(a: argparse.Namespace) -> None:
    sys.path.insert(0, str(ROOT / "gta/harness"))
    import gtactl
    import gtalock
    out = Path(a.out).resolve()
    (out / "pads").mkdir(parents=True, exist_ok=True)
    ctl_out = gtalock.CTL / "out.txt"
    gtactl.send("play 1")
    findings = []
    spots = WORLD_STARTS if a.world else STARTS
    names = [a.start] if a.start else [s for s in spots if not s.startswith("air_")] + [s for s in spots if s.startswith("air_")]
    for i in range(a.count):
        seed, start = a.seed + i, names[i % len(names)]
        pad = out / "pads" / f"{seed}_{start}.pad"
        rows = write_pad(pad, seed, a.frames)
        x, y, z, h = spots[start]
        if "active=1" in gtactl.send("swing 1"):
            gtactl.send("swing_exit")
        try:
            gtactl.send(f"tp {x} {y} {z} {h}", 60)
        except gtactl.GtaError as e:  # the world did not load around the spot (qafuzz1 12014: Trevor at a hospital respawn)
            findings.append({"script": str(pad), "seed": seed, "start": start, "frame": -1, "state": "gta",
                             "kind": "tp failed", "message": str(e)[:300], "pad_history": []})
            print(f"{seed} {start}: tp failed: {str(e)[:160]}", flush=True)
            continue
        gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
        gtactl.send("native SET_ENTITY_HEALTH v i:%s i:200 i:0" % gtactl.send("native PLAYER_PED_ID i"))
        mark = ctl_out.stat().st_size
        before = len(findings)
        gtactl.send(f"log fuzz_{seed}")
        try:
            reply = gtactl.send(f"padscript {pad}", a.frames / 20 + 60)
            gtactl.send("log off")
        except Exception as e:  # the game ended or stopped answering
            reply = f"no reply: {e}"
        new = ctl_out.read_bytes()[mark:].decode(errors="replace")
        start_frame = next((int(m[1]) for m in re.finditer(r"padscript_start frame=(\d+)", new)), None)
        for line in new.splitlines():
            m = re.search(r"evt (fatal_handback|fatal fault|fatal|fault_outside)\b(.*)", line)
            if not m:
                continue
            fm = re.search(r"frame=(\d+)", m[2])
            frame = int(fm[1]) - start_frame if fm and start_frame is not None else -1
            sm = re.search(r"state=(\S+)", m[2])
            f = {"script": str(pad), "seed": seed, "start": start, "frame": frame,
                 "state": sm[1] if sm else "?", "kind": m[1], "message": m[2].strip(),
                 "pad_history": history(rows, frame) if frame >= 0 else []}
            findings.append(f)
            print(f"{seed} {start} frame {frame} {m[1]}: {m[2].strip()[:200]}", flush=True)
        if "no reply" not in reply:
            with open(gtalock.CTL / f"fuzz_{seed}.csv") as fh:
                table = list(csv.DictReader(fh))
            frames = [(int(r["frame"]), float(r["game_ms"]) / 1000.0, r["host"], float(r["x"]), float(r["y"]),
                       float(r["z"]), r["buttons"] == "0" and float(r["lt"]) == float(r["rt"]) == float(r["lx"]) == float(r["ly"]) == 0.0)
                      for r in table]
            # A hosted fall with nothing under it hands the ped to GTA (msm2host BelowAll): a finding, as the fatal was.
            for r0, r1 in zip(table, table[1:]):
                if r1["last_exit"] == "below_all" and r0["last_exit"] != "below_all":
                    frame = int(r1["frame"]) - start_frame
                    f = {"script": str(pad), "seed": seed, "start": start, "frame": frame, "state": r0["host"],
                         "kind": "below_all", "message": f"hosted {r0['host']} below all geometry at {float(r0['x']):.1f} "
                         f"{float(r0['y']):.1f} {float(r0['z']):.1f}: GTA took the ped", "pad_history": history(rows, frame)}
                    findings.append(f)
                    print(f"{seed} {start} frame {frame} below_all: {f['message']}", flush=True)
            for kind, h in [("hang", h) for h in hangs(frames)] + [("stuck", s) for s in stuck(frames)]:
                frame = h["frame"] - start_frame
                findings.append({"script": str(pad), "seed": seed, "start": start, "kind": kind,
                                 "pad_history": history(rows, frame), **h, "frame": frame})
                print(f"{seed} {start} frame {frame} {h['message']}", flush=True)
        if "no reply" in reply:
            findings.append({"script": str(pad), "seed": seed, "start": start, "frame": -1, "state": "?",
                             "kind": "game ended", "message": reply, "pad_history": []})
        # A script with a finding keeps its logs (fuzz_<seed>*.csv, answers) and its slice of the ctl output in
        # <out>/runs/<seed>_<start>; the others are deleted.
        logs = [*gtalock.CTL.glob(f"fuzz_{seed}_*"), *gtalock.CTL.glob(f"fuzz_{seed}.csv")]
        if len(findings) > before:
            run = out / "runs" / f"{seed}_{start}"
            run.mkdir(parents=True, exist_ok=True)
            (run / "ctl.txt").write_text(new)
            for path in logs:
                shutil.move(path, run / path.name)
            for f in findings[before:]:
                f["run"] = str(run)
        else:
            for path in logs:
                path.unlink()
        (out / "findings.json").write_text(json.dumps(findings, indent=1) + "\n")
        if "no reply" in reply:
            break
        print(f"{seed} {start}: {reply[:120]} | {gtactl.send('swing')[:160]}", flush=True)
    (out / "findings.json").write_text(json.dumps(findings, indent=1) + "\n")
    groups = Counter(f["kind"] + " " + key(re.sub(r"frame=\d+", "", f["message"])) for f in findings)
    print(f"\n{len(findings)} findings in {a.count} scripts; {len(groups)} distinct")
    for k, c in groups.most_common():
        print(f"{c:4d}  {k}")


def main() -> None:
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="mode", required=True)
    o = sub.add_parser("offline")
    o.add_argument("tse_game")
    g = sub.add_parser("gta")
    for s in (o, g):
        s.add_argument("out")
        s.add_argument("--count", type=int, default=200)
        s.add_argument("--seed", type=int, default=1)
        s.add_argument("--frames", type=int, default=1800)
        s.add_argument("--world", action="store_true")
        s.add_argument("--start", help="every script from this start (a finding's seed and start, to reproduce it)")
    o.add_argument("--jobs", type=int, default=8)
    a = ap.parse_args()
    offline(a) if a.mode == "offline" else gta(a)


if __name__ == "__main__":
    main()

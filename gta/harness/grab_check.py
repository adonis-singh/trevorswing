#!/usr/bin/env python3
"""The web grab (Triangle held at a person or a vehicle) as a session script: its reach, the grab in the air and a helicopter high above
(session.py [--attach] --owner X grab_check.py MODE [options]); docs/log/claude-grab.md.

  reach   --kind ped|car --dists 20,30,45,60,70 [--deg 0,20] [--press hold|tap]
          for each distance (and angle off Trevor's heading, to his right), a standing ped (or a frozen car) is put there on open ground, Y is pressed and the hero's
          states are read from the csv: whether the grab took (web_whip), the strike (web_rush_to_melee / traversal_strike_flight) or nothing.
  air     --height 10,20,40 --kind ped|car [--dist D]
          Trevor is put H metres up, falls (the host takes the fall on a short RT), Y is held at a ped/car on the ground D metres ahead (default H, 50 for 40):
          prints his height row by row through web_whip.
  heli    --up 30,60,100 --ahead 60 [--side 0] [--model maverick] [--video] [--sound]
          a helicopter with a pilot hovers --up m above the ground --ahead m ahead (--side to his right); Y is held (the right stick turns the camera up with --look).

Prints one line per trial; the per-frame csv of each trial is kept in $TS_SESSION_DIR (trial_NN.csv, trial_NN_world.csv).
--video: the game's video (capture.py), --sound: with the game's sound; per trial, for air and heli.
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

import audio
import gtactl as g

HARNESS = Path(__file__).resolve().parent
SDIR = Path(os.environ.get("TS_SESSION_DIR", HARNESS.parent.parent / "data/scratch/claude-grab/session"))
SDIR.mkdir(parents=True, exist_ok=True)
HOSTED_AUDIO_LAG_US = -25_000  # combat_check.py: the hosted sounds sit this far before their csv rows

# Open ground to try, (x, y, z, heading): Los Santos airport. A candidate is accepted when a chest-high ray 90 m ahead finds nothing.
SPOTS = [(-1450.0, -2860.0, 13.95, 60.0), (-1750.0, -2830.0, 13.95, 240.0), (-1150.0, -3150.0, 13.95, 150.0), (1050.0, 3050.0, 40.0, 100.0)]


def native(name: str, ret: str, *args: str) -> str:
    return g.send(f"native {name} {ret} " + " ".join(args))


def fwd(h: float) -> tuple[float, float]:
    """GTA heading (degrees, counter-clockwise from +y) to a forward vector."""
    r = math.radians(h)
    return -math.sin(r), math.cos(r)


def right(h: float) -> tuple[float, float]:
    r = math.radians(h)
    return math.cos(r), math.sin(r)


def ground(x: float, y: float, z: float) -> float:
    r = g.parse(g.send(f"ray {x:.2f} {y:.2f} {z + 60:.2f} {x:.2f} {y:.2f} {z - 60:.2f}"))
    return float(r["pos"].split(",")[2]) if r.get("hit") == "1" else z


def clear_scene() -> None:
    for row in g.send("peds 120").split(";"):
        if row.split(":")[0].isdigit():
            g.send(f"delete {row.split(':')[0]}")
    for row in g.send("vehicles 150").split(";"):
        if row.split(":")[0].isdigit():
            g.send(f"delete {row.split(':')[0]}")


def host_idle(timeout: float = 40.0) -> bool:
    end = time.time() + timeout
    while time.time() < end:
        if " state=idle " in g.send("swing") + " ":
            return True
        time.sleep(0.4)
    return False


def open_spot() -> tuple[float, float, float, float]:
    """The first of SPOTS with nothing at chest height 90 m ahead (the camera behind him sees it all). GRABCHECK_SPOT=x,y,z,heading takes that place with no such test (a street, to see the camera held in by a wall)."""
    if os.environ.get("GRABCHECK_SPOT"):
        x, y, z, h = (float(v) for v in os.environ["GRABCHECK_SPOT"].split(","))
        g.send(f"tp {x} {y} {z + 1} {h}", 90)
        time.sleep(3.0)
        px, py, pz = (float(v) for v in g.parse(g.send("state"))["pos"].split(","))
        return px, py, pz - 1.0, h
    for x, y, z, h in SPOTS:
        g.send(f"tp {x} {y} {z + 1} {h}", 90)
        time.sleep(3.0)
        st = g.parse(g.send("state"))
        px, py, pz = (float(v) for v in st["pos"].split(","))
        fx, fy = fwd(h)
        r = g.parse(g.send(f"ray {px:.2f} {py:.2f} {pz + 0.5:.2f} {px + fx * 90:.2f} {py + fy * 90:.2f} {pz + 0.5:.2f}"))
        if r.get("hit") != "1":
            return px, py, pz - 1.0, h
        print(f"spot {x},{y}: blocked at {r['pos']}")
    raise RuntimeError("grab_check: no open spot")


def place(spot: tuple[float, float, float, float], extra_z: float = 0.0) -> tuple[float, float, float, float]:
    x, y, z, h = spot
    g.send(f"tp {x:.2f} {y:.2f} {z + 1 + extra_z:.2f} {h}", 90)
    g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    return x, y, z, h


def spawn_ped(x: float, y: float, z: float, h: float) -> int:
    ped = int(g.parse(g.send(f"spawn_ped a_m_y_skater_01 {x:.2f} {y:.2f} {z + 0.5:.2f} {h:.1f}", 60))["ped"])
    g.send(f"native TASK_STAND_STILL v i:{ped} i:60000")
    return ped


def spawn_car(x: float, y: float, z: float, h: float) -> int:
    veh = int(g.parse(g.send(f"spawn_vehicle sultan {x:.2f} {y:.2f} {z + 0.5:.2f} {h:.1f}", 60))["vehicle"])
    time.sleep(0.8)
    g.send(f"native FREEZE_ENTITY_POSITION v i:{veh} b:1")
    return veh


def read_csv(name: str) -> list[dict]:
    return list(csv.DictReader(open(g.CTL / name)))


def states(rows: list[dict]) -> str:
    out: list[list] = []
    for r in rows:
        if not out or out[-1][0] != r["host"]:
            out.append([r["host"], 0])
        out[-1][1] += 1
    return " ".join(f"{s}:{n}" for s, n in out)


def keep(trial: int) -> int:
    """Copies the csvs of the trial just run to trial_NN*.csv (NN counts on from the session's last, so chained scripts do not overwrite each other); returns NN."""
    trial = 1 + max([int(p.name[6:8]) for p in SDIR.glob("trial_[0-9][0-9].csv")] + [0])
    for src, dst in (("combat.csv", f"trial_{trial:02d}.csv"), ("combat_world.csv", f"trial_{trial:02d}_world.csv"), ("combat_webs.csv", f"trial_{trial:02d}_webs.csv"),
                     ("combat_pedbones.csv", f"trial_{trial:02d}_pedbones.csv")):
        if (g.CTL / src).exists():
            shutil.copy(g.CTL / src, SDIR / dst)
    return trial


def hands_report() -> str:
    """The air throw's lines against his hands (docs/log/claude-airhands.md; MSM2's two-handed throw has a line from each hand): per hand, the distance of the nearest live line's
    near end (combat_webs.csv near_*) to that hand's bone (the pedbones csv's h_r_hand / h_l_hand, logged through the carry), median and worst over the frames; and the pull: the
    carried ped's pelvis against his, the frames from the first logged one to within 2 m, the peak step and the last three steps (m a frame). FAIL when a hand has no line within 0.15 m."""
    import statistics

    pb = {int(r["frame"]): r for r in read_csv("combat_pedbones.csv")}
    webs: dict[int, list[dict]] = {}
    for r in read_csv("combat_webs.csv"):
        webs.setdefault(int(r["frame"]), []).append(r)

    def at(r: dict, n: str) -> tuple[float, float, float]:
        return float(r[n + "_x"]), float(r[n + "_y"]), float(r[n + "_z"])

    out, bad = [], False
    for side, bone in (("right", "h_r_hand"), ("left", "h_l_hand")):
        d = [min(math.dist((float(w["near_x"]), float(w["near_y"]), float(w["near_z"])), at(r, bone)) for w in webs[f]) for f, r in pb.items() if f in webs]
        if not d:
            out.append(f"{side} hand: no line")
            bad = True
            continue
        bad |= statistics.median(d) > 0.15
        out.append(f"{side} hand: nearest line {statistics.median(d):.3f} m median, {max(d):.3f} worst over {len(d)} frames")
    fr = sorted(pb)
    ped = [at(pb[f], "pelvis") for f in fr]
    dist = [math.dist(ped[i], at(pb[f], "h_pelvis")) for i, f in enumerate(fr)]
    end = next((i for i, v in enumerate(dist) if v < 2.0), len(dist) - 1)
    steps = [math.dist(ped[i], ped[i - 1]) for i in range(1, end + 1)]
    if steps:
        out.append(f"pull: {end} frames from {dist[0]:.1f} m to within 2 m, peak step {max(steps):.2f} m at frame {steps.index(max(steps)) + 1}, last three {', '.join(f'{v:.2f}' for v in steps[-3:])}")
    return ("HANDS FAIL " if bad else "HANDS ") + "; ".join(out)


def ends_report(label: str, target: int, kind: str, trial: int = 0) -> None:
    """Where the grab's web lines end against the target's body, by the hero's state (docs/log/claude-weblineend.md). Reads the live csvs (combat*.csv), or trial N's kept copies.
    The body: a ped's from the bone csv (the segment from a leg's length under the pelvis to the head; the world csv's origin without it), a vehicle's its centre. A line is
    'on' the target when its far end is within 0.9 m of a ped (3 m of a vehicle); the first frames of a line, while it flies out from the hand, are not counted. Per state:
    the line-frames after arrival, the farthest, those off the body; 'never' counts lines that did not reach it at all; 'pinned' counts lines that stood still for 10
    frames while the target moved 2 cm or more a frame."""
    def rows(name: str) -> list[dict]:
        if trial:
            return list(csv.DictReader(open(SDIR / f"trial_{trial:02d}{name}.csv")))
        return read_csv(f"combat{name}.csv")

    if kind == "ped":  # the grab takes the ped the pick chose, not always the one spawned for it (Legion Square is full of peds): the bone csv logs that one
        carried = {int(r["ped"]) for r in rows("_pedbones")}
        if len(carried) == 1:
            target = carried.pop()
    pos: dict[int, tuple[float, float, float]] = {}
    for r in rows("_world"):
        if int(r["id"]) == target:
            pos[int(r["frame"])] = (float(r["x"]), float(r["y"]), float(r["z"]))
    body: dict[int, tuple] = {}
    if kind == "ped":
        for r in rows("_pedbones"):
            if int(r["ped"]) == target:
                body[int(r["frame"])] = tuple(float(r[f"{b}_{c}"]) for b in ("pelvis", "head") for c in "xyz")
    host = {int(r["frame"]): r["host"] for r in rows("")}
    lines: dict[int, list] = {}
    for r in rows("_webs"):
        if int(r["kind"]) >= 0 and int(r["frame"]) in pos:
            lines.setdefault(int(r["rope"]), []).append((int(r["frame"]), (float(r["far_x"]), float(r["far_y"]), float(r["far_z"]))))
    if not lines:
        print(f"ENDS {label}: no web line drawn while the target was in the world csv", flush=True)
        return

    def off(far, f) -> float:
        if kind == "car":
            return math.dist(far, pos[f])
        if f in body:
            a, b = body[f][:3], body[f][3:]
            d = [b[i] - a[i] for i in range(3)]
            a = tuple(a[i] - 1.1 * d[i] for i in range(3))
            d = [b[i] - a[i] for i in range(3)]
            t = max(0.0, min(1.0, sum((far[i] - a[i]) * d[i] for i in range(3)) / max(sum(x * x for x in d), 1e-9)))
            return math.dist(far, [a[i] + d[i] * t for i in range(3)])
        p = pos[f]
        dz = max(far[2] - (p[2] + 0.9), (p[2] - 1.0) - far[2], 0.0)
        return math.hypot(math.hypot(far[0] - p[0], far[1] - p[1]), dz)

    limit = 3.0 if kind == "car" else 0.9
    beside_limit = 1.5 if kind == "car" else 0.4  # the strict test: a line end this far from the body is on the floor or the air beside it
    per: dict[str, list] = {}
    pinned = never = beside = 0
    first = None
    for rope, rs in lines.items():
        arrived = False
        run = 0
        for i, (f, far) in enumerate(rs):
            d = off(far, f)
            arrived = arrived or d <= limit
            if arrived:
                st = host.get(f, "?")
                row = per.setdefault(st, [0, 0.0, 0])
                row[0] += 1
                row[1] = max(row[1], d)
                beside += d > beside_limit
                if d > limit:
                    row[2] += 1
                    if first is None:
                        first = (rope, f, st, far, pos[f], d)
            if i and math.dist(far, rs[i - 1][1]) < 0.01 and math.dist(pos[f], pos[rs[i - 1][0]]) > 0.02:
                run += 1
            else:
                run = 0
            if run == 10:
                pinned += 1
        never += not arrived
    text = "; ".join(f"{st} {n} line-frames, farthest {w:.2f} m, {b} off" for st, (n, w, b) in per.items())
    print(f"ENDS {label}: {len(lines)} lines ({never} never reached it); {text}; line-frames more than {beside_limit} m from the body {beside}; pinned {pinned}", flush=True)
    if first:
        rope, f, st, far, p, d = first
        print(f"   first off: line {rope} frame {f} ({st}) far end {far[0]:.2f},{far[1]:.2f},{far[2]:.2f} target {p[0]:.2f},{p[1]:.2f},{p[2]:.2f} ({d:.2f} m)", flush=True)


def pull_report(label: str, target: int, trial: int = 0) -> None:
    """The pull of a far vehicle frame by frame (docs/log/claude-airgrab.md): from the first frame of web_whip on, the target's place seen from Trevor (horizontal distance, height) and
    its speed (m/s over the game's frame time), until it is on its circle. Prints the jerk (the first frame it moves
    more than 1 m), the arrival and every frame's speed; ends with the largest, and how long the pull took."""
    def rows(name: str) -> list[dict]:
        if trial:
            return list(csv.DictReader(open(SDIR / f"trial_{trial:02d}{name}.csv")))
        return read_csv(f"combat{name}.csv")

    hero = {int(r["frame"]): (float(r["x"]), float(r["y"]), float(r["z"]), float(r["game_ms"]), r["host"]) for r in rows("")}
    tgt = {int(r["frame"]): (float(r["x"]), float(r["y"]), float(r["z"])) for r in rows("_world") if int(r["id"]) == target}
    frames = [f for f in sorted(hero) if f in tgt and hero[f][4] == "web_whip"]
    if len(frames) < 3:
        print(f"PULL {label}: no web_whip frames with the target in the world csv", flush=True)
        return
    out = []
    for f0, f1 in zip(frames, frames[1:]):
        dt = (hero[f1][3] - hero[f0][3]) / 1000.0
        if dt <= 0:
            continue
        v = math.dist(tgt[f1], tgt[f0]) / dt
        d = (tgt[f1][0] - hero[f1][0], tgt[f1][1] - hero[f1][1], tgt[f1][2] - hero[f1][2])
        out.append((f1, v, math.hypot(d[0], d[1]), d[2], dt))
    move = next((i for i, o in enumerate(out) if o[1] * o[4] > 1.0), None)
    if move is None:
        print(f"PULL {label}: the target did not move", flush=True)
        return
    # arrival: the thing is within 15 % + 0.5 m of the radius and 1.5 m of the height it circles at (the least of both over the next 120 frames)
    window = out[move:move + 120]
    rmin, ymin = min(o[2] for o in window), min(o[3] for o in window)
    end = next((i for i in range(move, len(out)) if out[i][2] <= rmin * 1.15 + 0.5 and out[i][3] <= ymin + 1.5), len(out) - 1)
    seg = out[move:end + 1]
    secs = sum(o[4] for o in seg)
    print(f"PULL {label}: jerk at web_whip frame +{frames.index(out[move][0])}, arrival +{frames.index(out[end][0])}: {secs:.2f} s, from {out[move][2]:.1f} m out and {out[move][3]:.1f} m up, "
          f"fastest {max(o[1] for o in seg):.0f} m/s ({max(o[1] * o[4] for o in seg):.1f} m a frame)", flush=True)
    print("   speed m/s per frame: " + " ".join(f"{o[1]:.0f}" for o in seg), flush=True)
    print("   (distance, height) every 3rd frame: " + " ".join(f"({o[2]:.0f} {o[3]:.0f})" for o in seg[::3]), flush=True)


class Cap:
    """The game's video (and sound) of one trial, as combat_check.py records it."""

    def __init__(self, name: str, sound: bool) -> None:
        self.name = name
        gs = subprocess.run([str(HARNESS / "gta.sh"), "pid"], check=True, capture_output=True, text=True).stdout.strip()
        self.proc = subprocess.Popen([sys.executable, str(HARNESS.parent.parent / "harness/capture.py"), gs, str(SDIR / f"{name}.mkv"), str(SDIR / f"{name}_frames.csv")],
                                     stdout=subprocess.PIPE, text=True)
        if self.proc.stdout.readline().strip() != "capturing":
            raise RuntimeError("grab_check: the video capture did not start")
        self.snd = audio.Recorder(SDIR / f"{name}.wav").start() if sound else None

    def stop(self) -> None:
        self.proc.send_signal(signal.SIGINT)
        self.proc.wait(timeout=30)
        n = self.name
        if self.snd:
            self.snd.stop()
            raw0 = int(next(csv.DictReader(open(SDIR / f"{n}_frames.csv")))["raw_ns"]) // 1000
            at = (raw0 - self.snd.start_raw_us + HOSTED_AUDIO_LAG_US) / 1e6
            subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(SDIR / f"{n}.mkv"), *(["-ss", f"{at:.3f}"] if at >= 0 else ["-itsoffset", f"{-at:.3f}"]),
                            "-i", str(SDIR / f"{n}.wav"), "-map", "0:v", "-map", "1:a", "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-shortest", str(SDIR / f"{n}_av.mkv")], check=True)


def press(secs: float, tail: float, look: str = "") -> None:
    """Y down for secs (the right stick on look's RX/RY/FROM/TO steps meanwhile), then tail more seconds."""
    steps = [tuple(float(v) for v in s.split("/")) for s in look.split(",") if s]
    t0 = time.time()
    last = None
    while time.time() - t0 < max([secs] + [s[3] for s in steps]):
        t = time.time() - t0
        rx = sum(s[0] for s in steps if s[2] <= t < s[3])
        ry = sum(s[1] for s in steps if s[2] <= t < s[3])
        cur = ("Y" if t < secs else "", rx, ry)
        if cur != last:
            g.send(f"pad buttons=Y rx={rx} ry={ry}" if cur[0] else f"pad rx={rx} ry={ry}")
            last = cur
        time.sleep(0.01)
    g.send("pad off")
    time.sleep(tail)


def mode_reach(a: argparse.Namespace) -> None:
    spot = open_spot()
    trial = 0
    for deg in [float(v) for v in a.deg.split(",")]:
        for dist in [float(v) for v in a.dists.split(",")]:
            trial += 1
            clear_scene()
            x, y, z, h = place(spot)
            if not host_idle():
                print(f"{a.kind} {dist:g} m {deg:g} deg: the host did not take Trevor")
                continue
            time.sleep(1.5)
            fx, fy = fwd(h - deg)  # deg to his right
            tx, ty = x + fx * dist, y + fy * dist
            tz = ground(tx, ty, z)
            obj = spawn_ped(tx, ty, tz + a.lift, h if a.facing == "away" else (h + 180) % 360) if a.kind == "ped" else spawn_car(tx, ty, tz, (h + 90) % 360)
            if a.lift:  # a ped held above the ground (above or beside a step): frozen where it is
                g.send(f"native FREEZE_ENTITY_POSITION v i:{obj} b:1")
            time.sleep(1.0)
            cap = Cap(f"reach_{a.kind}_{dist:g}m_{a.facing}", a.sound) if a.video else None
            g.send("log combat")
            press(0.12 if a.press == "tap" else a.hold, 3.5 if a.press == "tap" else 4.5)
            g.send("log off")
            if cap:
                cap.stop()
            rows = read_csv("combat.csv")
            seq = states(rows)
            took = "WHIP" if "web_whip" in seq else "strike" if ("web_rush" in seq or "traversal_strike" in seq) else "line fire only" if "web_line_fire" in seq else "nothing"
            dead = native("IS_PED_DEAD_OR_DYING", "b", f"i:{obj}", "b:1") if a.kind == "ped" else "-"
            print(f"REACH {a.kind} {dist:g} m {deg:g} deg {a.press}: {took}; {seq}; target dead {dead}", flush=True)
            ends_report(f"{a.kind} {dist:g} m {deg:g} deg {a.facing}", obj, a.kind)
            if a.kind == "car":
                pull_report(f"car {dist:g} m", obj)
            keep(trial)
            g.send(f"delete {obj}")
    g.send("pad off")


def fall_enter() -> None:
    """In the air after a teleport the host takes Trevor on a short RT press (Host::gtaFrameTraversal); the press is let go at once."""
    t0 = time.time()
    while time.time() - t0 < 6:
        s = g.parse(g.send("state"))
        if s.get("in_air") == "1" or s.get("falling") == "1":
            break
        time.sleep(0.02)
    time.sleep(0.4)
    g.send("pad rt=1")
    time.sleep(0.12)
    g.send("pad off")


def mode_air(a: argparse.Namespace) -> None:
    spot = open_spot()
    trial = 0
    for height in [float(v) for v in a.height.split(",")]:
        trial += 1
        clear_scene()
        x, y, z, h = place(spot)
        host_idle()
        dist = a.dist if a.dist else (50.0 if height > 30 else height)
        fx, fy = fwd(h)
        tx, ty = x + fx * dist, y + fy * dist
        tz = ground(tx, ty, z)
        obj = spawn_ped(tx, ty, tz, (h + 180) % 360) if a.kind == "ped" else spawn_car(tx, ty, tz, (h + 90) % 360)
        time.sleep(1.0)
        cap = Cap(f"air_{a.kind}_{int(height)}", a.sound) if a.video else None
        g.send("log combat")
        g.send(f"tp {x:.2f} {y:.2f} {z + 1 + height:.2f} {h}", 90)
        g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
        fall_enter()
        if a.pre_look:  # RX/RY/SECONDS: the right stick held before the press (the camera looks down at the ground target)
            prx, pry, psecs = (float(v) for v in a.pre_look.split("/"))
            g.send(f"pad rx={prx} ry={pry}")
            time.sleep(psecs)
            g.send("pad off")
        time.sleep(0.15)
        press(a.hold, 6.0, a.look)
        g.send("log off")
        if cap:
            cap.stop()
        rows = read_csv("combat.csv")
        seq = states(rows)
        zs = [(i, float(r["z"])) for i, r in enumerate(rows) if r["host"] == "web_whip"]
        if zs:
            i0 = zs[0][0]
            print(f"AIR {a.kind} {height:g} m dist {dist:g}: {seq}")
            print(f"   z in web_whip: first {zs[0][1]:.2f} last {zs[-1][1]:.2f} min {min(v for _, v in zs):.2f} max {max(v for _, v in zs):.2f}; z 10 rows before {float(rows[max(0, i0 - 10)]['z']):.2f}", flush=True)
        else:
            print(f"AIR {a.kind} {height:g} m dist {dist:g}: NO web_whip: {seq}", flush=True)
        ends_report(f"{a.kind} {height:g} m up, {dist:g} m ahead", obj, a.kind)
        keep(trial)
        g.send(f"delete {obj}")
        time.sleep(2.0)
        host_idle(20)


def mode_roof(a: argparse.Namespace) -> None:
    """Off a ledge: Trevor runs off a Legion Square roof edge (fall_swing.find_roof), the host's own fall takes him, the camera looks down and Y is held at a ped in the street."""
    import fall_swing  # find_roof's ray grid over Legion Square

    g.send(f"tp {fall_swing.LX} {fall_swing.LY} {fall_swing.LZ + 1} 200", 90)
    time.sleep(2.0)
    cx, cy = (float(v) for v in a.roof_near.split(",")) if a.roof_near else (fall_swing.LX + 20, fall_swing.LY - 40)
    rx, ry, rz, heading = fall_swing.find_roof(cx, cy, 60, 4)
    print(f"roof {rx:.1f},{ry:.1f},{rz:.1f} heading {heading}", flush=True)
    clear_scene()
    fx, fy = fwd(heading)
    px, py = rx + fx * (2 + a.dist), ry + fy * (2 + a.dist)
    pz = ground(px, py, fall_swing.LZ)
    ped = spawn_ped(px, py, pz, (heading + 180) % 360) if a.kind == "ped" else spawn_car(px, py, pz, (heading + 90) % 360)
    print(f"target {a.kind} at {px:.1f},{py:.1f} on the street z {pz:.1f}", flush=True)
    place((rx, ry, rz, heading))
    host_idle()
    time.sleep(1.0)
    cap = Cap(f"roof_{a.kind}", a.sound) if a.video else None
    g.send("log combat")
    g.send("pad ly=1")
    t0 = time.time()
    while time.time() - t0 < 6:
        s = g.parse(g.send("swing"))
        if s["state"] in ("fall", "jump"):
            break
        time.sleep(0.02)
    g.send("pad off")
    if a.sidecam:
        dx, dy, dz, fov = a.sidecam.split("/")
        g.send(f"cam rel {dx} {dy} {dz} {fov}")
    if a.pre_look:
        prx, pry, psecs = (float(v) for v in a.pre_look.split("/"))
        g.send(f"pad rx={prx} ry={pry}")
        time.sleep(psecs)
        g.send("pad off")
    time.sleep(a.wait)
    press(a.hold, 6.0, a.look)
    g.send("log off")
    if a.sidecam:
        g.send("cam off")
    if cap:
        cap.stop()
    rows = read_csv("combat.csv")
    seq = states(rows)
    zs = [float(r["z"]) for r in rows if r["host"] == "web_whip"]
    print(f"ROOF {a.kind} dist {a.dist:g}: {seq}")
    if zs:
        print(f"   z in web_whip: first {zs[0]:.2f} last {zs[-1]:.2f} min {min(zs):.2f} max {max(zs):.2f}; roof z {rz:.2f}, street z {pz:.2f}", flush=True)
    ends_report(f"{a.kind} off a roof, {a.dist:g} m past the edge", ped, a.kind)
    if a.kind == "ped":
        import body_clearance  # the carried person's capsules against his (docs/log/claude-airbody.md)

        pb = read_csv("combat_pedbones.csv")
        if pb and "h_pelvis_x" in pb[0]:
            res = body_clearance.analyse(pb, rows, "web_whip")
            print("BODIES " + body_clearance.summary(res, 0.0), flush=True)
            print(hands_report(), flush=True)
    keep(1)
    g.send(f"delete {ped}")


def mode_heli(a: argparse.Namespace) -> None:
    spot = open_spot()
    trial = 0
    for up in [float(v) for v in a.up.split(",")]:
        trial += 1
        clear_scene()
        x, y, z, h = place(spot)
        host_idle()
        fx, fy = fwd(h)
        rx, ry = right(h)
        hx, hy = x + fx * a.ahead + rx * a.side, y + fy * a.ahead + ry * a.side
        hz = z + up
        heli = int(g.parse(g.send(f"spawn_vehicle {a.model} {hx:.2f} {hy:.2f} {hz:.2f} {(h + 180) % 360:.1f}", 90))["vehicle"])
        time.sleep(1.0)
        if a.frozen:  # a plane cannot hover: it is held in the air where it was put (the web throw unfreezes it: carryTake)
            pilot = 0
            native("FREEZE_ENTITY_POSITION", "v", f"i:{heli}", "b:1")
        else:
            pilot = int(g.parse(g.send(f"spawn_ped_in_vehicle s_m_y_pilot_01 {heli} -1", 60))["ped"])
            native("SET_HELI_BLADES_FULL_SPEED", "v", f"i:{heli}")
            native("SET_VEHICLE_ENGINE_ON", "v", f"i:{heli}", "b:1", "b:1", "b:0")
            # hover at the spot (mission 4 = go to; speed 5, radius 5)
            native("TASK_HELI_MISSION", "v", f"i:{pilot}", f"i:{heli}", "i:0", "i:0", f"f:{hx:.2f}", f"f:{hy:.2f}", f"f:{hz:.2f}", "i:4", "f:5.0", "f:5.0", f"f:{(h + 180) % 360:.1f}", "i:-1", "i:-1", "f:0", "i:0")
        time.sleep(3.0)
        e = g.parse(g.send(f"entity {heli}"))
        print(f"heli {heli} at {e['pos']} (wanted {hx:.1f},{hy:.1f},{hz:.1f})", flush=True)
        cap = Cap(f"heli_{int(up)}_{int(a.ahead)}", a.sound) if a.video else None
        g.send("log combat")
        if a.pre_look:  # RX/RY/SECONDS: the camera is turned up toward the helicopter first
            prx, pry, psecs = (float(v) for v in a.pre_look.split("/"))
            g.send(f"pad rx={prx} ry={pry}")
            time.sleep(psecs)
            g.send("pad off")
            time.sleep(0.3)
        press(a.hold, a.tail, a.look)
        g.send("log off")
        if cap:
            cap.stop()
        rows = read_csv("combat.csv")
        seq = states(rows)
        exists = native("DOES_ENTITY_EXIST", "b", f"i:{heli}") == "1"
        e2 = g.parse(g.send(f"entity {heli}")) if exists else {"pos": "gone"}
        if exists:
            print(f"   heli: dead {native('IS_ENTITY_DEAD', 'b', f'i:{heli}')} body {native('GET_VEHICLE_BODY_HEALTH', 'f', f'i:{heli}')} engine {native('GET_VEHICLE_ENGINE_HEALTH', 'f', f'i:{heli}')} "
                  f"on fire {native('IS_ENTITY_ON_FIRE', 'b', f'i:{heli}')}; pilot dead {native('IS_ENTITY_DEAD', 'b', f'i:{pilot}') if pilot else '-'}", flush=True)
        pull_report(f"heli {up:g} m up, {a.ahead:g} m ahead", heli)
        hp = [int(float(r["health"])) for r in rows if r.get("health")]
        print(f"   Trevor's health through the trial: min {min(hp)} max {max(hp)}", flush=True)
        took = "WHIP" if "web_whip" in seq else "no grab"
        print(f"HELI up {up:g} ahead {a.ahead:g} side {a.side:g}: {took}; {seq}; heli now at {e2['pos']}; throw {g.send('web_throw')}", flush=True)
        keep(trial)
        time.sleep(3.0)
        for ent in (pilot, heli):
            if ent:
                g.send(f"delete {ent}")
        time.sleep(1.0)
        host_idle(30)
    g.send("pad off")


def main() -> None:
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="mode", required=True)
    r = sub.add_parser("reach")
    r.add_argument("--kind", default="ped", choices=["ped", "car"])
    r.add_argument("--dists", default="20,30,45,60,70")
    r.add_argument("--deg", default="0")
    r.add_argument("--press", default="hold", choices=["hold", "tap"])
    r.add_argument("--hold", type=float, default=0.6)
    r.add_argument("--video", action="store_true")
    r.add_argument("--sound", action="store_true")
    r.add_argument("--lift", type=float, default=0.0, help="metres the ped is held above the ground (frozen there)")
    r.add_argument("--facing", default="toward", choices=["toward", "away"], help="a ped faces Trevor or has its back turned")
    r2 = sub.add_parser("air")
    r2.add_argument("--kind", default="ped", choices=["ped", "car"])
    r2.add_argument("--height", default="10,20,40")
    r2.add_argument("--dist", type=float, default=0.0)
    r2.add_argument("--hold", type=float, default=0.6)
    r2.add_argument("--pre-look", default="", help="RX/RY/SECONDS: the right stick held after the fall starts and before the press")
    r2.add_argument("--look", default="", help="RX/RY/FROM/TO steps of the right stick, seconds from the press")
    r2.add_argument("--video", action="store_true")
    r2.add_argument("--sound", action="store_true")
    r4 = sub.add_parser("roof")
    r4.add_argument("--kind", default="ped", choices=["ped", "car"])
    r4.add_argument("--dist", type=float, default=14.0, help="metres past the roof edge")
    r4.add_argument("--wait", type=float, default=0.3, help="seconds after the pre-look before the press")
    r4.add_argument("--hold", type=float, default=0.6)
    r4.add_argument("--pre-look", default="0/-1/0.3")
    r4.add_argument("--look", default="")
    r4.add_argument("--roof-near", default="", help="X,Y: where fall_swing.find_roof looks for a roof edge (default: Legion Square +20, -40)")
    r4.add_argument("--sidecam", default="", help="DX/DY/DZ/FOV: a scripted camera on Trevor's side, in his frame, from the fall on (docs/log/claude-airbody.md: the bodies seen from beside)")
    r4.add_argument("--video", action="store_true")
    r4.add_argument("--sound", action="store_true")
    r3 = sub.add_parser("heli")
    r3.add_argument("--up", default="30,60,100")
    r3.add_argument("--ahead", type=float, default=60.0)
    r3.add_argument("--side", type=float, default=0.0)
    r3.add_argument("--model", default="maverick")
    r3.add_argument("--hold", type=float, default=3.0)
    r3.add_argument("--tail", type=float, default=5.0)
    r3.add_argument("--pre-look", default="", help="RX/RY/SECONDS: the right stick held before the press")
    r3.add_argument("--look", default="", help="RX/RY/FROM/TO steps of the right stick, seconds from the press")
    r3.add_argument("--frozen", action="store_true", help="no pilot: the vehicle is frozen where it is put (a plane: --model luxor)")
    r3.add_argument("--no-god", action="store_true", help="Trevor can be hurt: shows whether the rotor or the thrown helicopter touches him")
    r3.add_argument("--video", action="store_true")
    r3.add_argument("--sound", action="store_true")
    a = ap.parse_args()
    g.send("play 1")
    g.send("god 0" if getattr(a, "no_god", False) else "god 1")
    g.send("one_hit 1")
    g.send("maxwanted 0")
    g.send("hud 0")
    {"reach": mode_reach, "air": mode_air, "heli": mode_heli, "roof": mode_roof}[a.mode](a)


if __name__ == "__main__":
    main()

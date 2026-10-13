#!/usr/bin/env python3
"""Free-roam soak: random but plausible play for minutes on end in a booted game (the caller holds the gta5 lock and booted with session.py --keep), to
find what ends or breaks a session before the player does (docs/log/claude-robust.md).

  soak.py <out dir> [--minutes M] [--seed S] [--places a,b,c] [--segment SECONDS]

Each segment (about --segment seconds of game time, default 300) moves Trevor to a place, fills it with peds (some armed, some set on him), and plays a random pad
script (freeplay_fuzz.script: stick, A, RT swings, LT, LT+RT, B, X/Y melee, LS, LB/RB, the D-pad, mashing, plus the RB web shots, Y+RB web throws, R3 and the phone)
while a second thread, at random, does what the player does outside the pad: draws a pistol and puts it away, spawns a car and gets in and out, dies, is teleported,
is ragdolled, gets a wanted level. With `play 1` every failure of the plugin is a hand-back (`evt fatal_handback` / `fault_handback`) and the game goes on.
Logged per segment (<out>/soak.json and stdout): the hand-backs with frame and reason, the game's process gone (a crash: the soak stops), every frame over 100 ms
(the plugin's per-frame log), the game process's memory (resident MB every 20 s), and whether Trevor is controllable at the end: alive, on foot, upright, player control
on, and MSM2 mode taking over again within 15 s when he is on foot with fists.
"""
import argparse
import json
import math
import os
import random
import re
import subprocess
import sys
import threading
import time
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "gta/harness"))
import freeplay_fuzz as ff  # noqa: E402
import gtactl as g  # noqa: E402
import gtalock  # noqa: E402

# x, y, z, heading: a plaza, a street with traffic, rooftops, near water (Vespucci canal / the pier / the Alamo Sea shore), a hillside, a freeway.
PLACES = {
    "plaza": (195.0, -933.0, 30.7, 150.0),
    "street": (-66.0, -802.0, 44.2, 330.0),
    "roof": (-75.0, -819.0, 326.2, 0.0),
    "vespucci_beach": (-1500.0, -1200.0, 2.4, 240.0),
    "alamo_shore": (2000.0, 3700.0, 33.3, 0.0),
    "freeway": (670.0, -620.0, 15.0, 90.0),
    "hills": (-485.2, 304.0, 83.3, 0.0),
    "sandy": (1700.0, 3600.0, 35.0, 0.0),
}
PISTOL, UNARMED = 453432689, 2725352035
SKIN = ["a_m_y_skater_01", "a_m_m_business_01", "g_m_y_ballaeast_01", "a_f_y_hipster_01", "s_m_y_cop_01"]
CARS = ["blista", "adder", "taxi", "sultan"]
F = ff.F


def soak_script(seed: int, frames: int) -> list[str]:
    """freeplay_fuzz's moves plus what the player does that it does not: RB web shots, Y+RB web throws, R3, the D-pad up phone, LB weapon wheel with the stick."""
    r = random.Random(seed ^ 0x50AC)
    rows = ff.script(seed, frames)
    out, n = [], 0
    extra = [
        lambda: ["12 RB 0 0 0 0 0 0", "6 - 0 0 0 0 0 0"],
        lambda: ["3 RB 0 0 0 0 0 0", "3 - 0 0 0 0 0 0"] * 4,
        lambda: ["70 Y 0 0 0 0 0 0", "10 Y+RB 0 0 0 0 0 0", "20 - 0 0 0 0 0 0"],
        lambda: ["4 RS 0 0 0 0 0 0", "10 - 0 0 0 0 0 0"],
        lambda: ["3 UP 0 0 0 0 0 0", "40 - 0 0 0 0 0 0", "3 B 0 0 0 0 0 0"],
        lambda: ["50 LB 0 0 %d %d 0 0" % (r.choice([0, F, -F]), r.choice([0, F, -F])), "5 - 0 0 0 0 0 0"],
        lambda: ["2 X 0 0 0 %d 0 0" % F, "2 X 0 0 0 %d 0 0" % F, "2 X 0 0 0 %d 0 0" % F, "40 - 0 0 0 0 0 0"],
    ]
    for row in rows:
        out.append(row)
        n += int(row.split(" ", 1)[0])
        if r.random() < 0.08:
            for e in r.choice(extra)():
                out.append(e)
    return out


def game_pid() -> int | None:
    pids = subprocess.run(["pgrep", "-f", "scOfflineOnly"], capture_output=True, text=True).stdout.split()
    return int(pids[0]) if pids else None


def rss_mb(pid: int | None) -> float:
    if not pid:
        return -1.0
    try:
        for line in Path(f"/proc/{pid}/status").read_text().splitlines():
            if line.startswith("VmRSS:"):
                return int(line.split()[1]) / 1024.0
    except OSError:
        pass
    return -1.0


def ped_of() -> str:
    return g.send("native PLAYER_PED_ID i").strip()


def reset(place: str, rng: random.Random) -> None:
    """Trevor alive, on foot, unarmed, at the place; peds around."""
    ped = ped_of()
    g.send("swing_exit") if "active=1" in g.send("swing") else None
    g.send("wanted 0")
    g.send(f"native SET_ENTITY_HEALTH v i:{ped} i:500 i:0")
    g.send(f"native CLEAR_PED_TASKS_IMMEDIATELY v i:{ped}")
    g.send(f"native SET_CURRENT_PED_WEAPON v i:{ped} u:{UNARMED} b:1")
    x, y, z, h = PLACES[place]
    g.send(f"tp {x} {y} {z} {h}", 90)
    g.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    time.sleep(1.5)
    st = g.parse(g.send("state"))
    px, py, pz = map(float, st["pos"].split(","))
    for row in g.send("peds 80").split(";"):  # last segment's peds
        if row.split(":")[0].isdigit() and int(row.split(":")[1]) not in (1, 2, 3):
            try:
                g.send(f"delete {row.split(':')[0]}")
            except g.GtaError:
                pass
    for i in range(rng.randint(3, 7)):
        a = rng.random() * 6.283
        d = rng.uniform(4, 14)
        try:
            ped_id = g.parse(g.send(f"spawn_ped {rng.choice(SKIN)} {px + d * 0.9 * math.cos(a):.1f} {py + d * math.sin(a):.1f} {pz + 0.5:.1f} {rng.randint(0, 359)}", 60))["ped"]
        except (g.GtaError, TimeoutError):
            continue
        if rng.random() < 0.4:
            g.send(f"native GIVE_WEAPON_TO_PED v i:{ped_id} i:{PISTOL} i:200 b:0 b:1")
        if rng.random() < 0.5:
            g.send(f"native TASK_COMBAT_PED v i:{ped_id} i:{ped} i:0 i:16")


def events(stop: threading.Event, rng: random.Random, log: list[str]) -> None:
    """What the player does outside the pad, at random: weapon, vehicle, death, teleport, ragdoll, wanted."""
    while not stop.wait(rng.uniform(6, 20)):
        try:
            ped = ped_of()
            st = g.parse(g.send("state"))
            kind = rng.choice(["weapon", "weapon", "car", "car", "leave", "die", "tp", "ragdoll", "wanted", "unarm"])
            x, y, z = map(float, st["pos"].split(","))
            if kind == "weapon":
                g.send(f"native GIVE_WEAPON_TO_PED v i:{ped} i:{PISTOL} i:100 b:0 b:1")
                g.send(f"native SET_CURRENT_PED_WEAPON v i:{ped} i:{PISTOL} b:1")
            elif kind == "unarm":
                g.send(f"native SET_CURRENT_PED_WEAPON v i:{ped} u:{UNARMED} b:1")
            elif kind == "car":
                veh = g.parse(g.send(f"spawn_vehicle {rng.choice(CARS)} {x + 3:.1f} {y + 3:.1f} {z + 1:.1f} {rng.randint(0, 359)}", 60))["vehicle"]
                g.send(f"native TASK_ENTER_VEHICLE v i:{ped} i:{veh} i:5000 i:-1 f:2.0 i:1 i:0")
            elif kind == "leave":
                v = g.send(f"native GET_VEHICLE_PED_IS_IN i i:{ped} b:0").strip()
                if v not in ("", "0"):
                    g.send(f"native TASK_LEAVE_VEHICLE v i:{ped} i:{v} i:0")
            elif kind == "die":
                g.send(f"native SET_ENTITY_HEALTH v i:{ped} i:0 i:0")
            elif kind == "tp":
                g.send(f"tp {x + rng.uniform(-30, 30):.1f} {y + rng.uniform(-30, 30):.1f} {z + 3:.1f} {rng.randint(0, 359)}", 90)
            elif kind == "ragdoll":
                g.send(f"native SET_PED_TO_RAGDOLL v i:{ped} i:2000 i:2000 i:0 b:0 b:0 b:0")
            elif kind == "wanted":
                g.send(f"wanted {rng.randint(1, 4)}")
            log.append(kind)
        except (g.GtaError, TimeoutError, ValueError, KeyError):
            continue


def frame_gaps(csv_path: Path) -> tuple[int, float, int]:
    """(frames over 100 ms, the longest gap in ms, frames) from the plugin's per-frame log (game_ms)."""
    import csv
    prev, over, worst, n = None, 0, 0.0, 0
    with open(csv_path) as fh:
        for row in csv.DictReader(fh):
            ms = float(row["game_ms"])
            n += 1
            if prev is not None:
                d = ms - prev
                worst = max(worst, d)
                over += d > 100.0
            prev = ms
    return over, worst, n


def controllable() -> dict:
    """After the segment: alive, on foot, upright, control on; MSM2 mode back within 15 s if he is on foot with fists."""
    res = {"alive": False}
    for _ in range(40):  # death and the hospital respawn take their time
        st = g.parse(g.send("state"))
        if st.get("control") == "1" and float(st.get("health", 0)) > 0 and st.get("switching") == "0":
            break
        time.sleep(1.0)
    ped = ped_of()
    v = g.send(f"native GET_VEHICLE_PED_IS_IN i i:{ped} b:0").strip()
    if v not in ("", "0"):
        g.send(f"native TASK_LEAVE_VEHICLE v i:{ped} i:{v} i:16")
        time.sleep(3)
    g.send(f"native SET_CURRENT_PED_WEAPON v i:{ped} u:{UNARMED} b:1")
    g.send("wanted 0")
    time.sleep(2)
    st = g.parse(g.send("state"))
    res.update(alive=float(st["health"]) > 0, control=st["control"], ragdoll=st["ragdoll"], in_vehicle=st["in_vehicle"], health=st["health"])
    back = False
    for i in range(40):
        if g.parse(g.send("swing")).get("active") == "1":
            back = True
            break
        if i % 4 == 0:  # GTA keeps a weapon in his hand after a fight: fists are what lets MSM2 mode take him
            g.send(f"native SET_CURRENT_PED_WEAPON v i:{ped} u:{UNARMED} b:1")
        time.sleep(0.5)
    if not back:
        sw = g.parse(g.send("swing"))
        res["blockers"] = {"last_exit": sw.get("last_exit"), "weapon": g.send(f"native GET_SELECTED_PED_WEAPON i i:{ped}").strip(),
                           "wanted": g.parse(g.send("state")).get("wanted"), "script_task": g.send(f"native GET_SCRIPT_TASK_STATUS i i:{ped} u:2780375134").strip()}
    res["mod_back"] = back
    # MSM2 mode keeps GTA's player control off (control=0 while hosted): controllable is control on, or the mod hosting him
    res["ok"] = res["alive"] and (res["control"] == "1" or back) and res["ragdoll"] == "0" and res["in_vehicle"] == "0" and back
    return res


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--minutes", type=float, default=5.0)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--places", default=",".join(PLACES))
    ap.add_argument("--shots", action="store_true", help="a screenshot every 40 s into <out> (a contact sheet is made from them)")
    ap.add_argument("--no-events", action="store_true", help="the pad script only (a memory control: no spawns, teleports, deaths)")
    ap.add_argument("--segment", type=float, default=300.0, help="seconds of game time a pad script plays")
    a = ap.parse_args()
    out = Path(a.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    places = [p for p in a.places.split(",") if p in PLACES]
    g.send("play 1")
    g.send("one_hit 1")
    g.send("god 0")
    g.send("maxwanted 5")
    ctl_out = gtalock.CTL / "out.txt"
    pid = game_pid()
    report = {"seed": a.seed, "segments": [], "rss_start_mb": rss_mb(pid)}
    rss, t_end, seg = [], time.time() + a.minutes * 60, 0
    handbacks: Counter = Counter()
    total_frames = 0
    while time.time() < t_end:
        seed = a.seed * 1000 + seg
        place = places[seg % len(places)]
        rng = random.Random(seed)
        seg += 1
        s = {"seed": seed, "place": place}
        try:
            reset(place, rng)
        except (g.GtaError, TimeoutError) as e:
            s["reset_error"] = str(e)[:200]
        frames = int(a.segment * 60)
        pad = out / f"soak_{seed}.pad"
        rows = soak_script(seed, frames)
        pad.write_text("# soak.py seed %d\n# frames buttons lt rt lx ly rx ry\n" % seed + "\n".join(rows) + "\n")
        mark = ctl_out.stat().st_size
        stop, evlog = threading.Event(), []
        th = threading.Thread(target=events, args=(stop, rng, evlog), daemon=True)
        if not a.no_events:
            th.start()
        sampler_stop = threading.Event()

        def sample() -> None:
            k = 0
            while not sampler_stop.wait(20):
                rss.append((round(time.time() - t_end + a.minutes * 60), rss_mb(game_pid())))
                k += 1
                if a.shots and k % 2 == 0:  # a screenshot every 40 s for the contact sheet (soak_shots.sh montage)
                    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(out / f"shot_{seed}_{k // 2:02d}.png")], capture_output=True)

        sth = threading.Thread(target=sample, daemon=True)
        sth.start()
        crashed = False
        try:
            g.send(f"log soak_{seed}")
            reply = g.send(f"padscript {pad}", a.segment + 120)
        except (g.GtaError, TimeoutError) as e:
            reply = f"no reply: {e}"
            crashed = game_pid() is None
        finally:
            stop.set()
            sampler_stop.set()
            if th.is_alive():
                th.join(timeout=60)
        s["events"] = dict(Counter(evlog))
        s["reply"] = reply[:100]
        new = ctl_out.read_bytes()[mark:].decode(errors="replace")
        hb = []
        for line in new.splitlines():
            m = re.search(r"evt (fatal_handback|fault_handback) frame=(\d+) state=(\S+) (.*)", line)
            if m and m[1] == "fatal_handback":
                msg = re.sub(r"0x[0-9a-fA-F]+|\d+", "N", m[4])[:160]
                hb.append({"frame": int(m[2]), "state": m[3], "message": m[4][:300]})
                handbacks[f"{m[3]}: {msg}"] += 1
        s["handbacks"] = hb
        if not crashed and "no reply" in reply and game_pid() is None:
            crashed = True
        s["crashed"] = crashed
        if not crashed:
            try:
                g.send("log off")
                over, worst, n = frame_gaps(gtalock.CTL / f"soak_{seed}.csv")
                s.update(frames=n, frames_over_100ms=over, worst_frame_ms=round(worst, 1))
                total_frames += n
            except Exception as e:
                s["frame_log_error"] = str(e)[:100]
            for suffix in ("", "_bones", "_world", "_webs"):
                (gtalock.CTL / f"soak_{seed}{suffix}.csv").unlink(missing_ok=True)
            (gtalock.CTL / f"soak_{seed}_answers.bin").unlink(missing_ok=True)
            try:
                s["end"] = controllable()
            except Exception as e:
                s["end"] = {"ok": False, "error": str(e)[:200]}
        s["rss_mb"] = round(rss_mb(game_pid()), 1)
        report["segments"].append(s)
        report.update(rss=rss, rss_end_mb=s["rss_mb"], handbacks=dict(handbacks), total_frames=total_frames)
        (out / "soak.json").write_text(json.dumps(report, indent=1) + "\n")
        print(json.dumps({k: v for k, v in s.items() if k != "handbacks"}) + f" handbacks={len(hb)}", flush=True)
        if crashed:
            print("GTA ENDED: the soak stops", flush=True)
            return 2
    print(f"\n{seg} segments, {total_frames} frames ({total_frames / 3600:.1f} min at 60 Hz); rss {report['rss_start_mb']:.0f} -> {report['rss_end_mb']:.0f} MB; "
          f"{sum(handbacks.values())} hand-backs")
    for k, c in handbacks.most_common():
        print(f"{c:4d}  {k}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

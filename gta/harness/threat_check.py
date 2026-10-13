#!/usr/bin/env python3
"""GTA attackers against the hosted Trevor, as a session script: spawns armed (or unarmed, --melee) peds that fight
him and reports MSM2's attack warnings and what GTA did (session.py [--attach] --owner X threat_check.py
[--peds N] [--weapon WEAPON_PISTOL] [--melee] [--dodge] [--seconds S] [--dist M]).

--dodge presses B (MSM2's dodge) --dodge-delay seconds after every --dodge-at event. Writes threat.csv (the plugin's per-frame log) and
threat_sheet.jpg (a frame every 0.5 s) and threat.mkv (the game's video; with --sound threat_av.mkv: the same video with the game's sound) to $TS_SESSION_DIR and prints the counts of the plugin's `evt threat` lines
(register, hit, end, halo, imminent, ranged_warning, shot dodged=0/1, dodged, filtered), Trevor's health lost, the hero
states seen and every fatal. Exit 1 on a fatal.
"""
import argparse
import collections
import csv
import math
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

import audio
import gtactl as g

HARNESS = Path(__file__).resolve().parent


# The hosted MSM2 sounds (the plugin's own Wwise engine) are in the recording about 25 ms BEFORE the stamp of the csv row that logs
# their post (p-rb-20261013-154..: the three shoots' bursts start 0.04 s before their rows in a wav cut for a 25 ms lag; the post is
# made earlier in the frame than the row is stamped). GTA's own sounds lag its frames by 180 ms (demo_video.AUDIO_LAG_US), and with
# that figure the hosted sounds sat about 0.2 s early in every clip with sound (the user, 2026-10-13: "audio seems desynced with his
# actions"). These clips are cut for the hosted sounds; GTA's ambience is then about 0.2 s late in them.
HOSTED_AUDIO_LAG_US = -25_000

def joaat(s: str) -> int:
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def movement_report(lines: list, rows: list, world: list, peds: list) -> int:
    """The gunmen's behaviour against the host's rules, from the plugin's event lines, threat.csv (the hero's health, state and
    position per frame) and threat_world.csv (every ped's position and heading per frame). Prints, and returns the number of failed
    checks: (1) each health drop within 2 frames of a `shot dodged=0`, no `filtered untimed=1`; (2) each shot has its ranged_warning
    0.85 .. 1.2 s before, issued with the hero not in a dodge; (3) per gunman: path length, range min / max; (4) from the warning to the
    shot the gunman's speed and the angle between his heading and the bearing to the hero."""
    ev = []  # (frame, ms, what, {key: value})
    for l in lines:
        if l.startswith("0 evt threat "):
            w = l.split()
            kv = {t.split("=")[0]: t.split("=")[1] for t in w[3:] if "=" in t}
            ev.append((int(kv["frame"]), int(kv["ms"]), w[5], kv))
    hero = {int(r["frame"]): (float(r["x"]), float(r["y"]), r["host"], int(float(r["health"]))) for r in rows}
    pos = collections.defaultdict(dict)  # ped -> frame -> (x, y, heading)
    for r in world:
        if r["kind"] == "p":
            pos[int(r["id"])][int(r["frame"])] = (float(r["x"]), float(r["y"]), float(r["heading"]))
    fails = 0
    shots = [e for e in ev if e[2] == "shot"]
    warns = [e for e in ev if e[2] == "ranged_warning"]
    # (1) health drops against the host's undodged shots
    drops, last = [], None
    for f in sorted(hero):
        if last is not None and hero[f][3] < last - 1:
            drops.append(f)
        last = hero[f][3]
    untimed = [e for e in ev if e[2] == "filtered" and e[3].get("untimed") == "1"]
    hits = [e[0] for e in shots if e[3].get("dodged") == "0"]
    stray = [f for f in drops if not any(abs(f - h) <= 2 for h in hits)]
    print(f"(1) health drops {len(drops)}, undodged shots {len(hits)}, drops with no undodged shot within 2 frames {len(stray)} {stray}, "
          f"filtered untimed=1: {len(untimed)}")
    fails += len(stray) + len(untimed)
    # (2) each shot's warning
    last_warn = {}
    for s in shots:
        w = [e for e in warns if e[3]["attacker"] == s[3]["attacker"] and e[1] <= s[1]]
        if not w:
            print(f"(2) shot at frame {s[0]} attacker {s[3]['attacker']}: NO ranged_warning before it")
            fails += 1
            continue
        last_warn[id(s)] = w[-1]
        w = w[-1]
        lead = (s[1] - w[1]) / 1000
        near = hero.get(w[0]) or hero.get(w[0] + 1)
        dodging = near is not None and (near[2] == "roll" or "dodge" in near[2])
        ok = 0.83 <= lead <= 1.25 and not dodging  # 0.02 s: the frame the two events are stamped on
        fails += not ok
        print(f"(2) shot {s[0]} attacker {s[3]['attacker']}: warned {lead:.2f} s before, hero state at the warning "
              f"{near[2] if near else '?'}{'' if ok else '  <-- FAIL'}")
    # (3) per gunman
    for ped in peds:
        fr = sorted(pos.get(ped, {}))
        path, dmin, dmax, prev = 0.0, 1e9, 0.0, None
        for f in fr:
            x, y, _ = pos[ped][f]
            if prev is not None and f - prev[0] <= 2 and math.hypot(x - prev[1], y - prev[2]) < 3.0:
                path += math.hypot(x - prev[1], y - prev[2])
            prev = (f, x, y)
            if f in hero:
                d = math.hypot(x - hero[f][0], y - hero[f][1])
                dmin, dmax = min(dmin, d), max(dmax, d)
        print(f"(3) gunman {ped}: path {path:.1f} m, range to the hero {dmin:.1f} .. {dmax:.1f} m")
    # (4) the warning-to-shot windows
    for s in shots:
        ped = int(s[3]["attacker"])
        w = last_warn.get(id(s))
        if not w or ped not in pos:
            continue
        sp, ang = [], []
        for f in range(w[0], s[0] + 1):
            a, b, h = pos[ped].get(f), pos[ped].get(f + 1), hero.get(f)
            if a and b and h:
                sp.append(math.hypot(b[0] - a[0], b[1] - a[1]))
                bearing = math.degrees(math.atan2(-(h[0] - a[0]), h[1] - a[1]))  # GTA heading 0 = +y, counter-clockwise
                ang.append(abs((a[2] - bearing + 180) % 360 - 180))
        span = max((s[1] - w[1]) / 1000, 1e-3)
        if sp:
            per_s = len(sp) / span  # frames per second over the window
            late = sp[len(sp) // 3:]
            moving = sum(sp) / span > 0.5  # a gunman on the move through the warning (or shoved by the hero's roll: read the line)
            fails += moving
            print(f"(4) shot {s[0]} attacker {ped}: warning to shot {span:.2f} s, mean speed {sum(sp) / span:.2f} m/s, last two thirds max "
                  f"{max(late) * per_s:.2f} m/s, heading off the hero up to {max(ang):.0f} deg (median {sorted(ang)[len(ang) // 2]:.0f})"
                  f"{'  <-- MOVING' if moving else ''}")
    return fails


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--peds", type=int, default=2)
    ap.add_argument("--model", default="g_m_y_ballasout_01")
    ap.add_argument("--weapon", default="WEAPON_PISTOL")
    ap.add_argument("--melee", action="store_true")
    ap.add_argument("--dodge", action="store_true")
    ap.add_argument("--seconds", type=float, default=20.0)
    ap.add_argument("--dodge-at", default="imminent_start", help="the threat event B answers (ranged_warning, ...)")
    ap.add_argument("--dodge-delay", type=float, default=0.0, help="seconds from the event to the press")
    ap.add_argument("--dodge-skip", type=int, default=0, help="leave every Nth event unanswered (0: answer all)")
    ap.add_argument("--dist", type=float, default=10.0)
    ap.add_argument("--strike", help="buttons pressed once for 0.15 s at --strike-at (Y,B: the finisher on a gunman; X: a hit), the hero turned to the first gunman")
    ap.add_argument("--strike-at", type=float, default=3.0)
    ap.add_argument("--web", type=int, default=0, help="RB taps from 1 s on, 0.7 s apart: a gunman is webbed up while the others warn (the web shells and the "
                    "spider sense's drops drawn in one frame: the crash guard's case, threat_webs.csv textured_frame)")
    ap.add_argument("--sound", action="store_true", help="record the game's sound too and write threat_av.mkv (video with sound; the warning's and the dodge's sounds, "
                    "the audio_posts column of threat.csv)")
    a = ap.parse_args()
    out = Path(os.environ["TS_SESSION_DIR"])
    g.send("play 1")  # a fatal hands Trevor back (evt fatal_handback) instead of ending the game
    g.send("god 0")
    st = g.parse(g.send("state"))
    x, y, z = map(float, st["pos"].split(","))
    h = math.radians(float(st["heading"]))
    fx, fy = -math.sin(h), math.cos(h)
    me = g.send("native PLAYER_PED_ID i")
    health0 = int(g.send(f"native GET_ENTITY_HEALTH i i:{me}"))
    dist = 1.8 if a.melee else a.dist
    peds = []
    since = g.out_size()  # before the peds exist: the first job's register and warning are the plugin's, at once
    for i in range(a.peds):
        side = (i - (a.peds - 1) / 2) * 2.0
        px, py = x + fx * dist - fy * side, y + fy * dist + fx * side
        ped = g.parse(g.send(f"spawn_ped {a.model} {px:.2f} {py:.2f} {z:.2f} {(float(st['heading']) + 180) % 360:.1f}", 60))["ped"]
        peds.append(ped)
    gs = subprocess.run([str(HARNESS / "gta.sh"), "pid"], check=True, capture_output=True, text=True).stdout.strip()
    cap = subprocess.Popen([sys.executable, str(HARNESS.parent.parent / "harness/capture.py"), gs, str(out / "threat.mkv"),
                            str(out / "threat_frames.csv")], stdout=subprocess.PIPE, text=True)
    if cap.stdout.readline().strip() != "capturing":
        raise RuntimeError("threat_check: the video capture did not start")
    snd = audio.Recorder(out / "threat.wav").start() if a.sound else None
    # The slow parts (the capture, the recorder) are up before the peds are armed and the csv starts: with the peds armed first the gunmen fired for the
    # 9.9 s the capture and the recorder took to start, at a hero the loop below was not yet watching (f09-20261013-1431: the first seven warned shots).
    for ped in peds:
        if not a.melee:
            g.send(f"native GIVE_WEAPON_TO_PED v i:{ped} u:{joaat(a.weapon)} i:500 b:0 b:1")
        g.send(f"native SET_PED_COMBAT_ATTRIBUTES v i:{ped} i:46 b:1")  # always fight
        g.send(f"native SET_PED_FLEE_ATTRIBUTES v i:{ped} i:0 b:0")
        g.send(f"native TASK_COMBAT_PED v i:{ped} i:{me} i:0 i:16")
    g.send("log threat")  # (`since` is from before the peds exist: the first job's register and warning come the moment they are armed)
    shots, t0 = [], time.time()
    cursor = since
    presses = webs = 0
    struck = False
    press_at = release_at = None
    shooting = None
    events = 0
    # The presses are timed by the clock, not by sleeps: a screenshot's subprocess or a sleep in this loop made a press
    # come up to 0.4 s late (f09-20261013-114627: B 0.87 s after a warning for --dodge-delay 0.45, after the bullet).
    while time.time() - t0 < a.seconds:
        lines, cursor = g.out_lines(cursor)
        now = time.time()
        if a.dodge and press_at is None and any(l.startswith("0 evt threat ") and f" {a.dodge_at}" in l for l in lines):
            events += 1
            if not (a.dodge_skip and events % a.dodge_skip == 0):
                press_at = now + a.dodge_delay
        if press_at is not None and release_at is None and now >= press_at:
            g.send("pad buttons=B")
            release_at = now + 0.08
            presses += 1
        if release_at is not None and now >= release_at:
            g.send("pad off")
            press_at = release_at = None
        if a.strike and not struck and press_at is None and now - t0 >= a.strike_at:
            g.send("pad buttons=" + a.strike)
            release_at = now + 0.15
            press_at = now
            struck = True
        if press_at is None and webs < a.web and now - t0 >= 1.0 + 0.7 * webs:
            g.send("pad buttons=RB")
            release_at = now + 0.08
            press_at = now
            webs += 1
        if shooting is not None and shooting.poll() is not None:
            shooting = None
        if shooting is None and press_at is None and now - t0 >= 0.5 * len(shots):
            f = out / f"threat_{len(shots):03d}.png"
            shooting = subprocess.Popen([str(HARNESS / "gta.sh"), "shot", str(f)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            shots.append(f)
        time.sleep(0.005)
    if shooting is not None:
        shooting.wait(timeout=10)
    g.send("log off")
    cap.send_signal(signal.SIGINT)
    cap.wait(timeout=30)
    if snd:
        snd.stop()
        # The wav's second at the video's first frame (the lag: demo_video.AUDIO_LAG_US), as combat_check.py does.
        raw0 = int(next(csv.DictReader(open(out / "threat_frames.csv")))["raw_ns"]) // 1000
        at = (raw0 - snd.start_raw_us + HOSTED_AUDIO_LAG_US) / 1e6
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(out / "threat.mkv"), *(["-ss", f"{at:.3f}"] if at >= 0 else ["-itsoffset", f"{-at:.3f}"]), "-i", str(out / "threat.wav"),
                        "-map", "0:v", "-map", "1:a", "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-shortest", str(out / "threat_av.mkv")], check=True)
    health1 = int(g.send(f"native GET_ENTITY_HEALTH i i:{me}"))
    swing = g.send("swing")
    for ped in peds:
        g.send(f"delete {ped}")
    all_lines = g.out_lines(since)[0]
    counts = collections.Counter()
    for l in all_lines:
        if l.startswith("0 evt threat "):
            w = l.split()
            key = w[5]  # 0 evt threat frame=N ms=N <what> ...
            if key == "shot":
                key += " " + next((t for t in w if t.startswith("dodged=")), "")
            if key == "dodged":
                key += " " + next((t for t in w if t.startswith("result=")), "")
            counts[key] += 1
    print("threat events:", ", ".join(f"{k} {v}" for k, v in sorted(counts.items())) or "none")
    rows = list(csv.DictReader(open(g.CTL / "threat.csv")))
    states = collections.Counter(r["host"] for r in rows)
    world = list(csv.DictReader(open(g.CTL / "threat_world.csv")))
    print("hero states:", " ".join(f"{s}:{n}" for s, n in states.most_common()))
    print(f"health {health0} -> {health1} (lost {health0 - health1}); B presses {presses}")
    movement_report(all_lines, rows, world, [int(p) for p in peds])
    events = [l for l in all_lines if l.startswith("0 evt") and ("fatal" in l or "notice" in l)]
    for e in events[-8:]:
        print("event:", e[:400])
    print("status:", " ".join(w for w in swing.split() if w.startswith(("state=", "enters=", "exits=", "last_exit="))),
          swing[swing.find("threats="):swing.find("threats=") + 200] if "threats=" in swing else "")
    if shots:
        subprocess.run(["magick", "montage", *map(str, shots[:42]), "-resize", "480x", "-tile", "7x", "-geometry", "+2+2",
                        str(out / "threat_sheet.jpg")], check=True)
        for f in shots:
            f.unlink()
        print("sheet:", out / "threat_sheet.jpg")
    sys.exit(1 if any("fatal" in e for e in events) else 0)


if __name__ == "__main__":
    main()

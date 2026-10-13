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


def joaat(s: str) -> int:
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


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
    since = g.out_size()
    g.send("log threat")
    shots, t0 = [], time.time()
    cursor = since
    presses = 0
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
        at = (raw0 - snd.start_raw_us + 180_000) / 1e6
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(out / "threat.mkv"), "-ss", f"{max(at, 0):.3f}", "-i", str(out / "threat.wav"),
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
    print("hero states:", " ".join(f"{s}:{n}" for s, n in states.most_common()))
    print(f"health {health0} -> {health1} (lost {health0 - health1}); B presses {presses}")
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

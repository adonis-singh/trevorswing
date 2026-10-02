#!/usr/bin/env python3
"""engine-ambient's GTA recording session for CWanted (gta-re/hook/specs/wanted.spec, docs/re-gta/wanted.md): under
the gta5 lock, boots GTA with the TrevorSwingRE hook, loads the frame, wanted, timer and clockweather specs (every
recording has GTA's timer, clock and weather updates for tse_timer_replay and tse_clock_weather_replay) and records,
from Legion Square with the player invincible:

  wanted_run1   1 star, sprinting in curves (gta-re/pads/wanted/run_curves.pad)
  wanted_run3   3 stars, the same pad
  wanted_still  2 stars standing for 30 s, then the level cleared, 5 s more
  wanted_crime  no stars, REPORT_CRIME twice, then the run pad
  wanted_shoot  no stars, a pistol fired 16 times among the pedestrians, then 25 s standing (gta-re/pads/wanted/shoot.pad)
  weather_cycle no stars, standing: the weather cycle running (override and persist cleared) from 23:56 over midnight,
                an over-time transition to RAIN, the clock paused 5 s, ADD_TO_CLOCK_TIME 5:30, SET_WEATHER_TYPE_NOW
                CLOUDS (60 s)
  audio_walk    no stars, with audio.spec loaded (engine/tools/ambient/audio_spec.py): the run pad, then 20 s standing
                on Del Perro Pier over the ocean; then the snapshot of the memory tse_ambient_replay misses (snap.bin)
  wind_walk     no stars, thunder, with wind.spec loaded: the run pad, then 20 s on the pier; then the snapshot of the
                memory tse_wind_replay misses
  audio_clock   standing: write watchpoints on the audio clock 0x3fa02a0 and on 0x3f508d8 (audio variable
                0x8be286cd), writers with their callers into data/recordings/gta/audio_clock/watch.txt
  wanted_step   2 stars standing for 10 s, then CWanted::Update held (gta_held_step.capture, tse_wanted_step_replay;
                its own recording)
  wanted_step_chase   the same held at 3 stars, 15 s into the run pad (the cops chasing)
  wanted_step_hidden  the same held at 1 star, 5 s after a teleport away from the cops (the evasion timer running)
  wanted_step_crime   the same held 30 frames after REPORT_CRIME, no stars
  wanted_step_pending the same held on the frame after SET_PLAYER_WANTED_LEVEL 3 (without _NOW)
  wanted_step_report  the crime report 0x12cc6b0 (wanted_report) held inside REPORT_CRIME, no stars
  wanted_step_raise   the level raise 0x12be1b0 (wanted_crime) held at its next call after the plugin's `wanted 3`
                      (SET_PLAYER_WANTED_LEVEL does not call it; the caller finds the level reached)
  wanted_step_set     the level set 0x12cca70 (wanted_set) held inside `wanted 3`, no stars
  wanted_step_level   the level from points 0x12c89f0 (wanted_set_level) held inside `wanted 3`, no stars
  wanted_step_drop    the same held inside `wanted 0` at 3 stars
  wanted_step_spotted a cop's report 0x12cb8e0 (wanted_spotted) held at 3 stars, 15 s into the run pad

into data/recordings/gta/<name>, then stops the game. Before the recordings it runs engine/tools/audio_peek.py.
Exit code 3 if another agent holds the lock, 4 if the replays do not build (before taking the lock).

  python3 engine/tools/gta_wanted_session.py [name ...]
"""
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402
import gtactl  # noqa: E402
import session  # noqa: E402

sys.path.insert(0, str(REPO / "engine/tools"))
import gta_held_step  # noqa: E402

OWNER = "engine-ambient"
SPECS = ["frame", "wanted", "timer", "clockweather"]
BUILD = REPO / "build"
AMBIENT_REPLAY = BUILD / "engine/tse_ambient_replay"
WIND_REPLAY = BUILD / "engine/tse_wind_replay"
STEP_REPLAY = BUILD / "engine/tse_wanted_step_replay"
HEIGHTMAP = REPO / "data/engine/cache/heightmap.tsc"
RUN = REPO / "gta-re/pads/wanted/run_curves.pad"
SHOOT = REPO / "gta-re/pads/wanted/shoot.pad"
LOGS = REPO / "data/scratch/engine-ambient"


def load(spec):
    """Loads a spec and checks the game still answers 60 frames later, so a hook that crashes it is named."""
    print(spec, ctl.send("load", str(REPO / f"gta-re/hook/specs/{spec}.spec")), flush=True)
    ctl.send("wait_frames", "60", timeout=30)
    print(f"  after {spec}:", ctl.send("frame"), flush=True)


def run_pad():
    ctl.send("script", str(RUN))
    ctl.send("wait_script", timeout=600)


def still():
    ctl.send("wait_frames", "1800", timeout=120)
    print("  wanted 0 ->", gtactl.send("wanted 0"), flush=True)
    ctl.send("wait_frames", "300", timeout=60)


def crime():
    for _ in range(2):
        print("  PLAYER_ID ->", gtactl.send("native PLAYER_ID i"), flush=True)
        print("  REPORT_CRIME ->", gtactl.send("native REPORT_CRIME v l: i:8 i:0"), flush=True)
        ctl.send("wait_frames", "120", timeout=60)
    run_pad()


def shoot():
    print("  PLAYER_PED_ID ->", gtactl.send("native PLAYER_PED_ID i"), flush=True)
    print("  GIVE_WEAPON_TO_PED ->", gtactl.send("native GIVE_WEAPON_TO_PED v l: u:453432689 i:250 b:0 b:1"), flush=True)
    ctl.send("script", str(SHOOT))
    ctl.send("wait_script", timeout=600)


def audio_walk():
    run_pad()
    print("  tp pier ->", gtactl.send("tp -1850.1 -1231.8 13.0 140", 60), flush=True)
    ctl.send("wait_frames", "1200", timeout=120)


def wind_walk():
    print("  thunder ->", gtactl.send("native SET_WEATHER_TYPE_NOW_PERSIST v s:THUNDER"), flush=True)
    audio_walk()
    print("  clear weather ->", gtactl.send("native CLEAR_WEATHER_TYPE_PERSIST v"), flush=True)


def weather_cycle():
    def native(call):
        print(f"  {call} ->", gtactl.send(f"native {call}"), flush=True)
    native("CLEAR_OVERRIDE_WEATHER v")
    native("CLEAR_WEATHER_TYPE_PERSIST v")
    native("SET_CLOCK_TIME v i:23 i:56 i:0")
    ctl.send("wait_frames", "900", timeout=120)
    native("SET_WEATHER_TYPE_OVERTIME_PERSIST v s:RAIN f:15.0")
    ctl.send("wait_frames", "1200", timeout=120)
    native("PAUSE_CLOCK v b:1")
    ctl.send("wait_frames", "300", timeout=60)
    native("PAUSE_CLOCK v b:0")
    native("ADD_TO_CLOCK_TIME v i:5 i:30 i:0")
    native("CLEAR_WEATHER_TYPE_PERSIST v")
    native("SET_WEATHER_TYPE_NOW v s:CLOUDS")
    ctl.send("wait_frames", "1200", timeout=120)


def audio_clock():
    lines = []
    # the audio clock 0x3fa02a0 and 0x3f508d8, the source of the audio variable 0x8be286cd (docs/re-gta/audio.md)
    for label, addr in (("audio clock", 0x3fa02a0), ("variable 0x8be286cd", 0x3f508d8)):
        reply = ctl.send("watchw", f"img+{addr:#x}", "4", "1500", timeout=30)
        print(f"  {label} writers ->", reply[:300], flush=True)
        lines.append(f"{label}\t{reply}")
    (REPO / "data/recordings/gta/audio_clock").mkdir(parents=True, exist_ok=True)
    (REPO / "data/recordings/gta/audio_clock/watch.txt").write_text("\n".join(lines) + "\n")


def fetch_snapshot(name, replay, args=(), rounds=40):
    """snap.bin: the game pages the replay misses on the recording, fetched until it misses none."""
    rec = REPO / "data/recordings/gta" / name
    snap, miss = rec / "snap.bin", rec / "missing.txt"
    base = int(ctl.send("base").split()[1], 16)
    snap.write_bytes(b"")
    have = set()
    for r in range(rounds):
        p = subprocess.run([str(replay), str(rec), *map(str, args), "--calls", "400", "--missing", str(miss)], capture_output=True,
                           text=True, errors="replace", timeout=1800)
        if p.returncode not in (0, 1):
            sys.exit(f"snapshot round {r}: replay failed ({p.returncode}): {p.stderr.strip()[-2000:]}")
        print(f"snapshot round {r}: {p.stdout.strip().splitlines()[-1]}", flush=True)
        want = {int(x, 16) for x in miss.read_text().split()} - have
        if not want:
            break
        with snap.open("ab") as f:
            for page in sorted(want):
                d = page - base
                try:
                    data = bytes.fromhex(ctl.send("peek", f"img+{d:#x}" if d >= 0 else f"img-{-d:#x}", "4096").split()[2])
                    f.write(struct.pack("<QQ", page, 0) + data)
                except RuntimeError as e:
                    if "unreadable" not in str(e):
                        raise
                    f.write(struct.pack("<QQ", page, 1) + bytes(4096))
        have |= want
        print(f"snapshot round {r}: fetched {len(want)} pages, {len(have)} in the snapshot", flush=True)


def held_update(name, hook="wanted_update", trigger=None):
    gta_held_step.capture(REPO / "data/recordings/gta" / name, hook, STEP_REPLAY, trigger)


def wanted_step():
    print("  wanted 2 ->", gtactl.send("wanted 2"), flush=True)
    ctl.send("wait_frames", "600", timeout=120)
    held_update("wanted_step")


def wanted_step_chase():
    print("  wanted 3 ->", gtactl.send("wanted 3"), flush=True)
    ctl.send("script", str(RUN))
    ctl.send("wait_frames", "900", timeout=120)
    held_update("wanted_step_chase")
    ctl.send("wait_script", timeout=600)


def wanted_step_hidden():
    print("  wanted 1 ->", gtactl.send("wanted 1"), flush=True)
    ctl.send("wait_frames", "300", timeout=60)
    print("  tp pier ->", gtactl.send("tp -1850.1 -1231.8 13.0 140", 60), flush=True)
    ctl.send("wait_frames", "300", timeout=60)
    held_update("wanted_step_hidden")


def wanted_step_crime():
    print("  PLAYER_ID ->", gtactl.send("native PLAYER_ID i"), flush=True)
    print("  REPORT_CRIME ->", gtactl.send("native REPORT_CRIME v l: i:8 i:0"), flush=True)
    ctl.send("wait_frames", "30", timeout=60)
    held_update("wanted_step_crime")


def wanted_step_pending():
    print("  PLAYER_ID ->", gtactl.send("native PLAYER_ID i"), flush=True)
    print("  SET_PLAYER_WANTED_LEVEL ->", gtactl.send("native SET_PLAYER_WANTED_LEVEL v l: i:3 b:0"), flush=True)
    held_update("wanted_step_pending")


def wanted_step_report():
    print("  PLAYER_ID ->", gtactl.send("native PLAYER_ID i"), flush=True)
    held_update("wanted_step_report", "wanted_report",
                lambda: print("  REPORT_CRIME ->", gtactl.send("native REPORT_CRIME v l: i:8 i:0", 600), flush=True))


def wanted_step_raise():
    print("  wanted 3 ->", gtactl.send("wanted 3"), flush=True)
    held_update("wanted_step_raise", "wanted_crime")


def wanted_step_set():
    held_update("wanted_step_set", "wanted_set",
                lambda: print("  wanted 3 ->", gtactl.send("wanted 3", 600), flush=True))


def wanted_step_level():
    held_update("wanted_step_level", "wanted_set_level",
                lambda: print("  wanted 3 ->", gtactl.send("wanted 3", 600), flush=True))


def wanted_step_drop():
    print("  wanted 3 ->", gtactl.send("wanted 3"), flush=True)
    ctl.send("wait_frames", "300", timeout=60)
    held_update("wanted_step_drop", "wanted_set_level",
                lambda: print("  wanted 0 ->", gtactl.send("wanted 0", 600), flush=True))


def wanted_step_spotted():
    print("  wanted 3 ->", gtactl.send("wanted 3"), flush=True)
    ctl.send("script", str(RUN))
    ctl.send("wait_frames", "900", timeout=120)
    held_update("wanted_step_spotted", "wanted_spotted")
    ctl.send("wait_script", timeout=600)


# name -> (wanted level, body, spec loaded before the recording, run after it while the game is up)
SCENARIOS = {"wanted_run1": (1, run_pad, None, None), "wanted_run3": (3, run_pad, None, None),
             "wanted_still": (2, still, None, None), "wanted_crime": (0, crime, None, None),
             "wanted_shoot": (0, shoot, None, None),
             "weather_cycle": (0, weather_cycle, None, None), "audio_clock": (0, audio_clock, None, None),
             "audio_walk": (0, audio_walk, "audio", lambda n: fetch_snapshot(n, AMBIENT_REPLAY, [HEIGHTMAP])),
             "wind_walk": (0, wind_walk, "wind", lambda n: fetch_snapshot(n, WIND_REPLAY))}
# name -> body that makes its own recording
HELD = {"wanted_step": wanted_step, "wanted_step_chase": wanted_step_chase, "wanted_step_hidden": wanted_step_hidden,
        "wanted_step_crime": wanted_step_crime, "wanted_step_pending": wanted_step_pending,
        "wanted_step_report": wanted_step_report, "wanted_step_raise": wanted_step_raise,
        "wanted_step_set": wanted_step_set, "wanted_step_level": wanted_step_level,
        "wanted_step_drop": wanted_step_drop, "wanted_step_spotted": wanted_step_spotted}


def main():
    names = sys.argv[1:] or list(SCENARIOS) + list(HELD)
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        # the plugin from HEAD, built while this session holds the gta5 lock (no game has the DLL loaded)
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in SPECS:
            load(s)
        subprocess.run([sys.executable, str(REPO / "engine/tools/audio_peek.py")], check=True)
        print("god 1 ->", gtactl.send("god 1"), flush=True)
        print("maxwanted 5 ->", gtactl.send("maxwanted 5"), flush=True)
        for n in names:
            session.reset()
            print(n, "wanted 0 ->", gtactl.send("wanted 0"), flush=True)
            ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
            ctl.send("wait_frames", "30")
            if n in HELD:
                HELD[n]()
                continue
            level, body, spec, after = SCENARIOS[n]
            if spec:
                load(spec)
            ctl.send("rec_start", n)
            if level:
                print(f"  wanted {level} ->", gtactl.send(f"wanted {level}"), flush=True)
            body()
            print(n, ctl.send("rec_stop"), "state:", gtactl.send("state"), flush=True)
            if after:
                after(n)
        print("wanted 0 ->", gtactl.send("wanted 0"), flush=True)
    finally:
        shutil.copy(REPO / "data/gta-re/hook.log", LOGS / "session_hook.log")
        shutil.copy(REPO / "data/gta/run/console.log", LOGS / "session_console.log")
        session.stop()


if __name__ == "__main__":
    replays = ["tse_ambient_replay", "tse_wind_replay", "tse_timer_replay", "tse_clock_weather_replay",
               "tse_wanted_step_replay"]
    if subprocess.run(["cmake", "--build", str(BUILD), "--target", *replays]).returncode != 0:
        sys.exit(4)
    lock = subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER])
    if lock.returncode != 0:
        sys.exit(3)
    main()

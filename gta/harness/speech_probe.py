#!/usr/bin/env python3
"""Trevor's fall / landing / near-miss speech in the real game (run through session.py; host disarmed).

GTA's audio stream is recorded to $TS_SESSION_DIR/speech_probe.wav (audio.py) while:
1. renders: each candidate line alone on Trevor standing: PLAY_PAIN ids, the WAVELOAD_PAIN_TREVOR fall contexts
   and TREVOR_NORMAL contexts (DurtyFree speeches.json); DOES_CONTEXT_EXIST_FOR_THIS_PED for each context
2. native falls: GTA's own fall from 4-60 m above the LSIA tarmac, a 400 m skydive with a parachute, a heli bail
3. near misses: Trevor driving past a parked car at 0.5 / 1 / 2 m gaps
Every event is marked with the plugin's frame and qpc_us; the plugin CSV (speech_probe.csv) has the speech and
fall flags per frame. speech_analyze.py turns the three into onsets and fingerprints.
"""
import json
import os
import time
from pathlib import Path

import audio
import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/speech_probe"))
SDIR.mkdir(parents=True, exist_ok=True)
send, parse = gtactl.send, gtactl.parse

X, Y = -1336.0, -2434.0  # LSIA tarmac
PARACHUTE = 0xFBAB5776
PAINS = list(range(0, 13))
PAIN_CONTEXTS = ["HIGH_FALL", "SUPER_HIGH_FALL", "DEATH_HIGH_LONG", "DEATH_HIGH_MEDIUM"]
TREVOR_CONTEXTS = ["NEAR_MISS_VEHICLE", "GET_UP_FROM_FALL", "GENERIC_SHOCKED_HIGH", "GENERIC_FRIGHTENED_HIGH",
                   "GENERIC_CURSE_HIGH", "CRASH_GENERIC"]
events: list[dict] = []


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.02)


def mark(name: str, **kw) -> None:
    r = parse(send("ping"))
    events.append({"name": name, "frame": int(r["frame"]), "qpc_us": int(r["qpc_us"]), **kw})
    print("mark", events[-1], flush=True)


def native(name: str, ret: str, *args) -> str:
    return send(f"native {name} {ret} " + " ".join(args))


def ped() -> int:
    return int(native("PLAYER_PED_ID", "i"))


def ground(x: float, y: float) -> float:
    r = parse(send(f"ray {x} {y} 200 {x} {y} -50"))
    assert r["hit"] == "1", r
    return float(r["pos"].split(",")[2])


def settle(timeout: float) -> dict:
    """Wait until the ped is on the ground, not ragdolled, for 1.5 s."""
    t = time.time()
    calm = None
    while time.time() - t < timeout:
        s = parse(send("state"))
        if s["in_air"] == "0" and s["ragdoll"] == "0":
            calm = calm or time.time()
            if time.time() - calm > 1.5:
                return s
        else:
            calm = None
        time.sleep(0.05)
    raise RuntimeError(f"ped did not settle in {timeout}s: {s}")


def heal(p: int) -> None:
    native("SET_ENTITY_HEALTH", "v", f"i:{p}", f"i:{native('GET_ENTITY_MAX_HEALTH', 'i', f'i:{p}')}", "i:0")


def drop(name: str, z0: float, h: float, god: bool, timeout: float = 30) -> None:
    p = ped()
    heal(p)
    send(f"god {int(god)}")
    send(f"tp {X} {Y} {z0 + h} 90", 60)
    mark(name, height=h, god=god)
    s = settle(timeout)
    mark(name + "_settled", state=s)
    frames(90)


def main() -> None:
    send("swing 0")
    send("wanted 0")
    send("maxwanted 0")
    send("tp {} {} 20 90".format(X, Y), 60)
    z0 = ground(X, Y)
    print("ground", z0)
    send(f"tp {X} {Y} {z0 + 1.0} 90", 60)
    frames(60)
    p = ped()
    exists = {}
    for c in PAIN_CONTEXTS + TREVOR_CONTEXTS:
        exists[c] = native("DOES_CONTEXT_EXIST_FOR_THIS_PED", "b", f"i:{p}", f"s:{c}", "b:0")
    print("context exists", exists)
    voice = native("GET_AMBIENT_VOICE_NAME_HASH", "x", f"i:{p}")

    send("log speech_probe")
    with audio.Recorder(SDIR / "speech_probe.wav") as rec:
        frames(60)
        mark("silence")
        frames(120)
        # 1. renders
        for i in PAINS:
            mark(f"pain_{i}", kind="pain", id=i)
            native("PLAY_PAIN", "v", f"i:{p}", f"i:{i}", "i:0", "i:0")
            frames(210)
        for c in PAIN_CONTEXTS:
            mark(f"voice_{c}", kind="speech_with_voice", context=c, voice="WAVELOAD_PAIN_TREVOR")
            native("PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE", "v", f"i:{p}", f"s:{c}", "s:WAVELOAD_PAIN_TREVOR",
                   "s:SPEECH_PARAMS_FORCE", "b:0")
            frames(270)
        for c in TREVOR_CONTEXTS:
            mark(f"speech_{c}", kind="speech", context=c)
            native("PLAY_PED_AMBIENT_SPEECH_NATIVE", "v", f"i:{p}", f"s:{c}", "s:SPEECH_PARAMS_FORCE_SHOUTED", "i:0")
            frames(240)
        # interruption: STOP_CURRENT_PLAYING_SPEECH 0.3 s into a long render
        mark("stop_test", kind="speech_with_voice", context="SUPER_HIGH_FALL")
        native("PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE", "v", f"i:{p}", "s:SUPER_HIGH_FALL", "s:WAVELOAD_PAIN_TREVOR",
               "s:SPEECH_PARAMS_FORCE", "b:0")
        frames(18)
        mark("stop_test_stop")
        native("STOP_CURRENT_PLAYING_SPEECH", "v", f"i:{p}")
        native("STOP_CURRENT_PLAYING_AMBIENT_SPEECH", "v", f"i:{p}")
        frames(180)

        # 2. native falls under GTA
        for h, god in [(4, False), (8, False), (15, True), (30, True), (60, True)]:
            drop(f"drop_{h}m", z0, h, god)
        p = ped()
        native("GIVE_WEAPON_TO_PED", "v", f"i:{p}", f"u:{PARACHUTE}", "i:1", "b:0", "b:1")
        drop("skydive_400m", z0, 400, True, 60)
        # heli bail at 250 m: Trevor in a hovering Maverick leaves it with the jump-out flag
        p = ped()
        native("GIVE_WEAPON_TO_PED", "v", f"i:{p}", f"u:{PARACHUTE}", "i:1", "b:0", "b:1")
        send(f"tp {X} {Y} {z0 + 250} 90", 60)
        veh = int(parse(send(f"spawn_vehicle maverick {X} {Y} {z0 + 250} 90", 30))["vehicle"])
        native("SET_PED_INTO_VEHICLE", "v", f"i:{p}", f"i:{veh}", "i:-1")
        native("SET_VEHICLE_ENGINE_ON", "v", f"i:{veh}", "b:1", "b:1", "b:0")
        native("SET_HELI_BLADES_FULL_SPEED", "v", f"i:{veh}")
        frames(60)
        mark("heli_bail", height=250)
        native("TASK_LEAVE_VEHICLE", "v", f"i:{p}", f"i:{veh}", "i:4160")
        s = settle(60)
        mark("heli_bail_settled", state=s)
        send(f"delete {veh}")
        frames(90)

        # 3. near misses: Trevor drives a Sultan at 25 m/s along +x past a parked Sultan
        send("god 1")
        for gap in (0.5, 1.0, 2.0):
            parked = int(parse(send(f"spawn_vehicle sultan {X + 60} {Y + 2.0 + gap} {z0 + 0.5} 270", 30))["vehicle"])
            car = int(parse(send(f"spawn_vehicle sultan {X} {Y} {z0 + 0.5} 270", 30))["vehicle"])
            p = ped()
            native("SET_PED_INTO_VEHICLE", "v", f"i:{p}", f"i:{car}", "i:-1")
            frames(60)
            mark(f"near_miss_{gap}m", gap=gap)
            native("SET_VEHICLE_FORWARD_SPEED", "v", f"i:{car}", "f:25")
            frames(240)
            mark(f"near_miss_{gap}m_end", state=parse(send("state")))
            native("TASK_LEAVE_VEHICLE", "v", f"i:{p}", f"i:{car}", "i:16")
            frames(30)
            send(f"delete {car}")
            send(f"delete {parked}")
            send(f"tp {X} {Y} {z0 + 1.0} 90", 60)
            frames(60)
        mark("end")
    send("log off")
    (SDIR / "speech_probe.json").write_text(json.dumps(
        {"ground_z": z0, "voice_hash": voice, "context_exists": exists, "events": events,
         "audio": json.loads(Path(str(SDIR / "speech_probe.wav") + ".json").read_text())}, indent=1))
    os.replace(ROOT / "data/gta/ctl/speech_probe.csv", SDIR / "speech_probe.csv")
    print("wrote", SDIR / "speech_probe.json")


if __name__ == "__main__":
    main()

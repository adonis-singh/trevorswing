#!/usr/bin/env python3
"""Free fall into swing in game (run through session.py; video, audio, CSV and marks go to $TS_SESSION_DIR).

Trevor falls under GTA's own physics, then RT is pressed: the host enters MSM2 Fall seeded with GTA's velocity
and airtime, the ported Fall CheckTransitions starts the swing. Runs:
  legion_drop  teleported 31 m above Legion Square, RT 0.8 s into the fall (side camera on Trevor)
  legion_high  59 m above, RT 1.6 s into the fall
  legion_short 14 m above, RT 0.45 s into the fall: GTA's fall-task scream (0.2 s in) is cut by the web attach
  roof_jump    runs off a Legion rooftop (found by a ray grid), RT 0.6 s after leaving the roof
  gta_drop_*   12 m and 45 m falls under GTA without a press (ragdoll hold; GTA speaks, the host does not)
  trav_drop_*  6, 14 and 30 m drops in traversal mode from rest (swing_enter, no RT): the host's scream (none,
               HIGH_FALL, SUPER_HIGH_FALL) and landing grunt
  heli_bail    jumps out of a hovering Maverick 69 m up with a parachute (skydive), RT 1.0 s after leaving it
  terminal     300 m above Legion Square, RT 60 m above the ground, at GTA's terminal fall speed (MSM2 fall_rt170
               presses at 42.5 m/s, faster than GTA falls)
The game's video (harness/capture.py on GTA's gamescope), audio (audio.py) and the plugin CSV (fall_swing.csv,
qpc_us per frame) are aligned through clock pairs; fall_compare.py builds the MSM2 side-by-side from them.
"""
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

import audio
import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/fall_swing"))
SDIR.mkdir(parents=True, exist_ok=True)
send, parse = gtactl.send, gtactl.parse
LX, LY, LZ = 170.0, -835.0, 31.0  # Legion Square plaza
marks: list[dict] = []


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.01)


def mark(name: str, **kw) -> dict:
    r = parse(send("ping"))
    marks.append({"name": name, "frame": int(r["frame"]), "qpc_us": int(r["qpc_us"]), **kw})
    print("mark", marks[-1], flush=True)
    return marks[-1]


def native(name: str, ret: str, *args) -> str:
    return send(f"native {name} {ret} " + " ".join(args))


def ped() -> int:
    return int(native("PLAYER_PED_ID", "i"))


def ground(x: float, y: float) -> float:
    r = parse(send(f"ray {x} {y} 400 {x} {y} -50"))
    return float(r["pos"].split(",")[2]) if r["hit"] == "1" else -1e9


def find_roof(cx: float, cy: float, half: float, step: float) -> tuple[float, float, float, float]:
    """Flat roof cell >= 15 m above the street next to a drop: (x, y, z, heading towards the drop)."""
    n = int(2 * half / step) + 1
    z = {}
    for i in range(n):
        for j in range(n):
            x, y = cx - half + i * step, cy - half + j * step
            z[i, j] = ground(x, y)
    send("clear_lines")
    street = LZ
    for (i, j), zr in sorted(z.items(), key=lambda kv: -kv[1]):
        if not street + 15 < zr < street + 60:
            continue
        for di, dj, heading in ((1, 0, 270), (-1, 0, 90), (0, 1, 0), (0, -1, 180)):
            back = z.get((i - 2 * di, j - 2 * dj))
            here = z.get((i - di, j - dj))
            drop = z.get((i + di, j + dj))
            if None in (back, here, drop):
                continue
            if abs(back - zr) < 0.3 and abs(here - zr) < 0.3 and drop < zr - 12:
                x, y = cx - half + (i - 2 * di) * step, cy - half + (j - 2 * dj) * step
                return x, y, zr, heading
    raise RuntimeError("no roof edge found")


def hold_rt(name: str, secs: float, side_cam: bool) -> list[str]:
    """RT with the stick forward for `secs`, then released until the host hands back."""
    seq = []
    send("pad rt=1 ly=1")
    mark(name + "_press")
    t = time.time()
    recam = side_cam
    while time.time() - t < secs:
        s = parse(send("swing"))
        if not seq or seq[-1] != s["state"]:
            seq.append(s["state"])
        if recam and s["active"] == "1":
            send("cam rel 3.5 1.5 0.8 55")
            recam = False
        time.sleep(0.02)
    send("pad ly=1")
    mark(name + "_release")
    t = time.time()
    while time.time() - t < 20:
        s = parse(send("swing"))
        if seq[-1] != s["state"]:
            seq.append(s["state"])
        if s["active"] == "0":
            break
        time.sleep(0.05)
    send("pad off")
    mark(name + "_end", seq=seq, status=s)
    frames(60)
    return seq


def wait_airtime(secs: float) -> None:
    t = None
    while True:
        s = parse(send("state"))
        if s["in_vehicle"] == "0" and (s["in_air"] == "1" or s["falling"] == "1"):
            t = t or time.time()
        if t and time.time() - t >= secs:
            return
        time.sleep(0.01)


def wait_below(z: float) -> None:
    while float(parse(send("state"))["pos"].split(",")[2]) > z:
        time.sleep(0.005)


def main() -> None:
    send("swing 1")
    send("god 1")
    send("wanted 0")
    send("hud 0")
    send("maxwanted 0")
    send(f"tp {LX} {LY} {LZ + 1} 200", 60)
    roof = find_roof(LX + 20, LY - 40, 60, 4)
    print("roof", roof)
    results = {"roof": roof}

    gs = subprocess.run([str(ROOT / "gta/harness/gta.sh"), "pid"], check=True, capture_output=True, text=True).stdout.strip()
    cap = subprocess.Popen([sys.executable, str(ROOT / "harness/capture.py"), gs, str(SDIR / "fall_swing.mkv"),
                            str(SDIR / "fall_swing_frames.csv")], stdout=subprocess.PIPE, text=True)
    assert cap.stdout.readline().strip() == "capturing"
    clocks = [(time.clock_gettime_ns(time.CLOCK_MONOTONIC), time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW))]
    runs = {}
    send("log fall_swing")
    with audio.Recorder(SDIR / "fall_swing.wav"):
        # legion_drop: side camera on Trevor through GTA's fall, the handover and the swing
        send(f"tp {LX} {LY} {LZ + 31} 200", 60)
        send("cam rel 3.5 1.5 0.8 55")
        mark("legion_drop_fall")
        wait_airtime(0.8)
        runs["legion_drop"] = hold_rt("legion_drop", 2.0, True)
        send("cam off")

        send(f"tp {LX} {LY} {LZ + 59} 200", 60)
        mark("legion_high_fall")
        wait_airtime(1.6)
        runs["legion_high"] = hold_rt("legion_high", 2.0, False)

        # legion_short: 14 m drop, GTA's scream starts 0.2 s in, the web attach must cut it
        send(f"tp {LX} {LY} {LZ + 14} 200", 60)
        mark("legion_short_fall")
        wait_airtime(0.45)
        runs["legion_short"] = hold_rt("legion_short", 2.0, False)

        rx, ry, rz, heading = roof
        send(f"tp {rx} {ry} {rz + 1} {heading}", 60)
        native("SET_GAMEPLAY_CAM_RELATIVE_HEADING", "v", "f:0")
        frames(30)
        mark("roof_jump_run")
        send("pad ly=1 buttons=A")  # sprint (INPUT_SPRINT is A on the pad)
        wait_airtime(0.6)
        runs["roof_jump"] = hold_rt("roof_jump", 2.0, False)

        # GTA's own falls with the mod enabled and no press: the ragdoll hold, GTA's own lines
        for h in (12, 45):
            send(f"tp {LX} {LY} {LZ + h} 200", 60)
            mark(f"gta_drop_{h}m")
            t = time.time()
            while time.time() - t < 15:
                s = parse(send("state"))
                if s["in_air"] == "0" and s["falling"] == "0" and time.time() - t > 1:
                    break
                time.sleep(0.05)
            frames(150)
            mark(f"gta_drop_{h}m_end", status=parse(send("swing")))

        trav = {}
        for h in (6, 14, 30):
            send(f"tp {LX} {LY} {LZ + h} 200", 60)
            frames(2)
            mark(f"trav_drop_{h}m")
            send("swing_enter 0 0 0")
            t = time.time()
            while parse(send("swing"))["active"] == "1" and time.time() - t < 15:
                time.sleep(0.05)
            frames(150)
            trav[f"trav_drop_{h}m"] = parse(send("swing"))
            mark(f"trav_drop_{h}m_end", status=trav[f"trav_drop_{h}m"])
        results["trav_drops"] = trav

        p = ped()
        native("GIVE_WEAPON_TO_PED", "v", f"i:{p}", "u:4222310262", "i:1", "b:0", "b:1")  # GADGET_PARACHUTE
        send(f"tp {LX} {LY} {LZ + 69} 200", 60)
        veh = int(parse(send(f"spawn_vehicle maverick {LX} {LY} {LZ + 69} 200", 30))["vehicle"])
        native("SET_PED_INTO_VEHICLE", "v", f"i:{p}", f"i:{veh}", "i:-1")
        native("SET_VEHICLE_ENGINE_ON", "v", f"i:{veh}", "b:1", "b:1", "b:0")
        native("SET_HELI_BLADES_FULL_SPEED", "v", f"i:{veh}")
        frames(60)
        mark("heli_bail_leave")
        native("TASK_LEAVE_VEHICLE", "v", f"i:{p}", f"i:{veh}", "i:4160")
        while parse(send("state"))["in_vehicle"] == "1":
            time.sleep(0.01)
        wait_airtime(1.0)
        runs["heli_bail"] = hold_rt("heli_bail", 2.0, False)
        send(f"delete {veh}")

        send(f"tp {LX} {LY} {LZ + 300} 200", 60)
        mark("terminal_fall")
        wait_below(LZ + 60)
        runs["terminal"] = hold_rt("terminal", 2.0, False)
        mark("end")
    send("log off")
    clocks.append((time.clock_gettime_ns(time.CLOCK_MONOTONIC), time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)))
    cap.send_signal(signal.SIGINT)
    cap.wait(60)
    os.replace(ROOT / "data/gta/ctl/fall_swing.csv", SDIR / "fall_swing.csv")
    results.update({"runs": runs, "marks": marks, "clocks_mono_raw_ns": clocks,
                    "audio": json.loads((SDIR / "fall_swing.wav.json").read_text())})
    (SDIR / "fall_swing.json").write_text(json.dumps(results, indent=1))
    for k, seq in runs.items():
        print(k, " ".join(seq))
        assert "swing" in seq, (k, seq)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Point launch in game (run through session.py; screenshots go to $TS_SESSION_DIR, CSV to launch.csv in gtactl.CTL).

  demo_launch.py air | ground

air: from 80 m above Legion Square (170 -835, heading 200): RT press -> fall -> swing; with RT held, an LT press
(the chord gate 0x1139300: RT held + LT pressed within 0.33 s) -> HostLaunch TM -> point_launch -> launch_jump ->
landing. The same inputs as the offline tse_game run of data/tmp/lp_tg/launch_pulse.pad.
ground: standing in Legion Square at the same spot: LT+RT -> the ground TM_TransitionPointLaunch (Idle flags 2) ->
point_launch, then A at the point -> launch_jump -> landing. The same inputs as data/tmp/lp_tg/ground_launch.pad.
Asserts that the host went through point_launch and launch_jump and handed the ped back on the ground.
"""
import csv
import os
import subprocess
import sys
import time
from pathlib import Path

import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/launch_demo"))
SDIR.mkdir(parents=True, exist_ok=True)
send, parse = gtactl.send, gtactl.parse
START = "tp 170 -835 80 200"
# data/tmp/lp_tg/launch_pulse.pad, frame for frame (pad command, frames, tag): LT pulsed with RT held, so the chord
# also lands on a frame with a perch target when GTA's frame times move the swing
PULSE = ([("pad off", 10, "start"), ("pad rt=1 ly=1", 70, "swing")]
         + [s for i in range(4) for s in (("pad rt=1 lt=1 ly=1", 10, f"chord{i}"), ("pad rt=1 ly=1", 10, f"gap{i}"))][:-1]
         + [("pad rt=1 ly=1", 40, "launch"), ("pad ly=1", 200, "jump")])
GROUND_START = "tp 170 -835 31.2 200"
# data/tmp/lp_tg/ground_launch.pad, frame for frame
GROUND_PULSE = [("pad off", 40, "stand"), ("pad rt=1 lt=1", 10, "chord"), ("pad off", 80, "zip"),
                ("pad buttons=A", 8, "launch"), ("pad off", 200, "jump")]
# (start, gameplay camera pitch relative to the ped, inputs). Standing, a relative pitch of 0 looks 8.8 deg down
# (launch7-20261001-224409); tse_game's camera is level, and the ground launch's target is 16 deg above it.
MODES = {"air": (START, 0.0, PULSE), "ground": (GROUND_START, 8.8, GROUND_PULSE)}


def shot(name: str) -> None:
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(SDIR / f"{name}.png")], check=True)


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.02)


def main() -> None:
    start, pitch, pulse = MODES[sys.argv[1]]
    send(start, 60)
    send(f"gamecam 0 {pitch}")  # tse_game's camera starts behind the ped along its heading
    send("swing 1")
    send("log launch")
    seen: list[str] = []

    def run(pad: str, n: int, tag: str) -> None:
        send(pad)
        end = int(parse(send("ping"))["frame"]) + n
        shots = 0
        while int(parse(send("ping"))["frame"]) < end:
            s = parse(send("swing"))
            if not seen or seen[-1] != s["state"]:
                seen.append(s["state"])
                if shots < 2:
                    shot(f"launch_{len(list(SDIR.glob('launch_*.png'))):02d}_{tag}_{s['state']}")
                    shots += 1
            time.sleep(0.01)

    for cmd, n, tag in pulse:
        run(cmd, n, tag)
    t = time.time()
    while parse(send("swing"))["active"] == "1" and time.time() - t < 15:
        time.sleep(0.1)
    s = parse(send("swing"))
    shot("launch_zz_end")
    send("pad off")
    send("log off")
    print("states", " ".join(seen))
    print("after", s)

    rows = list(csv.DictReader(open(gtactl.CTL / "launch.csv")))
    hosts = [r["host"] for r in rows]
    seq = [h for k, h in enumerate(hosts) if k == 0 or hosts[k - 1] != h]
    print("host sequence", " ".join(seq))
    assert "point_launch" in seq and "launch_jump" in seq, seq
    assert seq.index("launch_jump") == seq.index("point_launch") + 1, seq
    assert s["active"] == "0" and s["last_exit"] == "grounded", s


if __name__ == "__main__":
    main()

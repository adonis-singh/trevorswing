#!/usr/bin/env python3
"""Point launch in game (run through session.py; screenshots go to $TS_SESSION_DIR, CSV to data/gta/ctl/launch.csv).

From 80 m above Legion Square (170 -835, heading 200): RT press -> fall -> swing; with RT held, an LT press (the
chord gate 0x1139300: RT held + LT pressed within 0.33 s) -> HostLaunch TM -> point_launch -> launch_jump ->
landing. The same inputs as the offline tse_game run of data/tmp/lp_tg/launch_swing.pad. Asserts that the host
went through point_launch and launch_jump and handed the ped back on the ground.
"""
import csv
import os
import subprocess
import time
from pathlib import Path

import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/launch_demo"))
SDIR.mkdir(parents=True, exist_ok=True)
send, parse = gtactl.send, gtactl.parse


def shot(name: str) -> None:
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(SDIR / f"{name}.png")], check=True)


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.02)


def main() -> None:
    send("tp 170 -835 80 200", 60)
    frames(20)
    send("swing 1")
    send("log launch")
    seen: list[str] = []

    def run(pad: str, secs: float, tag: str) -> None:
        send(pad)
        t = time.time()
        shots = 0
        while time.time() - t < secs:
            s = parse(send("swing"))
            if not seen or seen[-1] != s["state"]:
                seen.append(s["state"])
                if shots < 2:
                    shot(f"launch_{len(list(SDIR.glob('launch_*.png'))):02d}_{tag}_{s['state']}")
                    shots += 1
            time.sleep(0.05)

    run("pad rt=1 ly=1", 1.7, "swing")
    run("pad rt=1 lt=1 ly=1", 0.17, "chord")
    run("pad rt=1 ly=1", 0.6, "launch")
    run("pad ly=1", 4.0, "jump")
    t = time.time()
    while parse(send("swing"))["active"] == "1" and time.time() - t < 15:
        time.sleep(0.1)
    s = parse(send("swing"))
    shot("launch_zz_end")
    send("pad off")
    send("log off")
    print("states", " ".join(seen))
    print("after", s)

    rows = list(csv.DictReader(open(ROOT / "data/gta/ctl/launch.csv")))
    hosts = [r["host"] for r in rows]
    seq = [h for k, h in enumerate(hosts) if k == 0 or hosts[k - 1] != h]
    print("host sequence", " ".join(seq))
    assert "point_launch" in seq and "launch_jump" in seq, seq
    assert seq.index("launch_jump") == seq.index("point_launch") + 1, seq
    assert s["active"] == "0" and s["last_exit"] == "grounded", s


if __name__ == "__main__":
    main()

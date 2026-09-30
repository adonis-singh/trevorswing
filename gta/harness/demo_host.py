#!/usr/bin/env python3
"""Host adapter checks in game (run through session.py; screenshots and CSV go to $TS_SESSION_DIR).

1. host status: volumes loaded; `portcheck`: msm2port self-test inside GTA with and without the game MXCSR
2. pad injection through GTA's control system: buttons and sticks read back by the host
3. mode switch: hold RT (injected), stand-in traversal swings, release RT, landing hands the ped back to GTA
4. host World ray (shape test + analytic vehicle boxes) vs plain shape test on live traffic
Asserts the checks and prints a summary.
"""
import csv
import os
import subprocess
import time
from pathlib import Path

import gtactl

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/host_demo"))
SDIR.mkdir(parents=True, exist_ok=True)
send, parse, vec = gtactl.send, gtactl.parse, gtactl.vec


def shot(name: str) -> None:
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(SDIR / f"{name}.png")], check=True)


def frames(n: int) -> None:
    start = int(parse(send("ping"))["frame"])
    while int(parse(send("ping"))["frame"]) < start + n:
        time.sleep(0.02)


def main() -> None:
    st = parse(send("swing"))
    print("host", st)
    assert int(st["volumes"]) > 0
    print("portcheck", send("portcheck"))

    # 2. pad injection with the mode switch disarmed
    send("swing 0")
    send("pad buttons=A,LB lx=0.5 ly=-1")
    frames(3)
    pr = parse(send("padread"))
    print("padread injected", pr)
    send("pad off")
    frames(3)
    pr0 = parse(send("padread"))
    print("padread off", pr0)
    assert int(pr["buttons"], 16) == 0x1100 and abs(float(pr["lx"]) - 0.5) < 0.001 and abs(float(pr["ly"]) + 1) < 0.001
    assert int(pr0["buttons"], 16) == 0 and float(pr0["lx"]) == 0

    # port/attach VolumeDatabase over the host's volumes: same count as brute force, storage order
    for x, y, z, r in [(195, -933, 30.7, 20), (195, -933, 50, 60), (-75, -819, 200, 80), (170, -835, 40, 120)]:
        q = parse(send(f"attachdb {x} {y} {z} {r}"))
        print("attachdb", x, y, z, r, q)
        assert q["query"] == q["brute"] and q["ordered"] == "1", q

    # 3. mode switch
    send("tp 170 -835 30.5 200", 60)
    frames(30)
    send("swing 1")
    send("log host_swing")
    shot("host_00_start")
    send("pad rt=1 ly=1")
    t0 = time.time()
    line_seen = False
    i = 0
    while time.time() - t0 < 6:
        s = parse(send("swing"))
        line_seen |= s["line"] == "1"
        if i % 5 == 0:
            shot(f"host_{1 + i // 5:02d}_{s['state']}")
        i += 1
        time.sleep(0.1)
    send("pad ly=1")
    t1 = time.time()
    while parse(send("swing"))["active"] == "1" and time.time() - t1 < 20:
        time.sleep(0.2)
    s = parse(send("swing"))
    shot("host_zz_landed")
    frames(30)
    send("pad off")
    send("log off")
    print("after", s)
    print("state", send("state"))
    assert line_seen, "no web line attached while RT was held"
    assert s["active"] == "0" and s["last_exit"] == "grounded", s

    rows = list(csv.DictReader(open(ROOT / "data/gta/ctl/host_swing.csv")))
    hosts = [r["host"] for r in rows]
    seq = [h for k, h in enumerate(hosts) if k == 0 or hosts[k - 1] != h]
    driven = [r for r in rows if r["host"] != "gta"]
    print(f"csv frames={len(rows)} host sequence={' '.join(seq)} driven={len(driven)} "
          f"line_frames={sum(r['line'] == '1' for r in rows)} "
          f"ragdoll_in_driven={sum(r['can_ragdoll'] == '1' for r in driven)} "
          f"can_ragdoll_after={rows[-1]['can_ragdoll']}")
    assert all(r["can_ragdoll"] == "0" for r in driven) and rows[-1]["can_ragdoll"] == "1"

    # 4. traffic: plain shape test vs host World ray, from 12 m above each car to 2 m below its origin
    send("tp 195 -933 30.7 150", 60)
    frames(60)
    cars = [c.split(":") for c in send("vehicles 90").split(";") if c]
    plain = host = box = 0
    for handle, name, pos in cars:
        x, y, z = vec(pos)
        r1 = parse(send(f"ray {x} {y} {z + 12} {x} {y} {z - 2} 2 7"))
        r2 = parse(send(f"hostray {x} {y} {z + 12} {x} {y} {z - 2}"))
        plain += r1["hit"] == "1"
        host += r2["hit"] == "1"
        box += r2.get("vehicle_box") == "1"
    print(f"traffic cars={len(cars)} shape_test_hits={plain} host_hits={host} host_box_hits={box}")
    print("gather", send("gather 195 -933 30.7 62"))
    assert host == len(cars)


if __name__ == "__main__":
    main()

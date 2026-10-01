#!/usr/bin/env python3
"""Host adapter checks in game (run through session.py; screenshots and CSV go to $TS_SESSION_DIR).

1. host status: volumes loaded; `portcheck`: msm2port self-test inside GTA with and without the game MXCSR
2. pad injection through GTA's control system: buttons and sticks read back by the host
3. mode switch: A -> MSM2 Jump, RT -> ported air CheckTransitions/TransitionSwing -> swing; release, reswing,
   swing jump, zip, launch, landing; clips per state (CSV phase check) and side-view shots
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

    # perk selection: the save's set by default, a preset plus edits, back to the save
    save = parse(send("perks"))["perks"]
    edited = parse(send("perks none,SwingLoop"))["perks"]
    print("perks save", save, "edited", edited)
    assert save != "none" and edited == "SwingLoop", (save, edited)
    assert parse(send("perks save"))["perks"] == save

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

    # 3. mode switch: GTA -> MSM2 Jump -> (ported air CheckTransitions + TransitionSwing) -> Swing, then the
    # release, reswing, swing jump, zip, point launch and landing, each with its clip
    send("tp 170 -835 30.5 200", 60)
    frames(30)
    send("swing 1")
    send("log host_swing")
    shot("host_00_start")
    seen: list[str] = []

    def run(pad: str, secs: float, tag: str, shots: int = 1) -> None:
        send(pad)
        t = time.time()
        k = 0
        while time.time() - t < secs:
            s = parse(send("swing"))
            if not seen or seen[-1] != s["state"]:
                seen.append(s["state"])
            if k < shots:
                shot(f"host_{len(list(SDIR.glob('host_*.png'))):02d}_{tag}_{s['state']}")
                k += 1
            time.sleep(0.05)

    def press(button: str, rt: float, secs: float, tag: str) -> None:
        send(f"pad rt={rt} ly=1 buttons={button}")
        frames(3)
        run(f"pad rt={rt} ly=1", secs, tag)

    # ground: A on the plaza -> Jump, RT -> swing; release and land
    press("A", 0, 0, "ground")
    run("pad rt=1 ly=1", 1.5, "ground", 2)
    run("pad ly=0", 0.2, "release")
    t = time.time()
    while parse(send("swing"))["active"] == "1" and time.time() - t < 10:
        time.sleep(0.1)
    send("pad off")
    frames(30)
    # air: GTA ped falling 30 m above the plaza -> RT press -> Fall -> swing, release, reswing, swing jump, zip,
    # point launch, fall, land
    send("tp 170 -835 60 200", 60)
    # the stick is camera-relative: behind the ped the swing heads 200 into open air; GTA's camera after the tp faced
    # 140, into a 41 m roof at 122,-894 (demo20-20261002-013850 wall-ran there)
    send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    frames(20)
    # RT is held past MSM2's swing floor hold (3 m above the street until the hero passes under the anchor).
    run("pad rt=1 ly=1", 3.0, "air", 2)
    run("pad ly=1", 0.4, "release")
    run("pad rt=1 ly=1", 2.5, "reswing", 2)
    press("A", 1, 0.1, "swingjump")
    run("pad ly=1", 0.3, "swingjump")         # RT released, else the air check reswings
    press("A", 0, 0.8, "zip")
    press("Y", 0, 1.5, "launch")
    run("pad ly=0.3", 20, "fall")
    s = parse(send("swing"))
    shot("host_zz_landed")
    frames(30)
    send("pad off")
    send("log off")
    print("states", " ".join(seen))
    print("after", s)
    assert s["active"] == "0" and s["last_exit"] == "grounded", s

    rows = list(csv.DictReader(open(gtactl.CTL / "host_swing.csv")))
    hosts = [r["host"] for r in rows]
    seq = [h for k, h in enumerate(hosts) if k == 0 or hosts[k - 1] != h]
    driven = [r for r in rows if r["host"] != "gta"]
    print(f"csv frames={len(rows)} host sequence={' '.join(seq)} driven={len(driven)} "
          f"line_frames={sum(r['line'] == '1' for r in rows)} "
          f"ragdoll_in_driven={sum(r['can_ragdoll'] == '1' for r in driven)} "
          f"can_ragdoll_after={rows[-1]['can_ragdoll']}")
    assert all(r["can_ragdoll"] == "0" for r in driven) and rows[-1]["can_ragdoll"] == "1"
    assert seq[:3] == ["gta", "jump", "swing"], seq
    first_jump = next(r for r in rows if r["host"] == "jump")
    first_swing = next(r for r in rows if r["host"] == "swing")
    dt_swing = (int(first_swing["game_ms"]) - int(first_jump["game_ms"])) / 1000
    print(f"jump->swing {dt_swing:.3f}s height_at_swing={first_swing['height']}")
    assert dt_swing >= 0.2 and float(first_swing["height"]) >= 1.5
    air = seq[seq.index("gta", 1):]
    print("air sequence", " ".join(air))
    assert air[:3] == ["gta", "fall", "swing"], air
    for st in ("swing_release", "swing_jump", "zip"):
        assert st in air, (st, air)

    # clips: swing phase = Swing_Time on the frames the swing clip plays; one-shots on their states
    sw = [r for r in rows if r["host"] == "swing" and r["anim_clip"].startswith("web_swing_") and "kick" not in r["anim_clip"]]
    playing = [r for r in sw if r["anim_playing"] == "1"]
    # The first frame of each swing clip reads time -1: the task starts at the next animation update. After that the
    # status reads the clip time before this frame's SET_ENTITY_ANIM_CURRENT_TIME applies: last frame's swing_time.
    starts = [r for r in playing if float(r["anim_time"]) < 0]
    prev = {id(r): rows[i - 1] for i, r in enumerate(rows)}
    held = [r for r in playing if float(r["anim_time"]) >= 0 and prev[id(r)]["anim_clip"] == r["anim_clip"]
            and prev[id(r)]["host"] == "swing"]
    err = [abs(float(r["anim_time"]) - float(prev[id(r)]["swing_time"])) for r in held]
    clips = sorted({r["anim_clip"] for r in rows if r["anim_clip"] != "-"})
    print(f"swing_clip_frames={len(sw)} playing={len(playing)} clip_start_frames={len(starts)} "
          f"phase_frames={len(err)} phase_err_max={max(err):.5f} clips={','.join(clips)}")
    assert len(playing) >= 0.8 * len(sw) and len(err) >= 0.8 * len(playing) and max(err) < 0.001
    assert any(c.startswith(("web_swing_release", "web_swing_jump_")) and c != "web_swing_jump_mid" for c in clips), clips
    for c in ("web_zip_fwd", "land_tocrouch"):
        assert c in clips, (c, clips)

    # side view of the clip on the line
    send("tp 170 -835 30.5 200", 60)
    frames(30)
    send("pad ly=0.6 buttons=A")
    frames(3)
    send("pad rt=1 ly=0.6")
    t = time.time()
    while parse(send("swing"))["state"] != "swing" and time.time() - t < 5:
        time.sleep(0.05)
    send("cam rel 3.5 1.5 0.8 55")
    for k in range(8):
        s = parse(send("swing"))
        shot(f"anim_side_{k}_{s['anim'].split(':')[-1]}_{float(s['anim_time']):.2f}")
        time.sleep(0.1)
    send("pad off")
    wait_until = time.time() + 20
    while parse(send("swing"))["active"] == "1" and time.time() < wait_until:
        time.sleep(0.2)
    shot("anim_side_landed")
    send("cam off")

    # 4. traffic: plain shape test vs host World ray, from 12 m above each car to 2 m below its origin
    send("tp 195 -933 30.7 150", 60)
    frames(60)
    cars = [c.split(":") for c in send("vehicles 90").split(";") if c]
    plain = host = vehicle_hits = 0
    for handle, name, pos in cars:
        x, y, z = vec(pos)
        r1 = parse(send(f"ray {x} {y} {z + 12} {x} {y} {z - 2} 2 7"))
        r2 = parse(send(f"hostray {x} {y} {z + 12} {x} {y} {z - 2}"))
        plain += r1["hit"] == "1"
        host += r2["hit"] == "1"
        vehicle_hits += r2.get("vehicle") == "1"
    print(f"traffic cars={len(cars)} shape_test_hits={plain} host_hits={host} host_vehicle_hits={vehicle_hits}")
    print("gather", send("gather 195 -933 30.7 62"))
    assert host == len(cars)


if __name__ == "__main__":
    main()

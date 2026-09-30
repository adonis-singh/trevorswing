#!/usr/bin/env python3
"""Cross-game interaction checks (docs/cross-game.md). Run through session.py; output in $TS_SESSION_DIR:
crossgame.log (measurements), screenshots, per-frame CSVs.

Every case drives Trevor through the host adapter's traversal mode (swing_enter / swing_drop), i.e. the same
velocity-driven, non-ragdoll ped the ported traversal produces, and measures what GTA does on its own:

  car      traversal ped flies into a parked Sultan at 20 m/s: car velocity change, collision flag
  ped      traversal ped flies into a standing ped at 15 m/s: ragdoll, velocity
  truck    traversal ped dropped onto a moving flatbed with its velocity: after the grounded handback, does GTA
           keep him on the truck (position in the truck frame, velocity) for 6 s
  heli     ATTACH_ENTITY_TO_ENTITY to a piloted Maverick (zip arrival), heli keeps flying; detach hands back to
           traversal with the heli's velocity, landing hands back to GTA
  shock    peds around a traversal flight, without and with ADD_SHOCKING_EVENT_FOR_ENTITY(PARACHUTER_OVERHEAD)
  wanted   wanted level 2 before a traversal swing: level and police presence after it
"""
import os
import subprocess
import sys
import time
from pathlib import Path

import gtactl as g

ROOT = Path(__file__).resolve().parents[2]
SDIR = Path(os.environ.get("TS_SESSION_DIR", ROOT / "data/gta/crossgame"))
SDIR.mkdir(parents=True, exist_ok=True)
LOG = open(SDIR / "crossgame.log", "a")
SPOT = (195.0, -933.0, 30.7, 150.0)  # Legion Square
EVENT_SHOCKING_PARACHUTER_OVERHEAD = 93  # eEventType index (alloc8or); checked with IS_SHOCKING_EVENT_IN_SPHERE
REACTION_TASKS = {80: "shock_watch", 82: "shock_goto", 83: "shock_hurryaway", 84: "shock_react_aircraft",
                  85: "shock_react", 86: "shock_backaway", 88: "shock_stop_stare", 90: "shock_threat",
                  126: "cower", 218: "smart_flee", 445: "react_and_flee", 255: "phone_move", 331: "phone",
                  427: "mobile_phone"}


def log(*a) -> None:
    s = " ".join(str(x) for x in a)
    print(s, flush=True)
    LOG.write(s + "\n")
    LOG.flush()


def shot(name: str) -> None:
    subprocess.run([str(ROOT / "gta/harness/gta.sh"), "shot", str(SDIR / f"{name}.png")], check=True)


def frames(n: int) -> None:
    start = int(g.parse(g.send("ping"))["frame"])
    while int(g.parse(g.send("ping"))["frame"]) < start + n:
        time.sleep(0.02)


def ent(e: int) -> dict:
    return g.parse(g.send(f"entity {e}"))


def me() -> int:
    return int(g.send("native PLAYER_PED_ID i"))


def wait_handback(timeout: float = 20) -> dict:
    t = time.time()
    while time.time() - t < timeout:
        s = g.parse(g.send("swing"))
        if s["active"] == "0":
            return s
        time.sleep(0.05)
    raise TimeoutError("traversal did not hand back")


def home() -> None:
    g.send("pad off")
    s = g.parse(g.send("swing"))
    if s["active"] == "1":
        g.send("pad buttons=B")
        wait_handback()
        g.send("pad off")
    g.send(f"tp {SPOT[0]} {SPOT[1]} {SPOT[2]} {SPOT[3]}", 60)
    frames(20)


def ahead(dist: float) -> tuple[float, float]:
    import math
    h = math.radians(SPOT[3])
    return SPOT[0] - math.sin(h) * dist, SPOT[1] + math.cos(h) * dist


def car() -> None:
    home()
    cx, cy = ahead(16)
    veh = int(g.parse(g.send(f"spawn_vehicle sultan {cx} {cy} {SPOT[2]} 60"))["vehicle"])
    frames(90)
    e0 = ent(veh)
    vp = g.vec(e0["pos"])
    # start 10 m from the car toward the player, 0.9 m above the car origin; 20 m/s toward the car, +3 m/s up
    dx, dy = SPOT[0] - vp[0], SPOT[1] - vp[1]
    d = (dx * dx + dy * dy) ** 0.5
    ux, uy = dx / d, dy / d
    g.send(f"native SET_ENTITY_COORDS_NO_OFFSET v i:{me()} f:{vp[0] + ux * 10} f:{vp[1] + uy * 10} f:{vp[2] + 0.9} b:0 b:0 b:0")
    g.send("log cross_car")
    g.send(f"swing_enter {-ux * 20} {-uy * 20} 3")
    samples = []
    for k in range(12):
        time.sleep(0.1)
        samples.append((k, ent(veh)["vel"], g.send(f"native HAS_ENTITY_COLLIDED_WITH_ANYTHING b i:{veh}")))
        if k == 5:
            shot("cross_car_impact")
    wait_handback()
    g.send("log off")
    e1 = ent(veh)
    moved = sum((a - b) ** 2 for a, b in zip(g.vec(e1["pos"]), vp)) ** 0.5
    peak = max(sum(v * v for v in g.vec(s[1])) ** 0.5 for s in samples)
    log(f"car: sultan={veh} before vel={e0['vel']} peak_speed_after={peak:.3f} moved={moved:.3f} m "
        f"collided_flags={''.join(s[2] for s in samples)} final={e1['pos']}")
    log("car: samples " + " | ".join(f"{s[0]}:{s[1]}" for s in samples))
    shot("cross_car_after")
    g.send(f"delete {veh}")


def ped() -> None:
    home()
    px, py = ahead(12)
    target = int(g.parse(g.send(f"spawn_ped a_m_y_business_01 {px} {py} {SPOT[2]} 0"))["ped"])
    frames(60)
    tp = g.vec(ent(target)["pos"])
    dx, dy = SPOT[0] - tp[0], SPOT[1] - tp[1]
    d = (dx * dx + dy * dy) ** 0.5
    ux, uy = dx / d, dy / d
    g.send(f"native SET_ENTITY_COORDS_NO_OFFSET v i:{me()} f:{tp[0] + ux * 8} f:{tp[1] + uy * 8} f:{tp[2] + 0.4} b:0 b:0 b:0")
    g.send("log cross_ped")
    g.send(f"swing_enter {-ux * 15} {-uy * 15} 2")
    rag = []
    for k in range(15):
        time.sleep(0.1)
        rag.append(g.send(f"native IS_PED_RAGDOLL b i:{target}"))
        if k == 4:
            shot("cross_ped_impact")
    wait_handback()
    g.send("log off")
    e1 = ent(target)
    moved = sum((a - b) ** 2 for a, b in zip(g.vec(e1["pos"]), tp)) ** 0.5
    log(f"ped: target={target} ragdoll_samples={''.join(rag)} moved={moved:.3f} m final_vel={e1['vel']}")
    shot("cross_ped_after")
    g.send(f"delete {target}")


def truck() -> None:
    home()
    road = g.parse(g.send(f"road {SPOT[0] + 40} {SPOT[1] + 40} {SPOT[2]}"))
    rp, rh = g.vec(road["pos"]), float(road["heading"])
    veh = int(g.parse(g.send(f"spawn_vehicle flatbed {rp[0]} {rp[1]} {rp[2] + 1} {rh}"))["vehicle"])
    drv = int(g.parse(g.send(f"spawn_ped_in_vehicle s_m_m_trucker_01 {veh} -1"))["ped"])
    g.send(f"native SET_PED_KEEP_TASK v i:{drv} b:1")
    g.send(f"native SET_BLOCKING_OF_NON_TEMPORARY_EVENTS v i:{drv} b:1")
    g.send(f"native TASK_VEHICLE_DRIVE_WANDER v i:{drv} i:{veh} f:9 i:786603")
    g.send(f"native SET_VEHICLE_FORWARD_SPEED v i:{veh} f:8")
    mn = g.send(f"native GET_ENTITY_MODEL x i:{veh}")
    log(f"truck: flatbed={veh} driver={drv} road={road} model={mn}")
    g.send(f"tp {rp[0]} {rp[1]} {rp[2] + 30} 0", 60)  # stream the area; the truck keeps driving
    time.sleep(2)
    e = ent(veh)
    log(f"truck: before drop pos={e['pos']} vel={e['vel']}")
    g.send("log cross_truck")
    log("truck: " + g.send(f"swing_drop {veh} 0 -2.5 4"))
    s = wait_handback(15)
    log(f"truck: handback {s['last_exit']}")
    g.send("cam rel 3 -7 3 60")
    samples = []
    for k in range(30):
        time.sleep(0.2)
        r = g.parse(g.send(f"relpos {veh}"))
        samples.append(r)
        if k in (5, 25):
            shot(f"cross_truck_ride_{k:02d}")
    g.send("log off")
    locs = [g.vec(r["local"]) for r in samples]
    on = [abs(l[0]) < 1.6 and -5.5 < l[1] < 2.5 and 0.5 < l[2] < 3.5 for l in locs]
    sp = [(sum(v * v for v in g.vec(r["vel"])) ** 0.5, sum(v * v for v in g.vec(r["evel"])) ** 0.5) for r in samples]
    log(f"truck: on_bed={sum(on)}/{len(on)} local_first={samples[0]['local']} local_last={samples[-1]['local']} "
        f"ped_speed_first/last={sp[0][0]:.2f}/{sp[-1][0]:.2f} truck_speed_first/last={sp[0][1]:.2f}/{sp[-1][1]:.2f} "
        f"ragdoll={''.join(r['ragdoll'] for r in samples)}")
    g.send("cam off")
    home()
    g.send(f"delete {drv}")
    g.send(f"delete {veh}")


def heli() -> None:
    home()
    hx, hy, hz = SPOT[0], SPOT[1] + 20, SPOT[2] + 35
    heli = int(g.parse(g.send(f"spawn_vehicle maverick {hx} {hy} {hz} 0"))["vehicle"])
    pilot = int(g.parse(g.send(f"spawn_ped_in_vehicle s_m_y_pilot_01 {heli} -1"))["ped"])
    g.send(f"native SET_VEHICLE_ENGINE_ON v i:{heli} b:1 b:1 b:0")
    g.send(f"native SET_HELI_BLADES_FULL_SPEED v i:{heli}")
    g.send(f"native SET_PED_KEEP_TASK v i:{pilot} b:1")
    tx, ty, tz = hx + 250, hy - 150, hz + 20
    g.send(f"native TASK_HELI_MISSION v i:{pilot} i:{heli} i:0 i:0 f:{tx} f:{ty} f:{tz} i:4 f:12 f:5 f:-1 "
           f"i:{int(tz) + 10} i:{int(tz) - 10} f:-1 i:0")
    time.sleep(3)
    # zip arrival: traversal mode, then GTA's own attachment to the skid
    g.send(f"swing_drop {heli} 0.8 0 -2.2")
    m = me()
    g.send("swing 0")  # disarm so the attached ped is not re-entered
    g.send("pad buttons=B")
    wait_handback()
    g.send("pad off")
    g.send(f"native ATTACH_ENTITY_TO_ENTITY v i:{m} i:{heli} i:0 f:0.8 f:0 f:-2.2 f:0 f:0 f:0 b:0 b:0 b:0 b:1 i:2 b:1 i:0")
    g.send("cam rel 6 -9 2 55")
    e0 = ent(heli)
    samples = []
    for k in range(20):
        time.sleep(0.2)
        samples.append((ent(heli)["pos"], g.send(f"native IS_ENTITY_ATTACHED_TO_ENTITY b i:{m} i:{heli}")))
        if k == 10:
            shot("cross_heli_attached")
    p0, p1 = g.vec(e0["pos"]), g.vec(samples[-1][0])
    flown = sum((a - b) ** 2 for a, b in zip(p0, p1)) ** 0.5
    log(f"heli: maverick={heli} attached={''.join(s[1] for s in samples)} flown={flown:.2f} m in 4 s "
        f"alt {p0[2]:.1f} -> {p1[2]:.1f}")
    hv = ent(heli)["vel"]
    g.send(f"native DETACH_ENTITY v i:{m} b:1 b:1")
    g.send("cam off")
    g.send("swing 1")
    g.send("log cross_heli")
    log("heli: detach -> " + g.send(f"swing_enter {hv.replace(',', ' ')}"))
    s = wait_handback(30)
    g.send("log off")
    log(f"heli: handback {s['last_exit']} state={g.send('state')}")
    shot("cross_heli_landed")
    g.send(f"delete {pilot}")
    g.send(f"delete {heli}")


def reactions(label: str) -> dict:
    counts: dict[str, int] = {}
    peds = [p.split(":") for p in g.send("peds 45").split(";") if p]
    for h, typ, _ in peds:
        for tid, name in REACTION_TASKS.items():
            if g.send(f"native GET_IS_TASK_ACTIVE b i:{h} i:{tid}") == "1":
                counts[name] = counts.get(name, 0) + 1
    log(f"shock[{label}]: peds_within_45m={len(peds)} reactions={counts}")
    return counts


def shock() -> None:
    home()
    for k in range(8):
        x, y = ahead(6 + 2 * k)
        g.send(f"spawn_ped a_m_y_business_01 {x + (k % 3 - 1) * 3} {y} {SPOT[2]} {k * 45}")
    frames(90)
    reactions("before")
    g.send(f"swing_enter 0 0 14")
    time.sleep(0.8)
    base = reactions("flight_no_event")
    wait_handback()
    frames(120)
    g.send(f"swing_enter 0 0 14")
    ev = g.send(f"native ADD_SHOCKING_EVENT_FOR_ENTITY i i:{EVENT_SHOCKING_PARACHUTER_OVERHEAD} i:{me()} f:8")
    p = g.vec(g.parse(g.send("state"))["pos"])
    insph = g.send(f"native IS_SHOCKING_EVENT_IN_SPHERE b i:{EVENT_SHOCKING_PARACHUTER_OVERHEAD} f:{p[0]} f:{p[1]} f:{p[2]} f:30")
    log(f"shock: ADD_SHOCKING_EVENT_FOR_ENTITY -> {ev} in_sphere={insph}")
    time.sleep(0.8)
    shot("cross_shock_flight")
    wait_handback()
    time.sleep(1.5)
    after = reactions("after_event")
    shot("cross_shock_after")
    log(f"shock: no_event={base} event={after}")


def wanted() -> None:
    home()
    g.send("maxwanted 5")
    log("wanted: " + g.send("wanted 2"))
    time.sleep(3)
    g.send("log cross_wanted")
    g.send("swing_enter 0 0 12")
    g.send("pad rt=1 ly=1")
    time.sleep(4)
    g.send("pad ly=1")
    wait_handback(20)
    g.send("pad off")
    g.send("log off")
    st = g.parse(g.send("state"))
    time.sleep(8)
    cops = [p for p in g.send("peds 150").split(";") if p and p.split(":")[1] == "6"]
    st2 = g.parse(g.send("state"))
    log(f"wanted: after swing wanted={st['wanted']} after 8 s wanted={st2['wanted']} cop_peds_within_150m={len(cops)}")
    shot("cross_wanted")
    g.send("wanted 0")


CASES = {"car": car, "ped": ped, "truck": truck, "heli": heli, "shock": shock, "wanted": wanted}


def main() -> None:
    g.send("god 1")
    g.send("swing 1")
    for name in sys.argv[1:] or CASES:
        log(f"=== {name}")
        try:
            CASES[name]()
        except Exception as e:  # keep going so one broken case does not hide the others
            log(f"{name}: FAILED {type(e).__name__}: {e}")
            g.send("pad off")
            g.send("log off")
    g.send("god 0")


if __name__ == "__main__":
    main()

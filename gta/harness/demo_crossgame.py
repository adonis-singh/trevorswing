#!/usr/bin/env python3
"""Cross-game interaction checks (docs/cross-game.md). Run through session.py; output in $TS_SESSION_DIR:
crossgame.log (measurements), screenshots, per-frame CSVs.

Every case drives Trevor through the host adapter's traversal mode (swing_enter / swing_drop), i.e. the same
velocity-driven, non-ragdoll ped the ported traversal produces, and measures what GTA does on its own:

  car      traversal ped flies into a parked Mule at 20 m/s: contact, host impulse, vehicle velocity
  car_native  reference: the plain GTA ped, ragdolled, thrown into the same vehicle the same way
  ped      traversal ped flies into a standing ped at 15 m/s: contact, ragdoll, velocity
  truck    traversal ped dropped onto a moving flatbed with its velocity: after the grounded handback, does GTA
           keep him on the truck (position in the truck frame, velocity) for 6 s
  heli     ATTACH_ENTITY_TO_ENTITY to a piloted Maverick (zip arrival), heli keeps flying; detach hands back to
           traversal with the heli's velocity, landing hands back to GTA
  shock    peds around a traversal leap, control vs ADD_SHOCKING_EVENT_FOR_ENTITY with several event types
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
# eEventType indices 76-123 (alloc8or eEventType.txt)
SHOCKING = dict(enumerate("""broken_glass car_alarm car_chase car_crash bicycle_crash car_pile_up car_on_car
dangerous_animal dead_body driving_on_pavement bicycle_on_pavement engine_revved explosion fire gun_fight
gunshot_fired helicopter_overhead parachuter_overhead ped_knocked_into_by_player horn_sounded in_dangerous_vehicle
injured_ped mad_driver mad_driver_extreme mad_driver_bicycle mugging non_violent_weapon_aimed_at ped_run_over
ped_shot plane_fly_by potential_blast property_damage running_ped running_stampede seen_car_stolen
seen_confrontation seen_gang_fight seen_insult seen_melee_action seen_nice_car seen_ped_killed seen_vehicle_towed
seen_weapon_threat seen_weird_ped seen_weird_ped_approaching siren studio_bomb visible_weapon""".split(), start=76))
# eTaskType (alloc8or eTaskType.txt)
REACTION_TASKS = {80: "shock_watch", 82: "shock_goto", 83: "shock_hurryaway", 84: "shock_react_aircraft",
                  85: "shock_react", 86: "shock_backaway", 88: "shock_stop_stare", 89: "shock_picture",
                  90: "shock_threat", 106: "cower_scenario", 126: "cower", 217: "scenario_flee", 218: "smart_flee",
                  445: "react_and_flee", 255: "phone_move", 331: "phone", 427: "mobile_phone"}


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


def speed(v: str) -> float:
    return sum(c * c for c in g.vec(v)) ** 0.5


def approach(target: int, height: float) -> tuple[float, float]:
    """Put the player 6 m from `target` (toward SPOT), ped origin `height` m above the ground under the target
    (flat plaza); returns the horizontal unit vector from the target to the player."""
    tp = g.vec(ent(target)["pos"])
    dx, dy = SPOT[0] - tp[0], SPOT[1] - tp[1]
    d = (dx * dx + dy * dy) ** 0.5
    ux, uy = dx / d, dy / d
    sx, sy = tp[0] + ux * 6, tp[1] + uy * 6
    gz = tp[2] - float(g.send(f"native GET_ENTITY_HEIGHT_ABOVE_GROUND f i:{target}"))
    g.send(f"native SET_ENTITY_COORDS_NO_OFFSET v i:{me()} f:{sx} f:{sy} f:{gz + height} b:0 b:0 b:0")
    return ux, uy


CONTACT_VZ = 4.0  # m/s up at entry: the traversal starts in MSM2 Fall (gravity 27) and must not land before contact


def contact(target: int, speed_ms: float, height: float, n: int, shot_name: str) -> list:
    """Traversal flight straight into `target`: start 6 m away, ped origin `height` m above the ground (more than
    1.3 m, so the traversal enters Fall, not Jump), horizontal velocity `speed_ms` toward it plus CONTACT_VZ up.
    Samples every 0.1 s: player-target touching, player velocity, target velocity, target ragdoll."""
    m = me()
    ux, uy = approach(target, height)
    g.send(f"swing_enter {-ux * speed_ms} {-uy * speed_ms} {CONTACT_VZ}")
    out = []
    for k in range(n):
        time.sleep(0.1)
        out.append({"touch": g.send(f"native IS_ENTITY_TOUCHING_ENTITY b i:{m} i:{target}"),
                    "pvel": g.parse(g.send("state"))["vel"], "tvel": ent(target)["vel"],
                    "rag": g.send(f"native IS_PED_RAGDOLL b i:{target}") if shot_name == "cross_ped_impact" else "-"})
        if k == 3:
            shot(shot_name)
    return out


CAR_MODEL = "mule"  # box truck: its side is hit 1.8 m above the road, clear of the stand-in's ground probe


def car() -> None:
    home()
    cx, cy = ahead(16)
    veh = int(g.parse(g.send(f"spawn_vehicle {CAR_MODEL} {cx} {cy} {SPOT[2]} 60"))["vehicle"])
    frames(30)
    g.send(f"native SET_VEHICLE_ON_GROUND_PROPERLY b i:{veh} f:5")
    frames(240)
    vp = g.vec(ent(veh)["pos"])
    g.send("log cross_car")
    smp = contact(veh, 20, 1.8, 12, "cross_car_impact")
    wait_handback()
    g.send("log off")
    e1 = ent(veh)
    moved = sum((a - b) ** 2 for a, b in zip(g.vec(e1["pos"]), vp)) ** 0.5
    st = g.parse(g.send("swing"))
    peak = max(speed(s['tvel']) for s in smp)
    j = g.vec(st["impulse"]) if st["impulse_vehicle"] == str(veh) else (0.0, 0.0, 0.0)
    jm = sum(c * c for c in j) ** 0.5
    log(f"car: {CAR_MODEL}={veh} touch={''.join(s['touch'] for s in smp)} moved={moved:.3f} m peak_car_speed={peak:.3f} "
        f"host_impulses={st['impulses']} impulse_vehicle={st['impulse_vehicle']} impulse={st['impulse']} "
        f"|J|={jm:.1f} kg m/s")
    log("car: player_vel " + " | ".join(s["pvel"] for s in smp))
    log("car: car_vel " + " | ".join(s["tvel"] for s in smp))
    shot("cross_car_after")
    g.send(f"delete {veh}")


def car_native() -> None:
    """Reference for the car rule: the plain GTA ped, ragdolled, thrown the same way into the same parked vehicle."""
    home()
    cx, cy = ahead(16)
    veh = int(g.parse(g.send(f"spawn_vehicle {CAR_MODEL} {cx} {cy} {SPOT[2]} 60"))["vehicle"])
    frames(30)
    g.send(f"native SET_VEHICLE_ON_GROUND_PROPERLY b i:{veh} f:5")
    frames(240)
    tp = g.vec(ent(veh)["pos"])
    m = me()
    ux, uy = approach(veh, 1.8)
    g.send(f"native SET_PED_TO_RAGDOLL b i:{m} i:3000 i:4000 i:0 b:0 b:0 b:0")
    frames(2)
    g.send(f"native SET_ENTITY_VELOCITY v i:{m} f:{-ux * 20} f:{-uy * 20} f:0")
    smp = []
    for k in range(12):
        time.sleep(0.1)
        smp.append((g.send(f"native IS_ENTITY_TOUCHING_ENTITY b i:{m} i:{veh}"), ent(veh)["vel"], g.parse(g.send("state"))["vel"]))
        if k == 3:
            shot("cross_car_native_impact")
    e1 = ent(veh)
    moved = sum((a - b) ** 2 for a, b in zip(g.vec(e1["pos"]), tp)) ** 0.5
    log(f"car_native: {CAR_MODEL}={veh} touch={''.join(s[0] for s in smp)} moved={moved:.3f} m "
        f"peak_car_speed={max(speed(s[1]) for s in smp):.3f}")
    log("car_native: player_vel " + " | ".join(s[2] for s in smp))
    log("car_native: car_vel " + " | ".join(s[1] for s in smp))
    time.sleep(3)
    g.send(f"delete {veh}")


def ped() -> None:
    home()
    px, py = ahead(12)
    target = int(g.parse(g.send(f"spawn_ped a_m_y_business_01 {px} {py} {SPOT[2]} 0"))["ped"])
    frames(60)
    tp = g.vec(ent(target)["pos"])
    g.send("log cross_ped")
    smp = contact(target, 15, 2.2, 15, "cross_ped_impact")
    wait_handback()
    g.send("log off")
    e1 = ent(target)
    moved = sum((a - b) ** 2 for a, b in zip(g.vec(e1["pos"]), tp)) ** 0.5
    log(f"ped: target={target} touch={''.join(s['touch'] for s in smp)} ragdoll={''.join(s['rag'] for s in smp)} "
        f"moved={moved:.3f} m peak_ped_speed={max(speed(s['tvel']) for s in smp):.3f}")
    log("ped: player_vel " + " | ".join(s["pvel"] for s in smp))
    shot("cross_ped_after")
    g.send(f"delete {target}")
    # ragdoll calibration: SET_PED_TO_RAGDOLL_WITH_FALL toward +x, then a known momentum on a ragdolled ped
    home()
    px, py = ahead(5)
    for kind in ("fall", "force"):
        t = int(g.parse(g.send(f"spawn_ped a_m_y_business_01 {px} {py} {SPOT[2]} 0"))["ped"])
        frames(60)
        if kind == "fall":
            g.send(f"native SET_PED_TO_RAGDOLL_WITH_FALL b i:{t} i:1500 i:2000 i:1 f:1 f:0 f:0 f:1 f:0 f:0 f:0 f:0 f:0 f:0")
        else:
            g.send(f"native SET_PED_TO_RAGDOLL b i:{t} i:1500 i:2000 i:0 b:0 b:0 b:0")
            frames(2)
            g.send(f"native APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS v i:{t} i:1 f:100 f:0 f:0 b:0 b:0 b:1 b:0")
        vs = []
        for _ in range(6):
            frames(3)
            vs.append(ent(t)["vel"])
        log(f"ped: calibration {kind}: ragdoll={g.send(f'native IS_PED_RAGDOLL b i:{t}')} vel " + " | ".join(vs))
        shot(f"cross_ped_cal_{kind}")
        g.send(f"delete {t}")


def truck(native: bool = False) -> None:
    """native: control run, the plain GTA ped put above the bed with the truck velocity, no traversal."""
    home()
    tag = "truck_native" if native else "truck"
    road = g.parse(g.send(f"road {SPOT[0] + 40} {SPOT[1] + 40} {SPOT[2]}"))
    rp, rh = g.vec(road["pos"]), float(road["heading"])
    veh = int(g.parse(g.send(f"spawn_vehicle flatbed {rp[0]} {rp[1]} {rp[2] + 1} {rh}"))["vehicle"])
    drv = int(g.parse(g.send(f"spawn_ped_in_vehicle s_m_m_trucker_01 {veh} -1"))["ped"])
    g.send(f"native SET_PED_KEEP_TASK v i:{drv} b:1")
    g.send(f"native SET_BLOCKING_OF_NON_TEMPORARY_EVENTS v i:{drv} b:1")
    g.send(f"native TASK_VEHICLE_DRIVE_WANDER v i:{drv} i:{veh} f:14 i:1074528293")
    g.send(f"native SET_VEHICLE_FORWARD_SPEED v i:{veh} f:12")
    mn = g.send(f"native GET_ENTITY_MODEL x i:{veh}")
    log(f"truck: flatbed={veh} driver={drv} road={road} model={mn}")
    g.send(f"tp {rp[0]} {rp[1]} {rp[2] + 30} 0", 60)  # stream the area; the truck keeps driving
    time.sleep(2)
    g.send(f"native SET_VEHICLE_FORWARD_SPEED v i:{veh} f:12")
    e = ent(veh)
    log(f"truck: before drop pos={e['pos']} vel={e['vel']}")
    g.send(f"log cross_{tag}")
    if native:
        m = me()
        g.send("swing 0")
        log(f"{tag}: " + g.send(f"swing_drop {veh} 0 -2.5 4"))
        g.send("pad buttons=B")
        wait_handback()
        g.send("pad off")
        ev = g.vec(ent(veh)["vel"])
        g.send(f"native SET_ENTITY_VELOCITY v i:{m} f:{ev[0]} f:{ev[1]} f:{ev[2]}")
        log(f"{tag}: traversal cancelled right after the drop, ped velocity set to the truck's {ent(veh)['vel']}")
    else:
        log(f"{tag}: " + g.send(f"swing_drop {veh} 0 -2.5 4"))
        s = wait_handback(15)
        log(f"{tag}: handback {s['last_exit']}")
    g.send("cam rel 3 -7 3 60")
    samples = []
    for k in range(30):
        time.sleep(0.2)
        r = g.parse(g.send(f"relpos {veh}"))
        samples.append(r)
        if k in (5, 25):
            shot(f"cross_{tag}_ride_{k:02d}")
    g.send("log off")
    locs = [g.vec(r["local"]) for r in samples]
    on = [abs(l[0]) < 1.6 and -5.5 < l[1] < 2.5 and 0.5 < l[2] < 3.5 for l in locs]
    sp = [(sum(v * v for v in g.vec(r["vel"])) ** 0.5, sum(v * v for v in g.vec(r["evel"])) ** 0.5) for r in samples]
    log(f"{tag}: on_bed={sum(on)}/{len(on)} local_first={samples[0]['local']} local_last={samples[-1]['local']} "
        f"ped_speed_first/last={sp[0][0]:.2f}/{sp[-1][0]:.2f} truck_speed_first/last={sp[0][1]:.2f}/{sp[-1][1]:.2f} "
        f"ragdoll={''.join(r['ragdoll'] for r in samples)}")
    log(f"{tag}: truck_speed " + " ".join(f"{t:.1f}" for _, t in sp))
    log(f"{tag}: ped_speed " + " ".join(f"{p:.1f}" for p, _ in sp))
    g.send("swing 1")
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


def reactions(peds: list[int]) -> dict:
    counts: dict[str, int] = {}
    for h in peds:
        for tid, name in REACTION_TASKS.items():
            if g.send(f"native GET_IS_TASK_ACTIVE b i:{h} i:{tid}") == "1":
                counts[name] = counts.get(name, 0) + 1
        if g.send(f"native IS_PED_FLEEING b i:{h}") == "1":
            counts["fleeing"] = counts.get("fleeing", 0) + 1
    return counts


def shock() -> None:
    """Per event type: 8 fresh peds 6-20 m ahead plus ambient peds within 40 m; a traversal leap straight up;
    the event added for the player (none = control); reaction task counts at ~1.5 s and ~4 s. The control run
    also lists the shocking events GTA itself registers around the player during the leap."""
    for ev in (0, 93, 119, 120, 108):
        home()
        spawned = []
        for k in range(8):
            x, y = ahead(6 + 2 * k)
            spawned.append(int(g.parse(g.send(f"spawn_ped a_m_y_business_01 {x + (k % 3 - 1) * 3} {y} {SPOT[2]} {k * 45}"))["ped"]))
        frames(90)
        ambient = [int(p.split(":")[0]) for p in g.send("peds 40").split(";") if p]
        ambient = [h for h in ambient if h not in spawned]
        g.send("swing_enter 0 0 14")
        if ev:
            g.send(f"native ADD_SHOCKING_EVENT_FOR_ENTITY i i:{ev} i:{me()} f:8")
        p = g.vec(g.parse(g.send("state"))["pos"])
        if not ev:
            present = [SHOCKING[t] for t in SHOCKING
                       if g.send(f"native IS_SHOCKING_EVENT_IN_SPHERE b i:{t} f:{p[0]} f:{p[1]} f:{p[2]} f:60") == "1"]
            log(f"shock[none]: GTA-registered shocking events within 60 m during the leap: {present}")
        time.sleep(1.0)
        r1s, r1a = reactions(spawned), reactions(ambient)
        shot(f"cross_shock_{ev}")
        wait_handback()
        time.sleep(1.5)
        r2s, r2a = reactions(spawned), reactions(ambient)
        name = SHOCKING.get(ev, "none")
        log(f"shock[{name}]: spawned=8 early={r1s} late={r2s} | ambient={len(ambient)} early={r1a} late={r2a}")
        for h in spawned:
            g.send(f"delete {h}")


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


CASES = {"car": car, "car_native": car_native, "ped": ped, "truck": truck, "truck_native": lambda: truck(True), "heli": heli, "shock": shock, "wanted": wanted}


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

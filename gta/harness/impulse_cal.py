#!/usr/bin/env python3
"""Vehicle jolt calibration for the cross-game impulse rule (msm2host/crossgame.cpp), run through session.py.

Reference: the plain GTA ped, ragdolled, thrown at 20 m/s into a parked Mule 1.8 m above the ground (as
demo_crossgame car_native). Rule: the traversal ped flying into the same Mule the same way (swing_enter, +4 m/s up
so the MSM2 Fall does not land first), with the jolt shape `jolt gain back delay lever`: impulse gain * J at the
touch, then -back * gain * J `delay` frames later, at the contact offset times lever. Every run traces the Mule per frame for 90 frames (`trace`).

Metrics per run: peak linear speed, peak angular speed, final and maximum displacement, frames above half the
peak speed. Writes $TS_SESSION_DIR/impulse_cal.json and prints a table.

Usage: impulse_cal.py [--native N] [--shapes gain:back:delay:lever,...]
"""
import argparse
import json
import math
import os
import time
from pathlib import Path

import demo_crossgame as dc
import gtactl as g

SDIR = Path(os.environ.get("TS_SESSION_DIR", Path(__file__).resolve().parents[2] / "data/gta/impulse_cal"))
SDIR.mkdir(parents=True, exist_ok=True)
FRAMES = 90


def parse_trace(s: str) -> list[dict]:
    rows = []
    for item in s.strip().strip(";").split(";"):
        f, d, v, w, r = item.split(":")
        rows.append({"frame": int(f), "d": [float(x) for x in d.split(",")], "v": [float(x) for x in v.split(",")],
                     "w": [float(x) for x in w.split(",")], "r": [float(x) for x in r.split(",")]})
    return rows


def norm(v: list[float]) -> float:
    return math.sqrt(sum(c * c for c in v))


def metrics(tr: list[dict]) -> dict:
    sp = [norm(r["v"]) for r in tr]
    ws = [norm(r["w"]) for r in tr]
    peak = max(sp)
    r0 = tr[0]["r"]
    return {"peak_speed": peak, "peak_ang": max(ws), "disp_final": norm(tr[-1]["d"]),
            "disp_max": max(norm(r["d"]) for r in tr), "frames_above_half": sum(s > peak / 2 for s in sp),
            "roll_range": max(abs(r["r"][1] - r0[1]) for r in tr), "pitch_range": max(abs(r["r"][0] - r0[0]) for r in tr),
            "peak_frame": sp.index(peak)}


def mule() -> int:
    dc.home()
    cx, cy = dc.ahead(16)
    veh = int(g.parse(g.send(f"spawn_vehicle {dc.CAR_MODEL} {cx} {cy} {dc.SPOT[2]} 60"))["vehicle"])
    dc.frames(30)
    g.send(f"native SET_VEHICLE_ON_GROUND_PROPERLY b i:{veh} f:5")
    dc.frames(240)
    return veh


def native_run() -> list[dict]:
    veh = mule()
    m = dc.me()
    ux, uy = dc.approach(veh, 1.8)
    g.send(f"native SET_PED_TO_RAGDOLL b i:{m} i:3000 i:4000 i:0 b:0 b:0 b:0")
    dc.frames(2)
    g.send(f"native SET_ENTITY_VELOCITY v i:{m} f:{-ux * 20} f:{-uy * 20} f:0")
    tr = parse_trace(g.send(f"trace {veh} {FRAMES}", 30))
    time.sleep(3)
    g.send(f"delete {veh}")
    return tr


def rule_run(gain: float, back: float, delay: int, lever: float) -> tuple[list[dict], dict]:
    g.send(f"jolt {gain} {back} {delay} {lever}")
    veh = mule()
    ux, uy = dc.approach(veh, 1.8)
    g.send(f"swing_enter {-ux * 20} {-uy * 20} {dc.CONTACT_VZ}")
    tr = parse_trace(g.send(f"trace {veh} {FRAMES}", 30))
    dc.wait_handback()
    st = g.parse(g.send("swing"))
    g.send(f"delete {veh}")
    return tr, {"impulses": st["impulses"], "impulse_vehicle": st["impulse_vehicle"] == str(veh),
                "impulse": st["impulse"], "impulse_at": st["impulse_at"]}


SCORED = ("peak_speed", "peak_ang", "disp_final", "disp_max")


def score(m: dict, ref: dict) -> float:
    """Sum of |log ratio| to the native mean over SCORED, plus the pulse width error in units of the native width."""
    return (sum(abs(math.log(m[k] / ref[k])) for k in SCORED)
            + abs(m["frames_above_half"] - ref["frames_above_half"]) / ref["frames_above_half"])


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--native", type=int, default=2)
    ap.add_argument("--shapes", default="4:0:0:1,8:0:0:1,8:0.9:1:1,8:0.9:1:0.3,12:0.9:1:0.5,12:0.95:2:0.5,16:0.9:1:0.3")
    args = ap.parse_args()
    g.send("god 1")
    g.send("wanted 0")
    g.send("maxwanted 0")
    runs = []
    for i in range(args.native):
        tr = native_run()
        runs.append({"kind": "native", "metrics": metrics(tr), "trace": tr})
        print("native", i, json.dumps(runs[-1]["metrics"]), flush=True)
    for spec in args.shapes.split(","):
        gain, back, delay, lever = spec.split(":")
        tr, host = rule_run(float(gain), float(back), int(delay), float(lever))
        runs.append({"kind": "rule", "gain": float(gain), "back": float(back), "delay": int(delay),
                     "lever": float(lever), "host": host,
                     "metrics": metrics(tr), "trace": tr})
        print("rule", spec, json.dumps(host), json.dumps(runs[-1]["metrics"]), flush=True)
    nat = [r["metrics"] for r in runs if r["kind"] == "native"]
    ref = {k: sum(m[k] for m in nat) / len(nat) for k in SCORED + ("frames_above_half",)}
    for r in runs:
        r["score"] = score(r["metrics"], ref)
    (SDIR / "impulse_cal.json").write_text(json.dumps({"reference": ref, "runs": runs}, indent=1))
    print(f"{'run':22s} {'peak m/s':>9s} {'peak rad/s':>10s} {'disp_fin':>9s} {'disp_max':>9s} {'>half':>6s} {'roll':>6s} "
          f"{'score':>6s}")
    for r in runs:
        m = r["metrics"]
        name = "native" if r["kind"] == "native" else f"rule {r['gain']:g}:{r['back']:g}:{r['delay']}:{r['lever']:g}"
        print(f"{name:22s} {m['peak_speed']:9.3f} {m['peak_ang']:10.3f} {m['disp_final']:9.4f} {m['disp_max']:9.4f} "
              f"{m['frames_above_half']:6d} {m['roll_range']:6.2f} {r['score']:6.2f}")
    best = min((r for r in runs if r["kind"] == "rule"), key=lambda r: r["score"])
    print(f"best rule {best['gain']:g}:{best['back']:g}:{best['delay']}:{best['lever']:g} score {best['score']:.2f}")


if __name__ == "__main__":
    main()

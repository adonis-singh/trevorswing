#!/usr/bin/env python3
"""The web throw's direction and the arm that holds its line, from a combat_check.py session (Y held at a ped or a vehicle).

  throw_check.py SESSION_DIR [--vehicle]

Direction: the thrown thing's horizontal velocity at its release (a ped: the first row it is no longer carried, from the csv's enemy column; a vehicle: the
first row of the straight run that follows the circle) against the camera's horizontal forward at that row (cam_rz, the camera the player sees) and, for
comparison, against the camera at the press and against Trevor's heading at the release.
Arm: per row of web_whip with a carried thing, the angle between Trevor's right forearm (SKEL_R_Forearm to SKEL_R_Hand) and the web line it holds (the rope's
near end to its far end), and the angle between the line and the hand -> thing direction. Prints the worst and the mean over the spin rows.
"""
import argparse
import csv
import math
import sys
from pathlib import Path

from hand_travel import bone_index, load


def yaw_fwd(deg: float) -> tuple[float, float]:
    a = math.radians(deg)
    return (-math.sin(a), math.cos(a))  # GTA heading / camera yaw 0 = +y, positive turns left


def ang(a: tuple, b: tuple) -> float:
    la, lb = math.hypot(*a), math.hypot(*b)
    if la < 1e-6 or lb < 1e-6:
        return 180.0
    return math.degrees(math.acos(max(-1.0, min(1.0, (a[0] * b[0] + a[1] * b[1]) / (la * lb)))))


def ang3(a: list, b: list) -> float:
    la, lb = math.sqrt(sum(x * x for x in a)), math.sqrt(sum(x * x for x in b))
    if la < 1e-6 or lb < 1e-6:
        return 180.0
    return math.degrees(math.acos(max(-1.0, min(1.0, sum(x * y for x, y in zip(a, b)) / (la * lb)))))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("session", type=Path)
    ap.add_argument("--vehicle", action="store_true")
    a = ap.parse_args()
    rows, bones = load(a.session)
    by_frame = {int(r["frame"]): i for i, r in enumerate(rows)}
    world: dict[int, dict[int, tuple]] = {}
    for r in csv.DictReader(open(a.session / "combat_world.csv")):
        world.setdefault(int(r["id"]), {})[int(r["frame"])] = (float(r["x"]), float(r["y"]), float(r["z"]))
    kind = "v" if a.vehicle else "p"
    ids = {int(r["id"]) for r in csv.DictReader(open(a.session / "combat_world.csv")) if r["kind"] == kind}
    whip = [i for i, r in enumerate(rows) if r["host"] == "web_whip"]
    if not whip:
        print("no web_whip")
        sys.exit(1)
    w0, w1 = whip[0], whip[-1]
    # the thing: a ped is the one the bot host row names (the csv's enemy column); a vehicle the one nearest Trevor when the state starts
    if a.vehicle:
        f0 = int(rows[w0]["frame"])
        thing = min((i for i in ids if f0 in world[i]), key=lambda i: math.dist(world[i][f0][:2], (float(rows[w0]["x"]), float(rows[w0]["y"]))))
    else:
        thing = next(int(rows[i]["enemy"].split(":")[0]) for i in whip if rows[i]["enemy"].split(":")[0].isdigit())
    pts = world[thing]

    def pos(i: int):
        return pts.get(int(rows[i]["frame"]))

    def step(i: int):
        p, q = pos(i), pos(i + 1)
        return None if p is None or q is None else (q[0] - p[0], q[1] - p[1])

    release = None
    if not a.vehicle:
        carried = [i for i in range(w0, w1 + 1) if rows[i]["enemy"].split(":")[1:2] == ["7"]]
        release = carried[-1] + 1 if carried else None
    else:
        for i in range(w0, w1 - 10):
            s = [step(j) for j in range(i, i + 8)]
            if all(x is not None and math.hypot(*x) > 0.3 for x in s) and all(ang(s[0], x) < 4.0 for x in s):
                dh = math.dist(pos(i)[:2], (float(rows[i]["x"]), float(rows[i]["y"])))
                if dh > 3.0:
                    release = i
                    break
    if release is None:
        print("no release found")
        sys.exit(1)
    # the velocity over the 4 rows after the release (a ragdoll or a car; contact with the world aside)
    p0, p1 = pos(release), pos(release + 4)
    v = (p1[0] - p0[0], p1[1] - p0[1])
    cam = lambda i: yaw_fwd(float(rows[i]["cam_rz"]))
    heading = lambda i: yaw_fwd(float(rows[i]["heading"]))
    press = next(i for i in range(len(rows)) if "Y" in rows[i].get("buttons", "") or int(rows[i]["buttons"], 0) & 0x8000)
    to_cam = [ang(v, cam(release + k)) for k in (-2, -1, 0, 1)]
    print(f"thing {thing} ({'vehicle' if a.vehicle else 'ped'}), web_whip rows {w0}..{w1} (frames {rows[w0]['frame']}..{rows[w1]['frame']}), released at row {release}")
    print(f"DIRECTION: velocity {math.hypot(*v) / (4 * 1/60):.1f} m/s horizontal; angle to the camera forward at the rows release-2..+1: "
          + " ".join(f"{x:.1f}" for x in to_cam) + f" deg; to the camera at the press {ang(v, cam(press)):.1f}; to Trevor's heading at the release {ang(v, heading(release)):.1f}")
    turn = ang(cam(press), cam(release))
    print(f"          the camera turned {turn:.1f} deg between the press and the release; Trevor's heading vs the camera at the release {ang(heading(release), cam(release)):.1f} deg")

    pre = pos(release - 3)
    vin = (p0[0] - pre[0], p0[1] - pre[1])
    print(f"          the three rows before the release it moved {math.hypot(*vin) / (3 / 60):.1f} m/s, {ang(vin, v):.1f} deg off the throw's direction (a snap sideways if large)")
    later = []
    for k in (10, 20, 40, 80):
        q = pos(release + k) if release + k < len(rows) else None
        later.append(f"+{k / 60:.2f}s {math.dist(p0[:2], q[:2]):.1f} m {ang((q[0] - p0[0], q[1] - p0[1]), cam(release)):.1f} deg" if q else f"+{k / 60:.2f}s -")
    print("          where it is later (distance from the release point, angle off the camera at the release): " + "; ".join(later))
    idx = bone_index()
    arm, line_vs_thing, spin_rows = [], [], []
    webs: dict[int, list] = {}
    for r in csv.DictReader(open(a.session / "combat_webs.csv")):
        if int(r["kind"]) >= 0:
            webs.setdefault(int(r["frame"]), []).append(r)
    for i in range(w0, release):
        fr = int(rows[i]["frame"])
        b = bones.get(fr)
        if not b or fr not in webs:
            continue
        el = b[idx["SKEL_R_Forearm"] * 6:idx["SKEL_R_Forearm"] * 6 + 3]
        ha = b[idx["SKEL_R_Hand"] * 6:idx["SKEL_R_Hand"] * 6 + 3]
        # the rope whose near end is nearest the right hand
        rope = min(webs[fr], key=lambda r: math.dist((float(r["near_x"]), float(r["near_y"]), float(r["near_z"])), ha))
        near = [float(rope["near_x"]), float(rope["near_y"]), float(rope["near_z"])]
        far = [float(rope["far_x"]), float(rope["far_y"]), float(rope["far_z"])]
        if math.dist(near, ha) > 0.8:
            continue
        fore = [ha[k] - el[k] for k in range(3)]
        line = [far[k] - near[k] for k in range(3)]
        t = pos(i)
        to_thing = [t[0] - ha[0], t[1] - ha[1], 0.0]
        arm.append((i, ang3(fore, line), ang3([line[0], line[1], 0.0], to_thing)))
    if arm:
        print(f"ARM: {len(arm)} rows with a rope on the right hand before the release: forearm-to-line angle mean {sum(x[1] for x in arm) / len(arm):.1f} max {max(x[1] for x in arm):.1f} deg; "
              f"line-to-thing (horizontal) mean {sum(x[2] for x in arm) / len(arm):.1f} max {max(x[2] for x in arm):.1f} deg")
        for i, f1, f2 in arm[:: max(1, len(arm) // 14)]:
            h = float(rows[i]["heading"])
            print(f"   row {i - w0:3d} heading {h:7.1f} forearm-line {f1:6.1f} line-thing {f2:6.1f}")
    else:
        print("ARM: no rope on the right hand")


if __name__ == "__main__":
    main()

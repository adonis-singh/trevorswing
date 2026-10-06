"""Whole-map host check on a booted GTA (run through session.py). At each spot: tp, wait until the host's collision
square covers the spot, then (1) run + jump + RT hold + release + jump + land, (2) face the nearest wall the host's
own map rays find, run at it, jump and hold RT, (3) run at each of the 3 nearest walls with RT held from the start
(the first entry after the padscript start is a sprint mount). Each test is logged (plugin CSV) and checked with feelcheck.checks; the
state sequence, frame times (CSV dt) and the game's RSS are printed. Writes $TS_SESSION_DIR/wholemap.json.
`travel[:spot[:seconds]]` swings forward (the spot's heading) for `seconds` (default 56) from the spot (default legion)
after a stop at Legion Square and lists the collision squares swapped in on the way (travel:fwy_south starts 290 m from
Legion's square: 2-3 swaps).
Usage: session.py --owner O --name wholemap gta/harness/wholemap_check.py [spot | travel[:spot[:seconds]] ...]  (default: every spot)"""
import json
import math
import os
import re
import subprocess
import sys
import time
from pathlib import Path

import feelcheck
import gtactl
import gtalock

SD = Path(os.environ["TS_SESSION_DIR"])
F = 32767
SPOTS = {  # x y z (ground, tse_ray on cache_host_world) heading
    "legion": (195.0, -933.0, 29.7, 150.0),
    "fwy_south": (195.0, -1223.0, 37.3, 180.0),  # freeway 290 m south of Legion Square, facing south
    "vinewood_blvd": (300.0, 200.0, 103.3, 0.0),
    "delperro": (-1640.0, -1060.0, 12.2, 230.0),
    "paleto": (-150.0, 6400.0, 30.5, 45.0),
    "sandy": (1900.0, 3800.0, 31.3, 120.0),
    "sandy_hangars": (1650.0, 3550.0, 34.6, 0.0),  # the densest swing volumes of Sandy Shores (26 in 100 m)
    "vinewood_hill": (700.0, 1200.0, 326.6, 0.0),
    "grapeseed": (1700.0, 4800.0, 40.8, 0.0),
    "harmony": (550.0, 2700.0, 41.2, 0.0),
}
ROUTES = {  # travel starts only: x y z heading (the direction swung in)
    "legion": SPOTS["legion"],
    "fwy_south": SPOTS["fwy_south"],
    "legion_north": (195.0, -933.0, 29.7, 0.0),  # north through downtown and Vinewood to the hills
    "legion_west": (195.0, -933.0, 29.7, 90.0),  # west through Little Seoul and Vespucci to the beach
    "delperro_east": (-1640.0, -1060.0, 12.2, 270.0),  # east from the pier through Del Perro and Rockford Hills
}
PADS = {
    "swing": ["20 - 0 0 0 0 0 0", f"40 - 0 0 0 {F} 0 0", f"6 A 0 0 0 {F} 0 0", f"20 - 0 0 0 {F} 0 0",
              f"70 - 0 255 0 {F} 0 0", f"20 - 0 0 0 {F} 0 0", f"8 A 0 0 0 {F} 0 0", "160 - 0 0 0 0 0 0"],
    "wallrun": ["20 - 0 0 0 0 0 0", f"30 - 0 0 0 {F} 0 0", f"6 A 0 0 0 {F} 0 0", f"220 - 0 255 0 {F} 0 0",
                "160 - 0 0 0 0 0 0"],
    # run at the wall with RT held from the start: the first entry after the padscript start (Host::restart) is a
    # sprint mount from GTA's ground
    "mount": ["20 - 0 0 0 0 0 0", f"240 - 0 255 0 {F} 0 0", "160 - 0 0 0 0 0 0"],
}
for k, rows in PADS.items():
    (SD / f"{k}.pad").write_text(f"# wholemap_check {k}\n# frames buttons lt rt lx ly rx ry\n" + "\n".join(rows) + "\n")


def travel_pad(seconds: float) -> str:
    """Swing forward for `seconds` (RT 70 frames, A (swing jump), 8 frames, repeated: 84 frames a cycle): far enough
    from the start to make the host build and swap in collision squares during the traversal."""
    rows = ["20 - 0 0 0 0 0 0", f"30 - 0 0 0 {F} 0 0", f"6 A 0 0 0 {F} 0 0"] + \
        [f"70 - 0 255 0 {F} 0 0", f"6 A 0 0 0 {F} 0 0", f"8 - 0 0 0 {F} 0 0"] * round(seconds * 60 / 84) + ["200 - 0 0 0 0 0 0"]
    path = SD / f"travel_{round(seconds)}.pad"
    path.write_text(f"# wholemap_check travel {seconds} s\n# frames buttons lt rt lx ly rx ry\n" + "\n".join(rows) + "\n")
    return path.name


def rss_mb() -> int:
    pre = f"WINEPREFIX={gtalock.PREFIX}".encode()
    best = 0
    for env in Path("/proc").glob("[0-9]*/environ"):
        try:
            e = env.read_bytes().split(b"\0")
            if not any(v == pre or v.startswith(pre + b"/") for v in e):
                continue
            st = (env.parent / "status").read_text()
        except (PermissionError, FileNotFoundError, ProcessLookupError):
            continue
        m = re.search(r"VmRSS:\s+(\d+)", st)
        if m:
            best = max(best, int(m[1]) // 1024)
    return best


def wait_reply(cid: int, pos: int, timeout: float) -> str:
    deadline = time.time() + timeout
    while time.time() < deadline:
        lines, pos = gtactl.out_lines(pos)
        for line in lines:
            rid, status, *rest = line.split(" ", 2)
            if rid == str(cid):
                if status == "err":
                    raise gtactl.GtaError(rest[0] if rest else "")
                return rest[0] if rest else ""
        time.sleep(0.02)
    raise TimeoutError(f"no reply to {cid}")


def status() -> dict:
    return gtactl.parse(gtactl.send("swing"))


def covered(x, y) -> bool:
    c = [float(v) for v in status()["cover"].split(",")]
    return c[0] <= x <= c[2] and c[1] <= y <= c[3]


me = gtactl.send("native PLAYER_PED_ID i")


def place(x, y, z, h):
    if status()["active"] == "1":
        gtactl.send("swing_exit")
    gtactl.send(f"tp {x} {y} {z + 1.0} {h}", 60)
    gtactl.send(f"native SET_ENTITY_HEALTH v i:{me} i:200 i:0")
    time.sleep(1.5)
    gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_HEADING v f:0")
    gtactl.send("native SET_GAMEPLAY_CAM_RELATIVE_PITCH v f:0 f:1")


def run_pad(name: str, pad: str, shots: list[float]) -> dict:
    """Log `name`, play pad, take screenshots at the given seconds after the start; feelcheck the log."""
    gtactl.send(f"log {name}")
    time.sleep(0.3)
    pos = gtactl.out_size()
    cid = gtactl.post(f"padscript {SD / pad}")
    t0 = time.time()
    for i, t in enumerate(shots):
        time.sleep(max(0.0, t0 + t - time.time()))
        subprocess.run([str(Path.cwd() / "gta.sh"), "shot", str(SD / f"{name}_{i}.png")], check=False)
    wait_reply(cid, pos, 60)
    time.sleep(3.5)  # the landing window feelcheck looks at (2 s after the hand-back)
    gtactl.send("log off")
    log = gtalock.CTL / name
    rows, root = feelcheck.load(log)
    frames = sorted(set(rows) & set(root))
    seq = []
    for s in frames:
        h = rows[s]["host"]
        if not seq or seq[-1] != h:
            seq.append(h)
    dts = sorted(float(rows[s]["dt"]) * 1000 for s in frames)
    chk = feelcheck.checks(rows, root, frames)
    last = rows[frames[-1]]
    return {"states": seq, "feelcheck_pass": chk["pass"], "feelcheck": chk,
            "dt_ms": {"median": round(dts[len(dts) // 2], 2), "p99": round(dts[int(len(dts) * 0.99)], 2),
                      "max": round(dts[-1], 2), "frames": len(dts)},
            "end": {"on_foot": last["on_foot"], "ragdoll": last["ragdoll"], "x": last["x"], "y": last["y"], "z": last["z"]}}


def walls(x, y, z):
    """Wall hits of the host's map rays from the ped's chest, 16 directions, 5-25 m, nearest first."""
    out = []
    for k in range(16):
        a = 2 * math.pi * k / 16
        dx, dy = math.cos(a), math.sin(a)
        r = gtactl.parse(gtactl.send(f"hostray {x} {y} {z + 1.0} {x + 30 * dx} {y + 30 * dy} {z + 1.0}"))
        if r["hit"] != "1":
            continue
        n = [float(v) for v in r["normal"].split(",")]
        d = float(r["dist"])
        if abs(n[2]) < 0.3 and 5.0 <= d <= 25.0:
            out.append((d, math.degrees(math.atan2(-dx, dy)) % 360))
    return sorted(out)


result = {"boot_rss_mb": rss_mb(), "spots": {}}
gtactl.send("swing 1")
print("boot rss MB", result["boot_rss_mb"], flush=True)

travels = 0


def travel(start="legion", seconds="56"):
    """The travel pad (`seconds` of swinging) from ROUTES[start] after a stop at Legion Square (so the square in use is
    Legion's: from the freeway 290 m south of it the next square is built and swapped in during the traversal); the
    host's cover box polled every 0.25 s (each change is a swapped square). On a hang the plugin's hang.txt has the
    stacks (hangwatch.cpp writes it 3 s into the hang; session.py keeps it)."""
    global travels
    travels += 1
    log = f"wm_travel{travels}_{start}"
    place(*SPOTS["legion"])
    time.sleep(1.0)
    x, y, z, h = ROUTES[start]
    place(x, y, z, h)
    pad = travel_pad(float(seconds))
    gtactl.send(f"log {log}")
    time.sleep(0.3)
    pos = gtactl.out_size()
    cid = gtactl.post(f"padscript {SD / pad}")
    covers, shots, t0 = [], 0, time.time()
    while True:
        try:
            wait_reply(cid, pos, 0.25)
            break
        except TimeoutError:
            pass
        try:
            st = status()
        except TimeoutError:
            print(f"travel: the plugin stopped answering {time.time() - t0:.1f} s in; squares so far {covers}", flush=True)
            raise
        if not covers or covers[-1][1] != st["cover"]:
            covers.append((round(time.time() - t0, 2), st["cover"], st["state"], st["pos"] if "pos" in st else ""))
            print(f"  square {covers[-1]}", flush=True)
        if time.time() - t0 > 4 * shots + 2 and shots < 8:
            subprocess.run([str(Path.cwd() / "gta.sh"), "shot", str(SD / f"{log}_{shots}.png")], check=False)
            shots += 1
        if time.time() - t0 > float(seconds) + 64:
            raise TimeoutError("travel pad did not finish")
    time.sleep(3.5)
    gtactl.send("log off")
    rows, root = feelcheck.load(gtalock.CTL / log)
    frames = sorted(set(rows) & set(root))
    seq = [rows[s]["host"] for s in frames if s == frames[0] or rows[s]["host"] != rows[s - 1]["host"]]
    far = max(math.hypot(float(rows[s]["x"]) - x, float(rows[s]["y"]) - y) for s in frames)
    slow = [(s - frames[0], rows[s]["host"], round(float(rows[s]["dt"]) * 1000)) for s in frames if float(rows[s]["dt"]) > 0.034]
    r = {"states": seq, "farthest_m": round(far), "covers": covers, "slow_frames": slow, "rss_mb": rss_mb(),
         "feelcheck_pass": feelcheck.checks(rows, root, frames)["pass"]}
    print(f"travel: farthest {r['farthest_m']} m, squares {len(covers)}: {covers}\n  states {seq}\n  frames over 34 ms {slow} rss={r['rss_mb']}MB", flush=True)
    return r


for name in sys.argv[1:] or SPOTS:
    if name.startswith("travel"):
        r = travel(*name.split(":")[1:])
        result[f"{name}#{travels}"] = r
        continue
    x, y, z, h = SPOTS[name]
    place(x, y, z, h)
    t0 = time.time()
    while not covered(x, y) and time.time() - t0 < 30:
        time.sleep(0.2)
    r = {"cover": status()["cover"], "covered": covered(x, y), "wait_s": round(time.time() - t0, 1)}
    r["swing"] = run_pad(f"wm_{name}_swing", "swing.pad", [1.5, 2.2, 3.0, 4.5])
    r["rss_mb"] = rss_mb()
    place(x, y, z, h)
    w = walls(x, y, z)
    r["walls"] = w[:5]
    r["wallrun"] = []
    for d, wh in w[:3]:
        place(x, y, z, wh)
        t = run_pad(f"wm_{name}_wallrun{len(r['wallrun'])}", "wallrun.pad", [1.5, 2.5, 3.5])
        t["wall"] = [round(d, 1), round(wh)]
        r["wallrun"].append(t)
        if "wall_run" in t["states"]:
            break
    r["mount"] = []
    for d, wh in w[:3]:
        place(x, y, z, wh)
        t = run_pad(f"wm_{name}_mount{len(r['mount'])}", "mount.pad", [1.5, 2.5, 3.5])
        t["wall"] = [round(d, 1), round(wh)]
        r["mount"].append(t)
    r["rss_end_mb"] = rss_mb()
    result["spots"][name] = r
    wr = r["wallrun"][-1]["states"] if r["wallrun"] else "no wall"
    print(f"{name}: covered={r['covered']} wait={r['wait_s']}s cover={r['cover']} rss={r['rss_mb']}MB\n"
          f"  swing: {r['swing']['states']} feel={r['swing']['feelcheck_pass']} dt={r['swing']['dt_ms']} end={r['swing']['end']}\n"
          f"  wallrun: {wr} feel={[t['feelcheck_pass'] for t in r['wallrun']]} walls={r['walls'][:3]}\n"
          f"  mount: {[t['states'] for t in r['mount']]}", flush=True)
(SD / "wholemap.json").write_text(json.dumps(result, indent=1))

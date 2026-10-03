#!/usr/bin/env python3
"""Records a scripted drive with gta-re/hook/specs/vehicle.spec (engine-vehicle session must be running).

  python3 engine/tools/vehicle/record_drive.py <session name> [pad] [--traffic] [--spec PATH ...] [--no-sim]
                                              (default pad engine/tools/vehicle/pads/drive1.pad)
--traffic records the traffic cars instead of the player's: vehicle.spec with its player-car `when` lines replaced by
`sample 7` (every 7th call of any vehicle, under the same per-frame caps), written to data/engine/vehicles/traffic.spec.
Spawns a Sultan, seats Trevor, puts the car on the road node near (260,-990), then records the pad script into
data/recordings/gta/<session name>/ (with sheet.png, 9 game screenshots across the drive) and dumps the game's
memory right after it (memory.bin, for fetch_snapshot.py).
Additional specs load before seating the driver; recording includes seat/task creation and the scripted drive.
Unless --no-sim is supplied, with the throttle held for 60 frames, captures one simulator step 0x1080ae0 with the car driving
(gta_held_step.py, simulator.spec sim_step) into data/recordings/gta/<session name>-sim for tse_simulator_replay.
"""
import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from session import ENV, HARNESS, REPO, gta, re  # noqa: E402  (before gta_held_step, which puts gta-re/ and its session.py first)

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument("name")
ap.add_argument("pad", nargs="?", type=Path, default=REPO / "engine/tools/vehicle/pads/drive1.pad")
ap.add_argument("--traffic", action="store_true")
ap.add_argument("--spec", action="append", type=Path, default=[])
ap.add_argument("--no-sim", action="store_true")
args = ap.parse_args()
from watch_drive import reset  # noqa: E402  (queries the live game; --help must exit before this import)
name, pad = args.name, args.pad.resolve()
spec = REPO / "gta-re/hook/specs/vehicle.spec"
if args.traffic:
    lines = spec.read_text().splitlines()
    player = [i for i, l in enumerate(lines) if l.startswith("  when ") and "0x434a958" in l]
    for i in player:
        lines[i] = "  sample 7"
    spec = REPO / "data/engine/vehicles/traffic.spec"
    spec.write_text("\n".join(lines) + "\n")
    print("traffic spec:", len(player), "player-car filters replaced")

specs = [REPO / "gta-re/hook/specs/frame.spec", spec, *[p.resolve() for p in args.spec]]
rec = REPO / "data/recordings/gta" / name
rec.mkdir(parents=True, exist_ok=False)
(rec / "specs").mkdir()
shutil.copy2(pad, rec / "script.pad")
for s in specs:
    shutil.copy2(s, rec / "specs" / s.name)
    # Load before SET_PED_INTO_VEHICLE: mvparams keeps the driver's network players at creation.
    r = re(f"load {s}")
    print(s.name, r)
    if not r.startswith("ok"):
        sys.exit(f"load {s}: {r}")
ped = gta("native PLAYER_PED_ID i").split()[-1].split("=")[-1]
v = gta("spawn_vehicle sultan 205 -940 31 150", 60).split("=")[1].strip()
print(re(f"rec_start {name}"))
record_start = re("frame")
print("ped", ped, "vehicle", v, gta(f"native SET_PED_INTO_VEHICLE v i:{ped} i:{v} i:-1"))
(REPO / "data/engine/vehicles/live_veh.txt").write_text(v + "\n")
gta("pad off")
for lx in (8000, -8000, 0):
    re(f"live 0 0 0 {lx} 0 0 0")
    time.sleep(0.2)
reset(v)
re("wait_frames 60")
script_start = re("frame")
frames = int(re(f"script {pad}").split()[1])
print("script", frames, "frames")
for i in range(9):  # the contact sheet: 9 shots across the script
    re(f"wait_frames {frames // 9}", timeout=600)
    subprocess.run([str(HARNESS / "gta.sh"), "shot", str(rec / f"shot{i}.png")], check=True, env=ENV)
re("wait_script", timeout=600)
subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(rec / "shot%d.png"), "-vf", "scale=640:-2,tile=3x3",
                "-frames:v", "1", str(rec / "sheet.png")], check=True)
for i in range(9):
    (rec / f"shot{i}.png").unlink()
print(re("rec_stop"))
print("dump_memory", re(f"dump_memory {rec}/memory.bin", timeout=600))
metadata = {
    "commit": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=REPO, text=True).strip(),
    "pad": str(pad), "frames": frames, "record_start": record_start, "script_start": script_start,
    "specs": [str(s) for s in specs], "traffic": args.traffic,
    "hook_sha256": hashlib.sha256((REPO / "build/gta-re/TrevorSwingRE.asi").read_bytes()).hexdigest(),
}
(rec / "session.json").write_text(json.dumps(metadata, indent=2) + "\n")
if args.no_sim:
    sys.exit(0)
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import gta_held_step  # noqa: E402

re("live 0 0 255 0 0 0 0")
re("wait_frames 60")
print("simulator", re(f"load {REPO}/gta-re/hook/specs/simulator.spec"))
gta_held_step.capture(REPO / f"data/recordings/gta/{name}-sim", "sim_step", REPO / "build/engine/tse_simulator_replay")

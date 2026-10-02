#!/usr/bin/env python3
"""Records a scripted drive with gta-re/hook/specs/vehicle.spec (engine-vehicle session must be running).

  python3 engine/tools/vehicle/record_drive.py <session name> [pad]   (default pad engine/tools/vehicle/pads/drive1.pad)
Spawns a Sultan, seats Trevor, puts the car on the road node near (260,-990), then records the pad script into
data/recordings/gta/<session name>/ and dumps the game's memory right after it (memory.bin, for fetch_snapshot.py).
Then, with the throttle held for 60 frames, captures one simulator step 0x1080ae0 with the car driving
(gta_held_step.py, ragdoll.spec sim_step) into data/recordings/gta/<session name>-sim for tse_simulator_replay.
"""
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from session import REPO, gta, re  # noqa: E402  (before gta_held_step, which puts gta-re/ and its session.py first)
from watch_drive import reset  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import gta_held_step  # noqa: E402

name = sys.argv[1]
pad = Path(sys.argv[2]) if len(sys.argv) > 2 else REPO / "engine/tools/vehicle/pads/drive1.pad"

ped = gta("native PLAYER_PED_ID i").split()[-1].split("=")[-1]
v = gta("spawn_vehicle sultan 205 -940 31 150", 60).split("=")[1].strip()
print("ped", ped, "vehicle", v, gta(f"native SET_PED_INTO_VEHICLE v i:{ped} i:{v} i:-1"))
(REPO / "data/engine/vehicles/live_veh.txt").write_text(v + "\n")
gta("pad off")
for s in ("frame", "vehicle"):
    r = re(f"load {REPO}/gta-re/hook/specs/{s}.spec")
    print(s, r)
    if not r.startswith("ok"):
        sys.exit(f"load {s}.spec: {r}")
for lx in (8000, -8000, 0):
    re(f"live 0 0 0 {lx} 0 0 0")
    time.sleep(0.2)
reset(v)
re("wait_frames 60")
print(re(f"rec_start {name}"))
print(re(f"script {pad}"))
re("wait_script", timeout=600)
print(re("rec_stop"))
print("dump_memory", re(f"dump_memory {REPO}/data/recordings/gta/{name}/memory.bin", timeout=600))
re("live 0 0 255 0 0 0 0")
re("wait_frames 60")
print("ragdoll", re(f"load {REPO}/gta-re/hook/specs/ragdoll.spec"))
gta_held_step.capture(REPO / f"data/recordings/gta/{name}-sim", "sim_step", REPO / "build/engine/tse_simulator_replay")

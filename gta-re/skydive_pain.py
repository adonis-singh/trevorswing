#!/usr/bin/env python3
"""Record which code stops a PLAY_PAIN scream while Trevor is in skydive, as session skydive_pain.

  gta-re/skydive_pain.py

Needs a running gta-re session with frame.spec loaded (record_testset.py loads it). Loads speech.spec and
skypain.spec, drops Trevor from 60 m above Legion Square, waits for GET_PED_PARACHUTE_STATE 0 (skydive), sends
PLAY_PAIN(ped, 1) and records 90 frames. Prints the return addresses of the 0x9d11d0 (stop pain sound) calls.
"""
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.append(str(REPO / "harness"))
import boot  # noqa: E402
import ctl  # noqa: E402
import gtactl  # noqa: E402
import recording  # noqa: E402


def frame():
    return int(ctl.send("stats").split("frame=")[1].split()[0])


def main():
    for spec in ("speech", "skypain"):
        print(ctl.send("load", str(REPO / f"gta-re/hook/specs/{spec}.spec")))
    subprocess.run([sys.executable, str(REPO / "gta-re/session.py"), "reset"], check=True, capture_output=True)
    gtactl.send("god 1")
    ped = int(gtactl.send("native PLAYER_PED_ID i"))
    x, y, z, h = boot.LOCATIONS["legion"]
    ctl.send("rec_start", "skydive_pain")
    gtactl.send(f"tp {x} {y} {z + 60} {h}", 60)
    for _ in range(120):
        ctl.send("wait_frames", "2")
        if gtactl.send(f"native GET_PED_PARACHUTE_STATE i i:{ped}").strip() == "0":
            break
    else:
        raise SystemExit("no skydive within 240 frames")
    f0 = frame()
    print(f0, "skydive; PLAY_PAIN 1", gtactl.send(f"native PLAY_PAIN v i:{ped} i:1 f:0 i:0"), flush=True)
    ctl.send("wait_frames", "90")
    print(frame(), "rec_stop", ctl.send("rec_stop"))

    rec = recording.load(REPO / "data/recordings/gta/skydive_pain")
    hooks = {h.id: h for h in rec.hooks.values()}
    for c in rec.calls:
        h = hooks[c.hook]
        if h.name not in ("speech_stop", "pain", "pain_line", "say_core") or c.phase:
            continue
        lab = {d.id: d.label for d in h.dumps}
        d = {lab[x.id]: x for x in c.dumps}
        line = f"frame {c.frame} (+{c.frame - f0}) {h.name}"
        if "ret" in d:
            line += f" ret {struct.unpack_from('<Q', d['ret'].data)[0] - rec.image_base:#x}"
        if "stack" in d:
            st = d["stack"].data
            lo, hi = rec.image_base, rec.image_base + 0x5b81000
            rets = [v - lo for v in struct.unpack_from(f"<{len(st) // 8}Q", st) if lo <= v < hi]
            line += " stack " + " ".join(f"{r:#x}" for r in rets[:12])
        print(line)


if __name__ == "__main__":
    main()

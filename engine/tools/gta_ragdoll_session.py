#!/usr/bin/env python3
"""engine-ambient's GTA probe of the RAGE side of the player's ragdoll (docs/re-gta/ragdoll.md): under the gta5 lock,
boots GTA with the TrevorSwingRE hook and loads the frame and ragdoll specs. Trevor (invincible) at Legion Square
gets SET_PED_TO_RAGDOLL for 20 s. Each part named on the command line runs, in this order: switch captures the
native's switch to the ragdoll inst for tse_ragswitch_replay (data/recordings/gta/rag_switch: the recording with
the held call, pre.bin, post.bin); step records 20 ragdolled frames (rag_probe) and captures one simulator step for
tse_simulator_replay (rag_step), and with chain the four simulator steps after it (rag_step_1..4, for
tse_simulator_replay --chain: each seeded with the pages of the one before); watch sets one hardware write watchpoint
at a time on the articulated body (link velocities, link 0, joint 0 and the joints' muscle fields, the ragdoll inst's
matrix) and writes the writers with their callers to data/recordings/gta/rag_probe/watch.txt. Then it stops the game.

  python3 engine/tools/gta_ragdoll_session.py switch|step|chain|watch ...

Needs build/engine/tse_simulator_replay and tse_ragswitch_replay. Exit code 3 if another agent holds the lock.
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "engine/tools"))
import ctl  # noqa: E402
import gta_held_step  # noqa: E402
import gtactl  # noqa: E402
import session  # noqa: E402

OWNER = "engine-ambient"
NAME = "rag_probe"
PED = "[[img+0x434a958]+8]"
INST = f"[{PED}+0x1430]"
BODY = f"[[{INST}+0x68]+0x190]"
VEL = f"[{BODY}+0x178]"
WATCHES = [
    ("link0 angular velocity", VEL),
    ("link0 linear velocity", f"{VEL}+0x10"),
    ("link5 linear velocity", f"{VEL}+0xb0"),
    ("body +0x8", f"{BODY}+0x8"),
    ("link0 +0x30", f"[{BODY}+0x10]+0x30"),
    ("joint0 +0x20", f"[{BODY}+0xc8]+0x20"),
    ("joint0 muscle target, three axes +0x430", f"[{BODY}+0xc8]+0x430"),
    ("joint0 muscle target, one axis +0x204", f"[{BODY}+0xc8]+0x204"),
    ("joint1 muscle strength, three axes +0x410", f"[{BODY}+0xd0]+0x410"),
    ("ragdoll inst matrix position", f"{INST}+0x50"),
    ("active inst ped +0x30", f"{PED}+0x30"),
]
STEP = REPO / "data/recordings/gta/rag_step"
CHAIN = 4
REPLAY = REPO / "build/engine/tse_simulator_replay"
SWITCH = REPO / "data/recordings/gta/rag_switch"
SWITCH_REPLAY = REPO / "build/engine/tse_ragswitch_replay"


def main(parts):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    out = REPO / "data/recordings/gta" / NAME / "watch.txt"
    try:
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in ("frame", "ragdoll"):
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        session.reset()
        gtactl.send("god 1")
        gtactl.send("ragdoll 1")
        ctl.send("wait_frames", "60")
        gtactl.send("native PLAYER_PED_ID i")
        ragdoll = "native SET_PED_TO_RAGDOLL b l: i:20000 i:20000 i:0 b:0 b:0 b:0"
        if "switch" in parts:
            gta_held_step.capture(SWITCH, "rag_switch", SWITCH_REPLAY, trigger=lambda: print(
                "ragdoll ->", gtactl.send(ragdoll, timeout=1200), flush=True))
        else:
            print("ragdoll ->", gtactl.send(ragdoll), flush=True)
        if "step" in parts:
            ctl.send("rec_start", NAME)
            ctl.send("wait_frames", "20")
            print(NAME, ctl.send("rec_stop"), flush=True)
            gta_held_step.capture(STEP, "sim_step", REPLAY)
        if "chain" in parts:
            last = STEP
            for k in range(1, CHAIN + 1):
                rec = STEP.with_name(f"{STEP.name}_{k}")
                rec.mkdir(parents=True, exist_ok=True)
                for f in ("pre.bin", "base.txt"):
                    shutil.copyfile(last / f, rec / f)
                gta_held_step.capture(rec, "sim_step", REPLAY)
                last = rec
        if "watch" not in parts:
            return
        ctl.send("rec_start", NAME + "_watch")
        lines = []
        for label, expr in WATCHES:
            reply = ctl.send("watchw", expr, "4", "1500", timeout=30)
            print(label, "->", reply[:300], flush=True)
            lines.append(f"{label}\t{expr}\t{reply}")
        ctl.send("wait_frames", "60")
        print(NAME, ctl.send("rec_stop"), "state:", gtactl.send("state"), flush=True)
        out.write_text("\n".join(lines) + "\n")
    finally:
        session.stop()


if __name__ == "__main__":
    parts = set(sys.argv[1:])
    if not parts or parts - {"switch", "step", "chain", "watch"} or ("chain" in parts and "step" not in parts):
        raise SystemExit(__doc__)
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main(parts)

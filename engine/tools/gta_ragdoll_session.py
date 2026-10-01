#!/usr/bin/env python3
"""engine-ambient's GTA probe of the RAGE side of the player's ragdoll (docs/re-gta/ragdoll.md): under the gta5 lock,
boots GTA with the TrevorSwingRE hook, loads the frame and ragdoll specs and records rag_probe: Trevor (invincible)
at Legion Square, SET_PED_TO_RAGDOLL for 20 s. While he is ragdolled it sets one hardware write watchpoint at a time
on the articulated body (link velocities, link 0, joint 0 and the joints' muscle fields, the ragdoll inst's
matrix) and writes the writers with their callers to data/recordings/gta/rag_probe/watch.txt. Then it stops the
game.

  python3 engine/tools/gta_ragdoll_session.py

Exit code 3 if another agent holds the lock.
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402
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


def main():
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
        ctl.send("rec_start", NAME)
        ctl.send("wait_frames", "30")
        gtactl.send("native PLAYER_PED_ID i")
        print("ragdoll ->", gtactl.send("native SET_PED_TO_RAGDOLL b l: i:20000 i:20000 i:0 b:0 b:0 b:0"), flush=True)
        ctl.send("wait_frames", "20")
        lines = []
        for label, expr in WATCHES:
            reply = ctl.send("watchw", expr, "8", "1500", timeout=30)
            print(label, "->", reply[:300], flush=True)
            lines.append(f"{label}\t{expr}\t{reply}")
        ctl.send("wait_frames", "60")
        print(NAME, ctl.send("rec_stop"), "state:", gtactl.send("state"), flush=True)
        out.write_text("\n".join(lines) + "\n")
    finally:
        session.stop()


if __name__ == "__main__":
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main()

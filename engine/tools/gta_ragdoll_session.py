#!/usr/bin/env python3
"""engine-ambient's GTA probe of the RAGE side of the player's ragdoll (docs/re-gta/ragdoll.md): under the gta5 lock,
boots GTA with the TrevorSwingRE hook and loads the frame, ragdoll and simulator specs. Trevor (invincible) at Legion Square
gets SET_PED_TO_RAGDOLL for 20 s. Each part named on the command line runs, in this order: drop first drops Trevor
25.5 m (the drop that starts an NM agent, gta_nm_session.py) and captures the DROP_STEPS consecutive simulator steps
from when his origin is IMPACT m over the ground (rag_drop_0.., the ragdoll's landing); switch captures the
native's switch to the ragdoll inst for tse_ragswitch_replay (data/recordings/gta/rag_switch: the recording with
the held call, pre.bin, post.bin); step records 20 ragdolled frames (rag_probe) and captures one simulator step for
tse_simulator_replay (rag_step), and with chain the four simulator steps after it (rag_step_1..4, for
tse_simulator_replay --chain); watch sets one hardware write watchpoint at a time on the articulated body (link
velocities, link 0, joint 0 and the joints' muscle fields, the ragdoll inst's matrix) and writes the writers with their
callers to data/recordings/gta/rag_probe/watch.txt. Then it stops the game.

  python3 engine/tools/gta_ragdoll_session.py drop|switch|step|chain|watch ...

Needs build/engine/tse_simulator_replay and tse_ragswitch_replay. Exit code 3 if another agent holds the lock.
"""
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "engine/tools"))
import boot  # noqa: E402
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
DROP = 25.5
IMPACT = 1.5
DROP_STEPS = 8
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
        for s in ("frame", "ragdoll", "simulator"):
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        session.reset()
        gtactl.send("god 1")
        gtactl.send("ragdoll 1")
        ctl.send("wait_frames", "60")
        if "drop" in parts:
            x, y, z, h = boot.LOCATIONS["legion"]
            print(gtactl.send(f"tp {x} {y} {z + DROP} {h}", 60)[:80], flush=True)
            for _ in range(600):
                if float(gtactl.send("state").split("pos=")[1].split(",")[2].split()[0]) < z + IMPACT:
                    break
                ctl.send("wait_frames", "1")
            else:
                raise RuntimeError(f"Trevor not within {IMPACT} m of the ground 600 frames after the drop")
            for k in range(DROP_STEPS):
                gta_held_step.capture(REPO / f"data/recordings/gta/rag_drop_{k}", "sim_step", REPLAY,
                                      keep=k + 1 < DROP_STEPS)
            print("state:", gtactl.send("state")[:160], flush=True)
            session.reset()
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
            # the chain's captures are of consecutive steps: the game stays held between them
            gta_held_step.capture(STEP, "sim_step", REPLAY, keep="chain" in parts)
        if "chain" in parts:
            for k in range(1, CHAIN + 1):
                gta_held_step.capture(STEP.with_name(f"{STEP.name}_{k}"), "sim_step", REPLAY, keep=k < CHAIN)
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
    if not parts or parts - {"drop", "switch", "step", "chain", "watch"} or ("chain" in parts and "step" not in parts):
        raise SystemExit(__doc__)
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main(parts)

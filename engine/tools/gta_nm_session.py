#!/usr/bin/env python3
"""Held Euphoria calls for tse_nm_replay (docs/re-gta/euphoria.md): under the gta5 lock, boots GTA with the
TrevorSwingRE hook, loads the frame and euphoria specs, drops Trevor (invincible) 25.5 m over Legion Square (the drop
that starts an NM agent, nm_fall_25.5m), and once the engine has an active character holds the pre-step 0x2116e00,
the step 0x2116fd0, the message post 0x2112c50 and the incoming transforms 0x2112cc0 at the frames in STEPS and captures them (engine/tools/gta_held_step.py) into
data/recordings/gta/<name>; the drop up to the first is recorded as nm_drop. Then it stops the game.

  python3 engine/tools/gta_nm_session.py <tse_nm_replay binary>

Exit code 3 if another agent holds the lock.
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

OWNER = "euphoria"
# held calls: recording, hook, frames after the first active character (smartFall's start; catchFall, rollDownStairs
# and bodyRollUp start within 25 frames). The step follows the pre-step in the same frame; GTA posts applyImpulse and
# setCharacterHealth every frame while the agent runs (nm_drop); by frame 40 the agent has stopped and nothing posts.
STEPS = (("nm_prestep", "nm_prestep", 10), ("nm_step", "nm_step", 10), ("nm_post", "nm_post", 11),
         ("nm_incoming", "nm_incoming", 12))
DROP_REC = "nm_drop"  # the drop up to the first held step: euphoria.spec's activation and behaviour stacks
DROP = 25.5
ACTIVE = "[img+0x4f45dd8]+0x1b8"  # engine: active character count (u32)


def active_count():
    return int.from_bytes(bytes.fromhex(ctl.send("peek", ACTIVE, "4").split()[2]), "little")


def main(replay):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        session.start(False)
        for s in ("frame", "euphoria"):
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        session.reset()
        gtactl.send("god 1")
        gtactl.send("ragdoll 1")
        ctl.send("wait_frames", "60")
        x, y, z, h = boot.LOCATIONS["legion"]
        ctl.send("rec_start", DROP_REC)
        print(gtactl.send(f"tp {x} {y} {z + DROP} {h}", 60)[:80], flush=True)
        for _ in range(600):
            if active_count():
                break
            ctl.send("wait_frames", "1")
        else:
            raise RuntimeError("no active NM character within 600 frames of the drop")
        frame = 0
        for i, (name, hook, at) in enumerate(STEPS):
            if at > frame:
                ctl.send("wait_frames", str(at - frame))
            frame = at
            if i == 0:
                print("active characters:", active_count(), DROP_REC, ctl.send("rec_stop"), flush=True)
            gta_held_step.capture(REPO / "data/recordings/gta" / name, hook, replay)
        print("state:", gtactl.send("state")[:160], flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main(Path(sys.argv[1]).resolve())

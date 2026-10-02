#!/usr/bin/env python3
"""Held Euphoria calls for tse_nm_replay (docs/re-gta/euphoria.md): under the gta5 lock, boots GTA with the
TrevorSwingRE hook, loads the frame and euphoria specs, drops Trevor (invincible) 25.5 m over Legion Square (the drop
that starts an NM agent, nm_fall_25.5m) with the activation 0x2114060 held, then, counting frames from the first
active character, holds the message post 0x2112c50 (twice), the pre-step 0x2116e00 and the step 0x2116fd0 (and the four step
calls after it) at the frames in STEPS, and captures each (engine/tools/gta_held_step.py) into data/recordings/gta/<name>. Then it stops the game.

  python3 engine/tools/gta_nm_session.py <tse_nm_replay binary>

Exit code 3 if another agent holds the lock.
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
import boot  # noqa: E402
import ctl  # noqa: E402
import gta_held_step  # noqa: E402
import gtactl  # noqa: E402
import session  # noqa: E402

OWNER = "euphoria"
# held calls: recording, hook, frames after the first active character (smartFall's start; catchFall, rollDownStairs
# and bodyRollUp start within 25 frames). In nm_drop the agent is active for 13 frames; each frame GTA posts
# applyImpulse and setCharacterHealth first, then runs the pre-step and one or two step calls. nm_post_2 is the
# frame's second post; nm_step_1.. are the step calls right after nm_step's, for the chained replay (each seeded
# with the one before).
ACTIVATE = "nm_activate"
STEPS = (("nm_post", "nm_post", 1), ("nm_post_2", "nm_post", 1), ("nm_prestep", "nm_prestep", 2),
         ("nm_step", "nm_step", 2), ("nm_step_1", "nm_step", 2), ("nm_step_2", "nm_step", 2),
         ("nm_step_3", "nm_step", 2), ("nm_step_4", "nm_step", 2))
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
        gta_held_step.capture(REPO / "data/recordings/gta" / ACTIVATE, ACTIVATE, replay,
                              lambda: print(gtactl.send(f"tp {x} {y} {z + DROP} {h}", 60)[:80], flush=True))
        for _ in range(600):
            if active_count():
                break
            ctl.send("wait_frames", "1")
        else:
            raise RuntimeError("no active NM character within 600 frames of the drop")
        frame = 0
        last = {}
        for i, (name, hook, at) in enumerate(STEPS):
            if at > frame:
                ctl.send("wait_frames", str(at - frame))
            frame = at
            rec = REPO / "data/recordings/gta" / name
            if hook in last:
                rec.mkdir(parents=True, exist_ok=True)
                for f in ("pre.bin", "base.txt"):
                    shutil.copyfile(last[hook] / f, rec / f)
            print(name, "active characters", active_count(), flush=True)
            # the captures of one frame are of consecutive calls: the game stays held between them
            keep = i + 1 < len(STEPS) and STEPS[i + 1][2] == at
            gta_held_step.capture(rec, hook, replay, keep=keep)
            last[hook] = rec
        print("state:", gtactl.send("state")[:160], flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main(Path(sys.argv[1]).resolve())

#!/usr/bin/env python3
"""A whole NM agent life as consecutive held calls for tse_nm_replay (docs/re-gta/euphoria.md): under the gta5 lock,
boots GTA with the TrevorSwingRE hook, loads the frame and euphoria specs, drops Trevor (invincible) 25.5 m over Legion
Square (the drop that starts an NM agent, nm_fall_25.5m) with the activation 0x2114060 held, then holds every call of
the message post 0x2112c50, the pre-step 0x2116e00 and the step 0x2116fd0 after it, back to back (the game stays held
and frozen between them), until the engine has no active character. Each call is captured
(engine/tools/gta_held_step.py) into data/recordings/gta/nm_life/<nnn>, the activation as 000. Then it stops the game.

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
LIFE = REPO / "data/recordings/gta/nm_life"
CALLS = "nm_post,nm_prestep,nm_step"
MAX_CALLS = 300  # in nm_drop the agent is active for 13 frames: about 60 calls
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
        shutil.rmtree(LIFE, ignore_errors=True)
        gta_held_step.capture(LIFE / "000", "nm_activate", replay,
                              lambda: print(gtactl.send(f"tp {x} {y} {z + DROP} {h}", 60)[:80], flush=True), keep=True)
        for k in range(1, MAX_CALLS):
            gta_held_step.capture(LIFE / f"{k:03d}", CALLS, replay, keep=True)
            if not active_count():
                break
        else:
            raise RuntimeError(f"the agent is still active after {MAX_CALLS} calls")
        ctl.send("release")
        print("state:", gtactl.send("state")[:160], flush=True)
    finally:
        session.stop()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main(Path(sys.argv[1]).resolve())

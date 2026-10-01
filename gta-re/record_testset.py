#!/usr/bin/env python3
"""Record the GTA locomotion test set under inline hooks, and log hook health between sessions.

  gta-re/record_testset.py [--sync|--gate] [name ...]     (default: every gta-re/pads/testset/*.pad)

Needs a running gta-re session (gta-re/session.py start). Loads frame, loco, mbr and phys specs once, then per pad
script: rec_start ts_<name>, session.py reset, the gta plugin commands in <name>.gtactl if present (one per line),
script, wait_script, rec_stop. The reset is recorded: it inserts a new onfoothuman network into pedmotion
(mvparams.spec mv_subnet), the state gta_mv_network starts from. Sessions land in
data/recordings/gta/ts_<name>. Health lines (GTA frame counter, hook call counts, CRC of the hooked prologues) go to
data/gta-re/hooktest.log. --sync also loads mvsync (every tag synchronizer step) and records sync_<name>; --gate
loads mvsync and mvgate (every tag weight gate call) and records gate_<name>, for analysis only. Hooks load once per
game run, so each mode needs its own game.
"""
import os
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.insert(0, str(REPO / "gta/harness"))
import ctl  # noqa: E402
import gtactl  # noqa: E402

PADS = REPO / "gta-re/pads/testset"
SPECS = ["frame", "loco", "mbr", "phys", "mover", "stickmbr", "curmbr", "mvparams", "mvcalc"]
HOOKED = {"io_norm": "0x6d7ee0", "mbr_set": "0xd692d0", "phys_entities": "0x1047ef0", "phys_sim": "0x1049a80",
          "phys_post": "0x1049b30", "mover_extract": "0x15c7340"}
LOG = REPO / "data/gta-re/hooktest.log"


def health(tag):
    crcs = " ".join(f"{n}={ctl.send('crc', a, '0x10').split()[1]}" for n, a in HOOKED.items())
    frame = int.from_bytes(bytes.fromhex(ctl.send("peek", "img+0x2e9726c", "4").split()[2]), "little")
    line = f"{time.strftime('%H:%M:%S')} {tag} gta_frame={frame} {ctl.send('stats')} crc {crcs}"
    print(line, flush=True)
    with open(LOG, "a") as f:
        f.write(line + "\n")


def main():
    subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "require"], check=True,
                   env=dict(os.environ, GTA_OWNER="gta-re"))
    args = sys.argv[1:]
    gate = "--gate" in args
    sync = gate or "--sync" in args
    names = [a for a in args if a not in ("--sync", "--gate")] or sorted(p.stem for p in PADS.glob("*.pad"))
    prefix = "gate_" if gate else "sync_" if sync else "ts_"
    loaded = ctl.send("stats")
    assert "io_norm=" not in loaded or (("sync_pf=" in loaded) == sync and ("mv_gate=" in loaded) == gate), \
        f"hooks of another mode loaded: {loaded}"
    if "io_norm=" not in loaded:
        health("before-hooks")
        for s in SPECS + ["mvsync"] * sync + ["mvgate"] * gate:
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        health("hooks-installed")
    # The traversal host disables GTA's jump on foot and plays its own clips (gta/NOTES.md, Mode switch entry).
    print("swing 0 ->", gtactl.send("swing 0"), flush=True)
    for n in names:
        ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
        ctl.send("rec_start", f"{prefix}{n}")
        subprocess.run([sys.executable, str(REPO / "gta-re/session.py"), "reset"], check=True, capture_output=True)
        setup = PADS / f"{n}.gtactl"
        if setup.exists():
            for line in setup.read_text().splitlines():
                print(" ", line, "->", gtactl.send(line), flush=True)
        ctl.send("wait_frames", "30")
        ctl.send("script", str(PADS / f"{n}.pad"))
        ctl.send("wait_script")
        print(n, ctl.send("rec_stop"), flush=True)
        health(f"after-{n}")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""engine-traffic's GTA recording session (gta-re/session.py start/reset/stop under the gta5 lock owner engine-traffic):
loads frame.spec, traffic_ai.spec and population.spec, teleports Trevor to Legion Square with the wanted level held at 0,
waits for the ambient population, records SECONDS of traffic with the pad neutral as data/recordings/gta/<name>, then
holds the main thread in the last recorded vehicle population call (the hook's hold), so the pools and the objects in
them stay fixed while it fetches the heap snapshot the calls of HOOKS need (tse_traffic_replay --missing on each, the
pages read with the recorder's peek, appended to <name>/snap.bin, repeated until nothing new is missing), and stops
the game. GTA stops answering 40-70 s into a hold of its main thread, so every HOLD_STEP seconds the hold moves to the
next population call (one frame runs); the snapshot is the memory of the frames around the last recorded call.

  python3 engine/tools/traffic/gta_traffic_session.py <name> [seconds (90)]
"""
import os
import struct
import subprocess
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import session  # noqa: E402  (gta-re's; before ctl, which puts gta/harness and its session.py first on the path)
import ctl  # noqa: E402
import gtactl  # noqa: E402

OWNER = "engine-traffic"
REPLAY = (REPO / "data/build-head/latest").resolve() / "build/engine/tse_traffic_replay"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"
HOOKS = ("veh_ai", "veh_population", "ped_population")
HOLD_STEP = 15


class Hold:
    def __init__(self):
        print("hold", ctl.send("hold", "veh_population", timeout=60), flush=True)
        self.since = time.monotonic()
        self.steps = 0

    def step(self):
        if time.monotonic() - self.since > HOLD_STEP:
            ctl.send("hold", "veh_population", timeout=60)
            self.since = time.monotonic()
            self.steps += 1


def fetch_snapshot(name, hold, rounds=40):
    rec = REPO / "data/recordings/gta" / name
    snap = rec / "snap.bin"
    base = int(ctl.send("base").split()[1], 16)
    snap.write_bytes(b"")
    have = set()
    for r in range(rounds):
        want = set()
        hold.step()
        # the hooks' replays run in parallel (3.6 GB each), so a round takes about as long as one replay
        # their output goes to files: the hold steps while they run, so nothing reads a pipe
        logs = {hook: rec / f"replay_{hook}.txt" for hook in HOOKS}
        runs = {hook: subprocess.Popen([str(REPLAY), str(rec), str(DUMP), hook, "--calls", "400", "--missing",
                                        str(rec / f"missing_{hook}.txt")],
                                       stdout=logs[hook].open("w"), stderr=subprocess.STDOUT)
                for hook in HOOKS}
        for hook, p in runs.items():
            while p.poll() is None:
                time.sleep(1)
                hold.step()
            out = logs[hook].read_text(errors="replace")
            if p.returncode not in (0, 1):
                sys.exit(f"snapshot round {r} {hook}: replay failed ({p.returncode}): {out.strip()[-2000:]}")
            print(f"snapshot round {r} {hook}: {next(l for l in out.splitlines() if ' calls, ' in l)}", flush=True)
            want |= {int(x, 16) for x in (rec / f"missing_{hook}.txt").read_text().split()}
        want -= have
        if not want:
            break
        with snap.open("ab") as f:
            for page in sorted(want):
                hold.step()
                d = page - base
                try:
                    data = bytes.fromhex(ctl.send("peek", f"img+{d:#x}" if d >= 0 else f"img-{-d:#x}", "4096").split()[2])
                    f.write(struct.pack("<QQ", page, 0) + data)
                except RuntimeError as e:
                    if "unreadable" not in str(e):
                        raise
                    f.write(struct.pack("<QQ", page, 1) + bytes(4096))
        have |= want
        print(f"snapshot round {r}: fetched {len(want)} pages, {len(have)} in the snapshot, {hold.steps} frames run",
              flush=True)


def main(name, seconds):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in ("frame", "traffic_ai", "population"):
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        print("maxwanted 0 ->", gtactl.send("maxwanted 0"), flush=True)
        session.reset()
        print("wanted 0 ->", gtactl.send("wanted 0"), flush=True)
        ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
        ctl.send("wait_frames", "600", timeout=120)
        print("rec_start", ctl.send("rec_start", name), flush=True)
        ctl.send("wait_frames", str(30 * seconds), timeout=30 + 4 * seconds)
        hold = Hold()
        print("rec_stop", ctl.send("rec_stop", timeout=300), flush=True)
        print("stats", ctl.send("stats"), flush=True)
        fetch_snapshot(name, hold)
        ctl.send("release")
    finally:
        session.stop()


if __name__ == "__main__":
    lock = [sys.executable, str(REPO / "gta/harness/gtalock.py")]
    if subprocess.run(lock + ["require"], env=dict(os.environ, GTA_OWNER=OWNER)).returncode != 0:
        subprocess.run(lock + ["lock", OWNER], check=True)
    main(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 90)

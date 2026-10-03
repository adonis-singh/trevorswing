#!/usr/bin/env python3
"""Which of GTA's registered system init functions run during a boot to free roam, in which order, on which thread and
with which init type (ecx: 1 core, 2 before map loaded, 4 after map loaded, 8 session).

Boots GTA (gta-re/session.py start under the lock owner engine-traffic) and, while boot.py walks the menus, polls the
hook's control channel until the code at the CVehiclePopulation init 0xf02370 reads as decrypted (equal to
GTA5_Enhanced.dump.exe), then loads gta-re/hook/specs/init.spec (engine/tools/gta_skeleton.py --spec) and records as
data/recordings/gta/<name> until free roam; prints the recorded calls in order, nested per thread, with their times.

  python3 engine/tools/traffic/gta_init_session.py <name>
"""
import mmap
import os
import struct
import sys
import threading
import time
from pathlib import Path

import pefile

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import session  # noqa: E402  (gta-re's; before ctl, which puts gta/harness and its session.py first on the path)
import ctl  # noqa: E402

OWNER = "engine-traffic"
PROBE = 0xf02370
HOOKDEF, CALL = 1, 3


def decrypted(boot):
    want = pefile.PE(str(REPO / "data/gta-re/GTA5_Enhanced.dump.exe"), fast_load=True).get_data(PROBE, 16).hex()
    t0 = time.time()
    while True:
        if not boot.is_alive():
            raise RuntimeError("boot ended before the code was decrypted")
        try:
            got = ctl.send("peek", f"img+{PROBE:#x}", "16", timeout=2).split()[-1]
        except (FileNotFoundError, TimeoutError):
            continue
        if got == want:
            return time.time() - t0
        time.sleep(0.005)


def calls(rec):
    f = rec.open("rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    names, o = {}, 32
    while o + 8 <= len(m):
        typ, ln = struct.unpack_from("<II", m, o)
        if typ == 0 or o + 8 + ln > len(m):
            break
        p = o + 8
        if typ == HOOKDEF:
            h, _, _ = struct.unpack_from("<IQB", m, p)
            (n,) = struct.unpack_from("<H", m, p + 13)
            names[h] = bytes(m[p + 15:p + 15 + n]).decode()
        elif typ == CALL:
            h, phase, _, _, tid, seq, frame, qpc = struct.unpack_from("<IBBHIQQQ", m, p)
            # one dump header (did, ok, kind, len, addr), then the regs Ctx: 16 xmm, then rax, rcx, ...
            rcx = struct.unpack_from("<Q", m, p + 38 + 16 + 256 + 8)[0]
            yield names[h], phase, tid, seq, frame, qpc, rcx
        o = p + ln


def main():
    name = sys.argv[1]
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    boot = threading.Thread(target=session.start, args=(False,))
    boot.start()
    try:
        time.sleep(5)
        print(f"decrypted after {decrypted(boot):.2f} s of polling", flush=True)
        print("load", ctl.send("load", str(REPO / "gta-re/hook/specs/init.spec"), timeout=120), flush=True)
        print("rec_start", ctl.send("rec_start", name), flush=True)
        boot.join()
        time.sleep(10)
        print("rec_stop", ctl.send("rec_stop", timeout=300), flush=True)
        print("stats", ctl.send("stats"), flush=True)
    finally:
        session.stop()
    rec = REPO / f"data/recordings/gta/{name}/rec.bin"
    ms = struct.unpack_from("<Q", rec.read_bytes()[:24], 16)[0] / 1000
    entry, depth = {}, {}
    for nm, phase, tid, seq, frame, qpc, rcx in calls(rec):
        if phase == 0:
            entry[nm, seq] = qpc
            print(f"frame {frame:6d} t{tid:<6d} {'  ' * depth.get(tid, 0)}{nm} type {rcx & 0xffffffff:#x}")
            depth[tid] = depth.get(tid, 0) + 1
        else:
            depth[tid] -= 1
            print(f"frame {frame:6d} t{tid:<6d} {'  ' * depth[tid]}{nm} returned after {(qpc - entry[nm, seq]) / ms:.1f} ms")


if __name__ == "__main__":
    main()

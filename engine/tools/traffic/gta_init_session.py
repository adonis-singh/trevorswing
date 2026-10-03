#!/usr/bin/env python3
"""Which of GTA's registered system init functions run during a boot to free roam, in which order, on which thread and
with which init type (ecx: 1 core, 2 before map loaded, 4 after map loaded, 8 session), and which files GTA opens
between them.

Boots GTA (gta-re/session.py start under the lock owner engine-traffic) and, while boot.py walks the menus, polls the
hook's control channel until the code at the CVehiclePopulation init 0xf02370 reads as decrypted (equal to
GTA5_Enhanced.dump.exe), then loads gta-re/hook/specs/init.spec (engine/tools/gta_skeleton.py --spec) and files.spec and records as
data/recordings/gta/<name> until free roam; prints the recorded calls in order, nested per thread, with their times, and
each file path with the vtable of the device it resolved to and the functions on its stack (innermost first).

  python3 engine/tools/traffic/gta_init_session.py <name>
  python3 engine/tools/traffic/gta_init_session.py --report <name>     the report of an existing recording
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
from gta5 import img  # noqa: E402
from rec_stacks import after_call  # noqa: E402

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
    """(hook, phase, thread, seq, frame, qpc, {dump label: bytes}) per recorded call."""
    f = rec.open("rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    names, labels, o = {}, {}, 32
    while o + 8 <= len(m):
        typ, ln = struct.unpack_from("<II", m, o)
        if typ == 0 or o + 8 + ln > len(m):
            break
        p = o + 8
        if typ == HOOKDEF:
            h, _, _ = struct.unpack_from("<IQB", m, p)
            (n,) = struct.unpack_from("<H", m, p + 13)
            names[h] = bytes(m[p + 15:p + 15 + n]).decode()
            q = p + 15 + n
            (nd,) = struct.unpack_from("<H", m, q)
            q += 2
            for _ in range(nd):
                did = struct.unpack_from("<H", m, q)[0]
                q += 8
                (n,) = struct.unpack_from("<H", m, q)
                labels[h, did] = bytes(m[q + 2:q + 2 + n]).decode()
                q += 2 + n
                (n,) = struct.unpack_from("<H", m, q)
                q += 2 + n
        elif typ == CALL:
            h, phase, _, _, tid, seq, frame, qpc = struct.unpack_from("<IBBHIQQQ", m, p)
            (nd,) = struct.unpack_from("<H", m, p + 36)
            q, dumps = p + 38, {}
            for _ in range(nd):
                did, ok, kind, size, addr = struct.unpack_from("<HBBIQ", m, q)
                dumps[labels[h, did]] = bytes(m[q + 16:q + 16 + size])
                q += 16 + size
            yield names[h], phase, tid, seq, frame, qpc, dumps
        o = p + ln


def record(name):
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    boot = threading.Thread(target=session.start, args=(False,))
    boot.start()
    try:
        time.sleep(5)
        print(f"decrypted after {decrypted(boot):.2f} s of polling", flush=True)
        for s in ("init", "files"):
            print("load", s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"), timeout=120), flush=True)
        print("rec_start", ctl.send("rec_start", name), flush=True)
        boot.join()
        time.sleep(10)
        print("rec_stop", ctl.send("rec_stop", timeout=300), flush=True)
        print("stats", ctl.send("stats"), flush=True)
    finally:
        session.stop()


def report(name):
    rec = REPO / f"data/recordings/gta/{name}/rec.bin"
    head = rec.read_bytes()[:24]
    base, ms = struct.unpack_from("<Q", head, 8)[0], struct.unpack_from("<Q", head, 16)[0] / 1000
    im = img()
    entry, depth, path = {}, {}, {}
    for nm, phase, tid, seq, frame, qpc, d in calls(rec):
        pad = "  " * depth.get(tid, 0)
        if nm == "file_device":
            if phase == 0:
                words = struct.unpack_from(f"<{len(d['stack']) // 8}Q", d["stack"])
                rets = [w - base for w in words if base + 0x1000 <= w < base + len(im.mem) and after_call(im, w - base)]
                via = " < ".join(f"{(im.func_of(r) or (r,))[0]:x}" for r in rets[:5])
                path[seq] = d["path"].split(b"\0")[0].decode(errors="replace") + f" via {via}"
            else:
                vt = struct.unpack_from("<Q", d["device"])[0] if len(d["device"]) == 8 else 0
                print(f"frame {frame:6d} t{tid:<6d} {pad}file {path.pop(seq)} -> device vtable {vt - base:#x}")
        elif phase == 0:
            entry[nm, seq] = qpc
            rcx = struct.unpack_from("<Q", d["regs"], 256 + 8)[0]
            print(f"frame {frame:6d} t{tid:<6d} {pad}{nm} type {rcx & 0xffffffff:#x}")
            depth[tid] = depth.get(tid, 0) + 1
        else:
            depth[tid] -= 1
            print(f"frame {frame:6d} t{tid:<6d} {'  ' * depth[tid]}{nm} returned after {(qpc - entry[nm, seq]) / ms:.1f} ms")


if __name__ == "__main__":
    if sys.argv[1] != "--report":
        record(sys.argv[1])
    report(sys.argv[-1])

#!/usr/bin/env python3
"""Client for TrevorSwingRE.asi's control channel (in.txt -> out.txt in ctl/ of the GTA_INSTANCE's TrevorSwingRE
directory, gta/harness/gtalock.py RE; data/gta-re/ctl for gta5). Commands:
gta-re/hook/src/ctl.cpp and gta-re/hook/README.md.

  gta-re/ctl.py ping | frame | stats | polls | base | rec_stop | wait_script
  gta-re/ctl.py dump data/gta-re/dump/image.bin      (Linux paths are converted to Z:\\...)
  gta-re/ctl.py load gta-re/hook/specs/foo.spec
  gta-re/ctl.py peek img+0x1234 16
"""
import os
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.append(str(REPO / "gta/harness"))
import gtalock  # noqa: E402

CTL = gtalock.RE / "ctl"
PATH_ARGS = {"dump": [1], "dump_memory": [1], "hold": [2], "load": [1], "script": [1],
             "script_at_game_frame": [1], "natives": [2, 3], "peek_pages": [1, 2]}


def winpath(p):
    return "Z:" + str(Path(p).resolve()).replace("/", "\\")


def build(args):
    args = list(args)
    for i in PATH_ARGS.get(args[0], []):
        if i < len(args):  # optional path arguments (hold's memory path)
            args[i] = winpath(args[i])
    return " ".join(args)


def send(*args, timeout=60.0):
    """Send one command; returns the reply payload, raises on 'err' or timeout."""
    line = build(args)
    rid = f"{os.getpid()}.{time.monotonic_ns()}"
    out = CTL / "out.txt"
    start = out.stat().st_size
    with open(CTL / "in.txt", "a") as f:
        f.write(f"{rid} {line}\n")
    deadline = time.time() + timeout
    while time.time() < deadline:
        with open(out) as f:
            f.seek(start)
            for reply in f:
                if reply.startswith(rid + " ") and reply.endswith("\n"):
                    payload = reply[len(rid) + 1:].strip()
                    if payload.startswith("err"):
                        raise RuntimeError(f"{line!r} -> {payload!r}")
                    return payload
        time.sleep(0.01)
    raise TimeoutError(f"no reply to {line!r} within {timeout}s")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    print(send(*sys.argv[1:], timeout=float(os.environ.get("CTL_TIMEOUT", "600"))))


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Client for the hook DLL's control server (127.0.0.1, the port of MSM2_INSTANCE in harness/msm2.py). See
harness/hook/src/ctl.cpp.

  ctl.py ping | frame | stats | rec_stop | wait_script
  ctl.py script data/recordings/S/script.pad  (a hook pad script, <ms> per line; Linux paths become Z:\\...)
  ctl.py load harness/hook/specs/foo.spec
  ctl.py rec_start <session>
  ctl.py live <buttons> <lt> <rt> <lx> <ly> <rx> <ry>
"""
import socket
import sys
from pathlib import Path

from msm2 import PORT


def winpath(p):
    return "Z:" + str(Path(p).resolve()).replace("/", "\\")


class Ctl:
    def __init__(self, timeout=None):
        self.s = socket.create_connection(("127.0.0.1", PORT), timeout=5)
        self.s.settimeout(timeout)
        self.f = self.s.makefile("rw", newline="\n")

    def cmd(self, line):
        self.f.write(line + "\n")
        self.f.flush()
        reply = self.f.readline().strip()
        if not reply or reply.startswith("err"):
            raise RuntimeError(f"{line!r} -> {reply!r}")
        return reply


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    if args[0] in ("script", "load"):
        args[1] = winpath(args[1])
    print(Ctl().cmd(" ".join(args)))


if __name__ == "__main__":
    main()

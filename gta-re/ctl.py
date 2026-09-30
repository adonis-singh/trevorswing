#!/usr/bin/env python3
"""Client for TrevorSwingRE.asi's control server (127.0.0.1:27160). Commands: gta-re/hook/src/ctl.cpp.

  gta-re/ctl.py ping | frame | stats | polls | base | rec_stop | wait_script
  gta-re/ctl.py dump data/gta-re/dump/image.bin      (Linux paths are converted to Z:\\...)
  gta-re/ctl.py load gta-re/hook/specs/foo.spec
  gta-re/ctl.py peek img+0x1234 16
"""
import socket
import sys
from pathlib import Path

PORT = 27160
PATH_ARGS = {"dump": [1], "load": [1], "script": [1], "natives": [2, 3]}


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


def build(args):
    args = list(args)
    for i in PATH_ARGS.get(args[0], []):
        args[i] = winpath(args[i])
    return " ".join(args)


def send(*args, timeout=None):
    return Ctl(timeout).cmd(build(args))


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    print(send(*sys.argv[1:]))


if __name__ == "__main__":
    main()

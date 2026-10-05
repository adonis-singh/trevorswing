#!/usr/bin/env python3
"""Client for the TrevorSwing plugin control channel (in.txt -> out.txt in the instance's control directory,
gtalock.CTL; data/gta/ctl for gta5).

CLI: gtactl.py <command> [args...]      prints the reply payload, exit 1 on "err"
     gtactl.py --timeout 60 <command>   custom reply timeout in seconds
     gtactl.py reload                   hot-swap the core DLL and wait for its "started" event
"""
import itertools
import os
import sys
import time
from pathlib import Path

import gtalock

CTL = gtalock.CTL
_ids = itertools.count(int(time.time() * 1000) % 1_000_000_000)


class GtaError(RuntimeError):
    pass


def out_lines(start: int = 0) -> tuple[list[str], int]:
    with open(CTL / "out.txt", "rb") as f:
        f.seek(start)
        data = f.read()
    end = data.rfind(b"\n") + 1
    return data[:end].decode(errors="replace").splitlines(), start + end


def out_size() -> int:
    return os.path.getsize(CTL / "out.txt")


def post(command: str) -> int:
    """Send one command without waiting for its reply. Returns its id."""
    cid = next(_ids)
    with open(CTL / "in.txt", "a") as f:
        f.write(f"{cid} {command}\n")
    return cid


def send(command: str, timeout: float = 30.0) -> str:
    """Send one command and block until the plugin replies to it. Returns the payload."""
    pos = out_size()
    cid = post(command)
    deadline = time.time() + timeout
    while time.time() < deadline:
        lines, pos = out_lines(pos)
        for line in lines:
            if line.startswith("0 evt fatal "):  # not fatal_handback (play builds keep running)
                raise GtaError(f"{command!r}: plugin {line[6:]}")
            rid, status, *rest = line.split(" ", 2)
            if int(rid) == cid:
                payload = rest[0] if rest else ""
                if status == "err":
                    raise GtaError(f"{command!r}: {payload}")
                return payload
        time.sleep(0.02)
    raise TimeoutError(f"no reply to {command!r} within {timeout}s")


def wait_event(prefix: str, since: int, timeout: float) -> str:
    """Wait for an unsolicited '0 evt <prefix>...' line written after byte offset `since`."""
    deadline = time.time() + timeout
    pos = since
    while time.time() < deadline:
        lines, pos = out_lines(pos)
        for line in lines:
            if line.startswith(("0 evt fatal ", "0 evt init_error")):
                raise GtaError(f"waiting for {prefix!r}: plugin {line[6:]}")
            if line.startswith(f"0 evt {prefix}"):
                return line[6:]
        time.sleep(0.1)
    raise TimeoutError(f"no event {prefix!r} within {timeout}s")


def parse(payload: str) -> dict[str, str]:
    return dict(kv.split("=", 1) for kv in payload.split() if "=" in kv)


def vec(s: str) -> tuple[float, float, float]:
    x, y, z = (float(v) for v in s.split(","))
    return x, y, z


def main() -> None:
    args = sys.argv[1:]
    timeout = 30.0
    if args[:1] == ["--timeout"]:
        timeout = float(args[1])
        args = args[2:]
    try:
        if args == ["reload"]:
            pos = out_size()
            print(send("reload", timeout))
            print(wait_event("started", pos, timeout))
            return
        print(send(" ".join(args), timeout))
    except GtaError as e:
        print(e, file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()

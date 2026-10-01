#!/usr/bin/env python3
"""Locate GTA's MoVE network update from the player's network (needs the running session that recorded <session>).

  mv_locate.py <session> [ms]

The helper (task+0x130) comes from the session's last mv_getflag call (mvparams.spec); it must still belong to the
player (helper-0x120 == player ped). Watches writes to net+0x110 (output buffer index, flipped by each network
update) and net+8 (input parameter buffer index), printing writer RIPs with 4 callers.
"""
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402
import recording as R  # noqa: E402


def peek(expr, n):
    r = ctl.send("peek", expr, str(n)).split()
    assert r[0] == "ok", r
    return bytes.fromhex(r[2])


BASE = None


def at(addr):
    """Absolute address as a hook expression (it has no number atoms, only img/registers/[...] +- numbers)."""
    d = addr - BASE
    return f"img+0x{d:x}" if d >= 0 else f"img-0x{-d:x}"


def main():
    session = sys.argv[1]
    ms = sys.argv[2] if len(sys.argv) > 2 else "300"
    rec = R.load(str(REPO / "data/recordings/gta" / session), {"mv_getflag"})
    hid = next(h.id for h in rec.hooks.values() if h.name == "mv_getflag")
    dl = {d.id: d.label for d in rec.hooks[hid].dumps}
    last = [c for c in rec.calls if c.hook == hid and c.phase == 0][-1]
    helper = R.regs({dl[x.id]: x.data for x in last.dumps}["regs"])["rcx"]
    global BASE
    BASE = int(ctl.send("base").split()[1], 16)
    ped = struct.unpack("<Q", peek(at(helper - 0x120), 8))[0]
    player = struct.unpack("<Q", peek("[img+0x434a958]+8", 8))[0]
    assert ped == player, f"helper {helper:#x} belongs to {ped:#x}, player is {player:#x}"
    net = struct.unpack("<Q", peek(at(helper + 0x10), 8))[0]
    print(f"helper {helper:#x} net {net:#x}")
    for off in (0x110, 8):
        print(f"net+{off:#x}:", ctl.send("watchw", at(net + off), "4", ms))


main()

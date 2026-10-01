"""Hardware write watchpoints on a driven car (engine-vehicle session, Trevor in the car from live_veh.txt).

  python3 engine/tools/vehicle/watch_drive.py <target> <offset hex> [len] [ms]
target: veh | col | w0 | w2 (vehicle, its phCollider [[veh+0x50]+0x50], wheel 0 / 2 [veh+0xc30][i]).
Each run puts the car on the road node near (260,-990), accelerates 1 s (RT full), then arms the watch.
"""
import struct
import sys
import time

sys.path.insert(0, __file__.rsplit("/", 1)[0])
from session import gta, re  # noqa: E402

base = int(re("base").split()[1], 16)


def peek(a, n):
    e = f"img+{a - base:#x}" if a >= base else f"img-{base - a:#x}"
    return bytes.fromhex(re(f"peek {e} {n}").split()[2])


def P(a):
    return struct.unpack("<Q", peek(a, 8))[0]


def reset(v):
    r = gta("road 260 -990 29")
    pos = r.split()[0].split("=")[1].split(",")
    h = float(r.split("heading=")[1])
    gta(f"native SET_ENTITY_COORDS v i:{v} f:{pos[0]} f:{pos[1]} f:{float(pos[2]) + 0.5} b:0 b:0 b:0 b:1")
    gta(f"native SET_ENTITY_HEADING v i:{v} f:{h}")
    time.sleep(0.8)


def addr(target, off):
    veh = P(P(P(base + 0x434a958) + 8) + 0xd10)
    if target == "veh":
        return veh + off
    if target == "col":
        return P(P(veh + 0x50) + 0x50) + off
    return P(P(veh + 0xc30) + 8 * int(target[1:])) + off


if __name__ == "__main__":
    v = open("data/engine/vehicles/live_veh.txt").read().strip()
    target, off = sys.argv[1], int(sys.argv[2], 16)
    ln = sys.argv[3] if len(sys.argv) > 3 else "4"
    ms = sys.argv[4] if len(sys.argv) > 4 else "300"
    reset(v)
    re("live 0 0 255 0 0 0 0")
    time.sleep(1.0)
    a = addr(target, off)
    r = re(f"watchw img{'+' if a >= base else '-'}{abs(a - base):#x} {ln} {ms}", timeout=30)
    re("live 0 0 0 0 0 0 0")
    print(target, hex(off), "speed", gta(f"native GET_ENTITY_SPEED f i:{v}"))
    for hit in r.split("hits=")[1].split(","):
        if hit:
            print(" ", hit)

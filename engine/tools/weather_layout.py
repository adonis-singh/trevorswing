#!/usr/bin/env python3
"""Maps the live CWeather object (data/recordings/gta/weather_peek.json from weather_peek.py) onto weather.xml
(timecycle.tsc xmlkv): for every 4-byte slot of the 0xc4-byte type records, the weather.xml fields whose value
(float, bool byte or joaat of a string) matches in every type; then the cycle arrays and the object's scalars.

  python3 engine/tools/weather_layout.py [peek.json]
"""
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "engine/tools"))
from tsc import Cache  # noqa: E402


def joaat(s):
    h = 0
    for ch in s.lower().encode():
        h = (h + ch) & 0xffffffff
        h = (h + (h << 10)) & 0xffffffff
        h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff
    h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff


def main():
    peek = json.loads(Path(sys.argv[1] if len(sys.argv) > 1 else REPO / "data/recordings/gta/weather_peek.json").read_text())
    obj = bytes.fromhex(peek[0]["weather"])
    c = Cache(REPO / "data/engine/cache/timecycle.tsc")
    types, cycles = defaultdict(dict), defaultdict(dict)
    for k, v in c["xmlkv"]:
        k, v = c.s(int(k)), c.s(int(v))
        m = re.match(r"weather\.xml:/(WeatherTypes|WeatherCycles)\[0\]/Item\[(\d+)\]/(\w+)\[0\](@value)?$", k)
        if m:
            (types if m[1] == "WeatherTypes" else cycles)[int(m[2])][m[3]] = v
    n = struct.unpack_from("<I", obj, 0)[0]
    print(f"numTypes {n} (weather.xml {len(types)}), cycleLen {struct.unpack_from('<I', obj, 0x1884)[0]} (weather.xml {len(cycles)})")

    def as_u32(v):
        if v in ("true", "false"):
            return None
        try:
            return struct.unpack("<I", struct.pack("<f", float(v)))[0]
        except ValueError:
            return joaat(v)

    for off in range(0, 0xc4, 4):
        live = [struct.unpack_from("<I", obj, 4 + i * 0xc4 + off)[0] for i in range(len(types))]
        hits = [f for f in types[0] if all(as_u32(types[i].get(f, "")) == live[i] for i in range(len(types)))]
        bools = [f for f in types[0] if types[0][f] in ("true", "false") and
                 all((types[i][f] == "true") == bool(obj[4 + i * 0xc4 + off]) for i in range(len(types)))]
        fl = struct.unpack_from("<f", obj, 4 + off)[0]
        print(f"+0x{off:02x} {live[0]:08x} ({fl:.6g})  {' '.join(hits) or '-'}  {('bool@byte0: ' + ' '.join(bools)) if bools and not hits else ''}")

    names = [types[i]["Name"] for i in range(len(types))]
    ct = obj[0x1888:0x1888 + len(cycles)]
    cm = obj[0x1988:0x1988 + len(cycles)]
    want_t = bytes(names.index(cycles[i]["CycleName"]) for i in range(len(cycles)))
    want_m = bytes(int(float(cycles[i]["TimeMult"])) for i in range(len(cycles)))
    print("cycle types match:", ct == want_t, " cycle mults match:", cm == want_m)
    for name, off, fmt in [("cycleBaseMs", 0x1a88, "<I"), ("durationMs", 0x1a8c, "<I"), ("timeMs", 0x1a90, "<I"),
                           ("netTime", 0x1a94, "<I"), ("chances", 0x1aa4, "<ff"), ("prev/next", 0x1aac, "<II"),
                           ("interp", 0x1ab4, "<f"), ("override", 0x1ac0, "<iII f"), ("forcedNext/idx", 0x1ad0, "<iI"),
                           ("overrides", 0x1ba0, "<ffffi"), ("overtime", 0x1bb4, "<IIf"), ("water fade", 0x1c94, "<fff"),
                           ("unk1aa0", 0x1aa0, "<I"), ("unk1af8", 0x1af8, "<f"), ("unk1bc0", 0x1bc0, "<I"), ("unk1c40", 0x1c40, "<I")]:
        print(f"{name:16s}", struct.unpack_from(fmt.replace(" ", ""), obj, off))
    for s in peek:
        o = bytes.fromhex(s["weather"])
        print("sample", struct.unpack_from("<IIIf", o, 0x1a8c), "prev/next", names[struct.unpack_from("<I", o, 0x1aac)[0]],
              names[struct.unpack_from("<I", o, 0x1ab0)[0]], "idx", struct.unpack_from("<I", o, 0x1ad4)[0])


if __name__ == "__main__":
    main()

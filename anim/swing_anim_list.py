"""HeroSwingAnimConfig's SwingAnimList (SwingProc_InitAnim 0x132b040) as memory images for the host.

Reads data/msm2/configs/configs/hero/hero_swinganimconfig.config.json and lays every item, condition and weight
modifier out with the reflected type layouts (re/reflect.py). Strings keep only their class hash (+0xc,
crc32_name, 0 for ""). Fields the JSON leaves out take the C++ constructor's value from DEFAULTS (read from the
recorded list in dev/anim-blend-ia1, fn_132b040 sai/sc/sm dumps; tests/anim/initanim_test.cpp compares the
table with every recorded list).

Output data/anim/graph/swinganims.tsal (format: msm2/anim_initanim.h LoadSwingAnimList).
"""
import json
import os
import struct
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "assets"))
sys.path.insert(0, os.path.join(REPO, "re"))
from msm2lib import config as msm2_config  # noqa: E402
from msm2lib.core import crc32_name, extract_by_name  # noqa: E402
import reflect  # noqa: E402

CONFIG_ASSET = "configs/hero/hero_swinganimconfig.config"
OUT = os.path.join(REPO, "data/anim/graph/swinganims.tsal")
ENUMS = {"WeightModType": {"kSet": 0, "kAdd": 1, "kMultiply": 2}}
DEFAULTS = {  # (type, member) -> value for members absent from the JSON
    ("HeroSwingAnimItem", "AllowInChase"): True,
    ("HeroSwingAnimItem", "AllowIndoors"): True,
    ("HeroSwingAnimItem", "SelectionWeightBase"): 1.0,
    ("HeroSwingAnimConditionCharacter", "AllowPeter"): True,
    ("HeroSwingAnimConditionCharacter", "AllowMiles"): True,
    ("HeroSwingAnimWeightModifierFallType", "WeightFactor"): 1.0,
}
RULE_BYTES = 0x28


def layout(types, tname, obj, buf, base):
    t = types[tname]
    for m in t["members"]:
        if m["count"] != 1:
            continue
        off = base + m["off"]
        name = m["name"]
        v = obj[name]["value"] if name in obj else DEFAULTS.get((tname, name))
        code = m["code"]
        if code == 0xd:
            sub = reflect_name(types, m["thash"])
            layout(types, sub, v or {}, buf, off)
        elif v is None:
            continue
        elif code == 0xa:
            struct.pack_into("<I", buf, off + 0xc, crc32_name(v) if v else 0)
        elif code == 0xf:
            struct.pack_into("<B", buf, off, 1 if v else 0)
        elif code == 0x8:
            struct.pack_into("<I", buf, off, int(obj[name]["bits"], 16) if name in obj and "bits" in obj[name]
                             else struct.unpack("<I", struct.pack("<f", float(v)))[0])
        elif code == 0x2:
            struct.pack_into("<I", buf, off, int(v))
        elif code == 0xb:
            struct.pack_into("<I", buf, off, ENUMS[name][v])
        else:
            raise AssertionError(f"{tname}.{name}: member code {code:#x}")


def reflect_name(types, h):
    for n, t in types.items():
        if t["hash"] == h:
            return n
    raise KeyError(f"{h:08x}")


def rules(types, item, key, inner):
    out = []
    for r in item.get(key, {}).get("value", []):
        v = r[inner]["value"]
        tname = v["Type"]["value"]
        t = types[tname]
        assert t["size"] <= RULE_BYTES, tname
        buf = bytearray(RULE_BYTES)
        if key == "ConditionList":  # every recorded condition object holds 5.0f at +0xc under its members
            struct.pack_into("<f", buf, 0xc, 5.0)
        layout(types, tname, v["Obj"]["value"], buf, 0)
        out.append(struct.pack("<II", t["hash"], t["size"]) + bytes(buf))
    return out


def main():
    out_path = sys.argv[1] if len(sys.argv) > 1 else OUT
    types, _ = reflect.load()
    parsed = msm2_config.parse_config(extract_by_name(CONFIG_ASSET), typed=True)
    items = parsed["Content"]["SwingAnimList"]["value"]
    out = [b"TSAL", struct.pack("<I", len(items))]
    for it in items:
        buf = bytearray(types["HeroSwingAnimItem"]["size"])
        layout(types, "HeroSwingAnimItem", it, buf, 0)
        conds = rules(types, it, "ConditionList", "Condition")
        mods = rules(types, it, "WeightModifiers", "WeightModifier")
        struct.pack_into("<I", buf, 0xd0, len(conds))
        struct.pack_into("<I", buf, 0xe8, len(mods))
        out += [bytes(buf), struct.pack("<II", len(conds), len(mods))] + conds + mods
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as fh:
        fh.write(b"".join(out))
    print(f"{len(items)} items -> {out_path}")


if __name__ == "__main__":
    main()

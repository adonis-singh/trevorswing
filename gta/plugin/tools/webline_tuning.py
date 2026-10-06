#!/usr/bin/env python3
"""Web-line sway tuning and asset rope configs for the GTA host (WebRopes, msm2host/webropes.h), taken from MSM2
recordings made with harness/hook/specs/testset/webline.spec (wl_rope_update). HeroSwingConfig's rope configs are
in the host's .tst; this file has what they point to: the sway switch u8 0x9939db0, the default sway block
0xae8ae40, and per rope config (Hero vf+0x80 0x10e99f0's +0x280 / +0x448 / +0x610 / +0x9a0 and the wall run
corner's +0x7d8) its sway type [[c+0x160]+8] and, for type 0xc5c00b23 (the only one the rope update reads besides
0xbe72fe4f, which none has), the two floats [c+0x158]+8 / +0xc. All five point into one array of 16-byte entries
and share one type object; the values are read from the recorded memory at the recorded pointers, and each recorded
config must equal the .tst in its reflected fields at its offset. A config's offset comes from the swing line
(kind 2, created without a config: HeroSwingConfig +0x280).

The six rope config assets that clip events name are built from their .config (read from the install): the three
StartWebLineEvent RopeConfigs (swing_anim_graph.cpp WebLineRopeOf) and the three HeroRopeAttachEvent HeroRopeConfigs
(HeroRopeConfigOf: hero_meleerope, RopeConfig_FastTaut, RopeConfig_HeliAttach). MSM2's HeroRopeConfig is the class
defaults with the .config's fields that the exe's reflection (data/re/reflect.tsv, re/reflect.py) knows written over
them; fields it does not know are ignored. A field's default is its value in every recorded HeroRopeConfig whose
.config leaves it unset (HeroSwingConfig's five in hero_swingconfig.config, and the recorded asset configs); they
must agree. Every recorded asset config (the rope configs outside HeroSwingConfig, told apart by their .config
fields) must equal its build in every reflected field. None of the six .configs sets RopePhysics (+0x158), so all
take the default sway, HeroSwingConfig +0x280's, which the recorded asset configs must have too. The bytes outside
the reflected fields are HeroSwingConfig +0x280's (pointers the host does not follow); recorded HeroSwingConfig
configs are compared with the .tst in the reflected fields (their pointers are per session).

  webline_tuning.py <out> <tst> <session> [<session> ...]
      e.g. data/gta/tuning/webline.tswl2 data/gta/tuning/high_swings.tst dev/webline-3 testset.1005-0709/point_launch

File (little endian): "TSWL0002", u8 sway on, pad[3], default block 0x3c, u32 n, n x {u32 HeroSwingConfig offset,
u32 type hash, f32 [c+0x158]+8, f32 [c+0x158]+0xc}, u32 m, m x {u64 asset id (crc64_path), 0x1c8 config, u32 type
hash, f32 [c+0x158]+8, f32 [c+0x158]+0xc}.
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
sys.path.insert(0, str(ROOT / "assets"))
sys.path.insert(0, str(ROOT / "re"))
import recording  # noqa: E402
import reflect  # noqa: E402
from msm2lib.config import parse_config  # noqa: E402
from msm2lib.core import crc64_path, toc  # noqa: E402

BLOCK = 0x3c
CONFIG = 0x1c8
SWING_CONFIG = 0x10a0
SWING_LINE = 0x280
ROPE_CONFIGS = {"SwingRopeConfig": 0x280, "ZipRopeConfig": 0x448, "YankRopeConfig": 0x610,
                "WallRunCornerRopeConfig": 0x7d8, "CeilingHangConfig": 0x9a0}
SWAY_DEFAULT_TYPE = 0xc5c00b23
HERO_SWING = "configs/hero/hero_swingconfig.config"
ASSETS = ("configs/other/RopeConfig_PerchToPerch.config", "configs/other/ropeconfig_zip_fastfade.config",
          "configs/other/ropeconfig_wallruncrest.config", "configs/hero/hero_meleerope.config",
          "configs/other/RopeConfig_FastTaut.config", "configs/other/RopeConfig_HeliAttach.config")
LEAF_SIZE = {0x8: 4, 0xf: 1, 0x5: 2}  # reflection codes: float, bool, i16


def leaves():
    """HeroRopeConfig's value fields: dotted name -> (offset, size)."""
    types, by_hash = reflect.load()
    out = {}

    def walk(t, base, prefix):
        for m in t["members"]:
            nested = by_hash.get(m["thash"]) if m["code"] == 0xd else None
            if nested in types and m["count"] == 1:
                walk(types[nested], base + m["off"], prefix + m["name"] + ".")
            elif m["code"] in LEAF_SIZE:
                out[prefix + m["name"]] = (base + m["off"], LEAF_SIZE[m["code"]])

    walk(types["HeroRopeConfig"], 0, "")
    return out


def overrides(content, leaf):
    """The .config's fields the reflection knows, encoded: name -> bytes."""
    out = {}

    def walk(node, prefix):
        for k, v in node.items():
            if v.get("type") == "object":
                walk(v["value"], prefix + k + ".")
            elif prefix + k in leaf:
                size = leaf[prefix + k][1]
                if size == 4:
                    out[prefix + k] = (struct.pack("<I", int(v["bits"], 16)) if v["type"] == "f32"
                                       else struct.pack("<f", float(v["value"])))
                elif size == 1:
                    out[prefix + k] = struct.pack("<B", int(bool(v["value"])))
                else:
                    out[prefix + k] = struct.pack("<h", int(v["value"]))

    walk(content, "")
    return out


def updates(path):
    """wl_rope_update pre dumps by label, streamed (a test-set session does not fit in memory)."""
    it = recording.stream(path, {"wl_rope_update"})
    rec = next(it)
    for c in it:
        if not isinstance(c, recording.Call) or c.phase != 0:
            continue
        labels = {d.id: d.label for d in rec.hooks[c.hook].dumps}
        d = {labels[x.id]: x for x in c.dumps if x.ok}
        if {"rope", "cfg", "sway", "swayg", "swayp", "swayt"} <= d.keys():
            yield d


def field(b, leaf, name):
    off, size = leaf[name]
    return bytes(b[off:off + size])


def main():
    out = Path(sys.argv[1])
    tst = Path(sys.argv[2]).read_bytes()
    if tst[:8] != b"TSTUNE02":
        sys.exit(f"{sys.argv[2]}: not a TSTUNE02 tuning file")
    swing = tst[8 + 0x780:8 + 0x780 + SWING_CONFIG]  # after the magic and the tracker
    leaf = leaves()
    t = toc()

    def content(path):
        return parse_config(t.extract(t.find(crc64_path(path))[0]), typed=True)["Content"]

    hero = content(HERO_SWING)
    known = [(f"HeroSwingConfig +{off:#x}", swing[off:off + CONFIG], overrides(hero[name]["value"], leaf))
             for name, off in ROPE_CONFIGS.items()]
    for what, b, ov in known:
        bad = [n for n, e in ov.items() if field(b, leaf, n) != e]
        if bad:
            sys.exit(f"{what}: {HERO_SWING} fields {bad} differ from {sys.argv[2]}")
    asset_ov = {p: overrides(content(p), leaf) for p in ASSETS}

    sway_on, default, mem, types, recorded = None, None, {}, {}, []
    for s in sys.argv[3:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        base, seen = None, {}
        for d in updates(src):
            if base is None and struct.unpack_from("<i", d["rope"].data, 0x8c0)[0] == 2:
                base = d["cfg"].addr - SWING_LINE
            on = d["sway"].data[0]
            if struct.unpack_from("<Q", d["swayg"].data, 0)[0] != 0:
                sys.exit(f"{s}: the global sway override [0xae8ae28] is set; the host has none")
            block = bytes(d["swayg"].data[0x18:0x18 + BLOCK])
            if sway_on is None:
                sway_on, default = on, block
            if (on, block) != (sway_on, default):
                sys.exit(f"{s}: the sway switch or default block changed")
            for i, b in enumerate(d["swayp"].data):
                if mem.setdefault(d["swayp"].addr + i, b) != b:
                    sys.exit(f"{s}: sway memory at {d['swayp'].addr + i:#x} changed")
            obj = struct.unpack_from("<Q", d["cfg"].data, 0x160)[0]
            ty = struct.unpack_from("<I", d["swayt"].data)[0]
            if types.setdefault(obj, ty) != ty:
                sys.exit(f"{s}: sway type of {obj:#x} changed")
            cfg = bytes(d["cfg"].data[:CONFIG])
            if seen.setdefault(d["cfg"].addr, cfg) != cfg:
                sys.exit(f"{s}: rope config {d['cfg'].addr:#x} changed")
        if base is None:
            sys.exit(f"{s}: no swing line (kind 2 rope) to place HeroSwingConfig")
        for addr, cfg in seen.items():
            off = addr - base
            if 0 <= off < SWING_CONFIG:
                # The reflected fields; the pointers (sway block +0x158, dissolve material +0x188) are per session.
                bad = [n for n in leaf if field(cfg, leaf, n) != field(swing[off:off + CONFIG], leaf, n)]
                if bad:
                    sys.exit(f"{s}: HeroSwingConfig +{off:#x} fields {bad} differ from {sys.argv[2]}")
                continue
            match = [p for p, ov in asset_ov.items() if all(field(cfg, leaf, n) == e for n, e in ov.items())]
            if len(match) != 1:
                sys.exit(f"{s}: rope config {addr:#x} outside HeroSwingConfig matches assets {match}")
            recorded.append((f"{s} {addr:#x} ({match[0]})", cfg, asset_ov[match[0]], match[0]))
    if sway_on is None:
        sys.exit("no wl_rope_update calls with the sway dumps")

    defaults = {}
    for n in leaf:
        vals = {field(b, leaf, n) for _, b, ov, *_ in known + recorded if n not in ov}
        if len(vals) > 1:
            sys.exit(f"HeroRopeConfig {n}: recorded configs that leave it unset disagree")
        if vals:
            defaults[n] = vals.pop()

    def sway_of(what, cfg):
        block, obj = struct.unpack_from("<QQ", cfg, 0x158)
        if obj not in types:
            sys.exit(f"{what}: sway type object {obj:#x} not recorded")
        if types[obj] != SWAY_DEFAULT_TYPE:
            sys.exit(f"{what}: sway type {types[obj]:#x}; the host reads only {SWAY_DEFAULT_TYPE:#x}")
        if any(block + i not in mem for i in range(8, 0x10)):
            sys.exit(f"{what}: sway block {block:#x} +8..+0x10 not recorded")
        return struct.pack("<I", types[obj]) + bytes(mem[block + i] for i in range(8, 0x10))

    built = {}
    for p, ov in asset_ov.items():
        b = bytearray(swing[SWING_LINE:SWING_LINE + CONFIG])
        for n, (off, size) in leaf.items():
            v = ov.get(n, defaults.get(n))
            if v is None:
                sys.exit(f"{p}: no recorded default for {n}")
            b[off:off + size] = v
        built[p] = bytes(b)
    default_sway = sway_of(f"HeroSwingConfig +{SWING_LINE:#x}", swing[SWING_LINE:SWING_LINE + CONFIG])
    for what, cfg, _, p in recorded:
        bad = [n for n in leaf if field(cfg, leaf, n) != field(built[p], leaf, n)]
        if bad:
            sys.exit(f"{what}: fields {bad} differ from the build")
        if sway_of(what, cfg) != default_sway:
            sys.exit(f"{what}: sway differs from HeroSwingConfig +{SWING_LINE:#x}'s")
        print(f"{what}: equal to the build in {len(leaf)} fields, default sway")
    if not recorded:
        sys.exit("no recorded asset config to check the builds against")

    b = bytearray(b"TSWL0002")
    b += struct.pack("<B3x", sway_on) + default + struct.pack("<I", len(ROPE_CONFIGS))
    for off in ROPE_CONFIGS.values():
        sway = sway_of(f"HeroSwingConfig +{off:#x}", swing[off:off + CONFIG])
        b += struct.pack("<I", off) + sway
        print(f"+{off:#x}: type {struct.unpack_from('<I', sway)[0]:#x}, sway {struct.unpack_from('<ff', sway, 4)}")
    b += struct.pack("<I", len(ASSETS))
    for p in ASSETS:
        b += struct.pack("<Q", crc64_path(p)) + built[p] + default_sway
        print(f"{p}: {len(asset_ov[p])} fields from the .config")
    out.write_bytes(bytes(b))
    print(f"{out}: sway {'on' if sway_on else 'off'}, {len(ASSETS)} asset configs")


if __name__ == "__main__":
    main()

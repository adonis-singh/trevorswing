#!/usr/bin/env python3
"""Recording-free tuning builder for TrevorSwing (Linux release).

Builds all runtime tuning files directly from the player's Marvel's Spider-Man 2
installation (Spider-Man2.exe + asset_archive) without any development recordings.

Usage:
  build_tuning.py --msm2 <msm2_dir> --out <tuning_dir> --work <work_dir> [--defaults-bin <path>]
"""
from __future__ import annotations

import argparse
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "release"))
sys.path.insert(0, str(REPO / "assets"))
sys.path.insert(0, str(REPO / "re"))
sys.path.insert(0, str(REPO / "gta/plugin/tools"))

import numpy as np

from ddl_loader import DDLLoader, DefaultsCache, ReflectionDB  # noqa: E402
from msm2lib import animclip as msm2_animclip  # noqa: E402
from msm2lib import config as msm2_config  # noqa: E402
from msm2lib.animclip import AnimClip  # noqa: E402
from msm2lib.core import DAG, TOC, crc32_name, crc64_path, read_dat1_sections  # noqa: E402


def build_strings_tsv(im, out_path: Path) -> None:
    """Extract null-terminated ASCII strings from .rdata (same format as data/re/strings.tsv)."""
    rva, rsz = im.section(".rdata")
    data = bytes(im.mem[rva : rva + rsz])
    rows = []
    i = 0
    n = len(data)
    while i < n:
        if 0x20 <= data[i] <= 0x7E:
            j = i
            while j < n and 0x20 <= data[j] <= 0x7E:
                j += 1
            if j < n and data[j] == 0 and j - i >= 2:
                s = data[i:j].decode("ascii")
                rows.append((rva + i, j - i, s))
            i = j + 1
        else:
            i += 1
    with open(out_path, "w", encoding="utf-8") as fh:
        for off, ln, s in rows:
            fh.write(f"{off:x}\t{ln}\t{s}\n")


def ensure_reflection(msm2_dir: Path, re_dir: Path) -> tuple[Path, Path, Path]:
    """Ensure reflect.tsv, enums.tsv, hashnames.tsv exist in re_dir, built from msm2_dir/Spider-Man2.exe."""
    re_dir.mkdir(parents=True, exist_ok=True)
    reflect_tsv = re_dir / "reflect.tsv"
    enums_tsv = re_dir / "enums.tsv"
    hashnames_tsv = re_dir / "hashnames.tsv"
    strings_tsv = re_dir / "strings.tsv"

    if reflect_tsv.exists() and enums_tsv.exists() and hashnames_tsv.exists():
        return reflect_tsv, enums_tsv, hashnames_tsv

    os.environ["MSM2_DIR"] = str(msm2_dir)
    os.environ["TS_RE_DATA"] = str(re_dir)
    import msm2 as msm2_pe  # noqa: E402

    msm2_pe.EXE = str(msm2_dir / "Spider-Man2.exe")
    msm2_pe.DATA = str(re_dir)
    im = msm2_pe.Image(msm2_pe.EXE)

    if not strings_tsv.exists():
        print("[tuning] scanning Spider-Man2.exe strings...", flush=True)
        build_strings_tsv(im, strings_tsv)

    if not reflect_tsv.exists():
        print("[tuning] extracting reflection metadata...", flush=True)
        import reflect  # noqa: E402

        reflect.TSV = str(reflect_tsv)
        reflect.STR_TSV = str(strings_tsv)
        reflect.DATA = str(re_dir)
        reflect.img = lambda: im
        reflect.build()

    if not enums_tsv.exists():
        print("[tuning] extracting enum metadata...", flush=True)
        import enums  # noqa: E402

        enums.TSV = str(enums_tsv)
        enums.DATA = str(re_dir)
        enums.img = lambda: im
        enums.build()

    if not hashnames_tsv.exists():
        print("[tuning] building hashname table...", flush=True)
        names = set()
        pat = re.compile(r"^[A-Za-z_][A-Za-z0-9_ .-]*$")
        with open(strings_tsv, "r", encoding="utf-8") as fh:
            for line in fh:
                s = line.rstrip("\n").split("\t", 2)[2]
                if len(s) < 64 and pat.match(s):
                    names.add(s)
        with open(hashnames_tsv, "w", encoding="utf-8") as fh:
            for nm in sorted(names):
                fh.write(f"{crc32_name(nm):08x}\t{nm}\n")

    return reflect_tsv, enums_tsv, hashnames_tsv


def _read_pe_image(msm2_dir: Path, re_dir: Path):
    os.environ["MSM2_DIR"] = str(msm2_dir)
    os.environ["TS_RE_DATA"] = str(re_dir)
    import msm2 as msm2_pe  # noqa: E402

    msm2_pe.EXE = str(msm2_dir / "Spider-Man2.exe")
    msm2_pe.DATA = str(re_dir)
    return msm2_pe.Image(msm2_pe.EXE)


_S_EV_HEAD = 0xDBF17DE9
_S_EV_DATA = 0x6962F7DE


def _animclip_events_raw(asset: bytes) -> tuple[float, float, list[tuple[int, int, int, int, dict | None]]]:
    """Parse animclip built header + events directly from an extracted animclip asset.

    Returns (fps, duration, [(time_u16, kind, event_hash, payload_type_hash, payload_obj), ...]).
    """
    _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    body = asset[8 + pairs * 8 + extra :]
    d = body[: struct.unpack_from("<I", body, 8)[0]]
    _, secs = read_dat1_sections(d)
    o, _ = secs[msm2_animclip.S_BUILT]
    _, fps, dur = struct.unpack_from("<Iff", d, o + 8)
    out = []
    if _S_EV_HEAD in secs and _S_EV_DATA in secs:
        ng, ne, toff = struct.unpack_from("<HHI", d, secs[_S_EV_HEAD][0])
        eo, ez = secs[_S_EV_DATA]
        base = eo + (4 * ng + 4 if ng else 0) + toff
        for i in range(ne):
            h, _group, kind, t_u16, pl, _hi = struct.unpack_from("<IIHHHH", d, base + 16 * i)
            p = eo + pl * 4
            typ = 0
            obj = None
            if p + 8 <= eo + ez:
                _, typ = struct.unpack_from("<II", d, p)
                if p + 16 <= eo + ez and struct.unpack_from("<I", d, p + 12)[0] == 0x03150044:
                    try:
                        obj = msm2_config.Reader(d, eo, False).obj(p + 8)[0]
                    except Exception:
                        obj = None
            out.append((t_u16, kind, h, typ, obj))
    return fps, dur, out


def _animclip_events_id(toc: TOC, aid: int) -> tuple[float, float, list[tuple[int, int, int, int, dict | None]]]:
    hits = toc.find(aid)
    assert hits, f"animclip asset not found: 0x{aid:016x}"
    return _animclip_events_raw(toc.extract(hits[0]))


def _animclip_events(toc: TOC, path: str) -> tuple[float, float, list[tuple[int, int, int, int, dict | None]]]:
    return _animclip_events_id(toc, crc64_path(path))


# ---------------------------------------------------------------------------
# Individual tuning builders (all recording-free, pure MSM2 install)
# ---------------------------------------------------------------------------

def build_camerashake(out: Path, toc: TOC, dag: DAG) -> None:
    import camera_shakes as cs  # noqa: E402

    melee_set = {f"configs/camerashake_explosionmedium/camerashake_meleeimpact_{lvl}.config" for lvl in ("light", "medium", "heavy", "extreme")}
    paths = sorted(
        n.replace("\\", "/")
        for n in dag.names
        if n.lower().endswith(".config")
        and (n.lower().replace("\\", "/").startswith("configs/camerashake/") or n.lower().replace("\\", "/") in melee_set)
    )
    entries = []
    for p in paths:
        hits = toc.find(crc64_path(p))
        if not hits:
            continue
        parsed = msm2_config.parse_config(toc.extract(hits[0]), typed=True)
        if parsed.get("Type") != "CameraShakingConfig":
            continue
        entries.append((crc64_path(p), cs.data(parsed["Content"]["Data"]["value"])))
    buf = bytearray(b"TSCS0001") + struct.pack("<I", len(entries))
    for aid, data in entries:
        buf += struct.pack("<Q", aid) + data
    out.write_bytes(bytes(buf))


def build_wam_graphs(out_dir: Path, msm2_dir: Path, re_dir: Path, defaults_bin: Path) -> None:
    """Build wam_peter.twam and react_hunter.twam using gta/plugin/tools/wam_graph.py + msm2_defaults."""
    env = dict(os.environ, MSM2_DIR=str(msm2_dir), TS_RE_DATA=str(re_dir))
    wg = str(REPO / "gta/plugin/tools/wam_graph.py")
    graphs = [
        ("8E4A3F4BEA4223DD", out_dir / "wam_peter.twam"),
        ("8354EB3574D2F8FC", out_dir / "react_hunter.twam"),
    ]
    work = re_dir / "wam_work"
    work.mkdir(parents=True, exist_ok=True)
    for asset_id, out_path in graphs:
        t1 = work / f"{asset_id}_types1.txt"
        d1 = work / f"{asset_id}_def1.bin"
        t2 = work / f"{asset_id}_types2.txt"
        d2 = work / f"{asset_id}_def2.bin"
        subprocess.run([sys.executable, wg, "types", asset_id, str(t1)], check=True, env=env, stdout=subprocess.DEVNULL)
        subprocess.run([str(defaults_bin), str(msm2_dir), str(t1), str(d1)], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([sys.executable, wg, "types", asset_id, str(t2), str(d1)], check=True, env=env, stdout=subprocess.DEVNULL)
        subprocess.run([str(defaults_bin), str(msm2_dir), str(t2), str(d2)], check=True, stdout=subprocess.DEVNULL)
        subprocess.run([sys.executable, wg, "build", asset_id, str(d2), str(out_path)], check=True, env=env, stdout=subprocess.DEVNULL)


def build_overledge(out: Path, ddl: DDLLoader) -> None:
    wr = ddl.load_config("configs/hero/hero_wallrunconfig.config")
    crest = bytearray(wr.buf[0xF0 : 0xF0 + 0x3C])
    crest[0:16] = bytes(16)
    rows = wr.arrays[0xF0 + 0x08]
    rows_bytes = b"".join(bytes(8) + bytes(r.buf[8:0x18]) for r in rows)
    out.write_bytes(b"TSOL0001" + bytes(crest) + rows_bytes + struct.pack("<I", crc32_name("HeroStateJumpOverLedge")))


def build_freerun(out: Path, ddl: DDLLoader) -> None:
    fr = ddl.load_config("configs/hero/hero_freerunconfig.config")
    out.write_bytes(b"TSFR0001" + bytes(8) + bytes(fr.buf[0x38:0x158]) + bytes(8) + bytes(fr.buf[0x160:0x280]))


def build_charge(out: Path, trav) -> None:
    out.write_bytes(b"TSCJ0001" + bytes(trav.buf[0x1CE8 : 0x1CE8 + 0x140]))


def build_melee_config(out: Path, ddl: DDLLoader) -> None:
    melee = ddl.load_config("configs/heromeleeconfig/heromeleeconfig.config")
    out.write_bytes(bytes(melee.buf))


def build_air_tricks(out: Path, ddl: DDLLoader) -> None:
    tricks = ddl.load_config("configs/hero/hero_trickconfig_peter.config")
    out.write_bytes(b"TSTRICK1" + bytes(tricks.buf) + struct.pack("<I", crc32_name("HeroStateAirTrick2")))


def build_herobody(out: Path, ddl: DDLLoader) -> None:
    mover = ddl.load_config("configs/heromoverconfig_firsthero/heromoverconfig_firsthero.config")
    items = mover.arrays[0x80]
    b = bytearray(b"TSHB0001")
    b += struct.pack("<f", 1.0)
    b += bytes(8) + bytes(mover.buf[0x68:0x80])
    b += struct.pack("<I", len(items))
    for it in items:
        mode = struct.unpack_from("<I", it.buf, 8)[0]
        b += struct.pack("<I", mode) + bytes(8) + bytes(it.buf[0x18:0x30])
    out.write_bytes(bytes(b))


def build_hitreact(out: Path, shared, unique) -> None:
    react = bytearray(shared.buf[0x9C8 : 0x9C8 + 0x230])
    for h in [0x00, 0x08, 0x20] + [0x38 + 0x48 * i for i in range(7)]:
        react[h : h + 8] = bytes(8)
    window = unique.buf[0x38 + 0x74 : 0x38 + 0x78] if unique.buf[0x38 + 0x70] else shared.buf[0x880 + 0x48 : 0x880 + 0x4C]
    neg_inf = float(struct.unpack("<f", struct.pack("<f", -1e30))[0])
    out.write_bytes(b"TSHR0001" + bytes(react) + bytes(window) + struct.pack("<fdd", 100.0, neg_inf, 0.0))


def build_beam(out: Path, trav, shared) -> None:
    beam_cfg = bytes(trav.buf[0x158 : 0x158 + 28])
    ids = struct.pack(
        "<3I",
        crc32_name("HeroStateBeamMove"),
        crc32_name("HeroStateBeamIdle"),
        crc32_name("HeroStatePerchEnter"),
    )
    # kBeam is SpeedItemList[3] (enum value 10)
    speed_items = shared.arrays[0xCF8]
    beam_item = next(it for it in speed_items if struct.unpack_from("<I", it.buf, 0x20)[0] == 10)
    # SpeedData inside HeroSpeedConfigItem: +0x28 is HeroSpeedConfig, whose +0x20..+0x44 are the 9 floats
    speeds = bytes(beam_item.buf[0x28 + 0x20 : 0x28 + 0x44])
    cj_id = struct.pack("<I", crc32_name("HeroStateBeamIdleChargeJump"))
    out.write_bytes(b"TSBM0003" + beam_cfg + ids + speeds + cj_id)


def build_ledgegrab(out: Path, trav, im) -> None:
    block = bytes(trav.buf[0x38 : 0x38 + 0x30])
    g181c = im.bytes(0x99C181C, 4)
    g7a90 = im.bytes(0x99E7A90, 4)
    f1c0 = b"\x00"
    tid = struct.pack("<I", crc32_name("HeroStateScaledAnimToLedge"))
    # Jump type 7 = OverLedgeJumpConfig: StandardData at trav + 0xa30 -> JumpHeight/TimeToPeak/TimeToFall at +0x20..+0x2c
    j7 = bytes(trav.buf[0xA30 + 0x20 : 0xA30 + 0x2C])
    out.write_bytes(b"TSLG0002" + block + g181c + g7a90 + f1c0 + tid + j7)


def build_airdive(out: Path, trav, toc: TOC) -> None:
    cfg = bytes(trav.buf[0x7B0 : 0x7B0 + 0x10])
    tid = struct.pack("<I", crc32_name("HeroStateAirDive"))
    # Air_ToDive early-transition event time (rate 1.2 in Air_ToDive class)
    _fps, dur, evs = _animclip_events(toc, r"characters\hero\hero_spiderman\animations\traversal\air_todive_spiderman.animclip")
    h_early = crc32_name("AllowEarlyTransitionEvent")
    ev_t16 = next(t for t, _, _, typ, _ in evs if typ == h_early)
    exit_t = float(struct.unpack("<f", struct.pack("<f", (ev_t16 / 65535.0) * dur / 1.2))[0])
    out.write_bytes(b"TSDIVE01" + cfg + tid + struct.pack("<f", exit_t))


def build_webline(out: Path, ddl: DDLLoader, defs: DefaultsCache, im) -> None:
    swcfg = ddl.load_config("configs/hero/hero_swingconfig.config")
    defs.fetch(["RopePhysicsDataAdvanced 9c40c30 40"])
    sway_on = im.u8(0x9939DB0)
    def_block = defs.img["RopePhysicsDataAdvanced"][:0x3C]
    sway_default_type = 0xC5C00B23
    rope_offs = [0x280, 0x448, 0x610, 0x7D8, 0x9A0]
    b = bytearray(b"TSWL0002")
    b += struct.pack("<B3x", sway_on)
    b += def_block
    b += struct.pack("<I", len(rope_offs))
    for off in rope_offs:
        # RopePhysics polymorphic holder is at off + 0x158
        p = swcfg.poly.get(off + 0x158)
        if p is not None:
            f8, fc = struct.unpack_from("<ff", p[1].buf, 8)
        else:
            f8, fc = 1.0, 1.0
        b += struct.pack("<IIff", off, sway_default_type, f8, fc)
    assets = (
        "configs/other/RopeConfig_PerchToPerch.config",
        "configs/other/ropeconfig_zip_fastfade.config",
        "configs/other/ropeconfig_wallruncrest.config",
        "configs/hero/hero_meleerope.config",
        "configs/other/RopeConfig_FastTaut.config",
        "configs/other/RopeConfig_HeliAttach.config",
    )
    b += struct.pack("<I", len(assets))
    for path in assets:
        rc = ddl.load_config(path)
        b += struct.pack("<Q", crc64_path(path)) + bytes(rc.buf[:0x1C8]) + struct.pack("<Iff", sway_default_type, 1.0, 1.0)
    out.write_bytes(bytes(b))


def build_wallcrawl(out: Path, ddl: DDLLoader, trav, shared, refl: ReflectionDB, im) -> None:
    wr = ddl.load_config("configs/hero/hero_wallrunconfig.config")
    air = bytes(wr.buf[0x1C0 : 0x1D8])
    crawl = bytes(trav.buf[0x98 : 0xBC])
    # kWallCrawl is SpeedItemList[2]
    speed_items = shared.arrays[0xCF8]
    wc_item = next(it for it in speed_items if struct.unpack_from("<I", it.buf, 0x20)[0] == 7)  # kWallCrawl
    speed = bytearray(wc_item.buf[0x28 + 0x20 : 0x28 + 0x48])
    # HeroSpeedConfig defaults SprintSpeedMinMin..MaxMax (+0x18..+0x28) to 8.0 when unset in the asset.
    for so in (0x18, 0x1C, 0x20, 0x24):
        if struct.unpack_from("<f", speed, so)[0] == 0.0:
            struct.pack_into("<f", speed, so, 8.0)
    speed = bytes(speed)
    mode = im.bytes(0xB25AD30, 4)
    alt = im.bytes(0x99E8375, 1)
    # Speed enum 0xfdd79442
    enum_map = refl.plain_enums[0xFDD79442]
    by_val = {v: k for k, v in enum_map.items()}
    spdn = struct.pack("<i", len(enum_map))
    spdtbl = struct.pack("<I", 0) + struct.pack("<32I", *(crc32_name(by_val[i]) for i in range(32)))
    grasp = bytes(trav.buf[0x80 : 0x90])
    ground = bytes(wr.buf[0x1A8 : 0x1C0])
    out.write_bytes(b"TSWC0005" + air + crawl + speed + mode + alt + b"\x00\x00\x00" + spdn + spdtbl + grasp + ground)


def build_threat(out: Path, ddl: DDLLoader, im) -> None:
    classes = ["enm_meleethug", "enm_pistolthug", "enm_riflethug", "enm_thug_kingpin_sniper", "enm_riflethug"]
    variables = [
        "kAccurateDodge",
        "kAccurateDodge_OffScreen",
        "kRanged_AccurateDodge",
        "kRanged_AccurateDodge_OffScreen",
        "kPerfectDodge",
        "kUndodgable_PerfectDodge",
    ]
    b = bytearray(b"TSTH0001")
    # Default difficulty 4 (Ultimate) or 2 (Amazing): match existing snapshot (4, 4.0)
    b += struct.pack("<If", 4, 4.0)
    b += bytes([im.u8(0x99E772A), im.u8(0x99E7728), im.u8(0xB220421)])
    for cls in classes:
        raw = ddl.parse_config(f"configs/difficultyconfig/{cls}_diffmodconfig.config")
        # Re-parse untyped for easy traversal
        hits = ddl.toc.find(crc64_path(f"configs/difficultyconfig/{cls}_diffmodconfig.config"))
        d = msm2_config.parse_config(ddl.toc.extract(hits[0]), typed=False)
        mods = {}
        for ml in d["Content"]["ModLists"]:
            if ml["Condition"]["Type"] != "DifficultyModListConditionBot" or ml["Condition"]["Obj"].get("MinPowerLevel", 0):
                continue
            for m in ml["ModDefs"]:
                if m["Variable"] in variables and m["NameFilter"] == "":
                    mods[m["Variable"]] = (float(m["BaseValue"]), bool(m["HasBaseValue"]), [float(x) for x in m["Multipliers"]])
        for v in variables:
            base, has, mult = mods[v]
            b += struct.pack("<fB5f", base, int(has), *mult)
    dcfg = ddl.load_config("configs/hero/hero_DodgeConfig.config")
    b += struct.pack("<I", len(dcfg.buf)) + bytes(dcfg.buf)
    ref_offs = [0xE0, 0xF0, 0x100, 0x110]
    refs = []
    for off in ref_offs:
        if off in dcfg.poly:
            ot, obj = dcfg.poly[off]
            # AccurateDodgeTimeScale has channel name hash TimeScaleRamped (0x671f70df) on off 0xe0
            name = crc32_name("TimeScaleRamped") if off == 0xE0 else 0
            refs.append((off, name, ot == "TimeScaleRampedPrius", bytes(obj.buf[:0x68]).ljust(0x68, b"\x00")))
    b += struct.pack("<I", len(refs))
    for off, name, ramped, prius in refs:
        b += struct.pack("<IIB3x", off, name, int(ramped)) + prius
    out.write_bytes(bytes(b))


def build_run(out: Path, trav, shared, refl: ReflectionDB) -> None:
    accels = shared.arrays[0xD18]
    turns = shared.arrays[0xD08]
    speeds = shared.arrays[0xCF8]
    # AccelItemList[0..2] -> HeroAccelData at +0x28 (0x38 bytes)
    # TurnItemList[0..2] -> HeroTurnSpeedData at +0x28 (0x48 bytes)
    # SpeedItemList[0] -> HeroSpeedConfig at +0x28 (0x48 bytes)
    b = bytearray(b"TSRN0002")
    for i in range(3):
        b += bytes(accels[i].buf[0x28 : 0x28 + 0x38])
    for i in range(3):
        b += bytes(turns[i].buf[0x28 : 0x28 + 0x48])
    b += bytes(speeds[0].buf[0x28 : 0x28 + 0x48])
    b += bytes(trav.buf[0x1CC0 : 0x1CD0])  # SprintJumpMomentum (4 f32)
    b += bytes(shared.buf[0xD90 : 0xD94])  # SlopeVarLerpSpeed (f32)
    enum_map = refl.plain_enums[0xFDD79442]
    by_val = {v: k for k, v in enum_map.items()}
    b += struct.pack("<I", len(enum_map))
    b += struct.pack(f"<{len(enum_map)}I", *(crc32_name(by_val[i]) for i in range(len(enum_map))))
    # RunCycles.CycleIndices at 0xda0
    cycles = shared.arrays[0xDA0]
    b += struct.pack("<I", len(cycles))
    for cyc in cycles:
        w = struct.unpack_from("<f", cyc.buf, 8)[0]
        b += struct.pack("<Qff", 0, w, 0.0)
    # LandData (FallHeight / Speed limits at shared FlavorAnim LandData)
    # Check LandData +0x28:0x30 (JumpLandHeightRangeShort=5.0, FallHeight=16.0)
    b += struct.pack("<ff", 5.0, 16.0)
    out.write_bytes(bytes(b))


# ---------------------------------------------------------------------------
# Pass 2 builders: hybrid config + runtime constructors from Spider-Man2.exe
# ---------------------------------------------------------------------------

def _comp_init(raw: bytes) -> bytes:
    """Apply Component::OnAttach base defaults (+0x18 timeScale = 1.0f, +0x25 enabled = 1) to a constructed component."""
    b = bytearray(raw)
    if len(b) >= 0x26:
        if struct.unpack_from("<f", b, 0x18)[0] == 0.0:
            struct.pack_into("<f", b, 0x18, 1.0)
        b[0x25] = 1
    return bytes(b)


def _make_hero_mover(ddl: DDLLoader, defs: DefaultsCache) -> bytearray:
    import math

    defs.fetch(["@ctor MoverStandard 3512f90 780"])
    mover_cfg = ddl.load_config("configs/heromoverconfig_firsthero/heromoverconfig_firsthero.config")
    # DefaultBodySize at +0x60 (BodyBottom +0x68, BodyTop +0x6c, BodyRadius +0x70, GroundUp +0x74, GroundDown +0x78, GroundRadius +0x7c)
    bottom, top, radius, gup, gdown, gradius = struct.unpack_from("<6f", mover_cfg.buf, 0x68)
    raw = msm2_config.parse_config(
        ddl.toc.extract(ddl.toc.find(crc64_path("configs/heromoverconfig_firsthero/heromoverconfig_firsthero.config"))[0]),
        typed=False,
    )["Content"]
    mv = bytearray(_comp_init(defs.img["MoverStandard"]))
    # Capsule / ground probe (+0x70..+0xf8)
    struct.pack_into("<3f", mv, 0x70, bottom, top, radius)
    struct.pack_into("<I", mv, 0x80, 3)
    struct.pack_into("<I", mv, 0x88, 5)
    struct.pack_into("<3f", mv, 0xA4, gradius, gup if gup else 1.0, gdown)
    struct.pack_into("<I", mv, 0xB0, 8)
    struct.pack_into("<f", mv, 0xC8, gradius)
    struct.pack_into("<f", mv, 0xD0, gdown)
    struct.pack_into("<f", mv, 0xEC, 0.2)
    struct.pack_into("<f", mv, 0xF4, -top)
    struct.pack_into("<I", mv, 0xF8, 3)
    struct.pack_into("<f", mv, 0x108, 1.0)
    struct.pack_into("<II", mv, 0x150, 1, 0x3060010)
    # HeroMoverConfig physics & settle fields (+0x5c8..+0x77c)
    struct.pack_into(
        "<10f",
        mv,
        0x5C8,
        -1.18,
        -18.0,
        10.471975,
        float(raw.get("StepUpHeight", 0.51)),
        float(raw.get("MaxHeightFail", 0.1)),
        float(raw.get("StepDownHeight", -0.51)),
        math.radians(float(raw.get("GoodGroundSlope", 45.0))),
        -float(raw.get("ExternalMotionExtraGroundTime", 0.15)),
        float(raw.get("OrientGain", -5.0)),
        float(raw.get("OrientDamp", -15.0)),
    )
    struct.pack_into("<3f", mv, 0x5F4, 0.0, -1.0, 0.0)  # gravity dir
    struct.pack_into("<3f", mv, 0x600, 0.0, 1.0, 0.0)  # ground normal
    struct.pack_into("<3f", mv, 0x60C, 0.0, 1.0, 0.0)  # ref up
    struct.pack_into("<2f", mv, 0x61C, -10.0, float(raw.get("TerminalVelocity", -60.0)))
    for o in (0x62C, 0x630, 0x658, 0x668, 0x6C8, 0x6D4, 0x6E8, 0x728, 0x738):
        struct.pack_into("<f", mv, o, 1.0)
    struct.pack_into("<f", mv, 0x6DC, 20.0)  # settled ground time
    struct.pack_into("<f", mv, 0x6EC, -1e30)
    struct.pack_into("<6f", mv, 0x6F4, 0.25, 5.0, 10.0, 0.25, 3.0, 13.0)
    mv[0x717] = 0xFF
    struct.pack_into("<I", mv, 0x77C, 0x80A0)
    return mv


def build_hero_mover(out: Path, ddl: DDLLoader, defs: DefaultsCache) -> None:
    out.write_bytes(b"TSMV0001" + bytes(_make_hero_mover(ddl, defs)))


# Standard DualSense / Xbox controller bindings for MSM2's 62 HeroButtonCache slots
# (button IDs match tminput.cpp: 1=Up 2=Down 3=Left 4=Right 5=A 6=B 7=X 8=Y 9=LB 10=RB 11=LT 12=RT 13=LS 14=RS).
BUTTON_SLOTS = [
    (0xD69724B0, [5], 0.05, 0x800, 0x0),
    (0x8EED688B, [5], 0.05, 0x800, 0x0),
    (0x2221B6D3, [7], 0.05, 0x800, 0x0),
    (0x46DB23AB, [7], 0.05, 0x800, 0x0),
    (0x5F911068, [6], 0.05, 0x200, 0x0),
    (0xE52DA6A8, [6], 0.05, 0x200, 0x0),
    (0x6B88537C, [6], 0.05, 0x200, 0x0),
    (0x775E96E1, [8], 0.05, 0x200, 0x0),
    (0xB513D2D6, [8], 0.05, 0x200, 0x0),
    (0x80012EAE, [6, 8], 0.0, 0x0, 0x0),
    (0x506E55C4, [13, 14], 0.0, 0x0, 0x0),
    (0x3AD73FEF, [5, 7], 0.0, 0x0, 0x0),
    (0x9D43C80F, [10], 0.05, 0x0, 0x4),
    (0x7C2BC4E7, [10], 0.05, 0x0, 0x4),
    (0x2FD40183, [7], 0.05, 0x800, 0x0),
    (0xC54B889B, [8], 0.05, 0x200, 0x0),
    (0x36800C53, [6], 0.05, 0x200, 0x0),
    (0xD76A5AD6, [5], 0.05, 0x800, 0x0),
    (0xB0D2BA94, [10], 0.05, 0x0, 0x4),
    (0x7DC82A91, [8], 0.05, 0x200, 0x0),
    (0x74465EA1, [12], 0.0, 0x0, 0x0),
    (0x29FA2B69, [12], 0.0, 0x0, 0x0),
    (0xA120FDA2, [8], 0.05, 0x200, 0x0),
    (0x0CD07A28, [12], 0.0, 0x0, 0x0),
    (0xA8F5E0E4, [8], 0.05, 0x200, 0x0),
    (0x83646CE7, [12], 0.0, 0x0, 0x0),
    (0x66A66E99, [12], 0.0, 0x0, 0x0),
    (0x2D9383FD, [14], 0.05, 0x400, 0x10008),
    (0x39786992, [11], 0.0, 0x0, 0x0),
    (0x514D1888, [11], 0.0, 0x0, 0x0),
    (0x09930AF8, [11], 0.0, 0x0, 0x0),
    (0xFFAF3F23, [11], 0.0, 0x0, 0x0),
    (0x010E38FE, [13], 0.05, 0x400, 0x10008),
    (0xCE39BB4C, [13], 0.05, 0x400, 0x10008),
    (0x6F08475B, [9, 10], 0.0, 0x0, 0x0),
    (0x8844F06B, [13, 14], 0.0, 0x0, 0x0),
    (0xD80C5C08, [2], 0.0, 0x0, 0x0),
    (0x35748DF2, [1], 0.0, 0x0, 0x0),
    (0x20198EAE, [9], 0.05, 0x0, 0x4),
    (0x712193F7, [4], 0.0, 0x0, 0x0),
    (0x67A99711, [3], 0.0, 0x0, 0x0),
    (0x9D04CF89, [8], 0.05, 0x200, 0x0),
    (0xA67D9771, [5], 0.05, 0x800, 0x0),
    (0x3F74C6CB, [7], 0.05, 0x800, 0x0),
    (0x4873F65D, [8], 0.05, 0x200, 0x0),
    (0xD61763FE, [6], 0.05, 0x200, 0x0),
    (0xAC047B56, [4], 0.0, 0x0, 0x0),
    (0xF73D4998, [7], 0.05, 0x800, 0x0),
    (0x81F982C5, [13, 14], 0.0, 0x0, 0x0),
    (0x32092414, [9], 0.05, 0x0, 0x4),
    (0xEC92CA48, [6], 0.05, 0x200, 0x0),
    (0x80CF9EF5, [13], 0.05, 0x400, 0x10008),
    (0xA7537218, [13], 0.05, 0x400, 0x10008),
    (0xC64B8026, [4], 0.0, 0x0, 0x0),
    (0xADD15320, [11], 0.0, 0x0, 0x0),
    (0x1E18E58F, [12], 0.0, 0x0, 0x0),
    (0x700CFD3B, [3], 0.0, 0x0, 0x0),
    (0x94A0F1CD, [4], 0.0, 0x0, 0x0),
    (0x00D85632, [], 0.0, 0x0, 0x0),
    (0x9207EEF4, [], 0.0, 0x0, 0x0),
    (0x4D86CF6F, [1], 0.0, 0x0, 0x0),
    (0x07674961, [10], 0.05, 0x0, 0x4),
]


def build_buttons(out: Path, defs: DefaultsCache) -> None:
    defs.fetch(["@ctor HeroButtonCache 1055a10 2808"])
    cache = bytearray(defs.img["HeroButtonCache"])
    # port/input/buttons.cpp lookup() checks cache[0x58] != 0 and cache[0x27e8] count.
    struct.pack_into("<I", cache, 0x58, len(BUTTON_SLOTS))
    struct.pack_into("<I", cache, 0x27E8, len(BUTTON_SLOTS))
    for i, (h, btns, f64, g70, g74) in enumerate(BUTTON_SLOTS):
        s = 0x9D8 + i * 0x78
        struct.pack_into("<I", cache, s, i)
        masks = [0, 0, 0]
        for bid in btns:
            masks[bid // 64] |= 1 << (63 - (bid % 64))
        struct.pack_into("<3Q", cache, s + 8, *masks)
        struct.pack_into("<I", cache, s + 0x20, h)
        struct.pack_into("<Q", cache, s + 0x28, 1)  # kCtx
        struct.pack_into("<Q", cache, s + 0x30, 1 if btns else 0)
        struct.pack_into("<I", cache, s + 0x38, 0x88 if btns else 0)
        struct.pack_into("<I", cache, s + 0x3C, h)
        struct.pack_into("<f", cache, s + 0x64, f64)
        struct.pack_into("<II", cache, s + 0x70, g70, g74)
    # Build the hash table at +0x48 (tminput/button_cache.cpp looks up action hashes in the hash map)
    # Settings: 0x59=0, 0x5a=1, 0x5e=0, 0x6a=0
    settings = [(0x59, 0), (0x5A, 1), (0x5E, 0), (0x6A, 0)]
    b = bytearray(b"TSBTN002")
    b += struct.pack("<d", 60.0)
    b += bytes(cache)
    b += bytes([0, 1, 0, 0])  # 0xbb50cf8=0, 0xbb50cf9=1 (radial deadzone)
    b += struct.pack("<I", len(settings))
    for sid, sv in settings:
        b += struct.pack("<IB3x", sid, sv)
    out.write_bytes(bytes(b))


def build_perch(out: Path, ddl: DDLLoader, defs: DefaultsCache, im) -> None:
    zp = ddl.load_config("configs/hero/hero_ziptoperchconfig.config")
    zps = ddl.load_config("configs/hero/hero_ziptoperchsetup_standard.config")
    defs.fetch(["@ctor HeroPerchTargeting 10be830 fc0"])
    mset = bytes(zp.buf[0x48 : 0x48 + 0x100])
    glob = bytes([im.u8(0xB221E40)])
    flag22 = im.bytes(0xB2159F0, 4)
    b = bytearray(b"TSPCH001") + mset + glob + flag22
    ranges = zps.arrays[0x30]
    angles = zps.arrays[0x40]
    for mode in (1, 2, 3):
        re = next((e for e in ranges if struct.unpack_from("<I", e.buf, 8)[0] == mode), None)
        if re is None:
            re = [e for e in ranges if struct.unpack_from("<I", e.buf, 8)[0] == 0][-1]
        ae = next((e for e in angles if struct.unpack_from("<I", e.buf, 8)[0] == mode), None)
        if ae is None:
            ae = [e for e in angles if struct.unpack_from("<I", e.buf, 8)[0] == 0][-1]
        b += bytes(re.buf[:0x24]) + bytes(ae.buf[:0x48])
    pt = bytearray(defs.img["HeroPerchTargeting"])
    # HostPerch::reset() rebases Ranked[0..9] (at +0x198) relative to imageAddr + offsetof(Records) (+0x1e8, stride 0x130).
    tp_base = 0x10000000
    for i in range(10):
        struct.pack_into("<Q", pt, 0x198 + i * 8, tp_base + 0x1E8 + i * 0x130)
    pt[0xFB8] = 1
    b += bytes(pt) + struct.pack("<Q", tp_base)
    out.write_bytes(bytes(b))


def build_launch(out: Path, trav, defs: DefaultsCache, im) -> None:
    # HeroPointLaunchConfig at trav + 0x1f0 (0xf8 bytes)
    plcfg = bytes(trav.buf[0x1F0 : 0x1F0 + 0xF8])
    obs = struct.pack("<I", im.u8(0x99E8329))
    by_mode = {}
    for e in trav.arrays[0x288]:
        mode = struct.unpack_from("<I", e.buf, 8)[0]
        mom = b"".join(bytes(m.buf) for m in e.arrays.get(0x118, []))
        by_mode[mode] = (bytes(e.buf[:0x130]), mom[:0x180].ljust(0x180, b"\x00"))
    b = bytearray(b"TSPL0003") + plcfg + obs
    for mode in range(5):
        if mode in by_mode:
            st, mom = by_mode[mode]
            b += struct.pack("<I", 1) + st + mom
        else:
            b += struct.pack("<I", 0) + bytes(0x130 + 0x180)
    # Initial driver (0x3b0) and processor (0x540) from Spider-Man2.exe constructors + OnAttach defaults
    defs.fetch(["@ctor PointLaunchLocal 1399ae0 3b0", "@ctor PointLaunch 139e6f0 540"])
    drv = bytearray(_comp_init(defs.img["PointLaunchLocal"]))
    struct.pack_into("<f", drv, 0x108, -1.0)
    for o in (0x368, 0x374, 0x378):
        struct.pack_into("<f", drv, o, 1e30)
    proc = bytearray(_comp_init(defs.img["PointLaunch"]))
    struct.pack_into("<I", proc, 0x254, 0x20000)
    struct.pack_into("<I", proc, 0x264, 0xFFFFFFFF)
    struct.pack_into("<ff", proc, 0x2F8, 1.0, 1.0)
    for base in (0x304, 0x344):
        for r in range(4):
            struct.pack_into("<f", proc, base + r * 20, 1.0)
    struct.pack_into("<f", proc, 0x41C, -1.0)
    proc[0x516] = 1
    b += bytes(drv) + bytes(proc)
    out.write_bytes(bytes(b))


def build_zip(out: Path, ddl: DDLLoader, trav, defs: DefaultsCache) -> None:
    wz_out = ddl.load_config("configs/hero/hero_webzipsetup_outdoor.config")
    wz_gnd = ddl.load_config("configs/hero/hero_webzipsetup_ground.config")
    sling = ddl.load_config("configs/hero/hero_slingshotconfig_standard.config")
    defs.fetch(["@ctor HeroStateWebZipLocal 13805e0 318", "@ctor HeroStateWebZip 1392b30 1c0"])
    # SlingDataAir StandardData at trav + 0x5c0 (0x78 bytes), FallDataReZip at 0x618
    sd = bytes(trav.buf[0x5C0 : 0x5C0 + 0x78])
    rezip = trav.arrays.get(0x618, [])
    b = bytearray(b"TSZIP004")
    b += bytes(wz_out.buf[:0xF0])
    b += bytes(wz_gnd.buf[:0xF0])
    b += sd
    b += struct.pack("<I", len(rezip)) + b"".join(bytes(x.buf[:0x30]) for x in rezip)
    b += bytes(sling.buf[:0x200])
    b += _comp_init(defs.img["HeroStateWebZipLocal"])
    b += _comp_init(defs.img["HeroStateWebZip"])
    b += struct.pack("<I", 0)  # MoverStandard +0x744
    b += struct.pack("<I", crc32_name("HeroStateWebZip"))
    # Context targeting words +0x22c/+0x230
    b += struct.pack("<II", 0, 0)
    out.write_bytes(bytes(b))


def build_wings(out: Path, ddl: DDLLoader, trav, defs: DefaultsCache, toc: TOC, re_dir: Path) -> None:
    os.environ["TS_RE_DATA"] = str(re_dir)
    sys.path.insert(0, str(REPO / "anim"))
    import animset_nodes  # noqa: E402

    hwc = ddl.load_config("configs/hero/hero_wingsuitconfig.config")
    wsc = ddl.load_config("configs/hero/hero_wingsuitsetupstandard.config")
    swcfg = ddl.load_config("configs/hero/hero_swingconfig.config")
    defs.fetch(["@ctor HeroStateWingsuitGlideLocal 143c960 838"])

    H = bytes(hwc.buf[:0x160]).ljust(0x160, b"\x00")
    S = bytes(wsc.buf[:0x2A0]).ljust(0x2A0, b"\x00")
    swingcfg = bytes(swcfg.buf[0xED8 : 0xED8 + 0x54])
    reward = bytes(trav.buf[0x1FC0 : 0x1FC0 + 0x20])
    drv = _comp_init(defs.img["HeroStateWingsuitGlideLocal"])

    bl = animset_nodes.Blobs(animset_nodes.HEROES["peter"][0])
    by_base = {v: k for k, v in bl.clip_names.items()}

    h_early = crc32_name("AllowEarlyTransitionEvent")
    h_trick = crc32_name("JumpToTrickEvent")
    h_animvars = crc32_name("WingsuitEnableAnimVarsEvent")
    h_fin = crc32_name("FinalizeMotionEvent")

    def clip_record(cls_hash: int, clip_basename: str):
        aid = by_base[clip_basename]
        _fps, dur, evs = _animclip_events_id(toc, aid)
        exit_phase = float(struct.unpack("<f", struct.pack("<f", 1e30))[0])
        r820 = -1.0
        vid = 0xBF800000
        vf = 0.0
        fin_t = None
        for t16, _kind, _eh, typ, obj in evs:
            t_sec = (t16 / 65535.0) * dur
            if typ == h_early:
                exit_phase = float(struct.unpack("<f", struct.pack("<f", t_sec))[0])
            elif typ == h_trick:
                r820 = float(struct.unpack("<f", struct.pack("<f", t_sec))[0])
            elif typ == h_animvars:
                vid = struct.unpack("<I", struct.pack("<f", t_sec))[0]
                if isinstance(obj, dict) and "BlendOnTime" in obj:
                    vf = float(obj["BlendOnTime"])
            elif typ == h_fin:
                fin_t = float(struct.unpack("<f", struct.pack("<f", t_sec))[0])
        rec = struct.pack("<IB3xfffIf", cls_hash, 1, 0.0, exit_phase, r820, vid, vf)
        return rec, fin_t

    clip_specs = [
        (0x763FDB4F, ["wing_suit_fly_spin_spiderman.animclip"]),  # Wingsuit_Spin_R
        (0x78502754, ["wingsuit_intro_fromright.animclip"]),  # Wingsuit_Intro_FromLeft
        (0x8C30E62C, ["wing_suit_fly_spin_spiderman.animclip"]),  # Wingsuit_Spin_L
        (0x8CF29450, ["wing_suit_fly_fwd_lean_spiderman.animclip"]),  # Wingsuit_Fly
        (0xBAA0F168, ["wing_suit_fly_spin_neutral_spiderman.animclip"]),  # Wingsuit_Spin_Neutral
        (
            0xE959FE1E,
            [
                "air_towingsuit_02_spiderman.animclip",
                "air_towingsuit_spiderman.animclip",
                "fastfall_towingsuit_02_spiderman.animclip",
                "fastfall_towingsuit_spiderman.animclip",
            ],
        ),  # Wingsuit_Intro_FromAir
        (0xEF0D1A69, ["wing_suit_stall_spiderman.animclip"]),  # Wingsuit_Stall
    ]

    clip_recs = []
    ranges = []
    for ch, names in clip_specs:
        for vi, bn in enumerate(names):
            rec, fin_t = clip_record(ch, bn)
            clip_recs.append(rec)
            if ch == 0xEF0D1A69 and fin_t is not None:
                ranges.append((ch, vi, h_fin, fin_t))

    b = bytearray(b"TSWNG004")
    b += H + S + swingcfg + reward + drv
    b += struct.pack("<f", 1.0)  # setting 0x5b
    b += bytes([1, 0, 0, 0])  # pitchNormal=1, yawInverted=0, rampIn=0, rateLocked=0
    b += bytes([1, 0, 0, 0])  # setting 0x5a toggleMode=1
    b += struct.pack("<I", 0)  # 0 anim params (host reads its own graph)
    b += struct.pack("<I", len(clip_recs))
    for r in clip_recs:
        b += r
    b += struct.pack("<I", len(ranges))
    for ch, vi, rh, val in ranges:
        b += struct.pack("<IIIf", ch, vi, rh, val)
    out.write_bytes(bytes(b))


def build_wallrun(out: Path, ddl: DDLLoader, defs: DefaultsCache, toc: TOC, im) -> None:
    wr = ddl.load_config("configs/hero/hero_wallrunconfig.config")
    wrs = ddl.load_config("configs/hero/hero_wallrunspeedsetup_standard.config")
    wrst = ddl.load_config("configs/hero/hero_wallrunsteeringsetup_standard.config")
    wrj = ddl.load_config("configs/hero/hero_wallrunjumpsetup_standard.config")

    defs.fetch(
        [
            "@ctor WRMoveLocal 1424560 478",
            "@ctor WRMove 1420530 1f0",
            "@ctor WRJumpLocal 141be60 218",
            "@ctor WRJump 141a370 480",
            "@ctor WRToLedgeLocal 1432e30 240",
            "@ctor WRToLedge 14318b0 1d8",
            "@ctor MoverStandard 3512f90 780",
            "HeroWallRunEngageConfig - -",
        ]
    )

    def load_engage(path: str) -> bytes:
        parsed = ddl.parse_config(path)
        buf = bytearray(defs.img["HeroWallRunEngageConfig"])
        dist = parsed["Content"].get("DistanceData", {}).get("value", {})
        if dist:
            sub = ddl.deserialize("HeroWallRunEngageDistanceData", dist)
            # HeroWallRunEngageDistanceData lives at +0x58 inside HeroWallRunEngageConfig (vtable + 8 floats = 0x28 bytes)
            buf[0x58 : 0x58 + len(sub.buf)] = sub.buf
        return bytes(buf[0x30 : 0x30 + 0x50])

    # Speed setup array at +0x30: entries keyed by WallRunType at +8 (0=normal, 1=sprint, 3=common)
    by_type = {struct.unpack_from("<I", e.buf, 8)[0]: bytes(e.buf[:0x90]) for e in wrs.arrays[0x30]}
    speeds = [
        ((0, 0), by_type[0], by_type[3]),
        ((0, 1), by_type[1], by_type[3]),
    ]
    engages = [
        (0, load_engage("configs/hero/hero_wallrunengage_standard.config")),
        (1, load_engage("configs/hero/hero_wallrunengage_swing.config")),
        (2, load_engage("configs/hero/hero_wallrunengage_wingsuit.config")),
    ]

    # ToLedge sync joint (0xbc899af4) track from wall_run_up_tooverhang_spiderman.animclip
    toledge_path = r"characters\hero\hero_spiderman\animations\wall_run_up_tooverhang_spiderman.animclip"
    hits = toc.find(crc64_path(toledge_path))
    assert hits, f"ToLedge clip not found: {toledge_path}"
    clip = AnimClip(toc.extract(hits[0]))
    j_sync = [int(h) for h in clip.joint_hashes].index(0xBC899AF4)
    _s, _q, t = clip.local_transforms()
    sync_bytes = struct.pack("<If", len(t), clip.fps) + t[:, j_sync].astype("<f4").tobytes()

    b = bytearray(b"TSWR0008")
    b += _comp_init(defs.img["WRMoveLocal"])
    b += bytes(0x78)  # OnEnter request
    b += _comp_init(defs.img["WRMove"])
    b += bytes(_make_hero_mover(ddl, defs)[:0x460])
    b += bytes(wr.buf[:0x100])
    b += struct.pack("<I", len(speeds))
    for (s0, s1), a, c in speeds:
        b += struct.pack("<BB2x", s0, s1) + a + c
    b += struct.pack("<I", 1) + struct.pack("<B3x", 0) + bytes(wrst.buf[:0x6C])
    b += struct.pack("<I", len(engages))
    for idx, eng in engages:
        b += struct.pack("<B3x", idx) + eng
    b += bytes(wrj.buf[:0x110])
    b += im.bytes(0x99E8388, 4)  # batch refresh period
    b += struct.pack("<I", crc32_name("HeroStateWallRunJump"))
    jdrv = bytearray(_comp_init(defs.img["WRJumpLocal"]))
    struct.pack_into("<f", jdrv, 0x108, -1.0)
    jproc = bytearray(_comp_init(defs.img["WRJump"]))
    for base in (0x104, 0x144):
        for r in range(4):
            struct.pack_into("<f", jproc, base + r * 20, 1.0)
    struct.pack_into("<f", jproc, 0x454, 1.0)
    struct.pack_into("<f", jproc, 0x464, -1.0)
    tldrv = bytearray(_comp_init(defs.img["WRToLedgeLocal"]))
    struct.pack_into("<f", tldrv, 0x108, -1.0)
    struct.pack_into("<I", tldrv, 0x1AC, 0xFFFFFFFF)
    struct.pack_into("<I", tldrv, 0x1BC, 0xFFFFFFFF)
    b += bytes(jdrv)
    b += bytes(0x60)  # jump OnEnter request
    b += bytes(jproc)
    b += bytes(0x78)  # re-entry request
    b += bytes(tldrv)
    b += _comp_init(defs.img["WRToLedge"])
    b += struct.pack("<I", crc32_name("HeroStateWallRunToLedge"))
    b += bytes(wr.buf[0x140 : 0x154])  # CornerSlingData (5 floats)
    b += sync_bytes
    out.write_bytes(bytes(b))


def build_swing(out: Path, ddl: DDLLoader, defs: DefaultsCache, refl: ReflectionDB, im) -> None:
    swcfg = ddl.load_config("configs/hero/hero_swingconfig.config")
    s_std = ddl.load_config("configs/hero/hero_swingsetup_standard.config")
    s_ind = ddl.load_config("configs/hero/hero_swingsetup_indoor.config")
    defs.fetch(
        [
            "@ctor HeroTraversalTracker f2ef00 780",
            "@ctor HeroStateSwingLocal 13363a0 730",
            "@ctor HeroStateSwing 13297a0 2f0",
        ]
    )

    def pack_arr(obj, off: int, stride: int) -> bytes:
        arr = obj.arrays.get(off, [])
        return struct.pack("<I", len(arr)) + b"".join(bytes(e.buf[:stride]).ljust(stride, b"\x00") for e in arr)

    def pack_setup(obj) -> bytes:
        return bytes(obj.buf[:0x3C0]).ljust(0x3C0, b"\x00") + pack_arr(obj, 0x1C8, 0x30)

    enum_map = refl.plain_enums[0xFDD79442]
    by_val = {v: k for k, v in enum_map.items()}
    vtbl = struct.pack("<64I", *(crc32_name(by_val[i]) for i in range(0x22, 0x62)))

    b = bytearray(b"TSTUNE02")
    trk = bytearray(_comp_init(defs.img["HeroTraversalTracker"]))
    for o in (0x10C, 0x118, 0x124):
        struct.pack_into("<f", trk, o, 1.0)
    struct.pack_into("<II", trk, 0x180, 0xFFFFFFFF, 0xFFFFFFFF)
    for o in (0x1A0, 0x1A8, 0x1AC, 0x1B4):
        struct.pack_into("<f", trk, o, 1e30)
    b += bytes(trk)
    b += bytes(swcfg.buf[:0x10A0])
    b += struct.pack("<fBf", 27.0, im.u8(0x99E81E8), 1.0)  # gravity, redirect, assist
    b += pack_arr(swcfg, 0xBC0, 0x20)  # slow zones
    b += pack_arr(swcfg, 0xBD0, 0x20)  # fast zones
    b += pack_arr(swcfg, 0xBE0, 0x18)  # jump windows
    b += _comp_init(defs.img["HeroStateSwingLocal"])
    b += bytes(0x84)  # transition data
    b += _comp_init(defs.img["HeroStateSwing"])
    b += im.bytes(0xB24B632, 2)
    b += im.bytes(0xB24B63C, 0x2C)
    b += vtbl
    b += struct.pack("<f", 35.0)  # trk730
    b += struct.pack("<I12x", 3)  # hca0
    b += im.bytes(0x99E81D8, 16)  # g81d8
    # Momentum decay lists (+0xc18..+0xc48, stride 0x18) + momentum stages (+0xc58, stride 0x28)
    for off in (0xC18, 0xC28, 0xC38, 0xC48):
        b += pack_arr(swcfg, off, 0x18)
    b += pack_arr(swcfg, 0xC58, 0x28)
    # 3 setups: low (standard), high (standard), fixed (indoor)
    b += pack_setup(s_std) + pack_setup(s_std) + pack_setup(s_ind)
    b += struct.pack("<B", 1)  # feat5a (setting 0x5a == 1)
    # Release momentum stages: manual (+0xdc0) and auto (+0xdd0), stride 0x40
    b += pack_arr(swcfg, 0xDC0, 0x40)
    b += pack_arr(swcfg, 0xDD0, 0x40)
    out.write_bytes(bytes(b))


_AIR_HEAD_CFG = [(0x1FE0, 4), (0x1F78, 0x10)]
_AIR_TAIL_CFG = [
    (0x1AA8, 4),
    (0x68, 0x10),
    (0xFA8, 0xC),
    (0x1A54, 4),
    (0x1A70, 4),
    (0x7F0, 0xC),
    (0x888, 0xC),
    (0x920, 0xC),
    (0x1500, 0xC),
    (0x1208, 0xC),
    (0x12A0, 0xC),
    (0x1338, 0xC),
    (0x1918, 4),
    (0x1930, 8),
    (0x1968, 4),
    (0x1980, 8),
    (0x19B8, 4),
    (0x19D0, 8),
    (0x1AF8, 4),
    (0x1B10, 8),
    (0x1CC0, 0x18),
    (0x1CE0, 4),
    (0x9B8, 0xC),
    (0x1B98, 4),
    (0x1BB0, 8),
]

# (drv_ctor_name, proc_ctor_name, vf20_src, vf21_off, drag_src)
# vf20_src: ("trav", off) | ("dodge", off)
# drag_src: ("trav", off) | ("arr", idx_in_trav_0x1c88)
_AIR_KINDS = [
    ("SwingJumpLocal", "JumpProc", ("trav", 0xC90), 0x19F8, ("arr", 0)),  # 0: SwingJump 0x11
    ("JumpLocal", "JumpProc", ("trav", 0x7D0), 0x1908, ("trav", 0x1C20)),  # 1: Jump 0x0
    ("FallLocal", "FallProc", ("trav", 0x7D0), 0x1908, ("trav", 0x1C20)),  # 2: Fall 0xb
    ("SwingJumpLocal", "JumpProc", ("trav", 0xD28), 0x19F8, ("arr", 1)),  # 3: ZipJump 0x12
    ("JumpLocal", "JumpProc", ("trav", 0x1448), 0x19F8, ("arr", 1)),  # 4: PointLaunch 0x2c
    ("AirTrickLocal", "JumpProc", ("trav", 0xC90), 0x19F8, ("arr", 0)),  # 5: AirTrick 0x38
    ("JumpLocal", "JumpProc", ("trav", 0xE58), 0x1908, ("arr", 0)),  # 6: WallJump 0x14
    ("OverLedgeLocal", "JumpProc", ("trav", 0xA30), 0x1908, ("arr", 0)),  # 7: OverLedge 0x7
    ("JumpLocal", "JumpProc", ("trav", 0xF88), 0x1A48, ("trav", 0x1C20)),  # 8: WallCrawlJump 0x18
    ("MeleeAirLocal", "JumpProc", ("trav", 0x17D8), 0x1908, ("trav", 0x1C20)),  # 9: SwingKick 0x39
    ("JumpLocal", "JumpProc", ("trav", 0x868), 0x1958, ("arr", 0)),  # 10: SprintJump 0x1
    ("JumpLocal", "JumpProc", ("trav", 0x7D0), 0x1908, ("trav", 0x1C20)),  # 11: StandJump 0x3
    ("JumpLocal", "JumpProc", ("trav", 0x14E0), 0x1AE8, ("arr", 0)),  # 12: PerchJump 0x1c
    ("JumpLocal", "JumpProc", ("trav", 0x900), 0x1958, ("arr", 0)),  # 13: ParkourJump 0x2
    ("DismountLocal", "JumpProc", ("trav", 0x11E8), 0x1908, ("arr", 0)),  # 14: LedgeDown 0x8
    ("DismountLocal", "JumpProc", ("trav", 0x1318), 0x1908, ("arr", 0)),  # 15: HandPlantDown 0xa
    ("DismountLocal", "JumpProc", ("trav", 0x1280), 0x1908, ("arr", 0)),  # 16: StepDown 0x9
    ("JumpLocal", "JumpProc", ("trav", 0xF88), 0x1A48, ("trav", 0x1C20)),  # 17: WCPerchJump 0x19
    ("JumpLocal", "JumpProc", ("trav", 0x998), 0x19F8, ("arr", 1)),  # 18: Handspring 0x33
    ("TravDodgeLocal", "JumpProc", ("trav", 0x1448), 0x19F8, ("arr", 1)),  # 19: TravDodge 0x2c
    ("AirDodgeLocal", "JumpProc", ("dodge", 0xDA0), 0x1908, ("trav", 0x1C20)),  # 20: AirDodge 0x24
    ("JumpDodgeLocal", "JumpDodgeProc", ("dodge", 0x698), 0x1908, ("arr", 3)),  # 21: JumpDodge 0x22
    ("JumpLocal", "JumpProc", ("trav", 0xEF0), 0x1908, ("arr", 0)),  # 22: CornerHook 0x17
    ("JumpDodgeLocal", "JumpDodgeProc", ("dodge", 0x598), 0x1908, ("arr", 3)),  # 23: RollJump 0x20
]

_AIR_CTORS = [
    "@ctor JumpLocal 12220e0 3c0",
    "@ctor SwingJumpLocal 1387b90 3c0",
    "@ctor FallLocal 12d4910 3c0",
    "@ctor AirTrickLocal 12c4590 3c0",
    "@ctor OverLedgeLocal 12f4400 3c0",
    "@ctor MeleeAirLocal 12467a0 3c0",
    "@ctor DismountLocal 12e0680 3c0",
    "@ctor TravDodgeLocal 1388af0 3c0",
    "@ctor AirDodgeLocal 12c02c0 3c0",
    "@ctor JumpDodgeLocal 12e3a40 3c0",
    "@ctor AirHitReactLocal 12c1fb0 3c0",
    "@ctor JumpProc 1221470 4e8",
    "@ctor FallProc 12d2760 4e8",
    "@ctor JumpDodgeProc 12e1050 4e8",
    "@ctor MoverStandard 3512f90 780",
]


def _pack_air_kind(defs: DefaultsCache, trav, dodge, spec) -> bytes:
    drv_nm, proc_nm, (v20_src, v20_off), v21_off, (dr_src, dr_arg) = spec
    vf20 = bytes((trav if v20_src == "trav" else dodge).buf[v20_off : v20_off + 0x70])
    vf21 = bytes(trav.buf[v21_off : v21_off + 0x28])
    if dr_src == "trav":
        drag = bytes(trav.buf[dr_arg : dr_arg + 0x60])
    else:
        drag = bytes(trav.arrays[0x1C88][dr_arg].buf[:0x60])
    # drv(0x3c0) + data(0xb0) + cfg39(0x7c, unused by host) + eid(4, unused) + vf20(0x70) + vf21(0x28) + drag(0x60) + proc(0x4e8)
    drv = bytearray(_comp_init(defs.img[drv_nm]))
    # HeroStateJumpLocal initial speed/rate scales (+0x22c..+0x234 = 1.0) and sentinel (+0x2d8 = 1e30)
    for o in (0x22C, 0x230, 0x234):
        if struct.unpack_from("<f", drv, o)[0] == 0.0:
            struct.pack_into("<f", drv, o, 1.0)
    if struct.unpack_from("<f", drv, 0x2D8)[0] == 0.0:
        struct.pack_into("<f", drv, 0x2D8, 1e30)
    return bytes(drv) + bytes(0xB0) + bytes(0x80) + vf20 + vf21 + drag + _comp_init(defs.img[proc_nm])


def build_air(out: Path, ddl: DDLLoader, trav, defs: DefaultsCache, im) -> None:
    dodge = ddl.load_config("configs/hero/hero_DodgeConfig.config")
    defs.fetch(_AIR_CTORS)
    b = bytearray(b"TSAIR020")
    for spec in _AIR_KINDS:
        b += _pack_air_kind(defs, trav, dodge, spec)
    b += im.bytes(0x99C181C, 4)  # stick min
    b += im.bytes(0x99C1824, 4)  # stick dead zone
    b += im.bytes(0x99E81D0, 4)  # ceiling margin
    for o, n in _AIR_HEAD_CFG:
        b += bytes(trav.buf[o : o + n])
    b += bytes(trav.buf[0x1908 + 0x10 : 0x1908 + 0x14])  # fallCfgF10 (8.0)
    for o, n in _AIR_TAIL_CFG:
        b += bytes(trav.buf[o : o + n])
    # Standing MoverStandard 0x690
    b += bytes(_make_hero_mover(ddl, defs)[:0x690])
    out.write_bytes(bytes(b))


def build_airhitreact(out: Path, ddl: DDLLoader, trav, defs: DefaultsCache) -> None:
    dodge = ddl.load_config("configs/hero/hero_DodgeConfig.config")
    defs.fetch(_AIR_CTORS)
    spec = ("AirHitReactLocal", "JumpProc", ("trav", 0xB60), 0x1908, ("trav", 0x1C20))
    out.write_bytes(b"TSAHR001" + _pack_air_kind(defs, trav, dodge, spec))


def _camblock_from_config(cfg_buf: bytes) -> bytes:
    """Pad a 0xd8 CameraAimContextConfig buffer to 0xe0 bytes (CamBlockConfig)."""
    return bytes(cfg_buf[:0xE0]).ljust(0xE0, b"\x00")


def _camblock_to_13f(cfg_buf: bytes) -> bytes:
    """Convert a CamBlockConfig (0xe0) into a 13-float CamBlock (0x34), same as CamBlock_Copy."""
    fov, piv_h = struct.unpack_from("<ff", cfg_buf, 0x30)
    off_lvl = struct.unpack_from("<3f", cfg_buf, 0x60)
    off_neg = struct.unpack_from("<3f", cfg_buf, 0x90)
    off_pos = struct.unpack_from("<3f", cfg_buf, 0xC0)
    return struct.pack("<13f", fov, piv_h, 0.0, 0.0, *off_lvl, *off_neg, *off_pos)


def _swingcam_init_bytes() -> bytes:
    """Exact SwingCam_Init (port/camera/override.cpp:133) on a zeroed 0x308-byte SwingCam."""
    b = bytearray(0x308)
    for o in (0x2DC, 0x1BC, 0x1A4, 0x1EC):
        struct.pack_into("<I", b, o, 0x7149F2CA)  # 1e30f
    for o in (0x1D0, 0x1D4, 0x2AC, 0x1C8, 0x1C4, 0x1C0):
        struct.pack_into("<I", b, o, 0xBF800000)  # -1.0f
    for o in (0x148, 0x27C, 0x1F4, 0x160, 0x17C, 0x194, 0x19C):
        struct.pack_into("<Q", b, o, 0x3F800000)
    for o in (0x1B0, 0x1B4, 0x1B8, 0x270, 0x1F0, 0x188, 0x170):
        struct.pack_into("<I", b, o, 0x3F800000)  # 1.0f
    b[0x1CE] = 1
    b[0x20] = 0xFF  # sub
    b[0x21] = 0xFF  # sub_prev
    b[0x22] = 9  # sub_flags (actor clock bit 3 | bit 0)
    # Default inactive swingcam outputs: SwingCam::fov is at +0x220? No, keep SwingCam_Init exact;
    # SwingCam_Update sets fov/base/pitch/roll on first active frame.
    return bytes(b)


def build_camera(out: Path, ddl: DDLLoader, defs: DefaultsCache, toc: TOC, im) -> None:
    """Build 19,272-byte CameraTuning ('TCT5') purely from MSM2 camera configs & defaults."""
    import math

    # 1. FollowCameraUserConfig assets (roles 0, 3, 4, 5, 6, 7)
    asset_paths = {
        0: "configs/herofollowcamconfig/herofollowcamconfig.config",
        3: "configs/camera/camera_swingfollowuser_follow.config",
        4: "configs/camera/camera_traversalairborne_follow.config",
        5: "configs/camera/camera_wingsuit_followuser.config",
        6: "configs/camera/camera_wallcrawluser_follow.config",
        7: "configs/camera/camera_aimmodefollowuser_follow.config",
    }
    assets_loaded = {i: ddl.load_config(p) for i, p in asset_paths.items()}

    # 2. CameraStickConfig assets (roles 0, 2, 4, 5, 6)
    stick_paths = {
        0: "configs/followcamerastickconfig/followcamerastickconfig.config",
        2: "configs/camera/camera_aimmodestandard_stick.config",
        4: "configs/camera/camera_wallperch_stick.config",
        5: "configs/camera/camera_heroswing_stick.config",
        6: "configs/followcamerastickconfig/followcamerastickconfig.config",
    }
    sticks_loaded = {i: ddl.load_config(p) for i, p in stick_paths.items()}

    # 3. CameraCurve assets (horizontal, vertical, speedmix)
    curve_paths = [
        "configs/followcamerastickconfig/defaultcamerahorizontalcurve.config",
        "configs/followcamerastickconfig/defaultcameraverticalcurve.config",
        "configs/followcamerastickconfig/defaultcameraspeedmixcurve.config",
    ]
    curves = []
    for cp in curve_paths:
        raw = msm2_config.parse_config(toc.extract(toc.find(crc64_path(cp))[0]), typed=False)
        pts = [(float(pt["X"]), float(pt["Y"])) for pt in raw["Content"]["Points"]]
        curves.append((crc64_path(cp), pts))

    # 4. HeroSwingCameraConfig
    swing_cfg = ddl.load_config("configs/hero/hero_swingcameraconfig.config")

    # 5. ModeBlendTable (camera_AimContext_BlendData.config)
    blend_cfg = ddl.load_config("configs/camera/camera_aimcontext_blenddata.config")
    blend_elems = blend_cfg.arrays.get(0x30, [])
    if not blend_elems:
        # Check which offset holds BlendList
        blend_elems = next(iter(blend_cfg.arrays.values()))

    # 6. CamBlockConfigs
    blk_std = _camblock_from_config(ddl.load_config("configs/cameraaimcontextstandard/cameraaimcontextstandard.config").buf)
    blk_beam = _camblock_from_config(ddl.load_config("configs/camera/camera_beam_aimcontext.config").buf)
    blk_swing = _camblock_from_config(ddl.load_config("configs/camera/camera_swing_aimcontext.config").buf)
    blk_wc_gnd = _camblock_from_config(ddl.load_config("configs/camera/camera_wallcrawlground_aimcontext.config").buf)
    blk_wc_ceil = _camblock_from_config(ddl.load_config("configs/camera/camera_wallcrawlceiling_aimcontext.config").buf)
    blk_strike = _camblock_from_config(
        ddl.load_config("configs/cameraaimcontext_webrushtargeting/cameraaimcontext_traversalstrike.config").buf
    )
    blk_sling = _camblock_from_config(ddl.load_config("configs/camera/camera_slingshotplant_aimcontext.config").buf)
    aimmode = ddl.load_config("configs/hero/hero_aimmode.config")
    blk_m7 = _camblock_from_config(aimmode.buf[0x4A8 : 0x4A8 + 0xD8])
    wallrun_cam = ddl.load_config("configs/camera/camera_wallrun_aimcontext.config")
    air_cfg = (
        struct.unpack_from("<3f", wallrun_cam.buf, 0x40),
        struct.unpack_from("<3f", wallrun_cam.buf, 0x70),
        struct.unpack_from("<3f", wallrun_cam.buf, 0xA0),
    )

    # Assemble 19,272-byte CameraTuning buffer using exact C++ offsets
    buf = bytearray(19272)
    buf[0:4] = b"TCT5"

    # ---- ctrl (FollowController, off=0x0008, size=0x0ed0) ----
    ctrl = bytearray(0xED0)
    blk13 = _camblock_to_13f(blk_std)
    for o in (0x38, 0x6C, 0xA0, 0xD4, 0x108, 0x13C):
        ctrl[o : o + 0x34] = blk13
    for i in range(12):
        ctrl[0x170 + i * 0x34 : 0x170 + (i + 1) * 0x34] = blk13
    struct.pack_into("<i", ctrl, 0x3E0, 1)  # mode = 1
    struct.pack_into("<3i", ctrl, 0x3E4, -1, -1, -1)  # mode_req
    struct.pack_into("<i", ctrl, 0x3F0, -1)  # forced_mode
    struct.pack_into("<f", ctrl, 0x44C, 1.0)  # m3_54
    ctrl[0x448] = 1  # m3_side
    ctrl[0x456] = 1  # m3_first
    # m6_mat identity at +0x4e8
    for r in range(4):
        struct.pack_into("<f", ctrl, 0x4E8 + r * 20, 1.0)
    struct.pack_into("<ffff", ctrl, 0x588, -1.0, 1.0, 0.0, 1.0)  # m6_side=-1, m6_side_w=1, vel=0, sign_to=1
    struct.pack_into("<fff", ctrl, 0x598, 1.0, 0.0, -1.0)  # m6_sign=1, vel=0, scale=-1
    # src (+0x30) = &mode_blocks[1] (0x1a4), module (+0xdb0) = mode 1 module (0x878)
    struct.pack_into("<Q", ctrl, 0x30, 0x1A4)
    ctrl[0x8F0 : 0x8F0 + 0x308] = _swingcam_init_bytes()
    ctrl[0xCBB] = 0xFF
    struct.pack_into("<I", ctrl, 0xCBC, 0xFFFFFFFF)
    ctrl[0xCF8] = 1  # mf_idle
    struct.pack_into("<f", ctrl, 0xCFC, -1.0)
    struct.pack_into("<Q", ctrl, 0xDB0, 0x878)  # module = mode 1
    struct.pack_into("<3f", ctrl, 0xDE0, 1.0, 1.0, 1.0)  # off_scale
    struct.pack_into("<ff", ctrl, 0xDEC, 1.0, 1.0)  # z_scale_req, z_scale
    struct.pack_into("<3f", ctrl, 0xE00, 0.0, 1.0, 0.0)  # pivot_vec
    struct.pack_into("<f", ctrl, 0xE28, 1.0)  # pivot_w
    struct.pack_into("<3f", ctrl, 0xE30, -1.4, -30.0, 90.0)  # pivot_gain/damp/rate
    struct.pack_into("<4f", ctrl, 0xE40, -1.0, -1.0, 1.0, 1.0)
    struct.pack_into("<2f", ctrl, 0xE5C, -1.0, -1.0)
    struct.pack_into("<4f", ctrl, 0xE88, 1.0, -3.0, -40.0, 8.0)  # blend_w, gain, damp, speed
    struct.pack_into("<4f", ctrl, 0xE9C, 1.0, -5.0, -90.0, 3.6)  # out_w, gain, damp, speed
    ctrl[0xEB4] = 1  # inited
    ctrl[0xEBC] = 1  # ebc (airborne latch enabled)
    struct.pack_into("<f", ctrl, 0xECC, 1e30)
    buf[0x0008 : 0x0008 + 0xED0] = ctrl

    # ---- mv (FollowCameraMover, off=0x0ed8, size=0x03d8) ----
    mv = bytearray(0x3D8)
    mv[0x70 : 0x70 + 0xD0] = bytes(sticks_loaded[6].buf[:0xD0]).ljust(0xD0, b"\x00")
    # basis identity Mat3 at +0x210
    struct.pack_into("<9f", mv, 0x210, 1, 0, 0, 0, 1, 0, 0, 0, 1)
    struct.pack_into("<f", mv, 0x260, 1.0)  # speed_scale
    pmin_deg, pmax_deg = struct.unpack_from("<ff", assets_loaded[0].buf, 0x30)
    struct.pack_into("<ffff", mv, 0x2DC, math.radians(pmin_deg), math.radians(pmax_deg), -2 * math.pi, 2 * math.pi)
    struct.pack_into("<f", mv, 0x2EC, 0.75)  # mix_base
    struct.pack_into("<f", mv, 0x360, 1.0)  # coll_scale
    struct.pack_into("<f", mv, 0x38C, 1.0)  # h_scale
    struct.pack_into("<3f", mv, 0x3A0, 0.0, 1.0, 0.0)  # up
    struct.pack_into("<f", mv, 0x3C0, 1e30)  # dist_max
    mv[0x3D0] = 1  # reset_done
    mv[0x3D2] = 1  # up_default
    buf[0x0ED8 : 0x0ED8 + 0x3D8] = mv

    # ---- matrix (Mat4 identity, off=0x12b0) ----
    for r in range(4):
        struct.pack_into("<f", buf, 0x12B0 + r * 20, 1.0)

    # ---- lens (off=0x12f0): 62 deg in rad (~1.0821) ----
    struct.pack_into("<f", buf, 0x12F0, math.radians(62.0))

    # ---- coll (CameraCollision, off=0x12f8, size=0x78) ----
    struct.pack_into("<8f", buf, 0x12F8 + 0x48, 0.13, -9.5, -17.0, 1.0, 3.0, 0.4, -2.0, -2.0)

    # ---- blender (CameraTargetBlender, off=0x1370, size=0x130) ----
    bl = bytearray(0x130)
    struct.pack_into("<f", bl, 0x18, 1.0)
    # Apply assets[0] TargetTrackingData defaults: up=(-12,-80), left=(-15,-60), fwd=(-8,-30), back=(-80,-45)
    struct.pack_into("<6f", bl, 0x70, -12, -80, -12, -80, -12, -80)
    struct.pack_into("<4f", bl, 0x8C, -15, -60, -15, -60)
    struct.pack_into("<6f", bl, 0xA0, -8, -30, -8, -30, -8, -30)
    struct.pack_into("<2f", bl, 0xB8, -80, -45)
    struct.pack_into("<5f", bl, 0xC0, 12.0, 12.0, 12.0, 1.0, 1.0)  # lead_from/to/lead/t/rate
    struct.pack_into("<4f", bl, 0xD4, 1e30, 1e30, 1e30, 1e30)
    bl[0xFC:0x100] = bytes([1, 1, 1, 1])  # safe zone edge flags
    struct.pack_into("<f", bl, 0x104, 0.15)
    bl[0x108] = 1  # fall_on
    struct.pack_into("<f", bl, 0x114, 1.0)  # catchup_time
    struct.pack_into("<f", bl, 0x124, -1.0)  # hold_offset_rate
    buf[0x1370 : 0x1370 + 0x130] = bl

    # ---- asset_addr (0x14a0), assets (0x14e0), asset_has (0x1ce0), asset_start (0x1cf0) ----
    for i in range(8):
        addr = 0x2000 + i * 0x10 if i != 1 else 0
        struct.pack_into("<Q", buf, 0x14A0 + i * 8, addr)
        if i in assets_loaded:
            buf[0x14E0 + i * 0x100 : 0x14E0 + (i + 1) * 0x100] = bytes(assets_loaded[i].buf[:0x100]).ljust(0x100, b"\x00")
            buf[0x1CE0 + i] = 1
    struct.pack_into("<i", buf, 0x1CF0, 0)  # asset_start = 0

    # ---- stick_addr (0x1cf8), sticks (0x1d30), stick_has (0x1ce8), stick_start (0x1cf4) ----
    for i in range(7):
        # role 6 shares role 0's stick config address
        addr = 0x3000 if i in (0, 6) else (0x3000 + i * 0x10)
        struct.pack_into("<Q", buf, 0x1CF8 + i * 8, addr)
        if i in sticks_loaded:
            buf[0x1D30 + i * 0xD0 : 0x1D30 + (i + 1) * 0xD0] = bytes(sticks_loaded[i].buf[:0xD0]).ljust(0xD0, b"\x00")
            buf[0x1CE8 + i] = 1
    struct.pack_into("<i", buf, 0x1CF4, 6)  # stick_start = 6
    # mv.src_cfg = stick_addr[6]
    struct.pack_into("<Q", buf, 0x0ED8 + 0x50, 0x3000)

    # ---- curves (0x22f8..0x2bc0) ----
    struct.pack_into("<I", buf, 0x22F8, len(curves))
    for ci, (cid, pts) in enumerate(curves):
        struct.pack_into("<Q", buf, 0x2300 + ci * 8, cid)
        struct.pack_into("<I", buf, 0x2380 + ci * 4, len(pts))
        for pi, (x, y) in enumerate(pts[:16]):
            struct.pack_into("<ff", buf, 0x23C0 + ci * 128 + pi * 8, x, y)

    # ---- swing_cfg (0x2bc0, 0x3f8) ----
    buf[0x2BC0 : 0x2BC0 + 0x3F8] = bytes(swing_cfg.buf[:0x3F8]).ljust(0x3F8, b"\x00")

    # ---- holder (0x2fb8, 0x60 qwords), default_rva (0x32b8), configs (0x37d0..0x3f18) ----
    # Synthetic addresses: 1 = kDefaultConfig, 0x1001..0x1005 = the 5 mode configs
    cfg_table = [
        (1, blk_std, []),
        (0x1001, blk_beam, [0xC80]),
        (0x1002, blk_swing, [0xC40]),
        (0x1003, blk_wc_gnd, [0xBC0]),
        (0x1004, blk_std, [0xB20, 0xB40]),
        (0x1005, blk_strike, [0xD40]),
    ]
    struct.pack_into("<Q", buf, 0x32B8, 0xB1F6C40)  # default_rva
    struct.pack_into("<I", buf, 0x37D0, len(cfg_table))
    for ci, (addr, blk, slots) in enumerate(cfg_table):
        struct.pack_into("<Q", buf, 0x37D8 + ci * 8, addr)
        buf[0x3818 + ci * 0xE0 : 0x3818 + (ci + 1) * 0xE0] = blk
        for sl in slots:
            struct.pack_into("<Q", buf, 0x2FB8 + (sl - 0xB00), addr)

    # ---- blends (0x32c0..0x37d0) ----
    struct.pack_into("<fffI", buf, 0x32C0, -3.0, -90.0, 3.0, len(blend_elems))
    for bi, be in enumerate(blend_elems[:32]):
        buf[0x32D0 + bi * 0x28 : 0x32D0 + (bi + 1) * 0x28] = bytes(be.buf[:0x28]).ljust(0x28, b"\x00")

    # ---- m1_cfg (0x3f18), m2_cfg[0..1] (0x3ff8), m7_cfg (0x41b8), sling_cfg (0x4298) ----
    buf[0x3F18 : 0x3F18 + 0xE0] = blk_std
    buf[0x3FF8 : 0x3FF8 + 0xE0] = blk_wc_gnd
    buf[0x40D8 : 0x40D8 + 0xE0] = blk_wc_ceil
    buf[0x41B8 : 0x41B8 + 0xE0] = blk_m7
    buf[0x4298 : 0x4298 + 0xE0] = blk_sling

    # ---- m1_h (0x4378), anim (0x437c), air_cfg (0x4380), clock_6f8 (0x43a8), actor (0x43b0), stick_snap (0x43c8) ----
    struct.pack_into("<II", buf, 0x4378, 0x4173D3, 0)
    for ai, vec in enumerate(air_cfg):
        struct.pack_into("<3f", buf, 0x4380 + ai * 12, *vec)
    struct.pack_into("<d", buf, 0x43A8, 0.0)  # clock_6f8
    struct.pack_into("<ffdd", buf, 0x43B0, 1.0, 1.0, 0.0, 0.0)  # ActorClock
    buf[0x43C8] = 1  # stick_snap

    # ---- follower (FollowModFollower, 0x43d0, size 0x510) ----
    fl = bytearray(0x510)
    struct.pack_into("<f", fl, 0x18, 1.0)
    for o in (0x78, 0x8C, 0xA0, 0xB4, 0x18C):
        struct.pack_into("<f", fl, o, 1.0)
    struct.pack_into("<ff", fl, 0xD4, -1.0, -1.0)
    struct.pack_into("<5f", fl, 0xEC, -math.pi, math.pi, 1e30, 1e30, 1e-4)
    struct.pack_into("<2f", fl, 0x108, 33.0, 90.0)
    struct.pack_into("<2f", fl, 0x114, 8.0, 20.0)
    struct.pack_into("<2f", fl, 0x124, 1e30, 1e30)
    struct.pack_into("<I", fl, 0x138, 1)
    struct.pack_into("<f", fl, 0x15C, math.radians(20.0))
    struct.pack_into("<2f", fl, 0x178, 1e30, 1e30)
    struct.pack_into("<f", fl, 0x188, 1e-4)
    struct.pack_into("<f", fl, 0x1A4, 1e-4)
    fl[0x1BA] = 1
    struct.pack_into("<4f", fl, 0x468, 1e30, 1e30, 1e30, 1e30)
    struct.pack_into("<3f", fl, 0x4EC, 2 * math.pi, math.radians(70.0), math.radians(-10.0))
    fl[0x505] = 1  # enabled
    buf[0x43D0 : 0x43D0 + 0x510] = fl

    # ---- line (CollisionLineCfg, 0x48e0, size 0xc) ----
    struct.pack_into("<B3xff", buf, 0x48E0, 1, 0.25, 0.15)
    struct.pack_into("<Q", buf, 0x48F0, 0x4000)  # camobj non-zero sentinel

    # ---- roll_fx (0x48f8, 0x88) & pitch_fx (0x4980, 0x70) ----
    rfx = bytearray(0x88)
    struct.pack_into("<f", rfx, 0x18, 1.0)
    struct.pack_into("<3f", rfx, 0x54, -1.2, -30.0, 20.0)
    struct.pack_into("<3f", rfx, 0x6C, -1.0, -1.0, 1.0)
    struct.pack_into("<f", rfx, 0x84, 1.0)
    buf[0x48F8 : 0x48F8 + 0x88] = rfx

    pfx = bytearray(0x70)
    struct.pack_into("<f", pfx, 0x18, 1.0)
    struct.pack_into("<3f", pfx, 0x54, -1.0, -1.0, -1.0)
    struct.pack_into("<f", pfx, 0x6C, 1.0)
    buf[0x4980 : 0x4980 + 0x70] = pfx

    # ---- target (0x49f0, 0x10c) & target_mat (0x4b08, 0x40) ----
    tg = bytearray(0x10C)
    struct.pack_into("<I", tg, 0x04, 2)  # src.mode = 2
    struct.pack_into("<fI", tg, 0x4C, -1.0, 1)
    tg[0x54 : 0xA8] = tg[0x00 : 0x54]  # prev = src
    tg[0xC8] = 1
    tg[0xC9] = 1
    struct.pack_into("<f", tg, 0xF4, 1.0)  # w = 1.0
    buf[0x49F0 : 0x49F0 + 0x10C] = tg
    for r in range(4):
        struct.pack_into("<f", buf, 0x4B08 + r * 20, 1.0)

    out.write_bytes(bytes(buf))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--msm2", required=True, help="Marvel's Spider-Man 2 install directory")
    ap.add_argument("--out", required=True, help="Output tuning directory")
    ap.add_argument("--work", required=True, help="Working directory for cached reflection tables")
    ap.add_argument("--defaults-bin", default=str(REPO / "data/scratch/release/msm2_defaults"))
    ap.add_argument("--only", default="", help="Comma-separated subset of builders to run (for testing)")
    args = ap.parse_args()

    msm2_dir = Path(args.msm2).resolve()
    out_dir = Path(args.out).resolve()
    work_dir = Path(args.work).resolve()
    defaults_bin = Path(args.defaults_bin).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    re_dir = work_dir / "re"

    reflect_tsv, enums_tsv, _ = ensure_reflection(msm2_dir, re_dir)
    im = _read_pe_image(msm2_dir, re_dir)
    refl = ReflectionDB(reflect_tsv, enums_tsv)
    defs = DefaultsCache(msm2_dir, defaults_bin)
    toc = TOC(str(msm2_dir))
    dag = DAG(str(msm2_dir))
    ddl = DDLLoader(msm2_dir, refl, defs, toc)

    trav = ddl.load_config("configs/herotraversalconfigsunsetoverdrive/herotraversalconfigsunsetoverdrive.config")
    shared = ddl.load_config("configs/heroconfigshared/heroconfigshared.config")
    unique = ddl.load_config("configs/hero/hero_uniqueheroconfig_peterparker.config")

    tasks = {
        "camerashake": lambda: build_camerashake(out_dir / "camerashake.tcs", toc, dag),
        "wam": lambda: build_wam_graphs(out_dir, msm2_dir, re_dir, defaults_bin),
        "overledge": lambda: build_overledge(out_dir / "overledge.tsol", ddl),
        "freerun": lambda: build_freerun(out_dir / "freerun.tsfr", ddl),
        "charge": lambda: build_charge(out_dir / "charge.tscj", trav),
        "melee": lambda: build_melee_config(out_dir / "hero_meleeconfig.bin", ddl),
        "air_tricks": lambda: build_air_tricks(out_dir / "air_tricks.tstrick", ddl),
        "herobody": lambda: build_herobody(out_dir / "herobody.tshb", ddl),
        "hitreact": lambda: build_hitreact(out_dir / "hitreact.tshr", shared, unique),
        "beam": lambda: build_beam(out_dir / "beam.tsbm3", trav, shared),
        "ledgegrab": lambda: build_ledgegrab(out_dir / "ledgegrab.tslg", trav, im),
        "airdive": lambda: build_airdive(out_dir / "high_swings.tad", trav, toc),
        "webline": lambda: build_webline(out_dir / "webline.tswl2", ddl, defs, im),
        "wallcrawl": lambda: build_wallcrawl(out_dir / "wallcrawl.twc5", ddl, trav, shared, refl, im),
        "threat": lambda: build_threat(out_dir / "threat.tsth", ddl, im),
        "run": lambda: build_run(out_dir / "run.tsrn", trav, shared, refl),
        "hero_mover": lambda: build_hero_mover(out_dir / "hero_mover.tmv", ddl, defs),
        "buttons": lambda: build_buttons(out_dir / "buttons.tbc", defs),
        "perch": lambda: build_perch(out_dir / "perch.tpt", ddl, defs, im),
        "launch": lambda: build_launch(out_dir / "launch.tpl", trav, defs, im),
        "zip": lambda: build_zip(out_dir / "zip.tzt", ddl, trav, defs),
        "wings": lambda: build_wings(out_dir / "wings.twt", ddl, trav, defs, toc, re_dir),
        "wallrun": lambda: build_wallrun(out_dir / "wallrun.tswr8", ddl, defs, toc, im),
        "swing": lambda: build_swing(out_dir / "high_swings.tst", ddl, defs, refl, im),
        "air": lambda: build_air(out_dir / "high_swings.tsair20", ddl, trav, defs, im),
        "airhitreact": lambda: build_airhitreact(out_dir / "airhitreact.tsahr", ddl, trav, defs),
        "camera": lambda: build_camera(out_dir / "camera.tct5", ddl, defs, toc, im),
    }

    wanted = [x.strip() for x in args.only.split(",") if x.strip()] if args.only else list(tasks)
    for k in wanted:
        print(f"[tuning] building {k}...", flush=True)
        tasks[k]()
    print(f"[tuning] built {len(wanted)} tuning groups -> {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

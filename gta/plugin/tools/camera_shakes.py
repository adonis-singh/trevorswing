#!/usr/bin/env python3
"""Camera shake configs for the GTA host (msm2host/camera_shake.h): every CameraShakingConfig asset under
data/msm2/configs/configs/camerashake and the four melee impact shakes of camerashake_explosionmedium as its CameraShakingData (msm2/camera_shake.h, 0x250 bytes), with the
constructor 0x3050360's values for the fields an asset does not set.

  camera_shakes.py <out>      e.g. data/gta/tuning/camerashake.tcs

File (little endian): "TSCS0001", u32 count, then per asset: u64 asset id (data/msm2/asset_list.txt), Data.
Members the type does not have (Frequency, MagnitudePos*, MagnitudeRot*, UseCurveData in older assets) are
skipped, as the loader 0x304e6f0 skips unknown members.
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
CONFIGS = ROOT / "data/msm2/configs/configs/camerashake"
ASSETS = ROOT / "data/msm2/asset_list.txt"
# The melee impact's shakes by ImpactLevel (AnimImpactEventManager 0xaf6870, msm2host/hit_effects.h).
MELEE_DIR = ROOT / "data/msm2/configs/configs/camerashake_explosionmedium"
MELEE_IMPACT = [f"camerashake_meleeimpact_{level}.config" for level in ("light", "medium", "heavy", "extreme")]

# CameraShakingData members (data/re/reflect.tsv) and the constructor's values.
FIELDS = {
    "FadeinDuration": (0x20, "f", 0.0),
    "Duration": (0x24, "f", 1.0),
    "FadeoutDuration": (0x28, "f", 2.0),
    "ReferenceFOV": (0x2C, "f", 0.0),
    "ReferenceScaleMax": (0x30, "f", 1.0),
    "UseRandomBaseOffset": (0x34, "?", True),
    "OverrideViewportBlocking": (0x35, "?", False),
}
SKIPPED = {"Frequency", "MagnitudePosX", "MagnitudePosY", "MagnitudeRotX", "MagnitudeRotY", "UseCurveData"}
AXES = {"CurveDataX": 0x40, "CurveDataY": 0xF0, "CurveDataZ": 0x1A0}
CURVES = {"CurveOne": 0x20, "CurveTwo": 0x50, "CurveThree": 0x80}
CURVE_FIELDS = {"Magnitude": 0x20, "Frequency": 0x24, "Offset": 0x28}


def number(v):
    if v["type"] == "f32":
        return struct.unpack("<f", struct.pack("<I", int(v["bits"], 16)))[0]
    if v["type"] in ("i8", "u8", "i16", "u16", "i32", "u32"):
        return float(v["value"])
    raise ValueError(f"not a number: {v}")


def data(content):
    b = bytearray(0x250)
    for name, (off, fmt, default) in FIELDS.items():
        struct.pack_into("<" + fmt, b, off, default)
    for axis in AXES.values():
        for curve in CURVES.values():
            struct.pack_into("<fff", b, axis + curve + 0x20, 1.0, 1.0, 0.0)
    for name, v in content.items():
        if name in SKIPPED:
            continue
        if name in FIELDS:
            off, fmt, _ = FIELDS[name]
            struct.pack_into("<" + fmt, b, off, v["value"] if fmt == "?" else number(v))
        elif name in AXES:
            for curve, cv in v["value"].items():
                for field, fv in cv["value"].items():
                    struct.pack_into("<f", b, AXES[name] + CURVES[curve] + CURVE_FIELDS[field], number(fv))
        else:
            raise ValueError(f"CameraShakingData has no member {name}")
    return bytes(b)


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    ids = {}
    for line in ASSETS.read_text().splitlines():
        if line.startswith("#"):
            continue
        path, kind, asset = line.split("\t")[:3]
        if kind == "config" and (path.startswith("configs\\camerashake\\") or path.split("\\")[-1].lower() in MELEE_IMPACT):
            ids[path.split("\\")[-1].lower()] = int(asset, 16)
    out = bytearray(b"TSCS0001")
    files = sorted(CONFIGS.glob("*.config.json")) + [MELEE_DIR / (n + ".json") for n in MELEE_IMPACT]
    out += struct.pack("<I", len(files))
    for f in files:
        doc = json.loads(f.read_text())
        if doc["Type"] != "CameraShakingConfig":
            raise ValueError(f"{f}: {doc['Type']}")
        out += struct.pack("<Q", ids[f.name[: -len(".json")].lower()])
        out += data(doc["Content"]["Data"]["value"])
    Path(sys.argv[1]).parent.mkdir(parents=True, exist_ok=True)
    Path(sys.argv[1]).write_bytes(bytes(out))
    print(f"{sys.argv[1]}: {len(files)} shakes, {len(out)} bytes")


if __name__ == "__main__":
    main()

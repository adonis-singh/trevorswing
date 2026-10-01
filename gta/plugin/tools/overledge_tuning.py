#!/usr/bin/env python3
"""Jump over ledge / wall run top crest tuning snapshot for the GTA host (HostOverLedge, msm2host/overledge.h).

  overledge_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/overledge.tsol dev/corners_turns

The TopCrest block (0x107dd60([cache+0x80]) + 0xf0, HeroWallRunConfig CrestVaultData; the C++ defaults of the fields
the asset leaves out are only in memory) and the transition data type id (global 0xb24762c, the first u32 of every
TopCrest / JumpOverLedge request) come from recordings made with harness/hook/specs/testset/air_crest.spec, and must
be the same in every session. The row table (CrestVaultData.OutSpeedData, 3 rows) comes from
data/msm2/configs/core/wallrun_wings.txt (assets/core_configs.py); each recorded row read must equal it, as must the
block's fields the asset sets.

File (little endian): "TSOL0001", the block (0x3c bytes, its two pointers zeroed), 3 rows (0x18 bytes each, the
leading pointer zeroed), the type id (u32).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"crestx_cfg", "crestx_row", "crestx_req", "overx_req"}
ASSET = ROOT / "data/msm2/configs/core/wallrun_wings.txt"
# Block fields the asset sets: offset -> CrestVaultData field.
ASSET_FIELDS = {0x18: "OutSpeedMin", 0x1c: "OutSpeedMax", 0x24: "OutHeightMax", 0x28: "TimeToPeakMin",
                0x2c: "TimeToPeakMax", 0x38: "AccelerationTime"}
ROW_FIELDS = ["Momentum", "OutBoost", "OutBoostCap", "OutFloor"]  # row +0x08, +0x0c, +0x10, +0x14


def asset():
    v = {}
    for line in ASSET.read_text().splitlines():
        if line.startswith("CrestVaultData."):
            path, rest = line[len("CrestVaultData."):].split(" = ", 1)
            v[path] = float(rest.split("\t")[0])
    return v


def calls(path):
    rec = recording.load(path, HOOKS)
    names = {h.id: h.name for h in rec.hooks.values()}
    labels = {(h.id, d.id): (d.phase, d.label) for h in rec.hooks.values() for d in h.dumps}
    for c in rec.calls:
        d = {}
        for x in c.dumps:
            if x.ok:
                phase, label = labels[(c.hook, x.id)]
                d[("post " if phase else "pre ") + label] = x.data
        yield names[c.hook], c.phase, c.frame, d


def main():
    out = Path(sys.argv[1])
    a = asset()
    rows = [struct.pack("<8x4f", *(a.get(f"OutSpeedData[{i}].{f}", 0.0) for f in ROW_FIELDS)) for i in range(3)]
    cfg = tid = None
    nrows = 0
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        last_row = None
        for name, phase, frame, d in calls(src):
            if name == "crestx_cfg" and phase == 1:
                c = bytes(8) + bytes(8) + d["post cfg"][0x10:0x3c]
                if cfg is not None and c != cfg:
                    raise SystemExit(f"{s} frame {frame}: TopCrest block differs from the first session's")
                cfg = c
            elif name == "crestx_row" and phase == 0:
                last_row = recording.regs(d["pre regs"])["rdx"] & 0xffffffff
            elif name == "crestx_row" and phase == 1:
                if d["post row"][8:] != rows[last_row][8:]:
                    raise SystemExit(f"{s} frame {frame}: row {last_row} {d['post row'][8:].hex()} is not the asset's")
                if "post tab" in d and last_row == 0:
                    for i in range(3):
                        if d["post tab"][i * 0x18 + 8:(i + 1) * 0x18] != rows[i][8:]:
                            raise SystemExit(f"{s} frame {frame}: table row {i} is not the asset's")
                nrows += 1
            elif name in ("crestx_req", "overx_req") and phase == 0:
                t = d["pre data"][:4]
                if tid is not None and t != tid:
                    raise SystemExit(f"{s} frame {frame}: request type id {t.hex()} differs")
                tid = t
    if cfg is None or tid is None:
        raise SystemExit("not in the sessions: " + ", ".join(k for k, v in (("block", cfg), ("type id", tid)) if v is None))
    if struct.unpack_from("<I", cfg, 0x10)[0] != 3:
        raise SystemExit("the TopCrest table does not have 3 rows")
    for off, field in ASSET_FIELDS.items():
        if struct.unpack_from("<f", cfg, off)[0] != struct.unpack("<f", struct.pack("<f", a[field]))[0]:
            raise SystemExit(f"block +{off:#x} is not the asset's {field}")
    b = b"TSOL0001" + cfg + b"".join(rows) + tid
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(b)
    print(f"wrote {out}: {len(b)} bytes ({nrows} recorded row reads match the asset)")


if __name__ == "__main__":
    main()

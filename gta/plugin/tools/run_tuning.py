#!/usr/bin/env python3
"""Run tuning snapshot for the GTA host (HostRun, msm2host/run.h).

  run_tuning.py <out> <session> [<session> ...]   e.g. data/gta/tuning/run.tsrn dev/post0005-ground

From recordings made with harness/hook/specs/testset/ground_move.spec, each the same in every call of every session:
the speed configs 0x107cfb0 / 0x107c810 / 0x107ccb0 (gm_walkcfg, gm_speedcfg, gm_sprintcfg: SharedHeroConfig
Motion.AccelItemList [0], [1], [2]) and steering configs 0x107cfe0 / 0x107c820 / 0x107ccc0 (gm_steerwalk, gm_steercfg,
gm_steersprint: Motion.TurnItemList [0], [1], [2]), the speed table 0x107ca30 (rn_tblbase), the sprint momentum
HeroTraversalConfig +0x1cc0 (rn_trav), the slope rate SharedHeroConfig +0xd90 (rn_shared), the speed enum table
[[0x9e9ba70] +0x20] with its count [0x9e9ba70] +0xc (run_paction), and the processor's variant container (rn_vf32:
count +0x10) with every variant 0x1eff7d0 (rn_variant by index rdx).

File (little endian): "TSRN0002", speed configs (3 x 0x38: walk, run, sprint), steering configs (3 x 0x48), speed
table (0x48), momentum (4 f32), slope rate (f32), enum count (u32) and hashes (u32 each), variant count (u32) and
variants (0x10 each), then the landing fall/speed limits (2 f32, 0x144c000). TSRN0002 reads FlavorAnim
from idle_flavor and its optional idle_flavorovr; an unreadable non-null override is an error.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

CFGS = [("gm_walkcfg", 0x38), ("gm_speedcfg", 0x38), ("gm_sprintcfg", 0x38),
        ("gm_steerwalk", 0x48), ("gm_steercfg", 0x48), ("gm_steersprint", 0x48)]
HOOKS = {n for n, _ in CFGS} | {"rn_tblbase", "rn_trav", "rn_shared", "run_paction", "rn_vf32", "rn_variant",
                             "idle_flavor", "idle_flavorovr"}


def calls(path):
    """(hook name, phase, frame, {"pre label" / "post label": bytes}) per call, read frame by frame."""
    it = recording.stream(path, HOOKS)
    rec = next(it)
    for c in it:
        if not isinstance(c, recording.Call):
            continue
        h = rec.hooks[c.hook]
        labels = {d.id: ("post " if d.phase else "pre ") + d.label for d in h.dumps}
        if h.name == "idle_flavorovr" and c.phase == 1:
            for x in c.dumps:
                if labels[x.id] == "post ovr" and not x.ok and x.addr:
                    raise SystemExit(f"{path} frame {c.frame}: unreadable non-null FlavorAnim override")
        yield h.name, c.tid, c.phase, c.frame, {labels[x.id]: bytes(x.data) for x in c.dumps if x.ok}


def main():
    out = Path(sys.argv[1])
    got = {}
    variant = {}

    def same(key, value, where):
        if key in got and got[key] != value:
            raise SystemExit(f"{where}: {key} {value.hex()} differs from {got[key].hex()}")
        got[key] = value

    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        for name, tid, phase, frame, d in calls(src):
            where = f"{s} frame {frame}"
            if phase == 1 and name.startswith("gm_"):
                same(name, d["post cfg"][:dict(CFGS)[name]], where)
            elif phase == 1 and name == "rn_tblbase":
                same("table", d["post tbl"], where)
            elif phase == 1 and name == "rn_trav":
                same("momentum", d["post mom"], where)
            elif phase == 1 and name == "rn_shared":
                same("slope", d["post rate"], where)
            elif phase == 1 and name == "idle_flavor":
                same("land", d["post cfg"][0x28:0x30], where)
            elif phase == 1 and name == "idle_flavorovr":
                ovr = d.get("post ovr")
                same("landOverride", ovr[0x70:0x78] if ovr and ovr[0x60] else b"", where)
            elif phase == 0 and name == "run_paction":
                n = struct.unpack("<I", d["pre enumn"])[0]
                if n * 4 > len(d["pre enums"]):
                    raise SystemExit(f"{where}: {n} enum entries, the dump holds {len(d['pre enums']) // 4}")
                same("enums", d["pre enumn"] + d["pre enums"][:n * 4], where)
            elif phase == 1 and name == "rn_vf32":
                same("variants", d["post vc"][0x10:0x14], where)
            elif phase == 0 and name == "rn_variant":
                variant[tid] = recording.regs(d["pre regs"])["rdx"] & 0xffffffff
            elif phase == 1 and name == "rn_variant":
                same(f"variant{variant.pop(tid)}", d["post v"], where)
    keys = [n for n, _ in CFGS] + ["table", "momentum", "slope", "enums", "variants", "land", "landOverride"]
    missing = [k for k in keys if k not in got]
    if missing:
        raise SystemExit(f"no {', '.join(missing)} in the sessions")
    count = struct.unpack("<I", got["variants"])[0]
    absent = [i for i in range(count) if f"variant{i}" not in got]
    if absent:
        raise SystemExit(f"variants {absent} of {count} never read")
    blob = b"TSRN0002" + b"".join(got[n] for n, _ in CFGS) + got["table"] + got["momentum"] + got["slope"]
    blob += got["enums"] + got["variants"] + b"".join(got[f"variant{i}"] for i in range(count))
    blob += got["landOverride"] or got["land"]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(blob)
    mom = struct.unpack("<4f", got["momentum"])
    print(f"{out}: {len(blob)} bytes; momentum {', '.join(f'{v:g}' for v in mom)}; slope rate "
          f"{struct.unpack('<f', got['slope'])[0]:g}; {struct.unpack('<I', got['enums'][:4])[0]} enums; {count} variants")


if __name__ == "__main__":
    main()

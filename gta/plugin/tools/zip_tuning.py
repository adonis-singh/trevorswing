#!/usr/bin/env python3
"""Web-zip tuning snapshot for the GTA host (HostZip, msm2host/zip.h), taken from MSM2 recordings made with
harness/hook/specs/testset/zip.spec. Each item is the first one found over the sessions in the order given.

  zip_tuning.py <out> <session> [<session> ...]      e.g. data/gta/tuning/zip.tzt testset/web_zip testset/zip_wall

File (little endian): "TSZIP003", WebZipSetupConfig 0xf0 of getter 0x107d430 (air) and of 0x107d390 (ground, td
+0x30f), HeroSlingData 0x78 (vf22/vf23 argument), u32 count + count HeroSlingFallData 0x30 (the FallDataReZip array
at +0x58), HeroSlingshotConfig 0x200 (0x107dc30), the pre-state of the first zip
entry: HeroStateWebZipLocal 0x318 (driver OnEnter), HeroStateWebZip 0x1c0 (processor OnEnter), MoverStandard +0x744
(u32), HeroCameraManager +0xd4 (u32) and
0x105cfe0 (u32) at the first entry effects, the web-zip td type id .data 0xb25511c (u32), the context config words
targeting +0x22c/+0x230 (0x107df10 +0x9d8/+0x9dc, u32 each) after the first context snapshot 0x11414b0.
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"zip_cfg_430", "zip_cfg_390", "zip_setup", "zip_slingcfg", "zip_d_enter", "zip_p_enter",
         "zip_target_query", "zip_effects", "zip_cam_mode", "zip_tm_webzip", "zip_ctx"}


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
        yield names[c.hook], c.phase, d


def main():
    out = Path(sys.argv[1])
    found = {}
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        for name, phase, d in calls(src):
            def take(key, label, size):
                if key not in found and label in d:
                    found[key] = d[label][:size]
            if name == "zip_cfg_430" and phase == 1:
                take("air", "post cfg", 0xf0)
            elif name == "zip_cfg_390" and phase == 1:
                take("ground", "post cfg", 0xf0)
            elif name == "zip_setup" and phase == 0:
                if "sling" not in found and "pre rezipfd" in d:
                    found["sling"] = d["pre sling"][:0x78]
                    found["fall"] = d["pre rezipfd"][:0x60]
            elif name == "zip_slingcfg" and phase == 1:
                take("slingshot", "post cfg", 0x200)
            elif name == "zip_d_enter" and phase == 0:
                take("drv", "pre drv", 0x318)
                take("m744", "pre m744", 4)
            elif name == "zip_p_enter" and phase == 0:
                take("proc", "pre proc", 0x1c0)
            elif name == "zip_tm_webzip" and phase == 0:
                take("tdtype", "pre tdtype", 4)
            elif name == "zip_effects" and phase == 0:
                take("d4", "pre cmode", 4)
            elif name == "zip_ctx" and phase == 1 and "cfg" not in found and "post ctx" in d:
                found["cfg"] = d["post ctx"][0x22c - 0x214:0x234 - 0x214]
            elif name == "zip_cam_mode" and phase == 1 and "cmode" not in found:
                found["cmode"] = struct.pack("<I", recording.regs(d["post regs"])["rax"] & 0xffffffff)
    need = ["air", "ground", "sling", "fall", "slingshot", "drv", "proc", "m744", "d4", "cmode", "tdtype", "cfg"]
    missing = [k for k in need if k not in found]
    if missing:
        raise SystemExit(f"not in the sessions: {missing}")
    fall_count = struct.unpack_from("<I", found["sling"], 0x60)[0]
    if fall_count * 0x30 > len(found["fall"]):
        raise SystemExit(f"{fall_count} re-zip fall data, zip.spec dumps {len(found['fall']) // 0x30}")
    b = bytearray(b"TSZIP003")
    b += found["air"] + found["ground"] + found["sling"]
    b += struct.pack("<I", fall_count) + found["fall"][:fall_count * 0x30]
    for k in ["slingshot", "drv", "proc", "m744", "d4", "cmode", "tdtype", "cfg"]:
        b += found[k]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(b))
    print(f"wrote {out}: {len(b)} bytes, {fall_count} re-zip fall data")


if __name__ == "__main__":
    main()

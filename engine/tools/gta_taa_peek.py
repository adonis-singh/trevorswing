#!/usr/bin/env python3
"""GTA's TAA resolve, live, at oracle cameras: the 0x1d0-byte TemporalAA cbuffer (layout in
data/engine/shaders_glsl/09646_PS_TemporalStatic_*.glsl) and the technique and pass of its draw, per frame.

The two TAA paths fn_2ff4e0 / fn_300010 (called by the post chain fn_2ebd10 @0x2ee67e / @0x2ee895) build the cbuffer on
the stack and upload it with the device's virtual [[0x1444c3950]] + 0x718 (r9 data, [rsp+0x20] size; @0x2ff68f), then
draw with fn_350630(effect, ctx, technique byte [TAA object 0x142ed2460 + 8], pass r9d). The upload function's RVA is
read from the live vtable; the spec (both hooks, callers in the two TAA functions, and a watch of the viewport block's
projection 0x142e97860) is written next to the output and loaded. Per shot: weather, clock, oracle camera, 4 s wait,
screenshot, then a recording of --frames frames.

  gta_taa_peek.py --out data/scratch/engine-render/taa/peek.json [--shots persp_street_level:2300:EXTRASUNNY,...]
  gta_taa_peek.py --read <recording dir under data/recordings/gta>
"""
import argparse
import json
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gta_lights_peek as L  # noqa: E402

CB_SIZE = 0x1d0
CB_FIELDS = (("TexelSize", 0, 2), ("TextureSize", 8, 2), ("TemporalShear", 16, 4), ("ProjParams", 32, 4),
             ("StaticPositionOffset", 48, 4), ("StaticTransform", 64, 16), ("CameraPositionOffset", 128, 4),
             ("PrevViewRotProj", 144, 16), ("PrevViewProj", 208, 16), ("TemporalAAParams0", 272, 4),
             ("TemporalAAParams1", 288, 4), ("TemporalAAParams2", 304, 4), ("TemporalAAParams3", 320, 4),
             ("TemporalAAParams4", 336, 4), ("TemporalAAParams5", 352, 4), ("TemporalAAParams6", 368, 4),
             ("UnjitterSampleWeights", 384, 12), ("UnjitterSampleWeights5", 432, 8))
TAA_CALLERS = "2ff4e0-302e5c"
SPEC = """# written by engine/tools/gta_taa_peek.py: TemporalAA cbuffer upload and draw in fn_2ff4e0 / fn_300010
hook taa_cb {upload:x}
  callers {callers}
  max_calls_per_frame 16
  pre regs
  pre ret rsp 8
  pre args rsp 0x30
  pre cb r9 {cb:#x}
hook taa_draw 350630
  callers {callers}
  max_calls_per_frame 16
  pre regs
  pre ret rsp 8
watch proj img+0x2e97860 0x40
"""


def capture(shots, frames, out):
    cams = L.read_cameras()
    send, parse = L.gtactl.send, L.gtactl.parse
    upload = struct.unpack("<Q", L.peek("[[img+0x44c3950]]+0x718", 8))[0] - L.IMG[0]
    spec = out.with_suffix(".spec")
    spec.write_text(SPEC.format(upload=upload, callers=TAA_CALLERS, cb=CB_SIZE))
    L.ctl.send("load", str(L.ROOT / "gta-re/hook/specs/frame.spec"))
    L.ctl.send("load", str(spec))
    for c in ("swing 0", "hud 0", "god 1", "freeze 1"):
        send(c)
    record = {"upload_rva": hex(upload), "shots": []}
    weather = None
    for s in shots:
        name, hhmm, w = s.split(":")
        cam = cams[name]
        if w != weather:
            send(f"weather {w}")
            time.sleep(20)
            weather = w
        e, t = cam["eye"], cam["target"]
        parse(send(f"time {int(hhmm[:2])} {int(hhmm[2:])} 0 freeze"))
        send(f"oracle_cam look {e[0]} {e[1]} {e[2]} {t[0]} {t[1]} {t[2]} {cam['vfov']}", 60)
        time.sleep(4)
        png = out.with_name(f"{out.stem}_{name}_{hhmm}_{w}.png")
        subprocess.run([str(L.HARNESS / "gta.sh"), "shot", str(png)], check=True, env=L.ENV)
        rec = f"taa_{time.strftime('%m%d%H%M')}_{name}_{hhmm}_{w}"
        L.ctl.send("rec_start", rec)
        L.ctl.send("wait_frames", str(frames))
        L.ctl.send("rec_stop")
        record["shots"].append({"shot": s, "recording": rec, "screenshot": png.name})
        print(s, rec, flush=True)
        out.write_text(json.dumps(record, indent=1))
    send("oracle_cam off")
    send("freeze 0")


def read(name):
    sys.path.insert(0, str(L.ROOT / "harness"))
    import recording as R
    rec = R.load(str(L.ROOT / "data/recordings/gta" / name), {"taa_cb", "taa_draw", "frame"})
    labels = {h.id: (h.name, {d.id: d.label for d in h.dumps}) for h in rec.hooks.values()}
    for c in rec.calls:
        hook, lab = labels[c.hook]
        d = {lab[x.id]: x.data for x in c.dumps}
        if hook == "frame":
            print(f"frame {c.frame} proj", " ".join(f"{v:.6g}" for v in struct.unpack("<16f", d["proj"])))
            continue
        r = R.regs(d["regs"])
        ret = struct.unpack("<Q", d["ret"])[0] - rec.image_base
        if hook == "taa_draw":
            print(f"frame {c.frame} draw ret {ret:#x} technique {r['r8'] & 0xff} pass {r['r9'] & 0xffffffff}")
            continue
        size = struct.unpack_from("<Q", d["args"], 0x28)[0]
        print(f"frame {c.frame} cbuffer ret {ret:#x} handle {r['r8'] & 0xffff} size {size:#x}")
        for field, off, n in CB_FIELDS:
            print(f"  {field}", " ".join(f"{v:.7g}" for v in struct.unpack_from(f"<{n}f", d["cb"], off)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out")
    ap.add_argument("--shots", default="persp_street_level:2300:EXTRASUNNY,persp_from_south:1300:EXTRASUNNY")
    ap.add_argument("--frames", type=int, default=40)
    ap.add_argument("--read")
    a = ap.parse_args()
    if a.read:
        read(a.read)
        return
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    with L.game():
        capture(a.shots.split(","), a.frames, out)


if __name__ == "__main__":
    main()

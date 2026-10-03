#!/usr/bin/env python3
"""GTA's postfx_cbuffer at its composite draw, live, at oracle cameras.

The post chain (fn_2ebd10 and the postfx helpers in 0x2c0000-0x310000) sets each effect variable by copying its value
into the effect's per-context cbuffer memory with fn_2479f10(dst rcx, src rdx, size r8), and draws each pass with the
full-screen quad fn_304240(effect, technique edx, pass r8d). The lens artefacts (fn_296960, 0x296800-0x29b700) set
theirs the same way but draw through the device; --lens prints those copies in call order. The spec hooks both; the reader replays the copies in
call order and prints the cbuffer (field layout from the header of PS_CompositeMBHighDOFExtraFX, 09492) at every draw
of postfx technique 1 pass 49 (09492 = 9443 + 49, docs/engine/LIGHTING_CONSTANTS.md). The cbuffer base is the
destination of the DistortionParams copy (return 0x2f53f6) minus its offset 1104. Fields never copied in the recording
are printed as None. Per shot the output JSON also has the live timecycle frame (TC_FRAME). The spec also hooks the
global variable setter fn_1c11170 where fn_426840 uploads the 16 vec4 gCSMShaderVars_shared (return 0x426b31; rows
0-2 camera-relative world -> sun space, 3 fog shadow, 8-11 cascade scale, 12-15 cascade offset, as PS_FogRays 09516
uses them) and fn_3fd790 the lighting_globals ambients; the reader prints both per frame.

  gta_postfx_peek.py --out data/scratch/engine-render/postfx/peek.json [--shots persp_street_level:1300:EXTRASUNNY,...]
  gta_postfx_peek.py --read <recording dir under data/recordings/gta> [--passes 49,115] [--fields LensArtefacts,TexelSize] [--lens]
  gta_postfx_peek.py --read <recording> --textures <peek JSON>   (quad draws and texture binds in call order)
  gta_postfx_peek.py --out <peek JSON> --flare   (sun visibility/exposure and CLensFlare draw inputs)
(--passes: postfx technique 1 passes to print at, default the composite; --fields: name prefixes to print, default all)
"""
import argparse
import json
import re
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gta_lights_peek as L  # noqa: E402

COMPOSITE_PASS = 49
# The frame the post chain reads, in timecycle var table order (fn_2e06b0 copies DistortionParams from 0x14481bff4 =
# var 197 lens_dist_coeff).
TC_FRAME, TC_VARS = 0x481bce0, 0x1ad
ANCHOR_RET, ANCHOR_OFFSET = 0x2f53f6, 1104
CB_SIZE = 1520
SPEC = """# written by engine/tools/gta_postfx_peek.py: postfx variable copies and full-screen quad draws
hook pfx_set 2479f10
  callers 2c0000-310000 296800-29b700
  max_calls_per_frame 4096
  pre regs
  pre ret rsp 8
  pre src rdx 0x40
hook quad 304240
  max_calls_per_frame 1024
  pre regs
  pre ret rsp 8
hook gvar_set 1c11170
  callers 426840-426bb0 3fd790-3fdc40
  max_calls_per_frame 256
  pre regs
  pre ret rsp 8
  pre src rdx 0x100
hook tex_set 2c3b90
  callers 2c0000-310000
  max_calls_per_frame 1024
  pre regs
  pre ret rsp 8
"""
# CLensFlare's query result is +0x64 of 0x415ecf0 (b5ec50); 2e308f consumes it before exposure adaptation.
FLARE_SPEC = """hook flare_prepare b1bb60
  post flare img+0x415ecf0 0x1a0
hook flare_draw b602b0
  max_calls_per_frame 32
  pre regs
  pre flare rcx 0x1b0
  pre color r8 0xc
  pre light [rsp+0x28] 0x10
  pre effects [rcx+0xb8+0x58*w[rcx+0x178]] 0xa50
  pre directions [img+0x4152490] 0xb00
  pre rectangles [img+0x42dcbe0] 0x50
  pre context [[[teb+0x58]+8*w[img+0x2e97518]]+0x15c48] 0x460
  pre tex0 [rcx+0x8] 0x38
  pre tex1 [rcx+0x10] 0x38
  pre tex2 [rcx+0x18] 0x38
  pre dt img+0x2e97274 4
  pre render_time img+0x2e97268 4
  post effects [@rcx+0xb8+0x58*w[@rcx+0x178]] 0xa50
hook flare_source b5f980
  when rcx == img+0x415ecf0
  pre flare rcx 0x1b0
  pre effects [rcx+0xb8+0x58*w[rcx+0x178]] 0xa50
  pre dt img+0x2e97274 4
  pre render_time img+0x2e97268 8
hook sun_exposure 2e308f
  pre regs
  pre exposure rax 4
  pre visibility img+0x415ed54 4
  pre light img+0x3d38918 4
  pre tweak img+0x2ed0048 4
hook sun_exposure_commit 2e30ce
  pre regs
hook flare_primitive 1c104c0
  callers b602b0-b620c3
  max_calls_per_frame 512
  pre regs
hook flare_vertex 1c106f0
  callers 4841f0-48434b
  max_calls_per_frame 16384
  pre regs
  pre attrs rsp+0x28 0x28
hook flare_end 1c10790
  callers b602b0-b620c3
  pre regs
hook flare_quad 1c1f300
  callers b602b0-b620c3
  pre regs
  pre attrs rsp+0x28 0x28
  pre color [rsp+0x50] 4
hook flare_params 302e70
  callers b602b0-b620c3
  pre scale rcx 0x10
  pre bias rdx 0x10
hook flare_intensity c039d0
  callers b602b0-b620c3
  pre regs
hook flare_texture 335400
  callers b602b0-b620c3
  pre regs
"""
# fn_2c3b90 sets a postfx texture variable: ecx handle (BloomTexture 0x2ed2d9c, PostFxTexture2 0x2ed2d60, SSLRTex
# 0x2ed2cd4), rdx the texture = [render target global] + 8 (0x2f778b)
TARGETS = {"bloom": 0x2ed3008, "bloom_unfiltered": 0x2ed3010, "bloom0": 0x2ed2f40, "bloom1": 0x2ed2f48,
           "bloom2": 0x2ed2f58, "bloom3": 0x2ed2f68, "sslr_intensity2": 0x2ed3068, "sslr_intensity": 0x2ed3070,
           "sslr_cutout": 0x2ed3078}
TEX_HANDLES = {0x2ed2d9c: "BloomTexture", 0x2ed2d60: "PostFxTexture2", 0x2ed2cd4: "SSLRTex"}
CSM_RET = 0x426b31
LENS_RETS = range(0x296800, 0x29b700)
# fn_3fd790 uploads lighting_globals (gLightNaturalAmbient0/1, the artificial ambients, gDirectionalAmbientColour,
# docs/engine/LIGHTING_CONSTANTS.md section 6) through the same setter: rdx source, r8 bytes, ecx variable handle
LIGHTING_RETS = range(0x3fd790, 0x3fdc40)
# the CSM object (lea r15 in fn_42a270); +0xe20..+0xe60 split table, +0xee8 multiplier, +0xef0 flag, +0xef4 mode (fn_426db0)
CSM_OBJ = 0x3aa70b0


def fields():
    src = next((L.ROOT / "data/engine/shaders_glsl").glob("09492_*.glsl")).read_text()
    line = next(x for x in src.splitlines() if x.startswith("// cbuffer postfx_cbuffer"))
    out = [(m[1], int(m[2])) for m in re.finditer(r"(\w+)(?:\[\d+\])?@(\d+)", line.split(":", 1)[1])]
    return [(n, o, (out[i + 1][1] if i + 1 < len(out) else CB_SIZE) - o) for i, (n, o) in enumerate(out)]


def capture(shots, frames, out, flare=False):
    cams = L.read_cameras()
    for shot in shots:
        name, hhmm, weather = shot.split(":")
        if name not in cams:
            raise ValueError(f"unknown oracle camera: {name}")
    send, parse = L.gtactl.send, L.gtactl.parse
    spec = out.with_suffix(".spec")
    spec.write_text(SPEC + (FLARE_SPEC if flare else ""))
    L.ctl.send("load", str(L.ROOT / "gta-re/hook/specs/frame.spec"))
    L.ctl.send("load", str(spec))
    for c in ("swing 0", "hud 0", "god 1", "freeze 1"):
        send(c)
    record = {"shots": []}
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
        rec = f"postfx_{time.strftime('%m%d%H%M')}_{name}_{hhmm}_{w}"
        L.ctl.send("rec_start", rec)
        L.ctl.send("wait_frames", str(frames))
        L.ctl.send("rec_stop")
        frame = struct.unpack(f"<{TC_VARS}f", L.peek(f"img+{TC_FRAME:#x}", TC_VARS * 4))
        splits = struct.unpack("<56f", L.peek(f"img+{CSM_OBJ + 0xe20:#x}", 0xe0))
        targets = {n: struct.unpack("<Q", L.peek(f"img+{g:#x}", 8))[0] for n, g in TARGETS.items()}
        textures = {n: struct.unpack("<Q", L.peek(L.at(p + 8), 8))[0] for n, p in targets.items()}
        handles = {n: struct.unpack("<I", L.peek(f"img+{h:#x}", 4))[0] for h, n in TEX_HANDLES.items()}
        record["shots"].append({"shot": s, "recording": rec, "screenshot": png.name, "tc_frame": frame, "csm_e20": splits,
                                "textures": textures, "tex_handles": handles})
        if flare:
            record["shots"][-1]["flare"] = L.peek("img+0x415ecf0", 0x1b0).hex()
        print(s, rec, flush=True)
        out.write_text(json.dumps(record, indent=1))
    send("oracle_cam off")
    send("freeze 0")


def textures(name, peek):
    """Quad draws and postfx texture binds of a recording in call order, the binds named by the peek JSON's
    render-target textures and variable handles."""
    sys.path.insert(0, str(L.ROOT / "harness"))
    import recording as R
    shot = next(s for s in json.loads(Path(peek).read_text())["shots"] if s["recording"] == name)
    tex = {p: n for n, p in shot["textures"].items()}
    var = {h: n for n, h in shot["tex_handles"].items()}
    rec = R.load(str(L.ROOT / "data/recordings/gta" / name), {"quad", "tex_set"})
    labels = {h.id: (h.name, {d.id: d.label for d in h.dumps}) for h in rec.hooks.values()}
    for c in rec.calls:
        hook, lab = labels[c.hook]
        d = {lab[x.id]: x.data for x in c.dumps}
        r, ret = R.regs(d["regs"]), struct.unpack("<Q", d["ret"])[0] - rec.image_base
        if hook == "quad":
            print(f"frame {c.frame} quad {r['rdx'] & 0xffffffff}:{r['r8'] & 0xffffffff} ret {ret:#x}")
        else:
            h = r["rcx"] & 0xffffffff
            print(f"frame {c.frame} bind {var.get(h, hex(h))} = {tex.get(r['rdx'], hex(r['rdx']))} ret {ret:#x}")


def read(name, passes, prefixes, lens):
    sys.path.insert(0, str(L.ROOT / "harness"))
    import recording as R
    rec = R.load(str(L.ROOT / "data/recordings/gta" / name), {"pfx_set", "quad", "gvar_set"})
    labels = {h.id: (h.name, {d.id: d.label for d in h.dumps}) for h in rec.hooks.values()}
    calls = []
    for c in rec.calls:
        hook, lab = labels[c.hook]
        d = {lab[x.id]: x.data for x in c.dumps}
        calls.append((c.frame, hook, R.regs(d["regs"]), struct.unpack("<Q", d["ret"])[0] - rec.image_base, d.get("src")))
    base = next(r["rcx"] - ANCHOR_OFFSET for _, hook, r, ret, _ in calls if hook == "pfx_set" and ret == ANCHOR_RET)
    cb = [None] * CB_SIZE
    layout = fields()
    for frame, hook, r, ret, src in calls:
        if hook == "pfx_set":
            off, n = r["rcx"] - base, r["r8"] & 0xffffffff
            if 0 <= off < CB_SIZE:
                cb[off:off + n] = src[:n]
            if lens and LENS_RETS.start <= ret < LENS_RETS.stop:
                name = next((f for f, o, k in layout if o <= off < o + k), "?")
                print(f"frame {frame} lens ret {ret:#x} {name}@{off}", " ".join(f"{v:.7g}" for v in struct.unpack(f"<{n // 4}f", src[:n - n % 4])))
            continue
        if hook == "gvar_set":
            if ret == CSM_RET:
                print(f"frame {frame} gCSMShaderVars_shared")
                for i in range(16):
                    print(f"  [{i}]", " ".join(f"{v:.7g}" for v in struct.unpack("<4f", src[i * 16:i * 16 + 16])))
            elif ret in LIGHTING_RETS:
                n = (r["r8"] & 0xffffffff) // 4
                print(f"frame {frame} lighting_globals ret {ret:#x} var {r['rcx'] & 0xffffffff:#x}",
                      " ".join(f"{v:.7g}" for v in struct.unpack(f"<{n}f", src[:n * 4])))
            continue
        if (r["rdx"] & 0xffffffff) != 1 or (r["r8"] & 0xffffffff) not in passes:
            continue
        print(f"frame {frame} pass {r['r8'] & 0xffffffff} draw ret {ret:#x}")
        for field, off, n in layout:
            if prefixes and not field.startswith(prefixes):
                continue
            b = cb[off:off + n]
            if None in b:
                print(f"  {field}@{off} None" if all(x is None for x in b) else f"  {field}@{off} partial")
                continue
            raw = bytes(b)
            f = struct.unpack(f"<{n // 4}f", raw)
            u = struct.unpack(f"<{n // 4}I", raw)
            print(f"  {field}@{off}", " ".join(f"{v:.7g}" for v in f), "| u", " ".join(f"{v:#x}" for v in u))


def read_flare(name):
    """Compare the inline CPU exposure term in float32; print the inputs of each flare sprite batch."""
    import numpy as np
    sys.path.insert(0, str(L.ROOT / "harness"))
    import recording as R
    names = {"flare_prepare", "flare_draw", "sun_exposure", "sun_exposure_commit", "flare_primitive", "flare_vertex"}
    rec = R.load(str(L.ROOT / "data/recordings/gta" / name), names)
    labels = {h.id: (h.name, {d.id: d.label for d in h.dumps}) for h in rec.hooks.values()}
    pending, checked, failed, draws, vertices = {}, 0, 0, 0, 0
    f32 = np.float32
    def f(data, off=0):
        return f32(struct.unpack_from("<f", data, off)[0])
    for c in rec.calls:
        hook, lab = labels[c.hook]
        if c.phase != (1 if hook == "flare_prepare" else 0):
            continue
        d = {lab[x.id]: x.data for x in c.dumps if x.ok}
        if hook == "sun_exposure":
            r = R.regs(d["regs"])
            light = f32(f(d["light"]) * f32(1 / 64))
            cap = f(r["xmm"][10])
            # MINSS selects its second operand on NaN/equality; the negative-input mask clears all bits.
            weight = cap if cap < light else light
            if light < 0:
                weight = f32(0)
            scale = f32(f(d["tweak"]) * f(d["visibility"]))
            predicted = f32(f32(weight * scale) + f(d["exposure"]))
            pending[c.tid] = (c.frame, predicted)
            print(f"frame {c.frame} sun exposure before {f(d['exposure']):.7g} light {f(d['light']):.7g} "
                  f"visibility {f(d['visibility']):.7g} tweak {f(d['tweak']):.7g} -> {predicted:.7g}")
        elif hook == "sun_exposure_commit":
            # Camera-cut frames branch here without applying the sun term. Hooking the preceding store would
            # cover this branch target with MinHook's patch (the store is only four bytes).
            if c.tid not in pending:
                continue
            frame, predicted = pending.pop(c.tid)
            actual = f(R.regs(d["regs"])["xmm"][1])
            checked += 1
            equal = predicted.tobytes() == actual.tobytes() and frame == c.frame
            failed += not equal
            if not equal or frame != c.frame:
                print(f"  MISMATCH frame {c.frame}: predicted {predicted:.9g}, actual {actual:.9g}")
        elif hook == "flare_draw":
            r = R.regs(d["regs"])
            draws += 1
            print(f"frame {c.frame} flare draw type {r['rdx'] & 0xffffffff} "
                  f"intensity {f(r['xmm'][3]):.7g} screen {struct.unpack('<4f', d['light'])} "
                  f"color {d['color'].hex()}")
        elif hook == "flare_prepare":
            flare = d["flare"]
            print(f"frame {c.frame} flare prepare visibility {f(flare, 0x64):.7g} "
                  f"last visible {f(flare, 0x68):.7g} sources {struct.unpack_from('<H', flare, 0x30)[0]}")
        elif hook == "flare_primitive":
            r = R.regs(d["regs"])
            print(f"frame {c.frame} flare primitive {r['rcx'] & 0xffffffff}, {r['rdx'] & 0xffffffff} vertices")
        else:
            vertices += 1
    print(f"sun exposure {checked} checks, {failed} mismatches; {draws} flare draws, {vertices} immediate vertices")
    return bool(failed or pending or not checked)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out")
    ap.add_argument("--shots", default="persp_street_level:1300:EXTRASUNNY,persp_from_south:0800:EXTRASUNNY,"
                                       "persp_street_level:2300:EXTRASUNNY")
    ap.add_argument("--frames", type=int, default=3)
    ap.add_argument("--read")
    ap.add_argument("--passes", default=str(COMPOSITE_PASS))
    ap.add_argument("--fields", default="")
    ap.add_argument("--lens", action="store_true")
    ap.add_argument("--flare", action="store_true", help="record CLensFlare draw inputs and the sun exposure term")
    ap.add_argument("--textures", help="peek JSON: print the recording's quad draws and texture binds")
    a = ap.parse_args()
    if a.read and a.flare:
        sys.exit(read_flare(a.read))
    if a.read and a.textures:
        textures(a.read, a.textures)
        return
    if a.read:
        read(a.read, {int(x) for x in a.passes.split(",")}, tuple(x for x in a.fields.split(",") if x), a.lens)
        return
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    shots = a.shots.split(",")
    unknown = {s.split(":")[0] for s in shots} - L.read_cameras().keys()
    if unknown:
        ap.error("unknown oracle cameras: " + ", ".join(sorted(unknown)))
    with L.game():
        capture(shots, a.frames, out, a.flare)


if __name__ == "__main__":
    main()

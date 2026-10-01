#!/usr/bin/env python3
"""Reads GTA's scene light list and the renderer globals the engine's light and timecycle ports take from the dump,
live, at oracle cameras (engine/tools/cameras.txt) and times. Takes the gta5 lock as engine-render, installs
TrevorSwingRE.asi (gta-re/hook) for `peek`, boots with gta/harness/boot.py, then per shot: weather, freeze, the
clock, the oracle camera (the cut re-takes the light direction under PAUSE_CLOCK); waits; peeks the sky cloud state
(sky_state) and the cloud hat state (hat_state), takes the screenshot, peeks them again. Stops the game, removes the .asi and unlocks in every case.

Per shot (output JSON): timecycle region weights (.data 0x144819f80: GLOBAL, URBAN) and region box count (+0x870),
the CLightSource list of the frame (count .data 0x143d39ecc, array [0x142888638], 0x1c0 bytes each; decoded fields
and raw hex), a two-frame recording of the visible and light entity lists (gta-re/hook/specs/visscan.spec) and of the
full-screen quad draws (quad.spec, engine/tools/quad_rec.py), under data/recordings/gta/<visscan_recording>, the sky dome height 0x1441526a4, the game timer 0x142a7dd30, the LOD light visible list with its lights (see lod_lights), the corona records and LOD scale (see coronas), the
occlusion buffers, viewports and occluder lists (see occlusion), the lights
state at [0x143d39ec0]+0x1000 (+0x1008, +0x100c scale LOD light distances) and the timecycle frame's
light_falloff_mult / lodlight_range_mult ([0x14481c8c0]+0x68c). Once: lights.cutoff defaults 0x143d3ef70, the fade multipliers at
[0x143d39ec0]+0x1410, globals 0x142888668..0x142888688, 0x14481c36c, 0x14481c3a0, 0x1447125b4, and the SSAO technique
0x142886448 (the switch at 0x3473f0: 1 and 10 fn_347c90, 2 fn_348810, 3 fn_348d70, 4..6 fn_349480); the SSDO state
0x142fa61e0 (resolution index, technique, flags, effect index at +0xc), its tunables 0x1428863e0 and the texture and
resource headers of its targets (0x142fa5f10 linear depth, 0x142fa6200 DO result, ...; resource +0x18/+0x1a size).

Usage: gta_lights_peek.py --out data/engine/oracle/lights_peek.json [--shots persp_street_level:2300:EXTRASUNNY,...]
"""
import argparse
import json
import os
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
HARNESS = ROOT / "gta/harness"
OWNER = "engine-render"
ENV = dict(os.environ, GTA_OWNER=OWNER)
sys.path.insert(0, str(HARNESS))
sys.path.insert(0, str(ROOT / "gta-re"))
import ctl  # noqa: E402
import gtactl  # noqa: E402
import gtalock  # noqa: E402

CAMERAS = ROOT / "engine/tools/cameras.txt"
DEFAULT_SHOTS = "persp_street_level:2300:EXTRASUNNY,gta_raycast_overview:2300:EXTRASUNNY,persp_mazebank_close:2300:EXTRASUNNY," \
                "persp_from_south:2300:EXTRASUNNY,persp_street_level:1300:EXTRASUNNY,persp_street_level:2300:RAIN"
LIGHT_SIZE = 0x1c0


IMG = [0]


def peek(expr, n):
    r = ctl.send("peek", expr, str(n), timeout=60)
    _, addr, hexs = r.split()
    return bytes.fromhex(hexs)


def at(addr):
    """Peek expression for an absolute address (the syntax has no bare numbers)."""
    d = addr - IMG[0]
    return f"img+{hex(d)}" if d >= 0 else f"img-{hex(-d)}"


def floats(b):
    return list(struct.unpack(f"<{len(b) // 4}f", b))


def decode_light(b):
    f = floats(b)
    u = struct.unpack(f"<{len(b) // 4}I", b)
    return {"pos": f[0:3], "colour": f[4:7], "dir": f[8:11], "tangent": f[12:15], "type": u[0x18], "flags": hex(u[0x19]),
            "intensity": f[0x1a], "time_flags": hex(u[0x1b]), "radius": f[0x26], "falloff_exp": f[0x27], "plane": f[0x28:0x2c],
            "cos_inner": f[0x2c], "cos_outer": f[0x2d], "fade_bytes": list(b[0xd0:0xd4]), "hex": b.hex()}


def composite_window():
    """QuadTexCoords of the post composite fn_2dd0b0: the source window 0.5 -+ 0.5 s, s a float2 at
    0x142e98100 + 0xe0 * viewport, viewport = [0x143ed60f0 + 4 k] (k = 1 when render flags 0x590 & 6)."""
    vps = struct.unpack("<2i", peek("img+0x3ed60f0", 8))
    return {"viewport": vps, "s": [floats(peek(f"img+{hex(0x2e98100 + v * 0xe0)}", 8)) for v in vps]}


def lod_lights():
    """Both buffers of the LOD light visible list (u16 bucket, u16 light; count .data 0x143d57ec0[b], pairs
    0x143d4bec0 + b * 0x6000) and, per listed bucket of the store [0x1442df960], the CDistantLODLight arrays."""
    render_buf = struct.unpack("<i", peek("img+0x3d4bdd8", 4))[0]
    counts = struct.unpack("<2I", peek("img+0x3d57ec0", 8))
    lists = [list(struct.unpack(f"<{2 * c}H", peek(f"img+{hex(0x3d4bec0 + b * 0x6000)}", 4 * c))) if c else [] for b, c in enumerate(counts)]
    buckets = {}
    for b in sorted({p for l in lists for p in l[0::2]}):
        slot = struct.unpack("<Q", peek_settled(f"[img+0x42df960]+{hex(b * 8)}", 8))[0]
        lod, dist, n = struct.unpack("<QQH", peek(at(slot), 18))
        dh, lh = peek(at(dist), 0x30), peek(at(lod), 0x80)
        num_street, category = struct.unpack_from("<2H", dh, 0x28)
        arr = lambda h, off: struct.unpack_from("<QH", h, off)
        bk = {"slot": hex(slot), "lod": lh.hex(), "dist": dh.hex(), "count": n, "num_street": num_street, "category": category}
        try:
            bk["positions"] = floats(peek(at(arr(dh, 0x8)[0]), 12 * arr(dh, 0x8)[1]))
            bk["rgbi"] = list(struct.unpack(f"<{arr(dh, 0x18)[1]}I", peek(at(arr(dh, 0x18)[0]), 4 * arr(dh, 0x18)[1])))
            bk["falloff"] = floats(peek(at(arr(lh, 0x18)[0]), 4 * arr(lh, 0x18)[1]))
            bk["flags"] = list(struct.unpack(f"<{arr(lh, 0x38)[1]}I", peek(at(arr(lh, 0x38)[0]), 4 * arr(lh, 0x38)[1])))
        except RuntimeError as e:
            bk["error"] = str(e)
        buckets[b] = bk
    return {"render_buffer": render_buf, "counts": counts, "lists": lists, "buckets": buckets,
            "lights_state_1000": floats(peek("[img+0x3d39ec0]+0x1000", 32)),
            "tc_falloff_lodrange": frame(0x68c, 8)}


def coronas():
    """CCoronas (.data 0x1441b4210): the game-side records (count +0xcc00, 0x30 bytes each, fn_b3a850), the render-side
    copy fn_b3b9b0 reads through [0x1442d5c20], the rotation angles 0x1442d5c30/34, the settings block +0xcc18..+0xccc0;
    and the LOD scale object 0x1442e2b60 (fn_c580a0; +0x34 = GET_LODSCALE) with the LOD light scale 0x143d38698."""
    n = struct.unpack("<I", peek("img+0x41c0e10", 4))[0]
    recs = peek("img+0x41b4210", 0x30 * min(n, 0x440)) if n else b""
    rp = struct.unpack("<Q", peek("img+0x42d5c20", 8))[0]
    return {"count": n, "records": recs.hex(), "render_ptr": hex(rp), "render_records": peek(at(rp), 0x30 * 64).hex() if rp else "",
            "angles": floats(peek("img+0x42d5c30", 8)), "settings": floats(peek("img+0x41c0e28", 0xa8)),
            "lodscale": floats(peek("img+0x42e2b60", 0x90)), "lodlight_scale_3d38698": floats(peek("img+0x3d38698", 4))[0]}


def occlusion():
    """The occlusion system [0x142e9ffc8] (fn_2aae50 per frame): its raw block +0x1980..+0x1a00, the raster viewport
    [+0x19c8] (0x70 bytes: position / w, the 128 x 72 composite matrix, fn_1ef9680), the test viewport 0x142ea0100
    (64 x 36, fn_2c0c20 reads its matrix from 0x142e9ffe0 and the bias 0x142ea00a0), the depth pyramid [+0x19a8]
    (0x300 bytes, then 64 x 36 cells of 4 floats, fn_1efabe0) and [+0x19b0] (full resolution, 3 x 0xc000 from +0x9000);
    the box occluder list (count 0x142e9efa0, 0x20-byte entries 0x142e9efb0: array, data, count, map slot) and the
    occlude model list (count 0x142e9f7b8, entries 0x142e9f7c0) with each entry's data (16 / 0x40 bytes per item);
    the flags 0x142e9ef98..99 and 0x14289c098; the box test context 0x143ed9b00 (fn_941c70: 64 x 36 matrix +0, screen
    rect +0xc0, depth +0xf0, depth scale +0x2aa0; fn_1ef9c20 tests LOD lights and scan entities against the pyramid)."""
    occ = struct.unpack("<Q", peek("img+0x2e9ffc8", 8))[0]
    blk = peek(at(occ + 0x1980), 0x80)
    vp, hiz, full = (struct.unpack_from("<Q", blk, o)[0] for o in (0x48, 0x28, 0x30))
    r = {"object": hex(occ), "block_1980": blk.hex(), "raster_viewport": peek(at(vp), 0x70).hex(),
         "test_viewport": peek("img+0x2ea0100", 0x70).hex(), "test_matrix": peek("img+0x2e9ffe0", 0x40).hex(),
         "box_context": peek("img+0x3ed9b00", 0x100).hex(), "box_context_2aa0": peek("img+0x3edc5a0", 0x10).hex(),
         "test_bias": floats(peek("img+0x2ea00a0", 4))[0], "hiz": peek(at(hiz), 0x9300).hex(),
         "flags_2e9ef98": list(peek("img+0x2e9ef98", 2)), "flag_289c098": peek("img+0x289c098", 1)[0]}
    try:
        r["full"] = peek(at(full + 0x9000), 0x24000).hex()
    except RuntimeError as e:
        r["full_error"] = str(e)
    for name, count, entries, item in (("boxes", 0x2e9efa0, 0x2e9efb0, 16), ("models", 0x2e9f7b8, 0x2e9f7c0, 0x40)):
        n = struct.unpack("<i", peek(f"img+{hex(count)}", 4))[0]
        lst = []
        for i in range(n):
            e = peek(f"img+{hex(entries + i * 0x20)}", 0x20)
            _, data, cnt, slot = struct.unpack_from("<QQIi", e)
            lst.append({"entry": e.hex(), "slot": slot, "data": peek(at(data), cnt * item).hex() if cnt else ""})
        r[name] = lst
    return r


def frame_6c0():
    return frame(0x6c0, 0x58)


def peek_settled(expr, n):
    """peek through a pointer that is unreadable for a few frames after a clock change or the first teleport (the
    render timecycle frame [0x14481c8c0], the LOD light store [0x1442df960]): up to 5 s of retries."""
    for _ in range(100):
        try:
            return peek(expr, n)
        except RuntimeError as e:
            if "unreadable" not in str(e):
                raise
            time.sleep(0.05)
    raise RuntimeError(f"{expr} unreadable for 5 s")


def frame_bytes(off, n):
    return peek_settled(f"[img+0x481c8c0]+{hex(off)}", n)


def frame(off, n):
    return floats(frame_bytes(off, n))


def sun_csm():
    """Render frame [0x14481c8c0]: +0x6c0 directional colour, +0x6d0 sun, +0x6e0 moon, +0x6f0 light direction,
    +0x700 intensity, +0x710/0x714 sun/moon weight; cloud_shadow_density/softness/opacity (code index 290..292, +0x488)
    and fog_shadow_amount/falloff/base_height (372..374, +0x5d0). Clock 0x144712880 (h, m, s). CSM object 0x143aa70b0:
    technique setting +0xfb4, buffer index +0x6210, per buffer (index ^ 1) * 0x1610: technique +0x2b94, shared[3]
    source +0x1610; fog shadow copy +0x550..+0x560, cloud texture +0x5c0."""
    csm = 0x3aa70b0
    buf = struct.unpack("<i", peek(f"img+{hex(csm + 0x6210)}", 4))[0]
    off = (buf ^ 1) * 0x1610
    return {"frame_6c0": frame_6c0(), "cloud_shadow": frame(0x488, 12), "fog_shadow": frame(0x5d0, 12),
            "clock": list(struct.unpack("<3i", peek("img+0x4712880", 12))),
            "technique_setting": struct.unpack("<i", peek(f"img+{hex(csm + 0xfb4)}", 4))[0],
            "buffer": buf, "technique": struct.unpack("<i", peek(f"img+{hex(csm + off + 0x2b94)}", 4))[0],
            "shared3": floats(peek(f"img+{hex(csm + off + 0x1610)}", 16)),
            "fog_copy_550": floats(peek(f"img+{hex(csm + 0x550)}", 16)),
            "cloud_texture": hex(struct.unpack("<Q", peek(f"img+{hex(csm + 0x5c0)}", 8))[0]),
            "sprite_vp": sprite_vp()}


def sky_state():
    """sky_system_locals table (sky object 0x14415e680 + 0x60): +0x450 noisePhase, +0x490 speedConstants, +0x4c8 the
    cloud time t (float of the render frame's double +0x728), +0x580 lunarCycle; raw floats of +0x440..+0x5c0. Render
    frame [0x14481c8c0] +0x720..+0x730 (+0x724 lunar override, +0x728 the time double). table_000_620: the whole table
    as floats (the uploaded sky constants, for comparison with lighting.cpp)."""
    table = 0x415e6e0
    raw = floats(peek(f"img+{hex(table)}", 0x620))
    fr = frame_bytes(0x720, 0x10)
    return {"noisePhase": raw[0x450 // 4:][:4], "speedConstants": raw[0x490 // 4:][:4],
            "time": raw[0x4c8 // 4], "lunarCycle": raw[0x580 // 4:][:4], "table_000_620": raw,
            "frame_724": struct.unpack("<f", fr[4:8])[0], "frame_728": struct.unpack("<d", fr[8:16])[0]}


def hat_state():
    """Cloud hats (fn_b28320 draws every frag through fn_b28e90): the manager [0x1442d5a48] (frags +0x28, count u16
    +0x30; +0x10 camera position scaler, +0x20 altitude scroll scaler, +0x7c0 camera position per buffer), each frag
    (0x1d0 bytes; layers +0x80, count u16 +0x88, 0x90 bytes each) and the hat settings 0x1442d56e0 (two 0xd0 buffers,
    the render side is 1 - [0x1442d5880]). Raw bytes, decoded offline."""
    mgr = struct.unpack("<Q", peek("img+0x42d5a48", 8))[0]
    m = peek(at(mgr), 0x800)
    fp, nf = struct.unpack_from("<QH", m, 0x28)
    frags = []
    for i in range(nf):
        f = peek(at(fp + i * 0x1d0), 0x1d0)
        lp, nl = struct.unpack_from("<QH", f, 0x80)
        frags.append({"frag": f.hex(), "layers": peek(at(lp), nl * 0x90).hex() if nl else ""})
    return {"buffer": struct.unpack("<i", peek("img+0x42d5880", 4))[0], "manager": m.hex(), "frags": frags,
            "settings": peek("img+0x42d56e0", 0x1a0).hex()}


def sprite_vp():
    """fn_b405d0 inputs: viewport index 0x143ed60f4; per viewport (0x460 bytes) 0x142e978d8 (tested against
    distantlights.sizeDistStart) and 0x142e97be8 (GeneralParams1.x numerator); timer 0x142e97268 (twinkle phase);
    the viewport block from 0x142e97800 for naming the fields."""
    vp = struct.unpack("<i", peek("img+0x3ed60f4", 4))[0]
    return {"index": vp, "v_978d8": floats(peek(f"img+{hex(0x2e978d8 + vp * 0x460)}", 4))[0],
            "v_97be8": floats(peek(f"img+{hex(0x2e97be8 + vp * 0x460)}", 4))[0],
            "timer_97268": struct.unpack("<I", peek("img+0x2e97268", 4))[0],
            "block_97800": floats(peek(f"img+{hex(0x2e97800 + vp * 0x460)}", 0x460))}


def read_cameras():
    cams = {}
    for line in CAMERAS.read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        p = line.split()
        cams[p[0]] = {"eye": [float(v) for v in p[1:4]], "target": [float(v) for v in p[4:7]], "vfov": float(p[7])}
    return cams


def session(shots, out):
    cams = read_cameras()
    send, parse = gtactl.send, gtactl.parse
    send("swing 0")
    send("hud 0")
    send("god 1")
    send("freeze 1")
    record = {"globals": {}, "shots": []}
    g = record["globals"]
    g["cutoff_3d3ef70"] = floats(peek("img+0x3d3ef70", 16))
    g["fade_mult_heap_1410"] = floats(peek("[img+0x3d39ec0]+0x1410", 16))
    g["g_2888668"] = floats(peek("img+0x2888668", 36))
    g["g_481c36c"] = floats(peek("img+0x481c36c", 4))
    g["g_481c3a0"] = floats(peek("img+0x481c3a0", 16))
    g["lightning_47125b4"] = floats(peek("img+0x47125b4", 4))
    g["ssao_technique_2886448"] = struct.unpack("<i", peek("img+0x2886448", 4))[0]
    g["ssdo_state_2fa61e0"] = peek("img+0x2fa61e0", 0xd8).hex()
    g["ssdo_tunables_28863e0"] = floats(peek("img+0x28863e0", 0x68))
    g["ssdo_targets"] = {hex(a): {"tex": peek(f"[img+{hex(a)}]", 0x20).hex(), "res": peek(f"[[img+{hex(a)}]+8]", 0x20).hex()}
                         for a in (0x2fa5f10, 0x2fa6200, 0x2fa6210, 0x2fa6240, 0x2fa6250)}
    weather = None
    for s in shots:
        name, hhmm, w = s.split(":")
        cam = cams[name]
        if w != weather:
            send(f"weather {w}")
            time.sleep(20)
            weather = w
        e, t = cam["eye"], cam["target"]
        clock = parse(send(f"time {int(hhmm[:2])} {int(hhmm[2:])} 0 freeze"))["clock"]
        r = gtactl.send(f"oracle_cam look {e[0]} {e[1]} {e[2]} {t[0]} {t[1]} {t[2]} {cam['vfov']}", 60)
        track = []
        for dt in (0.1, 0.9, 3.0):
            time.sleep(dt)
            track.append(frame_6c0())
        sky_before, hats_before = sky_state(), hat_state()
        subprocess.run([str(HARNESS / "gta.sh"), "shot", str(out.with_name(f"{out.stem}_{name}_{hhmm}_{w}.png"))], check=True, env=ENV)
        sky_after, hats_after = sky_state(), hat_state()
        vis_rec = f"visscan_{time.strftime('%m%d%H%M')}_{name}_{hhmm}_{w}"
        ctl.send("rec_start", vis_rec)
        ctl.send("wait_frames", "2")
        ctl.send("rec_stop")
        n = struct.unpack("<i", peek("img+0x3d39ecc", 4))[0]
        lights = []
        for i in range(0, n, 16):
            k = min(16, n - i)
            b = peek(f"[img+0x2888638]+{hex(i * LIGHT_SIZE)}", k * LIGHT_SIZE)
            lights += [decode_light(b[j * LIGHT_SIZE:(j + 1) * LIGHT_SIZE]) for j in range(k)]
        shot = {"camera": name, "time": hhmm, "weather": w, "clock": clock, "oracle_cam": r, "visscan_recording": vis_rec,
                "region_weights": floats(peek("img+0x4819f80", 8)), "region_boxes": struct.unpack("<i", peek("img+0x4819f80+0x870", 4))[0],
                "timer_ms": struct.unpack("<I", peek("img+0x2a7dd30", 4))[0], "light_count": n, "lights": lights,
                "horizon_level_41526a4": floats(peek("img+0x41526a4", 4))[0], "composite_window": composite_window(),
                "lod_lights": lod_lights(), "coronas": coronas(), "occlusion": occlusion(), "sun": sun_csm(), "sun_track_0.1_1_4s": track,
                "sky_before_shot": sky_before, "sky_after_shot": sky_after,
                "hats_before_shot": hats_before, "hats_after_shot": hats_after}
        print(f"{s}: {n} lights, lod lights {shot['lod_lights']['counts']}, coronas {shot['coronas']['count']}, "
              f"lod scale {shot['coronas']['lodscale'][0xd]}, composite {shot['composite_window']}, region {shot['region_weights']}, "
              f"boxes {shot['region_boxes']}, occluder maps {len(shot['occlusion']['boxes'])} box / "
              f"{len(shot['occlusion']['models'])} model", flush=True)
        record["shots"].append(shot)
        out.write_text(json.dumps(record, indent=1))
    send("oracle_cam off")
    send("freeze 0")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--shots", default=DEFAULT_SHOTS)
    a = ap.parse_args()
    out = Path(a.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    while subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "lock", OWNER]).returncode != 0:
        time.sleep(10)
    try:
        subprocess.run(["make", "-s", "-C", str(ROOT / "gta-re/hook"), "install"], check=True)
        for f in ("in.txt", "out.txt"):
            (ctl.CTL / f).unlink(missing_ok=True)
        subprocess.run([sys.executable, str(HARNESS / "boot.py")], check=True, cwd=HARNESS, env=ENV)
        for _ in range(600):
            if (ctl.CTL / "out.txt").exists():
                break
            time.sleep(0.5)
        base = ctl.send("base", timeout=60)
        print("TrevorSwingRE:", base, flush=True)
        IMG[0] = int(base.split()[1], 16)
        for spec in ("frame", "visscan", "quad"):
            ctl.send("load", str(ROOT / f"gta-re/hook/specs/{spec}.spec"))
        session(a.shots.split(","), out)
    finally:
        subprocess.run([str(HARNESS / "gta.sh"), "stop"], env=ENV)
        for f in ("TrevorSwingRE.asi", "TrevorSwingRE.ini"):
            (gtalock.GAME / f).unlink(missing_ok=True)
        subprocess.run([sys.executable, str(HARNESS / "gtalock.py"), "unlock"], env=ENV)


if __name__ == "__main__":
    main()

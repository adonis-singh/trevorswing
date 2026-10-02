"""Sky cloud oracle: the shots of a gta_lights_peek.py session rendered with GTA's own cloud state, then diffed.

For every shot of the peek JSON: the camera GTA reports it rendered (the oracle_cam reply), the sky noisePhase peeked
around the screenshot (sky_state, the mean of before and after the shot) passed to tse_render_views --sky, the cloud hat state (hat_state, when peeked; render buffer side, floats the mean of before and
after) passed as --hats (frags and layer alphas; the engine computes the settings, which tse_hat_settings compares
with GTA's into <out>/hat_settings.txt), and render_diff over the pair. Also compares GTA's whole sky table (table_000_620) with the
engine's sky_system_locals from tse_tc_dump for the same weather, time and region: every engine vector is looked up
in the table and reported with the offset of its best match and the largest difference there.

GTA's clock date is not in the peek: <days> (days since 2000-01-01, passed to tse_render_views --days) is checked for
every shot before rendering against GTA's sky timer (sky_state time, timecycle +0x2488 = days + time of day / 24) and
the moon direction GTA used (render timecycle frame +0x6e0, sun.frame_6c0[8:11]).

Writes <out>/cameras.txt, <out>/sky.txt, <out>/hats.txt, <out>/settings.txt, <out>/hat_settings.txt, <out>/renders/,
<out>/diff/ (summary.md) and <out>/constants.txt.

Usage: data/venv/bin/python engine/tools/cloud_oracle.py <peek.json> <out_dir> <days>
"""
import json
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "engine/tools"))
from oracle import forward  # noqa: E402

RENDER = ROOT / "build/engine-render/engine/tse_render_views"
TCDUMP = ROOT / "build/engine-render/engine/tse_tc_dump"
HATSET = ROOT / "build/engine-render/engine/tse_hat_settings"
CACHE = ROOT / "data/engine/cache"
SKY_KEYS = ["sunColor", "moonColor", "cloudBaseMinusMidColour", "cloudMidColour", "cloudShadowMinusBaseColourTimesShadowStrength",
            "cloudDetailConstants", "cloudConstants1", "cloudConstants2", "cloudConstants3", "smallCloudConstants",
            "smallCloudColorHdr", "effectsConstants", "noiseParams0", "azimuthEastColor", "azimuthWestColor", "zenithColor",
            "zenithConstants", "sunColorHdr", "sunConstants"]


def parse(reply):
    return dict(kv.split("=", 1) for kv in reply.split() if "=" in kv)


def hat_fields(h):
    """fn_b28e90's run-time inputs on the render side (1 - buffer): settings (52 floats), per frag active (+0x9a),
    angle (+0x150, 3 floats), uv offsets (+0x170, 3 vec2 at a 16 byte stride), per layer alpha (+0x84; 0 unless
    enabled, +0x78)."""
    rb = 1 - h["buffer"]
    st = bytes.fromhex(h["settings"])
    settings = list(struct.unpack_from("<52f", st, rb * 0xd0))
    frags, alphas = [], []
    for fr in h["frags"]:
        f, ls = bytes.fromhex(fr["frag"]), bytes.fromhex(fr["layers"])
        angle = list(struct.unpack_from("<3f", f, 0x150 + rb * 0x10))
        uv = [v for i in range(3) for v in struct.unpack_from("<2f", f, 0x170 + rb * 0x30 + i * 0x10)]
        frags.append((f[0x9a + rb], angle, uv))
        for o in range(0, len(ls), 0x90):
            alphas.append(struct.unpack_from("<f", ls, o + 0x84 + rb * 4)[0] if ls[o + 0x78 + rb] else 0.0)
    return settings, frags, alphas


def hat_lines(name, tag, before, after):
    """(hats.txt line for tse_render_views, settings.txt line for tse_hat_settings)"""
    sb, fb, ab = hat_fields(before)
    sa, fa, aa = hat_fields(after)
    mean = lambda x, y: [(p + q) / 2 for p, q in zip(x, y)]
    out = [name, tag, str(len(fb))]
    for (act, ang, uv), (_, ang2, uv2) in zip(fb, fa):
        out += [str(act)] + [f"{v:.7g}" for v in mean(ang, ang2) + mean(uv, uv2)]
    out += [str(len(ab))] + [f"{v:.7g}" for v in mean(ab, aa)]
    return " ".join(out), " ".join([name, tag] + [f"{v:.7g}" for v in mean(sb, sa)])


def main():
    peek, out, days = Path(sys.argv[1]), Path(sys.argv[2]), int(sys.argv[3])
    rec = json.loads(peek.read_text())
    dumps = []
    for s in rec["shots"]:
        h, m = int(s["time"][:2]), int(s["time"][2:])
        r = subprocess.run([str(TCDUMP), str(CACHE)], input=f"{s['weather']} {h} {m} 0 {s['region_weights'][1]} - 0 100000 100000 0 {days} 0\n",
                           capture_output=True, text=True, check=True)
        dumps.append(json.loads(r.stdout.splitlines()[0]))
        dt = abs(days + (h + m / 60) / 24 - s["sky_before_shot"]["time"])
        if dt > 1e-3:
            sys.exit(f"{s['camera']} {s['time']} {s['weather']}: GTA's sky timer {s['sky_before_shot']['time']} is not days {days} + time of day")
        d = max(abs(a - b) for a, b in zip(dumps[-1]["sun_moon"]["moon_dir"], s["sun"]["frame_6c0"][8:11]))
        if d > 1e-4:
            sys.exit(f"{s['camera']} {s['time']} {s['weather']}: moon direction differs from GTA's by {d:.3g} with days {days}")
    out.mkdir(parents=True, exist_ok=True)
    cams, sky, hats, settings, manifest, conds = {}, [], [], [], [], {}
    for s in rec["shots"]:
        rc = parse(s["oracle_cam"])
        e = [float(v) for v in rc["coord"].split(",")]
        f = forward([float(v) for v in rc["rot"].split(",")])
        t = [e[i] + 100 * f[i] for i in range(3)]
        cams.setdefault(s["camera"], f"{s['camera']} {e[0]:.4f} {e[1]:.4f} {e[2]:.4f} {t[0]:.4f} {t[1]:.4f} {t[2]:.4f} {float(rc['fov']):.4f} 1920 1080")
        tag = f"{s['time']}_{s['weather']}"
        b, a = s["sky_before_shot"], s["sky_after_shot"]
        px, py = ((b["noisePhase"][i] + a["noisePhase"][i]) / 2 for i in range(2))
        sky.append(f"{s['camera']} {tag} {px:.6f} {py:.6f}")
        if "hats_before_shot" in s:
            h, st = hat_lines(s["camera"], tag, s["hats_before_shot"], s["hats_after_shot"])
            hats.append(h), settings.append(st)
        conds.setdefault(s["camera"], []).append(tag)
        ref = peek.with_name(f"{peek.stem}_{s['camera']}_{s['time']}_{s['weather']}.png")
        manifest.append({"name": f"{s['camera']}__{tag}", "reference": str(ref), "engine": str(out / "renders" / s["camera"] / f"{tag}.png"),
                         "camera": s["camera"], "time": s["time"], "weather": s["weather"]})
    (out / "cameras.txt").write_text("\n".join(cams.values()) + "\n")
    (out / "sky.txt").write_text("\n".join(sky) + "\n")
    hatArgs = []
    if hats:
        (out / "hats.txt").write_text("\n".join(hats) + "\n")
        (out / "settings.txt").write_text("\n".join(settings) + "\n")
        hatArgs = ["--hats", str(out / "hats.txt")]
        r = subprocess.run([str(HATSET), str(CACHE), str(out / "cameras.txt"), str(days), str(out / "settings.txt")],
                           cwd=ROOT, capture_output=True, text=True)
        (out / "hat_settings.txt").write_text(r.stdout)
        print(r.stdout)
    for cam in sorted(cams):
        subprocess.run([str(RENDER), "--days", str(days), "--sky", str(out / "sky.txt")] + hatArgs + [str(CACHE), "data/engine/ipl_active.txt", str(out / "cameras.txt"),
                        str(out / "renders"), ",".join(sorted(set(conds[cam]))), cam], cwd=ROOT, check=True)
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1))
    subprocess.run([sys.executable, str(ROOT / "engine/tools/render_diff.py"), "batch", str(out / "manifest.json"), str(out / "diff")], check=True)

    lines = []
    for s, dump in zip(rec["shots"], dumps):
        urban = s["region_weights"][1]
        eng = dump["sky_system_locals"]
        table = s["sky_before_shot"]["table_000_620"]
        lines.append(f"{s['camera']} {s['time']} {s['weather']} urban {urban:.3f}")
        for k in SKY_KEYS:
            v = eng[k] if isinstance(eng[k], list) else [eng[k]]
            best = min(range(len(table) - len(v) + 1), key=lambda o: max(abs(table[o + i] - v[i]) for i in range(len(v))))
            d = max(abs(table[best + i] - v[i]) for i in range(len(v)))
            lines.append(f"  {k:48s} +{best * 4:#05x} max|d| {d:.3g}  engine {[round(x, 5) for x in v]}  gta {[round(x, 5) for x in table[best:best + len(v)]]}")
    (out / "constants.txt").write_text("\n".join(lines) + "\n")
    print((out / "constants.txt").read_text())


if __name__ == "__main__":
    main()

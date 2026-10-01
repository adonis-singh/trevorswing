"""Reference implementation of GTA V Enhanced's timecycle -> shader constant path.

Spec with function RVAs and instruction addresses: docs/engine/LIGHTING_CONSTANTS.md.
Usage: volumes/.venv/bin/python engine/tools/tc_constants.py <weather> <HH[:MM[:SS]]> [--region GLOBAL|URBAN]
       [--next-weather NAME --weather-blend F] [--mod name:strength ...] [--box-mod name:strength ...]
       [--date YYYY-MM-DD] [--cam-z Z] [--low-sun] [--exposure EV]
Prints JSON. All arithmetic is float32 in the order the game performs it.
"""
import argparse
import datetime
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import tsc  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
EXE = ROOT / "data" / "gta-re" / "GTA5_Enhanced.dump.exe"
IMAGE_BASE = 0x140000000
TCVAR_TABLE = 0x293E7A0  # 32-byte entries: +8 name ptr, +0x10 default, +0x1c modifier blend type
NUM_VARS = 0x1AD
KF_FLOATS = 432  # keyframe row padded to a multiple of 8 (fn_cf41d0)

f32 = np.float32
PI = f32(3.1415927)
HALF_PI = f32(1.5707964)
THREE_HALF_PI = f32(4.712389)
DEG2RAD = f32(0.017453292)


class Pe:
    def __init__(self, path):
        self.raw = path.read_bytes()
        lfanew = struct.unpack_from("<I", self.raw, 0x3C)[0]
        nsec = struct.unpack_from("<H", self.raw, lfanew + 6)[0]
        opt = struct.unpack_from("<H", self.raw, lfanew + 20)[0]
        self.secs = []
        for i in range(nsec):
            vs, va, rs, rp = struct.unpack_from("<IIII", self.raw, lfanew + 24 + opt + 40 * i + 8)
            self.secs.append((va, max(vs, rs), rp))

    def off(self, rva):
        for va, size, rp in self.secs:
            if va <= rva < va + size:
                return rp + rva - va
        raise KeyError(hex(rva))

    def bytes(self, rva, n):
        o = self.off(rva)
        return self.raw[o:o + n]

    def cstr(self, rva):
        o = self.off(rva)
        return self.raw[o:self.raw.index(b"\0", o)].decode()


def exe_vars():
    pe = Pe(EXE)
    out = []
    for i in range(NUM_VARS):
        e = pe.bytes(TCVAR_TABLE + 32 * i, 32)
        idx, = struct.unpack_from("<I", e, 0)
        assert idx == i, (i, idx)
        name = pe.cstr(struct.unpack_from("<Q", e, 8)[0] - IMAGE_BASE)
        default, = struct.unpack_from("<f", e, 0x10)
        blend, = struct.unpack_from("<I", e, 0x1C)
        out.append((name, f32(default), blend))
    return out


# float16 storage (fn_cf4480 scalar path for XML values, fn_118f00 SIMD path for table defaults; both truncate)
def f16_encode(x, small_limit):
    b = int(np.array(x, dtype=np.float32).view(np.uint32))
    a = b & 0x7FFFFFFF
    if a >= 0x48000000:
        mag = 0x7FFF
    elif a >= small_limit:
        mag = ((b + 0x08000000) >> 13) & 0x7FFF
    else:
        mag = 0
    return ((b >> 16) & 0x8000) | mag


def f16_decode(h):  # fn_118be0
    hs = h - 0x10000 if h & 0x8000 else h
    lo = (h << 13) & 0xFFFF
    hi = ((hs >> 3) & 0x8FFF) + (0x3800 if h & 0x7FFF else 0)
    return np.array((hi << 16) | lo, dtype=np.uint32).view(np.float32)[()]


def norm3(v):
    v = np.asarray(v, dtype=np.float32)
    d = f32(f32(v[0] * v[0]) + f32(v[1] * v[1])) + f32(v[2] * v[2])
    return (v * f32(1.0 / math.sqrt(float(d)))).astype(np.float32)


def lerp(a, b, t):  # (b - a) * t + a, the game's operand order
    return ((np.asarray(b, np.float32) - np.asarray(a, np.float32)) * f32(t) + np.asarray(a, np.float32)).astype(np.float32)


def clamp01(x):
    return f32(0.0) if x < 0 else min(f32(1.0), f32(x))


def sinf(x):
    return f32(math.sin(float(x)))


def cosf(x):
    return f32(math.cos(float(x)))


class Timecycle:
    def __init__(self):
        self.vars = exe_vars()
        self.index = {n: i for i, (n, _, _) in enumerate(self.vars)}
        c = tsc.load("timecycle")
        self.c = c
        self.samples = [(f32(s["hour"]), f32(s["duration"])) for s in c["samples"]]
        self.regions = [c.s(r["name"]) for r in c["regions"]]
        assert self.regions == ["GLOBAL", "URBAN"], self.regions
        file_vars = [c.s(v["name"]) for v in c["tcvars"]]
        self.weathers = {c.s(w["name"]).upper(): w for w in c["weathers"]}
        self.mods = {c.s(m["name"]).lower(): m for m in c["mods"]}
        self.visual = {c.s(v["key"]): c["visualvalues"]["v"][v["valueStart"]:v["valueStart"] + v["valueCount"]] for v in c["visual"]}
        self.timexml = {c.s(k["key"]): c.s(k["value"]) for k in c["xmlkv"] if c.s(k["key"]).startswith("time.xml:")}
        self.file_to_code = np.array([self.index.get(n, -1) for n in file_vars])
        self.values = c["tcvalues"]["v"]
        self.nfile = len(file_vars)

    def keyframes(self, weather):
        """float16 keyframe table [region][sample][KF_FLOATS] as stored by fn_cf41d0 + fn_cf4480."""
        w = self.weathers[weather.upper()]
        ns = len(self.samples)
        default = np.array([f16_encode(d, 0x38000000) for _, d, _ in self.vars] + [0] * (KF_FLOATS - NUM_VARS), dtype=np.uint16)
        kf = np.tile(default, (len(self.regions), ns, 1))
        vals = self.values[w["valueStart"]:w["valueStart"] + len(self.regions) * self.nfile * ns].reshape(len(self.regions), self.nfile, ns)
        for r in range(len(self.regions)):
            for fi, ci in enumerate(self.file_to_code):
                if ci < 0 or np.isnan(vals[r, fi, 0]):
                    continue
                for s in range(ns):
                    kf[r, s, ci] = f16_encode(vals[r, fi, s], 0x38000001)
        return np.vectorize(f16_decode, otypes=[np.float32])(kf)

    def sample_pair(self, h, m, s):  # fn_cf60f0
        n = len(self.samples)
        t = f32(f32(f32(f32(s) / f32(3600.0)) + f32(h)) + f32(f32(m) / f32(60.0)))
        t = min(t, f32(23.999))
        a = [f32(self.samples[-1][0] + f32(-24.0))] + [x for x, _ in self.samples] + [f32(self.samples[0][0] + f32(24.0))]
        dur = [self.samples[-1][1]] + [d for _, d in self.samples] + [self.samples[0][1]]
        j = n + 1
        while t < a[j]:
            j -= 1
        sa = n - 1 if j == 0 else j - 1
        sb = 0 if j == n else j
        start = f32(a[j] + dur[j])
        return sa, sb, clamp01(f32(f32(t - start) / f32(a[j + 1] - start)))

    def blend(self, weather, next_weather, wblend, h, m, s, urban):  # fn_1c26c00, fn_cf4910, fn_cf4a00, fn_cf4870
        sa, sb, tt = self.sample_pair(h, m, s)
        k1 = self.keyframes(weather)
        k2 = self.keyframes(next_weather)

        def region(r):
            if weather.upper() == next_weather.upper():
                return lerp(k1[r, sa], k1[r, sb], tt)
            return lerp(lerp(k1[r, sa], k2[r, sa], wblend), lerp(k1[r, sb], k2[r, sb], wblend), tt)
        if urban == 1.0:
            return region(1)
        out = region(0)
        if urban > 0.0:
            out = lerp(out, region(1), urban)
        return out

    def apply_mod(self, kf, name, strength):  # fn_cf88c0
        m = self.mods[name.lower()]
        st = f32(strength)
        if not st > 0:
            return
        inv = f32(f32(1.0) - st)
        for e in self.c["modvalues"][m["valueStart"]:m["valueStart"] + m["valueCount"]]:
            i = self.index[self.c.s(e["var"])]
            v1, v2 = f32(e["v1"]), f32(e["v2"])
            x = kf[i]
            blend = self.vars[i][2]
            if blend == 1:
                kf[i] = f32(x * inv) + f32(v1 * st)
            elif blend == 2:
                w = f32(v2 * st)
                kf[i] = f32(f32(f32(1.0) - w) * x) + f32(w * v1)
            elif blend == 3:
                if x < v1:
                    kf[i] = f32(inv * x) + f32(v1 * st)
                if x > v2:
                    kf[i] = f32(x * inv) + f32(v2 * st)
            elif blend == 4:
                kf[i] = max(f32(x * inv), f32(v1 * st))

    def vis(self, key):
        v = self.visual[key]
        assert len(v) == 1, key
        return f32(v[0])


def sun_moon(tc, kf, h, m, s, days, low_sun):
    """fn_1c28510 -> fn_1c2b4a0. Returns sun dir (this+0x2430), moon dir (+0x2440), light dir (+0x2450 = F+0x6f0),
    light intensity (+0x2460 = F+0x700), sun weight (+0x2470), moon weight (+0x2474)."""
    K = tc.index
    sun_roll = f32(f32(float(tc.timexml["time.xml:/suninfo[0]@sun_roll"])) * DEG2RAD)
    sun_yaw = f32(f32(float(tc.timexml["time.xml:/suninfo[0]@sun_yaw"])) * DEG2RAD)
    moon_roll = f32(f32(float(tc.timexml["time.xml:/mooninfo[0]@moon_roll"])) * DEG2RAD)
    wob_freq = f32(float(tc.timexml["time.xml:/mooninfo[0]@moon_wobble_freq"]))
    wob_amp = f32(float(tc.timexml["time.xml:/mooninfo[0]@moon_wobble_amp"]))
    wob_off = f32(float(tc.timexml["time.xml:/mooninfo[0]@moon_wobble_offset"]))
    moon_dim = tc.vis("misc.MoonDimMult")
    t = f32(f32(f32(f32(f32(f32(s) / f32(3600.0)) + f32(h)) + f32(f32(m) / f32(60.0))) / f32(24.0)) * f32(24.0))

    if t < 6:
        alpha = f32(f32(t / f32(6.0)) * HALF_PI)
    elif t < 20:
        alpha = f32(f32(f32(f32(t + f32(-6.0)) / f32(14.0)) * PI) + HALF_PI)
    else:
        alpha = f32(f32(f32(f32(t + f32(-20.0)) * f32(0.25)) * HALF_PI) + THREE_HALF_PI)
    axis_s = np.array([0, cosf(sun_roll), sinf(sun_roll)], np.float32)
    moon_ax = f32(moon_roll + sun_roll)
    axis_m = np.array([0, cosf(moon_ax), sinf(moon_ax)], np.float32)

    theta = f32(f32(f32((math.fmod(days, 55.0) + -27.0) / 27.0) * PI) + alpha)
    moon0 = np.array([sinf(theta), 0, 0], np.float32) - cosf(theta) * axis_m
    f27 = f32(math.fmod(days, 27.0))
    wob = f32(f32(sinf(f32(f32(f32(f27 + f27) * PI) * wob_freq)) * wob_amp) + wob_off)
    cross = np.array([0, -axis_m[2], axis_m[1]], np.float32)
    moon = norm3(wob * cross + moon0)

    sun = norm3(np.array([sinf(alpha), 0, 0], np.float32) - cosf(alpha) * axis_s)
    cy, sy = cosf(sun_yaw), sinf(sun_yaw)
    sun_rot = np.array([f32(cy * sun[0]) + f32(-sy * sun[1]), f32(cy * sun[1]) + f32(sy * sun[0]), sun[2]], np.float32)

    override = kf[K["light_direction_override"]]
    ov_sun = f32(kf[K["light_direction_override_overrides_sun"]] * override)
    sun_ov = kf[[K["sun_direction_x"], K["sun_direction_y"], K["sun_direction_z"]]]
    moon_ov = kf[[K["moon_direction_x"], K["moon_direction_y"], K["moon_direction_z"]]]
    sun_dir = norm3(lerp(sun_rot, sun_ov, ov_sun))
    moon_dir = norm3(lerp(moon, moon_ov, ov_sun))

    if t > 20:
        x = f32(f32(t + f32(-21.5)) * f32(4.0))
        sun_w = f32(1.0) if x < 0 else f32(f32(1.0) - min(f32(1.0), x))
        moon_w = clamp01(f32(f32(f32(t + f32(-21.5)) + f32(-0.25)) * f32(4.0)))
    elif t < 6:
        x = f32(f32(t + f32(-4.5)) * f32(4.0))
        sun_w = clamp01(f32(f32(f32(t + f32(-4.5)) + f32(-0.25)) * f32(4.0)))
        moon_w = f32(1.0) if x < 0 else f32(f32(1.0) - min(f32(1.0), x))
    else:
        sun_w, moon_w = f32(1.0), f32(0.0)
    moon_w = f32(clamp01(f32(moon_dir[2] / f32(0.1))) * moon_w)

    total = f32(f32(sun_w * f32(100.0)) + moon_w)
    if total > f32(1.1920929e-07):
        ws = f32(f32(sun_w * f32(100.0)) / total)
        wm = f32(moon_w / total)
        base = (moon * wm + sun_rot * ws).astype(np.float32)
        over = (moon_ov * wm + sun_ov * ws).astype(np.float32)
        light = norm3(lerp(base, over, override))
    else:
        light = np.zeros(3, np.float32)
    inten = max(sun_w, moon_w)
    phase = f32(f27 / f32(26.0))
    tri = f32(abs(f32(phase + f32(-0.5))) + abs(f32(phase + f32(-0.5))))
    inten = f32(f32(f32(f32(moon_dim * inten) - inten) * tri) * moon_w) + inten
    light[2] = max(f32(0.03) if low_sun else f32(0.33), light[2])
    light = norm3(light)
    return dict(sun_dir=sun_dir, moon_dir=moon_dir, light_dir=light, light_intensity=inten, sun_weight=sun_w,
                moon_weight=moon_w, sun_angle=alpha, moon_angle=theta, moon_wobble=wob, moon_phase=phase)


def visual_multipliers(tc, kf, cam_z):  # fn_1c28fd0
    K = tc.index
    hs, he = tc.vis("misc.Multiplier.heightStart"), tc.vis("misc.Multiplier.heightEnd")
    hf = clamp01(f32(f32(cam_z - hs) * f32(f32(1.0) / f32(he - hs))))
    kf[K["fog_near_col_a"]] = f32(f32(f32(tc.vis("misc.Multiplier.nearFogMultiplier") + f32(-1.0)) * hf) + f32(1.0)) * kf[K["fog_near_col_a"]]
    kf[K["far_clip"]] = f32(f32(f32(tc.vis("misc.Multiplier.farClipMultiplier") + f32(-1.0)) * hf) + f32(1.0)) * kf[K["far_clip"]]
    dof = tc.vis("misc.DOFBlurMultiplier.HD")
    kf[K["dof_blur_mid"]] = f32(f32(dof * kf[K["dof_blur_mid"]]) * tc.vis("misc.CrossPMultiplier.MidBlur"))
    kf[K["dof_blur_far"]] = f32(f32(dof * kf[K["dof_blur_far"]]) * tc.vis("misc.CrossPMultiplier.Farblur"))
    kf[K["light_ped_rim_mult"]] = f32(tc.vis("misc.CrossPMultiplier.RimLight") * kf[K["light_ped_rim_mult"]])
    kf[K["sky_hdr"]] = f32(tc.vis("misc.CrossPMultiplier.SkyMultiplier") * kf[K["sky_hdr"]])
    kf[K["postfx_desaturation"]] = f32(tc.vis("misc.CrossPMultiplier.Desaturation") * kf[K["postfx_desaturation"]])


def v4(*xs):
    return [float(f32(x)) for x in xs]


def lighting(tc, kf, sm):
    """fn_3f3510 (ambient struct + sun light), fn_3fd790 (lighting_globals ambients), fn_3fe660 (gDirectional*),
    fn_3820e0 (deferredLightParams)."""
    k = lambda n: kf[tc.index[n]]  # noqa: E731
    v = sm["light_dir"]
    I = sm["light_intensity"]
    nat_down = k("light_natural_amb_down_intensity")
    nat_up = f32(k("light_natural_amb_up_intensity") * k("light_natural_amb_up_intensity_mult"))
    wrap = k("light_amb_down_wrap")
    bounce = k("light_directional_amb_bounce_enabled")
    d = np.array([v[0], v[1], f32(v[2] + f32(f32(f32(-2.0) * v[2]) * bounce))], np.float32)
    col = np.array([k("light_dir_col_r"), k("light_dir_col_g"), k("light_dir_col_b")], np.float32)
    dir_i = f32(k("light_dir_mult") * I)
    if dir_i < f32(1e-6) or bool(np.all(col < f32(1e-6))):
        dir_i = f32(0.0)
    amb_i = f32(f32(k("light_directional_amb_intensity") * k("light_directional_amb_intensity_mult")) * I)

    def rgb(prefix, s):
        return [f32(s * k(prefix + c)) for c in ("_r", "_g", "_b")]
    lg = {
        "gDirectionalLight": v4(-v[0], -v[1], -v[2], k("reflection_tweak_directional")),
        "gDirectionalColour": v4(*(col * dir_i), 0.0),
        "gLightNaturalAmbient0": v4(*rgb("light_natural_amb_down_col", nat_down), wrap),
        "gLightNaturalAmbient1": v4(*rgb("light_natural_amb_up_col", nat_up), f32(f32(1.0) / f32(f32(1.0) + wrap))),
        "gLightArtificialIntAmbient0": v4(*rgb("light_artificial_int_down_col", k("light_artificial_int_down_intensity")), k("light_natural_push")),
        "gLightArtificialIntAmbient1": v4(*rgb("light_artificial_int_up_col", k("light_artificial_int_up_intensity")), d[0]),
        "gLightArtificialExtAmbient0": v4(*rgb("light_artificial_ext_down_col", k("light_artificial_ext_down_intensity")), d[1]),
        "gLightArtificialExtAmbient1": v4(*rgb("light_artificial_ext_up_col", k("light_artificial_ext_up_intensity")), d[2]),
        "gDirectionalAmbientColour": v4(*rgb("light_directional_amb_col", amb_i), k("light_ambient_bake_ramp")),
    }
    ll = {
        "deferredLightParams[1]": v4(-v[0], -v[1], -v[2], 0.0),
        "deferredLightParams[3]": v4(*(col * dir_i), 0.0),
        "deferredLightParams[4]": v4(8.0, 0.0, 0.0, 0.0),
    }
    return lg, ll


def fog(tc, kf, sm, cam_z):  # fn_1c29910 -> fn_c05d90 (globalFogParams), fn_c06200 (globalFogColor*)
    k = lambda n: kf[tc.index[n]]  # noqa: E731
    fog_start = k("fog_start")
    fog_end = max(k("far_clip"), fog_start)
    falloff = f32(k("fog_falloff") / f32(1000.0))
    H = f32(math.exp(float(min(f32(f32(cam_z - k("fog_base_height")) * -falloff), f32(20.0)))))
    haze_d = f32(k("fog_haze_density") / f32(10000.0))
    haze_a = k("fog_haze_alpha")
    params = [
        [float(fog_start), float(fog_end), None, None],
        v4(-haze_d, haze_a, f32(k("fog_horizon_tint_scale") / fog_end), -min(f32(1.0), f32(f32(k("fog_density") / f32(10000.0)) * H))),
        v4(k("fog_haze_start"), k("fog_alpha"), falloff, f32(clamp01(f32(f32(1.0) - f32(math.exp(float(f32(haze_d * fog_end))))))) * haze_a),
        v4(*sm["sun_dir"], k("fog_sun_lighting_calc_pow")),
        v4(*sm["moon_dir"], k("fog_moon_lighting_calc_pow")),
    ]
    hdr = k("fog_hdr")
    c3 = lambda p, s: np.array([k(p + "_r"), k(p + "_g"), k(p + "_b")], np.float32) * s  # noqa: E731
    c_sun, c_moon = c3("fog_col", hdr), c3("fog_moon_col", hdr)
    c_east, c_near = c3("fog_east_col", hdr), c3("fog_near_col", hdr)
    haze = c3("fog_haze_col", f32(f32(1.0) * k("fog_haze_hdr")))
    p = f32(math.pow(float(clamp01(H)), float(f32(0.3))))
    e2 = lerp(c_east, c_near, p)
    s2 = lerp(e2, c_sun, max(sm["moon_weight"], sm["sun_weight"]))
    return {
        "globalFogParams[0]": params[0], "globalFogParams[1]": params[1], "globalFogParams[2]": params[2],
        "globalFogParams[3]": params[3], "globalFogParams[4]": params[4],
        "globalFogColor": v4(*s2, haze[0]), "globalFogColorE": v4(*e2, haze[1]),
        "globalFogColorN": v4(*c_near, haze[2]), "globalFogColorMoon": v4(*c_moon, 0.0),
    }, float(H)


def sky(tc, kf, days):
    """sky_system_locals for the main pass: fn_1c2cd60 copies the frame into the sky table, fn_b73f70 derives
    zenithConstants and sunConstants, fn_b75d00 / fn_b78570 upload (colours as intensity * c * c). SunDirection and
    sunPosition depend on the camera (fn_b776f0) and are computed by the sky shader."""
    k = lambda n: kf[tc.index[n]]  # noqa: E731

    def col(p, inten):
        return [float(f32(f32(inten * k(p + c)) * k(p + c))) for c in ("_r", "_g", "_b")]
    g = f32(f32(-0.49) - f32(k("sky_sun_miephase") * f32(0.5)))
    g2 = f32(g * g)
    mie = f32(f32(f32(f32(f32(1.0) - g2) / f32(g2 + f32(2.0))) * f32(1.5)) * f32(k("sky_sun_miescatter") / f32(1000.0)))
    sun_hdr = k("sky_sun_hdr")
    t = f32(days)  # the sky timer: timecycle +0x2488

    def speed(key):
        return float(f32(math.fmod(f32(f32(f32(tc.vis(key)) * t) / f32(11.0)) + f32(0.5), 1.0)))
    a = f32(f32(f32(f32(math.fmod(t, 27.0)) / f32(26.0)) * f32(5.6000004)) + f32(-2.9))

    def rgbr(p):  # fn_1c2cd60 copies colours as (r, g, b, r)
        return [k(p + "_r"), k(p + "_g"), k(p + "_b"), k(p + "_r")]

    def sq(v):
        return [f32(x * x) for x in v]
    base, shadow, mid = sq(rgbr("sky_cloud_base_col")), sq(rgbr("sky_cloud_shadow_col")), sq(rgbr("sky_cloud_mid_col"))
    shadow_strength, cloud_hdr = k("sky_cloud_shadow_strength"), k("sky_cloud_hdr")
    clouds = {  # fn_b73f70; fn_b75d00 squares cloudMidColour, sunColor and moonColor (fn_b78370)
        "sunColor": v4(*sq(rgbr("sky_sun_col"))),
        "moonColor": v4(*sq(rgbr("sky_moon_col"))),
        "cloudBaseMinusMidColour": v4(*[f32(b - m) for b, m in zip(base, mid)]),
        "cloudMidColour": v4(*mid),
        "cloudShadowMinusBaseColourTimesShadowStrength": v4(*[f32(f32(s - b) * shadow_strength) for s, b in zip(shadow, base)]),
        "cloudDetailConstants": v4(k("sky_cloud_edge_strength"), tc.vis("cloudgen.edge.detail.scale"), k("sky_cloud_overall_strength"),
                                   tc.vis("cloudgen.overlay.detail.scale")),
        "cloudConstants1": v4(k("sky_cloud_base_strength"), k("sky_cloud_density_mult"), k("sky_cloud_density_bias"), k("sky_cloud_fadeout")),
        "cloudConstants2": v4(shadow_strength, k("sky_cloud_offset"), k("sky_cloud_overall_color"), cloud_hdr),
        "cloudConstants3": v4(f32(k("sky_cloud_dither_strength") * f32(0.0009765625)), 0, 0, 0),
        "smallCloudConstants": v4(k("sky_small_cloud_detail_scale"), k("sky_small_cloud_detail_strength"), k("sky_small_cloud_density_mult"),
                                  k("sky_small_cloud_density_bias")),
        "smallCloudColorHdr": v4(*[f32(cloud_hdr * x) for x in rgbr("sky_small_cloud_col")]),
        "effectsConstants": v4(k("sky_sun_influence_radius"), k("sky_sun_scatter_inten"), k("sky_moon_influence_radius"),
                               k("sky_moon_scatter_inten")),
        "noiseParams0": v4(k("sky_cloud_gen_frequency"), k("sky_cloud_gen_scale"), k("sky_cloud_gen_threshold"), k("sky_cloud_gen_softness")),
        "noiseDensityOffset": float(k("sky_cloud_gen_density_offset")),
    }
    return clouds | {
        "azimuthEastColor": col("sky_azimuth_east_col", k("sky_azimuth_east_col_inten")),
        "azimuthWestColor": col("sky_azimuth_west_col", k("sky_azimuth_west_col_inten")),
        "azimuthTransitionColor": col("sky_azimuth_transition_col", k("sky_azimuth_transition_col_inten")),
        "azimuthTransitionPosition": float(k("sky_azimuth_transition_position")),
        "zenithColor": col("sky_zenith_col", k("sky_zenith_col_inten")),
        "zenithTransitionColor": col("sky_zenith_transition_col", k("sky_zenith_transition_col_inten")),
        "zenithConstants": v4(k("sky_zenith_transition_position"), k("sky_zenith_transition_east_blend"),
                              k("sky_zenith_transition_west_blend"), f32(f32(1.0) - k("sky_zenith_blend_start"))),
        "hdrIntensity": float(k("sky_hdr")),
        "sunColorHdr": [float(f32(f32(k("sky_sun_col" + c) * k("sky_sun_col" + c)) * sun_hdr)) for c in ("_r", "_g", "_b")],
        "sunConstants": v4(f32(g + g), f32(g2 + f32(1.0)), mie, k("sky_sun_mie_intensity_mult")),
        "sunDiscColorHdr": [float(f32(f32(k("sky_sun_disc_col" + c) * k("sky_sun_disc_col" + c)) * sun_hdr)) for c in ("_r", "_g", "_b")],
        "moonIntensity": float(k("sky_moon_iten")),
        "speedConstants": [speed("cloud.speed.small"), speed("cloud.speed.overall"), speed("cloud.speed.edge"), speed("cloud.speed.small")],
        "lunarCycle": [float(-sinf(a)), float(cosf(a)), 0.0, float(sinf(a))],
    }


def bloom_params(k):  # fn_2e06b0 copies the frame's thresh/width/intensity to block +0xa4/+0xa8/+0xac; fn_2c8530
    t, w = k("postfx_bright_pass_thresh"), k("postfx_bright_pass_thresh_width")
    x, z = t, f32(1.0)
    if w > 0:
        h = f32(w * f32(0.5))
        x = max(f32(0.0), f32(t - h))
        z = f32(f32(1.0) / f32(max(f32(0.0), f32(h + t)) - x))
    return v4(x, k("postfx_intensity_bloom"), z, 0.0)


def tonemap(tc, kf, exposure):  # fn_2e06b0 (0x2e0...: filmic block), fn_2c5b60 (Filmic*/Tonemap* upload)
    k = lambda n: kf[tc.index[n]]  # noqa: E731

    def tcset(sfx):
        return [k(f"postfx_tonemap_filmic_{c}{sfx}") for c in "abcdefw"], k(f"postfx_tonemap_filmic_exposure_{'dark' if sfx == '' else 'bright'}")

    def visset(which):
        return [tc.vis(f"Tonemapping.{which}.filmic.{c}") for c in "ABCDEFW"], tc.vis(f"Tonemapping.{which}.filmic.exposure")
    od, ob = k("postfx_tonemap_filmic_override_dark"), k("postfx_tonemap_filmic_override_bright")
    dark, bright = visset("dark"), visset("bright")
    if od > 0 or ob > 0:
        if ob <= 0 and od > 0:
            bright = tcset("")
        dark = tcset("")
        if od > 0 and ob > 0:
            bright = tcset("_bright")
    (cd, ed), (cb, eb) = dark, bright
    delta = f32(1.0) if ed == eb else f32(ed - eb)
    out = {
        "TonemapParams.xy": [float(f32(f32(1.0) / delta)), float(f32(-eb / delta))],
        "BrightTonemapParams0": v4(*cb[:4]), "BrightTonemapParams1": v4(*cb[4:], 0.0),
        "DarkTonemapParams0": v4(*cd[:4]),
        "DarkTonemapParams1.xyz": v4(*cd[4:]),
        "BloomParams": bloom_params(k),
    }
    if exposure is not None:
        t = clamp01(f32(f32(f32(exposure) - eb) / delta))
        A, B, C, D = lerp(cb[:4], cd[:4], t)
        E, F, W = lerp(cb[4:], cd[4:], t)
        num = f32(f32(f32(f32(A * W) + f32(B * C)) * W) + f32(D * E))
        den = f32(f32(f32(f32(A * W) + B) * W) + f32(D * F))
        fw = f32(f32(num / den) - f32(E / F))
        out["Filmic0"] = v4(A, B, f32(f32(1.0) / fw), f32(f32(1.0) / W))
        out["Filmic1"] = v4(f32(B * C), f32(D * E), f32(D * F), f32(E / F))
        out["filmic_blend"] = float(t)
    return out


def parse_time(s):
    parts = [int(x) for x in s.split(":")]
    assert 1 <= len(parts) <= 3, s
    return tuple(parts + [0] * (3 - len(parts)))


def parse_mods(items):
    out = []
    for it in items:
        name, strength = it.rsplit(":", 1)
        out.append((name, float(strength)))
    return out


def constants(tc, weather, time, region="GLOBAL", next_weather=None, weather_blend=0.0, mod=(), box_mod=(), date="2011-01-01",
              cam_z=0.0, low_sun=False, exposure=None):
    """Everything main() prints, for one set of conditions."""
    a = argparse.Namespace(weather=weather, time=time, region=region, next_weather=next_weather, weather_blend=weather_blend,
                           mod=list(mod), box_mod=list(box_mod), date=date, cam_z=cam_z, low_sun=low_sun, exposure=exposure)
    h, m, s = parse_time(a.time)
    nxt = a.next_weather or a.weather
    kf = tc.blend(a.weather, nxt, f32(a.weather_blend), h, m, s, f32(1.0 if a.region == "URBAN" else 0.0))
    kf = kf[:NUM_VARS].copy()
    for name, st in parse_mods(a.box_mod):
        tc.apply_mod(kf, name, st)
    date = datetime.date.fromisoformat(a.date)
    days = float(f32(f32(f32(f32(f32(s) / f32(3600.0)) + f32(f32(m) / f32(60.0))) + f32(h)) / f32(24.0))) + (date - datetime.date(2000, 1, 1)).days
    sm = sun_moon(tc, kf, h, m, s, days, a.low_sun)
    for name, st in parse_mods(a.mod):
        tc.apply_mod(kf, name, st)
    tc.apply_mod(kf, "nextgen", tc.vis("misc.NextGenModifier"))
    visual_multipliers(tc, kf, f32(a.cam_z))
    lg, ll = lighting(tc, kf, sm)
    fg, H = fog(tc, kf, sm, f32(a.cam_z))
    lg.update(fg)
    k = lambda n: kf[tc.index[n]]  # noqa: E731
    out = {
        "inputs": {"weather": a.weather, "next_weather": nxt, "weather_blend": a.weather_blend, "time": [h, m, s], "region": a.region,
                   "mods": a.mod, "box_mods": a.box_mod, "date": a.date, "days": days, "cam_z": a.cam_z, "low_sun": a.low_sun,
                   "exposure": a.exposure},
        "sun_moon": {kk: (v4(*vv) if isinstance(vv, np.ndarray) else float(vv)) for kk, vv in sm.items()},
        "fog_height_factor": H,
        "lighting_globals": lg,
        "lighting_locals": ll,
        "misc_globals": {
            "globalScalars2.w": float(k("light_ped_rim_mult")),
            "globalScalars3": v4(1, 1, 1, 1),
            "gGlobalFogIntensity": float(k("fogray_intensity")),
        },
        "gAmbientOcclusionEffect": v4(k("light_amb_occ_mult"), f32(k("light_amb_occ_mult") * k("light_amb_occ_mult_ped")),
                                      f32(k("light_amb_occ_mult_veh") * k("light_amb_occ_mult")), k("light_amb_occ_mult_prop")),
        "postfx_cbuffer": tonemap(tc, kf, a.exposure),
        "sky_system_locals": sky(tc, kf, days),
        "not_computed": {
            "globalFogParams[0].z": "NDC depth of fog_start along the frustum corner ray; needs the camera projection (fn_1c29910 0x1c29a51..0x1c29ba2)",
            "globalFogParams[0].w": "per-render-thread flag byte 0x42e2090 (0 or 1), fn_c05d90",
            "globalScalars.xyzw, globalScalars2.xyz": "setters located (fn_c01550.., fn_c040e0..), values not traced",
            "sky_system_locals clouds, moon, stars, sky plane": "writer fn_1c2cd60 / fn_b73f70 read, not ported",
            "ExposureParams0-3, Gamma": "built from adaptation state in the postfx block (fn_2c86f0, fn_2ebd10); runtime values",
        },
        "timecycle": {tc.vars[i][0]: float(kf[i]) for i in range(NUM_VARS)},
    }
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("weather")
    ap.add_argument("time", help="HH, HH:MM or HH:MM:SS")
    ap.add_argument("--region", choices=["GLOBAL", "URBAN"], default="GLOBAL")
    ap.add_argument("--next-weather")
    ap.add_argument("--weather-blend", type=float, default=0.0)
    ap.add_argument("--mod", action="append", default=[], help="script modifier name:strength (applied in fn_1c28610)")
    ap.add_argument("--box-mod", action="append", default=[], help="world box modifier name:strength (applied before the sun)")
    ap.add_argument("--date", default="2011-01-01", help="game clock date (default: value in the dumped exe)")
    ap.add_argument("--cam-z", type=float, default=0.0, help="camera world z (fog height terms)")
    ap.add_argument("--low-sun", action="store_true", help="byte 0x481c940 set: minimum light z 0.03 instead of 0.33")
    ap.add_argument("--exposure", type=float, help="current adapted exposure (EV) for Filmic0/1")
    a = ap.parse_args()

    out = constants(Timecycle(), a.weather, a.time, a.region, a.next_weather, a.weather_blend, a.mod, a.box_mod, a.date, a.cam_z,
                    a.low_sun, a.exposure)
    json.dump(out, sys.stdout, indent=1)
    print()


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Web-wings tuning snapshot for the GTA host (HostWings, msm2host/wings.h), taken from MSM2 recordings made with
re/specs/abilities/web_wings.spec (harness/hook/specs/testset/abilities_web_wings.spec). Each item is the first one
found over the sessions in the order given; clips and anim params collect every hash seen. AnimGraph_Request
0x28c7080 resolves a requested clip to one of its variants (a pick the glide does not make), so a clip hash has every
variant seen, in first-seen order.

  wings_tuning.py <out> <session> [<session> ...]      e.g. data/gta/tuning/wings.twt dev/port-abilities-wings6

File (little endian): "TSWNG003", HeroWingsuitConfig 0x160 and WingsuitSetupConfig 0x2a0 (ww_update post H, S),
perks owned u8[4] (dive boost, drag, lift, steer: the ClassInfo in the actor's component window), perk data 0x40
of the dive boost (0x15a13e0) and of the steer perk (0x15a23e0) (zero when not owned), HeroSwingConfig
+0xed8 0x54 (0x107dd00), ActionRewardData.WingsuitData 0x20 (0x107e070 +0x1fc0), the driver
HeroStateWingsuitGlideLocal 0x838 before the first OnEnter, game setting 0x5b (f32, OnEnter), settings u8[4]
(PlayerSettingsSystemGame vf63 0x162d580 and vf64 0x162d5c0, bytes 0xbb50cf8 and 0xb2600c4), u8 game setting
0x5a == 1 (toggle mode: 0x11392d0 in CheckTransitions) + pad[3], then
u32 n + n x {hash u32, value f32} anim graph params (0x28d2a10 at OnEnter), u32 n + n x {hash u32, found u8,
pad[3], length*rate f32, exit phase f32, range 0x6d366ecc f32, vars id u32, vars f32} clip variants (0x143d2a0;
a hash repeats once per variant), u32 n + n x {clip u32, variant u32, hash u32, value f32} clip ranges (0x3257000).
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
import recording  # noqa: E402

HOOKS = {"ww_update", "ww_anim", "ww_assist", "ww_invy", "ww_invx", "ww_perkdata", "ww_perkdata2", "ww_swingcfg", "ww_travcfg", "ww_enter", "GetGameSetting",
         "anim_getvar", "ww_animreq", "ww_range"}
PERKS = [("pdive", 0xb6b9ef0), ("pdrag", 0xb6b9ff0), ("plift", 0xb6ba1f0), ("psteer", 0xb6ba2f0)]


def owned(window, classinfo):
    for i in range(16):
        key, comp = struct.unpack_from("<QQ", window, i * 16)
        if key == classinfo:
            return comp != 0
        if key == 0:
            return False
    raise SystemExit("perk probe ran past the dumped component window")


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
        yield rec.image_base, names[c.hook], c.phase, d


def main():
    out = Path(sys.argv[1])
    found, params, clips, ranges = {}, {}, {}, {}
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        req = {}  # pre-call values of the open calls (the glide runs on one thread)
        last_clip = None
        for base, name, phase, d in calls(src):
            def take(key, label, size):
                if key not in found and label in d:
                    found[key] = d[label][:size]
            if name == "ww_update" and phase == 0 and "owned" not in found:
                found["owned"] = bytes(owned(d["pre " + w], base + ci) for w, ci in PERKS)
                found["g50cf8"] = d["pre g50cf8"][:1]
            elif name == "ww_anim" and phase == 0:
                take("g2600c4", "pre g2600c4", 1)
            elif name == "ww_assist" and phase == 1 and "s5a" not in found:
                found["s5a"] = bytes([recording.regs(d["post regs"])["rax"] & 0xff, 0, 0, 0])
            elif name in ("ww_invy", "ww_invx") and phase == 1 and name not in found:
                found[name] = bytes([recording.regs(d["post regs"])["rax"] & 0xff])
            elif name == "ww_update" and phase == 1:
                take("H", "post H", 0x160)
                take("S", "post S", 0x2a0)
            elif name == "ww_perkdata" and phase == 1:
                take("pdive", "post pd", 0x40)
            elif name == "ww_perkdata2" and phase == 1:
                take("psteer", "post pd", 0x40)
            elif name == "ww_swingcfg" and phase == 1:
                take("swingcfg", "post sc", 0x54)
            elif name == "ww_travcfg" and phase == 1:
                take("reward", "post wr", 0x20)
            elif name == "ww_enter" and phase == 0:
                take("drv", "pre this", 0x838)
            elif name == "GetGameSetting" and phase == 0:
                req["setting"] = struct.unpack_from("<I", d["pre key"])[0]
            elif name == "GetGameSetting" and phase == 1 and req.pop("setting") == 0x5b:
                found.setdefault("s5b", recording.regs(d["post regs"])["xmm"][0][:4])
            elif name == "anim_getvar" and phase == 0:
                req["var"] = recording.regs(d["pre regs"])["r8"] & 0xffffffff
            elif name == "anim_getvar" and phase == 1:
                params.setdefault(req.pop("var"), d["post val"][:4])
            elif name == "ww_animreq" and phase == 0:
                req["clip"] = recording.regs(d["pre regs"])["rdx"] & 0xffffffff
            elif name == "ww_animreq" and phase == 1:
                h = req.pop("clip")
                vs = clips.setdefault(h, [])
                if recording.regs(d["post regs"])["rax"] == 0:
                    v = struct.pack("<IB3xfffIf", h, 0, 0, 0, 0, 0, 0)
                else:
                    t = d["post this"]
                    length, exit_phase, r820, vid, vf = (struct.unpack_from("<f", t, 0x7f8)[0],
                                                         struct.unpack_from("<f", t, 0x710)[0],
                                                         struct.unpack_from("<f", t, 0x820)[0],
                                                         struct.unpack_from("<I", t, 0x714)[0],
                                                         struct.unpack_from("<f", t, 0x718)[0])
                    if vid == 0xbf800000:  # no anim vars: +0x718 is not written
                        vf = 0.0
                    v = struct.pack("<IB3xfffIf", h, 1, length, exit_phase, r820, vid, vf)
                if v not in vs:
                    vs.append(v)
                last_clip = (h, vs.index(v))
            elif name == "ww_range" and phase == 0:
                req["range"] = recording.regs(d["pre regs"])["r8"] & 0xffffffff
            elif name == "ww_range" and phase == 1:
                key = (last_clip, req.pop("range"))
                ranges.setdefault(key, recording.regs(d["post regs"])["xmm"][0][:4])
    need = ["H", "S", "owned", "swingcfg", "reward", "drv", "s5b", "ww_invy", "ww_invx", "g50cf8", "g2600c4", "s5a"]
    missing = [k for k in need if k not in found]
    if missing:
        raise SystemExit(f"not in the sessions: {missing}")
    dive, steer = found["owned"][0], found["owned"][3]
    for k, has in (("pdive", dive), ("psteer", steer)):
        if has and k not in found:
            raise SystemExit(f"perk {k} owned but its data is not in the sessions")
        found.setdefault(k, bytes(0x40))
    b = bytearray(b"TSWNG003")
    for k in ["H", "S", "owned", "pdive", "psteer", "swingcfg", "reward", "drv", "s5b", "ww_invy", "ww_invx", "g50cf8",
              "g2600c4", "s5a"]:
        b += found[k]
    b += struct.pack("<I", len(params))
    for h, v in sorted(params.items()):
        b += struct.pack("<I", h) + v
    b += struct.pack("<I", sum(len(vs) for vs in clips.values()))
    for h in sorted(clips):
        b += b"".join(clips[h])
    b += struct.pack("<I", len(ranges))
    for ((c, vi), h), v in sorted(ranges.items()):
        b += struct.pack("<III", c, vi, h) + v
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(b))
    print(f"wrote {out}: {len(b)} bytes, perks {list(found['owned'])}, {len(params)} params, {len(clips)} clips ({sum(len(vs) for vs in clips.values())} variants), "
          f"{len(ranges)} ranges")


if __name__ == "__main__":
    main()

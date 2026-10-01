#!/usr/bin/env python3
"""Wall run snapshot for the GTA host (HostWallRun, msm2host/wallrun.h), taken from MSM2 recordings made with
harness/hook/specs/testset/wallrun.spec and the ToLedge clip in the game files. Each item is the first one found over
the sessions in the order given. Run with data/venv.

  wallrun_tuning.py <out> <session> [<session> ...]
      e.g. data/gta/tuning/wallrun.twr dev/wallrun-dev6 dev/wallrun-dev5 dev/wallrun-dev7 dev/wallrun-toledge-6
           testset/abilities_ground

File (little endian): "TSWR0004", HeroStateWallRunMoveLocal 0x478 and its OnEnter request 0x78 before the first
OnEnter 0x14211e0, HeroStateWallRunMove 0x1f0 before the first receive 0x141fd10, MoverStandard 0x460 at the first Motion 0x1428000, wall run config 0x100 (0x107dd60), u32 n +
n x (u8 sel0, u8 sel1, 2 pad, speed pair 0x107c6f0 0x90, speed pair 0x107ce90 0x90) by selector, u32 n + n x (u8
sel, 3 pad, angle config 0x107d060 0x6c) by selector, u32 n + n x (u8 which, 3 pad, engage config from +0x30
0x50) for the engage configs found (0 0x107e1e0 standard, 1 0x107e1f0 swing, 2 0x107e200 wingsuit), the wall jump config 0x107d020 0x110, the steering assistant component 0xb1f4dc0 0x374, the
batch refresh period f32 .data 0x99e8388, the jump data type id u32 .data 0xb245f0c, then u32 n + n x clip (u32
hash, f32 length +0x400, u32 event count, f32 events[4], f32 ranges[4] 0x54638a5f / 0x3889fb34 / 0x39f3330f /
0x4e54fa8f) for each clip the wall run requested (0x28ce180 -> 0x28b6720, 0x3256bd0, 0x3257000); then
HeroStateWallRunJumpLocal 0x218 and its OnEnter request 0x60 before the first OnEnter 0x141afb0, HeroStateWallRunJump
0x480 before the first OnEnter 0x1419aa0, the first wall run re-entry request 0x78 (0x1414610 -> 0x119fac0), and u32 n
+ n x (u32 anim, f32 ranges 0x4ca735f3 / 0x85074850) for each anim whose clip the jump's OnEnter 0x1419aa0 found;
then HeroStateWallRunToLedgeLocal 0x240 before the first OnEnter 0x14325b0, HeroStateWallRunToLedge 0x1d8 before
the first OnEnter 0x1431470, the request type id u32 .data 0xb25f73c (the first ToLedge request 0x3676d30), and the
ToLedge clip's bone 0xbc899af4 ('sync', a root joint) for 0x28da300: u32 frame count n, f32 fps, n x 3 f32 translation
(clip space; its rotation is the identity and its scale 1 in every frame, which this tool checks).
"""
import struct
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "harness"))
sys.path.insert(0, str(ROOT / "assets"))
import recording  # noqa: E402
from msm2lib.animclip import AnimClip  # noqa: E402
from msm2lib.core import extract_by_name  # noqa: E402

ASSIST = 0xb1f4dc0
HOOKS = {"wr_onenter", "wr_motion", "wr_cfg_dd60", "wr_cfg_c6f0", "wr_cfg_ce90", "wr_cfg_d060", "tw_cfg_e0",
         "tw_cfg_f0", "tw_cfg_200", "wj_cfg", "wrx_comp_a20", "wrx_comp_860", "wr_batch", "TM_WallJump",
         "wrx_anim_req", "wrx_anim_inst", "wrx_events", "fn_3257000", "wr_recv", "wrj_l_enter", "wrj_p_enter",
         "wrjx_rw_req", "wrtl_d_enter", "wrtl_p_enter", "wrtlx_tr_req"}
JUMP_RANGES = (0x4ca735f3, 0x85074850)
# The one clip node of class Wall_Run_Up_ToOverhang 0xd26af11c (anim/animset_nodes.py --parse, both heroes).
TOLEDGE_CLIP = r"characters\hero\hero_spiderman\animations\wall_run_up_tooverhang_spiderman.animclip"
SYNC = 0xbc899af4


def sync_track():
    c = AnimClip(extract_by_name(TOLEDGE_CLIP))
    j = [int(h) for h in c.joint_hashes].index(SYNC)
    s, q, t = c.local_transforms()
    if not (np.allclose(s[:, j], 1.0) and np.allclose(q[:, j], [0.0, 0.0, 0.0, 1.0])):
        raise SystemExit("ToLedge sync joint rotates or scales")
    return struct.pack("<If", len(t), c.fps) + t[:, j].astype("<f4").tobytes()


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
    found, speed, angle, clips, jclips = {}, {}, {}, {}, {}
    pending = None  # clip request in progress: [hash, length, count, events, ranges]
    jenter = None  # jump OnEnter in progress: [anim, {hash: range}, hash of the range call in progress]
    for s in sys.argv[2:]:
        src = Path(s) if Path(s).is_absolute() else ROOT / "data/recordings" / s
        sel = None
        for img, name, phase, d in calls(src):
            def take(key, label, size):
                if key not in found and label in d:
                    found[key] = d[label][:size]
            rk = "post regs" if phase else "pre regs"
            r = recording.regs(d[rk]) if rk in d else None
            if name == "wr_onenter" and phase == 0:
                take("drv", "pre this", 0x478)
                take("req", "pre req", 0x78)
            elif name == "wr_recv" and phase == 0:
                take("remote", "pre this", 0x1f0)
            elif name == "wr_motion" and phase == 0:
                take("mover", "pre mover", 0x460)
            elif name == "wr_cfg_dd60" and phase == 1:
                take("run", "post ret", 0x100)
            elif name == "wr_cfg_c6f0":
                if phase == 0:
                    sel = (r["rdx"] & 0xff, r["r8"] & 0xff)
                elif sel not in speed:
                    speed[sel] = [d["post ret"][:0x90], None]
            elif name == "wr_cfg_ce90":
                if phase == 0:
                    sel = (r["rdx"] & 0xff, r["r8"] & 0xff)
                elif speed.get(sel) and speed[sel][1] is None:
                    speed[sel][1] = d["post ret"][:0x90]
            elif name == "wr_cfg_d060":
                if phase == 0:
                    sel = r["rdx"] & 0xff
                else:
                    angle.setdefault(sel, d["post ret"][:0x6c])
            elif name in ("tw_cfg_e0", "tw_cfg_f0", "tw_cfg_200") and phase == 1:
                take(name, "post cfg", 0x50)
            elif name == "wj_cfg" and phase == 1:
                take("jump", "post cfg", 0x110)
            elif name in ("wrx_comp_a20", "wrx_comp_860"):
                if phase == 0:
                    sel = r["rdx"] - img
                elif sel == ASSIST and r["rax"]:
                    take("assist", "post comp", 0x374)
            elif name == "wr_batch" and phase == 0:
                take("period", "pre period", 4)
            elif name == "TM_WallJump" and phase == 0:
                take("tid", "pre tid", 4)
            elif name == "wrj_l_enter" and phase == 0:
                take("jdrv", "pre this", 0x218)
                take("jreq", "pre req", 0x60)
            elif name == "wrjx_rw_req" and phase == 0:
                take("rreq", "pre data", 0x78)
            elif name == "wrtl_d_enter" and phase == 0:
                take("tldrv", "pre this", 0x240)
            elif name == "wrtl_p_enter" and phase == 0:
                take("tlproc", "pre this", 0x1d8)
            elif name == "wrtlx_tr_req" and phase == 0:
                take("tltid", "pre data", 4)
            elif name == "wrj_p_enter":
                if phase == 0:
                    take("jproc", "pre this", 0x480)
                    jenter = [struct.unpack_from("<I", d["pre req"], 0x44)[0], {}, None]
                else:
                    if set(jenter[1]) == set(JUMP_RANGES):
                        jclips.setdefault(jenter[0], [jenter[1][h] for h in JUMP_RANGES])
                    jenter = None
            elif jenter is not None and name == "fn_3257000":
                if phase == 0:
                    jenter[2] = r["r8"] & 0xffffffff
                else:
                    jenter[1][jenter[2]] = r["xmm"][0][:4]
            elif name == "wrx_anim_req" and phase == 0:
                pending = [r["r8"] & 0xffffffff, None, 0, b"", []]
            elif pending and name == "wrx_anim_inst" and phase == 1 and pending[1] is None:
                if "post clip" not in d:
                    pending = None
                else:
                    pending[1] = struct.unpack_from("<f", d["post clip"], 0x400)[0]
            elif pending and pending[1] is not None and name == "wrx_events" and phase == 1:
                pending[2] = r["rax"] & 0xffffffff
                pending[3] = d["post ev"][:16]
            elif pending and pending[1] is not None and name == "fn_3257000" and phase == 1:
                pending[4].append(r["xmm"][0][:4])
                if len(pending[4]) == 4:
                    clips.setdefault(pending[0], pending)
                    pending = None
    need = ["drv", "req", "remote", "mover", "run", "jump", "assist", "period", "tid", "jdrv", "jreq", "jproc", "rreq",
            "tldrv", "tlproc", "tltid"]
    missing = [k for k in need if k not in found]
    if missing or not speed or not angle or not clips or not jclips:
        raise SystemExit(f"not in the sessions: {missing} speed {len(speed)} angle {len(angle)} clips {len(clips)} "
                         f"jump clips {len(jclips)}")
    b = bytearray(b"TSWR0004")
    for k in ["drv", "req", "remote", "mover", "run"]:
        b += found[k]
    b += struct.pack("<I", len(speed))
    for (s0, s1), (a, c) in sorted(speed.items()):
        b += struct.pack("<BBxx", s0, s1) + a + c
    b += struct.pack("<I", len(angle))
    for s, a in sorted(angle.items()):
        b += struct.pack("<Bxxx", s) + a
    engage = [(i, found[k]) for i, k in enumerate(["tw_cfg_e0", "tw_cfg_f0", "tw_cfg_200"]) if k in found]
    b += struct.pack("<I", len(engage))
    for i, c in engage:
        b += struct.pack("<Bxxx", i) + c
    for k in ["jump", "assist", "period", "tid"]:
        b += found[k]
    b += struct.pack("<I", len(clips))
    for h, (_, length, n, ev, ranges) in sorted(clips.items()):
        b += struct.pack("<IfI", h, length, n) + ev.ljust(16, b"\0") + b"".join(ranges)
    for k in ["jdrv", "jreq", "jproc", "rreq"]:
        b += found[k]
    b += struct.pack("<I", len(jclips))
    for h, ranges in sorted(jclips.items()):
        b += struct.pack("<I", h) + b"".join(ranges)
    for k in ["tldrv", "tlproc", "tltid"]:
        b += found[k]
    b += sync_track()
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(b))
    jr = {hex(h): [round(struct.unpack("<f", x)[0], 4) for x in v] for h, v in jclips.items()}
    print(f"{out}: {len(b)} bytes, speed selectors {sorted(speed)}, angle selectors {sorted(angle)}, "
          f"engage {[i for i, _ in engage]}, {len(clips)} clips {[hex(h) for h in sorted(clips)]}, jump clips {jr}")


if __name__ == "__main__":
    main()

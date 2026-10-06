#!/usr/bin/env python3
"""Airborne-state snapshot for the GTA host (msm2host/air.cpp), taken from an MSM2 recording (state-machine.spec
dumps). Per hosted jump type the host starts each state from the driver and transition data MSM2 had at that
state's first OnEnter, and answers the config calls with what MSM2 returned in that state.

  airtuning.py <out> <session>...   each part from the first listed session that has it; one process per session
  e.g. data/gta/tuning/high_swings.tsair20 testset/high_swings testset/falls_landings testset/point_launch
  testset/air_tricks dev/ground_jump testset/swing_jump_chain (dev/ground_jump has the HeroTraversalConfig dump)

File (little endian): "TSAIR020", then for SwingJump (type 0x11, HeroStateJumpLocal_OnEnter), Jump (type 0,
HeroStateJumpLocal_OnEnter), Fall (type 0xb, HeroStateFallLocal_OnEnter), the web zip's exit jump (SwingJump
type 0x12), the point launch's jump (Jump type 0x2c, testset/point_launch), the air trick (HeroStateAirTrick2Local
type 0x38, testset/air_tricks; its OnEnter 0x12c3ba0 calls HeroStateJumpLocal_OnEnter), the wall jump (Jump type 0x14,
testset/swing_walls), HeroStateJumpOverLedgeLocal (type 7, dev/corners_turns; its OnEnter 0x12f35c0 calls
HeroStateJumpLocal_OnEnter), the wall crawl's jump (Jump type 0x18, TM vf90 0x1112330, testset/zip_wall), the swing
kick's windup HeroStateMeleeAirLocal (type 0x39, dev/swingkick-1; its OnEnter 0x12444a0 calls
HeroStateJumpLocal_OnEnter), the sprint jump (Jump type 1, testset/air_tricks), the standing jump (Jump type 3,
Idle vf20 0x1363bf0, testset/abilities_ground), the perch jump (Jump type 0x1c, HeroStateBeamIdle vf12 0x120a530,
testset/swing_jump_chain), the parkour launch (Jump type 2, HeroStateSprintMount 0x131b6a0, testset/air_tricks) and
HeroStateJumpDismount's ledge jump down, hand-plant down and step down (Jump types 8, 0xa and 9,
TransitionJumpDownFromLedge 0x1113f00, testset/high_swings, airtuning/swing_jump_chain_0256 and
airtuning/swing_jump_chain_1015 6284), the wall crawl perch's jump (Jump type 0x19, TM vf91 0x1112620,
testset.1004-0159/swing_hang frame 2124) and JumpLand's handspring jump (Jump type 0x33, TM +0x2a8 from
HeroStateJumpLand with the HandspringExitOn range, testset/swing_jump_chain frame 5773), then the dodges: HeroStateTraversalDodgeLocal (type 0x2c, the traversal dodge
TM vf33 0x1106930), HeroStateAirDodgeLocal (type 0x24) and HeroStateJumpDodgeLocal (type 0x22), all three from
testset/air_dodge, the wall run corner hook's jump (Jump type 0x17, HeroStateWallRunCornerHook 0x12df2d0,
airtuning/swing_jump_chain_0256) and the roll's jump (HeroStateJumpDodgeLocal type 0x20: HeroStateRoll's TransitionJump
TM vf+0xe0 kind 0 on the ground, DodgeType 0x1087060; dev/claude-interiors-rolljump-1); a kind is a (jump type, driver vtable) pair. In that order:
  driver pre-state 0x3c0, transition data 0xb0,
  driver +0x268..+0x2e4 (0x7c) and +0x35c (u32) after the state's first Motion (vf39 entity config),
  vf20 config 0x70, vf21 config 0x28, 0xf3c540 config 0x60 at the first vf41 (Fall: driver +0x358 0x3e or 0xb)
  and processor 0x4e8 (0x119f3f0) at the first Motion,
then globals 0x99c181c (stick min, f32) and 0x99c1824 (stick dead zone, f32), 0x99e81d0 (ceiling margin, f32),
HeroTraversalConfig +0x1fe0 (f32) and +0x1f78 (0x10, dive config), 0xf3c610 config +0x10 of the first
TransitionFall (f32), the HeroTraversalConfig fields of TAIL_CFG, and the MoverStandard 0x690 at the first SwingJump
vf41. HeroTraversalConfig is the whole 0x1fe8 config the gj_cfg hook dumps (dev/ground_jump: the asset's values over
the class defaults, which the extracted data/msm2/configs/core/traversal.txt lacks).
"""
import struct
import sys
from collections import Counter
from multiprocessing import Pool
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "harness"))
import recording  # noqa: E402
from tuning import records  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
# HeroTraversalConfig (offset, bytes) after the recorded globals (data/re/traversalconfig.txt names).
HEAD_CFG = [(0x1fe0, 4), (0x1f78, 0x10)]
TAIL_CFG = [(0x1aa8, 4),                             # DiveJumpSpeed RunSpeedMaxMax (0xf3c610(actor, 0xc) +0x10)
            (0x68, 0x10),                            # StandardFallGravity .. StandardFallTermVelAccel
            (0xfa8, 0xc), (0x1a54, 4), (0x1a70, 4),  # WallAttachJumpConfig JumpHeight..TimeToFall; WallAttachJumpSpeed
            (0x7f0, 0xc), (0x888, 0xc), (0x920, 0xc),  # Single/Sprint/ParkourLaunchConfig JumpHeight..TimeToFall
            (0x1500, 0xc),                           # PerchJumpConfig JumpHeight..TimeToFall
            (0x1208, 0xc), (0x12a0, 0xc), (0x1338, 0xc),  # LedgeJumpDown/StepDown/HandPlantDownConfig (same)
            (0x1918, 4), (0x1930, 8),                # GroundJumpSpeed RunSpeedMaxMax, Min/MaxLaunchSpeed
            (0x1968, 4), (0x1980, 8),                # SprintJumpSpeed RunSpeedMaxMax, Min/MaxLaunchSpeed
            (0x19b8, 4), (0x19d0, 8),                # ParkourLaunchJumpSpeed RunSpeedMaxMax, Min/MaxLaunchSpeed
            (0x1af8, 4), (0x1b10, 8),                # PerchJumpSpeed RunSpeedMaxMax, Min/MaxLaunchSpeed
            (0x1cc0, 0x18),                          # SprintJumpMomentum BuildSpeed .. JumpValueMax
            (0x1ce0, 4),                             # DiveImpact.DiveImpactTime (FallLanding's dive hard landing)
            (0x9b8, 0xc), (0x1b98, 4), (0x1bb0, 8)]  # 0xf3c0d0 / 0xf3c610(actor, 0x33): the handspring jump's (same)
# (type, OnEnter hook, driver vtable RVA)
KINDS = [(0x11, "HeroStateJumpLocal_OnEnter", 0x5462ca8), (0, "HeroStateJumpLocal_OnEnter", 0x5446e00),
         (0xb, "HeroStateFallLocal_OnEnter", 0x5454e08), (0x12, "HeroStateJumpLocal_OnEnter", 0x5462ca8),
         (0x2c, "HeroStateJumpLocal_OnEnter", 0x5446e00), (0x38, "HeroStateJumpLocal_OnEnter", 0x54531e0),
         (0x14, "HeroStateJumpLocal_OnEnter", 0x5446e00), (7, "HeroStateJumpLocal_OnEnter", 0x5457808),
         (0x18, "HeroStateJumpLocal_OnEnter", 0x5446e00), (0x39, "HeroStateJumpLocal_OnEnter", 0x5449158),
         (1, "HeroStateJumpLocal_OnEnter", 0x5446e00), (3, "HeroStateJumpLocal_OnEnter", 0x5446e00),
         (0x1c, "HeroStateJumpLocal_OnEnter", 0x5446e00), (2, "HeroStateJumpLocal_OnEnter", 0x5446e00),
         (8, "HeroStateJumpLocal_OnEnter", 0x5455e50), (0xa, "HeroStateJumpLocal_OnEnter", 0x5455e50),
         (9, "HeroStateJumpLocal_OnEnter", 0x5455e50), (0x19, "HeroStateJumpLocal_OnEnter", 0x5446e00),
         (0x33, "HeroStateJumpLocal_OnEnter", 0x5446e00), (0x2c, "HeroStateJumpLocal_OnEnter", 0x5463180),
         (0x24, "HeroStateJumpLocal_OnEnter", 0x5452900), (0x22, "HeroStateJumpLocal_OnEnter", 0x5456460),
         (0x17, "HeroStateJumpLocal_OnEnter", 0x5446e00), (0x20, "HeroStateJumpLocal_OnEnter", 0x5456460)]
KEYS = [(t, vt) for t, _, vt in KINDS]
# Fall (0xb) runs with the config of jump type driver +0x358 (vf20 0x12e99e0, vf21 0x12e9a80); +0x358 == 0x3e
# (TransitionFall's default request) and +0x358 == 0xb (the swing-fail dive's fall) both select the Fall config, as does +0x358 == 0x2a (the roll's AnimMotion fall).
FALL_OWN_CONFIG = (0x3e, 0xb, 0x2a)  # 0xf3c0d0's and 0xf3c610's default case (data/re/decomp)
VF41_CFG = {"JumpLocal_vf20": ("post cfg", 0x70), "JumpLocal_vf21": ("post cfg", 0x28),
            "fn_f3c540": ("post cfg", 0x60), "fd_proc": ("post proc", 0x4e8)}


def scan(src):
    """One session's parts, as if it were listed first; main() merges the sessions in order."""
    entry, cfgblock, vf41, first41, glob = {}, {}, {}, {}, {}
    hooks, labels = {}, {}
    stacks = {}  # tid -> [(name, seq, pre dumps)]
    with open(src / "rec.bin", "rb") as f:
        (base,) = struct.unpack_from("<Q", f.read(16), 8)

    def key(drv):  # the driver's (jump type +0x354, vtable)
        return struct.unpack_from("<I", drv, 0x354)[0], struct.unpack_from("<Q", drv, 0)[0] - base
    for typ, p in records(src):
        if typ == recording.HOOKDEF:
            hid, _, _ = struct.unpack_from("<IQB", p, 0)
            name, q = recording._str(p, 13)
            (nd,) = struct.unpack_from("<H", p, q)
            q += 2
            for _ in range(nd):
                did, phase, _, _ = struct.unpack_from("<HBBI", p, q)
                label, q = recording._str(p, q + 8)
                _, q = recording._str(p, q)
                labels[did] = ("post " if phase else "pre ") + label
            hooks[hid] = name
            continue
        if typ != recording.CALL:
            continue
        hid, phase, _, _, tid, seq = struct.unpack_from("<IBBHIQ", p, 0)
        name = hooks[hid]
        (nd,) = struct.unpack_from("<H", p, 36)
        q, d = 38, {}
        for _ in range(nd):
            did, ok, _, ln2, addr = struct.unpack_from("<HBBIQ", p, q)
            q += 16
            if ok:
                d[labels[did]] = bytes(p[q:q + ln2])
            q += ln2
        st = stacks.setdefault(tid, [])
        if phase == 0:
            st.append((name, seq, d))
            parent = st[-2][0] if len(st) > 1 else None
            if name in ("HeroStateJumpLocal_OnEnter", "HeroStateFallLocal_OnEnter") and parent != "HeroStateFallLocal_OnEnter":
                k = (d["pre data"][0x91], struct.unpack_from("<Q", d["pre drv"], 0)[0] - base)
                if (k[0], name, k[1]) in KINDS and k not in entry:
                    entry[k] = (d["pre drv"][:0x3c0], d["pre data"][:0xb0])
            if name == "gj_cfg":
                glob.setdefault("travcfg", d["pre cfg"])
            if name == "JumpLocal_vf41":
                t = struct.unpack_from("<I", d["pre drv"], 0x354)[0]
                if t == 0x11 and "mover" not in glob:
                    glob["mover"] = d["pre mover"][:0x690]
                    glob["gk"] = d["pre gk"]
                    glob["g81d0"] = d["pre g81d0"]
            continue
        while st and st[-1][1] != seq:
            st.pop()  # a call whose post was not recorded
        if not st:
            continue
        _, _, pre = st.pop()
        enclosing41 = next((s for s in reversed(st) if s[0] in ("JumpLocal_vf41", "HeroStateJumpLocal_Motion")), None)
        if name == "HeroStateJumpLocal_Motion":
            if "pre drv" not in pre:
                continue  # the driver dump was unreadable (testset.1004-0159/swing_hang has such calls)
            k = key(pre["pre drv"])
            post = d["post drv"]
            if k in entry and k not in cfgblock and post[0x360] == 1:
                cfgblock[k] = post[0x268:0x2e4] + post[0x35c:0x360]
        elif name in VF41_CFG and enclosing41 is not None:
            k = key(enclosing41[2]["pre drv"])
            sub = struct.unpack_from("<I", enclosing41[2]["pre drv"], 0x358)[0]
            if k[0] == 0xb and sub not in FALL_OWN_CONFIG:
                continue
            label, size = VF41_CFG[name]
            v = d[label][:size]
            vf41.setdefault(k, {}).setdefault(name, Counter())[v] += 1
            first41.setdefault(k, {}).setdefault(name, v)
        elif name == "fn_f3c610" and st and st[-1][0] == "TM_TransitionFall":
            glob.setdefault("f3c610", d["post cfg"][0x10:0x14])
    return src, entry, cfgblock, vf41, first41, glob


def fields(cfg, spans):
    return b"".join(cfg[o:o + n] for o, n in spans)


def main():
    out = Path(sys.argv[1])
    srcs = [s if s.is_absolute() else ROOT / "data/recordings" / s for s in map(Path, sys.argv[2:])]
    entry, cfgblock, vf41, first41, glob = {}, {}, {}, {}, {}
    with Pool(len(srcs)) as pool:
        scans = pool.map(scan, srcs)
    # A type's vf41 configs come from the sessions up to its entry's, its vf39 config from its entry's.
    for src, s_entry, s_cfgblock, s_vf41, s_first41, s_glob in scans:
        have = set(entry)
        for t, e in s_entry.items():
            if t not in have:
                entry[t] = e
                print(f"  type {t[0]:#x} {t[1]:#x} entry from {src}")
                if t in s_cfgblock:
                    cfgblock[t] = s_cfgblock[t]
        for t in s_first41.keys() - have:
            for n, v in s_first41[t].items():
                first41.setdefault(t, {}).setdefault(n, v)
                vf41.setdefault(t, {}).setdefault(n, Counter()).update(s_vf41[t][n])
        for k, v in s_glob.items():
            glob.setdefault(k, v)
    missing = [f"{part} {t:#x}/{vt:#x}" for t, vt in KEYS for part, have in
               (("entry", entry), ("vf39 config", cfgblock), ("vf41 configs", first41)) if (t, vt) not in have]
    need = ["mover", "gk", "g81d0", "travcfg", "f3c610"]
    missing += [k for k in need if k not in glob]
    if missing:
        sys.exit(f"not in these sessions: {missing}")
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"TSAIR020")
        for k in KEYS:
            drv, data = entry[k]
            f.write(drv + data + cfgblock[k])
            for name in VF41_CFG:
                f.write(first41[k][name])
        gk, cfg = glob["gk"], glob["travcfg"]
        f.write(gk[0:4] + gk[8:12] + glob["g81d0"] + fields(cfg, HEAD_CFG) + glob["f3c610"] + fields(cfg, TAIL_CFG)
                + glob["mover"])
    print(f"{out}:")
    for k in KEYS:
        spread = ", ".join(f"{n} {len(c)} distinct in {sum(c.values())}" for n, c in vf41[k].items())
        print(f"  type {k[0]:#x} {k[1]:#x}: {spread}")


if __name__ == "__main__":
    main()

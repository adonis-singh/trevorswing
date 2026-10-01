#!/usr/bin/env python3
"""Airborne-state snapshot for the GTA host (msm2host/air.cpp), taken from an MSM2 recording (state-machine.spec
dumps). Per hosted jump type the host starts each state from the driver and transition data MSM2 had at that
state's first OnEnter, and answers the config calls with what MSM2 returned in that state.

  airtuning.py <out> <session>...   each part from the first listed session that has it

File (little endian): "TSAIR008", then for SwingJump (type 0x11, HeroStateJumpLocal_OnEnter), Jump (type 0,
HeroStateJumpLocal_OnEnter), Fall (type 0xb, HeroStateFallLocal_OnEnter), the web zip's exit jump (SwingJump
type 0x12), the point launch's jump (Jump type 0x2c, testset/point_launch), the air trick (HeroStateAirTrick2Local
type 0x38, testset/air_tricks; its OnEnter 0x12c3ba0 calls HeroStateJumpLocal_OnEnter), the wall jump (Jump type 0x14,
testset/swing_walls), HeroStateJumpOverLedgeLocal (type 7, dev/corners_turns; its OnEnter 0x12f35c0 calls
HeroStateJumpLocal_OnEnter), the wall crawl's jump (Jump type 0x18, TM vf90 0x1112330, testset/zip_wall) and the swing
kick's windup HeroStateMeleeAirLocal (type 0x39, dev/swingkick-1; its OnEnter 0x12444a0 calls
HeroStateJumpLocal_OnEnter) in that order:
  driver pre-state 0x3c0, transition data 0xb0,
  driver +0x268..+0x2e4 (0x7c) and +0x35c (u32) after the state's first Motion (vf39 entity config),
  vf20 config 0x70, vf21 config 0x28, 0xf3c540 config 0x60 at the first vf41 (Fall: driver +0x358 0x3e or 0xb)
  and processor 0x4e8 (0x119f3f0) at the first Motion,
then globals 0x99c181c (stick min, f32) and 0x99c1824 (stick dead zone, f32), 0x99e81d0 (ceiling margin, f32),
HeroTraversalConfig +0x1fe0 (f32) and +0x1f78 (0x10, dive config), 0xf3c610 config +0x10 of the first
TransitionFall (f32), 0xf3c610(actor, 0xc) +0x10 (JumpConfigs.DiveJumpSpeed.StandardData.RunSpeedMaxMax, f32; from the
extracted config), HeroTraversalConfig +0x68..+0x77 (StandardFallGravity, StandardFallTerminalVelocity,
StandardFallTerminalVelocityMax, StandardFallTermVelAccel; not in the recordings: from the extracted config
data/msm2/configs/core/traversal.txt), JumpConfigs.WallAttachJumpConfig.StandardData JumpHeight, TimeToPeak,
TimeToFall (0xf3c0d0(actor, 0x18) +0x20..+0x2b) and JumpConfigs.WallAttachJumpSpeed.StandardData RunSpeedMaxMin,
MinLaunchSpeed (0xf3c610(actor, 0x18) +0xc, +0x28; both from the extracted config, which gives neither block override data), and
the MoverStandard 0x690 at the first SwingJump vf41.
"""
import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "harness"))
import recording  # noqa: E402
from tuning import records  # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
TRAVERSAL_CONFIG = ROOT / "data/msm2/configs/core/traversal.txt"
DIVE_JUMP_SPEED = "JumpConfigs.DiveJumpSpeed.StandardData.RunSpeedMaxMax"
FALL_SPEED = ["StandardFallGravity", "StandardFallTerminalVelocity", "StandardFallTerminalVelocityMax",
              "StandardFallTermVelAccel"]
WALL_ATTACH = [f"JumpConfigs.WallAttachJumpConfig.StandardData.{n}" for n in ("JumpHeight", "TimeToPeak", "TimeToFall")] + \
              [f"JumpConfigs.WallAttachJumpSpeed.StandardData.{n}" for n in ("RunSpeedMaxMin", "MinLaunchSpeed")]
# (type, OnEnter hook, driver vtable RVA)
KINDS = [(0x11, "HeroStateJumpLocal_OnEnter", 0x5462ca8), (0, "HeroStateJumpLocal_OnEnter", 0x5446e00),
         (0xb, "HeroStateFallLocal_OnEnter", 0x5454e08), (0x12, "HeroStateJumpLocal_OnEnter", 0x5462ca8),
         (0x2c, "HeroStateJumpLocal_OnEnter", 0x5446e00), (0x38, "HeroStateJumpLocal_OnEnter", 0x54531e0),
         (0x14, "HeroStateJumpLocal_OnEnter", 0x5446e00), (7, "HeroStateJumpLocal_OnEnter", 0x5457808),
         (0x18, "HeroStateJumpLocal_OnEnter", 0x5446e00), (0x39, "HeroStateJumpLocal_OnEnter", 0x5449158)]
# Fall (0xb) runs with the config of jump type driver +0x358 (vf20 0x12e99e0, vf21 0x12e9a80); +0x358 == 0x3e
# (TransitionFall's default request) and +0x358 == 0xb (the swing-fail dive's fall) both select the Fall config.
FALL_OWN_CONFIG = (0x3e, 0xb)
VF41_CFG = {"JumpLocal_vf20": ("post cfg", 0x70), "JumpLocal_vf21": ("post cfg", 0x28),
            "fn_f3c540": ("post cfg", 0x60), "fd_proc": ("post proc", 0x4e8)}


def scan(src, entry, cfgblock, vf41, first41, glob):
    hooks, labels = {}, {}
    stacks = {}  # tid -> [(name, seq, pre dumps)]
    have = set(entry)
    with open(src / "rec.bin", "rb") as f:
        (base,) = struct.unpack_from("<Q", f.read(16), 8)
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
                t = d["pre data"][0x91]
                vt = struct.unpack_from("<Q", d["pre drv"], 0)[0] - base
                if (t, name, vt) in KINDS and t not in entry:
                    entry[t] = (d["pre drv"][:0x3c0], d["pre data"][:0xb0])
                    print(f"  type {t:#x} entry from {src}")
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
            t = struct.unpack_from("<I", pre["pre drv"], 0x354)[0]
            post = d["post drv"]
            if t in entry and t not in have and t not in cfgblock and post[0x360] == 1:
                cfgblock[t] = post[0x268:0x2e4] + post[0x35c:0x360]
        elif name in VF41_CFG and enclosing41 is not None:
            t, sub = struct.unpack_from("<II", enclosing41[2]["pre drv"], 0x354)
            if t in have or (t == 0xb and sub not in FALL_OWN_CONFIG):
                continue
            label, size = VF41_CFG[name]
            v = d[label][:size]
            vf41.setdefault(t, {}).setdefault(name, Counter())[v] += 1
            first41.setdefault(t, {}).setdefault(name, v)
        elif name == "GetHeroTraversalConfig":
            if "post c1fe0" in d:
                glob.setdefault("c1fe0", d["post c1fe0"])
            if "post cfg" in d:
                glob.setdefault("dive", d["post cfg"][:0x10])
        elif name == "fn_f3c610" and st and st[-1][0] == "TM_TransitionFall":
            glob.setdefault("f3c610", d["post cfg"][0x10:0x14])


def traversal(names):
    vals = {}
    for line in TRAVERSAL_CONFIG.read_text().splitlines():
        name, _, rest = line.partition(" = ")
        if name in names:
            vals[name] = float(rest.split("\t")[0])
    return struct.pack(f"<{len(names)}f", *(vals[n] for n in names))


def main():
    out = Path(sys.argv[1])
    entry, cfgblock, vf41, first41, glob = {}, {}, {}, {}, {}
    for session in sys.argv[2:]:
        s = Path(session)
        scan(s if s.is_absolute() else ROOT / "data/recordings" / s, entry, cfgblock, vf41, first41, glob)
    missing = [f"{part} {t:#x}" for t, _, _ in KINDS for part, have in
               (("entry", entry), ("vf39 config", cfgblock), ("vf41 configs", first41)) if t not in have]
    need = ["mover", "gk", "g81d0", "c1fe0", "dive", "f3c610"]
    missing += [k for k in need if k not in glob]
    if missing:
        sys.exit(f"not in these sessions: {missing}")
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"TSAIR008")
        for t, _, _ in KINDS:
            drv, data = entry[t]
            f.write(drv + data + cfgblock[t])
            for name in VF41_CFG:
                f.write(first41[t][name])
        gk = glob["gk"]
        f.write(gk[0:4] + gk[8:12] + glob["g81d0"] + glob["c1fe0"] + glob["dive"] + glob["f3c610"] + traversal([DIVE_JUMP_SPEED]) + traversal(FALL_SPEED)
                + traversal(WALL_ATTACH) + glob["mover"])
    print(f"{out}:")
    for t, _, _ in KINDS:
        spread = ", ".join(f"{n} {len(c)} distinct in {sum(c.values())}" for n, c in vf41[t].items())
        print(f"  type {t:#x}: {spread}")


if __name__ == "__main__":
    main()

"""Checks the blend-in time rule (docs/anim.md section 8.1) on recorded requests.

For every request made by the HeroStateSwing processor the engine's AnimGraph_BlendTime (0x28cff60) calls
anim_blendin on the new instance (its class blend times, words 14..17) and anim_blendout on each previous
instance (its class transition table), the layer's current instance last. The seconds it passes in xmm1 to
anim_blendin must equal the rule: the current instance's transition entry for the new class if it has one, else
word 14.

usage: python3 anim/blend_rule_check.py <session dir>...
"""
import pickle
import struct
import sys
from collections import Counter
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "harness"))
sys.path.insert(0, str(REPO / "re"))
import recording  # noqa: E402
from msm2 import img  # noqa: E402

NAMES = pickle.loads((REPO / "data/anim/animset_names.pkl").read_bytes())[0]
IMG = img()
BLEND_TIME = 0x28cff60
SWING_LO, SWING_HI = 0x1328000, 0x1330000


def name(h):
    return NAMES.get(h, hex(h))


def check(path):
    rec = recording.load(path, hooks={"anim_request", "anim_blendin", "anim_blendout"})
    hname = {h.id: h.name for h in rec.hooks.values()}
    labels = {h.id: {d.id: d.label for d in h.dumps} for h in rec.hooks.values()}
    rows, bad = Counter(), 0
    pending = None
    for c in rec.calls + [None]:
        if c is not None:
            d = {labels[c.hook][x.id]: x.data for x in c.dumps if x.ok}
            if "regs" not in d:
                continue
            r = recording.regs(d["regs"])
            ret = struct.unpack("<Q", d["ret"])[0] - rec.image_base
            n = hname[c.hook]
        if pending and (c is None or n == "anim_request" or c.frame != pending["frame"]):
            new, bt, secs, trans = pending["new"], pending["bt"], pending["secs"], pending["trans"]
            if bt is not None:
                hit = [trans[-1]] if trans and new in trans[-1] else []
                want = hit[0][new] if hit else bt[0]
                why = "transition" if hit else "word 14"
                ok = struct.pack("<f", want) == struct.pack("<f", secs)
                bad += not ok
                if not ok:
                    print(f"  frame {pending['frame']}: {name(new)} engine {secs:.4f}, rule {want:.4f} ({why}); "
                          f"class words {[round(x, 3) for x in bt]}, previous transitions "
                          f"{[{name(h): round(v, 3) for h, v in t.items() if h == new} for t in trans]}")
                rows[(name(new), why, round(want, 3), ok)] += 1
            pending = None
        if c is None:
            break
        if n == "anim_request" and SWING_LO <= ret < SWING_HI:
            pending = {"frame": c.frame, "new": r["r8"] & 0xffffffff, "bt": None, "secs": None, "trans": []}
        if pending and n in ("anim_blendin", "anim_blendout") and IMG.func_of(ret)[0] == BLEND_TIME:
            cls = struct.unpack("<I", d["cls"])[0]
            if n == "anim_blendin" and cls == pending["new"] and pending["bt"] is None:
                pending["bt"] = struct.unpack("<4f", d["bt"])
                pending["secs"] = struct.unpack("<f", r["xmm"][1][:4])[0]
            elif n == "anim_blendout" and pending["bt"] is not None:
                nt = struct.unpack("<H", d["ntr"])[0]
                pending["trans"].append(dict(struct.unpack_from("<If", d["trans"], 8 * i) for i in range(min(nt, 64))))
    print(path)
    for (cls, why, secs, ok), k in sorted(rows.items()):
        print(f"  {cls:45s} {why:10s} {secs:.3f} x{k} {'ok' if ok else 'MISMATCH'}")
    return bad


def main():
    bad = sum(check(p) for p in sys.argv[1:])
    print("mismatches:", bad)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()

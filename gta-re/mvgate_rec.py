#!/usr/bin/env python3
"""Tag weight gate calls of the player's clips in a gate_<name> recording (specs mvgate + mvsync).

  mvgate_rec.py <session> [a b]

Per gate call (0x1fc8080): frame, call site, threshold, mode, result, the weight the gate reached, the clip
(named through the session's synchronizer targets, which share the clip pointer) and its phase, the tag
property name, then the node chain from the clip's parent up to the first node of type 30 or 31: the type,
for Blend (5) the weight and whether the walked child is child 0 (c0) and the node has a filter (f), for
BlendN (13) the first three child weights. Calls on clips no player synchronizer holds are skipped.
"""
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import recording as R  # noqa: E402
from mvsync_rec import identify, known_clips, targets  # noqa: E402


def player_clips(rec):
    """clip pointer -> name, from every synchronizer target whose clip identifies as one of Trevor's."""
    hook = next(h for h in rec.hooks.values() if h.name == "sync_pf")
    label = {d.id: d.label for d in hook.dumps}
    known = known_clips()
    out = {}
    for c in rec.calls:
        if c.hook != hook.id or c.phase != 0:
            continue
        for x in targets({label[d.id]: d.data for d in c.dumps if d.ok}, True):
            nm = identify(known, x)
            if nm:
                out[x["clip"]] = nm.split()[1]
    return out


def chain(dumps):
    out, prev = [], dumps["c"]
    for k in range(1, 13):
        a = dumps.get(f"a{k}")
        if a is None:
            break
        typ = a.data[0xd]
        s = str(typ)
        if typ == 5:
            first = struct.unpack_from("<Q", a.data, 0x10)[0]
            s += f"(w={struct.unpack_from('<f', a.data, 0x60)[0]:.4f}{' c0' if first == prev.addr else ''}"
            s += f"{' f' if struct.unpack_from('<Q', a.data, 0x50)[0] else ''})"
        elif typ == 13:
            s += "(" + ",".join(f"{struct.unpack_from('<f', a.data, 0x40 + 16 * i)[0]:.3f}" for i in range(3)) + ")"
        out.append(s)
        if typ in (30, 31):
            break
        prev = a
    return " ".join(out)


def main():
    rec = R.load(str(REPO / "data/recordings/gta" / sys.argv[1]), {"mv_gate", "sync_pf"})
    a, b = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (0, 1 << 62)
    names = player_clips(rec)
    hook = next(h for h in rec.hooks.values() if h.name == "mv_gate")
    label = {d.id: d.label for d in hook.dumps}
    pre = {}
    for c in rec.calls:
        if c.hook != hook.id or not a <= c.frame <= b:
            continue
        dumps = {label[x.id]: x for x in c.dumps if x.ok}
        if c.phase == 0:
            pre[(c.tid, c.seq)] = dumps
            continue
        d0 = pre.pop((c.tid, c.seq))
        cp = d0["cp"].data
        clip = struct.unpack_from("<Q", cp, 0)[0]
        if clip not in names:
            continue
        r0, r1 = R.regs(d0["regs"].data), R.regs(dumps["regs"].data)
        thr = struct.unpack_from("<f", r0["xmm"][1], 0)[0]
        site = struct.unpack_from("<Q", d0["ret"].data, 0)[0] & 0xffffff
        prop = struct.unpack_from("<I", d0["prop"].data, 0x28)[0] if "prop" in d0 else 0
        dur = struct.unpack_from("<f", cp, 0x48)[0]
        ph0, ph1 = struct.unpack_from("<f", cp, 0x34)[0] / dur, struct.unpack_from("<f", cp, 0x28)[0] / dur
        w = struct.unpack_from("<f", dumps["w"].data, 0)[0]
        print(f"{c.frame} {site:x} thr={thr:g} mode={r0['r9'] & 0xffffffff} -> {r1['rax'] & 0xff} w={w:.5f} "
              f"{names[clip]} ph {ph0:.4f}..{ph1:.4f} prop {prop:08x} | {chain(d0)}")


main()

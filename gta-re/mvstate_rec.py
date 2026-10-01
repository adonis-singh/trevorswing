#!/usr/bin/env python3
"""The player's MoVE state machine changes in a sync_* recording (mvsync.spec mv_state, mvparams.spec mv_float npo).

  mvstate_rec.py <session> [first_frame last_frame]

mv_state records every state build of every motion tree: the forced change (0x1fccd60) and transition starts
(0x1fcda90). A tree's machines share node +0x48 (the network's parameter buffers); the player's trees are those whose
+0x48 value one of the player's network players (mv_float npo) holds: the motion task makes a new one on landing or
aiming, numbered by address; pedmotion's network player (CTaskMotionPed's SetFloat calls) is one of them. Prints per frame: tree, forced or transition (duration), machine id, current state id
-> new state id.
"""
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "harness"))
import recording as R  # noqa: E402

FORCED, TRANSITION = 0x1fcceba, 0x1fcdaca


def labelled(rec, c):
    h = rec.hooks[c.hook]
    label = {d.id: d.label for d in h.dumps}
    return {label[x.id]: x for x in c.dumps if x.ok}


def main():
    session = sys.argv[1]
    lo, hi = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (0, 1 << 62)
    rec = R.load(REPO / f"data/recordings/gta/{session}", {"mv_state", "mv_float"})
    players = set()  # 8-byte values held by the player's network player
    states = []
    for c in rec.calls:
        name = rec.hooks[c.hook].name
        d = labelled(rec, c)
        if name == "mv_float" and "npo" in d:
            b = d["npo"].data
            players.update(struct.unpack_from("<Q", b, o)[0] for o in range(0, len(b) - 7, 8))
        elif name == "mv_state" and "sm" in d:
            states.append((c.frame, d))
    trees = {struct.unpack_from("<Q", d["sm"].data, 0x48)[0] for _, d in states}
    mine = sorted(trees & players)
    if not mine:
        sys.exit(f"{session}: no motion tree held by the player's network player ({len(trees)} in total)")
    for frame, d in states:
        tree = struct.unpack_from("<Q", d["sm"].data, 0x48)[0]
        if tree not in mine or not lo <= frame <= hi:
            continue
        ret = struct.unpack_from("<Q", d["ret"].data)[0] - rec.image_base
        sm = struct.unpack_from("<I", d["smdef"].data, 4)[0]
        cur = struct.unpack_from("<I", d["cur"].data, 4)[0]
        new = struct.unpack_from("<I", d["new"].data, 4)[0]
        if ret == FORCED:
            how = "forced"
        elif ret == TRANSITION:
            flags, _, dur = struct.unpack_from("<IIf", d["tr"].data)
            how = f"trans {dur:.3f} flags {flags:08x}"
        else:
            sys.exit(f"frame {frame}: mv_state from 0x{ret:x}")
        print(f"{frame} tree {mine.index(tree)} {how:28} sm {sm:08x}  {cur:08x} -> {new:08x}")


if __name__ == "__main__":
    main()

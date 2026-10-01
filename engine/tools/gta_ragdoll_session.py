#!/usr/bin/env python3
"""engine-ambient's GTA probe of the RAGE side of the player's ragdoll (docs/re-gta/ragdoll.md): under the gta5 lock,
boots GTA with the TrevorSwingRE hook, loads the frame and ragdoll specs and records rag_probe: Trevor (invincible)
at Legion Square, SET_PED_TO_RAGDOLL for 20 s. Once he is ragdolled it captures one contact solve for
tse_solver_replay (data/recordings/gta/rag_solve: the recording with the held call, pre.bin, post.bin). Then it sets
one hardware write watchpoint at a time on the articulated body (link velocities, link 0, joint 0 and the joints'
muscle fields, the ragdoll inst's matrix) and writes the writers with their callers to
data/recordings/gta/rag_probe/watch.txt. Then it stops the game.

  python3 engine/tools/gta_ragdoll_session.py

Needs build/ambient/engine/tse_solver_replay. Exit code 3 if another agent holds the lock.
"""
import os
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import ctl  # noqa: E402
import gtactl  # noqa: E402
import session  # noqa: E402

OWNER = "engine-ambient"
NAME = "rag_probe"
PED = "[[img+0x434a958]+8]"
INST = f"[{PED}+0x1430]"
BODY = f"[[{INST}+0x68]+0x190]"
VEL = f"[{BODY}+0x178]"
WATCHES = [
    ("link0 angular velocity", VEL),
    ("link0 linear velocity", f"{VEL}+0x10"),
    ("link5 linear velocity", f"{VEL}+0xb0"),
    ("body +0x8", f"{BODY}+0x8"),
    ("link0 +0x30", f"[{BODY}+0x10]+0x30"),
    ("joint0 +0x20", f"[{BODY}+0xc8]+0x20"),
    ("joint0 muscle target, three axes +0x430", f"[{BODY}+0xc8]+0x430"),
    ("joint0 muscle target, one axis +0x204", f"[{BODY}+0xc8]+0x204"),
    ("joint1 muscle strength, three axes +0x410", f"[{BODY}+0xd0]+0x410"),
    ("ragdoll inst matrix position", f"{INST}+0x50"),
    ("active inst ped +0x30", f"{PED}+0x30"),
]
SOLVE = REPO / "data/recordings/gta/rag_solve"
REPLAY = REPO / "build/ambient/engine/tse_solver_replay"
ROUNDS = 200


def peek_pages(pages, base, out):
    """Appends {u64 page, u64 unreadable, 4096 bytes} per live page to out; returns the readable pages' bytes."""
    got = {}
    with out.open("ab") as f:
        for page in sorted(pages):
            d = page - base
            try:
                data = bytes.fromhex(ctl.send("peek", f"img+{d:#x}" if d >= 0 else f"img-{-d:#x}", "4096").split()[2])
                f.write(struct.pack("<QQ", page, 0) + data)
                got[page] = data
            except RuntimeError as e:
                if "unreadable" not in str(e):
                    raise
                f.write(struct.pack("<QQ", page, 1) + bytes(4096))
    return got


def capture_solve():
    """Holds the simulator step's first solve and reads the pages the original solver needs on it (pre.bin, rounds of
    tse_solver_replay --missing, each with the heap pages the new pages point to), then holds the step's next call
    and reads the same pages again (post.bin)."""
    _, base, size = ctl.send("base").split()
    base, size = int(base, 16), int(size, 16)
    pre, post, miss = SOLVE / "pre.bin", SOLVE / "post.bin", SOLVE / "missing.txt"
    ctl.send("rec_start", SOLVE.name)
    print("held sim_solve", ctl.send("hold", "sim_solve"), flush=True)
    ctl.send("rec_stop")
    pre.unlink(missing_ok=True)
    post.unlink(missing_ok=True)
    pre.touch()
    have = set()
    for r in range(ROUNDS):
        p = subprocess.run([str(REPLAY), str(SOLVE), "--missing", str(miss)], capture_output=True, text=True,
                           timeout=600)
        if p.returncode not in (0, 1):
            raise RuntimeError(f"tse_solver_replay failed ({p.returncode}): {p.stdout[-2000:]} {p.stderr[-2000:]}")
        print(f"round {r}: {' / '.join(p.stdout.strip().splitlines()[-2:])}", flush=True)
        want = {int(x, 16) for x in miss.read_text().split()} - have
        if not want:
            break
        fetched = peek_pages(want, base, pre)
        have |= want
        ptrs = {v & ~0xfff for data in fetched.values() for v in struct.unpack("<512Q", data)
                if v % 8 == 0 and 0x10000 <= v < 0x800000000000 and not base <= v < base + size} - have
        peek_pages(ptrs, base, pre)
        have |= ptrs
    else:
        raise RuntimeError(f"the solve still needs pages after {ROUNDS} rounds")
    ctl.send("rec_start", SOLVE.name + "_post")
    print("held sim_after_solve", ctl.send("hold", "sim_after_solve"), flush=True)
    peek_pages(have, base, post)
    ctl.send("release")
    ctl.send("rec_stop")
    print(f"solve: {len(have)} pages", flush=True)


def main():
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    out = REPO / "data/recordings/gta" / NAME / "watch.txt"
    try:
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in ("frame", "ragdoll"):
            ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec"))
        session.reset()
        gtactl.send("god 1")
        gtactl.send("ragdoll 1")
        ctl.send("wait_frames", "60")
        ctl.send("rec_start", NAME)
        ctl.send("wait_frames", "30")
        gtactl.send("native PLAYER_PED_ID i")
        print("ragdoll ->", gtactl.send("native SET_PED_TO_RAGDOLL b l: i:20000 i:20000 i:0 b:0 b:0 b:0"), flush=True)
        ctl.send("wait_frames", "20")
        print(NAME, ctl.send("rec_stop"), flush=True)
        capture_solve()
        ctl.send("rec_start", NAME + "_watch")
        lines = []
        for label, expr in WATCHES:
            reply = ctl.send("watchw", expr, "8", "1500", timeout=30)
            print(label, "->", reply[:300], flush=True)
            lines.append(f"{label}\t{expr}\t{reply}")
        ctl.send("wait_frames", "60")
        print(NAME, ctl.send("rec_stop"), "state:", gtactl.send("state"), flush=True)
        out.write_text("\n".join(lines) + "\n")
    finally:
        session.stop()


if __name__ == "__main__":
    if subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER]).returncode != 0:
        sys.exit(3)
    main()

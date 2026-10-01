#!/usr/bin/env python3
"""engine-world's GTA recording session with the TrevorSwingRE hook DLL (gta-re/session.py's start/reset/stop under
the gta5 lock owner engine-world): loads frame, loco, phys, mover, clipeval and pedphys specs, records the locomotion
pads of gta-re/pads/testset as data/recordings/gta/ew_<pad> with the wanted level held at 0, fetches the page
snapshot, puts write watchpoints on the ped's ground contact and on the ped physics inputs (WATCH, into
data/engine/re/pedwatch.txt), stops the game.

  python3 engine/tools/gta_ew_session.py [pad ...] [rayset.json ...]
      pads default to walk_stop run_stop sprint_stop turns terrain; each rayset is fired after the snapshot
      (gta_rays.py run) into data/engine/rays/<rayset>_session/rays_gta.tsv
  python3 engine/tools/gta_ew_session.py --watch
      only the watchpoints (no pads, no snapshot)
"""
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "engine/tools"))
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.append(str(REPO / "harness"))
import ctl  # noqa: E402
import gtactl  # noqa: E402
import gta_rays  # noqa: E402
import recording  # noqa: E402
import session  # noqa: E402

OWNER = "engine-world"
SPECS = ["frame", "loco", "phys", "mover", "clipeval", "pedphys"]
PADS = REPO / "gta-re/pads/testset"


SNAP = REPO / "data/recordings/gta/ew_snapshot.bin"
TRACER = REPO / "build/ew/engine/tse_ped_dump_trace"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"
# pedphys.spec hooks with no translation yet, run on the exe by the snapshot fetch
UNTRANSLATED = ["pp_mover", "pp_impacts"]


def fetch_snapshot(names, rounds=40):
    """Pages the ped physics step needs beyond the recordings: run each recording's whole step (tse_ped_dump_trace
    --loop, the run ped_image.py captures from) and the untranslated hooks on the exe (UNTRANSLATED, per hook), read
    every page they report missing from the live game with peek, repeat until nothing new is missing. Missing
    pages are zero-filled while they are missing, so a round can ask
    for pages a later round no longer needs (the free-list walk at 0x105c341 runs through zero pages). Heap
    addresses are this game process's, so this runs in the session that recorded them."""
    base = int(ctl.send("base").split()[1], 16)
    have = set()
    if SNAP.exists():
        SNAP.unlink()
    scratch = REPO / "data/scratch/engine-world"
    scratch.mkdir(parents=True, exist_ok=True)
    miss, loop = scratch / "miss.txt", scratch / "loop.txt"
    for r in range(rounds):
        want = set()
        for n in names:
            for mode in [["--loop", str(loop)]] + [["--hook", h] for h in UNTRANSLATED]:
                p = subprocess.run([str(TRACER), str(REPO / f"data/recordings/gta/ew_{n}"), str(DUMP), "--snap",
                                    str(SNAP), *mode, "--missing", str(miss)],
                                   capture_output=True, text=True, errors="replace", timeout=1800)
                if p.returncode != 0:
                    print(f"round {r} {n} {mode[1]}: tracer failed ({p.returncode}): {p.stderr.strip()}", flush=True)
                    return
                print(f"round {r} {n} {mode[1]}: {p.stdout.splitlines()[-1]}", flush=True)
                want |= {int(x, 16) for x in miss.read_text().split()}
        want -= have
        if not want:
            break
        with SNAP.open("ab") as f:
            for p in sorted(want):
                d = p - base
                try:
                    data = bytes.fromhex(ctl.send("peek", f"img+{d:#x}" if d >= 0 else f"img-{-d:#x}", "4096").split()[2])
                    f.write(struct.pack("<QQ", p, 0) + data)
                except RuntimeError as e:
                    if "unreadable" not in str(e):
                        raise
                    f.write(struct.pack("<QQ", p, 1) + bytes(4096))
        have |= want
        print(f"round {r}: fetched {len(want)} pages, {len(have)} in the snapshot", flush=True)


PED = "[[img+0x434a958]+8]"
# words the ped physics translations read that other GTA code writes between their calls (ped_dump_trace --loop
# and --access on the 08:29 recordings, docs/re-gta/ped-physics.md)
# ped +0x340..+0x348 and +0x15b4 (the ground position) change between ProcessPhysics and the write-back
WATCH = [(f"ped+{o:#x}", f"{PED}+{o:#x}") for o in (0x340, 0x348, 0x15b4, 0x8, 0xdc, 0x320, 0x564, 0x588, 0x5b0,
                                                     0x1090, 0x1134, 0x14a0, 0x15c0, 0x1638)] + \
        [("ped_50+0x0", f"[{PED}+0x50]"), ("ped_50+0x60", f"[{PED}+0x50]+0x60"),
         ("motion_task+0x38", f"[{PED}+0x1898]+0x38"), ("motion_task+0x2ac", f"[{PED}+0x1898]+0x2ac"),
         ("motion_task+0x2b0", f"[{PED}+0x1898]+0x2b0"), ("ped_inst+0x50", f"[{PED}+0x30]+0x50"),
         ("pp_1290+0x104", f"[{PED}+0x1290]+0x104"),
         # collider from the simulator's pool on activation, cleared when the ped sleeps; level entry inst | state
         ("p50+0x50", f"[{PED}+0x50]+0x50"),
         ("lvl_inst+0x20", f"[[img+0x44696b8]+0x50]+0x30*w[[{PED}+0x30]+0x18]+0x20")] + \
        [(f"g{a:x}", f"img+{a:#x}") for a in (0x28d4b60, 0x2e97268, 0x2e97274, 0x2e97278, 0x2e9727c, 0x4353a8c)]


def last_iterator(name):
    """The contact iterator (pp_impacts pre dump 'iter') of the last pp_impacts call in recording ew_<name>."""
    b = recording._map(REPO / f"data/recordings/gta/ew_{name}")
    hid = did = it = None
    o = 32
    while o + 8 <= len(b):
        typ, ln = struct.unpack_from("<II", b, o)
        p = o + 8
        if typ == recording.HOOKDEF:
            h = struct.unpack_from("<I", b, p)[0]
            hname, q = recording._str(b, p + 13)
            if hname == "pp_impacts":
                hid = h
                (nd,) = struct.unpack_from("<H", b, q)
                q += 2
                for _ in range(nd):
                    d, phase = struct.unpack_from("<HB", b, q)
                    label, q = recording._str(b, q + 8)
                    _, q = recording._str(b, q)
                    if label == "iter" and phase == 0:
                        did = d
        elif typ == recording.CALL and struct.unpack_from("<IB", b, p) == (hid, 0):
            (nd,) = struct.unpack_from("<H", b, p + 36)
            q = p + 38
            for _ in range(nd):
                d, _, _, ln2 = struct.unpack_from("<HBBI", b, q)
                if d == did:
                    it = bytes(b[q + 16:q + 16 + ln2])
                q += 16 + ln2
        o = p + ln
    return it


def contact_watch(ms="1500"):
    """Write watchpoints on the ped's ground contact while it walks (a standing ped gets no pp_impacts calls): the
    current manifold (iterator +0x10, a pool object; the iterator's lists are rebuilt each step) of the last
    pp_impacts call in 60 recorded frames (its contact count +0xfc) and its first contact (normal +0x50), to find the
    simulator code that makes them; lines 'manifold+0xfc' and 'contact0+0x50' in data/engine/re/pedwatch.txt."""
    session.reset()
    pad = REPO / "data/scratch/engine-world/contact.pad"
    pad.write_text("600 - 0 0 0 32767 0 0\n60 - 0 0 0 0 0 0\n")
    ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
    ctl.send("script", str(pad))
    ctl.send("wait_frames", "60")
    ctl.send("rec_start", "ew_contact")
    ctl.send("wait_frames", "60")
    ctl.send("rec_stop")
    it = last_iterator("contact")
    shutil.rmtree(REPO / "data/recordings/gta/ew_contact")
    base = int(ctl.send("base").split()[1], 16)

    def expr(a):
        return f"img+{a - base:#x}" if a >= base else f"img-{base - a:#x}"

    def peek8(a):
        return struct.unpack("<Q", bytes.fromhex(ctl.send("peek", expr(a), "8").split()[2]))[0]

    m = struct.unpack_from("<Q", it, 0x10)[0]
    inst = struct.unpack("<Q", bytes.fromhex(ctl.send("peek", f"{PED}+0x30", "8").split()[2]))[0]
    pair = (peek8(m + 0xa0), peek8(m + 0xa8))
    print(f"manifold {m:#x} insts {pair[0]:#x} {pair[1]:#x}, ped inst {inst:#x}", flush=True)
    out = REPO / "data/engine/re/pedwatch.txt"
    for label, a, size in (("manifold+0xfc", m + 0xfc, "1"), ("contact0+0x50", peek8(m + 0x60) + 0x50, "4")):
        reply = ctl.send("watchw", expr(a), size, ms, timeout=60)
        with out.open("a") as f:
            f.write(f"{label} manifold={m:#x} insts={pair[0]:#x},{pair[1]:#x} ped_inst={inst:#x} {reply}\n")
        print(label, reply, flush=True)
    ctl.send("wait_script", timeout=120)


def watch(ms="1500"):
    """Hardware write watchpoints (watchw) on each WATCH word while the player walks, runs and stops; writers with
    their callers are appended to data/engine/re/pedwatch.txt as they come, and words already there are skipped."""
    out = REPO / "data/engine/re/pedwatch.txt"
    out.parent.mkdir(parents=True, exist_ok=True)
    done = {l.split()[0] for l in out.read_text().splitlines()} if out.exists() else set()
    pad = REPO / "data/scratch/engine-world/watch.pad"
    pad.parent.mkdir(parents=True, exist_ok=True)
    cycle = ["120 - 0 0 0 32767 0 0", "60 - 0 0 0 0 0 0", "120 A 0 0 0 32767 0 0", "60 - 0 0 0 0 0 0",
             "120 - 0 0 23170 23170 0 0", "60 - 0 0 0 0 0 0"]
    pad.write_text("\n".join(["60 - 0 0 0 0 0 0"] + cycle * 25) + "\n")
    session.reset()
    print("  wanted 0 ->", gtactl.send("wanted 0"), flush=True)
    ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
    ctl.send("wait_frames", "30")
    ctl.send("script", str(pad))
    for name, expr in WATCH:
        if name in done:
            continue
        try:
            reply = ctl.send("watchw", expr, "4", ms, timeout=60)
        except RuntimeError as e:
            reply = f"error {e}"
        with out.open("a") as f:
            f.write(f"{name} {reply}\n")
        print(name, reply, flush=True)
    ctl.send("wait_script", timeout=900)


def main():
    args = sys.argv[1:]
    rays = [Path(a) for a in args if a.endswith(".json")]
    watch_only = "--watch" in args
    pads = [] if watch_only else [a for a in args if not a.endswith(".json")] or \
        ["walk_stop", "run_stop", "sprint_stop", "turns", "terrain"]
    session.OWNER = OWNER
    session.ENV = dict(os.environ, GTA_OWNER=OWNER)
    try:
        # the plugin from HEAD, built while this session holds the gta5 lock (no game has the DLL loaded): a DLL
        # older than the committed tuning files fails at boot
        subprocess.run([str(REPO / "gta/plugin/tools/build.sh")], check=True)
        session.start(False)
        for s in SPECS:
            print(s, ctl.send("load", str(REPO / f"gta-re/hook/specs/{s}.spec")), flush=True)
        print("maxwanted 0 ->", gtactl.send("maxwanted 0"), flush=True)
        for n in pads:
            session.reset()
            print("  wanted 0 ->", gtactl.send("wanted 0"), flush=True)
            setup = PADS / f"{n}.gtactl"
            if setup.exists():
                for line in setup.read_text().splitlines():
                    print(" ", line, "->", gtactl.send(line), flush=True)
            ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
            ctl.send("wait_frames", "30")
            ctl.send("rec_start", f"ew_{n}")
            ctl.send("script", str(PADS / f"{n}.pad"))
            ctl.send("wait_script", timeout=600)
            print(n, ctl.send("rec_stop"), flush=True)
        if pads:
            fetch_snapshot(pads)
        contact_watch()
        for r in rays:
            out = REPO / "data/engine/rays" / f"{r.stem}_session"
            out.mkdir(parents=True, exist_ok=True)
            os.environ["TS_SESSION_DIR"] = str(out)
            gta_rays.run(str(r))
        watch()
    finally:
        session.stop()


if __name__ == "__main__":
    subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER], check=True)
    main()

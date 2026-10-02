#!/usr/bin/env python3
"""engine-world's GTA recording session with the TrevorSwingRE hook DLL (gta-re/session.py's start/reset/stop under
the gta5 lock owner engine-world): loads frame, loco, phys, mover, clipeval, pedphys, pedtask and mvparams specs, records the locomotion
pads of gta-re/pads/testset as data/recordings/gta/ew_<pad> with the wanted level held at 0, dumps the game's memory
(data/recordings/gta/ew_memory.bin), captures the held calls of HELD while Trevor runs the HELD_PAD pad
(engine/tools/gta_held_step.py, for tse_ped_held_replay, into data/recordings/gta/ewh_<hook>[_<i>]), stops the game
and fetches the page snapshot from the dump; with --watch only the write watchpoints on the ped physics inputs (WATCH,
into data/engine/re/pedwatch.txt); with --bounds only the held static-bounds instancings after a teleport (BOUND_TP,
for tse_bound_held_replay, into data/recordings/gta/ewh_sb_set_<i>); with --dumps only, at each of DUMP_SPOTS, the
spot's rays and a memory dump (data/recordings/gta/ewd_<spot>_{rays.tsv,memory.bin}).

  python3 engine/tools/gta_ew_session.py [pad ...] [rayset.json ...]
      pads default to walk_stop run_stop sprint_stop turns terrain; each rayset is fired after the recordings
      (gta_rays.py run) into data/engine/rays/<rayset>_session/rays_gta.tsv
  python3 engine/tools/gta_ew_session.py --fetch [pad ...]
      only the snapshot fetch from the last session's memory dump (no game)
  python3 engine/tools/gta_ew_session.py --watch
      only the watchpoints (no pads, no snapshot)
  python3 engine/tools/gta_ew_session.py --bounds
      only the held static-bounds instancings (no pads, no snapshot)
  python3 engine/tools/gta_ew_session.py --dumps
      only the rays and memory dumps at DUMP_SPOTS (no pads, no snapshot)
"""
import json
import os
import struct
import subprocess
from concurrent.futures import ThreadPoolExecutor
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "engine/tools"))
sys.path.insert(0, str(REPO / "gta/harness"))
sys.path.insert(0, str(REPO / "gta-re"))
sys.path.append(str(REPO / "harness"))
import ctl  # noqa: E402
from gta_memory import GtaMemory  # noqa: E402
import gtactl  # noqa: E402
import gta_held_step  # noqa: E402
import gta_rays  # noqa: E402
import session  # noqa: E402

OWNER = "engine-world"
SPECS = ["frame", "loco", "phys", "mover", "clipeval", "pedphys", "pedtask", "mvparams", "bounds"]
PADS = REPO / "gta-re/pads/testset"


SNAP = REPO / "data/recordings/gta/ew_snapshot.bin"
MEMORY = REPO / "data/recordings/gta/ew_memory.bin"
TRACER = REPO / "build/engine/tse_ped_dump_trace"
HELD_REPLAY = REPO / "build/engine/tse_ped_held_replay"
# held calls, in the order of one frame: the narrow phase's player pairs (three consecutive calls), ProcessPhysics,
# the ground from the contacts, the write-back and the ground update
HELD = ["nf_pair", "nf_pair", "nf_pair", "pp_process", "pp_impacts", "pp_post", "pp_ground"]
HELD_PAD = "run_stop"
BOUND_REPLAY = REPO / "build/engine/tse_bound_held_replay"
# bounds.spec sb_set: the first BOUND_CALLS consecutive calls after the teleport, which streams Del Perro's map
# collision in (the plugin's tp starts a load scene of radius 200 around the target)
BOUND_CALLS = 4
# --dumps: the ray spots where the engine misses a hit of GTA's (gta_rays.py compare), as (rayset, spot)
DUMP_SPOTS = [("rayset1", "vespucci"), ("rayset2", "canals"), ("rayset2", "hawick"), ("rayset3", "u-13_-4")]
BOUND_TP = "tp -1600 -1050 13.1"
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"
# pedphys.spec and pedtask.spec hooks the snapshot fetch also runs per call on the exe (states the --loop run does not
# reach)
PER_CALL = ["pp_process", "pp_impacts", "nf_pair", "pp_mover", "tl_fsm", "tl_pre", "tl_post", "tl_signals", "tm_fsm",
            "tm_pre", "tm_post", "tm_f0", "tm_signals"]


def fetch_snapshot(names, settled=16):
    """Pages the ped physics step needs beyond the recordings: run each recording's whole step (tse_ped_dump_trace
    --loop, the run ped_image.py captures from) and the PER_CALL hooks on the exe one call at a time, read
    every page they report missing from the session's memory dump (a round's tracer runs 4 at a time; a run that
    fails is reported and left out of later rounds), repeat until a round asks for fewer than settled new pages (from round 4 on, each round adds a few pages of zero-page walks,
    03:02 board). Missing pages are zero-filled while they are missing, so a round can ask for pages a later round no
    longer needs (the free-list walk at 0x105c341 runs through zero pages). Heap addresses are this game process's,
    so the dump is the recording session's."""
    mem = GtaMemory(MEMORY)
    have = set()
    if SNAP.exists():
        SNAP.unlink()
    scratch = REPO / "data/scratch/engine-world"
    scratch.mkdir(parents=True, exist_ok=True)
    jobs = [(n, mode) for n in names for mode in ["--loop"] + PER_CALL]

    def run(job):
        n, mode = job
        miss = scratch / f"miss_{n}_{mode.strip('-')}.txt"
        args = ["--loop", str(scratch / f"loop_{n}.txt")] if mode == "--loop" else ["--hook", mode]
        p = subprocess.run([str(TRACER), str(REPO / f"data/recordings/gta/ew_{n}"), str(DUMP), "--snap", str(SNAP),
                            *args, "--missing", str(miss)], capture_output=True, text=True, errors="replace",
                           timeout=1800)
        return n, mode, p, miss

    for r in range(40):
        want = set()
        with ThreadPoolExecutor(4) as pool:
            for n, mode, p, miss in pool.map(run, list(jobs)):
                if p.returncode != 0:
                    print(f"round {r} {n} {mode}: tracer failed ({p.returncode}), dropped: {p.stderr.strip()}",
                          flush=True)
                    jobs.remove((n, mode))
                    continue
                print(f"round {r} {n} {mode}: {p.stdout.splitlines()[-1]}", flush=True)
                want |= {int(x, 16) for x in miss.read_text().split()}
        want -= have
        if len(want) < settled:
            print(f"round {r}: {len(want)} new pages, settled", flush=True)
            break
        with SNAP.open("ab") as f:
            for p in sorted(want):
                data = mem.page(p)
                f.write(struct.pack("<QQ", p, data is None) + (data or bytes(4096)))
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


def start_pad(n):
    session.reset()
    print("  wanted 0 ->", gtactl.send("wanted 0"), flush=True)
    setup = PADS / f"{n}.gtactl"
    if setup.exists():
        for line in setup.read_text().splitlines():
            print(" ", line, "->", gtactl.send(line), flush=True)
    ctl.send("live", "0", "0", "0", "0", "0", "0", "0")
    ctl.send("wait_frames", "30")


def held_captures():
    start_pad(HELD_PAD)
    ctl.send("script", str(PADS / f"{HELD_PAD}.pad"))
    ctl.send("wait_frames", "60")
    for i, hook in enumerate(HELD):
        name = f"ewh_{hook}_{HELD[:i].count(hook)}" if HELD.count(hook) > 1 else f"ewh_{hook}"
        gta_held_step.capture(REPO / "data/recordings/gta" / name, hook, HELD_REPLAY,
                              keep=i + 1 < len(HELD) and HELD[i + 1] == hook)
    ctl.send("wait_script", timeout=600)


def bound_captures():
    session.reset()
    for i in range(BOUND_CALLS):
        trigger = (lambda: print("tp ->", gtactl.send(BOUND_TP), flush=True)) if i == 0 else None
        gta_held_step.capture(REPO / "data/recordings/gta" / f"ewh_sb_set_{i}", "sb_set", BOUND_REPLAY, trigger=trigger,
                              keep=i + 1 < BOUND_CALLS)


def spot_dumps():
    for rayset, name in DUMP_SPOTS:
        spot = next(s for s in json.loads((REPO / "data/engine/rays" / f"{rayset}.json").read_text())["spots"]
                    if s["name"] == name)
        x, y, z = spot["tp"]
        print(name, "tp ->", gtactl.send(f"tp {x} {y} {z} 0", 60), flush=True)
        ctl.send("wait_frames", "120")
        with open(REPO / "data/recordings/gta" / f"ewd_{name}_rays.tsv", "w") as f:
            for i, (a, b, flags, opts) in enumerate(spot["rays"]):
                f.write(f"{name}\t{i}\t{gtactl.send('ray {} {} {} {} {} {} {} {}'.format(*a, *b, flags, opts))}\n")
        out = REPO / "data/recordings/gta" / f"ewd_{name}_memory.bin"
        print(name, "dump_memory", ctl.send("dump_memory", str(out), timeout=600), flush=True)


def main():
    args = sys.argv[1:]
    rays = [Path(a) for a in args if a.endswith(".json")]
    watch_only, bounds_only, dumps_only = "--watch" in args, "--bounds" in args, "--dumps" in args
    pads = [] if watch_only or bounds_only or dumps_only else \
        [a for a in args if not a.endswith(".json") and a != "--fetch"] or ["walk_stop", "run_stop", "sprint_stop", "turns", "terrain"]
    if "--fetch" in args:
        fetch_snapshot(pads)
        return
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
            start_pad(n)
            ctl.send("rec_start", f"ew_{n}")
            ctl.send("script", str(PADS / f"{n}.pad"))
            ctl.send("wait_script", timeout=600)
            print(n, ctl.send("rec_stop"), flush=True)
        if pads:
            print("dump_memory", ctl.send("dump_memory", str(MEMORY), timeout=600), flush=True)
            held_captures()
        for r in rays:
            out = REPO / "data/engine/rays" / f"{r.stem}_session"
            out.mkdir(parents=True, exist_ok=True)
            os.environ["TS_SESSION_DIR"] = str(out)
            gta_rays.run(str(r))
        if watch_only:
            watch()
        if bounds_only:
            bound_captures()
        if dumps_only:
            spot_dumps()
    finally:
        session.stop()
    if pads:
        fetch_snapshot(pads)


if __name__ == "__main__":
    if "--fetch" not in sys.argv:
        subprocess.run([sys.executable, str(REPO / "gta/harness/gtalock.py"), "lock", OWNER], check=True)
    main()

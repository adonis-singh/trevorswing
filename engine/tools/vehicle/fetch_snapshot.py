#!/usr/bin/env python3
"""Pages a recorded hook's calls need beyond their dumps, taken from the memory the drive's game process left
(data/recordings/gta/<name>/memory.bin, the hook's dump_memory right after the recording; no game needed).

  python3 engine/tools/vehicle/fetch_snapshot.py <recording name> [--hook NAME:RVA ...] [--calls N]

Runs the recorded calls of HOOKS on the original code (tse_vehphys_replay --missing --memory memory.bin: every page
the snapshot lacks holds memory.bin's bytes under the dumps, and the ones a call used are listed), appends the listed
pages to data/recordings/gta/<name>/snap.bin, then runs again to show nothing is missing. The snapshot pages are later
than the calls; the calls' own dumps are mapped over them.
"""
import argparse
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from gta_memory import GtaMemory  # noqa: E402

REPO = Path(__file__).resolve().parents[3]
TRACER = (REPO / "data/build-head/latest/build/engine/tse_vehphys_replay").resolve()
DUMP = REPO / "data/gta-re/GTA5_Enhanced.dump.exe"
HOOKS = {"veh_physics": ("db8a00", []), "veh_control": ("dbbf90", []), "veh_ai": ("dd2140", []), "veh_probe": ("ddd700", ["--calls", "2400"]),
         "veh_probe_prep": ("ddd050", ["--calls", "2400"]), "veh_contact": ("ea58a0", ["--calls", "2400"]),
         "veh_vel": ("10768f0", ["--calls", "2400"]), "veh_post": ("e0ad80", ["--calls", "2400"]),
         "veh_post2": ("df1920", ["--calls", "2400"])}  # 4 calls per frame or more: the first 600 frames

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("recording")
parser.add_argument("--hook", action="append", default=[], metavar="NAME:RVA",
                    help="Only these native boundaries; default is the existing vehicle physics set")
parser.add_argument("--calls", type=int, help="Maximum calls per boundary (default limits retained otherwise)")
parser.add_argument("--build", type=Path, help="Published build directory, resolved and pinned once")
parser.add_argument("--log-dir", type=Path, help="Retain each native replay's complete output")
parser.add_argument("--nested-control-inputs", action="store_true",
                    help="Exit-decision input memory from same-thread nested query pre records")
args = parser.parse_args()
if args.log_dir:
    args.log_dir.mkdir(parents=True, exist_ok=True)
if args.calls is not None and args.calls < 1:
    parser.error("--calls must be positive")
if args.hook:
    HOOKS = {}
    for item in args.hook:
        name, separator, rva = item.partition(":")
        if not separator or not name:
            parser.error("--hook must be NAME:RVA")
        try:
            int(rva, 16)
        except ValueError:
            parser.error("--hook RVA must be hexadecimal")
        if name in HOOKS:
            parser.error("duplicate hook " + name)
        HOOKS[name] = (rva, [])
if args.calls is not None:
    HOOKS = {name: (rva, ["--calls", str(args.calls)]) for name, (rva, _) in HOOKS.items()}
if args.nested_control_inputs:
    if not any(int(rva, 16) == 0x164fa10 for rva, _ in HOOKS.values()):
        parser.error("--nested-control-inputs needs a native exit-decision hook")
    HOOKS = {name: (rva, [*extra, *(["--nested-control-inputs"] if int(rva, 16) == 0x164fa10 else [])])
             for name, (rva, extra) in HOOKS.items()}
if args.build:
    TRACER = (args.build / "engine/tse_vehphys_replay").resolve()
if not TRACER.is_file():
    parser.error("published replay binary is absent: " + str(TRACER))
print("Replay binary " + str(TRACER), flush=True)
rec = REPO / "data/recordings/gta" / args.recording
snap, miss = rec / "snap.bin", rec / "missing.txt"
mem = GtaMemory(rec / "memory.bin")
snap.touch()
old = snap.read_bytes()
have = {struct.unpack_from("<Q", old, o)[0] for o in range(0, len(old), 16 + 4096)}
for r in range(2):
    want = set()
    for hook, (rva, extra) in HOOKS.items():
        if any((REPO / path).exists() for path in ("STOP", "DONE", ".agent/swarm/engine-ambient/STOP")):
            sys.exit(130)
        p = subprocess.run([str(REPO / "tools/heavy.sh"), str(TRACER), str(rec), str(DUMP), "--hook", hook, "--rva", rva, "--missing", str(miss),
                            "--memory", str(rec / "memory.bin"), *extra],
                           capture_output=True, text=True, errors="replace")
        if args.log_dir:
            (args.log_dir / f"round{r}-{hook}.log").write_text(
                p.stdout + p.stderr + f"\nreplay exit {p.returncode}\n")
        if p.returncode not in (0, 1):
            sys.exit(f"round {r} {hook}: replay failed ({p.returncode}): {p.stderr.strip()}")
        print(f"round {r} {hook}: replay exit {p.returncode}; {next(l for l in p.stdout.splitlines() if ' calls, ' in l)}", flush=True)
        want |= {int(x, 16) for x in miss.read_text().split()}
    want -= have
    if r == 1:
        if want:
            sys.exit(f"still missing after the fill: {len(want)} pages")
        break
    unreadable = 0
    with snap.open("ab") as f:
        for page in sorted(want):
            data = mem.page(page)
            f.write(struct.pack("<QQ", page, data is None) + (data or bytes(4096)))
            unreadable += data is None
    have |= want
    print(f"took {len(want)} pages ({unreadable} unreadable), {len(have)} in the snapshot", flush=True)

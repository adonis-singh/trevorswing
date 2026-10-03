#!/usr/bin/env python3
"""Chain the 19 held NM + simulator lives on one published head build.

Run through tools/heavy.sh. Each call retains its full log; summary.json records
failures, timeouts, compared words and writes made by other game threads. Two
temporary memory images carry a life between calls, without retaining gigabytes.
"""
import argparse
import hashlib
import json
import re
import subprocess
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
MAIN = (REPO / "data").resolve().parent
LIVES = (
    "fall", "relax", "car", "shot", "stun", "fire", "high", "armed", "low", "blast",
    "msg_injuredOnGround", "msg_upperBodyFlinch", "msg_pointArm", "msg_teeter",
    "msg_highFall", "msg_buoyancy", "msg_dangle", "msg_carried", "msg_yanked",
)
# held_step.h's final comparison and --chain report, rather than a shell's last line.
RESULT = re.compile(
    r"^(\w+): original wrote (\d+) words, (\d+) of them from stack memory it had not written; "
    r"translation differs from the original in (\d+) \(and in (\d+) of the (\d+) residue words left out\), "
    r"the original from the game in (\d+) of its other writes; "
    r"the game changed (\d+) words the original did not write$", re.MULTILINE,
)
CHAIN = re.compile(r"^\w+: the translation started from (\d+) words of ", re.MULTILINE)


def identity(path):
    st = path.stat()
    return [st.st_size, st.st_mtime_ns]


def plan(lives):
    captures = {}
    for life in lives:
        root = REPO / "data/recordings/gta" / f"nm_life_{life}"
        calls = sorted(p for p in root.iterdir() if p.is_dir() and p.name.isdecimal())
        if not calls or [p.name for p in calls] != [f"{i:03d}" for i in range(len(calls))]:
            raise ValueError(f"{root}: missing or nonconsecutive calls")
        captures[life] = {}
        for call in calls:
            files = ("base.txt", "rec.bin", "pre.bin", "post.bin", "run/rec.bin")
            captures[life][call.name] = {f: identity(call / f) for f in files}
    return captures


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n")


def stopped():
    return any((MAIN / name).exists() for name in ("STOP", "DONE", ".agent/swarm/physics-runtime/STOP"))


def verify(build, lives, output, timeout, resume=False):
    binary = build / "build/engine/tse_nm_replay"
    captures = plan(lives)
    if not resume:
        output.mkdir(parents=True, exist_ok=False)
    manifest = {
        "build": str(build), "binary_sha256": hashlib.sha256(binary.read_bytes()).hexdigest(),
        "runner_sha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        "full_set": tuple(lives) == LIVES, "captures": captures,
    }
    if resume:
        saved = json.loads((output / "manifest.json").read_text())
        for key in ("build", "binary_sha256", "full_set", "captures"):
            if saved[key] != manifest[key]:
                raise ValueError(f"cannot resume: {key} changed")
        summary = json.loads((output / "summary.json").read_text())
        if summary["build"] != str(build) or summary["full_set"] != manifest["full_set"]:
            raise ValueError("cannot resume: summary belongs to another run")
        saved.setdefault("resume_runners", []).append(manifest["runner_sha256"])
        write_json(output / "manifest.json", saved)
        summary["complete"] = False
    else:
        write_json(output / "manifest.json", manifest)
        summary = {"build": str(build), "full_set": manifest["full_set"], "lives": {}, "complete": False}
    for life, calls in captures.items():
        if stopped():
            write_json(output / "summary.json", summary)
            print("root/owner STOP or DONE: ending verification", flush=True)
            return 130
        completed = summary["lives"].get(life)
        if completed and completed["expected"] == completed["passed"] == len(calls):
            if ([row["call"] for row in completed["calls"]] != list(calls)
                    or not all(row["passed"] and row["exit"] == 0 and row["translation_diff"] ==
                               row["game_diff"] == row["carried"] == 0 for row in completed["calls"])):
                raise ValueError(f"cannot resume: inconsistent completed life {life}")
            print(f"{life} preserved {len(calls)}/{len(calls)} completed calls", flush=True)
            continue
        root = REPO / "data/recordings/gta" / f"nm_life_{life}"
        logs = output / life
        logs.mkdir(exist_ok=resume)
        previous = None
        rows = []
        for index, (name, expected) in enumerate(calls.items()):
            if stopped():
                write_json(output / "summary.json", summary)
                print("root/owner STOP or DONE: ending verification", flush=True)
                return 130
            call = root / name
            if any(identity(call / f) != value for f, value in expected.items()):
                raise ValueError(f"{call}: recording changed during verification")
            current = logs / f"memory.{index % 2}.bin"
            args = [str(binary), str(call), "--chain-out", str(current)]
            if previous:
                args += ["--chain", f"{previous[0]}:{previous[1]}"]
            try:
                result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
                code, text = result.returncode, result.stdout.decode(errors="replace")
            except subprocess.TimeoutExpired as exc:
                code, text = 124, (exc.stdout or b"").decode(errors="replace") + "\nrunner: timed out\n"
            (logs / f"{name}.log").write_text(text)
            match = RESULT.search(text)
            chain = CHAIN.search(text)
            row = {"call": name, "exit": code, "passed": False}
            if match:
                values = [int(x) for x in match.groups()[1:]]
                row.update(zip(("written", "from_stack", "translation_diff", "residue_diff",
                                "residue_words", "game_diff", "outside"), values))
                row["hook"] = match[1]
                row["carried"] = int(chain[1]) if chain else 0
                row["passed"] = (
                    code == 0 and row["translation_diff"] == row["game_diff"] == row["carried"] == 0
                    and (not previous or chain is not None) and current.is_file() and current.stat().st_size > 0
                )
            if previous:
                previous[0].unlink()
            # A failed predecessor breaks the chain; later calls still run so all failures are reported.
            if code == 0 and match and current.is_file() and current.stat().st_size > 0:
                previous = (current, call)
            else:
                current.unlink(missing_ok=True)
                previous = None
            rows.append(row)
            status = "PASS" if row["passed"] else "FAIL"
            print(f"{life}/{name} {status} exit={code} words={row.get('written', 0)} "
                  f"tr={row.get('translation_diff', '?')} game={row.get('game_diff', '?')} "
                  f"carried={row.get('carried', '?')}", flush=True)
        if previous:
            previous[0].unlink()
        summary["lives"][life] = {
            "expected": len(calls), "passed": sum(r["passed"] for r in rows), "calls": rows,
            "written": sum(r.get("written", 0) for r in rows),
            "outside_calls": sum(r.get("outside", 0) != 0 for r in rows),
        }
        write_json(output / "summary.json", summary)
    summary["recordings_unchanged"] = captures == plan(lives)
    summary["complete"] = summary["recordings_unchanged"] and all(
        v["passed"] == v["expected"] for v in summary["lives"].values()
    )
    write_json(output / "summary.json", summary)
    passed = sum(v["passed"] for v in summary["lives"].values())
    count = sum(v["expected"] for v in summary["lives"].values())
    print(f"{'PASS' if summary['complete'] else 'FAIL'} {passed}/{count} calls; {output}/summary.json", flush=True)
    return 0 if summary["complete"] else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="data/build-head/<commit> (latest is resolved once)")
    parser.add_argument("--output", type=Path, required=True, help="directory below data/scratch/physics-runtime (historical euphoria runs with --resume)")
    parser.add_argument("--resume", action="store_true",
                        help="preserve completed lives on the same pinned build; restart interrupted lives")
    parser.add_argument("--lives", nargs="+", choices=LIVES, default=LIVES, help="partial dev run only")
    parser.add_argument("--timeout", type=float, default=240, help="seconds per call (default 240)")
    args = parser.parse_args()
    build, output = args.build.resolve(), args.output.resolve()
    if build.parent != (REPO / "data/build-head").resolve() or not (build / "build/engine/tse_nm_replay").is_file():
        parser.error("use a published data/build-head/<commit> with tse_nm_replay")
    active = (REPO / "data/scratch/physics-runtime").resolve()
    historical = (REPO / "data/scratch/euphoria").resolve()
    if not (output.is_relative_to(active) or (args.resume and output.is_relative_to(historical))):
        parser.error("new output must be below data/scratch/physics-runtime; historical euphoria runs may resume")
    if not 0 < args.timeout <= 300:
        parser.error("timeout must be between 0 and 300 seconds")
    try:
        return verify(build, args.lives, output, args.timeout, args.resume)
    except (OSError, ValueError) as exc:
        print(f"verification stopped: {exc}", flush=True)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

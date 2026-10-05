#!/usr/bin/env python3
"""Runs every ctest test once per test set session and prints the per-test, per-session table.

  tools/verify_sessions.py <build dir> <testset.txt> <out dir> [-j N] [-R regex]

On a machine without heavy.sh's systemd slice (tools/offload_tests.sh, workhorse) VERIFY_CAPPED and VERIFY_HEAVY give the
command prefixes of the two run modes and VERIFY_LIGHT_JOBS the number of capped runs at a time.

Tests registered as `<exe> <recordings dir> <testset file>` run once per session, with a recordings root that
holds only that session: `<out>/roots/<s>/` mirrors data/ (every entry symlinked, so `<recordings>/../msm2` still
resolves) except `recordings/`, which contains only `testset/<s>` (no dev/), plus a one-line test set file.
`testset/<s>` links to the session directory as resolved at start; sessions.json keeps every resolved path
across restarts, so a run keeps its set when data/recordings/testset moves.
Sessions are the outer loop, so each recording is read from disk once while every test runs on it. Other tests
(oracle sweeps, the GTA set) run once with their registered command.

Every run goes through tools/quiet.sh (directly, or inside heavy.sh): it holds still while data/locks/quiet exists.
Sessions run smallest first. A per-session test runs without the lock in a systemd scope capped at LIGHT_MB,
LIGHT_JOBS at a time. If the cap kills it, it runs again through tools/heavy.sh (one memory-heavy process on the
machine at a time; a signal then shows as exit code 128 + signal), and on every later session too; the session
loop does not wait for those. The run-once tests (oracles, the GTA set) run last, through the lock.
Peak RssAnon per run (process tree, sampled) is in results.json (anon_mb), with the mode. --resume keeps the runs
already in results.json, including tests outside -R, so a priority subset can run first and the rest after.
Per run: FAIL if the process died on a signal or any checker line reports mismatches; EMPTY if it exited non-zero
with no checks (the session has no calls for that test); PART if it exited non-zero with checks and no mismatches
(some checker of the test has nothing in that session); else PASS. Aggregate DIFFPASS requires a positive-check
PASS on every pinned session. PARTIAL retains non-failing checks with missing, empty or partial coverage;
neither label grants system verification or Feel acceptance. Check counts: the lines after `== total` if the output has
one, else the lines ending in `-> PASS|FAIL`, else every checker line.
Writes <out>/results.json; logs in <out>/runs/<session>/<test>.log.
"""
import argparse
import json
import os
import re
import shlex
import subprocess
import time
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
from pathlib import Path

HEAVY = Path(__file__).resolve().parent / "heavy.sh"
LIGHT_MB = 4096
LIGHT_JOBS = int(os.environ.get("VERIFY_LIGHT_JOBS", 2))
RUNNERS = {"capped": shlex.split(os.environ["VERIFY_CAPPED"]) if "VERIFY_CAPPED" in os.environ else
           ["systemd-run", "--user", "--scope", "--quiet", "--slice=swarm.slice", "-p", f"MemoryMax={LIGHT_MB}M",
            "-p", "MemorySwapMax=0", str(HEAVY.parent / "quiet.sh")],
           "heavy": shlex.split(os.environ["VERIFY_HEAVY"]) if "VERIFY_HEAVY" in os.environ else [str(HEAVY)]}
CHECK = re.compile(r"(\d+) checks,? +(\d+) mismatches|(?<![\w.])(\d+)\s+inputs\s+(\d+)\s+mismatches"
                   r"|(?:inputs|checks)\s+(\d+)\s+mismatches (\d+)|(\d+) cases\b.*?(\d+) mismatches")
# graph_test.cpp final totals use successful/total, with approximate ratios kept separately.
GRAPH_CHECK = re.compile(r"(?<![\w.])(\d+)/(\d+)\s+(?:match|bit-exact)\b"
                         r"|(?<![\w.])(\d+)/(\d+)\s*\(\d+ failed\b")


def counts(text):
    lines = text.splitlines()
    if "== total" in (l.strip() for l in lines):
        lines = lines[[l.strip() for l in lines].index("== total") + 1:]
    found = []
    for l in lines:
        m = CHECK.search(l)
        if m:
            g = [int(x) for x in m.groups() if x is not None]
            found.append((l, g[0], g[1]))
        elif l.startswith("animgraph:"):
            for m in GRAPH_CHECK.finditer(l):
                passed, total = (int(x) for x in m.groups() if x is not None)
                if passed > total:
                    raise ValueError("invalid graph success/total counters: " + l)
                found.append((l, total, total - passed))
    final = [(l, c, mm) for l, c, mm in found if re.search(r"-> (PASS|FAIL)\s*$", l)]
    use = final or found
    c = sum(c for _, c, _ in use)
    mm = sum(mm for _, _, mm in use)
    any_mism = any(mm for _, _, mm in found)
    return c, mm, any_mism


def verdict(results, sessions):
    """Evidence coverage only; PENDING/Feel verification requires the project's separate acceptance rules."""
    if any(r["status"] == "FAIL" for r in results.values()):
        return "FAIL"
    if "(once)" in results:
        return "ONCE" if results["(once)"]["checks"] else "ZERO"
    if not any(results.get(s, {}).get("checks", 0) for s in sessions):
        return "ZERO"
    complete = all(s in results and results[s]["status"] == "PASS" and results[s]["checks"] > 0
                   for s in sessions)
    return "DIFFPASS" if complete else "PARTIAL"


def anon_kb(pid):
    """RssAnon of pid and all its descendants (processes exit while we walk the tree)."""
    total, todo = 0, [pid]
    while todo:
        q = todo.pop()
        try:
            total += next(int(l.split()[1]) for l in open(f"/proc/{q}/status") if l.startswith("RssAnon:"))
            for task in os.listdir(f"/proc/{q}/task"):
                todo += [int(c) for c in open(f"/proc/{q}/task/{task}/children").read().split()]
        except (FileNotFoundError, ProcessLookupError, StopIteration):
            pass
    return total


def run(cmd, log, cwd, mode):
    """One test run; None if the capped run went over the cap (then it needs heavy.sh)."""
    t = time.time()
    peak = 0
    with open(log, "w") as f:
        p = subprocess.Popen([*RUNNERS[mode], *cmd], stdout=f,
                             stderr=subprocess.STDOUT, cwd=cwd)
        while p.poll() is None:
            peak = max(peak, anon_kb(p.pid))
            time.sleep(0.2)
    rc = p.returncode
    if mode == "capped" and rc in (-9, 137):
        return None
    text = Path(log).read_text(errors="replace")
    c, mm, any_mism = counts(text)
    if rc < 0 or rc > 128 or any_mism:
        status = "FAIL"
    elif rc != 0:
        status = "PART" if c else "EMPTY"
    else:
        status = "PASS"
    first = [l.strip()[:220] for l in text.splitlines() if "got " in l and "want " in l or "abort" in l.lower()
             or "missing" in l or "no frame" in l or "no hook named" in l or "first difference" in l or "terminate called" in l
             or "what():" in l or l.startswith("animgraph:") and counts(l)[2]][:2]
    return {"rc": rc, "status": status, "checks": c, "mismatches": mm, "sec": round(time.time() - t, 1),
            "anon_mb": peak // 1024, "mode": mode, "first": first}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("build")
    ap.add_argument("testset")
    ap.add_argument("out")
    ap.add_argument("-j", type=int, default=1, help="parallel heavy runs; each still waits for tools/heavy.sh's lock")
    ap.add_argument("-R", help="only tests whose name matches this regex")
    ap.add_argument("--resume", action="store_true", help="keep the runs already in <out>/results.json")
    ap.add_argument("--no-once", action="store_true", help="skip the run-once tests (oracles, the GTA set)")
    a = ap.parse_args()
    build, out = Path(a.build).resolve(), Path(a.out).resolve()
    sessions = [l.strip() for l in Path(a.testset).read_text().splitlines() if l.strip() and not l.startswith("#")]
    info = json.loads(subprocess.run(["ctest", "--test-dir", str(build), "--show-only=json-v1"],
                                     capture_output=True, text=True, check=True).stdout)
    per, once, missing = [], [], []
    for t in info["tests"]:
        if a.R and not re.search(a.R, t["name"]):
            continue
        cmd = t.get("command")
        cwd = next((p["value"] for p in t.get("properties", []) if p["name"] == "WORKING_DIRECTORY"), str(build))
        if not cmd:
            missing.append(t["name"])
        elif len(cmd) >= 3 and cmd[1].endswith("/recordings") and cmd[2].endswith("/tests/testset.txt"):
            per.append((t["name"], cmd, cwd))
        elif not a.no_once:
            once.append((t["name"], cmd, cwd))
    setup = {t["name"] for t in info["tests"] if any(p["name"] == "FIXTURES_SETUP" for p in t.get("properties", []))}
    once.sort(key=lambda o: o[0] not in setup)
    rec_dir = Path(per[0][1][1]) if per else None
    res = {n: {} for n, _, _ in per + once}
    kept = json.loads((out / "results.json").read_text()) if a.resume and (out / "results.json").exists() else {}
    for n in res.keys() & kept.keys():
        res[n] = {k: v for k, v in kept[n].items() if k != "(build)"}

    def save():
        tmp = out / "results.json.tmp"
        tmp.write_text(json.dumps({**kept, **res}, indent=1))
        tmp.replace(out / "results.json")
    for n in missing:
        res[n] = {"(build)": {"rc": None, "status": "FAIL", "checks": 0, "mismatches": 0, "sec": 0,
                              "first": ["not built"]}}

    manifest = out / "sessions.json"
    if per and manifest.exists():
        pinned = json.loads(manifest.read_text())
        if set(pinned) != set(sessions):
            raise RuntimeError("testset differs from the pinned session list")
        src = {s: Path(pinned[s]) for s in sessions}
    elif per:
        # Old runs pinned sessions lazily. Recover their set root before resolving unfinished sessions.
        roots, src = {}, {}
        for s in sessions:
            link = out / "roots" / Path(s).name / rec_dir.name / s
            if link.is_symlink():
                src[s] = link.resolve()
                roots.setdefault(Path(s).parent, set()).add(src[s].parent)
        for s in sessions:
            if s in src:
                continue
            parents = roots.get(Path(s).parent, set())
            if len(parents) > 1:
                raise RuntimeError(f"cannot recover one pinned set for {s}")
            src[s] = next(iter(parents)) / Path(s).name if parents else (rec_dir / s).resolve()
        tmp = manifest.with_suffix(".json.tmp")
        tmp.write_text(json.dumps({s: str(p) for s, p in src.items()}, indent=1) + "\n")
        tmp.replace(manifest)
    else:
        src = {}
    size = {s: (src[s] / "rec.bin").stat().st_size for s in src}
    # The record index grows with the session, so a test the cap killed needs the lock on every larger session.
    heavy = {n for n, _, _ in per
             if any(v.get("mode") == "heavy" and v.get("anon_mb", 0) >= LIGHT_MB for v in res[n].values())}
    heavy_runs = {}

    def collect():
        for f in [f for f in heavy_runs if f.done()]:
            n, sn = heavy_runs.pop(f)
            res[n][sn] = f.result()

    t0 = time.time()
    checkpoint = time.monotonic()
    with ThreadPoolExecutor(a.j) as pool, ThreadPoolExecutor(LIGHT_JOBS) as light_pool:
        for s in sorted(src, key=size.get):
            name = s.split("/")[-1]
            base = out / "roots" / name
            base.mkdir(parents=True, exist_ok=True)
            for e in rec_dir.parent.iterdir():
                if e.name != rec_dir.name and not (base / e.name).is_symlink():
                    (base / e.name).symlink_to(e)
            root = base / rec_dir.name
            (root / Path(s).parent).mkdir(parents=True, exist_ok=True)
            link = root / s
            if link.is_symlink() and link.resolve() != src[s]:
                raise RuntimeError(f"session link differs from the pinned path: {s}")
            if not link.is_symlink():
                link.symlink_to(src[s])
            (base / "testset.txt").write_text(s + "\n")
            (out / "runs" / name).mkdir(parents=True, exist_ok=True)
            jobs = {n: ([cmd[0], str(root), str(base / "testset.txt"), *cmd[3:]], out / "runs" / name / f"{n}.log", cwd)
                    for n, cmd, cwd in per if name not in res[n]}
            capped = {light_pool.submit(run, *jobs[n], "capped"): n for n in jobs if n not in heavy}
            for n in jobs.keys() & heavy:
                heavy_runs[pool.submit(run, *jobs[n], "heavy")] = (n, name)
            while capped:
                done, _ = wait(capped, timeout=max(0, 10 - (time.monotonic() - checkpoint)),
                               return_when=FIRST_COMPLETED)
                for f in done:
                    n = capped.pop(f)
                    r = f.result()
                    if r is None:
                        heavy.add(n)
                        heavy_runs[pool.submit(run, *jobs[n], "heavy")] = (n, name)
                    else:
                        res[n][name] = r
                collect()
                if time.monotonic() - checkpoint >= 10:
                    save()
                    checkpoint = time.monotonic()
            collect()
            save()
            print(f"{time.strftime('%H:%M:%S')} {name} capped runs done ({time.time() - t0:.0f} s),"
                  f" {len(heavy_runs)} heavy runs pending", flush=True)
        while heavy_runs:
            wait(heavy_runs, timeout=10, return_when=FIRST_COMPLETED)
            collect()
            save()
        save()
        (out / "runs/once").mkdir(parents=True, exist_ok=True)
        for n, cmd, cwd in once:
            if "(once)" not in res[n]:
                res[n]["(once)"] = run(cmd, out / "runs/once" / f"{n}.log", cwd, "heavy")
                save()
    save()
    names = [s.split("/")[-1] for s in sessions]
    tally = {}
    for n in sorted(res):
        r = res[n]
        fails = {k: v for k, v in r.items() if v["status"] == "FAIL"}
        with_checks = [k for k in names if k in r and r[k]["checks"]]
        checks = sum(v["checks"] for v in r.values())
        evidence = verdict(r, names)
        tally[evidence] = tally.get(evidence, 0) + 1
        cov = "-" if "(once)" in r else f"{len(with_checks)}/{len(names)}"
        note = "; ".join(f"{k}: rc {v['rc']}, {v['mismatches']} mismatches {' | '.join(v['first'][:1])}"
                         for k, v in list(fails.items())[:3])
        print(f"{n:28s} {evidence:8s} {checks:>12d} {cov:>6s}  {note}")
    print(", ".join(f"{k} {v}" for k, v in sorted(tally.items())) + f" of {len(res)} tests, {len(names)} sessions,"
          f" {time.time() - t0:.0f} s")


if __name__ == "__main__":
    main()

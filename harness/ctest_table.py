"""Run ctest and print one row per test: result, time, and every checker's checks/mismatches.

  python3 harness/ctest_table.py [-j N] [-R regex]     writes data/scratch/harness/ctest.log and ctest.json

Checker lines are the `ts::Checker::report` output `<name>: <n> checks, <m> mismatches -> PASS|FAIL`.
A test whose checkers report 0 checks in total is marked ZERO.
"""
import argparse
import json
import re
import subprocess
from collections import defaultdict
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
OUT = REPO / "data/scratch/harness"
CHECK = re.compile(r"^(\d+): (\S+): (\d+) checks, (\d+) mismatches")
RESULT = re.compile(r"Test\s+#(\d+): (\S+) \.+\s*(\*\*\*)?(\w[\w ]*?)\s+([\d.]+) sec")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-j", type=int, default=6)
    ap.add_argument("-R")
    a = ap.parse_args()
    cmd = ["ctest", "--test-dir", str(REPO / "build"), "-V", "-j", str(a.j)] + (["-R", a.R] if a.R else [])
    log = subprocess.run(cmd, capture_output=True, text=True).stdout
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "ctest.log").write_text(log)
    checks = defaultdict(list)
    tests = {}
    for line in log.splitlines():
        if m := CHECK.match(line):
            checks[int(m[1])].append((m[2], int(m[3]), int(m[4])))
        if m := RESULT.search(line):
            tests[int(m[1])] = (m[2], m[4].strip(), float(m[5]))
    rows = []
    for num, (name, result, sec) in sorted(tests.items(), key=lambda kv: kv[1][0]):
        c = checks[num]
        total = sum(n for _, n, _ in c)
        rows.append({"test": name, "result": result, "sec": sec, "checks": total,
                     "mismatches": sum(m for _, _, m in c), "checkers": c})
        flag = "ZERO" if c and total == 0 else ""
        detail = ", ".join(f"{k} {n}/{m}" for k, n, m in c)
        print(f"{name:32s} {result:10s} {sec:7.1f}s {total:>11d} checks {flag:4s} {detail}")
    (OUT / "ctest.json").write_text(json.dumps(rows, indent=1))
    print(f"{sum(r['result'] == 'Passed' for r in rows)} passed, {sum(r['result'] != 'Passed' for r in rows)} not passed"
          f" of {len(rows)}")


if __name__ == "__main__":
    main()

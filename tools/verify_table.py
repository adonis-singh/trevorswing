#!/usr/bin/env python3
"""Per-test, per-session table of a verbose ctest log (tools/verify_run.sh output).

  tools/verify_table.py <run dir> [--md]      reads <run dir>/ctest.log and <run dir>/testset.txt,
                                              writes <run dir>/table.json, prints the table (markdown with --md)

Checker lines are `... <n> checks, <m> mismatches` (ts::Checker::report and similar) or math_oracle's
`<name> inputs <n> mismatches <m>`. A checker line belongs to the session named on it, or else to the session
of the last header line (`== <path>`, a bare recording path, or `testset/<s>: ...` without counts). Lines after
`== total`, `<n> sessions,` lines and unnamed lines right after a line that named its session are totals.
Verdict per test: VERIFIED = ctest passed, 0 mismatches, checks in at least one test set session; FAIL = ctest
failed or mismatches anywhere; ZERO = passed with no checks at all; OTHER = passed, but its checks follow a
header naming a recording outside the test set (dev or GTA sessions, or totals printed after a dev session list);
TOTALS = passed, its output names no session (oracle sweeps, or tests that print only totals), so the table
cannot say which sessions contributed.
"""
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

CHECK = re.compile(r"(\S+?):? (\d+) checks, (\d+) mismatches|(\S+)\s+(?:inputs|checks)\s+(\d+)\s+mismatches (\d+)")
RESULT = re.compile(r"Test\s+#(\d+): (\S+) \.+\s*(\*\*\*)?(.*?)\s+([\d.]+) sec$")
LINE = re.compile(r"^(\d+): (.*)$")
REC = re.compile(r"data/recordings/(\S+?)/?$|^== (\S+)$|^\s*(\S+/\S+)$")


def main():
    run = Path(sys.argv[1])
    md = "--md" in sys.argv
    sessions = [l.strip() for l in (run / "testset.txt").read_text().splitlines()
                if l.strip() and not l.startswith("#")]
    names = {s.split("/")[-1]: s for s in sessions}
    tests, cur, exe = {}, {}, {}
    per = defaultdict(lambda: defaultdict(lambda: [0, 0]))
    other = defaultdict(set)
    fails = defaultdict(list)
    for raw in (run / "ctest.log").read_text(errors="replace").splitlines():
        if m := RESULT.search(raw):
            tests[int(m[1])] = (m[2], m[4].replace("***", " ").strip(), float(m[5]))
            continue
        m = LINE.match(raw)
        if not m:
            continue
        num, text = int(m[1]), m[2]
        if text.startswith("Test command: "):
            exe[num] = text.split()[2].split("/")[-1]
            continue
        named_total = text.startswith(exe.get(num, "?") + ":") and any(s in per[num] for s in sessions)
        if text.strip() == "== total" or " sessions," in text or named_total:
            cur[num] = "total"
            continue
        hit = None
        for tok in re.findall(r"[\w./-]+", text):
            base = tok.rstrip(":/").split("recordings/")[-1]
            if base in sessions:
                hit = base
            elif tok in names and text.lstrip().startswith(tok + " "):
                hit = names[tok]
            elif "recordings/" in tok and base not in sessions:
                hit = "other:" + base
        c = CHECK.search(text)
        if c and c[4]:
            c = [None, c[4], c[5], c[6]]
        if hit:
            cur[num] = hit
        if c:
            s = cur.get(num, "unattributed")
            if hit:
                cur[num] = "total"
            if s.startswith("other:"):
                if int(c[2]):
                    other[num].add(s[6:])
                per[num]["other"][0] += int(c[2])
                per[num]["other"][1] += int(c[3])
            elif s != "total":
                per[num][s][0] += int(c[2])
                per[num][s][1] += int(c[3])
        elif not c and ("got " in text and "want " in text or "FAIL" in text or "abort" in text.lower()) \
                and len(fails[num]) < 3:
            fails[num].append(text.strip()[:220])
    rows = []
    for num, (name, result, sec) in sorted(tests.items(), key=lambda kv: kv[1][0]):
        p = per[num]
        checks = sum(p[s][0] for s in sessions)
        mism = sum(p[s][1] for s in sessions)
        off = p["other"][0] + p["unattributed"][0]
        off_mism = p["other"][1] + p["unattributed"][1]
        with_checks = [s.split("/")[-1] for s in sessions if p[s][0]]
        bad = {s.split("/")[-1]: p[s][1] for s in sessions if p[s][1]}
        if result != "Passed" or mism or off_mism:
            verdict = "FAIL"
        elif not checks:
            verdict = "OTHER" if p["other"][0] else "TOTALS" if p["unattributed"][0] else "ZERO"
        else:
            verdict = "VERIFIED"
        rows.append({"test": name, "ctest": result, "sec": sec, "verdict": verdict, "checks": checks,
                     "mismatches": mism, "offset_checks": off, "offset_mismatches": off_mism,
                     "sessions_with_checks": with_checks, "mismatch_sessions": bad,
                     "other_recordings": sorted(other[num]), "first_failures": fails[num]})
    (run / "table.json").write_text(json.dumps(rows, indent=1))
    n = len(sessions)
    if md:
        print("| Test | Verdict | Checks on test set | Mismatches | Sessions with checks | Notes |")
        print("|---|---|---|---|---|---|")
    for r in rows:
        note = ""
        if r["mismatch_sessions"]:
            note = "mismatches in " + ", ".join(f"{k} {v}" for k, v in r["mismatch_sessions"].items())
        if r["offset_checks"]:
            where = ("not on the test set: " + ", ".join(r["other_recordings"][:3]) if r["other_recordings"]
                     else "not attributed to a session")
            note += (" " if note else "") + f"{r['offset_checks']} checks {where}"
        if r["ctest"] != "Passed" and not r["mismatches"]:
            note += (" " if note else "") + f"ctest {r['ctest']}: " + (r["first_failures"][:1] or [""])[0]
        cov = f"{len(r['sessions_with_checks'])}/{n}"
        if md:
            print(f"| {r['test']} | {r['verdict']} | {r['checks']} | {r['mismatches']} | {cov} | {note} |")
        else:
            print(f"{r['test']:28s} {r['verdict']:8s} {r['checks']:>11d} {r['mismatches']:>6d} {cov:>6s}  {note}")
    counts = defaultdict(int)
    for r in rows:
        counts[r["verdict"]] += 1
    print(", ".join(f"{k} {v}" for k, v in sorted(counts.items())) + f" of {len(rows)} tests, {n} sessions")


if __name__ == "__main__":
    main()

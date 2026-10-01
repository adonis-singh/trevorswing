#!/usr/bin/env python3
"""Checks PENDING.md rows whose status says verified against a tools/verify_sessions.py results.json.

  tools/pending_audit.py <results.json> [PENDING.md]

A row's tests are the ctest names that appear in it as words. Prints each such row with its tests, and the tests
that failed on any session; exit code 1 if any verified row has a failing test.
"""
import json
import re
import sys
from pathlib import Path


def main():
    res = json.loads(Path(sys.argv[1]).read_text())
    pending = Path(sys.argv[2] if len(sys.argv) > 2 else Path(__file__).resolve().parent.parent / "PENDING.md")
    bad_rows = 0
    for i, line in enumerate(pending.read_text().splitlines(), 1):
        cells = [c.strip() for c in line.split("|")]
        if not line.startswith("|") or len(cells) < 4 or "verified" not in cells[2]:
            continue
        tests = sorted(t for t in res if re.search(r"(?<!\w)" + re.escape(t) + r"(?!\w)", line))
        fails = [f"{t} on {', '.join(s for s, v in res[t].items() if v['status'] == 'FAIL')}"
                 for t in tests if any(v["status"] == "FAIL" for v in res[t].values())]
        bad_rows += bool(fails)
        print(f"L{i} {cells[1][:50]!r}: {len(tests)} tests" + (f", FAIL: {'; '.join(fails)}" if fails else ", pass"))
    sys.exit(1 if bad_rows else 0)


if __name__ == "__main__":
    main()

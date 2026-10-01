#!/usr/bin/env python3
"""Git merge driver for PENDING.md: merges the table row by row (a row is keyed by its first cell).

git's line merge conflicts when two branches change adjacent rows. This driver runs that merge first and, for each
conflict hunk made only of table rows, takes per row the side that changed it (a new row from either side is kept
in place). A row both sides changed differently, or a hunk with non-row lines, stays a normal conflict.
Configured by .gitattributes (PENDING.md merge=pending) and, once per clone:
  git config merge.pending.driver 'python3 tools/merge_pending.py %O %A %B'
Usage (by git): merge_pending.py BASE OURS THEIRS; writes the result to OURS, exit 0 = merged.
"""
import subprocess
import sys


def key(row):
    return row.split("|")[1].strip()


def resolve(base, ours, theirs):
    """Merged rows of one conflict hunk, or None if it is not a rows-only hunk or a row changed on both sides."""
    if not all(line.startswith("|") for line in base + ours + theirs):
        return None
    b, o, t = ({key(r): r for r in rows} for rows in (base, ours, theirs))
    if len(b) != len(base) or len(o) != len(ours) or len(t) != len(theirs):
        return None
    out = []
    for k, row in o.items():
        if row == b.get(k):
            if k in t:
                out.append(t[k])
        elif t.get(k) in (b.get(k), row):
            if k in t or k not in b:
                out.append(row)
        else:
            return None
    prev = None
    for k, row in t.items():
        if k in o:
            prev = k
            continue
        if k in b:
            if row != b[k]:
                return None
            continue
        at = next((i + 1 for i, r in enumerate(out) if key(r) == prev), 0) if prev else 0
        out.insert(at, row)
        prev = k
    return out


def main():
    base, ours, theirs = sys.argv[1:4]
    merged = subprocess.run(["git", "merge-file", "-p", "--diff3", "-L", "ours", "-L", "base", "-L", "theirs",
                             ours, base, theirs], capture_output=True, text=True)
    if merged.returncode == 0:
        open(ours, "w").write(merged.stdout)
        return 0
    out, conflicts, hunk = [], 0, None
    for line in merged.stdout.splitlines(keepends=True):
        if hunk is None:
            if line.startswith("<<<<<<< ours"):
                hunk = {"ours": [], "base": [], "theirs": []}
                part = "ours"
            else:
                out.append(line)
        elif line.startswith("||||||| base"):
            part = "base"
        elif line.startswith("=======") and part == "base":
            part = "theirs"
        elif line.startswith(">>>>>>> theirs"):
            rows = resolve(hunk["base"], hunk["ours"], hunk["theirs"])
            if rows is None:
                conflicts += 1
                out += ["<<<<<<< ours\n", *hunk["ours"], "=======\n", *hunk["theirs"], ">>>>>>> theirs\n"]
            else:
                out += rows
            hunk = None
        else:
            hunk[part].append(line)
    open(ours, "w").write("".join(out))
    return 1 if conflicts else 0


if __name__ == "__main__":
    sys.exit(main())

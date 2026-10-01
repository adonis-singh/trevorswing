#!/usr/bin/env python3
"""Regenerates lift.py translations with the command on their second line.

  python3 engine/tools/lift_regen.py <file.inc> [...]
"""
import shlex
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

for f in sys.argv[1:]:
    cmd = Path(f).read_text().splitlines()[1]
    prefix = "// python3 engine/tools/lift.py "
    if not cmd.startswith(prefix):
        raise SystemExit(f"{f}: second line is not a lift.py command")
    out = subprocess.run([sys.executable, str(REPO / "engine/tools/lift.py"), *shlex.split(cmd[len(prefix):])],
                         check=True, capture_output=True, text=True, cwd=REPO).stdout
    Path(f).write_text(out)
    print(f, len(out.splitlines()), "lines")

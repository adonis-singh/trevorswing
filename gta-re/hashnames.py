#!/usr/bin/env python3
"""Filter: replace 8-digit hex hashes on stdin with names (same sources as mrf_summary.py)."""
import re
import sys

from mrf_summary import nm

for line in sys.stdin:
    sys.stdout.write(re.sub(r"\b[0-9a-f]{8}\b", lambda m: nm("hash_" + m.group(0)), line))

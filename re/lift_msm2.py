#!/usr/bin/env python3
"""engine/tools/lift.py over the MSM2 image (Spider-Man2.exe). Same arguments as lift.py:

  python3 re/lift_msm2.py <rva> <c++ name> <signature> [--call RVA=STMT ...] [--icall ...] [--global ...] [--site ...]
"""
import contextlib
import io
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "engine", "tools"))
import msm2  # noqa: E402
import lift  # noqa: E402

lift.BASE = msm2.BASE
lift.img = msm2.img

buf = io.StringIO()
with contextlib.redirect_stdout(buf):
    lift.main()
sys.stdout.write(buf.getvalue().replace("engine/tools/lift.py from GTA5_Enhanced", "re/lift_msm2.py from Spider-Man2.exe", 1))

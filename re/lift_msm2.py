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
lift.RDATA_RUNTIME = []
# printf formatting is the platform's (engine/src/msm2/win32_printf.cpp: the ucrt format language with floating point);
# the GTA translation's inline liftVsprintf has no %f.
del lift.CRT["__stdio_common_vsprintf"]
_pe = msm2.pefile.PE(msm2.EXE, fast_load=True)
_pe.parse_data_directories(directories=[msm2.pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
# Imports by name, and by ordinal as "DLL#n" (XAudio2_9 #1, SHELL32 #165).
lift._imports = {imp.address - _pe.OPTIONAL_HEADER.ImageBase:
                 imp.name.decode() if imp.name else f"{d.dll.decode()}#{imp.ordinal}"
                 for d in _pe.DIRECTORY_ENTRY_IMPORT for imp in d.imports}

buf = io.StringIO()
with contextlib.redirect_stdout(buf):
    lift.main()
sys.stdout.write(buf.getvalue().replace("engine/tools/lift.py from GTA5_Enhanced", "re/lift_msm2.py from Spider-Man2.exe", 1))

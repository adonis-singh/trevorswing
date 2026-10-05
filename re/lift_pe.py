#!/usr/bin/env python3
"""engine/tools/lift.py over a DLL the program loads (a PE other than Spider-Man2.exe, e.g. Wine's builtin
msvcp140.dll). The first argument is the PE; the rest are lift.py's:

  python3 re/lift_pe.py <dll> <rva> <c++ name> <signature> [lift.py options...]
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

path = os.path.abspath(sys.argv.pop(1))
_pe = msm2.pefile.PE(path, fast_load=True)
_pe.parse_data_directories(directories=[msm2.pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
lift.BASE = _pe.OPTIONAL_HEADER.ImageBase
_image = msm2.Image(path, lift.BASE)
lift.img = lambda: _image
lift.RDATA_RUNTIME = []
del lift.CRT["__stdio_common_vsprintf"]  # the platform's printf, as for the exe (re/lift_msm2.py)
lift._imports = {imp.address - lift.BASE: imp.name.decode() if imp.name else f"{d.dll.decode()}#{imp.ordinal}"
                 for d in _pe.DIRECTORY_ENTRY_IMPORT for imp in d.imports}

buf = io.StringIO()
with contextlib.redirect_stdout(buf):
    lift.main()
sys.stdout.write(buf.getvalue().replace("engine/tools/lift.py from GTA5_Enhanced",
                                        f"re/lift_pe.py from {os.path.basename(path)}", 1))

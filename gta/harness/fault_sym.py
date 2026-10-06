#!/usr/bin/env python3
"""Name the functions of a plugin fault report or hang dump: python3 fault_sym.py <session dir>

Reads the 'evt fatal fault' / 'evt fault_outside' lines of <session dir>/ctl_out.txt (written by the plugin's
vectored exception handler: rip and stack as offsets into TrevorSwingCore.dll) and the core's frames in hang.txt (the
plugin's hang dump, hangwatch.cpp: TrevorSwingCore.<pid>.<n>.dll+0x<rva>) and resolves them against the symbol table of
the DLL that session.py copied next to them.
"""
import bisect
import re
import subprocess
import sys
from pathlib import Path


def image_base(dll: Path) -> int:
    out = subprocess.run(["x86_64-w64-mingw32-objdump", "-p", str(dll)], check=True, capture_output=True,
                         text=True).stdout
    return int(re.search(r"^ImageBase\s+([0-9a-fA-F]+)", out, re.M).group(1), 16)


def text_symbols(dll: Path) -> tuple[list[int], list[str]]:
    out = subprocess.run(["x86_64-w64-mingw32-nm", "-C", "--defined-only", str(dll)], check=True,
                         capture_output=True, text=True).stdout
    syms = sorted((int(a, 16), name) for a, kind, name in (l.split(" ", 2) for l in out.splitlines())
                  if kind in "tT")
    return [a for a, _ in syms], [n for _, n in syms]


def main() -> None:
    sdir = Path(sys.argv[1])
    dll = sdir / "TrevorSwingCore.dll"
    base = image_base(dll)
    addrs, names = text_symbols(dll)
    hang = sdir / "hang.txt"
    if hang.exists():
        for line in hang.read_text().splitlines():
            m = re.search(r"TrevorSwingCore\.\d+\.\d+\.dll\+0x([0-9a-f]+)", line)
            if not m:
                print(line)
                continue
            i = bisect.bisect_right(addrs, base + int(m[1], 16)) - 1
            print(f"{line}  {names[i]}+0x{base + int(m[1], 16) - addrs[i]:x}")
    for line in (sdir / "ctl_out.txt").read_text().splitlines():
        if not re.match(r"0 evt (fatal fault|fault_outside)", line):
            continue
        print(line)
        offs = [int(s, 16) for s in re.search(r"stack=(\S*)", line).group(1).split(",") if s and s != "?"]
        for o in offs:
            i = bisect.bisect_right(addrs, base + o) - 1
            print(f"  core+0x{o:x}  {names[i]}+0x{base + o - addrs[i]:x}")


if __name__ == "__main__":
    main()

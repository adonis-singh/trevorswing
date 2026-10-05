#!/usr/bin/env python3
"""Functions Spider-Man2.exe reaches through code pointers held in data: every DIR64 base relocation whose value is
code at the start of a .pdata function, or outside every .pdata range (a leaf function, which has no unwind entry):
vtables, initializer tables, callback tables. One hex RVA per line, ascending.

  python3 re/data_roots.py > roots.txt
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import msm2  # noqa: E402

# another PE (a DLL the program loads): python3 re/data_roots.py <pe>; its exports and entry point are roots too
path = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else msm2.EXE
pe = msm2.pefile.PE(path, fast_load=True)
pe.parse_data_directories(directories=[msm2.pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_BASERELOC"],
                                       msm2.pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]])
im = msm2.img() if path == msm2.EXE else msm2.Image(path, pe.OPTIONAL_HEADER.ImageBase)
starts = set(int(x) for x in im.pdata[:, 0])
# Wine's builtin DLLs (GCC) mark their DOS stub; another DLL (MSVC, e.g. the install's GFSDK_SSAO_D3D11.win64.dll) is
# rooted as the exe is: its data also points at leaf code (incremental-linking jmp thunks in its vtables)
wine = path != msm2.EXE and b"Wine builtin DLL" in open(path, "rb").read(0x80)
begins, ends = im.pdata[:, 0], im.pdata[:, 1]


def leaf(v):
    """Code outside every .pdata function range."""
    import bisect
    i = bisect.bisect_right(begins, v) - 1
    return i < 0 or not (begins[i] <= v < ends[i])
base = pe.OPTIONAL_HEADER.ImageBase
roots = set()
for block in pe.DIRECTORY_ENTRY_BASERELOC:
    for e in block.entries:
        if e.type == 10:
            v = (im.u64(e.rva) - base) % 2**64
            # (a DLL built by GCC has an unwind entry for every function; its .text also holds data such as Wine's
            # RTTI descriptors, so only function starts count there)
            if v in starts or (not wine and im.section_of(v) == ".text" and leaf(v)):
                roots.add(v)
if path != msm2.EXE:
    # Wine's builtin DLLs keep data in .text inside asm dummy functions (__asm_dummy_*: RTTI descriptors), each
    # with an unwind entry: not code (the PE's COFF symbols name them)
    import re
    import subprocess
    text = pe.sections[0].VirtualAddress
    dummies = set()
    for line in subprocess.run(["objdump", "-t", path], capture_output=True, text=True, check=True).stdout.splitlines():
        m = re.search(r"\(sec\s+1\).*0x([0-9a-f]+) (__asm_dummy_\S+)$", line)
        if m:
            dummies.add(int(m.group(1), 16) + text)
    starts -= dummies
    roots -= dummies
    roots |= starts
    roots.add(pe.OPTIONAL_HEADER.AddressOfEntryPoint)
    # exported code, with or without an unwind entry (an export may be an import thunk: ucrtbase's _setjmp)
    dummy_ranges = [(int(b), int(e)) for b, e, _ in im.pdata if int(b) in dummies]
    for e in pe.DIRECTORY_ENTRY_EXPORT.symbols if hasattr(pe, "DIRECTORY_ENTRY_EXPORT") else []:
        if (e.address and not e.forwarder and im.section_of(e.address) == ".text"
                and not any(b <= e.address < en for b, en in dummy_ranges)):
            roots.add(e.address)
sys.stdout.write("".join(f"{r:x}\n" for r in sorted(roots)))

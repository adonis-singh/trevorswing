#!/usr/bin/env python3
"""Turn a TSDUMP01 runtime image dump (TrevorSwingRE.asi `dump`) into a PE file for static analysis.

  gta-re/dump2pe.py data/gta-re/dump/image.bin data/gta-re/GTA5_Enhanced.dump.exe

The output is the mapped image with every section's file offset equal to its RVA (PointerToRawData =
VirtualAddress, SizeOfRawData = VirtualSize rounded up to the file alignment), rebased back to the preferred base
0x140000000 by undoing the loader's relocations (the .reloc table of the on-disk exe), and with the on-disk headers,
import directory and relocation table restored. The IAT keeps the runtime addresses of imported functions; the
import directory names them.
"""
import struct
import sys

import pefile

EXE = "/home/adityas/Games/GTAV/GTA5_Enhanced.exe"


def main(src, dst):
    raw = open(src, "rb").read()
    assert raw[:8] == b"TSDUMP01", "not a TSDUMP01 file"
    base, size = struct.unpack_from("<QQ", raw, 8)
    img = bytearray(raw[24:24 + size])
    assert len(img) == size

    pe = pefile.PE(EXE, fast_load=True)
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_BASERELOC"]])
    pref = pe.OPTIONAL_HEADER.ImageBase
    delta = (base - pref) & 0xFFFFFFFFFFFFFFFF
    n = 0
    for block in pe.DIRECTORY_ENTRY_BASERELOC:
        for e in block.entries:
            if e.type == 10:  # IMAGE_REL_BASED_DIR64
                v = struct.unpack_from("<Q", img, e.rva)[0]
                struct.pack_into("<Q", img, e.rva, (v - delta) & 0xFFFFFFFFFFFFFFFF)
                n += 1
            elif e.type != 0:
                raise SystemExit(f"unexpected relocation type {e.type} at {e.rva:#x}")
    print(f"image base {base:#x} -> {pref:#x}, {n} DIR64 relocations undone")

    # Headers from the file on disk; sections re-pointed at their RVAs.
    hdr_size = pe.OPTIONAL_HEADER.SizeOfHeaders
    ondisk = open(EXE, "rb").read()
    img[:hdr_size] = ondisk[:hdr_size]
    out = pefile.PE(data=bytes(img[:hdr_size]) + b"\0" * 0, fast_load=True)
    falign = out.OPTIONAL_HEADER.FileAlignment
    for s in out.sections:
        s.PointerToRawData = s.VirtualAddress
        vs = s.Misc_VirtualSize
        s.SizeOfRawData = min((vs + falign - 1) // falign * falign, size - s.VirtualAddress)
    img[:hdr_size] = out.write()[:hdr_size]
    open(dst, "wb").write(img)
    print(f"wrote {dst} ({len(img):#x} bytes)")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])

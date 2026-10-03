#!/usr/bin/env python3
"""Import the installed MSM2 Vorbis library into ww2ogg's standard packed-codebook format.

Game-derived output belongs in ignored data/, never in git. Runtime consumers read this data file;
Spider-Man2.exe is needed only by the importer and native comparison tests.
"""
import argparse
from pathlib import Path
import struct
import sys

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / 're'))
from msm2 import img


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', nargs='?', type=Path,
                        default=REPO / 'data/audio/packed_codebooks_aoTuV_603.bin')
    args = parser.parse_args()
    im = img()
    # v1.131.0.0 aoTuV6.03 library: 598 codebook pointers, followed by their one-past-end pointer.
    pointers = [im.ptr_rva(0xaab5960 + i * 8) for i in range(599)]
    if any(p is None for p in pointers) or any(a >= b for a, b in zip(pointers, pointers[1:])):
        parser.error('installed codebook pointer table is missing or not strictly increasing')
    start, end = pointers[0], pointers[-1]
    offsets = [p - start for p in pointers]
    # ww2ogg/src/codebook.cpp: packed books, then LE u32 offsets; the last offset locates the index itself.
    packed = im.bytes(start, end - start) + struct.pack('<599I', *offsets)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(packed)
    print(f'598 codebooks, {end-start} data bytes, {len(packed)} packed bytes -> {args.output}')


if __name__ == '__main__':
    main()

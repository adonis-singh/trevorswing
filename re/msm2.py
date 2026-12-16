"""Core loader for static analysis of Spider-Man2.exe.

Builds a virtual-layout image (indexed by RVA) and the .pdata function table once, caches them as
numpy arrays under data/re/, and exposes helpers used by the other tools.
"""
import os
import struct
from bisect import bisect_right
from functools import cached_property

import numpy as np
import pefile

EXE = os.path.join(os.environ["MSM2_DIR"], "Spider-Man2.exe") if "MSM2_DIR" in os.environ else os.path.expanduser("~/Games/MSM2/Spider-Man2.exe")
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.environ.get("TS_RE_DATA", os.path.join(REPO, "data", "re"))
BASE = 0x140000000


class Image:
    def __init__(self, path=EXE, base=BASE):
        os.makedirs(DATA, exist_ok=True)
        self.path = path
        self.base = base
        # the exe's caches keep their names; another PE's are named by its file
        self.prefix = "" if path == EXE else os.path.basename(path) + "."
        cache = os.path.join(DATA, self.prefix + "image.npy")
        meta = os.path.join(DATA, self.prefix + "sections.txt")
        if not os.path.exists(cache) or os.path.getmtime(cache) < os.path.getmtime(path):
            self._build(cache, meta)
        self.mem = np.load(cache, mmap_mode="r")
        self.buf = memoryview(self.mem)
        self.sections = []
        with open(meta) as f:
            for line in f:
                name, va, vs = line.split()
                self.sections.append((name, int(va, 16), int(vs, 16)))

    def _build(self, cache, meta):
        pe = pefile.PE(self.path, fast_load=True)
        size = pe.OPTIONAL_HEADER.SizeOfImage
        mem = np.zeros(size, dtype=np.uint8)
        raw = open(self.path, "rb").read()
        hdr = pe.OPTIONAL_HEADER.SizeOfHeaders
        mem[:hdr] = np.frombuffer(raw[:hdr], dtype=np.uint8)
        with open(meta, "w") as f:
            for s in pe.sections:
                n = min(s.SizeOfRawData, s.Misc_VirtualSize)
                mem[s.VirtualAddress:s.VirtualAddress + n] = np.frombuffer(
                    raw[s.PointerToRawData:s.PointerToRawData + n], dtype=np.uint8)
                f.write(f"{s.Name.rstrip(b'\0').decode()} {s.VirtualAddress:x} {s.Misc_VirtualSize:x}\n")
        np.save(cache, mem)

    def section(self, name):
        for n, va, vs in self.sections:
            if n == name:
                return va, vs
        raise KeyError(name)

    def section_of(self, rva):
        for n, va, vs in self.sections:
            if va <= rva < va + vs:
                return n
        return None

    def section_end(self, rva):
        for n, va, vs in self.sections:
            if va <= rva < va + vs:
                return va + vs
        raise KeyError(hex(rva))

    # --- raw reads -------------------------------------------------------------------------------
    def bytes(self, rva, n):
        return bytes(self.mem[rva:rva + n])

    def u8(self, rva):
        return int(self.mem[rva])

    def u32(self, rva):
        return struct.unpack_from("<I", self.buf, rva)[0]

    def i32(self, rva):
        return struct.unpack_from("<i", self.buf, rva)[0]

    def u64(self, rva):
        return struct.unpack_from("<Q", self.buf, rva)[0]

    def f32(self, rva):
        return struct.unpack_from("<f", self.buf, rva)[0]

    def cstr(self, rva, limit=4096):
        end = rva
        while end < rva + limit and self.mem[end]:
            end += 1
        return bytes(self.mem[rva:end]).decode("latin-1")

    def ptr_rva(self, rva):
        """Read an absolute 64-bit pointer and convert to RVA (None if outside image)."""
        v = self.u64(rva)
        r = v - self.base
        return r if 0 <= r < len(self.mem) else None

    # --- .pdata ----------------------------------------------------------------------------------
    @cached_property
    def pdata(self):
        """(N,3) uint32 array of begin, end, unwind RVAs sorted by begin (primary entries only)."""
        va, vs = self.section(".pdata")
        a = np.frombuffer(self.bytes(va, vs - vs % 12), dtype="<u4").reshape(-1, 3)
        a = a[a[:, 0] != 0]
        return a[np.argsort(a[:, 0], kind="stable")]

    @cached_property
    def _pbegin(self):
        return self.pdata[:, 0].astype(np.int64)

    def chained_root(self, idx):
        """Follow UNW_FLAG_CHAININFO to the primary function entry index."""
        while True:
            unw = int(self.pdata[idx, 2])
            flags = self.u8(unw) >> 3
            if not flags & 4:
                return idx
            ncodes = self.u8(unw + 2)
            off = unw + 4 + ((ncodes + 1) & ~1) * 2
            begin = self.u32(off)
            j = int(np.searchsorted(self._pbegin, begin))
            if j >= len(self.pdata) or self.pdata[j, 0] != begin:
                return idx
            idx = j

    def func_index(self, rva):
        i = int(np.searchsorted(self._pbegin, rva, side="right")) - 1
        if i < 0 or rva >= self.pdata[i, 1]:
            return None
        return i

    def func_of(self, rva, root=True):
        """Return (begin, end) of the .pdata range containing rva; root=True follows chained unwind
        info back to the function's primary entry (begin of the primary range)."""
        i = self.func_index(rva)
        if i is None:
            return None
        if root:
            i = self.chained_root(i)
        return int(self.pdata[i, 0]), int(self.pdata[i, 1])

    @cached_property
    def roots(self):
        """Primary-entry begin RVA for every .pdata row (same order as self.pdata)."""
        cache = os.path.join(DATA, self.prefix + "pdata_roots.npy")
        if os.path.exists(cache):
            return np.load(cache)
        out = np.empty(len(self.pdata), dtype=np.int64)
        for i in range(len(self.pdata)):
            out[i] = self.pdata[self.chained_root(i), 0]
        np.save(cache, out)
        return out

    def chunks(self, rva):
        """All (begin, end) .pdata ranges belonging to the function containing rva, root first."""
        root = self.func_of(rva)[0]
        idx = np.nonzero(self.roots == root)[0]
        return [(int(self.pdata[i, 0]), int(self.pdata[i, 1])) for i in idx]

    def funcs_array(self, rvas):
        """Vectorised: pdata begin for each rva (or -1)."""
        rvas = np.asarray(rvas, dtype=np.int64)
        i = np.searchsorted(self._pbegin, rvas, side="right") - 1
        ok = (i >= 0) & (rvas < self.pdata[np.clip(i, 0, None), 1])
        out = np.where(ok, self.pdata[np.clip(i, 0, None), 0], -1)
        return out


def va(rva):
    return BASE + rva


def fmt(rva):
    return f"0x{rva:x} (VA 0x{BASE + rva:x})"


_IMG = None


def img():
    global _IMG
    if _IMG is None:
        _IMG = Image()
    return _IMG

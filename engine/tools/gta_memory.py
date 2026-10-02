"""Pages of a GTA memory dump (the hook's dump_memory: "TSMEM001", u64 image base, u64 image size, then
{u64 address, u64 size, bytes} per chunk; chunks are page-aligned and at most 1 MB).

  mem = GtaMemory(path); mem.page(addr) -> 4096 bytes, or None when the game had nothing readable there
"""
import bisect
import mmap
import struct


class GtaMemory:
    def __init__(self, path):
        self.file = open(path, "rb")
        self.map = mmap.mmap(self.file.fileno(), 0, access=mmap.ACCESS_READ)
        if self.map[:8] != b"TSMEM001":
            raise ValueError(f"{path}: not a TSMEM001 memory dump")
        self.image_base, self.image_size = struct.unpack_from("<QQ", self.map, 8)
        self.starts, self.chunks = [], []  # chunk start addresses (sorted), (start, size, file offset)
        o = 24
        while o < len(self.map):
            addr, size = struct.unpack_from("<QQ", self.map, o)
            self.starts.append(addr)
            self.chunks.append((addr, size, o + 16))
            o += 16 + size

    def page(self, addr):
        i = bisect.bisect_right(self.starts, addr) - 1
        if i < 0:
            return None
        start, size, off = self.chunks[i]
        if addr + 4096 > start + size:
            return None
        return self.map[off + addr - start: off + addr - start + 4096]

    def in_image(self, addr):
        return self.image_base <= addr < self.image_base + self.image_size

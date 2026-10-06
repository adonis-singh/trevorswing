"""MSM2 'toc' (archive table of contents): read, add archives and assets, write.

File: u32 0x34E89035, u32 DAT1 size, DAT1 with sections (Overstrike DAT1/Sections/TOC, TOC_I29):
  0xEDE8ADA9 spans: 256 x {u32 first asset index, u32 count}; assets sorted by id within a span
  0x506D7B8A asset ids (u64)
  0x65BCF461 size entries: {u32 size, u32 archive, u32 offset in archive, i32 header offset or -1}
  0x398ABFF0 archives: 66-byte entries {char name[40], u64 a, u64 b, u32 c, u16 d, u32 e}
  0x36A6C8CC texture asset ids (sorted u64), 0xC9FB9DDA texture meta (72 bytes each, same order),
  0x62297090 texture count (u32)
  0x654BDED9 asset headers (the bytes before part 0 of an asset)
Span 0 holds the assets with headers; span 1 the streamed texture mips.
"""
import struct
import numpy as np

from dat1 import Dat1

TOC_MAGIC = 0x34E89035
S_SPANS, S_IDS, S_SIZES, S_ARCHIVES = 0xEDE8ADA9, 0x506D7B8A, 0x65BCF461, 0x398ABFF0
S_TEX_IDS, S_TEX_META, S_TEX_COUNT, S_HEADERS = 0x36A6C8CC, 0xC9FB9DDA, 0x62297090, 0x654BDED9
SIZE_DT = np.dtype([('size', '<u4'), ('archive', '<u4'), ('offset', '<u4'), ('header', '<i4')])


class Toc:
    def __init__(self, path):
        blob = open(path, 'rb').read()
        magic, size = struct.unpack_from('<II', blob, 0)
        assert magic == TOC_MAGIC
        self.d = Dat1(blob[8:])
        s = self.d.sections
        self.spans = np.frombuffer(s[S_SPANS], '<u4').reshape(-1, 2).copy()
        self.ids = np.frombuffer(s[S_IDS], '<u8').copy()
        self.sizes = np.frombuffer(s[S_SIZES], SIZE_DT).copy()
        self.archives = [s[S_ARCHIVES][66 * i:66 * i + 66] for i in range(len(s[S_ARCHIVES]) // 66)]
        self.tex_ids = np.frombuffer(s[S_TEX_IDS], '<u8').copy()
        self.tex_meta = bytearray(s[S_TEX_META])
        self.headers = bytearray(s[S_HEADERS])

    def archive_names(self):
        return [a[:40].split(b'\0')[0].decode() for a in self.archives]

    def add_archive(self, name):
        """A raw (non-DSAR) archive file under the game directory, e.g. d\\mods\\lsmap; Overstrike's AddNewArchive."""
        assert name not in self.archive_names()
        fn = name.encode('ascii')
        assert len(fn) < 40
        self.archives.append(fn + b'\0' * (40 - len(fn)) + struct.pack('<QQIHI', 2678794514496, 2678794514496, 3844228203, 32763, 0))
        return len(self.archives) - 1

    def find(self, asset_id, span=0):
        st, n = self.spans[span]
        seg = self.ids[st:st + n]
        j = int(np.searchsorted(seg, np.uint64(asset_id)))
        return int(st) + j if j < n and int(seg[j]) == asset_id else None

    def header_bytes(self, index):
        ho = int(self.sizes[index]['header'])
        if ho < 0:
            return b''
        _, n, extra = struct.unpack_from('<BBH', self.headers, ho + 4)
        return bytes(self.headers[ho:ho + 8 + 8 * n + extra])

    def put(self, asset_id, archive, offset, size, header, span=0):
        """Add or replace a span's asset: its location and its header bytes (appended to the header blob)."""
        i = self.find(asset_id, span)
        if i is None:
            st, n = self.spans[span]
            seg = self.ids[st:st + n]
            i = int(st) + int(np.searchsorted(seg, np.uint64(asset_id)))
            self.ids = np.insert(self.ids, i, np.uint64(asset_id))
            self.sizes = np.insert(self.sizes, i, np.zeros(1, SIZE_DT))
            self.spans[span, 1] += 1
            self.spans[span + 1:, 0] += 1
        ho = -1
        if header:
            while len(self.headers) % 4:
                self.headers.append(0)
            ho = len(self.headers)
            self.headers += header
        self.sizes[i] = (size, archive, offset, ho)
        return i

    def put_texture_meta(self, asset_id, meta):
        assert len(meta) == 72
        k = int(np.searchsorted(self.tex_ids, np.uint64(asset_id)))
        if k < len(self.tex_ids) and int(self.tex_ids[k]) == asset_id:
            self.tex_meta[72 * k:72 * k + 72] = meta
        else:
            self.tex_ids = np.insert(self.tex_ids, k, np.uint64(asset_id))
            self.tex_meta[72 * k:72 * k] = meta

    def texture_meta(self, asset_id):
        k = int(np.searchsorted(self.tex_ids, np.uint64(asset_id)))
        assert int(self.tex_ids[k]) == asset_id
        return bytes(self.tex_meta[72 * k:72 * k + 72])

    def save(self, path):
        s = self.d.sections
        s[S_SPANS] = self.spans.astype('<u4').tobytes()
        s[S_IDS] = self.ids.astype('<u8').tobytes()
        s[S_SIZES] = self.sizes.tobytes()
        s[S_ARCHIVES] = b''.join(self.archives)
        s[S_TEX_IDS] = self.tex_ids.astype('<u8').tobytes()
        s[S_TEX_META] = bytes(self.tex_meta)
        s[S_TEX_COUNT] = struct.pack('<I', len(self.tex_ids))
        s[S_HEADERS] = bytes(self.headers)
        blob, _ = self.d.save()
        with open(path, 'wb') as f:
            f.write(struct.pack('<II', TOC_MAGIC, len(blob)))
            f.write(blob)
            f.write(b'\0' * (-len(blob) % 4096))  # the shipped toc's DAT1 is padded to 4 KiB

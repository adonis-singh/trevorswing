"""Runtime swing-volume file (.tsvol) for the GTA plugin: MSM2 116-byte records in MSM2 space + a uniform XZ grid.

Layout (little endian, all offsets in bytes from the start of the file; C view in runtime/tsvol.h):

  Header, 128 bytes
    +0    char[8]  magic "TSVOL\\0\\0\\1"
    +8    u32      version = 1
    +12   u32      record_size = 116
    +16   u32      volume_count
    +20   u32      grid_nx
    +24   u32      grid_nz
    +28   u32      grid_item_count
    +32   f32[12]  gta_to_msm2: 3x4 row-major [R | t], p_msm2 = R p_gta + t (R = rows (1,0,0),(0,0,1),(0,-1,0), t = 0)
    +80   f32      grid_origin_x   (MSM2 x of cell column 0's low edge)
    +84   f32      grid_origin_z   (MSM2 z of cell row 0's low edge)
    +88   f32      grid_cell       (cell edge, metres)
    +92   u32      records_offset
    +96   u32      cell_start_offset   (grid_nx*grid_nz + 1 u32; cell (ix, iz) = iz*grid_nx + ix)
    +100  u32      cell_items_offset   (grid_item_count u32 volume indices)
    +104  u32      labels_offset       (volume_count u8 generator labels, see LABELS)
    +108  u32[5]   reserved (0)

  Records: volume_count x 116 bytes, exactly MSM2's baked SwingVolumes record (assets/ATTACH_DATA.md), in MSM2 space
  (Y up, metres):
    +0   f32[4][4] transform, row-vector: rows 0..2 = local X, Y, Z unit axes, row 3 = center, column 3 = (0,0,0,1)
    +64  f32[3]    half_extents
    +76  f32[3]    center (= row 3)
    +88  f32       radius = |half_extents|
    +92  u32       u0 = 1
    +96  f32[3]    local anchor point (0,0,0)
    +108 u32       id (0, as in MSM2's baked data)
    +112 u32       flags: bit0 bottom face, bit1 +Z face only, bit3 anchor mode, bit4 two-sided sides + top face

  Grid (ours, not MSM2's): MSM2 gathers volumes with a sphere query on an undocumented registry
  (docs/re/attach-points.md section 4, 0x1499e9dc0). This file uses a uniform XZ grid instead: each cell lists every
  volume whose XZ disc (center, radius |(hx, hz)|) overlaps the cell. A sphere query visits the cells overlapping
  the query square and de-duplicates indices.
"""
import struct
import sys
from pathlib import Path

import numpy as np

MAGIC = b"TSVOL\0\0\1"
HEADER = 128
RECORD = 116
GTA_TO_MSM2 = np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0]], np.float32)
RECORD_DTYPE = np.dtype([("transform", "<f4", (4, 4)), ("half_extents", "<f4", 3), ("center", "<f4", 3),
                         ("radius", "<f4"), ("u0", "<u4"), ("anchor", "<f4", 3), ("id", "<u4"), ("flags", "<u4")])
assert RECORD_DTYPE.itemsize == RECORD


def to_msm2(transform_gta):
    """GTA-space row-vector transforms (N,4,4) -> MSM2 space: every row's xyz is rotated by R."""
    R = GTA_TO_MSM2[:, :3].astype(np.float64)
    out = transform_gta.astype(np.float64).copy()
    out[:, :, :3] = transform_gta[:, :, :3] @ R.T
    return out


def write(path, transform_gta, half_extents, flags, labels, cell=32.0):
    T = to_msm2(transform_gta)
    n = len(T)
    rec = np.zeros(n, RECORD_DTYPE)
    rec["transform"] = T
    rec["half_extents"] = half_extents
    rec["center"] = T[:, 3, :3]
    rec["radius"] = np.linalg.norm(half_extents, axis=1)
    rec["u0"] = 1
    rec["flags"] = flags
    c = T[:, 3, [0, 2]]
    r = np.linalg.norm(half_extents[:, [0, 2]], axis=1)
    lo = np.floor((c - r[:, None]).min(0) / cell) * cell
    hi = np.ceil((c + r[:, None]).max(0) / cell) * cell
    nx, nz = ((hi - lo) / cell).astype(int)
    cells = [[] for _ in range(nx * nz)]
    for i in range(n):
        ix0, iz0 = np.floor((c[i] - r[i] - lo) / cell).astype(int)
        ix1, iz1 = np.floor((c[i] + r[i] - lo) / cell).astype(int)
        for ix in range(ix0, min(ix1, nx - 1) + 1):
            for iz in range(iz0, min(iz1, nz - 1) + 1):
                # nearest point of the cell to the disc centre
                qx = np.clip(c[i, 0], lo[0] + ix * cell, lo[0] + (ix + 1) * cell)
                qz = np.clip(c[i, 1], lo[1] + iz * cell, lo[1] + (iz + 1) * cell)
                if (qx - c[i, 0]) ** 2 + (qz - c[i, 1]) ** 2 <= r[i] ** 2:
                    cells[iz * nx + ix].append(i)
    starts = np.zeros(nx * nz + 1, np.uint32)
    starts[1:] = np.cumsum([len(x) for x in cells])
    items = np.array([i for x in cells for i in x], np.uint32)
    rec_off = HEADER
    start_off = rec_off + n * RECORD
    items_off = start_off + starts.nbytes
    labels_off = items_off + items.nbytes
    hdr = struct.pack("<8s6I12f3f4I5I", MAGIC, 1, RECORD, n, nx, nz, len(items), *GTA_TO_MSM2.ravel(),
                      float(lo[0]), float(lo[1]), cell, rec_off, start_off, items_off, labels_off, 0, 0, 0, 0, 0)
    assert len(hdr) == HEADER
    with open(path, "wb") as f:
        f.write(hdr)
        f.write(rec.tobytes())
        f.write(starts.tobytes())
        f.write(items.tobytes())
        f.write(np.asarray(labels, np.uint8).tobytes())


class TsVol:
    def __init__(self, path):
        buf = Path(path).read_bytes()
        h = struct.unpack_from("<8s6I12f3f4I5I", buf, 0)
        assert h[0] == MAGIC and h[1] == 1 and h[2] == RECORD
        self.n, self.nx, self.nz, nitems = h[3], h[4], h[5], h[6]
        self.gta_to_msm2 = np.array(h[7:19], np.float32).reshape(3, 4)
        self.origin = np.array(h[19:21])
        self.cell = h[21]
        rec_off, start_off, items_off, labels_off = h[22:26]
        self.rec = np.frombuffer(buf, RECORD_DTYPE, self.n, rec_off)
        self.starts = np.frombuffer(buf, "<u4", self.nx * self.nz + 1, start_off)
        self.items = np.frombuffer(buf, "<u4", nitems, items_off)
        self.labels = np.frombuffer(buf, "u1", self.n, labels_off)
        assert labels_off + self.n == len(buf)

    def query(self, p, radius):
        """Indices of volumes whose XZ disc lies within `radius` of MSM2-space point p (XZ distance)."""
        ix0, iz0 = np.floor((np.array([p[0], p[2]]) - radius - self.origin) / self.cell).astype(int)
        ix1, iz1 = np.floor((np.array([p[0], p[2]]) + radius - self.origin) / self.cell).astype(int)
        out = set()
        for iz in range(max(iz0, 0), min(iz1, self.nz - 1) + 1):
            for ix in range(max(ix0, 0), min(ix1, self.nx - 1) + 1):
                k = iz * self.nx + ix
                out.update(self.items[self.starts[k]:self.starts[k + 1]].tolist())
        idx = np.array(sorted(out), np.int64)
        if not len(idx):
            return idx
        c = self.rec["center"][idx][:, [0, 2]]
        r = np.linalg.norm(self.rec["half_extents"][idx][:, [0, 2]], axis=1)
        return idx[np.linalg.norm(c - [p[0], p[2]], axis=1) <= radius + r]


def validate(path, npz_path):
    """Round trip against the generator output and brute-force query checks."""
    tv = TsVol(path)
    src = np.load(npz_path)
    T = to_msm2(src["transform"])
    assert tv.n == len(T)
    assert np.allclose(tv.rec["transform"], T, atol=1e-4)
    assert np.allclose(tv.rec["half_extents"], src["half_extents"])
    assert np.array_equal(tv.rec["flags"], src["flags"])
    R = tv.gta_to_msm2[:, :3]
    assert np.allclose(tv.rec["center"], src["center"] @ R.T, atol=1e-3)
    rng = np.random.default_rng(0)
    c = tv.rec["center"][:, [0, 2]]
    r = np.linalg.norm(tv.rec["half_extents"][:, [0, 2]], axis=1)
    for _ in range(200):
        p = tv.rec["center"][rng.integers(tv.n)] + rng.normal(0, 30, 3)
        got = set(tv.query(p, 65.0).tolist())
        want = set(np.nonzero(np.linalg.norm(c - [p[0], p[2]], axis=1) <= 65.0 + r)[0].tolist())
        assert got == want
    return {"volumes": tv.n, "grid": [tv.nx, tv.nz], "cell": tv.cell, "items": int(len(tv.items)),
            "bytes": Path(path).stat().st_size, "query_checks": 200}


if __name__ == "__main__":
    print(validate(sys.argv[1], sys.argv[2]))

"""MSM2 static-model vertex (16 bytes): i16 x, y, z (position / scale), i16 w (bitangent word), u32 normal+tangent
word, i16 u, v (uv * 16384 / 2^uv_exponent). Normal/tangent packing as ALERT's dat1lib model geo.py (RCRA format):
bits 0-9 / 10-19 the normal's (x, y) on a sphere-to-square map, bit 31 the sign of z; bits 20-30 the tangent's x,
bit 30 the tangent z sign; w holds the tangent's y with the bitangent sign as its sign.
"""
import numpy as np

SQRT2 = np.sqrt(2.0)
NSTEP = SQRT2 / (0x3FF / 2.0)  # 0.00276483595, the decoder's step


def decode_normals(word):
    word = word.astype(np.uint64)
    nx = (word & 0x3FF).astype(np.float64) * NSTEP - SQRT2
    ny = ((word >> 10) & 0x3FF).astype(np.float64) * NSTEP - SQRT2
    flip = (word >> 31) == 0
    r2 = nx * nx + ny * ny
    nw = np.sqrt(np.clip(1 - 0.25 * r2, 0, None))
    nz = 1 - 0.5 * r2
    n = np.stack([nx * nw, ny * nw, np.where(flip, -nz, nz)], -1)
    return n


def _sphere_to_square(v):
    """(x, y, z) unit -> (a, b) in [0, 1] and the z sign bit, the inverse of decode_normals' map."""
    z = v[:, 2]
    pos = z >= 0
    az = np.abs(z)
    s = np.sqrt(np.clip(1 - (1 - az) / 2.0, 1e-12, None))
    a = np.clip((v[:, 0] / s) / (2 * SQRT2) + 0.5, 0, 1)
    b = np.clip((v[:, 1] / s) / (2 * SQRT2) + 0.5, 0, 1)
    return a, b, pos


def encode_normal_tangent(n, t, bsign):
    """n, t (N,3) unit vectors, bsign (N,) +-1 -> (u32 word, i16 w), as ALERT's encode_tangents."""
    t = t - n * np.sum(n * t, 1, keepdims=True)
    tl = np.linalg.norm(t, axis=1, keepdims=True)
    t = np.where(tl > 1e-8, t / np.maximum(tl, 1e-8), np.array([1.0, 0, 0]))
    na, nb, npos = _sphere_to_square(n)
    ta, tb, tpos = _sphere_to_square(t)
    # the normal itself: the decoder's exact step (0x3FF / 2 per sqrt 2), rounded
    n1 = (np.round((n[:, 0] / np.sqrt(np.clip(1 - (1 - np.abs(n[:, 2])) / 2, 1e-12, None)) + SQRT2) / NSTEP).astype(np.int64)) & 0x3FF
    n2 = (np.round((n[:, 1] / np.sqrt(np.clip(1 - (1 - np.abs(n[:, 2])) / 2, 1e-12, None)) + SQRT2) / NSTEP).astype(np.int64)) & 0x3FF
    word = n1 | (n2 << 10) | (((ta * 1023).astype(np.int64) & 0x3FF) << 20) | (np.where(tpos, 1, 0) << 30) | (np.where(npos, 1, 0) << 31)
    w = (tb * 1023).astype(np.int64) | 0x7C00
    w = np.where(bsign > 0, -w, w)
    return word.astype(np.uint32), np.clip(w, -32768, 32767).astype(np.int16)


VERTEX = np.dtype([('p', '<i2', 3), ('w', '<i2'), ('n', '<u4'), ('uv', '<i2', 2)])
assert VERTEX.itemsize == 16


def decode_tangents(word, w):
    """(tangent (N,3), bitangent sign (N,)) from the word's bits 20-30 and w (encode_normal_tangent's layout)."""
    word = word.astype(np.uint64)
    w = w.astype(np.int64)
    bsign = np.where(w < 0, 1.0, -1.0)
    tb = (np.abs(w) & 0x3FF).astype(np.float64) / 1023.0
    ta = ((word >> 20) & 0x3FF).astype(np.float64) / 1023.0
    tx, ty = (ta - 0.5) * 2 * SQRT2, (tb - 0.5) * 2 * SQRT2
    r2 = tx * tx + ty * ty
    tw = np.sqrt(np.clip(1 - 0.25 * r2, 0, None))
    tz = 1 - 0.5 * r2
    tz = np.where(((word >> 30) & 1) == 1, tz, -tz)
    return np.stack([tx * tw, ty * tw, tz], -1), bsign

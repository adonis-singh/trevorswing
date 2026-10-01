"""MSM2 .animclip (type magic 0x41DFFB44) decoder for the fixed-rate bit-packed codec.

Ported from Spider-Man2.exe v1.131.0.0 (RVAs):
  0x28b6a50  AnimClip init from the built header (section 0x9DF23F77), codec branch (flags & 0x2011) != 0
  0x28c5e70  integer pose from base state (0x2BB5BC8F) + override records
  0x28c4550 / 0x28c5340  frame pointers (stream + frame * frame_bytes) and int->float conversion
  0x28c4100  per-frame channel deltas (bit-packed, element table 0xD070D358)
  0x28b8c60  time -> frame index (floor(t * fps), clamped)
  .data VA 0x149efc190  translation scale table, entry k = 2^-k

Integer pose per joint (12 x i32, 48 bytes):
  [0..2] scale numerators, [3] scale denominator (1 << base byte 14)
  [4..7] quaternion x, y, z, w (normalized after conversion)
  [8..10] translation, [11] translation exponent k (value * 2^-k), from base byte 15
Each frame is frame_bytes of a little-endian bitstream; channel c reads bits = (w & 15) + 1 at the running
bit position (64-bit load at word bitpos >> 5, shift bitpos & 31) and adds value << (w >> 4) to the pose
int at byte offset offsets[c]. The stream is the bulk DAT1 (section 0x02EA708A) appended after the clip DAT1,
or the resident section 0x8A9598E1 (first resident_frames frames) when there is no bulk.
"""
import struct

import numpy as np

from .core import read_dat1_sections

ANIMCLIP_MAGIC = 0x41DFFB44
S_BUILT = 0x9DF23F77
S_BASE = 0x2BB5BC8F
S_ELEMENTS = 0xD070D358
S_HASHES = 0xA3B26640
S_RESIDENT = 0x8A9598E1
S_BULK = 0x02EA708A
S_MOTION = 0xE08AA35F

F_CODEC_BITPACK = 0x2011
F_LOOP_FRAME = 0x20        # stream holds frame_count + 1 frames (wrap frame)
F_FRAME_REMAP = 0x10000


class AnimClip:
    def __init__(self, asset):
        magic, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
        assert magic == ANIMCLIP_MAGIC, hex(magic)
        body = asset[8 + pairs * 8 + extra:]
        dat1_size = struct.unpack_from("<I", body, 8)[0]
        d = body[:dat1_size]
        _, secs = read_dat1_sections(d)
        self._dat1, self._secs = d, secs
        o, _ = secs[S_BUILT]
        h = struct.unpack_from("<24I", d, o)
        self.flags = h[2]
        self.fps = struct.unpack_from("<f", d, o + 12)[0]
        self.duration = struct.unpack_from("<f", d, o + 16)[0]
        self.joint_count, self.frame_count = struct.unpack_from("<HH", d, o + 0x20)
        self.channel_count = h[9]
        self.frame_bytes = h[10]
        self.override_count, mask_count = struct.unpack_from("<HH", d, o + 0x2c)
        self.resident_frames = struct.unpack_from("<H", d, o + 0x3e)[0]
        second_pass = h[17]
        assert self.flags & F_CODEC_BITPACK, f"codec flags {self.flags:#x} not ported"
        assert not self.flags & F_FRAME_REMAP, "frame remap table not ported"
        assert second_pass == 0, "second channel pass (0x28c4290) not ported"

        if self.joint_count == 0:
            self.joint_hashes = np.zeros(0, np.uint32)
            self.base_pose = np.zeros((0, 12), np.int64)
        else:
            o, sz = secs[S_HASHES]
            self.joint_hashes = np.frombuffer(d, "<u4", sz // 4, o)[:self.joint_count].copy()
            o, _ = secs[S_BASE]
            base = np.frombuffer(d, np.uint8, self.joint_count * 16 + self.override_count * 32, o)
            self.base_pose = self._base_pose(base)

        n = self.channel_count
        if n == 0:
            self.offsets = np.zeros(0, np.uint32)
            self.widths = np.zeros(0, np.uint8)
            self.stream = np.zeros(0, np.uint8)
            self.stream_frames = self.frame_count + (1 if self.flags & F_LOOP_FRAME else 0)
            return
        o, _ = secs[S_ELEMENTS]
        self.offsets = np.frombuffer(d, "<u4", n, o).copy()
        self.widths = np.frombuffer(d, np.uint8, n, o + 4 * n).copy()

        if len(body) > dat1_size:
            b = body[dat1_size:]
            _, bsecs = read_dat1_sections(b)
            bo, bsz = bsecs[S_BULK]
            self.stream = np.frombuffer(b, np.uint8, bsz, bo)
            self.stream_frames = self.frame_count + (1 if self.flags & F_LOOP_FRAME else 0)
        else:
            ro, rsz = secs[S_RESIDENT]
            self.stream = np.frombuffer(d, np.uint8, rsz, ro)
            self.stream_frames = self.resident_frames
        assert len(self.stream) == self.stream_frames * self.frame_bytes, (len(self.stream), self.stream_frames, self.frame_bytes)

    def _base_pose(self, base):
        j = self.joint_count
        rec = base[:j * 16].reshape(j, 16)
        v = rec[:, :14].copy().view("<i2").astype(np.int64)
        pose = np.zeros((j, 12), np.int64)
        pose[:, 0:4] = (1 << (rec[:, 14].astype(np.int64) & 31))[:, None]
        pose[:, 4:11] = v
        pose[:, 11] = rec[:, 15]
        flat = pose.reshape(-1)
        for r in base[j * 16:].reshape(-1, 32).copy().view("<u2"):
            for off, vals in ((r[6], (r[0], r[2], r[4])), (r[7], (r[1], r[3], r[5])),
                              (r[14], (r[8], r[10], r[12])), (r[15], (r[9], r[11], r[13]))):
                flat[off // 4:off // 4 + 3] = vals
        return pose

    def int_poses(self):
        """(stream_frames, joints, 12) int64 integer poses."""
        if self.channel_count == 0:
            return np.repeat(self.base_pose[None], self.stream_frames, 0)
        bits = (self.widths & 15).astype(np.int64) + 1
        shift = (self.widths >> 4).astype(np.int64)
        pos = np.concatenate([[0], np.cumsum(bits)[:-1]])
        assert pos[-1] + bits[-1] <= self.frame_bytes * 8
        word = (pos >> 5) * 4
        lo = (pos & 31).astype(np.uint64)
        mask = ((np.uint64(1) << bits.astype(np.uint64)) - np.uint64(1))
        fr = np.zeros((self.stream_frames, self.frame_bytes + 8), np.uint8)
        fr[:, :self.frame_bytes] = self.stream.reshape(self.stream_frames, self.frame_bytes)
        idx = word[:, None] + np.arange(8)
        q = fr[:, idx].copy().view("<u8")[..., 0]
        vals = ((q >> lo) & mask).astype(np.int64) << shift
        poses = np.repeat(self.base_pose.reshape(1, -1), self.stream_frames, 0)
        np.add.at(poses, (slice(None), (self.offsets // 4).astype(np.int64)), vals)
        poses = (poses.astype(np.int64) & 0xFFFFFFFF).astype(np.uint32).view(np.int32).astype(np.int64)
        return poses.reshape(self.stream_frames, self.joint_count, 12)

    def root_motion(self):
        """Root (entity) motion track from section 0xE08AA35F, relative to the clip start, or None for
        in-place clips (record count 0). Port of 0x28b9150 (one track).
        Header: u8 packing (0 = 16-byte records, else 32-byte), u8 track flags (1 = scalar channel, 4 = second
        track), u16 record count (frame_count, +1 for loop clips), i32 at +0x3c = extra offset; records at
        0x7c + offset. 16-byte: i16 quat xyzw * 2^-15, i16 translation * 2^-byte14, i8 scalar at byte 15.
        32-byte: u64 smallest-three quat (0x31242c0: signed 20-bit fields at bits 0, 20, 40 * 1.3487e-6, bits
        60..63 the index of the omitted component, sqrt(1 - sum of squares), 0x3123320 then normalises), f32
        translation at +8, i8 scalar at +0x14. Scalar = value * 2/255 + 1/255. Returns rot (N,4) xyzw,
        trans (N,3), scalar (N,) or None."""
        o = self._secs.get(S_MOTION)
        if o is None:
            return None
        o = o[0]
        d = self._dat1
        packing, tflags, n = struct.unpack_from("<BBH", d, o)
        if n == 0:
            return None
        assert not tflags & 4, "second motion track not ported"
        start = o + 0x7c + struct.unpack_from("<i", d, o + 0x3c)[0]
        if packing:
            rec = np.frombuffer(d, np.uint8, n * 32, start).reshape(n, 32)
            q = rec[:, :8].copy().view("<i8")[:, 0]
            abc = np.stack([(q << s) >> 44 for s in (44, 24, 4)], 1).astype(np.float32) * np.float32(1.3487e-06)
            omit = (q.view("<u8") >> 60).astype(np.int64)
            big = np.sqrt(np.maximum(1.0 - (abc.astype(np.float64) ** 2).sum(1), 0.0))
            rot = np.empty((n, 4))
            for i in range(n):
                rot[i] = np.insert(abc[i].astype(np.float64), omit[i], big[i])
            rot /= np.linalg.norm(rot, axis=1, keepdims=True)
            trans = rec[:, 8:20].copy().view("<f4").astype(np.float64)
            scalar = rec[:, 20].view(np.int8) * (2.0 / 255.0) + (1.0 / 255.0) if tflags & 1 else None
            return rot, trans, scalar
        rec = np.frombuffer(d, np.uint8, n * 16, start).reshape(n, 16)
        v = rec[:, :14].copy().view("<i2").astype(np.float64)
        rot = v[:, 0:4] / 32768.0
        trans = v[:, 4:7] * np.exp2(-rec[:, 14:15].astype(np.float64))
        scalar = rec[:, 15].view(np.int8) * (2.0 / 255.0) + (1.0 / 255.0) if tflags & 1 else None
        return rot, trans, scalar

    def local_transforms(self):
        """scale (F,J,3), quat xyzw (F,J,4), translation (F,J,3) as float64 local joint transforms."""
        p = self.int_poses().astype(np.float64)
        scale = p[..., 0:3] / p[..., 3:4]
        q = p[..., 4:8]
        q = q / np.maximum(np.linalg.norm(q, axis=-1, keepdims=True), 1e-30)
        t = p[..., 8:11] * np.exp2(-p[..., 11:12])
        return scale, q, t

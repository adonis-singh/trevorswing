"""Read and write CodeWalker YCD XML clip dictionaries.

read(path) -> {anim_hash: {"frames": N, "duration": s, "tracks": {(bone_id, track): (N, C) float array}}}
  Rotation tracks (track 1, 6) come back as xyzw quaternions (C = 4), vectors (tracks 0, 5, 7) as C = 3.
write(path, clips) with clips = [(name, {"fps": f, "rot": {bone_id: (N, 4) xyzw}, "pos": {bone_id: (N, 3)}})]
  One animation per clip, named "<name>_anim"; RawFloat channels; rotations made hemisphere-continuous, then per
  sequence three components plus CachedQuaternion1 rebuilding the fourth (QuatIndex), one that keeps its sign.
Sequences hold SEQ_LIMIT + 1 frames and overlap by one frame, and BoneIds are sorted by (track, bone id), as in
Rockstar's clips.
"""
import xml.etree.ElementTree as ET

import numpy as np

SEQ_LIMIT = 127


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


def lookup(anims, name):
    """Animation by name; CodeWalker writes unknown names as hash_XXXXXXXX."""
    return anims[name] if name in anims else anims[f"hash_{joaat(name):08X}"]


def _floats(text):
    return np.array(text.split(), dtype=np.float64)


def _channel(ch, n):
    t = ch.find("Type").get("value")
    if t == "StaticFloat":
        return np.full(n, float(ch.find("Value").get("value")))
    if t == "StaticVector3":
        v = ch.find("Value")
        return [np.full(n, float(v.get(k))) for k in "xyz"]
    if t == "StaticQuaternion":
        v = ch.find("Value")
        return [np.full(n, float(v.get(k))) for k in "xyzw"]
    if t in ("RawFloat", "QuantizeFloat"):
        v = _floats(ch.find("Values").text)
        return np.resize(v, n)
    if t == "IndirectQuantizeFloat":
        v = _floats(ch.find("Values").text)
        f = _floats(ch.find("Frames").text).astype(int)
        return np.resize(v[f], n)
    if t == "LinearFloat":
        v = _floats(ch.find("Values").text)
        return np.resize(v, n)
    if t in ("CachedQuaternion1", "CachedQuaternion2"):
        return ("cached", int(ch.find("QuatIndex").get("value")))
    raise ValueError(t)


def _track(channels, n):
    flat = []
    cached = None
    for ch in channels:
        v = _channel(ch, n)
        if isinstance(v, tuple):
            cached = v[1]
        elif isinstance(v, list):
            flat.extend(v)
        else:
            flat.append(v)
    if cached is None:
        return np.stack(flat, axis=1)
    xyz = np.stack(flat[:3], axis=1)  # CachedQuaternion2 carries a fourth channel that CodeWalker also ignores
    rebuilt = np.sqrt(np.maximum(1.0 - (xyz ** 2).sum(1), 0.0))
    return np.insert(xyz, cached, rebuilt, axis=1)


def read(path):
    root = ET.parse(path).getroot()
    out = {}
    for a in root.find("Animations"):
        n = int(a.find("FrameCount").get("value"))
        limit = int(a.find("SequenceFrameLimit").get("value"))
        ids = [(int(b.find("BoneId").get("value")), int(b.find("Track").get("value"))) for b in a.find("BoneIds")]
        parts = {k: [] for k in ids}
        for si, seq in enumerate(a.find("Sequences")):
            sn = int(seq.find("FrameCount").get("value"))
            take = limit if si * limit + limit < n else n - si * limit
            for k, item in zip(ids, seq.find("SequenceData")):
                parts[k].append(_track(item.find("Channels"), sn)[:take])
        out[a.find("Hash").text] = {"frames": n, "duration": float(a.find("Duration").get("value")),
                                    "tracks": {k: np.concatenate(v) for k, v in parts.items()}}
    return out


def _raw(values):
    return ('<Item><Type value="RawFloat" /><Values>' + " ".join(f"{v:.7g}" for v in values)
            + "</Values></Item>")


def _continuous(q):
    q = q.copy()
    for i in range(1, len(q)):
        if np.dot(q[i], q[i - 1]) < 0:
            q[i] = -q[i]
    return q


def _quat_channels(q):
    # The game rebuilds component QuatIndex as +sqrt(1 - others^2) and interpolates the stored channels, so the
    # rebuilt one must keep its sign over the sequence: with w a yaw through 180 flips x, y, z between two keys.
    kept = [i for i in range(4) if (q[:, i] >= 0).all() or (q[:, i] <= 0).all()]
    if not kept:
        raise ValueError("no quaternion component keeps its sign over the sequence")
    k = max(kept, key=lambda i: np.abs(q[:, i]).min())
    q = -q if (q[:, k] < 0).any() else q
    return ("".join(_raw(q[:, i]) for i in range(4) if i != k)
            + f'<Item><Type value="CachedQuaternion1" /><QuatIndex value="{k}" /></Item>')


def write(path, clips):
    clip_items, anim_items = [], []
    for name, data in clips:
        # the game only finds tracks when BoneIds are sorted by (track, bone id), as in Rockstar's clips
        tracks = sorted([(b, 1, _continuous(q)) for b, q in data["rot"].items()]
                        + [(b, 0, p) for b, p in data["pos"].items()],
                        key=lambda x: (x[1], x[0]))
        n = len(tracks[0][2])
        dur = (n - 1) / data["fps"]
        clip_items.append(
            f'<Item><Hash>{name}</Hash><Name>pack:/{name}.clip</Name><Type value="Animation" />'
            f'<Unknown30 value="0" /><Tags /><Properties /><AnimationHash>{name}_anim</AnimationHash>'
            f'<StartTime value="0" /><EndTime value="{dur:.7f}" /><Rate value="1" /></Item>')
        ids = "".join(f'<Item><BoneId value="{b}" /><Track value="{t}" /><Unk0 value="{1 if t == 1 else 0}" /></Item>'
                      for b, t, _ in tracks)
        seqs = []
        for s0 in range(0, max(n - 1, 1), SEQ_LIMIT):
            s1 = min(s0 + SEQ_LIMIT, n - 1) + 1
            items = "".join(
                "<Item><Channels>" + (_quat_channels(v[s0:s1]) if t == 1 else "".join(_raw(v[s0:s1, i]) for i in range(3)))
                + "</Channels></Item>" for b, t, v in tracks)
            seqs.append(f'<Item><Hash>hash_00000000</Hash><FrameCount value="{s1 - s0}" /><SequenceData>{items}</SequenceData></Item>')
        anim_items.append(
            f'<Item><Hash>{name}_anim</Hash><Unknown10 value="0" /><FrameCount value="{n}" />'
            f'<SequenceFrameLimit value="{SEQ_LIMIT}" /><Duration value="{dur:.7f}" /><Unknown1C>hash_00000000</Unknown1C>'
            f'<BoneIds>{ids}</BoneIds><Sequences>{"".join(seqs)}</Sequences></Item>')
    xml = ('<?xml version="1.0" encoding="UTF-8"?>\n<ClipDictionary><Clips>' + "".join(clip_items)
           + "</Clips><Animations>" + "".join(anim_items) + "</Animations></ClipDictionary>\n")
    open(path, "w").write(xml)

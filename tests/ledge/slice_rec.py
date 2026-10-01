#!/usr/bin/env python3
"""Copy a TSREC001 recording keeping only some frames (streaming, for recordings too large to load).

  slice_rec.py <src_session_dir> <dst_session_dir> --every 300 --window 20 [--all-frames-hook lp_curve ...]

Keeps every HOOKDEF, the FRAME/PAD/CALL records of frames whose offset from the first frame satisfies
offset % every < window, and all CALL records of the --all-frames-hook hooks.
"""
import argparse
import json
import os
import shutil
import struct


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--every", type=int, required=True)
    ap.add_argument("--window", type=int, required=True)
    ap.add_argument("--all-frames-hook", action="append", default=[])
    a = ap.parse_args()

    os.makedirs(a.dst, exist_ok=True)
    for name in ("spec.spec", "session.json"):
        shutil.copy(os.path.join(a.src, name), os.path.join(a.dst, name))
    keep_ids = set()
    first = None
    kept = {}
    with open(os.path.join(a.src, "rec.bin"), "rb") as f, open(os.path.join(a.dst, "rec.bin"), "wb") as o:
        hdr = f.read(32)
        assert hdr[:8] == b"TSREC001"
        o.write(hdr)
        while True:
            h = f.read(8)
            if len(h) < 8:
                break
            typ, n = struct.unpack("<II", h)
            body = f.read(n)
            if len(body) < n:
                break
            if typ == 1:
                hid = struct.unpack_from("<I", body, 0)[0]
                ln = struct.unpack_from("<H", body, 13)[0]
                if body[15:15 + ln].decode() in a.all_frames_hook:
                    keep_ids.add(hid)
                keep = True
            elif typ in (2, 4):
                frame = struct.unpack_from("<Q", body, 0)[0]
                if first is None:
                    first = frame
                keep = (frame - first) % a.every < a.window
            elif typ == 3:
                hid = struct.unpack_from("<I", body, 0)[0]
                frame = struct.unpack_from("<Q", body, 20)[0]
                keep = hid in keep_ids or (first is not None and (frame - first) % a.every < a.window)
            else:
                keep = True
            if keep:
                o.write(h)
                o.write(body)
                kept[typ] = kept.get(typ, 0) + 1
    print(json.dumps({"kept_records": kept, "bytes": os.path.getsize(os.path.join(a.dst, "rec.bin"))}))


if __name__ == "__main__":
    main()

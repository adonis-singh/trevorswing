#!/usr/bin/env python3
"""Video capture of a headless gamescope through its PipeWire stream.

  capture.py <gamescope pid> <out.mkv> <frames.csv>

Gamescope publishes its composited output as a PipeWire Video/Source node named `gamescope`, owned by the
gamescope process. This finds the node of the given gamescope PID, scales and encodes it on the GPU (CUDA,
NVENC H.264, 1280x720; the CPU videoconvert dropped frames when the machine was loaded) into a Matroska file and writes one CSV line per frame in the file:
`video_frame,mono_ns,raw_ns,mono_after_ns,source_seq,source_pts_ns,capture_start_ns,gamescope_pid`.
The first clock fields are source-arrival CLOCK_MONOTONIC,
CLOCK_MONOTONIC_RAW and CLOCK_MONOTONIC samples in that order; the two MONOTONIC
samples bracket the RAW read. Existing readers still use mono_ns. This clock pairing
does not measure game-to-display latency. source_seq is PipeWire's SPA header sequence,
exposed as GstBuffer.offset; source_pts_ns is the source buffer's stream PTS, not a
presentation timestamp (gamescope 3.16.31 supplies header pts=-1). The line is written when the frame enters the muxer,
so frames dropped by the parser or still in the pipeline at EOS do not get one). Prints `capturing` once the first frame arrived.
Runs until SIGINT/SIGTERM, then finishes the file cleanly.

The stream must be negotiated as BGRx: gamescope also offers NV12, which arrives as all-zero (green) frames.
Measured on vkcube and MSM2: 60 fps, frame interval median 16.66 ms.
"""
import collections
import json
import os
import signal
import subprocess
import sys
import threading
import time

import gi

gi.require_version("Gst", "1.0")
from gi.repository import Gst  # noqa: E402

W, H, KBPS = 1280, 720, 6000


def node_serial(pid, timeout=30):
    """object.serial of the PipeWire node published by gamescope process `pid`."""
    t0 = time.time()
    while True:
        objs = json.loads(subprocess.run(["pw-dump"], check=True, capture_output=True, text=True).stdout)
        clients = {o["id"]: (o.get("info") or {}).get("props") or {} for o in objs if o["type"].endswith("Client")}
        for o in objs:
            p = (o.get("info") or {}).get("props") or {}
            if (o["type"].endswith("Node") and p.get("node.name") == "gamescope"
                    and clients.get(p.get("client.id"), {}).get("application.process.id") == pid):
                return p["object.serial"]
        if time.time() - t0 > timeout:
            raise RuntimeError(f"no PipeWire node from gamescope pid {pid}")
        time.sleep(1)


def main():
    pid, out, csv = int(sys.argv[1]), sys.argv[2], sys.argv[3]
    Gst.init(None)
    serial = node_serial(pid)
    pipe = Gst.parse_launch(
        f"pipewiresrc name=src target-object={serial} do-timestamp=true ! video/x-raw,format=BGRx ! "
        f"cudaupload ! cudaconvertscale ! video/x-raw(memory:CUDAMemory),width={W},height={H},format=NV12 ! "
        f"nvh264enc name=enc bframes=0 bitrate={KBPS} ! h264parse name=parse ! matroskamux ! "
        f"filesink location={out}")
    f = open(csv, "w", buffering=1)  # line-buffered: frame times survive the game dying mid-capture
    f.write("video_frame,mono_ns,raw_ns,mono_after_ns,source_seq,source_pts_ns,capture_start_ns,gamescope_pid\n")
    n = [0]
    arrived = collections.deque()  # (source PTS, mono, raw, mono_after, source sequence)
    encoded_q = collections.deque()  # same source clock samples with encoder PTS
    pts_shift = []
    started = threading.Event()

    def at_source(pad, info):
        mono = time.monotonic_ns()
        raw = time.clock_gettime_ns(time.CLOCK_MONOTONIC_RAW)
        mono_after = time.monotonic_ns()
        buf = info.get_buffer()
        seq = "" if buf.offset == Gst.BUFFER_OFFSET_NONE else buf.offset
        arrived.append((buf.pts, mono, raw, mono_after, seq))
        started.set()
        return Gst.PadProbeReturn.OK

    # GStreamer swallows exceptions raised in probes, so a mismatch exits the process.
    def encoded(pad, info):
        # Frames come out of the encoder in source order (bframes=0) with the encoder's constant PTS shift.
        pts, mono, raw, mono_after, seq = arrived.popleft()
        shift = info.get_buffer().pts - pts
        if not pts_shift:
            pts_shift.append(shift)
        if shift != pts_shift[0]:
            print(f"encoded frame {n[0]}: PTS shift {shift} != {pts_shift[0]}", file=sys.stderr, flush=True)
            os._exit(1)
        encoded_q.append((info.get_buffer().pts, mono, raw, mono_after, seq, pts))
        return Gst.PadProbeReturn.OK

    def to_mux(pad, info):
        # A frame's line is written when it enters the muxer: frames h264parse drops (seen as encoded frames
        # with an earlier PTS) and frames still in the pipeline at EOS get none.
        pts = info.get_buffer().pts
        if pts == Gst.CLOCK_TIME_NONE:  # matroskamux drops buffers without a timestamp
            print("capture: h264parse sent a buffer without PTS", file=sys.stderr, flush=True)
            return Gst.PadProbeReturn.OK
        while encoded_q and encoded_q[0][0] < pts:
            print(f"capture: encoded frame at PTS {encoded_q.popleft()[0]} did not reach the muxer",
                  file=sys.stderr, flush=True)
        if not encoded_q or encoded_q[0][0] != pts:
            print(f"capture: muxer got PTS {pts} that the encoder did not emit", file=sys.stderr, flush=True)
            os._exit(1)
        _, mono, raw, mono_after, seq, pts = encoded_q.popleft()
        f.write(f"{n[0]},{mono},{raw},{mono_after},{seq},{pts},{capture_start_ns},{pid}\n")
        n[0] += 1
        return Gst.PadProbeReturn.OK

    pipe.get_by_name("src").get_static_pad("src").add_probe(Gst.PadProbeType.BUFFER, at_source)
    pipe.get_by_name("enc").get_static_pad("src").add_probe(Gst.PadProbeType.BUFFER, encoded)
    pipe.get_by_name("parse").get_static_pad("src").add_probe(Gst.PadProbeType.BUFFER, to_mux)
    stop = threading.Event()
    signal.signal(signal.SIGINT, lambda *_: stop.set())
    signal.signal(signal.SIGTERM, lambda *_: stop.set())
    capture_start_ns = time.monotonic_ns()
    pipe.set_state(Gst.State.PLAYING)
    bus = pipe.get_bus()
    said = False
    while not stop.is_set():
        msg = bus.timed_pop_filtered(100 * Gst.MSECOND, Gst.MessageType.ERROR)
        if msg:
            raise RuntimeError(f"capture error: {msg.parse_error()}")
        if started.is_set() and not said:
            print("capturing", flush=True)
            said = True
    pipe.send_event(Gst.Event.new_eos())
    msg = bus.timed_pop_filtered(20 * Gst.SECOND, Gst.MessageType.EOS | Gst.MessageType.ERROR)
    assert msg and msg.type == Gst.MessageType.EOS, f"capture did not finish: {msg and msg.parse_error()}"
    pipe.set_state(Gst.State.NULL)
    f.close()
    print(f"captured {n[0]} frames", flush=True)


if __name__ == "__main__":
    main()

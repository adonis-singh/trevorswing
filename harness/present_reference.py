#!/usr/bin/env python3
"""MSM2 reference takes whose every script row has its own encoded image (video_present_map.json, harness/presentation.py).

  present_reference.py record SESSION CONFIG [--seconds S] [--window N] [--like SESSION]
      CONFIG: a session json (save, pad, hero, pad_ms; e.g. harness/testset/high_swings.json). Takes the msm2 lock
      (MSM2_OWNER), records data/recordings/SESSION from the load with video, SPECS, the identity-observing gamescope
      (harness/gamescope_capture.patch), the producer clock (harness/capture_clock.c) and the NVAPI marker trace
      (the caller's MSM2_ENV, e.g. TS_REFRESH, is kept),
      stops the game, releases the lock, then runs `finish`. --seconds plays only the leading pad lines that cover
      S seconds of game time (the take keeps the played pad as pad.pad).
  present_reference.py finish SESSION [--window N] [--like SESSION]
      Capture checks (see finish()), then `map`; with --like, also over the rows that cover that take's first N rows
      of game time, and how this take's hero states compare with that take's there (like.same).
  present_reference.py map SESSION [--window N] [--out DIR]
      Joins the native Present packets (render_present), the NVAPI application -> device marker IDs
      (presentation-trace.log), the compositor's QueuePresent -> commit -> PipeWire buffer ledger (video_identity.*)
      and the encoded frames, proves the input phase (Primary render context clock = PAD frame, its dt and time
      recurrence equal the recorded frame's) and writes SESSION/video_present_map.json (or DIR/ for a dry run).
      Fails if a script row, or a row below N, has no image.

This is the msm2-harness delivery-fall procedure (capture_present_reference.py, audit_present_capture.py,
join_present_images.py, write_present_map.py and host-integration's view/PAD clock audits) as one tool.
"""
import argparse
import collections
import csv
import hashlib
import json
import mmap
import os
import re
import struct
import subprocess
import sys
import time
from pathlib import Path

HARNESS = Path(__file__).resolve().parent
REPO = HARNESS.parent
sys.path.insert(0, str(HARNESS))
import msm2  # noqa: E402
import recording  # noqa: E402
import states  # noqa: E402
from presentation import SOURCE_FILES, validate_map  # noqa: E402

SPECS = [HARNESS / "hook/specs/present_reference/answer.spec", HARNESS / "hook/specs/testset/perch.spec",
         HARNESS / "hook/specs/testset/input.spec", HARNESS / "hook/specs/present_reference/input.spec",
         HARNESS / "hook/specs/testset/camera.spec"]
# Gamescope 3.16.31 with harness/gamescope_capture.patch and its WSI layer, built by msm2-harness (delivery-fall).
COMPOSITOR = REPO / "data/scratch/msm2-harness/delivery-fall/compositor-source"
CLOCK_SO = REPO / "build/hook/capture_clock.so"  # make -C harness/hook ../../build/hook/capture_clock.so
PROTON_LOG = Path.home() / "Games/logs" / ("msm2b" if msm2.INSTANCE == "msm2b" else "") / "steam-2651280.log"
PRESENT_RET = 0x320724e  # render_present 0x31a8550's return address in the frame's Present path
MARKER_CALLERS = [0x31a8d48, 0x31a8d7b]  # SetLatencyMarker PRESENT_START (4) / PRESENT_END (5) inside it
CLOCK_RVA = 0xc10e6e0  # native clock object: +0 time f64, +8 dt f64, +0x28 frame counter u32


# ---------------------------------------------------------------- record

def played_pad(cfg, seconds):
    """(pad text, pad_ms) of the leading lines that cover `seconds` of game time."""
    lines = [l for l in (REPO / cfg["pad"]).read_text().splitlines() if l.split("#", 1)[0].split()]
    ms = cfg["pad_ms"]
    assert len(lines) == len(ms), f"{cfg['pad']}: {len(lines)} lines, pad_ms {len(ms)}"
    n = len(ms)
    if seconds is not None:
        n = next(i + 1 for i in range(len(ms)) if sum(ms[:i + 1]) >= seconds * 1000)
    return "".join(l + "\n" for l in lines[:n]), ms[:n]


def record(session, config, seconds, window, like):
    owner = os.environ["MSM2_OWNER"]
    cfg = json.loads(Path(config).read_text())
    out = msm2.RECORDINGS / session
    assert not out.exists(), f"{out} exists"
    assert CLOCK_SO.is_file(), f"{CLOCK_SO}: make -C harness/hook ../../build/hook/capture_clock.so"
    pad_text, pad_ms = played_pad(cfg, seconds)
    staged = REPO / "data/scratch/present_reference" / f"{session.replace('/', '_')}.pad"
    staged.parent.mkdir(parents=True, exist_ok=True)
    staged.write_text(pad_text)
    os.environ["MSM2_ENV"] = " ".join([
        *os.environ.get("MSM2_ENV", "").split(), f"TS_CAPTURE_CLOCK_SO={CLOCK_SO}", f"TS_CAPTURE_PRODUCER_CLOCK={out / 'video_producer.csv'}",
        f"TS_CAPTURE_IDENTITY_LOG={out / 'video_identity'}", f"TS_CAPTURE_GAMESCOPE={COMPOSITOR / 'build/src/gamescope'}",
        f"TS_CAPTURE_LAYER_DIR={COMPOSITOR / 'implicit_layer.d'}",
        "DXVK_NVAPI_LOG_LEVEL=trace", "VKD3D_SWAPCHAIN_DEBUG_LATENCY=1"])
    while not msm2.try_lock(owner):
        time.sleep(30)
    try:
        started = time.time()
        meta = msm2.record(session, cfg["save"], staged, pad_ms, SPECS, cfg.get("stall"), cfg["hero"], video=True,
                           from_load=True)
    finally:
        if msm2.game_started():
            msm2.stop()
        msm2.unlock()
    # Proton replaces the log at every launch: it is this take's.
    assert PROTON_LOG.stat().st_mtime > started
    (out / "presentation-trace.log").write_bytes(PROTON_LOG.read_bytes())
    (out / "pad.pad").write_text(pad_text)
    staged.unlink()
    meta.update(pad=msm2.repo_relative(out / "pad.pad"), pad_source=cfg["pad"], pad_lines=len(pad_ms),
                config=msm2.repo_relative(Path(config)), capture_load=os.getloadavg()[0])
    (out / "session.json").write_text(json.dumps(meta, indent=2) + "\n")
    finish(session, window, like)


def entered(session_dir):
    """Script frame dts and [(game seconds from script frame 0, hero state class)] entered from it."""
    start = json.loads((session_dir / "session.json").read_text())["script_start_frame"]
    rec = recording.load(session_dir, states.HOOKS)
    dts = [struct.unpack("<d", f.dt)[0] for f in rec.frames if f.index >= start]
    at = [0.0]
    for dt in dts:
        at.append(at[-1] + dt)
    return dts, [(at[f - start], s.removeprefix("Hero::")) for f, s in states.hero_states(rec, start)]


def finish(session, window, like):
    """Capture checks (written to session.json), then the map. Checks: no swim, a perch tangent (pc_bil_check) from
    script frame 0, the config's expect_states when the whole pad was played, and with `like` this take's script
    reaching the game time `window` rows of that take cover (its row there is `like.window_rows`). `like.same`: the
    hero states entered within that time equal that take's (up to the last two, at the window's edge); otherwise
    `like.first_difference_s` is when they first differ (replays drift: compare takes, keep the closest)."""
    out = msm2.RECORDINGS / session
    meta = json.loads((out / "session.json").read_text())
    cfg = json.loads((REPO / meta["config"]).read_text())
    dts, seq = entered(out)
    counts = collections.Counter(s for _, s in seq)
    failed = [f"{s} entered {counts[s]} < {n}" for s, n in cfg.get("expect_states", {}).items()
              if meta["pad_lines"] == len(cfg["pad_ms"]) and counts[s] < n]
    if counts["HeroStateSwim"]:
        failed.append("the hero ended up in the water")
    start = meta["script_start_frame"]
    perch = [c for c in recording.load(out, {"pc_bil_check"}).calls if c.frame >= start and c.phase == 0]
    if not perch:
        failed.append("no pc_bil_check call from script frame 0 (no perch tangent)")
    checks = dict(hero_states=dict(counts.most_common()), perch_checks=len(perch),
                  uncalled_hooks=meta["uncalled_hooks"])
    if like:
        like_dts, like_seq = entered(msm2.RECORDINGS / like)
        span = sum(like_dts[:window])
        a = [(t, s) for t, s in seq if t < span]
        b = [s for t, s in like_seq if t < span]
        differ = next((i for i, (x, y) in enumerate(zip(a, b)) if x[1] != y), None)
        script = sum(1 for p in recording.load(out, set()).pads if p.frame >= start and p.source)
        rows = next((i + 1 for i in range(len(dts)) if sum(dts[:i + 1]) >= span), None)
        checks["like"] = dict(session=like, window=window, game_seconds=span, window_rows=rows, script_rows=script,
                              first_difference_s=None if differ is None else a[differ][0],
                              same=differ is None and abs(len(a) - len(b)) <= 2,
                              take=[s for _, s in a], earlier=b)
        if rows is None or rows > script:
            failed.append(f"the script ends before {span:.3f} s of game time")
    checks["failed"] = failed
    meta["checks"] = checks
    (out / "session.json").write_text(json.dumps(meta, indent=2) + "\n")
    print(f"capture checks: {json.dumps(checks)}", flush=True)
    assert not failed, failed
    return write_map(out, out, checks.get("like", {}).get("window_rows", window))


# ---------------------------------------------------------------- map

def sha256(path):
    with open(path, "rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def clock_hooks(source):
    """Hooks that dump the native clock object (spec `pre clock img+0xc10e6e0 0x30`)."""
    names, cur = set(), None
    for line in (source / "spec.spec").read_text().splitlines():
        w = line.split()
        if w and w[0] == "hook":
            cur = w[1]
        elif w[:2] == ["pre", "clock"] and w[2] == f"img+{CLOCK_RVA:#x}":
            names.add(cur)
    return names


def read_recording(source):
    """Frames, PADs, native Presents with their PRESENT_START/END markers, Primary render contexts by native clock,
    and clock anchors (calls whose native frame counter is read in place)."""
    anchors = clock_hooks(source)
    frames, pads, presents, contexts, anchor_rows = {}, {}, [], collections.defaultdict(list), []
    active = collections.defaultdict(list)
    rec = None
    for c in recording.stream(source, {"render_present", "render_present_marker", "render_world"} | anchors):
        if isinstance(c, recording.Recording):
            rec = c
            continue
        if isinstance(c, recording.Frame):
            assert c.index not in frames
            frames[c.index] = c.dt
            continue
        if isinstance(c, recording.Pad):
            assert c.frame not in pads
            pads[c.frame] = c
            continue
        hook = rec.hooks[c.hook]
        labels = {d.id: d.label for d in hook.dumps}
        ds = {labels[d.id]: d for d in c.dumps if d.ok}
        if hook.name in anchors:
            if c.phase == 0:
                clock = ds["clock"]
                assert clock.addr == rec.image_base + CLOCK_RVA
                anchor_rows.append((c.frame, struct.unpack_from("<I", clock.data, 0x28)[0], bytes(clock.data[8:16])))
            continue
        if hook.name == "render_world":
            if c.phase or not all(k in ds for k in ("ctx", "view")):
                continue
            ctx, view = ds["ctx"].data, ds["view"].data
            if struct.unpack_from("<i", view, 0xf94)[0] != 0:  # Primary view role
                continue
            contexts[struct.unpack_from("<I", ctx, 0x790)[0]].append(dict(
                frame=c.frame, owner=ds["view"].addr, dt32=bytes(ctx[0x798:0x79c]), time=bytes(ctx[0x7a0:0x7a8]),
                basis=bytes(view[:0x40]).hex()))
            continue
        regs = recording.regs(ds["regs"].data) if "regs" in ds else None
        packet = bytes(ds["packet"].data)
        tick = struct.unpack_from("<I", packet)[0]
        if hook.name == "render_present":
            if c.phase == 0:
                assert not active[c.tid]
                assert struct.unpack("<Q", ds["ret"].data)[0] - rec.image_base == PRESENT_RET
                active[c.tid].append(dict(frame=c.frame, tid=c.tid, seq=c.seq, qpc_pre=c.qpc, native_tick=tick,
                                          packet=packet, markers=[]))
            else:
                p = active[c.tid].pop()
                assert p["seq"] == c.seq and p["packet"] == packet
                presents.append(closed(p, c.qpc, struct.unpack("<I", ds["status"].data)[0]))
        else:
            assert c.phase == 0 and len(active[c.tid]) == 1
            p = active[c.tid][-1]
            assert p["native_tick"] == tick == regs["r8"] and p["packet"] == packet
            p["markers"].append(dict(qpc=c.qpc, type=regs["rdx"],
                                     caller=struct.unpack("<Q", ds["ret"].data)[0] - rec.image_base,
                                     swapchain=struct.unpack("<Q", ds["swapchain_slot"].data)[0],
                                     hresult=regs["rdi"] & 0xffffffff))
    # rec_stop can fall inside a Present: one that already returned PRESENT_END S_OK is identified as well; one
    # whose markers came after the recording is not a recorded Present (its image is a post-recording one).
    for open_ in active.values():
        assert len(open_) <= 1
        for p in open_:
            if p["markers"]:
                presents.append(closed(p, p["markers"][-1]["qpc"], p["markers"][-1]["hresult"]))
    return frames, pads, presents, contexts, anchor_rows


def closed(p, qpc_post, status):
    """A hooked Present with its PRESENT_START (4) and PRESENT_END (5) markers, S_OK."""
    m = p["markers"]
    assert [r["type"] for r in m] == [4, 5] and [r["caller"] for r in m] == MARKER_CALLERS
    assert p["qpc_pre"] <= m[0]["qpc"] <= m[1]["qpc"] <= qpc_post
    assert m[0]["swapchain"] == m[1]["swapchain"] and m[1]["hresult"] == status == 0
    p.update(qpc_post=qpc_post)
    del p["packet"]
    return p


def recording_end(source):
    """The complete rec.bin boundary: last FRAME/CALL QPC and last PAD frame."""
    with open(source / "rec.bin", "rb") as f:
        raw = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    offset, last_qpc, final_pad = 32, 0, None
    while offset + 8 <= len(raw):
        kind, size = struct.unpack_from("<II", raw, offset)
        offset += 8
        assert offset + size <= len(raw), "torn recording tail"
        if kind == recording.FRAME:
            last_qpc = max(last_qpc, struct.unpack_from("<Q", raw, offset + 8)[0])
        elif kind == recording.CALL:
            last_qpc = max(last_qpc, struct.unpack_from("<Q", raw, offset + 28)[0])
        elif kind == recording.PAD:
            final_pad = struct.unpack_from("<Q", raw, offset)[0]
        offset += size
    assert offset == len(raw)
    return dict(qpc=last_qpc, final_pad_frame=final_pad, file_size=len(raw), complete_bytes=offset)


def encoded_images(source):
    """Per encoded video frame: the client's QueuePresent its PipeWire buffer composited (compositor ledger), with
    the vkd3d device marker ID it was bracketed by; and the device markers 4/5 by device ID."""
    ledgers = {int(p.stem.split(".")[-1]): [json.loads(line) for line in p.open()]
               for p in source.glob("video_identity.*.jsonl")}
    compositor = next(pid for pid, rows in ledgers.items() if any(r["kind"] == "pipewire" for r in rows))
    queues, returns, markers = {}, set(), collections.defaultdict(list)
    for pid, rows in ledgers.items():
        brackets = {}
        for r in rows:
            key = (r["tid"], r.get("swapchain"))
            if r["kind"] == "nv_marker":
                if r["marker"] == 10:
                    assert key not in brackets
                    brackets[key] = r["native_id"]
                elif r["marker"] == 11:
                    assert brackets.pop(key) == r["native_id"]
                elif r["marker"] in (4, 5):
                    markers[r["native_id"]].append(r)
            elif r["kind"] == "queue_pre":
                assert r["native_observed"] and brackets[key] == r["native_id"]
                qkey = (pid, r["token"], r["swapchain"])
                assert qkey not in queues
                queues[qkey] = r
            elif r["kind"] == "queue_post":
                qkey = (pid, r["token"], r["swapchain"])
                assert qkey in queues and qkey not in returns
                assert r["result"] == r["item_result"] == 0 and r["item_observed"]
                returns.add(qkey)
        assert not brackets
    assert queues.keys() == returns
    gl = ledgers[compositor]
    commits = {r["commit"]: r for r in gl if r["kind"] == "commit"}
    groups = []
    for r in gl:
        if r["kind"] == "pipewire":
            assert not r["corrupted"]
            groups.append(dict(header=r, layers=[]))
        elif r["kind"] == "layer":
            assert groups and groups[-1]["header"]["seq"] == r["seq"]
            groups[-1]["layers"].append(r)
    producer = list(csv.DictReader((source / "video_producer.csv").open()))
    encoded = list(csv.DictReader((source / "video_frames.csv").open()))
    observed = [g["header"]["seq"] for g in groups]
    assert observed == [int(r["source_seq"]) for r in producer]
    assert all(int(r["pid"]) == compositor and int(r["result"]) == 0 for r in producer)
    # The encoder's EOS may drop the producer's last buffers: an explicit suffix, never an interior gap.
    assert observed[:len(encoded)] == [int(r["source_seq"]) for r in encoded]
    assert all(int(r["gamescope_pid"]) == compositor for r in encoded)
    images = []
    for i, g in enumerate(groups[:len(encoded)]):
        assert len(g["layers"]) == g["header"]["layers"] == 1
        layer = g["layers"][0]
        q, c = queues[(layer["client_pid"], layer["token"], layer["swapchain"])], commits[layer["commit"]]
        for field in ("token", "client_pid", "client_tid", "swapchain", "image", "native_id", "native_observed"):
            assert c[field] == layer[field]
        assert (q["pid"], q["tid"], q["image"], q["native_id"]) == (
            layer["client_pid"], layer["client_tid"], layer["image"], layer["native_id"])
        assert q["native_observed"] == layer["native_observed"] == 1
        images.append(dict(video_frame=i, source_seq=g["header"]["seq"], fence=g["header"]["fence"],
                           commit=layer["commit"], vk_swapchain=layer["swapchain"], device_id=layer["native_id"]))
    probe = subprocess.run(["ffprobe", "-v", "error", "-count_frames", "-select_streams", "v:0", "-show_entries",
                            "stream=nb_read_frames", "-of", "csv=p=0", str(source / "video.mp4")],
                           check=True, capture_output=True, text=True).stdout
    assert int(probe) == len(encoded)
    return images, markers


NV_PREFIX = re.compile(r"^(\d+)\.(\d{3}):([0-9a-fA-F]+):([0-9a-fA-F]+):(.*)$")
NV_ENTRY = re.compile(r"trace:nvapi64:NvAPI_D3D_SetLatencyMarker \(ptr=([^,]+), "
                      r"\{version=(\d+),frameID=(\d+),markerType=([^,]+),rsvd\}\)")
NV_RETURN = re.compile(r"(?:info|trace):nvapi64:<-NvAPI_D3D_SetLatencyMarker: (.*)$")
NV_MAPPED = re.compile(r"info:vkd3d-proton:dxgi_vk_swap_chain_set_latency_marker: Setting present frame marker (\d+)\.")


def nvapi_remaps(path):
    """Successful PRESENT_START SetLatencyMarker calls: application frame ID -> the device marker ID vkd3d set inside
    the same call on the same thread (no ID offset is inferred)."""
    active, complete = {}, []
    with path.open(errors="replace") as f:
        for number, line in enumerate(f, 1):
            head = NV_PREFIX.match(line.rstrip())
            if not head:
                continue
            sec, ms, pid, tid, body = head.groups()
            key = (int(pid, 16), int(tid, 16))
            entry, end, mapped = NV_ENTRY.search(body), NV_RETURN.search(body), NV_MAPPED.search(body)
            if entry:
                assert key not in active, ("nested same-thread NVAPI call", number)
                _, version, native, marker = entry.groups()
                assert int(version) == 0x10058, ("NVAPI packet version", version)
                # The log's QPC is cut to milliseconds: an interval checked against the hooked call, never matched.
                t = (int(sec) * 1000 + int(ms)) * 10000
                active[key] = dict(pid=key[0], tid=key[1], qpc_low=t, qpc_high=t + 10000, native_id=int(native),
                                   marker=marker, device_ids=[])
            elif mapped:
                row = active[key]
                assert row["marker"] == "PRESENT_START" and not row["device_ids"], ("mapped marker", number)
                row["device_ids"].append(int(mapped[1]))
            elif end:
                row = active.pop(key)
                if row["marker"] == "PRESENT_START" and end[1] == "OK":
                    assert len(row["device_ids"]) == 1, ("successful Present marker without a device ID", number)
                    row["device_id"] = row["device_ids"][0]
                    complete.append(row)
                else:
                    assert not row["device_ids"], ("failed native marker with a device ID", number)
    assert complete and not active
    assert len({r["pid"] for r in complete}) == 1
    return complete


def write_map(source, out, window):
    meta = json.loads((source / "session.json").read_text())
    start = meta["script_start_frame"]
    frames, pads, presents, contexts, anchors = read_recording(source)
    end = recording_end(source)

    # PAD phase: the recorder's frame index is the native frame counter, and each row's Primary context consumed
    # that frame's dt with an exact time recurrence.
    assert anchors and all(tick == frame and dt == frames[frame] for frame, tick, dt in anchors), "clock anchors"
    rows = sorted(n for n in pads if n >= start)
    assert rows == list(range(start, rows[-1] + 1)) and end["final_pad_frame"] == rows[-1]
    script = [n for n in rows if pads[n].source]
    assert script == list(range(start, start + len(script)))
    phase = {}
    for tick in rows:
        ctxs = contexts.get(tick)
        if not ctxs:
            continue
        values = {(c["dt32"], c["time"], c["basis"]) for c in ctxs}
        assert len(values) == 1, ("Primary contexts of one clock differ", tick)
        dt = struct.unpack("<d", frames[tick])[0]
        assert ctxs[0]["dt32"] == struct.pack("<f", dt), ("Primary dt is not the PAD frame's", tick)
        prev = contexts[tick - 1][0]["time"]
        assert struct.pack("<d", struct.unpack("<d", prev)[0] + dt) == ctxs[0]["time"], ("time recurrence", tick)
        phase[tick] = dict(native_tick=tick, pad_frame=tick, script_row=tick - start, dt_f64_hex=frames[tick].hex(),
                           time_f64_hex=ctxs[0]["time"].hex(), source_owners=sorted({c["owner"] for c in ctxs}),
                           recorded_frames=sorted({c["frame"] for c in ctxs}))

    # Native image identity: encoded frame -> compositor buffer -> QueuePresent device ID -> the NVAPI call that set
    # it -> the hooked Present whose packet carries that application frame ID.
    images, markers = encoded_images(source)
    remaps = nvapi_remaps(source / "presentation-trace.log")
    by_native = {(r["tid"], r["native_id"]): r for r in remaps}
    by_device = {r["device_id"]: r for r in remaps}
    assert len(by_native) == len(by_device) == len(remaps), "ambiguous NVAPI IDs"
    bound, threads = {}, set()
    for p in presents:
        r = by_native[(p["tid"], p["native_tick"])]
        assert r["qpc_low"] <= p["markers"][1]["qpc"] and r["qpc_high"] > p["markers"][0]["qpc"]
        vk = markers[r["device_id"]]
        assert [x["marker"] for x in vk] == [4, 5] and len({(x["pid"], x["tid"], x["swapchain"]) for x in vk}) == 1
        assert r["device_id"] not in bound
        bound[r["device_id"]] = dict(p, vk_swapchain=vk[0]["swapchain"])
        threads.add(p["tid"])
    final_tick = max(p["native_tick"] for p in presents)
    rows_out, unavailable = [], []
    for im in images:
        p = bound.get(im["device_id"])
        if p is None:
            r = by_device[im["device_id"]]
            vk = markers[r["device_id"]]
            assert [x["marker"] for x in vk] == [4, 5] and vk[0]["swapchain"] == im["vk_swapchain"]
            assert r["tid"] in threads and r["qpc_low"] > end["qpc"] and r["native_id"] > final_tick, \
                ("encoded image without a recorded Present inside the recording", im)
            unavailable.append(dict(video_frame=im["video_frame"], native_tick=r["native_id"],
                                    device_id=im["device_id"], present_tid=r["tid"], observed_qpc_low=r["qpc_low"],
                                    observed_qpc_high=r["qpc_high"], source_seq=im["source_seq"],
                                    commit=im["commit"], fence=im["fence"],
                                    reason="Present after hook recording ended", basis_hex=None, pad_frame=None,
                                    script_frame=None, present_seq=None))
            continue
        assert not unavailable, "an image without a recorded Present before one with: not an EOS suffix"
        assert p["vk_swapchain"] == im["vk_swapchain"]
        tick = p["native_tick"]
        ctxs = contexts.get(tick)
        assert ctxs, ("Present without its Primary render context", tick)
        if tick in phase:
            pad_frame, script_frame = tick, tick - start
        else:
            assert tick < start, ("in-script Present without a proven input phase", tick)
            pad_frame = script_frame = None
        rows_out.append(dict(video_frame=im["video_frame"], native_tick=tick, pad_frame=pad_frame,
                             script_frame=script_frame, device_id=im["device_id"], present_seq=p["seq"],
                             present_tid=p["tid"], source_seq=im["source_seq"], commit=im["commit"],
                             fence=im["fence"], basis_hex=ctxs[0]["basis"], source_owner=ctxs[0]["owner"]))
    count = len(rows)
    covered = {r["script_frame"] for r in rows_out if r["script_frame"] is not None}
    missing = [i for i in range(count) if i not in covered]
    if unavailable:
        end["final_captured_present_tick"] = final_tick
    version = 3 if unavailable and len(missing) > 1 else 2 if unavailable else 1

    out.mkdir(parents=True, exist_ok=True)
    proofs = {
        "native_image": dict(images=rows_out, unavailable=unavailable, nvapi_present_scopes=len(remaps),
                             recorded_presents=len(presents), recording_end=end),
        "primary_camera": dict(primary_clocks=len(contexts),
                               contexts=[dict(native_tick=t, basis_hex=c[0]["basis"], source_owner=c[0]["owner"],
                                              recorded_frames=sorted({x["frame"] for x in c}))
                                         for t, c in sorted(contexts.items())]),
        "pad_phase": dict(script_start_frame=start, clock_anchors=len(anchors), rows=list(phase.values())),
    }
    proof_hashes = {}
    for name, data in proofs.items():
        path = out / f"video_present_{name}.json"
        path.write_text(json.dumps(data, separators=(",", ":")) + "\n")
        proof_hashes[name] = sha256(path)
    hashes = {name: sha256(source / name) for name in SOURCE_FILES}
    data = dict(version=version, source_hashes=hashes, proof_hashes=proof_hashes,
                native_present_identity_proven=True, primary_camera_clock_proven=True, pad_phase_proven=True,
                encoded_images=len(rows_out) + len(unavailable), script_start_frame=start,
                native_script_start_tick=start, actual_pad_rows=count, missing_script_images=missing,
                images=rows_out, acceptance_pass=False, legacy_timestamp_map_preserved=True,
                tool="harness/present_reference.py")
    if unavailable:
        data.update(unavailable_images=unavailable, recording_end=end)
    script_missing = [i for i in missing if i < len(script) or (window is not None and i < window)]
    assert not script_missing, f"script rows without an image: {script_missing}"
    vmap = validate_map(data, hashes)
    summary = dict(session=str(source), script_rows=len(script), pad_rows=count, mapped_rows=len(vmap),
                   missing=missing, script_missing=script_missing, encoded_images=data["encoded_images"],
                   unavailable_eos_images=len(unavailable), version=version, window=window)
    print(json.dumps(summary), flush=True)
    with (out / "video_present_map.json").open("x") as f:
        f.write(json.dumps(data, indent=2) + "\n")
    return summary


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("record")
    r.add_argument("session")
    r.add_argument("config")
    r.add_argument("--seconds", type=float)
    r.add_argument("--window", type=int)
    r.add_argument("--like")
    f = sub.add_parser("finish")
    f.add_argument("session")
    f.add_argument("--window", type=int)
    f.add_argument("--like")
    m = sub.add_parser("map")
    m.add_argument("session")
    m.add_argument("--window", type=int)
    m.add_argument("--out", type=Path)
    a = ap.parse_args()
    if a.cmd == "record":
        record(a.session, a.config, a.seconds, a.window, a.like)
    elif a.cmd == "finish":
        finish(a.session, a.window, a.like)
    else:
        source = msm2.RECORDINGS / a.session
        write_map(source, a.out or source, a.window)


if __name__ == "__main__":
    main()

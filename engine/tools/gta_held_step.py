"""Held-call capture for the held_step.h replays (engine/tests/held_step.h), inside a GTA session with the
TrevorSwingRE hook and the hooks' spec loaded: holds the game's thread at the entry of `hook` and reads the pages the
original code needs on it (pre.bin, rounds of `<replay> <rec> --missing`, each with the heap pages the new pages
point to), then holds the same call at its return and reads the same pages again (post.bin). <rec> also gets the
recording of the held call. `trigger` (optional) runs on another thread once the hold is set, for a call that a
command has to start and that blocks the command's reply until the release (a native)."""
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gta-re"))
import ctl  # noqa: E402

ROUNDS = 200


def peek_pages(pages, base, out):
    """Appends {u64 page, u64 unreadable, 4096 bytes} per live page to out; returns the readable pages' bytes."""
    got = {}
    with out.open("ab") as f:
        for page in sorted(pages):
            d = page - base
            try:
                data = bytes.fromhex(ctl.send("peek", f"img+{d:#x}" if d >= 0 else f"img-{-d:#x}", "4096").split()[2])
                f.write(struct.pack("<QQ", page, 0) + data)
                got[page] = data
            except RuntimeError as e:
                if "unreadable" not in str(e):
                    raise
                f.write(struct.pack("<QQ", page, 1) + bytes(4096))
    return got


def capture(rec, hook, replay, trigger=None):
    _, base, size = ctl.send("base").split()
    base, size = int(base, 16), int(size, 16)
    pre, post, miss = rec / "pre.bin", rec / "post.bin", rec / "missing.txt"
    ctl.send("rec_start", rec.name)
    started = None
    if trigger:
        # the DLL polls its control file every 5 ms: the hold is set well before the trigger's command arrives
        started = threading.Thread(target=lambda: (time.sleep(1), trigger()))
        started.start()
    print("held", hook, ctl.send("hold", hook, timeout=120), flush=True)
    ctl.send("rec_stop")
    pre.unlink(missing_ok=True)
    post.unlink(missing_ok=True)
    pre.touch()
    have = set()
    for r in range(ROUNDS):
        p = subprocess.run([str(replay), str(rec), "--missing", str(miss)], capture_output=True, text=True, timeout=600)
        if p.returncode not in (0, 1):
            raise RuntimeError(f"{replay.name} failed ({p.returncode}): {p.stdout[-2000:]} {p.stderr[-2000:]}")
        print(f"round {r}: {' / '.join(p.stdout.strip().splitlines()[-2:])}", flush=True)
        want = {int(x, 16) for x in miss.read_text().split()} - have
        if not want:
            break
        fetched = peek_pages(want, base, pre)
        have |= want
        ptrs = {v & ~0xfff for data in fetched.values() for v in struct.unpack("<512Q", data)
                if v % 8 == 0 and 0x10000 <= v < 0x800000000000 and not base <= v < base + size} - have
        peek_pages(ptrs, base, pre)
        have |= ptrs
    else:
        raise RuntimeError(f"{hook} still needs pages after {ROUNDS} rounds")
    print("held", hook, "at its return", ctl.send("hold_return", timeout=120), flush=True)
    peek_pages(have, base, post)
    ctl.send("release")
    if started:
        started.join()
    print(f"{hook}: {len(have)} pages", flush=True)

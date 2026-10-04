"""Held-call capture for the held_step.h replays (engine/tests/held_step.h), inside a GTA session with the
TrevorSwingRE hook and the hooks' spec loaded: holds the game's thread at the entry of `hook` (comma-separated hooks:
the next call of any of them; capture returns the held one's name) and reads the pages the
original code needs on it into pre.bin: the pages of the last capture in <rec> if the game has the same image base
(base.txt), then rounds of `<replay> <rec> --missing --fetch`, whose run reads each page it misses from the game when
it reaches it (a page it still lists is read again with two levels of the heap pages it points to), until a round
misses none and the original returns. The game's other threads are suspended from the hold at the entry to the
release (hook freeze: they write, allocate and run the game's frames while the call is held). Then it holds the same
call at its return and reads the same pages again (post.bin), recording <rec>/run from the release at the entry to
the hold at the return. The replay's serial job flags (`<replay> --serial`, held_step.h Call.serial) are set in the
game before the rounds, as the replay sets them, and stay set. <rec> also gets the recording of the held call.
`trigger` (optional) runs on another thread once the hold is set, for a call that a command has to start and that
blocks the command's reply until the release (a native). With `keep` the call stays held at its return and the game
frozen: the next capture's hold then gets the hook's very next call (consecutive calls)."""
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "gta-re"))
import ctl  # noqa: E402

ROUNDS = 200
RECORDINGS = Path(__file__).resolve().parents[2] / "data/recordings/gta"  # the hook's rec_start root
DEPTH, MAX_PAGES = 2, 10000  # per round: the pointer levels below the missing pages, and the cap on the pages they add


def peek_pages(want, have, out, depth):
    """Appends the pages in `want` and `depth` levels of the heap pages they point to, none in `have`, to out as
    {u64 page, u64 unreadable, 4096 bytes} (the DLL's peek_pages); returns the pages written."""
    req, res = ctl.CTL / "peek_pages.in", ctl.CTL / "peek_pages.out"
    req.write_text("".join(f"h {p:x}\n" for p in have) + "".join(f"w {p:x}\n" for p in want))
    cap = len(want) + (MAX_PAGES if depth else 0)
    print("peek_pages", ctl.send("peek_pages", str(req), str(res), str(depth), str(cap), timeout=300), flush=True)
    data = res.read_bytes()
    with out.open("ab") as f:
        f.write(data)
    return pages_in(data)


def pages_in(data):
    """The pages of {u64 page, u64 unreadable, 4096 bytes} records."""
    return {struct.unpack_from("<Q", data, o)[0] for o in range(0, len(data), 16 + 4096)}


def capture(rec, hook, replay, trigger=None, keep=False, on_hold=None):
    pre, post, miss, base_file = rec / "pre.bin", rec / "post.bin", rec / "missing.txt", rec / "base.txt"
    # the game stops answering after a minute or two on a held main thread: the pages of the last capture in this
    # boot (the same image base) first, with the pages they point to now (objects moved or added since)
    base = ctl.send("base").split()[1]
    same_boot = pre.exists() and base_file.exists() and base_file.read_text().strip() == base
    old = pre.read_bytes() if same_boot else b""
    rec.mkdir(parents=True, exist_ok=True)
    base_file.write_text(base + "\n")
    seed = pages_in(old)
    name = rec.resolve().relative_to(RECORDINGS.resolve()).as_posix()
    ctl.send("rec_start", name)
    started = None
    if trigger:
        # the DLL polls its control file every 5 ms: the hold is set well before the trigger's command arrives
        started = threading.Thread(target=lambda: (time.sleep(1), trigger()), daemon=True)
        started.start()
    reply = ctl.send("hold", hook, timeout=120)
    print("held", reply, flush=True)
    held_hook = reply.split()[2]
    print("freeze", ctl.send("freeze"), flush=True)
    held = time.monotonic()
    ctl.send("rec_stop")
    # Audit live task/owner identities while the entry and all other game threads are frozen.
    if on_hold:
        on_hold(rec, held_hook)
    pre.unlink(missing_ok=True)
    post.unlink(missing_ok=True)
    serial = rec / "serial.txt"
    subprocess.run([str(replay), str(rec), "--serial", str(serial)], check=True, timeout=60)
    old = []
    for count, flag in (line.split() for line in serial.read_text().splitlines()):
        for rva, value in ((count, "00000000"), (flag, "01")):
            old.append(f"{rva}={ctl.send('poke', f'img+0x{rva}', value).split()[2]}")
    print("serial", " ".join(old), flush=True)
    pre.touch()
    have = peek_pages(seed, set(), pre, DEPTH if seed else 0)
    for r in range(ROUNDS):
        p = subprocess.run([str(replay), str(rec), "--missing", str(miss), "--fetch", str(ctl.CTL)],
                           capture_output=True, text=True, errors="replace", timeout=600)
        have |= pages_in(pre.read_bytes())
        if p.returncode not in (0, 1):
            raise RuntimeError(f"{replay.name} failed ({p.returncode}): {p.stdout[-2000:]} {p.stderr[-2000:]}")
        print(f"round {r} at {time.monotonic() - held:.1f} s: {' / '.join(p.stdout.strip().splitlines()[-2:])}", flush=True)
        want = {int(x, 16) for x in miss.read_text().split()} - have
        if not want:
            if p.returncode:
                raise RuntimeError(f"{held_hook}: the original stops with no pages missing: "
                                   f"{p.stdout.strip().splitlines()[-2]}")
            break
        have |= peek_pages(want, have, pre, DEPTH)
    else:
        raise RuntimeError(f"{held_hook} still needs pages after {ROUNDS} rounds")
    ctl.send("rec_start", f"{name}/run")
    # a call that queues RAGE tasks waits for them (the replays run them inline): the game's workers run them
    tasks = " run inline" in p.stdout
    if tasks:
        print("thaw", ctl.send("thaw"), flush=True)
    print("held", held_hook, "at its return", ctl.send("hold_return", timeout=120), flush=True)
    if tasks:
        print("freeze", ctl.send("freeze"), flush=True)
    peek_pages(have, set(), post, 0)
    ctl.send("rec_stop")
    if not keep:
        ctl.send("release")
    if started:
        started.join()
    print(f"{held_hook}: {len(have)} pages, held {time.monotonic() - held:.1f} s", flush=True)
    return held_hook

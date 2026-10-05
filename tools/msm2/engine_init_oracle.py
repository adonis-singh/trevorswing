#!/usr/bin/env python3
"""The Game's engine-init phase (engine/src/game/msm2_engine_init.cpp) against the shipped game's.

  engine_init_oracle.py spec OURS OUT.spec      native hook spec for the steps in OURS (a tse_msm2_engine_init_oracle
                                                output): each step function's top-level engine-init calls (callers in
                                                35070e0, 2af6060, 2a6b420, and for the steps the Game takes from them
                                                2dba720 and 436c1e0) with the 0x400 bytes at rcx on return, and the users
                                                system 9f97f00 with its pointees at game init 374b30's entry (the hook DLL
                                                attaches during engine init, after its first four calls)
  engine_init_oracle.py capture SESSION SPEC    launch MSM2 (msm2 lock, canonical save) with SPEC at attach, record into
                                                data/recordings/SESSION until game init 374b30 is entered, stop
  engine_init_oracle.py compare REC OURS        users system on the fields game init and the Actor path read, then each
                                                step's object; prints the differences, exit 1 when the users fields differ
"""
import os
import struct
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
EXE = Path.home() / "Games/MSM2/Spider-Man2.exe"
USERS, USERS_BYTES, OBJECT_BYTES = 0x9f97f00, 0x1490, 0x400
GAME_INIT = 0x374B30  # the application's game init (vf e8), called by 35070e0 after engine init 2af6060
CALLERS = (0x35070E0, 0x2AF6060, 0x2A6B420, 0x2DBA720, 0x436C1E0)
IMAGE_BYTES = 0xCF00000
# The users system's fields read by game init (374b30) and the Actor path (28a7060 .. 28a4120), from a page-protection
# read trace of the translated program (docs/log/claude-standalone.md, 2026-10-05): (offset, bytes, kind) with kind
# 'v' value, 'p' pointer whose pointee (0x400 bytes) is compared, 'u' pointer to user 0 (users+488).
USER0 = 0x488
USERS_READ = [
    (0x0, 8, 'v'), (0x290, 2, 'v'), (0x294, 4, 'v'), (0x470, 8, 'u'), (0x480, 4, 'v'),
    (USER0 + 0x10, 0x8F * 4, 'v'),                     # user 0's button table (29dba40)
    (0x6D4, 4, 'v'), (0x6D8, 4, 'v'),                  # user 0's input object (user+8) +24c, +250
    (0x6F0, 8, 'p'), (0x6F8, 8, 'v'), (0x700, 8, 'p'), (0x708, 8, 'v'), (0x710, 8, 'p'), (0x718, 0x10, 'v'),
    (0x728, 8, 'p'), (0x730, 8, 'v'), (0x738, 8, 'p'), (0x740, 8, 'p'), (0x748, 8, 'p'), (0x750, 0x10, 'v'),
    (0x768, 4, 'v'), (0x82C, 4, 'v'),
]


def function_ends():
    """Function start -> end from .pdata, a function's directly following chained entries (UNW_FLAG_CHAININFO) merged."""
    d = EXE.read_bytes()
    pe = struct.unpack_from('<I', d, 0x3C)[0]
    n = struct.unpack_from('<H', d, pe + 6)[0]
    opt = pe + 24
    o = opt + struct.unpack_from('<H', d, pe + 20)[0]
    secs = [struct.unpack_from('<IIII', d, o + i * 40 + 8) for i in range(n)]
    off = lambda rva: next(rva - va + raw for vs, va, rs, raw in secs if va <= rva < va + max(vs, rs))
    rva, size = struct.unpack_from('<II', d, opt + 112 + 3 * 8)
    entries = sorted(struct.unpack_from('<III', d, off(rva) + 12 * i) for i in range(size // 12))
    ends = {}
    i = 0
    while i < len(entries):
        b, e, _ = entries[i]
        while i + 1 < len(entries) and entries[i + 1][2] and d[off(entries[i + 1][2] & ~3)] >> 3 & 4 \
                and entries[i + 1][0] <= e + 16:
            i += 1
            e = entries[i][1]
        ends[b] = e
        i += 1
    return ends


def load_ours(path):
    d = Path(path).read_bytes()
    base = struct.unpack_from('<Q', d, 0)[0]
    p, records = 8, []
    while p < len(d):
        n = struct.unpack_from('<I', d, p)[0]
        label = d[p + 4:p + 4 + n].decode()
        p += 4 + n
        address, size = struct.unpack_from('<QI', d, p)
        p += 12
        records.append((label, address, d[p:p + size] if size else None))
        p += size
    return base, records


def spec(ours, out):
    _, records = load_ours(ours)
    ends = function_ends()
    callers = ' '.join(f'{f:x}-{ends[f]:x}' for f in CALLERS)
    steps = []
    for label, _, _ in records:
        if label.startswith('step ') and label[5:] not in steps:
            steps.append(label[5:])
    # every step the Game called, also those whose first argument was not readable (no record)
    lines = ['frame_source xinput', 'frame_dt img+0xc10e6e8 8', f'hook users_game_init {GAME_INIT:x}',
             f'  pre users img+{USERS:#x} {USERS_BYTES:#x}']
    lines += [f'  pre u{o:x} [img+{USERS + o:#x}] {OBJECT_BYTES:#x}' for o in range(0, USERS_BYTES, 8)]
    for s in steps:
        lines += [f'hook s{s} {s}', f'  callers {callers}', f'  post obj entry:rcx {OBJECT_BYTES:#x}']
    Path(out).write_text('\n'.join(lines) + '\n')
    print(f'{len(steps)} step functions')


def capture(session, spec_path):
    sys.path.insert(0, str(REPO / 'harness'))
    os.environ.setdefault('MSM2_OWNER', 'claude-standalone')
    import msm2
    from ctl import Ctl, winpath
    os.environ['MSM2_ENV'] = 'TS_SPEC=' + winpath(spec_path).replace('\\', '\\\\')  # through tmux's shell
    if not msm2.try_lock(os.environ['MSM2_OWNER']):
        sys.exit(3)
    try:
        msm2.restore_save('canonical')
        # the recording starts as soon as the hook's control server answers (engine init begins ~2 s after launch;
        # msm2.start() returns later), from a thread polling while start() waits for gamescope
        started = {}

        def connect():
            t = time.time()
            while time.time() - t < 120:
                try:
                    started['c'] = Ctl()
                    started['c'].cmd('rec_start ' + session.replace('/', '\\'))
                    return
                except OSError:
                    time.sleep(0.005)
        import threading
        poll = threading.Thread(target=connect)
        poll.start()
        msm2.start()
        poll.join()
        c = started['c']
        t = time.time()
        while 'users_game_init=1' not in c.cmd('calls'):
            if time.time() - t > 300:
                raise TimeoutError('374b30 not called')
            time.sleep(0.5)
        time.sleep(1)
        print(c.cmd('rec_stop'))
    finally:
        if msm2.game_started():
            msm2.stop()
        msm2.unlock()


def native(rec_path):
    sys.path.insert(0, str(REPO / 'harness'))
    import recording
    rec = recording.load(rec_path)
    hooks = {h.id: h for h in rec.hooks.values()}
    end = next(c for c in rec.calls if hooks[c.hook].name == 'users_game_init')
    users = {}
    steps = []
    for c in rec.calls:  # in the order they were made (one thread)
        h = hooks[c.hook]
        defs = {d.id: d for d in h.dumps}
        if c is end:
            for d in c.dumps:
                users[defs[d.id].label] = (d.addr, d.data) if d.ok else None
            break
        if h.name.startswith('s') and c.phase == 1 and c.tid == end.tid:
            d = c.dumps[0]
            steps.append((h.name[1:], (d.addr, d.data) if d.ok else None))
    return rec.image_base, users, steps


def norm(v, base, ours):
    """An 8-byte value: image pointers as rvas; a pointer of our process (0x7f.. 0000) against any native nonzero value
    above 64 KiB is 'pointer'."""
    if base <= v < base + IMAGE_BYTES:
        return ('img', v - base)
    if ours and v >> 40 == 0x7F:
        return 'pointer'
    return v


def same_block(a, nb, b, ob):
    bad = []
    for k in range(0, min(len(a), len(b)) - 7, 8):
        x, y = struct.unpack_from('<Q', a, k)[0], struct.unpack_from('<Q', b, k)[0]
        nx, ny = norm(x, nb, False), norm(y, ob, True)
        if ny == 'pointer' and isinstance(nx, int) and nx >= 0x10000:
            continue
        if nx != ny:
            bad.append(k)
    return bad


def compare(rec_path, ours_path):
    nb, nusers, nsteps = native(rec_path)
    ob, records = load_ours(ours_path)
    ousers = {}
    osteps = []
    for label, address, data in records:
        d = None if data is None else (address, data)
        if label == 'users':
            ousers['users'] = d
        elif label.startswith('users '):
            ousers['u' + label[6:]] = d
        else:
            osteps.append((label[5:], d))
    nu, ou = nusers['users'][1], ousers['users'][1]
    failures = 0
    for off, size, kind in USERS_READ:
        a, b = nu[off:off + size], ou[off:off + size]
        if kind == 'v':
            ok = a == b if size != 8 else norm(struct.unpack('<Q', a)[0], nb, False) == norm(struct.unpack('<Q', b)[0], ob, False)
            why = '' if ok else f'native {a.hex()} ours {b.hex()}'
        elif kind == 'u':
            x, y = struct.unpack('<Q', a)[0], struct.unpack('<Q', b)[0]
            ok = x - (nb + USERS) == USER0 and y - (ob + USERS) == USER0
            why = '' if ok else f'native {x:#x} ours {y:#x} (user 0: users+{USER0:x})'
        else:
            pa, pb = nusers.get(f'u{off:x}'), ousers.get(f'u{off:x}')
            if pa is None or pb is None:
                ok, why = pa is None and pb is None, 'pointee readable on one side only'
            else:
                bad = same_block(pa[1], nb, pb[1], ob)
                ok, why = not bad, 'pointee differs at ' + ' '.join(f'{k:x}' for k in bad[:16])
        print(f'users+{off:x} ({size}): {"ok" if ok else "DIFFERS " + why}')
        failures += not ok
    print(f'users system: {len(USERS_READ) - failures}/{len(USERS_READ)} read fields match')
    # steps: the k-th top-level call of each function, native vs ours
    from collections import defaultdict
    nby, oby = defaultdict(list), defaultdict(list)
    for rva, d in nsteps:
        nby[rva].append(d)
    for rva, d in osteps:
        oby[rva].append(d)
    seen = defaultdict(int)
    for rva, d in osteps:
        k = seen[rva]
        seen[rva] += 1
        n = nby[rva][k] if k < len(nby[rva]) else 'missing'
        if n == 'missing':
            print(f'step {rva} #{k}: no native top-level call')
            continue
        if n is None or d is None:
            print(f'step {rva} #{k}: ' + ('same (rcx not an object)' if n is None and d is None else
                                          f'rcx readable only {"ours" if n is None else "native"}'))
            continue
        bad = same_block(n[1], nb, d[1], ob)
        print(f'step {rva} #{k}: ' + ('same' if not bad else f'{len(bad)} qwords differ: ' + ' '.join(f'{x:x}' for x in bad[:12])))
    for rva in nby:
        if len(nby[rva]) > seen.get(rva, 0):
            print(f'step {rva}: native has {len(nby[rva]) - seen.get(rva, 0)} more top-level calls')
    return 1 if failures else 0


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ('spec', 'capture', 'compare'):
        sys.exit(__doc__)
    cmd, args = sys.argv[1], sys.argv[2:]
    if cmd == 'spec':
        spec(*args)
    elif cmd == 'capture':
        capture(*args)
    else:
        sys.exit(compare(*args))


if __name__ == '__main__':
    main()

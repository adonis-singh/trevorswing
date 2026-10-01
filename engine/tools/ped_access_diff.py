#!/usr/bin/env python3
"""ped_access_diff.py LOOP_LOG HOST_LOG: the ped physics step on the dump (tse_ped_dump_trace --loop --access) against
the same step on the engine-built ped (tse_ped_host_replay --access) of one recording, call by call: first reads
whose value differs, ranked by calls (a wrong or missing capture entry), then addresses only the loop reads (where
the paths part). Values are 4 bytes at the address, so a byte read next to a relocated pointer shows as differing."""
import collections
import sys


def load(path):
    calls = []
    for line in open(path):
        f = line.split()
        if f[0] == "call":
            calls.append((f[3], {}))
        elif f[0] in ("R", "W"):
            calls[-1][1][int(f[1], 16)] = (f[0], f[-1])
    return calls


loop, host = load(sys.argv[1]), load(sys.argv[2])
assert len(loop) == len(host), (len(loop), len(host))
bad = collections.Counter()
ex = {}
only_loop = collections.Counter()
base = None
for line in open(sys.argv[1]):
    if line.startswith("call"):
        base = int(line.split()[7], 16)
        break
for n, ((hl, a), (hh, b)) in enumerate(zip(loop, host)):
    assert hl == hh, (n, hl, hh)
    for addr, (k, v) in a.items():
        if k != "R":
            continue
        if addr not in b:
            only_loop[hl, addr] += 1
            continue
        if b[addr][0] == "R" and b[addr][1] != v:
            bad[hl, addr] += 1
            ex.setdefault((hl, addr), (n, v, b[addr][1]))


def name(a):
    return f"img+{a - base:#x}" if base <= a < base + 0x6000000 else f"{a:#x}"


print(f"{len(loop)} calls; first reads with another value: {sum(bad.values())} at {len(bad)} addresses")
for (h, a), k in bad.most_common(40):
    n, v, w = ex[h, a]
    print(f"  {h} {name(a)}: {k} calls (first call {n}: loop {v} host {w})")
print(f"read in the loop only: {sum(only_loop.values())} at {len(only_loop)} addresses")
for (h, a), k in only_loop.most_common(15):
    print(f"  {h} {name(a)}: {k} calls")

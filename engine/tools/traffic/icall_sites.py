#!/usr/bin/env python3
"""lift.py --site arguments from a traced call's indirect calls and jumps (tse_traffic_replay --trace out ->
out.icalls, lines "SITE rva TARGET" or "SITE ADDRESS" for targets outside the image). One argument per site,
dispatching on the observed targets: --site SITE=@T1,T2,... Jumps whose targets are all inside the site's own
function are jump tables and calls through [rip+slot] with no target in the image are imports; lift.py handles
both itself, so they are left out (a [rip+slot] call to image code, a .data function pointer, gets its --site). Targets outside the image (the replay's
stubs, ucrtbase) are printed to stderr; the caller decides what those sites become.

  python3 engine/tools/traffic/icall_sites.py <out.icalls> ...  (the union of the files)
"""
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "gta-re"))
from gta5 import img  # noqa: E402


def kind(im, site):
    b = im.bytes(site, 3)
    p = 1 if b[0] & 0xF0 == 0x40 else 0
    if b[p] != 0xFF:
        raise SystemExit(f"site {site:#x}: not an ff call/jmp")
    return {2: "call", 4: "jmp"}[(b[p + 1] >> 3) & 7]


def through_slot(im, site):
    """call/jmp [rip+disp]: an import slot (lift.py resolves those itself: --icall, CRT) or a .data function pointer."""
    b = im.bytes(site, 3)
    p = 1 if b[0] & 0xF0 == 0x40 else 0
    return b[p + 1] & 0xC7 == 0x05


def main(paths):
    im = img()
    targets, outside = defaultdict(set), defaultdict(set)
    for line in "\n".join(Path(p).read_text() for p in paths).split("\n"):
        if not line:
            continue
        f = line.split()
        site = int(f[0], 16)
        if f[1] == "rva":
            targets[site].add(int(f[2], 16))
        else:
            outside[site].add(int(f[1], 16))
    for site in sorted(set(targets) | set(outside)):
        if through_slot(im, site) and not targets[site]:
            continue
        if outside[site]:
            print(f"site {site:#x} ({kind(im, site)}): targets outside the image "
                  + ",".join(f"{t:#x}" for t in sorted(outside[site])), file=sys.stderr)
            continue
        ts, f = targets[site], im.func_of(site)
        if kind(im, site) == "jmp" and f is not None and all(im.func_of(t) == f for t in ts):
            continue
        print(f"--site {site:x}=@" + ",".join(f"{t:x}" for t in sorted(ts)))


if __name__ == "__main__":
    main(sys.argv[1:])

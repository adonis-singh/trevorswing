#!/usr/bin/env python3
"""Move-network parameters the player's motion task sent (spec mvparams) in a GTA recording.

  mv_rec.py <session> sites            per (hook, return site, id): calls, value range
  mv_rec.py <session> frames [a b]     per frame: name=value for floats, flags, triggers
"""
import collections, struct, sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "harness"))
sys.path.insert(0, str(REPO / "gta-re"))
import recording as R  # noqa: E402

HOOKS = {"mv_float", "mv_flag", "mv_trig", "mv_pair"}


def names():
    def joaat(s):
        h = 0
        for c in s.lower().encode():
            h = (h + c) & 0xffffffff
            h = (h + (h << 10)) & 0xffffffff
            h ^= h >> 6
        h = (h + (h << 3)) & 0xffffffff
        h ^= h >> 11
        return (h + (h << 15)) & 0xffffffff
    out = {}
    for l in open(REPO / "data/gta-re/mv_ids.txt"):
        a, h = l.split()
        out.setdefault(int(h, 16), "id@" + a)
    for l in open(REPO / "gta-re/mrf_names.txt"):
        l = l.split("#")[0].strip()
        if l:
            out[joaat(l)] = l
    return out


def calls(session):
    rec = R.load(str(REPO / "data/recordings/gta" / session), HOOKS)
    hn = {h.id: h.name for h in rec.hooks.values()}
    dl = {h.id: {d.id: d.label for d in h.dumps} for h in rec.hooks.values()}
    nm = names()
    for c in rec.calls:
        d = {dl[c.hook][x.id]: x.data for x in c.dumps}
        r = R.regs(d["regs"])
        n = hn[c.hook]
        name = nm.get(struct.unpack_from("<I", d["id"])[0], "?")
        ret = struct.unpack_from("<Q", d["ret"])[0] - rec.image_base
        if n == "mv_float":
            v = struct.unpack_from("<f", r["xmm"][2])[0]
        elif n == "mv_flag":
            v = r["rdx"] & 0xff
        elif n == "mv_pair":
            v = nm.get(struct.unpack_from("<I", d["id2"])[0], "?")
        else:
            v = None
        yield c.frame, n, ret, name, v


def main():
    s, mode = sys.argv[1], sys.argv[2]
    if mode == "sites":
        st = collections.defaultdict(list)
        for f, n, ret, name, v in calls(s):
            st[(n, ret, name)].append(v)
        for (n, ret, name), vs in sorted(st.items()):
            if n == "mv_float":
                desc = f"min {min(vs):.4g} max {max(vs):.4g}"
            else:
                desc = str(dict(collections.Counter(vs)))
            print(f"{n:8} {ret:#x} {name:24} {len(vs):6}  {desc}")
    else:
        a, b = (int(sys.argv[3]), int(sys.argv[4])) if len(sys.argv) > 4 else (0, 1 << 62)
        cur, line = None, []
        for f, n, ret, name, v in calls(s):
            if not a <= f <= b:
                continue
            if f != cur:
                if line:
                    print(cur, " ".join(line))
                cur, line = f, []
            line.append(f"{name}={v:.4g}" if n == "mv_float" else (f"{name}:{v}" if n != "mv_trig" else f"!{name}"))
        if line:
            print(cur, " ".join(line))


main()

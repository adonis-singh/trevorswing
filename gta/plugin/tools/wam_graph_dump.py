#!/usr/bin/env python3
"""Reads a WAM / bot-react graph file (TSWAM001, built by wam_graph.py) as text: nodes with their decoded defs, the
connections with plug names, the chains that lead to an action. Run with python3 from the repo root; no game needed.

  wam_graph_dump.py <twam> summary                node classes and counts
  wam_graph_dump.py <twam> actions                every WAMAction node: index, ActionName, HeroStateType
  wam_graph_dump.py <twam> table [name,name,...]  actions (all, or those whose ActionName contains a name): selector
                                                  tags, anim varieties (hero class | guest class), damage, ranges
  wam_graph_dump.py <twam> node N [N ...]         one node's decoded def (plug values included)
  wam_graph_dump.py <twam> io N [N ...]           a node's connections, by plug name
  wam_graph_dump.py <twam> chains N [N ...]       the signal chains from the graph's start to an action node
Def fields are decoded with data/re/reflect.tsv and data/re/enums.tsv; polymorphic objects show their type; the
dynamic arrays of enums (SelectorTags) show their names. Offsets and layout: docs in gta/plugin/tools/wam_graph.py.
"""
import collections
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "assets"))
from msm2lib.core import crc32_name  # noqa: E402

SCALAR = {0: "B", 1: "H", 2: "I", 3: "Q", 4: "b", 5: "h", 6: "i", 7: "q", 8: "f", 9: "d", 0xF: "B", 0x11: "Q"}


class Graph:
    def __init__(self, path):
        d = Path(path).read_bytes()
        if d[:8] != b"TSWAM001":
            raise SystemExit(f"{path}: not TSWAM001")
        _, nn, nc, bs, nr = struct.unpack_from("<5I", d, 8)
        o = 28
        self.nodes = [struct.unpack_from("<IIQII", d, o + 24 * i) for i in range(nn)]  # class, def, id, plugs, first
        o += 24 * nn
        np_ = sum(n[3] for n in self.nodes)
        self.plugs = [struct.unpack_from("<IIQIBBH", d, o + 24 * i) for i in range(np_)]  # field, off, id, type, out
        o += 24 * np_
        conns = [struct.unpack_from("<QQ", d, o + 16 * i) for i in range(nc)]
        o += 16 * nc
        self.blob = bytearray(d[o:o + bs])
        self.plug_node = {}
        for ni, n in enumerate(self.nodes):
            for k in range(n[3]):
                p = self.plugs[n[4] + k]
                self.plug_node[p[2]] = (ni, p)
        self.out_e, self.in_e = collections.defaultdict(list), collections.defaultdict(list)
        for s, t in conns:
            if s in self.plug_node and t in self.plug_node:
                self.out_e[s].append(t)
                self.in_e[t].append(s)
        self.types, self.by_hash, self.members = {}, {}, {}
        for line in open(ROOT / "data/re/reflect.tsv"):
            if line.startswith("#"):
                continue
            f = line.rstrip("\n").split("\t")
            t = self.types.setdefault(f[0], {"size": int(f[2], 16), "m": []})
            t["m"].append({"name": f[4], "off": int(f[5], 16), "code": int(f[6], 16), "count": int(f[7]),
                           "thash": int(f[8], 16)})
            self.by_hash[int(f[1], 16)] = f[0]
            self.members[crc32_name(f[4])] = f[4]
        self.enums = {"plain": {}, "flags": {}}
        for line in open(ROOT / "data/re/enums.tsv"):
            if line.startswith("#"):
                continue
            k, th, _, name, val = line.rstrip("\n").split("\t")
            self.enums[k].setdefault(int(th, 16), []).append((name, int(val)))
        self.names = {}
        for line in open(ROOT / "data/re/hashnames.tsv"):
            f = line.rstrip("\n").split("\t")
            if len(f) > 1:
                try:
                    self.names[int(f[0], 16)] = f[1]
                except ValueError:
                    pass

    def rd(self, off, fmt):
        return struct.unpack_from("<" + fmt, self.blob, off)[0]

    def cstr(self, off):
        p, n = self.rd(off, "Q"), self.rd(off + 8, "I")
        return bytes(self.blob[p:p + n]).decode("utf-8", "replace") if p else ""

    def cls(self, ni):
        return self.by_hash.get(self.nodes[ni][0], "%08x" % self.nodes[ni][0])

    def label(self, ni):
        if self.cls(ni) == "WAMActionNodeDef":
            return "#%d Action(%s)" % (ni, self.cstr(self.nodes[ni][1] + 0x28))
        return "#%d %s" % (ni, self.cls(ni).replace("NodeDef", "").replace("WAM", ""))

    def field(self, h):
        return self.members.get(h, "%08x" % h)

    def decode(self, tname, at, depth=0):
        t = self.types.get(tname)
        out = {}
        for m in t["m"] if t else []:
            a, c = at + m["off"], m["code"]
            tn = self.by_hash.get(m["thash"]) or self.names.get(m["thash"])
            if c == 0xD:
                out_v = self.decode_object(m, tn, a, depth)
                if out_v is not None:
                    out[m["name"]] = out_v
            elif c == 0xA:
                if self.cstr(a):
                    out[m["name"]] = self.cstr(a)
            elif c == 0xB and m["count"] == 0:
                ptr, n = self.rd(a, "Q"), self.rd(a + 8, "I")
                e = self.enums["plain"].get(m["thash"], [])
                vals = [self.rd(ptr + 4 * i, "I") for i in range(min(n, 64))] if n else []
                if vals:
                    out[m["name"]] = [e[v][0] if v < len(e) else v for v in vals]
            elif c == 0xB:
                v = self.rd(a, "I")
                e = self.enums["plain"].get(m["thash"])
                out[m["name"]] = e[v][0] if e and v < len(e) else v
            elif c == 0xC:
                v = self.rd(a, "I")
                names = [n for n, bv in self.enums["flags"].get(m["thash"], []) if bv and (v & bv) == bv]
                if v:
                    out[m["name"]] = "|".join(names) if names else hex(v)
            elif c in SCALAR and m["count"] == 0:
                ptr, n = self.rd(a, "Q"), self.rd(a + 8, "I")
                if n:
                    out[m["name"]] = [self.rd(ptr + i * struct.calcsize(SCALAR[c]), SCALAR[c]) for i in range(min(n, 32))]
            elif c in SCALAR:
                v = self.rd(a, SCALAR[c])
                if v:
                    out[m["name"]] = v
            elif c == 0x10:
                v = self.rd(a, "Q")
                if v:
                    out[m["name"]] = hex(v)
        return out

    def decode_object(self, m, tn, a, depth):
        plug = tn is not None and "Plug" in tn
        if m["count"] == 0:  # a dynamic array of structs or plugs
            ptr, n = self.rd(a, "Q"), self.rd(a + 8, "I")
            if not n:
                return None
            if tn in self.types and depth < 4:
                els = [self.decode(tn, ptr + i * self.types[tn]["size"], depth + 1) for i in range(min(n, 64))]
                if plug:
                    els = [{k: x for k, x in e.items() if k not in ("Id", "Type")} for e in els]
                return [e for e in els if e] or None
            return "[%d x %s]" % (n, tn)
        if tn in self.types:
            v = self.decode(tn, a, depth + 1)
            if plug:
                v = {k: x for k, x in v.items() if k not in ("Id", "Type")}
            return v or None
        obj, info = self.rd(a, "Q"), self.rd(a + 8, "Q")  # a polymorphic holder {object, type info}
        if not obj:
            return None
        if obj >= len(self.blob) or info >= len(self.blob):
            return "<plug %08x>" % m["thash"]
        th = self.rd(info + 8, "I")
        nm = next((k for k in self.types if crc32_name(k) == th), self.by_hash.get(th) or self.names.get(th) or "%08x" % th)
        return {"__type": nm, **(self.decode(nm, obj, depth + 1) if nm in self.types else {})}

    def node(self, ni):
        return self.decode(self.cls(ni), self.nodes[ni][1])

    def actions(self):
        return [i for i in range(len(self.nodes)) if self.cls(i) == "WAMActionNodeDef"]

    def varieties(self, ni):
        res = []
        n = self.nodes[ni]
        for k in range(n[3]):
            pl = self.plugs[n[4] + k]
            if not pl[4] and self.field(pl[0]) == "AnimVariety":
                for s in self.in_e.get(pl[2], []):
                    v = self.node(self.plug_node[s][0]).get("In", {}).get("Value", {})
                    res.append((v.get("AnimName"), v.get("ReactAnimName")))
        return res

    def chains(self, ni):
        """The signal chains from the start node to ni: strings of 'Node[output plug]'."""
        res, seen_s = [], set()

        def go(n, chain, seen):
            ins = []
            for k in range(self.nodes[n][3]):
                pl = self.plugs[self.nodes[n][4] + k]
                if not pl[4] and self.field(pl[0]) in ("In", "Compare", "Signals", "StartSelection", "Check", "Queue"):
                    ins += [(pl, s) for s in self.in_e.get(pl[2], [])]
            if not ins:
                text = " > ".join(chain)
                if text not in seen_s:
                    seen_s.add(text)
                    res.append(text)
                return
            for pl, s in ins:
                sn, spl = self.plug_node[s]
                if sn not in seen and len(chain) < 60:
                    go(sn, ["%s[%s]" % (self.label(sn).split(" ", 1)[1], self.field(spl[0]))] + chain, seen | {sn})
        go(ni, [self.label(ni).split(" ", 1)[1]], {ni})
        return res


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    g, cmd, args = Graph(sys.argv[1]), sys.argv[2], sys.argv[3:]
    if cmd == "summary":
        for k, v in collections.Counter(g.cls(i) for i in range(len(g.nodes))).most_common():
            print(v, k)
    elif cmd == "actions":
        for i in g.actions():
            hs = g.node(i).get("HeroStateType")
            print(i, g.cstr(g.nodes[i][1] + 0x28), "|", hs["__type"] if hs else None)
    elif cmd == "table":
        pats = args[0].split(",") if args else []
        for i in g.actions():
            nm = g.cstr(g.nodes[i][1] + 0x28)
            if pats and not any(p in nm for p in pats):
                continue
            d = g.node(i)
            hs, ap = d.get("HeroStateType"), d.get("ActionProperties", {})
            print("#%d %s state=%s tags=%s" % (i, nm, hs["__type"] if hs else None, ap.get("SelectorTags", {}).get("Tags")))
            for a, r in g.varieties(i):
                print("   variety:", a, "|", r)
            dp = d.get("DamageProperties", {})
            print("   damage:", {k: v for k, v in dp.items() if k in ("Type", "DamageAmount", "KillsTarget", "KnockbackLevel")})
            print("   ranges:", d.get("AnimProperties"), {k: v for k, v in ap.items() if k != "SelectorTags"})
    elif cmd == "node":
        for a in args:
            print(g.label(int(a)))
            print(g.node(int(a)))
    elif cmd == "io":
        for a in args:
            i = int(a)
            print(g.label(i))
            for k in range(g.nodes[i][3]):
                pl = g.plugs[g.nodes[i][4] + k]
                for s in g.in_e.get(pl[2], []):
                    sn, spl = g.plug_node[s]
                    print("   in ", g.field(pl[0]), "<-", g.label(sn), g.field(spl[0]))
                for t in g.out_e.get(pl[2], []):
                    tn, tpl = g.plug_node[t]
                    print("   out", g.field(pl[0]), "->", g.label(tn), g.field(tpl[0]))
    elif cmd == "chains":
        for a in args:
            print("==", g.label(int(a)), g.varieties(int(a)))
            for c in g.chains(int(a)):
                print("  ", c)
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main()

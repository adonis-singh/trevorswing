#!/usr/bin/env python3
"""WAM combat graph for the GTA host (port/wam, msm2/wam_graph.h): the hero's WAM node graph asset as MSM2 loads it.
Run with volumes/.venv. docs/re/wam.md.

  wam_graph.py types <asset id> <types out> [<defaults>]
      the reflected types the graph's node defs need (name, descriptor rva, size), for tests/wam wam_type_defaults;
      types without members of their own take their base's (from a first defaults file), so: types, defaults, types
      with the defaults, defaults
  wam_graph.py build <asset id> <defaults> <out>
      e.g. 8E4A3F4BEA4223DD (spiderman_default.wam.nodegraph, Peter) data/scratch/claude-wam/defaults.bin
      data/gta/tuning/wam_peter.twam

The asset (DAT1): section 0xe5065650 the graph header (GraphTypeHash), 0xd8110e80 `Nodes` (the node order; each entry
names the node's section and the crc32 of "<Class>Nodes"), one section per node (its def as a reflected config
object), 0x7884e530 `Connections`. MSM2 loads every node of a known class into a def object: the class's constructor
and SetDefaults (wam_type_defaults), then the section's values. Nodes of classes without a NodeDef type (3 in Peter's
graph, outputs unconnected) are not in the loaded graph (its +0x13c count, 393 of 396).

Def images use MSM2's layout (data/re/reflect.tsv): scalars by reflect code, enums and flags by name (data/re/enums.tsv,
class Enums), strings as {u64 chars, u32 length, u32 crc32 of the text}, dynamic
arrays as {u64 elements, u32 count, u32 capacity}, polymorphic objects ({Type, Obj}) as {u64 object, u64 a type info
whose +8 is the type hash (MSM2's descriptor: WAMActionNode 0xfd6f40 reads the multi-target shape's type there), +0xc
the count and +0x10 the hashes of its bases, nearest first (the host's IsA)};
pointers are blob offsets listed in the relocation table.

File (little endian), "TSWAM001":
  u32 graph type hash, u32 node count, u32 connection count, u32 blob size, u32 relocation count
  nodes      n x {u32 class type hash, u32 def blob offset, u64 id, u32 plug count, u32 first plug index}
  plugs      (sum of plug counts) x {u32 field name hash, u32 def offset of the plug, u64 plug id, u32 plug type hash,
             u8 output, u8 array element, u16 value object size (the plug type's size - 0x18)}
  connections  x {u64 source plug id, u64 target plug id} (between loaded nodes, asset order)
  blob, relocations (u32 blob offsets of 8-byte pointers holding blob offsets)
"""
import os
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
RE_DATA = Path(os.environ.get("TS_RE_DATA", str(ROOT / "data/re")))
sys.path.insert(0, str(ROOT / "assets"))
sys.path.insert(0, str(ROOT / "anim"))
from graph_data import TocIndex  # noqa: E402
from msm2lib import config  # noqa: E402
from msm2lib.core import crc32_name, crc64_path, read_dat1_sections  # noqa: E402

S_HEADER, S_NODES, S_CONNECTIONS = 0xE5065650, 0xD8110E80, 0x7884E530
SCALAR = {0x0: "<B", 0x1: "<H", 0x2: "<I", 0x3: "<Q", 0x4: "<b", 0x5: "<h", 0x6: "<i", 0x7: "<q", 0x9: "<d",
          0xF: "<B", 0x11: "<Q"}
PLUG_BASES = ("InputPlug", "OutputPlug", "WAMAnimVarietyInputPlug", "WAMAnimVarietyOutputPlug", "WAMComboTagInputPlug",
              "WAMComboTagOutputPlug", "WAMAttackTimingInputPlug", "WAMAttackTimingOutputPlug")


class Types:
    def __init__(self):
        self.by_name, self.by_hash = {}, {}
        for line in open(RE_DATA / "reflect.tsv"):
            if line.startswith("#"):
                continue
            f = line.rstrip("\n").split("\t")
            t = self.by_name.setdefault(f[0], {"name": f[0], "hash": int(f[1], 16), "size": int(f[2], 16),
                                               "desc": int(f[3], 16), "members": []})
            t["members"].append({"name": f[4], "off": int(f[5], 16), "code": int(f[6], 16), "count": int(f[7]),
                                 "thash": int(f[8], 16)})
            self.by_hash[t["hash"]] = t
        self.nodes_field = {}
        for name in self.by_name:
            if name.endswith("NodeDef"):
                for field in (name[:-3] + "s", name[:-3] + "Nodes"):
                    self.nodes_field[crc32_name(field)] = name
        # The graph defs' node arrays (BotReactGraphDef BotReactCheckAirNodes: element type BotReactCheckAirNodeDef):
        # node classes without members of their own are not in reflect.tsv; their name from the array's element type
        # hash (data/re/hashnames.tsv, or the field name's "<X>Nodes" -> "<X>NodeDef" when its crc is that hash).
        names = {}
        for line in open(RE_DATA / "hashnames.tsv"):
            f = line.rstrip("\n").split("\t")
            if len(f) > 1:
                names[int(f[0], 16)] = f[1]
        for t in list(self.by_name.values()):
            for m in t["members"]:
                if m["code"] != 0xD or m["count"] != 0 or not m["name"].endswith("Nodes"):
                    continue
                field = crc32_name(m["name"])
                if field in self.nodes_field:
                    continue
                guess = m["name"][:-5] + "NodeDef"
                cls = self.by_hash[m["thash"]]["name"] if m["thash"] in self.by_hash else \
                    names.get(m["thash"]) or (guess if crc32_name(guess) == m["thash"] else None)
                assert cls is not None, f"node array {t['name']}.{m['name']}: element type {m['thash']:#x} unnamed"
                self.nodes_field[field] = cls

    def member_type(self, m):
        return self.by_hash.get(m["thash"])

    def get(self, name, defaults=None):
        """A type without members (an abstract base such as WAMDamageApplicationType) is not in reflect.tsv: the base
        descriptor and size found by name by wam_type_defaults (WAMHeroStateType_SyncedToPerch: Synced's 0xd8 bytes)."""
        if name in self.by_name:
            return self.by_name[name]
        if name in LAYOUT_OF:
            sib = self.by_name[LAYOUT_OF[name]]
            return {"name": name, "hash": crc32_name(name), "size": sib["size"], "desc": None, "members": sib["members"]}
        base = self.by_hash.get(defaults.base[name]) if defaults is not None and name in defaults.base else None
        return {"name": name, "hash": crc32_name(name), "size": None, "desc": None,
                "members": base["members"] if base else []}


# Node classes whose members reflect.tsv lacks (data/re's dump has no member table for them; wam_type_defaults finds
# their descriptor by name): the class with the same layout. BotReactCheckAirNodeDef: LogicNodeBaseDef + Check (an
# input signal plug at 0x28), Passed and Failed (output signal plugs at 0x48 / 0x68) in its 0x88-byte default image,
# the asset's fields, and its handler 0x4d92d0 / bind offsets 0x50 / 0x70 as BotReactCheckProneNodeDef's.
LAYOUT_OF = {"BotReactCheckAirNodeDef": "BotReactCheckProneNodeDef"}


class Enums:
    """data/re/enums.tsv by enum type hash, converted as MSM2's config loader 0x30a3510 does: a plain enum's value is
    its name's index, 0xffffffff for a name the enum lacks (0x30bcfd0; DamageStatusData.StatusType kConcussive,
    SelectorTags kPerk_LongStrike); a flags value ORs the bits of the names the type has and ignores the rest
    (0x30bd4f0)."""

    def __init__(self):
        self.plain, self.flags = {}, {}
        for line in open(RE_DATA / "enums.tsv"):
            if line.startswith("#"):
                continue
            kind, thash, _, name, value = line.rstrip("\n").split("\t")
            (self.plain if kind == "plain" else self.flags).setdefault(int(thash, 16), {})[name] = int(value)

    def value(self, thash, name):
        return self.plain[thash].get(name, 0xFFFFFFFF)

    def mask(self, thash, names):
        m = 0
        for n in names:
            m |= self.flags[thash].get(n, 0)
        return m


def is_plug(t):
    return t is not None and any(t["name"] == b or t["name"].startswith(b) for b in PLUG_BASES)


def load_asset(asset_id):
    a = TocIndex().extract(asset_id)
    dat1 = a[16:]
    _, secs = read_dat1_sections(dat1)

    def obj(tag, typed):
        return config.Reader(dat1, secs[tag][0], typed).obj(secs[tag][0])[0]
    return obj


class Blob:
    def __init__(self):
        self.b = bytearray(16)  # offset 0 is never an object: 0 is the null pointer
        self.relocs = []

    def alloc(self, size, align=16, init=None):
        while len(self.b) % align:
            self.b.append(0)
        off = len(self.b)
        self.b += init if init is not None else bytes(size)
        return off

    def ptr(self, at, target):
        struct.pack_into("<Q", self.b, at, target)
        self.relocs.append(at)


class Builder:
    def __init__(self, types, enums, defaults):
        self.t, self.e, self.d = types, enums, defaults
        self.blob = Blob()

    def base_chain(self, tname):
        """The type hashes of tname's bases, nearest first (the descriptor's base hash +0x10, as wam_type_defaults
        reads it), for the host's IsA on the object (MSM2's vf+0x40)."""
        by_hash = {self.t.get(n, self.d)["hash"]: n for n in self.d.base}
        chain, h = [], self.d.base.get(tname, 0)
        while h:
            chain.append(h)
            n = by_hash.get(h)
            h = self.d.base.get(n, 0) if n else 0
        return chain

    def new(self, tname):
        t = self.t.get(tname)
        img = self.d.img[tname]
        assert t["size"] is None or len(img) == t["size"], tname
        return self.blob.alloc(len(img), init=img)

    def holder(self, at, ot, obj):
        """A polymorphic holder {u64 object, u64 type info} at `at` holding obj of type ot."""
        self.blob.ptr(at, obj)
        chain = self.base_chain(ot)
        info = self.blob.alloc(0x10 + 4 * len(chain))
        struct.pack_into("<I", self.blob.b, info + 8, self.t.get(ot, self.d)["hash"])
        struct.pack_into("<I", self.blob.b, info + 0xc, len(chain))
        for i, h in enumerate(chain):
            struct.pack_into("<I", self.blob.b, info + 0x10 + 4 * i, h)
        self.blob.ptr(at + 8, info)

    def damage_application(self, at):
        """WAMActionNodeDef +0x290 (its DamageProperties +0x28): the damage application object is not a reflected
        member and not in the asset; MSM2's loader makes it (where is not located). STAND-IN:
        WAMDamageApplicationType_Synced as in every recorded hero move (dev/animimpact-1/3/4, 0x699ec0's object:
        vtable 0x5537810, +0x18 mask 0, +0x28 1)."""
        if struct.unpack_from("<Q", self.blob.b, at + 0x290)[0]:
            return
        ot = "WAMDamageApplicationType_Synced"
        obj = self.new(ot)
        struct.pack_into("<Q", self.blob.b, obj + 0x18, 0)
        self.holder(at + 0x290, ot, obj)

    def string(self, at, text):
        raw = text.encode("utf-8")
        chars = self.blob.alloc(len(raw) + 1, align=1, init=raw + b"\0")
        self.blob.ptr(at, chars)
        struct.pack_into("<II", self.blob.b, at + 8, len(raw), crc32_name(text))

    def fill(self, tname, at, values):
        """Loads values into the object at `at`. A config object gets each loaded member's bit (its reflect index) in both of its
        header's masks, as the loader does: +0x08 and +0x18 after the vtable when the members start at +0x28
        (ComboAir1's ActionProperties: 0x1c48 in both), +0x00 and +0x10 in a struct without a vtable whose members start
        at +0x20 (its SelectorTags list: 1)."""
        t = self.t.get(tname, self.d)
        if not t["members"] and values:
            raise ValueError(f"{tname}: values {sorted(values)} but no members (rerun types with the defaults)")
        index = {m["name"]: i for i, m in enumerate(t["members"])}
        first = min((m["off"] for m in t["members"]), default=0)
        masks = (0x08, 0x18) if first >= 0x28 else (0x00, 0x10) if first == 0x20 else ()
        for key, v in values.items():
            i = index.get(key)
            if i is None:
                continue  # editor-only keys ("In 0": the array "In"'s elements again, X/Y layout in the editor)
            m = t["members"][i]
            self.member(m, at + m["off"], v)
            for word in masks:
                q = at + word + 8 * (i // 64)
                struct.pack_into("<Q", self.blob.b, q, struct.unpack_from("<Q", self.blob.b, q)[0] | 1 << (i % 64))

    def member(self, m, at, v):
        code, typ, val = m["code"], v["type"], v["value"]
        if m["count"] == 0 and code != 0xD:  # a dynamic array of scalars: {u64 elements, u32 count, u32 capacity}
            size = 4 if code in (0x8, 0xB) else struct.calcsize(SCALAR[code])
            arr = self.blob.alloc(size * len(val)) if val else 0
            for i, x in enumerate(val):
                self.member({**m, "count": 1}, arr + i * size, {"type": typ.rstrip("[]"), "value": x,
                                                               **({"bits": v["bits"][i]} if "bits" in v else {})})
            if val:
                self.blob.ptr(at, arr)
            struct.pack_into("<II", self.blob.b, at + 8, len(val), len(val))
            return
        if code == 0x8:  # an integer config value in a float field is converted (MaxResidualSpeedAtImpact: u8 2)
            if typ == "f32":
                struct.pack_into("<I", self.blob.b, at, int(v["bits"], 16))
            else:
                struct.pack_into("<f", self.blob.b, at, float(val))
        elif code in SCALAR:
            if code == 0x11 or typ == "u64id":
                val = int(val, 16) if isinstance(val, str) else val
            struct.pack_into(SCALAR[code], self.blob.b, at, int(val))
        elif code == 0xA:
            self.string(at, val)
        elif code == 0xB:
            struct.pack_into("<I", self.blob.b, at, self.e.value(m["thash"], val))
        elif code == 0xC:
            struct.pack_into("<I", self.blob.b, at, self.e.mask(m["thash"], val if isinstance(val, list) else [val]))
        elif code == 0x10:
            struct.pack_into("<Q", self.blob.b, at, crc64_path(val) if val else 0)
        elif code == 0xD:
            mt = self.t.member_type(m)
            if m["count"] == 0:
                assert typ == "object[]" or (typ == "null[]" and not val), (m, typ)
                et = mt["name"]
                arr = self.blob.alloc(mt["size"] * len(val)) if val else 0
                for i, x in enumerate(val):
                    off = arr + i * mt["size"]
                    self.blob.b[off:off + mt["size"]] = self.d.img[et]
                    self.fill(et, off, x["value"] if "value" in x else x)
                if val:
                    self.blob.ptr(at, arr)
                struct.pack_into("<II", self.blob.b, at + 8, len(val), len(val))
            elif mt is None:  # a polymorphic holder {Type, Obj}
                ot = val["Type"]["value"]
                obj = self.new(ot)
                self.fill(ot, obj, val["Obj"]["value"] if "Obj" in val else {})
                self.holder(at, ot, obj)
            else:
                assert m["count"] == 1 and typ == "object", (m, typ)
                self.fill(mt["name"], at, val)
        else:
            raise ValueError(f"reflect code {code:#x} of {m['name']}")


def collect_types(types, node_defs, defaults):
    """Every type whose default image the build copies: node defs, array elements, polymorphic objects."""
    need = set()

    def walk(tname, values):
        need.add(tname)
        members = {m["name"]: m for m in types.get(tname, defaults)["members"]}
        for key, v in values.items():
            m = members.get(key)
            if m is None or m["code"] != 0xD:
                continue
            val = v["value"]
            if m["count"] == 0:
                et = types.member_type(m)["name"]
                need.add(et)
                for x in val:
                    walk(et, x["value"] if "value" in x else x)
            elif types.member_type(m) is None:
                walk(val["Type"]["value"], val["Obj"]["value"] if "Obj" in val else {})
            else:
                mt = types.member_type(m)
                if mt is None:
                    raise ValueError(f"{tname}.{key}: member type {m['thash']:#x} not in reflect.tsv: {str(val)[:200]}")
                walk(mt["name"], val)
    for tname, obj in node_defs:
        walk(tname, obj)
    return need


def node_defs(types, obj):
    out = []
    for n in obj(S_NODES, False)["Nodes"]:
        cls = types.nodes_field.get(n["FieldNameHash"])
        if cls is None:
            continue  # no NodeDef type: not loaded
        out.append((cls, obj(n["BuiltNodeDataBufferNameHash"], True)))
    return out


def plugs_of(types, tname, values, defaults=None):
    """(field hash, def offset, plug id, plug type hash, output, element) of every plug field in member order. A plug
    field the asset leaves out still has its plug (MSM2 makes a signal for every output plug field of a loaded node);
    its id is 0 here (MSM2's loader gives it an id no connection names, e.g. 0x13)."""
    out = []
    for m in types.get(tname, defaults)["members"]:
        mt = types.member_type(m)
        if m["code"] != 0xD or not is_plug(mt):
            continue
        output = "Output" in mt["name"]
        v = values[m["name"]]["value"] if m["name"] in values else None
        if m["count"] == 0:
            for x in v or []:
                x = x["value"] if "value" in x else x
                out.append((crc32_name(m["name"]), m["off"], int(x["Id"]["value"], 16), mt["hash"], output, True))
        else:
            pid = int(v["Id"]["value"], 16) if v is not None else 0
            out.append((crc32_name(m["name"]), m["off"], pid, mt["hash"], output, False))
    return out


def read_defaults(path):
    """wam_type_defaults output: .img[name] the default image, .desc[name] the descriptor rva, .base[name] the base type hash."""
    b = Path(path).read_bytes()
    assert b[:8] == b"TSWDF001"
    n, = struct.unpack_from("<I", b, 8)
    o = 12
    d = type("Defaults", (), {})()
    d.img, d.desc, d.base = {}, {}, {}
    for _ in range(n):
        ln, = struct.unpack_from("<I", b, o)
        name = b[o + 4:o + 4 + ln].decode()
        desc, base, size = struct.unpack_from("<III", b, o + 4 + ln)
        d.img[name] = bytes(b[o + 16 + ln:o + 16 + ln + size])
        d.desc[name], d.base[name] = desc, base
        o += 16 + ln + size
    return d


def main():
    mode, asset = sys.argv[1], int(sys.argv[2], 16)
    types = Types()
    obj = load_asset(asset)
    defs = node_defs(types, obj)
    if mode == "types":
        with open(sys.argv[3], "w") as fh:
            for name in sorted(collect_types(types, defs, read_defaults(sys.argv[4]) if len(sys.argv) > 4 else None)):
                t = types.get(name)
                fh.write(f"{name} {t['desc']:x} {t['size']:x}\n" if t["desc"] is not None else f"{name} - -\n")
        return
    assert mode == "build"
    defaults = read_defaults(sys.argv[3])
    b = Builder(types, Enums(), defaults)
    nodes, plugs = [], []
    for cls, values in defs:
        at = b.new(cls)
        b.fill(cls, at, values)
        if cls == "WAMActionNodeDef":
            b.damage_application(at)
        ps = plugs_of(types, cls, values, defaults)
        nodes.append((types.get(cls, defaults)["hash"], at, int(values["Id"]["value"], 16), len(ps), len(plugs)))
        plugs += ps
    ids = {p[2] for p in plugs if p[2]}
    conns = [(int(c["SourcePlugId"], 16), int(c["TargetPlugId"], 16)) for c in obj(S_CONNECTIONS, False)["Connections"]]
    conns = [c for c in conns if c[0] in ids and c[1] in ids]
    head = obj(S_HEADER, False)
    with open(sys.argv[4], "wb") as fh:
        fh.write(b"TSWAM001")
        fh.write(struct.pack("<5I", head["GraphTypeHash"], len(nodes), len(conns), len(b.blob.b), len(b.blob.relocs)))
        for cls_hash, at, nid, np_, first in nodes:
            fh.write(struct.pack("<IIQII", cls_hash, at, nid, np_, first))
        for fhash, off, pid, ptype, output, elem in plugs:
            fh.write(struct.pack("<IIQIBBH", fhash, off, pid, ptype, output, elem, types.by_hash[ptype]["size"] - 0x18))
        for s, t in conns:
            fh.write(struct.pack("<QQ", s, t))
        fh.write(b.blob.b)
        fh.write(struct.pack(f"<{len(b.blob.relocs)}I", *b.blob.relocs))
    print(f"{len(nodes)} nodes, {len(plugs)} plugs, {len(conns)} connections, blob {len(b.blob.b)} -> {sys.argv[4]}")


if __name__ == "__main__":
    main()

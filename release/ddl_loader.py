#!/usr/bin/env python3
"""Generic Insomniac DDL config deserializer using Spider-Man2.exe reflection metadata,
Spider-Man2.exe constructors/SetDefaults (via msm2_defaults), and asset_archive .config assets.

Zero recordings, zero hardcoded machine paths.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "assets"))
from msm2lib import config as msm2_config  # noqa: E402
from msm2lib.core import TOC, crc32_name, crc64_path  # noqa: E402

SCALAR = {
    0x0: "<B",
    0x1: "<H",
    0x2: "<I",
    0x3: "<Q",
    0x4: "<b",
    0x5: "<h",
    0x6: "<i",
    0x7: "<q",
    0x9: "<d",
    0xF: "<B",
    0x11: "<Q",
}


class ReflectionDB:
    """Loaded reflect.tsv + enums.tsv."""

    def __init__(self, reflect_tsv: Path, enums_tsv: Path):
        self.by_name: dict[str, dict[str, Any]] = {}
        self.by_hash: dict[int, dict[str, Any]] = {}
        with open(reflect_tsv, "r", encoding="utf-8") as fh:
            for line in fh:
                if line.startswith("#") or not line.strip():
                    continue
                f = line.rstrip("\n").split("\t")
                t = self.by_name.setdefault(
                    f[0],
                    {
                        "name": f[0],
                        "hash": int(f[1], 16),
                        "size": int(f[2], 16),
                        "desc": int(f[3], 16),
                        "members": [],
                    },
                )
                t["members"].append(
                    {
                        "name": f[4],
                        "off": int(f[5], 16),
                        "code": int(f[6], 16),
                        "count": int(f[7]),
                        "thash": int(f[8], 16),
                        "sub": f[9] if len(f) > 9 else "",
                    }
                )
                self.by_hash[t["hash"]] = t

        self.plain_enums: dict[int, dict[str, int]] = {}
        self.flag_enums: dict[int, dict[str, int]] = {}
        with open(enums_tsv, "r", encoding="utf-8") as fh:
            for line in fh:
                if line.startswith("#") or not line.strip():
                    continue
                kind, thash, _, name, value = line.rstrip("\n").split("\t")
                target = self.plain_enums if kind == "plain" else self.flag_enums
                target.setdefault(int(thash, 16), {})[name] = int(value)

    def enum_value(self, thash: int, name: str) -> int:
        return self.plain_enums.get(thash, {}).get(name, 0xFFFFFFFF)

    def flag_mask(self, thash: int, names: list[str] | str) -> int:
        if isinstance(names, str):
            names = [names]
        table = self.flag_enums.get(thash, {})
        m = 0
        for n in names:
            m |= table.get(n, 0)
        return m


class DefaultsCache:
    """Runs msm2_defaults on demand and caches default object images by name."""

    def __init__(self, msm2_dir: Path, defaults_bin: Path):
        self.msm2_dir = Path(msm2_dir)
        self.defaults_bin = Path(defaults_bin)
        self.img: dict[str, bytes] = {}
        self.desc: dict[str, int] = {}
        self.base: dict[str, int] = {}

    def fetch(self, specs: list[str]) -> None:
        missing = [s for s in specs if s.split()[0] not in self.img and (not s.startswith("@") or s.split()[1] not in self.img)]
        if not missing:
            return
        with tempfile.TemporaryDirectory() as td:
            spec_p = Path(td) / "spec.txt"
            out_p = Path(td) / "out.bin"
            spec_p.write_text("\n".join(missing) + "\n", encoding="utf-8")
            subprocess.run(
                [str(self.defaults_bin), str(self.msm2_dir), str(spec_p), str(out_p)],
                check=True,
                stdout=subprocess.DEVNULL,
            )
            b = out_p.read_bytes()
        assert b[:8] == b"TSWDF001"
        (n,) = struct.unpack_from("<I", b, 8)
        o = 12
        for _ in range(n):
            (ln,) = struct.unpack_from("<I", b, o)
            o += 4
            name = b[o : o + ln].decode("utf-8")
            o += ln
            drva, base, sz = struct.unpack_from("<III", b, o)
            o += 12
            self.img[name] = b[o : o + sz]
            self.desc[name] = drva
            self.base[name] = base
            o += sz


class DeserializedObject:
    """A deserialized Insomniac reflected object with its raw image and nested dynamic arrays/polymorphs."""

    def __init__(self, type_name: str, buf: bytearray):
        self.type_name = type_name
        self.buf = buf
        # Maps absolute byte offset within self.buf -> list of DeserializedObject (for dynamic struct arrays)
        # or list of raw scalar values, or (type_name, DeserializedObject) for polymorphic holders.
        self.arrays: dict[int, list[Any]] = {}
        self.poly: dict[int, tuple[str, DeserializedObject]] = {}
        self.asset_refs: dict[int, str] = {}
        self.strings: dict[int, str] = {}

    def zero_headers(self, offsets: list[int]) -> None:
        for off in offsets:
            self.buf[off : off + 8] = b"\x00" * 8


class DDLLoader:
    """Deserializes any MSM2 .config asset into its exact C++ memory layout."""

    def __init__(self, msm2_dir: Path, refl: ReflectionDB, defaults: DefaultsCache, toc_obj: TOC | None = None):
        self.msm2_dir = Path(msm2_dir)
        self.refl = refl
        self.defaults = defaults
        self.toc = toc_obj if toc_obj is not None else TOC(str(self.msm2_dir))
        self._config_cache: dict[str, dict[str, Any]] = {}

    def parse_config(self, path: str) -> dict[str, Any]:
        key = path.replace("/", "\\").lower()
        if key not in self._config_cache:
            hits = self.toc.find(crc64_path(key))
            if not hits:
                raise FileNotFoundError(f"MSM2 asset not found: {path}")
            raw = self.toc.extract(hits[0])
            self._config_cache[key] = msm2_config.parse_config(raw, typed=True)
        return self._config_cache[key]

    def _collect_types(self, tname: str, values: dict[str, Any], need: set[str]) -> None:
        need.add(tname)
        if tname not in self.refl.by_name:
            return
        t = self.refl.by_name[tname]
        members = {m["name"]: m for m in t["members"]}
        for k, v in values.items():
            m = members.get(k)
            if not m or m["code"] != 0xD:
                continue
            mt = self.refl.by_hash.get(m["thash"])
            typ, val = v["type"], v["value"]
            if m["count"] == 0:
                if typ == "object[]":
                    for item in val:
                        d = item["value"] if "value" in item else item
                        if isinstance(d, dict) and "Type" in d and "Obj" in d:
                            ot = d["Type"]["value"]
                            need.add(ot)
                            ov = d["Obj"]["value"] if isinstance(d["Obj"], dict) and "value" in d["Obj"] else {}
                            if isinstance(ov, dict):
                                self._collect_types(ot, ov, need)
                        elif mt and isinstance(d, dict):
                            self._collect_types(mt["name"], d, need)
            elif isinstance(val, dict) and "Type" in val and "Obj" in val and isinstance(val["Type"], dict):
                ot = val["Type"]["value"]
                need.add(ot)
                ov = val["Obj"]["value"] if isinstance(val["Obj"], dict) and "value" in val["Obj"] else {}
                if isinstance(ov, dict):
                    self._collect_types(ot, ov, need)
            elif mt is not None:
                if m["count"] == 1 and typ == "object" and isinstance(val, dict):
                    self._collect_types(mt["name"], val, need)
                elif m["count"] > 1 and typ == "object[]":
                    for item in val:
                        d = item["value"] if "value" in item else item
                        if isinstance(d, dict):
                            self._collect_types(mt["name"], d, need)

    def load_config(self, path: str, type_name: str | None = None) -> DeserializedObject:
        parsed = self.parse_config(path)
        tname = type_name or parsed["Type"]
        obj = self.deserialize(tname, parsed["Content"])
        # Config base class stores the asset's crc64_path at +0x08 when +0x00 is a vtable.
        if len(obj.buf) >= 16 and struct.unpack_from("<Q", obj.buf, 8)[0] == 0:
            vt = struct.unpack_from("<Q", obj.buf, 0)[0]
            if 0x140000000 <= vt < 0x160000000:
                struct.pack_into("<Q", obj.buf, 8, crc64_path(path))
        return obj

    def deserialize(self, tname: str, values: dict[str, Any]) -> DeserializedObject:
        need: set[str] = set()
        self._collect_types(tname, values, need)
        specs = []
        for n in sorted(need):
            if n in self.refl.by_name:
                t = self.refl.by_name[n]
                specs.append(f"{n} {t['desc']:x} {t['size']:x}")
            else:
                specs.append(f"{n} - -")
        self.defaults.fetch(specs)
        buf = bytearray(self.defaults.img[tname])
        obj = DeserializedObject(tname, buf)
        self._fill(tname, obj, 0, values)
        return obj

    def _fill(self, tname: str, root: DeserializedObject, base: int, values: dict[str, Any]) -> None:
        t = self.refl.by_name.get(tname)
        if not t:
            # Walk base class hash from msm2_defaults if derived type has no direct members in reflect.tsv
            bh = self.defaults.base.get(tname, 0)
            while bh and not t:
                t = self.refl.by_hash.get(bh)
                if not t:
                    break
        if not t:
            return
        index = {m["name"]: i for i, m in enumerate(t["members"])}
        first = min((m["off"] for m in t["members"]), default=0)
        # Config objects record loaded-member bitmasks when their header has room (+0x08/+0x18 or +0x00/+0x10).
        masks = (0x08, 0x18) if first >= 0x28 else (0x00, 0x10) if first == 0x20 else ()
        for k, v in values.items():
            i = index.get(k)
            if i is None:
                continue
            m = t["members"][i]
            self._member(m, root, base + m["off"], v)
            for word in masks:
                q = base + word + 8 * (i // 64)
                if q + 8 <= len(root.buf):
                    cur = struct.unpack_from("<Q", root.buf, q)[0]
                    struct.pack_into("<Q", root.buf, q, cur | (1 << (i % 64)))

    def _scalar_size(self, code: int) -> int:
        if code in (0x8, 0xB, 0xC):
            return 4
        if code == 0xA:
            return 16
        if code == 0x10:
            return 8
        return struct.calcsize(SCALAR[code])

    def _member(self, m: dict[str, Any], root: DeserializedObject, at: int, v: dict[str, Any]) -> None:
        code, typ, val = m["code"], v["type"], v["value"]
        # Dynamic array (count == 0)
        if m["count"] == 0:
            if code == 0xD:
                mt = self.refl.by_hash.get(m["thash"])
                if not val:
                    struct.pack_into("<QII", root.buf, at, 0, 0, 0)
                    root.arrays[at] = []
                    return
                elems = []
                if mt is not None:
                    et = mt["name"]
                    for item in val:
                        ebuf = bytearray(self.defaults.img[et])
                        eobj = DeserializedObject(et, ebuf)
                        self._fill(et, eobj, 0, item["value"] if "value" in item else item)
                        elems.append(eobj)
                else:
                    # Dynamic array of polymorphic objects (or unreflected empty structs)
                    for item in val:
                        d = item["value"] if "value" in item else item
                        if not isinstance(d, dict) or "Type" not in d:
                            continue
                        ot = d["Type"]["value"]
                        ebuf = bytearray(self.defaults.img[ot])
                        eobj = DeserializedObject(ot, ebuf)
                        self._fill(ot, eobj, 0, d["Obj"]["value"] if "Obj" in d else {})
                        elems.append((ot, eobj))
                struct.pack_into("<QII", root.buf, at, 0, len(elems), len(elems))
                root.arrays[at] = elems
            else:
                # Dynamic array of scalars / strings / enums / asset refs
                if not val:
                    struct.pack_into("<QII", root.buf, at, 0, 0, 0)
                    root.arrays[at] = []
                    return
                esize = self._scalar_size(code)
                elems = []
                for idx, x in enumerate(val):
                    ebuf = bytearray(esize)
                    eobj = DeserializedObject(f"scalar_{code:x}", ebuf)
                    sub_v: dict[str, Any] = {"type": typ.rstrip("[]"), "value": x}
                    if "bits" in v:
                        sub_v["bits"] = v["bits"][idx]
                    self._member({**m, "count": 1}, eobj, 0, sub_v)
                    elems.append(eobj)
                struct.pack_into("<QII", root.buf, at, 0, len(elems), len(elems))
                root.arrays[at] = elems
            return

        # Fixed-size array (count > 1)
        if m["count"] > 1:
            if code == 0xD:
                mt = self.refl.by_hash[m["thash"]]
                stride = mt["size"]
                for idx, item in enumerate(val[: m["count"]]):
                    self._fill(mt["name"], root, at + idx * stride, item["value"] if "value" in item else item)
            else:
                stride = self._scalar_size(code)
                for idx, x in enumerate(val[: m["count"]]):
                    sub_v = {"type": typ.rstrip("[]"), "value": x}
                    if "bits" in v:
                        sub_v["bits"] = v["bits"][idx]
                    self._member({**m, "count": 1}, root, at + idx * stride, sub_v)
            return

        # Single value (count == 1)
        if code == 0x8:
            if typ == "f32" and "bits" in v:
                struct.pack_into("<I", root.buf, at, int(v["bits"], 16))
            else:
                struct.pack_into("<f", root.buf, at, float(val))
        elif code in SCALAR:
            if code == 0x11 or typ == "u64id":
                val = int(val, 16) if isinstance(val, str) else val
            struct.pack_into(SCALAR[code], root.buf, at, int(val))
        elif code == 0xA:
            raw = val.encode("utf-8") if isinstance(val, str) else b""
            struct.pack_into("<QII", root.buf, at, 0, len(raw), crc32_name(val) if raw else 0)
            root.strings[at] = val
        elif code == 0xB:
            ev = self.refl.enum_value(m["thash"], val) if isinstance(val, str) else int(val)
            struct.pack_into("<I", root.buf, at, ev)
        elif code == 0xC:
            fm = self.refl.flag_mask(m["thash"], val) if not isinstance(val, int) else val
            struct.pack_into("<I", root.buf, at, fm)
        elif code == 0x10:
            if isinstance(val, str) and val:
                raw = val.encode("utf-8")
                # AssetRef (24 bytes): {u64 str_ptr, u32 str_len, u64 crc64_path (at +0x0c), u32 pad}
                if at + 20 <= len(root.buf):
                    struct.pack_into("<QIQ", root.buf, at, 0, len(raw), crc64_path(val))
                else:
                    struct.pack_into("<Q", root.buf, at, crc64_path(val))
                root.asset_refs[at] = val
            else:
                struct.pack_into("<Q", root.buf, at, 0)
        elif code == 0xD:
            mt = self.refl.by_hash.get(m["thash"])
            if isinstance(val, dict) and "Type" in val and "Obj" in val and isinstance(val["Type"], dict):
                # Polymorphic holder {Type, Obj} (base type may or may not be in reflect.tsv)
                ot = val["Type"]["value"]
                ebuf = bytearray(self.defaults.img[ot])
                eobj = DeserializedObject(ot, ebuf)
                ov = val["Obj"]["value"] if isinstance(val["Obj"], dict) and "value" in val["Obj"] else {}
                if isinstance(ov, dict):
                    self._fill(ot, eobj, 0, ov)
                root.poly[at] = (ot, eobj)
            elif mt is None:
                return
            else:
                if isinstance(val, dict):
                    # Apply nested struct's SetDefaults only when the parent constructor left its body uninitialized.
                    if (
                        mt["name"] in self.defaults.img
                        and len(self.defaults.img[mt["name"]]) == mt["size"]
                        and all(b == 0 for b in root.buf[at + 8 : at + mt["size"]])
                    ):
                        root.buf[at : at + mt["size"]] = self.defaults.img[mt["name"]]
                    self._fill(mt["name"], root, at, val)
        else:
            raise ValueError(f"unsupported reflection code {code:#x} on {m['name']}")

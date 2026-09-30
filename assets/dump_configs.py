"""Dump every MSM2 .config to JSON under data/msm2/configs/.

For each config path P two files are written:
  P.json         typed: every field is {"type", "value"} (+ "bits" = exact float32 hex for f32 fields)
  P.values.json  plain values only, for reading
and data/msm2/configs/index.tsv lists path, config Type, size.

Usage: python assets/dump_configs.py [REGEX]   (default: all configs)
"""
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
from msm2lib.config import parse_config
from msm2lib.core import crc64_path, dag, toc

OUT = os.path.join(os.path.dirname(__file__), "..", "data", "msm2", "configs")


def main():
    rx = re.compile(sys.argv[1] if len(sys.argv) > 1 else ".", re.I)
    d, t = dag(), toc()
    rows = []
    for i, name in enumerate(d.names):
        if d.type_name(i) != "config" or not rx.search(name):
            continue
        asset = t.extract(t.find(crc64_path(name))[0])
        typed = parse_config(asset, typed=True)
        plain = parse_config(asset, typed=False)
        rel = name.replace("\\", "/")
        path = os.path.join(OUT, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path + ".json", "w") as f:
            json.dump(typed, f, indent=1)
        with open(path + ".values.json", "w") as f:
            json.dump(plain, f, indent=1)
        rows.append(f"{rel}\t{typed['Type']}\t{len(asset)}")
    rows.sort()
    with open(os.path.join(OUT, "index.tsv"), "w") as f:
        f.write("# path\ttype\tbytes\n" + "\n".join(rows) + "\n")
    print(f"dumped {len(rows)} configs to {os.path.abspath(OUT)}")


if __name__ == "__main__":
    main()

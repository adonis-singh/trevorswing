"""Wwise id -> name table for MSM2: Wwise ids are FNV-1 32-bit hashes of the lowercased name. Candidates are every
string in sound\\banks\\events.wwiselookup (event names), the decoded configs (switch groups and values, RTPCs) and
the exe's strings. Writes data/msm2/wwise_names.tsv (id, name, source); the first source that names an id wins.

  data/venv/bin/python assets/wwise_names.py
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(__file__))
from msm2lib.core import extract_by_name  # noqa: E402

DATA = os.path.join(os.path.dirname(__file__), "..", "data", "msm2")


def fnv1(name):
    h = 2166136261
    for b in name.lower().encode():
        h = (h * 16777619) & 0xffffffff
        h ^= b
    return h


def sources():
    lookup = extract_by_name(r"sound\banks\events.wwiselookup")
    yield "events.wwiselookup", (m.decode() for m in re.findall(rb"[\x20-\x7e]{3,}", lookup))
    configs = []
    for root, _, files in os.walk(os.path.join(DATA, "configs")):
        for f in files:
            with open(os.path.join(root, f), errors="replace") as fh:
                configs += re.findall(r'"([A-Za-z0-9_ ]{3,64})"', fh.read())
    yield "configs", configs
    with open(os.path.join(DATA, "exe_strings.txt"), errors="replace") as fh:
        yield "exe", (line.rstrip("\n").split(" ", 1)[-1].strip() for line in fh)


def main():
    table = {}
    for src, names in sources():
        for n in sorted(set(names)):
            if 2 < len(n) < 80 and "\t" not in n:
                table.setdefault(fnv1(n), (n, src))
    out = os.path.join(DATA, "wwise_names.tsv")
    with open(out, "w") as f:
        f.write("id\tname\tsource\n")
        for i, (n, src) in sorted(table.items()):
            f.write(f"{i:08x}\t{n}\t{src}\n")
    print(f"{len(table)} ids -> {out}")


if __name__ == "__main__":
    main()

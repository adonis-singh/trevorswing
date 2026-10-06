#!/usr/bin/env python3
"""threat_tuning.py SESSION OUT.tsth: HostThreats' tuning (msm2host/threat_host.h ThreatTuning) from an MSM2 take recorded
with re/specs/spidersense/threat.spec (ss_cfg: the hero's live HeroDodgeConfig and its time scale references; ss_set:
the settings +0x358; ss_tm: the sense globals; ss_diff: the difficulty index the bots' lookups used) and MSM2's own
DifficultyModConfigs (data/msm2/configs, the attacker classes' kAccurateDodge .. kUndodgable_PerfectDodge entries).

Format TSTH0001: u32 difficulty, f32 settings358, u8 rangedWarnings / senseNeedsUnparryable / senseDisabled, 5 classes x
6 categories of (f32 base, u8 has, f32 mult[5]), u32 0x1410 + the HeroDodgeConfig image, u32 n + n time scale
references (u32 config offset, u32 name hash, u8 ramped, 0x68 bytes of the TimeScaleBasePrius)."""
import json
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "harness"))
import recording as R  # noqa: E402

CLASSES = ["enm_meleethug", "enm_pistolthug", "enm_riflethug", "enm_thug_kingpin_sniper", "enm_riflethug"]
VARIABLES = ["kAccurateDodge", "kAccurateDodge_OffScreen", "kRanged_AccurateDodge", "kRanged_AccurateDodge_OffScreen",
             "kPerfectDodge", "kUndodgable_PerfectDodge"]
# The time scale references 0x108a940 reads: Accurate / Perfect DodgeTimeScale and their Chase versions; the
# HeroDodgeGround entries' DodgeTimeScale (+0x68) are only read with their OverrideTimeScaleValues (+0x60) set.
REFS = {0xe0: "tsa", 0xf0: "tsp", 0x100: "tsac", 0x110: "tspc"}


def mods(name):
    d = json.load(open(REPO / f"data/msm2/configs/configs/difficultyconfig/{name}_diffmodconfig.config.values.json"))
    out = {}
    for ml in d["Content"]["ModLists"]:
        if ml["Condition"]["Type"] != "DifficultyModListConditionBot" or ml["Condition"]["Obj"].get("MinPowerLevel", 0):
            continue
        for m in ml["ModDefs"]:
            if m["Variable"] in VARIABLES and m["NameFilter"] == "":
                out[m["Variable"]] = (float(m["BaseValue"]), bool(m["HasBaseValue"]), [float(x) for x in m["Multipliers"]])
    missing = [v for v in VARIABLES if v not in out]
    assert not missing, (name, missing)
    return out


def main():
    sess, out_path = sys.argv[1], sys.argv[2]
    rec = R.load(REPO / "data/recordings" / sess, hooks={"ss_cfg", "ss_set", "ss_tm", "ss_diff"})
    names = {h.id: h.name for h in rec.hooks.values()}
    labels = {h.id: {d.id: d.label for d in h.dumps} for h in rec.hooks.values()}
    first = {}
    categories, scales = [], []
    for c in rec.calls:
        for d in c.dumps:
            key = (names[c.hook], labels[c.hook][d.id])
            if key not in first and len(d.data):
                first[key] = bytes(d.data)
        if names[c.hook] == "ss_diff":
            dumps = {labels[c.hook][d.id]: bytes(d.data) for d in c.dumps}
            if c.phase == 0:
                categories.append(R.regs(dumps["regs"])["r9"] & 0xffffffff)
            else:
                scales.append(struct.unpack_from("<f", dumps["out"], 4)[0])
    cfg = first[("ss_cfg", "cfg")]
    assert len(cfg) == 0x1410
    settings358 = struct.unpack_from("<f", first[("ss_set", "s")], 0x358)[0]
    glb = first[("ss_tm", "glb")]
    glb2 = first[("ss_tm", "glb2")]
    flags = bytes([glb[2], glb[0], glb2[1]])  # 0x99e772a, 0x99e7728, 0xb220421
    # The difficulty index: the multiplier the bots' lookups returned (0xbeac40's out +4) in the class tables.
    table = mods("enm_meleethug")
    found = set(range(5))
    for cat, scale in zip(categories, scales):
        mult = table[VARIABLES[cat - 0x11]][2]
        found &= {i for i, m in enumerate(mult) if abs(m - scale) < 1e-6}
    assert len(found) == 1, found
    difficulty = found.pop()
    body = bytearray(b"TSTH0001")
    body += struct.pack("<If", difficulty, settings358) + flags
    for cls in CLASSES:
        m = mods(cls)
        for v in VARIABLES:
            base, has, mult = m[v]
            body += struct.pack("<fB5f", base, int(has), *mult)
    body += struct.pack("<I", len(cfg)) + cfg
    base = rec.image_base
    vt = {}
    for line in open(REPO / "data/re/vtables.tsv"):
        p = line.rstrip("\n").split("\t")
        if len(p) > 3 and p[1] == "0":
            try:
                vt[int(p[0], 16)] = p[3]
            except ValueError:
                pass
    refs = []
    for off, label in REFS.items():
        prius = first.get(("ss_cfg", label))
        if prius is None:
            continue
        name = 0
        nameptr = struct.unpack_from("<Q", cfg, off + 8)[0]
        if label == "tsa" and ("ss_cfg", "tsn") in first and nameptr:
            name = struct.unpack_from("<I", first[("ss_cfg", "tsn")], 0xc)[0]
        cls = vt.get(struct.unpack_from("<Q", prius, 0)[0] - base, "?")
        refs.append((off, name, cls == "TimeScaleRampedPrius", prius))
        print(f"ref {off:#x} {cls} scale {struct.unpack_from('<f', prius, 0x40)[0]} duration "
              f"{struct.unpack_from('<f', prius, 0x44)[0]} blend in {struct.unpack_from('<ff', prius, 0x58)} out "
              f"{struct.unpack_from('<ff', prius, 0x60)}")
    body += struct.pack("<I", len(refs))
    for off, name, ramped, prius in refs:
        body += struct.pack("<IIB3x", off, name, int(ramped)) + prius[:0x68].ljust(0x68, b"\0")
    Path(out_path).write_bytes(bytes(body))
    print(out_path, len(body), "bytes; difficulty", difficulty, "settings358", settings358, "flags", flags.hex())


if __name__ == "__main__":
    main()

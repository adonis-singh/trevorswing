"""Decode every animclip referenced by an animset and check it against the hero skeleton.

Check per clip: for joints mapped to the skeleton (CRC32 name hash), the median over frames and joints of
| |t_anim| - |t_bind| | (bone length preservation). Writes data/msm2/anim/survey_<animset key>.tsv.
Usage: python assets/survey_animclips.py [peter|miles]
"""
import collections
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from msm2lib.animclip import AnimClip
from msm2lib.core import dag, extract_by_name
from msm2lib.model import Skeleton

SETS = {
    "peter": (r"characters\hero\hma_master\spiderman_traversal.animset",
              r"characters\hero\hero_spiderman\hero_spiderman_body.model"),
    "miles": (r"characters\hero\hero_spiderman_milesmorales\miles_spiderman_traversal.animset",
              r"characters\hero\hero_spiderman_milesmorales\hero_spiderman_milesmorales.model"),
}
OUT = os.path.join(os.path.dirname(__file__), "..", "data", "msm2", "anim")


def main():
    key = sys.argv[1] if len(sys.argv) > 1 else "peter"
    animset, model = SETS[key]
    sk = Skeleton(extract_by_name(model))
    hi = {int(h): i for i, h in enumerate(sk.hashes)}
    bind_len = np.linalg.norm(sk.trans, axis=1)
    d = dag()
    clips = [d.names[j] for j in d.dependencies(d.index_of(animset)) if d.names[j].endswith(".animclip")]
    os.makedirs(OUT, exist_ok=True)
    rows, fails = [], collections.Counter()
    for name in clips:
        a = extract_by_name(name)
        try:
            c = AnimClip(a)
        except AssertionError as e:
            fails[str(e).split(" not ported")[0]] += 1
            rows.append((name, "unsupported", str(e)))
            continue
        m = np.array([hi.get(int(h), -1) for h in c.joint_hashes], np.int64)
        ok = m >= 0
        if not ok.any() or c.frame_count == 0:
            rows.append((name, "empty", f"flags={c.flags:#x} joints={c.joint_count} frames={c.frame_count}"))
            continue
        _, _, t = c.local_transforms()
        err = np.abs(np.linalg.norm(t[:, ok], axis=-1) - bind_len[m[ok]][None])
        rows.append((name, "ok", f"flags={c.flags:#x} fps={c.fps:g} frames={c.frame_count} joints={c.joint_count} "
                                 f"mapped={ok.sum()} bonelen_med={np.median(err):.5f} bonelen_p90={np.percentile(err, 90):.5f}"))
    with open(os.path.join(OUT, f"survey_{key}.tsv"), "w") as f:
        for r in rows:
            f.write("\t".join(r) + "\n")
    good = [r for r in rows if r[1] == "ok"]
    med = np.array([float(r[2].split("bonelen_med=")[1].split()[0]) for r in good])
    print(f"{key}: {len(clips)} clips, decoded {len(good)}, unsupported {len(rows) - len(good)} {dict(fails)}")
    print(f"bone length median error per clip: p50 {np.median(med):.5f} p99 {np.percentile(med, 99):.5f} max {med.max():.5f}")
    print("flags:", collections.Counter(r[2].split()[0] for r in good).most_common())


if __name__ == "__main__":
    main()

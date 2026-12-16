"""Extract hero (and the GTA peds' enemy) skeletons to data/msm2/skeleton/<name>.json and render the bind pose.

Checks that world(bind pose) * inverse_bind == identity for every joint.
Usage: python assets/extract_skeleton.py [name ...]     (default: every model in MODELS)
"""
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
from msm2lib.core import extract_by_name
from msm2lib.model import Skeleton

DATA = os.path.join(os.environ.get("TS_DATA_DIR") or os.path.join(os.path.dirname(__file__), "..", "data"), "msm2")

MODELS = {
    "peter_spiderman": r"characters\hero\hero_spiderman\hero_spiderman_body.model",
    "miles_spiderman": r"characters\hero\hero_spiderman_milesmorales\hero_spiderman_milesmorales.model",
    "spiderman_base_rig": r"characters\hero\hero_spiderman_base\hero_spiderman_base.model",
    # The GTA peds' MSM2 enemy (anim/graph_data.py hunter): a Kraven hunter body part; the parts share one rig.
    "hunter": r"characters\enemy\enm_kraven_machete_male\export\tor_04.model",
}


def render(skel, world, path, title):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    pos = world[:, 3, :3]
    fig, axes = plt.subplots(1, 2, figsize=(12, 9))
    for ax, (a, b, label) in zip(axes, [(0, 1, "front (X right, Y up)"), (2, 1, "side (Z fwd, Y up)")]):
        for i, p in enumerate(skel.parents):
            if p < 0:
                continue
            aux = (skel.parents[p] < 0 and skel.names[i] != "spine") or any(
                k in skel.names[i] for k in ("helper", "bind", "IK", "attach", "Attach", "civ_carry", "sync"))
            ax.plot([pos[p, a], pos[i, a]], [pos[p, b], pos[i, b]], color="0.8" if aux else "C0", lw=0.6 if aux else 1.8)
        ax.scatter(pos[:, a], pos[:, b], s=4, c="k")
        for key in ("pelvis", "head", "LF_wrist", "RT_wrist", "LF_foot", "RT_foot", "LF_webStart", "RT_webStart"):
            if key in skel.names:
                j = skel.names.index(key)
                ax.annotate(key, (pos[j, a], pos[j, b]), fontsize=7)
        ax.set_aspect("equal")
        ax.set_title(label)
        ax.grid(alpha=0.3)
    fig.suptitle(title)
    fig.savefig(path, dpi=110)
    plt.close(fig)


def main():
    args = [a for a in sys.argv[1:] if a != "--no-render"]
    no_render = "--no-render" in sys.argv[1:]
    os.makedirs(os.path.join(DATA, "skeleton"), exist_ok=True)
    if not no_render:
        os.makedirs(os.path.join(DATA, "renders"), exist_ok=True)
    for key in args or MODELS:
        path = MODELS[key]
        skel = Skeleton(extract_by_name(path))
        w = skel.world()
        err = max(np.abs(w[i] @ skel.inv_bind[i] - np.eye(4)).max() for i in range(len(skel.names)))
        j = skel.to_json()
        j["source"] = path
        j["bind_check_max_abs_error"] = err
        with open(os.path.join(DATA, "skeleton", key + ".json"), "w") as f:
            json.dump(j, f, indent=1)
        if not no_render:
            render(skel, w, os.path.join(DATA, "renders", f"skeleton_{key}_bind.png"), f"{key} bind pose ({len(skel.names)} joints)")
        print(f"{key}: {len(skel.names)} joints, bind*invbind max error {err:.2e}")


if __name__ == "__main__":
    main()

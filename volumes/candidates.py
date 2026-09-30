"""Format-neutral launch / perch / corner candidates for downtown Los Santos, from the same building tiers as the v1
volumes (tiers.py) plus the pole list (features.py).

MSM2 keeps its perch and zip-launch markup in the baked LedgePaths asset (building-edge ledge paths, perch points,
zip-launch ledges; assets/ATTACH_DATA.md, layout not decoded) and needs no corner markup (SwingCornerMarkup only
switches off the corner boost, docs/re/abilities/swing-corner.md). Until the point-launch workstream documents what
the targeting reads, this writes the three candidate kinds such data would be made from:

  ledges   roof-edge segments: every facade run of a wrapped tier (tier roof >= MIN_DROP above its street), at the
           roof height, outward normal, chained per outline ring where consecutive runs meet with similar heights.
  corners  convex roof corners between two consecutive facade runs of one outline ring: turn >= MIN_TURN deg, both
           runs >= MIN_FACE long and >= MIN_DROP high. This is the prominence filter for the raw vertical corners of
           features.py (facade detail, pilasters and faceted round towers disappear with the 1.5 m outline
           simplification and the 3 m face minimum).
  poles    tops of placed pole props (street lights, signals, flag poles, CCTV poles, cranes; no trees or bushes) and vertical ybn primitives that are
           not tree trunks, >= 4 m tall.

Output data/gta/features/candidates.npz (GTA world space, z up), see volumes/README.md.
Usage: python volumes/candidates.py                      (write)
       python volumes/candidates.py render cx cy half out  (top view evidence render)
"""
import json
import re
import sys

import numpy as np

import gta_collision as gc
import tiers as tr
from gen_volumes_v1 import TREE_RX

F = gc.REPO / "data" / "gta" / "features"
VEG_RX = re.compile(r"(^|_)(bush|veg|shrub)", re.I)
MIN_DROP = 6.0
MIN_FACE = 3.0
MIN_TURN = 30.0
CHAIN_DZ = 1.0


def line_intersection(a1, u1, a2, u2):
    den = u1[0] * u2[1] - u1[1] * u2[0]
    if abs(den) < 1e-6:
        return None
    t = ((a2[0] - a1[0]) * u2[1] - (a2[1] - a1[1]) * u2[0]) / den
    return a1 + t * u1


def extract(T, poles, region):
    x0, x1, y0, y1 = region
    ledges, corners, chain = [], [], 0
    for t in T["tiers"]:
        for ring in t["rings"]:
            runs = [pc for pc in ring if pc["top"] - pc["ground"] >= MIN_DROP]
            if not runs:
                continue
            for k, pc in enumerate(runs):
                prev = runs[k - 1] if k else None
                if prev is None or not (prev["at_end"] and pc["at_start"] and abs(prev["top"] - pc["top"]) <= CHAIN_DZ):
                    chain += 1
                ledges.append((pc["a"], pc["b"], pc["top"], pc["n"], pc["top"] - pc["ground"], chain, t["id"]))
            if len(runs) > 1 and runs[-1]["at_end"] and runs[0]["at_start"] and abs(runs[-1]["top"] - runs[0]["top"]) <= CHAIN_DZ:
                first = ledges[-len(runs)][5]
                last = ledges[-1][5]
                ledges[:] = [(*l[:5], first if l[5] == last else l[5], l[6]) for l in ledges]
            n = len(runs)
            for k in range(n if n > 2 else n - 1):
                p, q = runs[k], runs[(k + 1) % n]
                if not (p["at_end"] and q["at_start"]):
                    continue
                if np.linalg.norm(p["b"] - p["a"]) < MIN_FACE or np.linalg.norm(q["b"] - q["a"]) < MIN_FACE:
                    continue
                turn = np.degrees(np.arccos(np.clip(p["u"] @ q["u"], -1, 1)))
                if turn < MIN_TURN or q["n"] @ p["u"] <= 0:
                    continue
                xy = line_intersection(p["a"], p["u"], q["a"], q["u"])
                if xy is None or np.linalg.norm(xy - p["b"]) > 3.0:
                    continue
                z = min(p["top"], q["top"])
                out = p["n"] + q["n"]
                corners.append((xy, z, p["n"], q["n"], out / np.linalg.norm(out), 180.0 - turn,
                                z - max(p["ground"], q["ground"]), t["id"]))
    ledges = [l for l in ledges if x0 <= (l[0][0] + l[1][0]) / 2 <= x1 and y0 <= (l[0][1] + l[1][1]) / 2 <= y1]
    corners = [c for c in corners if x0 <= c[0][0] <= x1 and y0 <= c[0][1] <= y1]
    pl = [p for p in poles if not p.get("tree_trunk") and not TREE_RX.search(p["name"]) and not VEG_RX.search(p["name"]) and x0 <= p["top"][0] <= x1 and y0 <= p["top"][1] <= y1]
    names = sorted({p["name"] for p in pl})
    z = lambda v: np.array(v, np.float32)
    return {
        "ledge_p0": z([[*l[0], l[2]] for l in ledges]), "ledge_p1": z([[*l[1], l[2]] for l in ledges]),
        "ledge_outward": z([[*l[3], 0.0] for l in ledges]), "ledge_drop": z([l[4] for l in ledges]),
        "ledge_chain": np.array([l[5] for l in ledges], np.int32), "ledge_tier": np.array([l[6] for l in ledges], np.int32),
        "corner_p": z([[*c[0], c[1]] for c in corners]), "corner_n0": z([[*c[2], 0.0] for c in corners]),
        "corner_n1": z([[*c[3], 0.0] for c in corners]), "corner_outward": z([[*c[4], 0.0] for c in corners]),
        "corner_angle": z([c[5] for c in corners]), "corner_drop": z([c[6] for c in corners]),
        "corner_tier": np.array([c[7] for c in corners], np.int32),
        "pole_top": z([p["top"] for p in pl]), "pole_base": z([p["base"] for p in pl]),
        "pole_source": np.array([0 if p["source"] == "entity" else 1 for p in pl], np.uint8),
        "pole_name": np.array([names.index(p["name"]) for p in pl], np.int32), "pole_names": np.array(names),
    }


def render(cx, cy, half, out):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    c = np.load(F / "candidates.npz")
    raw = np.load(F / "corners.npz")
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    xs, ys, zz = hm["x"], hm["y"], hm["z"]
    ix = (xs >= cx - half) & (xs <= cx + half)
    iy = (ys >= cy - half) & (ys <= cy + half)
    fig, axs = plt.subplots(1, 2, figsize=(26, 13), dpi=80)
    for ax, title in zip(axs, ("raw vertical corners (features.py)", "candidates: ledges, prominent corners, pole tops")):
        ax.imshow(zz[np.ix_(iy, ix)], origin="lower", cmap="gray", extent=[xs[ix][0], xs[ix][-1], ys[iy][0], ys[iy][-1]])
        ax.set_xlim(cx - half, cx + half)
        ax.set_ylim(cy - half, cy + half)
        ax.set_title(title)
    m = (np.abs(raw["xy"][:, 0] - cx) < half) & (np.abs(raw["xy"][:, 1] - cy) < half)
    axs[0].scatter(raw["xy"][m, 0], raw["xy"][m, 1], s=4, c="tab:red", label=f"raw corners ({int(m.sum())})")
    mid = (c["ledge_p0"] + c["ledge_p1"]) / 2
    ml = (np.abs(mid[:, 0] - cx) < half) & (np.abs(mid[:, 1] - cy) < half)
    rng = np.random.default_rng(0)
    cols = rng.random((c["ledge_chain"].max() + 1, 3)) * 0.6 + 0.4
    for i in np.nonzero(ml)[0]:
        axs[1].plot([c["ledge_p0"][i, 0], c["ledge_p1"][i, 0]], [c["ledge_p0"][i, 1], c["ledge_p1"][i, 1]],
                    color=cols[c["ledge_chain"][i]], lw=1.5)
    mc = (np.abs(c["corner_p"][:, 0] - cx) < half) & (np.abs(c["corner_p"][:, 1] - cy) < half)
    p, o = c["corner_p"][mc], c["corner_outward"][mc]
    axs[1].scatter(p[:, 0], p[:, 1], s=18, c="tab:red", zorder=3, label=f"corners ({int(mc.sum())})")
    axs[1].quiver(p[:, 0], p[:, 1], o[:, 0], o[:, 1], color="tab:red", scale=40, width=0.002)
    mp = (np.abs(c["pole_top"][:, 0] - cx) < half) & (np.abs(c["pole_top"][:, 1] - cy) < half)
    axs[1].scatter(c["pole_top"][mp, 0], c["pole_top"][mp, 1], s=10, c="tab:cyan", marker="^", label=f"pole tops ({int(mp.sum())})")
    axs[1].plot([], [], color="0.8", label=f"ledge segments ({int(ml.sum())}, coloured by chain)")
    for ax in axs:
        ax.legend(loc="upper right")
    fig.tight_layout()
    fig.savefig(out)
    plt.close(fig)
    print(out)


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "render":
        return render(float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]), sys.argv[5])
    col, hm, sc = tr.load_inputs()
    T = tr.extract(col, sc, hm)
    poles = json.loads((F / "poles.json").read_text())
    res = extract(T, poles, col.index["region_xy"])
    np.savez_compressed(F / "candidates.npz", **res)
    summary = {"ledges": int(len(res["ledge_drop"])), "ledge_chains": int(len(np.unique(res["ledge_chain"]))),
               "ledge_length_km": round(float(np.linalg.norm(res["ledge_p1"] - res["ledge_p0"], axis=1).sum() / 1000), 1),
               "corners": int(len(res["corner_angle"])), "corner_angle_deg_p5_50_95": np.percentile(res["corner_angle"], [5, 50, 95]).round(1).tolist(),
               "corner_drop_m_p5_50_95": np.percentile(res["corner_drop"], [5, 50, 95]).round(1).tolist(),
               "raw_corners_features_py": int(len(np.load(F / "corners.npz")["xy"])),
               "poles": int(len(res["pole_top"])), "poles_props": int((res["pole_source"] == 0).sum())}
    (F / "candidates_summary.json").write_text(json.dumps(summary, indent=1))
    print(json.dumps(summary, indent=1))


if __name__ == "__main__":
    main()

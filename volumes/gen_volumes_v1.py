"""v1 generated swing volumes for downtown Los Santos, following the conventions measured on MSM2's baked Manhattan
volumes (volumes/MSM2_CONVENTIONS.md; section numbers below refer to it).

GTA world space (z up, metres). Every volume is upright: row 0 = local X, row 1 = local Y = world up, row 2 = local Z
(outward normal for panels), right-handed. runtime.py converts to MSM2 space for the plugin.

Generators (label: flags):
  facade_panel   2   0.4 m panels, outer face on the wall plane, one per facade piece (facades.py), bottom
                     below the street when the facade reaches it, else on the lower roof; top at the roof edge;
                     split to <= PANEL_MAX_W
  roof_box       0   boxes around rooftop structures (small heightmap tiers standing on a roof)
  tower_box      0   stacked boxes wrapping each tier of small-footprint towers
  tree_point     16  1 m cubes inside the canopy of tall trees (4 per tree, 1 for narrow canopies)
  deck_box       1   boxes with a bottom face around elevated road decks (overpasses), cut along the deck
  deck_light     1   0.95 m cubes at the top of street lights standing on decks
  canopy_box     1   boxes with a bottom face around thin non-road structures with open space below (canopies,
                     awnings, walkways)
"""
import json
import re

import numpy as np
from scipy import ndimage
from shapely.geometry import MultiPoint

import gta_collision as gc
import runtime
import facades

F = gc.REPO / "data" / "gta" / "features"
OUT = gc.REPO / "data" / "gta" / "volumes"
UP = np.array([0.0, 0.0, 1.0])
LABELS = ["facade_panel", "roof_box", "tower_box", "tree_point", "deck_box", "deck_light", "canopy_box"]

# section 1: panels
PANEL_THICK = 0.4
PANEL_MAX_W = 43.0
PANEL_MIN_H = 2.0
PANEL_BELOW_STREET = 1.0      # panel bottom = outside ground - this, when the wall reaches the ground
PANEL_SNAP = 2.0              # wall bottom within this of the outside ground counts as reaching it
FACADE_MIN_TOP = 6.0          # wall top above the outside ground for a wall to count as a building facade
# section 2: boxes
ROOF_BOX_MAX_HALF = 12.0
TOWER_MAX_HALF = 18.0
# section 3: trees
TREE_MIN_H = 8.0
TREE_WIDE = 8.0
TREE_DEPTH = 0.21             # cube depth below the tree top, fraction of tree height
TREE_OFF = 0.42               # off-axis distance, fraction of canopy radius
TREE_STAGGER = 2.0            # +- metres between alternate cubes
TREE_SPACING = 12.0           # greedy tallest-first spacing between chosen trees
TREE_CUBE = 1.0
TREE_RX = re.compile(r"(^|_)(tree|palm|cedar|pine|oak|maple|cypress|birch|olive|jacada|redwood|eucalyptus|sycamore|willow|lficus)", re.I)
# section 4: decks and canopies
DECK_MAX_THICK = 4.0
DECK_MIN_GAP = 4.5
DECK_SEG = 16.0
DECK_ABOVE = 1.0              # box top above the deck surface (parapet height)
DECK_LIGHT = 0.95
DECK_LIGHT_BELOW_TOP = 0.2
DECK_ROAD_FRAC = 0.3
CANOPY_MIN_AREA = 12.0
CANOPY_MIN_WIDTH = 3.0
CANOPY_MAX_GAP = 15.0
ROAD = ("TARMAC", "TARMAC_PAINTED", "TARMAC_POTHOLE", "RUMBLE_STRIP")


def volume(center, x_axis, half, flags, label, src):
    x = np.asarray(x_axis, np.float64)
    x = x / np.linalg.norm(x)
    m = np.eye(4)
    m[0, :3], m[1, :3], m[2, :3], m[3, :3] = x, UP, np.cross(x, UP), center
    half = np.asarray(half, np.float64)
    return {"transform": m, "half_extents": half, "center": np.asarray(center, np.float64),
            "radius": float(np.linalg.norm(half)), "flags": flags, "label": label, "source": src}


def panel(center, n, half, src):
    """Panel with local Z = outward normal n (xy)."""
    n3 = np.array([n[0], n[1], 0.0])
    x = np.cross(UP, n3)
    return volume(center, x, half, 2, "facade_panel", src)


# ---------------------------------------------------------------------------------------------------------------
def facade_panels(pieces):
    out = []
    for i, pc in enumerate(pieces):
        if pc["top"] - pc["ground"] < FACADE_MIN_TOP:
            continue
        at_street = pc["outside"] - pc["ground"] <= PANEL_SNAP
        bottom = pc["outside"] - PANEL_BELOW_STREET if at_street else pc["outside"]
        top = pc["top"]
        if top - bottom < PANEL_MIN_H:
            continue
        w = float(np.linalg.norm(pc["b"] - pc["a"]))
        k = int(np.ceil(w / PANEL_MAX_W))
        for j in range(k):
            wall = pc["a"] + (pc["b"] - pc["a"]) * (j + 0.5) / k
            c = np.array([*(wall - pc["n"] * PANEL_THICK / 2), (top + bottom) / 2])
            out.append(panel(c, pc["n"], [w / k / 2, (top - bottom) / 2, PANEL_THICK / 2],
                             {"piece": i, "setback": not at_street}))
    return out


# ---------------------------------------------------------------------------------------------------------------
def in_box(b, p):
    d = np.asarray(p[:2]) - b["center_xy"]
    return abs(d @ b["axis_u"]) <= b["half_u"] and abs(d @ b["axis_v"]) <= b["half_v"]


def tier_boxes(boxes):
    """Heightmap tiers (features.building_boxes): small tiers on a roof -> roof_box; every tier of a building whose
    tiers all fit TOWER_MAX_HALF -> stacked tower_box."""
    out = []
    by_bld = {}
    for i, b in enumerate(boxes):
        by_bld.setdefault(b["building"], []).append(i)
    for bld, idx in by_bld.items():
        tower = all(max(boxes[i]["half_u"], boxes[i]["half_v"]) <= TOWER_MAX_HALF for i in idx)
        for i in idx:
            b = boxes[i]
            below = [boxes[o]["z_top"] for o in idx if o != i and boxes[o]["z_top"] < b["z_top"] and in_box(boxes[o], b["center_xy"])]
            z0 = max(below) if below else b["z_bottom"]
            small = max(b["half_u"], b["half_v"]) <= ROOF_BOX_MAX_HALF
            if not (tower or (small and below)):
                continue
            u = np.array([*b["axis_u"], 0.0])
            c = np.array([*b["center_xy"], 0.5 * (z0 + b["z_top"])])
            out.append(volume(c, u, [b["half_u"], (b["z_top"] - z0) / 2, b["half_v"]], 0,
                              "tower_box" if tower else "roof_box", {"box": i}))
    return out


# ---------------------------------------------------------------------------------------------------------------
def quat_rotate(q, v):
    x, y, z, w = q
    u = np.array([x, y, z])
    return 2 * np.dot(u, v) * u + (w * w - np.dot(u, u)) * v + 2 * w * np.cross(u, v)


def tree_points(entities, region):
    x0, x1, y0, y1 = region
    trees = []
    for i, e in enumerate(entities):
        if e["scripted"] or e["map_group"] or not TREE_RX.search(e["name"]):
            continue
        sxy, sz = e["scale_xy_z"]
        lo, hi = np.array(e["bb_min"]), np.array(e["bb_max"])
        h = (hi[2] - lo[2]) * sz
        w = max(hi[0] - lo[0], hi[1] - lo[1]) * sxy
        p = np.array(e["position"])
        if h < TREE_MIN_H or not (x0 <= p[0] <= x1 and y0 <= p[1] <= y1):
            continue
        off = quat_rotate(e["rotation_xyzw"], np.array([(lo[0] + hi[0]) / 2 * sxy, (lo[1] + hi[1]) / 2 * sxy, 0.0]))
        yaw = np.arctan2(*quat_rotate(e["rotation_xyzw"], np.array([1.0, 0, 0]))[[1, 0]])
        trees.append((h, w, p[:2] + off[:2], p[2] + hi[2] * sz, yaw, i))
    trees.sort(key=lambda t: -t[0])
    chosen = []
    for t in trees:
        if all(np.hypot(*(t[2] - c[2])) >= TREE_SPACING for c in chosen):
            chosen.append(t)
    out = []
    ex = np.array([1.0, 0, 0])
    for h, w, xy, top, yaw, i in chosen:
        zc = top - TREE_DEPTH * h
        if w >= TREE_WIDE:
            for k in range(4):
                a = yaw + np.pi / 4 + k * np.pi / 2
                p = np.array([xy[0] + TREE_OFF * w / 2 * np.cos(a), xy[1] + TREE_OFF * w / 2 * np.sin(a),
                              zc + (TREE_STAGGER if k % 2 else -TREE_STAGGER)])
                out.append(volume(p, ex, [TREE_CUBE / 2] * 3, 16, "tree_point", {"entity": i}))
        else:
            out.append(volume(np.array([*xy, zc]), ex, [TREE_CUBE / 2] * 3, 16, "tree_point", {"entity": i}))
    return out, len(trees), len(chosen)


# ---------------------------------------------------------------------------------------------------------------
def open_undersides(col, sc, hm):
    """Heightmap cells whose top surface is a thin slab with open space below: (deck mask, canopy mask, top,
    underside, ground)."""
    xs, ys, top = hm["x"], hm["y"], hm["z"]
    X, Y = np.meshgrid(xs, ys)
    ok = np.isfinite(top)
    P = np.stack([X[ok], Y[ok], top[ok] - 0.05], 1)
    t1, n1 = facades.cast(sc, P, [0, 0, -1.0], 400.0)
    sheet = n1[:, 2] > 0.3                     # first hit faces up: the top was a one-sided sheet
    under = np.where(sheet, top[ok], top[ok] - 0.05 - t1)
    P2 = np.stack([X[ok], Y[ok], np.where(sheet, top[ok] - 0.05 - t1, under - 0.05)], 1)
    t2, _ = facades.cast(sc, P2, [0, 0, -1.0], 400.0)
    ground = np.where(sheet, top[ok] - 0.05 - t1, under - 0.05 - t2)
    thick = top[ok] - under
    gap = under - ground
    cand = np.isfinite(t1) & np.isfinite(ground) & (thick <= DECK_MAX_THICK) & (gap >= DECK_MIN_GAP)
    # open space: at mid gap, at least 3 of 8 horizontal 25 m rays escape (rules out hollow building shells)
    ci = np.nonzero(cand)[0]
    esc = np.zeros(len(ci), int)
    zmid = 0.5 * (under[ci] + ground[ci])
    for a in np.arange(8) * np.pi / 4:
        t, _ = facades.cast(sc, np.stack([X[ok][ci], Y[ok][ci], zmid], 1), [np.cos(a), np.sin(a), 0.0], 25.0)
        esc += ~np.isfinite(t)
    cand[ci[esc < 3]] = False
    mats = np.array(col.index["materials"])
    road = np.isin(mats[col.tri_material[np.maximum(hm["tri"][ok], 0)]], ROAD)

    def full(v, fill):
        a = np.full(top.shape, fill, v.dtype)
        a[ok] = v
        return a
    cand, road, under, ground = full(cand, False), full(road, False), full(under, np.nan), full(ground, np.nan)
    # a connected slab is a deck when >= DECK_ROAD_FRAC of its top is road surface
    lab, _ = ndimage.label(cand, np.ones((3, 3), bool))
    road_frac = ndimage.mean(road, lab, np.arange(1, lab.max() + 1))
    deck = cand & (np.r_[0.0, road_frac][lab] >= DECK_ROAD_FRAC)
    # canopies: street-level (gap <= CANOPY_MAX_GAP), at least CANOPY_MIN_WIDTH wide
    k = int(CANOPY_MIN_WIDTH)
    canopy = cand & ~deck & (under - ground <= CANOPY_MAX_GAP)
    canopy = ndimage.binary_opening(canopy, np.ones((k, k), bool))
    return deck, canopy, top, under, ground


def slab_boxes(mask, top, under, xs, ys, label, seg):
    """Oriented boxes (flags 1) around connected slab cells, cut every `seg` metres along the component's main axis."""
    out = []
    lab, nl = ndimage.label(mask, np.ones((3, 3), bool))
    for li, sl in enumerate(ndimage.find_objects(lab), start=1):
        iy, ix = np.nonzero(lab[sl] == li)
        if len(iy) < CANOPY_MIN_AREA:
            continue
        iy, ix = iy + sl[0].start, ix + sl[1].start
        pts = np.stack([xs[ix], ys[iy]], 1)
        c0 = pts.mean(0)
        evals, evecs = np.linalg.eigh(np.cov((pts - c0).T))
        ax = evecs[:, 1]
        s = (pts - c0) @ ax
        nseg = max(1, int(np.ceil((s.max() - s.min() + 1) / seg)))
        edges = np.linspace(s.min() - 0.5, s.max() + 0.5, nseg + 1)
        for k in range(nseg):
            m = (s >= edges[k]) & (s <= edges[k + 1])
            if m.sum() < 4:
                continue
            p = pts[m]
            corners = np.concatenate([p + [dx, dy] for dx in (-0.5, 0.5) for dy in (-0.5, 0.5)])
            rect = np.array(MultiPoint(corners).minimum_rotated_rectangle.exterior.coords)[:4]
            e1, e2 = rect[1] - rect[0], rect[2] - rect[1]
            if np.linalg.norm(e1) < np.linalg.norm(e2):
                e1, e2 = e2, e1
            zt = float(np.nanmedian(top[iy[m], ix[m]])) + (DECK_ABOVE if label == "deck_box" else 0.0)
            zb = float(np.nanmedian(under[iy[m], ix[m]]))
            if zt - zb < 0.3:
                zb = zt - 0.3
            c = np.array([*rect.mean(0), 0.5 * (zt + zb)])
            out.append(volume(c, [*e1, 0.0], [np.linalg.norm(e1) / 2, (zt - zb) / 2, np.linalg.norm(e2) / 2], 1, label,
                              {"component": li}))
    return out


def deck_lights(entities, deck, hm, region):
    xs, ys = hm["x"], hm["y"]
    x0, x1, y0, y1 = region
    out = []
    grown = ndimage.binary_dilation(deck, iterations=2)
    for i, e in enumerate(entities):
        if e["scripted"] or e["map_group"] or not e["name"].startswith("prop_streetlight"):
            continue
        p = np.array(e["position"])
        if not (x0 <= p[0] <= x1 and y0 <= p[1] <= y1):
            continue
        ix, iy = np.searchsorted(xs, p[0]), np.searchsorted(ys, p[1])
        if not (0 <= iy < deck.shape[0] and 0 <= ix < deck.shape[1] and grown[iy, ix]):
            continue
        top = p[2] + e["bb_max"][2] * e["scale_xy_z"][1]
        c = np.array([p[0], p[1], top - DECK_LIGHT_BELOW_TOP])
        out.append(volume(c, [1.0, 0, 0], [DECK_LIGHT / 2] * 3, 1, "deck_light", {"entity": i}))
    return out


# ---------------------------------------------------------------------------------------------------------------
def main():
    OUT.mkdir(parents=True, exist_ok=True)
    col = gc.load()
    region = col.index["region_xy"]
    hm = dict(np.load(gc.COLLISION_DIR / "heightmap_1m.npz"))
    V, T, _ = facades.map_mesh(col)
    sc = facades.scene_of(V, T)
    pieces, _ = facades.extract(col, sc, region)
    boxes = json.loads((F / "boxes.json").read_text())
    entities = json.loads((gc.COLLISION_DIR / "entities.json").read_text())

    vols = facade_panels(pieces)
    print(f"panels {len(vols)} from {len(pieces)} facade pieces ({sum('wall_offset' in p for p in pieces)} snapped to the wall)")
    tb = tier_boxes(boxes)
    vols += tb
    print(f"tier boxes {len(tb)}")
    tp, ntrees, nchosen = tree_points(entities, region)
    vols += tp
    print(f"tree points {len(tp)} on {nchosen} of {ntrees} trees >= {TREE_MIN_H} m")
    deck, canopy, top, under, ground = open_undersides(col, sc, hm)
    db = slab_boxes(deck, top, under, hm["x"], hm["y"], "deck_box", DECK_SEG)
    cb = slab_boxes(canopy, top, under, hm["x"], hm["y"], "canopy_box", DECK_SEG)
    dl = deck_lights(entities, deck, hm, region)
    vols += db + cb + dl
    print(f"deck cells {int(deck.sum())} -> {len(db)} deck boxes, {len(dl)} deck lights; canopy cells {int(canopy.sum())} -> {len(cb)} boxes")

    x0, x1, y0, y1 = region
    vols = [v for v in vols if x0 <= v["center"][0] <= x1 and y0 <= v["center"][1] <= y1]
    arrays = dict(
        transform=np.array([v["transform"] for v in vols], np.float32),
        half_extents=np.array([v["half_extents"] for v in vols], np.float32),
        center=np.array([v["center"] for v in vols], np.float32),
        radius=np.array([v["radius"] for v in vols], np.float32),
        u0=np.ones(len(vols), np.uint32),
        flags=np.array([v["flags"] for v in vols], np.uint32),
        label=np.array([LABELS.index(v["label"]) for v in vols], np.uint8),
        label_names=np.array(LABELS),
    )
    np.savez_compressed(OUT / "gta_swing_volumes_v1.npz", **arrays)
    runtime.write(OUT / "gta_swing_volumes_v1.tsvol", arrays["transform"], arrays["half_extents"], arrays["flags"], arrays["label"])
    check = runtime.validate(OUT / "gta_swing_volumes_v1.tsvol", OUT / "gta_swing_volumes_v1.npz")
    stats = {"total": len(vols), **{k: int((arrays["label"] == i).sum()) for i, k in enumerate(LABELS)},
             "flags": {str(int(f)): int((arrays["flags"] == f).sum()) for f in np.unique(arrays["flags"])},
             "trees_considered": ntrees, "trees_chosen": nchosen, "tsvol": check}
    (OUT / "gta_swing_volumes_v1_stats.json").write_text(json.dumps(stats, indent=1))
    print(json.dumps(stats, indent=1))


if __name__ == "__main__":
    main()

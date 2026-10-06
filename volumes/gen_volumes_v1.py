"""v1 generated swing volumes for downtown Los Santos, following the conventions measured on MSM2's baked Midtown
volumes (volumes/MSM2_CONVENTIONS.md; section numbers below refer to it). Flag semantics are the ones read from
the attach query (docs/re/attach-points.md section 4.1 and 5): bit0 bottom face, bit1 +Z face only, bit4 six faces.

GTA world space (z up, metres). Every volume is upright: row 0 = local X, row 1 = local Y = world up, row 2 = local Z
(outward normal for panels), right-handed. runtime.py converts to MSM2 space for the plugin.

Generators (label: flags), all from tiers.py (building tiers of the 1 m heightmap) or entities.json:
  facade_panel   2   one 0.4 m panel per facade run of a tier, outer face on the wall, bottom 1 m below the street
                     for every tier (setback tiers included), top at the tier roof, split above PANEL_MAX_W (s1);
                     a rooftop stage (tier standing on a roof, at most ROOF_BOX_MAX_H above it, not boxed) starts
                     1 m below that roof instead
  tier_box       0   a tier whose footprint (towers standing inside it count as filled) is a filled rectangle within
                     the street-box size range: one box from the street to the tier roof instead of panels (s2)
  roof_box       0   a small tier standing on a roof (HVAC, bulkheads, water tanks, upper stages): box from the roof
                     around it to its top (s2)
  tree_point     16/0  1 m cubes in the crown of trees >= TREE_MIN_H (s3), Midtown's markup: trees outside low-rise cells
  tree_crown     17  Queens/Brooklyn's markup on trees >= TREE_MIN_H in low-rise cells (s7): 2 to 8 six-face boxes of
                     2 to 5.7 m in the crown by tree height; a low-rise cell is a CELL m square (MSM2's tile, on the
                     world grid) whose building tiers cover >= LOWRISE_COVER of it with a cell-weighted p90 height
                     <= LOWRISE_P90 above their street, the criterion that picked MSM2's low-rise tiles
  mast_point     0   2 m cube near the top of masts and antennas standing on roofs (s3)
  flag_point     2   0.5 m panel just above flag poles (s3)
  deck_slab      1   3 m slabs with the top on the road surface of elevated decks, ~16 m pieces (s4)
  deck_light     1   0.95 m cubes 0.2 m below the top of street lights standing on decks (s4)
  billboard_box  0   one box over the board of every prop_billboard (s7): board length, the prop's depth, 7.3 m tall,
                     top 0.18 m above the prop (MSM2's 12 m boards; GTA's boards are 9 to 19 m long)
  water_tank_box 0   one box on the tank of every water tower or tank prop >= 5 m tall (s7): MSM2's wooden tower box
                     scaled to the GTA tower (0.71 of its width, 0.34 of its height, centre 0.35 of the height below the
                     top; GTA's towers, 6 to 12 m by 2 to 4.5 m, are nearer the wooden 10.5 x 4.5 m than the metal 16 x 8 m)
Billboards and water towers already inside a tier or roof box get no second box.
Not generated, following MSM2 (s3, s5, s7): ordinary street lights, traffic signals, utility poles (16 of 212 powerline
poles marked, in two places), canopies and overhangs. Street lights of 7 to 13 m (GTA's prop_streetlight, 9 m) lie
between MSM2's unmarked 6.5 m and marked 14 m lights and get none.
"""
import json
import re
import sys

import numpy as np
from scipy import ndimage
from scipy.cluster.vq import kmeans2
from shapely.geometry import MultiPoint

import gta_collision as gc
import runtime
import tiers as tr

F = gc.DATA / "features"
OUT = gc.DATA / "volumes"
UP = np.array([0.0, 0.0, 1.0])
LABELS = ["facade_panel", "tier_box", "roof_box", "tree_point", "mast_point", "flag_point", "deck_slab", "deck_light",
          "tree_crown", "billboard_box", "water_tank_box"]

# s1 panels
PANEL_THICK = 0.4
PANEL_BELOW_STREET = 1.0
PANEL_MAX_W = 60.0
MIN_TIER_H = 6.0              # tier roof above the street for the tier to be wrapped (panel top above street p1)
# s2 boxes
BOX_FILL = 0.85
BOX_MAX_LONG = 55.0           # street-standing box footprint p95
BOX_MAX_SHORT = 28.0
ROOF_FRAC = 0.8               # share of the tier boundary standing on a roof for a rooftop structure
ROOF_BOX_MAX_LONG = 41.0      # elevated box footprint p95
ROOF_BOX_MIN_H = 2.0
ROOF_BOX_MAX_H = 37.0         # elevated box height p75
ROOF_BOX_FILL = 0.7           # footprint fill of the rectangle (small footprints lose fill to the 1 m raster)
ROOF_MIN_ABOVE_STREET = 4.0
# s3 points
TREE_MIN_H = 12.0
TREE_SPACING = 7.0            # marked-tree nearest neighbour p10
TREE_WIDE = 8.0
TREE_TOP_GAP_4 = 3.49
TREE_TOP_GAP_1 = 2.69
TREE_OFF = 0.44               # horizontal offset / half crown width
TREE_STAGGER = 2.0            # cube heights alternate +- this (within-tree spread p50 3.9 m)
TREE_CUBE = 1.0
TREE_FLAGS0_H = 15.0          # trees at least this tall get flags 0 (large park trees), smaller ones flags 16
TREE_RX = re.compile(r"(^|_)(tree|palm|cedar|pine|oak|maple|cypress|birch|olive|jacada|redwood|eucalyptus|sycamore|willow|lficus)", re.I)
MAST_RX = re.compile(r"radiomast|antenna|aerial|mast", re.I)
MAST_CUBE = 2.0
MAST_TOP_GAP = 1.16
# s7 Queens/Brooklyn tree markup per tree-height band (lower bound m): boxes per tree, box size x/y/z (p50; local Z
# radial), crown centre height / tree height, horizontal offset / half crown width (all p50 of the band)
TREE_CROWN = [(30.0, 8, (4.0, 2.0, 5.65), 0.64, 0.65), (20.0, 4, (3.5, 2.0, 4.68), 0.73, 0.58),
              (16.0, 2, (2.72, 1.9, 3.16), 0.76, 0.46), (TREE_MIN_H, 2, (2.0, 1.44, 2.0), 0.76, 0.44)]
TREE_CROWN_STAGGER = 0.1      # box heights alternate +- this x tree height (centre height p10 / p90 0.52 / 0.93)
CELL = 128.0                  # MSM2 tile
LOWRISE_COVER = 0.10
LOWRISE_P90 = 20.0
GROUND_MATERIALS = ("GRASS", "DIRT", "GRAVEL", "ROCK", "SAND", "SOIL", "MUD", "CLAY", "SNOW", "MARSH", "LEAVES", "TWIGS",
                    "WOODCHIPS", "BUSHES", "STONE", "HAY")
BILLBOARD_RX = re.compile(r"^prop_billboard", re.I)
BILLBOARD_H = 7.3             # MSM2 12 m board box 0.7 x 7.3 x 12 m
BILLBOARD_ABOVE = 0.18        # box top above the board top
WATER_RX = re.compile(r"water_?tower|water_?tank", re.I)
WATER_MIN_H = 5.0             # smallest marked MSM2 water-tower piece (jp_water_tower_top 5.5 m)
WATER_W = 3.2 / 4.5           # MSM2 wooden tower: 3.2 x 3.6 x 3.2 m box on a 10.5 x 4.5 m tower, centre 3.72 m below the top
WATER_H = 3.6 / 10.5
WATER_BELOW_TOP = 3.72 / 10.5
FLAG_RX = re.compile(r"^prop_flag", re.I)
FLAG_SIZE = 0.5
FLAG_ABOVE = 0.22
# s4 decks
DECK_THICK = 3.0
DECK_PIECE_AREA = 150.0
DECK_MIN_CLEAR = 1.5
DECK_LIGHT = 0.95
DECK_LIGHT_BELOW_TOP = 0.2


def volume(center, x_axis, half, flags, label, src):
    x = np.asarray(x_axis, np.float64)
    x = x / np.linalg.norm(x)
    m = np.eye(4)
    m[0, :3], m[1, :3], m[2, :3], m[3, :3] = x, UP, np.cross(x, UP), center
    half = np.asarray(half, np.float64)
    return {"transform": m, "half_extents": half, "center": np.asarray(center, np.float64),
            "radius": float(np.linalg.norm(half)), "flags": flags, "label": label, "source": src}


def panel(center, n, half, src, flags=2, label="facade_panel"):
    """Panel with local Z = outward normal n (xy)."""
    n3 = np.array([n[0], n[1], 0.0])
    return volume(center, np.cross(UP, n3), half, flags, label, src)


# ---------------------------------------------------------------------------------------------------------------
def tier_volumes(T):
    out, kinds = [], {"panels_tiers": 0, "roof_stage_tiers": 0, "tier_box": 0, "roof_box": 0, "skipped_low": 0,
                      "skipped_roof_clutter": 0}
    runs_by_tier = {}
    for pc in T["pieces"]:
        runs_by_tier.setdefault(pc["tier"], []).append(pc)
    for t in T["tiers"]:
        h = t["top"] - t["ground"]
        long, short = 2 * t["rect_half"][0], 2 * t["rect_half"][1]
        above = t["top"] - t["support"]
        c2 = t["rect_center"]
        on_roof = t["roof_frac"] >= ROOF_FRAC and t["support"] - t["ground"] >= ROOF_MIN_ABOVE_STREET
        if h < MIN_TIER_H:
            kinds["skipped_low"] += 1
            continue
        if on_roof and above < ROOF_BOX_MIN_H:
            kinds["skipped_roof_clutter"] += 1
            continue
        if on_roof and long <= ROOF_BOX_MAX_LONG and above <= ROOF_BOX_MAX_H:
            if t["fill"] >= ROOF_BOX_FILL:
                out.append(volume([*c2, 0.5 * (t["support"] + t["top"])], [*t["rect_u"], 0.0],
                                  [t["rect_half"][0], above / 2, t["rect_half"][1]], 0, "roof_box", {"tier": t["id"]}))
                kinds["roof_box"] += 1
                continue
        roof_stage = on_roof and above <= ROOF_BOX_MAX_H
        if roof_stage and above < MIN_TIER_H:
            kinds["skipped_roof_clutter"] += 1
            continue
        if not roof_stage and t["fill"] >= BOX_FILL and long <= BOX_MAX_LONG and short <= BOX_MAX_SHORT and t["facade_frac"] > 0:
            out.append(volume([*c2, 0.5 * (t["ground"] + t["top"])], [*t["rect_u"], 0.0],
                              [t["rect_half"][0], h / 2, t["rect_half"][1]], 0, "tier_box", {"tier": t["id"]}))
            kinds["tier_box"] += 1
            continue
        rs = runs_by_tier.get(t["id"], [])
        kinds["panels_tiers"] += bool(rs)
        kinds["roof_stage_tiers"] += bool(rs) and roof_stage
        for pc in rs:
            base = t["support"] if roof_stage else pc["ground"]
            bottom = base - PANEL_BELOW_STREET
            top = pc["top"]
            if top - base < MIN_TIER_H:
                continue
            w = float(np.linalg.norm(pc["b"] - pc["a"]))
            k = int(np.ceil(w / PANEL_MAX_W))
            for j in range(k):
                wall = pc["a"] + (pc["b"] - pc["a"]) * (j + 0.5) / k
                c = np.array([*(wall - pc["n"] * PANEL_THICK / 2), (top + bottom) / 2])
                out.append(panel(c, pc["n"], [w / k / 2, (top - bottom) / 2, PANEL_THICK / 2],
                                 {"tier": t["id"], "setback": bool(pc["outside"] - pc["ground"] > 2.0)}))
    return out, kinds


# ---------------------------------------------------------------------------------------------------------------
def quat_rotate(q, v):
    x, y, z, w = q
    u = np.array([x, y, z])
    return 2 * np.dot(u, v) * u + (w * w - np.dot(u, u)) * v + 2 * w * np.cross(u, v)


def in_region(p, region):
    x0, x1, y0, y1 = region
    return x0 <= p[0] <= x1 and y0 <= p[1] <= y1


def tree_points(entities, region, lowrise):
    """Trees >= TREE_MIN_H, tallest first, TREE_SPACING apart: Queens/Brooklyn markup (tree_crown) where
    lowrise(xy), else Midtown's (tree_point)."""
    trees = []
    for i, e in enumerate(entities):
        if e["scripted"] or e["map_group"] or not TREE_RX.search(e["name"]):
            continue
        sxy, sz = e["scale_xy_z"]
        lo, hi = np.array(e["bb_min"]), np.array(e["bb_max"])
        h = (hi[2] - lo[2]) * sz
        w = max(hi[0] - lo[0], hi[1] - lo[1]) * sxy
        p = np.array(e["position"])
        if h < TREE_MIN_H or not in_region(p, region):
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
        if lowrise(xy):
            out += tree_crown(h, w, xy, top, yaw, i)
            continue
        flags = 0 if h >= TREE_FLAGS0_H else 16
        if w >= TREE_WIDE:
            zc = top - TREE_TOP_GAP_4
            for k in range(4):
                a = yaw + np.pi / 4 + k * np.pi / 2
                p = np.array([xy[0] + TREE_OFF * w / 2 * np.cos(a), xy[1] + TREE_OFF * w / 2 * np.sin(a),
                              zc + (TREE_STAGGER if k % 2 else -TREE_STAGGER)])
                out.append(volume(p, ex, [TREE_CUBE / 2] * 3, flags, "tree_point", {"entity": i}))
        else:
            out.append(volume(np.array([*xy, top - TREE_TOP_GAP_1]), ex, [TREE_CUBE / 2] * 3, flags, "tree_point", {"entity": i}))
    return out, len(trees), len(chosen)


def tree_crown(h, w, xy, top, yaw, i):
    n, size, zc, off = next((n, size, zc, off) for lo, n, size, zc, off in TREE_CROWN if h >= lo)
    out = []
    for k in range(n):
        a = yaw + np.pi / 4 + k * 2 * np.pi / n
        radial = np.array([np.cos(a), np.sin(a), 0.0])
        c = np.array([*(xy + off * w / 2 * radial[:2]), top - h + h * (zc + (TREE_CROWN_STAGGER if k % 2 else -TREE_CROWN_STAGGER))])
        out.append(volume(c, np.cross(UP, radial), np.array(size) / 2, 17, "tree_crown", {"entity": i}))
    return out


def lowrise_cells(T, col, hm):
    """lowrise(xy): the CELL square on the world grid holding xy has building tiers over >= LOWRISE_COVER of its
    heightmap cells, with a p90 tier height (tier top minus its street, per heightmap cell) <= LOWRISE_P90. A building
    tier is one whose top is mostly not ground or road (MSM2's buildings were the non-vegetation models above its
    street; GTA's terrain is collision like its buildings, and the ground estimate leaves hills and plateaus as tiers)."""
    xs, ys, lab = T["xs"], T["ys"], T["lab"]
    mats = np.array(col.index["materials"])
    ground_top = np.array([m in tr.ROAD or m.startswith(GROUND_MATERIALS) for m in mats])
    top_ground = ground_top[col.tri_material[np.maximum(hm["tri"], 0)]] & (hm["tri"] >= 0)
    height = np.zeros(lab.max() + 1)
    for t in T["tiers"]:
        height[t["id"]] = t["top"] - t["ground"]
    terrain = ndimage.mean(top_ground, lab, np.arange(lab.max() + 1)) > 0.5
    lab = np.where(terrain[lab], 0, lab)
    cx, cy = np.floor(xs / CELL).astype(int), np.floor(ys / CELL).astype(int)
    ok = np.isfinite(T["H"])
    low = set()
    for gy in np.unique(cy):
        for gx in np.unique(cx):
            sl = (slice(*np.nonzero(cy == gy)[0][[0, -1]] + [0, 1]), slice(*np.nonzero(cx == gx)[0][[0, -1]] + [0, 1]))
            b = lab[sl][ok[sl] & (lab[sl] > 0)]
            if len(b) >= LOWRISE_COVER * ok[sl].sum() > 0 and np.percentile(height[b], 90) <= LOWRISE_P90:
                low.add((int(gx), int(gy)))
    return lambda p: (int(np.floor(p[0] / CELL)), int(np.floor(p[1] / CELL))) in low


def entity_box(e):
    """World AABB of an entity's archetype box (scaled, rotated), and its horizontal long axis and the two sizes."""
    lo, hi = np.array(e["bb_min"]), np.array(e["bb_max"])
    sxy, sz = e["scale_xy_z"]
    c = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]) * [sxy, sxy, sz]
    w = np.array([quat_rotate(e["rotation_xyzw"], p) for p in c]) + e["position"]
    ax = quat_rotate(e["rotation_xyzw"], np.array([1.0, 0, 0]))
    dx, dy = (hi[0] - lo[0]) * sxy, (hi[1] - lo[1]) * sxy
    if dy > dx:
        ax, dx, dy = quat_rotate(e["rotation_xyzw"], np.array([0, 1.0, 0])), dy, dx
    return w.min(0), w.max(0), np.array([ax[0], ax[1], 0.0]), dx, dy


def inside_any(p, boxes):
    return any(np.all(np.abs((p - b["center"]) @ b["transform"][:3, :3].T) <= b["half_extents"]) for b in boxes)


def billboard_boxes(entities, region, boxes):
    out = []
    for i, e in enumerate(entities):
        if e["scripted"] or e["map_group"] or not BILLBOARD_RX.search(e["name"]) or not in_region(e["position"], region):
            continue
        lo, hi, ax, length, depth = entity_box(e)
        top = hi[2] + BILLBOARD_ABOVE
        c = np.array([*(lo[:2] + hi[:2]) / 2, top - BILLBOARD_H / 2])
        if inside_any(np.array([*c[:2], hi[2] - 1.0]), boxes):
            continue
        out.append(volume(c, ax, [length / 2, BILLBOARD_H / 2, depth / 2], 0, "billboard_box", {"entity": i}))
    return out


def water_tank_boxes(entities, region, boxes):
    out = []
    for i, e in enumerate(entities):
        if e["scripted"] or e["map_group"] or not WATER_RX.search(e["name"]) or not in_region(e["position"], region):
            continue
        lo, hi, ax, length, depth = entity_box(e)
        h = hi[2] - lo[2]
        if h < WATER_MIN_H:
            continue
        c = np.array([*(lo[:2] + hi[:2]) / 2, hi[2] - WATER_BELOW_TOP * h])
        if inside_any(c, boxes):
            continue
        out.append(volume(c, ax, [WATER_W * length / 2, WATER_H * h / 2, WATER_W * depth / 2], 0, "water_tank_box", {"entity": i}))
    return out


def mast_points(records, T, region):
    """Masts and antennas (placed props with collision) standing on a roof: base more than ROOF_MIN_ABOVE_STREET
    above the ground estimate. Cube on the collision bounding box axis, MAST_TOP_GAP below its top."""
    out = []
    xs, ys, ground = T["xs"], T["ys"], T["ground"]
    for r in records:
        if r["kind"] != "entity" or r["scripted"] or r["map_group"] or not MAST_RX.search(r["name"]):
            continue
        lo, hi = np.array(r["bbox_min"]), np.array(r["bbox_max"])
        xy = (lo[:2] + hi[:2]) / 2
        if not in_region(xy, region) or lo[2] - tr.sample(ground, xs, ys, xy) < ROOF_MIN_ABOVE_STREET:
            continue
        out.append(volume([*xy, hi[2] - MAST_TOP_GAP], [1.0, 0, 0], [MAST_CUBE / 2] * 3, 0, "mast_point", {"record": r["id"]}))
    return out


def flag_points(entities, region):
    out = []
    for i, e in enumerate(entities):
        if e["scripted"] or e["map_group"] or not FLAG_RX.search(e["name"]) or not in_region(e["position"], region):
            continue
        top = e["position"][2] + e["bb_max"][2] * e["scale_xy_z"][1]
        fwd = quat_rotate(e["rotation_xyzw"], np.array([0.0, 1.0, 0.0]))[:2]
        fwd = fwd / np.linalg.norm(fwd)
        c = np.array([e["position"][0], e["position"][1], top + FLAG_ABOVE])
        out.append(panel(c, fwd, [FLAG_SIZE / 2] * 3, {"entity": i}, flags=2, label="flag_point"))
    return out


# ---------------------------------------------------------------------------------------------------------------
def deck_slabs(T):
    """Bottom-face slabs over elevated road decks: each connected deck is cut into compact pieces of about
    DECK_PIECE_AREA (k-means on cell centres); each piece is its minimum rotated rectangle, top on the road surface,
    DECK_THICK thick (bottom kept DECK_MIN_CLEAR above the ground below)."""
    xs, ys, H = T["xs"], T["ys"], T["H"]
    out = []
    lab, _ = ndimage.label(T["deck"], np.ones((3, 3), bool))
    for li, sl in enumerate(ndimage.find_objects(lab), start=1):
        iy, ix = np.nonzero(lab[sl] == li)
        iy, ix = iy + sl[0].start, ix + sl[1].start
        pts = np.stack([xs[ix], ys[iy]], 1)
        k = max(1, int(round(len(pts) / DECK_PIECE_AREA)))
        if k == 1:
            part = np.zeros(len(pts), int)
        else:
            _, part = kmeans2(pts, k, seed=np.random.default_rng(li), minit="++")
        for j in range(k):
            m = part == j
            if m.sum() < 8:
                continue
            p = pts[m]
            corners = np.concatenate([p + [dx, dy] for dx in (-0.5, 0.5) for dy in (-0.5, 0.5)])
            rect = np.array(MultiPoint(corners).minimum_rotated_rectangle.exterior.coords)[:4]
            e1, e2 = rect[1] - rect[0], rect[2] - rect[1]
            if np.linalg.norm(e1) < np.linalg.norm(e2):
                e1, e2 = e2, e1
            zt = float(np.nanmedian(H[iy[m], ix[m]]))
            zg = float(np.nanmedian(T["slab_ground"][iy[m], ix[m]]))
            zb = max(zt - DECK_THICK, zg + DECK_MIN_CLEAR)
            if zt - zb < 0.3:
                continue
            c = np.array([*rect.mean(0), 0.5 * (zt + zb)])
            out.append(volume(c, [*e1, 0.0], [np.linalg.norm(e1) / 2, (zt - zb) / 2, np.linalg.norm(e2) / 2], 1,
                              "deck_slab", {"deck": li}))
    return out


def deck_lights(entities, T, region):
    xs, ys = T["xs"], T["ys"]
    out = []
    grown = ndimage.binary_dilation(T["deck"], iterations=2)
    for i, e in enumerate(entities):
        if e["scripted"] or e["map_group"] or not e["name"].startswith("prop_streetlight"):
            continue
        p = np.array(e["position"])
        if not in_region(p, region):
            continue
        ix, iy = int(round(p[0] - xs[0])), int(round(p[1] - ys[0]))
        if not (0 <= iy < grown.shape[0] and 0 <= ix < grown.shape[1] and grown[iy, ix]):
            continue
        top = p[2] + e["bb_max"][2] * e["scale_xy_z"][1]
        out.append(volume([p[0], p[1], top - DECK_LIGHT_BELOW_TOP], [1.0, 0, 0], [DECK_LIGHT / 2] * 3, 1, "deck_light", {"entity": i}))
    return out


# ---------------------------------------------------------------------------------------------------------------
def generate():
    col, hm, sc = tr.load_inputs()
    region = col.index["region_xy"]
    T = tr.extract(col, sc, hm)
    entities = json.loads((gc.COLLISION_DIR / "entities.json").read_text())
    vols, kinds = tier_volumes(T)
    tp, ntrees, nchosen = tree_points(entities, region, lowrise_cells(T, col, hm))
    boxes = [v for v in vols if v["label"] in ("tier_box", "roof_box")]
    vols += tp + mast_points(col.records, T, region) + flag_points(entities, region) + deck_slabs(T) + deck_lights(entities, T, region)
    vols += billboard_boxes(entities, region, boxes) + water_tank_boxes(entities, region, boxes)
    vols = [v for v in vols if in_region(v["center"], region)]
    info = {"tiers": len(T["tiers"]), "facade_runs": len(T["pieces"]), **kinds, "trees_considered": ntrees,
            "trees_chosen": nchosen, "deck_cells": int(T["deck"].sum()), "canopy_cells_skipped": int(T["canopy"].sum())}
    return vols, T, info


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    vols, T, info = generate()
    arrays = dict(
        transform=np.array([v["transform"] for v in vols], np.float32).reshape(-1, 4, 4),
        half_extents=np.array([v["half_extents"] for v in vols], np.float32).reshape(-1, 3),
        center=np.array([v["center"] for v in vols], np.float32).reshape(-1, 3),
        radius=np.array([v["radius"] for v in vols], np.float32),
        u0=np.ones(len(vols), np.uint32),
        flags=np.array([v["flags"] for v in vols], np.uint32),
        label=np.array([LABELS.index(v["label"]) for v in vols], np.uint8),
        label_names=np.array(LABELS),
    )
    np.savez_compressed(OUT / "gta_swing_volumes_v1.npz", **arrays)
    if sys.argv[1:] == ["npz"]:  # a whole-map tile (run_world.sh): merge_world.py writes the runtime file
        return
    runtime.write(OUT / "gta_swing_volumes_v1.tsvol", arrays["transform"], arrays["half_extents"], arrays["flags"], arrays["label"])
    check = runtime.validate(OUT / "gta_swing_volumes_v1.tsvol", OUT / "gta_swing_volumes_v1.npz")
    stats = {"total": len(vols), **{k: int((arrays["label"] == i).sum()) for i, k in enumerate(LABELS)},
             "flags": {str(int(f)): int((arrays["flags"] == f).sum()) for f in np.unique(arrays["flags"])},
             **info, "tsvol": check}
    (OUT / "gta_swing_volumes_v1_stats.json").write_text(json.dumps(stats, indent=1))
    print(json.dumps(stats, indent=1))


if __name__ == "__main__":
    main()

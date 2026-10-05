"""Loader for data/gta/collision (written by volumes/cwextract). See volumes/README.md for the format."""
import json
import os
from dataclasses import dataclass
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parent.parent
# The pipeline's data directory: data/gta, or one tile's directory of the whole-map run (run_world.sh).
DATA = Path(os.environ.get("TS_GTA_DATA", REPO / "data" / "gta"))
COLLISION_DIR = DATA / "collision"

MAP_MOVER = 1 << 2
FOLIAGE = 1 << 19

LANDMARKS = {
    "Maze Bank Tower": (-75.0, -818.0),
    "FIB building": (136.0, -749.0),
    "IAA building": (110.0, -620.0),
    "Mile High Club": (-150.0, -950.0),
}


@dataclass
class Collision:
    vertices: np.ndarray        # (V,3) float32 world space
    triangles: np.ndarray       # (T,3) int32
    tri_record: np.ndarray      # (T,) int32 -> index["records"]
    tri_material: np.ndarray    # (T,) uint8 -> index["materials"]
    tri_material_flags: np.ndarray
    tri_type_flags: np.ndarray  # (T,) uint32 GTA ArchetypeFlags of the composite child (0 = not in a composite)
    tri_include_flags: np.ndarray
    tri_prim: np.ndarray        # (T,) uint8 -> index["prim_kinds"]
    prim_kind: np.ndarray       # (P,) analytic round primitives (sphere/capsule/cylinder/disc), world space
    prim_a: np.ndarray          # (P,3) axis endpoint a
    prim_b: np.ndarray          # (P,3) axis endpoint b (== a for spheres)
    prim_radius: np.ndarray
    prim_material: np.ndarray
    prim_type_flags: np.ndarray
    prim_record: np.ndarray
    index: dict

    @property
    def records(self):
        return self.index["records"]

    def record_mask(self):
        """Per-record bool: part of the default world state (not an IPL map-group ybn, not in a scripted ymap)."""
        return np.array([r.get("map_group") is None and r.get("scripted") is None for r in self.records])

    def default_mask(self):
        """Per-triangle bool: default world state, solid (no foliage-only geometry)."""
        rec_ok = self.record_mask()[self.tri_record]
        solid = (self.tri_type_flags & FOLIAGE) == 0
        return rec_ok & solid

    def subset(self, tri_mask):
        tris = self.triangles[tri_mask]
        used, inv = np.unique(tris, return_inverse=True)
        return self.vertices[used], inv.reshape(-1, 3).astype(np.int32), np.nonzero(tri_mask)[0]


def load(path=COLLISION_DIR):
    path = Path(path)
    z = np.load(path / "collision.npz")
    index = json.loads((path / "index.json").read_text())
    return Collision(index=index, **{k: z[k] for k in z.files})

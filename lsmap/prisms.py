"""A building's collision mesh as vertical tiers of convex prisms: horizontal slices every SLICE m, the convex hull of
each slice's outline simplified to SIMPLIFY m, consecutive slices with the same outline (within SAME m) merged.
Coordinates: MSM2 (Y up)."""
import numpy as np
from scipy.spatial import ConvexHull

SLICE = 1.0
SIMPLIFY = 0.6
SAME = 0.75


def slice_points(tri, y):
    d = tri[:, :, 1] - y
    pts = []
    for a, b in ((0, 1), (1, 2), (2, 0)):
        m = (d[:, a] < 0) != (d[:, b] < 0)
        s = d[m, a] / (d[m, a] - d[m, b])
        pts.append(tri[m, a][:, [0, 2]] + s[:, None] * (tri[m, b][:, [0, 2]] - tri[m, a][:, [0, 2]]))
    return np.concatenate(pts)


def simplify_ring(p, tol):
    """Drop hull vertices whose removal moves the outline less than tol (repeated until none)."""
    p = list(p)
    changed = True
    while changed and len(p) > 3:
        changed = False
        for i in range(len(p)):
            a, b, c = np.array(p[i - 1]), np.array(p[i]), np.array(p[(i + 1) % len(p)])
            ac = c - a
            dist = abs(ac[0] * (b - a)[1] - ac[1] * (b - a)[0]) / max(np.linalg.norm(ac), 1e-9)
            if dist < tol:
                del p[i]
                changed = True
                break
    return np.array(p)


def hull_ring(pts):
    h = ConvexHull(pts)
    ring = pts[h.vertices]  # counter-clockwise in (x, z)
    return simplify_ring(ring, SIMPLIFY)


def ring_distance(a, b):
    """Symmetric max distance from the vertices of one ring to the outline of the other."""
    def to_outline(p, ring):
        best = np.inf
        for i in range(len(ring)):
            u, v = ring[i], ring[(i + 1) % len(ring)]
            t = np.clip(np.dot(p - u, v - u) / max(np.dot(v - u, v - u), 1e-12), 0, 1)
            best = min(best, np.linalg.norm(p - (u + t * (v - u))))
        return best
    return max(max(to_outline(p, b) for p in a), max(to_outline(p, a) for p in b))


def tiers(tri, y0, y1, min_width=3.0):
    """[(y_bottom, y_top, ring (n,2) in (x, z), counter-clockwise)] from y0 to y1."""
    out = []
    for y in np.arange(y0 + SLICE / 2, y1, SLICE):
        p = slice_points(tri, y)
        if len(p) < 3:
            continue
        ring = hull_ring(p)
        if min(np.ptp(ring, axis=0)) < min_width:
            continue
        if out and abs(out[-1][1] - (y - SLICE / 2)) < 1e-6 and ring_distance(out[-1][2], ring) < SAME:
            out[-1][1] = y + SLICE / 2
        else:
            out.append([y - SLICE / 2, y + SLICE / 2, ring])
    return [tuple(t) for t in out]


def edge_frames(ring):
    """Per outline edge: midpoint (x, z), unit direction, outward normal, length (ring counter-clockwise in x, z)."""
    out = []
    area = 0.5 * np.sum(ring[:, 0] * np.roll(ring[:, 1], -1) - np.roll(ring[:, 0], -1) * ring[:, 1])
    for i in range(len(ring)):
        a, b = ring[i], ring[(i + 1) % len(ring)]
        d = b - a
        L = np.linalg.norm(d)
        d = d / L
        n = np.array([d[1], -d[0]]) if area > 0 else np.array([-d[1], d[0]])
        out.append(((a + b) / 2, d, n, L))
    return out


def inradius(ring):
    c = ring.mean(0)
    return min(abs(np.dot(c - m, n)) for m, d, n, L in edge_frames(ring))

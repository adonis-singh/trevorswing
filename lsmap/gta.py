"""GTA V side: one map entity's drawable (render geometry, materials, textures) from the engine cache (tsimport output,
docs/engine/CACHE_FORMAT.md) and its static collision triangles from data/gta/collision (volumes/cwextract)."""
import sys
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / 'engine' / 'tools'))
sys.path.insert(0, str(REPO / 'volumes'))
import tsc  # noqa: E402

# VkFormat -> (DXGI UNORM, DXGI SRGB, bytes per 4x4 block)
VK_BC = {133: (71, 72, 8), 131: (71, 72, 8), 137: (77, 78, 16), 141: (83, 83, 16), 145: (98, 99, 16)}


class Texture:
    def __init__(self, name, vk, width, height, mips, data):
        self.name, self.vk, self.width, self.height, self.mips, self.data = name, vk, width, height, mips, data

    def mip_sizes(self):
        _, _, block = VK_BC[self.vk]
        out = []
        w, h = self.width, self.height
        for _ in range(self.mips):
            out.append(max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * block)
            w, h = max(1, w // 2), max(1, h // 2)
        return out


class Geom:
    def __init__(self, pos, nrm, tan, tsign, uv, idx, shader, textures):
        self.pos, self.nrm, self.tan, self.tsign, self.uv, self.idx = pos, nrm, tan, tsign, uv, idx
        self.shader, self.textures = shader, textures  # textures: {'diffuse'|'bump'|'spec': Texture}


def entity_matrix(e):
    """GTA's placement of an upright entity (engine/src/core/world.cpp entityMatrix): rows = local axes, pos."""
    x, y, z, w = (float(v) for v in e['rot'])
    assert abs(x) <= 0.05 and abs(y) <= 0.05, 'only upright entities'
    cs, sn = 1.0, 0.0
    if w != 1.0:
        hd = np.arccos(w) * (2.0 if z < 0 else -2.0)
        cs, sn = np.cos(hd), np.sin(hd)
    rows = np.array([[cs, sn, 0], [-sn, cs, 0], [0, 0, 1.0]])
    return rows, np.array(e['pos'], np.float64)


def load_entity(archetype_name, near_xy):
    w = tsc.load('world')
    arch = w['archetypes']
    ents = w['entities']
    ai = next(i for i, a in enumerate(arch) if w.s(a['name']) == archetype_name)
    cand = np.where(ents['archetype'] == ai)[0]
    ei = min(cand, key=lambda i: np.hypot(*(ents[i]['pos'][:2] - np.array(near_xy))))
    return ents[ei], arch[ai], int(arch[ai]['drawable'])


def load_drawable(di):
    d = tsc.load('drawables')
    t = tsc.load('textures')
    dr, models, geoms, mats, params, values = d['drawables'], d['models'], d['geoms'], d['materials'], d['params'], d['values']
    verts, inds = d['vertices'], d['indices']
    tex, texdata = t['textures'], t['texdata']
    x = dr[di]
    out = []
    cache = {}

    def texture(ti):
        if ti in cache:
            return cache[ti]
        r = tex[ti]
        assert int(r['vkFormat']) in VK_BC, (t.s(r['name']), int(r['vkFormat']))
        tx = Texture(t.s(r['name']), int(r['vkFormat']), int(r['width']), int(r['height']), int(r['mips']),
                     bytes(texdata[int(r['offset']):int(r['offset']) + int(r['size'])]))
        cache[ti] = tx
        return tx

    for mi in range(x['modelStart'][0], x['modelStart'][0] + x['modelCount'][0]):
        m = models[mi]
        xf = m['xform'].reshape(3, 4).astype(np.float64)
        assert np.allclose(xf[:, :3], np.eye(3)) and np.allclose(xf[:, 3], 0), 'model transform not identity'
        for gi in range(m['geomStart'], m['geomStart'] + m['geomCount']):
            g = geoms[gi]
            mt = mats[g['material']]
            v = verts[g['vertexStart']:g['vertexStart'] + g['vertexCount']]
            idx = inds[g['indexStart']:g['indexStart'] + g['indexCount']]['i'].astype(np.int64)
            texs = {}
            for pi in range(mt['paramStart'], mt['paramStart'] + mt['paramCount']):
                p = params[pi]
                if p['type'] != 0 or int(p['texture']) >= len(tex):
                    continue
                key = {'diffusesampler': 'diffuse', 'bumpsampler': 'bump', 'specsampler': 'spec'}.get(d.s(p['name']))
                if key:
                    texs[key] = texture(int(p['texture']))
            nrm = v['nrm'][:, :3].astype(np.float64) / 32767.0
            tan = v['tan'][:, :3].astype(np.float64) / 127.0
            out.append(Geom(v['pos'].astype(np.float64), nrm, tan, np.where(v['tan'][:, 3] < 0, -1.0, 1.0),
                            v['uv0'].astype(np.float64), idx, d.s(mt['shaderName']), texs))
    return out


def collision_triangles(records_prefix, centre_xy, half, zmin):
    import gta_collision
    c = gta_collision.load(REPO / 'data' / 'gta' / 'collision')
    m = c.default_mask()
    names = np.array([r['name'] for r in c.index['records']])
    keep = m & np.char.startswith(names[c.tri_record], records_prefix)
    tri = c.vertices[c.triangles[keep]].astype(np.float64)
    cen = tri.mean(1)
    sel = (np.abs(cen[:, 0] - centre_xy[0]) < half) & (np.abs(cen[:, 1] - centre_xy[1]) < half) & (tri[:, :, 2].max(1) > zmin)
    return tri[sel]

"""Los Santos -> MSM2 converter, feasibility test: GTA V's Maze Bank Tower as new world content in MSM2's Manhattan.

  build.py install     write the assets and install them (lsmap/install.py; the shipped toc is kept and restored)
  build.py remove      put the shipped toc back and delete the mod archive
  build.py report      print what would be built (counts, placement), install nothing

Reads GTA's files through the engine cache (data/engine/cache, tsimport) and data/gta/collision (volumes/cwextract);
writes into a hard-linked copy of the install only (install.py). Placement: the tower replaces a Midtown construction
lot 25 m north of the peter_tower / midtown saves' spawn perch, hosted by tile_m24's ground zone: the lot's model
instances, their collision, swing volumes and ledge paths are moved out or dropped (docs/msm2-world-format.md).
"""
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / 'assets'))
from msm2lib import core  # noqa: E402
from msm2lib.zone import SWING_VOLUME_DTYPE, INNER_SWING_VOLUMES, INNER_LEDGE_PATHS  # noqa: E402
import collision  # noqa: E402
import gta  # noqa: E402
import install  # noqa: E402
import material  # noqa: E402
import model  # noqa: E402
import texture  # noqa: E402
import prisms  # noqa: E402
import zone  # noqa: E402

sys.path.insert(0, str(HERE.parent / 'volumes'))
import lpformat  # noqa: E402

ARCHETYPE, NEAR = 'dt1_11_dt1_tower', (-75.0, -818.0)
COLLISION_PREFIX = 'hei_dt1_11_'
HOST_ZONE = 'levels\\i20_city\\openarea\\open_world\\tile_m24\\tile_m24_ground.zone'
HOST_ART = 'tile_m24_art'  # the host tile's own ground / street models stay
PLACE = np.array([208.0, 0.6, -80.0])  # MSM2 world position of the tower base centre (street level is y ~ 1)
CLEAR_MARGIN = 4.0  # m around the tower footprint whose existing instances are removed
AWAY = -2000.0  # y offset that takes removed instances (render records, collision instances) out of the world
OUT = 'lsmap\\maze_bank'
SURFACE = 0x6BF  # building-wall query flags (kWallRun | kWallCrawl | ...), as MSM2's facades
GLOSS, FLAT_N = f'{OUT}\\gloss_mid_g.texture', f'{OUT}\\flat_n.texture'
SHAFT_FACADE_MAX = 100.0  # m, facade swing panels are split to at most this height


def gta_axes(v):
    """GTA (x east, y north, z up) -> MSM2 (x east, y up, z south); a proper rotation."""
    return np.stack([v[..., 0], v[..., 2], -v[..., 1]], -1)


def main(cmd):
    ent, arch, di = gta.load_entity(ARCHETYPE, NEAR)
    rows, epos = gta.entity_matrix(ent)
    geoms = gta.load_drawable(di)
    base_local_y = float(arch['bbMin'][2])  # archetype z of the tower's base
    T = PLACE - np.array([0.0, base_local_y, 0.0])  # instance translation (model space = archetype space in MSM2 axes)

    def world_to_msm2(g):
        return gta_axes((g - epos) @ rows.T) + T

    # --- render model, materials, textures
    assets, metas = {}, {}

    def put_texture(path, blob_meta):
        blob, meta = blob_meta
        assets[core.crc64_path(path)] = blob
        metas[core.crc64_path(path)] = meta

    put_texture(GLOSS, texture.build(4, 4, 71, 1, texture.solid_bc1(0x4A69), 'gloss'))  # grey ~0.3
    put_texture(FLAT_N, texture.build(4, 4, 83, 1, texture.solid_bc5(128, 128), 'normal'))
    tex_paths = {}

    def gta_texture(tx, kind):
        key = (tx.name, kind)
        if key in tex_paths:
            return tex_paths[key]
        unorm, srgb, _ = gta.VK_BC[tx.vk]
        sizes = tx.mip_sizes()
        keep = [i for i in range(tx.mips) if (tx.width >> i) >= 4 and (tx.height >> i) >= 4]
        data = tx.data[:sum(sizes[:len(keep)])]
        path = f'{OUT}\\{tx.name.lower()}{"_c" if kind == "colour" else "_n"}.texture'
        put_texture(path, texture.build(tx.width, tx.height, srgb if kind == 'colour' else unorm, len(keep), data, kind))
        tex_paths[key] = path
        return path

    meshes, materials, mat_index = [], [], {}
    skipped = []
    for g in geoms:
        if 'diffuse' not in g.textures or g.shader.startswith(('emissive', 'decal')) or 'alpha' in g.shader:
            skipped.append(g.shader)
            continue
        cpath = gta_texture(g.textures['diffuse'], 'colour')
        npath = gta_texture(g.textures['bump'], 'normal') if 'bump' in g.textures else FLAT_N
        mkey = (cpath, npath)
        if mkey not in mat_index:
            name = f'ls_{Path(cpath).stem}'
            mpath = f'{OUT}\\{name}.material'
            assets[core.crc64_path(mpath)] = material.build({'gloss': GLOSS, 'normal': npath, 'colour': cpath})
            mat_index[mkey] = len(materials)
            materials.append((mpath, name))
        pos = gta_axes(g.pos)
        nrm = gta_axes(g.nrm)
        nrm /= np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-12
        tan = gta_axes(g.tan)
        idx = g.idx.reshape(-1, 3)
        p = pos[idx]
        fn = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        agree = np.sum(fn * nrm[idx].mean(1), 1)
        if np.mean(agree < 0) > 0.5:  # GTA's winding is the other way round: flip to MSM2's counter-clockwise
            idx = idx[:, [0, 2, 1]]
        meshes.append(model.Mesh(pos, nrm, tan, g.tsign, g.uv, idx.reshape(-1), mat_index[mkey]))
    model_path = f'{OUT}\\maze_bank_tower.model'
    model_id = core.crc64_path(model_path)
    assets[model_id] = model.build(meshes, materials)
    allpos = np.concatenate([m.pos for m in meshes])
    mlo, mhi = allpos.min(0), allpos.max(0)

    # --- collision tiers from GTA's collision mesh (MSM2 world space)
    tri = world_to_msm2(gta.collision_triangles(COLLISION_PREFIX, NEAR, 45.0, epos[2] + float(arch['bbMin'][2]) - 1.0))
    top = PLACE[1] + (mhi[1] - mlo[1])
    shaft_from = PLACE[1] + 18.0  # above the lobby, where the podium and plaza meet the tower
    tt = prisms.tiers(tri, shaft_from, top + 1.0)
    tt[0] = (PLACE[1] - 2.0, tt[0][1], tt[0][2])  # the shaft runs down to the water

    boxes, panels, ledges = [], [], []
    for k, (y0, y1, ring) in enumerate(tt):
        H = y1 - y0
        r = prisms.inradius(ring)
        thick = r * 1.05  # deep enough that the facade boxes fill the outline (no hollow core under the roof)
        for mid, d, n, L in prisms.edge_frames(ring):
            # a box along the facade, outer face on the wall, reaching `thick` inside
            R = np.array([[d[0], 0, d[1]], [0, 1, 0], [-n[0], 0, -n[1]]])
            c = np.array([mid[0] - n[0] * thick / 2, (y0 + y1) / 2, mid[1] - n[1] * thick / 2])
            boxes.append((c, R, (L / 2 + 0.05, H / 2, thick / 2)))
            # facade swing panel: local Z outward, 0.4 m thick, outer face on the wall (assets/ATTACH_DATA.md kind 2)
            if L < 3.0 or H < 8.0:
                continue
            npieces = int(np.ceil(H / SHAFT_FACADE_MAX))
            for j in range(npieces):
                a, b = y0 + H * j / npieces, y0 + H * (j + 1) / npieces
                rec = np.zeros(1, SWING_VOLUME_DTYPE)[0]
                M = np.eye(4, dtype=np.float32)
                M[0, :3] = (-d[0], 0, -d[1])  # with Y up and Z outward, a proper rotation
                M[1, :3] = (0, 1, 0)
                M[2, :3] = (n[0], 0, n[1])
                M[3, :3] = (mid[0] - n[0] * 0.2, (a + b) / 2, mid[1] - n[1] * 0.2)
                rec['transform'] = M
                rec['half_extents'] = (L / 2, (b - a) / 2, 0.2)
                rec['center'] = M[3, :3]
                rec['radius'] = float(np.linalg.norm(rec['half_extents']))
                rec['u0'] = 1
                rec['kind'] = 2  # AttachToInterior
                panels.append(rec)
        # roof: a looping roof-edge ledge path 0.1 m inside the outline when nothing stands on this tier's roof
        above = tt[k + 1][2] if k + 1 < len(tt) else None
        if above is None or prisms.ring_distance(ring, above) > 3.0:
            inset = []
            frames = prisms.edge_frames(ring)
            for i in range(len(ring)):
                n_prev, n_next = frames[i - 1][2], frames[i][2]
                bis = n_prev + n_next
                bis /= np.linalg.norm(bis)
                inset.append(ring[i] - bis * 0.1 / max(np.dot(bis, n_next), 0.3))
            P = np.array([[p[0], y1, p[1]] for p in inset])
            ledges.append(P)

    if cmd == 'report':
        print('geoms', len(geoms), 'meshes', len(meshes), 'skipped', skipped, 'materials', len(materials),
              'textures', len(metas), 'verts', sum(len(m.pos) for m in meshes))
        print('model bbox (model space)', mlo.round(1), mhi.round(1), 'instance T', T.round(2))
        print('collision triangles', len(tri), 'tiers', [(round(a, 1), round(b, 1), len(r)) for a, b, r in tt])
        print('boxes', len(boxes), 'swing panels', len(panels), 'ledge loops', len(ledges))
        return

    # --- host zone: clear the lot, then the tower's instance, collision, swing volumes, ledge paths
    z = zone.Zone(core.extract_by_name(HOST_ZONE))
    ids, offs = z.models()
    lo_xz = np.array([T[0] + mlo[0], T[2] + mlo[2]]) - CLEAR_MARGIN
    hi_xz = np.array([T[0] + mhi[0], T[2] + mhi[2]]) + CLEAR_MARGIN
    inside = lambda x, zz: lo_xz[0] <= x <= hi_xz[0] and lo_xz[1] <= zz <= hi_xz[1]
    removed = set()
    recs = bytearray(z.d.sections[zone.S_RECORDS])
    corners = np.array([[a, b, c] for a in (-1, 1) for b in (-1, 1) for c in (-1, 1)], np.float64)
    for k, ro in enumerate(z.instance_offsets()):
        r = z.record(int(ro))
        m = np.frombuffer(r[:64], '<f4').reshape(4, 4).astype(np.float64)
        w = (corners * np.frombuffer(r[80:92], '<f4') + np.frombuffer(r[64:76], '<f4')) @ m[:3, :3] + m[3, :3]
        c, ext = (w.min(0) + w.max(0)) / 2, np.ptp(w, axis=0)
        path = z.d.string(offs[struct.unpack_from('<H', r, zone.REC_MODEL_INDEX)[0]]).lower()
        if inside(c[0], c[2]) and HOST_ART not in path and ext.max() < 150:
            removed.add(k)
            struct.pack_into('<f', recs, int(ro) + 52, float(m[3, 1]) + AWAY)
    z.d.sections[zone.S_RECORDS] = bytes(recs)
    mi = z.add_model(model_id, model_path)
    insts = z.instance_offsets()
    # template: the host's instance record with the largest bounding sphere (a building piece)
    tmpl_off = max(insts, key=lambda o: struct.unpack_from('<f', z.record(int(o)), 76)[0])
    rec = bytearray(z.record(int(tmpl_off)))
    M = np.eye(4, dtype=np.float32)
    M[3, :3] = T
    rec[0:64] = M.tobytes()
    centre, half = (mlo + mhi) / 2, (mhi - mlo) / 2
    struct.pack_into('<4f', rec, 64, *centre, float(np.linalg.norm(half)))
    struct.pack_into('<3f', rec, 80, *half)
    struct.pack_into('<3f', rec, 112, 1.0, 1.0, 1.0)
    struct.pack_into('<H', rec, zone.REC_MODEL_INDEX, mi)
    struct.pack_into('<QQ', rec, 256, core.crc64_path('trevorswing/lsmap/maze_bank/instance'), 0x4C534D4150000001)
    struct.pack_into('<i', rec, 304, -1)  # no material override
    inst = z.add_instance(bytes(rec))
    d, tag, p, tf = z.havok_part()
    scene = collision.Scene(tf)
    bodies = scene.body_compounds()
    moved = sum(collision.move_tagged(scene, b, removed, AWAY) for b in bodies)
    scene.add_boxes(bodies[1], boxes, inst, SURFACE)
    z.set_havok(scene.save())
    items = z.inner()
    for it in items:
        if it[0] == INNER_SWING_VOLUMES:
            it[1], sv_dropped = swing_volumes_edit(it[1], panels, lambda c: not inside(c[0], c[2]))
        if it[0] == INNER_LEDGE_PATHS:
            it[1], lp_dropped = ledge_paths_edit(it[1], ledges, lambda t: not inside(t[0], t[2]))
    z.set_inner(items)
    assets[core.crc64_path(HOST_ZONE)] = z.save()
    print('model', len(meshes), 'meshes', len(materials), 'materials', len(metas), 'textures; instance', inst,
          'model index', mi, '; lot cleared:', len(removed), 'instances,', moved, 'collision instances,', sv_dropped,
          'swing volumes,', lp_dropped, 'ledge paths; added', len(boxes), 'boxes,', len(panels), 'panels,', len(ledges),
          'ledge loops')
    install.install(assets, metas)


def swing_volumes_edit(body, recs, keep):
    """The SwingVolumes asset with the records whose centre fails keep() dropped and recs appended."""
    from dat1 import Dat1
    d = Dat1(body)
    n = struct.unpack_from('<I', d.sections[0xC7F59BB2])[0]
    old = np.frombuffer(d.sections[0x6A2F8294][:116 * n], SWING_VOLUME_DTYPE)
    kept = old[[keep(r['center']) for r in old]] if n else old
    allr = np.concatenate([kept, np.array(recs, SWING_VOLUME_DTYPE)])
    d.sections[0xC7F59BB2] = struct.pack('<I', len(allr)) + d.sections[0xC7F59BB2][4:]
    d.sections[0x6A2F8294] = allr.tobytes()
    out, _ = d.save()
    return out, n - len(kept)


def ledge_paths_edit(body, loops, keep):
    """The LedgePaths asset with the entries whose position fails keep() dropped and roof-edge loops appended.
    Entry size = 0x60 + curve size (u32 at curve +0x7c) + 0x78 if flags bit 25 + 4 if bit 24 (volumes/MSM2_LEDGEPATHS.md)."""
    from dat1 import Dat1
    d = Dat1(body)
    n = struct.unpack_from('<I', d.sections[lpformat.S_COUNT])[0]
    blob = d.sections[lpformat.S_ENTRIES]
    entries, p = [], 0
    for _ in range(n):
        flags = struct.unpack_from('<Q', blob, p + 0x50)[0]
        size = 0x60 + (struct.unpack_from('<I', blob, p + 0x60 + 0x7C)[0] & 0x7FFFFFFF) + 0x78 * (flags >> 25 & 1) + 4 * (flags >> 24 & 1)
        if keep(struct.unpack_from('<3f', blob, p + 0x30)):
            entries.append(blob[p:p + size])
        p += size
    assert p == len(blob)
    dropped = n - len(entries)
    for i, P in enumerate(loops):
        up = np.tile([0.0, 1.0, 0.0], (len(P), 1))
        k = dict(flags=0xED, flags2=0x00, perch=3, material=0)  # roof_edge, as volumes/gen_ledgepaths.py KIND
        entries.append(lpformat.encode_entry(P[0], P - P[0], up, True, core.crc64_path(f'trevorswing/lsmap/maze_bank/roof/{i}'),
                                             0, k['flags'], k['material'], k['flags2'], k['perch']))
    d.sections[lpformat.S_ENTRIES] = b''.join(entries)
    d.sections[lpformat.S_COUNT] = struct.pack('<I', len(entries)) + d.sections[lpformat.S_COUNT][4:]
    out, _ = d.save()
    return out, dropped


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'report'
    if cmd == 'remove':
        install.remove()
    else:
        main(cmd)

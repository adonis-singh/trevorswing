"""Static collision for new content: oriented boxes added to a zone's Havok scene (zone part 1, one TAG0).

The scene (hknpPhysicsSceneData) has two static bodies, each an hknpCompoundShape whose instances are the tile's
collision pieces (hknpCompressedMeshShape / hknpConvexShape / hknpBoxShape / nested compounds), placed by
hknpShapeInstance {quat rotation, float3 translation, u16 leafIndex, u8 flags, float3 scale, u16 shapeTag (the zone's
model-instance index), u16 destructionTag, relptr shape}, bounded by a compact hkcdSimdTree (node 0 empty, node 1
root; a node holds 4 AABBs in SoA, data[4] = child nodes, or instance indices when isLeaf; empty slots have an inverted
AABB and data 0, or 0xFFFFFFFF in a leaf). A shape's userData low 11 bits are its surface's query flags (kWallRun 0x80,
kWallCrawl 0x200, ...; 0x6BF on building walls), which Physics::IgShapeTagCodec returns for hits.

Each new box is a new hknpBoxShape (the template box's hull topology and mass-property object copied, vertices,
planes and obb written for the box), axis-aligned at its own origin and placed by its instance's rotation and
translation; the compound's instance array and SIMD node array are rewritten at the end of DATA with the new entries.
"""
import struct

import numpy as np

import havok

INST_FLAGS_ROT_TRANS = 0x66  # as the shipped rotated, unscaled instances


def _f16top(x):
    """hkHalf16: the top 16 bits of the float32."""
    return struct.unpack('<I', struct.pack('<f', x))[0] >> 16


def _quat(R):
    """Row-vector rotation matrix (rows = local axes in parent space) -> quaternion xyzw for hkQuaternion."""
    m = R.T  # column-vector form
    t = np.trace(m)
    if t > 0:
        s = np.sqrt(t + 1.0) * 2
        w, x, y, z = 0.25 * s, (m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = np.sqrt(1.0 + m[i, i] - m[j, j] - m[k, k]) * 2
        q = np.zeros(3)
        q[i] = 0.25 * s
        q[j] = (m[j, i] + m[i, j]) / s
        q[k] = (m[k, i] + m[i, k]) / s
        w = (m[k, j] - m[j, k]) / s
        x, y, z = q
    q = np.array([x, y, z, w])
    return q / np.linalg.norm(q)


class Scene:
    def __init__(self, tagfile_bytes):
        self.h = havok.Tagfile(tagfile_bytes)
        self.D = self.h.data
        self.starts = {it.offset: i for i, it in enumerate(self.h.items)}

    def u(self, fmt, at):
        return struct.unpack_from(fmt, self.D, at)

    def relarr(self, at):
        off, size, cap = self.u('<qii', at)
        return at + off, size, cap

    def view(self, at):
        off, n = self.u('<ii', at)
        return at + off, n

    def body_compounds(self):
        sd = self.h.objects('hknpPhysicsSystemData')[0]
        st = self.h.items[sd].type
        o, _ = self.h.field(st, 'bodyCinfos')
        bi, bit = self.h.array(self.h.items[sd].offset + o)
        bsz = self.h.size_of(bit.type)
        return [self.h.ptr(bit.offset + k * bsz) for k in range(bit.count)]

    def _template_box(self):
        for i, it in enumerate(self.h.items):
            if it.flags & 0x10 and self.h.full_name(it.type) == 'hknpBoxShape':
                return i
        raise LookupError('no hknpBoxShape in this scene to copy')

    def add_boxes(self, compound_item, boxes, shape_tag, surface_flags):
        """boxes: [(centre (3,), R (3,3) rows = box axes, half (3,))] in the compound's space (zone world space)."""
        h, D = self.h, self.D
        tb = self._template_box()
        to = h.items[tb].offset
        tsize = h.size_of(h.items[tb].type)
        vt, nv = self.view(to + 64)
        assert nv == 8
        fa, nf = self.view(to + 80)
        ix, ni = self.view(to + 88)
        fl, nfl = self.view(to + 96)
        ve, nve = self.view(to + 104)
        pe, npe, _ = self.relarr(to + 48)
        assert npe == 1
        mp = pe + self.u('<q', pe)[0]
        it_of = lambda off: h.items[self.starts[off]]
        types = {k: it_of(a).type for k, a in (('verts', vt), ('planes', self.view(to + 72)[0]), ('faces', fa), ('idx', ix),
                                                ('edges', fl), ('entries', pe), ('mass', mp))}
        tverts = np.frombuffer(bytes(D[vt:vt + 96]), '<f4').reshape(8, 3)
        signs = np.sign(tverts - tverts.mean(0))  # the template's corner order, as +-1 per axis
        faces, idxs = bytes(D[fa:fa + 4 * nf]), bytes(D[ix:ix + ni])
        flinks, vedges = bytes(D[fl:fl + 4 * nfl]), bytes(D[ve:ve + 4 * nve])
        mass = bytes(D[mp:mp + h.size_of(types['mass'])])
        tshape = bytes(D[to:to + tsize])
        new_insts = []
        for centre, R, half in boxes:
            half = np.asarray(half, np.float64)
            verts = (signs * half).astype('<f4')
            normals = np.array([[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]], np.float64)
            planes = np.c_[normals, -np.abs(normals @ half)].astype('<f4')
            shape = bytearray(tshape)
            struct.pack_into('<Q', shape, 40, surface_flags)  # userData: the surface's query flags
            si = h.add_item(h.items[tb].type, 0x10, bytes(shape), 1)
            so = h.items[si].offset
            ei = h.add_item(types['entries'], 0x20, b'\0' * 8, 1)
            arr = {}
            arr['verts'] = h.add_item(types['verts'], 0x20, verts.tobytes(), 8)
            arr['planes'] = h.add_item(types['planes'], 0x20, planes.tobytes(), 6)
            arr['faces'] = h.add_item(types['faces'], 0x20, faces, nf)
            arr['idx'] = h.add_item(types['idx'], 0x20, idxs, ni)
            arr['flinks'] = h.add_item(types['edges'], 0x20, flinks, nfl)
            arr['vedges'] = h.add_item(types['edges'], 0x20, vedges, nve)
            mi = h.add_item(types['mass'], 0x10, mass, 1)
            D = self.D = h.data
            # relative links (offsets from each field's own address)
            eo = h.items[ei].offset
            struct.pack_into('<qii', D, so + 48, eo - (so + 48), 1, self.u('<i', to + 60)[0])
            struct.pack_into('<q', D, eo, h.items[mi].offset - eo)
            for k, (name, n) in enumerate((('verts', 8), ('planes', 6), ('faces', nf), ('idx', ni), ('flinks', nfl), ('vedges', nve))):
                at = so + 64 + 8 * k
                struct.pack_into('<ii', D, at, h.items[arr[name]].offset - at, n)
            struct.pack_into('<H', D, so + 112, _f16top(float(half.min()) / 3))
            obb = np.array([[1, 0, 0, half[0]], [0, 1, 0, half[1]], [0, 0, 1, half[2]], [0, 0, 0, 0.5]], '<f4')
            D[so + 128:so + 192] = obb.tobytes()
            new_insts.append((so, np.asarray(centre, np.float64), np.asarray(R, np.float64), half))
        self._add_instances(compound_item, new_insts, shape_tag)

    def _add_instances(self, ci, new_insts, shape_tag):
        h = self.h
        D = self.D
        co = h.items[ci].offset
        arr, n, cap = self.relarr(co + 72)
        elem_type = h.items[self.starts[arr]].type
        # template element: an existing rotated, unscaled instance
        tmpl = next(bytes(D[arr + 64 * k:arr + 64 * k + 64]) for k in range(n) if D[arr + 64 * k + 30] == INST_FLAGS_ROT_TRANS)
        old = [bytearray(D[arr + 64 * k:arr + 64 * k + 64]) for k in range(n)]
        targets = [arr + 64 * k + 48 + self.u('<q', arr + 64 * k + 48)[0] for k in range(n)]
        boxes_world = []
        for so, c, R, half in new_insts:
            e = bytearray(tmpl)
            struct.pack_into('<4f', e, 0, *_quat(R))
            struct.pack_into('<3f', e, 16, *c)
            struct.pack_into('<HBB', e, 28, 0xFFFF, INST_FLAGS_ROT_TRANS, e[31])
            struct.pack_into('<3f', e, 32, 1.0, 1.0, 1.0)
            struct.pack_into('<HH', e, 44, shape_tag, 0xFFFF)
            old.append(e)
            targets.append(so)
            corners = np.array([[sx, sy, sz] for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]) * half
            w = corners @ R + c
            boxes_world.append((w.min(0) - 0.02, w.max(0) + 0.02))
        total = len(old)
        ni = h.add_item(elem_type, 0x20, b''.join(bytes(e) for e in old), total)
        D = self.D = h.data
        na = h.items[ni].offset
        for k in range(total):
            at = na + 64 * k + 48
            struct.pack_into('<q', D, at, targets[k] - at)
        struct.pack_into('<qii', D, co + 72, na - (co + 72), total, cap)
        struct.pack_into('<iI', D, co + 88, -1, total)
        keybits = D[co + 28]
        while (1 << keybits) <= total:
            keybits += 1
        D[co + 28] = keybits
        # SIMD tree: old root moves to a new node; the new root holds it and the subtree of the new instances
        nodes, nn, ncap = self.relarr(co + 176 + 64)
        node_type = h.items[self.starts[nodes]].type
        allnodes = [bytearray(D[nodes + 128 * k:nodes + 128 * k + 128]) for k in range(nn)]
        empty = allnodes[0]

        def node(aabbs, data, leaf):
            b = bytearray(empty)
            lx, hx, ly, hy, lz, hz = np.frombuffer(bytes(empty[:96]), '<f4').reshape(6, 4).astype(np.float64).copy()
            d = [0xFFFFFFFF if leaf else 0] * 4
            for s, ((lo, hi), dv) in enumerate(zip(aabbs, data)):
                lx[s], ly[s], lz[s] = lo
                hx[s], hy[s], hz[s] = hi
                d[s] = dv
            b[0:96] = np.concatenate([lx, hx, ly, hy, lz, hz]).astype('<f4').tobytes()
            struct.pack_into('<4I', b, 96, *d)
            b[112] = 1 if leaf else 0
            b[113] = 0
            return b

        def node_aabb(b):
            f = np.frombuffer(bytes(b[:96]), '<f4').reshape(6, 4)
            used = f[0] <= f[1]
            return (np.array([f[0][used].min(), f[2][used].min(), f[4][used].min()]),
                    np.array([f[1][used].max(), f[3][used].max(), f[5][used].max()]))

        # The compact tree's internal nodes name their children as one consecutive block, used slots first (as every
        # shipped node does): the old root moves to node m, the new subtree's root to m + 1, and each subtree node's
        # children are allocated together, breadth first.
        items = [(boxes_world[i], n + i) for i in range(len(boxes_world))]
        level = [('leaf', items[g:g + 4]) for g in range(0, len(items), 4)]
        while len(level) > 4:
            level = [('node', level[g:g + 4]) for g in range(0, len(level), 4)]
        sub_spec = level[0] if len(level) == 1 else ('node', level)

        def spec_aabb(spec):
            kind, kids = spec
            boxes_ = [k[0] for k in kids] if kind == 'leaf' else [spec_aabb(k) for k in kids]
            return np.min([b_[0] for b_ in boxes_], 0), np.max([b_[1] for b_ in boxes_], 0)

        m = len(allnodes)
        allnodes.append(bytearray(allnodes[1]))  # old root -> m
        allnodes.append(None)  # subtree root -> m + 1
        queue = [(sub_spec, m + 1)]
        while queue:
            (kind, kids), at = queue.pop(0)
            if kind == 'leaf':
                allnodes[at] = node([k[0] for k in kids], [k[1] for k in kids], True)
                continue
            first = len(allnodes)
            allnodes.extend([None] * len(kids))
            allnodes[at] = node([spec_aabb(k) for k in kids], list(range(first, first + len(kids))), False)
            queue.extend((k, first + j) for j, k in enumerate(kids))
        allnodes[1] = node([node_aabb(allnodes[m]), node_aabb(allnodes[m + 1])], [m, m + 1], False)
        nni = h.add_item(node_type, 0x20, b''.join(bytes(b) for b in allnodes), len(allnodes))
        D = self.D = h.data
        nno = h.items[nni].offset
        struct.pack_into('<qii', D, co + 240, nno - (co + 240), len(allnodes), ncap)
        # compound bounds
        lo, hi = node_aabb(allnodes[1])
        D[co + 112:co + 144] = np.array([*lo, 0, *hi, 0], '<f4').tobytes()
        struct.pack_into('<f', D, co + 144, float(np.linalg.norm(hi - lo) / 2))
        est = self.u('<i', co + 152)[0]
        struct.pack_into('<i', D, co + 152, est + len(new_insts))

    def save(self):
        return self.h.save()


def move_tagged(scene, compound_item, tags, dy):
    """Moves the compound's instances whose shapeTag is in `tags` by dy along Y, in place. The SIMD tree keeps their
    old boxes, so queries still reach their leaves and miss the moved shapes: they no longer collide."""
    D = scene.D
    co = scene.h.items[compound_item].offset
    arr, n, _ = scene.relarr(co + 72)
    moved = 0
    for k in range(n):
        e = arr + 64 * k
        if struct.unpack_from('<H', D, e + 44)[0] in tags:
            y = struct.unpack_from('<f', D, e + 20)[0]
            struct.pack_into('<f', D, e + 20, y + dy)
            moved += 1
    return moved

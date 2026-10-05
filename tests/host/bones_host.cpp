// The GTA bone override (gta/plugin/src/msm2host/bones.h) on Trevor's skeleton (peds.tsc) with his IK rig
// (data/anim/ik/trevor.tsik): a GTA-layout skeleton (locals then objects, 0x40-byte row-vector affine matrices whose
// fourth lanes hold junk, as the game's) in a bent pose; the override must write exactly the solved chains' joint locals
// and their subtrees' objects, keep every other byte (the junk lanes included) and keep object = local * parent object.
//   bones_host <engine cache dir> <trevor.tsik>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "bones.h"
#include "tse/cache.h"
#include "tse/ped.h"

using msm2host::BoneOverride;
using msm2host::BoneTargets;
using msm2host::kFingerJoints;
using msm2::Mat3;
using msm2::Mat4;
using msm2::Vec3;

namespace {

int g_fail = 0;
void check(bool ok, const char* what, double v) {
    std::printf("%s %s: %.6g\n", ok ? "ok  " : "FAIL", what, v);
    if (!ok) ++g_fail;
}

Mat4 fromTrs(const float* q, const float* t, const float* s) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    // Row vectors: rows are the bone's axes (columns of CodeWalker's column-vector rotation), scaled.
    Mat4 m{};
    m.r[0] = {(1 - 2 * (y * y + z * z)) * s[0], 2 * (x * y + z * w) * s[0], 2 * (x * z - y * w) * s[0], 0};
    m.r[1] = {2 * (x * y - z * w) * s[1], (1 - 2 * (x * x + z * z)) * s[1], 2 * (y * z + x * w) * s[1], 0};
    m.r[2] = {2 * (x * z + y * w) * s[2], 2 * (y * z - x * w) * s[2], (1 - 2 * (x * x + y * y)) * s[2], 0};
    m.r[3] = {t[0], t[1], t[2], 1};
    return m;
}
// q * (rotation by a about the bone's z).
void bend(float* q, float a) {
    const float bz = std::sin(a / 2), bw = std::cos(a / 2);
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    q[0] = x * bw + y * bz;
    q[1] = y * bw - x * bz;
    q[2] = z * bw + w * bz;
    q[3] = w * bw - z * bz;
}

Mat4 affine(const uint8_t* p) {
    Mat4 m;
    std::memcpy(&m, p, 64);
    for (int i = 0; i < 3; ++i) m.r[i].w = 0;
    m.r[3].w = 1;
    return m;
}
void put(uint8_t* p, const Mat4& m, uint32_t junk) {
    for (int i = 0; i < 4; ++i) {
        std::memcpy(p + 16 * i, &m.r[i], 12);
        const uint32_t j = junk + i;
        std::memcpy(p + 16 * i + 12, &j, 4);
    }
}
Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
float dist(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

Mat3 rotation(Vec3 axis, float a) {
    const float c = std::cos(a), s = std::sin(a), t = 1 - c, x = axis.x, y = axis.y, z = axis.z;
    // Row form of the rotation by a about axis: v' = v * M.
    return {{{t * x * x + c, t * x * y + s * z, t * x * z - s * y},
             {t * x * y - s * z, t * y * y + c, t * y * z + s * x},
             {t * x * z + s * y, t * y * z - s * x, t * z * z + c}}};
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: bones_host <engine cache dir> <trevor.tsik>\n");
        return 2;
    }
    const std::string dir = argv[1];
    const tse::Cache cache(dir);
    const tse::PedModel ped(cache, dir + "/peds.tsc");
    const auto bones = ped.bones();
    const int n = int(bones.size());
    int fingers[2][15];
    for (int h = 0; h < 2; ++h)
        for (int k = 0; k < 15; ++k) fingers[h][k] = ped.boneByTag(kFingerJoints[h][k].tag);
    const BoneOverride ov(argv[2]);

    // Rest pose with elbows, knees and shoulders bent, so every chain has a bend plane.
    std::vector<tse::BoneLocal> local = ped.restPose();
    std::vector<uint16_t> parents(n);
    for (int i = 0; i < n; ++i) parents[i] = bones[i].parent < 0 ? 0xffff : uint16_t(bones[i].parent);
    for (int c = 0; c < 4; ++c) {
        bend(local[ov.chainBone(c, 0)].rot, 0.4f);
        bend(local[ov.chainBone(c, 1)].rot, c < 2 ? -0.9f : 0.9f);
    }
    std::vector<uint8_t> skel(2 * 64 * n);
    uint8_t* locals = skel.data();
    uint8_t* objects = skel.data() + 64 * n;
    std::vector<Mat4> obj(n);
    for (int i = 0; i < n; ++i) {
        const Mat4 l = fromTrs(local[i].rot, &local[i].trans.x, &local[i].scale.x);
        obj[i] = parents[i] == 0xffff ? l : msm2::Mul(l, obj[parents[i]]);
        put(locals + 64 * i, l, 0x7fc00000u + 8 * i);
        put(objects + 64 * i, obj[i], 0x7fd00000u + 8 * i);
    }
    const std::vector<uint8_t> before = skel;

    // No chains: nothing changes.
    ov.apply(BoneTargets{}, locals, objects, parents.data(), n);
    check(skel == before, "mask 0 leaves the skeleton byte-equal (differing bytes)", 0);

    // Every chain: turned 20 degrees and moved 3-4 cm; the arms on a contact plane 4 cm under their lowest finger.
    BoneTargets t;
    t.mask = 0xf;
    std::memcpy(t.fingers, fingers, sizeof fingers);
    const Vec3 shift{0.03f, -0.02f, 0.04f};
    float plane[2] = {};
    for (int c = 0; c < 4; ++c) {
        msm2host::LimbTarget& l = t.limb[c];
        l.turn = rotation({0.267f, 0.535f, 0.802f}, 0.35f);
        l.shift = shift;
        l.weight = 1;
        l.flags = 3;
        l.contact = c >= 2;
        if (l.contact) {
            float low = INFINITY;
            for (int b : fingers[c - 2]) low = std::fmin(low, obj[b].r[3].z);
            plane[c - 2] = low - 0.04f;
            l.planePoint = {0, 0, plane[c - 2]};
            l.planeNormal = {0, 0, 1};
            l.fingerHeight = 0.015f;
        }
    }
    ov.apply(t, locals, objects, parents.data(), n);

    // Which bones may change: the chains' joints (locals), their subtrees (objects).
    std::vector<bool> chainJoint(n), subtree(n);
    for (int c = 0; c < 4; ++c) {
        for (int j = 0; j < 3; ++j) chainJoint[ov.chainBone(c, j)] = true;
        const int root = ov.chainBone(c, 0);
        for (int b = root; b < n && (b == root || [&] {
                 for (int p = parents[b]; p != 0xffff; p = parents[p])
                     if (p == root) return true;
                 return false;
             }());
             ++b)
            subtree[b] = true;
    }
    int strayLocals = 0, strayObjects = 0, junk = 0, changedLocals = 0, changedObjects = 0;
    double hierarchy = 0;
    for (int i = 0; i < n; ++i) {
        const bool lc = std::memcmp(locals + 64 * i, before.data() + 64 * i, 64) != 0;
        const bool oc = std::memcmp(objects + 64 * i, before.data() + 64 * (n + i), 64) != 0;
        changedLocals += lc;
        changedObjects += oc;
        if (lc && !chainJoint[i]) ++strayLocals;
        if (oc && !subtree[i]) ++strayObjects;
        for (int r = 0; r < 4; ++r) {
            junk += std::memcmp(locals + 64 * i + 16 * r + 12, before.data() + 64 * i + 16 * r + 12, 4) != 0;
            junk += std::memcmp(objects + 64 * i + 16 * r + 12, before.data() + 64 * (n + i) + 16 * r + 12, 4) != 0;
        }
        const Mat4 o = affine(objects + 64 * i);
        const Mat4 l = affine(locals + 64 * i);
        const Mat4 want = parents[i] == 0xffff ? l : msm2::Mul(l, affine(objects + 64 * parents[i]));
        for (int r = 0; r < 4; ++r)
            for (int k = 0; k < 3; ++k) hierarchy = std::fmax(hierarchy, std::fabs((&want.r[r].x)[k] - (&o.r[r].x)[k]));
    }
    std::printf("changed: %d locals (12 chain joints), %d objects\n", changedLocals, changedObjects);
    check(changedLocals == 12, "the 12 chain joints' locals change", changedLocals);
    check(strayLocals == 0, "no other local changes", strayLocals);
    check(strayObjects == 0, "no object outside the chains' subtrees changes", strayObjects);
    check(junk == 0, "GTA's fourth lanes kept", junk);
    check(hierarchy < 2e-5, "object = local * parent object on every bone (max abs)", hierarchy);

    for (int c = 0; c < 4; ++c) {
        const int e = ov.chainBone(c, 2);
        const Mat4 got = affine(objects + 64 * e);
        const Vec3 want{obj[e].r[3].x + shift.x, obj[e].r[3].y + shift.y, obj[e].r[3].z + shift.z};
        char what[96];
        if (c < 2) {
            std::snprintf(what, sizeof what, "leg %d end joint on its target (m)", c);
            check(dist(pos(got), want) < 1e-3f, what, dist(pos(got), want));
        } else {
            // The contact moves the target along the plane's normal only.
            const float d = std::hypot(got.r[3].x - want.x, got.r[3].y - want.y);
            std::snprintf(what, sizeof what, "arm %d end joint on its target across the plane (m)", c - 2);
            check(d < 1e-3f, what, d);
            float low = INFINITY;
            for (int b : fingers[c - 2]) low = std::fmin(low, affine(objects + 64 * b).r[3].z - plane[c - 2]);
            std::snprintf(what, sizeof what, "arm %d lowest finger joint above the plane (want 0.015 m)", c - 2);
            check(std::fabs(low - 0.015f) < 1e-3f, what, low);
        }
        // Turned as the target: the end joint's rows against composed * turn.
        float rot = 0;
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 3; ++k) {
                const float v = obj[e].r[i].x * (&t.limb[c].turn.r[0].x)[k] + obj[e].r[i].y * (&t.limb[c].turn.r[1].x)[k] +
                                obj[e].r[i].z * (&t.limb[c].turn.r[2].x)[k];
                rot = std::fmax(rot, std::fabs(v - (&got.r[i].x)[k]));
            }
        std::snprintf(what, sizeof what, "chain %d end joint turned as the target (max row error)", c);
        check(rot < 2e-3f, what, rot);
    }
    std::printf("%s\n", g_fail ? "FAILED" : "all passed");
    return g_fail ? 1 : 0;
}

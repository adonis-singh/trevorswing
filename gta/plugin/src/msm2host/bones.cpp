#include "bones.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include "msm2/ik.h"

namespace msm2host {

namespace {

const msm2::ik::RigHeader& header(const std::vector<uint8_t>& rig) {
    return *reinterpret_cast<const msm2::ik::RigHeader*>(rig.data());
}
const msm2::ik::IkChain* chains(const std::vector<uint8_t>& rig) {
    return reinterpret_cast<const msm2::ik::IkChain*>(rig.data() + header(rig).chains);
}
const msm2::ik::IkJoint* joints(const std::vector<uint8_t>& rig) {
    return reinterpret_cast<const msm2::ik::IkJoint*>(rig.data() + header(rig).joints);
}
const uint16_t* jointList(const std::vector<uint8_t>& rig) {
    return reinterpret_cast<const uint16_t*>(rig.data() + header(rig).jointList);
}

// A GTA skeleton matrix as an affine Mat4 (fourth lanes 0, 0, 0, 1) and back (fourth lanes untouched).
Mat4 load(const uint8_t* m) {
    Mat4 r;
    std::memcpy(&r, m, sizeof r);
    for (int i = 0; i < 3; ++i) r.r[i].w = 0.0f;
    r.r[3].w = 1.0f;
    return r;
}
void store(uint8_t* m, const Mat4& v) {
    for (int i = 0; i < 4; ++i) std::memcpy(m + 16 * i, &v.r[i], 12);
}

Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
// The IK service's globals (.data 0x9efc5d8 iterations, 0x9efc544 cone limits), as the host's crawl pass.
constexpr msm2::ik::Globals kGlobals{40, true};

}  // namespace

BoneOverride::BoneOverride(const std::string& tsik) {
    std::ifstream f(tsik, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + tsik);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    uint32_t size = 0;
    if (b.size() < 12 || std::memcmp(b.data(), "TSIK0001", 8) != 0) throw std::runtime_error(tsik + ": not TSIK0001");
    std::memcpy(&size, b.data() + 8, 4);
    if (b.size() < 12 + size) throw std::runtime_error(tsik + ": truncated");
    rig_.assign(b.begin() + 12, b.begin() + 12 + size);
    if (header(rig_).chainCount != 4) throw std::runtime_error(tsik + ": not the 4-chain hero rig");
    for (int c = 0; c < 4; ++c)
        if (chains(rig_)[c].jointCount != 3) throw std::runtime_error(tsik + ": a chain without 3 joints");
}

int BoneOverride::chainCount() const { return header(rig_).chainCount; }
uint32_t BoneOverride::chainHash(int chain) const { return chains(rig_)[chain].hash; }
int BoneOverride::chainBone(int chain, int joint) const {
    const msm2::ik::IkChain& c = chains(rig_)[chain];
    return jointList(rig_)[joints(rig_)[c.joint0 + joint].matrix];
}

void BoneOverride::apply(const BoneTargets& t, uint8_t* locals, uint8_t* objects, const uint16_t* parents, int count,
                         BoneDiag* diag) const {
    if (!t.mask) return;
    BoneDiag d;
    for (int c = 0; c < 4; ++c) d.lowComposed[c] = d.lowSolved[c] = NAN;
    // The lowest of the hand's finger joints above the plane, the hand's object at e moved to `to`.
    auto lowest = [&](const LimbTarget& l, int hand, const Mat4& e, const Mat4& to) {
        const Mat4 move = msm2::Mul(msm2::InverseAffine(e), to);
        float low = INFINITY;
        for (int b : t.fingers[hand]) {
            const Vec3 p = row(msm2::Mul(load(objects + 64 * b), move), 3);
            low = std::fmin(low, dot({p.x - l.planePoint.x, p.y - l.planePoint.y, p.z - l.planePoint.z}, l.planeNormal));
        }
        return low;
    };
    std::vector<Mat4> pose(count);
    for (int i = 0; i < count; ++i) pose[i] = load(objects + 64 * i);
    // Depth-first: a bone's subtree is the descendants[b] bones after it.
    std::vector<uint16_t> descendants(count, 0);
    for (int i = count - 1; i > 0; --i) descendants[parents[i]] += 1 + descendants[i];

    msm2::ik::Slot slots[4] = {};
    for (int c = 0; c < chainCount(); ++c) {
        if (!(t.mask >> c & 1)) continue;
        const LimbTarget& l = t.limb[c];
        const Mat4& e = pose[chainBone(c, 2)];
        Mat4 target = kIdentity;
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 3; ++k) {
                const float v = e.r[i].x * (&l.turn.r[0].x)[k] + e.r[i].y * (&l.turn.r[1].x)[k] +
                                e.r[i].z * (&l.turn.r[2].x)[k];
                (&target.r[i].x)[k] = v;
            }
        target.r[3] = {e.r[3].x + l.shift.x, e.r[3].y + l.shift.y, e.r[3].z + l.shift.z, 1.0f};
        if (l.contact) {
            // The fingers ride with the end joint: their place when it is on the target.
            const int hand = chainHash(c) == kLeftArmChain ? 0 : 1;
            d.lowComposed[c] = lowest(l, hand, e, e);
            const float up = l.fingerHeight - lowest(l, hand, e, target);
            target.r[3].x += l.planeNormal.x * up;
            target.r[3].y += l.planeNormal.y * up;
            target.r[3].z += l.planeNormal.z * up;
        }
        d.end[c] = row(e, 3);
        d.target[c] = row(target, 3);
        slots[c].weight = l.weight;
        slots[c].flags = l.flags;
        slots[c].target = target;
    }
    msm2::ik::SolveActor(rig_.data(), t.mask, slots, kIdentity, pose.data(), descendants.data(), kGlobals);

    for (int c = 0; c < chainCount(); ++c) {
        if (!(t.mask >> c & 1)) continue;
        const int root = chainBone(c, 0);
        for (int b = root; b <= root + descendants[root]; ++b) store(objects + 64 * b, pose[b]);
        for (int j = 0; j < 3; ++j) {
            const int b = chainBone(c, j);
            store(locals + 64 * b, msm2::Mul(pose[b], msm2::InverseAffine(pose[parents[b]])));
        }
        const Mat4 e = load(objects + 64 * chainBone(c, 2));
        d.solved[c] = row(e, 3);
        if (t.limb[c].contact) d.lowSolved[c] = lowest(t.limb[c], chainHash(c) == kLeftArmChain ? 0 : 1, e, e);
    }
    if (diag) *diag = d;
}

}  // namespace msm2host

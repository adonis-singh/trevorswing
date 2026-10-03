#include "tse/retarget.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

namespace tse {
namespace {

using msm2::Mat4;
using HVec = msm2::Vec3;

HVec Cross(HVec a, HVec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Mat4 Identity() {
    Mat4 m{};
    for (int i = 0; i < 4; ++i) (&m.r[i].x)[i] = 1;
    return m;
}
Mat4 Rotation(Mat4 m) {
    for (int i = 0; i < 3; ++i) {
        const HVec v = msm2::Norm({m.r[i].x, m.r[i].y, m.r[i].z});
        m.r[i] = {v.x, v.y, v.z, 0};
    }
    m.r[3] = {0, 0, 0, 1};
    return m;
}
Mat4 PoseMatrix(const msm2::pose::Matrix& m) {
    Mat4 r;
    std::memcpy(&r, &m, sizeof r);
    return r;
}
HVec Position(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
HVec Transform(HVec v, const Mat4& m) {
    return {v.x * m.r[0].x + v.y * m.r[1].x + v.z * m.r[2].x,
            v.x * m.r[0].y + v.y * m.r[1].y + v.z * m.r[2].y,
            v.x * m.r[0].z + v.y * m.r[1].z + v.z * m.r[2].z};
}
// anim/retarget.py's basis M is symmetric: X flips, GTA Y/Z become MSM2 Z/Y.
Mat4 ToHero(const Mat34& m) {
    constexpr int axis[3] = {0, 2, 1};
    constexpr float sign[3] = {-1, 1, 1};
    Mat4 out = Identity();
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) (&out.r[r].x)[c] = sign[r] * sign[c] * m.m[4 * axis[c] + axis[r]];
    for (int c = 0; c < 3; ++c) (&out.r[3].x)[c] = sign[c] * m.m[4 * axis[c] + 3];
    return out;
}
Mat34 Local(const fmt::PedBone& b, bool root) {
    const msm2::Quat q = root ? msm2::Quat{0, 0, 0, 1}
                             : msm2::Quat{b.rot[0], b.rot[1], b.rot[2], b.rot[3]};
    const Mat4 r = msm2::QuatToMat4(q);
    Mat34 out{};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) out.m[4 * i + j] = (&r.r[j].x)[i] * b.scale[j];
        out.m[4 * i + 3] = b.trans[i];
    }
    return out;
}
std::vector<std::array<std::string, 6>> ReadMap(const std::string& path) {
    std::ifstream file(path);
    if (!file) fatal("retarget: cannot open " + path);
    std::vector<std::array<std::string, 6>> out;
    for (std::string line; std::getline(file, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        std::array<std::string, 6> fields;
        for (std::string& f : fields)
            if (!std::getline(row, f, '\t')) fatal("retarget: incomplete bone map row");
        if (fields[0] != "gta") out.push_back(std::move(fields));
    }
    return out;
}
HVec Side(const std::string& pair, const std::map<std::string, int>& names, const std::vector<Mat4>& rest) {
    const size_t colon = pair.find(':');
    if (colon == std::string::npos) fatal("retarget: invalid side vector");
    const auto a = names.find(pair.substr(0, colon)), b = names.find(pair.substr(colon + 1));
    if (a == names.end() || b == names.end()) fatal("retarget: side joint absent");
    return Position(rest[b->second]) - Position(rest[a->second]);
}
Mat4 Frame(HVec direction, HVec side) {
    const HVec x = msm2::Norm(direction), z = msm2::Norm(Cross(x, side));
    const HVec y = Cross(z, x);
    Mat4 m = Identity();
    m.r[0] = {x.x, x.y, x.z, 0};
    m.r[1] = {y.x, y.y, y.z, 0};
    m.r[2] = {z.x, z.y, z.z, 0};
    return m;
}

}  // namespace

DrivingRetargeter::DrivingRetargeter(const CacheFile& sourcePed, const msm2::assets::Model& model,
                                   const msm2::pose::Rig& rig, const std::string& boneMap)
    : rig_(rig) {
    msm2::pose::Commands commands(0x2000, 0x32, 0);
    commands.Empty(0, 0);
    commands.Finish();
    msm2::pose::Matrix identity{};
    for (int i = 0; i < 4; ++i) identity.m[i][i] = 1;
    bind_ = msm2::pose::Run(commands, rig, identity);
    if (model.joints.size() != rig.Joints()) fatal("retarget: model/rig joint count differs");
    const auto bones = sourcePed.get<fmt::PedBone>("bones");
    std::vector<Mat34> rest(bones.size());
    std::map<std::string, int> sourceNames, targetNames;
    sourceBind_.resize(bones.size());
    bySource_.assign(bones.size(), -1);
    for (size_t i = 0; i < bones.size(); ++i) {
        const fmt::PedBone& b = bones[i];
        const std::string name = sourcePed.str(b.name);
        sourceNames.emplace(name, int(i));
        if (b.parent >= int(i)) fatal("retarget: source parents must precede children");
        // Stock GTA clips replace SKEL_ROOT's authored 180-degree bind rotation (anim/retarget.py load_gta).
        const Mat34 local = Local(b, name == "SKEL_ROOT");
        rest[i] = b.parent < 0 ? local : rest[b.parent] * local;
        sourceBind_[i] = ToHero(rest[i]);
    }
    std::vector<Mat4> targetBind;
    targetBind.reserve(model.joints.size());
    for (size_t i = 0; i < model.joints.size(); ++i) {
        if (model.joints[i].hash != bind_.hashes[i]) fatal("retarget: model/rig joint order differs");
        targetNames.emplace(model.joints[i].name, int(i));
        parents_.push_back(model.joints[i].parent);
        targetBind.push_back(PoseMatrix(bind_.model[i]));
    }
    mapping_.resize(model.joints.size());
    std::vector<Mat4> alignment(model.joints.size(), Identity());
    for (const auto& row : ReadMap(boneMap)) {
        const auto s = sourceNames.find(row[0]), t = targetNames.find(row[1]);
        if (s == sourceNames.end() || t == targetNames.end()) fatal("retarget: mapped joint absent: " + row[0] + "/" + row[1]);
        Mapping& map = mapping_[t->second];
        if (map.source != -1) fatal("retarget: duplicate target joint");
        map.source = s->second;
        bySource_[s->second] = t->second;
        ++mapped_;
        Mat4& align = alignment[t->second];
        if (row[2] != "-") {
            const auto sa = sourceNames.find(row[2]), ta = targetNames.find(row[3]);
            if (sa == sourceNames.end() || ta == targetNames.end()) fatal("retarget: aim joint absent");
            map.sourceAim = sa->second;
            map.targetAim = ta->second;
            const HVec sd = Position(sourceBind_[sa->second]) - Position(sourceBind_[s->second]);
            const HVec td = Position(targetBind[ta->second]) - Position(targetBind[t->second]);
            if (row[4] == "-") {
                align = msm2::QuatToMat4(msm2::QuatFromTo(msm2::Norm(td), msm2::Norm(sd)));
            } else {
                align = msm2::Mul(msm2::InverseRigid(Frame(td, Side(row[5], targetNames, targetBind))),
                                  Frame(sd, Side(row[4], sourceNames, sourceBind_)));
            }
            map.localAim = Transform(td, msm2::InverseRigid(Rotation(targetBind[t->second])));
        }
        if (row[0] == "SKEL_ROOT") rootSource_ = s->second, rootTarget_ = t->second;
    }
    for (size_t i = 0; i < mapping_.size(); ++i) {
        Mapping& map = mapping_[i];
        if (parents_[i] >= int(i)) fatal("retarget: target parents must precede children");
        if (map.sourceAim < 0 && parents_[i] >= 0) alignment[i] = alignment[parents_[i]];
        if (map.source >= 0)
            map.correction = msm2::Mul(msm2::Mul(Rotation(targetBind[i]), alignment[i]),
                                       msm2::InverseRigid(Rotation(sourceBind_[map.source])));
    }
    if (rootSource_ < 0) fatal("retarget: root mapping absent");
    float sourceLeg = 0, targetLeg = 0;
    for (const char* side : {"L", "R"}) {
        const std::string prefix = std::string("SKEL_") + side + "_";
        for (const auto& pair : {std::pair{"Thigh", "Calf"}, std::pair{"Calf", "Foot"}}) {
            const int a = sourceNames.at(prefix + pair.first), b = sourceNames.at(prefix + pair.second);
            sourceLeg += msm2::Len(Position(sourceBind_[a]) - Position(sourceBind_[b]));
            targetLeg += msm2::Len(Position(targetBind[bySource_[a]]) - Position(targetBind[bySource_[b]]));
        }
    }
    scale_ = targetLeg / sourceLeg;
}

msm2::pose::Pose DrivingRetargeter::pose(std::span<const Mat34> source, const msm2::pose::Matrix& parent) const {
    if (source.size() != sourceBind_.size()) fatal("retarget: source pose joint count differs");
    msm2::pose::Pose out = bind_;
    std::vector<Mat4> converted(source.size()), world(out.local.size());
    for (size_t i = 0; i < source.size(); ++i) converted[i] = ToHero(source[i]);
    for (size_t i = 0; i < out.local.size(); ++i) {
        const int p = parents_[i];
        const Mat4 parentRotation = p < 0 ? Identity() : world[p];
        const Mapping& map = mapping_[i];
        if (map.source < 0) {
            const auto* q = out.local[i].rot;
            world[i] = msm2::Mul(msm2::QuatToMat4({q[0], q[1], q[2], q[3]}), parentRotation);
            continue;
        }
        world[i] = msm2::Mul(map.correction, Rotation(converted[map.source]));
        if (map.sourceAim >= 0) {
            const HVec from = Transform(map.localAim, world[i]);
            const HVec to = Position(converted[map.sourceAim]) - Position(converted[map.source]);
            world[i] = msm2::Mul(world[i], msm2::QuatToMat4(msm2::QuatFromTo(msm2::Norm(from), msm2::Norm(to))));
        }
        const Mat4 local = msm2::Mul(world[i], msm2::InverseRigid(parentRotation));
        const msm2::Quat q = msm2::MatToQuat({local.r[0].x, local.r[0].y, local.r[0].z},
                                           {local.r[1].x, local.r[1].y, local.r[1].z},
                                           {local.r[2].x, local.r[2].y, local.r[2].z});
        std::memcpy(out.local[i].rot, &q, sizeof q);
    }
    // GTA's actor/seat origin is at SKEL_ROOT; the MSM2 bind root sits above its feet. Preserve the caller's
    // GTA attachment origin, rather than adding that standing height to the seated pose.
    const HVec delta = Position(converted[rootSource_]) * scale_ - Position(PoseMatrix(bind_.model[rootTarget_]));
    const int p = parents_[rootTarget_];
    const HVec localDelta = p < 0 ? delta : Transform(delta, msm2::InverseRigid(world[p]));
    out.local[rootTarget_].trans[0] += localDelta.x;
    out.local[rootTarget_].trans[1] += localDelta.y;
    out.local[rootTarget_].trans[2] += localDelta.z;
    out.model = msm2::pose::ModelMatrices(out.local, rig_, parent);
    return out;
}

int DrivingRetargeter::targetJoint(uint32_t sourceBone) const {
    return sourceBone < bySource_.size() ? bySource_[sourceBone] : -1;
}

}  // namespace tse

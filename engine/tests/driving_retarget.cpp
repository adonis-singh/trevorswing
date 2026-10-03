// Approved GTA driving -> MSM2 adaptation: every mapped aimed bone follows its source direction.
// Usage: tse_driving_retarget CACHE CLIPS BONE_MAP [peter|miles] [positions.csv]
// CLIPS can be an imported stock vehicle dictionary cache; no native clip time is changed by the adapter.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

#include "msm2/animgraph.h"
#include "tse/anim.h"
#include "tse/retarget.h"

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    simd::setcsr(simd::getcsr() | 0x8040);
    const std::string cacheDir = argv[1], hero = argc > 4 ? argv[4] : "peter";
    const tse::Cache cache(cacheDir);
    const tse::CacheFile skeleton(cacheDir + "/peds.tsc");
    const tse::PedModel ped(cache, cacheDir + "/peds.tsc");
    const tse::ClipSet clips(argv[2]);
    tse::PedComposer composer(ped, clips);
    const msm2::assets::Archives archives("/home/adityas/Games/MSM2");
    const std::string path = msm2::animgraph::HeroModel(hero);
    const auto model = msm2::assets::LoadModel(archives, path);
    const msm2::pose::Rig rig(archives.Extract(path));
    const tse::DrivingRetargeter retarget(skeleton, model, rig, argv[3]);
    auto rest = ped.restPose();
    std::map<std::string, size_t> names;
    const auto bones = ped.bones();
    for (size_t i = 0; i < bones.size(); ++i) {
        const std::string name = skeleton.str(bones[i].name);
        names[name] = i;
        if (name == "SKEL_ROOT") std::memcpy(rest[i].rot, std::array<float, 4>{0, 0, 0, 1}.data(), 16);
    }
    std::vector<std::pair<size_t, size_t>> aims;
    std::ifstream mapFile(argv[3]);
    for (std::string line; std::getline(mapFile, line);) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream row(line);
        std::string source, target, aim;
        std::getline(row, source, '\t');
        std::getline(row, target, '\t');
        std::getline(row, aim, '\t');
        if (source != "gta" && aim != "-") aims.emplace_back(names.at(source), names.at(aim));
    }
    msm2::pose::Matrix parent{};
    for (int i = 0; i < 4; ++i) parent.m[i][i] = 1;
    FILE* positions = argc > 5 ? std::fopen(argv[5], "w") : nullptr;
    if (positions) std::fprintf(positions, "clip,sample,kind,joint,parent,x,y,z,name\n");
    uint64_t checks = 0, failed = 0, posed = 0;
    double worst = 0;
    for (size_t clip = 0; clip < clips.clips().size(); ++clip) {
        for (int sample = 0; sample <= 16; ++sample) {
            parent = {};
            for (int i = 0; i < 4; ++i) parent.m[i][i] = 1;
            // Odd samples attach to a translated seat turned 90 degrees; rendered even samples stay local.
            if (sample & 1) {
                parent.m[0][0] = parent.m[2][2] = 0;
                parent.m[0][2] = -1;
                parent.m[2][0] = 1;
                parent.m[3][0] = 8;
                parent.m[3][1] = -3;
                parent.m[3][2] = 11;
            }
            const float time = clips.duration(uint32_t(clip)) * (sample / 16.f);
            auto sourceLocal = rest;
            const tse::PedComposer::Layer layer{{uint32_t(clip), 0, 0}, {1, 0, 0}, 1, time, 1};
            composer.pose({&layer, 1}, sourceLocal);
            const auto source = ped.boneWorld(sourceLocal, tse::Mat34::identity());
            const auto target = retarget.pose(source, parent);
            const size_t root = names.at("SKEL_ROOT");
            const auto& sr = source[root].m;
            const auto& tr = target.model[retarget.targetJoint(uint32_t(root))].m[3];
            float rootWant[3] = {-sr[3] * retarget.rootScale(), sr[11] * retarget.rootScale(),
                                 sr[7] * retarget.rootScale()};
            if (sample & 1) {
                const float x = rootWant[0];
                rootWant[0] = rootWant[2] + 8;
                rootWant[1] -= 3;
                rootWant[2] = -x + 11;
            }
            for (int i = 0; i < 3; ++i) {
                ++checks;
                if (!(std::abs(tr[i] - rootWant[i]) < 1e-5f)) {
                    if (failed++ < 12) std::printf("%s sample%d root%d got%.9g want%.9g\n",
                                                  clips.name(uint32_t(clip)), sample, i, tr[i], rootWant[i]);
                }
            }
            for (const auto& [a, b] : aims) {
                const int ta = retarget.targetJoint(uint32_t(a)), tb = retarget.targetJoint(uint32_t(b));
                const auto& am = source[a].m;
                const auto& bm = source[b].m;
                double sd[3] = {double(am[3]) - bm[3], double(bm[11]) - am[11], double(bm[7]) - am[7]};
                if (sample & 1) {
                    const double x = sd[0];
                    sd[0] = sd[2];
                    sd[2] = -x;
                }
                const auto& at = target.model[ta].m[3];
                const auto& bt = target.model[tb].m[3];
                const double td[3] = {double(bt[0]) - at[0], double(bt[1]) - at[1], double(bt[2]) - at[2]};
                double dot = 0, sn = 0, tn = 0;
                for (int i = 0; i < 3; ++i) dot += sd[i] * td[i], sn += sd[i] * sd[i], tn += td[i] * td[i];
                const double angle = std::acos(std::clamp(dot / std::sqrt(sn * tn), -1.0, 1.0)) * (180 / 3.141592653589793);
                worst = std::max(worst, angle);
                ++checks;
                if (!(angle <= 0.1)) {
                    if (failed++ < 12)
                        std::printf("%s sample%d %s->%s angle %.6f\n", clips.name(uint32_t(clip)), sample,
                                    skeleton.str(bones[a].name), skeleton.str(bones[b].name), angle);
                }
            }
            if (positions && sample % 2 == 0) {
                for (size_t i = 0; i < source.size(); ++i)
                    std::fprintf(positions, "%zu,%d,gta,%zu,%d,%.9g,%.9g,%.9g,%s\n", clip, sample, i, bones[i].parent,
                                 -source[i].m[3], source[i].m[11], source[i].m[7], skeleton.str(bones[i].name));
                for (size_t i = 0; i < target.model.size(); ++i)
                    std::fprintf(positions, "%zu,%d,%s,%zu,%d,%.9g,%.9g,%.9g,%s\n", clip, sample, hero.c_str(), i,
                                 model.joints[i].parent, target.model[i].m[3][0], target.model[i].m[3][1], target.model[i].m[3][2],
                                 model.joints[i].name.c_str());
            }
            ++posed;
        }
    }
    if (positions) std::fclose(positions);
    std::printf("driving_retarget %s: %zu mapped bones, %.6f root scale, %llu poses, %llu checks/%llu failures, "
                "worst direction %.6fdeg\n", hero.c_str(), retarget.mappedBones(), retarget.rootScale(),
                (unsigned long long)posed, (unsigned long long)checks, (unsigned long long)failed, worst);
    return failed ? 1 : 0;
}

// Approved GTA driving -> MSM2 adaptation: every mapped aimed bone follows its source direction.
// Usage: tse_driving_retarget CACHE CLIPS BONE_MAP [peter|miles] [positions.csv]
// Or CACHE --composed CHECKED_PAGES JOB COMMAND IMAGE_BASE BONE_MAP [peter|miles] [positions.csv].
// CHECKED_PAGES is compose_held --chain-out after a passing full-block native comparison, not game post.bin.
// CLIPS can be an imported stock vehicle dictionary cache; no native clip time is changed by the adapter.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include "msm2/animgraph.h"
#include "tse/anim.h"
#include "tse/retarget.h"

namespace {
// held_step.h's page file; read copied bytes without mapping captured addresses into this process.
class ComposedPages {
public:
    explicit ComposedPages(const char* path) {
        std::ifstream file(path, std::ios::binary);
        if (!file) tse::fatal("driving_retarget: cannot open composed pages");
        struct Page { uint64_t address, unreadable; std::array<uint8_t, 4096> bytes; } page;
        while (file.read(reinterpret_cast<char*>(&page), sizeof page)) {
            if (page.unreadable || (page.address & 4095) || !pages_.emplace(page.address, page.bytes).second)
                tse::fatal("driving_retarget: unreadable, unaligned or duplicate composed page");
        }
        if (file.gcount() || pages_.empty()) tse::fatal("driving_retarget: truncated or empty composed pages");
    }
    template<class T> T at(uint64_t address) const {
        T value{};
        auto* out = reinterpret_cast<uint8_t*>(&value);
        for (size_t i = 0; i < sizeof value; ++i) {
            const auto page = pages_.find((address + i) & ~uint64_t(4095));
            if (page == pages_.end()) tse::fatal("driving_retarget: missing composed input page");
            out[i] = page->second[(address + i) & 4095];
        }
        return value;
    }
private:
    std::map<uint64_t, std::array<uint8_t, 4096>> pages_;
};

std::vector<tse::Mat34> composedPose(const char* path, uint64_t job, uint64_t command, uint64_t image,
                                   const tse::PedModel& ped) {
    const ComposedPages pages(path);
    const auto q = [&](uint64_t a) { return pages.at<uint64_t>(a); };
    const uint64_t layout = q(job + 0x10), frame = q(q(q(job + 8) + 0x48) + 0x248);
    if (q(command + 0x60) != image + 0x22d6c00 || q(command) != frame ||
        pages.at<uint32_t>(command + 0x68) || pages.at<uint8_t>(command + 0x38) ||
        pages.at<uint8_t>(command + 0x40))
        tse::fatal("driving_retarget: command is not a completed owning frame-to-skeleton operation");
    const auto bones = ped.bones();
    if (pages.at<uint32_t>(command + 0x28) != bones.size())
        tse::fatal("driving_retarget: native/cache skeleton counts differ");
    const uint64_t dofs = q(layout), map = q(command + 8), hierarchy = q(command + 0x10);
    std::map<uint16_t, tse::FrameLayout::Entry> byOffset;
    std::vector<tse::FrameDof> signatureDofs;
    const uint32_t count = pages.at<uint32_t>(layout + 0x10);
    if (!count || count > 65535) tse::fatal("driving_retarget: invalid native frame layout size");
    for (uint32_t i = 0; i < count; ++i) {
        const auto entry = pages.at<tse::FrameLayout::Entry>(dofs + 6 * i);
        if (!byOffset.emplace(entry.offset, entry).second) tse::fatal("driving_retarget: duplicate native DOF offset");
        signatureDofs.push_back({entry.track, entry.id, entry.kind});
    }
    if (tse::dofSignature(signatureDofs) != pages.at<uint32_t>(layout + 0xc))
        tse::fatal("driving_retarget: native frame layout signature differs");
    // Native22d6cb1..22d7333: three padded offset/bone tables for translation, rotation and scale.
    uint64_t table = map + 0x10;
    size_t mapped = 0;
    std::set<uint16_t> rotations;
    for (uint8_t track = 0; track < 3; ++track) {
        const uint16_t entries = pages.at<uint16_t>(map + 2 * track);
        for (uint16_t i = 0; i < entries; ++i) {
            const uint16_t offset = pages.at<uint16_t>(table + 4 * i);
            const uint16_t bone = pages.at<uint16_t>(table + 4 * i + 2);
            const auto found = byOffset.find(offset);
            if (bone >= bones.size() || found == byOffset.end() || found->second.id != bones[bone].tag ||
                found->second.track != track || found->second.kind != uint8_t(track == 1))
                tse::fatal("driving_retarget: native bone tag/order differs from peds.tsc");
            if (track == 1) rotations.insert(bone);
            ++mapped;
        }
        table += ((uint32_t(entries) + 3) & ~3u) * 4;
    }
    if (rotations.size() != bones.size()) tse::fatal("driving_retarget: incomplete native rotation/bone mapping");
    // Native22d7380..22d77f9 consumes four child/parent pairs per eight rounded hierarchy words.
    const uint32_t hierarchyWords = pages.at<uint32_t>(command + 0x30);
    if (hierarchyWords > bones.size() * 8) tse::fatal("driving_retarget: invalid native hierarchy size");
    const uint32_t pairs = ((hierarchyWords + 7) / 8) * 4;
    std::set<uint16_t> children;
    for (uint32_t i = 0; i < pairs; ++i) {
        const uint16_t child = pages.at<uint16_t>(hierarchy + 4 * i);
        const uint16_t parent = pages.at<uint16_t>(hierarchy + 4 * i + 2);
        if (child >= bones.size() || parent >= child || bones[child].parent != parent)
            tse::fatal("driving_retarget: native/cache bone parents differ");
        children.insert(child);
    }
    if (bones.empty() || bones[0].parent != -1 || children.size() + 1 != bones.size())
        tse::fatal("driving_retarget: incomplete native hierarchy");
    const uint64_t defaults = q(command + 0x18), matrices = q(command + 0x20);
    std::vector<tse::Mat34> source(bones.size());
    for (size_t i = 0; i < bones.size(); ++i) {
        const auto local = pages.at<std::array<float, 16>>(defaults + 64 * i);
        if (std::memcmp(local.data() + 12, bones[i].trans, 12))
            tse::fatal("driving_retarget: native/cache default bone translations differ");
        // Native22d733c: object matrices follow the local array; axes/translation are native rows.
        const auto object = pages.at<std::array<float, 16>>(matrices + 64 * (bones.size() + i));
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c) {
                const float value = object[4 * c + r];
                if (!std::isfinite(value)) tse::fatal("driving_retarget: nonfinite composed matrix");
                source[i].m[4 * r + c] = value;
            }
    }
    std::printf("native composed source: job=%#llx command=%#llx matrices=%#llx bones=%zu "
                "tag-map=%zu hierarchy=%u default-translations=%zu; no solver/seat-placement proof\n",
                (unsigned long long)job, (unsigned long long)command, (unsigned long long)matrices,
                bones.size(), mapped, pairs, 3 * bones.size());
    return source;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    const bool composed = std::strcmp(argv[2], "--composed") == 0;
    if (composed ? (argc < 8 || argc > 10) : argc > 6) return 2;
    simd::setcsr(simd::getcsr() | 0x8040);
    const int mapArgument = composed ? 7 : 3, heroArgument = mapArgument + 1, positionsArgument = mapArgument + 2;
    const std::string cacheDir = argv[1], hero = argc > heroArgument ? argv[heroArgument] : "peter";
    if (hero != "peter" && hero != "miles") return 2;
    const tse::Cache cache(cacheDir);
    const tse::CacheFile skeleton(cacheDir + "/peds.tsc");
    const tse::PedModel ped(cache, cacheDir + "/peds.tsc");
    std::unique_ptr<tse::ClipSet> clips;
    std::unique_ptr<tse::PedComposer> composer;
    std::vector<tse::Mat34> heldSource;
    if (composed) heldSource = composedPose(argv[3], std::stoull(argv[4], nullptr, 0),
                                           std::stoull(argv[5], nullptr, 0), std::stoull(argv[6], nullptr, 0), ped);
    else {
        clips = std::make_unique<tse::ClipSet>(argv[2]);
        composer = std::make_unique<tse::PedComposer>(ped, *clips);
    }
    const msm2::assets::Archives archives("/home/adityas/Games/MSM2");
    const std::string path = msm2::animgraph::HeroModel(hero);
    const auto model = msm2::assets::LoadModel(archives, path);
    const msm2::pose::Rig rig(archives.Extract(path));
    const tse::DrivingRetargeter retarget(skeleton, model, rig, argv[mapArgument]);
    auto rest = ped.restPose();
    std::map<std::string, size_t> names;
    const auto bones = ped.bones();
    for (size_t i = 0; i < bones.size(); ++i) {
        const std::string name = skeleton.str(bones[i].name);
        names[name] = i;
        if (name == "SKEL_ROOT") std::memcpy(rest[i].rot, std::array<float, 4>{0, 0, 0, 1}.data(), 16);
    }
    std::vector<std::pair<size_t, size_t>> aims;
    std::ifstream mapFile(argv[mapArgument]);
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
    FILE* positions = argc > positionsArgument ? std::fopen(argv[positionsArgument], "w") : nullptr;
    if (argc > positionsArgument && !positions) tse::fatal("driving_retarget: cannot open positions output");
    if (positions) std::fprintf(positions, "clip,sample,kind,joint,parent,x,y,z,name\n");
    uint64_t checks = 0, failed = 0, posed = 0;
    double worst = 0;
    for (size_t clip = 0; clip < (composed ? 1 : clips->clips().size()); ++clip) {
        const char* clipName = composed ? "native_held" : clips->name(uint32_t(clip));
        for (int sample = 0; sample <= (composed ? 1 : 16); ++sample) {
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
            auto source = heldSource;
            if (!composed) {
                const float time = clips->duration(uint32_t(clip)) * (sample / 16.f);
                auto sourceLocal = rest;
                const tse::PedComposer::Layer layer{{uint32_t(clip), 0, 0}, {1, 0, 0}, 1, time, 1};
                composer->pose({&layer, 1}, sourceLocal);
                source = ped.boneWorld(sourceLocal, tse::Mat34::identity());
            }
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
                                                  clipName, sample, i, tr[i], rootWant[i]);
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
                        std::printf("%s sample%d %s->%s angle %.6f\n", clipName, sample,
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

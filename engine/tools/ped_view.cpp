// tse_ped_view: renders the player ped (<cache>/peds.tsc) at a GTA position and heading, in its rest pose or a clip
// pose (<cache>/clips.tsc), seen from a camera --dist m in front of it at chest height.
//   tse_ped_view <cache> <ipl_active.txt> x y z heading out.png [--dist m] [--cond HHMM_WEATHER] [--clip dict clip seconds]
//                [--yaw degrees]   (camera orbit around the ped, 0 = in front)
#include <cmath>
#include <cstdio>
#include <string>

#include "tse/anim.h"
#include "tse/gta_image.h"
#include "tse/renderer.h"
#include "tse/simd.h"

using namespace tse;

int main(int argc, char** argv) {
    simd::setcsr(kGtaMxcsr);
    if (argc < 8) fatal("usage: tse_ped_view <cache> <ipl_active.txt> x y z heading out.png [--dist m] [--cond HHMM_WEATHER] [--clip dict clip s] [--yaw deg]");
    std::string dir = argv[1];
    Cache cache(dir);
    auto groups = readIplGroups(argv[2]);
    Vec3 pos{std::stof(argv[3]), std::stof(argv[4]), std::stof(argv[5])};
    float heading = std::stof(argv[6]), dist = 2.5f, yaw = 0;
    std::string dict, clip;
    float clipT = 0;
    Conditions cond;
    cond.hour = 13, cond.minute = 0, cond.weather = "EXTRASUNNY";
    for (int i = 8; i < argc; i++) {
        std::string k = argv[i];
        if (k == "--dist") dist = std::stof(argv[++i]);
        else if (k == "--yaw") yaw = std::stof(argv[++i]);
        else if (k == "--cond") {
            std::string v = argv[++i];
            cond.hour = std::stoi(v.substr(0, 2)), cond.minute = std::stoi(v.substr(2, 2)), cond.weather = v.substr(5);
        } else if (k == "--clip") dict = argv[++i], clip = argv[++i], clipT = std::stof(argv[++i]);
        else fatal("unknown option " + k);
    }
    PedModel ped(cache, dir + "/peds.tsc");
    std::vector<BoneLocal> pose = ped.restPose();
    if (!clip.empty()) {
        ClipSet clips(dir + "/clips.tsc");
        PedComposer composer(ped, clips);
        const uint32_t c = clips.find(dict, clip);
        const PedComposer::Layer layer{{c, c, c}, {1, 0, 0}, 1, clipT, 1};
        composer.pose({&layer, 1}, pose);
    }
    float h = heading * 3.14159265f / 180.0f, ch = std::cos(h), sh = std::sin(h);
    Mat34 toWorld{{ch, -sh, 0, pos.x, sh, ch, 0, pos.y, 0, 0, 1, pos.z}};
    std::vector<SkinnedMesh> meshes;
    ped.skin(ped.boneWorld(pose, toWorld), meshes);
    size_t verts = 0;
    for (const auto& m : meshes) verts += m.verts.size();
    float a = h + yaw * 3.14159265f / 180.0f;
    Vec3 dir3{-std::sin(a), std::cos(a), 0};
    Camera cam{{pos.x + dir3.x * dist, pos.y + dir3.y * dist, pos.z + 0.3f}, {pos.x, pos.y, pos.z + 0.1f}, 50.0f, 960, 960};
    Renderer r(cache, groups);
    RenderStats st = r.render(cam, cond, argv[7], meshes);
    std::printf("%s: %zu meshes, %zu vertices, %u bones; draws %u, triangles %u\n", argv[7], meshes.size(), verts, ped.header().boneCount, st.draws,
                st.triangles);
    return 0;
}

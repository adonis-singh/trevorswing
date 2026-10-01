// tse_ped_view: renders the player ped (<cache>/peds.tsc) in its rest pose at a GTA position and heading, seen from
// a camera dist m in front at chest height.
//   tse_ped_view <cache> <ipl_active.txt> x y z heading out.png [dist] [HHMM_WEATHER]
#include <cmath>
#include <cstdio>
#include <string>

#include "tse/ped.h"
#include "tse/renderer.h"

using namespace tse;

int main(int argc, char** argv) {
    if (argc < 8) fatal("usage: tse_ped_view <cache> <ipl_active.txt> x y z heading out.png [dist] [HHMM_WEATHER]");
    Cache cache(argv[1]);
    auto groups = readIplGroups(argv[2]);
    Vec3 pos{std::stof(argv[3]), std::stof(argv[4]), std::stof(argv[5])};
    float heading = std::stof(argv[6]), dist = argc > 8 ? std::stof(argv[8]) : 2.5f;
    Conditions cond;
    cond.hour = 13, cond.minute = 0, cond.weather = "EXTRASUNNY";
    if (argc > 9) {
        std::string v = argv[9];
        cond.hour = std::stoi(v.substr(0, 2)), cond.minute = std::stoi(v.substr(2, 2)), cond.weather = v.substr(5);
    }
    PedModel ped(cache, std::string(argv[1]) + "/peds.tsc");
    float h = heading * 3.14159265f / 180.0f, ch = std::cos(h), sh = std::sin(h);
    Mat34 toWorld{{ch, -sh, 0, pos.x, sh, ch, 0, pos.y, 0, 0, 1, pos.z}};
    std::vector<SkinnedMesh> meshes;
    ped.skin(ped.boneWorld(ped.restPose(), toWorld), meshes);
    size_t verts = 0;
    for (const auto& m : meshes) verts += m.verts.size();
    Vec3 fwd{-sh, ch, 0};
    Camera cam{{pos.x + fwd.x * dist, pos.y + fwd.y * dist, pos.z + 0.3f}, {pos.x, pos.y, pos.z + 0.1f}, 50.0f, 960, 960};
    Renderer r(cache, groups);
    RenderStats st = r.render(cam, cond, argv[7], meshes);
    std::printf("%s: %zu meshes, %zu vertices, %u bones; draws %u, triangles %u\n", argv[7], meshes.size(), verts, ped.header().boneCount, st.draws,
                st.triangles);
    return 0;
}

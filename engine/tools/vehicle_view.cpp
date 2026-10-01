// tse_vehicle_view: renders an imported vehicle (<cache>/vehmodels.tsc) at a GTA position and heading, wheels at rest,
// seen from a camera --dist m away at --yaw degrees around it (0 = in front).
//   tse_vehicle_view <cache> <ipl_active.txt> model x y z heading out.png [--dist m] [--yaw degrees] [--cond HHMM_WEATHER]
#include <cmath>
#include <cstdio>
#include <string>

#include "tse/renderer.h"
#include "tse/vehicle.h"

using namespace tse;

int main(int argc, char** argv) {
    if (argc < 9) fatal("usage: tse_vehicle_view <cache> <ipl_active.txt> model x y z heading out.png [--dist m] [--yaw deg] [--cond HHMM_WEATHER]");
    std::string dir = argv[1];
    Cache cache(dir);
    auto groups = readIplGroups(argv[2]);
    std::string name = argv[3];
    Vec3 pos{std::stof(argv[4]), std::stof(argv[5]), std::stof(argv[6])};
    float heading = std::stof(argv[7]), dist = 6.0f, yaw = 30;
    Conditions cond;
    cond.hour = 13, cond.minute = 0, cond.weather = "EXTRASUNNY";
    for (int i = 9; i < argc; i++) {
        std::string k = argv[i];
        if (k == "--dist") dist = std::stof(argv[++i]);
        else if (k == "--yaw") yaw = std::stof(argv[++i]);
        else if (k == "--cond") {
            std::string v = argv[++i];
            cond.hour = std::stoi(v.substr(0, 2)), cond.minute = std::stoi(v.substr(2, 2)), cond.weather = v.substr(5);
        } else fatal("unknown option " + k);
    }
    veh::VehicleModels models(cache, dir + "/vehmodels.tsc");
    int m = models.find(name);
    float h = heading * 3.14159265f / 180.0f, ch = std::cos(h), sh = std::sin(h);
    Mat34 toWorld{{ch, -sh, 0, pos.x, sh, ch, 0, pos.y, 0, 0, 1, pos.z}};
    std::vector<SkinnedMesh> meshes;
    models.pose(m, toWorld, {}, meshes);
    size_t verts = 0;
    for (const auto& s : meshes) verts += s.verts.size();
    float a = h + yaw * 3.14159265f / 180.0f;
    Vec3 dir3{-std::sin(a), std::cos(a), 0};
    Camera cam{{pos.x + dir3.x * dist, pos.y + dir3.y * dist, pos.z + 1.2f}, {pos.x, pos.y, pos.z + 0.3f}, 50.0f, 960, 960};
    Renderer r(cache, groups);
    RenderStats st = r.render(cam, cond, argv[8], meshes);
    std::printf("%s: %s, %zu meshes, %zu vertices, %zu parts; draws %u, triangles %u\n", argv[8], name.c_str(), meshes.size(), verts,
                models.parts(m).size(), st.draws, st.triangles);
    return 0;
}

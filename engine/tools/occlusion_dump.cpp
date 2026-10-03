// Writes the engine's occlusion buffer (src/render/occlusion.h) at oracle cameras: <out_dir>/<name>.f32 (128 x 72
// floats, row-major, y down) and one line per camera with the occluders drawn. With --ipl also <name>.entities: per
// entity of the LOD walk (lodScale per level, default 1), "index visible" from the main view's box test.
// engine/tools/occlusion_oracle.py compares them with GTA's buffer and visible list.
// Usage: tse_occlusion_dump <cache_dir> <cameras.txt> <out_dir> [--ipl ipl_active.txt] [--lod-scale s0,..,s6] [name...]
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <string>

#include "occlusion.h"

int main(int argc, char** argv) {
    if (argc < 4) tse::fatal("usage: tse_occlusion_dump <cache_dir> <cameras.txt> <out_dir> [--ipl file] [--lod-scale s0,..,s6] [name...]");
    tse::Cache cache(argv[1]);
    tse::Occlusion occ(cache);
    std::unique_ptr<tse::WorldView> world;
    std::array<float, 7> lodScale{1, 1, 1, 1, 1, 1, 1};
    std::set<std::string> only;
    for (int i = 4; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--ipl" && i + 1 < argc) world = std::make_unique<tse::WorldView>(cache, tse::readIplGroups(argv[++i]));
        else if (a == "--lod-scale" && i + 1 < argc) {
            std::istringstream ss(argv[++i]);
            for (float& s : lodScale) {
                ss >> s;
                ss.ignore(1);
            }
        } else only.insert(a);
    }
    std::ifstream in(argv[2]);
    if (!in) tse::fatal(std::string("cannot read ") + argv[2]);
    std::filesystem::create_directories(argv[3]);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string name;
        tse::Camera c{};
        ss >> name >> c.eye.x >> c.eye.y >> c.eye.z >> c.target.x >> c.target.y >> c.target.z >> c.vfovDeg >> c.width >> c.height;
        if (!only.empty() && !only.count(name)) continue;
        occ.build(c);
        std::string base = std::string(argv[3]) + "/" + name;
        std::ofstream(base + ".f32", std::ios::binary).write(reinterpret_cast<const char*>(occ.pixels().data()), occ.pixels().size_bytes());
        std::printf("%s: %u boxes, %u models, %u triangles\n", name.c_str(), occ.boxes, occ.models, occ.triangles);
        if (!world) continue;
        std::ofstream ents(base + ".entities");
        for (const tse::VisibleEntity& v : world->visibleEntities(c.eye, lodScale)) {
            const auto& e = world->entities[v.entity];
            ents << v.entity << ' ' << occ.entity(world->matrices[v.entity], world->archetypes[e.archetype]) << '\n';
        }
    }
}

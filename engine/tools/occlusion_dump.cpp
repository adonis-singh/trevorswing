// Writes the engine's occlusion buffer (src/render/occlusion.h) at oracle cameras: <out_dir>/<name>.f32 (128 x 72
// floats, row-major, y down) and one line per camera with the occluders drawn. engine/tools/occlusion_oracle.py
// compares them with GTA's buffer.
// Usage: tse_occlusion_dump <cache_dir> <cameras.txt> <out_dir> [name...]
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "occlusion.h"

int main(int argc, char** argv) {
    if (argc < 4) tse::fatal("usage: tse_occlusion_dump <cache_dir> <cameras.txt> <out_dir> [name...]");
    tse::Cache cache(argv[1]);
    tse::Occlusion occ(cache);
    std::set<std::string> only(argv + 4, argv + argc);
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
        std::ofstream out(std::string(argv[3]) + "/" + name + ".f32", std::ios::binary);
        out.write(reinterpret_cast<const char*>(occ.pixels().data()), occ.pixels().size_bytes());
        std::printf("%s: %u boxes, %u models, %u triangles\n", name.c_str(), occ.boxes, occ.models, occ.triangles);
    }
}

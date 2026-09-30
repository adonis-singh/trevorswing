// Renders the imported world from a list of cameras to PNGs.
// Usage: tse_render_views <cache_dir> <ipl_active.txt> <cameras.txt> <out_dir> [name...]
// cameras.txt lines: name ex ey ez tx ty tz vfov width height [reference image]   ('#' comments)
#include <chrono>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "tse/renderer.h"

int main(int argc, char** argv) {
    if (argc < 5) tse::fatal("usage: tse_render_views <cache_dir> <ipl_active.txt> <cameras.txt> <out_dir> [name...]");
    tse::Cache cache(argv[1]);
    std::set<std::string> only(argv + 5, argv + argc);
    tse::Renderer r(cache, tse::readIplGroups(argv[2]));
    std::ifstream in(argv[3]);
    if (!in) tse::fatal(std::string("cannot read ") + argv[3]);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        std::string name;
        tse::Camera c;
        ss >> name >> c.eye.x >> c.eye.y >> c.eye.z >> c.target.x >> c.target.y >> c.target.z >> c.vfovDeg >> c.width >> c.height;
        if (!ss) tse::fatal("bad camera line: " + line);
        if (!only.empty() && !only.count(name)) continue;
        auto t0 = std::chrono::steady_clock::now();
        std::string out = std::string(argv[4]) + "/" + name + ".png";
        tse::RenderStats s = r.render(c, out);
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("%s: %u entities, %u draws (%u blended), %u triangles, %.0f ms -> %s\n", name.c_str(), s.entities, s.draws, s.blendedDraws,
                    s.triangles, ms, out.c_str());
    }
    return 0;
}

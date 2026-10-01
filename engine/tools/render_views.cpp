// Renders the imported world from a list of cameras to PNGs, once per time of day and weather.
// Usage: tse_render_views [--sky sky.txt] <cache_dir> <ipl_active.txt> <cameras.txt> <out_dir> <HHMM_WEATHER,...> [name...]
// cameras.txt lines: name ex ey ez tx ty tz vfov width height [reference]   ('#' comments)
// sky.txt lines: name HHMM_WEATHER skyTime noisePhaseX noisePhaseY, the sky cloud state GTA had at that shot
// (engine/tools/gta_lights_peek.py sky_state); with --sky every rendered shot must have a line.
// Output: <out_dir>/<name>/<HHMM>_<WEATHER>.png, the layout of data/gta/oracle_shots.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "tse/renderer.h"

int main(int argc, char** argv) {
    std::map<std::string, std::array<float, 3>> sky;
    bool haveSky = argc > 2 && std::strcmp(argv[1], "--sky") == 0;
    if (haveSky) {
        std::ifstream sf(argv[2]);
        if (!sf) tse::fatal(std::string("cannot read ") + argv[2]);
        for (std::string line; std::getline(sf, line);) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ss(line);
            std::string name, tag;
            std::array<float, 3> v;
            ss >> name >> tag >> v[0] >> v[1] >> v[2];
            if (!ss) tse::fatal("bad sky line: " + line);
            sky[name + " " + tag] = v;
        }
        argc -= 2, argv += 2;
    }
    if (argc < 6) tse::fatal("usage: tse_render_views [--sky sky.txt] <cache_dir> <ipl_active.txt> <cameras.txt> <out_dir> <HHMM_WEATHER,...> [name...]");
    std::vector<std::pair<std::string, tse::Conditions>> conds;
    std::stringstream cs(argv[5]);
    for (std::string tok; std::getline(cs, tok, ',');) {
        if (tok.size() < 6 || tok[4] != '_') tse::fatal("bad condition " + tok + " (want HHMM_WEATHER)");
        tse::Conditions c;
        c.hour = std::stoi(tok.substr(0, 2)), c.minute = std::stoi(tok.substr(2, 2));
        c.weather = tok.substr(5);
        conds.push_back({tok, c});
    }
    tse::Cache cache(argv[1]);
    std::set<std::string> only(argv + 6, argv + argc);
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
        std::filesystem::create_directories(std::string(argv[4]) + "/" + name);
        for (const auto& [tag, base] : conds) {
            tse::Conditions cond = base;
            if (haveSky) {
                auto it = sky.find(name + " " + tag);
                if (it == sky.end()) tse::fatal("no sky line for " + name + " " + tag);
                cond.skyTime = it->second[0], cond.noisePhase = {it->second[1], it->second[2]};
            }
            auto t0 = std::chrono::steady_clock::now();
            std::string out = std::string(argv[4]) + "/" + name + "/" + tag + ".png";
            tse::RenderStats s = r.render(c, cond, out);
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::printf("%s %s: %u entities, %u draws (%u decal/alpha), %u tris, ev %.2f lum %.3f, gpu resident %.2f GiB, uploaded %.2f GiB, "
                        "evictions %u/%u, %u lights, %u lod lights, %u light sprites, %.0f ms\n",
                        name.c_str(), tag.c_str(), s.entities, s.draws, s.decalDraws, s.triangles, s.exposureEv, s.sceneLuminance,
                        s.gpuResidentBytes / 1073741824.0, s.uploadedBytes / 1073741824.0, s.drawableEvictions, s.textureEvictions, s.lights, s.lodLights,
                        s.lightSprites, ms);
            std::fflush(stdout);
        }
    }
    return 0;
}

// Renders the imported world from a list of cameras to PNGs, once per time of day and weather.
// Usage: tse_render_views [--sky sky.txt] [--hats hats.txt] [--wet wet.txt] [--days N] <cache_dir> <ipl_active.txt> <cameras.txt> <out_dir> <HHMM_WEATHER,...> [name...]
// cameras.txt lines: name ex ey ez tx ty tz vfov width height [reference]   ('#' comments)
// sky.txt lines: name HHMM_WEATHER noisePhaseX noisePhaseY, the sky cloud state GTA had at that shot
// (engine/tools/gta_lights_peek.py sky_state); with --sky every rendered shot must have a line.
// hats.txt lines: name HHMM_WEATHER, the frag count, per frag active angle[3] uv[6], the layer count, per layer alpha:
// GTA's cloud hat state at that shot (gta_lights_peek.py hat_state, decoded by cloud_oracle.py); with --hats every
// rendered shot must have a line.
// wet.txt lines: name HHMM_WEATHER wetness, CWeather's ground wetness at that shot; with --wet every rendered shot must
// have a line.
// --days: the game clock date as days since 2000-01-01 (the moon orbit, cloud scroll and lunar phase depend on it;
// default Conditions::daysSince2000).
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
    std::map<std::string, std::array<float, 2>> sky;
    std::map<std::string, tse::CloudHatState> hats;
    std::map<std::string, float> wet;
    bool haveSky = false, haveHats = false, haveWet = false;
    int days = tse::Conditions{}.daysSince2000;
    auto readLines = [](const char* path, auto&& each) {
        std::ifstream f(path);
        if (!f) tse::fatal(std::string("cannot read ") + path);
        for (std::string line; std::getline(f, line);) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ss(line);
            std::string name, tag;
            ss >> name >> tag;
            each(name + " " + tag, ss, line);
        }
    };
    while (argc > 2 && (std::strcmp(argv[1], "--sky") == 0 || std::strcmp(argv[1], "--hats") == 0 || std::strcmp(argv[1], "--wet") == 0 ||
                        std::strcmp(argv[1], "--days") == 0)) {
        if (std::strcmp(argv[1], "--days") == 0) {
            days = std::stoi(argv[2]);
        } else if (std::strcmp(argv[1], "--wet") == 0) {
            haveWet = true;
            readLines(argv[2], [&](const std::string& key, std::istringstream& ss, const std::string& line) {
                float v;
                ss >> v;
                if (!ss) tse::fatal("bad wet line: " + line);
                wet[key] = v;
            });
        } else if (std::strcmp(argv[1], "--sky") == 0) {
            haveSky = true;
            readLines(argv[2], [&](const std::string& key, std::istringstream& ss, const std::string& line) {
                std::array<float, 2> v;
                ss >> v[0] >> v[1];
                if (!ss) tse::fatal("bad sky line: " + line);
                sky[key] = v;
            });
        } else {
            haveHats = true;
            readLines(argv[2], [&](const std::string& key, std::istringstream& ss, const std::string& line) {
                tse::CloudHatState h;
                size_t nf, nl;
                ss >> nf;
                h.frags.resize(nf);
                for (auto& f : h.frags) {
                    int active;
                    ss >> active;
                    f.active = active != 0;
                    for (float& v : f.angle) ss >> v;
                    for (float& v : f.uvOffset) ss >> v;
                }
                ss >> nl;
                h.layerAlpha.resize(nl);
                for (float& v : h.layerAlpha) ss >> v;
                if (!ss) tse::fatal("bad hats line: " + line);
                hats[key] = std::move(h);
            });
        }
        argc -= 2, argv += 2;
    }
    if (argc < 6)
        tse::fatal("usage: tse_render_views [--sky sky.txt] [--hats hats.txt] [--days N] <cache_dir> <ipl_active.txt> <cameras.txt> <out_dir> <HHMM_WEATHER,...> [name...]");
    std::vector<std::pair<std::string, tse::Conditions>> conds;
    std::stringstream cs(argv[5]);
    for (std::string tok; std::getline(cs, tok, ',');) {
        if (tok.size() < 6 || tok[4] != '_') tse::fatal("bad condition " + tok + " (want HHMM_WEATHER)");
        tse::Conditions c;
        c.hour = std::stoi(tok.substr(0, 2)), c.minute = std::stoi(tok.substr(2, 2));
        c.weather = tok.substr(5);
        c.daysSince2000 = days;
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
                cond.noisePhase = {it->second[0], it->second[1]};
            }
            if (haveHats) {
                auto it = hats.find(name + " " + tag);
                if (it == hats.end()) tse::fatal("no hats line for " + name + " " + tag);
                cond.hats = it->second;
            }
            if (haveWet) {
                auto it = wet.find(name + " " + tag);
                if (it == wet.end()) tse::fatal("no wet line for " + name + " " + tag);
                cond.wetness = it->second;
            }
            auto t0 = std::chrono::steady_clock::now();
            std::string out = std::string(argv[4]) + "/" + name + "/" + tag + ".png";
            tse::RenderStats s = r.render(c, cond, out);
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::printf("%s %s: %u entities, %u draws (%u decal/alpha), %u tris, ev %.2f lum %.3f, gpu resident %.2f GiB, uploaded %.2f GiB, "
                        "evictions %u/%u, %u lights, %u lod lights, %u light sprites, coronas %u+%u (%u drawn), %.0f ms\n",
                        name.c_str(), tag.c_str(), s.entities, s.draws, s.decalDraws, s.triangles, s.exposureEv, s.sceneLuminance,
                        s.gpuResidentBytes / 1073741824.0, s.uploadedBytes / 1073741824.0, s.drawableEvictions, s.textureEvictions, s.lights, s.lodLights,
                        s.lightSprites, s.entityCoronas, s.lodCoronas, s.coronas, ms);
            std::fflush(stdout);
        }
    }
    return 0;
}

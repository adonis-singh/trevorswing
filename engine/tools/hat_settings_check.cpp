// Compares tse::cloudHatSettings with GTA's cloud hat settings (0x1442d56e0) peeked at oracle shots.
// Usage: tse_hat_settings <cache_dir> <cameras.txt> <sky.txt> <settings.txt>
// cameras.txt and sky.txt as for tse_render_views; settings.txt lines: name HHMM_WEATHER and GTA's 52 floats
// (engine/tools/cloud_oracle.py). Every shot gets the conditions tse_render_views renders it with. Floats 0..50 are
// compared (51, the sun direction's w, is not used by the shaders); exit 1 when any differs by more than 1e-4.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

#include "tse/lighting.h"

int main(int argc, char** argv) {
    if (argc != 5) tse::fatal("usage: tse_hat_settings <cache_dir> <cameras.txt> <sky.txt> <settings.txt>");
    auto lines = [](const char* path, auto&& each) {
        std::ifstream f(path);
        if (!f) tse::fatal(std::string("cannot read ") + path);
        for (std::string line; std::getline(f, line);) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ss(line);
            each(ss, line);
        }
    };
    std::map<std::string, std::array<float, 3>> eye;
    lines(argv[2], [&](std::istringstream& ss, const std::string& line) {
        std::string name;
        std::array<float, 3> e;
        ss >> name >> e[0] >> e[1] >> e[2];
        if (!ss) tse::fatal("bad camera line: " + line);
        eye[name] = e;
    });
    std::map<std::string, float> skyTime;
    lines(argv[3], [&](std::istringstream& ss, const std::string& line) {
        std::string name, tag;
        float t;
        ss >> name >> tag >> t;
        if (!ss) tse::fatal("bad sky line: " + line);
        skyTime[name + " " + tag] = t;
    });
    std::string dir = argv[1];
    tse::CacheFile tcFile(dir + "/timecycle.tsc"), hats(dir + "/cloudhats.tsc");
    tse::Timecycle tc(tcFile);
    float worst = 0.0f;
    lines(argv[4], [&](std::istringstream& ss, const std::string& line) {
        std::string name, tag;
        std::array<float, 52> gta;
        ss >> name >> tag;
        for (float& v : gta) ss >> v;
        if (!ss) tse::fatal("bad settings line: " + line);
        tse::Conditions c;
        c.hour = std::stoi(tag.substr(0, 2)), c.minute = std::stoi(tag.substr(2, 2));
        c.weather = tag.substr(5);
        c.skyTime = skyTime.at(name + " " + tag);
        const auto& e = eye.at(name);
        c.camZ = e[2];
        c.region = tse::urbanWeight(e[0], e[1], e[2]);
        tse::TimecycleFrame f = tc.update(c);
        tse::LightingConstants L = tse::lightingConstants(tc, f, c);
        std::array<float, 52> S = tse::cloudHatSettings(hats, tc, f, L, c);
        float d = 0.0f;
        int at = 0;
        for (int i = 0; i < 51; i++)
            if (std::abs(S[i] - gta[i]) > d) d = std::abs(S[i] - gta[i]), at = i;
        worst = std::max(worst, d);
        std::printf("%-28s %-18s cloudTime %.4f  max|d| %.3g at [%d] (engine %.6g gta %.6g)\n", name.c_str(), tag.c_str(), f.cloudTime, d,
                    at, S[at], gta[at]);
    });
    std::printf("worst %.3g\n", worst);
    return worst > 1e-4f ? 1 : 0;
}

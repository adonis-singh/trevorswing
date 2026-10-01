#include <algorithm>
#include <string>

#include "tse/lighting.h"

namespace tse {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) { return std::tolower(ch); });
    return s;
}

// fn_b2cd00: every field lerped between the keys around t (clamped to the last key), then the derived vec4
// (scattering constant, 0.2 * scattering scale, wrap amount, 1)
std::array<float, 48> evalSet(std::span<const fmt::HatKey> keys, const fmt::HatSet& s, float t) {
    std::array<float, 48> out{};
    for (int f = 0; f < 11; f++) {
        auto k = keys.subspan(s.keyStart[f], s.keyCount[f]);
        size_t i = 1;
        while (i < k.size() && k[i].time <= t) i++;
        float* o = &out[f * 4];
        if (i == k.size()) {
            std::copy_n(k.back().value, 4, o);
            continue;
        }
        float inv = 1.0f / (k[i].time - k[i - 1].time), dt = t - k[i - 1].time;
        for (int j = 0; j < 4; j++) o[j] = (k[i].value[j] - k[i - 1].value[j]) * inv * dt + k[i - 1].value[j];
    }
    out[44] = out[42], out[45] = out[43] * 0.2f, out[46] = out[7], out[47] = 1.0f;
    return out;
}

}  // namespace

std::array<float, 52> cloudHatSettings(const CacheFile& hats, const Timecycle& tc, const TimecycleFrame& f, const LightingConstants& L,
                                       const Conditions& c) {
    auto sets = hats.get<fmt::HatSet>("hatsets");
    auto keys = hats.get<fmt::HatKey>("hatkeys");
    auto settingsOf = [&](std::string_view weather) {
        std::string name = lower(tc.cloudSettings(weather));
        for (const auto& s : sets)
            if (lower(hats.str(s.name)) == name) return evalSet(keys, s, f.cloudTime);
        fatal("cloudhats.tsc has no cloud settings " + name);
    };
    std::array<float, 48> a = settingsOf(c.weather);
    if (!c.nextWeather.empty()) {
        std::array<float, 48> b = settingsOf(c.nextWeather);
        for (int i = 0; i < 48; i++) a[i] = (b[i] - a[i]) * c.weatherBlend + a[i];
    }
    std::array<float, 52> S{};
    std::copy(a.begin(), a.end(), S.begin());

    float sunW = f.sm.sunWeight, moonW = f.sm.moonWeight;
    float k = moonW == 0.0f ? 1.0f : L.lunarCycle[1] * 0.5f + 0.5f;
    const char* rgb[4] = {"r", "g", "b", "r"};
    for (int i = 0; i < 4; i++) {
        float v = sunW * f.kf[tc.var(std::string("sky_sun_col_") + rgb[i])] + moonW * f.kf[tc.var(std::string("sky_moon_col_") + rgb[i])];
        S[12 + i] = k * v * v;
    }
    S[45] *= k;
    const auto& dir = sunW > 0.0f ? f.sm.sunDir : f.sm.moonDir;
    std::copy(dir.begin(), dir.end(), S.begin() + 48);
    return S;
}

}  // namespace tse

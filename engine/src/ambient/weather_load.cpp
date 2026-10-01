// The CWeather object built from weather.xml (timecycle.tsc section xmlkv: flattened path = value pairs).
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#include "tse/cache.h"
#include "tse/weather.h"

namespace tse::ambient {

namespace {

uint32_t joaat(const std::string& s) {
    uint32_t h = 0;
    for (unsigned char c : s) {
        h += c >= 'A' && c <= 'Z' ? c + 32 : c;
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

// weather.xml:/<list>[0]/Item[i]/<field>... -> items[i][field...]
using Items = std::map<int, std::map<std::string, std::string>>;

void collect(const std::string& key, const std::string& value, const std::string& list, Items& items) {
    std::string prefix = "weather.xml:/" + list + "[0]/Item[";
    if (!key.starts_with(prefix)) return;
    size_t close = key.find("]/", prefix.size());
    int i = std::atoi(key.c_str() + prefix.size());
    items[i][key.substr(close + 2)] = value;
}

const std::string& field(const std::map<std::string, std::string>& item, const std::string& name) {
    auto it = item.find(name);
    if (it == item.end()) fatal("weather.xml: item without " + name);
    return it->second;
}

float number(const std::map<std::string, std::string>& item, const std::string& name) {
    return std::strtof(field(item, name + "[0]@value").c_str(), nullptr);
}

constexpr const char* kWater[19] = {
    "RippleBumpiness", "RippleMinBumpiness", "RippleMaxBumpiness", "RippleBumpinessWindScale", "RippleSpeed",
    "RippleDisturb", "RippleVelocityTransfer", "OceanBumpiness", "DeepOceanScale", "OceanNoiseMinAmplitude",
    "OceanWaveAmplitude", "ShoreWaveAmplitude", "OceanWaveWindScale", "ShoreWaveWindScale", "OceanWaveMinAmplitude",
    "ShoreWaveMinAmplitude", "OceanWaveMaxAmplitude", "ShoreWaveMaxAmplitude", "OceanFoamIntensity"};

}  // namespace

void weatherLoad(Weather& w, std::vector<std::string>& names, const CacheFile& timecycle) {
    Items types, cycles;
    for (const auto& kv : timecycle.get<std::array<uint32_t, 2>>("xmlkv")) {
        std::string k = timecycle.str(kv[0]), v = timecycle.str(kv[1]);
        collect(k, v, "WeatherTypes", types);
        collect(k, v, "WeatherCycles", cycles);
    }
    if (types.empty() || types.size() > 32) fatal("weather.xml: " + std::to_string(types.size()) + " weather types");
    if (cycles.empty() || cycles.size() > 256) fatal("weather.xml: " + std::to_string(cycles.size()) + " cycle entries");

    w = Weather{};
    names.clear();
    std::map<std::string, uint32_t> index;
    for (const auto& [i, item] : types) {
        WeatherType& t = w.types[names.size()];
        const std::string& name = field(item, "Name[0]");
        index[name] = static_cast<uint32_t>(names.size());
        names.push_back(name);
        t.hash = joaat(name);
        t.sun = number(item, "Sun"), t.cloud = number(item, "Cloud");
        t.windMin = number(item, "WindMin"), t.windMax = number(item, "WindMax");
        t.rain = number(item, "Rain"), t.snow = number(item, "Snow"), t.snowMist = number(item, "SnowMist");
        t.fog = number(item, "Fog");
        t.lightning = field(item, "Lightning[0]@value") == "true";
        t.sandstorm = field(item, "Sandstorm[0]@value") == "true";
        for (int k = 0; k < 19; k++) t.water[k] = number(item, kWater[k]);
        const std::string& file = field(item, "TimeCycleFilename[0]");
        if (file.size() >= sizeof t.timecycleFile) fatal("weather.xml: TimeCycleFilename too long: " + file);
        std::memcpy(t.timecycleFile, file.c_str(), file.size() + 1);
        t.cloudHash = joaat(field(item, "CloudSettingsName[0]"));
    }
    w.numTypes = static_cast<uint32_t>(names.size());
    for (const auto& [i, item] : cycles) {
        auto it = index.find(field(item, "CycleName[0]"));
        if (it == index.end()) fatal("weather.xml: cycle entry " + field(item, "CycleName[0]") + " is not a weather type");
        w.cycleType[w.cycleLen] = static_cast<uint8_t>(it->second);
        w.cycleMult[w.cycleLen] = static_cast<uint8_t>(number(item, "TimeMult"));
        w.cycleLen++;
    }
    std::map<std::string, float> visual;
    auto values = timecycle.get<float>("visualvalues");
    for (const auto& v : timecycle.get<fmt::TcVisual>("visual"))
        if (v.valueCount == 1) visual[timecycle.str(v.key)] = values[v.valueStart];
    auto setting = [&](const std::string& key) {
        auto it = visual.find(key);
        if (it == visual.end()) fatal("visualsettings.dat: no " + key);
        return it->second;
    };
    w.cycleBaseMs = static_cast<uint32_t>(setting("weather.CycleDuration") * 1000.0f);
    w.durationMs = w.cycleMult[0] * w.cycleBaseMs;
    w.cloudChangeSameCloudChance = setting("weather.ChangeCloudOnSameCloudTypeChance");
    w.cloudChangeSameTypeChance = setting("weather.ChangeCloudOnSameWeatherTypeChance");
    w.overrideType = -1, w.forcedNext = -1, w.forcedType = -1;
    w.windOverride = w.rainOverride = w.snowOverride = w.snowMistOverride = -0.01f;
}

}  // namespace tse::ambient

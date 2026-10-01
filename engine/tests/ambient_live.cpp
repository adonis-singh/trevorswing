// Live check of the clock and weather cycle ports against peeks of a running GTA (engine/tools/weather_peek.py).
// From each sample, the ported clockUpdate and weatherUpdate run one step to the next sample's game timer
// (the cycle adds frameMs to the cycle time and the clock catches up whole minutes from the timer, so one step
// equals the game's many frames), and the clock and the cycle state must equal the next sample.
//   tse_ambient_live data/recordings/gta/weather_peek.json data/engine/cache/timecycle.tsc
#include <tse/cache.h>
#include <tse/clock.h>
#include <tse/weather.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace tse::ambient;

namespace {

using Sample = std::map<std::string, std::vector<uint8_t>>;

std::vector<Sample> readPeek(const char* path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error(std::string("cannot open ") + path);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string s = ss.str();
    std::vector<Sample> out;
    size_t p = 0;
    while ((p = s.find('{', p)) != std::string::npos) {
        size_t end = s.find('}', p);
        Sample sm;
        size_t q = p;
        while ((q = s.find('"', q + 1)) < end) {
            size_t k = s.find('"', q + 1);
            std::string key = s.substr(q + 1, k - q - 1);
            size_t v = s.find_first_not_of(": ", k + 1);
            q = s.find_first_of(",}", v) - 1;
            if (s[v] == '"') {
                std::string hex = s.substr(v + 1, q - v - 1);
                std::vector<uint8_t> bytes(hex.size() / 2);
                for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = std::stoi(hex.substr(i * 2, 2), nullptr, 16);
                sm[key] = bytes;
            }
        }
        out.push_back(sm);
        p = end;
    }
    return out;
}

template <class T>
T at(const std::vector<uint8_t>& b, size_t off) {
    if (off + sizeof(T) > b.size()) throw std::runtime_error("peek region too short");
    T v;
    std::memcpy(&v, b.data() + off, sizeof(T));
    return v;
}

Clock clockOf(const Sample& s) {
    const auto& b = s.at("clock");  // img+0x4712780
    Clock c;
    c.timeSet = at<uint8_t>(b, 0x08);
    c.mode = at<int32_t>(b, 0x0c);
    c.msPerMinute = at<int32_t>(b, 0xe0);
    c.weekday = at<int32_t>(b, 0xf0);
    c.day = at<int32_t>(b, 0xf4);
    c.month = at<int32_t>(b, 0xf8);
    c.year = at<int32_t>(b, 0xfc);
    c.hour = at<int32_t>(b, 0x100);
    c.minute = at<int32_t>(b, 0x104);
    c.second = at<int32_t>(b, 0x108);
    c.lastMinuteMs = at<uint32_t>(b, 0x110);
    c.msInMinute = at<uint32_t>(b, 0x114);
    c.stopped = at<uint8_t>(b, 0x11c);
    c.paused = at<uint8_t>(b, 0x11d);
    c.totalSeconds = at<int32_t>(b, 0x120);
    c.msAdvanced = at<float>(b, 0x124);
    return c;
}

Weather weatherOf(const Sample& s) {
    const auto& b = s.at("weather");
    if (b.size() != sizeof(Weather)) throw std::runtime_error("weather region is not 0x1cb0 bytes");
    Weather w;
    std::memcpy(&w, b.data(), sizeof w);
    return w;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) throw std::runtime_error("usage: tse_ambient_live weather_peek.json timecycle.tsc");
    std::vector<Sample> samples = readPeek(argv[1]);
    if (samples.size() < 2) throw std::runtime_error("need at least 2 samples");
    int checks = 0, bad = 0;
    auto check = [&](const std::string& what, double port, double game) {
        ++checks;
        if (port != game) {
            ++bad;
            std::printf("%s: port %.9g game %.9g\n", what.c_str(), port, game);
        }
    };

    // weather.xml through the loader against the live object.
    tse::CacheFile timecycle(argv[2]);
    Weather loaded;
    std::vector<std::string> names;
    weatherLoad(loaded, names, timecycle);
    Weather live = weatherOf(samples[0]);
    check("numTypes", loaded.numTypes, live.numTypes);
    for (uint32_t i = 0; i < live.numTypes; i++) {
        const WeatherType &p = loaded.types[i], &g = live.types[i];
        std::string n = "type " + names[i] + " ";
        check(n + "hash", p.hash, g.hash);
        const float* pf = &p.sun;
        const float* gf = &g.sun;
        for (int k = 0; k < 8; k++) check(n + "float " + std::to_string(k), pf[k], gf[k]);
        check(n + "lightning", p.lightning, g.lightning);
        check(n + "sandstorm", p.sandstorm, g.sandstorm);
        for (int k = 0; k < 19; k++) check(n + "water " + std::to_string(k), p.water[k], g.water[k]);
        check(n + "timecycleFile", std::strcmp(p.timecycleFile, g.timecycleFile), 0);
        check(n + "cloudHash", p.cloudHash, g.cloudHash);
    }
    check("cycleLen", loaded.cycleLen, live.cycleLen);
    for (uint32_t i = 0; i < live.cycleLen; i++) {
        check("cycleType " + std::to_string(i), loaded.cycleType[i], live.cycleType[i]);
        check("cycleMult " + std::to_string(i), loaded.cycleMult[i], live.cycleMult[i]);
    }
    check("cycleBaseMs", loaded.cycleBaseMs, live.cycleBaseMs);
    check("cloudChangeSameCloudChance", loaded.cloudChangeSameCloudChance, live.cloudChangeSameCloudChance);
    check("cloudChangeSameTypeChance", loaded.cloudChangeSameTypeChance, live.cloudChangeSameTypeChance);
    check("overrideType", loaded.overrideType, live.overrideType);
    check("windOverride", loaded.windOverride, live.windOverride);
    check("rainOverride", loaded.rainOverride, live.rainOverride);
    check("snowOverride", loaded.snowOverride, live.snowOverride);
    check("snowMistOverride", loaded.snowMistOverride, live.snowMistOverride);
    int loadChecks = checks, loadBad = bad;

    // Clock and weather cycle stepped from each sample to the next. A peek can land before or after the frame's
    // clock update, so the clock is stepped to the timer it last ran on (lastMinuteMs + msInMinute), which must be
    // the sample's timer or its previous-frame timer (+8). The
    // weather advances by its own frameMs (trunc(timestep * 1000), not the timer delta), so the step is the
    // cycle time the game advanced; the port must then agree on the entry, type, duration and interpolation.
    uint32_t frames = 0, timerMs = 0, weatherMs = 0, wraps = 0;
    for (size_t i = 0; i + 1 < samples.size(); ++i) {
        const Sample& a = samples[i];
        const Sample& b = samples[i + 1];
        std::string n = "sample " + std::to_string(i) + "->" + std::to_string(i + 1) + " ";
        Clock c = clockOf(a);
        Clock want = clockOf(b);
        uint32_t clockTimer = want.lastMinuteMs + want.msInMinute;
        check(n + "clock ran on this or the previous frame's timer",
              clockTimer == at<uint32_t>(b.at("timer"), 0) || clockTimer == at<uint32_t>(b.at("timer"), 8), 1);
        clockUpdate(c, {clockTimer, false, 0});
        check(n + "clock day", c.day, want.day);
        check(n + "clock hour", c.hour, want.hour);
        check(n + "clock minute", c.minute, want.minute);
        check(n + "clock second", c.second, want.second);
        check(n + "clock lastMinuteMs", c.lastMinuteMs, want.lastMinuteMs);
        check(n + "clock msInMinute", c.msInMinute, want.msInMinute);
        check(n + "clock totalSeconds", c.totalSeconds, want.totalSeconds);

        Weather w = weatherOf(a);
        Weather wantW = weatherOf(b);
        bool wrapped = wantW.timeMs < w.timeMs;
        WeatherGlobals g;
        WeatherRng r;
        WeatherFrame f{};
        f.frameMs = wrapped ? w.durationMs - w.timeMs + wantW.timeMs : wantW.timeMs - w.timeMs;
        f.timestep = at<float>(a.at("timer"), 0xc);
        f.hour = c.hour;
        f.minute = c.minute;
        f.skipRain = at<float>(a.at("skip_rain"), 0);
        f.cloudTransitionSec = at<float>(a.at("clouds"), 0x38);
        r.mwc = at<uint64_t>(a.at("mwc"), 0);
        weatherUpdate(w, g, r, f);
        check(n + "weather prev", w.prev, wantW.prev);
        check(n + "weather next", w.next, wantW.next);
        check(n + "weather cycleIndex", w.cycleIndex, wantW.cycleIndex);
        check(n + "weather durationMs", w.durationMs, wantW.durationMs);
        check(n + "weather timeMs", w.timeMs, wantW.timeMs);
        if (!wrapped) check(n + "weather interp", w.interp, wantW.interp);
        wraps += wrapped;
        frames += at<uint32_t>(b.at("timer"), 4) - at<uint32_t>(a.at("timer"), 4);
        timerMs += at<uint32_t>(b.at("timer"), 0) - at<uint32_t>(a.at("timer"), 0);
        weatherMs += f.frameMs;
        std::printf("sample %zu: %02d:%02d:%02d%s timer %u, %s -> %s at %.4f (entry %u, %u/%u ms)\n", i + 1, want.hour,
                    want.minute, want.second, want.paused ? " paused" : "", at<uint32_t>(b.at("timer"), 0),
                    names[wantW.prev].c_str(), names[wantW.next].c_str(), wantW.interp, wantW.cycleIndex, wantW.timeMs,
                    wantW.durationMs);
    }
    std::printf("ambient_live: weather.xml load %d checks, %d mismatches; steps %d checks, %d mismatches over %zu samples "
                "(%u frames: timer %.3f ms/frame, weather cycle %.3f ms/frame; %u entry wraps)\n",
                loadChecks, loadBad, checks - loadChecks, bad - loadBad, samples.size(), frames,
                static_cast<double>(timerMs) / frames, static_cast<double>(weatherMs) / frames, wraps);
    return bad != 0;
}

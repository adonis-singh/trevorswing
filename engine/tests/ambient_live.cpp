// Live check of the clock and weather cycle ports against peeks of a running GTA (engine/tools/weather_peek.py).
// From each sample, the ported clockUpdate and weatherUpdate run one step to the next sample's game timer
// (the cycle adds frameMs to the cycle time and the clock catches up whole minutes from the timer, so one step
// equals the game's many frames), and the clock and the cycle state must equal the next sample.
//   tse_ambient_live data/recordings/gta/weather_peek.json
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
    if (argc != 2) throw std::runtime_error("usage: tse_ambient_live weather_peek.json");
    std::vector<Sample> samples = readPeek(argv[1]);
    if (samples.size() < 2) throw std::runtime_error("need at least 2 samples");
    int checks = 0, bad = 0;
    auto check = [&](size_t i, const char* what, double port, double game) {
        ++checks;
        if (port != game) {
            ++bad;
            std::printf("sample %zu -> %zu: %s port %.9g game %.9g\n", i, i + 1, what, port, game);
        }
    };
    uint32_t minutes = 0, cycleSteps = 0;
    for (size_t i = 0; i + 1 < samples.size(); ++i) {
        const Sample& a = samples[i];
        const Sample& b = samples[i + 1];
        uint32_t t0 = at<uint32_t>(a.at("timer"), 0), t1 = at<uint32_t>(b.at("timer"), 0);

        Clock c = clockOf(a);
        Clock want = clockOf(b);
        clockUpdate(c, {t1, false, 0});
        check(i, "clock day", c.day, want.day);
        check(i, "clock hour", c.hour, want.hour);
        check(i, "clock minute", c.minute, want.minute);
        check(i, "clock second", c.second, want.second);
        check(i, "clock lastMinuteMs", c.lastMinuteMs, want.lastMinuteMs);
        check(i, "clock msInMinute", c.msInMinute, want.msInMinute);
        check(i, "clock totalSeconds", c.totalSeconds, want.totalSeconds);
        minutes += (want.lastMinuteMs - clockOf(a).lastMinuteMs) / static_cast<uint32_t>(want.msPerMinute);

        Weather w = weatherOf(a);
        Weather wantW = weatherOf(b);
        WeatherGlobals g;
        WeatherRng r;
        WeatherFrame f{};
        f.frameMs = t1 - t0;
        f.timestep = 1.0f / 30.0f;
        f.hour = c.hour;
        f.minute = c.minute;
        f.skipRain = at<float>(a.at("skip_rain"), 0);
        f.cloudTransitionSec = at<float>(a.at("clouds"), 0x38);
        r.mwc = at<uint64_t>(a.at("mwc"), 0);
        weatherUpdate(w, g, r, f);
        check(i, "weather prev", w.prev, wantW.prev);
        check(i, "weather next", w.next, wantW.next);
        check(i, "weather cycleIndex", w.cycleIndex, wantW.cycleIndex);
        check(i, "weather durationMs", w.durationMs, wantW.durationMs);
        check(i, "weather timeMs", w.timeMs, wantW.timeMs);
        check(i, "weather interp", w.interp, wantW.interp);
        cycleSteps += w.cycleIndex != weatherOf(a).cycleIndex;
        std::printf("sample %zu: %02d:%02d:%02d timer %u, weather %u -> %u at %.4f (entry %u, %u/%u ms)\n", i + 1,
                    want.hour, want.minute, want.second, t1, wantW.prev, wantW.next, wantW.interp, wantW.cycleIndex,
                    wantW.timeMs, wantW.durationMs);
    }
    std::printf("ambient_live: %zu samples, %d checks, %d mismatches (%u game minutes, %u cycle entries)\n",
                samples.size(), checks, bad, minutes, cycleSteps);
    return bad != 0;
}

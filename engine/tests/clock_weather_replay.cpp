// Replay of the ported game clock and weather (engine/src/ambient/clock.cpp, weather.cpp) on GTA recordings made with
// gta-re/hook/specs/clockweather.spec. Every recorded clock_update 0x12b9010 call runs clockUpdate on the pre dump's
// statics and inputs; every weather_update 0x12cff80 call runs weatherUpdate on the pre dump's object, frame inputs,
// globals and generators. The post dumps must equal the port's state, except what the wind update 0x12d1690 changes
// after the weather (the update tail-calls it): the gust angles +0x1b90..+0x1b97 and the MWC generator, which the
// weather's own draw (windLerpTarget) is checked through. timeGetTime is the post object's overtimeLastSysMs, which
// the update always stores. Calls while the game is paused or a replay plays back return at once in GTA and are
// counted, not run.
//   tse_clock_weather_replay <recording dir>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../../tests/common/recording.h"
#include "tse/clock.h"
#include "tse/weather.h"

using namespace tse::ambient;

namespace {

constexpr uint64_t kGustAngles = 0x1b90, kGustAnglesEnd = 0x1b98;

template <class T>
T at(std::span<const uint8_t> d, size_t off) {
    T v;
    std::memcpy(&v, d.data() + off, sizeof v);
    return v;
}

// a dump that may be unreadable in the game (the player ped), or nullptr
const ts::Dump* optional(const ts::Recording& rec, const ts::CallRecord* r, const std::string& label) {
    for (const ts::DumpDef& d : rec.hooks.at(r->hook).dumps)
        if (d.label == label && d.phase == r->phase)
            for (const ts::Dump& x : r->dumps)
                if (x.id == d.id) return x.ok ? &x : nullptr;
    return nullptr;
}

// the clock statics in a dump of 0x4712780..0x47128c0
Clock loadClock(std::span<const uint8_t> d) {
    Clock c;
    c.msPerMinute = at<int32_t>(d, 0xe0);
    std::memcpy(&c.weekday, d.data() + 0xf0, 28);
    c.lastMinuteMs = at<uint32_t>(d, 0x110);
    c.msInMinute = at<uint32_t>(d, 0x114);
    c.stopped = d[0x11c];
    c.paused = d[0x11d];
    c.totalSeconds = at<int32_t>(d, 0x120);
    c.msAdvanced = at<float>(d, 0x124);
    c.timeSet = d[0x8];
    c.mode = at<int32_t>(d, 0xc);
    return c;
}
bool sameClock(const Clock& a, const Clock& b) {
    return a.msPerMinute == b.msPerMinute && std::memcmp(&a.weekday, &b.weekday, 28) == 0 &&
           a.lastMinuteMs == b.lastMinuteMs && a.msInMinute == b.msInMinute && a.stopped == b.stopped &&
           a.paused == b.paused && a.totalSeconds == b.totalSeconds &&
           std::memcmp(&a.msAdvanced, &b.msAdvanced, 4) == 0 && a.timeSet == b.timeSet && a.mode == b.mode;
}
std::string showClock(const Clock& c) {
    char b[200];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d (wd %d) %02d:%02d:%02d minute@%u +%u total %d adv %.3f set %d mode %d",
                  c.year, c.month + 1, c.day, c.weekday, c.hour, c.minute, c.second, c.lastMinuteMs, c.msInMinute,
                  c.totalSeconds, c.msAdvanced, c.timeSet, c.mode);
    return b;
}

WeatherGlobals loadGlobals(const ts::Call& c, bool post) {
    auto d = [&](const char* label) { return post ? c.post_dump(label) : c.pre_dump(label); };
    WeatherGlobals g;
    g.lightning = at<float>(d("lightning"), 0);
    g.cloudStarted = d("cloud")[0];
    g.cloudRequest = d("cloud")[1];
    g.cloudArg = d("cloudArg")[0];
    std::memcpy(g.water, d("water").data(), sizeof g.water);
    g.waterWind = at<float>(d("water"), 0x4c);
    g.typeCut = d("typeCut")[0];
    g.cutFrames = at<int32_t>(d("cutFrames"), 0);
    return g;
}
std::string globalsDiff(const WeatherGlobals& a, const WeatherGlobals& b) {
    std::string s;
    auto bits = [](float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; };
    if (bits(a.lightning) != bits(b.lightning)) s += " lightning";
    if (a.cloudStarted != b.cloudStarted || a.cloudRequest != b.cloudRequest || a.cloudArg != b.cloudArg) s += " cloud";
    if (std::memcmp(a.water, b.water, sizeof a.water) || bits(a.waterWind) != bits(b.waterWind)) s += " water";
    if (a.typeCut != b.typeCut || a.cutFrames != b.cutFrames) s += " typeCut";
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: tse_clock_weather_replay <recording dir>\n");
        return 2;
    }
    const std::string dir = argv[1];
    ts::Recording rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("clock_update") || !rec.hook_by_name("weather_update")) {
        std::fprintf(stderr, "clock/weather replay: %s has no clock_update and weather_update\n", dir.c_str());
        return 2;
    }
    uint64_t clockCalls = 0, clockSkipped = 0, clockBad = 0, minutes = 0;
    for (const ts::Call& c : rec.calls("clock_update")) {
        const auto timers = c.pre_dump("timers"), flags = c.pre_dump("flags"), replay = c.pre_dump("replay");
        const ClockFrame f{at<uint32_t>(timers, 0x8), at<uint32_t>(flags, 0x4) != 0, at<int32_t>(replay, 0x4)};
        Clock port = loadClock(c.pre_dump("clock"));
        const Clock game = loadClock(c.post_dump("clock"));
        const int minute = port.minute;
        clockUpdate(port, f);
        clockCalls++;
        clockSkipped += f.gamePaused || f.replayMode == 2;
        minutes += game.minute != minute;
        if (!sameClock(port, game) && clockBad++ < 20)
            std::printf("MISMATCH clock_update seq %llu frame %llu:\n  port %s\n  game %s\n", (unsigned long long)c.seq,
                        (unsigned long long)c.frame, showClock(port).c_str(), showClock(game).c_str());
    }

    uint64_t weatherCalls = 0, weatherSkipped = 0, weatherBad = 0, withPlayer = 0, typeChanges = 0;
    static Weather port, game;
    for (const ts::Call& c : rec.calls("weather_update")) {
        weatherCalls++;
        const auto flags = c.pre_dump("flags"), replay = c.pre_dump("replay");
        if (at<uint32_t>(flags, 0x4) != 0 || at<int32_t>(replay, 0x4) == 2) {
            weatherSkipped++;
            continue;
        }
        std::memcpy(&port, c.pre_dump("weather").data(), sizeof port);
        std::memcpy(&game, c.post_dump("weather").data(), sizeof game);
        WeatherGlobals g = loadGlobals(c, false);
        WeatherRng r{at<uint32_t>(c.pre_dump("crt"), 0x1c), at<uint64_t>(c.pre_dump("rng"), 0)};
        const auto timers = c.pre_dump("timers"), settings = c.pre_dump("settings"), clock = c.pre_dump("clock");
        const ts::Dump* ped = optional(rec, c.pre, "ped");
        withPlayer += ped != nullptr;
        const WeatherFrame f{at<uint32_t>(timers, 0x18), at<float>(timers, 0x14), game.overtimeLastSysMs,
                             ped ? at<float>(ped->data, 0x98) : 0.0f, at<int32_t>(clock, 0), at<int32_t>(clock, 4),
                             at<float>(settings, 0x134), at<float>(settings, 0x8), at<float>(settings, 0x10c),
                             at<float>(c.pre_dump("camera"), 0x8), at<float>(settings, 0x150),
                             at<float>(c.pre_dump("clouds"), 0x38)};
        const uint32_t prevType = port.prev;
        weatherUpdate(port, g, r, f);
        typeChanges += game.prev != prevType;
        std::string what;
        const auto* a = reinterpret_cast<const uint8_t*>(&port);
        const auto* b = reinterpret_cast<const uint8_t*>(&game);
        for (size_t k = 0; k < sizeof port; k++)
            if ((k < kGustAngles || k >= kGustAnglesEnd) && a[k] != b[k]) {
                char s[80];
                std::snprintf(s, sizeof s, " weather +%#zx port %02x game %02x", k, a[k], b[k]);
                what = s;
                break;
            }
        what += globalsDiff(g, loadGlobals(c, true));
        if (r.crt != at<uint32_t>(c.post_dump("crt"), 0x1c)) what += " crt seed";
        if (!what.empty() && weatherBad++ < 20)
            std::printf("MISMATCH weather_update seq %llu frame %llu:%s\n", (unsigned long long)c.seq,
                        (unsigned long long)c.frame, what.c_str());
    }
    std::printf("clock/weather replay %s: clock %llu updates (%llu paused or replay, %llu minute changes), %llu "
                "mismatches; weather %llu updates (%llu paused or replay, %llu with the player, %llu type changes), "
                "%llu mismatches\n",
                dir.c_str(), (unsigned long long)clockCalls, (unsigned long long)clockSkipped,
                (unsigned long long)minutes, (unsigned long long)clockBad, (unsigned long long)weatherCalls,
                (unsigned long long)weatherSkipped, (unsigned long long)withPlayer, (unsigned long long)typeChanges,
                (unsigned long long)weatherBad);
    return clockBad + weatherBad != 0 || clockCalls == 0 || weatherCalls == 0;
}

#include "tse/ambient.h"

#include <cstring>
#include <new>

#include "tse/cache.h"
#include "tse/gta_image.h"

namespace tse::ambient {

namespace {

int daysSince2000(const Clock& c) {
    static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    auto leap = [](int y) { return y % 400 == 0 || (y % 100 != 0 && y % 4 == 0); };
    int d = c.day - 1;
    for (int y = 2000; y < c.year; y++) d += leap(y) ? 366 : 365;
    for (int m = 0; m < c.month; m++) d += m == 1 && leap(c.year) ? 29 : kDays[m];
    return d;
}

template <class T>
T image(uint64_t rva) {
    return *reinterpret_cast<const T*>(gtaAddr(rva));
}
template <class T>
void store(uint64_t rva, T v) {
    std::memcpy(reinterpret_cast<void*>(gtaAddr(rva)), &v, sizeof v);
}

void storeClock(const Clock& c) {
    store(0x4712860, c.msPerMinute);
    store(0x4712870, c.weekday), store(0x4712874, c.day), store(0x4712878, c.month), store(0x471287c, c.year);
    store(0x4712880, c.hour), store(0x4712884, c.minute), store(0x4712888, c.second);
    store(0x4712890, c.lastMinuteMs), store(0x4712894, c.msInMinute);
    store(0x471289c, c.stopped), store(0x471289d, c.paused);
    store(0x47128a0, c.totalSeconds), store(0x47128a4, c.msAdvanced);
    store(0x4712788, c.timeSet), store(0x471278c, c.mode);
}

}  // namespace

Ambient::Ambient(const CacheFile& timecycle, const WeatherSettings& s, const WeatherRng& seed, const Conditions& start)
    : weather(*new (reinterpret_cast<void*>(gtaAddr(0x4710ad8))) Weather{}), rng(seed), settings(s) {
    weatherLoad(weather, names, timecycle);
    uint32_t type = 0;
    while (type < names.size() && names[type] != start.weather) type++;
    if (type == names.size()) fatal("weather.xml has no weather type " + start.weather);
    weatherSetOverride(weather, globals, type);
    weatherSetNowPersist(weather, globals, type);
    clockSetTime(clock, start.hour, start.minute, start.second, image<uint32_t>(0x2e97268));
    storeClock(clock);
}

void Ambient::step(float cameraZ, float playerZ) {
    const uint32_t timerMs = image<uint32_t>(0x2e97268);
    const bool paused = image<uint32_t>(0x2e97414) != 0;
    clockUpdate(clock, {timerMs, paused, image<int32_t>(0x3e31acc)});
    storeClock(clock);
    // 0x12cff91: the weather update returns while the game is paused
    if (paused) return;
    WeatherFrame f{image<uint32_t>(0x2e97278), image<float>(0x2e97274), timerMs, playerZ, clock.hour, clock.minute,
                   settings.skipRain, settings.dryRate, settings.temperature, cameraZ, settings.windScale,
                   settings.cloudTransitionSec};
    weatherUpdate(weather, globals, rng, f);
}

void Ambient::fill(Conditions& c) const {
    c.hour = clock.hour, c.minute = clock.minute, c.second = clock.second;
    c.weather = names[weather.prev];
    c.nextWeather = weather.next == weather.prev ? std::string() : names[weather.next];
    c.weatherBlend = weather.next == weather.prev ? 0.0f : weather.interp;
    c.wetness = weather.wetness;
    c.daysSince2000 = daysSince2000(clock);
    c.timerMs = image<uint32_t>(0x2e97268);
}

}  // namespace tse::ambient

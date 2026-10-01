#include "tse/ambient.h"

#include "tse/cache.h"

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

}  // namespace

Ambient::Ambient(const CacheFile& timecycle, const WeatherSettings& s, const WeatherRng& seed, const Conditions& start)
    : rng(seed), settings(s) {
    weatherLoad(weather, names, timecycle);
    uint32_t type = 0;
    while (type < names.size() && names[type] != start.weather) type++;
    if (type == names.size()) fatal("weather.xml has no weather type " + start.weather);
    weatherSetOverride(weather, globals, type);
    weatherSetNowPersist(weather, globals, type);
    clockSetTime(clock, start.hour, start.minute, start.second, timerMs);
}

void Ambient::step(float dt, float cameraZ, float playerZ) {
    realMs += static_cast<double>(dt) * 1000.0;
    timerMs = static_cast<uint32_t>(realMs);
    uint32_t frameMs = static_cast<uint32_t>(dt * 1000.0f);
    clockUpdate(clock, {timerMs, false, 0});
    WeatherFrame f{frameMs, dt, timerMs, playerZ, clock.hour, clock.minute, settings.skipRain, settings.dryRate,
                   settings.temperature, cameraZ, settings.windScale, settings.cloudTransitionSec};
    weatherUpdate(weather, globals, rng, f);
}

void Ambient::fill(Conditions& c) const {
    c.hour = clock.hour, c.minute = clock.minute, c.second = clock.second;
    c.weather = names[weather.prev];
    c.nextWeather = weather.next == weather.prev ? std::string() : names[weather.next];
    c.weatherBlend = weather.next == weather.prev ? 0.0f : weather.interp;
    c.daysSince2000 = daysSince2000(clock);
    c.timerMs = timerMs;
}

}  // namespace tse::ambient

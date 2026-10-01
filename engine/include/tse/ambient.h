// The game clock and weather an engine frame runs (ported CClock and CWeather, tse/clock.h and tse/weather.h), and
// the tse::Conditions the renderer takes from them.
#pragma once
#include <string>
#include <vector>

#include "tse/clock.h"
#include "tse/lighting.h"
#include "tse/weather.h"

namespace tse::ambient {

// Game settings the weather update reads (WeatherFrame).
struct WeatherSettings {
    float skipRain, dryRate, temperature, windScale, cloudTransitionSec;
};
// As GTA held them in data/recordings/gta/weather_peek.json (2026-10-01 08:24, downtown, 12:00 EXTRASUNNY): constant
// over the 2 minutes sampled.
constexpr WeatherSettings kPeekedSettings{0.0f, 0.59765625f, 30.0f, 1.0f, 30.0f};

class Ambient {
public:
    // Starts as the harness's `time h m` and `weather X` commands leave GTA: SET_CLOCK_TIME, then
    // SET_OVERRIDE_WEATHER and SET_WEATHER_TYPE_NOW_PERSIST of start.weather, on the dump's date.
    Ambient(const CacheFile& timecycle, const WeatherSettings& settings, const WeatherRng& seed, const Conditions& start);
    // One game frame of dt seconds. GTA's timer follows real time; its weather advances by trunc(timestep * 1000) ms
    // (0x2e97278, written at 0x7c418f). cameraZ and playerZ as the weather reads them.
    void step(float dt, float cameraZ, float playerZ);
    void fill(Conditions& c) const;

    Clock clock;
    Weather weather;
    WeatherGlobals globals;
    WeatherRng rng;
    std::vector<std::string> names;  // weather type names, weather.xml order
    WeatherSettings settings;
    uint32_t timerMs = 0;
    double realMs = 0;
};

}  // namespace tse::ambient

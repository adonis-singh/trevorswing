// The game clock and weather an engine frame runs (ported CClock and CWeather, tse/clock.h and tse/weather.h), and
// the tse::Conditions the renderer takes from them.
#pragma once
#include <string>
#include <vector>

#include "tse/clock.h"
#include "tse/lighting.h"
#include "tse/weather.h"

namespace tse::ambient {

// Game settings the weather update reads, as the live game holds them (data/recordings/gta/weather_peek.json).
struct WeatherSettings {
    float skipRain, dryRate, temperature, windScale, cloudTransitionSec;
};

class Ambient {
public:
    // Starts at start.hour:start.minute on the dump's date, in start.weather (SET_WEATHER_TYPE_NOW).
    Ambient(const CacheFile& timecycle, const WeatherSettings& settings, const WeatherRng& seed, const Conditions& start);
    // One game frame of frameMs; cameraZ and playerZ as GTA's weather reads them.
    void step(uint32_t frameMs, float cameraZ, float playerZ);
    void fill(Conditions& c) const;

    Clock clock;
    Weather weather;
    WeatherGlobals globals;
    WeatherRng rng;
    std::vector<std::string> names;  // weather type names, weather.xml order
    WeatherSettings settings;
    uint32_t timerMs = 0;
};

}  // namespace tse::ambient

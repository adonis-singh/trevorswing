// The game clock and weather an engine frame runs (ported CClock and CWeather, tse/clock.h and tse/weather.h), and
// the tse::Conditions the renderer takes from them. Both are where GTA keeps them in the mapped image, for the
// translated systems that read them: the weather object at 0x4710ad8 itself, the clock stored to its statics
// after every change.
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
    // One game frame, after this frame's tse::timer::timerUpdate: the clock and weather read GTA's timers in the
    // mapped image (game timer 0x2e97268, time step 0x2e97274, frame ms 0x2e97278, pause flags 0x2e97414..17).
    // cameraZ and playerZ as the weather reads them.
    void step(float cameraZ, float playerZ);
    void fill(Conditions& c) const;

    Clock clock;
    Weather& weather;
    WeatherGlobals globals;
    WeatherRng rng;
    std::vector<std::string> names;  // weather type names, weather.xml order
    WeatherSettings settings;
};

}  // namespace tse::ambient

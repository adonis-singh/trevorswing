// GTA V's weather state machine (CWeather, object at 0x4710ad8), ported from GTA5_Enhanced 1.0.1158.13. Field map
// in docs/re-gta/clock-weather.md; engine/tests/weather_oracle.cpp compares every function with the original code
// on the same GTA-layout object. Single player only: the replay-playback and network-time branches are not ported.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tse {
class CacheFile;
}

namespace tse::ambient {

// One weather.xml WeatherType.
struct WeatherType {
    uint32_t hash;  // joaat of Name
    float sun, cloud, windMin, windMax, rain, snow, snowMist, fog;
    uint8_t lightning, sandstorm;
    uint8_t unk26[2];
    int32_t vfxSettings[3];  // 0x28: Drop/Mist/GroundSettingName as vfx setting indices (-1 for "-"); not loaded
    float water[19];  // 0x34: ripple/ocean/shore parameters, lerped as a block (0x351440)
    char timecycleFile[64];  // 0x80: TimeCycleFilename
    uint32_t cloudHash;  // 0xc0: weather types with the same clouds skip some cloud changes
};
static_assert(sizeof(WeatherType) == 0xc4);

struct Weather {
    uint32_t numTypes;
    WeatherType types[32];
    uint32_t cycleLen;
    uint8_t cycleType[256], cycleMult[256];  // weather.xml WeatherCycles: type index, TimeMult
    uint32_t cycleBaseMs;                    // CycleDuration * 1000
    uint32_t durationMs;                     // current entry: TimeMult * cycleBaseMs
    uint32_t timeMs;                         // into the current entry
    uint32_t netTime, netOffset;             // network time mode (0 in single player)
    uint32_t overtimeLastSysMs;              // timeGetTime at the last update
    uint32_t unk1aa0;
    float cloudChangeSameCloudChance, cloudChangeSameTypeChance;  // 0x1aa4 / 0x1aa8
    uint32_t prev, next;
    float interp;
    float rand0, rand1;  // rand() / 32767, drawn every update
    int32_t overrideType;  // -1 none
    uint32_t unk1ac4[2];
    float overrideBlend;
    int32_t forcedNext;  // -1 none
    uint32_t cycleIndex;
    float sun, rain, snow, snowMist, wind;
    float windLerp, windLerpTarget;  // random walk between WindMin and WindMax
    float windSpeed, unk1af8, fog, wetness, sandstorm, night;
    float temperature, temperatureHere;  // 0x1b0c, 0x1b10 (less with camera height)
    float water[19];
    uint8_t windField[0x40];  // 0x1b60: the wind field's six group pointers and gust angles (tse/wind.h)
    float windOverride, rainOverride, snowOverride, snowMistOverride;  // < 0 none
    int32_t forcedType;  // -1 none
    uint32_t overtimeMs, overtimeLeftMs;
    float overtimeT;  // over-time transition progress, 0 -> 1 (the from* values at 0)
    uint32_t unk1bc0;
    float fromSun, fromRain, fromSnow, fromSnowMist, fromWind, fromFog, fromLightning, fromWetness, fromSandstorm;
    float fromWater[19];
    uint32_t overtimeTypes[2];
    float overtimeTypeBlend;
    uint32_t unk1c40;
    float waterBlend;  // > 0 lerps the water block towards waterTarget
    float waterTarget[19];
    float waterFadeMs, waterFadeLeftMs, waterFadeTo;
    uint8_t cloudChanged;
    uint8_t unk1ca1[0x1cb0 - 0x1ca1];
};
static_assert(sizeof(Weather) == 0x1cb0);
static_assert(offsetof(Weather, cycleLen) == 0x1884 && offsetof(Weather, cycleBaseMs) == 0x1a88);
static_assert(offsetof(Weather, prev) == 0x1aac && offsetof(Weather, forcedNext) == 0x1ad0);
static_assert(offsetof(Weather, sun) == 0x1ad8 && offsetof(Weather, night) == 0x1b08);
static_assert(offsetof(Weather, water) == 0x1b14 && offsetof(Weather, windOverride) == 0x1ba0);
static_assert(offsetof(Weather, forcedType) == 0x1bb0 && offsetof(Weather, fromSun) == 0x1bc4);
static_assert(offsetof(Weather, fromWater) == 0x1be8 && offsetof(Weather, overtimeTypes) == 0x1c34);
static_assert(offsetof(Weather, waterBlend) == 0x1c44 && offsetof(Weather, cloudChanged) == 0x1ca0);

// Globals the weather code writes outside the object.
struct WeatherGlobals {
    float lightning = 0;        // 0x41a6d58
    uint8_t cloudStarted = 0;   // 0x42d58c4, cleared by a cloud change request
    uint8_t cloudArg = 0;       // 0x28abfdc
    uint8_t cloudRequest = 0;   // 0x42d58c5
    float water[19] = {};       // 0x2fa6a74: the water block, for the water shaders
    float waterWind = 0;        // 0x2fa6ac0
    // Set when a type is applied at once and differs from prev or next: 0x2faa7ac = 1 (0x367a40) and
    // 0x2884d68 = 3 (renderer code sets it to 3 too).
    uint8_t typeCut = 0;
    int32_t cutFrames = 0;
};

// The random sources: the CRT rand() (MSVC's per-thread LCG) and the multiply-with-carry generator at 0x286ad40.
struct WeatherRng {
    uint32_t crt = 1;
    uint64_t mwc = 0;
};

// Game state the update reads.
struct WeatherFrame {
    uint32_t frameMs;          // 0x2e97278
    float timestep;            // 0x2e97274, seconds
    uint32_t sysTimeMs;        // timeGetTime()
    float playerZ;             // player ped +0x98, 0 without a ped
    int32_t hour, minute;      // the clock
    float skipRain;            // 0x481c334: > 0.5 skips rainy cycle entries
    float dryRate;             // 0x481c208
    float temperature;         // 0x481c30c
    float cameraZ;             // 0x4152478
    float windScale;           // 0x481c350
    float cloudTransitionSec;  // [0x42d5a48] + 0x38
};

// weather.xml from the timecycle cache; names[i] = WeatherType i's Name.
void weatherLoad(Weather& w, std::vector<std::string>& names, const CacheFile& timecycle);

void weatherUpdate(Weather& w, WeatherGlobals& g, WeatherRng& r, const WeatherFrame& f);  // 0x12cff80
void weatherSetNow(Weather& w, uint32_t type);   // 0x12d2350 (SET_WEATHER_TYPE_NOW)
void weatherRandom(Weather& w, WeatherGlobals& g, WeatherRng& r);  // 0x12d24c0 (SET_RANDOM_WEATHER_TYPE)
// 0x12d2250: the type's sun/rain/snow/snow mist/fog/wind/lightning/sandstorm at once, and a cloud change.
void weatherApplyType(Weather& w, WeatherGlobals& g, uint32_t type, bool quiet, bool dry);
void weatherSetNowPersist(Weather& w, WeatherGlobals& g, uint32_t type);  // 0x12d1fe0 single player (SET_WEATHER_TYPE_NOW_PERSIST)
void weatherSetOverride(Weather& w, WeatherGlobals& g, uint32_t type);    // 0x12d23e0 (SET_OVERRIDE_WEATHER)

}  // namespace tse::ambient

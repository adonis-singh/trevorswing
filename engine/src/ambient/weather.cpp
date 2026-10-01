// GTA V's weather state machine (CWeather), docs/re-gta/clock-weather.md. The update ends by tail-calling the
// wind-field update 0x12d1690 (object +0x1b60, wind speed), tse::wind::windUpdate (tse/wind.h).
#include "tse/weather.h"

#include <cmath>

namespace tse::ambient {

namespace {

int crtRand(WeatherRng& r) {
    r.crt = r.crt * 214013u + 2531011u;
    return static_cast<int>((r.crt >> 16) & 0x7fff);
}

float mwcUnit(WeatherRng& r) {
    r.mwc = (r.mwc >> 32) + (r.mwc & 0xffffffffu) * 0x5cdcfaa7u;
    return static_cast<float>(static_cast<uint32_t>(r.mwc) & 0x7fffff) * 1.1920929e-07f;
}

// 0x351440
void lerpWater(float* dst, const float* a, const float* b, float t) {
    for (int i = 0; i < 19; i++) dst[i] = (b[i] - a[i]) * t + a[i];
}

// cos(pi t) of the over-time transition, 1 at t <= 0 and -1 at t >= 1.
float overtimeCos(float t) {
    if (!(t > 0.0f)) return 1.0f;
    if (!(1.0f > t)) return -1.0f;
    return std::cos(t * 3.1415927f);
}

float overtimeK(const Weather& w) { return (1.0f - overtimeCos(w.overtimeT)) * 0.5f; }

// The type channel at byte offset `off` of WeatherType, lerped prev -> next and towards the override.
float channel(const Weather& w, size_t off) {
    auto at = [&](uint32_t type) {
        return *reinterpret_cast<const float*>(reinterpret_cast<const uint8_t*>(&w.types[type]) + off);
    };
    float a = at(w.prev);
    float v = (at(w.next) - a) * w.interp + a;
    if (w.overrideType != -1) v = v + (at(static_cast<uint32_t>(w.overrideType)) - v) * w.overrideBlend;
    return v;
}

float overtime(const Weather& w, float v, float from) {
    if (w.overtimeLeftMs == 0) return v;
    return (v - from) * overtimeK(w) + from;
}

// Moves `cur` towards `v` by at most timestep * 0.1.
void stepTo(float& cur, float v, float timestep) {
    float step = timestep * 0.1f;
    float d = v - cur;
    float a = -d > d ? -d : d;
    if (step > a) cur = v;
    else cur = d > 0.0f ? cur + step : cur - step;
}

// 0xb281d0
void requestCloudChange(WeatherGlobals& g, uint8_t arg, uint8_t request) {
    g.cloudStarted = 0;
    g.cloudArg = arg;
    g.cloudRequest = request;
}

void updateSun(Weather& w, const WeatherFrame& f) {  // 0x12d0a60
    stepTo(w.sun, overtime(w, channel(w, offsetof(WeatherType, sun)), w.fromSun), f.timestep);
}

void updateRain(Weather& w, const WeatherFrame& f) {  // 0x12d0bc0
    if (!(w.rainOverride < 0.0f)) {
        w.rain = w.rainOverride;
        return;
    }
    float v = overtime(w, channel(w, offsetof(WeatherType, rain)), w.fromRain);
    stepTo(w.rain, (w.rand0 * 0.1f + 0.7f) * v, f.timestep);
}

void updateSnow(Weather& w, const WeatherFrame& f) {  // 0x12d0d50
    if (!(w.snowOverride < 0.0f)) {
        w.snow = w.snowOverride;
        return;
    }
    float v = overtime(w, channel(w, offsetof(WeatherType, snow)), w.fromSnow);
    stepTo(w.snow, (w.rand0 * 0.1f + 0.7f) * v, f.timestep);
}

void updateSnowMist(Weather& w, const WeatherFrame& f) {  // 0x12d0ee0
    if (0.0f <= w.snowMistOverride) {
        w.snowMist = w.snowMistOverride;
        return;
    }
    stepTo(w.snowMist, overtime(w, channel(w, offsetof(WeatherType, snowMist)), w.fromSnowMist), f.timestep);
}

void updateWind(Weather& w, WeatherRng& r, const WeatherFrame& f) {  // 0x12d1060
    float cur = w.windLerp;
    float d = w.windLerpTarget - cur;
    if ((-d > d ? -d : d) < 0.001f && w.rand0 * 100.0f < 0.3f) {
        w.windLerpTarget = mwcUnit(r);
        d = w.windLerpTarget - cur;
    }
    float step = f.timestep * 0.01f;
    float v = d <= step ? d : step;
    if (d < -step) v = -step;
    cur = cur + v;
    w.windLerp = cur;
    if (w.windOverride < 0.0f) {
        const WeatherType& p = w.types[w.prev];
        const WeatherType& n = w.types[w.next];
        float wp = cur * (p.windMax - p.windMin) + p.windMin;
        float wind = ((cur * (n.windMax - n.windMin) + n.windMin) - wp) * w.interp + wp;
        if (w.overrideType != -1) {
            const WeatherType& o = w.types[w.overrideType];
            wind = wind + (((o.windMax - o.windMin) * cur + o.windMin) - wind) * w.overrideBlend;
        }
        w.wind = overtime(w, wind, w.fromWind);
    } else {
        w.wind = w.windOverride;
    }
    float h = f.playerZ, x;
    if (h <= 50.0f) x = w.wind;
    else if (h <= 200.0f) x = ((h + -50.0f) / 150.0f + 1.0f) * w.wind;
    else x = w.wind + w.wind;
    if (1.0f <= x) x = 1.0f;
    w.wind = x;
    w.windSpeed = x * 12.0f * f.windScale;
    w.unk1af8 = 5.0f;
}

void updateSandstorm(Weather& w, const WeatherFrame& f) {  // 0x12d1300
    auto at = [&](uint32_t type) {
        const WeatherType& t = w.types[type];
        return t.sandstorm ? (t.windMax - t.windMin) * w.windLerp + t.windMin : 0.0f;
    };
    float a = at(w.prev);
    float v = (at(w.next) - a) * w.interp + a;
    if (w.overrideType != -1 && w.types[w.overrideType].sandstorm)
        v = v + (at(static_cast<uint32_t>(w.overrideType)) - v) * w.overrideBlend;
    v = overtime(w, v, w.fromSandstorm);
    stepTo(w.sandstorm, (w.rand0 * 0.1f + 0.7f) * v, f.timestep);
}

void updateWater(Weather& w, const WeatherFrame& f) {  // 0x12d14d0
    lerpWater(w.water, w.types[w.prev].water, w.types[w.next].water, w.interp);
    if (w.overrideType != -1) lerpWater(w.water, w.water, w.types[w.overrideType].water, w.overrideBlend);
    if (w.overtimeLeftMs != 0) lerpWater(w.water, w.water, w.fromWater, overtimeK(w));
    if (w.waterBlend > 0.0f) lerpWater(w.water, w.water, w.waterTarget, w.waterBlend);
    if (w.waterFadeMs > 0.0f) {
        float left = w.waterFadeLeftMs - static_cast<float>(f.frameMs);
        w.waterFadeLeftMs = left;
        float r = left / w.waterFadeMs;
        float k = r < 0.0f ? 1.0f : 1.0f - (1.0f < r ? 1.0f : r);
        float base = 1.0f - w.waterFadeTo;
        w.waterBlend = (w.waterFadeTo - base) * k + base;
        if (k == 1.0f) w.waterFadeMs = 0;
    }
}

void updateOvertime(Weather& w, WeatherGlobals& g, const WeatherFrame& f) {  // 0x12d1db0
    if (w.overtimeMs != 0) {
        uint32_t elapsed = f.sysTimeMs - w.overtimeLastSysMs;
        if (w.overtimeLeftMs > elapsed) {
            w.overtimeLeftMs -= elapsed;
            float r = static_cast<float>(w.overtimeLeftMs) / static_cast<float>(w.overtimeMs);
            w.overtimeT = 1.0f - (1.0f < r ? 1.0f : r);
        } else {
            w.overtimeT = 1.0f;
            w.overtimeMs = 0;
            w.overtimeLeftMs = 0;
            uint32_t type = w.overtimeTypes[!(0.5f > w.overtimeTypeBlend)];
            bool change;
            if (w.next == type) change = w.rand1 > w.cloudChangeSameTypeChance;
            else if (w.types[type].cloudHash == w.types[w.next].cloudHash)
                change = w.rand1 > w.cloudChangeSameCloudChance;
            else change = true;
            if (change) requestCloudChange(g, 0, 0);
        }
    }
    w.overtimeLastSysMs = f.sysTimeMs;
}

}  // namespace

void weatherUpdate(Weather& w, WeatherGlobals& g, WeatherRng& r, const WeatherFrame& f) {
    w.rand0 = static_cast<float>(crtRand(r)) / 32767.0f + 0.0f;
    w.rand1 = static_cast<float>(crtRand(r)) / 32767.0f + 0.0f;

    uint32_t t = w.timeMs + f.frameMs;
    w.timeMs = t;
    if (t > w.durationMs) w.timeMs = t = t % w.durationMs;
    float duration = static_cast<float>(w.durationMs);
    float interp = static_cast<float>(t) / duration;
    if (w.interp > interp) {
        uint32_t entry = w.cycleIndex;
        w.prev = w.next;
        if (w.forcedNext >= 0) {
            w.next = static_cast<uint32_t>(w.forcedNext);
        } else {
            auto advance = [&] {
                w.cycleIndex = (w.cycleIndex + 1) % w.cycleLen;
                w.next = w.cycleType[w.cycleIndex];
            };
            advance();
            if (f.skipRain > 0.5f)
                while (w.types[w.next].rain > 0.0f) advance();
        }
        w.durationMs = w.cycleMult[entry] * w.cycleBaseMs;
        w.cloudChanged = 0;
        duration = static_cast<float>(w.durationMs);
        interp = 0.0f;
    }

    float c = (f.cloudTransitionSec * -1000.0f) / duration * 0.5f + 1.0f;
    float threshold = c < 0.0f ? 0.0f : 0.99f < c ? 0.99f : c;
    if (interp > threshold && !w.cloudChanged) {
        bool change;
        if (w.next == w.prev) change = w.rand1 > w.cloudChangeSameTypeChance;
        else if (w.types[w.prev].cloudHash == w.types[w.next].cloudHash)
            change = w.rand1 > w.cloudChangeSameCloudChance;
        else change = true;
        if (change && w.overrideType == -1 && w.overtimeLeftMs == 0) requestCloudChange(g, 0, 1);
        w.cloudChanged = 1;
    }
    if (w.forcedType >= 0) w.next = w.prev = static_cast<uint32_t>(w.forcedType);
    w.interp = interp;

    updateSun(w, f);
    updateRain(w, f);
    updateSnow(w, f);
    updateSnowMist(w, f);
    updateWind(w, r, f);
    w.fog = overtime(w, channel(w, offsetof(WeatherType, fog)), w.fromFog);

    float lightning = 0.0f;
    if (w.types[w.next].lightning) lightning = lightning + w.interp;
    lightning = lightning + (w.types[w.prev].lightning ? 1.0f - w.interp : -0.0f);
    if (w.overrideType != -1)
        lightning = lightning + ((w.types[w.overrideType].lightning ? 1.0f : 0.0f) - lightning) * w.overrideBlend;
    g.lightning = overtime(w, lightning, w.fromLightning);

    updateSandstorm(w, f);

    float rain = w.rain, wet = w.wetness;
    float m = 1.0f < rain * 1.5f ? 1.0f : rain * 1.5f;
    float target = 0.0f < rain ? m : 0.0f;
    if (target - wet > 0.0f) {
        wet = wet + rain * (f.timestep * 0.075f);
        wet = wet < target ? wet : target;
    } else {
        wet = wet + (1.0f - rain) * (f.timestep * -0.015f * f.dryRate);
        wet = wet > target ? wet : target;
    }
    w.wetness = overtime(w, wet, w.fromWetness);

    int32_t minutes = f.hour * 60 + f.minute;
    float night = 1.0f;
    if (minutes >= 360) {
        float fm = static_cast<float>(minutes);
        if (static_cast<uint32_t>(minutes) <= 419) night = (420.0f - fm) / 60.0f;
        else if (static_cast<uint32_t>(minutes) < 1140) night = 0.0f;
        else if (static_cast<uint32_t>(minutes) <= 1199) night = (1200.0f - fm) / -60.0f + 1.0f;
    }
    w.night = night < 0.0f ? 0.0f : 1.0f < night ? 1.0f : night;

    w.temperature = f.temperature;
    float here = f.temperature;
    if (!(200.0f > f.cameraZ)) {
        if (f.cameraZ > 1000.0f) {
            here = here + -15.0f;
        } else {
            float k = (f.cameraZ - 200.0f) / (1000.0f - 200.0f);
            k = k < 0.0f ? 0.0f : 1.0f < k ? 1.0f : k;
            here = here + k * -15.0f;
        }
    }
    w.temperatureHere = here;

    updateWater(w, f);
    updateOvertime(w, g, f);
    for (int i = 0; i < 19; i++) g.water[i] = w.water[i];
    g.waterWind = w.wind;
}

void weatherSetNow(Weather& w, uint32_t type) {
    w.forcedNext = -1;
    w.overrideType = -1;
    w.unk1ac4[0] = w.unk1ac4[1] = 0;
    w.prev = type;
    uint32_t idx = w.cycleIndex;
    for (uint32_t i = 0; i < w.cycleLen; i++, idx = (idx + 1) % w.cycleLen) {
        if (w.cycleType[idx] != type) continue;
        w.cycleIndex = idx;
        w.next = type;
        w.timeMs = 0;
        w.interp = 0;
        return;
    }
}

void weatherRandom(Weather& w, WeatherGlobals& g, WeatherRng& r) {
    uint16_t x = static_cast<uint16_t>(crtRand(r));
    uint32_t idx = static_cast<uint32_t>(static_cast<float>(x) * 3.0517578e-05f * static_cast<float>(static_cast<int32_t>(w.cycleLen)));
    w.cycleIndex = idx;
    w.prev = w.next = w.cycleType[idx];
    const WeatherType& t = w.types[w.prev];
    w.wind = (t.windMax - t.windMin) * w.windLerp + t.windMin;
    w.sun = t.sun;
    w.rain = t.rain;
    w.snow = t.snow;
    w.snowMist = t.snowMist;
    w.fog = t.fog;
    g.lightning = t.lightning ? 1.0f : 0.0f;
    w.sandstorm = t.sandstorm ? 1.0f : 0.0f;
    requestCloudChange(g, 0, 1);
}

void weatherApplyType(Weather& w, WeatherGlobals& g, uint32_t type, bool quiet, bool dry) {
    if (!quiet && (w.next != type || w.prev != type)) {
        g.typeCut = 1;
        g.cutFrames = 3;
    }
    if (dry) w.wetness = 0;
    const WeatherType& t = w.types[type];
    w.wind = (t.windMax - t.windMin) * w.windLerp + t.windMin;
    w.sun = t.sun;
    w.rain = t.rain;
    w.snow = t.snow;
    w.snowMist = t.snowMist;
    w.fog = t.fog;
    g.lightning = t.lightning ? 1.0f : 0.0f;
    w.sandstorm = t.sandstorm ? 1.0f : 0.0f;
    requestCloudChange(g, 0, 1);
}

void weatherSetNowPersist(Weather& w, WeatherGlobals& g, uint32_t type) {
    weatherApplyType(w, g, type, false, false);
    w.prev = w.next = type;
    w.forcedNext = static_cast<int32_t>(type);
}

void weatherSetOverride(Weather& w, WeatherGlobals& g, uint32_t type) {
    weatherApplyType(w, g, type, false, false);
    w.forcedType = static_cast<int32_t>(type);
}

}  // namespace tse::ambient

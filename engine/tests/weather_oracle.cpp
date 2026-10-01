// Differential test of the engine's weather state machine (engine/src/ambient/weather.cpp) against GTA5_Enhanced's
// CWeather code, mapped from the runtime dump and called in-process (tests/math/pe.h) on the same GTA-layout object.
// Random weather objects (types, cycles, overrides, over-time transitions, water fades) and frame inputs are given
// to both; the whole 0x1cb0-byte object, the globals the code writes (lightning, cloud change request, water shader
// block, the type-cut flags) and both random generators are compared after every call. Sequences run hundreds of
// frames from one state. Besides the update: SET_WEATHER_TYPE_NOW, SET_RANDOM_WEATHER_TYPE, the apply-type step
// 0x12d2250, SET_WEATHER_TYPE_NOW_PERSIST 0x12d1fe0 and SET_OVERRIDE_WEATHER 0x12d23e0.
// Stubbed: rand/cosf/timeGetTime (bound to the same generators as the port), the network event 0xbc550 and the
// wind-field update 0x12d1690 the update tail-calls (its arguments are checked).
//   tse_weather_oracle <GTA5_Enhanced.dump.exe> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

#include "../../tests/math/pe.h"
#include "tse/weather.h"

using namespace tse::ambient;

namespace {

#define MS __attribute__((ms_abi))
using UpdateFn = void(MS*)(Weather*);
using SetNowFn = void(MS*)(Weather*, uint32_t);
using ApplyFn = void(MS*)(Weather*, uint32_t, bool, bool);
using TypeFlagFn = void(MS*)(Weather*, uint32_t, bool);

uint32_t gCrt = 1, gSysTime = 0;
void* gWindArg = nullptr;
float gWindSpeed = 0;
int gWindCalls = 0;

MS int stub_rand() {
    gCrt = gCrt * 214013u + 2531011u;
    return static_cast<int>((gCrt >> 16) & 0x7fff);
}
MS float stub_cosf(float x) { return std::cos(x); }
MS uint32_t stub_time() { return gSysTime; }
MS void stub_void() {}
MS void stub_wind(void* p, float speed) {
    gWindArg = p;
    gWindSpeed = speed;
    gWindCalls++;
}

void patchJump(uint64_t at, const void* target) {
    uint8_t* p = reinterpret_cast<uint8_t*>(at);
    p[0] = 0x48, p[1] = 0xb8;
    std::memcpy(p + 2, &target, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

[[noreturn]] void fatal(const std::string& m) {
    std::fprintf(stderr, "tse_weather_oracle: %s\n", m.c_str());
    std::exit(2);
}

struct Rng {
    std::mt19937_64 g;
    explicit Rng(uint64_t s) : g(s) {}
    uint32_t u32() { return static_cast<uint32_t>(g()); }
    int range(int lo, int hi) { return lo + static_cast<int>(g() % static_cast<uint64_t>(hi - lo + 1)); }
    bool chance(int pct) { return static_cast<int>(g() % 100) < pct; }
    float f(float lo, float hi) { return lo + (hi - lo) * static_cast<float>(g() >> 40) / 16777216.0f; }
};

struct Count {
    const char* name;
    uint64_t checks = 0, bad = 0;
    void check(bool ok, const std::string& what, uint64_t i) {
        checks++;
        if (!ok && bad++ < 10) std::printf("MISMATCH %s case %llu: %s\n", name, static_cast<unsigned long long>(i), what.c_str());
    }
};

uint8_t* G(const pe::Image& e, uint64_t rva) { return reinterpret_cast<uint8_t*>(e.va(rva)); }
template <class T> void put(const pe::Image& e, uint64_t rva, T v) { std::memcpy(G(e, rva), &v, sizeof v); }
template <class T> T get(const pe::Image& e, uint64_t rva) {
    T v;
    std::memcpy(&v, G(e, rva), sizeof v);
    return v;
}

struct Fakes {
    alignas(16) uint8_t playerInfo[16] = {};
    alignas(16) uint8_t ped[0x100] = {};
    alignas(16) uint8_t clouds[0x40] = {};
};

void storeFrame(const pe::Image& e, Fakes& fk, const WeatherFrame& f) {
    put(e, 0x2e97278, f.frameMs);
    put(e, 0x2e97274, f.timestep);
    gSysTime = f.sysTimeMs;
    std::memcpy(fk.ped + 0x98, &f.playerZ, 4);
    put(e, 0x4712880, f.hour);
    put(e, 0x4712884, f.minute);
    put(e, 0x481c334, f.skipRain);
    put(e, 0x481c208, f.dryRate);
    put(e, 0x481c30c, f.temperature);
    put(e, 0x4152478, f.cameraZ);
    put(e, 0x481c350, f.windScale);
    std::memcpy(fk.clouds + 0x38, &f.cloudTransitionSec, 4);
}

void storeGlobals(const pe::Image& e, const WeatherGlobals& g, const WeatherRng& r) {
    put(e, 0x41a6d58, g.lightning);
    *G(e, 0x42d58c4) = g.cloudStarted;
    *G(e, 0x28abfdc) = g.cloudArg;
    *G(e, 0x42d58c5) = g.cloudRequest;
    std::memcpy(G(e, 0x2fa6a74), g.water, sizeof g.water);
    put(e, 0x2fa6ac0, g.waterWind);
    *G(e, 0x2faa7ac) = g.typeCut;
    put(e, 0x2884d68, g.cutFrames);
    put(e, 0x286ad40, r.mwc);
    gCrt = r.crt;
}

void loadGlobals(const pe::Image& e, WeatherGlobals& g, WeatherRng& r) {
    g.lightning = get<float>(e, 0x41a6d58);
    g.cloudStarted = *G(e, 0x42d58c4);
    g.cloudArg = *G(e, 0x28abfdc);
    g.cloudRequest = *G(e, 0x42d58c5);
    std::memcpy(g.water, G(e, 0x2fa6a74), sizeof g.water);
    g.waterWind = get<float>(e, 0x2fa6ac0);
    g.typeCut = *G(e, 0x2faa7ac);
    g.cutFrames = get<int32_t>(e, 0x2884d68);
    r.mwc = get<uint64_t>(e, 0x286ad40);
    r.crt = gCrt;
}

bool sameGlobals(const WeatherGlobals& a, const WeatherGlobals& b) {
    return std::memcmp(&a.lightning, &b.lightning, 4) == 0 && a.cloudStarted == b.cloudStarted &&
           a.cloudArg == b.cloudArg && a.cloudRequest == b.cloudRequest &&
           std::memcmp(a.water, b.water, sizeof a.water) == 0 && std::memcmp(&a.waterWind, &b.waterWind, 4) == 0 &&
           a.typeCut == b.typeCut && a.cutFrames == b.cutFrames;
}

// Byte offsets where two objects differ, with both values as floats.
std::string diff(const Weather& a, const Weather& b) {
    const uint8_t* pa = reinterpret_cast<const uint8_t*>(&a);
    const uint8_t* pb = reinterpret_cast<const uint8_t*>(&b);
    std::string s;
    int shown = 0;
    for (size_t o = 0; o < sizeof(Weather); o += 4) {
        if (std::memcmp(pa + o, pb + o, 4) == 0) continue;
        float fa, fb;
        uint32_t ua, ub;
        std::memcpy(&fa, pa + o, 4), std::memcpy(&fb, pb + o, 4), std::memcpy(&ua, pa + o, 4), std::memcpy(&ub, pb + o, 4);
        char buf[160];
        std::snprintf(buf, sizeof buf, "\n  +0x%04zx exe %08x (%.9g) port %08x (%.9g)", o, ua, fa, ub, fb);
        s += buf;
        if (++shown == 8) break;
    }
    return s;
}

std::string diffGlobals(const WeatherGlobals& a, const WeatherGlobals& b) {
    char buf[256];
    std::snprintf(buf, sizeof buf,
                  "\n  globals exe light %.9g cloud %d/%d/%d wind %.9g cut %d/%d | port light %.9g cloud %d/%d/%d wind %.9g cut %d/%d",
                  a.lightning, a.cloudStarted, a.cloudArg, a.cloudRequest, a.waterWind, a.typeCut, a.cutFrames, b.lightning,
                  b.cloudStarted, b.cloudArg, b.cloudRequest, b.waterWind, b.typeCut, b.cutFrames);
    return buf;
}

float unit(Rng& r) { return r.chance(10) ? (r.chance(50) ? 0.0f : 1.0f) : r.f(0, 1); }

Weather* randomWeather(Rng& r, bool sane) {
    Weather* w = static_cast<Weather*>(std::aligned_alloc(16, sizeof(Weather)));
    uint8_t* b = reinterpret_cast<uint8_t*>(w);
    for (size_t i = 0; i < sizeof(Weather); i++) b[i] = static_cast<uint8_t>(r.u32());
    w->numTypes = static_cast<uint32_t>(r.range(1, 32));
    for (uint32_t i = 0; i < 32; i++) {
        WeatherType& t = w->types[i];
        t.sun = unit(r), t.cloud = unit(r), t.windMin = r.f(0, 0.5f), t.windMax = r.f(0.2f, 1.0f);
        t.rain = i == 0 || r.chance(50) ? 0.0f : unit(r), t.snow = r.chance(70) ? 0.0f : unit(r);
        t.snowMist = r.chance(70) ? 0.0f : unit(r), t.fog = unit(r);
        t.lightning = r.chance(30), t.sandstorm = r.chance(20);
        for (float& x : t.water) x = r.f(-2, 2);
        t.cloudHash = static_cast<uint32_t>(r.range(1, 3));
    }
    auto type = [&] { return static_cast<uint32_t>(r.range(0, static_cast<int>(w->numTypes) - 1)); };
    w->cycleLen = static_cast<uint32_t>(r.chance(50) ? r.range(1, 8) : r.range(1, 256));
    for (int i = 0; i < 256; i++) {
        w->cycleType[i] = static_cast<uint8_t>(type());
        w->cycleMult[i] = static_cast<uint8_t>(r.chance(90) ? r.range(1, 4) : r.range(1, 255));
    }
    w->cycleType[r.range(0, static_cast<int>(w->cycleLen) - 1)] = 0;  // a dry entry, so the rain skip ends
    w->cycleBaseMs = r.chance(70) ? 120000u : static_cast<uint32_t>(r.range(1, 1000000));
    w->cycleIndex = static_cast<uint32_t>(r.range(0, static_cast<int>(w->cycleLen) - 1));
    w->durationMs = r.chance(70) ? w->cycleMult[w->cycleIndex] * w->cycleBaseMs : static_cast<uint32_t>(r.range(1, 2000000));
    w->timeMs = r.chance(85) ? static_cast<uint32_t>(r.range(0, static_cast<int>(w->durationMs))) : r.u32() % 4000000u;
    w->netTime = 0;
    w->overtimeLastSysMs = r.u32();
    w->cloudChangeSameCloudChance = unit(r), w->cloudChangeSameTypeChance = unit(r);
    w->prev = type(), w->next = type();
    w->interp = sane ? static_cast<float>(w->timeMs % (w->durationMs + 1)) / static_cast<float>(w->durationMs) : r.f(0, 1);
    w->rand0 = unit(r), w->rand1 = unit(r);
    w->overrideType = r.chance(60) ? -1 : static_cast<int32_t>(type());
    w->overrideBlend = unit(r);
    w->forcedNext = r.chance(80) ? -1 : static_cast<int32_t>(type());
    w->sun = unit(r), w->rain = unit(r), w->snow = unit(r), w->snowMist = unit(r), w->wind = unit(r);
    w->windLerp = r.f(0, 1);
    w->windLerpTarget = r.chance(40) ? w->windLerp + r.f(-0.0009f, 0.0009f) : r.f(0, 1);
    w->windSpeed = r.f(0, 12), w->fog = unit(r), w->wetness = unit(r), w->sandstorm = unit(r), w->night = unit(r);
    w->temperature = r.f(-10, 40), w->temperatureHere = r.f(-10, 40);
    for (float& x : w->water) x = r.f(-2, 2);
    w->windOverride = r.chance(80) ? -1.0f : unit(r);
    w->rainOverride = r.chance(80) ? -1.0f : unit(r);
    w->snowOverride = r.chance(80) ? -1.0f : unit(r);
    w->snowMistOverride = r.chance(80) ? -1.0f : unit(r);
    w->forcedType = r.chance(90) ? -1 : static_cast<int32_t>(type());
    w->overtimeMs = r.chance(50) ? 0u : static_cast<uint32_t>(r.range(1, 600000));
    w->overtimeLeftMs = w->overtimeMs && r.chance(90) ? static_cast<uint32_t>(r.range(0, static_cast<int>(w->overtimeMs)))
                                                     : static_cast<uint32_t>(r.range(0, 1000));
    w->overtimeT = r.chance(90) ? r.f(0, 1) : r.f(-0.5f, 1.5f);
    for (float* x : {&w->fromSun, &w->fromRain, &w->fromSnow, &w->fromSnowMist, &w->fromWind, &w->fromFog,
                     &w->fromLightning, &w->fromWetness, &w->fromSandstorm})
        *x = unit(r);
    for (float& x : w->fromWater) x = r.f(-2, 2);
    w->overtimeTypes[0] = type(), w->overtimeTypes[1] = type();
    w->overtimeTypeBlend = r.chance(10) ? 0.5f : unit(r);
    w->waterBlend = r.chance(50) ? 0.0f : unit(r);
    for (float& x : w->waterTarget) x = r.f(-2, 2);
    w->waterFadeMs = r.chance(50) ? 0.0f : r.f(1, 5000);
    w->waterFadeLeftMs = r.f(-100, 5000);
    w->waterFadeTo = unit(r);
    w->cloudChanged = r.chance(50);
    return w;
}

WeatherFrame randomFrame(Rng& r, const Weather& w) {
    WeatherFrame f;
    f.frameMs = r.chance(80) ? static_cast<uint32_t>(r.range(0, 100)) : static_cast<uint32_t>(r.range(0, 3000000));
    f.timestep = r.chance(90) ? static_cast<float>(f.frameMs) / 1000.0f : r.f(0, 0.2f);
    uint32_t left = w.overtimeLeftMs;
    f.sysTimeMs = w.overtimeLastSysMs + (r.chance(30) ? left + static_cast<uint32_t>(r.range(-3, 3)) : static_cast<uint32_t>(r.range(0, 100)));
    f.playerZ = r.chance(20) ? r.f(-10, 50) : r.chance(50) ? r.f(50, 200) : r.f(200, 1000);
    f.hour = r.chance(95) ? r.range(0, 23) : r.range(-5, 40);
    f.minute = r.chance(95) ? r.range(0, 59) : r.range(-100, 100);
    if (r.chance(30)) f.hour = r.chance(50) ? 6 : 19;
    f.skipRain = r.chance(50) ? 0.0f : r.chance(50) ? 1.0f : r.chance(20) ? 0.5f : r.f(0, 1);
    f.dryRate = r.f(0, 2);
    f.temperature = r.f(-10, 40);
    f.cameraZ = r.chance(30) ? r.f(0, 200) : r.chance(50) ? r.f(200, 1000) : r.f(1000, 2000);
    f.windScale = r.f(0, 2);
    f.cloudTransitionSec = r.f(0, 300);
    return f;
}

uint32_t crtSeed(Rng& r) {
    uint32_t s = r.u32();
    if (r.chance(30)) {  // first rand() small enough for the wind random walk (rand0 * 100 < 0.3)
        for (;; s = r.u32())
            if ((((s * 214013u + 2531011u) >> 16) & 0x7fff) < 99) break;
    }
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) fatal("usage: tse_weather_oracle <GTA5_Enhanced.dump.exe> [cases]");
    const uint64_t cases = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 40000;
    pe::Image exe = pe::map(argv[1]);
    pe::bind_imports(exe, [](const std::string&, const std::string& n) -> uint64_t {
        if (n == "rand") return reinterpret_cast<uint64_t>(&stub_rand);
        if (n == "cosf") return reinterpret_cast<uint64_t>(&stub_cosf);
        if (n == "timeGetTime") return reinterpret_cast<uint64_t>(&stub_time);
        return 0;
    });
    patchJump(exe.va(0xbc550), reinterpret_cast<const void*>(&stub_void));
    patchJump(exe.va(0x12d1690), reinterpret_cast<const void*>(&stub_wind));
    static Fakes fk;
    uint64_t ped = reinterpret_cast<uint64_t>(fk.ped), pinfo = reinterpret_cast<uint64_t>(fk.playerInfo),
             clouds = reinterpret_cast<uint64_t>(fk.clouds);
    std::memcpy(fk.playerInfo + 8, &ped, 8);
    put(exe, 0x434a958, pinfo);
    put(exe, 0x42d5a48, clouds);
    *G(exe, 0x2a7debc) = 0;  // not a network game
    put(exe, 0x3e31acc, 0);  // no replay playback
    for (int k = 0; k < 4; k++) *G(exe, 0x2e97414 + k) = 0;

    auto update = reinterpret_cast<UpdateFn>(exe.va(0x12cff80));
    auto setNow = reinterpret_cast<SetNowFn>(exe.va(0x12d2350));
    auto random = reinterpret_cast<UpdateFn>(exe.va(0x12d24c0));
    auto applyType = reinterpret_cast<ApplyFn>(exe.va(0x12d2250));
    auto persist = reinterpret_cast<TypeFlagFn>(exe.va(0x12d1fe0));
    auto override = reinterpret_cast<TypeFlagFn>(exe.va(0x12d23e0));

    Rng r(20261001);
    Count cUpd{"weather_update"}, cSeq{"weather_sequence"}, cNow{"set_weather_type_now"}, cRnd{"set_random_weather_type"},
        cWind{"wind_field_call"}, cApply{"apply_type"}, cPersist{"set_weather_type_now_persist"},
        cOverride{"set_override_weather"};
    uint64_t cuts = 0, wraps = 0, cloudReq = 0, overtimeEnds = 0, mwcSteps = 0, rainSkips = 0, seqFrames = 0;
    Weather* port = static_cast<Weather*>(std::aligned_alloc(16, sizeof(Weather)));

    auto runUpdate = [&](Weather* w, WeatherGlobals& g, WeatherRng& rg, const WeatherFrame& f, Count& c, uint64_t i) {
        std::memcpy(port, w, sizeof(Weather));
        WeatherGlobals pg = g;
        WeatherRng pr = rg;
        storeFrame(exe, fk, f);
        storeGlobals(exe, g, rg);
        uint32_t idx0 = w->cycleIndex, len = w->cycleLen;
        uint8_t started0 = g.cloudStarted;
        uint32_t ot0 = w->overtimeMs;
        float interp0 = w->interp;
        gWindCalls = 0;
        update(w);
        loadGlobals(exe, g, rg);
        weatherUpdate(*port, pg, pr, f);
        bool ok = std::memcmp(w, port, sizeof(Weather)) == 0 && sameGlobals(g, pg) && rg.crt == pr.crt && rg.mwc == pr.mwc;
        std::string what;
        if (!ok) what = diff(*w, *port) + diffGlobals(g, pg) + (rg.mwc != pr.mwc ? "\n  mwc differs" : "") + (rg.crt != pr.crt ? "\n  crt differs" : "");
        c.check(ok, what, i);
        cWind.check(gWindCalls == 1 && gWindArg == reinterpret_cast<uint8_t*>(w) + 0x1b60 &&
                        std::memcmp(&gWindSpeed, &w->windSpeed, 4) == 0,
                    "wind-field call", i);
        if (w->cycleIndex != idx0 && w->cycleIndex != (idx0 + 1) % len) rainSkips++;
        wraps += w->interp == 0.0f && interp0 > 0.0f;
        cloudReq += started0 && !g.cloudStarted;
        overtimeEnds += ot0 != 0 && w->overtimeMs == 0;
        return ok;
    };

    for (uint64_t i = 0; i < cases; i++) {
        const int kind = static_cast<int>(i % 8);
        Weather* w = randomWeather(r, kind == 7);
        WeatherGlobals g;
        g.lightning = r.f(0, 1), g.cloudStarted = 1, g.cloudArg = r.chance(50), g.cloudRequest = r.chance(50);
        for (float& x : g.water) x = r.f(-2, 2);
        WeatherRng rg;
        rg.crt = crtSeed(r);
        rg.mwc = (static_cast<uint64_t>(r.u32()) << 32) | r.u32();
        if (kind <= 4) {
            uint64_t mwc0 = rg.mwc;
            runUpdate(w, g, rg, randomFrame(r, *w), cUpd, i);
            mwcSteps += rg.mwc != mwc0;
        } else if (kind == 5) {
            uint32_t type = static_cast<uint32_t>(r.range(0, static_cast<int>(w->numTypes) - 1));
            if (r.chance(30)) type = r.chance(50) ? w->prev : w->next;
            g.typeCut = 0, g.cutFrames = r.range(0, 2);
            std::memcpy(port, w, sizeof(Weather));
            WeatherGlobals pg = g;
            WeatherRng pr = rg;
            storeGlobals(exe, g, rg);
            put(exe, 0x4710ad8, w->numTypes);
            int op = r.range(0, 3);
            bool quiet = r.chance(50), dry = r.chance(50);
            if (op == 0) setNow(w, type), weatherSetNow(*port, type);
            if (op == 1) applyType(w, type, quiet, dry), weatherApplyType(*port, pg, type, quiet, dry);
            if (op == 2) persist(w, type, 0), weatherSetNowPersist(*port, pg, type);
            if (op == 3) override(w, type, 0), weatherSetOverride(*port, pg, type);
            loadGlobals(exe, g, rg);
            bool ok = std::memcmp(w, port, sizeof(Weather)) == 0 && sameGlobals(g, pg);
            Count& c = op == 0 ? cNow : op == 1 ? cApply : op == 2 ? cPersist : cOverride;
            c.check(ok, ok ? "" : diff(*w, *port) + diffGlobals(g, pg), i);
            cuts += g.typeCut;
        } else if (kind == 6) {
            std::memcpy(port, w, sizeof(Weather));
            WeatherGlobals pg = g;
            WeatherRng pr = rg;
            storeGlobals(exe, g, rg);
            random(w);
            loadGlobals(exe, g, rg);
            weatherRandom(*port, pg, pr);
            bool ok = std::memcmp(w, port, sizeof(Weather)) == 0 && sameGlobals(g, pg) && rg.crt == pr.crt;
            cRnd.check(ok, ok ? "" : diff(*w, *port) + diffGlobals(g, pg), i);
        } else {
            // A run of frames from one state, like the game: 16-33 ms frames, the clock moving, occasional hitches.
            WeatherFrame f = randomFrame(r, *w);
            int frames = r.range(50, 400);
            for (int k = 0; k < frames; k++) {
                f.frameMs = r.chance(98) ? static_cast<uint32_t>(r.range(16, 33)) : static_cast<uint32_t>(r.range(1000, 200000));
                f.timestep = static_cast<float>(f.frameMs) / 1000.0f;
                f.sysTimeMs += f.frameMs;
                if (r.chance(5)) f.minute = (f.minute + 1) % 60;
                if (!runUpdate(w, g, rg, f, cSeq, i)) break;
                seqFrames++;
            }
        }
        std::free(w);
    }

    bool pass = true;
    for (Count* c : {&cUpd, &cSeq, &cNow, &cRnd, &cWind, &cApply, &cPersist, &cOverride}) {
        std::printf("%-26s %8llu checks %6llu mismatches\n", c->name, static_cast<unsigned long long>(c->checks),
                    static_cast<unsigned long long>(c->bad));
        pass = pass && c->bad == 0 && c->checks > 0;
    }
    std::printf("coverage: %llu sequence frames, %llu entry changes, %llu rain skips, %llu cloud requests, "
                "%llu over-time ends, %llu wind walk steps, %llu type cuts\n",
                static_cast<unsigned long long>(seqFrames), static_cast<unsigned long long>(wraps),
                static_cast<unsigned long long>(rainSkips), static_cast<unsigned long long>(cloudReq),
                static_cast<unsigned long long>(overtimeEnds), static_cast<unsigned long long>(mwcSteps),
                static_cast<unsigned long long>(cuts));
    std::printf(pass ? "PASS\n" : "FAIL\n");
    std::free(port);
    return pass ? 0 : 1;
}

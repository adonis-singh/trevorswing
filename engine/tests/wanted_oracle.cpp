// Differential test of the engine's CWanted functions (engine/src/ambient/wanted.cpp) against GTA5_Enhanced's code,
// mapped from the runtime dump and called in-process (tests/math/pe.h). Random CWanted fields, ped and vehicle
// state, globals and tuning tables are written into fake GTA objects and the image's globals, and the result bits
// and the CRT rand() state are compared. rand and sqrtf are bound to the port's generator and std::sqrt.
//   tse_wanted_oracle <GTA5_Enhanced.dump.exe> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

#include "../../tests/math/pe.h"
#include "tse/wanted.h"

using namespace tse::ambient;

namespace {

#define MS __attribute__((ms_abi))
using DifficultyFn = float(MS*)(void*);

uint32_t gCrt = 1;

MS int stub_rand() {
    gCrt = gCrt * 214013u + 2531011u;
    return static_cast<int>((gCrt >> 16) & 0x7fff);
}
MS float stub_sqrtf(float x) { return std::sqrt(x); }

[[noreturn]] void fatal(const std::string& m) {
    std::fprintf(stderr, "tse_wanted_oracle: %s\n", m.c_str());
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

uint8_t* G(const pe::Image& e, uint64_t rva) { return reinterpret_cast<uint8_t*>(e.va(rva)); }
template <class T> void put(void* p, T v) { std::memcpy(p, &v, sizeof v); }
template <class T> void put(const pe::Image& e, uint64_t rva, T v) { put(G(e, rva), v); }
uint32_t bits(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
}

struct alignas(16) Fakes {
    uint8_t wanted[0x600];
    uint8_t ped[0x1600];
    uint8_t vehicle[0xd00];
    float sp[6], mp[6];
};

// Weights and positions with exact edge values mixed in.
float pick(Rng& r, float lo, float hi, std::initializer_list<float> edges) {
    if (r.chance(15)) return *(edges.begin() + r.range(0, static_cast<int>(edges.size()) - 1));
    return r.f(lo, hi);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) fatal("usage: tse_wanted_oracle <GTA5_Enhanced.dump.exe> [cases]");
    const uint64_t cases = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 500000;
    pe::Image exe = pe::map(argv[1]);
    pe::bind_imports(exe, [](const std::string&, const std::string& n) -> uint64_t {
        if (n == "rand") return reinterpret_cast<uint64_t>(&stub_rand);
        if (n == "sqrtf") return reinterpret_cast<uint64_t>(&stub_sqrtf);
        return 0;
    });
    auto difficulty = reinterpret_cast<DifficultyFn>(exe.va(0x12cdd30));
    static Fakes fk;
    put(exe, 0x4716fa8, reinterpret_cast<uint64_t>(fk.sp));
    put(exe, 0x4716fb0, uint16_t{6});
    put(exe, 0x4716fb8, reinterpret_cast<uint64_t>(fk.mp));
    put(exe, 0x4716fc0, uint16_t{6});

    Rng r(20261001);
    uint64_t checks = 0, bad = 0, early = 0, radiusUsed = 0, heli = 0, decayed = 0, clampHi = 0, clampLo = 0;
    for (uint64_t i = 0; i < cases; i++) {
        WantedTuning t{};
        for (int l = 0; l < 6; l++) {
            t.spRadius[l] = pick(r, -50, 900, {0.0f, 145.0f, 850.0f});
            t.mpRadius[l] = pick(r, -50, 900, {0.0f, 300.0f});
            WantedDifficulty& d = t.difficulty[l];
            d.base = pick(r, -0.5f, 1.5f, {0.0f, 0.75f, 1.0f});
            d.baseWeight = pick(r, -0.5f, 1.5f, {0.0f, 1.0f});
            d.radiusWeight = pick(r, -0.5f, 1.0f, {0.0f, 0.25f});
            d.randomWeight = pick(r, -0.5f, 1.0f, {0.0f, 0.1f});
            d.decayMaxSec = pick(r, -10, 400, {0.0f, 60.0f, 300.0f});
            d.decayWeight = pick(r, -0.5f, 1.5f, {0.0f, 1.0f});
            d.decayGated = r.chance(40);
        }
        t.heliRadiusScale = pick(r, -1, 3, {0.0f, 1.5f});
        WantedDifficultyIn in{};
        in.level = r.chance(90) ? r.range(0, 5) : r.range(-3, 9);
        in.centreX = pick(r, -3000, 3000, {0.0f});
        in.centreY = pick(r, -3000, 3000, {0.0f});
        in.decaySec = pick(r, -20, 500, {0.0f, -0.0f, 60.0f, 300.0f});
        in.hasPed = r.chance(95);
        in.pedX = r.chance(10) ? in.centreX : pick(r, -3000, 3000, {0.0f});
        in.pedY = r.chance(10) ? in.centreY : pick(r, -3000, 3000, {0.0f});
        in.useRadius = r.chance(70);
        in.network = r.chance(30);
        in.decayGate = r.chance(50);
        bool flag = r.chance(60), hasVehicle = r.chance(70);
        uint32_t vtype = static_cast<uint32_t>(r.range(6, 11));
        in.inHeli = flag && hasVehicle && (vtype & ~1u) == 8;
        uint32_t seed = r.u32();

        std::memset(fk.wanted, 0, sizeof fk.wanted);
        std::memset(fk.ped, 0, sizeof fk.ped);
        std::memset(fk.vehicle, 0, sizeof fk.vehicle);
        put(fk.wanted + 0x4e0, in.hasPed ? reinterpret_cast<uint64_t>(fk.ped) : uint64_t{0});
        put(fk.wanted + 0xb8, in.level);
        put(fk.wanted + 0x60, in.centreX);
        put(fk.wanted + 0x64, in.centreY);
        put(fk.wanted + 0x9c, in.decaySec);
        put(fk.ped + 0x90, in.pedX);
        put(fk.ped + 0x94, in.pedY);
        fk.ped[0x144b] = static_cast<uint8_t>((flag ? 0x40 : 0) | (r.u32() & 0xbf));
        put(fk.ped + 0x1530, hasVehicle ? reinterpret_cast<uint64_t>(fk.vehicle) : uint64_t{0});
        put(fk.vehicle + 0xc28, vtype);
        std::memcpy(fk.sp, t.spRadius, sizeof fk.sp);
        std::memcpy(fk.mp, t.mpRadius, sizeof fk.mp);
        put(exe, 0x4717060, t.heliRadiusScale);
        *G(exe, 0x471603e) = in.useRadius;
        *G(exe, 0x29cb211) = in.network;
        *G(exe, 0x472daa0) = in.decayGate;
        for (int l = 0; l < 6; l++) {
            const WantedDifficulty& d = t.difficulty[l];
            uint8_t* p = G(exe, 0x4716078 + l * 0x28);
            float v[6] = {d.base, d.baseWeight, d.radiusWeight, d.randomWeight, d.decayMaxSec, d.decayWeight};
            std::memcpy(p, v, sizeof v);
            p[0x18] = d.decayGated;
        }

        gCrt = seed;
        float game = difficulty(fk.wanted);
        uint32_t portSeed = seed;
        float port = wantedDifficulty(in, t, portSeed);
        checks++;
        if (bits(game) != bits(port) || gCrt != portSeed) {
            if (bad++ < 10)
                std::printf("MISMATCH case %llu: level %d game %.9g (%08x) port %.9g (%08x), rand %08x / %08x\n",
                            static_cast<unsigned long long>(i), in.level, game, bits(game), port, bits(port), gCrt,
                            portSeed);
        }
        bool inRange = in.hasPed && static_cast<uint32_t>(in.level) <= 5;
        early += !inRange;
        if (inRange) {
            radiusUsed += in.useRadius;
            heli += in.useRadius && in.inHeli;
            decayed += !t.difficulty[in.level].decayGated || in.decayGate;
            clampHi += game == 1.0f;
            clampLo += game == 0.0f;
        }
    }
    std::printf("wanted_difficulty: %llu checks, %llu mismatches (early return %llu, radius term %llu, heli scale %llu, "
                "decay %llu, clamped to 1 %llu, to 0 %llu)\n",
                static_cast<unsigned long long>(checks), static_cast<unsigned long long>(bad),
                static_cast<unsigned long long>(early), static_cast<unsigned long long>(radiusUsed),
                static_cast<unsigned long long>(heli), static_cast<unsigned long long>(decayed),
                static_cast<unsigned long long>(clampHi), static_cast<unsigned long long>(clampLo));
    return bad != 0;
}

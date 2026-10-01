// Differential test of the translated wind field (engine/src/ambient/wind.cpp: the weather init's wind part
// 0x12cf417 and the wind update 0x12d1690 with the field update 0x1c5ec80, its disturbance groups and gusts)
// against GTA5_Enhanced's own code, mapped from the runtime dump and called in-process (tests/math/pe.h). The
// exe's init 0x12cf3f0 (mode 1) and the translation each build the field from the same state on the image's weather
// 0x4710ad8, then every case sets the weather's wind, the timers, the camera, the player (ped, velocity, bounds)
// and the gust angles at random and runs frames, some with new disturbances added to the field's groups by the
// exe's own adds (explosions 0x12d2ba0, 0x12d2aa0, 0x12d2b10, 0x12d2c50 and the 0x1c61420 records 0x12d2830 adds).
// Each frame: arena and globals are saved, the exe runs, the result is kept, all is restored and the translation
// runs on the same memory (its globals are the mapped image's); arena and globals must be equal byte for byte.
// Allocation, water height and river flow are one fake for both sides; the player ped's velocity is the game's
// GetVelocity 0x1b826c0 on a fake ped (physics instance, collider and flags at random).
//   tse_wind_oracle <GTA5_Enhanced.dump.exe> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "ambient_fake_host.h"
#include "tse/weather.h"
#include "tse/wind.h"

using namespace ambient_oracle;

namespace {

// the globals the wind code reads or writes
constexpr struct {
    uint64_t rva, size;
    const char* label;
} kWindRegions[] = {
    {0x286ad40, 0x10, "rng"},       {0x29427e0, 0x200, "noise"},   {0x2e97200, 0x480, "timers"},
    {0x2fa6d90, 0x10, "viewport"},  {0x2fa8b60, 0x20, "buffers"},  {0x3d73c30, 0x8, "wind"},
    {0x3e31ac0, 0x10, "replay"},    {0x4152470, 0x10, "camera"},   {0x42eaaf0, 0x10, "scale"},
    {0x42eb690, 0x10, "origin"},    {0x434a958, 0x8, "player"},    {0x481e6fc, 0x10, "grid"},
    {0x4710ad8, 0x1cb0, "weather"},  {0x481dd50, 0x10, "zero"},
};
size_t windRegionBytes() {
    size_t n = 0;
    for (auto& r : kWindRegions) n += r.size;
    return n;
}
void windRegionsOut(const Exe& e, uint8_t* dst) {
    for (auto& r : kWindRegions) std::memcpy(dst, reinterpret_cast<const void*>(e.at(r.rva)), r.size), dst += r.size;
}
void windRegionsIn(const Exe& e, const uint8_t* src) {
    for (auto& r : kWindRegions) std::memcpy(reinterpret_cast<void*>(e.at(r.rva)), src, r.size), src += r.size;
}
void printWindRegionDiff(const std::vector<uint8_t>& exe, const std::vector<uint8_t>& port) {
    size_t at = 0;
    for (auto& r : kWindRegions) {
        for (size_t k = 0; k < r.size; k++)
            if (exe[at + k] != port[at + k]) {
                std::printf(", %s +%#zx exe %02x port %02x", r.label, k, exe[at + k], port[at + k]);
                break;
            }
        at += r.size;
    }
}

// the field's disturbance groups: offset in the field, entries pointer and count in the group, entry stride; an
// entry's +0x24 is its active flag
constexpr struct {
    uint64_t at, entries, count, stride;
} kGroups[] = {{0x8, 0x18, 0x20, 0x60},  {0x30, 0x18, 0x20, 0x60}, {0x58, 0x18, 0x20, 0x50},
               {0x80, 0x18, 0x20, 0x60}, {0xa8, 0x18, 0x20, 0x60}, {0xd0, 0x40, 0x48, 0x60}};

uint32_t mix(uint32_t a, uint32_t b) {
    uint32_t h = a * 0x9e3779b1u ^ b * 0x85ebca77u;
    return h ^ (h >> 15);
}
// water height 0xb0c0c0: type 0 none, 1 ocean, 2 river from the position's bits; height near the position's z
uint32_t fakeWaterHeight(uint64_t position, uint64_t height) {
    uint32_t h = mix(get<uint32_t>(position), get<uint32_t>(position + 4));
    put<float>(height, get<float>(position + 8) + float(int(h >> 8 & 0xff) - 128) * 0.05f);
    return h % 3;
}
// river flow 0x3340d0: (x, y) from the position's bits
void fakeRiverFlow(uint64_t position, uint64_t flow) {
    uint32_t h = mix(get<uint32_t>(position + 4), get<uint32_t>(position));
    put<float>(flow, float(int(h & 0xffff) - 0x8000) * 1e-4f);
    put<float>(flow + 4, float(int(h >> 16) - 0x8000) * 1e-4f);
}
MS uint64_t exe_windAlloc(uint64_t size, uint64_t align) { return arenaAlloc(size, align); }
MS uint32_t exe_windWaterHeight(uint64_t position, uint64_t height) { return fakeWaterHeight(position, height); }
MS void exe_riverFlow(uint64_t position, uint64_t flow) { fakeRiverFlow(position, flow); }

struct OracleWindHost final : tse::wind::WindHost {
    uint64_t alloc(uint64_t size, uint64_t align) override { return arenaAlloc(size, align); }
    uint32_t waterHeight(uint64_t position, uint64_t height) override { return fakeWaterHeight(position, height); }
    void riverFlow(uint64_t position, uint64_t flow) override { fakeRiverFlow(position, flow); }
} g_windHost;

struct State {
    std::vector<uint8_t> arena, regions;
    uint64_t used;
};
void save(const Exe& e, State& s) {
    s.used = g_host.used;
    s.arena.assign(g_arena, g_arena + g_host.used);
    s.regions.resize(windRegionBytes());
    windRegionsOut(e, s.regions.data());
}
void restore(const Exe& e, const State& s) {
    g_host.used = s.used;
    std::memcpy(g_arena, s.arena.data(), s.arena.size());
    windRegionsIn(e, s.regions.data());
}
// prints the first difference of two states, false when equal
bool report(const char* what, const State& exe, const State& port) {
    if (exe.used == port.used && exe.arena == port.arena && exe.regions == port.regions) return false;
    std::printf("MISMATCH %s: arena used %#llx/%#llx", what, (unsigned long long)exe.used,
                (unsigned long long)port.used);
    for (size_t k = 0; k < std::min(exe.arena.size(), port.arena.size()); k++)
        if (exe.arena[k] != port.arena[k]) {
            std::printf(", arena +%#zx exe %02x port %02x", k, exe.arena[k], port.arena[k]);
            break;
        }
    printWindRegionDiff(exe.regions, port.regions);
    std::printf("\n");
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) fatal("usage: tse_wind_oracle <GTA5_Enhanced.dump.exe> [cases]");
    const uint64_t cases = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 500;

    Exe ex = mapExe(argv[1]);
    auto at = [&](uint64_t rva) { return ex.at(rva); };
    patchJump(at(0x16b0), (const void*)&exe_windAlloc);
    patchJump(at(0xb0c0c0), (const void*)&exe_windWaterHeight);
    patchJump(at(0x3340d0), (const void*)&exe_riverFlow);
    tse::wind::gWindHost = &g_windHost;
    auto exeInit = reinterpret_cast<void(MS*)(uint64_t, uint32_t)>(at(0x12cf3f0));
    auto exeUpdate = reinterpret_cast<void(MS*)(uint64_t, float)>(at(0x12d1690));
    auto addA = reinterpret_cast<void(MS*)(uint64_t, uint64_t, uint64_t, float, float, float, float, float)>(
        at(0x12d2ba0));
    auto addB = reinterpret_cast<void(MS*)(uint64_t, uint64_t, float, float)>(at(0x12d2aa0));
    auto addC = reinterpret_cast<void(MS*)(uint64_t, uint64_t, uint64_t, float, float, float)>(at(0x12d2b10));
    auto addE = reinterpret_cast<void(MS*)(uint64_t, uint64_t, uint64_t, float, float)>(at(0x12d2c50));
    auto recordD = reinterpret_cast<void(MS*)(uint64_t, uint32_t, uint64_t, uint64_t)>(at(0x1c61420));

    std::mt19937_64 rng(4247);
    auto coin = [&](int pct) { return int(rng() % 100) < pct; };
    auto uni = [&](float lo, float hi) { return lo + (hi - lo) * float((rng() >> 40) * (1.0 / (1ull << 24))); };

    // the player: info [0x434a958] with the ped at +8; the ped's vtable (vf 0x388 GetVelocity), position +0x90,
    // model info +0x20 (bounds z +0x38 / +0x48), physics instance +0x50 (+0x48 archetype with the type at +0x5c,
    // +0x50 collider with the velocity at +0x80), velocities +0x210 / +0x300 / +0x4d0 and their flags
    g_host = HostState{};
    const uint64_t weather = at(0x4710ad8);
    uint64_t info = arenaAlloc(0x10, 16), ped = arenaAlloc(0x1600, 16), model = arenaAlloc(0x60, 16);
    uint64_t vtable = arenaAlloc(0x400, 16), inst = arenaAlloc(0x60, 16), arch = arenaAlloc(0x60, 16);
    uint64_t collider = arenaAlloc(0x100, 16);
    put<uint64_t>(vtable + 0x388, at(0x1b826c0));
    put<uint64_t>(ped, vtable);
    put<uint64_t>(ped + 0x20, model);
    put<uint64_t>(at(0x434a958), info);
    auto& w = *reinterpret_cast<tse::ambient::Weather*>(weather);

    State saved, exeOut, portOut;
    uint64_t mismatches = 0, frames = 0, playerFrames = 0, changed = 0, active[6] = {};
    save(ex, saved);
    g_phase = "exe init";
    exeInit(weather, 1);
    save(ex, exeOut);
    restore(ex, saved);
    g_phase = "translation init";
    tse::wind::windInit(w);
    save(ex, portOut);
    if (report("init", exeOut, portOut)) {
        mismatches++;
        restore(ex, exeOut);
    }

    for (uint64_t c = 0; c < cases; c++) {
        put<uint32_t>(at(0x3e31acc), coin(85) ? 0 : uint32_t(rng() % 3));
        put<uint64_t>(at(0x286ad40), rng());
        put<float>(weather + 0x1b90, uni(0, 6.2831853f));
        put<float>(weather + 0x1b94, coin(50) ? get<float>(weather + 0x1b90) : uni(0, 6.2831853f));
        w.windSpeed = coin(10) ? 0.0f : uni(0, 24);
        put<float>(at(0x42eaaf4), coin(20) ? 1.0f : uni(0, 2));
        put<float>(at(0x481e708), uni(-20, 300));
        for (auto& g : kGroups) put<uint8_t>(get<uint64_t>(at(0x3d73c30)) + g.at + 8, coin(50));  // spawn flag
        put<uint64_t>(ped + 0x50, coin(70) ? inst : 0);
        put<uint64_t>(inst + 0x48, coin(70) ? arch : 0);
        put<uint32_t>(arch + 0x5c, coin(30) ? 0xd : uint32_t(rng() % 16));
        put<uint64_t>(inst + 0x50, coin(70) ? collider : 0);
        put<uint8_t>(ped + 0x14a2, uint8_t(rng()));
        put<uint8_t>(ped + 0x1128, uint8_t(rng()));
        put<uint8_t>(ped + 0x278, uint8_t(rng()));
        const bool player = coin(80);
        put<uint64_t>(info + 8, player ? ped : 0);
        float cx = uni(-4000, 4000), cy = uni(-4000, 4000), cz = uni(-50, 400);
        for (int k = 0; k < 4; k++) put<float>(model + 0x38 + 4 * k, uni(-1, 0)), put<float>(model + 0x48 + 4 * k, uni(0, 3));
        for (int f = 0; f < 40; f++) {
            cx += uni(-30, 30), cy += uni(-30, 30), cz += uni(-5, 5);
            const float cam[4] = {cx, cy, cz, 0}, pos[4] = {cx + uni(-10, 10), cy + uni(-10, 10), cz + uni(-3, 3), 0};
            for (int k = 0; k < 4; k++) {
                put<float>(at(0x2e97660) + 4 * k, cam[k]);
                put<float>(at(0x4152470) + 4 * k, cam[k] + uni(-1, 1));
                put<float>(at(0x42eb690) + 4 * k, cam[k]);
                put<float>(ped + 0x90 + 4 * k, pos[k]);
                for (uint64_t v : {ped + 0x210, ped + 0x300, ped + 0x4d0, collider + 0x80})
                    put<float>(v + 4 * k, coin(30) ? 0.0f : uni(-40, 40));
            }
            put<float>(at(0x2e97274), coin(5) ? 0.0f : uni(0.004f, 0.05f));
            put<uint32_t>(at(0x2e97268), uint32_t(rng()));
            put<uint32_t>(at(0x2e9722c), uint32_t(rng()));
            for (int n = f == 0 ? 4 : coin(25); n > 0; n--) {
                alignas(16) float p[4] = {cx + uni(-60, 60), cy + uni(-60, 60), cz + uni(-5, 5), 0};
                alignas(16) float d[4] = {uni(-1, 1), uni(-1, 1), uni(-0.3f, 0.3f), 0};
                const uint64_t pa = reinterpret_cast<uint64_t>(p), da = reinterpret_cast<uint64_t>(d);
                g_phase = "exe add";
                switch (rng() % 5) {
                case 0: addA(weather, pa, da, uni(0, 30), uni(0, 20), uni(0, 20), uni(0, 2), uni(0, 2)); break;
                case 1: addB(weather, pa, uni(0, 30), uni(0, 20)); break;
                case 2: addC(weather, pa, da, uni(0, 30), uni(0, 20), uni(0, 2)); break;
                case 3: {
                    alignas(16) float params[8] = {d[0], d[1], d[2], 0, uni(0, 20), uni(0, 2), 0, 0};
                    alignas(16) uint8_t record[0x100];
                    const uint64_t ra = reinterpret_cast<uint64_t>(record), group = get<uint64_t>(weather + 0x1b78);
                    recordD(ra, 1, pa, reinterpret_cast<uint64_t>(params));
                    reinterpret_cast<void(MS*)(uint64_t, uint64_t)>(get<uint64_t>(get<uint64_t>(group) + 0x20))(group,
                                                                                                             ra);
                    break;
                }
                default: addE(weather, pa, da, uni(0, 30), uni(0, 20)); break;
                }
            }

            save(ex, saved);
            g_phase = "exe";
            exeUpdate(weather + 0x1b60, w.windSpeed);
            save(ex, exeOut);
            restore(ex, saved);
            g_phase = "translation";
            tse::wind::windUpdate(w);
            save(ex, portOut);
            frames++;
            playerFrames += player;
            for (size_t k = 0; k < saved.arena.size(); k++) changed += saved.arena[k] != exeOut.arena[k];
            for (size_t k = 0; k < saved.regions.size(); k++) changed += saved.regions[k] != exeOut.regions[k];
            const uint64_t field = get<uint64_t>(at(0x3d73c30));
            for (int g = 0; g < 6; g++) {
                const uint64_t group = field + kGroups[g].at, entries = get<uint64_t>(group + kGroups[g].entries);
                for (uint32_t k = 0; k < get<uint16_t>(group + kGroups[g].count); k++)
                    active[g] += get<uint8_t>(entries + k * kGroups[g].stride + 0x24) != 0;
            }
            const std::string what = "case " + std::to_string(c) + " frame " + std::to_string(f);
            if (report(what.c_str(), exeOut, portOut)) {
                if (++mismatches >= 10) break;
                restore(ex, exeOut);
            }
        }
        if (mismatches >= 10) break;
    }
    std::printf("wind oracle: %llu cases, %llu wind updates (%llu with the player), %llu bytes written by the exe, "
                "active disturbances per frame and group %llu %llu %llu %llu %llu %llu; %llu mismatches\n",
                (unsigned long long)cases, (unsigned long long)frames, (unsigned long long)playerFrames,
                (unsigned long long)changed, (unsigned long long)active[0], (unsigned long long)active[1],
                (unsigned long long)active[2], (unsigned long long)active[3], (unsigned long long)active[4],
                (unsigned long long)active[5], (unsigned long long)mismatches);
    return mismatches != 0;
}

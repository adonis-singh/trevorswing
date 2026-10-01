// Differential test of the translated ambient zone update (engine/src/ambient/ambient_audio.cpp, 0x1df8970 and its
// callees) against GTA5_Enhanced's own code, mapped from the runtime dump and called in-process (tests/math/pe.h).
// Zones are built by the exe's constructor 0x1dfedb0 in one arena, in half the cases from random dat151 zone and rule
// objects (layouts in docs/re-gta/audio.md), in the others from the game's own zones and their rules (copies out of
// the audiotool export, loaded with tse::audio::MetadataStore), then updated for a sequence of frames (listener around
// the first zone, time, minute of day, rain, distance, network flag, timers random). Each frame: the arena and the exe's globals are saved, the exe runs, the
// result is kept, the arena is restored, the saved globals go into tse::audio::gAmbient and the translation runs;
// arena, globals and the host's call log must be equal byte for byte.
// The calls the translation leaves to the AmbientHost go to one fake for both sides (ambient_fake_host.h).
//   tse_ambient_audio_oracle <GTA5_Enhanced.dump.exe> <export dir, data/engine/audio/rel> [cases]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "ambient_fake_host.h"
#include "tse/ambient_audio.h"
#include "tse/audio_metadata.h"

using namespace tse::audio;
using namespace ambient_oracle;

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_ambient_audio_oracle <GTA5_Enhanced.dump.exe> <export dir> [cases]");
    const uint64_t cases = argc > 3 ? std::strtoull(argv[3], nullptr, 0) : 2000;

    // the game's zones (type 0x25) and rules (0x26); an object's bytes run to the next object in its chunk
    MetadataStore store;
    for (size_t n = 0;; n++) {
        std::filesystem::path p = std::filesystem::path(argv[2]) / (std::to_string(n) + ".rel");
        if (!std::filesystem::exists(p)) break;
        std::ifstream f(p, std::ios::binary);
        std::vector<uint8_t> rel{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        if (get<uint32_t>(uint64_t(rel.data())) == 151) store.load(rel, p.filename().string());
    }
    if (store.chunks.empty()) fatal("ambient oracle: no dat151 files in " + std::string(argv[2]));
    auto extent = [&](const uint8_t* obj) {
        for (const MetadataChunk& ch : store.chunks) {
            if (obj < ch.data.data() || obj >= ch.data.data() + ch.data.size()) continue;
            uint32_t off = uint32_t(obj - ch.data.data()), end = uint32_t(ch.data.size());
            for (size_t i = 0; i < ch.index.size(); i += 2)
                if (ch.index[i] > off && ch.index[i] < end) end = ch.index[i];
            return size_t(end - off);
        }
        fatal("ambient oracle: object outside the store");
    };
    struct RealZone {
        uint32_t hash;
        const uint8_t* obj;
        float x, y;
    };
    std::vector<RealZone> realZones;
    for (const MetadataChunk& ch : store.chunks)
        for (size_t i = 0; i < ch.index.size(); i += 2) {
            const uint8_t* obj = store.object(ch.index[i + 1], 0x25);
            if (obj != ch.data.data() + ch.index[i]) continue;
            bool rulesFound = true;
            for (uint32_t r = 0; r < obj[0xe6]; r++)
                rulesFound &= store.object(get<uint32_t>(uint64_t(obj) + 0xe8 + 4 * r), 0x26) != nullptr;
            if (rulesFound)
                realZones.push_back({ch.index[i + 1], obj, get<float>(uint64_t(obj) + 0x10),
                                     get<float>(uint64_t(obj) + 0x14)});
        }
    if (realZones.empty()) fatal("ambient oracle: no zones in the export");
    uint64_t realCases = 0, realRules = 0;
    Exe ex = mapExe(argv[1]);
    auto at = [&](uint64_t rva) { return ex.at(rva); };

    // the curves (dat16) manager 0x3f9ffb0, which zone construction and curve instances read, loaded by the exe's own
    // 0xa95510 from the export with a heap of its own; the rest of the exe gets the fake host's heap below
    loadManager(ex, 0x3f9ffb0, argv[2], 16);
    patchCuts(ex);

    // zone constructor (zone, data, hash, interior, rotation offset) and update
    auto construct = reinterpret_cast<void(MS*)(uint64_t, uint64_t, uint32_t, uint8_t, float)>(at(0x1dfedb0));
    auto update = reinterpret_cast<void(MS*)(uint64_t, uint32_t, uint64_t, uint8_t, float, uint32_t)>(at(0x1df8970));

    // the dump's globals as the starting state of both sides; heap pointers replaced by arena objects
    std::vector<uint8_t> savedRegions(regionBytes()), exeRegions(regionBytes());

    std::mt19937_64 rng(4242);
    auto coin = [&](int pct) { return int(rng() % 100) < pct; };
    auto uni = [&](float lo, float hi) { return lo + (hi - lo) * float((rng() >> 40) * (1.0 / (1ull << 24))); };
    auto two = [&]() { return uint32_t(coin(55) ? 0 : rng() % 4); };

    uint64_t frames = 0, mismatches = 0, active = 0, playing = 0;
    HostState totals{};
    for (uint64_t c = 0; c < cases; c++) {
        g_host = HostState{};
        g_host.rng = rng();
        g_host.slotsFree = uint32_t(rng() % 8);
        g_objects.clear();
        g_variableHashes.clear();

        // globals: settings table, player ped, listener speed, instance lists, RNG seed, flags
        g_settingsCount = 64;
        g_settings = arenaAlloc(0x1b0 * g_settingsCount, 16);
        uint64_t table = arenaAlloc(0x83c8, 16);
        put<uint64_t>(table + 0x83c0, g_settings);
        put<uint64_t>(at(0x4f1c920), table);
        uint64_t ped = arenaAlloc(0xa0, 16), info = arenaAlloc(0x10, 16);
        put<uint64_t>(info + 8, ped);
        put<uint64_t>(at(0x434a958), info);
        uint64_t speed = arenaAlloc(16, 16);
        put<float>(speed, coin(50) ? uni(0, 30) : 0.0f);
        put<uint64_t>(at(0x49e35c0), speed);
        std::memset(reinterpret_cast<void*>(at(0x49e6190)), 0, 30 * 8);
        // audio scene registry (10 x {+0 cleared per frame, +4 count, +8 hash, +0x10 scene}), partly taken by
        // other zones' scenes; scene hashes from a small pool so zones share them
        std::memset(reinterpret_cast<void*>(at(0x49e6280)), 0, 10 * 0x18);
        uint32_t scenePool[3] = {uint32_t(rng()) | 1, uint32_t(rng()) | 1, uint32_t(rng()) | 1};
        if (coin(50))
            for (uint32_t k = 0; k < 10; k++)
                if (coin(60)) {
                    put<uint32_t>(at(0x49e6288 + 0x18 * k), coin(30) ? scenePool[rng() % 3] : uint32_t(rng()));
                    put<uint64_t>(at(0x49e6290 + 0x18 * k), arenaAlloc(0x40, 16));
                }
        put<int32_t>(at(0x49e6160), int32_t(rng() % 3) - 1);
        put<uint64_t>(at(0x3fa337c), rng());
        put<uint8_t>(at(0x29cb211), coin(10));
        put<uint8_t>(at(0x29445b8), coin(70));
        put<uint64_t>(at(0x289dc90), 0);  // no replay recorder (the translation drops its calls)

        // curve instances (0xa84ed0 layout: +0 curve data, +8..+0x1c parameters, +0x20/+0x24 input range,
        // +0x28 type, +0x29 clamp, +0x2a): the ambient entity's 0x49e5e58 and the emitter object's 0x3f58890+0x190
        auto randomCurve = [&](uint64_t inst) {
            uint32_t n = 2 + uint32_t(rng() % 5);
            uint64_t d = arenaAlloc(0x18 + 8 * n, 16);
            put<uint32_t>(d + 0x10, n);
            float x = uni(-1, 0.5f);
            for (uint32_t k = 0; k < n; k++) {
                put<float>(d + 0x14 + 8 * k, x), put<float>(d + 0x18 + 8 * k, uni(-1, 2));
                x += uni(0.01f, 0.8f);
            }
            put<uint64_t>(inst, d);
            for (uint32_t o = 8; o < 0x20; o += 4) put<float>(inst + o, uni(-2, 2));
            float lo = uni(-0.5f, 0.5f);
            put<float>(inst + 0x20, lo), put<float>(inst + 0x24, lo + uni(0.1f, 2));
            put<uint8_t>(inst + 0x28, uint8_t(rng() % 16));
            put<uint8_t>(inst + 0x29, coin(50)), put<uint8_t>(inst + 0x2a, coin(50));
        };
        randomCurve(at(0x49e5e58));
        randomCurve(at(0x3f58890 + 0x190));
        uint64_t emitterKind = arenaAlloc(0x10, 16);
        put<uint8_t>(emitterKind + 8, coin(80) ? 5 : 1);
        put<uint64_t>(at(0x3f58890 + 0x158), coin(80) ? emitterKind : 0);

        // the game's zones: the first at random, the others within 400 m of it; copies of them and their rules
        bool real = coin(50);
        std::vector<const RealZone*> picks;
        if (real) {
            const RealZone& z0 = realZones[rng() % realZones.size()];
            picks.push_back(&z0);
            std::vector<const RealZone*> near;
            for (const RealZone& z : realZones)
                if (&z != &z0 && std::abs(z.x - z0.x) < 400 && std::abs(z.y - z0.y) < 400) near.push_back(&z);
            uint32_t more = uint32_t(rng() % 3);
            for (uint32_t k = 0; k < more && !near.empty(); k++) {
                size_t i = rng() % near.size();
                picks.push_back(near[i]);
                near.erase(near.begin() + long(i));
            }
            realCases++;
        }
        auto copyObject = [&](uint32_t hash, uint32_t type, const uint8_t* obj) {
            for (const Object& o : g_objects)
                if (o.hash == hash && o.type == type) return o.addr;
            size_t size = extent(obj);
            uint64_t a = arenaAlloc(size, 16);
            std::memcpy(reinterpret_cast<void*>(a), obj, size);
            g_objects.push_back({hash, type, a});
            return a;
        };

        // variables: random hashes, and the condition variables of the game's rules
        size_t nvar = rng() % 6;
        g_variables = arenaAlloc(4 * 64, 16);
        for (size_t k = 0; k < nvar; k++) g_variableHashes.push_back(uint32_t(rng()) | 1);
        for (const RealZone* z : picks)
            for (uint32_t r = 0; r < z->obj[0xe6]; r++) {
                const uint8_t* rule = store.object(get<uint32_t>(uint64_t(z->obj) + 0xe8 + 4 * r), 0x26);
                for (uint32_t k = 0; k < rule[0x4e] && g_variableHashes.size() < 64; k++)
                    if (coin(70)) g_variableHashes.push_back(get<uint32_t>(uint64_t(rule) + 0x50 + 12 * k));
            }
        for (size_t k = 0; k < g_variableHashes.size(); k++) put<float>(g_variables + 4 * k, uni(-5, 5));

        // rules
        float cx = uni(-500, 500), cy = uni(-500, 500), cz = uni(-20, 80);
        float sx = uni(10, 300), sy = uni(10, 300), sz = uni(10, 120);
        if (real) {
            uint64_t a = uint64_t(picks[0]->obj);
            cx = get<float>(a + 0x10), cy = get<float>(a + 0x14), cz = get<float>(a + 0x18);
            sx = std::max(get<float>(a + 0x20), 1.0f), sy = std::max(get<float>(a + 0x24), 1.0f);
            sz = std::max(get<float>(a + 0x28), 1.0f);
        }
        uint32_t nrule = real ? 0 : 1 + uint32_t(rng() % 10);
        std::vector<uint32_t> ruleHashes;
        for (uint32_t r = 0; r < nrule; r++) {
            uint32_t ncond = coin(60) ? 0 : 1 + uint32_t(rng() % 5);
            uint64_t o = arenaAlloc(0x50 + 12 * ncond, 16);
            uint32_t hash = uint32_t(rng()) | 2;
            ruleHashes.push_back(hash);
            g_objects.push_back({hash, 0x26, o});
            put<uint8_t>(o, 0x26);
            uint32_t flags = 0;
            for (int shift = 0; shift < 32; shift += 2) flags |= two() << shift;
            put<uint32_t>(o + 4, flags);
            put<float>(o + 0x10, cx + uni(-sx, sx)), put<float>(o + 0x14, cy + uni(-sy, sy));
            put<float>(o + 0x18, cz + uni(-10, 10));
            put<uint32_t>(o + 0x20, uint32_t(rng()));
            put<uint32_t>(o + 0x24, coin(30) ? 0x44e21c90u : uint32_t(rng()));
            put<uint16_t>(o + 0x2c, coin(60) ? 0xffff : uint16_t(rng() % 8));
            put<uint32_t>(o + 0x30, uint32_t(rng() % 3));
            put<float>(o + 0x34, uni(0.1f, 3));
            float dmin = coin(40) ? 0 : uni(0, 60);
            put<float>(o + 0x38, dmin), put<float>(o + 0x3c, dmin + uni(5, 200));
            uint16_t m0 = uint16_t(rng() % 1440), m1 = uint16_t(rng() % 1440);
            if (coin(40)) m0 = 0, m1 = 1440;
            put<uint16_t>(o + 0x40, m0), put<uint16_t>(o + 0x42, m1);
            put<uint16_t>(o + 0x44, uint16_t(rng() % 20)), put<uint16_t>(o + 0x46, uint16_t(rng() % 10));
            put<uint8_t>(o + 0x48, uint8_t(rng() % 7));
            put<uint8_t>(o + 0x49, uint8_t(rng() % 3));
            put<uint8_t>(o + 0x4a, uint8_t(rng() % 4));
            put<int8_t>(o + 0x4b, coin(30) ? -1 : int8_t(rng() % 4));
            put<uint8_t>(o + 0x4c, uint8_t(rng() % 3));
            put<uint8_t>(o + 0x4d, uint8_t(rng() % 4));
            put<uint8_t>(o + 0x4e, uint8_t(ncond));
            for (uint32_t k = 0; k < ncond; k++) {
                uint64_t q = o + 0x50 + 12 * k;
                put<uint32_t>(q, nvar && coin(70) ? g_variableHashes[rng() % nvar] : uint32_t(rng()));
                put<float>(q + 4, uni(-5, 5));
                put<uint8_t>(q + 8, uint8_t(rng() % 7));
                put<uint8_t>(q + 9, uint8_t(rng() % 2));
            }
        }

        // shore lines in the tree at 0x49e3508 (node: bounds, +0x10 list of (item, next), +0x18 four children with
        // the parent's quadrants, +0x38 depth): object +0 vtable (polygon 0x27152c0, 0x2715310 circles,
        // 0x2715220, river 0x2715270), +0x20 data, +0x28..+0x34 bounds; data +0x40 point count, +0x44 (x, y);
        // circles +0x28 count, +0x2c (x, y, radius)
        uint64_t root = at(0x49e3508);
        for (uint32_t o = 0x10; o < 0x38; o += 8) put<uint64_t>(root + o, 0);
        auto addShores = [&](uint32_t nshore) {
            for (uint32_t k = 0; k < nshore; k++) {
                static const uint32_t kShoreVtables[] = {0x27152c0, 0x2715310, 0x2715220, 0x2715270};
                uint64_t sh = arenaAlloc(0x40, 16), d = arenaAlloc(0x100, 16);
                put<uint64_t>(sh, at(kShoreVtables[rng() % 4]));
                put<uint64_t>(sh + 0x20, d);
                float r = coin(80) ? 10000.0f : uni(1, 300);
                float bx = cx + uni(-300, 300), by = cy + uni(-300, 300);
                put<float>(sh + 0x28, bx - r), put<float>(sh + 0x2c, by + r);
                put<float>(sh + 0x30, bx + r), put<float>(sh + 0x34, by - r);
                for (uint32_t o = 0x2c; o < 0x100; o += 4) put<float>(d + o, (o & 4 ? cy : cx) + uni(-sx, sx));
                for (uint32_t j = 0; j < 6; j++) put<float>(d + 0x34 + 12 * j, uni(5, 150));
                put<uint16_t>(d + 0x40, uint16_t(2 + rng() % 10));
                put<uint8_t>(d + 0x28, uint8_t(1 + rng() % 5));
                uint64_t node = root;
                if (coin(40)) {
                    uint64_t& child = *reinterpret_cast<uint64_t*>(root + 0x18 + 8 * (rng() % 4));
                    if (!child) child = arenaAlloc(0x40, 16), put<uint32_t>(child + 0x38, 4);
                    node = child;
                }
                uint64_t item = arenaAlloc(0x10, 16);
                put<uint64_t>(item, sh), put<uint64_t>(item + 8, get<uint64_t>(node + 0x10));
                put<uint64_t>(node + 0x10, item);
            }
        };
        addShores(coin(40) ? 0 : 1 + uint32_t(rng() % (coin(70) ? 4 : 14)));

        // zones from random subsets of the rules; the ambient entity's active list (+0x4550 = 0x49e33f0) holds the
        // active zones and the one being updated (the update reads the rule arrays of every other listed zone)
        uint32_t nzone = real ? uint32_t(picks.size()) : 1 + uint32_t(rng() % 3);
        std::vector<uint64_t> zones;
        uint64_t activeList = arenaAlloc(8 * nzone, 16);
        for (uint32_t z = 0; z < nzone && real; z++) {
            const RealZone& rz = *picks[z];
            for (uint32_t r = 0; r < rz.obj[0xe6]; r++) {
                uint32_t hash = get<uint32_t>(uint64_t(rz.obj) + 0xe8 + 4 * r);
                copyObject(hash, 0x26, store.object(hash, 0x26));
                realRules++;
            }
            uint64_t data = copyObject(rz.hash, 0x25, rz.obj);
            uint64_t zone = arenaAlloc(0x1a0, 16);
            g_phase = "construct";
            uint8_t interior = coin(15);
            float rotation = coin(30) ? uni(0, 360) : 0.0f;
            construct(zone, data, rz.hash, interior, rotation);
            if (coin(40)) put<uint8_t>(zone + 0x196, get<uint8_t>(zone + 0x196) | 0x10);
            zones.push_back(zone);
        }
        for (uint32_t z = 0; z < nzone && !real; z++) {
            std::vector<uint32_t> picked;
            for (uint32_t r = 0; r < nrule; r++)
                if (z == 0 || coin(50)) picked.push_back(ruleHashes[r]);
            if (picked.empty()) picked.push_back(ruleHashes[rng() % nrule]);
            uint64_t data = arenaAlloc(0xe8 + 4 * picked.size() + 1, 16);
            uint32_t zoneHash = uint32_t(rng());
            put<uint8_t>(data, 0x25);
            uint32_t zflags = two();
            zflags |= (coin(75) ? 1u : two()) << 4;
            zflags |= two() << 2;
            zflags |= (coin(80) ? 0 : two()) << 8;
            for (int shift = 10; shift < 32; shift += 2) zflags |= (coin(80) ? 0 : two()) << shift;
            put<uint32_t>(data + 4, zflags);
            put<uint8_t>(data + 8, uint8_t(coin(30) ? 1 : coin(20) ? 2 : 0));
            float zx = cx + (z ? uni(-sx, sx) * 0.5f : 0), zy = cy + (z ? uni(-sy, sy) * 0.5f : 0);
            for (uint64_t shape : {data + 0x10, data + 0x60}) {
                put<float>(shape, zx), put<float>(shape + 4, zy), put<float>(shape + 8, cz);
                put<float>(shape + 0x10, sx), put<float>(shape + 0x14, sy), put<float>(shape + 0x18, sz);
                put<float>(shape + 0x30, 1), put<float>(shape + 0x34, 1), put<float>(shape + 0x38, 1);
                put<uint16_t>(shape + 0x40, uint16_t(rng() % 360));
            }
            put<float>(data + 0xb0, uni(0, 1));
            put<uint32_t>(data + 0xd4, coin(40) ? scenePool[rng() % 3] : 0);
            put<uint8_t>(data + 0xe4, uint8_t(1 + rng() % 4));
            put<uint8_t>(data + 0xe5, uint8_t(rng() % 3));
            put<uint8_t>(data + 0xe6, uint8_t(picked.size()));
            for (size_t r = 0; r < picked.size(); r++) put<uint32_t>(data + 0xe8 + 4 * r, picked[r]);
            g_objects.push_back({zoneHash, 0x25, data});
            uint64_t zone = arenaAlloc(0x1a0, 16);
            g_phase = "construct";
            uint8_t interior = coin(15);
            float rotation = coin(30) ? uni(0, 360) : 0.0f;
            construct(zone, data, zoneHash, interior, rotation);
            if (coin(40)) put<uint8_t>(zone + 0x196, get<uint8_t>(zone + 0x196) | 0x10);
            zones.push_back(zone);
        }
        if (coin(30)) addShores(1 + uint32_t(rng() % 12));  // streamed in after the zones were built
        put<uint64_t>(at(0x49e33f0), activeList);
        put<uint16_t>(at(0x49e33fa), uint16_t(nzone));
        uint64_t listener = arenaAlloc(16, 16);

        uint32_t timeMs = uint32_t(rng() % 100000000), minute = uint32_t(rng() % 1440);
        // the game's rules as a running game has them: last played (+0x28) within twice their repeat time (+0x44 s)
        for (const Object& o : g_objects)
            if (real && o.type == 0x26)
                put<uint32_t>(o.addr + 0x28, timeMs - uint32_t(rng() % (2000ull * get<uint16_t>(o.addr + 0x44) + 1)));
        uint32_t nframes = 1 + uint32_t(rng() % 40);
        for (uint32_t f = 0; f < nframes; f++) {
            timeMs += uint32_t(rng() % 3000);
            minute = (minute + uint32_t(rng() % 3)) % 1440;
            float reach = coin(70) ? 0.45f : 1.3f;
            float lx = cx + uni(-reach, reach) * sx, ly = cy + uni(-reach, reach) * sy;
            float lz = cz + uni(-reach, reach) * sz;
            put<float>(listener, lx), put<float>(listener + 4, ly), put<float>(listener + 8, lz);
            put<float>(listener + 12, 0);
            put<float>(ped + 0x90, lx + uni(-5, 5)), put<float>(ped + 0x94, ly + uni(-5, 5));
            put<float>(ped + 0x98, lz), put<float>(ped + 0x9c, 0);
            put<uint32_t>(at(0x3f58528), timeMs - uint32_t(rng() % 1000));
            uint8_t rain = coin(20);
            float maxDist = coin(20) ? uni(10, 100) : 10000.0f;
            for (uint32_t k = 0; k < 10; k++) put<uint64_t>(at(0x49e6280 + 0x18 * k), 0);  // as 0x1df37d0 does
            uint32_t first = uint32_t(rng() % nzone);
            for (uint32_t zi = 0; zi < nzone; zi++) {
                uint64_t zone = zones[(first + zi) % nzone];
                uint16_t listed = 0;
                for (uint64_t other : zones)
                    if (other == zone || (get<uint8_t>(other + 0x196) & 2))
                        put<uint64_t>(activeList + 8 * listed++, other);
                put<uint16_t>(at(0x49e33f8), listed);
                // dynamic bank requests of an active zone (+0x150 per rule, made by 0x1df8000 before the update for
                // rules with a bank +0x2c near the listener)
                if (uint64_t banks = get<uint64_t>(zone + 0x150))
                    for (uint32_t i = 0; i < get<uint8_t>(zone + 0x194); i++) {
                        uint64_t rule = get<uint64_t>(get<uint64_t>(zone + 0x140) + 8 * i);
                        if (rule && get<uint32_t>(rule + 0x2c) != 0xffff && !get<uint64_t>(banks + 8 * i) &&
                            coin(30))
                            put<uint64_t>(banks + 8 * i, g_fake.bankRef(get<uint32_t>(rule + 0x2c)));
                    }
                // playing slots: +0x43 (position from the sound) is set outside the zone update
                for (uint32_t k = 0; k < get<uint16_t>(zone + 0x168); k++)
                    if (coin(15)) put<uint8_t>(get<uint64_t>(zone + 0x160) + 0x50 * k + 0x43, coin(50));

                std::memcpy(g_saved, g_arena, g_host.used);
                HostState savedHost = g_host;
                regionsOut(ex, savedRegions.data());
                g_phase = "exe";
                g_trace.clear();
                update(zone, timeMs, listener, rain, maxDist, minute);
                std::memcpy(g_exeOut, g_arena, g_host.used);
                HostState exeHost = g_host;
                std::vector<Call> exeTrace = g_trace;
                regionsOut(ex, exeRegions.data());

                std::memcpy(g_arena, g_saved, savedHost.used);
                g_host = savedHost;
                regionsToEngine(savedRegions.data());
                g_phase = "translation";
                g_trace.clear();
                zoneUpdate(zone, timeMs, listener, rain, maxDist, minute);
                std::vector<uint8_t> engineRegions(regionBytes());
                regionsFromEngine(engineRegions.data());
                frames++;
                bool same = std::memcmp(&g_host, &exeHost, sizeof g_host) == 0 &&
                            std::memcmp(g_arena, g_exeOut, g_host.used) == 0 && engineRegions == exeRegions;
                if (!same) {
                    if (mismatches++ < 10) {
                        std::printf("MISMATCH case %llu frame %u zone %u: host %s (log %llx/%llx, calls %llu/%llu)",
                                    (unsigned long long)c, f, (first + zi) % nzone,
                                    std::memcmp(&g_host, &exeHost, sizeof g_host) ? "differs" : "same",
                                    (unsigned long long)exeHost.log, (unsigned long long)g_host.log,
                                    (unsigned long long)exeHost.calls, (unsigned long long)g_host.calls);
                        for (size_t k = 0; k < std::min(exeTrace.size(), g_trace.size()); k++)
                            if (std::memcmp(&exeTrace[k], &g_trace[k], sizeof(Call))) {
                                const uint64_t *e = exeTrace[k].v, *t = g_trace[k].v;
                                std::printf(", call %zu exe %llu(%llx %llx %llx) port %llu(%llx %llx %llx)", k,
                                            (unsigned long long)e[0], (unsigned long long)e[1],
                                            (unsigned long long)e[2], (unsigned long long)e[3],
                                            (unsigned long long)t[0], (unsigned long long)t[1],
                                            (unsigned long long)t[2], (unsigned long long)t[3]);
                                break;
                            }
                        size_t n = std::min(g_host.used, exeHost.used);
                        for (size_t k = 0; k < n; k++)
                            if (g_arena[k] != g_exeOut[k]) {
                                std::printf(", arena +%#zx exe %02x port %02x", k, g_exeOut[k], g_arena[k]);
                                break;
                            }
                        size_t off = 0;
                        for (size_t r = 0; r < kAmbientRegionCount; r++) {
                            for (size_t k = 0; k < kAmbientRegions[r].size; k++)
                                if (engineRegions[off + k] != exeRegions[off + k]) {
                                    std::printf(", global %#llx exe %02x port %02x",
                                                (unsigned long long)(kAmbientRegions[r].rva + k),
                                                exeRegions[off + k], engineRegions[off + k]);
                                    break;
                                }
                            off += kAmbientRegions[r].size;
                        }
                        std::printf("\n");
                    }
                    std::memcpy(g_arena, g_exeOut, exeHost.used);
                    g_host = exeHost;
                }
                active += (get<uint8_t>(zone + 0x196) & 2) != 0;
                playing += get<uint16_t>(zone + 0x168) != 0;
            }
        }
        totals.created += g_host.created, totals.prepared += g_host.prepared;
        totals.slotsAllocated += g_host.slotsAllocated, totals.scenes += g_host.scenes;
        totals.envGroups += g_host.envGroups, totals.zoneAdds += g_host.zoneAdds, totals.frees += g_host.frees;
        totals.calls += g_host.calls;
    }
    std::printf("ambient audio oracle: %llu cases (%llu with the game's zones, %llu rules), %llu zone updates (%llu "
                "with the zone active, %llu with slots), %llu host calls: %u sounds created, %u prepared, %u wave slots, "
                "%u scenes, %u environment groups, %u zone list adds, %u frees; %llu mismatches\n",
                (unsigned long long)cases, (unsigned long long)realCases, (unsigned long long)realRules,
                (unsigned long long)frames, (unsigned long long)active,
                (unsigned long long)playing, (unsigned long long)totals.calls, totals.created, totals.prepared,
                totals.slotsAllocated, totals.scenes, totals.envGroups, totals.zoneAdds, totals.frees,
                (unsigned long long)mismatches);
    return mismatches != 0;
}

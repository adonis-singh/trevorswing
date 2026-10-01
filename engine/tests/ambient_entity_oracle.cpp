// Differential test of the translated ambient entity update (engine/src/ambient/ambient_audio.cpp, 0x1df37d0 and its
// callees: script and stream slots, walla, alarms, shore lines, the zone lists with their bank requests 0x1df8000,
// the zone updates 0x1df8970, interior zones, scenes) against GTA5_Enhanced's own code, mapped from the runtime dump
// and called in-process (tests/math/pe.h). The exe's own static setup 0x1e09d50 and Init 0x1df1e30 build the entity
// once from the game's data (dat151 objects copied into the arena on lookup out of the audiotool export, game.dat151
// as chunk 0; curves, sounds, game objects and mixer loaded into the exe's metadata managers by its loader 0xa95510):
// the zone and shore line trees, the rules' dynamic banks, the bank map. Every case starts from that state with a
// listener in one of the game's zones, at a shore line or anywhere, the player near it, a random clock and time, and
// runs frames. Each frame: the arena, the copies and the exe's globals are saved, the exe runs, the result is kept,
// all is restored and the translation runs on the same memory (its globals are the mapped image's); arena, globals
// and the host's call log must be equal byte for byte. The calls the translation leaves to the AmbientHost go to one
// fake for both sides (ambient_fake_host.h).
//   tse_ambient_entity_oracle <GTA5_Enhanced.dump.exe> <export dir, data/engine/audio/rel> [cases]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "ambient_fake_host.h"
#include "tse/ambient_audio.h"
#include "tse/audio_metadata.h"

using namespace tse::audio;
using namespace ambient_oracle;

namespace {

MetadataStore g_store;
std::map<uint64_t, uint64_t> g_copies;  // (type << 32 | hash) -> arena copy

size_t extent(const uint8_t* obj) {
    for (const MetadataChunk& ch : g_store.chunks) {
        if (obj < ch.data.data() || obj >= ch.data.data() + ch.data.size()) continue;
        uint32_t off = uint32_t(obj - ch.data.data()), end = uint32_t(ch.data.size());
        for (size_t i = 0; i < ch.index.size(); i += 2)
            if (ch.index[i] > off && ch.index[i] < end) end = ch.index[i];
        return size_t(end - off);
    }
    fatal("ambient entity oracle: object outside the store");
}
uint64_t copyOnLookup(uint32_t hash, uint32_t type) {
    uint64_t key = uint64_t(type) << 32 | hash;
    auto it = g_copies.find(key);
    if (it != g_copies.end()) return it->second;
    const uint8_t* obj = g_store.object(hash, uint8_t(type));
    if (!obj) return 0;
    size_t size = extent(obj);
    uint64_t a = arenaAlloc(size, 16);
    std::memcpy(reinterpret_cast<void*>(a), obj, size);
    g_copies[key] = a;
    return a;
}

// The image's writable sections (rva, size), from the mapped headers: everything the setup may write.
std::vector<std::pair<uint64_t, uint64_t>> writableSections(const Exe& e) {
    std::vector<std::pair<uint64_t, uint64_t>> r;
    uint32_t pe = get<uint32_t>(e.at(0x3c));
    uint64_t sec = pe + 0x18 + get<uint16_t>(e.at(pe + 0x14));
    for (uint16_t k = 0; k < get<uint16_t>(e.at(pe + 6)); k++, sec += 0x28)
        if (get<uint32_t>(e.at(sec + 0x24)) & 0x80000000u)
            r.push_back({get<uint32_t>(e.at(sec + 0xc)), get<uint32_t>(e.at(sec + 8))});
    return r;
}
std::vector<uint8_t> sectionsOut(const Exe& e, const std::vector<std::pair<uint64_t, uint64_t>>& secs) {
    std::vector<uint8_t> out;
    for (auto [rva, size] : secs) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(e.at(rva));
        out.insert(out.end(), p, p + size);
    }
    return out;
}
void sectionsIn(const Exe& e, const std::vector<std::pair<uint64_t, uint64_t>>& secs, const std::vector<uint8_t>& in) {
    size_t at = 0;
    for (auto [rva, size] : secs) std::memcpy(reinterpret_cast<void*>(e.at(rva)), in.data() + at, size), at += size;
}
extern "C" char __executable_start, _end;  // this binary, which holds the translation's constants (lift.py k<rva>)

// Whether the translation's n bytes p equal the exe's e (8-aligned), printing the first differences
// with label and offset. Equal as well: bytes the exe computed from uninitialised stack (they differ between e and
// e2, the exe's run with the other stack fill), and where the exe stores a pointer into its read-only sections, a
// translation pointer to lift.py's copy of the same bytes in this binary.
bool sameMemory(const char* label, const uint8_t* e, const uint8_t* e2, const uint8_t* p, size_t n, const Exe& ex,
                const std::vector<std::pair<uint64_t, uint64_t>>& writable) {
    auto readOnly = [&](uint64_t a) {
        if (a < ex.exe.base || a + 16 > ex.exe.base + ex.exe.size) return false;
        for (auto [rva, size] : writable)
            if (a + 16 > ex.at(rva) && a < ex.at(rva) + size) return false;
        return true;
    };
    auto inThisBinary = [](uint64_t a) {
        return a >= uint64_t(&__executable_start) && a + 16 <= uint64_t(&_end);
    };
    int shown = 0;
    for (size_t k = 0; k < n && shown < 4; k++) {
        if (e[k] == p[k] || e[k] != e2[k]) continue;
        const size_t w = k & ~size_t(7);
        if (w + 8 <= n) {
            uint64_t ew, pw;
            std::memcpy(&ew, e + w, 8), std::memcpy(&pw, p + w, 8);
            if (readOnly(ew) && inThisBinary(pw) && !std::memcmp(reinterpret_cast<const void*>(ew),
                                                                  reinterpret_cast<const void*>(pw), 16)) {
                k = w + 7;
                continue;
            }
        }
        std::printf(" %s +%#zx exe %02x port %02x;", label, k, e[k], p[k]);
        shown++;
    }
    return !shown;
}

// Everything a frame can change outside the exe's globals.
struct Snapshot {
    std::vector<uint8_t> arena;
    HostState host;
    std::map<uint64_t, uint64_t> copies;
};
void save(Snapshot& s) {
    s.arena.assign(g_arena, g_arena + g_host.used);
    s.host = g_host;
    s.copies = g_copies;
}
void restore(const Snapshot& s) {
    std::memcpy(g_arena, s.arena.data(), s.arena.size());
    g_host = s.host;
    g_copies = s.copies;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_ambient_entity_oracle <GTA5_Enhanced.dump.exe> <export dir> [cases]");
    const uint64_t cases = argc > 3 ? std::strtoull(argv[3], nullptr, 0) : 200;

    // the game's main game.dat151 is its chunk 0 (the static setup reads the bank map from chunk 0 only)
    std::string mainGame;
    {
        std::ifstream f(std::filesystem::path(argv[2]) / "manifest.json");
        std::string manifest{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        size_t at = manifest.find("\\\\x64\\\\audio\\\\config\\\\game.dat151.rel\"");
        if (at == std::string::npos) fatal("ambient entity oracle: no game.dat151 in the manifest");
        size_t file = manifest.rfind("\"file\": \"", at);
        mainGame = manifest.substr(file + 9, manifest.find('"', file + 9) - file - 9);
    }
    for (const std::string& name : relFiles(argv[2], 151, mainGame)) {
        std::ifstream f(std::filesystem::path(argv[2]) / name, std::ios::binary);
        std::vector<uint8_t> rel{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        g_store.load(rel, name);
    }
    std::vector<const uint8_t*> zoneCentres;  // the game's zones (type 0x25), centre at +0x10
    for (const MetadataChunk& ch : g_store.chunks)
        for (size_t i = 0; i < ch.index.size(); i += 2)
            if (ch.data[ch.index[i]] == 0x25) zoneCentres.push_back(ch.data.data() + ch.index[i]);

    Exe ex = mapExe(argv[1]);
    auto at = [&](uint64_t rva) { return ex.at(rva); };
    loadManager(ex, 0x3f9ffb0, argv[2], 16);
    loadManager(ex, 0x3fa0400, argv[2], 54);
    loadManager(ex, 0x3f3de80, argv[2], 151, mainGame);
    loadManager(ex, 0x3fa0028, argv[2], 15);
    // Init walks the rules' sound trees with the exe's own 0xa99780 over the loaded dat54 manager (the banks they
    // use, +0x2c); the frames get the cut
    uint8_t soundTree[12];
    std::memcpy(soundTree, reinterpret_cast<const void*>(at(0xa99780)), sizeof soundTree);
    patchCuts(ex);
    std::memcpy(reinterpret_cast<void*>(at(0xa99780)), soundTree, sizeof soundTree);
    patchJump(at(0x15a7c0), (const void*)&exe_poolNew);
    patchJump(at(0x15a930), (const void*)&exe_poolDelete);
    patchJump(at(0xa59da0), (const void*)&exe_waveSlotByName);
    g_objectMiss = copyOnLookup;

    std::mt19937_64 rng(4243);
    auto coin = [&](int pct) { return int(rng() % 100) < pct; };
    auto uni = [&](float lo, float hi) { return lo + (hi - lo) * float((rng() >> 40) * (1.0 / (1ull << 24))); };

    // the dump's globals, with the runtime pointers the ambient code follows replaced: settings table, player ped,
    // listener speed, instance lists, scene registry, recorder
    g_host = HostState{};
    g_host.rng = rng();
    g_host.slotsFree = 4;
    g_settingsCount = 64;
    g_settings = arenaAlloc(0x1b0 * g_settingsCount, 16);
    uint64_t table = arenaAlloc(0x83c8, 16);
    put<uint64_t>(table + 0x83c0, g_settings);
    put<uint64_t>(at(0x4f1c920), table);
    uint64_t ped = arenaAlloc(0x2000, 16), info = arenaAlloc(0x10, 16);
    put<uint64_t>(info + 8, ped);
    put<uint64_t>(at(0x434a958), info);
    // the player's vehicle 0xd6bf40(0): [[ped +0x10a8] +0x240], flag +0x144b & 0x40, vehicle +0x1530 (type +0x28 = 3)
    uint64_t player = arenaAlloc(0x300, 16), pedData = arenaAlloc(0x1600, 16), vehicle = arenaAlloc(0x100, 16);
    put<uint64_t>(ped + 0x10a8, player);
    put<uint8_t>(pedData + 0x144b, 0x40);
    put<uint64_t>(pedData + 0x1530, vehicle);
    put<uint8_t>(vehicle + 0x28, 3);
    uint64_t speed = arenaAlloc(16, 16);
    std::memset(reinterpret_cast<void*>(at(0x49e6190)), 0, 30 * 8);
    std::memset(reinterpret_cast<void*>(at(0x49e6280)), 0, 10 * 0x18);
    put<uint64_t>(at(0x289dc90), 0);
    put<uint64_t>(at(0x42eab78), 0);
    put<uint8_t>(at(0x29cb211), 0);
    put<uint64_t>(at(0x3fa3278), 0);  // no audio entity registry: Init's base 0xcd1a60 leaves the entity unregistered
    // no script entities (pool and handle map 0x444af80) and no script audio requests (0x43528c0)
    std::memset(reinterpret_cast<void*>(at(0x444af80)), 0, 0x80);
    std::memset(reinterpret_cast<void*>(at(0x43528c0)), 0, 0x60);
    uint64_t pedAudio = arenaAlloc(0x400, 16);  // the player's audio entity 0x3f85340
    put<uint64_t>(at(0x3f85340), pedAudio);
    // the object 0x3d73c30 the polygon shore lines query at a position (0x1c60100: lists with u16 counts at
    // +0x20..+0x130, vectors from +0x160): random vectors, empty lists
    uint64_t field = arenaAlloc(0x600, 16);
    for (uint32_t o = 0x160; o < 0x600; o += 4) put<float>(field + o, uni(-1, 1));
    put<uint64_t>(at(0x3d73c30), field);

    // the entity and its statics up to the zones-enabled flag 0x49e6188, built by the static setup 0x1e09d50 (bank
    // map, walla curve and banks) and Init 0x1df1e30: by the exe with stack fills 0x00 and 0xff, then by the
    // translation (entitySetup) from the same state; the image's writable sections, arena, copies and host calls
    // must be equal
    const uint64_t entity = at(0x49deea0);
    std::memset(reinterpret_cast<void*>(entity), 0, at(0x49e6188) - entity);
    put<uint8_t>(at(0x49e6188), 1);
    const auto sections = writableSections(ex);
    Snapshot preSetup;
    save(preSetup);
    const std::vector<uint8_t> preImage = sectionsOut(ex, sections);
    struct SetupRun {
        Snapshot state;
        std::vector<Call> trace;
        std::vector<uint8_t> image;
    } exeSetup, exeSetup2;
    for (SetupRun* r : {&exeSetup2, &exeSetup}) {
        restore(preSetup);
        sectionsIn(ex, sections, preImage);
        g_phase = "exe setup";
        g_trace.clear();
        g_stackFill = r == &exeSetup ? 0x00 : 0xff;
        fillStack();
        reinterpret_cast<void(MS*)()>(at(0x1e09d50))();
        fillStack();
        reinterpret_cast<void(MS*)(uint64_t)>(at(0x1df1e30))(entity);
        save(r->state);
        r->trace = g_trace;
        r->image = sectionsOut(ex, sections);
    }
    if (std::memcmp(&exeSetup.state.host, &exeSetup2.state.host, sizeof(HostState)) ||
        exeSetup.state.copies != exeSetup2.state.copies)
        fatal("ambient entity oracle: the exe's host calls depend on uninitialised stack");
    restore(preSetup);
    sectionsIn(ex, sections, preImage);
    g_phase = "translated setup";
    g_trace.clear();
    entitySetup(entity);
    const std::vector<uint8_t> portImage = sectionsOut(ex, sections);
    std::printf("ambient entity oracle: setup:");
    const HostState& exeHost = exeSetup.state.host;
    bool same = !std::memcmp(&g_host, &exeHost, sizeof g_host) && g_copies == exeSetup.state.copies;
    if (!same)
        std::printf(" host calls exe %llu port %llu, arena exe %llu port %llu bytes, copies exe %zu port %zu;",
                    (unsigned long long)exeHost.calls, (unsigned long long)g_host.calls,
                    (unsigned long long)exeHost.used, (unsigned long long)g_host.used,
                    exeSetup.state.copies.size(), g_copies.size());
    same &= sameMemory("arena", exeSetup.state.arena.data(), exeSetup2.state.arena.data(), g_arena,
                       std::min<size_t>(g_host.used, exeHost.used), ex, sections);
    for (size_t k = 0, off = 0; k < sections.size(); off += sections[k++].second)
        same &= sameMemory("image", exeSetup.image.data() + off, exeSetup2.image.data() + off, portImage.data() + off,
                           sections[k].second, ex, sections);
    if (!same) {
        for (size_t k = 0; k < std::min(exeSetup.trace.size(), g_trace.size()); k++)
            if (std::memcmp(&exeSetup.trace[k], &g_trace[k], sizeof(Call))) {
                const uint64_t *e = exeSetup.trace[k].v, *t = g_trace[k].v;
                std::printf(" call %zu exe %llu(%llx %llx %llx) port %llu(%llx %llx %llx);", k,
                            (unsigned long long)e[0], (unsigned long long)e[1], (unsigned long long)e[2],
                            (unsigned long long)e[3], (unsigned long long)t[0], (unsigned long long)t[1],
                            (unsigned long long)t[2], (unsigned long long)t[3]);
                break;
            }
        std::printf(" MISMATCH\n");
        return 1;
    }
    uint64_t sectionBytes = 0;
    for (auto [rva, size] : sections) sectionBytes += size;
    std::printf(" translation == exe (%llu host calls, arena %llu KB, %zu writable sections, %llu bytes)\n",
                (unsigned long long)g_host.calls, (unsigned long long)(g_host.used >> 10), sections.size(),
                (unsigned long long)sectionBytes);
    patchJump(at(0xa99780), (const void*)&exe_soundTree);
    put<uint64_t>(at(0x49e35c0), speed);  // the listener's velocity, entity +0x4720

    // the shore lines Init put into the tree at +0x4668 (node +0x10 list of {item, next}, +0x18 four children;
    // object +0x28..+0x34 bounds)
    std::vector<uint64_t> shores;
    std::function<void(uint64_t)> collect = [&](uint64_t node) {
        if (!node) return;
        for (uint64_t it = get<uint64_t>(node + 0x10); it; it = get<uint64_t>(it + 8)) shores.push_back(get<uint64_t>(it));
        for (int k = 0; k < 4; k++) collect(get<uint64_t>(node + 0x18 + 8 * k));
    };
    collect(entity + 0x4668);
    if (shores.empty()) fatal("ambient entity oracle: Init built no shore lines");
    // the lake, ocean and river shore lines' updates store a vector at +0x10 whose w lane +0x1c is uninitialised stack
    std::vector<size_t> stackW;
    for (uint64_t s : shores)
        if (get<uint64_t>(s) != at(0x27152c0)) stackW.push_back(s + 0x1c - uint64_t(g_arena));
    uint32_t rules = 0, banked = 0;
    for (auto& [key, a] : g_copies)
        if ((key >> 32) == 0x26) rules++, banked += get<uint32_t>(a + 0x2c) < 0xffff;
    if (!banked) fatal("ambient entity oracle: Init gave no rule a dynamic bank");
    std::printf("ambient entity oracle: init: %zu objects copied (%u zones, %u rules, %u with a dynamic bank), %zu shore "
                "lines, arena %llu KB\n",
                g_copies.size(), get<uint16_t>(entity + 0x4548), rules, banked, shores.size(),
                (unsigned long long)(g_host.used >> 10));
    HostState counted{};  // the frames' counts only
    counted.rng = g_host.rng, counted.log = g_host.log, counted.used = g_host.used;
    counted.slotsFree = g_host.slotsFree, counted.sounds = g_host.sounds;
    g_host = counted;

    auto update = reinterpret_cast<void(MS*)(uint64_t, uint32_t)>(at(0x1df37d0));
    std::vector<uint8_t> initRegions(regionBytes()), savedRegions(regionBytes()), exeRegions(regionBytes()),
        engineRegions(regionBytes());
    regionsOut(ex, initRegions.data());
    Snapshot init, saved, exeOut;
    save(init);

    uint64_t frames = 0, mismatches = 0, activeFrames = 0;
    HostState totals{};
    for (uint64_t c = 0; c < cases; c++) {
        restore(init);
        regionsIn(ex, initRegions.data());
        g_host.rng = rng();
        g_host.slotsFree = uint32_t(rng() % 8);

        // a listener in one of the game's zones or anywhere in the map, the player near it, the clock, the time
        float x = uni(-3000, 3500), y = uni(-3500, 7500), z = uni(0, 200);
        if (coin(30)) {
            uint64_t shore = shores[rng() % shores.size()];
            x = uni(get<float>(shore + 0x28), get<float>(shore + 0x30));
            y = uni(get<float>(shore + 0x34), get<float>(shore + 0x2c));
            z = uni(-2, 15);
        } else if (coin(85)) {
            const uint8_t* zone = zoneCentres[rng() % zoneCentres.size()];
            x = get<float>(uint64_t(zone) + 0x10) + uni(-30, 30), y = get<float>(uint64_t(zone) + 0x14) + uni(-30, 30);
            z = get<float>(uint64_t(zone) + 0x18) + uni(-5, 5);
        }
        uint32_t timeMs = uint32_t(rng() % 100000000);
        put<int32_t>(at(0x4712880), int32_t(rng() % 24));
        put<int32_t>(at(0x4712884), int32_t(rng() % 60));
        put<uint64_t>(at(0x3fa337c), rng());
        put<uint8_t>(at(0x3f508d5), coin(30));
        put<uint64_t>(player + 0x240, coin(40) ? pedData : 0);

        // script emitters: requests at entity +0x110 + buffer * 0x1800 (0x30 each: position, +0x10 entity, +0x18
        // key, +0x20 sound hash, +0x24, +0x28; count +0x4510 + buffer * 4, buffer ~[+0x4518] & 1) that the slots
        // +0x3110 (0x28 each) take; hash 0x7e44f582 on the player's vehicle reads 0x957340
        struct Emitter {
            uint64_t key, entity;
            uint32_t hash, a;
            uint16_t b;
            float dx, dy, dz;
        };
        std::vector<Emitter> emitters(coin(50) ? 1 + rng() % 8 : 0);
        for (Emitter& e : emitters) {
            e.key = 1 + rng() % 0x10000;
            e.entity = coin(50) ? 0 : coin(50) ? vehicle : arenaAlloc(0x100, 16);
            if (e.entity && e.entity != vehicle) put<uint8_t>(e.entity + 0x28, uint8_t(rng() % 6));
            e.hash = e.entity == vehicle && coin(50) ? 0x7e44f582 : uint32_t(rng());
            e.a = uint32_t(rng() % 4), e.b = uint16_t(rng() % 3);
            e.dx = uni(-40, 40), e.dy = uni(-40, 40), e.dz = uni(-5, 5);
        }
        // a slot following a script object (+0x18: name [[obj] + 0x20], position +0xd0, +0xfc) to restart (+0x22)
        if (coin(25)) {
            uint64_t slot = entity + 0x3110 + 0x28 * (rng() % 128);
            uint64_t obj = arenaAlloc(0x100, 16), holder = arenaAlloc(0x40, 16), name = arenaAlloc(32, 16);
            std::strcpy(reinterpret_cast<char*>(name), "SCRIPT_TRACKED_SOUND");
            put<uint64_t>(holder + 0x20, name);
            put<uint64_t>(obj, holder);
            put<float>(obj + 0xd0, x + uni(-30, 30)), put<float>(obj + 0xd4, y + uni(-30, 30));
            put<float>(obj + 0xd8, z + uni(-5, 5)), put<float>(obj + 0xfc, uni(0, 1));
            put<uint64_t>(slot + 0x10, 1 + rng() % 0x10000);
            put<uint64_t>(slot + 0x18, obj);
            put<uint8_t>(slot + 0x20, 1), put<uint8_t>(slot + 0x21, 1), put<uint8_t>(slot + 0x22, 1);
        }
        float heading = uni(-3.14159f, 3.14159f);
        uint32_t nframes = 1 + uint32_t(rng() % 30);
        for (uint32_t f = 0; f < nframes; f++) {
            timeMs += 16 + uint32_t(rng() % 50);
            x += uni(-5, 5), y += uni(-5, 5);
            heading += uni(-0.1f, 0.1f);
            // the viewport's two matrices (rows +0/+0x10/+0x20, position +0x30) at 0x3fa0750 and 0x3fa0790
            for (uint64_t m : {at(0x3fa0750), at(0x3fa0790)}) {
                float c = std::cos(heading), s = std::sin(heading);
                put<float>(m, c), put<float>(m + 4, s), put<float>(m + 8, 0);
                put<float>(m + 0x10, -s), put<float>(m + 0x14, c), put<float>(m + 0x18, 0);
                put<float>(m + 0x20, 0), put<float>(m + 0x24, 0), put<float>(m + 0x28, 1);
                put<float>(m + 0x30, x), put<float>(m + 0x34, y), put<float>(m + 0x38, z);
            }
            put<float>(at(0x3f508b0), z - uni(-2, 40));
            put<float>(ped + 0x90, x + uni(-3, 3)), put<float>(ped + 0x94, y + uni(-3, 3));
            put<float>(ped + 0x98, z);
            put<float>(speed, coin(70) ? uni(0, 30) : 0.0f);
            put<uint32_t>(at(0x2e97268), timeMs);
            put<uint32_t>(at(0x3fa02a0), timeMs);
            put<uint32_t>(entity + 0x4518, uint32_t(rng() & 1));
            uint32_t buffer = ~get<uint32_t>(entity + 0x4518) & 1, requests = 0;
            for (const Emitter& e : emitters) {
                if (!coin(80)) continue;
                uint64_t r = entity + buffer * 0x1800 + 0x110 + 0x30 * requests++;
                put<float>(r, x + e.dx), put<float>(r + 4, y + e.dy), put<float>(r + 8, z + e.dz);
                put<float>(r + 0xc, 0);
                put<uint64_t>(r + 0x10, e.entity), put<uint64_t>(r + 0x18, e.key);
                put<uint32_t>(r + 0x20, e.hash), put<uint32_t>(r + 0x24, e.a), put<uint16_t>(r + 0x28, e.b);
                put<uint8_t>(r + 0x2c, 0);
            }
            put<uint32_t>(entity + 0x4510 + 4 * buffer, requests);

            save(saved);
            regionsOut(ex, savedRegions.data());
            g_phase = "exe";
            g_trace.clear();
            update(entity, timeMs);
            save(exeOut);
            std::vector<Call> exeTrace = g_trace;
            regionsOut(ex, exeRegions.data());

            restore(saved);
            regionsIn(ex, savedRegions.data());
            g_phase = "translation";
            g_trace.clear();
            entityUpdate(entity, timeMs);
            regionsOut(ex, engineRegions.data());
            frames++;
            activeFrames += get<uint16_t>(entity + 0x4558) != 0;
            for (size_t k : stackW) std::memcpy(g_arena + k, exeOut.arena.data() + k, 4);
            bool same = std::memcmp(&g_host, &exeOut.host, sizeof g_host) == 0 &&
                        std::memcmp(g_arena, exeOut.arena.data(), exeOut.arena.size()) == 0 &&
                        g_copies == exeOut.copies && engineRegions == exeRegions;
            if (!same) {
                if (mismatches++ < 10) {
                    std::printf("MISMATCH case %llu frame %u: host %s (log %llx/%llx, calls %llu/%llu)",
                                (unsigned long long)c, f,
                                std::memcmp(&g_host, &exeOut.host, sizeof g_host) ? "differs" : "same",
                                (unsigned long long)exeOut.host.log, (unsigned long long)g_host.log,
                                (unsigned long long)exeOut.host.calls, (unsigned long long)g_host.calls);
                    for (size_t k = 0; k < std::min(exeTrace.size(), g_trace.size()); k++)
                        if (std::memcmp(&exeTrace[k], &g_trace[k], sizeof(Call))) {
                            const uint64_t *e = exeTrace[k].v, *t = g_trace[k].v;
                            std::printf(", call %zu exe %llu(%llx %llx %llx) port %llu(%llx %llx %llx)", k,
                                        (unsigned long long)e[0], (unsigned long long)e[1], (unsigned long long)e[2],
                                        (unsigned long long)e[3], (unsigned long long)t[0], (unsigned long long)t[1],
                                        (unsigned long long)t[2], (unsigned long long)t[3]);
                            break;
                        }
                    size_t n = std::min<size_t>(g_host.used, exeOut.host.used);
                    for (size_t k = 0; k < n; k++)
                        if (g_arena[k] != exeOut.arena[k]) {
                            std::printf(", arena +%#zx exe %02x port %02x", k, exeOut.arena[k], g_arena[k]);
                            break;
                        }
                    printRegionDiff(exeRegions, engineRegions);
                    std::printf("\n");
                }
                restore(exeOut);
            }
            regionsIn(ex, exeRegions.data());
        }
        totals.created += g_host.created, totals.deferred += g_host.deferred;
        totals.variablesSet += g_host.variablesSet, totals.streamSlots += g_host.streamSlots;
        totals.bankLoads += g_host.bankLoads, totals.bankRequests += g_host.bankRequests;
        totals.speech += g_host.speech, totals.scenes += g_host.scenes, totals.calls += g_host.calls;
    }
    std::printf("ambient entity oracle: %llu cases, %llu entity updates (%llu with active zones), %llu host calls: "
                "%u sounds created, %u deferred, %u variables set, %u stream slots, %u bank loads, %u bank requests, "
                "%u speech requests, %u scenes; %llu mismatches\n",
                (unsigned long long)cases, (unsigned long long)frames, (unsigned long long)activeFrames,
                (unsigned long long)totals.calls, totals.created, totals.deferred, totals.variablesSet,
                totals.streamSlots, totals.bankLoads, totals.bankRequests, totals.speech, totals.scenes,
                (unsigned long long)mismatches);
    return mismatches != 0;
}

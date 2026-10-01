// Differential test of the engine's CWanted functions (engine/src/ambient/wanted.cpp) against GTA5_Enhanced's code,
// mapped from the runtime dump and called in-process (tests/math/pe.h). Random CWanted fields, ped and vehicle
// state, globals and tuning tables are written into fake GTA objects and the image's globals, and the result bits
// and the CRT rand() state are compared. rand and sqrtf are bound to the port's generator and std::sqrt.
// CWanted::Update runs with its callees patched to logging stubs (see updateOracle).
//   tse_wanted_oracle <GTA5_Enhanced.dump.exe> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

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

// ---- CWanted::Update ----
// The callees are stubbed on the exe side and implemented by PortHost on the port side. Both log every call and
// draw their results and state changes, in call order, from their own generator reset to the same seed per case,
// so the two sides agree only if they make the same calls with the same arguments in the same order.
struct Script {
    std::mt19937_64 g;
    std::vector<std::array<uint64_t, 4>> log;
    uint8_t* base = nullptr;  // this side's Wanted, for field offsets in the log
    uint64_t pick(uint64_t n) { return g() % n; }
    bool chance(int pct) { return static_cast<int>(g() % 100) < pct; }
    void add(uint64_t a, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0) { log.push_back({a, b, c, d}); }
};
Script* gS = nullptr;
uint64_t gPool[0x40];

void levelEffect(Script& s, Wanted& w, const float* pos, bool a, bool b) {
    s.add(0x12c89f0, a | b << 1 | static_cast<uint64_t>(bits(pos[2])) << 32,
          bits(pos[0]) | static_cast<uint64_t>(bits(pos[1])) << 32, static_cast<uint32_t>(w.pointsToApply));
    if (s.chance(30)) w.level = static_cast<int32_t>(s.pick(7)) - 1;
    if (s.chance(20)) w.flagsA2 = static_cast<uint8_t>(s.pick(256));
}
void perFrameEffect(Script& s, Wanted& w, uint32_t fn) {
    s.add(fn);
    if (s.chance(15)) w.flagsA2 ^= static_cast<uint8_t>(s.pick(8));
    if (s.chance(10)) w.flags ^= static_cast<uint8_t>(1u << s.pick(5));
}
bool attachEffect(Script& s, float out[4]) {
    s.add(0x163d700);
    if (!s.chance(60)) return false;
    for (int i = 0; i < 4; i++) out[i] = static_cast<float>(static_cast<int64_t>(s.pick(4000)) - 2000) * 0.5f;
    return true;
}
bool searchEffect(Script& s, uint32_t& index) {
    s.add(0x12c98a0);
    index = s.chance(10) ? 0x32 + static_cast<uint32_t>(s.pick(0x0e)) : static_cast<uint32_t>(s.pick(0x32));
    return s.chance(80);
}
int32_t characterEffect(Script& s) {
    s.add(0x1c3a430);
    return s.chance(50) ? 5 : static_cast<int32_t>(s.pick(5));
}

struct PortHost : WantedHost {
    Script& s;
    explicit PortHost(Script& sc) : s(sc) {}
    void setLevelFromPoints(Wanted& w, const float* pos, bool a, bool b) override { levelEffect(s, w, pos, a, b); }
    bool attachedPosition(float out[4]) override { return attachEffect(s, out); }
    bool d3ff30(float range) override {
        s.add(0xd3ff30, bits(range));
        return s.chance(50);
    }
    bool createSearchArea(Wanted&, uint32_t& index) override {
        s.add(0x12ec670);
        return searchEffect(s, index);
    }
    uint64_t searchAreaPool(uint32_t index) override { return gPool[index]; }
    void assignRef(uint64_t& field, uint64_t value) override {
        s.add(0x33e90, reinterpret_cast<uint8_t*>(&field) - s.base, value);
        field = value;
    }
    bool statsReady() override {
        s.add(0x20e9610);
        return s.chance(60);
    }
    int32_t currentCharacter() override { return characterEffect(s); }
    int32_t statIndex(uint32_t table, int32_t character) override {
        s.add(0x1ea5610, table, static_cast<uint32_t>(character));
        return static_cast<int32_t>(s.pick(0x10000));
    }
    void statOp(uint32_t fn, int32_t index, float value, int32_t mode) override {
        s.add(fn, static_cast<uint32_t>(index), bits(value), static_cast<uint32_t>(mode));
    }
    void perFrame(uint32_t fn, Wanted& w) override { perFrameEffect(s, w, fn); }
    uint64_t create3f8() override {
        s.add(0x1a16da0);
        return s.chance(80) ? (s.g() | 1) : 0;
    }
    void release3f8(uint64_t obj) override { s.add(0x1a16cd0, obj); }
    int32_t a0fac0() override {
        s.add(0x1a0fac0);
        return s.chance(50);
    }
    void cb100(Wanted&) override { s.add(0x12cb100); }
};

Wanted* W(void* p) { return static_cast<Wanted*>(p); }
MS void x_level(void* w, const float* pos, uint8_t a, uint8_t b) { levelEffect(*gS, *W(w), pos, a, b); }
MS uint8_t x_attach(void*, float* out) { return attachEffect(*gS, out); }
MS uint8_t x_d3ff30(void*, float range) {
    gS->add(0xd3ff30, bits(range));
    return gS->chance(50);
}
MS void* x_searchCtor(void* obj, void*, void*, int, int) {
    gS->add(0x12ec670);
    return obj;
}
MS uint64_t x_searchAdd(void*, void*, uint8_t, uint32_t* index) { return searchEffect(*gS, *index); }
MS void x_assign(uint64_t* field, uint64_t value) {
    gS->add(0x33e90, reinterpret_cast<uint8_t*>(field) - gS->base, value);
    *field = value;
}
MS void x_nop() {}
MS uint8_t x_statsReady() {
    gS->add(0x20e9610);
    return gS->chance(60);
}
MS int32_t x_character() { return characterEffect(*gS); }
MS int32_t x_statIndex(uint8_t* table, int32_t character) {
    gS->add(0x1ea5610, static_cast<uint64_t>(table - reinterpret_cast<uint8_t*>(0x140000000)),
            static_cast<uint32_t>(character));
    return static_cast<int32_t>(gS->pick(0x10000));
}
MS void x_stat70(int32_t* index, float v, int32_t mode) { gS->add(0x1c3b070, static_cast<uint32_t>(*index), bits(v), static_cast<uint32_t>(mode)); }
MS void x_stat90(int32_t* index, float v, int32_t mode) { gS->add(0x1c3b090, static_cast<uint32_t>(*index), bits(v), static_cast<uint32_t>(mode)); }
MS void x_statAA(int32_t* index, float v, int32_t mode) { gS->add(0x1c3aaa0, static_cast<uint32_t>(*index), bits(v), static_cast<uint32_t>(mode)); }
MS void x_c50(void* w) { perFrameEffect(*gS, *W(w), 0x12c9c50); }
MS void x_d40(void*, void* w) { perFrameEffect(*gS, *W(w), 0x12c9d40); }
MS void x_870(uint8_t* sub) { perFrameEffect(*gS, *W(sub - 0x410), 0x12ca870); }
MS void x_8e0(void* w) { perFrameEffect(*gS, *W(w), 0x12ca8e0); }
MS void x_b80(void*, void* w) { perFrameEffect(*gS, *W(w), 0x12cab80); }
MS void x_ed0(void* w) { perFrameEffect(*gS, *W(w), 0x12caed0); }
MS uint64_t x_create3f8(void*) {
    gS->add(0x1a16da0);
    return gS->chance(80) ? (gS->g() | 1) : 0;
}
MS void x_release3f8(uint64_t obj) { gS->add(0x1a16cd0, obj); }
MS int32_t x_a0fac0(void*, void*, uint8_t, uint8_t, uint64_t) {
    gS->add(0x1a0fac0);
    return gS->chance(50);
}
MS void x_cb100(void*) { gS->add(0x12cb100); }

void patchJump(uint64_t at, const void* target) {
    uint8_t* p = reinterpret_cast<uint8_t*>(at);
    p[0] = 0x48, p[1] = 0xb8;
    std::memcpy(p + 2, &target, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

}  // namespace

namespace {

using UpdateFn = void(MS*)(void*, const float*, void*, uint8_t, uint8_t);

struct alignas(16) UpdateFakes {
    Wanted exe, port;
    float pos[4];
    uint8_t ped[0x1600];
    uint8_t playerInfo[0x300];
    uint8_t vehicle[0xd00];   // the ped's vehicle (+0xc28 type)
    uint8_t argVehicle[0xa00];  // argument 3 (+0x977)
    uint8_t witnesses[8 * 0x90];
    uint8_t teb[0x100];
    uint64_t tls[4];
    uint8_t tlsBlock[0x700];
    float sp[6], mp[6];
};

// Wanted, frame and tuning written into the exe's globals and fake objects; Update on both; the whole object, the
// call logs and the rand() state compared. Sequences run up to 60 frames from one state.
bool updateOracle(const pe::Image& exe, uint64_t cases) {
    static UpdateFakes fk;
    // The 400.0 static (0x4716688) is behind a thread-safe-static guard read through gs:[0x58]; a fake TEB marks it
    // initialised.
    put(fk.teb + 0x58, reinterpret_cast<uint64_t>(fk.tls));
    fk.tls[0] = reinterpret_cast<uint64_t>(fk.tlsBlock);
    put(fk.tlsBlock + 0x634, int32_t{0x7fffffff});
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, fk.teb) != 0) fatal("arch_prctl(ARCH_SET_GS) failed");
    put(exe, 0x2e97518, uint32_t{0});
    put(exe, 0x471668c, int32_t{0});
    const std::pair<uint64_t, const void*> stubs[] = {
        {0x12c89f0, reinterpret_cast<const void*>(&x_level)},     {0x163d700, reinterpret_cast<const void*>(&x_attach)},
        {0xd3ff30, reinterpret_cast<const void*>(&x_d3ff30)},     {0x12ec670, reinterpret_cast<const void*>(&x_searchCtor)},
        {0x12c98a0, reinterpret_cast<const void*>(&x_searchAdd)}, {0x33e90, reinterpret_cast<const void*>(&x_assign)},
        {0x33580, reinterpret_cast<const void*>(&x_nop)},         {0xe35d0, reinterpret_cast<const void*>(&x_nop)},
        {0x1f90, reinterpret_cast<const void*>(&x_nop)},          {0x20e9610, reinterpret_cast<const void*>(&x_statsReady)},
        {0x1c3a430, reinterpret_cast<const void*>(&x_character)}, {0x1ea5610, reinterpret_cast<const void*>(&x_statIndex)},
        {0x1c3b070, reinterpret_cast<const void*>(&x_stat70)},    {0x1c3b090, reinterpret_cast<const void*>(&x_stat90)},
        {0x1c3aaa0, reinterpret_cast<const void*>(&x_statAA)},    {0x12c9c50, reinterpret_cast<const void*>(&x_c50)},
        {0x12c9d40, reinterpret_cast<const void*>(&x_d40)},       {0x12ca870, reinterpret_cast<const void*>(&x_870)},
        {0x12ca8e0, reinterpret_cast<const void*>(&x_8e0)},       {0x12cab80, reinterpret_cast<const void*>(&x_b80)},
        {0x12caed0, reinterpret_cast<const void*>(&x_ed0)},       {0x1a16da0, reinterpret_cast<const void*>(&x_create3f8)},
        {0x1a16cd0, reinterpret_cast<const void*>(&x_release3f8)}, {0x1a0fac0, reinterpret_cast<const void*>(&x_a0fac0)},
        {0x12cb100, reinterpret_cast<const void*>(&x_cb100)},
    };
    for (const auto& [rva, fn] : stubs) patchJump(exe.va(rva), fn);
    auto update = reinterpret_cast<UpdateFn>(exe.va(0x12c8eb0));

    Rng r(20261002);
    uint64_t bad = 0, seen = 0, hidden = 0, escaped = 0, crimeCleared = 0, statCalls = 0, refreshes = 0,
             frames = 0;
    for (uint64_t i = 0; i < cases; i++) {
        WantedTuning t{};
        for (int l = 0; l < 6; l++) {
            t.spRadius[l] = pick(r, 0, 900, {0.0f, 145.0f, 850.0f});
            t.mpRadius[l] = pick(r, 0, 900, {0.0f, 300.0f});
            WantedDifficulty& d = t.difficulty[l];
            d.base = r.f(0, 1), d.baseWeight = r.f(0, 1), d.radiusWeight = r.f(0, 1), d.randomWeight = r.f(0, 1);
            d.decayMaxSec = r.f(1, 300), d.decayWeight = r.f(0, 1), d.decayGated = r.chance(40);
        }
        t.heliRadiusScale = pick(r, 0.5f, 2, {1.5f});
        t.knownMs = static_cast<uint32_t>(r.range(0, 30000));
        t.hiddenRadiusSq = pick(r, 0, 2000, {400.0f});
        t.escapeMs = r.range(0, 60000);
        t.difficultyPeriodSec = pick(r, 0, 2, {1.0f});
        put(exe, 0x4716fa8, reinterpret_cast<uint64_t>(fk.sp));
        std::memcpy(fk.sp, t.spRadius, sizeof t.spRadius);
        put(exe, 0x4716fb0, uint16_t{6});
        put(exe, 0x4716fb8, reinterpret_cast<uint64_t>(fk.mp));
        std::memcpy(fk.mp, t.mpRadius, sizeof t.mpRadius);
        put(exe, 0x4716fc0, uint16_t{6});
        put(exe, 0x4717060, t.heliRadiusScale);
        put(exe, 0x471664c, t.knownMs);
        put(exe, 0x4716688, t.hiddenRadiusSq);
        put(exe, 0x4716ff8, t.escapeMs);
        put(exe, 0x471663c, t.difficultyPeriodSec);
        for (int l = 0; l < 6; l++) {
            const WantedDifficulty& d = t.difficulty[l];
            uint8_t* p = G(exe, 0x4716078 + l * 0x28);
            float v[6] = {d.base, d.baseWeight, d.radiusWeight, d.randomWeight, d.decayMaxSec, d.decayWeight};
            std::memcpy(p, v, sizeof v);
            p[0x18] = d.decayGated;
        }
        for (uint64_t& p : gPool) p = (static_cast<uint64_t>(r.u32()) << 32) | r.u32();
        std::memcpy(G(exe, 0x471b0b8), gPool, sizeof gPool);

        // The object: random bytes, then the fields Update reads set to useful values.
        Wanted& w = fk.exe;
        for (size_t k = 0; k < sizeof w; k++) reinterpret_cast<uint8_t*>(&w)[k] = static_cast<uint8_t>(r.u32());
        uint32_t now = r.chance(5) ? r.u32() : static_cast<uint32_t>(r.range(1000, 10000000));
        auto near = [&](uint32_t base, int spread) {
            return r.chance(15) ? 0u : base + static_cast<uint32_t>(r.range(-spread, spread));
        };
        w.difficultyAgeSec = r.f(0, 2), w.unk400 = r.f(0, 100);
        w.pendingNowMs = near(now, 2000);
        w.pendingPoints = r.range(0, 4000), w.pointsToApply = r.range(0, 4000);
        w.level = r.range(-1, 5);
        w.flags = static_cast<uint8_t>(r.u32()), w.flagsA2 = static_cast<uint8_t>(r.u32());
        w.knownUntilMs = near(now, 20000), w.lastCrimeMs = near(now - static_cast<uint32_t>(t.escapeMs), 5000);
        w.msOutsideRadius = r.chance(10) ? t.escapeMs - r.range(0, 40) : r.range(0, 60000);
        w.unk90 = near(now, 20000);
        w.unk4cc = r.chance(10) ? 0.0f : r.f(-5, 5);
        float centre[3] = {r.f(-3000, 3000), r.f(-3000, 3000), r.f(0, 300)};
        for (int k = 0; k < 3; k++) w.searchCentre[k] = centre[k], w.lastSeen[k] = centre[k] + r.f(-40, 40);
        w.decaySec = r.f(-5, 400);
        w.wantedMs = r.chance(20) ? 0.0f : r.f(0, 1e6f), w.fiveStarMs = r.f(0, 1e6f);
        w.wantedTimed = r.chance(50), w.fiveStarTimed = r.chance(50), w.outsideFlag = static_cast<uint8_t>(r.u32());
        w.character = r.chance(40) ? 5 : r.range(0, 4);
        w.searchArea = r.chance(50) ? 0 : (static_cast<uint64_t>(r.u32()) << 32 | r.u32());
        w.witnesses = fk.witnesses;
        w.witnessCount = r.chance(30) ? 0 : r.range(-1, 8);
        for (uint8_t& b : fk.witnesses) b = static_cast<uint8_t>(r.chance(70) ? 0 : r.u32());
        w.obj3f8 = r.chance(50) ? 0 : (static_cast<uint64_t>(r.u32()) << 32 | r.u32());
        w.levelFlagsSeen = static_cast<uint8_t>(r.range(0, 2));
        w.unk4c2 = r.chance(50) ? 0 : 1, w.unk4c3 = r.chance(70) ? 0 : 1;
        w.ped = reinterpret_cast<uint64_t>(fk.ped);

        WantedFrame f{};
        for (int k = 0; k < 3; k++) f.pos[k] = r.chance(20) ? centre[k] : centre[k] + r.f(-900, 900);
        f.pos[3] = r.f(-1, 1);
        f.vehicleSeen = r.chance(30);
        f.local = r.chance(80), f.singlePlayer = r.chance(80);
        for (int k = 0; k < 4; k++) f.pedPos[k] = f.pos[k] + r.f(-2, 2);
        f.pedAttached = r.chance(30), f.pedType2 = r.chance(30);
        f.inVehicle = r.chance(50), f.hasVehicle = r.chance(70);
        f.vehicleType = static_cast<uint32_t>(r.chance(30) ? 14 : r.range(6, 10));
        f.hasPlayerInfo = true, f.playerInfo274 = r.chance(80) ? 0 : 1;
        f.timerMs = now;
        f.gameTimerMs = now + static_cast<uint32_t>(r.range(0, 1000000));
        f.frameMs = static_cast<uint32_t>(r.range(0, 40));
        f.statFrameMs = r.chance(5) ? r.u32() : static_cast<uint32_t>(r.range(0, 40));
        f.timestep = r.f(0, 0.05f);
        for (uint32_t& c : f.cooldownMs) c = r.chance(70) ? 0 : f.gameTimerMs - static_cast<uint32_t>(r.range(0, 1200000));
        f.useRadius = r.chance(80), f.network = r.chance(20), f.decayGate = r.chance(50);
        if (r.chance(10)) w.msOutsideRadius = t.escapeMs - static_cast<int32_t>(f.frameMs);
        if (r.chance(10)) f.cooldownMs[r.range(0, 2)] = f.gameTimerMs - 600000 - static_cast<uint32_t>(r.range(0, 1));
        if (r.chance(5)) w.unk4cc = std::nanf("");
        if (r.chance(10)) {
            t.difficultyPeriodSec = w.difficultyAgeSec + f.timestep;
            put(exe, 0x471663c, t.difficultyPeriodSec);
        }

        put(fk.ped + 0x10a8, reinterpret_cast<uint64_t>(fk.playerInfo));
        put(fk.playerInfo + 0x274, f.playerInfo274);
        int nframes = r.chance(70) ? 1 : r.range(2, 60);
        uint32_t crt = r.u32();
        for (int k = 0; k < nframes; k++) {
            if (k > 0) {
                uint32_t step = static_cast<uint32_t>(r.range(0, 40));
                f.timerMs += step, f.gameTimerMs += step, f.frameMs = step;
                f.timestep = static_cast<float>(step) / 1000.0f;
                for (int c = 0; c < 2; c++) f.pos[c] += r.f(-15, 15);
                f.vehicleSeen = r.chance(20);
            }
            std::memcpy(fk.ped + 0x90, f.pedPos, 16);
            fk.ped[0x14a2] = static_cast<uint8_t>((f.pedAttached ? 2 : 0) | (r.u32() & 0xfd));
            fk.ped[0x1090] = static_cast<uint8_t>((r.u32() & 0xfc) | (f.pedType2 ? 2 : r.chance(50) ? 1 : 3));
            fk.ped[0x144b] = static_cast<uint8_t>((f.inVehicle ? 0x40 : 0) | (r.u32() & 0xbf));
            put(fk.ped + 0x1530, f.hasVehicle ? reinterpret_cast<uint64_t>(fk.vehicle) : uint64_t{0});
            put(fk.vehicle + 0xc28, f.vehicleType);
            fk.argVehicle[0x977] = static_cast<uint8_t>((f.vehicleSeen ? 2 : 0) | (r.u32() & 0xfd));
            bool argVehicle = f.vehicleSeen || r.chance(50);
            std::memcpy(fk.pos, f.pos, 16);
            put(exe, 0x2a7dd30, f.timerMs);
            put(exe, 0x2e97268, f.gameTimerMs);
            put(exe, 0x2e97278, f.frameMs);
            put(exe, 0x2e97238, f.statFrameMs);
            put(exe, 0x2e97274, f.timestep);
            put(exe, 0x47107d0, f.cooldownMs[0]);
            put(exe, 0x47107dc, f.cooldownMs[1]);
            put(exe, 0x47107c8, f.cooldownMs[2]);
            *G(exe, 0x471603e) = f.useRadius;
            *G(exe, 0x29cb211) = f.network;
            *G(exe, 0x472daa0) = f.decayGate;

            fk.port = fk.exe;
            uint64_t seed = (static_cast<uint64_t>(r.u32()) << 32) | r.u32();
            Script se, sp;
            se.g.seed(seed), sp.g.seed(seed);
            se.base = reinterpret_cast<uint8_t*>(&fk.exe), sp.base = reinterpret_cast<uint8_t*>(&fk.port);
            uint8_t flags0 = fk.exe.flags;
            int32_t level0 = fk.exe.level, points0 = fk.exe.points;
            float age0 = fk.exe.difficultyAgeSec;
            gS = &se;
            gCrt = crt;
            update(&fk.exe, fk.pos, argVehicle ? fk.argVehicle : nullptr, f.local, f.singlePlayer);
            uint32_t crtExe = gCrt;
            PortHost host(sp);
            wantedUpdate(fk.port, f, t, host, crt);
            bool ok = std::memcmp(&fk.exe, &fk.port, sizeof(Wanted)) == 0 && se.log == sp.log && crtExe == crt;
            if (!ok) {
                if (bad++ < 10) {
                    std::printf("MISMATCH wanted_update case %llu frame %d (level %d):", static_cast<unsigned long long>(i), k,
                                level0);
                    const uint8_t* a = reinterpret_cast<const uint8_t*>(&fk.exe);
                    const uint8_t* b = reinterpret_cast<const uint8_t*>(&fk.port);
                    for (size_t o = 0; o < sizeof(Wanted); o += 4)
                        if (std::memcmp(a + o, b + o, 4) != 0) {
                            uint32_t x, y;
                            std::memcpy(&x, a + o, 4), std::memcpy(&y, b + o, 4);
                            std::printf(" +0x%zx exe %08x port %08x;", o, x, y);
                        }
                    std::printf(" log %zu/%zu calls", se.log.size(), sp.log.size());
                    for (size_t c = 0; c < std::min(se.log.size(), sp.log.size()); c++)
                        if (se.log[c] != sp.log[c]) {
                            std::printf(", first differing call %zu: exe %llx(%llx,%llx,%llx) port %llx(%llx,%llx,%llx)", c,
                                        static_cast<unsigned long long>(se.log[c][0]), static_cast<unsigned long long>(se.log[c][1]),
                                        static_cast<unsigned long long>(se.log[c][2]), static_cast<unsigned long long>(se.log[c][3]),
                                        static_cast<unsigned long long>(sp.log[c][0]), static_cast<unsigned long long>(sp.log[c][1]),
                                        static_cast<unsigned long long>(sp.log[c][2]), static_cast<unsigned long long>(sp.log[c][3]));
                            break;
                        }
                    std::printf("%s\n", crtExe != crt ? ", rand state differs" : "");
                }
                break;
            }
            frames++;
            seen += level0 > 0 && ((flags0 & 2) || f.vehicleSeen);
            hidden += !(flags0 & 0x10) && (fk.exe.flags & 0x10);
            escaped += std::any_of(se.log.begin(), se.log.end(),
                                   [](const auto& e) { return e[0] == 0x12c89f0 && (e[1] & 3) == 3 && e[3] == 0; });
            crimeCleared += fk.exe.points == 0 && points0 != 0;
            statCalls += std::count_if(se.log.begin(), se.log.end(),
                                       [](const auto& e) { return e[0] == 0x1c3b070 || e[0] == 0x1c3b090 || e[0] == 0x1c3aaa0; });
            refreshes += fk.exe.difficultyAgeSec == 0.0f && age0 != 0.0f;
        }
    }
    std::printf("wanted_update: %llu frames, %llu mismatches (seen %llu, became hidden %llu, escape re-evaluations %llu, "
                "crime memory cleared %llu, stat calls %llu, difficulty refreshes %llu)\n",
                static_cast<unsigned long long>(frames), static_cast<unsigned long long>(bad),
                static_cast<unsigned long long>(seen), static_cast<unsigned long long>(hidden),
                static_cast<unsigned long long>(escaped), static_cast<unsigned long long>(crimeCleared),
                static_cast<unsigned long long>(statCalls), static_cast<unsigned long long>(refreshes));
    return bad == 0 && frames > 0;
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
    bool updateOk = updateOracle(exe, cases / 5);
    return bad != 0 || !updateOk;
}

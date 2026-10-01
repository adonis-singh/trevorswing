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
    float sp[6];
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

uint8_t* gPed = nullptr;  // the player ped, for the REQUEST_NOOSE scan

void witnessEffect(Script& s, Wanted& w, WantedWitness& r) {
    s.add(0x12d32b0, static_cast<uint64_t>(reinterpret_cast<uint8_t*>(&r) - s.base));
    r.state = static_cast<int32_t>(s.pick(3));
    if (s.chance(30)) r.reported ^= 1;
    if (s.chance(20)) w.witnessSlots[s.pick(3)].active ^= 1;
}
void velocityEffect(Script& s, float out[3]) {
    s.add(0x388);
    for (int i = 0; i < 3; i++) out[i] = static_cast<float>(static_cast<int64_t>(s.pick(1200)) - 600) * 0.1f;
}
float delayEffect(Script& s) {
    s.add(0x12cb770);
    return static_cast<float>(s.pick(1000)) * 0.125f;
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
    bool marked = false;
    explicit PortHost(Script& sc) : s(sc) {}
    void sideEffect(uint32_t fn, uint32_t a, uint32_t b, uint32_t c) override { s.add(fn, a, b, c); }
    void requestNoose() override {
        uint8_t* intel = *reinterpret_cast<uint8_t**>(gPed + 0x10a0);
        int32_t n;
        std::memcpy(&n, intel + 0x698, 4);
        for (int32_t i = 0; i < n; i++) {
            uint8_t* p = *reinterpret_cast<uint8_t**>(intel + 0x618 + i * 8);
            if (!p) continue;
            uint32_t type;
            float a, b;
            std::memcpy(&type, p + 0x1098, 4), std::memcpy(&a, p + 0x1518, 4), std::memcpy(&b, p + 0x280, 4);
            if ((type & 0x1fc000) == 0x18000 && !(a > b) && *reinterpret_cast<uint64_t*>(p + 0x10e0)) {
                s.add(0x9c9d70, static_cast<uint64_t>(p - gPed));
                return;
            }
        }
    }
    float dispatchDelay() override { return delayEffect(s); }
    void vehicleVelocity(float out[3]) override { velocityEffect(s, out); }
    void witnessReport(Wanted& w, WantedWitness& r) override { witnessEffect(s, w, r); }
    void markVehicle() override { marked = true; }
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
    bool searchAreaBusy(uint64_t area) override {
        const uint8_t* a = reinterpret_cast<const uint8_t*>(area);
        return std::any_of(a + 0x62, a + 0x73, [](uint8_t b) { return b != 0; });
    }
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
template <uint32_t Fn> MS void x_side() { gS->add(Fn, 0, 0, 0); }
MS void x_7889f0(uint32_t a, uint32_t b, uint32_t c, uint32_t, uint32_t) { gS->add(0x7889f0, a, b, c); }
MS void x_9999f0(void*, const float*, int32_t old, uint8_t a, uint8_t far) {
    gS->add(0x9999f0, static_cast<uint32_t>(old), a, far);
}
MS void x_9c9d70(uint8_t* speech) {
    // Called with the cop's +0x10e0; the port logs the cop, found from it below.
    for (int i = 0; i < 16; i++) {
        uint8_t* intel = *reinterpret_cast<uint8_t**>(gPed + 0x10a0);
        uint8_t* p = *reinterpret_cast<uint8_t**>(intel + 0x618 + i * 8);
        if (p && *reinterpret_cast<uint8_t**>(p + 0x10e0) == speech) {
            gS->add(0x9c9d70, static_cast<uint64_t>(p - gPed));
            return;
        }
    }
    fatal("REQUEST_NOOSE from an unknown ped");
}
MS float x_12cb770(void*) { return delayEffect(*gS); }
MS void x_12d32b0(uint8_t* manager, WantedWitness* r) { witnessEffect(*gS, *W(manager - 0x410), *r); }
MS void* x_crimeEvent(void* evt, int32_t crime, uint8_t rose) {
    gS->add(0x1b20bc0, static_cast<uint32_t>(crime), rose);
    return evt;
}
MS void x_addEvent(void*, void*) {}
uint64_t gEventVtable[2] = {0, reinterpret_cast<uint64_t>(&x_addEvent)};
uint64_t gEventManager[1] = {reinterpret_cast<uint64_t>(gEventVtable)};
MS void* x_eventManager() { return gEventManager; }
MS void x_crimeScanner(void*, const float*, int32_t crime, int32_t b, uint8_t) {
    gS->add(0x997900, static_cast<uint32_t>(crime), static_cast<uint32_t>(b));
}
float gVelocity[4];
MS float* x_velocity(void*) {
    velocityEffect(*gS, gVelocity);
    return gVelocity;
}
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
MS void x_d40(void*, void* w) { perFrameEffect(*gS, *W(w), 0x12c9d40); }
MS void x_870(uint8_t* sub) { perFrameEffect(*gS, *W(sub - 0x410), 0x12ca870); }
MS void x_b80(void*, void* w) { perFrameEffect(*gS, *W(w), 0x12cab80); }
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
using SetLevelFn = void(MS*)(void*, const float*, uint8_t, uint8_t);
using SpottedFn = void(MS*)(void*, void*, const float*, int32_t, uint8_t, uint8_t);
using SetFn = void(MS*)(void*, const float*, int32_t, uint32_t, int32_t, uint8_t, uint8_t);
using ReportFn = void(MS*)(void*, int32_t, const float*, uint8_t, uint8_t, int32_t, uint64_t, uint8_t);
using WitnessesFn = void(MS*)(void*);

// One side's CWanted with its witness records right behind it, so field offsets in the call logs agree, and the
// relationship groups (the player's, then the three police groups) and the 0x4716038 counter it writes.
struct alignas(16) Side {
    Wanted w;
    WantedWitness witnesses[8];
    RelationshipGroup groups[4];
    uint32_t pedCounter;
};

struct alignas(16) UpdateFakes {
    Side exe, port;
    float pos[4];
    uint8_t ped[0x1600];
    uint8_t playerInfo[0x300];
    uint8_t vehicle[0xd00];   // the ped's vehicle (+0xc28 type)
    uint8_t argVehicle[0xa00];  // argument 3 (+0x977)
    uint8_t teb[0x100];
    uint64_t tls[4];
    uint8_t tlsBlock[0x700];
    float sp[6];
    int32_t thresholds[6];
    WantedCrimeInfo crimeInfo[64];
    alignas(16) uint8_t intel[0x700];  // player ped +0x10a0: nearby peds at +0x618, count +0x698
    alignas(16) uint8_t nearby[4][0x1600];
    alignas(16) uint8_t cop[0x1600];
    alignas(16) uint8_t copIntel[0xd00];  // cop +0x10a0: range at +0xcfc
    uint64_t vtable[0x80];                // the player's vehicle's: +0x388 velocity
    alignas(16) uint8_t areas[8][0x80];   // search areas (+0x62..+0x72 read by 0x12caed0)
    uint32_t evasion[6];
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
        {0xb4a1c0, reinterpret_cast<const void*>(&x_side<0xb4a1c0>)},
        {0xc84030, reinterpret_cast<const void*>(&x_side<0xc84030>)},
        {0x1b03790, reinterpret_cast<const void*>(&x_side<0x1b03790>)},
        {0x1832930, reinterpret_cast<const void*>(&x_side<0x1832930>)},
        {0x1888040, reinterpret_cast<const void*>(&x_side<0x1888040>)},
        {0x12cb630, reinterpret_cast<const void*>(&x_side<0x12cb630>)},
        {0x1b7b910, reinterpret_cast<const void*>(&x_side<0x1b7b910>)},
        {0x9bae80, reinterpret_cast<const void*>(&x_side<0x9bae80>)},
        {0x7889f0, reinterpret_cast<const void*>(&x_7889f0)},     {0x9999f0, reinterpret_cast<const void*>(&x_9999f0)},
        {0x9c9d70, reinterpret_cast<const void*>(&x_9c9d70)},     {0x12cb770, reinterpret_cast<const void*>(&x_12cb770)},
        {0x12d32b0, reinterpret_cast<const void*>(&x_12d32b0)},   {0x163d700, reinterpret_cast<const void*>(&x_attach)},
        {0x1afe900, reinterpret_cast<const void*>(&x_eventManager)}, {0x1b20bc0, reinterpret_cast<const void*>(&x_crimeEvent)},
        {0x1b1d450, reinterpret_cast<const void*>(&x_nop)},       {0x997900, reinterpret_cast<const void*>(&x_crimeScanner)},
        {0xd3ff30, reinterpret_cast<const void*>(&x_d3ff30)},     {0x12ec670, reinterpret_cast<const void*>(&x_searchCtor)},
        {0x12c98a0, reinterpret_cast<const void*>(&x_searchAdd)}, {0x33e90, reinterpret_cast<const void*>(&x_assign)},
        {0x33580, reinterpret_cast<const void*>(&x_nop)},         {0xe35d0, reinterpret_cast<const void*>(&x_nop)},
        {0x1f90, reinterpret_cast<const void*>(&x_nop)},          {0x20e9610, reinterpret_cast<const void*>(&x_statsReady)},
        {0x1c3a430, reinterpret_cast<const void*>(&x_character)}, {0x1ea5610, reinterpret_cast<const void*>(&x_statIndex)},
        {0x1c3b070, reinterpret_cast<const void*>(&x_stat70)},    {0x1c3b090, reinterpret_cast<const void*>(&x_stat90)},
        {0x1c3aaa0, reinterpret_cast<const void*>(&x_statAA)},    
        {0x12c9d40, reinterpret_cast<const void*>(&x_d40)},       {0x12ca870, reinterpret_cast<const void*>(&x_870)},
        {0x12cab80, reinterpret_cast<const void*>(&x_b80)},
        {0x1a16da0, reinterpret_cast<const void*>(&x_create3f8)},
        {0x1a16cd0, reinterpret_cast<const void*>(&x_release3f8)}, {0x1a0fac0, reinterpret_cast<const void*>(&x_a0fac0)},
        {0x12cb100, reinterpret_cast<const void*>(&x_cb100)},
    };
    for (const auto& [rva, fn] : stubs) patchJump(exe.va(rva), fn);
    auto update = reinterpret_cast<UpdateFn>(exe.va(0x12c8eb0));
    auto setLevel = reinterpret_cast<SetLevelFn>(exe.va(0x12c89f0));
    auto spotted = reinterpret_cast<SpottedFn>(exe.va(0x12cb8e0));
    auto setWanted = reinterpret_cast<SetFn>(exe.va(0x12cca70));
    auto raise = reinterpret_cast<SetFn>(exe.va(0x12be1b0));
    auto report = reinterpret_cast<ReportFn>(exe.va(0x12cc6b0));
    auto witnesses = reinterpret_cast<WitnessesFn>(exe.va(0x12ca8e0));
    uint32_t crimeHash[49];
    std::memcpy(crimeHash, G(exe, 0x4713270), sizeof crimeHash);
    *G(exe, 0x29cb211) = 0;
    put(exe, 0x4713334, int32_t{0});
    put(exe, 0x4716660, reinterpret_cast<uint64_t>(fk.crimeInfo));
    gPed = fk.ped;
    fk.vtable[0x388 / 8] = reinterpret_cast<uint64_t>(&x_velocity);
    put(fk.vehicle, reinterpret_cast<uint64_t>(fk.vtable));
    put(fk.ped + 0x10a0, reinterpret_cast<uint64_t>(fk.intel));
    put(fk.cop + 0x10a0, reinterpret_cast<uint64_t>(fk.copIntel));
    put(fk.cop + 0x1530, reinterpret_cast<uint64_t>(fk.argVehicle));
    put(exe, 0x4716f98, reinterpret_cast<uint64_t>(fk.thresholds));
    put(exe, 0x4716fa0, uint16_t{6});
    put(exe, 0x4716fc8, reinterpret_cast<uint64_t>(fk.evasion));
    put(exe, 0x4716fd0, uint16_t{6});

    Rng r(20261002);
    uint64_t bad = 0, seen = 0, hidden = 0, levelChanges = 0, noose = 0, speeding = 0, scanner = 0, marked = 0,
             crimeCleared = 0, statCalls = 0, refreshes = 0, frames = 0, ops[7] = {}, crimes = 0, crimeEvents = 0,
             witnessReports = 0, delayed = 0, freed = 0, relations = 0, evaded = 0, decayReset = 0;
    for (uint64_t i = 0; i < cases; i++) {
        WantedTuning t{};
        for (int l = 0; l < 6; l++) {
            t.spRadius[l] = pick(r, 0, 900, {0.0f, 145.0f, 850.0f});
            WantedDifficulty& d = t.difficulty[l];
            d.base = r.f(0, 1), d.baseWeight = r.f(0, 1), d.radiusWeight = r.f(0, 1), d.randomWeight = r.f(0, 1);
            d.decayMaxSec = r.f(1, 300), d.decayWeight = r.f(0, 1), d.decayGated = r.chance(40);
        }
        t.heliRadiusScale = pick(r, 0.5f, 2, {1.5f});
        t.knownMs = static_cast<uint32_t>(r.range(0, 30000));
        t.hiddenRadiusSq = pick(r, 0, 2000, {400.0f});
        t.escapeMs = r.range(0, 60000);
        t.difficultyPeriodSec = pick(r, 0, 2, {1.0f});
        static constexpr int32_t kThresholds[6] = {0, 50, 180, 550, 1200, 3800};
        for (int l = 0; l < 6; l++)
            t.thresholds[l] = r.chance(10) ? r.range(-100, 5000) : kThresholds[l] + (r.chance(50) ? 0 : r.range(-20, 20));
        t.pointsCap = r.chance(70) ? 10000 : r.range(0, 6000);
        t.knownMsUnseen = static_cast<uint32_t>(r.range(0, 30000));
        t.hiddenDecayMs = r.range(0, 20000);
        t.speedingDelayMs = static_cast<uint32_t>(r.range(0, 10000));
        t.speedingSpeed = pick(r, 0, 60, {1.25f});
        t.evasionBaseSec = pick(r, 0, 60, {30.0f});
        t.graceMs = static_cast<uint32_t>(r.range(0, 5000));
        for (uint32_t& e : t.hiddenEvasionMs) e = static_cast<uint32_t>(r.chance(10) ? r.u32() : r.range(0, 90000));
        std::memcpy(fk.evasion, t.hiddenEvasionMs, sizeof fk.evasion);
        std::memcpy(t.crimeHash, crimeHash, sizeof crimeHash);
        // Crime info: most crime types plus foreign hashes, sorted by hash as the game keeps it.
        int ninfo = r.chance(5) ? 0 : r.range(1, 64);
        for (int k = 0; k < ninfo; k++) {
            WantedCrimeInfo& e = fk.crimeInfo[k];
            for (size_t b = 0; b < sizeof e; b++) reinterpret_cast<uint8_t*>(&e)[b] = static_cast<uint8_t>(r.u32());
            e.hash = k < 49 && r.chance(85) ? crimeHash[k] : r.u32();
            e.points = r.chance(15) ? 0 : r.range(-20, 400);
            e.reportDelayMs = static_cast<uint32_t>(r.range(0, 20000));
        }
        std::sort(fk.crimeInfo, fk.crimeInfo + ninfo, [](const WantedCrimeInfo& a, const WantedCrimeInfo& b) { return a.hash < b.hash; });
        t.crimeInfo = fk.crimeInfo;
        t.crimeInfoCount = static_cast<uint16_t>(ninfo);
        put(exe, 0x4716668, t.crimeInfoCount);
        put(exe, 0x4716644, t.graceMs);
        std::memcpy(fk.thresholds, t.thresholds, sizeof t.thresholds);
        put(exe, 0x28e27fc, t.pointsCap);
        put(exe, 0x4716650, t.knownMsUnseen);
        put(exe, 0x4716648, t.hiddenDecayMs);
        put(exe, 0x4716640, t.speedingDelayMs);
        put(exe, 0x47d930c, t.speedingSpeed);
        put(exe, 0x4716654, t.evasionBaseSec);
        put(exe, 0x4716fa8, reinterpret_cast<uint64_t>(fk.sp));
        std::memcpy(fk.sp, t.spRadius, sizeof t.spRadius);
        put(exe, 0x4716fb0, uint16_t{6});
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
        for (auto& a : fk.areas) {
            std::memset(a, 0, sizeof a);
            if (r.chance(40)) a[0x62 + r.range(0, 0x10)] = static_cast<uint8_t>(r.range(1, 255));
        }
        for (uint64_t& p : gPool) p = r.chance(10) ? 0 : reinterpret_cast<uint64_t>(fk.areas[r.range(0, 7)]);
        std::memcpy(G(exe, 0x471b0b8), gPool, sizeof gPool);

        // The object: random bytes, then the fields Update reads set to useful values.
        Wanted& w = fk.exe.w;
        for (size_t k = 0; k < sizeof w; k++) reinterpret_cast<uint8_t*>(&w)[k] = static_cast<uint8_t>(r.u32());
        uint32_t now = r.chance(5)   ? r.u32()
                       : r.chance(5) ? static_cast<uint32_t>(r.range(0, 2500))
                                     : static_cast<uint32_t>(r.range(1000, 10000000));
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
        w.searchArea = r.chance(50) ? 0 : reinterpret_cast<uint64_t>(fk.areas[r.range(0, 7)]);
        w.activeMs = r.chance(30) ? now - 5000 - static_cast<uint32_t>(r.range(-1, 1)) : near(now, 20000);
        w.witnesses = fk.exe.witnesses;
        w.witnessCount = r.chance(30) ? 0 : r.range(-1, 8);
        for (WantedWitness& e : fk.exe.witnesses) {
            for (size_t b = 0; b < sizeof e; b++)
                reinterpret_cast<uint8_t*>(&e)[b] = static_cast<uint8_t>(r.chance(70) ? 0 : r.u32());
            e.crime = r.chance(30) ? 0 : r.range(0, 48);
            e.state = r.chance(50) ? 1 : r.range(0, 3);
            e.startMs = near(now, 20000), e.durationMs = static_cast<uint32_t>(r.range(0, 20000));
            if (r.chance(10)) e.startMs = now - e.durationMs - static_cast<uint32_t>(r.range(0, 1));
            e.reported = r.chance(30), e.thirdPoints = r.chance(30), e.viaWitnesses = r.chance(40), e.unk8b = r.chance(30);
            e.unk40 = r.chance(20) ? r.range(-1, 40) : r.range(0, 2);
            e.ref = r.chance(30) ? 0 : (static_cast<uint64_t>(r.u32()) << 32 | r.u32());
            e.unk0 = r.chance(50) ? e.ref : (static_cast<uint64_t>(r.u32()) << 32 | r.u32());
            e.points = r.chance(50) ? 0 : r.range(-50, 500);
            for (int c = 0; c < 4; c++) e.pos[c] = r.f(-3000, 3000);
        }
        w.crimeScale = r.chance(10) ? 0.0f : r.chance(5) ? std::nanf("") : r.f(-2, 20);
        w.crimeTail = static_cast<uint32_t>(r.range(0, 31)), w.crimeHead = static_cast<uint32_t>(r.range(0, 31));
        w.crimeCount = static_cast<uint32_t>(r.chance(20) ? 32 : r.range(0, 32));
        w.points = r.chance(70) ? 0 : r.range(-1, 6);
        w.graceUntilMs = near(now, 5000);
        for (auto& s : w.witnessSlots) s.active = static_cast<uint8_t>(r.chance(70) ? 0 : r.chance(80) ? 1 : r.u32());
        w.witnessOwner = reinterpret_cast<uint64_t>(&fk.exe.w);
        bool groupSet[4];
        for (int g = 0; g < 4; g++) {
            RelationshipGroup& e = fk.exe.groups[g];
            for (size_t b = 0; b < sizeof e; b++) reinterpret_cast<uint8_t*>(&e)[b] = static_cast<uint8_t>(r.u32());
            for (uint8_t& v : e.relation) v = r.chance(30) ? 0xff : static_cast<uint8_t>(r.range(0, 5));
            e.index = static_cast<uint16_t>(r.range(0, 299));
            groupSet[g] = r.chance(g == 0 ? 90 : 85);
        }
        w.keepGroupHash = r.chance(50) ? 0 : r.u32();
        for (int g = 1; g < 4; g++)
            if (r.chance(30)) fk.exe.groups[g].hash = w.keepGroupHash;
        fk.exe.pedCounter = r.u32();
        w.obj3f8 = r.chance(50) ? 0 : (static_cast<uint64_t>(r.u32()) << 32 | r.u32());
        w.levelFlagsSeen = static_cast<uint8_t>(r.range(0, 2));
        w.unk4c2 = r.chance(50) ? 0 : 1, w.unk4c3 = r.chance(70) ? 0 : 1;
        w.ped = reinterpret_cast<uint64_t>(fk.ped);
        w.unkac = r.chance(50) ? 0 : r.range(-100, 5000);
        w.unk4d4 = r.chance(50) ? (r.chance(50) ? 3 : 5) : r.range(0, 6);
        w.unk4c1 = r.chance(50);
        w.unk88 = near(now, 20000);
        w.hiddenMs = near(now, 30000);
        w.seenMs = r.chance(10) ? now - 2001 - static_cast<uint32_t>(r.range(-1, 1)) : near(now, 10000);
        if (r.chance(10)) w.unk88 = now - t.speedingDelayMs - static_cast<uint32_t>(r.range(0, 1));
        if (r.chance(20)) w.pointsToApply = t.thresholds[r.range(0, 5)] - r.range(0, 1);
        int32_t n = r.chance(20) ? 0 : r.range(1, 16);
        put(fk.intel + 0x698, n);
        for (int k = 0; k < 16; k++)
            put(fk.intel + 0x618 + k * 8, r.chance(30) ? uint64_t{0} : reinterpret_cast<uint64_t>(fk.nearby[r.range(0, 3)]));
        for (auto& p : fk.nearby) {
            put(p + 0x1098, (r.chance(50) ? 0x18000u : r.u32() & 0x1fc000u) | (r.u32() & ~0x1fc000u));
            put(p + 0x1518, r.f(0, 200)), put(p + 0x280, r.f(0, 200));
            put(p + 0x10e0, r.chance(20) ? uint64_t{0} : reinterpret_cast<uint64_t>(p + 0x10));
        }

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
        f.useRadius = r.chance(80), f.decayGate = r.chance(50);
        f.g4738fbc = r.chance(30);
        f.maxLevel = r.chance(80) ? 5 : r.range(-1, 6);
        f.evasionEnabled = r.chance(70);
        f.pedMbr = r.chance(20) ? 1.0f : r.f(0, 3);
        *G(exe, 0x28e2804) = f.evasionEnabled;
        put(fk.ped + 0x588, f.pedMbr);
        if (r.chance(10)) w.unk4cc = f.timestep;
        if (r.chance(15) && w.level >= 0) {
            w.flags = static_cast<uint8_t>((w.flags & ~0x14) | 0x10);
            w.hiddenMs = now - t.hiddenEvasionMs[w.level] - static_cast<uint32_t>(r.range(-1, 1));
        }
        put(exe, 0x4738fbc, int32_t{f.g4738fbc});
        put(exe, 0x28e1198, f.maxLevel);
        if (r.chance(10)) w.msOutsideRadius = t.escapeMs - static_cast<int32_t>(f.frameMs);
        if (r.chance(20)) {
            for (uint32_t& c : f.cooldownMs) c = 0;
            f.cooldownMs[r.range(0, 2)] = f.gameTimerMs - 600000 - static_cast<uint32_t>(r.range(0, 1));
        }
        if (r.chance(5)) w.unk4cc = std::nanf("");
        if (r.chance(10)) {
            float dx = w.lastSeen[0] - f.pos[0], dy = w.lastSeen[1] - f.pos[1], dz = w.lastSeen[2] - f.pos[2];
            t.hiddenRadiusSq = dx * dx + dy * dy + dz * dz;
            put(exe, 0x4716688, t.hiddenRadiusSq);
        }
        if (r.chance(10)) {
            t.difficultyPeriodSec = w.difficultyAgeSec + f.timestep;
            put(exe, 0x471663c, t.difficultyPeriodSec);
        }

        put(fk.ped + 0x10a8, reinterpret_cast<uint64_t>(fk.playerInfo));
        put(fk.ped + 0xd0, uint64_t{0});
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
            *G(exe, 0x472daa0) = f.decayGate;

            uint64_t seed = (static_cast<uint64_t>(r.u32()) << 32) | r.u32();
            Script se, sp;
            se.g.seed(seed), sp.g.seed(seed);
            se.base = reinterpret_cast<uint8_t*>(&fk.exe), sp.base = reinterpret_cast<uint8_t*>(&fk.port);
            Wanted& we = fk.exe.w;
            uint8_t flags0 = we.flags;
            int32_t level0 = we.level, lastCrime0 = static_cast<int32_t>(we.lastCrimeMs), reason0 = we.unk4d4;
            uint32_t head0 = we.crimeHead;
            float age0 = we.difficultyAgeSec;
            int live0 = 0;
            for (int c = 0; c < std::max(we.witnessCount, 0); c++) live0 += fk.exe.witnesses[c].crime != 0;
            fk.vehicle[0x97c] = static_cast<uint8_t>(r.u32() & ~8u);
            for (int g = 0; g < 4; g++)
                put(exe, 0x4473770 + 8 * g, groupSet[g] ? reinterpret_cast<uint64_t>(&fk.exe.groups[g]) : uint64_t{0});
            put(exe, 0x4716038, fk.exe.pedCounter);
            f.playerGroup = groupSet[0] ? &fk.port.groups[0] : nullptr;
            for (int g = 1; g < 4; g++) f.policeGroups[g - 1] = groupSet[g] ? &fk.port.groups[g] : nullptr;
            f.pedCounter = &fk.port.pedCounter;
            RelationshipGroup groups0[4];
            std::memcpy(groups0, fk.exe.groups, sizeof groups0);
            enum Op { Update, Points, Spotted, Set, Raise, Report, Witnesses };
            static constexpr Op kOps[16] = {Update, Update, Update, Update, Update, Update, Points, Points,
                                            Spotted, Spotted, Set, Set, Raise, Report, Report, Witnesses};
            Op op = kOps[r.range(0, 15)];
            bool a = r.chance(50), b = r.chance(60);
            int32_t level = r.range(-1, 7), reason = r.chance(50) ? r.range(3, 5) : r.range(0, 16);
            uint32_t delay = r.chance(50) ? 0 : static_cast<uint32_t>(r.range(0, 10000));
            uint8_t team = r.chance(80) ? 0xff : static_cast<uint8_t>(r.u32());
            int32_t crime = r.range(0, 48), points = r.chance(50) ? 0 : r.range(-50, 500);
            uint64_t victim = static_cast<uint64_t>(r.u32()) << 32 | r.u32();
            int32_t oldLevel = r.range(-1, 5);
            WantedCop cop{};
            uint32_t copType = r.chance(60) ? 0x18000u : r.u32() & 0x1fc000u;
            put(fk.cop + 0x1098, copType | (r.u32() & ~0x1fc000u));
            cop.cop = copType == 0x18000;
            cop.lastMs = f.gameTimerMs - static_cast<uint32_t>(r.range(-100, 6000));
            if (we.unkac > 0 && r.chance(10))
                cop.lastMs = f.gameTimerMs - static_cast<uint32_t>(we.unkac) + static_cast<uint32_t>(r.range(0, 1));
            cop.range = r.chance(10) ? 80.0f : r.f(0, 200);
            bool copBit = r.chance(50), copVehicle = r.chance(70);
            cop.inVehicle = copBit && copVehicle;
            for (int c = 0; c < 4; c++) cop.pos[c] = f.pos[c] + r.f(-150, 150);
            put(fk.cop + 0x11c4, cop.lastMs);
            put(fk.copIntel + 0xcfc, cop.range);
            fk.cop[0x144b] = static_cast<uint8_t>((copBit ? 0x40 : 0) | (r.u32() & 0xbf));
            put(fk.cop + 0x1530, copVehicle ? reinterpret_cast<uint64_t>(fk.argVehicle) : uint64_t{0});
            std::memcpy(fk.cop + 0x90, cop.pos, 16);
            bool withCop = r.chance(70);
            if (op != Update && r.chance(20)) we.seenMs = f.timerMs - 2000 - static_cast<uint32_t>(r.range(0, 2));
            if (op == Spotted && r.chance(30)) we.level = 1;
            if (op == Witnesses && r.chance(50)) we.level = 0;
            if (op == Update && r.chance(10)) we.seenMs = f.timerMs - 5000 - static_cast<uint32_t>(r.range(-1, 1));
            uint8_t hiddenFlags0 = we.flags;
            float decay0 = we.decaySec;
            if (op == Spotted && r.chance(30)) we.unk88 = f.timerMs - t.speedingDelayMs - static_cast<uint32_t>(r.range(0, 1));
            int32_t target = static_cast<uint32_t>(level - 1) <= 4 ? t.thresholds[level] + 20 : 0;
            if (op == Raise && r.chance(20)) we.pointsToApply = target + r.range(-1, 1);
            if ((op == Raise || op == Set) && r.chance(20)) we.pendingPoints = target + r.range(-1, 1);
            fk.port = fk.exe;
            Wanted& wp = fk.port.w;
            wp.witnesses = fk.port.witnesses;
            gS = &se;
            gCrt = crt;
            switch (op) {
            case Update: update(&we, fk.pos, argVehicle ? fk.argVehicle : nullptr, f.local, f.singlePlayer); break;
            case Points: setLevel(&we, fk.pos, a, b); break;
            case Spotted: spotted(&we, withCop ? fk.cop : nullptr, fk.pos, oldLevel, a, b); break;
            case Set: setWanted(&we, fk.pos, level, delay, reason, a, team); break;
            case Raise: raise(&we, fk.pos, level, delay, reason, a, team); break;
            case Report: report(&we, crime, fk.pos, b, a, points, victim, team); break;
            case Witnesses: witnesses(&we); break;
            }
            uint32_t crtExe = gCrt;
            std::memcpy(&fk.exe.pedCounter, G(exe, 0x4716038), 4);
            bool markedExe = fk.vehicle[0x97c] & 8;
            PortHost host(sp);
            switch (op) {
            case Update: wantedUpdate(wp, f, t, host, crt); break;
            case Points: wantedSetLevelFromPoints(wp, f, t, host, f.pos, a, b); break;
            case Spotted: wantedSpotted(wp, f, t, host, withCop ? &cop : nullptr, f.pos, oldLevel, a, b); break;
            case Set: wantedSetLevel(wp, f, t, host, f.pos, level, delay, reason, team); break;
            case Raise: wantedRaiseLevel(wp, f, t, host, f.pos, level, delay, reason, team); break;
            case Report: wantedReportCrime(wp, f, t, host, crime, f.pos, b, points, victim, team); break;
            case Witnesses: wantedWitnesses(wp, f, t, host); break;
            }
            ops[op]++;
            wp.witnesses = we.witnesses;
            bool ok = std::memcmp(&fk.exe, &fk.port, sizeof(Side)) == 0 && se.log == sp.log && crtExe == crt &&
                      markedExe == host.marked;
            if (!ok) {
                if (bad++ < 10) {
                    static const char* kNames[] = {"update", "level from points", "spotted", "set level", "raise level",
                                                   "report crime", "witnesses"};
                    std::printf("MISMATCH %s case %llu frame %d (level %d):", kNames[op], static_cast<unsigned long long>(i),
                                k, level0);
                    const uint8_t* a = reinterpret_cast<const uint8_t*>(&fk.exe);
                    const uint8_t* b = reinterpret_cast<const uint8_t*>(&fk.port);
                    for (size_t o = 0; o < sizeof(Side); o += 4)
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
            hidden += !(flags0 & 0x10) && (we.flags & 0x10);
            levelChanges += we.level != level0;
            auto logged = [&](uint64_t fn) {
                return std::any_of(se.log.begin(), se.log.end(), [fn](const auto& e) { return e[0] == fn; });
            };
            noose += logged(0x9c9d70);
            speeding += op == Spotted && we.unk4d4 == 0x10 && reason0 != 0x10;
            scanner += logged(0x9999f0);
            marked += markedExe;
            crimeCleared += we.lastCrimeMs == 0 && lastCrime0 != 0;
            statCalls += std::count_if(se.log.begin(), se.log.end(),
                                       [](const auto& e) { return e[0] == 0x1c3b070 || e[0] == 0x1c3b090 || e[0] == 0x1c3aaa0; });
            refreshes += we.difficultyAgeSec == 0.0f && age0 != 0.0f;
            crimes += we.crimeHead != head0;
            crimeEvents += logged(0x1b20bc0);
            relations += std::memcmp(groups0, fk.exe.groups, sizeof groups0) != 0;
            evaded += op == Update && level0 > 0 && we.level == 0 && (hiddenFlags0 & 0x14) == 0x10 && we.unk4d4 == 0;
            decayReset += op == Update && we.level > 0 && we.decaySec == 0.0f && decay0 != 0.0f;
            witnessReports += logged(0x12d32b0);
            delayed += (op == Set || op == Raise) && we.pendingNowMs != 0;
            int live = 0;
            for (int c = 0; c < std::max(we.witnessCount, 0); c++) live += fk.exe.witnesses[c].crime != 0;
            freed += live < live0;
        }
    }
    auto u = [](uint64_t v) { return static_cast<unsigned long long>(v); };
    std::printf("wanted_update: %llu calls (update %llu, level from points %llu, spotted %llu, set level %llu, raise "
                "level %llu, report crime %llu, witnesses %llu), %llu mismatches (seen %llu, became hidden %llu, level "
                "changes %llu, REQUEST_NOOSE %llu, scanner %llu, speeding reports %llu, vehicle marked %llu, crime memory "
                "cleared %llu, stat calls %llu, difficulty refreshes %llu, crimes recorded %llu, crime events %llu, "
                "witness dispatches %llu, delayed sets %llu, witness records freed %llu, group relations changed %llu, hidden evasions %llu, decay resets %llu)\n",
                u(frames), u(ops[0]), u(ops[1]), u(ops[2]), u(ops[3]), u(ops[4]), u(ops[5]), u(ops[6]), u(bad), u(seen),
                u(hidden), u(levelChanges), u(noose), u(scanner), u(speeding), u(marked), u(crimeCleared), u(statCalls),
                u(refreshes), u(crimes), u(crimeEvents), u(witnessReports), u(delayed), u(freed), u(relations), u(evaded), u(decayReset));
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
    *G(exe, 0x29cb211) = 0;

    Rng r(20261001);
    uint64_t checks = 0, bad = 0, early = 0, radiusUsed = 0, heli = 0, decayed = 0, clampHi = 0, clampLo = 0;
    for (uint64_t i = 0; i < cases; i++) {
        WantedTuning t{};
        for (int l = 0; l < 6; l++) {
            t.spRadius[l] = pick(r, -50, 900, {0.0f, 145.0f, 850.0f});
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
        put(exe, 0x4717060, t.heliRadiusScale);
        *G(exe, 0x471603e) = in.useRadius;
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

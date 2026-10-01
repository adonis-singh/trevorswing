// Differential test of the engine's driving controls (engine/src/traffic/goto_point.cpp) against GTA5_Enhanced's
// own code, mapped from the runtime dump and called in-process (tests/math/pe.h), with the CRT imports bound to
// the GTA prefix's Wine ucrtbase.dll (atan2f). Fake CVehicle / task / ped objects are filled with random bytes,
// then every field the port models is set from the port's structs; after the call the exe's objects are read
// back and compared with the port, and every byte the port does not model must be unchanged.
//   CalculateControls 0xfabbd0, HumaniseControls 0xfac350, GoToPointStep 0xf79a40 (batch item: task, vehicle, dt).
//   SwitchEngineOn 0xe0b060 is replaced by a stub that counts calls and checks (false, true, false).
//   tse_drive_oracle <GTA5_Enhanced.dump.exe> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "../../tests/math/pe.h"
#include "tse/cache.h"
#include "tse/traffic.h"

using namespace tse;
using namespace tse::traffic;

namespace {

#define MS __attribute__((ms_abi))
using CalcFn = void(MS*)(void* task, void* veh, Controls* c, float a, float cs);
using HumFn = void(MS*)(void* veh, Controls* c, bool humanise, bool slow, float dt, float cs);
using StepFn = void(MS*)(void* item);

const char* UCRT = "/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll";

thread_local uint8_t t_thread_data[4096];
MS uint64_t stub_zero() { return 0; }
MS void stub_void() {}
MS void* stub_tlsget(uint32_t) { return t_thread_data; }

int g_engineOn = 0;
bool g_engineArgsOk = true;
MS void stub_engine_on(void*, char a, char b, char c) {
    g_engineOn++;
    g_engineArgsOk &= a == 0 && b == 1 && c == 0;
}
MS int sub_type(void* self) { return *reinterpret_cast<int*>(static_cast<uint8_t*>(self) + 8); }
void* g_subVtable[4] = {nullptr, nullptr, reinterpret_cast<void*>(&sub_type), nullptr};

alignas(16) uint8_t g_teb[0x2000];

void patchJump(uint64_t at, const void* target) {
    uint8_t* p = reinterpret_cast<uint8_t*>(at);
    p[0] = 0x48, p[1] = 0xb8;
    std::memcpy(p + 2, &target, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

template <class T>
void put(uint8_t* b, uint32_t off, T v) {
    std::memcpy(b + off, &v, sizeof v);
}
template <class T>
T get(const uint8_t* b, uint32_t off) {
    T v;
    std::memcpy(&v, b + off, sizeof v);
    return v;
}
uint32_t bits(float f) { return get<uint32_t>(reinterpret_cast<const uint8_t*>(&f), 0); }

struct Rng {
    std::mt19937_64 g;
    explicit Rng(uint64_t s) : g(s) {}
    uint64_t u64() { return g(); }
    uint32_t u32() { return (uint32_t)g(); }
    int range(int lo, int hi) { return lo + (int)(g() % (uint64_t)(hi - lo + 1)); }
    bool chance(int pct) { return (int)(g() % 100) < pct; }
    float uni(float lo, float hi) { return lo + (hi - lo) * (float)((g() >> 40) * (1.0 / (1ull << 24))); }
    // Mostly ordinary values, with thresholds the code compares against and their neighbours.
    float val(float lo, float hi, std::initializer_list<float> edges) {
        int k = range(0, 9);
        if (k < 6) return uni(lo, hi);
        if (k < 8 && edges.size()) {
            float e = edges.begin()[range(0, (int)edges.size() - 1)];
            int step = range(-2, 2);
            if (chance(50)) e = -e;
            for (; step > 0; --step) e = std::nextafter(e, INFINITY);
            for (; step < 0; ++step) e = std::nextafter(e, -INFINITY);
            return e;
        }
        if (k == 8) return 0.0f;
        return uni(lo * 10, hi * 10);
    }
    void fill(uint8_t* b, size_t n) {
        for (size_t i = 0; i < n; i += 8) {
            uint64_t r = g();
            std::memcpy(b + i, &r, std::min<size_t>(8, n - i));
        }
    }
};

struct Count {
    const char* name;
    uint64_t checks = 0, mismatches = 0;
};

// The exe-side objects for one case.
struct Fake {
    static constexpr size_t kVeh = 0x2000, kMat = 0x40, kIntel = 0x1000, kEnt = 0x1000, kHand = 0x200, kSub = 0x40,
                            kWheel = 0x210, kPed = 0x1600, kPedIntel = 0xc00, kPedModel = 0x200, kTask = 0x110;
    uint8_t *veh, *mat, *intel, *ent, *hand, *sub[3], *wheel[10], *wheelPtrs, *ped, *pedIntel, *pedModel, *task;
    uint8_t* personality;
    alignas(16) uint8_t item[0x20];
    std::vector<std::pair<uint8_t*, size_t>> all;

    uint8_t* alloc(size_t n) {
        uint8_t* p = static_cast<uint8_t*>(std::aligned_alloc(64, n));
        all.push_back({p, n});
        return p;
    }
    Fake() {
        veh = alloc(kVeh), mat = alloc(kMat), intel = alloc(kIntel), ent = alloc(kEnt), hand = alloc(kHand);
        for (auto& s : sub) s = alloc(kSub);
        for (auto& w : wheel) w = alloc(kWheel);
        wheelPtrs = alloc(0x80), ped = alloc(kPed), pedIntel = alloc(kPedIntel), pedModel = alloc(kPedModel);
        task = alloc(kTask);
        personality = alloc(0xb8 * 64);
    }
};

// Random port-side state; the fake objects get the same values.
struct Case {
    Vehicle v{};
    Driver d{};
    GoToPoint t{};
    Frame f{};
    int16_t personality;
};

void makeCase(Rng& r, Case& c, Fake& x) {
    for (auto& [p, n] : x.all) r.fill(p, n);
    Vehicle& v = c.v;
    auto v4 = [&](float lo, float hi, std::initializer_list<float> e) {
        return V4{r.val(lo, hi, e), r.val(lo, hi, e), r.val(lo, hi, e), r.val(lo, hi, e)};
    };
    // Unit-ish orientation, with occasional arbitrary vectors.
    auto dir = [&]() {
        if (r.chance(15)) return v4(-1, 1, {0.0f, 1.0f});
        float h = r.uni(-3.2f, 3.2f), p = r.chance(30) ? 0.0f : r.uni(-0.4f, 0.4f);
        return V4{std::cos(h) * std::cos(p), std::sin(h) * std::cos(p), std::sin(p), r.chance(80) ? 0.0f : r.uni(-1, 1)};
    };
    v.right = dir(), v.forward = dir(), v.aiForward = dir();
    if (r.chance(10)) v.aiForward.x = 0.0f, v.aiForward.y = r.chance(50) ? 0.0f : -0.0f;
    v.aiPosition = V4{r.uni(-4000, 4000), r.uni(-4000, 4000), r.uni(-50, 300), r.uni(-1, 1)};
    v.velocity = v4(-40, 40, {0.0f, 2.0f, 10.0f, 0.05f, 0.5f, 8.0f});
    if (r.chance(70)) v.velocity.w = std::sqrt(v.velocity.x * v.velocity.x + v.velocity.y * v.velocity.y);
    if (r.chance(20)) v.velocity.w = r.val(0, 50, {0.1f, 10.0f, 42.0f});
    const int32_t types[] = {0, 1, 0xd, 3, 8, 9};
    v.type = types[r.range(0, 5)];
    v.flagsC18 = r.u32();
    v.flags979 = (uint8_t)r.u32();
    v.seed = (uint16_t)(r.chance(10) ? 0 : r.u32());
    v.f13a0 = r.val(0, 3, {1.0f});
    v.wheelCount = r.chance(5) ? r.range(-2, 0) : r.range(0, 10);
    for (auto& w : v.wheels) w = Wheel{r.chance(70), r.val(0, 3, {0.95f, 2.5f})};
    v.intel8c0Speed = r.val(0, 60, {42.0f, 0.0f});
    v.abilityOverride = r.chance(50) ? r.uni(0, 1) : r.val(-1, 1, {0.0f});
    v.intel9ac = (uint8_t)r.range(0, 8);
    for (auto& g : v.leanGain) g = r.uni(-2, 2);
    for (auto& s : v.leanState) s = r.uni(-10, 10);
    v.steer = r.val(-1, 1, {0.7f, 0.1f});
    v.throttle = r.val(-1, 1, {0.0f, 1.0f});
    v.brake = r.val(0, 1, {0.0f, 1.0f});
    v.handbrake = (uint8_t)r.range(0, 1);
    v.handbrakeTime = r.u32();
    v.bikeThrottle = r.uni(-1, 1), v.bikeLean = r.uni(-5, 5), v.bike1f8c = r.u32();
    c.f = Frame{r.chance(80) ? 1.0f / 30 : r.uni(0, 0.1f), r.chance(80) ? 1.0f / 60 : r.uni(0.001f, 0.1f), r.u32()};

    uint8_t* V = x.veh;
    put(V, 0x60, v.right), put(V, 0x70, v.forward), put(V, 0xb60, v.velocity);
    put(V, 0x180, x.mat), put(x.mat, 0x10, v.aiForward), put(x.mat, 0x30, v.aiPosition);
    put(V, 0xc28, v.type), put(V, 0xc18, v.flagsC18), put(V, 0x979, v.flags979), put(V, 0xdc, v.seed);
    put(V, 0x13a0, v.f13a0);
    put(V, 0xc30, x.wheelPtrs), put(V, 0xc38, v.wheelCount);
    for (int i = 0; i < 10; ++i) {
        put(x.wheelPtrs, i * 8, x.wheel[i]);
        uint8_t b = get<uint8_t>(x.wheel[i], 0x200);
        put<uint8_t>(x.wheel[i], 0x200, (uint8_t)((b & 0xfe) | v.wheels[i].touching));
        put(x.wheel[i], 0x1b8, v.wheels[i].f1b8);
    }
    // Sub-handling list: up to 3 entries (some null); the first of type 8 decides.
    put(V, 0x960, x.hand);
    uint16_t nsub = (uint16_t)r.range(0, 3);
    put(x.hand, 0x160, nsub);
    uint8_t* list = x.hand + 0x100;
    put(x.hand, 0x158, list);
    v.handlingType8Bit7 = false;
    bool found8 = false;
    for (int i = 0; i < nsub; ++i) {
        uint8_t* s = r.chance(15) ? nullptr : x.sub[i];
        put(list, i * 8, s);
        if (!s) continue;
        int type = r.chance(50) ? 8 : r.range(0, 12);
        put(s, 0, &g_subVtable[0]);
        put(s, 8, type);
        if (type == 8 && !found8) {
            found8 = true;
            v.handlingType8Bit7 = get<uint8_t>(s, 0x3e) & 0x80;
        }
    }
    // Driver seat.
    uint8_t seats = (uint8_t)r.range(0, 3);
    int8_t seat = (int8_t)(r.chance(15) ? -1 : r.range(0, 2));
    put(V, 0xca0, seats), put(V, 0xca1, seat);
    v.driver = nullptr;
    for (int i = 0; i < 16; ++i) put<uint8_t*>(V, 0xca8 + i * 8, r.chance(25) ? nullptr : x.ped);
    if ((uint8_t)seat < seats && get<uint8_t*>(V, 0xca8 + seat * 8)) v.driver = &c.d;
    Driver& d = c.d;
    d.flags14c8 = r.u32() & ~(r.chance(50) ? 0x8040000u : 0u);
    d.abilityOverride = r.chance(50) ? r.uni(0, 1) : -1.0f;
    c.personality = (int16_t)r.range(0, 63);
    d.abilityMin = (uint8_t)r.u32(), d.abilityMax = (uint8_t)r.u32();
    if (r.chance(70)) {
        d.abilityMin = (uint8_t)r.range(0, 10);
        d.abilityMax = (uint8_t)r.range(d.abilityMin, 10);
    }
    d.seed = (uint16_t)r.u32();
    put(x.ped, 0x14c8, d.flags14c8), put(x.ped, 0x10a0, x.pedIntel), put(x.pedIntel, 0xb58, d.abilityOverride);
    put(x.ped, 0x20, x.pedModel), put(x.pedModel, 0x14a, c.personality), put(x.ped, 0xdc, d.seed);
    put<uint8_t>(x.personality, c.personality * 0xb8 + 0x7a, d.abilityMin);
    put<uint8_t>(x.personality, c.personality * 0xb8 + 0x7b, d.abilityMax);
    // Intelligence.
    put(V, 0xc10, x.intel);
    put(x.intel, 0x8c0, x.ent), put(x.ent, 0xb6c, v.intel8c0Speed);
    v.humanise = get<uint8_t>(x.intel, 0x7b7) & 2;
    put(x.intel, 0x970, v.abilityOverride), put(x.intel, 0x9ac, v.intel9ac);
    for (int i = 0; i < 3; ++i) put(x.intel, 0x9fc + i * 4, v.leanGain[i]);
    for (int i = 0; i < 4; ++i) put(x.intel, 0xa08 + i * 4, v.leanState[i]);
    // Controls.
    put(V, 0x9dc, v.steer), put(V, 0x9e4, v.throttle), put(V, 0x9e8, v.brake), put(V, 0x9ec, v.handbrake);
    put(V, 0x9f0, v.handbrakeTime), put(V, 0x1f84, v.bikeThrottle), put(V, 0x1f78, v.bikeLean);
    put(V, 0x1f8c, v.bike1f8c);
    // Task.
    GoToPoint& t = c.t;
    t.targetX = v.aiPosition.x + r.val(-200, 200, {0.0f}), t.targetY = v.aiPosition.y + r.val(-200, 200, {0.0f});
    t.flags = r.u32();
    t.cruiseSpeed = r.val(-30, 40, {0.05f, 1.0f, 0.0f, 2.0f});
    t.controls = Controls{r.val(-1, 1, {0.7f}), r.uni(-1, 1), r.uni(-1, 1), r.uni(0, 1), (uint8_t)r.range(0, 1),
                          (uint8_t)r.u32(), (uint8_t)r.u32(), (uint8_t)r.u32()};
    t.traction = r.uni(0, 1);
    t.sharpTurnHandbrake = r.chance(50);
    uint8_t* T = x.task;
    put(T, 0xa0, t.targetX), put(T, 0xa4, t.targetY), put(T, 0xb4, t.flags), put(T, 0xbc, t.cruiseSpeed);
    put(T, 0xd0, t.controls), put(T, 0x100, t.traction), put<uint8_t>(T, 0x104, t.sharpTurnHandbrake);
}

// Byte ranges the port writes, per object.
struct Written {
    uint8_t* base;
    std::vector<std::pair<uint32_t, uint32_t>> ranges;  // [off, off+len)
};

int main_(int argc, char** argv) {
    if (argc < 2) fatal("usage: tse_drive_oracle <GTA5_Enhanced.dump.exe> [cases]");
    const uint64_t cases = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 200000;
    std::string home = getenv("HOME");
    pe::Image ucrt = pe::map(home + UCRT);
    pe::bind_imports(ucrt, [](const std::string&, const std::string& n) -> uint64_t {
        if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
            return (uint64_t)&stub_zero;
        if (n == "SetLastError") return (uint64_t)&stub_void;
        if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
        return 0;
    });
    for (uint8_t* q = (uint8_t*)ucrt.base; q + 8 < (uint8_t*)(ucrt.base + ucrt.size); ++q)
        if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
    pe::Image exe = pe::map(argv[1]);
    pe::bind_imports(exe, [&](const std::string& dll, const std::string& n) -> uint64_t {
        if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
            auto it = ucrt.exports.find(n);
            return it == ucrt.exports.end() ? 0 : it->second;
        }
        return 0;
    });
    uint64_t self = (uint64_t)g_teb;
    std::memcpy(g_teb + 0x30, &self, 8);
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) fatal("arch_prctl");
    patchJump(exe.va(0xe0b060), (const void*)&stub_engine_on);

    auto calc = reinterpret_cast<CalcFn>(exe.va(0xfabbd0));
    auto hum = reinterpret_cast<HumFn>(exe.va(0xfac350));
    auto step = reinterpret_cast<StepFn>(exe.va(0xf79a40));
    uint8_t* gTimer = reinterpret_cast<uint8_t*>(exe.va(0x2e97268));
    uint8_t* gStep = reinterpret_cast<uint8_t*>(exe.va(0x2e97274));
    uint8_t* gPersonality = reinterpret_cast<uint8_t*>(exe.va(0x471d3d8));

    Fake x;
    put(gPersonality, 0, x.personality);
    Rng r(777);
    Count cCalc{"calculate_controls"}, cHum{"humanise_controls"}, cStep{"goto_point_step"}, cUnmodeled{"unmodeled_bytes"},
        cEngine{"engine_on_calls"};
    std::vector<std::vector<uint8_t>> before;
    uint64_t sharpTurns = 0, bikes = 0, humanised = 0, drift = 0;

    for (uint64_t i = 0; i < cases; ++i) {
        Case c;
        makeCase(r, c, x);
        put(gTimer, 0, c.f.gameTimer), put(gStep, 0, c.f.timeStep);
        before.clear();
        for (auto& [p, n] : x.all) before.emplace_back(p, p + n);
        const int kind = (int)(i % 3);
        Vehicle pv = c.v;
        GoToPoint pt = c.t;
        Controls pc = c.t.controls;
        std::vector<Written> written;
        bool eq = true;
        g_engineOn = 0;
        g_engineArgsOk = true;
        if (kind == 0) {
            float a = r.val(-3.2f, 3.2f, {0.7f, 0.43633232f, 0.05f});
            float cs = r.val(-30, 40, {0.05f, 1.0f, 0.0f, 2.0f});
            Controls ec = pc;
            calc(x.task, x.veh, &ec, a, cs);
            CalculateControls(pt, pv, pc, a, cs);
            eq = std::memcmp(&ec, &pc, sizeof ec) == 0 && bits(get<float>(x.task, 0x100)) == bits(pt.traction) &&
                 bits(get<float>(x.veh, 0x13a0)) == bits(pv.f13a0);
            written = {{x.task, {{0x100, 4}}}, {x.veh, {{0x13a0, 4}}}};
            cCalc.checks++;
            if (!eq && ++cCalc.mismatches <= 5)
                std::printf("calc mismatch case %llu a=%a cs=%a: exe {%a %a %a %a %d} port {%a %a %a %a %d}\n",
                            (unsigned long long)i, a, cs, ec.steer, ec.f4, ec.throttle, ec.brake, ec.handbrake,
                            pc.steer, pc.f4, pc.throttle, pc.brake, pc.handbrake);
        } else {
            uint8_t* V = x.veh;
            Controls ec = pc;
            if (kind == 1) {
                bool h = r.chance(60), slow = r.chance(40);
                float dt = c.f.batchDt, cs = r.val(-30, 40, {0.05f, 0.0f});
                hum(x.veh, &ec, h, slow, dt, cs);
                HumaniseControls(pv, pc, h, slow, dt, cs, c.f.gameTimer);
                eq = std::memcmp(&ec, &pc, sizeof ec) == 0;
                humanised += h;
            } else {
                put(x.item, 0, x.task), put(x.item, 8, x.veh), put(x.item, 0x10, c.f.batchDt);
                step(x.item);
                GoToPointStep(pt, pv, c.f);
                eq = std::memcmp(x.task + 0xd0, &pt.controls, sizeof pt.controls) == 0 &&
                     bits(get<float>(x.task, 0x100)) == bits(pt.traction) &&
                     get<uint8_t>(V, 0x979) == pv.flags979 && bits(get<float>(V, 0x13a0)) == bits(pv.f13a0);
                for (int k = 0; k < 4; ++k)
                    eq &= bits(get<float>(x.intel, 0xa08 + k * 4)) == bits(pv.leanState[k]);
                eq &= bits(get<float>(V, 0x1f84)) == bits(pv.bikeThrottle) &&
                      bits(get<float>(V, 0x1f78)) == bits(pv.bikeLean) && get<uint32_t>(V, 0x1f8c) == pv.bike1f8c;
                written = {{x.task, {{0xd0, 0x14}, {0x100, 4}}}, {x.intel, {{0xa08, 0x10}}}};
                written.push_back({V, {{0x979, 1}, {0x13a0, 4}, {0x1f78, 4}, {0x1f84, 4}, {0x1f8c, 4}}});
                sharpTurns += (pv.flags979 & 1) != 0;
                bikes += pv.type == 1;
                drift += pv.driver && (pv.driver->flags14c8 & 0x8040000) && !(c.v.flags979 & 1);
            }
            eq &= bits(get<float>(V, 0x9dc)) == bits(pv.steer) && bits(get<float>(V, 0x9e4)) == bits(pv.throttle) &&
                  bits(get<float>(V, 0x9e8)) == bits(pv.brake) && get<uint8_t>(V, 0x9ec) == pv.handbrake &&
                  get<uint32_t>(V, 0x9f0) == pv.handbrakeTime;
            written.push_back({V, {{0x9dc, 4}, {0x9e4, 8}, {0x9ec, 1}, {0x9f0, 4}}});
            cEngine.checks++;
            if (g_engineOn != 1 || !g_engineArgsOk) cEngine.mismatches++;
            Count& cc = kind == 1 ? cHum : cStep;
            cc.checks++;
            if (!eq && ++cc.mismatches <= 5) {
                std::printf("%s mismatch case %llu type %d driver %d flags %08x cs %a\n", cc.name,
                            (unsigned long long)i, pv.type, pv.driver != nullptr, c.t.flags, c.t.cruiseSpeed);
                std::printf("  exe  steer %a thr %a brake %a hb %d | ctl %a %a %a %a\n", get<float>(V, 0x9dc),
                            get<float>(V, 0x9e4), get<float>(V, 0x9e8), get<uint8_t>(V, 0x9ec),
                            get<float>(x.task, 0xd0), get<float>(x.task, 0xd4), get<float>(x.task, 0xd8),
                            get<float>(x.task, 0xdc));
                std::printf("  port steer %a thr %a brake %a hb %d | ctl %a %a %a %a\n", pv.steer, pv.throttle,
                            pv.brake, pv.handbrake, pt.controls.steer, pt.controls.f4, pt.controls.throttle,
                            pt.controls.brake);
            }
        }
        // Every byte outside the modelled outputs must be unchanged.
        cUnmodeled.checks++;
        bool clean = true;
        for (size_t k = 0; k < x.all.size(); ++k) {
            auto [p, n] = x.all[k];
            for (size_t o = 0; o < n; ++o) {
                if (p[o] == before[k][o]) continue;
                bool ok = false;
                for (auto& w : written)
                    if (w.base == p)
                        for (auto& [off, len] : w.ranges) ok |= o >= off && o < off + len;
                if (!ok) {
                    if (clean && cUnmodeled.mismatches < 5)
                        std::printf("unmodeled write: object %zu offset %#zx (case %llu kind %d)\n", k, o,
                                    (unsigned long long)i, kind);
                    clean = false;
                }
            }
        }
        if (!clean) cUnmodeled.mismatches++;
    }
    std::printf("goto_point_step: %llu sharp-turn handbrakes, %llu bikes, %llu drift corrections\n",
                (unsigned long long)sharpTurns, (unsigned long long)bikes, (unsigned long long)drift);
    bool fail = false;
    for (Count* k : {&cCalc, &cHum, &cStep, &cEngine, &cUnmodeled}) {
        std::printf("%s %llu checks %llu mismatches\n", k->name, (unsigned long long)k->checks,
                    (unsigned long long)k->mismatches);
        fail |= k->mismatches != 0;
    }
    return fail ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) { return main_(argc, argv); }

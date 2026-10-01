// Differential test of the translated cruise-task functions (engine/src/traffic/lifted.cpp) against GTA5_Enhanced's
// own code, mapped from the runtime dump and called in-process (tests/math/pe.h). Every object both sides read
// (vehicle image, intelligence, task tree, model info, handling, follow-route helper) lives in one arena. The arena
// is saved, the exe runs, the result is kept, the arena is restored and the translation runs; the two arenas must
// be equal byte for byte. The exe's globals are the engine's (InitGlobals) copied into the dump.
//   0x1621d30 follow-route build, on node lists from the engine's route search (wander).
//   CTaskVehicleCruiseNew state 0: OnEnter 0xf87830, then OnUpdate 0xf87c30 while the state stays 0, both with the
//   route search translated, on the same world as tse_route_oracle: rand import bound to an LCG, MWC 0x286ad30,
//   camera frame / viewport test fakes, no player, empty vehicle pool.
//   The path server probe (0x16195e0 / 0x1619530 / 0x1618860) is one fake for both sides, with a call log.
//   State 2 OnEnter 0xf87fb0 on the tasks state 0 left in state 2: target speed, the goto-with-avoidance subtask.
//   Regd references are plain pointers on both sides (0x33e90 / 0x8ba40 / 0x33580 stubbed in the exe), the task
//   pool 0x1392b0 allocates from the arena, the replaced subtask's deleting destructor 0xfddad0 goes to the log.
//   State 2 OnUpdate 0xf881d0 for 1-4 frames on the tasks OnEnter left in state 2; tunables random per case.
//   tse_cruise_oracle <paths.tsc> <GTA5_Enhanced.dump.exe> [cases]
#include <asm/prctl.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <climits>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "../../tests/math/pe.h"
#include "tse/route_search.h"
#include "tse/traffic.h"

using namespace tse;
using namespace tse::paths;

namespace {

#define MS __attribute__((ms_abi))
using BuildFn = void(MS*)(void* helper, void* vehicle, const void* nodeList, uint64_t p4, void* laneChange,
                          uint64_t p6);

const char* UCRT = "/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll";

thread_local uint8_t t_thread_data[4096];
MS uint64_t stub_zero() { return 0; }
MS void stub_void() {}
MS void* stub_tlsget(uint32_t) { return t_thread_data; }
MS void* ms_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MS void* ms_memcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }

uint32_t g_exeRand = 1;
MS int exe_rand() {
    g_exeRand = g_exeRand * 214013u + 2531011u;
    return int(g_exeRand >> 16 & 0x7fff);
}
int32_t g_cam1c = 0;
MS void stub_camera(uint8_t* frame, int) { std::memcpy(frame + 0x1c, &g_cam1c, 4); }
uint32_t g_visSalt = 0;
bool visible(const float p[3]) {
    uint32_t h = g_visSalt;
    for (int k = 0; k < 3; k++) {
        uint32_t b;
        std::memcpy(&b, p + k, 4);
        h = (h ^ b) * 0x9e3779b1u;
    }
    return (h >> 29) & 1;
}
uint64_t g_exeVisCalls = 0;
MS uint8_t stub_visible(const float* p, float) { return g_exeVisCalls++, visible(p); }
uint64_t g_portVisCalls = 0;
uint64_t portVisible(uint64_t p, float) { return g_portVisCalls++, visible(reinterpret_cast<const float*>(p)); }
void portCamera(uint64_t frame, uint64_t) { std::memcpy(reinterpret_cast<uint8_t*>(frame) + 0x1c, &g_cam1c, 4); }
MS void* stub_alloc(uint64_t, uint64_t) { fatal("cruise oracle: the exe allocated"); }

// One fake path server for both sides: a request is accepted when a hash of its arguments (positions without w,
// which the callers leave uninitialised) says so; polls report "pending". The log hashes every call.
uint64_t g_probeLog = 0, g_probeCalls = 0;
void logProbe(uint64_t a, uint64_t b) { g_probeLog = (g_probeLog ^ a) * 0x100000001b3ull ^ b, g_probeCalls++; }
uint64_t fakeProbeStart(uint64_t probe, uint64_t from, uint64_t to, float radius, uint64_t p5, uint64_t p6,
                        uint64_t p7, uint64_t p8, uint64_t p9, uint64_t p10) {
    uint32_t r;
    std::memcpy(&r, &radius, 4);
    uint64_t h = 0;
    auto u32at = [](uint64_t a) { return uint64_t(*reinterpret_cast<const uint32_t*>(a)); };
    for (uint64_t v : {u32at(from), u32at(from + 4), u32at(from + 8), u32at(to), u32at(to + 4), u32at(to + 8),
                       uint64_t(r), p5 & 0xff, p6 & 0xff, p7 & 0xff, p8 & 0xffffffff, p9, p10 & 0xffffffff})
        h = (h ^ v) * 0x100000001b3ull;
    logProbe(1, h);
    bool ok = h >> 63;
    *reinterpret_cast<uint8_t*>(probe) = ok;
    *reinterpret_cast<uint32_t*>(probe + 4) = ok ? 7 : 0;
    return ok;
}
uint64_t fakeProbePoll(uint64_t probe, uint64_t status, uint64_t, uint64_t out2, uint64_t p5, uint64_t p6) {
    logProbe(2, *reinterpret_cast<uint32_t*>(probe + 4) ^ p5 << 32 ^ p6);
    *reinterpret_cast<uint8_t*>(out2) = 0;
    *reinterpret_cast<int32_t*>(status) = 0;
    return 0;
}
void fakeProbeCancel(uint64_t probe) {
    logProbe(3, *reinterpret_cast<uint32_t*>(probe + 4));
    *reinterpret_cast<uint8_t*>(probe) = 0;
    *reinterpret_cast<uint32_t*>(probe + 4) = 0;
}
MS uint64_t exe_probeStart(uint64_t probe, uint64_t from, uint64_t to, float radius, uint64_t p5, uint64_t p6,
                           uint64_t p7, uint64_t p8, uint64_t p9, uint64_t p10) {
    return fakeProbeStart(probe, from, to, radius, p5, p6, p7, p8, p9, p10);
}
MS uint64_t exe_probePoll(uint64_t probe, uint64_t status, uint64_t o1, uint64_t o2, uint64_t p5, uint64_t p6) {
    return fakeProbePoll(probe, status, o1, o2, p5, p6);
}
MS void exe_probeCancel(uint64_t probe) { fakeProbeCancel(probe); }
uint64_t fakeNavmeshLoaded(uint64_t pos, uint64_t b) {
    uint64_t h = std::bit_cast<uint64_t>(*(const double*)pos) * 0x9e3779b97f4a7c15ull ^ (b & 0xff);
    logProbe(4, h);
    return (h >> 60) != 0;
}
MS uint8_t exe_navmeshLoaded(uint64_t pos, uint64_t b) { return uint8_t(fakeNavmeshLoaded(pos, b)); }

void patchJump(uint64_t at, const void* target) {
    uint8_t* p = reinterpret_cast<uint8_t*>(at);
    p[0] = 0x48, p[1] = 0xb8;
    std::memcpy(p + 2, &target, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x1000];
void* g_tlsArray[64];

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

constexpr size_t kArena = 1 << 20;
alignas(16) uint8_t g_arena[kArena], g_saved[kArena], g_exeOut[kArena];
size_t g_used = 0;
uint8_t* alloc(size_t n) {
    uint8_t* p = g_arena + g_used;
    g_used = (g_used + n + 15) & ~size_t(15);
    if (g_used > kArena) fatal("cruise oracle: arena full");
    return p;
}

uint64_t taskAlloc(uint64_t size) { return uint64_t(alloc(size)); }
void taskDelete(uint64_t task) { logProbe(5, task); }
MS void exe_refSet(uint64_t slot, uint64_t e) { std::memcpy((void*)slot, &e, 8); }
MS uint64_t exe_refCopy(uint64_t d, uint64_t s) {
    std::memcpy((void*)d, (const void*)s, 2), std::memcpy((void*)(d + 8), (const void*)(s + 8), 8);
    return d;
}
MS void exe_refUnregister(uint64_t, uint64_t) {}
MS uint64_t exe_poolAlloc(uint64_t, uint64_t size, uint64_t) { return taskAlloc(size); }
MS void exe_deleteTask(uint64_t task, uint64_t) { taskDelete(task); }

const char* g_phase = "setup";
void onSegv(int, siginfo_t* si, void* ctx) {
    char buf[160];
    uint64_t rip = uint64_t(static_cast<ucontext_t*>(ctx)->uc_mcontext.gregs[REG_RIP]);
    int n = std::snprintf(buf, sizeof buf, "cruise oracle: SIGSEGV in %s at %p, rip %#llx\n", g_phase, si->si_addr,
                          (unsigned long long)rip);
    (void)!write(2, buf, n);
    _exit(3);
}

struct Count {
    const char* name;
    uint64_t checks = 0, mismatches = 0;
    bool check(bool eq) {
        checks++;
        if (!eq) mismatches++;
        return eq;
    }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_cruise_oracle <paths.tsc> <GTA5_Enhanced.dump.exe> [cases]");
    const uint64_t cases = argc > 3 ? std::strtoull(argv[3], nullptr, 0) : 100000;
    PathFind pf(argv[1]);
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
    pe::Image exe = pe::map(argv[2]);
    pe::bind_imports(exe, [&](const std::string& dll, const std::string& n) -> uint64_t {
        if (n == "memset") return (uint64_t)&ms_memset;
        if (n == "memcpy") return (uint64_t)&ms_memcpy;
        if (n == "rand") return (uint64_t)&exe_rand;
        if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
            auto it = ucrt.exports.find(n);
            return it == ucrt.exports.end() ? 0 : it->second;
        }
        return 0;
    });
    auto at = [&](uint64_t rva) { return reinterpret_cast<uint8_t*>(exe.va(rva)); };

    uint32_t tlsIndex;
    std::memcpy(&tlsIndex, at(0x2e97518), 4);
    if (tlsIndex >= 64) fatal("cruise oracle: tls index " + std::to_string(tlsIndex));
    g_tlsArray[tlsIndex] = g_tls;
    put<int32_t>(g_tls, 0x634, INT_MAX);
    uint64_t self = (uint64_t)g_teb;
    std::memcpy(g_teb + 0x30, &self, 8);
    void* arr = g_tlsArray;
    std::memcpy(g_teb + 0x58, &arr, 8);
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) fatal("arch_prctl");
    struct sigaction sa{};
    sa.sa_sigaction = onSegv;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, nullptr);

    traffic::InitGlobals(pf);
    struct Global {
        uint32_t rva;
        uint8_t* engine;
        size_t size;
    };
    const Global globals[] = {
        {0x4426e10, traffic::gd4426e10, sizeof traffic::gd4426e10},
        {0x43e18e0, traffic::gd43e18e0, sizeof traffic::gd43e18e0},
        {0x43dfe90, traffic::gd43dfe90, 0x10},
        {0x43e10b0, traffic::gd43e10b0, 1},
        {0x2a7dd30, traffic::gd2a7dd30, 4},
        {0x481dc74, traffic::gd481dc00 + 0x74, 4},
        {0x481dd30, traffic::gd481dc00 + 0x130, 16},
        {0x481dd80, traffic::gd481dc00 + 0x180, 12},
        {0x481dee0, traffic::gd481dc00 + 0x2e0, 0x18},
        {0x2e97268, traffic::gd2e97260 + 8, 8},
        {0x44c14e0, traffic::gd44c14e0, 0xc0},
        {0x2e1db70, traffic::gd2e1db70, 4},
        {0x3e31acc, traffic::gd3e31ac0 + 0xc, 4},
        {0x4a18178, traffic::gd4a18170 + 8, 4},
        {0x4a18220, traffic::gd4a18170 + 0xb0, 4},
        {0x44357c0, traffic::gd44357c0, 0x1b84},
        {0x44c1fc0, traffic::gd44c1fc0, 4},
        {0x47a0694, traffic::gd47a0690 + 4, 8},
        {0x47b4180, traffic::gd47b4130 + 0x50, 0x14},
        {0x481dd50, traffic::gd481dc00 + 0x150, 16},
        {0x481dd60, traffic::gd481dc00 + 0x160, 12},
        {0x29250c4, traffic::gd29250c0 + 4, 4},
        {0x42f3954, traffic::gd42f3950 + 4, 4},
        {0x42e40a0, traffic::gd42e40a0, 1},
        {0x43de12c, traffic::gd43de120 + 0xc, 4},
        {0x4437352, traffic::gd44357c0 + 0x1b92, 1},
        {0x435f760, traffic::gd435f760, 8},
        {0x4449d10, traffic::gd4449d10, 0x70},
        {0x47b4170, traffic::gd47b4130 + 0x40, 8},
        {0x47b4194, traffic::gd47b4130 + 0x64, 8},
        {0x47125b4, traffic::gd47125b0 + 4, 8},
        {0x4437470, traffic::gd4437470, 1},
        {0x47169e8, traffic::gd47169e0 + 8, 0xa},
        {0x472daa0, traffic::gd472daa0, 1},
        {0x28d2d68, traffic::gd28d2d60 + 8, 1},
        {0x43ddb00, traffic::gd43ddb00, 4},
        {0x43ddf10, traffic::gd43ddf10, 4},
        {0x47b4150, traffic::gd47b4130 + 0x20, 0x20},
        {0x4712880, traffic::gd47125b0 + 0x2d0, 8},
    };
    for (const Global& g : globals) std::memcpy(at(g.rva), g.engine, g.size);
    patchJump(exe.va(0xd6ba20), (const void*)&stub_camera);
    patchJump(exe.va(0x160e10), (const void*)&stub_visible);
    patchJump(exe.va(0xf4dd70), (const void*)&stub_void);  // path region streaming request
    patchJump(exe.va(0x15a7c0), (const void*)&stub_alloc);
    patchJump(exe.va(0x16195e0), (const void*)&exe_probeStart);
    patchJump(exe.va(0x1619530), (const void*)&exe_probePoll);
    patchJump(exe.va(0x1618860), (const void*)&exe_probeCancel);
    patchJump(exe.va(0x11320b0), (const void*)&exe_navmeshLoaded);
    patchJump(exe.va(0x33e90), (const void*)&exe_refSet);
    patchJump(exe.va(0x8ba40), (const void*)&exe_refCopy);
    patchJump(exe.va(0x33580), (const void*)&exe_refUnregister);
    patchJump(exe.va(0x1392b0), (const void*)&exe_poolAlloc);
    patchJump(exe.va(0xfddad0), (const void*)&exe_deleteTask);
    traffic::gAlloc = taskAlloc, traffic::gDeleteTask = taskDelete;
    traffic::gAllocAligned = [](uint64_t) -> uint64_t { fatal("cruise oracle: the translation allocated"); };
    traffic::gNavmeshLoaded = fakeNavmeshLoaded;
    traffic::gProbeStart = fakeProbeStart, traffic::gProbePoll = fakeProbePoll, traffic::gProbeCancel = fakeProbeCancel;
    alignas(16) static uint8_t playerInfo[0x100], pool[0x40], poolBits[8];
    uint8_t* playerInfoPtr = playerInfo;
    std::memcpy(at(0x434a958), &playerInfoPtr, 8);
    std::memcpy(traffic::gd434a950 + 8, &playerInfoPtr, 8);
    *at(0x29cb211) = 0;
    put<int32_t>(at(0x43ddf10), 0, 0);
    uint8_t* poolBitsPtr = poolBits;
    std::memcpy(pool + 0x38, &poolBitsPtr, 8);
    static uint8_t* poolHolder = pool;
    uint8_t* holderPtr = reinterpret_cast<uint8_t*>(&poolHolder);
    std::memcpy(at(0x435f240), &holderPtr, 8);
    std::memcpy(traffic::gd435f240, &holderPtr, 8);
    uint32_t portRand = 1;
    uint64_t* exeMwc = reinterpret_cast<uint64_t*>(at(0x286ad30));
    uint64_t portMwc = *exeMwc;
    uint64_t& portVisCalls = g_portVisCalls;
    traffic::gSphereVisible = portVisible, traffic::gCameraFrame = portCamera;
    traffic::gRouteWorld.crtRand = &portRand, traffic::gRouteWorld.mwc = &portMwc;
    auto fState0Enter = reinterpret_cast<uint32_t(MS*)(void*)>(exe.va(0xf87830));
    auto fState0Update = reinterpret_cast<uint32_t(MS*)(void*)>(exe.va(0xf87c30));
    auto fState2Enter = reinterpret_cast<uint32_t(MS*)(void*)>(exe.va(0xf87fb0));
    auto fState2Update = reinterpret_cast<uint32_t(MS*)(void*)>(exe.va(0xf881d0));
    auto build = reinterpret_cast<BuildFn>(exe.va(0x1621d30));

    std::vector<uint32_t> ids;
    for (uint32_t a = 0; a < 0x400; a++)
        if (pf.regions[a])
            for (uint32_t i = 0; i < pf.regions[a]->vehicleNodeCount; i++) ids.push_back(i << 16 | a);
    std::printf("cruise oracle: %zu vehicle nodes\n", ids.size());

    std::mt19937_64 rng(777);
    auto coin = [&](int pct) { return int(rng() % 100) < pct; };
    auto uni = [&](float lo, float hi) { return lo + (hi - lo) * float((rng() >> 40) * (1.0 / (1ull << 24))); };
    auto fill = [&](uint8_t* p, size_t n) {
        for (size_t k = 0; k < n; k++) p[k] = uint8_t(rng());
    };
    auto randFloats = [&](uint8_t* p, size_t n, float lo, float hi) {
        for (size_t k = 0; k + 4 <= n; k += 4) put<float>(p, uint32_t(k), uni(lo, hi));
    };

    uint32_t crtRand = 1;
    uint64_t mwc = 0x1234567;
    RecentJunctions rj;
    Count cBuild{"follow_route_build"}, cState0{"cruise_state0"}, cState2{"cruise_state2_enter"},
        cState2u{"cruise_state2_update"}, cGlobals{"globals"}, cRand{"rand_mwc_vis_probe"};
    uint64_t routes = 0, entriesTotal = 0, helperChanged = 0, intelChanged = 0, s0Done = 0, s0States[16] = {},
             s2Speed = 0, s2Zones = 0, s2Driver = 0, s2uFrames = 0, s2uStates[16] = {};
    uint32_t timer = 5000;

    struct Scene {
        uint8_t *veh, *intel, *cruise, *search, *laneChange;
        std::vector<uint8_t*> neighbours;
    };
    struct Veh {
        uint8_t *veh, *intel, *tm;
    };
    // Vehicle image (entity type 3) at pos heading dir: intelligence with an empty task tree, empty secondary task
    // tree and empty scanner lists, model info, handling with AI handling curves, wheels, a driver in 70%;
    // unmodelled bytes random.
    auto makeVehicle = [&](const float pos[4], const float dir[4], const float vel[4]) {
        Veh v;
        uint8_t* veh = v.veh = alloc(0x2000);
        uint8_t* intel = v.intel = alloc(0xc00);
        uint8_t* model = alloc(0x600);
        uint8_t* handling = alloc(0x400);
        uint8_t* matrix = alloc(0x40);
        uint8_t* tm = v.tm = alloc(0x100);
        uint8_t* aiHandling = alloc(0x40);
        uint8_t* curves = alloc(8 * 8);
        uint16_t curveCount = uint16_t(rng() % 9);
        float angle = 0;
        for (int k = 0; k < curveCount; k++) {
            uint8_t* c = alloc(0x10);
            fill(c, 0x10);
            angle += uni(0, 40);
            put<float>(c, 8, angle), put<float>(c, 0xc, uni(3, 60));
            put<uint64_t>(curves, 8 * k, (uint64_t)c);
        }
        fill(veh, 0x2000), fill(intel, 0xc00), fill(tm, 0x100), fill(model, 0x600);
        randFloats(model, 0x80, -4, 4);
        put<uint64_t>(model, 0x58, 0);  // no convertible roof
        randFloats(handling, 0x400, -4, 4);
        float m[16] = {dir[1], -dir[0], 0, 0, dir[0], dir[1], 0, 0, 0, 0, 1, 0, pos[0], pos[1], pos[2], 1};
        std::memcpy(matrix, m, sizeof m);
        std::memcpy(veh + 0x60, m, sizeof m);
        std::memcpy(veh + 0xb60, vel, 16);
        put<uint64_t>(veh, 0, 0x14263ee40);
        put<uint64_t>(veh, 0x20, (uint64_t)model);
        put<uint8_t>(veh, 0x28, 3);
        put<uint64_t>(veh, 0x30, 0);
        uint8_t* ext50 = alloc(0x80);
        randFloats(ext50, 0x80, -1, 1);
        uint8_t* ext50b = alloc(0x80);
        fill(ext50b, 0x80);
        put<uint64_t>(ext50b, 0, 0);  // attachment node: flags +0x5c, parent entity +0 (none)
        put<uint64_t>(ext50, 0x48, coin(50) ? 0 : (uint64_t)ext50b);
        put<uint64_t>(veh, 0x50, coin(50) ? 0 : (uint64_t)ext50);
        put<uint64_t>(veh, 0x180, (uint64_t)matrix);
        put<uint64_t>(veh, 0x960, (uint64_t)handling);
        put<uint64_t>(veh, 0x9c0, 0);
        put<uint64_t>(handling, 0x150, (uint64_t)aiHandling);
        int wheelCount = coin(90) ? 4 : int(rng() % 7);
        uint8_t* wheelPtrs = alloc(8 * 8);
        for (int k = 0; k < wheelCount; k++) {
            uint8_t* wh = alloc(0x300);
            randFloats(wh, 0x300, -2, 2);
            put<uint64_t>(wheelPtrs, 8 * k, (uint64_t)wh);
        }
        put<uint64_t>(veh, 0xc30, (uint64_t)wheelPtrs);
        put<int32_t>(veh, 0xc38, wheelCount);
        put<uint64_t>(aiHandling, 0x20, (uint64_t)curves);
        put<uint16_t>(aiHandling, 0x28, curveCount);
        put<uint64_t>(veh, 0xc10, (uint64_t)intel);
        put<int32_t>(veh, 0xc28, coin(90) ? 0 : int32_t(rng() % 16));
        put<int16_t>(veh, 0x13d4, -1);
        // driver (70%): ped image with intelligence (+0x10a0, driving ability +0xb58 < 0 = from the personality),
        // model (+0x20, personality index +0x14a; table [0x471d3d8], 0xb8 each)
        if (coin(70)) {
            uint8_t* ped = alloc(0x1200);
            uint8_t* pedIntel = alloc(0x1000);
            uint8_t* pedModel = alloc(0x200);
            fill(ped, 0x1200), fill(pedModel, 0x200);
            randFloats(pedIntel, 0x1000, -1, 1);
            put<uint64_t>(ped, 0x10a0, (uint64_t)pedIntel);
            // ped task tree (intelligence +0x378): empty, or a root task that is not 0x35
            uint8_t* pedTm = alloc(0x100);
            uint8_t* pedTask = alloc(0x100);
            fill(pedTask, 0x100);
            put<int16_t>(pedTask, 0x34, int16_t(0x36 + rng() % 100));
            put<int32_t>(pedTm, 0x10, coin(50) ? -1 : 0);
            put<uint64_t>(pedTm, 0x20, (uint64_t)pedTask);
            put<uint64_t>(pedIntel, 0x378, (uint64_t)pedTm);
            put<uint64_t>(ped, 0x20, (uint64_t)pedModel);
            put<int16_t>(pedModel, 0x14a, int16_t(rng() % 8));
            uint8_t seats = uint8_t(1 + rng() % 4), driverSeat = uint8_t(rng() % seats);
            put<uint8_t>(veh, 0xca0, seats);
            put<uint8_t>(veh, 0xca1, driverSeat);
            for (int k = 0; k < 16; k++) put<uint64_t>(veh, 0xca8 + 8 * k, 0);
            put<uint64_t>(veh, 0xca8 + 8 * driverSeat, (uint64_t)ped);
        } else {
            put<uint8_t>(veh, 0xca0, 0);
        }
        put<int32_t>(veh, 0x1370, 0);
        put<uint16_t>(veh, 0xc90, 0);
        put<uint64_t>(intel, 0x7c8, (uint64_t)tm);
        put<int32_t>(intel, 0x790, 0);
        for (uint32_t o : {0x8c0u, 0x8c8u, 0x8d0u, 0x8d8u, 0x8e0u, 0x8e8u}) put<uint64_t>(intel, o, 0);
        // secondary task tree +0x7d0 (empty), vehicle +0x2b0, scanner lists +0x20 (count +0xa0), +0xc8 (+0x148)
        uint8_t* tm2 = alloc(0x100);
        put<int32_t>(tm2, 0x10, -1);
        put<uint64_t>(intel, 0x7d0, (uint64_t)tm2);
        put<uint64_t>(intel, 0x2b0, 0);
        put<uint64_t>(intel, 0x8a0, 0);
        put<int32_t>(intel, 0xa0, 0);
        put<int32_t>(intel, 0x148, 0);
        for (uint32_t o = 0x20; o < 0x20 + 0x10 * 8; o += 8) put<uint64_t>(intel, o, 0);
        for (uint32_t o = 0xc8; o < 0xc8 + 0x10 * 8; o += 8) put<uint64_t>(intel, o, 0);
        put<int32_t>(tm, 0x10, -1);
        for (int k = 0; k < 8; k++) put<uint64_t>(tm, 0x20 + 8 * k, 0);
        return v;
    };
    // The vehicle at pos with a task tree cruise (0x2648950) -> 0x1cc -> 0x1cb and 0-3 neighbours within 25 m (in
    // its scanner list; empty task tree or a cruise task without a route).
    auto makeScene = [&](const float pos[4], const float dir[4], const float vel[4]) {
        g_used = 0;
        std::memset(g_arena, 0, kArena);
        Scene sc;
        uint8_t* personalities = alloc(8 * 0xb8);
        fill(personalities, 8 * 0xb8);
        put<uint64_t>(traffic::gd471d3d0, 8, (uint64_t)personalities);
        put<uint64_t>(at(0x471d3d8), 0, (uint64_t)personalities);
        Veh mv = makeVehicle(pos, dir, vel);
        uint8_t *veh = sc.veh = mv.veh, *intel = sc.intel = mv.intel, *tm = mv.tm;
        uint8_t* cruise = sc.cruise = alloc(0x5f0);
        uint8_t* sub = alloc(0x1b0);
        uint8_t* sub2 = alloc(0x110);
        sc.search = alloc(0x160);
        sc.laneChange = alloc(0x20);
        fill(cruise, 0x5f0), fill(sub, 0x1b0), fill(sub2, 0x110), fill(sc.laneChange, 0x20);
        put<int32_t>(tm, 0x10, int32_t(rng() % 4));
        put<uint64_t>(tm, 0x20 + 8 * *reinterpret_cast<int32_t*>(tm + 0x10), (uint64_t)cruise);
        put<uint64_t>(cruise, 0, 0x142648950);
        put<uint64_t>(cruise, 0x10, (uint64_t)veh);
        put<uint64_t>(cruise, 0x20, (uint64_t)sub);
        put<uint64_t>(cruise, 0x108, (uint64_t)sc.search);
        put<uint64_t>(sub, 0, 0x14264ae10);
        put<int16_t>(sub, 0x34, 0x1cc);
        put<uint8_t>(sub, 0x36, uint8_t(rng() % 6));
        put<float>(sub, 0xbc, coin(30) ? 0.0f : uni(-20, 30));
        put<uint64_t>(sub, 0x98, 0);
        for (int k = 0; k < 3; k++) put<float>(sub, 0xa0 + 4 * k, pos[k] + uni(-40, 40));
        put<uint64_t>(sub, 0x20, (uint64_t)sub2);
        put<uint64_t>(sub2, 0, 0x14264b0c0);
        put<int16_t>(sub2, 0x34, 0x1cb);
        put<uint64_t>(sub2, 0x20, 0);
        if (coin(50)) put<uint64_t>(sc.laneChange, 0, 0);
        int nn = int(rng() % 4);
        for (int k = 0; k < nn; k++) {
            float npos[4] = {pos[0] + uni(-25, 25), pos[1] + uni(-25, 25), pos[2] + uni(-1, 1), 0};
            float yaw = uni(-3.14159f, 3.14159f), speed = coin(30) ? 0 : uni(0, 15);
            float ndir[4] = {std::cos(yaw), std::sin(yaw), 0, 0}, nvel[4] = {ndir[0] * speed, ndir[1] * speed, 0, 0};
            Veh nv = makeVehicle(npos, ndir, nvel);
            if (coin(50)) {
                uint8_t* nc = alloc(0x5f0);
                fill(nc, 0x5f0);
                put<uint64_t>(nc, 0, 0x142648950);
                put<uint64_t>(nc, 0x10, (uint64_t)nv.veh);
                put<uint64_t>(nc, 0x20, 0);
                put<uint64_t>(nc, 0x108, 0);
                put<int32_t>(nv.tm, 0x10, 0);
                put<uint64_t>(nv.tm, 0x20, (uint64_t)nc);
            }
            put<uint64_t>(intel, 0x20 + 8 * k, (uint64_t)nv.veh);
            sc.neighbours.push_back(nv.veh);
        }
        put<int32_t>(intel, 0xa0, nn);
        if (nn && coin(30)) put<uint64_t>(intel, 0x8a0, (uint64_t)sc.neighbours[rng() % nn]);
        // entity position table [0x435f760]: x/y/z arrays +0x28/+0x30/+0x38, masks +0x40/+0x48, count +0x5c
        uint8_t* table = alloc(0x60);
        uint32_t n = uint32_t(rng() % 20), n4 = (n + 3) & ~3u;
        put<int32_t>(table, 0x5c, int32_t(n));
        for (uint32_t o = 0x28; o <= 0x48; o += 8) {
            uint8_t* arr = alloc(4 * n4 + 16);
            if (o < 0x40) {
                for (uint32_t k = 0; k < n4; k++) put<float>(arr, 4 * k, pos[(o - 0x28) / 8] + uni(-50, 50));
            } else {
                fill(arr, 4 * n4);
            }
            put<uint64_t>(table, o, (uint64_t)arr);
        }
        put<uint64_t>(traffic::gd435f760, 0, (uint64_t)table);
        put<uint64_t>(at(0x435f760), 0, (uint64_t)table);
        return sc;
    };
    auto randomStart = [&](float pos[4], float dir[4], float vel[4]) {
        const uint8_t* sn = pf.node(ids[rng() % ids.size()]);
        pos[0] = float(nodeX(sn)) * 0.25f + uni(-3, 3), pos[1] = float(nodeY(sn)) * 0.25f + uni(-3, 3);
        pos[2] = float(nodeZ(sn)) * 0.03125f, pos[3] = 0;
        float yaw = uni(-3.14159f, 3.14159f), speed = coin(15) ? uni(0, 0.3f) : uni(0, 15);
        dir[0] = std::cos(yaw), dir[1] = std::sin(yaw), dir[2] = dir[3] = 0;
        vel[0] = dir[0] * speed, vel[1] = dir[1] * speed, vel[2] = vel[3] = 0;
    };
    // Runs fn on the exe, keeps the result, restores the arena, runs the translation; compares arenas and globals.
    std::vector<uint8_t> exeGlobals;
    auto saveGlobals = [&] {
        exeGlobals.clear();
        for (const Global& g : globals) exeGlobals.insert(exeGlobals.end(), at(g.rva), at(g.rva) + g.size);
    };
    auto globalsEqual = [&] {
        size_t off = 0;
        bool eq = true;
        for (const Global& g : globals) {
            eq &= std::memcmp(exeGlobals.data() + off, g.engine, g.size) == 0;
            off += g.size;
        }
        return eq;
    };
    auto compareArena = [&](Count& c, uint64_t i) {
        if (!c.check(std::memcmp(g_arena, g_exeOut, g_used) == 0) && c.mismatches <= 5) {
            std::printf("%s mismatch case %llu:", c.name, (unsigned long long)i);
            int ranges = 0;
            for (size_t k = 0; k < g_used && ranges < 8; k++) {
                if (g_arena[k] == g_exeOut[k]) continue;
                size_t e = k;
                while (e < g_used && g_arena[e] != g_exeOut[e]) e++;
                std::printf(" arena+%#zx..%#zx (exe %02x translation %02x)", k, e, g_exeOut[k], g_arena[k]);
                k = e, ranges++;
            }
            std::printf("\n");
        }
    };

    for (uint64_t i = 0; i < cases; i++) {
        float pos[4], dir[4], vel[4];
        // Follow-route build on a wandered route, as the cruise task's state 0 builds it.
        randomStart(pos, dir, vel);
        RouteSearch rs;
        RouteSearchConstruct(rs);
        RouteSearchStart(rs, pos, pos, dir, vel, 0xa, nullptr);
        RouteWorld w;
        w.crtRand = &crtRand, w.mwc = &mwc;
        w.sphereVisible = [&](const float*, float) { return coin(50); };
        RouteSearchRun(pf, rj, rs, w);
        routes += rs.state == 5;
        entriesTotal += rs.result;
        Scene sc = makeScene(pos, dir, vel);
        std::memcpy(sc.search, &rs, sizeof rs);
        uint8_t* helper = sc.cruise + 0x120;
        const uint8_t* nodeList = sc.search + 0xe8;
        bool p4 = coin(50), p6 = coin(30);
        uint8_t* lc = coin(70) ? sc.laneChange : nullptr;
        std::memcpy(g_saved, g_arena, g_used);
        g_phase = "exe follow-route build";
        build(helper, sc.veh, nodeList, p4, lc, p6);
        std::memcpy(g_exeOut, g_arena, g_used);
        size_t hOff = size_t(helper - g_arena), iOff = size_t(sc.intel - g_arena);
        helperChanged += std::memcmp(g_exeOut + hOff, g_saved + hOff, 0x460) != 0;
        intelChanged += std::memcmp(g_exeOut + iOff, g_saved + iOff, 0xc00) != 0;
        saveGlobals();
        std::memcpy(g_arena, g_saved, g_used);
        g_phase = "translated follow-route build";
        traffic::FollowRouteBuild((uint64_t)helper, (uint64_t)sc.veh, (uint64_t)nodeList, p4, (uint64_t)lc, p6);
        compareArena(cBuild, i);
        cGlobals.check(globalsEqual());

        // Cruise state 0: OnEnter, then OnUpdate while the state stays 0 (at most 3 frames, 30-300 ms apart).
        randomStart(pos, dir, vel);
        sc = makeScene(pos, dir, vel);
        RouteSearchConstruct(*reinterpret_cast<RouteSearch*>(sc.search));
        uint8_t* t = sc.cruise;
        put<uint32_t>(t, 0x34, uint32_t(rng()) & 0xff00ffff);
        uint32_t style = coin(60) ? 0xc00ab : uint32_t(rng());
        put<uint32_t>(t, 0xb4, style & ~0x100000u);
        put<int32_t>(t, 0x5cc, coin(70) ? 0 : int32_t(timer - uint32_t(rng() % 30000)));
        put<int32_t>(t, 0x5c4, coin(70) ? -1 : int32_t(rng() % 20));
        put<uint64_t>(t, 0x98, 0);
        randFloats(t + 0xa0, 16, -3000, 3000);
        put<uint64_t>(t, 0x100, 0);
        put<uint64_t>(t, 0x598, coin(70) || sc.neighbours.empty() ? 0 : (uint64_t)sc.neighbours[rng() % sc.neighbours.size()]);
        std::memset(t + 0x58c, 0, 8);
        int frames = 1 + int(rng() % 3);
        std::vector<uint32_t> times(frames);
        for (int k = 0; k < frames; k++) times[k] = timer += 30 + uint32_t(rng() % 270);
        uint32_t r0 = g_exeRand, salt = uint32_t(rng());
        uint64_t m0 = *exeMwc, log0 = g_probeLog, vis0 = g_exeVisCalls;
        g_cam1c = coin(10), g_visSalt = salt;
        std::memcpy(g_saved, g_arena, g_used);
        auto runState0 = [&](bool exeSide) {
            for (int k = 0; k < frames; k++) {
                put<uint32_t>(at(0x2e97268), 0, times[k]);
                std::memcpy(traffic::gd2e97260 + 8, &times[k], 4);
                if (k == 0) {
                    g_phase = exeSide ? "exe state 0 enter" : "translated state 0 enter";
                    exeSide ? fState0Enter(t) : traffic::CruiseState0Enter((uint64_t)t);
                }
                if (t[0x36] != 0) break;
                g_phase = exeSide ? "exe state 0 update" : "translated state 0 update";
                exeSide ? fState0Update(t) : traffic::CruiseState0Update((uint64_t)t);
            }
        };
        runState0(true);
        std::memcpy(g_exeOut, g_arena, g_used);
        saveGlobals();
        uint32_t eRand = g_exeRand;
        uint64_t eMwc = *exeMwc, eLog = g_probeLog, eVis = g_exeVisCalls - vis0;
        s0States[g_exeOut[size_t(t - g_arena) + 0x36] & 15]++;
        s0Done += reinterpret_cast<RouteSearch*>(g_exeOut + size_t(sc.search - g_arena))->state == 5;
        std::memcpy(g_arena, g_saved, g_used);
        portRand = r0, portMwc = m0, g_probeLog = log0, portVisCalls = 0;
        runState0(false);
        compareArena(cState0, i);
        cGlobals.check(globalsEqual());
        cRand.check(eRand == portRand && eMwc == portMwc && eLog == g_probeLog && eVis == portVisCalls);
        g_exeRand = portRand, *exeMwc = portMwc;

        // Cruise state 2 OnEnter on the follow route state 0 built; a pending subtask (+0x28) in some cases, script
        // road speed zones around the vehicle in some.
        if (t[0x36] != 2) continue;
        put<uint64_t>(t, 0x28, coin(80) ? 0 : get<uint64_t>(t, 0x20));
        uint32_t zones = coin(80) ? 0 : 1 + uint32_t(rng() % 6);
        s2Zones += zones != 0;
        s2Driver += sc.veh[0xca0] != 0;
        for (uint32_t k = 0; k < zones; k++) {
            uint8_t* z = traffic::gd44357c0 + 0x20 * k;
            fill(z, 0x20);
            put<float>(z, 0, pos[0] + uni(-60, 60)), put<float>(z, 4, pos[1] + uni(-60, 60));
            put<float>(z, 8, pos[2] + uni(-5, 5)), put<float>(z, 0xc, uni(5, 80)), put<float>(z, 0x10, uni(0, 30));
        }
        put<uint32_t>(traffic::gd44357c0, 0x1b80, zones);
        std::memcpy(at(0x44357c0), traffic::gd44357c0, 0x1b84);
        size_t used = g_used;
        std::memcpy(g_saved, g_arena, used + 0x1000);
        log0 = g_probeLog;
        g_phase = "exe state 2 enter";
        fState2Enter(t);
        size_t exeUsed = g_used;
        std::memcpy(g_exeOut, g_arena, exeUsed);
        saveGlobals();
        eLog = g_probeLog;
        s2Speed += get<float>(g_exeOut + size_t(t - g_arena), 0x5b8) > 0;
        std::memcpy(g_arena, g_saved, used + 0x1000);
        g_used = used, g_probeLog = log0;
        g_phase = "translated state 2 enter";
        traffic::CruiseState2Enter((uint64_t)t);
        cState2.check(g_used == exeUsed);
        compareArena(cState2, i);
        cGlobals.check(globalsEqual());
        cRand.check(eLog == g_probeLog);

        // Cruise state 2 OnUpdate, 1-4 frames 30-100 ms apart, while the state stays 2.
        if (t[0x36] != 2) goto next;
        {
            int frames2 = 1 + int(rng() % 4);
            std::vector<uint32_t> times2(frames2);
            for (int k = 0; k < frames2; k++) times2[k] = timer += 30 + uint32_t(rng() % 70);
            uint32_t frame0 = uint32_t(rng());
            auto both = [&](uint32_t rva, uint8_t* engine, size_t n) { std::memcpy(at(rva), engine, n); };
            put<float>(traffic::gd42f3950, 4, uni(0, 6)), both(0x42f3954, traffic::gd42f3950 + 4, 4);
            traffic::gd42e40a0[0] = uint8_t(rng() % 4), both(0x42e40a0, traffic::gd42e40a0, 1);
            put<int32_t>(traffic::gd43de120, 0xc, coin(50) ? 0 : int32_t(rng() % 5));
            both(0x43de12c, traffic::gd43de120 + 0xc, 4);
            traffic::gd44357c0[0x1b92] = uint8_t(coin(50)), both(0x4437352, traffic::gd44357c0 + 0x1b92, 1);
            put<float>(traffic::gd47b4130, 0x64, coin(50) ? 5.0f : 2.0f), both(0x47b4194, traffic::gd47b4130 + 0x64, 4);
            put<float>(traffic::gd47125b0, 4, uni(0, 1)), put<float>(traffic::gd47125b0, 8, uni(0, 1));
            put<int32_t>(traffic::gd47125b0, 0x2d0, int32_t(rng() % 15));
            put<int32_t>(traffic::gd47125b0, 0x2d4, int32_t(rng() % 15));
            both(0x47125b4, traffic::gd47125b0 + 4, 8), both(0x4712880, traffic::gd47125b0 + 0x2d0, 8);
            used = g_used;
            std::memcpy(g_saved, g_arena, used + 0x2000);
            r0 = g_exeRand, m0 = *exeMwc, log0 = g_probeLog, vis0 = g_exeVisCalls;
            auto runState2 = [&](bool exeSide) {
                for (int k = 0; k < frames2; k++) {
                    put<uint32_t>(at(0x2e97268), 0, times2[k]), put<uint32_t>(at(0x2e9726c), 0, frame0 + k);
                    put<uint32_t>(traffic::gd2e97260, 8, times2[k]), put<uint32_t>(traffic::gd2e97260, 0xc, frame0 + k);
                    g_phase = exeSide ? "exe state 2 update" : "translated state 2 update";
                    exeSide ? fState2Update(t) : traffic::CruiseState2Update((uint64_t)t);
                    if (t[0x36] != 2) break;
                }
            };
            runState2(true);
            exeUsed = g_used;
            std::memcpy(g_exeOut, g_arena, exeUsed);
            saveGlobals();
            eRand = g_exeRand, eMwc = *exeMwc, eLog = g_probeLog, eVis = g_exeVisCalls - vis0;
            s2uStates[g_exeOut[size_t(t - g_arena) + 0x36] & 15]++;
            s2uFrames += frames2;
            std::memcpy(g_arena, g_saved, used + 0x2000);
            g_used = used, portRand = r0, portMwc = m0, g_probeLog = log0, portVisCalls = 0;
            runState2(false);
            cState2u.check(g_used == exeUsed);
            compareArena(cState2u, i);
            cGlobals.check(globalsEqual());
            cRand.check(eRand == portRand && eMwc == portMwc && eLog == g_probeLog && eVis == portVisCalls);
            g_exeRand = portRand, *exeMwc = portMwc;
        }
    next:
        put<uint32_t>(traffic::gd44357c0, 0x1b80, 0);
        put<uint32_t>(at(0x44357c0), 0x1b80, 0);
    }
    std::printf("follow-route: routes %llu done of %llu, %llu entries; the exe changed the helper in %llu, the "
                "intelligence in %llu\n",
                (unsigned long long)routes, (unsigned long long)cases, (unsigned long long)entriesTotal,
                (unsigned long long)helperChanged, (unsigned long long)intelChanged);
    std::printf("state 0: route search done in %llu; task state after:", (unsigned long long)s0Done);
    for (int k = 0; k < 16; k++)
        if (s0States[k]) std::printf(" %d:%llu", k, (unsigned long long)s0States[k]);
    std::printf("; probe calls %llu\n", (unsigned long long)g_probeCalls);
    std::printf("state 2 enter: %llu cases, target speed > 0 in %llu, speed zones in %llu, driver in %llu\n",
                (unsigned long long)cState2.checks / 2, (unsigned long long)s2Speed, (unsigned long long)s2Zones,
                (unsigned long long)s2Driver);
    bool ok = true;
    std::printf("state 2 update: %llu cases, %llu frames; task state after:", (unsigned long long)cState2u.checks / 2,
                (unsigned long long)s2uFrames);
    for (int k = 0; k < 16; k++)
        if (s2uStates[k]) std::printf(" %d:%llu", k, (unsigned long long)s2uStates[k]);
    std::printf("\n");
    for (const Count* c : {&cBuild, &cState0, &cState2, &cState2u, &cGlobals, &cRand}) {
        std::printf("%-20s %llu checks, %llu mismatches\n", c->name, (unsigned long long)c->checks,
                    (unsigned long long)c->mismatches);
        ok &= c->mismatches == 0 && c->checks > 0;
    }
    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

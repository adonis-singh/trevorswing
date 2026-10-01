// Differential test of the translated cruise-task functions (engine/src/traffic/lifted.cpp) against GTA5_Enhanced's
// own code, mapped from the runtime dump and called in-process (tests/math/pe.h). Every object both sides read
// (vehicle image, intelligence, task tree, model info, handling, follow-route helper) lives in one arena. The arena
// is saved, the exe runs, the result is kept, the arena is restored and the translation runs; the two arenas must
// be equal byte for byte. The exe's globals are the engine's (InitGlobals) copied into the dump.
//   0x1621d30 follow-route build, on node lists from the engine's route search (wander).
//   tse_cruise_oracle <paths.tsc> <GTA5_Enhanced.dump.exe> [cases]
#include <asm/prctl.h>
#include <signal.h>
#include <ucontext.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <climits>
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

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x1000];
void* g_tlsArray[64];

template <class T>
void put(uint8_t* b, uint32_t off, T v) {
    std::memcpy(b + off, &v, sizeof v);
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
    };
    for (const Global& g : globals) std::memcpy(at(g.rva), g.engine, g.size);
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
    Count cBuild{"follow_route_build"}, cGlobals{"globals"};
    uint64_t routes = 0, entriesTotal = 0, helperChanged = 0, intelChanged = 0;

    for (uint64_t i = 0; i < cases; i++) {
        // A wandered route from a random node, as the cruise task's state 0 starts it.
        uint32_t startNode = ids[rng() % ids.size()];
        const uint8_t* sn = pf.node(startNode);
        float pos[4] = {float(nodeX(sn)) * 0.25f + uni(-3, 3), float(nodeY(sn)) * 0.25f + uni(-3, 3),
                        float(nodeZ(sn)) * 0.03125f, 0};
        float yaw = uni(-3.14159f, 3.14159f);
        float dir[4] = {std::cos(yaw), std::sin(yaw), 0, 0}, vel[4] = {dir[0] * uni(0, 15), dir[1] * uni(0, 15), 0, 0};
        float target[4] = {pos[0], pos[1], pos[2], 0};
        RouteSearch rs;
        RouteSearchConstruct(rs);
        RouteSearchStart(rs, pos, target, dir, vel, 0xa, nullptr);
        RouteWorld w;
        w.crtRand = &crtRand, w.mwc = &mwc;
        w.sphereVisible = [&](const float*, float) { return coin(50); };
        RouteSearchRun(pf, rj, rs, w);
        routes += rs.state == 5;
        entriesTotal += rs.result;

        g_used = 0;
        std::memset(g_arena, 0, kArena);
        uint8_t* veh = alloc(0x2000);
        uint8_t* intel = alloc(0xc00);
        uint8_t* model = alloc(0x400);
        uint8_t* handling = alloc(0x400);
        uint8_t* matrix = alloc(0x40);
        uint8_t* tm = alloc(0x100);
        uint8_t* cruise = alloc(0x5f0);
        uint8_t* sub = alloc(0x1b0);
        uint8_t* sub2 = alloc(0x110);
        uint8_t* search = alloc(0x160);
        uint8_t* laneChange = alloc(0x20);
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
        fill(veh, 0x2000), fill(intel, 0xc00), fill(model, 0x400), fill(handling, 0x400);
        fill(tm, 0x100), fill(cruise, 0x5f0), fill(sub, 0x1b0), fill(sub2, 0x110), fill(laneChange, 0x20);
        randFloats(model, 0x400, -4, 4);
        randFloats(handling, 0x400, -4, 4);
        float m[16] = {dir[1], -dir[0], 0, 0, dir[0], dir[1], 0, 0, 0, 0, 1, 0, pos[0], pos[1], pos[2], 1};
        std::memcpy(matrix, m, sizeof m);
        std::memcpy(veh + 0x60, m, sizeof m);
        std::memcpy(veh + 0xb60, vel, 16);
        put<uint64_t>(veh, 0x20, (uint64_t)model);
        put<uint64_t>(veh, 0x180, (uint64_t)matrix);
        put<uint64_t>(veh, 0x960, (uint64_t)handling);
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
        put<uint64_t>(intel, 0x7c8, (uint64_t)tm);
        put<int32_t>(intel, 0x790, 0);
        for (uint32_t o : {0x8c0u, 0x8c8u, 0x8d0u, 0x8d8u, 0x8e0u, 0x8e8u}) put<uint64_t>(intel, o, 0);
        put<int32_t>(tm, 0x10, int32_t(rng() % 4));
        for (int k = 0; k < 8; k++) put<uint64_t>(tm, 0x20 + 8 * k, 0);
        put<uint64_t>(tm, 0x20 + 8 * *reinterpret_cast<int32_t*>(tm + 0x10), (uint64_t)cruise);
        put<uint64_t>(cruise, 0, 0x142648950);
        put<uint64_t>(cruise, 0x20, (uint64_t)sub);
        std::memcpy(search, &rs, sizeof rs);
        put<uint64_t>(cruise, 0x108, (uint64_t)search);
        put<uint64_t>(sub, 0, 0x14264ae10);
        put<uint64_t>(sub, 0x20, (uint64_t)sub2);
        put<uint64_t>(sub2, 0, 0x14264b0c0);
        put<uint64_t>(sub2, 0x20, 0);
        if (coin(50)) put<uint64_t>(laneChange, 0, 0);
        uint8_t* helper = cruise + 0x120;
        const uint8_t* nodeList = search + 0xe8;
        bool p4 = coin(50), p6 = coin(30);
        uint8_t* lc = coin(70) ? laneChange : nullptr;

        std::memcpy(g_saved, g_arena, g_used);
        g_phase = "exe";
        build(helper, veh, nodeList, p4, lc, p6);
        std::memcpy(g_exeOut, g_arena, g_used);
        size_t hOff = size_t(helper - g_arena), iOff = size_t(intel - g_arena);
        helperChanged += std::memcmp(g_exeOut + hOff, g_saved + hOff, 0x460) != 0;
        intelChanged += std::memcmp(g_exeOut + iOff, g_saved + iOff, 0xc00) != 0;
        std::vector<uint8_t> exeGlobals;
        for (const Global& g : globals) exeGlobals.insert(exeGlobals.end(), at(g.rva), at(g.rva) + g.size);
        std::memcpy(g_arena, g_saved, g_used);
        g_phase = "translation";
        traffic::FollowRouteBuild((uint64_t)helper, (uint64_t)veh, (uint64_t)nodeList, p4, (uint64_t)lc, p6);
        g_phase = "compare";
        if (!cBuild.check(std::memcmp(g_arena, g_exeOut, g_used) == 0) && cBuild.mismatches <= 5) {
            size_t k = 0;
            while (g_arena[k] == g_exeOut[k]) k++;
            std::printf("build mismatch case %llu: first byte arena+%#zx exe %02x translation %02x\n",
                        (unsigned long long)i, k, g_exeOut[k], g_arena[k]);
        }
        size_t off = 0;
        bool geq = true;
        for (const Global& g : globals) {
            geq &= std::memcmp(exeGlobals.data() + off, g.engine, g.size) == 0;
            off += g.size;
        }
        cGlobals.check(geq);
    }
    std::printf("routes %llu done of %llu, %llu entries; the exe changed the helper in %llu, the intelligence in %llu\n",
                (unsigned long long)routes, (unsigned long long)cases, (unsigned long long)entriesTotal,
                (unsigned long long)helperChanged, (unsigned long long)intelChanged);
    bool ok = true;
    for (const Count* c : {&cBuild, &cGlobals}) {
        std::printf("%-20s %llu checks, %llu mismatches\n", c->name, (unsigned long long)c->checks,
                    (unsigned long long)c->mismatches);
        ok &= c->mismatches == 0 && c->checks > 0;
    }
    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

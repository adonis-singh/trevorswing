// Differential test of the engine's route search (engine/src/traffic/route_search.cpp) against GTA5_Enhanced's own
// code, mapped from the runtime dump and called in-process (tests/math/pe.h). The dump's CPathFind gets the engine's
// region images, and every other input the exe reads is set to the same value on both sides:
//   CRT rand (the exe's rand import is bound to an LCG with the ucrtbase formula), the MWC generator 0x286ad30,
//   the player ped [[0x434a958]+8] +0x90, bytes/ints 0x29cb211 / 0x43ddf10 / 0x43ddb00, the timer 0x2e97268,
//   camera frame 0xd6ba20 and the viewport sphere test 0x160e10 (both replaced by stubs), the vehicle pool
//   [[0x435f240]], and the recent-junction list CPathFind +0x4be8 / +0x4c68.
//   TurnClass 0x161f810 and StoppedVehicleOnLink 0x161e560 directly; the whole search as the cruise task runs it:
//   construct 0x1619eb0, start 0x161b5b0 (wander flags), run 0x16150f0, comparing the 0x160-byte helper.
//   tse_route_oracle <paths.tsc> <GTA5_Enhanced.dump.exe> [searches]
#include <asm/prctl.h>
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

using namespace tse;
using namespace tse::paths;

namespace {

#define MS __attribute__((ms_abi))
using CtorFn = void*(MS*)(void* h);
using StartFn = uint8_t(MS*)(void* h, const float* start, const float* target, const float* dir, const float* vel,
                             uint32_t flags, const void* preferred);
using RunFn = uint8_t(MS*)(void* h);
using TurnFn = uint8_t(MS*)(const uint32_t* p, const uint32_t* c, const uint32_t* n, uint8_t* sharp, float* cross,
                            float threshold, float* dot);
using StoppedFn = uint8_t(MS*)(const uint8_t* node, const uint32_t* from);
using NextFn = void(MS*)(void* h, uint32_t idx, uint64_t lanes, int16_t* link, char* found, uint64_t oneWay,
                         uint32_t mustTurn, uint8_t p8, uint8_t p9, uint8_t p10, uint8_t p11, const float* dir);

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

// The viewport test: a fixed function of the position bits, so both sides see the same answers.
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
uint64_t g_exeVisCalls = 0, g_badVisRadius = 0;
MS uint8_t stub_visible(const float* p, float radius) {
    g_exeVisCalls++;
    if (radius != 1.0f) g_badVisRadius++;
    return visible(p);
}

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x1000];
void* g_tlsArray[64];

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
uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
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

// Exe-side vehicle: vtable with the bounding box getters 0x1c8 / 0x1d0, matrix at +0x60, speed at +0xb6c.
struct alignas(16) ExeVehicle {
    uint8_t b[0x1100];
};
MS const float* veh_bbmin(const uint8_t* v) { return reinterpret_cast<const float*>(v + 0x1000); }
MS const float* veh_bbmax(const uint8_t* v) { return reinterpret_cast<const float*>(v + 0x1010); }
void* g_vehVtable[0x200 / 8];

constexpr int kMaxVehicles = 24;
ExeVehicle g_vehicles[kMaxVehicles];
void* g_poolSlots[kMaxVehicles];
uint32_t g_poolBits[1];
alignas(16) uint8_t g_pool[0x40];
void* g_poolHolder[1] = {g_pool};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_route_oracle <paths.tsc> <GTA5_Enhanced.dump.exe> [searches]");
    const uint64_t searches = argc > 3 ? std::strtoull(argv[3], nullptr, 0) : 100000;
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
        if (n == "rand") return (uint64_t)&exe_rand;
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
    if (tlsIndex >= 64) fatal("route oracle: tls index " + std::to_string(tlsIndex));
    g_tlsArray[tlsIndex] = g_tls;
    put<int32_t>(g_tls, 0x634, INT_MAX);
    uint64_t self = (uint64_t)g_teb;
    std::memcpy(g_teb + 0x30, &self, 8);
    void* arr = g_tlsArray;
    std::memcpy(g_teb + 0x58, &arr, 8);
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) fatal("arch_prctl");
    patchJump(exe.va(0xd6ba20), (const void*)&stub_camera);
    patchJump(exe.va(0x160e10), (const void*)&stub_visible);
    patchJump(exe.va(0xf4dd70), (const void*)&stub_void);  // path region streaming request

    uint8_t* gpf = at(0x4426e10);
    std::memcpy(gpf + 0x1640, pf.regions, 0x400 * sizeof(void*));
    *at(0x43e10b0) = pf.lanes4m;
    if (*reinterpret_cast<uint32_t*>(at(0x442bd74)) != kNoNode) fatal("route oracle: CPathFind +0x4f64 is set");
    put<float>(at(0x47b4150), 0, 1783.0f), put<float>(at(0x47b4160), 0, 3773.0f), put<float>(at(0x47b4168), 0, 32.0f);
    alignas(16) static uint8_t playerInfo[0x100], ped[0x200];
    uint8_t* playerInfoPtr = playerInfo;
    std::memcpy(at(0x434a958), &playerInfoPtr, 8);

    g_vehVtable[0x1c8 / 8] = (void*)&veh_bbmin;
    g_vehVtable[0x1d0 / 8] = (void*)&veh_bbmax;
    for (int i = 0; i < kMaxVehicles; i++) {
        void* vt = g_vehVtable;
        std::memcpy(g_vehicles[i].b, &vt, 8);
        g_poolSlots[i] = &g_vehicles[i];
    }
    void* slots = g_poolSlots;
    void* poolBits = g_poolBits;
    std::memcpy(g_pool + 8, &slots, 8);
    put<int32_t>(g_pool, 0x10, kMaxVehicles);
    put<int64_t>(g_pool, 0x20, 8);
    std::memcpy(g_pool + 0x38, &poolBits, 8);
    void* holder = g_poolHolder;
    std::memcpy(at(0x435f240), &holder, 8);

    auto ctor = reinterpret_cast<CtorFn>(exe.va(0x1619eb0));
    auto start = reinterpret_cast<StartFn>(exe.va(0x161b5b0));
    auto run = reinterpret_cast<RunFn>(exe.va(0x16150f0));
    auto turn = reinterpret_cast<TurnFn>(exe.va(0x161f810));
    auto stopped = reinterpret_cast<StoppedFn>(exe.va(0x161e560));
    auto next = reinterpret_cast<NextFn>(exe.va(0x161b940));
    uint32_t* exeJunctions = reinterpret_cast<uint32_t*>(gpf + 0x4be8);
    uint32_t* exeJunctionTimes = reinterpret_cast<uint32_t*>(gpf + 0x4c68);
    uint64_t* exeMwc = reinterpret_cast<uint64_t*>(at(0x286ad30));
    uint32_t* exeTimer = reinterpret_cast<uint32_t*>(at(0x2e97268));

    std::vector<uint32_t> ids;
    for (uint32_t a = 0; a < 0x400; a++)
        if (pf.regions[a])
            for (uint32_t i = 0; i < pf.regions[a]->vehicleNodeCount; i++) ids.push_back(i << 16 | a);
    std::printf("route oracle: %zu vehicle nodes, tls index %u\n", ids.size(), tlsIndex);

    std::mt19937_64 rng(4242);
    auto coin = [&](int pct) { return int(rng() % 100) < pct; };
    auto uni = [&](float lo, float hi) { return lo + (hi - lo) * float((rng() >> 40) * (1.0 / (1ull << 24))); };
    auto pick = [&] { return ids[rng() % ids.size()]; };
    auto nodePos = [&](uint32_t id, float out[3]) {
        const uint8_t* n = pf.node(id);
        out[0] = float(nodeX(n)) * 0.25f, out[1] = float(nodeY(n)) * 0.25f, out[2] = float(nodeZ(n)) * 0.03125f;
    };
    // A neighbour of a random node, to aim at real (P, C, N) chains.
    auto neighbour = [&](uint32_t id) -> uint32_t {
        const uint8_t* n = pf.node(id);
        uint32_t c = nodeLinkCount(n);
        if (!c || !pf.regions[id & 0xffff]->links) return pick();
        return rd<uint32_t>(pf.regions[id & 0xffff]->links, uint32_t(nodeLinkStart(n) + int(rng() % c)) * 8);
    };

    // Vehicles: a random set near a point, the same on both sides.
    std::vector<PoolVehicle> vehicles;
    auto placeVehicles = [&](const float c[3]) {
        vehicles.clear();
        g_poolBits[0] = 0;
        int count = coin(30) ? 0 : int(rng() % kMaxVehicles);
        for (int i = 0; i < count; i++) {
            PoolVehicle v{};
            float yaw = uni(-3.14159f, 3.14159f), cy = std::cos(yaw), sy = std::sin(yaw);
            float m[16] = {cy, sy, 0, 0, -sy, cy, 0, 0, 0, 0, 1, 0, c[0] + uni(-30, 30), c[1] + uni(-30, 30),
                           c[2] + uni(-2, 2), 1};
            std::memcpy(v.matrix, m, sizeof m);
            float hx = uni(0.8f, 1.5f), hy = uni(1.8f, 6.0f), hz = uni(0.6f, 2.0f);
            float mn[4] = {-hx, -hy, -hz * 0.5f, 0}, mx[4] = {hx, hy, hz, 0};
            std::memcpy(v.bbMin, mn, 16), std::memcpy(v.bbMax, mx, 16);
            v.speedB6c = coin(60) ? uni(0, 0.3f) : uni(0, 20);
            int slot = int(rng() % kMaxVehicles);
            if (g_poolBits[0] >> slot & 1) continue;
            g_poolBits[0] |= 1u << slot;
            uint8_t* e = g_vehicles[slot].b;
            std::memcpy(e + 0x60, v.matrix, 64);
            std::memcpy(e + 0x1000, v.bbMin, 16), std::memcpy(e + 0x1010, v.bbMax, 16);
            put<float>(e, 0xb6c, v.speedB6c);
            vehicles.push_back(v);
        }
    };

    Count cTurn{"turn_class"}, cStopped{"stopped_vehicle"}, cSearch{"route_search"}, cRand{"rand_state"},
        cMwc{"mwc_state"}, cJunctions{"recent_junctions"}, cVis{"visibility_calls"}, cNext{"next_node"};
    uint64_t turnValid = 0, stoppedTrue = 0;

    // Direct: turn class of random chains.
    for (uint64_t i = 0; i < searches; i++) {
        uint32_t p = pick(), c = coin(85) ? neighbour(p) : pick(), n = coin(85) ? neighbour(c) : pick();
        if (coin(3)) p = kNoNode;
        float thr = coin(50) ? 0.62f : 0.92f;
        uint8_t es = 0x55;
        float ec = -7, ed = -7, pc = -7, pd = -7;
        bool ps = true;
        uint8_t et = turn(&p, &c, &n, &es, &ec, thr, &ed);
        int pt = TurnClass(pf, p, c, n, &ps, &pc, thr, &pd);
        bool eq = et == pt && (pt == 0 || (bool(es) == ps && bits(ec) == bits(pc) && bits(ed) == bits(pd)));
        turnValid += pt != 0;
        if (!cTurn.check(eq) && cTurn.mismatches <= 5)
            std::printf("turn mismatch %08x %08x %08x thr %g: exe %d %d %a %a port %d %d %a %a\n", p, c, n, thr, et, es,
                        ec, ed, pt, ps, pc, pd);
    }
    // Direct: stopped vehicles on the link out of a node.
    for (uint64_t i = 0; i < searches; i++) {
        uint32_t n = pick(), from = coin(80) ? neighbour(n) : pick();
        float c[3];
        nodePos(n, c);
        placeVehicles(c);
        bool e = stopped(pf.node(n), &from) & 1;
        bool p = StoppedVehicleOnLink(pf, pf.node(n), from, vehicles);
        stoppedTrue += p;
        if (!cStopped.check(e == p) && cStopped.mismatches <= 5)
            std::printf("stopped mismatch node %08x from %08x vehicles %zu: exe %d port %d\n", n, from, vehicles.size(),
                        e, p);
    }

    // Whole searches. The exe and port helpers start from the same random bytes; the recent-junction lists, the
    // RNG states and the timer carry over between searches like they do in the game.
    RecentJunctions rj;
    std::memcpy(exeJunctions, rj.node, sizeof rj.node);
    std::memcpy(exeJunctionTimes, rj.time, sizeof rj.time);
    uint32_t portRand = 1;
    uint64_t portMwc = *exeMwc;
    uint32_t timer = 1000;
    NodeList lastRoute;
    bool haveLast = false;
    uint64_t done = 0, wandered = 0, entriesTotal = 0, biased = 0, withPreferred = 0;
    alignas(16) uint8_t eh[0x160];
    RouteSearch ph;
    for (uint64_t i = 0; i < searches; i++) {
        uint32_t id = pick();
        float s[4], t[4], d[4], v[4];
        nodePos(id, s);
        s[0] += uni(-6, 6), s[1] += uni(-6, 6), s[2] += uni(-1.5f, 1.5f), s[3] = 0;
        float yaw = uni(-3.14159f, 3.14159f);
        d[0] = std::cos(yaw), d[1] = std::sin(yaw), d[2] = 0, d[3] = 0;
        t[0] = s[0] + uni(-500, 500), t[1] = s[1] + uni(-500, 500), t[2] = s[2] + uni(-20, 20), t[3] = 0;
        v[0] = d[0] * uni(0, 30), v[1] = d[1] * uni(0, 30), v[2] = 0, v[3] = 0;
        uint32_t flags = 8;
        for (uint32_t b : {0x1u, 0x2u, 0x100u, 0x200u, 0x400u, 0x1000u, 0x4000u, 0x40000u, 0x100000u})
            if (coin(b == 0x1 ? 5 : 25)) flags |= b;
        const NodeList* preferred = haveLast && coin(30) ? &lastRoute : nullptr;
        withPreferred += preferred != nullptr;

        RouteWorld w;
        w.crtRand = &portRand, w.mwc = &portMwc;
        float pp[4] = {s[0] + uni(-200, 200), s[1] + uni(-200, 200), s[2] + uni(-10, 10), 0};
        if (coin(10)) pp[0] = 1783 + uni(-400, 400), pp[1] = 3773 + uni(-400, 400), pp[2] = 32;
        bool havePed = coin(85);
        w.playerPos = havePed ? pp : nullptr;
        w.alwaysBias = coin(10);
        w.biasNodeCount = coin(20) ? int(rng() % 3) : 0;
        w.biasNode = coin(80) ? pick() : uint32_t(rng());
        w.cameraFrame1c = coin(10) ? 1 : 0;
        g_visSalt = uint32_t(rng());
        uint64_t portVis = 0;
        w.sphereVisible = [&](const float p[3], float) {
            portVis++;
            return visible(p);
        };
        timer += uint32_t(rng() % 2000);
        w.timeMs = timer;
        placeVehicles(s);
        w.vehicles = vehicles;

        uint8_t* pinfo = playerInfo;
        uint8_t* pedPtr = havePed ? ped : nullptr;
        std::memcpy(pinfo + 8, &pedPtr, 8);
        std::memcpy(ped + 0x90, pp, 16);
        *at(0x29cb211) = w.alwaysBias;
        put<int32_t>(at(0x43ddf10), 0, w.biasNodeCount);
        put<uint32_t>(at(0x43ddb00), 0, w.biasNode);
        g_cam1c = w.cameraFrame1c;
        *exeTimer = timer;
        g_exeVisCalls = 0;

        for (int k = 0; k < 0x160; k += 8) {
            uint64_t r = rng();
            std::memcpy(eh + k, &r, 8);
        }
        std::memcpy(&ph, eh, sizeof ph);
        ctor(eh);
        RouteSearchConstruct(ph);
        start(eh, s, t, d, v, flags, preferred);
        RouteSearchStart(ph, s, t, d, v, flags, preferred);
        bool ed = run(eh) & 1;
        bool pdn = RouteSearchRun(pf, rj, ph, w);

        bool eq = ed == pdn && std::memcmp(eh + 8, reinterpret_cast<uint8_t*>(&ph) + 8, 0x158) == 0;
        if (!cSearch.check(eq) && cSearch.mismatches <= 5) {
            std::printf("search %llu mismatch: start %08x flags %#x preferred %d done exe %d port %d\n",
                        (unsigned long long)i, id, flags, preferred != nullptr, ed, pdn);
            RouteSearch ex;
            std::memcpy(&ex, eh, sizeof ex);
            std::printf("  state exe %d port %d, result %d %d, keep %d %d\n", ex.state, ph.state, ex.result, ph.result,
                        ex.keep, ph.keep);
            for (int k = 0; k < 14; k++) {
                const RouteEntry &a = ex.route.e[k], &b = ph.route.e[k];
                std::printf("  %2d exe %08x %5d %d  port %08x %5d %d%s\n", k, a.node, a.link, a.lane, b.node, b.link,
                            b.lane, std::memcmp(&a, &b, 8) ? "  <<" : "");
            }
        }
        cRand.check(g_exeRand == portRand);
        cMwc.check(*exeMwc == portMwc);
        cVis.check(g_exeVisCalls == portVis && g_badVisRadius == 0);
        bool jeq = std::memcmp(exeJunctions, rj.node, sizeof rj.node) == 0 &&
                   std::memcmp(exeJunctionTimes, rj.time, sizeof rj.time) == 0;
        if (!cJunctions.check(jeq) && cJunctions.mismatches <= 3) std::printf("junction list mismatch at search %llu\n",
                                                                              (unsigned long long)i);
        // Resync, so one mismatch does not cascade.
        portRand = g_exeRand, portMwc = *exeMwc;
        std::memcpy(rj.node, exeJunctions, sizeof rj.node), std::memcpy(rj.time, exeJunctionTimes, sizeof rj.time);

        done += ed;
        if (ph.state == 5) wandered++, entriesTotal += uint32_t(ph.result);
        biased += portVis != 0;
        if (ph.state == 5) lastRoute = ph.route, haveLast = true;

        // Direct: one next-node step on the exe's route cut at a random entry, with random arguments.
        RouteSearch ex;
        std::memcpy(&ex, eh, sizeof ex);
        if (ex.state != 5) continue;
        uint32_t idx = 2 + uint32_t(rng() % 12);
        for (uint32_t k = idx; k < 14; k++) ex.route.e[k].node = kNoNode, ex.route.e[k].link = -1, ex.route.e[k].lane = 0;
        if (coin(30)) ex.route.e[idx - 2].lane = int8_t(rng() % 3);
        ex.flags = 8;
        for (uint32_t b : {0x100u, 0x200u, 0x1000u, 0x40000u})
            if (coin(25)) ex.flags |= b;
        uint32_t lanes = uint32_t(rng() % 4), mustTurn = coin(70) ? 0 : uint32_t(1) << (rng() % 3);
        bool p8 = coin(20), p9 = coin(30), p10 = coin(30), p11 = coin(40);
        float bd[3] = {std::cos(yaw), std::sin(yaw), 0};
        std::memcpy(eh, &ex, sizeof ex);
        RouteSearch pn = ex;
        int16_t eLink = 0x5555, pLink = 0x5555;
        char eFound = 0;
        bool pFound = false;
        uint32_t r0 = g_exeRand;
        uint64_t m0 = *exeMwc;
        portRand = r0, portMwc = m0;
        next(eh, idx, lanes, &eLink, &eFound, 0, mustTurn, p8, p9, p10, p11, bd);
        NextNode(pf, pn, idx, lanes, &pLink, &pFound, mustTurn, p8, p9, p10, p11, bd, w);
        bool neq = std::memcmp(eh, &pn, sizeof pn) == 0 && eLink == pLink && bool(eFound) == pFound &&
                   g_exeRand == portRand && *exeMwc == portMwc;
        if (!cNext.check(neq) && cNext.mismatches <= 5) {
            RouteSearch ea;
            std::memcpy(&ea, eh, sizeof ea);
            std::printf("next node mismatch: idx %u lanes %u mustTurn %u p8-11 %d%d%d%d flags %#x laneP %d rand %d "
                        "mwc %d\n  exe link %d found %d node %08x  port link %d found %d node %08x\n",
                        idx, lanes, mustTurn, p8, p9, p10, p11, ex.flags, ex.route.e[idx - 2].lane,
                        g_exeRand == portRand, *exeMwc == portMwc, eLink, eFound, ea.route.e[idx].node, pLink, pFound,
                        pn.route.e[idx].node);
            const uint8_t* cn = pf.node(ex.route.e[idx - 1].node);
            std::printf("  P %08x C %08x w20 %08x w24 %08x links:", ex.route.e[idx - 2].node, ex.route.e[idx - 1].node,
                        nodeW20(cn), nodeW24(cn));
            for (uint32_t k = 0; k < nodeLinkCount(cn); k++) {
                const uint8_t* l = pf.regions[nodeArea(cn)]->links + (nodeLinkStart(cn) + k) * 8;
                uint32_t tgt = rd<uint32_t>(l, 0);
                std::printf(" [%u %08x f %08x w20 %08x w24 %08x]", k, tgt, rd<uint32_t>(l, 4),
                            (tgt & 0xffff) < 0x400 && pf.regions[tgt & 0xffff] ? nodeW20(pf.node(tgt)) : 0,
                            (tgt & 0xffff) < 0x400 && pf.regions[tgt & 0xffff] ? nodeW24(pf.node(tgt)) : 0);
            }
            std::printf("\n");
        }
        g_exeRand = portRand = r0, *exeMwc = portMwc = m0;
    }

    std::printf("turn class: %llu valid of %llu\n", (unsigned long long)turnValid, (unsigned long long)cTurn.checks);
    std::printf("stopped vehicle: %llu true of %llu\n", (unsigned long long)stoppedTrue,
                (unsigned long long)cStopped.checks);
    std::printf("searches: %llu done, %llu wandered (mean %.2f entries), %llu with the visibility bias, %llu with a "
                "preferred route\n",
                (unsigned long long)done, (unsigned long long)wandered, wandered ? double(entriesTotal) / wandered : 0.0,
                (unsigned long long)biased, (unsigned long long)withPreferred);
    bool ok = true;
    for (const Count* c : {&cTurn, &cStopped, &cNext, &cSearch, &cRand, &cMwc, &cJunctions, &cVis}) {
        std::printf("%-18s %llu checks, %llu mismatches\n", c->name, (unsigned long long)c->checks,
                    (unsigned long long)c->mismatches);
        ok &= c->mismatches == 0;
    }
    std::printf(ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}

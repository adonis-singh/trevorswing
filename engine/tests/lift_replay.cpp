#include "lift_replay.h"

#include <algorithm>
#include <cstring>

namespace tse::replay {
namespace {

struct Region {
    uint64_t addr;
    std::vector<uint8_t> bytes;
};

std::vector<Region> g_regions;
std::vector<std::pair<uintptr_t, size_t>> g_host;
std::map<uint64_t, uint64_t> g_misses;
alignas(64) uint8_t g_scratch[4096];

}  // namespace

void clearMemory() {
    g_regions.clear();
    g_misses.clear();
}

void addRegion(uint64_t gtaAddr, std::span<const uint8_t> bytes) {
    g_regions.push_back({gtaAddr, {bytes.begin(), bytes.end()}});
}

void addDumps(const ts::CallRecord& rec) {
    for (const ts::Dump& d : rec.dumps)
        if (d.ok && d.kind == 0) addRegion(d.addr, d.data);
}

uint8_t* region(uint64_t a, size_t n) {
    for (auto it = g_regions.rbegin(); it != g_regions.rend(); ++it)
        if (a >= it->addr && a + n <= it->addr + it->bytes.size()) return it->bytes.data() + (a - it->addr);
    return nullptr;
}

const std::map<uint64_t, uint64_t>& misses() { return g_misses; }

}  // namespace tse::replay

void liftHostRange(const void* p, size_t n) {
    auto a = reinterpret_cast<uintptr_t>(p);
    for (auto& [b, m] : tse::replay::g_host)
        if (b == a) {
            m = std::max(m, n);
            return;
        }
    tse::replay::g_host.push_back({a, n});
}

uint64_t liftMap(uint64_t a, size_t n) {
    for (auto& [b, m] : tse::replay::g_host)
        if (a >= b && a + n <= b + m) return a;
    if (uint8_t* p = tse::replay::region(a, n)) return reinterpret_cast<uint64_t>(p);
    tse::replay::g_misses[a]++;
    std::memset(tse::replay::g_scratch, 0, sizeof tse::replay::g_scratch);
    return reinterpret_cast<uint64_t>(tse::replay::g_scratch);
}

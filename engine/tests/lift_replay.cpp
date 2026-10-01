#include "lift_replay.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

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
std::vector<Region> g_image;

template <class T> T at(const std::vector<uint8_t>& f, size_t o) {
    T v;
    std::memcpy(&v, f.data() + o, sizeof v);
    return v;
}

}  // namespace

void setImage(uint64_t imageBase) {
    static std::vector<uint8_t> file;
    if (file.empty()) {
        std::ifstream in(TSE_GTA_DUMP, std::ios::binary);
        if (!in) {
            std::fprintf(stderr, "cannot open %s\n", TSE_GTA_DUMP);
            std::abort();
        }
        file.assign(std::istreambuf_iterator<char>(in), {});
    }
    g_image.clear();
    uint32_t pe = at<uint32_t>(file, 0x3c);
    uint16_t nsec = at<uint16_t>(file, pe + 6), optSize = at<uint16_t>(file, pe + 20);
    uint64_t preferred = at<uint64_t>(file, pe + 24 + 24);
    uint32_t relocRva = at<uint32_t>(file, pe + 24 + 112 + 5 * 8), relocSize = at<uint32_t>(file, pe + 24 + 112 + 5 * 8 + 4);
    size_t relocFile = 0;
    size_t sec = pe + 24 + optSize;
    for (uint16_t i = 0; i < nsec; ++i, sec += 40) {
        uint32_t vsize = at<uint32_t>(file, sec + 8), rva = at<uint32_t>(file, sec + 12);
        uint32_t rawSize = at<uint32_t>(file, sec + 16), raw = at<uint32_t>(file, sec + 20);
        uint32_t flags = at<uint32_t>(file, sec + 36);
        if (relocRva >= rva && relocRva < rva + rawSize) relocFile = raw + (relocRva - rva);
        if (flags & 0x80000000u) continue;  // IMAGE_SCN_MEM_WRITE: game state, must come from the recording
        Region r{imageBase + rva, std::vector<uint8_t>(vsize)};
        std::memcpy(r.bytes.data(), file.data() + raw, std::min(vsize, rawSize));
        g_image.push_back(std::move(r));
    }
    // IMAGE_REL_BASED_DIR64 entries: absolute pointers (vtable slots) move with the image base.
    uint64_t delta = imageBase - preferred;
    for (size_t b = relocFile; b < relocFile + relocSize;) {
        uint32_t page = at<uint32_t>(file, b), size = at<uint32_t>(file, b + 4);
        for (size_t e = b + 8; e < b + size; e += 2) {
            uint16_t v = at<uint16_t>(file, e);
            if (v >> 12 != 10) continue;
            uint64_t a = imageBase + page + (v & 0xfff);
            for (Region& r : g_image)
                if (a >= r.addr && a + 8 <= r.addr + r.bytes.size()) {
                    uint64_t p;
                    std::memcpy(&p, r.bytes.data() + (a - r.addr), 8);
                    p += delta;
                    std::memcpy(r.bytes.data() + (a - r.addr), &p, 8);
                }
        }
        b += size;
    }
}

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
    for (Region& r : g_image)
        if (a >= r.addr && a + n <= r.addr + r.bytes.size()) return r.bytes.data() + (a - r.addr);
    return nullptr;
}

const std::map<uint64_t, uint64_t>& misses() { return g_misses; }

void addJoined(const std::vector<Bytes>& parts) {
    std::vector<std::pair<uint64_t, uint64_t>> spans;
    for (auto& [a, b] : parts) spans.push_back({a, a + b.size()});
    std::sort(spans.begin(), spans.end());
    std::vector<std::pair<uint64_t, std::vector<uint8_t>>> runs;
    uint64_t end = 0;
    for (auto [a, e] : spans) {
        if (runs.empty() || a > end) runs.push_back({a, {}}), end = a;
        end = std::max(end, e);
        runs.back().second.resize(end - runs.back().first);
    }
    for (auto& [a, b] : parts) {
        auto r = std::upper_bound(runs.begin(), runs.end(), a, [](uint64_t x, auto& run) { return x < run.first; });
        std::memcpy((r - 1)->second.data() + (a - (r - 1)->first), b.data(), b.size());
    }
    for (auto& [a, bytes] : runs) addRegion(a, bytes);
}

Snapshot loadSnapshot(const std::string& path) {
    Snapshot s;
    std::ifstream in(path, std::ios::binary);
    s.file.assign(std::istreambuf_iterator<char>(in), {});
    for (size_t o = 0; o + 16 + 4096 <= s.file.size(); o += 16 + 4096) {
        uint64_t page = at<uint64_t>(s.file, o), unreadable = at<uint64_t>(s.file, o + 8);
        if (!unreadable) s.pages.push_back({page, {s.file.data() + o + 16, 4096}});
    }
    return s;
}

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

void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "lifted virtual call at 0x%llx: target 0x%llx is not lifted\n",
                 (unsigned long long)site, (unsigned long long)target);
    std::abort();
}

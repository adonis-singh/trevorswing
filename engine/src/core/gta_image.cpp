#include "tse/gta_image.h"

#include <sys/mman.h>

#include <cstring>
#include <fstream>
#include <vector>

#include "tse/cache.h"

namespace tse {

namespace {

struct Section {
    uint32_t va, vsize, raw, rawSize, flags;
};

template <class T>
T at(const std::vector<char>& b, size_t o) {
    if (o + sizeof(T) > b.size()) fatal("GTA5_Enhanced.exe: truncated header");
    T v;
    std::memcpy(&v, b.data() + o, sizeof v);
    return v;
}

}  // namespace

GtaImageRange mapGtaImage(const std::string& gtaDir) {
    static GtaImageRange mapped{};
    if (mapped.hi) return mapped;
    std::string path = gtaDir + "/GTA5_Enhanced.exe";
    std::ifstream in(path, std::ios::binary);
    if (!in) fatal("cannot open " + path);
    std::vector<char> head(0x1000);
    in.read(head.data(), head.size());
    uint32_t pe = at<uint32_t>(head, 0x3c);
    if (at<uint32_t>(head, pe) != 0x4550) fatal(path + ": not a PE file");
    if (at<uint32_t>(head, pe + 8) != kGtaExeTimestamp) fatal(path + ": not GTA5_Enhanced 1.0.1158.13");
    uint16_t count = at<uint16_t>(head, pe + 6), optSize = at<uint16_t>(head, pe + 20);
    if (at<uint64_t>(head, pe + 24 + 24) != kGtaImageBase) fatal(path + ": unexpected preferred base");
    std::vector<Section> secs;
    Section rdata{}, idata{};
    for (uint16_t i = 0; i < count; i++) {
        size_t s = pe + 24 + optSize + i * 40;
        char name[9] = {};
        std::memcpy(name, head.data() + s, 8);
        Section sec{at<uint32_t>(head, s + 12), at<uint32_t>(head, s + 8), at<uint32_t>(head, s + 20),
                    at<uint32_t>(head, s + 16), at<uint32_t>(head, s + 36)};
        secs.push_back(sec);
        if (!std::strcmp(name, ".rdata") && !rdata.va) rdata = sec;
        if (!std::strcmp(name, ".idata") && !idata.va) idata = sec;
    }
    if (!rdata.va || !idata.va || idata.va < rdata.va) fatal(path + ": .rdata/.idata not found");
    // .rdata up to the import table: translated code reads import slots before the calls lift.py resolves
    uint64_t lo = kGtaImageBase + rdata.va, hi = (kGtaImageBase + idata.va + idata.vsize + 0xfff) & ~0xfffull;
    void* m = mmap(reinterpret_cast<void*>(lo), hi - lo, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != reinterpret_cast<void*>(lo)) fatal("cannot map the GTA image range");
    // the header page: GTA's static initializer 0x1020 finds .rdata through GetModuleHandleA(NULL)'s section table
    void* h = mmap(reinterpret_cast<void*>(kGtaImageBase), 0x1000, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (h != reinterpret_cast<void*>(kGtaImageBase)) fatal("cannot map the GTA header page");
    std::memcpy(h, head.data(), head.size());
    for (const Section& s : secs) {
        if (s.va < rdata.va || s.va > idata.va) continue;
        if (s.flags & 0x20000000) fatal(path + ": code section inside the data range");
        in.seekg(s.raw);
        in.read(reinterpret_cast<char*>(kGtaImageBase + s.va), std::min(s.rawSize, s.vsize));
        if (!in) fatal(path + ": short read");
    }
    mapped = {lo, hi};
    return mapped;
}

void mapGtaCode(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fatal("cannot open " + path);
    uint32_t rec[2];
    while (in.read(reinterpret_cast<char*>(rec), sizeof rec)) {
        const uint64_t at = kGtaImageBase + rec[0], size = (rec[1] + 0xfffull) & ~0xfffull;
        void* m = mmap(reinterpret_cast<void*>(at), size, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (m != reinterpret_cast<void*>(at)) fatal("cannot map GTA code section " + std::to_string(rec[0]));
        if (!in.read(static_cast<char*>(m), rec[1])) fatal(path + ": short read");
    }
    if (!in.eof() || in.gcount() != 0) fatal(path + ": truncated");
}

}  // namespace tse

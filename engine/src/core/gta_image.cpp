#include "tse/gta_image.h"

#include <sys/mman.h>

#include <cstring>
#include <fstream>
#include <vector>

#include "tse/cache.h"

namespace tse {

namespace {

struct Section {
    uint32_t va, vsize, raw, rawSize;
};

template <class T>
T at(const std::vector<char>& b, size_t o) {
    if (o + sizeof(T) > b.size()) fatal("GTA5_Enhanced.exe: truncated header");
    T v;
    std::memcpy(&v, b.data() + o, sizeof v);
    return v;
}

}  // namespace

void mapGtaImage(const std::string& gtaDir) {
    static bool mapped = false;
    if (mapped) return;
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
    Section rdata{}, data{};
    for (uint16_t i = 0; i < count; i++) {
        size_t s = pe + 24 + optSize + i * 40;
        char name[9] = {};
        std::memcpy(name, head.data() + s, 8);
        Section sec{at<uint32_t>(head, s + 12), at<uint32_t>(head, s + 8), at<uint32_t>(head, s + 20), at<uint32_t>(head, s + 16)};
        if (!std::strcmp(name, ".rdata") && !rdata.va) rdata = sec;
        if (!std::strcmp(name, ".data") && !data.va) data = sec;
    }
    if (!rdata.va || !data.va || data.va < rdata.va) fatal(path + ": .rdata/.data not found");
    uint64_t lo = kGtaImageBase + rdata.va, hi = (kGtaImageBase + data.va + data.vsize + 0xfff) & ~0xfffull;
    void* m = mmap(reinterpret_cast<void*>(lo), hi - lo, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (m != reinterpret_cast<void*>(lo)) fatal("cannot map the GTA image range");
    for (const Section& s : {rdata, data}) {
        in.seekg(s.raw);
        in.read(reinterpret_cast<char*>(kGtaImageBase + s.va), std::min(s.rawSize, s.vsize));
        if (!in) fatal(path + ": short read");
    }
    mapped = true;
}

}  // namespace tse

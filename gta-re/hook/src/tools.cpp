// In-process helpers for static analysis: image dump, native handler resolution, code checksums, memory peeks.
#include <cstdio>
#include <fstream>

#include "common.h"

// File layout: "TSDUMP01", u64 image base, u64 image size, then image_size bytes of the mapped image (pages that
// are not committed or not readable are written as zeros; their ranges are listed in the returned summary).
std::string dump_image(const std::string& path) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return "err cannot create " + path;
    uint64_t base = g_image_base, size = g_image_size;
    fwrite("TSDUMP01", 1, 8, f);
    fwrite(&base, 8, 1, f);
    fwrite(&size, 8, 1, f);
    std::vector<uint8_t> zeros(1 << 16);
    std::string holes;
    uint64_t a = base, end = base + size, zero_bytes = 0;
    while (a < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((void*)a, &mbi, sizeof mbi)) fatal("VirtualQuery failed at %llx", a);
        uint64_t rend = (uint64_t)mbi.BaseAddress + mbi.RegionSize;
        if (rend > end) rend = end;
        bool ok = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && mbi.Protect != 0;
        if (ok) {
            fwrite((void*)a, 1, rend - a, f);
        } else {
            for (uint64_t z = a; z < rend; z += zeros.size())
                fwrite(zeros.data(), 1, std::min<uint64_t>(zeros.size(), rend - z), f);
            char buf[64];
            snprintf(buf, sizeof buf, " %llx-%llx", (unsigned long long)(a - base), (unsigned long long)(rend - base));
            holes += buf;
            zero_bytes += rend - a;
        }
        a = rend;
    }
    fclose(f);
    char buf[128];
    snprintf(buf, sizeof buf, "ok base=%llx size=%llx zero_bytes=%llx holes=", (unsigned long long)base,
             (unsigned long long)size, (unsigned long long)zero_bytes);
    log("dumped image to %s: %s%s", path.c_str(), buf, holes.c_str());
    return buf + holes;
}

// rage::scrProgram fields used by InitNativeTables (YimMenuV2 src/types/script/scrProgram.hpp):
// +0x2C u32 native count, +0x40 u64* native entry points (hashes in, handler pointers out).
std::string init_natives(uint64_t rva, const std::string& in, const std::string& out) {
    std::ifstream f(in);
    if (!f) return "err cannot open " + in;
    std::vector<uint64_t> hashes;
    for (std::string line; std::getline(f, line);)
        if (!line.empty()) hashes.push_back(strtoull(line.c_str(), nullptr, 16));
    std::vector<uint64_t> table = hashes;
    alignas(16) uint8_t program[0x100] = {};
    *(uint32_t*)(program + 0x2C) = (uint32_t)table.size();
    *(uint64_t**)(program + 0x40) = table.data();
    auto fn = (void (*)(void*))(g_image_base + rva);
    log("InitNativeTables at rva %llx with %zu hashes", (unsigned long long)rva, hashes.size());
    fn(program);
    FILE* o = fopen(out.c_str(), "w");
    if (!o) return "err cannot create " + out;
    size_t in_image = 0;
    for (size_t i = 0; i < hashes.size(); i++) {
        uint64_t h = table[i];
        bool img = h >= g_image_base && h < g_image_base + g_image_size;
        in_image += img;
        fprintf(o, "%016llx %llx %d\n", (unsigned long long)hashes[i],
                (unsigned long long)(img ? h - g_image_base : h), img);
    }
    fclose(o);
    log("natives resolved: %zu of %zu inside the image", in_image, hashes.size());
    return "ok " + std::to_string(in_image) + "/" + std::to_string(hashes.size());
}

std::string crc_range(uint64_t rva, uint64_t size) {
    uint64_t a = g_image_base + rva;
    if (!readable(a, size)) return "err unreadable";
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint64_t i = 0; i < size; i++) h = (h ^ ((const uint8_t*)a)[i]) * 0x100000001b3ull;
    char buf[64];
    snprintf(buf, sizeof buf, "ok %016llx", (unsigned long long)h);
    return buf;
}

std::string peek(const std::string& expr, uint32_t size) {
    static const Ctx zero{};
    uint64_t a;
    std::vector<Term>* e = parse_expr(expr);
    bool ok = eval_expr(*e, zero, zero, &a);
    if (!ok || !readable(a, size)) return "err unreadable";
    std::string r = "ok ";
    char buf[32];
    snprintf(buf, sizeof buf, "%llx ", (unsigned long long)a);
    r += buf;
    for (uint32_t i = 0; i < size; i++) {
        snprintf(buf, sizeof buf, "%02x", ((const uint8_t*)a)[i]);
        r += buf;
    }
    return r;
}

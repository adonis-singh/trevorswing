// GTA's .ybn placement (src/physics/bounds, PlaceResource 0x9513d0 translated) against GTA's placed bounds: each
// resource's pages from the game file are put at the addresses GTA had them at in a memory dump
// (engine/tools/bound_pages.py), placed by the translation, and compared word by word with the game's pages. Words
// that hold image addresses compare as RVAs. The game's refcount of a bound (u32 +0x3c, raised when the bound
// enters the level, after the placement) is counted apart.
//   tse_bound_place_oracle <ybn> <system flags hex> <pages.tsbp> [<ybn> <flags> <pages> ...]
#include <sys/mman.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "gta_dump.h"
#include "../src/core/lifted/teb.h"
#include "../src/physics/bounds/bounds.h"

uint64_t G(uint64_t rva) { return gd::g_exe.base + rva; }
uint64_t liftCode(uint64_t p) { return p - gd::g_exe.base; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "bad target %#lx at %#lx\n", (unsigned long)target, (unsigned long)site);
    std::abort();
}
[[noreturn]] void liftUnreached(uint64_t rva) {
    std::fprintf(stderr, "unreached %#lx\n", (unsigned long)rva);
    std::abort();
}

namespace {

std::vector<uint8_t> readFile(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        std::fprintf(stderr, "no %s\n", path.c_str());
        std::exit(2);
    }
    std::vector<uint8_t> v;
    uint8_t buf[1 << 16];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) v.insert(v.end(), buf, buf + n);
    std::fclose(f);
    return v;
}

alignas(16) uint8_t g_stack[0x40000];

struct Counts {
    uint64_t equal = 0, image = 0, refcount = 0, differ = 0;
};

Counts placeAndCompare(const std::string& ybnPath, uint32_t flags, const std::string& pagesPath) {
    const auto ybn = readFile(ybnPath), want = readFile(pagesPath);
    if (want.size() < 24 || std::memcmp(want.data(), "TSBP0001", 8)) {
        std::fprintf(stderr, "%s: not a bound_pages.py file\n", pagesPath.c_str());
        std::exit(2);
    }
    uint64_t liveBase, count;
    std::memcpy(&liveBase, want.data() + 8, 8);
    std::memcpy(&count, want.data() + 16, 8);
    auto pages = tse::bounds::resourcePages(flags, 0);
    if (pages.size() != count) {
        std::fprintf(stderr, "%s: %zu pages from the flags, %lu in %s\n", ybnPath.c_str(), pages.size(),
                     (unsigned long)count, pagesPath.c_str());
        std::exit(2);
    }
    std::vector<const uint8_t*> gameBytes;
    size_t o = 24;
    for (auto& p : pages) {
        uint64_t rec[3];
        std::memcpy(rec, want.data() + o, sizeof rec);
        if (rec[0] != p.file || rec[1] != p.size || p.file - 0x50000000 + p.size > ybn.size()) {
            std::fprintf(stderr, "%s: page %#lx does not match %s\n", ybnPath.c_str(), (unsigned long)p.file,
                         pagesPath.c_str());
            std::exit(2);
        }
        p.memory = rec[2];
        gameBytes.push_back(want.data() + o + sizeof rec);
        o += sizeof rec + p.size;
        void* m = mmap(reinterpret_cast<void*>(p.memory), p.size, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (m != reinterpret_cast<void*>(p.memory)) {
            std::fprintf(stderr, "cannot map %#lx\n", (unsigned long)p.memory);
            std::exit(2);
        }
        std::memcpy(m, ybn.data() + (p.file - 0x50000000), p.size);
    }
    alignas(16) static uint8_t map[tse::bounds::kResourceMapSize];
    tse::bounds::buildResourceMap(map, pages);
    std::memset(g_stack, 0, sizeof g_stack);
    tse::bounds::placeResource(reinterpret_cast<uint64_t>(g_stack) + sizeof g_stack - 0x1000 - 8,
                               reinterpret_cast<uint64_t>(map));
    Counts c;
    int shown = 0;
    for (size_t i = 0; i < pages.size(); ++i) {
        const auto* got = reinterpret_cast<const uint8_t*>(pages[i].memory);
        for (uint64_t w = 0; w < pages[i].size; w += 8) {
            uint64_t a, b;
            std::memcpy(&a, got + w, 8);
            std::memcpy(&b, gameBytes[i] + w, 8);
            const bool imageWord = b - liveBase < gd::g_exe.size && a - gd::g_exe.base == b - liveBase;
            uint64_t vt = 0;
            if (w >= 0x38) std::memcpy(&vt, got + w - 0x38, 8);
            const bool refWord = (uint32_t)a == (uint32_t)b && vt - gd::g_exe.base < gd::g_exe.size;
            if (a == b) c.equal++;
            else if (imageWord) c.image++;
            else if (refWord) c.refcount++;
            else {
                c.differ++;
                if (shown++ < 40)
                    std::printf("  %s file %#lx: translation %#018lx game %#018lx\n", ybnPath.c_str(),
                                (unsigned long)(pages[i].file + w), (unsigned long)a, (unsigned long)b);
            }
        }
        munmap(reinterpret_cast<void*>(pages[i].memory), pages[i].size);
    }
    std::printf("%s: %zu pages, words equal %lu, image addresses %lu, bound refcounts %lu, differ %lu\n",
                ybnPath.c_str(), pages.size(), (unsigned long)c.equal, (unsigned long)c.image,
                (unsigned long)c.refcount, (unsigned long)c.differ);
    return c;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4 || (argc - 1) % 3) {
        std::fprintf(stderr, "usage: %s <ybn> <system flags hex> <pages.tsbp> [...]\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    gd::load_images(TSE_GTA_DUMP);
    gTlsBlock[0x638] = 1;
    useTls(reinterpret_cast<uint64_t>(gTlsBlock));
    uint64_t differ = 0, words = 0;
    for (int i = 1; i < argc; i += 3) {
        const Counts c = placeAndCompare(argv[i], std::strtoul(argv[i + 1], nullptr, 16), argv[i + 2]);
        differ += c.differ;
        words += c.equal + c.image + c.refcount + c.differ;
    }
    std::printf("bound_place: %lu words, %lu differ -> %s\n", (unsigned long)words, (unsigned long)differ,
                differ ? "FAIL" : "PASS");
    return differ ? 1 : 0;
}

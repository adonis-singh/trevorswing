#include "tse/physics_bounds.h"
#include "tse/traffic.h"
#include "tse/native_teb.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/runtime.h"

namespace tse::bounds {

namespace {

#include "lifted/9513d0.inc"

void addPages(std::vector<ResourcePage>& out, uint32_t flags, uint64_t file) {
    const uint64_t base = 0x200ull << (flags & 0xf);
    const uint32_t counts[9] = {(flags >> 4) & 1,  (flags >> 5) & 3,  (flags >> 7) & 0xf,
                                (flags >> 11) & 0x3f, (flags >> 17) & 0x7f, (flags >> 24) & 1,
                                (flags >> 25) & 1, (flags >> 26) & 1, (flags >> 27) & 1};
    for (int i = 0; i < 9; ++i)
        for (uint32_t k = 0; k < counts[i]; ++k) {
            out.push_back({file, base << (8 - i), 0});
            file += base << (8 - i);
        }
}

}  // namespace

std::vector<ResourcePage> resourcePages(uint32_t systemFlags, uint32_t graphicsFlags) {
    std::vector<ResourcePage> pages;
    addPages(pages, systemFlags, 0x50000000);
    addPages(pages, graphicsFlags, 0x60000000);
    return pages;
}

void buildResourceMap(uint8_t* map, const std::vector<ResourcePage>& pages) {
    if (pages.size() > kResourceMapPages) {
        std::fprintf(stderr, "resource with %zu pages, GTA's map holds %zu\n", pages.size(), kResourceMapPages);
        std::abort();
    }
    std::memset(map, 0, kResourceMapSize);
    uint8_t system = 0, graphics = 0;
    for (const ResourcePage& p : pages) (p.file < 0x60000000 ? system : graphics)++;
    map[0] = system;
    map[1] = graphics;
    std::memcpy(map + 8, &pages.at(0).memory, 8);
    for (size_t i = 0; i < pages.size(); ++i) {
        const uint64_t chunk[3] = {pages[i].file, pages[i].memory, pages[i].size};
        std::memcpy(map + 0x10 + 0x18 * i, chunk, sizeof chunk);
    }
}

void runBounds(LiftCpu& cpu, uint64_t target, uint64_t actualTeb) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(actualTeb));
    switch (liftCode(target)) {
    case 0x9513d0: f9513d0::lift_9513d0(cpu); return;
    case 0x93a450: f9513d0::lift_93a450(cpu); return;
    default: liftBadTarget(0, liftCode(target));
    }
}

}  // namespace tse::bounds

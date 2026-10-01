// Loaded in-region HD entities whose collision bound has untyped parts (no composite type or include flags).
// Output one line per entity: `dynamic name x y z archetypeFlags entityFlags lodDist priority ymap` (dynamic =
// archetype flag 0x20000).
// Usage: tse_untyped_props <cache> <ipl_active.txt>
#include <cstdio>

#include "tse/physics.h"

using namespace tse;

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_untyped_props <cache> <ipl_active.txt>");
    Cache c(argv[1]);
    auto groups = readIplGroups(argv[2]);
    WorldView w(c, groups);
    auto bounds = c.collision.get<fmt::Bound>("bounds");
    auto parts = c.collision.get<fmt::BoundPart>("parts");
    for (const fmt::Entity& e : w.entities) {
        const fmt::Archetype& a = w.archetypes[e.archetype];
        if (!(e.flags2 & fmt::EntInRegion) || !w.loaded(e) || a.collision == fmt::kNone || (e.flags & 4)) continue;
        if (e.lodLevel != 0 && e.lodLevel != 5) continue;
        const fmt::Bound& b = bounds[a.collision];
        bool untyped = false;
        for (uint32_t p = b.partStart; p < b.partStart + b.partCount; p++) untyped |= !parts[p].typeFlags && !parts[p].includeFlags;
        if (untyped)
            std::printf("%d %s %.3f %.3f %.3f %08x %08x %.1f %u %s\n", a.flags & 0x20000 ? 1 : 0, c.world.str(a.name), e.pos[0],
                        e.pos[1], e.pos[2], a.flags, e.flags, e.lodDist, e.priority, c.world.str(w.ymaps[e.ymap].name));
    }
}

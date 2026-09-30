// Instantiates cache collision in world space through the runtime code (tse::appendCollisionTriangles):
// every static bound, and every in-region entity whose archetype has collision (unscaled, as GTA's physics and the
// Phase 1 extraction place bounds). Writes <out>/collision_world.f32 (9 floats per triangle) and
// <out>/collision_index.tsv (one row per record) for engine/tools/verify_collision.py.
#include <cstdio>
#include <string>
#include <vector>

#include "tse/cache.h"
#include "tse/world.h"

using namespace tse;

int main(int argc, char** argv) {
    Cache c(argc > 1 ? argv[1] : "data/engine/cache");
    std::string out = argc > 2 ? argv[2] : "data/engine/verify";
    WorldView w(c, {});
    auto bounds = c.collision.get<fmt::Bound>("bounds");
    std::vector<float> tris;
    FILE* idx = std::fopen((out + "/collision_index.tsv").c_str(), "w");
    if (!idx) fatal("cannot write " + out);
    std::fprintf(idx, "kind\tname\tx\ty\tz\tflags\ttri_start\ttri_count\tbox\tsphere\tcapsule\tcylinder\tdisc\n");
    auto row = [&](const char* kind, const char* name, const float* p, uint32_t flags, uint32_t b, const Mat34& m) {
        size_t start = tris.size() / 9;
        PrimCounts pc;
        uint32_t n = appendCollisionTriangles(c, b, m, tris, pc);
        std::fprintf(idx, "%s\t%s\t%.4f\t%.4f\t%.4f\t%u\t%zu\t%u\t%u\t%u\t%u\t%u\t%u\n", kind, name, p[0], p[1], p[2], flags, start, n, pc.box,
                     pc.sphere, pc.capsule, pc.cylinder, pc.disc);
    };
    const float zero[3] = {0, 0, 0};
    for (uint32_t b = 0; b < bounds.size(); b++)
        if (bounds[b].kind == fmt::BoundStatic) row("ybn", c.collision.str(bounds[b].name), zero, bounds[b].flags, b, Mat34::identity());
    for (const auto& e : w.entities) {
        const auto& a = w.archetypes[e.archetype];
        if (!(e.flags2 & fmt::EntInRegion) || a.collision == fmt::kNone) continue;
        row("entity", c.world.str(a.name), e.pos, e.flags, a.collision, entityMatrix(e, false));
    }
    std::fclose(idx);
    FILE* f = std::fopen((out + "/collision_world.f32").c_str(), "wb");
    std::fwrite(tris.data(), sizeof(float), tris.size(), f);
    std::fclose(f);
    std::printf("%zu triangles\n", tris.size() / 9);
    return 0;
}

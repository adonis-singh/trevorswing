// Segment queries against the engine collision world. Input lines: `ax ay az bx by bz flags options` (GTA LOS probe
// include flags, -1 = all, and options); output one line per input: `hit=0` or `hit=1 pos=x,y,z normal=x,y,z t=.. material=NAME
// bound=NAME entity=ARCHETYPE|- type=PART_TYPE_FLAGS include=PART_INCLUDE_FLAGS prim=part|tri|box|.. back=0|1`.
// Usage: tse_ray <cache> <ipl_active.txt> [xmin ymin xmax ymax] < rays.txt   (the box: the collision world of that
// xy box only, as the Phase 1 host streams it)
#include <chrono>
#include <cstdio>
#include <string>

#include "tse/physics.h"

using namespace tse;

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_ray <cache> <ipl_active.txt> < rays");
    Cache c(argv[1]);
    auto groups = readIplGroups(argv[2]);
    WorldView w(c, groups);
    auto t0 = std::chrono::steady_clock::now();
    std::array<float, 4> xy = {-INFINITY, -INFINITY, INFINITY, INFINITY};
    if (argc == 7)
        for (int i = 0; i < 4; i++) xy[i] = std::stof(argv[3 + i]);
    CollisionWorld cw(c, w, groups, xy);
    auto t1 = std::chrono::steady_clock::now();
    std::fprintf(stderr, "collision world: %zu instances, %zu primitives, %.2f s\n", cw.instances().size(), cw.primCount(),
                 std::chrono::duration<double>(t1 - t0).count());
    float a[3], b[3];
    int flags, opts;
    size_t n = 0;
    const char* polyNames[] = {"tri", "box", "sphere", "capsule", "cylinder"};
    while (std::scanf("%f %f %f %f %f %f %d %d", &a[0], &a[1], &a[2], &b[0], &b[1], &b[2], &flags, &opts) == 8) {
        CollisionHit h;
        n++;
        if (!cw.segment({a[0], a[1], a[2]}, {b[0], b[1], b[2]}, losProbe(flags, opts), h)) {
            std::printf("hit=0\n");
            std::fflush(stdout);
            continue;
        }
        const auto& in = cw.instances()[h.instance];
        const auto& part = c.collision.get<fmt::BoundPart>("parts")[h.part];
        std::string ent = h.entity < 0 ? "-" : c.world.str(w.archetypes[w.entities[h.entity].archetype].name);
        float facing = h.normal.x * (b[0] - a[0]) + h.normal.y * (b[1] - a[1]) + h.normal.z * (b[2] - a[2]);
        std::printf("hit=1 pos=%.4f,%.4f,%.4f normal=%.4f,%.4f,%.4f t=%.6f material=%s bound=%s entity=%s type=0x%08x include=0x%08x "
                    "prim=%s back=%d polyidx=%u\n",
                    h.pos.x, h.pos.y, h.pos.z, h.normal.x, h.normal.y, h.normal.z, h.t, cw.materialName(h.materialType), cw.boundName(in.bound),
                    ent.c_str(), part.typeFlags, part.includeFlags,
                    h.poly == fmt::kNone ? "part" : polyNames[c.collision.get<fmt::BoundPoly>("polys")[h.poly].type], facing > 0, h.poly);
        std::fflush(stdout);
    }
    auto t2 = std::chrono::steady_clock::now();
    std::fprintf(stderr, "%zu rays, %.1f us/ray\n", n, n ? std::chrono::duration<double, std::micro>(t2 - t1).count() / n : 0.0);
    return 0;
}

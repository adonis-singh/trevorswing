// Segment queries against the engine collision world. Input lines: `ax ay az bx by bz flags options` (GTA LOS probe
// include flags, -1 = all, and options); output one line per input: `hit=0` or `hit=1 pos=x,y,z normal=x,y,z t=.. material=NAME
// bound=NAME entity=ARCHETYPE|-`.
// Usage: tse_ray <cache> <ipl_active.txt> < rays.txt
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
    CollisionWorld cw(c, w, groups);
    auto t1 = std::chrono::steady_clock::now();
    std::fprintf(stderr, "collision world: %zu instances, %zu primitives, %.2f s\n", cw.instances().size(), cw.primCount(),
                 std::chrono::duration<double>(t1 - t0).count());
    float a[3], b[3];
    int flags, opts;
    size_t n = 0;
    while (std::scanf("%f %f %f %f %f %f %d %d", &a[0], &a[1], &a[2], &b[0], &b[1], &b[2], &flags, &opts) == 8) {
        CollisionHit h;
        n++;
        if (!cw.segment({a[0], a[1], a[2]}, {b[0], b[1], b[2]}, losProbe(flags, opts), h)) {
            std::printf("hit=0\n");
            continue;
        }
        const auto& in = cw.instances()[h.instance];
        std::string ent = h.entity < 0 ? "-" : c.world.str(w.archetypes[w.entities[h.entity].archetype].name);
        std::printf("hit=1 pos=%.4f,%.4f,%.4f normal=%.4f,%.4f,%.4f t=%.6f material=%s bound=%s entity=%s\n", h.pos.x, h.pos.y, h.pos.z,
                    h.normal.x, h.normal.y, h.normal.z, h.t, cw.materialName(h.materialType), cw.boundName(in.bound), ent.c_str());
    }
    auto t2 = std::chrono::steady_clock::now();
    std::fprintf(stderr, "%zu rays, %.1f us/ray\n", n, n ? std::chrono::duration<double, std::micro>(t2 - t1).count() / n : 0.0);
    return 0;
}

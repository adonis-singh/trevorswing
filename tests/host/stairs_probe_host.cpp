// The host's map queries on a staircase (tse::hostRay / hostRays / hostCapsuleCast, EngineWorld, what GtaWorld answers msm2host::World with):
// GTA lays an invisible ramp (collision type MapStairs) over a staircase's tread boxes that its peds walk up. A query meets it only with
// World::stairs (the hero's mover and the stairs smoothing set it); without, the tread boxes answer, as the shape tests do.
// The staircase at 285,-300 (hw1_24_0.ybn, GTA space): treads 0.3 m deep, risers 0.22 m, the ramp 34 degrees at x = 285.3 over
// y = -300 .. -293.8, 0.06 .. 0.26 m above the tread tops (tse_ray, flags 1 and -1).
//   stairs_probe_host <engine cache (cache_host_world)> <volumes.tsvol>
#include <cmath>
#include <cstdio>
#include <vector>

#include "coords.h"
#include "engine_world.h"
#include "recording.h"

using namespace msm2host;

namespace {

Vec3 at(float x, float y, float z) { return toMsm2(GVec{x, y, z}); }

}  // namespace

int main(int argc, char** argv) {
    ts::Checker k{"stairs probe host"};
    if (argc != 3) {
        std::fprintf(stderr, "usage: stairs_probe_host <engine cache> <volumes.tsvol>\n");
        return 2;
    }
    const std::unordered_set<std::string> none;  // no IPL group gates this ybn
    tse::Cache cache(argv[1]);
    tse::WorldView view(cache, none);
    tse::CollisionWorld collision(cache, view, none, {270.0f, -320.0f, 300.0f, -280.0f});
    tse::EngineWorld world(collision, argv[2]);

    // A ray down at (285.3, y): the treads (steps y: 50.1267, 50.3425, 50.5618, 50.7834 at y = -297.9 .. -297.0) or the ramp over them.
    int rampAbove = 0, same = 0;
    for (float y = -299.6f; y <= -294.0f; y += 0.2f) {
        RayHit steps{}, ramp{};
        world.stairs = false;
        const bool s = world.ray(at(285.3f, y, 60.0f), at(285.3f, y, 40.0f), steps);
        world.stairs = true;
        const bool r = world.ray(at(285.3f, y, 60.0f), at(285.3f, y, 40.0f), ramp);
        k.eq_u32(s && r, 1, "a ray down the staircase hits", 0);
        if (!s || !r) continue;
        k.eq_u32(ramp.pos.y >= steps.pos.y - 1e-4f, 1, "the stair slopes only add: the ray is never lower with them", 0);
        rampAbove += ramp.pos.y > steps.pos.y + 0.02f;
        same += std::fabs(ramp.pos.y - steps.pos.y) <= 0.02f;
    }
    world.stairs = false;
    RayHit steps{}, ramp{};
    world.ray(at(285.3f, -297.0f, 60.0f), at(285.3f, -297.0f, 40.0f), steps);
    world.stairs = true;
    world.ray(at(285.3f, -297.0f, 60.0f), at(285.3f, -297.0f, 40.0f), ramp);
    std::printf("y = -297: tread %.4f, ramp %.4f (normal y %.3f); %d of the rays hit the ramp above a tread, %d the tread\n", steps.pos.y, ramp.pos.y,
                ramp.normal.y, rampAbove, same);
    k.eq_u32(std::fabs(steps.pos.y - 50.5618f) < 0.005f, 1, "the tread top at y = -297 (stairs off)", 0);
    k.eq_u32(std::fabs(ramp.pos.y - 50.8246f) < 0.005f, 1, "the ramp over it at y = -297 (stairs on)", 0);
    k.eq_u32(ramp.normal.y > 0.8f && ramp.normal.y < 0.86f, 1, "the ramp's normal is 34 degrees", 0);
    k.eq_u32(steps.normal.y > 0.99f, 1, "the tread's normal is up", 0);
    k.eq_u32(rampAbove >= 15, 1, "most of the staircase's rays meet the ramp above the treads", 0);

    // The same through the multi-hit and cast queries: ground off the staircase is the same either way.
    RayHit flat0{}, flat1{};
    world.stairs = false;
    world.ray(at(285.3f, -305.0f, 60.0f), at(285.3f, -305.0f, 40.0f), flat0);
    world.stairs = true;
    world.ray(at(285.3f, -305.0f, 60.0f), at(285.3f, -305.0f, 40.0f), flat1);
    k.eq_u32(flat1.pos.y == flat0.pos.y, 1, "flat ground before the staircase is the same", 0);

    std::vector<RayHit> h0, h1;
    world.stairs = false;
    world.rays(at(285.3f, -297.0f, 60.0f), at(285.3f, -297.0f, 40.0f), 1, 0, h0);
    world.stairs = true;
    world.rays(at(285.3f, -297.0f, 60.0f), at(285.3f, -297.0f, 40.0f), 1, 0, h1);
    k.eq_u32(!h0.empty() && !h1.empty() && h1[0].pos.y > h0[0].pos.y + 0.2f, 1, "rays() follows World::stairs", 0);
    h0.clear(), h1.clear();
    world.stairs = false;
    world.sweeps(at(285.3f, -297.0f, 52.5f), at(285.3f, -297.0f, 50.0f), 0.3f, 1, 0, h0);
    world.stairs = true;
    world.sweeps(at(285.3f, -297.0f, 52.5f), at(285.3f, -297.0f, 50.0f), 0.3f, 1, 0, h1);
    k.eq_u32(!h0.empty() && !h1.empty() && h1[0].dist < h0[0].dist - 0.05f, 1, "sweeps() meets the ramp earlier than the treads", 0);
    RayHit c0{}, c1{};
    world.stairs = false;
    const bool a0 = world.capsuleCast(at(285.3f, -297.0f, 52.5f), at(285.3f, -297.0f, 53.3f), 0.3f, at(0.0f, 0.0f, -2.5f), c0);
    world.stairs = true;
    const bool a1 = world.capsuleCast(at(285.3f, -297.0f, 52.5f), at(285.3f, -297.0f, 53.3f), 0.3f, at(0.0f, 0.0f, -2.5f), c1);
    k.eq_u32(a0 && a1 && c1.dist < c0.dist - 0.05f, 1, "capsuleCast() meets the ramp earlier than the treads", 0);
    return k.report();
}

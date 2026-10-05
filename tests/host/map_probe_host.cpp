// The host's map queries (tse::hostCapsuleCast / hostRay, what GtaWorld and EngineWorld answer msm2host::World with)
// against GTA's collision where a swing left the street: sbs-perch-c5-20261005-101822 (web_wings_perch), Trevor's
// path at rows 220..224 runs into bt1_02_0.ybn's storefront (GLASS_BULLETPROOF, a SEE_THROUGH material) under a
// concrete lintel. The hero mover's standing body (ends 0.86 and 1.3 m along up from the feet, radius 0.4) cast along
// that path must stop at the glass, and a ray at the hero's waist must hit it: GTA's peds collide with it. With a
// shape test's options 7 both passed through and Trevor swung into the building (row 223 on).
//   map_probe_host <engine cache> <ipl_active.txt>
#include <cmath>
#include <cstdio>

#include "coords.h"
#include "engine_world.h"
#include "recording.h"

using namespace msm2host;

int main(int argc, char** argv) {
    ts::Checker k{"map probe host"};
    if (argc != 3) {
        std::fprintf(stderr, "usage: map_probe_host <engine cache> <ipl_active.txt>\n");
        return 2;
    }
    const auto groups = tse::readIplGroups(argv[2]);
    tse::Cache cache(argv[1]);
    tse::WorldView view(cache, groups);
    tse::CollisionWorld collision(cache, view, groups);
    // GTA ped origins (1 m above the feet) at rows 220 and 224 of the GTA run (sbs_web_wings_perch.csv frames 15562,
    // 15566).
    const GVec from{-378.7149f, -157.6045f, 43.6043f - kPedOrigin}, to{-381.5294f, -159.6816f, 43.4465f - kPedOrigin};
    const Vec3 a = toMsm2(from), b = toMsm2(to), up{0.0f, 1.0f, 0.0f};
    RayHit body{};
    const bool bodyHit = tse::hostCapsuleCast(collision, a + up * 0.86f, a + up * 1.3f, 0.4f, b - a, body);
    const GVec bp = toGta(body.pos);
    std::printf("body cast: hit %d at (%.3f %.3f %.3f) normal (%.3f %.3f %.3f) after %.3f of %.3f m\n", bodyHit, bp.x,
                bp.y, bp.z, toGta(body.normal).x, toGta(body.normal).y, toGta(body.normal).z, body.dist,
                length(b - a));
    // The storefront's face: GTA x = -380.88 at y = -159.23, normal (0.866, 0.5) (tse_ray).
    const float glass = (bp.x + 380.8811f) * 0.8661f + (bp.y + 159.2306f) * 0.4999f;
    k.eq_u32(bodyHit && std::fabs(glass) < 0.01f, 1, "the body stops at the storefront glass", 0);
    RayHit ray{};
    const Vec3 waist = up * 1.0f;
    const bool rayHit = tse::hostRay(collision, a + waist, b + waist, ray);
    const GVec rp = toGta(ray.pos);
    std::printf("waist ray: hit %d at (%.3f %.3f %.3f)\n", rayHit, rp.x, rp.y, rp.z);
    k.eq_u32(rayHit && std::fabs((rp.x + 380.8811f) * 0.8661f + (rp.y + 159.2306f) * 0.4999f) < 0.01f, 1,
             "a ray at the waist hits the glass", 0);
    return k.report();
}

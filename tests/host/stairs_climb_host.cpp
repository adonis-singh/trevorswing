// The hosted hero on a staircase through the whole traversal (msm2host::makePorted, as the plugin and tse_game run it) over a box world with
// GTA's two layers on a staircase: the tread boxes, and the stair slope, a ramp over them that only World::stairs queries meet (the hero's
// mover and the stairs smoothing set it; engine/src/traversal/engine_world.cpp). The ramp is 0.02 m over the noses.
//   up3: three risers of 0.2 m, treads 0.4 m (Legion Square's steps: the smoothing's three-riser rule never engages there)
//   up7: seven risers of 0.2 m, treads 0.3 m (285,-300 has 0.22 m risers, a ramp of 34 degrees)
//   down7: the same staircase down.
// Walking at the stick's 0.43 and 0.61 (about 1 and 2.5 m/s here), jogging at 0.8: the drawn body (Output::pos) must climb with at most one standing
// frames between 0.15 m above its start and 0.15 m under its end, no step above 1.9 times the mean slope per frame plus 4 mm, and never against the travel
// (the tread boxes alone: 18, 7 and 6 standing frames on up3 walk, up7 walk and up3 stroll);
// with the stair slope out of reach of the mover (a mutant of the wiring) the mover follows every tread and these fail.
// And the run clip's cycle: on the stairs the graph's slope variable must not collapse the layer instance's duration (2.1 s flat, 0.034 s at 30 degrees
// and over: its phase then ran 0.745 of a cycle a frame and the legs strobed): its phase step is under 0.05 a frame while the instance stands.
//   stairs_climb_host <the groundexit fixture's tuning/high_swings.tst> <data/anim/graph>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "../common/box_queries.h"
#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"

using namespace msm2host;

namespace {

constexpr Vec3 kOrigin{8000.0f, 0.0f, 8000.0f};
Vec3 at(float x, float y, float z) { return {kOrigin.x + x, kOrigin.y + y, kOrigin.z + z}; }

using Box = boxq::Box;

// A finite plane (the stair slope): points p with n . (p - p0) = 0, z between zLo and zHi, |x| < 3.
struct Ramp {
    Vec3 p0, n;
    float zLo, zHi;
    float dist(const Vec3& p) const { return n.x * (p.x - p0.x) + n.y * (p.y - p0.y) + n.z * (p.z - p0.z); }
    bool inside(const Vec3& p) const { return p.z >= kOrigin.z + zLo && p.z <= kOrigin.z + zHi && std::fabs(p.x - p0.x) < 3.0f; }
    // The sphere r along a-b meets the plane from above (a start under it does not hit).
    bool cast(const Vec3& a, const Vec3& b, float r, RayHit& h) const {
        const float d0 = dist(a), d1 = dist(b);
        if (d0 < r || d1 >= r) return false;
        const float t = (d0 - r) / (d0 - d1);
        const Vec3 c = {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), a.z + t * (b.z - a.z)};
        if (!inside(c)) return false;
        h = {};
        h.normal = n;
        h.pos = {c.x - n.x * r, c.y - n.y * r, c.z - n.z * r};
        h.dist = t * std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
        return true;
    }
};

class StairWorld final : public World {
public:
    std::vector<Box> boxes;
    Ramp ramp;
    bool slope = true;  // the stair slope exists (the mutant of the engine: never)

    bool ramps() const { return stairs && slope; }
    void gather(Vec3, float, std::vector<Volume>&) override {}
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return sweep(a, b, 0.0f, hit); }
    bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
        std::vector<RayHit> h;
        sweeps(a, b, r, 1, 0, h);
        if (h.empty()) return false;
        hit = h[0];
        return true;
    }
    bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
        std::vector<RayHit> h;
        capsuleCasts(a, b, r, move, 1, 0, h);
        if (h.empty()) return false;
        hit = h[0];
        return true;
    }
    void rays(Vec3 a, Vec3 b, uint16_t n, uint16_t mask, std::vector<RayHit>& out) override { sweeps(a, b, 0.0f, n, mask, out); }
    void sweeps(Vec3 a, Vec3 b, float r, uint16_t n, uint16_t mask, std::vector<RayHit>& out) override {
        boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::cast(&x, &x + 1, a, b, r, h); });
        RayHit h{};
        if (ramps() && ramp.cast(a, b, r, h) && World::meets(h, mask)) add(out, n, h);
    }
    void capsuleCasts(Vec3 a, Vec3 b, float r, Vec3 move, uint16_t n, uint16_t mask, std::vector<RayHit>& out) override {
        boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::capsule(x, a, b, r, move, h); });
        RayHit h{}, g{};
        const Vec3 a2 = {a.x + move.x, a.y + move.y, a.z + move.z}, b2 = {b.x + move.x, b.y + move.y, b.z + move.z};
        const bool ha = ramps() && ramp.cast(a, a2, r, h), hb = ramps() && ramp.cast(b, b2, r, g);
        if (hb && (!ha || g.dist < h.dist)) h = g;
        if ((ha || hb) && World::meets(h, mask)) add(out, n, h);
    }
    void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
        out.clear();
        for (const Box& x : boxes) {
            RayHit h{};
            if (boxq::touch(x, c, r, h)) out.push_back(h);
        }
        const float d = ramp.dist(c);
        if (ramps() && ramp.inside(c) && d > -r && d < r) {
            RayHit h{};
            h.normal = ramp.n;
            h.pos = {c.x - ramp.n.x * d, c.y - ramp.n.y * d, c.z - ramp.n.z * d};
            h.dist = std::fabs(d);
            out.push_back(h);
        }
    }
    Mat4 entityTransform(int) override { std::abort(); }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}

private:
    static void add(std::vector<RayHit>& out, uint16_t n, const RayHit& h) {
        if (out.size() < n) {
            out.push_back(h);
            return;
        }
        auto far = out.begin();
        for (auto it = out.begin(); it != out.end(); ++it)
            if (it->dist > far->dist) far = it;
        if (h.dist < far->dist) *far = h;
    }
};

// Floor at 0 for z < 0, `risers` treads of depth `tread` and height `rise` from z = 0, the landing on top; the ramp one tread before the first
// riser to the last nose, 0.02 m over the noses (GTA's: 0.016 .. 0.06 m over them).
StairWorld stairWorld(float x, int risers, float rise, float tread) {
    StairWorld w;
    w.slope = std::getenv("STAIRS_NO_SLOPE") == nullptr;  // the engine without the stair slopes (the mutant)
    w.boxes.push_back({at(x - 60, -1, -60), at(x + 60, 0, 0)});
    for (int i = 0; i < risers; ++i) w.boxes.push_back({at(x - 3, 0, i * tread), at(x + 3, (i + 1) * rise, (i + 1) * tread)});
    const float top = risers * rise, run = risers * tread;
    w.boxes.push_back({at(x - 60, 0, run), at(x + 60, top, run + 30)});
    const float len = std::sqrt(tread * tread + rise * rise);
    w.ramp = {at(x, 0.02f, -tread), {0.0f, tread / len, -rise / len}, -tread, run - tread};
    return w;
}

Mat4 cameraAt(const Vec3& p) { return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {p.x, p.y, p.z, 1}}}; }

int fails = 0;
void check(bool ok, const char* name, const char* what, double got) {
    if (!ok) {
        ++fails;
        std::printf("FAIL %s: %s (%g)\n", name, what, got);
    }
}

// Runs the traversal on the staircase; `ly` the stick's forward (negative: back, the hero turned round on the top first is not needed: the
// down run starts at the top facing -z).
void climb(const char* name, const char* tuning, const char* graph, StairWorld& world, float startZ, float startY, float heading, float ly, int frames,
           float x, float yLo, float yHi) {  // the climb between yLo + 0.15 and yHi - 0.15 m: the ramp's own entry and exit are the mover's
    GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
    auto traversal = makePorted(tuning, anim);
    const Vec3 fwd = {0.0f, 0.0f, heading > 90.0f ? -1.0f : 1.0f};
    Mat4 camera = cameraAt(at(x, startY + 2.0f, startZ - 4.0f * fwd.z));
    if (fwd.z < 0.0f) camera.r[0].x = -1.0f, camera.r[2].z = -1.0f;  // looking along -z
    Seed seed{at(x, startY + 0.3f + kPedOrigin, startZ), {0, 0, 0}, fwd, camera, 0.0f, 0.0f};
    traversal->enter(seed, world);
    Observed observed{seed.pos, seed.vel};
    std::vector<float> y, z, phase, duration;
    std::vector<uint32_t> handle;
    std::string state;
    for (int f = 0; f < frames; ++f) {
        Pad p;
        if (f > 60) p.lx = 0.0f, p.ly = ly;
        const Output out = traversal->step(1.0f / 60.0f, 1.0 / 60.0, p, observed, world);
        observed = {out.pos, out.vel};
        y.push_back(out.pos.y - kOrigin.y - kPedOrigin);
        z.push_back(out.pos.z - kOrigin.z);
        const auto* layer = anim.hero().Current(0);
        phase.push_back(layer ? layer->phase : 0.0f);
        duration.push_back(layer ? layer->duration : 0.0f);
        handle.push_back(layer ? layer->handle : 0u);
        state = out.state;
    }
    // The frames on the stairs: feet between yLo and yHi, moving.
    std::vector<float> dz;
    int first = -1, last = -1;
    for (int f = 1; f < frames; ++f) {
        if (y[f] > yLo + 0.15f && y[f] < yHi - 0.15f && std::fabs(z[f] - z[f - 1]) > 0.002f) {
            if (first < 0) first = f;
            last = f;
        }
    }
    check(first >= 0 && last - first >= 8, name, "frames on the stairs", last - first);
    if (first < 0) return;
    float sum = 0.0f, worst = 0.0f, against = 0.0f;
    int still = 0;
    const float sign = yHi > yLo && y[last] > y[first] ? 1.0f : -1.0f;
    for (int f = first; f <= last; ++f) {
        const float d = (y[f] - y[f - 1]) * sign;
        dz.push_back(d);
        sum += d;
        still += std::fabs(d) < 0.001f;
        against = std::fmin(against, d);
    }
    const float mean = sum / dz.size();
    for (float d : dz) worst = std::fmax(worst, d);
    if (std::getenv("STAIRS_DUMP")) for (int f = first - 3; f <= last + 3; ++f) std::printf("  %d z %.3f y %.4f dy %.4f\n", f, z[f], y[f], y[f] - y[f - 1]);
    std::printf("%s: %d frames on the stairs, mean %.4f max %.4f min %.4f, %d still\n", name, int(dz.size()), mean, worst, *std::min_element(dz.begin(), dz.end()), still);
    check(still <= 1, name, "at most one standing frame (the treads give 6 .. 18)", still);
    check(worst <= 1.9f * mean + 0.004f, name, "no step above 1.9 x the mean slope", worst);
    check(against > -0.004f, name, "never against the travel", against);
    float stepMax = 0.0f, durMin = 1e9f;
    for (int f = first; f <= last; ++f) {
        durMin = std::fmin(durMin, duration[f]);
        if (handle[f] != handle[f - 1] || handle[f] == 0) continue;
        float d = phase[f] - phase[f - 1];
        d -= std::floor(d);
        stepMax = std::fmax(stepMax, std::fmin(d, 1.0f - d));  // a step either way round the cycle
    }
    std::printf("  run clip: phase step max %.4f, instance duration min %.3f\n", stepMax, durMin);
    check(stepMax < 0.05f, name, "the run clip's phase step per frame (the slope variable collapses its duration)", stepMax);
    check(durMin > 0.5f, name, "the run instance's duration stays over half a second", durMin);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: stairs_climb_host <tuning.tst> <data/anim/graph>\n");
        return 2;
    }
    ts::set_game_mxcsr();
    struct Stick {
        const char* name;
        float ly;
    } sticks[] = {{"walk", 0.43f}, {"stroll", 0.61f}, {"jog", 0.8f}};
    int region = 0;
    for (const Stick& s : sticks) {
        {
            StairWorld w3 = stairWorld(100.0f * region, 3, 0.2f, 0.4f);
            climb((std::string("up3 ") + s.name).c_str(), argv[1], argv[2], w3, -1.0f, 0.0f, 0.0f, s.ly, 520, 100.0f * region, 0.0f, 0.6f);
        }
        {
            StairWorld w7 = stairWorld(100.0f * region, 7, 0.2f, 0.3f);
            climb((std::string("up7 ") + s.name).c_str(), argv[1], argv[2], w7, -1.0f, 0.0f, 0.0f, s.ly, 520, 100.0f * region, 0.0f, 1.4f);
        }
        {
            StairWorld w7 = stairWorld(100.0f * region, 7, 0.2f, 0.3f);
            climb((std::string("down7 ") + s.name).c_str(), argv[1], argv[2], w7, 3.2f, 1.4f, 180.0f, s.ly, 520, 100.0f * region, 0.0f, 1.4f);
        }
        ++region;
    }
    std::printf("%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}

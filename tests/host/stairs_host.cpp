// The hosted hero's stairs smoothing (gta/plugin/src/msm2host/stairs.{h,cpp}, [ours]) over synthetic ground, with a model of the mover
// that eases onto the ground 0.15 m ahead of it at 1.1 m/s either way, as the ported mover does at walking speed on GTA's staircase at 285,-300
// (offline tse_game, 60 Hz: the body climbs 0.22 m in about 0.2 s and stands for 0.4 s, both ways).
//
// Checked, at 0.5, 1.5, 3 and 6 m/s on a staircase (tread 0.3 m, rise 0.22 m) up and down:
//   the drawn height (mover + lift) changes by at most 1.5 times the staircase's mean slope per frame plus 2 mm, and never against
//   the direction of travel once the climb has started (the mover alone stalls and jumps by far more);
//   at the stairs' entry (the first four treads) the drawn height never moves faster than the mover alone (plus 20 %);
//   the drawn height stays within 0.16 m of the tread under the hero (half a rise plus the follow lag), climbing 0.16 m plus the climbing raise (going down the smaller descending one)
//   (StairSmoother::kClimbRaise m per unit of grade: the toes are over the next tread and the clips have no leg IK) and it does reach 0.1 m;
//   going down at 1 m/s and over, the change of the per-frame step stays under 6 mm (kDescendFollowMin: the follow over the treads' ripple);
//   the lift is zero on flat ground and on a smooth ramp, on a single curb, on a 0.6 m ledge, and on two steps;
//   the lift decays to nothing within 0.5 s when he stops or is not on the ground;
//   the same run twice gives the same lifts.
// Usage: stairs_host
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

#include "stairs.h"

using namespace msm2host;

namespace {

int fails = 0;
void check(bool ok, const char* what, double got) {
    if (!ok) {
        ++fails;
        std::printf("FAIL %s (%g)\n", what, got);
    }
}

// Ground height by position; every ray is vertical.
class Ground final : public World {
public:
    std::function<float(float, float)> height;
    std::function<float(float, float)> slope;  // GTA's stair slope over the treads: only World::stairs queries see it
    bool steep = false;  // every ray meets a steep face (a riser seen edge on): nothing walkable under him
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override {
        const float h = stairs && slope ? std::max(height(a.x, a.z), slope(a.x, a.z)) : height(a.x, a.z);
        hit = {};
        if (h > a.y || h < b.y) return false;
        hit.pos = {a.x, h, a.z};
        hit.normal = steep ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
        hit.dist = a.y - h;
        return true;
    }
    void gather(Vec3, float, std::vector<Volume>&) override {}
    bool sweep(Vec3, Vec3, float, RayHit&) override { return false; }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { return false; }
    void overlap(Vec3, float, std::vector<RayHit>&) override {}
    Mat4 entityTransform(int) override { return {}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

constexpr float kDt = 1.0f / 60.0f;
constexpr float kTread = 0.3f, kRise = 0.22f;

float stairs(float z) { return kRise * std::floor(z / kTread); }

struct Trace {
    std::vector<float> drawn, lift, ground, z;
};

// Walks along +z (or -z) over `height` at `speed` for `seconds`, the mover easing onto the ground at 1.1 m/s. standing(t) says whether the
// hero is on the ground at time t (Frame::standing); speedAt(t) overrides the speed.
Trace walk(const std::function<float(float, float)>& height, float z0, float speed, float seconds, bool standingAfter = true,
           float stopAt = -1.0f) {
    Ground world;
    world.height = height;
    StairSmoother smoother;
    Trace t;
    float z = z0, y = height(0, z0);
    for (float time = 0; time < seconds; time += kDt) {
        const bool stopped = stopAt >= 0 && time >= stopAt;
        z += (stopped ? 0.0f : speed) * kDt;
        const float g = height(0, z);
        const float lead = height(0, z + (speed > 0 ? 0.15f : -0.15f));  // the mover's probes reach ahead of its feet (live: it stands up to 0.22 m above the tread)
        const float rate = std::max(1.1f, 1.3f * kRise / kTread * std::fabs(speed));  // faster at a run: it keeps up with the stairs
        y += std::clamp(lead - y, -rate * kDt, rate * kDt);
        const float lift = smoother.frame({kDt, {0, y, z}, standingAfter || time < seconds - 1.0f}, world);
        t.drawn.push_back(y + lift);
        t.lift.push_back(lift);
        t.ground.push_back(g);
        t.z.push_back(z);
    }
    return t;
}

void stairRun(float speed, bool up) {
    const float sign = up ? 1.0f : -1.0f;
    const float z0 = up ? 0.0f : 20.0f * kTread;  // 20 steps
    const float seconds = 18.0f * kTread / speed;
    const auto height = [&](float, float z) { return stairs(std::clamp(z, 0.0f, 20.0f * kTread)); };
    // The direction of travel is +z going up; descending walks the same staircase backward (speed negative).
    const Trace t = walk(height, z0, sign * speed, seconds);
    const float slope = kRise / kTread * speed * kDt;
    float most = 0.0f, against = 0.0f, far = 0.0f, high = -1.0f, sumDev = 0.0f; int nDev = 0; float stall = 1.0f;
    // Past the first four treads (and 1 m before the end): the first riser is the mover's own, the window needs three to see a staircase.
    size_t from = 0;
    while (from < t.z.size() && std::fabs(t.z[from] - z0) < 4 * kTread) ++from;
    float entry = 0.0f, moverMost = 0.0f;
    for (size_t i = 1; i < from; ++i) {
        entry = std::max(entry, std::fabs(t.drawn[i] - t.drawn[i - 1]));
        moverMost = std::max(moverMost, std::fabs((t.drawn[i] - t.lift[i]) - (t.drawn[i - 1] - t.lift[i - 1])));
    }
    float accMax = 0.0f;
    for (size_t i = from + 2; i < t.drawn.size(); ++i) accMax = std::max(accMax, std::fabs((t.drawn[i] - t.drawn[i - 1]) - (t.drawn[i - 1] - t.drawn[i - 2])));
    for (size_t i = from + 1; i < t.drawn.size(); ++i) {
        const float d = (t.drawn[i] - t.drawn[i - 1]) * sign;
        most = std::max(most, std::fabs(d));
        against = std::min(against, d);
        far = std::max(far, std::fabs(t.drawn[i] - t.ground[i]));
        high = std::max(high, t.drawn[i] - t.ground[i]);
        sumDev += t.drawn[i] - t.ground[i];
        ++nDev;
        stall = std::min(stall, std::fabs((t.drawn[i] - t.lift[i] - (t.drawn[i - 1] - t.lift[i - 1])) * sign));
    }
    char what[96];
    std::snprintf(what, sizeof what, "%s at %.1f m/s: the entry is no faster than the mover alone", up ? "up" : "down", speed);
    check(entry <= 1.2f * moverMost + 0.001f, what, entry);
    std::snprintf(what, sizeof what, "%s at %.1f m/s: per-frame step <= 1.5 x the slope + 2 mm (slope %.4f)", up ? "up" : "down", speed, slope);
    check(most <= 1.5f * slope + 0.002f, what, most);
    if (!up && speed >= 1.0f) {  // the follow of at least kDescendFollowMin s: a run down is as smooth as a walk (0.0013 .. 0.0044; with the follow distance's time 0.008 .. 0.018)
        std::snprintf(what, sizeof what, "down at %.1f m/s: the change of the per-frame step (the follow over the treads' ripple)", speed);
        check(accMax <= 0.006f, what, accMax);
    }
    std::snprintf(what, sizeof what, "%s at %.1f m/s: never against the travel", up ? "up" : "down", speed);
    check(against >= -0.002f, what, against);
    std::snprintf(what, sizeof what, "%s at %.1f m/s: within 0.16 m of the tread", up ? "up" : "down", speed);
    const float raise = (up ? StairSmoother::kClimbRaise : StairSmoother::kDescendRaise) * kRise / kTread;
    check(far <= 0.16f + raise, what, far);
    if (up) {
        std::snprintf(what, sizeof what, "up at %.1f m/s: the climbing raise (0.2 m on these stairs) is reached by half", speed);
        check(high >= 0.1f, what, high);
    } else {
        std::snprintf(what, sizeof what, "down at %.1f m/s: the descending raise (0.09 m on these stairs) shows in the mean height over the tread", speed);
        check(sumDev / std::max(nDev, 1) >= 0.06f, what, sumDev / std::max(nDev, 1));
    }
    std::snprintf(what, sizeof what, "%s at %.1f m/s: the mover alone stalls (the test is a test)", up ? "up" : "down", speed);
    check(speed > 1.5f || stall < 0.2f * slope, what, stall);
}

float maxLift(const Trace& t) {
    float m = 0.0f;
    for (float l : t.lift) m = std::max(m, std::fabs(l));
    return m;
}

}  // namespace

int main() {
    for (float speed : {0.5f, 1.5f, 3.0f, 6.0f})
        for (bool up : {true, false}) stairRun(speed, up);

    // Flat ground, a smooth ramp (30 degrees), one curb, two steps, a 0.6 m ledge: the mover's own.
    check(maxLift(walk([](float, float) { return 2.0f; }, 0.0f, 3.0f, 4.0f)) == 0.0f, "flat: no lift", 0);
    check(maxLift(walk([](float, float z) { return 0.577f * z; }, 0.0f, 3.0f, 4.0f)) < 1e-4f, "ramp: no lift", 0);
    check(maxLift(walk([](float, float z) { return z < 6.0f ? 0.0f : 0.15f; }, 0.0f, 1.5f, 8.0f)) == 0.0f, "curb: no lift", 0);
    check(maxLift(walk([](float, float z) { return z < 6.0f ? 0.0f : z < 6.4f ? 0.2f : 0.4f; }, 0.0f, 1.5f, 8.0f)) == 0.0f, "two steps: no lift", 0);
    check(maxLift(walk([](float, float z) { return z < 6.0f ? 0.0f : -0.6f; }, 0.0f, 1.5f, 8.0f)) == 0.0f, "ledge down: no lift", 0);
    check(maxLift(walk([](float, float z) { return z < 6.0f ? 0.0f : -3.0f; }, 0.0f, 1.5f, 8.0f)) == 0.0f, "drop below the reach: no lift", 0);

    // Stopping on the staircase, and leaving the ground on it: the lift decays.
    {
        const auto height = [](float, float z) { return stairs(std::clamp(z, 0.0f, 60.0f * kTread)); };
        const Trace stop = walk(height, 0.0f, 1.5f, 6.0f, true, 3.0f);
        check(std::fabs(stop.lift.back()) < 1e-3f, "stop on the stairs: the lift is gone after 3 s", stop.lift.back());
        const size_t half = size_t(3.5f / kDt);
        check(std::fabs(stop.lift[half]) < 0.01f, "stop on the stairs: under 1 cm half a second later", stop.lift[half]);
        // The settle after a stop at any phase of the treads is no faster than the mover's own ease (plus 1 mm).
        float after = 0.0f, mover = 0.0f;
        for (float at = 3.0f; at < 3.7f; at += 0.05f) {
            const Trace s = walk(height, 0.0f, 1.5f, 7.0f, true, at);
            for (size_t i = size_t(at / kDt) + 4; i < s.drawn.size(); ++i) {  // the first frames still see his last move
                after = std::max(after, std::fabs(s.drawn[i] - s.drawn[i - 1]));
                mover = std::max(mover, std::fabs((s.drawn[i] - s.lift[i]) - (s.drawn[i - 1] - s.lift[i - 1])));
            }
        }
        check(after <= mover + 0.001f, "stop on the stairs: no step beyond the mover's own (1 mm)", after);
        const Trace air = walk(height, 0.0f, 1.5f, 6.0f, false);
        check(std::fabs(air.lift.back()) < 1e-3f, "off the ground: the lift is gone", air.lift.back());
        float most = 0.0f;
        for (size_t i = 1; i < air.lift.size(); ++i) most = std::max(most, std::fabs(air.lift[i] - air.lift[i - 1]));
        check(most < 0.05f, "off the ground: the lift ends without a jump", most);
    }

    // GTA's stair slope under him (World::stairs) marks a staircase whatever its length: two risers of 0.2 m, 0.4 m treads (Legion Square's has three), the mover
    // on the slope (0.03 m over the noses): the lift brings the drawn height down to the treads' mean smoothly; without the slope two steps
    // are the mover's own (lift 0, as before).
    {
        const auto treads = [](float, float z) { return z < 0.0f ? 0.0f : std::min(0.4f, 0.2f * (std::floor(z / 0.4f) + 1.0f)); };
        const auto ramp = [](float, float z) { return z < -0.4f ? 0.0f : std::min(0.4f, 0.5f * (z + 0.4f) + 0.03f); };
        for (bool withSlope : {true, false}) {
            Ground world;
            world.height = treads;
            if (withSlope) world.slope = ramp;
            StairSmoother smoother;
            float z = -2.0f, most = 0.0f, lift = 0.0f, maxLiftSeen = 0.0f, prev = ramp(0, z), jump = 0.0f;
            for (int i = 0; i < 220; ++i) {
                z += 1.5f * kDt;
                const float y = withSlope ? std::max(ramp(0, z), 0.0f) : treads(0, z);
                lift = smoother.frame({kDt, {0, y, z}, true}, world);
                maxLiftSeen = std::max(maxLiftSeen, std::fabs(lift));
                if (i > 0) jump = std::max(jump, std::fabs(y + lift - prev));
                prev = y + lift;
                if (withSlope && z > 0.2f && z < 1.0f) most = std::max(most, std::fabs(y + lift - treads(0, z)));
            }
            if (withSlope) {
                check(maxLiftSeen > 0.02f, "stair slope: two risers lift the body onto the treads", maxLiftSeen);
                check(most <= 0.16f + StairSmoother::kClimbRaise * 0.5f, "stair slope: within 0.16 m plus the climbing raise of the tread", most);
                check(jump <= 1.5f * 0.5f * 1.5f * kDt + 0.002f, "stair slope: no step above the slope's own per frame", jump);
            } else {
                check(maxLiftSeen == 0.0f, "no stair slope: two steps are the mover's own", maxLiftSeen);
            }
        }
    }

    // One frame with nothing walkable under him (the ray at his feet meets a riser edge on: 1 frame in 70 at a sprint, live) must not drop the lift:
    // it kept 24 % of itself, a 3 cm step in the drawn body (long stairs, sprint, 2026-10-15). Same climb with and without that frame.
    {
        const auto treads = [](float, float z) { return z < 0.0f ? 0.0f : std::min(4.4f, kRise * (std::floor(z / kTread) + 1.0f)); };
        const auto ramp = [](float, float z) { return z < -0.3f ? 0.0f : std::min(4.4f, kRise / kTread * (z + 0.3f) + 0.03f); };
        std::vector<float> drawn[2];
        for (int glitch : {0, 1}) {
            Ground world;
            world.height = treads;
            world.slope = ramp;
            StairSmoother smoother;
            float z = -2.0f;
            for (int i = 0; i < 160; ++i) {
                z += 3.0f * kDt;
                const float y = std::max(ramp(0, z), 0.0f);
                world.steep = glitch && i == 100;
                drawn[glitch].push_back(y + smoother.frame({kDt, {0, y, z}, true}, world));
            }
        }
        float worst = 0.0f;
        for (size_t i = 0; i < drawn[0].size(); ++i) worst = std::max(worst, std::fabs(drawn[1][i] - drawn[0][i]));
        check(worst < 0.003f, "one frame without a walkable surface does not move the drawn body", worst);
    }

    // The mover hovering over the treads going down at a run (live, 285,-300, a 34 degree slope: 0.25 .. 0.57 m over them): the lift must reach it, so the
    // drawn body comes down onto the staircase (kMaxLift was 0.3 m and left it 0.2 m up on the mover's own pulses). The model's mover stands 0.55 m over
    // the ground ahead of it; once it is down the staircase's first four treads the drawn body is within 0.16 m plus the descending raise of the tread.
    {
        const auto height = [](float, float z) { return stairs(std::clamp(z, 0.0f, 20.0f * kTread)); };
        const auto ramp = [](float, float z) { return std::clamp(kRise / kTread * z, 0.0f, 20.0f * kRise) + 0.03f; };
        Ground world;
        world.height = height;
        world.slope = ramp;
        StairSmoother smoother;
        float z = 20.0f * kTread, sum = 0.0f;
        int n = 0;
        for (int i = 0; i < 100; ++i) {
            z -= 4.0f * kDt;
            const float y = ramp(0, z) + 0.55f;
            const float lift = smoother.frame({kDt, {0, y, z}, true}, world);
            if (z < 20.0f * kTread - 1.2f && z > 1.0f) sum += y + lift - height(0, z), ++n;
        }
        const float mean = sum / std::max(n, 1);
        check(n > 20 && mean < 0.16f + StairSmoother::kDescendRaise + 0.05f, "a mover hovering 0.55 m over the treads: the drawn body comes down onto them", mean);
    }

    // Deterministic.
    {
        const auto height = [](float, float z) { return stairs(std::clamp(z, 0.0f, 60.0f * kTread)); };
        const Trace a = walk(height, 0.0f, 1.5f, 4.0f), b = walk(height, 0.0f, 1.5f, 4.0f);
        check(a.lift == b.lift, "two runs give the same lifts", 0);
    }
    std::printf("%s\n", fails ? "stairs_host FAILED" : "stairs_host passed");
    return fails ? 1 : 0;
}

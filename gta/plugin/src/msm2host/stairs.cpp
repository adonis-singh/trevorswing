#include "stairs.h"

#include <algorithm>
#include <cmath>

namespace msm2host {

bool g_stairsSlope = true;
bool g_stairsPhase = true;
float g_stairsRaise = StairSmoother::kClimbRaise;

float StairSmoother::decay(float dt) {
    sinceStairs_ += dt;
    lift_ *= std::exp(-dt / kDecay);
    if (std::fabs(lift_) < 1e-5f) lift_ = 0.0f;
    return lift_;
}

float StairSmoother::frame(const Frame& f, World& world) {
    const float dt = std::fmax(f.dt, 1e-4f);
    debug_ = {};
    const Vec3 move{f.feet.x - prev_.x, 0.0f, f.feet.z - prev_.z};
    const float prevY = prev_.y;
    const bool had = havePrev_;
    prev_ = f.feet;
    havePrev_ = true;
    if (!had || !f.standing) {
        haveDir_ = false;
        blend_ = 0.0f;
        grade_ = raise_ = 0.0f;
        return decay(dt);
    }
    const float run = std::sqrt(move.x * move.x + move.z * move.z);
    const float speed = run / dt;
    if (speed > kStill) {
        dir_ = {move.x / run, 0.0f, move.z / run};
        haveDir_ = true;
    }
    const float weight = haveDir_ ? std::clamp((speed - kStill) / (kMoving - kStill), 0.0f, 1.0f) : 0.0f;
    debug_.weight = weight;
    if (weight <= 0.0f) {
        // Standing still: the mover finishes its own ease onto the tread (the drawn height rides along with it), then the lift settles
        // slowly; decaying at once would add a step to the mover's (a stop on stairs: 0.043 m a frame live, twice the mover's).
        if (std::fabs(f.feet.y - prevY) / dt < kSettled) lift_ = std::copysign(std::fmax(std::fabs(lift_) - kSettle * dt, 0.0f), lift_);
        sinceStairs_ += dt;
        return lift_;
    }

    float heights[2 * kSide + 1];
    enum Ray : uint8_t { Miss, Steep, Walkable };
    Ray ray[2 * kSide + 1];
    for (int i = -kSide; i <= kSide; ++i) {
        const float s = i * kSpacing;
        const Vec3 a{f.feet.x + dir_.x * s, f.feet.y + kReachUp, f.feet.z + dir_.z * s};
        const Vec3 b{a.x, f.feet.y - kReachDown, a.z};
        RayHit h{};
        const bool got = world.ray(a, b, h);
        heights[i + kSide] = h.pos.y;
        ray[i + kSide] = !got ? Miss : h.normal.y >= kMinNormalY ? Walkable : Steep;
    }
    if (ray[kSide] != Walkable) {
        // Nothing walkable under him this frame (a riser's edge seen edge on, 1 frame in 70 live at a sprint): the lift stays for kHold s, as it does
        // after the last stairs; decaying at once took 24 % of it in a frame, a step of 3 cm in the drawn body.
        if (sinceStairs_ + dt <= kHold) {
            sinceStairs_ += dt;
            return lift_;
        }
        return decay(dt);
    }
    const float under = heights[kSide];
    debug_.under = under;
    // From the ray under him outward each way: kMissed misses in a row (a void, or a drop below the reach; a single miss is a ray down
    // a crack) end the window, so does a surface more than a riser above or below the last one counted, or more than kMaxStep from
    // his own; a steep face (a stair's riser seen edge on) is skipped.
    bool in[2 * kSide + 1] = {};
    in[kSide] = true;
    for (int dir = -1; dir <= 1; dir += 2) {
        float last = under;
        int missed = 0;
        for (int i = dir; i >= -kSide && i <= kSide; i += dir) {
            if (ray[i + kSide] == Miss) {
                if (++missed >= kMissed) break;
                continue;
            }
            missed = 0;
            if (ray[i + kSide] == Steep) continue;
            const float h = heights[i + kSide];
            if (std::fabs(h - last) > kMaxRiser || std::fabs(h - under) > kMaxStep) break;
            in[i + kSide] = true;
            last = h;
        }
    }
    float sum = 0.0f, total = 0.0f;
    for (int i = -kSide; i <= kSide; ++i) {
        if (!in[i + kSide]) continue;
        const float w = 1.0f - std::fabs(i * kSpacing) / kTriangle;
        sum += w * heights[i + kSide];
        total += w;
    }
    const float mean = sum / total;
    debug_.mean = mean;
    // Stairs: at least three risers of one direction in the window (a curb, a ramp, a bump or flat ground is the mover's own).
    int up = 0, down = 0, sign = 0;
    float rise = 0.0f, before = under;
    auto flush = [&] {
        if (std::fabs(rise) >= kMinRiser) ++(rise > 0 ? up : down);
        rise = 0.0f;
    };
    bool first = true;
    for (int i = -kSide; i <= kSide; ++i) {
        if (!in[i + kSide]) continue;
        if (first) {
            before = heights[i + kSide];
            first = false;
            continue;
        }
        const float d = heights[i + kSide] - before;
        before = heights[i + kSide];
        const int now = d > kFlat ? 1 : d < -kFlat ? -1 : 0;
        if (now != sign) flush();
        sign = now;
        if (now) rise += d;
    }
    flush();
    debug_.up = up;
    debug_.down = down;
    // GTA's stair slope under him (World::stairs): the mover rides it, so the lift only has to bring the body from the slope, which lies over the
    // treads, down to their mean. A slope over the treads marks a staircase of any length (Legion Square's has three risers).
    bool proxied = false;
    {
        const StairsScope onSlope(world);
        RayHit h{};
        const Vec3 a{f.feet.x, f.feet.y + kReachUp, f.feet.z}, b{a.x, f.feet.y - kReachDown, a.z};
        proxied = world.ray(a, b, h) && std::fabs(h.pos.y - under) > kProxyGap;
    }
    debug_.proxied = proxied;
    // The smoothing comes in over kBlendIn once stairs are in the window and goes out over kBlendOut after kHold without them.
    if (std::max(up, down) >= kMinRisers || proxied) {
        sinceStairs_ = 0.0f;
        blend_ = std::min(1.0f, blend_ + dt / kBlendIn);
    } else {
        sinceStairs_ += dt;
        if (sinceStairs_ > kHold) blend_ = std::max(0.0f, blend_ - dt / kBlendOut);
    }
    debug_.blend = blend_;
    if (blend_ <= 0.0f) return decay(dt);
    const float eased = blend_ * blend_ * (3.0f - 2.0f * blend_);
    // Where he is drawn now, moved toward the mean (below full weight, toward the mover's own height).
    const float drawn = prevY + lift_;
    grade_ += (std::clamp((f.feet.y - prevY) / std::fmax(run, 1e-4f), -1.0f, 1.0f) - grade_) * (1.0f - std::exp(-dt / kClimbFollow));
    const float raiseTo = grade_ > 0.0f ? g_stairsRaise * std::min(grade_, 1.0f) : kDescendRaise * std::min(-grade_, 1.0f);
    raise_ += std::clamp(raiseTo - raise_, -kRaiseRate * dt, kRaiseRate * dt);
    // Going down at speed the window's mean ripples with each tread (a riser entering the window moves it 3 .. 5 cm) and the mover's own pulses are 4 .. 10 cm: the
    // body follows over at least kDescendFollowMin s (the follow distance's time is one frame at a run), and the extra lag of that follow on the slope (its rate of
    // fall times the extra time) is added to the goal, so the drawn height stays where the descending raise was tuned (the follow distance's own lag, 4 cm on
    // 285,-300). Climbing the same follow was no better (offline, 285,-300 at a run).
    const float base = std::clamp(kFollowDistance / speed, kFollowMin, kFollowMax);
    const bool descending = grade_ < 0.0f;
    const float follow = descending ? std::fmax(base, kDescendFollowMin) : base;
    const float lead = descending ? grade_ * speed * (follow - base) : 0.0f;
    const float goal = f.feet.y + weight * eased * (mean + raise_ + lead - f.feet.y);
    const float next = drawn + (goal - drawn) * (1.0f - std::exp(-dt / follow));
    lift_ = std::clamp(next - f.feet.y, -kMaxLift, kMaxLift);
    if (std::fabs(lift_) < 1e-5f) lift_ = 0.0f;
    return lift_;
}

}  // namespace msm2host

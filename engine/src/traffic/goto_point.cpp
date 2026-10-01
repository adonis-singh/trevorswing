// CTaskVehicleGoToPointAutomobile's batch step and the control functions under it, ported from GTA5_Enhanced
// (legacy SSE; minss/maxss operand order kept). Oracle: engine/tests/drive_oracle.cpp.
#include <cmath>

#include "tse/traffic.h"

extern "C" float tse_wine_atan2f(float y, float x);

namespace tse::traffic {
namespace {

// minss a, b / maxss a, b
inline float minss(float a, float b) { return a < b ? a : b; }
inline float maxss(float a, float b) { return a > b ? a : b; }
inline float absMax(float v) { return maxss(-v, v); }
// a < 0 ? 0 : min(1, a) as cmpltss/andnps
inline float clamp01(float a) { return a < 0.0f ? 0.0f : minss(1.0f, a); }

const float kPi = 3.1415927f, kTwoPi = 6.2831855f;

// Throttle adjusted for handling flag 8 bit 7 (0xfac4c6 .. 0xfac556, evaluated twice in the exe).
float CurrentThrottle(const Vehicle& v) {
    float thr = v.throttle;
    if (!v.handlingType8Bit7 || !(thr >= 0.0f)) return thr;
    float as = absMax(v.steer);
    if (!(as > 0.1f)) return thr;
    float x = (1.0f - thr) * as + thr;
    float m = minss(1.0f, x);
    return x < -1.0f ? -1.0f : m;
}

}  // namespace

void CalculateControls(GoToPoint& task, Vehicle& v, Controls& c, float a, float cs) {
    float x0 = v.intel8c0Speed;
    x0 = x0 > 42.0f ? 0.2f : x0 / -60.0f + 0.9f;
    const float maxSteer = minss(0.7f, x0);
    const float steerClamped = a < -maxSteer ? -maxSteer : minss(maxSteer, a);
    float steer = steerClamped;
    const bool fast = v.velocity.w > 10.0f;
    const float absSteer = maxss(-steerClamped, steerClamped);

    // Pitch factors from the forward vector's z: {4, -4, -5, 6} * fz + 1, or 1 where the product is negative.
    const float fz = v.aiForward.z;
    const float p4 = fz * 4.0f, pm4 = fz * -4.0f, pm5 = fz * -5.0f, p6 = fz * 6.0f;
    const float P1 = p4 < 0.0f ? 1.0f : p4 + 1.0f;
    const float P2 = pm4 < 0.0f ? 1.0f : pm4 + 1.0f;
    const float P3 = pm5 < 0.0f ? 1.0f : pm5 + 1.0f;
    const float P4 = p6 < 0.0f ? 1.0f : p6 + 1.0f;

    const float fwdSpeed = fz * v.velocity.z + (v.velocity.x * v.aiForward.x + v.aiForward.y * v.velocity.y);
    float x12 = absSteer + -0.05f;
    x12 = x12 < 0.0f ? 0.0f : minss(maxSteer, x12);
    const float steerFrac = x12 / maxSteer;
    const float f4 = c.f4;
    const float speedErr = cs - fwdSpeed;

    float brake, thrLane;  // lanes 0 and 1 of xmm4 at 0xfabfa2
    if (absMax(cs) > 0.05f || absMax(speedErr) > 0.5f) {
        const float table[2] = {0.5f, 0.7f};
        const float cap = 1.0f - table[fast] * steerFrac;
        float x1, x0l0, x5l0, x5l1, x4l0;
        if (0.0f > cs) {
            if (fwdSpeed > 2.0f) {
                x5l0 = 1.0f, x5l1 = 1.0f, x4l0 = 1.0f, x0l0 = 1.0f, x1 = 0.0f;
            } else if (0.0f > speedErr) {
                x1 = fwdSpeed > -2.0f ? speedErr * 0.25f : speedErr / 9.0f;
                x5l0 = 0.0f, x5l1 = P3, x4l0 = 1.0f, x0l0 = 1.0f;
            } else {
                x1 = 0.0f;
                x5l0 = speedErr / 12.0f, x5l1 = 1.0f, x4l0 = 0.5f, x0l0 = P1;
            }
        } else if (speedErr > 0.0f) {
            x1 = 2.0f > fwdSpeed ? speedErr * 0.25f : 10.0f > fwdSpeed ? speedErr * 0.125f : speedErr * 0.5f;
            x5l0 = 0.0f, x5l1 = P4, x4l0 = 1.0f, x0l0 = 1.0f;
        } else {
            x1 = v.type == 0xd ? 0.5f * speedErr : 0.0f;
            x5l0 = speedErr / -10.0f, x5l1 = 1.0f, x0l0 = P2;
            if (v.driver && (v.driver->flags14c8 & 0x40000))
                x4l0 = 1.0f;
            else if ((task.flags & 0x80) && v.intel9ac <= 5 && ((0x2cu >> v.intel9ac) & 1))
                x4l0 = 0.9f;
            else
                x4l0 = 0.75f;
        }
        const float x7 = minss(cap, x1);
        const float m0 = x0l0 * x5l0, m1 = x7 * x5l1;
        brake = m0 < -1.0f ? -1.0f : minss(x4l0, m0);
        thrLane = m1 < -1.0f ? -1.0f : minss(1.0f, m1);
    } else {
        brake = 1.0f;
        thrLane = 0.0f;
    }

    float x5;
    if ((v.flagsC18 & 6) == 4) {
        x5 = 1.0f;
    } else {
        float x1 = 0.0f;
        for (int i = 0; i < v.wheelCount; ++i)
            if (v.wheels[i].touching) x1 = maxss(x1, v.wheels[i].f1b8);
        x1 = (x1 + -0.95f) / 1.55f;
        x5 = 1.0f - clamp01(x1);
    }
    x5 = (x5 - task.traction) * 0.3f + task.traction;
    task.traction = x5;
    if (v.f13a0 > 1.0f && 1.0f > x5) v.f13a0 = (v.f13a0 + -1.0f) * x5 + 1.0f;

    if ((cs > 1.0f && 0.0f > fwdSpeed) || (-1.0f > cs && fwdSpeed > 0.0f)) steer = -steerClamped;
    uint8_t hb = 0;
    if (fwdSpeed > 2.0f && v.type == 0xd) hb = absMax(a) > 0.43633232f;
    const float x9 = clamp01((fwdSpeed + -8.0f) * 0.125f);
    const float thr = minss(thrLane * (1.0f - steerFrac * x9), x5);

    c.steer = steer;
    c.f4 = f4;
    c.throttle = thr;
    c.brake = brake;
    c.handbrake = hb;
}

void HumaniseControls(Vehicle& v, Controls& c, bool humanise, bool slow, float dt, float cs, uint32_t gameTimer) {
    if (humanise || slow) {
        const float rates[2] = {2.0f, 0.5f};
        const float cur = v.steer;
        const float d = c.steer - cur;
        const float r = rates[0.1 > (double)v.velocity.w] * dt;
        c.steer = (d < -r ? -r : minss(r, d)) + cur;
    }
    if (humanise) {
        {
            const float cur = v.brake;
            const float d = c.brake - cur;
            const float rates[2] = {1.0f, 10.0f};
            const float r = rates[d >= 0.0f] * dt;
            c.brake = (d < -r ? -r : minss(r, d)) + cur;
        }
        const bool reverse = -0.05f > cs;
        const V4 dir = reverse ? V4{0.0f - v.aiForward.x, 0.0f - v.aiForward.y, 0.0f - v.aiForward.z,
                                    0.0f - v.aiForward.w}
                               : v.aiForward;
        float thr = c.throttle;
        if (thr > 0.0f && v.velocity.z * dir.z + (v.velocity.x * dir.x + v.velocity.y * dir.y) > -0.05f) {
            float d = thr - CurrentThrottle(v);
            const float rates[2] = {10.0f, 1.0f};
            const float r = dt * rates[d >= 0.0f];
            const float cur = CurrentThrottle(v);
            thr = (d < -r ? -r : minss(r, d)) + cur;
            float ability;
            if (v.driver) {
                ability = v.driver->abilityOverride;
                if (!(ability >= 0.0f)) {
                    const float u = (float)v.driver->seed * 3.0517578e-05f;
                    const int span = (int)v.driver->abilityMax - (int)v.driver->abilityMin;
                    const uint8_t b = (uint8_t)((uint8_t)(int)((float)span * u) + v.driver->abilityMin);
                    ability = (float)b * 0.1f;
                }
            } else {
                ability = v.abilityOverride;
                if (!(ability >= 0.0f)) {
                    const uint32_t s = v.seed;
                    const uint32_t s0 = s + (s == 0), s1 = ((s << 16) | (s >> 16)) ^ s;
                    const uint32_t bits = (s0 * 0x5cfaa7u + s1) & 0x7fffffu;
                    ability = (float)(int)bits * 1.1920929e-07f * 0x1.999998p-1f + 0.1f;
                }
            }
            float cap = maxss(0.0f, v.aiForward.z * 4.0f) + (ability * 0.6f + 0.4f);
            cap = minss(cap, 0.99f);
            c.throttle = minss(thr, cap);
        }
    }
    v.steer = c.steer;
    v.throttle = c.throttle;
    v.brake = c.brake;
    if (c.handbrake && !v.handbrake) v.handbrakeTime = gameTimer;
    v.handbrake = c.handbrake;
}

void GoToPointStep(GoToPoint& task, Vehicle& v, const Frame& f) {
    float fx = v.aiForward.x, fy = v.aiForward.y;
    if (task.flags & 0x400) fx = -fx, fy = -fy;
    const float h = tse_wine_atan2f(fy, fx);
    const float dx = task.targetX - v.aiPosition.x, dy = task.targetY - v.aiPosition.y;
    const float t = tse_wine_atan2f(dy, dx);
    const float t2 = t + (!(0.0f <= dy) ? kTwoPi : 0.0f);
    const float h2 = h + (!(0.0f <= fy) ? kTwoPi : 0.0f);
    float d = t2 - h2;
    d = (d + -kPi <= 0.0f) ? d : -kTwoPi + d;
    float a = (0.0f <= d + kPi) ? d : kTwoPi + d;
    float cs;
    if (task.flags & 0x400) {
        a = -a;
        cs = -std::fabs(task.cruiseSpeed);
    } else {
        cs = std::fabs(task.cruiseSpeed);
    }
    if (v.driver && (v.driver->flags14c8 & 0x8040000) && !(v.flags979 & 1)) {
        const V4& vel = v.velocity;
        const float num = v.right.z * vel.z + (v.right.x * vel.x + vel.y * v.right.y);
        const float den = vel.z * v.forward.z + (v.forward.x * vel.x + v.forward.y * vel.y);
        a += num / (absMax(den) + 1.0f) * -0.4f;
    }
    Controls c = task.controls;
    CalculateControls(task, v, c, a, cs);
    const V4& vel = v.velocity;
    const float speed2 = vel.z * vel.z + (vel.x * vel.x + vel.y * vel.y);
    const uint8_t hb0 = c.handbrake;
    uint8_t hb = hb0;
    if (task.sharpTurnHandbrake &&
        ((speed2 > 400.0f && absMax(a) > 0.7f) || (speed2 > 100.0f && absMax(a) > 1.5707964f))) {
        c.handbrake = 1;
        hb = 1;
    }
    v.flags979 = (uint8_t)((v.flags979 & 0xfe) | (hb != 0 && hb0 == 0));
    HumaniseControls(v, c, v.humanise, 25.0f > speed2, f.batchDt, cs, f.gameTimer);
    task.controls = c;
    if (v.type == 1) {
        v.bikeThrottle = c.throttle;
        v.bike1f8c = 0;
        const float x = a / 0.17453292f;
        const float dt = f.timeStep;
        float* s = v.leanState;
        s[0] = x * dt + s[0];
        s[2] = (x - s[1]) / dt;
        s[1] = x;
        s[3] = s[2] * v.leanGain[2] + (x * v.leanGain[0] + s[0] * v.leanGain[1]);
        v.bikeLean = 5.0f < s[3] ? -5.0f : minss(5.0f, -s[3]);
    }
}

}  // namespace tse::traffic

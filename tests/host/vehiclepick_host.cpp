// The vehicle pick of the web throw's hold (gta/plugin/src/msm2host/vehiclepick.h, OURS): the hero at the origin, the camera 4 m behind him and 1.5 m above looking along +y
// pitched down 15 degrees (GTA space, z up); vehicles at given distances and angles from the view axis. Cars: 60 m and 20 degrees; aircraft: 170 m and 40 degrees; the
// lowest angle / cone wins. No install or game needed.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "vehiclepick.h"

using namespace msm2host;
using namespace msm2host::vehiclepick;

static int g_fails = 0;
static void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    g_fails += !ok;
}

static const float kD2R = 0.017453293f;
static const GVec kHero{0, 0, 0};
static GVec Eye() { return {0, -4, 1.5f}; }
static GVec View(float pitchDeg) { return {0, std::cos(pitchDeg * kD2R), std::sin(pitchDeg * kD2R)}; }
// A vehicle `dist` m from the camera, `yaw` degrees to the right of the view axis and `up` degrees above it.
static GVec Place(float pitchDeg, float yaw, float up, float dist) {
    const float el = (pitchDeg + up) * kD2R, az = yaw * kD2R;
    const GVec e = Eye();
    // the view axis is rotated by yaw about up and by `up` about the camera's right: for small yaw this is exact enough for 20 .. 40 degree tests
    return {e.x + dist * std::cos(el) * std::sin(az), e.y + dist * std::cos(el) * std::cos(az), e.z + dist * std::sin(el)};
}
static int Pick(const std::vector<Candidate>& c, float pitch = -15.0f, bool air = false) { return vehiclepick::pick(kHero, Eye(), View(pitch), c, air); }

int main() {
    {  // 1. A car ahead: picked up to 60 m from the hero (it was 45 m from the camera), not beyond.
        for (const float d : {8.0f, 30.0f, 50.0f, 56.0f}) Check(Pick({{1, Place(-15, 0, 0, d + 4), false, 2.5f}}) == 1, "a car " + std::to_string(int(d)) + " m ahead on the view axis is picked");
        for (const float d : {66.0f, 80.0f}) Check(Pick({{1, Place(-15, 0, 0, d + 4), false, 2.5f}}) == 0, "a car " + std::to_string(int(d)) + " m ahead is not");
    }
    {  // 2. A car: 20 degrees of cone as before.
        Check(Pick({{1, Place(-15, 15, 0, 20), false, 2.5f}}) == 1, "a car 15 degrees off the axis is picked");
        Check(Pick({{1, Place(-15, 25, 0, 20), false, 2.5f}}) == 0, "a car 25 degrees off the axis is not (a big car's radius does not widen the cone)");
    }
    {  // 2b. In the air a car's cone is 12 degrees (Triangle there is the wings too); an aircraft's is not narrowed.
        Check(Pick({{1, Place(-15, 8, 0, 20), false, 2.5f}}, -15.0f, true) == 1, "in the air, a car 8 degrees off the axis is picked");
        Check(Pick({{1, Place(-15, 15, 0, 20), false, 2.5f}}, -15.0f, true) == 0, "in the air, a car 15 degrees off the axis is not (on the ground it is)");
        Check(Pick({{2, Place(-15, 30, 0, 90), true, 7.0f}}, -15.0f, true) == 2, "in the air, a helicopter 30 degrees off the axis is picked");
    }
    {  // 3. A helicopter far above: 100 m up and 120 m away, the camera tilted up so that it is 15 degrees above the axis (near the picture's top edge).
        const GVec heli{0, 120, 100};
        const GVec e = Eye();
        const float el = std::atan2(heli.z - e.z, heli.y - e.y) / kD2R;  // its elevation from the camera
        Check(Pick({{2, heli, true, 7.0f}}, static_cast<float>(el - 15.0f)) == 2, "a helicopter 120 m away and 100 m up, 15 degrees above the view axis, is picked");
        Check(Pick({{2, heli, true, 7.0f}}, static_cast<float>(el - 32.0f)) == 2, "a helicopter 32 degrees above the view axis (past the picture's top edge) is picked, the aircraft's cone is 40 degrees");
        Check(Pick({{2, heli, true, 7.0f}}, static_cast<float>(el - 45.0f)) == 0, "the same, 45 degrees above the axis, is not");
        Check(Pick({{2, {0, 130, 130}, true, 7.0f}}, 45.0f) == 0, "a helicopter 184 m from the hero is past 170 m");
        Check(Pick({{2, {0, 120, 100}, false, 7.0f}}, static_cast<float>(el - 15.0f)) == 0, "the same thing as a ground vehicle is past 60 m and 20 degrees: not picked");
    }
    {  // 4. A plane counts as an aircraft; an aircraft 160 m away straight ahead is picked.
        Check(Pick({{3, Place(-15, 0, 0, 160), true, 15.0f}}) == 3, "a plane 156 m from the hero on the axis is picked");
    }
    {  // 5. Which wins: the lowest angle / cone.
        const GVec car = Place(-15, 8, 0, 20), heli = Place(-15, 25, 0, 90);
        Check(Pick({{1, car, false, 2.5f}, {2, heli, true, 7.0f}}) == 1, "a car 8 degrees off beats a helicopter 25 degrees off");
        const GVec car2 = Place(-15, 12, 0, 20), heli2 = Place(-15, 25, 0, 90);
        Check(Pick({{1, car2, false, 2.5f}, {2, heli2, true, 7.0f}}) == 2, "a car 12 degrees off (0.6 of its cone) loses to a helicopter 25 degrees off (0.5 of its cone)");
        Check(Pick({{1, Place(-15, 10, 0, 30), false, 2.5f}, {2, Place(-15, 4, 0, 30), false, 2.5f}}) == 2, "two cars: the one nearer the axis");
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}

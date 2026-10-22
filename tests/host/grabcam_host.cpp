// The grab camera's framing (gta/plugin/src/msm2host/grabcam.h, OURS): Trevor, a far or high vehicle and the orbit it will be swung on are in the picture; the camera is a spring on
// its three numbers; it is pulled in by the world and widens its lens; the blend out hands over the last view. No install or game needed.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "grabcam.h"

using namespace msm2host;
using namespace msm2host::grabcam;

static int g_fails = 0;
static void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    g_fails += !ok;
}

static float Dist3(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

// A point's place in the picture of a camera (-1 .. 1 at the edges; z the depth).
struct View {
    float x, y, z;
};
static View Project(const Pose& p, const Vec3& q) {
    const Mat4 m = matrixOf(p.position, p.yaw, p.pitch);
    const Vec3 d{q.x - p.position.x, q.y - p.position.y, q.z - p.position.z};
    const float z = dot(d, row(m, 2)), tv = std::tan(p.fov * 0.5f);
    return {dot(d, row(m, 0)) / z / (tv * kAspect), dot(d, row(m, 1)) / z / tv, z};
}
static bool In(const View& v, float margin = 0.0f) { return v.z > 0.5f && std::fabs(v.x) <= 1.0f - margin && std::fabs(v.y) <= 1.0f - margin; }

// The Maverick's numbers as the live game answers (half 9.2 m, 2 m high), a hero at the origin facing +z, the thing `up` m above and `ahead` m ahead.
static Subject Heli(float up, float ahead) {
    Subject s;
    s.hero = {0, 0, 0};
    s.thing = {0, up, ahead};
    s.half = 9.2f, s.halfH = 2.0f, s.circle = 11.7f, s.orbitY = 3.0f;
    return s;
}
static Subject Car(float ahead) {
    Subject s;
    s.hero = {0, 0, 0};
    s.thing = {0, 0.7f, ahead};
    s.half = 2.3f, s.halfH = 0.7f, s.circle = 4.9f, s.orbitY = 1.5f;
    return s;
}

int main() {
    {  // 1. Who gets the camera: an aircraft always, a car or truck from 25 m (the follow camera behind the hero loses what swings round him at 5 m), a near car does not.
        Check(wanted(true, 5.0f) && wanted(true, 150.0f), "an aircraft is always framed");
        Check(!wanted(false, 10.0f) && !wanted(false, 24.0f), "a car 10 m and 24 m away keeps the follow camera");
        Check(wanted(false, 25.0f) && wanted(false, 50.0f), "a car 25 m and 50 m away is framed");
    }
    {  // 2. The framing while the line strains (the thing far): Trevor and the helicopter 60 / 80 and 100 / 120 m away are both in the picture, the camera behind him on the line from the
       //    helicopter, between the least and the maximum back distance, and Trevor is large (the orbit's room is made as it comes in).
        for (const auto& c : {std::pair<float, float>{60, 80}, {100, 120}, {60, 60}}) {
            const Subject s = Heli(c.first, c.second);
            const float yaw = bearing(s.hero, s.thing, 0.0f);
            const float back = backFor(s, yaw, kMaxBack);
            const Pose p = aim(eyeAt(s, yaw, back, heightFor(back)), yaw, points(s));
            const std::string name = "helicopter " + std::to_string(int(c.first)) + " m up, " + std::to_string(int(c.second)) + " m ahead: ";
            Check(In(Project(p, {0, 0.9f, 0}), 0.02f) && In(Project(p, s.thing), 0.02f), name + "Trevor and the helicopter are in the picture");
            Check(back >= s.circle + 0.5f * s.half + kOrbitClear - 0.01f && back <= kMaxBack, name + "the camera is " + std::to_string(back) + " m back: not nearer than the orbit allows");
            Check(p.fov <= kPreferredFov + 0.01f, name + "the lens holds at " + std::to_string(p.fov * 57.3f) + " degrees");
            Check(p.position.z < s.hero.z, name + "the camera is behind him (on the side away from the helicopter)");
            const float size = std::fabs(Project(p, {0, 1.8f, 0}).y - Project(p, {0, -0.1f, 0}).y) * 0.5f;
            Check(size >= 0.065f, name + "Trevor is " + std::to_string(100.0f * size) + " % of the picture's height");
        }
    }
    {  // 3. The orbit: with the thing on its circle the camera is back far enough, the helicopter's centre is in the picture on every bearing of it, and never nearer than the clearance.
        Subject s = Heli(3.0f, 11.7f);
        const float yaw = 0.0f;
        const float back = backFor(s, yaw, kMaxBack);
        const Pose p = aim(eyeAt(s, yaw, back, heightFor(back)), yaw, points(s));
        int seen = 0;
        float nearest = 1e9f;
        for (int k = 0; k < 360; k += 5) {
            const float a = float(k) * kPi / 180.0f;
            const Vec3 q{s.hero.x + s.circle * std::sin(a), s.orbitY, s.hero.z + s.circle * std::cos(a)};
            seen += In(Project(p, q));
            nearest = std::fmin(nearest, Dist3(p.position, q));
        }
        Check(back >= s.circle + 0.5f * s.half + kOrbitClear - 0.01f, "on its orbit the camera is " + std::to_string(back) + " m back: not nearer than the orbit allows");
        Check(seen >= 70, "the helicopter's centre is in the picture on " + std::to_string(seen) + " of 72 bearings of its orbit");
        Check(nearest >= 0.5f * s.half + kOrbitClear - 0.5f, "its centre never comes nearer the camera than " + std::to_string(nearest) + " m");
    }
    {  // 4. A car 50 m away: the camera is nearer (the orbit is 4.9 m), Trevor is large in the picture; a car 30 m away also.
        for (const float ahead : {30.0f, 50.0f}) {
            const Subject s = Car(ahead);
            const float yaw = bearing(s.hero, s.thing, 0.0f);
            const float back = backFor(s, yaw, kMaxBack);
            const Pose p = aim(eyeAt(s, yaw, back, heightFor(back)), yaw, points(s));
            const float size = std::fabs(Project(p, {0, 1.8f, 0}).y - Project(p, {0, -0.1f, 0}).y) * 0.5f;
            Check(back < 16.0f && size > 0.15f, "car " + std::to_string(int(ahead)) + " m ahead: the camera is " + std::to_string(back) + " m back and Trevor is " + std::to_string(100.0f * size) + " % of the picture's height");
            Check(In(Project(p, s.thing), 0.02f), "car " + std::to_string(int(ahead)) + " m ahead: the car is in the picture");
        }
    }
    {  // 5. The spring: no overshoot, reaches the target.
        Spring sp;
        sp.reset(0.0f);
        float top = 0.0f;
        for (int i = 0; i < 600; ++i) sp.step(10.0f, kBackOmega, 1.0f / 60.0f), top = std::fmax(top, sp.x);
        Check(top <= 10.0f + 1e-3f && std::fabs(sp.x - 10.0f) < 0.05f, "the back spring reaches its target in 10 s with no overshoot (" + std::to_string(top) + ")");
    }
    for (const bool walled : {false, true}) {  // 6. The camera over a pull: the helicopter falls from 100 m away to its orbit in 0.8 s and goes round him; the camera's place, aim and lens move smoothly
        //    (no frame's step above 0.9 m / 2 degrees) and Trevor and the helicopter are in the picture all the way; with a wall holding the camera at 40 % of its way back too.
        const Camera::Clear wall = [](const Vec3&, const Vec3&) { return 0.4f; };
        Subject s = Heli(60, 80);
        Camera cam;
        cam.begin(s, 0.0f);
        Pose last = cam.pose();
        float maxStep = 0.0f, maxTurn = 0.0f;
        int missed = 0, frames = 0;
        const int total = 60 * 5;
        for (int i = 1; i <= total; ++i) {
            const float t = float(i) / 60.0f, u = std::fmin(std::fmax((t - 1.4f) / 0.8f, 0.0f), 1.0f), e = u * u * (3 - 2 * u);
            const float r = 100.0f * (1 - e) + s.circle * e, y = 60.0f * (1 - e) + s.orbitY * e;
            const float a = u >= 1.0f ? 6.0f * (t - 2.2f) : 0.0f;  // round him at one turn a second once it has arrived
            s.thing = {r * std::sin(a), y, r * std::cos(a)};
            const Pose& p = cam.frame(s, 1.0f / 60.0f, walled ? wall : Camera::Clear());
            maxStep = std::fmax(maxStep, Dist3(p.position, last.position));
            const Vec3 f0{std::sin(last.yaw) * std::cos(last.pitch), std::sin(last.pitch), std::cos(last.yaw) * std::cos(last.pitch)};
            const Vec3 f1{std::sin(p.yaw) * std::cos(p.pitch), std::sin(p.pitch), std::cos(p.yaw) * std::cos(p.pitch)};
            maxTurn = std::fmax(maxTurn, std::acos(std::fmin(1.0f, dot(f0, f1))) * 57.3f);
            last = p;
            ++frames;
            missed += !(In(Project(p, {0, 0.9f, 0})) && In(Project(p, s.thing)));
            if (std::getenv("GRABCAM_TRACE") && walled && i % 15 == 0) {
                const View h = Project(p, {0, 0.9f, 0}), v = Project(p, s.thing);
                std::printf("      %3d back %5.1f lift? y %5.1f pitch %6.1f lens %5.1f  hero (%+.2f %+.2f) thing (%+.2f %+.2f) depth %.1f\n", i, p.back, p.position.y, p.pitch * 57.3f, p.fov * 57.3f, h.x, h.y, v.x, v.y, v.z);
            }
        }
        const std::string w = walled ? "with a wall at 40 %: " : "";
        Check(maxStep < (walled ? 0.5f : 0.1f) && maxTurn < 2.0f, w + "over a pull and a spin the camera's largest step is " + std::to_string(maxStep) + " m and " + std::to_string(maxTurn) + " degrees a frame");
        Check(missed <= (walled ? 60 : 3), w + "Trevor and the helicopter are both in the picture (the helicopter's passes under the camera held inside its orbit aside) on all but " + std::to_string(missed) + " of " + std::to_string(frames) + " frames");
    }
    {  // 7. A wall behind him: the world leaves 40 % of the way to the wanted place; the camera comes in at once (not faster than 25 m/s), stays inside it, and the lens widens to hold both.
        const Subject s = Heli(60, 80);
        Camera cam;
        cam.begin(s, 0.0f);
        const Camera::Clear wall = [](const Vec3&, const Vec3&) { return 0.4f; };
        float most = 0.0f, smallest = 1e9f;
        Pose last = cam.pose();
        for (int i = 0; i < 240; ++i) {
            const Pose& p = cam.frame(s, 1.0f / 60.0f, wall);
            most = std::fmax(most, Dist3(p.position, last.position)), smallest = std::fmin(smallest, p.back);
            last = p;
        }
        Check(most <= 25.0f / 60.0f + 0.05f, "held short by a wall the camera moves at most " + std::to_string(most * 60.0f) + " m/s (25)");
        Check(last.back < 0.5f * backFor(s, bearing(s.hero, s.thing, 0.0f), kMaxBack), "and ends well inside the wanted place (" + std::to_string(last.back) + " m)");
        // What swings round him still passes clear of the camera: held 8 m back inside the orbit (radius 11.7) the camera is raised, once the helicopter is near, so it goes under it.
        float nearest = 1e9f;
        const Subject on = Heli(3.0f, 11.7f);
        for (int i = 0; i < 240; ++i) cam.frame(on, 1.0f / 60.0f, wall);
        last = cam.pose();
        for (int k = 0; k < 360; k += 5) {
            const float a = float(k) * kPi / 180.0f;
            nearest = std::fmin(nearest, Dist3(last.position, {on.circle * std::sin(a), on.orbitY, on.circle * std::cos(a)}));
        }
        Check(nearest >= 6.0f && last.position.y > 8.0f, "held short by the wall the camera is raised to " + std::to_string(last.position.y) + " m and the orbit's centre never comes nearer than " + std::to_string(nearest) + " m");
        const Pose need = aim(last.position, last.yaw, points(s));
        Check(last.fov >= need.fov * 0.97f || last.fov >= kMaxFov * 0.97f, "the lens widens to hold both (" + std::to_string(last.fov * 57.3f) + " degrees, the framing needs " + std::to_string(need.fov * 57.3f) + ")");
        // The wall is gone: the camera goes out at most 8 m/s (and the lift comes down at most 10 m/s) until it is where its spring is.
        float outMost = 0.0f;
        for (int i = 0; i < 400; ++i) {
            const Pose& p = cam.frame(on, 1.0f / 60.0f, nullptr);
            outMost = std::fmax(outMost, Dist3(p.position, last.position));
            last = p;
        }
        Check(outMost <= 12.0f / 60.0f && last.back > 20.0f, "when the wall is gone the camera goes out at most " + std::to_string(outMost * 60.0f) + " m/s (to " + std::to_string(last.back) + " m back)");
    }
    {  // 7b. The subject changes at once (a car's camera, then a helicopter's size: 11 m back to 21 m): the camera comes by its spring, not in one frame and not instantly late.
        Subject s = Car(50.0f);
        Camera cam;
        cam.begin(s, 0.0f);
        for (int i = 0; i < 60; ++i) cam.frame(s, 1.0f / 60.0f, nullptr);
        const float before = cam.pose().back;
        s = Heli(60, 80);
        Pose last = cam.pose();
        float most = 0.0f;
        int settled = -1;
        for (int i = 0; i < 600; ++i) {
            const Pose& p = cam.frame(s, 1.0f / 60.0f, nullptr);
            most = std::fmax(most, Dist3(p.position, last.position));
            if (settled < 0 && std::fabs(p.back - 21.3f) < 0.5f) settled = i;
            last = p;
        }
        Check(before < 13.0f && most < 0.4f, "a subject that needs ten metres more: the camera's largest step is " + std::to_string(most) + " m a frame (from " + std::to_string(before) + " m back)");
        Check(settled >= 40 && settled < 400, "and it arrives in " + std::to_string(settled) + " frames: not at once, not never");
    }
    {  // 7c. The right stick turns the camera about him at kTurnRate, at most kMaxTurn off the thing's bearing, and the lens and aim follow (the thing stays in the picture within the turn's range).
        Subject s = Heli(60, 80);
        Camera cam;
        cam.begin(s, 0.0f);
        const float yaw0 = cam.pose().yaw;
        s.stick = 1.0f;
        float most = 0.0f, lastYaw = yaw0;
        for (int i = 0; i < 20; ++i) {
            const Pose& p = cam.frame(s, 1.0f / 60.0f, nullptr);
            most = std::fmax(most, std::fabs(p.yaw - lastYaw)), lastYaw = p.yaw;
        }
        Check(std::fabs((yaw0 - cam.pose().yaw) - 40.0f * kPi / 180.0f * 20.0f / 60.0f) < 0.02f && most <= 40.0f * kPi / 180.0f / 60.0f + 1e-4f, "the stick to the right turns the camera at 40 degrees a second (" + std::to_string((yaw0 - cam.pose().yaw) * 57.3f) + " degrees in 20 frames)");
        for (int i = 0; i < 300; ++i) cam.frame(s, 1.0f / 60.0f, nullptr);
        Check(std::fabs((yaw0 - cam.pose().yaw) - 25.0f * kPi / 180.0f) < 0.01f, "and no further than 25 degrees off the thing's bearing (" + std::to_string((yaw0 - cam.pose().yaw) * 57.3f) + ")");
        Check(In(Project(cam.pose(), s.thing)) && In(Project(cam.pose(), {0, 0.9f, 0})), "with the camera turned the whole way, Trevor and the helicopter are still in the picture");
        s.stick = -1.0f;
        for (int i = 0; i < 600; ++i) cam.frame(s, 1.0f / 60.0f, nullptr);
        Check(std::fabs((cam.pose().yaw - yaw0) - 25.0f * kPi / 180.0f) < 0.01f, "the other way too");
    }
    {  // 8. The shot: blended in from the player's camera, held, handed back once with the last view.
        const Subject s = Heli(60, 80);
        Mat4 follow = matrixOf({0, 1.5f, -4.5f}, 0.0f, 0.6f);
        Shot shot;
        shot.begin(s, follow, 1.1f, 0.0f);
        Check(shot.active() && shot.weight() == 0.0f, "begun: the player's camera is the first view");
        bool weights = true;
        float last = 0.0f;
        for (int i = 0; i < 90; ++i) {
            shot.frame(s, 1.0f / 60.0f, nullptr, follow, 1.1f);
            weights = weights && shot.weight() >= last - 1e-6f;
            last = shot.weight();
        }
        Check(weights && shot.weight() == 1.0f, "the blend in reaches weight 1 in kBlendIn (" + std::to_string(kBlendIn) + " s) and never goes back");
        msm2::camera::CameraNode node;
        float t = 0.0f;
        Check(!shot.takeHandBack(&node, &t), "no hand back while it holds");
        shot.startBlendOut();
        shot.frame(s, 1.0f / 60.0f, nullptr, follow, 1.1f);
        const Mat4 lastView = shot.view();
        Check(!shot.active() && shot.takeHandBack(&node, &t) && t == kBlendOut, "the frame after startBlendOut ends it with a hand back over kBlendOut");
        bool same = true;
        for (int r = 0; r < 4; ++r) same = same && node.m.r[r].x == lastView.r[r].x && node.m.r[r].y == lastView.r[r].y && node.m.r[r].z == lastView.r[r].z;
        Check(same && !shot.takeHandBack(&node, &t), "the hand back's view is the last one shown, and only once");
    }
    {  // 9. The blend in keeps both in the picture: from a player's camera pitched 45 degrees up 1.5 m behind him (the user's, agheli2) the first 0.7 s never lose Trevor for more than a third of a second.
        const Subject s = Heli(60, 80);
        Mat4 follow = matrixOf({0, 1.5f, -1.5f}, 0.0f, 0.79f);
        Shot shot;
        shot.begin(s, follow, 1.1f, 0.0f);
        int trevorOut = 0, longest = 0, run = 0;
        for (int i = 0; i < 42; ++i) {
            shot.frame(s, 1.0f / 60.0f, nullptr, follow, 1.1f);
            const Mat4& m = shot.view();
            Pose p;
            p.position = {m.r[3].x, m.r[3].y, m.r[3].z};
            const Vec3 f = row(m, 2);
            p.yaw = std::atan2(f.x, f.z), p.pitch = std::asin(f.y), p.fov = 2.0f * std::atan(std::tan(shot.fov() * 0.5f) / kAspect);
            const bool in = In(Project(p, {0, 0.9f, 0}));
            trevorOut += !in, run = in ? 0 : run + 1, longest = std::max(longest, run);
        }
        Check(longest <= 12, "starting from the sky-looking follow camera Trevor is out of the picture for at most " + std::to_string(longest) + " frames of the blend in");
    }
    std::printf("grabcam_host: %s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}

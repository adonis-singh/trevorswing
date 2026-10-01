// Native check of the host's MSM2 air handover (msm2host/air.cpp around the ported CheckTransitions and
// TransitionSwing): a ground jump at the SingleJumpConfig speed with RT held and an attach point available must
// start the swing once the state has settled (0.2 s) and the 0.05 s hold has passed, 0.5 m or more above the
// ground; a fall without an attach point must land. Built and run by tools/airtest.sh.
#include <cmath>
#include <cstdio>

#include "msm2host/air.h"

using namespace msm2host;

struct Hooks final : AirHooks {
    bool point = true, swing = false;
    float y = 0, vy = 0;
    bool hunterPoint() override { return point; }
    void startSwing(const msm2::state::SwingStartData&) override { swing = true; }
    bool grounded() override { return vy <= 0 && y < 0.3f; }
    float groundHeight() override { return y; }
};

static int fails = 0;
static void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    fails += !ok;
}

static AirFrame frame(double t, const Hooks& h, float trig) {
    return {t, 1.0f / 60, {0, h.y, 0}, {0, h.y, 0}, {0, h.vy, 3}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, 0, trig};
}

int main() {
    const float dt = 1.0f / 60;
    {
        Hooks h;
        h.vy = std::sqrt(2 * 27 * 2.1f);
        AirDriver d;
        d.reset();
        double t = 0;
        d.begin(kJumpGround, false, frame(t, h, 1), t);
        AirDriver::Result r = AirDriver::Result::None;
        int n = 0;
        while (r == AirDriver::Result::None && n < 200) {
            t += dt;
            h.vy -= 27 * dt;
            h.y += h.vy * dt;
            r = d.check(frame(t, h, 1), h);
            ++n;
        }
        printf("jump: result %d after %d frames (%.3f s), height %.2f m\n", (int)r, n, t, h.y);
        expect(r == AirDriver::Result::Swing && h.swing, "ground jump + RT held -> Swing");
        expect(t > 0.2 && t < 0.3, "swing after the 0.2 s settle and 0.05 s hold");
    }
    {
        Hooks h;
        h.y = 6;
        h.point = false;
        AirDriver d;
        d.reset();
        double t = 0;
        d.begin(kJumpGround, true, frame(t, h, 1), t);
        AirDriver::Result r = AirDriver::Result::None;
        int n = 0;
        while (r == AirDriver::Result::None && n < 200) {
            t += dt;
            h.vy -= 27 * dt;
            h.y += h.vy * dt;
            r = d.check(frame(t, h, 1), h);
            ++n;
        }
        printf("fall: result %d after %d frames (%.3f s)\n", (int)r, n, t);
        expect(r == AirDriver::Result::Land && !h.swing, "fall without attach point -> Land");
    }
    {
        Hooks h;
        h.y = 1.2f;
        h.vy = 8;
        AirDriver d;
        d.reset();
        double t = 0;
        d.begin(kJumpGround, false, frame(t, h, 0), t);
        AirDriver::Result r = AirDriver::Result::None;
        for (int n = 0; n < 30 && r == AirDriver::Result::None; ++n) {
            t += dt;
            r = d.check(frame(t, h, 0), h);
        }
        expect(r == AirDriver::Result::None, "RT released -> no swing");
    }
    {
        // GTA fall of 1 s before the mode switch: the Fall state has settled, only the hold remains.
        Hooks h;
        h.y = 40;
        h.vy = -27;
        AirDriver d;
        d.reset();
        double t = 1.0;
        d.begin(kJumpGround, true, frame(t, h, 1), 0.0);
        AirDriver::Result r = AirDriver::Result::None;
        int n = 0;
        while (r == AirDriver::Result::None && n < 60) {
            t += dt;
            h.vy -= 27 * dt;
            h.y += h.vy * dt;
            r = d.check(frame(t, h, 1), h);
            ++n;
        }
        printf("gta fall: result %d after %d frames (%.3f s)\n", (int)r, n, n * dt);
        expect(r == AirDriver::Result::Swing && n * dt < 0.1f, "GTA fall + RT press -> Swing after the hold only");
    }
    printf("%s\n", fails ? "FAILED" : "ALL PASS");
    return fails != 0;
}

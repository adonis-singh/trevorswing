// The spider sense's look in GTA (msm2host/threat_look.h) against what MSM2's footage shows (dev/spidersense-1 at 60 Hz, game frames
// of round 1: registration 6247, the ring first visible 6250 and full size 6258, the chain first visible 6256, red from 6312 with the
// hit at 6319; docs/log/claude-spidersense.md "The look as MSM2's"). The host's event (halo_start / ranged_warning) comes the frame
// after the registration, so the stage times below are counted from the event.
#include <cmath>
#include <cstdio>

#include "threat_look.h"

using namespace msm2host::look;

namespace {
int fails = 0;
void check(bool ok, const char* what, double got) {
    if (!ok) {
        ++fails;
        std::printf("FAIL %s (%g)\n", what, got);
    }
}
bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
}  // namespace

int main() {
    // The ring: invisible for the first 2 frames after the event (registration 6247, event 6248, first visible 6250).
    check(haloShown(0) == 0 && haloShown(2 * kFrame) == 0, "ring hidden for 2 frames", haloShown(2 * kFrame));
    check(haloShown(3 * kFrame) > 0, "ring visible on the 3rd frame (game frame 6250)", haloShown(3 * kFrame));
    check(near(haloShown(5 * kFrame), 1.0, 1e-6), "ring fully opaque 3 frames after it shows", haloShown(5 * kFrame));
    // Its size: 0.38 when it shows, 1.0 from 8 frames on (6258), monotone.
    check(near(haloScale(2 * kFrame), kHaloFrom, 1e-6), "ring starts at 0.38", haloScale(2 * kFrame));
    check(near(haloScale(10 * kFrame), 1.0, 1e-6) && near(haloScale(100 * kFrame), 1.0, 1e-6), "ring full by frame 10", haloScale(10 * kFrame));
    float last = 0;
    for (int f = 0; f < 14; ++f) {
        const float s = haloScale(f * kFrame);
        check(s >= last, "ring grows monotonically", s);
        last = s;
    }
    // The chain: nothing for 8 frames after the event, full 3 frames later (first visible 6256 = event + 8).
    check(beamShown(8 * kFrame) == 0 && beamShown(9 * kFrame) > 0, "chain shows after 8 frames", beamShown(9 * kFrame));
    check(near(beamShown(11 * kFrame), 1.0, 1e-6), "chain opaque 3 frames later", beamShown(11 * kFrame));
    // Sizes: the ring with its blades is 0.65 m across (0.30 m radius, blades to 1.08; two thirds of the first version's 0.99 m, which the
    // user found too big on screen), the drops 0.105 m wide at 2.25 diameters.
    check(near(kHaloRadius * 2 * 1.08, 0.65, 0.02), "ring with blades 0.65 m across", kHaloRadius * 2 * 1.08);
    check(near(kBeadPitch / kBeadWidth, 2.25, 0.05), "drop pitch 2.25 diameters", kBeadPitch / kBeadWidth);
    // The red fade (0.05 s of the sense manager) is shorter than the 7 frames the red shows before the hit (6312 .. 6319).
    check(kRedFade < 7 * kFrame, "red fade shorter than the red stage", kRedFade);
    if (fails) return 1;
    std::printf("threat_look_host: ok\n");
    return 0;
}

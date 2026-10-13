// MSM2's combat camera hosted (gta/plugin/src/msm2host/combat_camera_host.h, docs/re/combat-camera.md section 7e) through the whole traversal: the
// hero on a flat floor with two peds ahead (ped_world.h), the switch g_combatCamera on. The same pad script runs twice, with the switch off and on:
//   - off: the follow camera alone; its largest step of position and of aim in a frame are the limits for the run with the switch on;
//   - on: the combat camera is asked for on the first frame the peds are there (frame 20: two enemies within the Activation distances, no reason
//     for the follow camera), the stick turns it as it turns the follow camera, and the
//     camera system's blend to it runs 2.0 s; no step of the shown camera is larger than the follow camera's own largest in the same script (a cut at
//     a change of camera would be) and no step stands alone among its neighbours; the hero and both peds are inside the shown frustum while the combat camera is the view; with the peds gone
//     (GTA's death in the test's world) it is kept for Activation.DeactivationDelaySecs (4 s in the install) and the follow camera is back 0.75 s
//     later, again without a step above the limit.
// Usage: combat_camera_host <tuning .tst> <anim graph dir> <game dir> <react .twam> [v: the run with the switch on printed, every 40th frame]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "ped_world.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {
constexpr int kFrames = 1080, kCome = 20, kGone = 600;  // 18 s at 60 fps; the peds are there from frame 20 and die at 10 s
struct Shot {
    Mat4 camera, follow;
    float fov;
    int combat;
    Vec3 hero;
};
Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }
float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The hero runs forward for half a second from frame 30 and the player turns the camera from frame 150 for a second: the follow camera's own motion.
Pad PadAt(int f) {
    Pad pad;
    if (f >= 30 && f < 60) pad.ly = 1.0f;
    if (f >= 150 && f < 210) pad.rx = 0.6f;
    if (f >= 620 && f < 740) pad.ly = 1.0f;  // and a run of two seconds while the combat camera is kept
    return pad;
}
void Peds(PedWorld& world) {
    world.ped[1].m = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {1.5f, 0, 7.0f, 1}}};
    world.ped[2].m = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {-2.0f, 0, 9.0f, 1}}};
}
std::vector<Shot> Run(const char* const* argv, bool combat) {
    PedWorld world;
    Peds(world);
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    HostEnemies enemies(argv[2], argv[3], argv[4]);
    auto traversal = makePorted(argv[1], anim);
    traversal->setGuests(&enemies);
    g_combatCamera = combat;
    Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
    seed.ground = true;
    traversal->enter(seed, world);
    Observed observed{seed.pos, seed.vel};
    std::vector<Shot> shots;
    for (int f = 0; f < kFrames; ++f) {
        world.now = f;
        for (auto& [id, p] : world.ped) p.listed = f >= kCome;
        if (f == kGone)
            for (auto& [id, p] : world.ped) p.dead = true;
        const Output out = traversal->step(kDt, kDt, PadAt(f), observed, world);
        enemies.frame(world, 0.0, kDt, out.enemy);
        observed = {out.pos, out.vel};
        shots.push_back({out.camera, out.cameraFollow, out.cameraFov, out.combatCamera, out.pos});
    }
    g_combatCamera = false;
    return shots;
}
// The largest step of the camera's position (m) and of its aim (degrees) in a frame, from frame `from` on.
void Steps(const std::vector<Shot>& s, size_t from, size_t to, float* move, float* turn, size_t* moveAt, size_t* turnAt) {
    *move = *turn = 0;
    *moveAt = *turnAt = 0;
    for (size_t f = std::max<size_t>(from, 1); f < to; ++f) {
        const Vec3 d = Row(s[f].camera, 3) - Row(s[f - 1].camera, 3);
        const float m = std::sqrt(Dot(d, d));
        const float c = std::clamp(Dot(Row(s[f].camera, 2), Row(s[f - 1].camera, 2)), -1.0f, 1.0f);
        const float t = std::acos(c) * 57.29578f;
        if (m > *move) *move = m, *moveAt = f;
        if (t > *turn) *turn = t, *turnAt = f;
    }
}
// A point inside the shown frustum (the vertical lens out.cameraFov, 16 : 9).
bool Inside(const Shot& s, const Vec3& p) {
    const Vec3 d = p - Row(s.camera, 3);
    const float x = Dot(d, Row(s.camera, 0)), y = Dot(d, Row(s.camera, 1)), z = Dot(d, Row(s.camera, 2));
    const float tv = std::tan(s.fov * 0.5f * 0.0174532925f), th = tv * 16.0f / 9.0f;
    return z > 0.0f && std::fabs(x) <= z * th && std::fabs(y) <= z * tv;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: combat_camera_host <tuning .tst> <anim graph dir> <game dir> <react .twam>\n");
        return 2;
    }
    GameMxcsr game;
    const std::vector<Shot> follow = Run(argv, false), combat = Run(argv, true);
    if (argc > 5)
        for (size_t f = 0; f < combat.size(); f += (f > 830 && f < 890) ? 4 : 40)
            std::printf("      %4zu combat %d  cam %7.2f %6.2f %7.2f  follow %7.2f %6.2f %7.2f  hero %6.2f %5.2f %6.2f  fwd %5.2f %5.2f %5.2f  fov %.1f\n", f, combat[f].combat,
                        combat[f].camera.r[3].x, combat[f].camera.r[3].y, combat[f].camera.r[3].z, combat[f].follow.r[3].x, combat[f].follow.r[3].y, combat[f].follow.r[3].z,
                        combat[f].hero.x, combat[f].hero.y, combat[f].hero.z, combat[f].camera.r[2].x, combat[f].camera.r[2].y, combat[f].camera.r[2].z, combat[f].fov);
    int offShown = 0;
    for (const Shot& s : follow) offShown += s.combat != 0;
    Check(offShown == 0, "switch off: the follow camera is the hero's on every frame");
    float moveLimit, turnLimit;
    size_t at1, at2;
    Steps(follow, 1, follow.size(), &moveLimit, &turnLimit, &at1, &at2);
    std::printf("      the follow camera's own largest step in the script: %.4f m (frame %zu), %.3f deg (frame %zu)\n", moveLimit, at1, turnLimit, at2);

    // The request and the blend in.
    size_t asked = combat.size(), whole = combat.size(), back = combat.size();
    for (size_t f = 0; f < combat.size(); ++f) {
        if (asked == combat.size() && combat[f].combat) asked = f;
        if (whole == combat.size() && combat[f].combat == 2) whole = f;
        if (whole != combat.size() && back == combat.size() && combat[f].combat == 0) back = f;
    }
    Check(asked == size_t(kCome), "the combat camera is asked for on the first frame with the enemies (frame " + std::to_string(asked) + ")");
    Check(whole != combat.size() && std::abs(int(whole) - int(asked) - 120) <= 1,
          "the blend to it runs 2.0 s (" + std::to_string(int(whole) - int(asked)) + " frames at 60 fps)");
    Check(back != combat.size() && std::abs(int(back) - kGone - 240) <= 2,
          "it is kept 4 s after the last enemy is gone (the follow camera is asked for " + std::to_string(int(back) - kGone) + " frames after)");

    // The steps: from the second frame (the first is the seed's camera) to the end, the changes of camera included.
    float move, turn;
    Steps(combat, 1, combat.size(), &move, &turn, &at1, &at2);
    char line[200];
    std::snprintf(line, sizeof line, "no step of the camera's position above the follow camera's own (%.4f m at frame %zu, limit %.4f)", move, at1, moveLimit);
    Check(move <= moveLimit, line);
    std::snprintf(line, sizeof line, "no step of the camera's aim above the follow camera's own (%.3f deg at frame %zu, limit %.3f)", turn, at2, turnLimit);
    Check(turn <= turnLimit, line);

    // The stick (frames 150 .. 210) turns the combat camera as far as it turns the follow camera in the same script.
    const auto yawOf = [](const Shot& s) { return std::atan2(s.camera.r[2].x, s.camera.r[2].z) * 57.29578f; };
    const float turnedFollow = yawOf(follow[260]) - yawOf(follow[140]), turnedCombat = yawOf(combat[260]) - yawOf(combat[140]);
    std::snprintf(line, sizeof line, "the stick turns the combat camera as the follow camera (%.2f deg, the follow camera %.2f)", turnedCombat, turnedFollow);
    Check(std::fabs(turnedFollow) > 1.0f && std::fabs(turnedCombat - turnedFollow) < 0.5f, line);

    // No cut: a step of more than a centimetre is never more than three times the larger of its neighbours (a cut is one frame's step alone).
    int cuts = 0;
    size_t cutAt = 0;
    const auto stepOf = [&](size_t f) {
        const Vec3 d = Row(combat[f].camera, 3) - Row(combat[f - 1].camera, 3);
        return std::sqrt(Dot(d, d));
    };
    for (size_t f = 2; f + 1 < combat.size(); ++f)
        if (stepOf(f) > 0.01f && stepOf(f) > 3.0f * std::max(stepOf(f - 1), stepOf(f + 1))) cuts++, cutAt = f;
    Check(cuts == 0, "no cut of the camera's position (" + std::to_string(cuts) + " one-frame steps, the last at frame " + std::to_string(cutAt) + ")");

    // The framing while the combat camera is the view and the peds live.
    int shown = 0, heroOut = 0, pedOut[2] = {0, 0};
    for (size_t f = whole; f < size_t(kGone) && f < combat.size(); ++f) {
        ++shown;
        heroOut += !Inside(combat[f], combat[f].hero);
        pedOut[0] += !Inside(combat[f], {1.5f, 1.0f, 7.0f});
        pedOut[1] += !Inside(combat[f], {-2.0f, 1.0f, 9.0f});
    }
    Check(shown > 0 && heroOut == 0, "the hero is inside the frustum on every frame of the combat camera (" + std::to_string(heroOut) + " of " + std::to_string(shown) + " out)");
    Check(shown > 0 && pedOut[0] == 0 && pedOut[1] == 0,
          "both peds are inside the frustum on every frame of the combat camera (" + std::to_string(pedOut[0]) + " and " + std::to_string(pedOut[1]) + " frames out)");

    // The blend back: the shown camera is the follow camera's own again 0.75 s after the request.
    size_t same = combat.size();
    for (size_t f = back; f < combat.size(); ++f) {
        const Vec3 d = Row(combat[f].camera, 3) - Row(combat[f].follow, 3);
        if (std::sqrt(Dot(d, d)) < 1e-4f) {
            same = f;
            break;
        }
    }
    Check(back != combat.size() && same != combat.size() && std::abs(int(same) - int(back) - 45) <= 1,
          "the blend back to the follow camera runs 0.75 s (" + std::to_string(int(same) - int(back)) + " frames)");
    std::printf("%s (%d failed)\n", g_fails ? "FAIL" : "PASS", g_fails);
    return g_fails ? 1 : 0;
}

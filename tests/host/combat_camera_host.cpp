// MSM2's combat camera hosted (gta/plugin/src/msm2host/combat_camera_host.h, docs/re/combat-camera.md section 7e) through the whole traversal: the
// hero on a flat floor with two peds ahead (ped_world.h), the switch g_combatCamera on. The same pad script runs twice, with the switch off and on:
//   - off: the follow camera alone; its largest step of position and of aim in a frame are the limits for the run with the switch on;
//   - on: the combat camera is asked for on the first frame the peds are there (frame 20: two enemies within the Activation distances, no reason
//     for the follow camera), the stick turns it as it turns the follow camera, and the
//     camera system's blend to it runs 2.0 s; no step of the shown camera is larger than the follow camera's own largest in the same script (a cut at
//     a change of camera would be) and no step stands alone among its neighbours; the hero and both peds are inside the shown frustum while the combat camera is the view; with the peds gone
//     (GTA's death in the test's world) it is kept for Activation.DeactivationDelaySecs (4 s in the install) and the follow camera is back 0.75 s
//     later, again without a step above the limit;
//   - on, what GTA is handed (gtaCamera of coords.h, the function Host::step gives SET_CAM_COORD / SET_CAM_ROT / SET_CAM_FOV from, and the log's
//     host_cam_* columns): in GTA's axes the camera is behind the hero, above his root, 4 to 8 m from it and never under the floor on every frame, and
//     its lens while the combat camera is the view is the install's ContextGround FOV (80 degrees across: 50.5 vertical). The floor stops a sphere
//     that starts in it, as GtaWorld's sphere cast does (PedWorld::solidFloor): the first live look (cam-two-20261013-091731) had the blender without
//     a base context, the boom's start on the ground and the camera 0.25 m from the hero's feet with the follow camera's lens;
//   - on, with the peds there from the hand-over's own frame (the hero is not on the ground yet in the rig's first frames, so the blender's first
//     base context is the host's Ground and not the hero's flags'): the same of what GTA is handed, and no step above the limit.
//   - only the fight counts ([ours], the user, 2026-10-06: "in combat should only begin once fight begins"): the same two peds standing by, not in a fight with the
//     hero (WorldEnemy::fighting false): the follow camera on every frame; and from his first hit it comes on: the hero swings at the nearer of two peds standing
//     by: no combat camera before the swing, asked for on the swing's first frame (the ped of the melee move counts, its hit lands 0.4 s later) and kept while
//     the struck ped is in the fight;
//   - the largest-step comparisons allow a float step or two (kStepSlackMove / kStepSlackTurn); and the change of the step from frame to frame (the second
//     difference of the position and of the aim) is never above the follow camera's own largest, which sees a jump out and back that the step limit does not.
// Usage: combat_camera_host <tuning .tst> <anim graph dir> <game dir> <react .twam> [v: the run with the switch on printed, every 40th frame]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "combat_camera_host.h"
#include "coords.h"
#include "ped_world.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {
// The two runs' largest steps are compared with this much slack. They are two cameras at different places: a step is the difference of two positions, each the
// end of a chain of float operations, so two cameras in the same motion differ by a few float steps (one is 2.4e-7 m at 3 m). Seen with the hero's motion
// identical in both runs (same step to 9 digits on every frame), at frames 730 .. 734 the two cameras' steps are equal to 9 digits but at frame 732: the follow
// camera's 0.094180532 m against the combat camera's 0.094181620 m, 1.09e-6 m (a thousandth of a millimetre). A cut or a jump is far above this (centimetres).
constexpr float kStepSlackMove = 1e-5f, kStepSlackTurn = 1e-4f;
constexpr int kFrames = 1080, kCome = 20, kGone = 600;  // 18 s at 60 fps; the peds are there from frame 20 and die at 10 s
struct Shot {
    Mat4 camera, follow;
    float fov;
    int combat;
    Vec3 hero;
    GtaCamera gta;  // what the plugin hands GTA's script camera of this frame
    GVec root;      // the ped's place as the plugin sets it (his root, 1 m above his feet)
};
// GTA's side of a shot: the hero's root from the camera (m, GTA's axes: z up), along the view GTA builds from the angles it is handed.
struct Seen {
    float distance, above, ahead;
};
Seen SeenByGta(const Shot& s) {
    const Mat4 view = cameraFromGta(s.gta.position, s.gta.rotation);
    const GVec forward = toGta(row(view, 2));
    const GVec d{s.root.x - s.gta.position.x, s.root.y - s.gta.position.y, s.root.z - s.gta.position.z};
    return {std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), -d.z, d.x * forward.x + d.y * forward.y + d.z * forward.z};
}
Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }
float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The hero runs forward for half a second from frame 30 and the player turns the camera from frame 150 for a second: the follow camera's own motion.
Pad PadAt(int f, bool runAtHandBack) {
    Pad pad;
    if (f >= 30 && f < 60) pad.ly = 1.0f;
    if (f >= 150 && f < 210) pad.rx = 0.6f;
    if (f >= 620 && f < 740) pad.ly = 1.0f;  // and a run of two seconds while the combat camera is kept
    if (runAtHandBack && f >= 800 && f < 960) pad.ly = 1.0f;  // runAtHandBack: another across the frame the follow camera is asked for (kGone + 240): the hero moves on it
    return pad;
}
void Peds(PedWorld& world) {
    world.ped[1].m = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {1.5f, 0, 7.0f, 1}}};
    world.ped[2].m = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {-2.0f, 0, 9.0f, 1}}};
}
std::vector<Shot> Run(const char* const* argv, bool combat, int come = kCome, bool fighting = true, bool runAtHandBack = false) {
    PedWorld world;
    world.solidFloor = true;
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
        for (auto& [id, p] : world.ped) p.listed = f >= come, p.fighting = fighting;  // fighting: GTA's combat AI has them on the hero
        if (f == kGone)
            for (auto& [id, p] : world.ped) p.dead = true;
        const Output out = traversal->step(kDt, kDt, PadAt(f, runAtHandBack), observed, world);
        enemies.frame(world, 0.0, kDt, out.enemy);
        observed = {out.pos, out.vel};
        shots.push_back({out.camera, out.cameraFollow, out.cameraFov, out.combatCamera, out.pos, gtaCamera(out.camera, out.cameraFov), toGta(out.pos)});
    }
    g_combatCamera = false;
    return shots;
}
// The first hit. Two peds stand by (not in a fight: no combat camera), the hero presses X at frame kPress at the nearer (1.6 m ahead); the ped survives it (the one-hit rule off) and a ped
// his hit struck is in the fight while it is listed, as GtaWorld::enemies has it (PedWorld::struckFight).
struct FirstHit {
    int moveStart = -1, hitAt = -1, asked = -1, whole = -1, shownBefore = 0, droppedAfter = 0;  // frames: the melee move's first (state melee_synced), the first World::hitPed, the first combat != 0, == 2;
    // the frames before the move with the camera asked for; the frames from the move on with it not asked for after it was
};
constexpr int kPress = 90, kNear = 7, kFar = 8;  // not 1 and 2: the hero's own id is one of the small ones
FirstHit HitRun(const char* const* argv) {
    PedWorld world;
    world.solidFloor = true;
    world.struckFight = true;
    world.ped[kNear].m = PedAt(0, 1.6f);
    world.ped[kFar].m = PedAt(-2.0f, 9.0f);
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    HostEnemies enemies(argv[2], argv[3], argv[4]);
    auto traversal = makePorted(argv[1], anim);
    traversal->setGuests(&enemies);
    g_combatCamera = true;
    g_oneHit = false;
    Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
    seed.ground = true;
    traversal->enter(seed, world);
    Observed observed{seed.pos, seed.vel};
    FirstHit r;
    for (int f = 0; f < 420; ++f) {
        world.now = f;
        Pad pad;
        if (f >= kPress && f < kPress + 5) pad.buttons = Pad::X;
        const Output out = traversal->step(kDt, kDt, pad, observed, world);
        enemies.frame(world, 0.0, kDt, out.enemy);
        observed = {out.pos, out.vel};
        if (r.moveStart < 0 && std::string(out.state) == "melee_synced") r.moveStart = f;
        if (r.hitAt < 0 && world.ped[kNear].hits > 0) r.hitAt = f;
        if (r.asked < 0 && out.combatCamera) r.asked = f;
        if (r.whole < 0 && out.combatCamera == 2) r.whole = f;
        if (f < r.moveStart || r.moveStart < 0) r.shownBefore += out.combatCamera != 0;
        else if (r.asked >= 0 && !out.combatCamera) ++r.droppedAfter;
    }
    g_combatCamera = false;
    g_oneHit = true;
    return r;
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
// The largest change of the camera's step from one frame to the next, the second difference of its position (m) and of its aim (the forward axis, in degrees: its
// vector difference times 57.3), as vectors so that a jump out and back is seen: |(p[i] - p[i-1]) - (p[i-1] - p[i-2])|.
void Jerk(const std::vector<Shot>& s, float* move, float* turn, size_t* moveAt, size_t* turnAt) {
    *move = *turn = 0;
    *moveAt = *turnAt = 0;
    for (size_t f = 2; f < s.size(); ++f) {
        for (int axis : {3, 2}) {
            const Vec3 d = (Row(s[f].camera, axis) - Row(s[f - 1].camera, axis)) - (Row(s[f - 1].camera, axis) - Row(s[f - 2].camera, axis));
            const float j = std::sqrt(Dot(d, d)) * (axis == 3 ? 1.0f : 57.29578f);
            float* worst = axis == 3 ? move : turn;
            size_t* at = axis == 3 ? moveAt : turnAt;
            if (j > *worst) *worst = j, *at = f;
        }
    }
}
// A point inside the shown frustum (the vertical lens out.cameraFov, 16 : 9).
bool Inside(const Shot& s, const Vec3& p) {
    const Vec3 d = p - Row(s.camera, 3);
    const float x = Dot(d, Row(s.camera, 0)), y = Dot(d, Row(s.camera, 1)), z = Dot(d, Row(s.camera, 2));
    const float tv = std::tan(s.fov * 0.5f * 0.0174532925f), th = tv * 16.0f / 9.0f;
    return z > 0.0f && std::fabs(x) <= z * th && std::fabs(y) <= z * tv;
}
// What GTA is handed on every frame of a run with the switch on: its place against the hero's root, the view its angles give, its lens.
void Handed(const std::vector<Shot>& combat, const std::vector<Shot>& follow, size_t whole, const std::string& run) {
    char line[240];
    float least = 1e9f, most = 0, lowest = 1e9f, leastAbove = 1e9f, leastAhead = 1e9f;
    size_t leastAt = 0, mostAt = 0, lowestAt = 0, aboveAt = 0;
    for (size_t f = 0; f < combat.size(); ++f) {
        const Seen seen = SeenByGta(combat[f]);
        if (seen.distance < least) least = seen.distance, leastAt = f;
        if (seen.distance > most) most = seen.distance, mostAt = f;
        if (seen.above < leastAbove) leastAbove = seen.above, aboveAt = f;
        if (combat[f].gta.position.z < lowest) lowest = combat[f].gta.position.z, lowestAt = f;
        leastAhead = std::min(leastAhead, seen.ahead);
    }
    std::snprintf(line, sizeof line, "GTA's camera is 4 to 8 m from the hero's root (%.2f m at frame %zu .. %.2f m at frame %zu)", least, leastAt, most, mostAt);
    Check(least >= 4.0f && most <= 8.0f, run + line);
    std::snprintf(line, sizeof line, "GTA's camera is above the hero's root (least %.2f m above, frame %zu) and above the floor (lowest %.2f m, frame %zu)", leastAbove, aboveAt,
                  lowest, lowestAt);
    Check(leastAbove > 0.0f && lowest > 0.5f, run + line);
    std::snprintf(line, sizeof line, "the hero is ahead of GTA's camera along the view its angles give (least %.2f m)", leastAhead);
    Check(leastAhead >= 3.5f, run + line);
    // The lens handed to SET_CAM_FOV while the combat camera is the view and the peds live: ContextGround's FOV, 80 degrees across at 16 : 9.
    const float ground = 2.0f * std::atan(std::tan(40.0f * 0.0174532925f) * 9.0f / 16.0f) * 57.29578f;
    float lensLow = 1e9f, lensHigh = 0;
    for (size_t f = whole; f < size_t(kGone) && f < combat.size(); ++f) lensLow = std::min(lensLow, combat[f].gta.fov), lensHigh = std::max(lensHigh, combat[f].gta.fov);
    std::snprintf(line, sizeof line, "GTA's lens while the combat camera is the view is ContextGround's (%.2f .. %.2f deg vertical, the context's %.2f; the follow camera's %.2f)",
                  lensLow, lensHigh, ground, follow.back().fov);
    Check(std::fabs(lensLow - ground) < 0.05f && std::fabs(lensHigh - ground) < 0.05f, run + line);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: combat_camera_host <tuning .tst> <anim graph dir> <game dir> <react .twam>\n");
        return 2;
    }
    GameMxcsr game;
    const std::vector<Shot> follow = Run(argv, false);
    g_combatCameraTest = {};
    g_combatCameraTest.record = true;  // every blend the host starts: its time, type and flags (from the request functions 0x105eb60 / 0x105f0e0)
    const std::vector<Shot> combat = Run(argv, true);
    const std::vector<CombatCameraTestSeam::Switch> switches = g_combatCameraTest.switches, got = g_combatCameraTest.followBlends;
    g_combatCameraTest = {};
    if (argc > 5) {
        std::printf("      frame, the flag, GTA's camera (x y z, pitch roll yaw, lens), the hero's root from it: m, m below the camera, m ahead\n");
        for (size_t f = 0; f < combat.size(); f += (f > 830 && f < 890) ? 4 : 40) {
            const Shot& c = combat[f];
            const Seen seen = SeenByGta(c);
            std::printf("      %4zu combat %d  cam %7.2f %7.2f %6.2f  rot %6.2f %5.2f %7.2f  lens %.2f  root %7.2f %7.2f %5.2f: %.2f m, %5.2f below, %.2f ahead\n", f, c.combat,
                        c.gta.position.x, c.gta.position.y, c.gta.position.z, c.gta.rotation.x, c.gta.rotation.y, c.gta.rotation.z, c.gta.fov, c.root.x, c.root.y, c.root.z,
                        seen.distance, seen.above, seen.ahead);
        }
    }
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
    char line[240];
    std::snprintf(line, sizeof line, "no step of the camera's position above the follow camera's own (%.4f m at frame %zu, limit %.4f; %.2e m over of the %.0e allowed)", move, at1,
                  moveLimit, std::max(0.0f, move - moveLimit), kStepSlackMove);
    Check(move <= moveLimit + kStepSlackMove, line);
    std::snprintf(line, sizeof line, "no step of the camera's aim above the follow camera's own (%.3f deg at frame %zu, limit %.3f; %.2e deg over of the %.0e allowed)", turn, at2,
                  turnLimit, std::max(0.0f, turn - turnLimit), kStepSlackTurn);
    Check(turn <= turnLimit + kStepSlackTurn, line);

    // The change of the step (the second difference), over the whole script, the two blends and their ends included: the combat run's largest is not above the follow run's.
    // As seen: the follow camera's largest change of position is 0.012014 m at frame 29 (the hero starts to run); the combat camera's is 0.011762 m at frame 210 (the stick
    // stops), and 0.0108 m at frame 21 (the blend's second frame) and 0.0058 m at frame 747 (the end of the run) are the next: all below the follow run's, so the blends need
    // no exception and the position needs no slack (the margin is 2.5e-4 m; the float noise of a second difference is about 5e-7). A jump of 2 cm out and back is 0.04 m.
    {
        float jerkFollow, jerkTurnFollow, jerkCombat, jerkTurnCombat;
        size_t a1, a2, b1, b2;
        Jerk(follow, &jerkFollow, &jerkTurnFollow, &a1, &a2);
        Jerk(combat, &jerkCombat, &jerkTurnCombat, &b1, &b2);
        std::printf("      the largest change of the camera's step: follow %.6f m (frame %zu), %.7f deg (frame %zu); combat %.6f m (frame %zu), %.7f deg (frame %zu)\n", jerkFollow, a1,
                    jerkTurnFollow, a2, jerkCombat, b1, jerkTurnCombat, b2);
        std::snprintf(line, sizeof line, "no change of the camera's step (second difference of its position) above the follow camera's own (%.6f m at frame %zu, limit %.6f at %zu)",
                      jerkCombat, b1, jerkFollow, a1);
        Check(jerkCombat <= jerkFollow, line);
        // The aim's two largest are the same stick turn in both runs (0.1347776 deg at frame 150 in both): equal but for float noise. A second difference of four rounded
        // unit-vector components is at most 4 x 6e-8 x 57.3 = 1.4e-5 deg: kStepSlackTurn (1e-4) covers it.
        std::snprintf(line, sizeof line, "no change of the camera's aim step above the follow camera's own (%.7f deg at frame %zu, limit %.7f at %zu; %.2e over of the %.0e allowed)", jerkTurnCombat,
                      b2, jerkTurnFollow, a2, std::max(0.0f, jerkTurnCombat - jerkTurnFollow), kStepSlackTurn);
        Check(jerkTurnCombat <= jerkTurnFollow + kStepSlackTurn, line);
    }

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

    Handed(combat, follow, whole, "");
    {
        // [ours] From his first hit it comes on: two peds stand by (not in a fight), the hero presses X at the near one. The fight begins with his swing: the ped of the
        // melee move he is in counts from the move's first frame (a swing whose hit lands 0.4 s later), and from the hit on the struck ped is in the fight as GtaWorld has it.
        const FirstHit h = HitRun(argv);
        char l[260];
        std::snprintf(l, sizeof l, "peds standing by, the hero not yet swinging: no combat camera on the %d frames before his swing (the swing starts at frame %d)", h.shownBefore, h.moveStart);
        Check(h.moveStart >= kPress && h.shownBefore == 0, l);
        std::snprintf(l, sizeof l, "his first hit brings it on: asked for at frame %d, the swing starts at %d and the hit lands at %d", h.asked, h.moveStart, h.hitAt);
        Check(h.moveStart >= 0 && h.hitAt > h.moveStart && std::abs(h.asked - h.moveStart) <= 1 && h.asked < h.hitAt, l);
        std::snprintf(l, sizeof l, "it blends in over 2.0 s (%d frames) and is kept while the struck ped is in the fight (%d frames off after)", h.whole - h.asked, h.droppedAfter);
        Check(h.asked >= 0 && std::abs(h.whole - h.asked - 120) <= 1 && h.droppedAfter == 0, l);
    }
    {
        // [ours] Only the fight counts: the same two peds standing by, not in a fight with the hero: the follow camera on every frame.
        int shownIdle = 0;
        for (const Shot& s : Run(argv, true, kCome, false)) shownIdle += s.combat != 0;
        Check(shownIdle == 0, "peds that are not in the fight: no combat camera (" + std::to_string(shownIdle) + " frames shown)");
    }
    {
        // The peds there from the hand-over's own frame.
        const std::vector<Shot> early = Run(argv, true, 0);
        size_t wholeEarly = early.size();
        for (size_t f = 0; f < early.size() && wholeEarly == early.size(); ++f)
            if (early[f].combat == 2) wholeEarly = f;
        Handed(early, follow, wholeEarly, "peds from frame 0: ");
        Steps(early, 1, early.size(), &move, &turn, &at1, &at2);
        std::snprintf(line, sizeof line, "peds from frame 0: no step of the camera's position above the follow camera's own (%.4f m at frame %zu, limit %.4f; %.2e m over of the %.0e allowed)", move, at1,
                      moveLimit, std::max(0.0f, move - moveLimit), kStepSlackMove);
        Check(early[0].combat != 0 && move <= moveLimit + kStepSlackMove, line);
    }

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

    // The requests' own words (msm2/combat_request.h): the host takes each blend's time, type and flags from the request functions, so the blend in is type 1 with flags
    // 0x81 and the blend back is type 1 too (MSM2's 0x105f0e0 in mode 0 with the combat camera shown; the follow camera's other requests are type 0).
    // Note on the blend back's type: the check is of what the host hands out (CombatCameraOut::blendType); HostCamera::push still builds the blend with type 0.
    {
        const bool two = switches.size() == 2 && switches[0].camera == 2 && switches[1].camera == 1;
        char l[260];
        std::snprintf(l, sizeof l, "the blend in is the request's: 2.0 s, type %u, flags 0x%x (%zu blends started)", two ? switches[0].type : 9u, two ? switches[0].flags : 0u, switches.size());
        Check(two && switches[0].time == 2.0f && switches[0].type == 1 && switches[0].flags == 0x81, l);
        std::snprintf(l, sizeof l, "the blend back is type 1, as MSM2's request 0x105f0e0 makes it from the combat camera (the host's own was 0): %.2f s, type %u, flags 0x%x", two ? switches[1].time : -1.0f,
                      two ? switches[1].type : 9u, two ? switches[1].flags : 0u);
        Check(two && switches[1].time == 0.75f && switches[1].type == 1 && switches[1].flags == 0x81, l);
        // What the follow camera's own blend node got (HostCamera::push through activateFrom's request), not only what the host asked for.
        std::snprintf(l, sizeof l, "the follow camera's blend node has the request's type and flags on the way back: %.2f s, type %u, flags 0x%x (%zu hand-backs)",
                      got.size() == 1 ? got[0].time : -1.0f, got.size() == 1 ? got[0].type : 9u, got.size() == 1 ? got[0].flags : 0u, got.size());
        Check(got.size() == 1 && got[0].time == 0.75f && got[0].type == 1 && got[0].flags == 0x81, l);
    }
    {
        // With the combat mover's past-limit byte set when the fight ends, the switch back is a cut: time 0 (type 1 still). Its flags are 0x81: the request takes flag 2
        // from the time it was ASKED with (the selection's -1, which is 0.75 s) before it cuts, so a cut after a request for 0.75 s does not carry flag 2 (only a request
        // whose own time is under 0.0001 s does).
        g_combatCameraTest = {};
        g_combatCameraTest.record = g_combatCameraTest.pastLimit = true;
        const std::vector<Shot> cut = Run(argv, true);
        const std::vector<CombatCameraTestSeam::Switch> cutSwitches = g_combatCameraTest.switches;
        g_combatCameraTest = {};
        size_t cutBack = cut.size(), cutSame = cut.size();
        for (size_t f = 0; f < cut.size(); ++f) {
            if (cutBack == cut.size() && f > size_t(kGone) && cut[f].combat == 0 && cut[f - 1].combat != 0) cutBack = f;
            if (cutBack != cut.size() && f >= cutBack && cutSame == cut.size() && std::sqrt(Dot(Row(cut[f].camera, 3) - Row(cut[f].follow, 3), Row(cut[f].camera, 3) - Row(cut[f].follow, 3))) < 1e-4f)
                cutSame = f;
        }
        char l[260];
        const bool two = cutSwitches.size() == 2 && cutSwitches[1].camera == 1;
        std::snprintf(l, sizeof l, "past the limit, the switch back is a cut: %.2f s, type %u, flags 0x%x (the follow camera's own again %d frames after)", two ? cutSwitches[1].time : -1.0f,
                      two ? cutSwitches[1].type : 9u, two ? cutSwitches[1].flags : 0u, int(cutSame) - int(cutBack));
        Check(two && cutSwitches[1].time == 0.0f && cutSwitches[1].type == 1 && cutSwitches[1].flags == 0x81, l);
    }
    {
        // The frame the follow camera is asked for, with the hero running (the pad keeps the stick forward from frame 800; the request is at kGone + 240). MSM2 pushes
        // the blend inside the selection (0x35df670 -> 0x2986790, before the follow camera's frame): the from node is the combat camera as the last frame showed it and its
        // local pose is measured against the follow camera's actor as the activation left it; the actor's frame then runs and the system update puts the to node on it, so
        // the shown camera moves on the request's frame with the follow camera's step. A camera that stands still on that frame (the pose measured after the follow
        // camera's frame, as the first version of the host did) is a one-frame hold: the live run cam6-run-20261013-105010 had 0.000 m against 0.095 m on both sides.
        const std::vector<Shot> run = Run(argv, true, kCome, true, true);
        size_t at = run.size();
        for (size_t f = size_t(kGone) + 1; f < run.size() && at == run.size(); ++f)
            if (run[f].combat == 0 && run[f - 1].combat != 0) at = f;
        const auto camStep = [&](size_t f) {
            const Vec3 d = Row(run[f].camera, 3) - Row(run[f - 1].camera, 3);
            return std::sqrt(Dot(d, d));
        };
        const auto heroStep = [&](size_t f) {
            const Vec3 d = run[f].hero - run[f - 1].hero;
            return std::sqrt(Dot(d, d));
        };
        float lo = 1e9f, hi = 0.0f;
        for (size_t f = at - 3; f < at + 4; ++f)
            if (f != at) lo = std::min(lo, camStep(f)), hi = std::max(hi, camStep(f));
        char l[260];
        std::snprintf(l, sizeof l, "the hero runs on the request's frame %zu (%.4f m a frame)", at, at < run.size() ? heroStep(at) : 0.0f);
        Check(at < run.size() && heroStep(at) > 0.05f, l);
        std::snprintf(l, sizeof l, "the camera's step on the request's frame is its neighbours' (%.4f m; the three frames each side %.4f .. %.4f)", camStep(at), lo, hi);
        Check(at < run.size() && camStep(at) >= 0.9f * lo && camStep(at) <= 1.1f * hi, l);
    }
    {
        // The same for the request for the combat camera, with the hero running on its frame (the peds are listed from frame 40, the pad's first run is frames 30 .. 60).
        const std::vector<Shot> run = Run(argv, true, 40);
        size_t at = run.size();
        for (size_t f = 1; f < run.size() && at == run.size(); ++f)
            if (run[f].combat != 0 && run[f - 1].combat == 0) at = f;
        const auto camStep = [&](size_t f) {
            const Vec3 d = Row(run[f].camera, 3) - Row(run[f - 1].camera, 3);
            return std::sqrt(Dot(d, d));
        };
        // The blend in starts from the follow camera of this frame (HostCombatCamera::enter: its from node is the follow camera's matrix after its frame), so the
        // shown camera goes on with the follow camera's step; no hold here.
        float lo = 1e9f, hi = 0.0f;
        for (size_t f = at - 3; f < at + 4; ++f)
            if (f != at) lo = std::min(lo, camStep(f)), hi = std::max(hi, camStep(f));
        char l[260];
        std::snprintf(l, sizeof l, "the camera's step on the request's first frame %zu (the blend in) is its neighbours' (%.4f m; the three frames each side %.4f .. %.4f; the hero %.4f m a frame)", at,
                      camStep(at), lo, hi, std::sqrt(Dot(run[at].hero - run[at - 1].hero, run[at].hero - run[at - 1].hero)));
        Check(at < run.size() && camStep(at) >= 0.9f * lo && camStep(at) <= 1.1f * hi, l);
    }
    std::printf("%s (%d failed)\n", g_fails ? "FAIL" : "PASS", g_fails);
    return g_fails ? 1 : 0;
}

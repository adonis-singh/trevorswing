// The host's mover frame (gta/plugin/src/msm2host/mover.cpp) against MSM2's on the recorded landing predictor calls
// 0x1455380 (landing.spec post dump 'mover': the hero's MoverStandard after the frame's mover job). For each pair of
// consecutive frames k-1, k the host starts from frame k-1's mover, takes frame k's target as the actor position and,
// after the queue, as the mover's target in place of the body processor's (body_oracle checks that), and frame k's
// queued move, move time, up axis +0x104, probe offset +0x8c (the states set both, e.g. leaving a wall in
// zip_wall), probe length +0xac (written outside the job; swing_hang 12342 shrinks it by an ulp a frame, and an
// airborne frame's height above is it) and ground offset +0x128, also after the queue with the lift +0x134 (vf27
// writes both from the +0x740 rider, which the dump does not hold; MSM2 rides in falls_landings), plus +0x77c bit 28
// when frame k has it (Jump/Fall batch A 0x12df410 sets it after its landing predictor call, which is the dump, so it
// was set before frame k's job), and its world answers the probes (sweep, down ray, 8 side rays, in issue order)
// with frame k's recorded ground: the sweep at its hit position with its normal, the rays 1 m below it (their hits are not
// recorded; that far below, collect neither merges their flags nor takes their normals), the down ray with the
// ground normal and a side ray with its side normal when that is set. Mode,
// contact time, heights, the ground record's geometry, the eased target, the placed actor position (frame record and
// end position) must equal frame k's.
// MSM2's queued position +0x11c carries vf22's gravity and vf27's rider motion, which the dump does not separate;
// the job here starts from frame k-1's. Pairs whose frame start is not frame k-1's mover
// position (the states moved it after the dump) are skipped, and so are pairs whose target delta +0x3b8 differs (the
// queued position moved after frame k-1's dump).
//
//   mover_host <recordings> <testset>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "../common/recording.h"
#include "mover.h"

using msm2::Vec3;
namespace mv = msm2::mover;

namespace {

// Answers the i-th probe of a frame with the recorded ground.
struct RecordedGround final : msm2host::World {
    const mv::MoverStandard* want = nullptr;
    int probe = 0;
    void gather(Vec3, float, std::vector<msm2host::Volume>&) override { std::abort(); }
    bool ray(Vec3, Vec3, msm2host::RayHit& hit) override { return answer(hit); }
    bool sweep(Vec3, Vec3, float, msm2host::RayHit& hit) override { return answer(hit); }
    bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
    void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
    msm2::Mat4 entityTransform(int) override { std::abort(); }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { std::abort(); }
    bool answer(msm2host::RayHit& hit) {
        const int i = probe++;
        const mv::GroundRecord& g = want->ground;
        if (!g.found) return false;
        const Vec3 n = i < 2 ? g.normal : g.sides[i - 2];
        if (i >= 2 && n.x == 0.0f && n.y == 0.0f && n.z == 0.0f) return false;
        hit = {};
        hit.pos = i == 0 ? g.hit : Vec3{g.hit.x, g.hit.y - 1.0f, g.hit.z};
        hit.normal = n;
        return true;
    }
};

bool same(const Vec3& a, const Vec3& b) { return !std::memcmp(&a, &b, sizeof a); }

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    ts::set_game_mxcsr();
    ts::Checker chk{"mover_host"};
    long pairs = 0, skipped = 0, queued = 0, grounded = 0, standing = 0;
    for (auto& dir : ts::testset(argv[1], argv[2])) {
        auto rec = ts::Recording::load(dir, {"fn_1455380"});
        if (!rec.hook_by_name("fn_1455380")) continue;
        std::map<uint32_t, mv::MoverStandard> frames;
        for (auto& c : rec.calls("fn_1455380")) {
            const auto d = c.post_dump("mover");
            mv::MoverStandard m;
            std::memcpy(&m, d.data(), sizeof m);
            frames.emplace(m.frameId, m);
        }
        for (auto& [id, prev] : frames) {
            auto it = frames.find(id + 1);
            if (it == frames.end()) continue;
            const mv::MoverStandard& want = it->second;
            const Vec3 start = {want.target.x - want.frameMove.x, want.target.y - want.frameMove.y,
                                want.target.z - want.frameMove.z};
            if (!same(start, prev.position)) {
                ++skipped;
                continue;
            }
            RecordedGround world;
            world.want = &want;
            mv::MoverStandard m = prev;
            m.groundOffset = want.groundOffset;
            m.up = want.up;
            m.offset = want.offset;
            m.length = want.length;
            m.flags2 |= want.flags2 & 0x10000000;
            msm2host::HostSurfaces surfaces;
            msm2host::HostMover host;
            host.world = &world;
            host.mover = &m;
            host.surfaces = &surfaces;
            host.actor.r[0] = {1, 0, 0, 0};
            host.actor.r[1] = {0, 1, 0, 0};
            host.actor.r[2] = {0, 0, 1, 0};
            host.actor.r[3] = {want.target.x, want.target.y, want.target.z, 1};
            host.queue(want.moveTime);
            m.groundOffset = want.groundOffset;
            m.groundLift = want.groundLift;
            m.queued = prev.queued;
            m.target = want.target;
            host.job();
            if (!same(m.targetDelta, want.targetDelta)) {
                ++queued;
                continue;
            }
            ++pairs;
            grounded += want.ground.found;
            standing += want.mode == 0;
            const uint64_t f = id + 1;
            chk.eq_u32(uint32_t(m.mode), uint32_t(want.mode), "mode +0x716", f);
            chk.eq_f32(m.contactTime, want.contactTime, "contact time +0x6dc", f);
            chk.eq_f32(m.heightAbove, want.heightAbove, "height above +0x6e0", f);
            chk.eq_f32(m.heightGround, want.heightGround, "height +0x440", f);
            chk.eq_f32(m.vyLimit, want.vyLimit, "vy limit +0x718", f);
            chk.eq_u32(m.ground.found, want.ground.found, "ground found +0x24c", f);
            chk.eq_u32(m.ground.hasSides, want.ground.hasSides, "ground sides +0x24e", f);
            for (int a = 0; a < 3; a++) {
                chk.eq_f32((&m.ground.point.x)[a], (&want.ground.point.x)[a], "ground point +0x1b4", f);
                chk.eq_f32((&m.ground.normal.x)[a], (&want.ground.normal.x)[a], "ground normal +0x1cc", f);
                chk.eq_f32((&m.smoothTarget.x)[a], (&want.smoothTarget.x)[a], "eased target +0x6a0", f);
                chk.eq_f32((&m.frameMove.x)[a], (&want.frameMove.x)[a], "frame move +0x2c8", f);
                chk.eq_f32((&m.actorDelta.x)[a], (&want.actorDelta.x)[a], "actor delta +0x2d4", f);
                chk.eq_f32((&m.pubPoint.x)[a], (&want.pubPoint.x)[a], "published point +0x37c", f);
                chk.eq_f32((&m.position.x)[a], (&want.position.x)[a], "position +0x110", f);
                chk.eq_f32((&m.refUp.x)[a], (&want.refUp.x)[a], "reference up +0x60c", f);
            }
            for (int a = 0; a < 4; a++) {
                chk.eq_f32((&m.turn.x)[a], (&want.turn.x)[a], "turn +0x71c", f);
                chk.eq_f32((&m.yawTurn.x)[a], (&want.yawTurn.x)[a], "yaw turn +0x72c", f);
            }
            chk.eq_f32(m.turnVel, want.turnVel, "turn speed +0x618", f);
            chk.eq_u32(uint32_t(m.pubMode), uint32_t(want.pubMode), "published mode +0x45c", f);
            chk.eq_u32(m.pubFound, want.pubFound, "published found +0x45f", f);
            chk.eq_u32(m.pubSteep, want.pubSteep, "published steep +0x462", f);
        }
    }
    std::printf("mover_host: %ld frame pairs (%ld with ground, %ld standing), %ld skipped, %ld with the queued "
                "position moved after the dump\n", pairs, grounded, standing, skipped, queued);
    return chk.report();
}

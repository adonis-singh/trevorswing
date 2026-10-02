// The hero's MoverStandard, its body processor and its ground processor (port/mover) on the GTA host:
// msm2::mover::BodyWorld and MoverWorld over World's queries, and one mover frame in MSM2's order (docs/re/mover.md "Frame"). Everything is MSM2
// space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "msm2/mover.h"
#include "surface.h"
#include "traversal.h"

namespace msm2host {

// The hero's whole MoverStandard from tools/movertuning.py ("TSMV0001" + 0x780 bytes).
void loadHeroMover(const std::string& path, msm2::mover::MoverStandard& out);

// The hero's MoveProcessorBodyStandard (port/mover/body.cpp) over World::capsuleCast, overlap, ray and sweep. Casts are
// answered at issue time (nearest contact only), overlaps with every contact. A handle is a slot; a result is slot + 1.
class HostBody final : public msm2::mover::BodyWorld {
public:
    World* world = nullptr;
    msm2::mover::MoverStandard* mover = nullptr;
    const Mat4* actor = nullptr;
    msm2::mover::BodyProc proc{};
    msm2::mover::BodyHistory history{};

    Mat4 ActorXform() override { return *actor; }
    msm2::mover::MoverStandard* Mover() override { return mover; }
    msm2::mover::BodyHistory* History() override { return &history; }
    bool MoverIsStandard() override { return true; }
    // The request filters pick MSM2 collision layers; World's queries have GtaWorld's one probe.
    void BodyRequest(uint32_t, uint32_t) override {}
    void BodyRequestEnd() override {}
    // The wall crawl's body (BodyCrawl) is not hosted.
    void CrawlMask() override { std::abort(); }
    void CrawlRequest(uint32_t) override { std::abort(); }
    uint64_t CrawlCast(const Vec3&, const Vec3&, float, const Vec3&) override { std::abort(); }
    uint32_t IssueCrawlCast(const Vec3&, const Vec3&, float, const Vec3&) override { std::abort(); }
    bool ActorQuery() override { std::abort(); }
    const msm2::wallcorner::Record& CornerRecord(int) override { std::abort(); }
    float CornerMaxAngle() override { std::abort(); }
    float FrameDt() override { std::abort(); }
    uint64_t Overlap(const Vec3& p, float radius) override;
    uint64_t CapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) override;
    int HitCount(uint64_t r) override { return r ? int(result(r).size()) : 0; }
    float HitFraction(uint64_t r, int i) override { return result(r)[i].fraction; }
    Vec3 HitPos(uint64_t r, int i) override { return result(r)[i].pos; }
    Vec3 HitNormal(uint64_t r, int i) override { return result(r)[i].normal; }
    uint32_t HitFlags(uint64_t r, int i) override { return result(r)[i].flags; }
    uint32_t HitValue(uint64_t, int) override { return 0; }
    int32_t Hit38(uint64_t, int) override { return 0; }
    int32_t HitMaterial(uint64_t, int) override { return 0; }
    uint32_t HitEntity(uint64_t r, int i) override { return result(r)[i].entity; }
    void MoveClosestFirst(uint64_t r) override;
    // GTA's own physics pushes the entity: the plugin sets the ped to the host's position with its velocity.
    void PushEntity(uint64_t, int) override {}
    // The hero entity's scale is 1.
    bool ActorForward(Vec3* row, float* scale) override;
    bool Paused() override { return false; }
    uint64_t Ray(const Vec3& from, const Vec3& to) override;
    uint64_t Sweep(const Vec3& from, const Vec3& to, float radius) override;
    uint32_t IssueCapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) override;
    uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override;
    bool Ready(uint32_t handle) override { return handle < kSlots; }
    bool Valid(uint32_t handle) override { return handle < kSlots; }
    uint64_t Result(uint32_t& handle) override;
    uint64_t AsyncResult(uint32_t& handle) override { return Result(handle); }
    // The +0x770 CVCResolver pushes MSM2 characters apart; GTA has none.
    bool Resolver() override { return false; }
    bool Resolve(const Vec3&, const Vec3&, const Vec3&, const Vec3&, bool) override { std::abort(); }

private:
    static constexpr uint32_t kSlots = 64;  // a frame uses at most 4 * rounds + 2 (22 for the hero)
    struct Hit {
        float fraction;
        Vec3 pos, normal;
        uint32_t flags, entity;
    };
    std::vector<Hit>& result(uint64_t r) { return results_[r - 1]; }
    // A new result slot holding `hit` when `any`.
    uint32_t put(bool any, const RayHit& hit, float length);

    std::vector<Hit> results_[kSlots];
    std::vector<RayHit> contacts_;
    uint32_t next_ = 0;
};

// The hero's mover and ground processor. Probes are evaluated at issue time (nearest hit only). A handle is a
// slot; a result is slot + 1.
class HostMover final : public msm2::mover::MoverWorld {
public:
    World* world = nullptr;
    msm2::mover::MoverStandard* mover = nullptr;
    HostSurfaces* surfaces = nullptr;  // the +0x740 rider, its vehicles already updated for this frame
    msm2::mover::GroundProc proc{};
    // Hero transform this frame, rows X, Y, Z, position; step() moves the position to the placement and turns the up
    // axis by vf24.
    Mat4 actor{};

    HostBody body;
    // The state poses the hero, so the body is seated at the actor instead of collided: the wall crawl (HeroMoverManager's
    // crawl mode 0x10bb120 runs MoveProcessorBodyWallCrawl, whose frame HostWallCrawl's crawlMove stands in for) and
    // the perch states (HostBeam moves the hero itself; MSM2's BeamIdle mover collides). STAND-IN for both.
    bool posed = false;
    // One frame for the hero moving from the mover position toward the actor position over dt, in MoveSubmit
    // 0x3515f60's order (after the states, before the mover job; dev/vf25-order-1): the move is queued, MoveSubmit
    // vf25 0x350fb60 (the rider step on last frame's ground, up = refUp, move = queued - position, the standing move
    // bent onto the ground), the rider motion vf27 and vf14 (the contact and ground records cleared, so the contact's
    // summed push +0x178 covers this frame only); the body processor's vf10 (async) and vf13 carry the capsule
    // from the position to the queued position through the world, sliding along what it meets (the mover's target);
    // the ground processor's vf13 issues its probes from the target; then the mover job: collect, ground state,
    // placement (the actor's new position), orientation (vf24: the reference up and the actor's up axis), move end,
    // publish, snapshot. The recorded ground point lies under the frame's own target (868 of 868 grounded
    // falls_landings frames), so the probes are read in the frame they are issued in.
    // The mover ends at the placed actor position. The states' motion holds all of the move, so the queued
    // position +0x11c (MSM2 adds the states' moves, vf22's gravity and vf27's rider motion to it) is the actor
    // position less the ground offset and lift before vf25.
    void step(float dt);  // queue(), collide() (seat() at the actor while posed), job()
    void queue(float dt);
    void collide();
    void job();
    // The body as a collected frame at `pos` leaves it: the target there, the capsule's ends (+0x190..+0x1a4,
    // 0x3526510) and the body's history, so the next frame's body processor sees no change of shape.
    void seat(const Vec3& pos);
    // Puts the mover at `pos` as the teleport 0x35130e0 does (position, queued position, target and eased target),
    // with the body seated there.
    void place(const Vec3& pos);

    Mat4 ActorXform() override { return actor; }
    msm2::mover::MoverStandard* Mover() override { return mover; }
    bool ActorFlag() override { return true; }  // the hero actor has a mover
    void RequestSetup(uint8_t*, uint32_t) override {}
    void RequestFinish(uint8_t*, uint32_t) override {}
    bool Paused() override { return false; }
    uint64_t Sweep(const Vec3& from, const Vec3& to, float radius) override;
    uint64_t Ray(const Vec3& from, const Vec3& to) override;
    void Filter(uint64_t) override {}
    uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override;
    uint32_t IssueRay(const Vec3& from, const Vec3& to) override;
    void IssueSet(const Vec3&, const Vec3&, const Vec3&, bool) override;
    bool Ready(uint32_t handle) override { return handle < kSlots; }
    uint64_t Result(uint32_t& handle) override;
    int HitCount(uint64_t r) override { return r ? 1 : 0; }
    uint32_t HitFlags(uint64_t r, int) override { return hit(r).flags; }
    Vec3 HitPos(uint64_t r, int) override { return hit(r).pos; }
    Vec3 HitNormal(uint64_t r, int) override { return hit(r).normal; }
    int32_t HitMaterial(uint64_t, int) override { return 0; }
    uint32_t Hit9c(uint64_t, int) override { return 3; }  // 3 at every recorded ground hit
    uint32_t HitValue(uint64_t, int) override { return 0; }
    uint64_t HitPart(uint64_t) override { return 0; }
    uint32_t HitEntity(uint64_t r, int) override { return hit(r).entity; }
    void SetHitPos(uint64_t r, int, const Vec3& p) override { hit(r).pos = p; }
    void SetHitNormal(uint64_t r, int, const Vec3& n) override { hit(r).normal = n; }
    void SetHitFlags(uint64_t r, int, uint32_t f) override { hit(r).flags = f; }
    bool MaterialComponent() override { return false; }
    void SetMaterialEntry(int) override;
    bool ActorBody(Vec3*, float*) override;
    bool PathEntity(int16_t, uint8_t*, uint32_t*) override;
    void PathRelease() override;
    bool Platform(uint32_t) override;
    bool PlatformFind(uint64_t, const Vec3&, const Vec3&, uint8_t*, int16_t*, uint32_t*) override;
    // Every GTA hit is ground: its flags (0x6bf map, 0x43f vehicle, wallprobe.h) share bits 0x3f with every
    // recorded ground hit (0xbf, 0x43f, 0x4bf, 0x6bf on falls_landings).
    uint16_t GroundMask(uint32_t) override { return 0x3f; }
    float Dt() override { return dt_; }
    void LeftGround() override {}
    void Landed(uint32_t) override {}
    Vec3 ActorPosition() override { return {actor.r[3].x, actor.r[3].y, actor.r[3].z}; }
    Vec3 Velocity() override { return surfaces->displacement(); }
    uint32_t FrameId() override { return frame_; }
    bool RiderTurn(bool any, msm2::Quat* q) override;
    // The hero entity's scale is 1.
    void SetActorRotation(const msm2::Mat3& r) override;
    bool RiderStep() override { return surfaces->step(*mover); }
    const msm2::surface::Rider* Rider() override { return &surfaces->rider(); }

private:
    static constexpr uint32_t kSlots = 32;  // 10 probes a frame
    struct Hit {
        Vec3 pos, normal;
        uint32_t flags, entity;
        bool any;
    };
    Hit& hit(uint64_t r) { return hits_[r - 1]; }
    uint32_t cast(const Vec3& from, const Vec3& to, float radius);

    Hit hits_[kSlots] = {};
    uint32_t next_ = 0, frame_ = 0;
    float dt_ = 0;
};

}  // namespace msm2host

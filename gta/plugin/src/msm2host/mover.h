// The hero's MoverStandard, its body processor and its ground processor (port/mover) on the GTA host:
// msm2::mover::BodyWorld and MoverWorld over World's queries, and one mover frame in MSM2's order (docs/re/mover.md "Frame"). Everything is MSM2
// space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <cstdlib>
#include <string>
#include <vector>

#include "coll_answer.h"
#include "msm2/mover.h"
#include "msm2/mover_lift.h"
#include "msm2/mover_water.h"
#include "msm2/wallcorner.h"
#include "msm2/wallcrawl_surface.h"
#include "surface.h"
#include "traversal.h"

namespace msm2host {

// The hero's whole MoverStandard from tools/movertuning.py ("TSMV0001" + 0x780 bytes).
void loadHeroMover(const std::string& path, msm2::mover::MoverStandard& out);

// The WallCornerHunter the crawl body's corner pull and the surface probes read ([[cache] +0x298]).
struct CrawlCorners {
    virtual ~CrawlCorners() = default;
    virtual const msm2::wallcorner::Record& record(int i) = 0;  // 0xf58b20 in the frame of the crawl states
    virtual float maxAngleDeg() = 0;                           // 0xf58ba0
};

// The hero's MoveProcessorBodyStandard (port/mover/body.cpp) over World's queries as coll_answer.h records them, answered
// at issue time with the request's hit limit. A handle is a slot; a result is slot + 1.
class HostBody final : public msm2::mover::BodyWorld {
public:
    World* world = nullptr;
    msm2::mover::MoverStandard* mover = nullptr;
    const Mat4* actor = nullptr;
    msm2::mover::BodyProc proc{};
    // MoveProcessorBodyWallCrawl, the body while HeroMoverManager is in crawl mode (HostMover::crawlStart).
    msm2::mover::BodyCrawl crawl{};
    CrawlCorners* corners = nullptr;
    msm2::mover::BodyHistory history{};
    float dt = 0.0f;

    Mat4 ActorXform() override { return *actor; }
    msm2::mover::MoverStandard* Mover() override { return mover; }
    msm2::mover::BodyHistory* History() override { return &history; }
    bool MoverIsStandard() override { return true; }
    // A request's mask (+6) and hit limit (+4): the preset's (0x2bcdee0, one hit); the crawl body's vf14 0x1531170
    // ORs 0x200 into the mask (crawlMask) and raises the limit to 0x40 (0x2bce250). filter2 (0x2bce040) and the
    // exclusions pick MSM2 bodies, which GTA's surfaces are not.
    void BodyRequest(uint32_t filter, uint32_t) override { maxHits_ = 1, mask_ = coll::presetMask(filter); }
    void BodyRequestEnd() override { maxHits_ = 1; }
    void CrawlMask() override { maxHits_ = 0x40, mask_ = crawlMask(mask_); }
    void CrawlRequest(uint32_t filter) override { maxHits_ = 1, mask_ = coll::presetMask(filter); }
    // 0x1531170's mask: 0xffff taken as 0, | 0x200 (kWallCrawl).
    static uint16_t crawlMask(uint16_t m) { return uint16_t((m == 0xffff ? 0 : m) | 0x200); }
    // The crawl casts 0x2c008f0 / 0x2c00890 cast an hknpCylinderShape (coll::cylinders): a flat disc of radius 0.75 from
    // 0.3 m off the face, which slides over the coplanar pieces a face is built of and stops on geometry rising off
    // it (a pilaster: sbs-perch-c3-20261005-100755, peter_wallcrawl_perch rows 221-253).
    uint64_t CrawlCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) override {
        uint32_t slot = IssueCrawlCast(a, b, radius, move);
        return Result(slot);
    }
    uint32_t IssueCrawlCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) override {
        return put(coll::cylinders(*world, a, b, radius, move, maxHits_, mask_, contacts_));
    }
    bool ActorQuery() override { return false; }  // as HostWallCorner answers 0x14541f0
    const msm2::wallcorner::Record& CornerRecord(int i) override { return corners->record(i); }
    float CornerMaxAngle() override { return corners->maxAngleDeg(); }
    float FrameDt() override { return dt; }
    uint64_t Overlap(const Vec3& p, float radius) override;
    uint64_t CapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) override;
    int HitCount(uint64_t r) override { return r ? int(result(r).size()) : 0; }
    float HitFraction(uint64_t r, int i) override { return result(r)[i].fraction; }
    Vec3 HitPos(uint64_t r, int i) override { return result(r)[i].pos; }
    Vec3 HitNormal(uint64_t r, int i) override { return result(r)[i].normal; }
    uint32_t HitFlags(uint64_t r, int i) override { return result(r)[i].flags; }
    uint32_t HitValue(uint64_t r, int i) override { return result(r)[i].body; }
    int32_t Hit38(uint64_t r, int i) override { return result(r)[i].part; }
    int32_t HitMaterial(uint64_t r, int i) override { return result(r)[i].material; }
    uint32_t HitEntity(uint64_t r, int i) override { return coll::entityId(result(r)[i].body); }
    void MoveClosestFirst(uint64_t r) override;
    // The push goes to GTA (World::pushEntity: GtaWorld hands a vehicle's to CrossGame, which applies GTA's reaction).
    void PushEntity(uint64_t r, int i) override {
        const coll::Hit& h = result(r)[i];
        world->pushEntity(coll::entityId(h.body), h.pos, h.normal);
    }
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
    bool Resolve(const Vec3&, const Vec3&, const Vec3&, const Vec3&, bool) override { throw std::logic_error("HostMover: CVCResolver Resolve not hosted"); }

private:
    static constexpr uint32_t kSlots = 64;  // a frame uses at most 4 * rounds + 2 (22 for the hero)
    std::vector<coll::Hit>& result(uint64_t r) { return results_[r - 1]; }
    uint32_t put(std::vector<coll::Hit> hits);

    std::vector<coll::Hit> results_[kSlots];
    std::vector<RayHit> contacts_;
    uint32_t next_ = 0;
    uint16_t maxHits_ = 1;  // the request's hit limit (+4)
    uint16_t mask_ = 0;     // and mask (+6)
};

// The hero's mover and ground processor. Probes are evaluated at issue time (nearest hit only). A handle is a
// slot; a result is slot + 1.
class HostMover final : public msm2::mover::MoverWorld, public msm2::mover::WaterWorld {
public:
    World* world = nullptr;
    msm2::mover::MoverStandard* mover = nullptr;
    HostSurfaces* surfaces = nullptr;  // the +0x740 rider, its vehicles already updated for this frame
    msm2::mover::GroundProc proc{};
    // The +0x768 MoveProcessorWaterStandard: recordB, the water under the hero, from World's water surfaces.
    msm2::mover::WaterProc water{};
    // Hero transform this frame, rows X, Y, Z, position; step() moves the position to the placement and turns the up
    // axis by vf24.
    Mat4 actor{};

    HostBody body;
    // Traversal-only mode's GTA ground frames (Ported::ground) seat the body at the ped; hosted states submit motion
    // and run body collision.
    bool posed = false;
    // HeroMoverManager's crawl mode (0x10bb120): body MoveProcessorBodyWallCrawl, ground MoveProcessorGroundWallCrawl
    // (the standard ground probes plus the surface probes, whose mean normal is +0x600, toward which vf24 turns refUp
    // with the crawl activation's +0x624 = 1).
    bool crawling = false;
    msm2::wallcrawl::SurfaceProc surface{};
    // HeroMoverManager +0xea0 (0x10bb390), the forward the surface probes fan around.
    Vec3 crawlForward{0, 0, 1};
    // Crawl mode on: the processors swapped, the crawl body as vf0 0x1530980 builds it, the surface probes reset, and
    // the mover settings every crawl frame of falls_landings has (wc_move_m, 254 frames) where they differ from the
    // standing hero's.
    void crawlStart(CrawlCorners& corners);
    // Crawl mode off (0x10baf90): the standing settings and processors back.
    void crawlEnd();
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
    // The mover ends at the placed actor position. A state that queued its move through the mover (Move, MovePose:
    // +0x150 set) keeps it; for the others the motion holds all of the move, so the queued position +0x11c (MSM2's
    // mover position plus the states' moves and vf22's gravity) is the actor position; vf27 then carries it by the
    // surface it rides (ground offset and lift).
    void step(float dt);  // queue(), collide() (seat() at the actor while posed), job()
    void queue(float dt);
    void collide();
    void job();
    // The frame's dt for the states' mover calls before step() (0x29ba820).
    void frameDt(float dt) { dt_ = dt; }

    // HeroMoverManager's offset channels +0xd18..+0xdb3 (msm2/mover_lift.h): the states' feet calls set them and
    // liftUpdate (the hero manager batch 0x10bbd60's base update 0x350daf0, before the hero states) writes them into
    // the mover. The batch's joint lift and capsule blend do not run: the host graph sends no
    // HeroAnimMovePillTracksJoint and nothing hosted sets +0xef8. While crawling the crawl's settings (crawlStart) hold
    // the words the update writes, so the update waits for crawlEnd; the crawl's snaps (rate 0) write at once.
    msm2::mover::MoverLifts lifts{};
    float liftResetRate = -1.0f;  // HeroMoverManager +0xf38: the next state change's reset rate (negative or NaN: 1)
    // The constructor's block (0x350a950). STAND-IN for the radius block: the loaded standing mover's capsule radius
    // (0x3ecccccc). MSM2's is the body size vf15 0x10b9ff0 selects (hero config 0x107c610, scale 0x107e0a0) by the hero
    // actor's scale (0x350c760), which the host does not have: recorded radius targets 0x3ecccc88..0x3ecccccd.
    void liftReset();
    void liftUpdate(float dt);
    // HTM 0x11396f0 on every hero state change, before the new state's OnEnter: HeroMoverManager reset 0x10bae50 ->
    // 0x350cfe0(+0xf38, 1 when negative or NaN) -> vf14 0x350ada0, each offset channel (capsule, probe, lift3, lift4)
    // toward 0 at that rate (the rate kept when the target is already 0; below 1e-4 it snaps); +0xf38 = -1. The
    // reset's other calls (vf11-13, the body size vf15, the joint lifts, the settle) are not hosted.
    void stateChangeReset();
    // The body as a collected frame at `pos` leaves it: the target there, the capsule's ends (+0x190..+0x1a4,
    // 0x3526510) and the body's history, so the next frame's body processor sees no change of shape.
    void seat(const Vec3& pos);
    // Puts the mover at `pos` as the teleport 0x35130e0 does (position, queued position, target and eased target),
    // nothing queued, with the body seated there.
    void place(const Vec3& pos);

    Mat4 ActorXform() override { return actor; }
    msm2::mover::MoverStandard* Mover() override { return mover; }
    bool ActorFlag() override { return true; }  // the hero actor has a mover
    // The ground request: preset `filter` (0x2bce260), then the body processor's vf14 (+0x760: the crawl body's while
    // crawling).
    void RequestSetup(uint8_t*, uint32_t filter) override { mask_ = coll::presetMask(filter); }
    void RequestFinish(uint8_t*, uint32_t) override { mask_ = processed(mask_); }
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
    uint16_t GroundMask(uint32_t filter) override { return processed(coll::presetMask(filter)); }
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
    // The water processor's sweep (0x2c00900) and ray (0x2c006d0) at the contacts, the preset's mask; filter2 picks MSM2
    // bodies, which GTA's surfaces are not.
    bool Query(uint32_t filter, uint32_t, const Vec3& from, const Vec3& to, float radius,
               msm2::mover::WaterHit& hit) override;

private:
    static constexpr uint32_t kSlots = 32;  // 10 probes a frame
    struct Hit {
        Vec3 pos, normal;
        uint32_t flags, entity;
        bool any;
    };
    Hit& hit(uint64_t r) { return hits_[r - 1]; }
    // 0x2c00950 / 0x2c00720 (`now`) or 0x2c00900 / 0x2c006d0; a ray without radius.
    uint32_t cast(const Vec3& from, const Vec3& to, float radius, bool now);
    uint16_t processed(uint16_t m) const { return crawling ? HostBody::crawlMask(m) : m; }
    uint16_t mask_ = 0;  // the ground request's mask (+6)

    // The surface probes over World::ray; a result is read in the frame after its issue.
    struct SurfaceRays final : msm2::wallcrawl::SurfaceWorld {
        HostMover& m;
        explicit SurfaceRays(HostMover& h) : m(h) {}
        std::vector<msm2::wallcrawl::RayHit> hits;  // one per ray of the last issue
        std::vector<bool> any;
        bool MoverActive() override { return m.mover->active; }
        uint32_t MoverFlags() override { return m.mover->flags; }
        Vec3 MoverPos() override { return m.mover->target; }
        Vec3 MoverUp() override { return m.mover->refUp; }
        Vec3 MoverNormal() override { return m.mover->surfaceNormal; }
        void SetMoverNormal(const Vec3& n) override { m.mover->surfaceNormal = n; }
        void RayBegin() override {}
        uint32_t Ray(const Vec3& from, const Vec3& to) override;
        void RayEnd() override {}
        const msm2::wallcrawl::RayHit* Result(uint32_t handle) override;
        Vec3 MoverForward() override { return m.crawlForward; }
        Vec3 ActorPosition() override { return m.ActorPosition(); }
        float MaxAngleDeg() override { return m.body.corners->maxAngleDeg(); }
        const void* Cylinder(uint32_t) override { return nullptr; }  // no crawl cylinders in GTA
        Vec3 CurveClosest(const void*, const Vec3&, float*) override { throw std::logic_error("HostMover: crawl CurveClosest not hosted"); }
        float CurveAdvance(const void*, float, float) override { throw std::logic_error("HostMover: crawl CurveAdvance not hosted"); }
        Vec3 CurvePoint(const void*, float) override { throw std::logic_error("HostMover: crawl CurvePoint not hosted"); }
        Mat4 CurveMatrix(const void*) override { throw std::logic_error("HostMover: crawl CurveMatrix not hosted"); }
    };
    SurfaceRays rays_{*this};
    // The standing hero's values of the words crawlStart sets.
    uint32_t standing_[12] = {};

    Hit hits_[kSlots] = {};
    uint32_t next_ = 0, frame_ = 0;
    float dt_ = 0;
};

}  // namespace msm2host

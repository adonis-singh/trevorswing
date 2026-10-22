// GTA implementation of msm2host::World: generated swing volumes (.tsvol, volumes/README.md), vehicle
// bounding boxes as volumes, map rays from the engine collision (as EngineWorld), GTA shape tests for vehicle rays,
// plus analytic ray/box tests against the boxes of vehicles the shape test does not see (GTA's dummy traffic has no
// collision; a box is wrong for rays where the shape test works: a flatbed's box is cab-high over the bed). Capsule
// casts and overlaps meet every vehicle's box (GTA has no synchronous capsule or closest-point query).
#pragma once
#include <array>
#include <cfloat>
#include <chrono>
#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "coords.h"
#include "tse/physics.h"
#include "traversal.h"

namespace msm2host {

// Distance (m) from a GTA-space point to a vehicle's model bounding box, 0 inside it.
float vehicleBoxGap(int vehicle, const float* pointGta);

class CrossGame;

class GtaWorld final : public World {
public:
    // Loads a .tsvol file (Windows path). Aborts through std::runtime_error on a malformed file or a
    // gta_to_msm2 transform that differs from coords.h.
    void load(const std::string& path);
    // Maps the engine cache (collision.tsc and world.tsc; data/engine/cache_host_world holds the whole map) that the
    // map collision ray, sweep, capsuleCast and overlap answer from, as in tse_game, with the IPL groups the running
    // game has active (IS_IPL_ACTIVE of every group the cache gates): call it once GTA's world is up.
    void loadCollision(const std::string& cacheDir);
    bool collisionLoaded() const { return view_ != nullptr; }
    // The active IPL groups loadCollision found, sorted (the offline tools' ipl_active.txt).
    std::vector<std::string> iplActive() const;
    // Keeps the map collision (a tse::CollisionWorld) of the kTile square around the GTA-space point (the ped): once
    // the point is kRestream from the square's centre, the square around it is built on a worker thread and replaces
    // the old one when done. The whole map's collision is 60 M primitives, 6 GB built.
    void stream(float x, float y);
    // stream(), then waits for the builds until the square around the point is in use (a forced entry right after a
    // teleport).
    void streamNow(float x, float y);
    // The GTA-space point is inside the built square and the cache's map, kCoverMargin from their edges: the
    // traversal's map queries there see everything GTA has. Outside it the host has no ground and no walls.
    bool covers(float x, float y) const {
        return x >= cover_[0] && x <= cover_[2] && y >= cover_[1] && y <= cover_[3];
    }
    const float* cover() const { return cover_; }
    // The streaming's state for the per-frame log: a square build and a free running on their workers, the script
    // thread's time in stream() this frame, the squares swapped in so far and the last one's build time.
    struct StreamLog {
        bool building, freeing;
        long long streamUs;
        int swaps;
        float buildMs;
        std::array<float, 4> square;
    };
    StreamLog streamLog() const;
    // Rebuilds vehicle volumes for vehicles within `radius` metres (GTA units) of `centerGta`.
    void beginFrame(Vec3 centerMsm2, float radius, int ignorePed);

    void gather(Vec3 center, float radius, std::vector<Volume>& out) override;
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override;
    // The map part is the engine segment, as EngineWorld's (GTA's map shape test let a 30 m/s fall through the
    // street, exit2-20261002-094805): it ignores the radius; vehicle boxes are grown by it.
    bool sweep(Vec3 a, Vec3 b, float radius, RayHit& hit) override;
    // Map collision from the engine cache (no GTA native gives a synchronous capsule cast or closest points) and the
    // vehicle boxes.
    bool capsuleCast(Vec3 a, Vec3 b, float radius, Vec3 move, RayHit& hit) override;
    void overlap(Vec3 c, float radius, std::vector<RayHit>& out) override;
    void rays(Vec3 a, Vec3 b, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out) override;
    void sweeps(Vec3 a, Vec3 b, float radius, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out) override;
    void capsuleCasts(Vec3 a, Vec3 b, float radius, Vec3 move, uint16_t maxHits, uint16_t mask,
                      std::vector<RayHit>& out) override;
    void convexCasts(const std::vector<Vec3>& pts, float radius, Vec3 move, uint16_t maxHits, uint16_t mask,
                     std::vector<RayHit>& out) override;
    Mat4 entityTransform(int entity) override;
    Vec3 entityVelocity(int entity) override;
    // A vehicle the mover's body pushed this frame (GTA space), for CrossGame.
    struct Push {
        int vehicle;
        GVec pos, normal;  // the contact, the normal from the vehicle toward the hero
    };
    void pushEntity(uint32_t entity, Vec3 pos, Vec3 normal) override;
    const std::vector<Push>& pushes() const { return pushes_; }
    void spheres(Vec3 c, float r, std::vector<const tsvol::Record*>& out) override;
    // The living and dead human peds on foot but the player within radius of center (MSM2 space), nearest first, as the WAM target
    // pick reads them (wam.h); a ped's ground / air time runs between calls.
    void peds(Vec3 center, float radius, std::vector<WorldPed>& out) override;
    // Whether the ped has noticed the player (WorldPed::aware; OURS, GTA peds have no MSM2 awareness; one rule, the user may overrule it).
    bool pedAwareOfHero(int ped, int player) const;
    // The living peds on foot but the player within radius of center (MSM2 space), as MSM2's avoid list query.
    void crowd(Vec3 center, float radius, std::vector<CrowdPed>& out) override;
    void enemies(Vec3 center, float radius, std::vector<WorldEnemy>& out) override;
    // A hero melee hit: GTA's damage of the packet's amount (GTA's health decides death); the reaction is MSM2's
    // (enemy.h).
    void hitPed(const PedHit& h) override;
    void webImpact(int ped, const Vec3& dir) override;
    void webbed(int ped, const Vec3& dir, float seconds) override;
    void takePed(int ped) override;
    Mat4 pedMatrix(int ped) override;
    bool entityMatrix(int entity, Mat4* m) override;
    Vec3 entityLead(int entity) override;
    bool pedBone(int ped, uint32_t locator, Vec3* pos) override;
    void placePed(int ped, const Mat4& m) override;
    std::unique_ptr<ClipSink> pedClips(int ped) override;
    bool pedDead(int ped) override;
    bool pedDoomed(int ped) override;
    void releasePed(int ped, bool ragdoll, const Vec3& velocity) override;
    // Crash safety (Host::recover): every ped MSM2 drives goes back to GTA's AI standing, nothing held, none doomed.
    void releaseAll();
    size_t takenCount() const { return taken_.size(); }
    // MSM2 drives this ped (a synced move's guest, a reaction, a throw): GTA's tasks on it are the host's alone.
    bool taken(int ped) const { return taken_.count(ped) != 0; }
    void pedBotState(int ped, bool airborne, uint32_t flags) override;
    void pedFight(int ped) override;
    uint32_t pedWeapon(int ped) override;
    // STAND-IN for MSM2's weapon grab (whipweapon.h): a prop of the weapon's model replaces the one in the hand, placed by the host until dropped.
    WeaponTaken takeWeapon(int ped) override;
    void placeWeapon(uint32_t handle, const Mat4& m) override;
    void dropWeapon(uint32_t handle, const Vec3& velocity) override;
    // The web throw's vehicle and ped (webwhip.h): CrossGame's aim, box and carry calls (ours); a ped is carryable alive, on foot and unarmed.
    void setCross(CrossGame* c) { cross_ = c; }
    int aimedVehicle(const Mat4& camera, bool airborne) override;
    Carryable carryable(int entity) override;
    void carryTake(int entity) override;
    void carryMove(int entity, const Vec3& to, float dt, float turn) override;
    void carryThrow(int entity, const Vec3& velocity) override;
    void carryLean(int entity, const Vec3& toward, float rate) override;
    void carryDrop(int entity) override;
    // The hits since the last call (the plugin's melee_hit events).
    std::vector<PedHit> takeHits() { return std::exchange(pedHits_, {}); }

    // Brute-force version of spheres() over every record (check of the grid path).
    size_t spheresBrute(Vec3 c, float r) const;
    size_t staticCount() const { return hdr_ ? hdr_->volume_count : 0; }
    size_t vehicleCount() const { return vehRecs_.size(); }
    const std::vector<int>& vehicles() const { return vehEntities_; }
    // Position in storage order: static records in file order, then this frame's vehicle records.
    size_t storageIndex(const tsvol::Record* r) const {
        return r >= recs_ && r < recs_ + staticCount() ? static_cast<size_t>(r - recs_)
                                                       : staticCount() + static_cast<size_t>(r - vehRecs_.data());
    }
    const std::string& path() const { return path_; }

private:
    bool probe(Vec3 a, Vec3 b, float grow, RayHit& hit);
    void probes(Vec3 a, Vec3 b, float grow, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out);
    // Keeps vehicle hit h at fraction t among `out` (fractions `t`) under the limit, as probes() keeps them.
    static void keep(std::vector<RayHit>& out, std::vector<float>& t, uint16_t maxHits, float tt, const RayHit& h);

    std::string path_;
    std::vector<char> file_;
    const tsvol::Header* hdr_ = nullptr;
    const tsvol::Record* recs_ = nullptr;
    const uint32_t* cellStart_ = nullptr;
    const uint32_t* cellItems_ = nullptr;
    std::vector<uint32_t> stamp_;
    float maxRadius_ = 0;  // largest static volume sphere radius
    uint32_t stampNow_ = 0;
    std::vector<tsvol::Record> vehRecs_;
    std::vector<int> vehEntities_;
    std::vector<Vec3> vehVel_;  // GET_ENTITY_VELOCITY
    std::vector<bool> vehRayBox_;  // rays hit the vehicle's box (the shape test does not see the vehicle)
    int ignorePed_ = 0;
    const tse::CollisionWorld& map() const;

    std::unique_ptr<tse::Cache> cache_;
    std::unique_ptr<tse::WorldView> view_;
    std::unordered_set<std::string> groups_;
    std::unique_ptr<tse::CollisionWorld> collision_;  // the built square
    std::array<float, 4> square_{};                   // its xy box (min x, min y, max x, max y)
    std::future<std::unique_ptr<tse::CollisionWorld>> next_;  // the square being built
    std::future<void> freeing_;                               // the replaced square, freed on a worker
    std::array<float, 4> nextSquare_{};
    std::chrono::steady_clock::time_point buildStart_;
    long long streamUs_ = 0;
    int swaps_ = 0;
    float buildMs_ = 0;
    std::vector<tse::CollisionHit> contacts_;
    std::vector<RayHit> hits_;
    float map_[4] = {};  // the cache's map: its loaded in-region entities' xy box less kCoverMargin
    float cover_[4] = {FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX};  // covers(): min x, min y, max x, max y (GTA space)
    std::vector<Push> pushes_;
    std::unordered_map<int, float> pedGround_;
    std::unordered_map<int, bool> losFar_;  // the line of sight of the peds past kNearLos, kept between their tests
    unsigned losTick_ = 0;
    struct BotPed {
        bool airborne;
        uint32_t flags;
    };
    std::unordered_map<int, BotPed> botPeds_;  // the taken peds' MSM2 state (pedBotState)  // a ped's seconds on the ground (> 0) or in the air (< 0)
    std::vector<PedHit> pedHits_;                // hitPed since the last takeHits
    CrossGame* cross_ = nullptr;                 // the host's (the web throw's carry calls)
    std::unordered_set<int> taken_;              // the peds MSM2 drives (takePed .. releasePed)
    std::unordered_set<int> doomed_;             // taken peds the hero hit: they die at releasePed
    // STAND-IN (world.cpp webbed): the game time (ms) a webbed ped is held until.
    std::unordered_map<int, int> webbedUntil_;
    std::unordered_set<int> struck_;             // peds the hero hit, in the fight until they flee, die or leave enemies' radius
};

}  // namespace msm2host

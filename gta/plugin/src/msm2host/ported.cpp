#include "actor_events.h"
#include "coll_answer.h"
#include "ported.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "aim.h"
#include "aimmanager.h"
#include "air.h"
#include "air_combat_host.h"
#include "answers.h"
#include "attitude.h"
#include "camera_shake.h"
#include "camera_world.h"
#include "charge.h"
#include "coords.h"
#include "dropoff.h"
#include "freerun.h"
#include "ground.h"
#include "stairs.h"
#include "hunter.h"
#include "launch.h"
#include "ledgegrab.h"
#include "ledgevault.h"
#include "ledgeworld.h"
#include "mount.h"
#include "mover.h"
#include "predict.h"
#include "finisher_feel.h"
#include <chrono>
#include "anim_camera.h"
#include "combat_camera_host.h"
#include "hit_effects.h"
#include "threat_host.h"
#include "msm2/abilities_swing_corner.h"
#include "msm2/abilities_web_wings.h"
#include "msm2/ability_lock.h"
#include "msm2/combat_tracker.h"
#include "msm2/attach_collider.h"
#include "msm2/buttons.h"
#include "msm2/input.h"
#include "msm2/launch_gate.h"
#include "msm2/launch_gather.h"
#include "msm2/launch_prompt.h"
#include "msm2/launch_tracker.h"
#include "msm2/mover_history.h"
#include "msm2/state.h"
#include "msm2/melee_transition.h"
#include "msm2/state_air_onexit.h"
#include "msm2/state_enter.h"
#include "msm2/state_jump_down.h"
#include "msm2/state_perch_jump.h"
#include "msm2/state_swim.h"
#include "msm2/state_swing_proc.h"
#include "msm2/tm_update.h"
#include "msm2/traversal_shaker.h"
#include "msm2/swing.h"
#include "msm2/tracker_frame.h"
#include "msm2/tracker_timers.h"
#include "msm2/tracker_update.h"
#include "msm2/zip_ledge_crest.h"
#include "msm2/zip_target.h"
#include "perch.h"
#include "perks.h"
#include "pivot_dismount.h"
#include "run.h"
#include "slingshot.h"
#include "sprintmount.h"
#include "swing_anim_graph.h"
#include "dodgewall.h"
#include "kickcheck.h"
#include "jump_to_air.h"
#include "melee.h"
#include "swingkick.h"
#include "kickweb.h"
#include "cineweb.h"
#include "webblanket.h"
#include "melee_weblines.h"
#include "syncedthrow.h"
#include "webwhip.h"
#include "grabcam.h"
#include "webshooter.h"
#include "webstrike.h"
#include "swing/arc.h"
#include "swing/common.h"
#include "swing/contact.h"
#include "swing/motion.h"
#include "tminput.h"
#include "vaultdismount.h"
#include "wallcrawl.h"
#include "beam.h"
#include "wallrun.h"
#include "webropes.h"
#include "rangedtarget.h"
#include "wam.h"
#include "wings.h"
#include "zip.h"
#include "msm2/state_hit_react.h"
#include "msm2/state_wall_flop.h"
#include "hitreact.h"

namespace msm2host {

namespace {

namespace st = msm2::state;
namespace an = msm2::anim;
using msm2::Quat;
using msm2::Vec4;

constexpr Vec3 kUp{0, 1, 0};
// groundHandBack (traversal-only mode): the host ground (Observed::hostGround) under the feet within this (m); standing
// on GTA's ground the ped origin reads 1.00-1.08 m above it (part8c corners_turns_perch 336-397).
constexpr float kHandBackGround = 0.3f;
// Input actions (HeroButtonCache hashes).
// The WAM peds' radius: the air melee's reach (HeroEnemyHalo's query: the largest range * 1.415 + 3, the swing kick's
// 9 m range -> 15.7 m) rounded up.
// [ours] The web strike's pick sees peds this much farther (rangedtarget.h kWebStrikeReachScale): the list the WAM and the pick share is widened for it (64 m: 16 m before
// 2026-10-14, 32 m until 2026-10-15). Never below the air melee's own reach.
constexpr float kWamPedRadius = kWebPedListRadius > 16.0f ? kWebPedListRadius : 16.0f;
// The TargetData set HTM vf12 and CombatTracker read (the actors targeting the hero): every living human ped (the user's
// decision) within the largest range vf12 tests, 50 m (.rdata 0x52fd0f8).
constexpr float kEnemyRadius = 50.0f;
// CombatTrackerPrius's DDL defaults (0x1a86820): CombatEndedQuietTime 3, YankPOITimerOff 2.5, YankPOITimerOn 2,
// NoYankPOIStates 0x3024. The hero's own asset values are not read yet.
constexpr float kCombatEndedQuietTime = 3.0f, kYankPOITimerOff = 2.5f, kYankPOITimerOn = 2.0f;
constexpr uint32_t kNoYankPOIStates = 0x3024;
constexpr float kTmDefaultWindow = 0.2f;  // .data 0x99e7aac
// Seed::ground: a planar speed above this (m/s) enters Run, below it Idle (GTA's walk is 1.85 m/s).
constexpr float kGroundEntryMoving = 0.5f;
// 0x107ddc0([cache+0x80]) +0x780: gravity, jump gravity and the fall speed cap TransitionMelee's MeleeAir data keeps
// (dev/airmelee-sk, dev/wammelee-2).
constexpr float kMeleeKeepConfig[3] = {20.0f, 2.0f, 1.0f};
// The transition data type ids (.data, registered at start): HeroStateMeleeAir's 0xfbd02607 (global 0xb23ae1c, as
// dev/airmelee-sk's requests carry it); the other states' data ids are unread by the host's OnEnters.
constexpr msm2::state::MeleeTransitionGlobals kMeleeGlobals{0, 0, 0, 0, 0, 0, 0, 0, 0, 0xfbd02607};
constexpr uint32_t kActSwing = 0x0cd07a28, kActJump = 0xd69724b0, kActDash = 0x775e96e1, kActSprint = 0x83646ce7;
// HeroRopeAttachEvent / HeroRopeReleaseEvent payload types.
constexpr uint32_t kRopeAttachEvent = 0xe6c77d1f, kRopeReleaseEvent = 0x9fe82ed8;

Vec3 xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

// ---- tuning snapshot (tools/tuning.py) ---------------------------------------------------------------------

struct Tuning {
    alignas(16) uint8_t trk[0x780];
    alignas(16) uint8_t cfg[0x10a0];
    float heroGravity;
    bool redirect;
    float assist;  // game setting 0x5b
    std::vector<st::SwingJumpRedirectZone> slow, fast;
    std::vector<st::SwingJumpWindow> windows;
    alignas(16) uint8_t drv[0x730];
    alignas(16) uint8_t data[0x84];
    alignas(16) uint8_t proc[0x2f0];
    uint8_t g632[2];
    uint32_t counters[11];
    uint32_t animVars[64];
    float trk730;
    uint8_t g81d8[16];    // globals 0x99e81d8..
    std::vector<uint8_t> decay[4], stages;  // HeroSwingConfig +0xc18..+0xc48 and +0xc58 records
    struct Setup {
        alignas(16) uint8_t bytes[0x3c0];
        std::vector<uint8_t> drag;
    } setups[3];  // low, high, fixed
    bool feature5a;  // 0x11392d0
    std::vector<st::SwingMomentumStage> manualStages, autoStages;
};

std::unique_ptr<Tuning> loadTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short tuning file " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSTUNE02", 8) != 0) throw std::runtime_error("bad tuning magic " + path);
    auto t = std::make_unique<Tuning>();
    take(t->trk, sizeof t->trk);
    take(t->cfg, sizeof t->cfg);
    take(&t->heroGravity, 4);
    uint8_t redirect;
    take(&redirect, 1);
    t->redirect = redirect != 0;
    take(&t->assist, 4);
    uint32_t n;
    take(&n, 4);
    t->slow.resize(n);
    take(t->slow.data(), n * sizeof(st::SwingJumpRedirectZone));
    take(&n, 4);
    t->fast.resize(n);
    take(t->fast.data(), n * sizeof(st::SwingJumpRedirectZone));
    take(&n, 4);
    t->windows.resize(n);
    take(t->windows.data(), n * sizeof(st::SwingJumpWindow));
    take(t->drv, sizeof t->drv);
    take(t->data, sizeof t->data);
    take(t->proc, sizeof t->proc);
    take(t->g632, 2);
    take(t->counters, sizeof t->counters);
    take(t->animVars, sizeof t->animVars);
    take(&t->trk730, 4);
    uint8_t graphBytes[16];  // hero graph +0xa0..+0xaf at the snapshot; the host reads its own graph (CharacterByte)
    take(graphBytes, 16);
    take(t->g81d8, 16);
    auto records = [&](std::vector<uint8_t>& v, const uint8_t* cfg, uint32_t countOff, uint32_t stride) {
        uint32_t n;
        take(&n, 4);
        if (n != *reinterpret_cast<const uint32_t*>(cfg + countOff))
            throw std::runtime_error("tuning record count differs from its config " + path);
        v.resize(size_t(n) * stride);
        take(v.data(), v.size());
    };
    for (int i = 0; i < 4; i++) records(t->decay[i], t->cfg, 0xc20 + 0x10 * i, 0x18);
    records(t->stages, t->cfg, 0xc60, 0x28);
    for (auto& s : t->setups) {
        take(s.bytes, sizeof s.bytes);
        records(s.drag, s.bytes, 0x1d0, 0x30);
    }
    uint8_t feature5a;
    take(&feature5a, 1);
    t->feature5a = feature5a != 0;
    std::vector<uint8_t> manual, autoStages;
    records(manual, t->cfg, 0xdc8, sizeof(st::SwingMomentumStage));
    records(autoStages, t->cfg, 0xdd8, sizeof(st::SwingMomentumStage));
    t->manualStages.resize(manual.size() / sizeof(st::SwingMomentumStage));
    std::memcpy(t->manualStages.data(), manual.data(), manual.size());
    t->autoStages.resize(autoStages.size() / sizeof(st::SwingMomentumStage));
    std::memcpy(t->autoStages.data(), autoStages.data(), autoStages.size());
    if (o != b.size()) throw std::runtime_error("trailing bytes in tuning file " + path);
    const auto& c = *reinterpret_cast<const st::HeroSwingConfig*>(t->cfg);
    if (c.RedirectZonesSlowCount != t->slow.size() || c.RedirectZonesFastCount != t->fast.size())
        throw std::runtime_error("tuning zone counts differ from HeroSwingConfig " + path);
    return t;
}

// The LS LedgePaths (.tslp); the world keeps pointers into `file`.
std::unique_ptr<tslp::LedgeWorld> loadLedgeWorld(const std::string& path, std::vector<uint8_t>& file) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    // One read into a buffer of the file's size: the whole map's file is 105 MB (Host::restart reloads it).
    fseek(f, 0, SEEK_END);
    file.resize(static_cast<size_t>(ftell(f)));
    fseek(f, 0, SEEK_SET);
    const size_t n = fread(file.data(), 1, file.size(), f);
    fclose(f);
    if (n != file.size()) throw std::runtime_error("short read of " + path);
    return std::make_unique<tslp::LedgeWorld>(file.data());
}

// ---- asynchronous collision tests over World (MSM2's are read on a later frame; ours are done at issue) ----

// Results live in a ring of slots, handle = generation << 10 | slot. Like MSM2's getter, a handle that is
// kNoCollision, already read or whose slot was reused reads as no hit (the wall-plant read stops at the first
// miss and leaves the rest unread).
class SyncCollisions final : public msm2::attach::CollisionQueries {
public:
    World* world = nullptr;

    uint32_t issue_ray(const Vec3& from, const Vec3& to) override { return store(coll::ray(*world, from, to, coll::presetMask(5), hit_), hit_); }
    uint32_t issue_sweep(const Vec3& from, const Vec3& to, float radius) override {
        return store(coll::sweep(*world, from, to, radius, coll::presetMask(5), hit_), hit_);
    }
    bool ready(uint32_t) override { return true; }
    bool result(uint32_t& handle, Hit* hit) override {
        Slot& s = slots_[handle & (kSlots - 1)];
        bool any = s.handle == handle && s.any;
        if (any) *hit = s.hit;
        if (s.handle == handle) s.handle = msm2::attach::kNoCollision;
        handle = msm2::attach::kNoCollision;
        return any;
    }

private:
    static constexpr uint32_t kSlots = 1024;
    struct Slot {
        uint32_t handle = msm2::attach::kNoCollision;
        bool any = false;
        Hit hit{};
    };
    uint32_t store(bool any, const coll::Hit& h) {
        uint32_t slot = next_++ & (kSlots - 1);
        if (slot == 0) ++gen_;
        uint32_t handle = gen_ << 10 | slot;
        Slot& s = slots_[slot];
        s.handle = handle;
        s.any = any;
        if (any) s.hit = {h.fraction, h.pos, h.normal};
        return handle;
    }
    coll::Hit hit_{};
    uint32_t next_ = 0, gen_ = 0x100;
    Slot slots_[kSlots];
};

// ---- the traversal ------------------------------------------------------------------------------------------

class Ported final : public Traversal,
                     private AirHooks,
                     private WingsHost,
                     private TmInputHost,
                     private msm2::SwingMotionWorld,
                     private st::SwingEnterEnv,
                     private st::SwingExitEnv,
                     private st::SwingUpdateEnv,
                     private st::SwingProcEnterEnv,
                     private st::SwingOnExitEnv,
                     private st::SwingProcExitEnv {
public:
    Ported(std::unique_ptr<Tuning> t, std::unique_ptr<AirTuning> at, const std::string& zipPath,
           const std::string& wingsPath, const std::string& cameraPath, const std::string& inputPath,
           const std::string& perchPath, const std::string& launchPath, const std::string& ledgePath,
           const std::string& trickPath, const std::string& wallRunPath, const std::string& crawlPath,
           const std::string& tuningDir, const std::string& overLedgePath, const std::string& shakePath,
           const std::string& freeRunPath, const std::string& ledgeGrabPath, const std::string& heroMoverPath,
           const std::string& beamPath, const std::string& chargePath, const std::string& weblinePath,
           const std::string& runPath, SwingAnim& anim)
        : inputPath_(inputPath),
          wallRunPath_(wallRunPath),
          crawlPath_(crawlPath),
          runPath_(runPath),
          tun_(std::move(t)),
          airTun_(std::move(at)),
          trickTun_(loadTrickTuning(trickPath, dynamic_cast<TrickAnim&>(anim).heroTrickConfig())),
          anim_(anim),
          attitude_(anim),
          air_(*airTun_, tun_->heroGravity, *reinterpret_cast<const st::FallMomentumConfig*>(tun_->cfg + 0xf40),
               *trickTun_, dynamic_cast<TrickAnim&>(anim), anim, tun_->animVars),
          zip_(zipPath, rng_, tracker(), trackerHost_, momentumCfg(), zipCamera_, anim),
          wings_(wingsPath),
          camTun_(std::make_unique<CameraTuning>(loadCameraTuning(cameraPath))),
          camWorld_(*camTun_, 0x140000000, camSweeps_, [](const answers::CameraCollision& answer) {
              answers::put(answers::Kind::CameraCollision, &answer, sizeof answer);
          }),
          camera_(GtaCameraWorld::start(*camTun_)),
          ledges_(loadLedgeWorld(ledgePath, ledgeFile_)),
          perch_(perchPath, *ledges_),
          shakes_(shakePath, rng_),
          launch_(launchPath, *ledges_, perch_, shakes_, anim, Perks()),
          kick_(),
          dodge_(anim.heroDodgeConfig(), *airTun_),
          dodgeWall_(anim, anim.heroDodgeConfig(), dodge_),
          overLedgeTun_(loadOverLedgeTuning(overLedgePath)),
          overLedge_(*overLedgeTun_),
          freeRun_(freeRunPath),
          ledgeGrabTun_(loadLedgeGrabTuning(ledgeGrabPath)),
          beam_(beamPath, *ledges_, anim, rng_),
          charge_(chargePath),
          webs_(tun_->cfg, weblinePath, ropeEntities_, rng_),
          sling_(zip_.slingshotConfig(), anim) {
        loadHeroMover(heroMoverPath, heroMover_);
        webs_.grabbedVehicle([this] { return yankTrail_; });
        airTun_->setDodgeConfig(anim.heroDodgeConfig());
        webShooter_ = std::make_unique<HostWebShooter>(anim.webShooterConfig(), anim.webbedConfig());
        webWhipPerk_ = LoadWebWhipPerk(dynamic_cast<FinisherAnim&>(anim).installArchives());  // the hero owns the Web Whip skill on the host
        airTun_->setCombatOverrides();
        // HeroCharacterManager's character apply 0x106a110 at hero spawn: the character's move abilities as set-0
        // HeroAbilityLock locks (0x1068b10, 0x106b710; dev/claude_locks_load).
        uint32_t moveMask[4];
        msm2::abilitylock::MovesMask(anim.heroMoveAbilities(), moveMask);
        msm2::abilitylock::ApplyMoves(lock_, moveMask);
        jumpEnv_.o = this;
        wamHero_.o = this;
        wam_ = std::make_unique<HostWam>(tuningDir + "wam_peter.twam", tuningDir + "hero_meleeconfig.bin", wamHero_,
                                          dynamic_cast<FinisherAnim&>(anim).finisherInstall());
        airCombat_ = std::make_unique<AirCombatHost>(dynamic_cast<FinisherAnim&>(anim).installArchives(), *wam_);
        ranged_ = std::make_unique<HostRangedTarget>(dynamic_cast<FinisherAnim&>(anim).installArchives(), kWebStrikeReachScale);
        wam_->setRanged(ranged_.get());
        feel_ = std::make_unique<FinisherFeel>();
        feelEvents_ = std::make_unique<ClipTimeScaleEvents>(dynamic_cast<FinisherAnim&>(anim).installArchives());
        meleeWebEvents_ = std::make_unique<ClipMeleeWebEvents>(dynamic_cast<FinisherAnim&>(anim).installArchives());
        cineWebs_ = std::make_unique<HostCineWebs>(dynamic_cast<FinisherAnim&>(anim).installArchives());
        combatCam_ = std::make_unique<HostCombatCamera>(dynamic_cast<FinisherAnim&>(anim).installArchives());
        blankets_ = std::make_unique<HostWebBlankets>(dynamic_cast<FinisherAnim&>(anim).installArchives());
        blanketWorld_.o = this;
        meleeWebFight_.o = this;
        yankWebFight_.o = this;
        yankWeb_.onePerHand(true);
        meleeWeb_.deafBefore(HostMeleeWebLines::kDeaf);
        camClips_ = FinisherCameraClips(dynamic_cast<FinisherAnim&>(anim).installArchives().dir());
        cineWebs_->setPathOf([this](uint64_t id) { return camClips_.heroPathOf(id); });
        hitTun_ = loadHitReactTuning(tuningDir + "hitreact.tshr");
        bodyTun_ = loadHeroBodyTuning(tuningDir + "herobody.tshb");
        loadThreatTuning(tuningDir + "threat.tsth", threatTun_);
        threats_ = std::make_unique<HostThreats>(dodge_, threatTun_,
                                                 [this](uint32_t i) { return msm2::abilitylock::Locked(lock_, i, now_); });
        // Start's counter recovery: 0x3256ed0(actor, 0xa1d4a502, 0), layer 0's first event of the type, -1 without; the update's recovery block waits for the
        // graph's layer 0 time 0x28cc750 to reach it.
        dodge_.attachThreats(
            *threats_,
            [this] {
                const auto& g = anim_.heroGraph();
                const auto* c = g.Current(0);
                if (!c) return -1.0f;
                const auto e = g.FirstEvent(*c, 0xa1d4a502);
                return e ? e->time : -1.0f;
            },
            [this] { return anim_.heroGraph().LayerTime(0); });
        swingEngine_.o = this;
        kickWebWorld_.o = this;
        ropeEntities_.o = this;
        webStrikeHooks_.o = this;
        webShooterHooks_.o = this;
        syncedThrowHooks_.o = this;
        webWhipHooks_.o = this;
        stateLines_.o = this;
        mountHost_.o = this;
        rollHost_.o = this;
        sprintMountHost_.o = this;
        sprintMountCam_.o = this;
        slingCamera_.o = this;
        vaultDismountHost_.o = this;
        vaultDismountCam_.o = this;
        ledgeVaultExits_.o = this;
        ledgeVaultCam_.o = this;
        scaledLedgeExits_.o = this;
        pivotHost_.o = this;
        groundEnv_.o = this;
        groundHost_.o = this;
        kickHost_.o = this;
        meleeHooks_.o = this;
        kickClip_.o = this;
        dodgeWallHost_.o = this;
        freeRunLaunchEnv_.o = this;
        launchHost_.o = this;
        launchCam_.o = this;
        zipHost_.o = this;
        zipCamera_.o = this;
        shakerWorld_.o = this;
        camTarget_.o = this;
        crestHost_.o = this;
        trackerUpdateHost_.o = this;
        trackerHost_.o = this;
        timersHost_.o = this;
        frameHost_.o = this;
        wingsState_.o = this;
        wallRunHost_.o = this;
        crawlHost_.o = this;
        overLedgeHero_.o = this;
        beamHost_.o = this;
        slingHost_.o = this;
        aimMgrHost_.o = this;
        std::memcpy(drv_, tun_->drv, sizeof drv_);
        std::memcpy(proc_, tun_->proc, sizeof proc_);
        std::memcpy(counters_, tun_->counters, sizeof counters_);
        // The snapshot's standing ledge is an MSM2 entity; the tracker constructor 0xf2c980 starts with none.
        tracker().standLedge = {};
        tracker().standTime = 0.0;
        xfp_ = &xf_;
        d().actor = &xfp_;
        d().cache = nullptr;
        d().collider._owner = drv_;
    }

    const char* name() const override { return "msm2swing+msm2air"; }
    WebRopes& webs() override { return webs_; }
    void setGuests(MeleeGuests* guests) override {
        guests_ = guests;
        if (guests_) guests_->setAirCombat(airCombat_.get());
        // [ours] the WAM picks no move whose react class the bot host cannot play (wam.cpp: RequireReactAnimExists, DriverCheck)
        wam_->setGuestPlayable(guests_ ? std::function<bool(uint32_t)>([g = guests_](uint32_t c) { return g->canPlay(c); }) : std::function<bool(uint32_t)>());
    }
    void setCollisionFinder(bool on) override { collisionFinder_ = on; }
    WebRopes* handedBack(float dt, const Vec3& pos, const Vec3& move) override {
        if (!kickWeb_.dying() && !meleeWeb_.dying() && !yankWeb_.dying() && !webs_.releasing()) return nullptr;
        kickWeb_.lineBatch(dt);
        meleeWeb_.lineBatch(meleeWebFrame(xf_), dt);
        yankWeb_.lineBatch(yankWebFrame(xf_), dt);
        webs_.hero(pos - kUp * kPedOrigin, move, macro());
        return &webs_;
    }
    Vec3 perchPoint(Vec3 pos) const override {
        return beam_.nearestPointPerch(pos - kUp * kPedOrigin).point + kUp * kPedOrigin;
    }
    PerchLock perchLock() override {
        const msm2::launch::PerchTargeting& t = perch_.targeting();
        return {t.Lock != 0, t.LockReady != 0, t.Found != 0, t.Count};
    }

    // Traversal-only mode (Seed::handBack): one frame of GTA's ped on the ground; MSM2's ground states' jump, launch,
    // wall and mount checks run on its position. True when one requested a state, which enter() then starts.
    bool ground(bool first, float dt, double inputDt, const Pad& pad, const Seed& s, World& world) override {
        if (first) reset(s, world);
        dodge_.update(dt, {false, false, false});  // HeroDodgeManager's batch on MSM2's Idle / Run frames
        onGround_ = true;
        world_ = &world;
        cq_.world = &world;
        dt_ = dt;
        inputDt_ = inputDt;
        now_ += dt;
        ++frame_;
        animAdvanced_ = false;
        prevPos_ = pos_;
        pos_ = s.pos - kUp * kPedOrigin;
        drawnUp_ = kUp;
        stairs_.reset();
        vel_ = s.vel;
        forward_ = s.forward;
        cam_ = s.camera;
        camRendered_ = s.camera;
        pad_ = pad;
        setActor(pos_, forward_);
        moverFrame();
        trackerFrame();
        dropoff_.collect(xf_);
        hunterFrame(dt);
        inputNow_ += inputDt_;
        input_->frame(rawPad(pad), inputNow_, inputDt_);
        macroTime_ = (macro() & 1) ? 0.0f : macroTime_ + dt_;
        avoidFill();
        tmInput();
        attitude_.phaseA(dt_, attitudeInputs());
        mount_.frame(mountFrameIn(), inputDt_);
        wallHunterFrame();
        deliverEvents();
        groundJumpReq_ = groundLaunchReq_ = groundMountReq_ = groundSlingReq_ = groundChargeReq_ = false;
        groundWall_ = GroundWall::None;
        downNext_ = DownNext::None;
        if (!(groundLaunchReq_ = groundLaunchCheck()) && !groundSlingReq_ && !groundChargeCancelled_) groundJumpCheck();
        if (!groundLaunchReq_ && !groundSlingReq_ && !groundJumpReq_) groundWallCheck();
        // STAND-IN for MSM2's choice of ground state, as in groundJumpCheck: Run with the stick out of the dead zone.
        // Run's vf27 jump goes first; its vf28 0x1304730 calls TM vf102 before its other exits, and a launch there is
        // a mount or a ground jump.
        if (!groundLaunchReq_ && !groundSlingReq_ && !groundJumpReq_ && groundWall_ == GroundWall::None &&
            tm().f7d4 > airTun_->stickMin && groundFreeRunCheck())
            groundMountReq_ = !groundJumpReq_ && downNext_ == DownNext::None;
        // GTA owns ordinary Idle/Run. IdleDriverStance 0x1364060 reads the charge bit written by
        // IdleDriverPhaseA 0x1364850 on the prior frame; TransitionIdle 0x1103080 selects IdleChargeJump.
        const bool idleCharge = tm().f7d4 <= airTun_->stickMin && tracker().charge > 0.0001f;
        if (!(tracker().charge > 0.0001f)) groundChargeCancelled_ = false;
        groundChargeReq_ = !groundChargeCancelled_ && groundChargePrev_ && idleCharge && !groundLaunchReq_ && !groundSlingReq_ &&
                           !groundJumpReq_ && !groundMountReq_ && groundWall_ == GroundWall::None &&
                           downNext_ == DownNext::None;
        groundChargePrev_ = idleCharge;
        // MSM2 enters the requested state and runs it in the same frame: enter() and step() finish this one.
        groundEntry_ =
            groundJumpReq_ || groundLaunchReq_ || groundSlingReq_ || groundMountReq_ || groundWall_ != GroundWall::None ||
            downNext_ != DownNext::None || groundChargeReq_;
        if (groundEntry_) return true;
        batchFrame(false);
        dropoff_.issue({xf_, (macro() & 0x14004) != 0, (macro() & 0x10001000) != 0, vel_}, *world_);
        const PerchFrame pf = perchFrameIn(xf_);
        perch_.update(pf, *world_);
        promptUpdate();
        freeRun_.frame(freeRunFrameIn(xf_), freeRunPaths_, *world_);
        zipTarget(xf_);
        perch_.issue(pf, *world_);
        moverDt_ = dt;
        attitude_.phaseB(dt_, attitudeInputs());
        return false;
    }

    // The state a ground frame requested (GTA's ground through Host::enter, or the host's own native ground). Only
    // GTA's hands the camera over: from the host's ground the host camera keeps running, as MSM2's does across a
    // state change (placing it again restarted it at the Follow lens: a 7.4 deg FOV step at the crawl re-entry,
    // phase1-fall-landing-20261005-035414 4439).
    bool enterRequested(const Seed& s, bool place) {
        if (groundChargeReq_) {
            groundChargeReq_ = false;
            if (place) placeCamera(s);
            ground_->reset();
            move_ = Move::Ground;
            // step() enters through TransitionIdle with the live tracker; no reset of charge or input clocks.
            return true;
        }
        if (groundSlingReq_) {
            groundSlingReq_ = false;
            if (place) placeCamera(s);
            sling_.enter(slingFrameIn());
            move_ = Move::Slingshot;
            slingEntry_ = true;
            stateChange(ZipState::Slingshot);
            return true;
        }
        if (groundLaunchReq_) {
            groundLaunchReq_ = false;
            if (place) placeCamera(s);
            launchStateEnter();
            launchEntry_ = true;
            return true;
        }
        if (downNext_ != DownNext::None) {
            if (place) placeCamera(s);
            if (downNext_ == DownNext::Mount) groundRunLayer(place);
            downEnter(false);
            return true;
        }
        if (groundWall_ != GroundWall::None) {
            if (place) placeCamera(s);
            if (groundWall_ == GroundWall::Crawl) {
                move_ = Move::WallCrawl;
                crawlEntry_ = true;
            } else {
                move_ = Move::WallRun;
                wallRunEntry_ = true;
            }
            groundWall_ = GroundWall::None;
            return true;
        }
        if (groundMountReq_) {
            groundMountReq_ = false;
            if (place) placeCamera(s);
            groundRunLayer(place);
            sprintMountEnter();
            return true;
        }
        if (groundJumpReq_) {
            groundJumpReq_ = false;
            if (place) placeCamera(s);
            air_.enterJumpData(groundJump_.type, groundJump_, airFrame());
            move_ = Move::Jump;
            stateChange(ZipState::Jump);
            return true;
        }
        return false;
    }

    void enter(const Seed& s, World& world) override {
        if (enterRequested(s, true)) return;
        reset(s, world);
        if (s.swingCamera) {
            if (!s.swing) throw std::runtime_error("Swing camera seed requires a scripted Swing entry");
            seedSwingCamera_ = *s.swingCamera;
        }
        if (s.swingTracker) {
            if (!s.swing) throw std::runtime_error("Swing tracker seed requires a scripted Swing entry");
            seedSwingTracker_ = *s.swingTracker;
        }
        if (s.graph) {
            auto& graph = anim_.heroGraph();
            for (const auto& v : s.graph->vars) {
                if (v.type == 0)
                    graph.SetVarInt(v.hash, __builtin_bit_cast(int32_t, v.bits));
                else if (v.type == 1)
                    graph.SetVar(v.hash, __builtin_bit_cast(float, v.bits));
                else
                    throw std::runtime_error("seeded graph: variable type must be int or float");
            }
            for (const auto& [hash, value] : s.graph->tags) graph.SetTag(hash, value);
            anim_.seedPredecessor(s.graph->anim, s.graph->time);
        }
        if (s.ground) {
            // A moving GTA ped (walk, run, sprint) enters Run with his speed: the mover as if its last job had moved
            // him at it (step's first frame), and TransitionRun as the wall run's TryRun asks it, so Run continues the
            // speed instead of starting from Idle (claude-ground moving-20261006: 1.84 m/s -> 0.35 -> 25 frames of Run
            // start).
            if (std::hypot(s.vel.x, s.vel.z) > kGroundEntryMoving) groundSeedVel_ = Vec3{s.vel.x, 0.0f, s.vel.z};
            ground_->reset();
            move_ = Move::Ground;
            stateChange(ZipState::Idle);
            return;
        }
        if (s.perch) {
            const msm2::ledge::Entry e = beam_.nearestPointPerch(pos_);
            pos_ = prevPos_ = e.point;
            vel_ = {0.0f, 0.0f, 0.0f};
            setActor(pos_, forward_);
            if (!beam_.idleEntry(beamFrameIn(), e.handle, e.t, 0, 0, 0.0f, beamHost_))
                throw std::runtime_error("perched start: TransitionBeamIdle declined");
            perchEntered();
            perchCamera(s);
            return;
        }
        if (s.swing) {
            seedVelocity_ = s.vel;
            st::SwingEnterData d;
            std::memcpy(&d, s.swing, sizeof d);
            for (uint8_t b : d.target)
                if (b) throw std::runtime_error("seeded swing: the recorded attach is on an entity, not the world");
            // Scripted entry runs in the row's state phase, after its clock and pad update.
            // Native Swing's first Physics reads TimeInState0 and this row's dt/stick.
            seedSwing_ = d;
            move_ = Move::Fall;  // airborne predecessor while that first input/frame phase runs
            return;
        }
        if (s.wallRun) {
            seedVelocity_ = s.vel;
            move_ = Move::WallRun;
            if (!wallRun_->requestSeeded(*s.wallRun, wallRunFrameIn(), wallRunHost_))
                throw std::runtime_error("seeded wall run: TransitionWallRun declined");
            wallRunEntry_ = true;
            return;
        }
        if (s.jump) {
            st::FallData d;
            std::memcpy(&d, s.jump, sizeof d);
            // Native OnEnter reads this row's already-advanced actor clock (15ab script row118).
            seedJump_ = d;
            move_ = Move::Fall;
            // The transition that made the request consumed kJump in its frame (TransitionGroundJump 0x110f620 on
            // peter_fall_rt140); unconsumed, the press opens the air web zip's 0.35 s window.
            seedConsume_ = true;
            return;
        }
        air_.enterFall(airFrame(), nullptr);
        move_ = Move::Fall;
        stateChange(ZipState::Fall);
    }

    void reset(const Seed& s, World& world) {
        world_ = &world;
        cq_.world = &world;
        // The actor clock starts again at the GTA air time. HeroAbilityLock's timed entries end at clock times
        // (now + time), so they move with it and keep the time they had left; like the tracker's lock timers they only
        // run on host frames. Left at the old clock, a lock taken late in a long session held until the new clock
        // caught up: play1 75144, the wings toggle lock 0x3e (TM +0x7c4 bit 30) blocked every glide after that hand-back.
        for (msm2::abilitylock::TimedEntry& e : lock_.timed) e.end += static_cast<float>(s.airTime - now_);
        now_ = s.airTime;
        frame_ = 0;
        animAdvanced_ = true;  // a seeded enter() runs before the first frame
        eventsPending_ = false;
        pos_ = prevPos_ = s.pos - kUp * kPedOrigin;
        drawnUp_ = kUp;
        stairs_.reset();
        vel_ = s.vel;
        seedVelocity_.reset();
        groundSeedVel_.reset();
        handBackOnGround_ = s.handBack;
        groundChargeReq_ = groundChargePrev_ = groundChargeCancelled_ = false;
        runMomentum_ = {0.0f, 0.0f, 0.0f};
        macroTime_ = 100.0f;  // HeroMacroState's constructor value (0xf1b250)
        // HeroHealth as a fresh hero has it: no hit, no reaction, an empty stagger meter and no immunities.
        synced_.drop();  // a melee move the hand-back cut off (MSM2's hero states start fresh at the entry)
        jumpAir_.drop();
        webShooter_->drop();
        if (syncedThrow_.active()) syncedThrow_.drop(syncedThrowFrameIn());
        if (webWhip_.active()) webWhip_.drop(webWhipFrameIn());
        health_ = {};
        heroLifts_ = {};
        bodyOverrideLast_ = false;
        health_.appliedTime = hitTun_->appliedTime;
        health_.reactedTime = hitTun_->reactedTime;
        health_.staggerThreshold = hitTun_->staggerThreshold;
        hits_.clear();
        prompt_ = {};
        seedJump_.reset();
        seedSwing_.reset();
        seedSwingTracker_.reset();
        seedSwingCamera_.reset();
        transitioned_ = false;
        forward_ = s.forward;
        input_ = std::make_unique<HostTmInput>(inputPath_);
        inputNow_ = input_->startTime();
        cam_ = s.camera;
        setActor(pos_, forward_);
        placeCamera(s);
        moverReset();
        // The mover's facing (+0x680) is the seed's: the snapshot heroMover_ carries the recorded hero's, a fixed world
        // direction the ground states turned Trevor to on every Idle entry (70 deg in 3 frames, claude-ground
        // moving-20261006 row 576).
        std::memcpy(mover_ + 0x680, &forward_, 12);
        moverDt_ = 0.0f;
        hunter_.reset();
        kickWeb_.reset();
        meleeWeb_.reset(meleeWebFrame(xf_));
        meleeWebAssets_.clear();
        cineWebs_->reset();
        yankWeb_.reset(yankWebFrame(xf_));
        yankWebAssets_.clear();
        yankTrail_ = 0;
        ropePeds_.clear();
        strikeLinesKept_ = false;
        blankets_->reset();
        webStrike_.reset();
        webShooter_->reset();
        syncedThrow_.reset();
        webWhip_.reset();
        whipNext_ = whipHang_ = airWebWhipReq_ = false;
        wam_->reset(now_);
        airCombat_->reset();
        ranged_->reset();
        // CombatTracker vf0 0xa585a0 with the prius defaults: state 0 until its first update.
        combat_ = {};
        combat_.f88 = kCombatEndedQuietTime;
        combat_.f98 = kNoYankPOIStates;
        combat_.fa0 = kYankPOITimerOff;
        combat_.fa4 = kYankPOITimerOn;
        combat_.fa8 = 2;
        combat_.f9c = kYankPOITimerOff;
        combat_.f84 = -1.0f;
        meleeReq_ = {};
        dropoff_.reset(xf_);
        air_.reset();
        dodge_.reset();
        threats_->reset();
        feel_->reset();
        animCam_.end();
        dodgeReq_.reset();
        if (!run_) run_ = std::make_unique<HostRun>(runPath_, anim_, hostMover_, rng_);
        if (!ground_) ground_ = std::make_unique<HostGround>(anim_, hostMover_, *run_, rng_);
        ground_->reset();
        aimMgr_.activate();
        zip_.reset();
        afterZip_ = false;
        wings_.reset();
        glideStart_ = false;
        glideNext_ = GlideNext::None;
        // A hand-back ends a glide without its OnExit; the wings mesh goes with it (the tracker outlives the hand-back).
        msm2::tracker::WingsMeshRequest(tun_->trk, frameHost_, false, 0.0f);
        wingsHide_ = WingsHide::None;
        perch_.reset();
        shakes_.reset();
        hitFx_.reset(now_);
        combatCam_->reset();
        shaker_ = {};
        shaker_.Mode.Value = shaker_.Mode.Prev = -1;  // constructor 0xf81020
        msm2::camerashake::Start(shaker_, float(now_));
        launch_.reset();
        launchReq_ = false;
        launchNext_ = LaunchNext::None;
        if (!wallRun_) wallRun_ = std::make_unique<HostWallRun>(wallRunPath_, world, *ledges_, anim_);
        wallRun_->probeWorld().world = &world;
        wallRun_->reset();
        wallNext_ = WallNext::None;
        if (!crawl_)
            crawl_ = std::make_unique<HostWallCrawl>(crawlPath_, world, anim_, wallRun_->hunter(), wallRun_->probeWorld(),
                                                     hostMover_, history_, rng_);
        crawl_->reset();
        crawlNext_ = CrawlNext::None;
        freeRun_.reset();
        float moverHeight;
        std::memcpy(&moverHeight, mover_ + 0x70, 4);
        sprintMount_ = std::make_unique<HostSprintMount>(*ledgeGrabTun_, tun_->animVars, *ledges_, moverHeight, anim_,
                                                         freeRun_);
        vaultDismount_ = std::make_unique<HostVaultDismount>(anim_);
        mountNext_ = MountNext::None;
        beam_.reset();
        beamNext_ = BeamNext::None;
        sling_.reset();
        slingNext_ = SlingNext::None;
        ledgeGrab_ = std::make_unique<HostLedgeGrab>(*ledgeGrabTun_, *ledges_, moverHeight);
        scaledLedge_ = std::make_unique<HostScaledLedge>(*ledgeGrabTun_, overLedgeTun_->typeId, tun_->heroGravity,
                                                         *ledges_, moverHeight, anim_);
        ledgeVault_ = std::make_unique<HostLedgeVault>(*ledges_, anim_);
        vaultNext_ = VaultNext::None;
        st::TmSet<float>(tm(), 0xa8c, 1e30f);  // seconds since the last TransitionGroundJump: none
    }

    // The frame's time scale, after the hero's states as in MSM2 (dev/airslow-1 and dev/finisher-feel-1: the hero's update, the time scale components' and
    // HeroTimeScaleManager's updates, then the system's resolve 0x2dafaf0 last; the scale it leaves is the next frame's): the slow motion of the clips' own
    // TimeScale events (finisher_feel.h: the hero clip of a melee move and the anim camera's clip start components when their clocks pass the events) and the
    // hero's time scale manager (webshooter.h: the air shot's), whose start in this frame's states is in this frame's resolve.
    void timeScaleFrame(float dt) {
        const msm2::animgraph::Instance* heroClip = move_ == Move::MeleeSynced ? anim_.heroGraph().Current(0) : nullptr;
        if (heroClip) {
            const std::vector<uint64_t> assets = dynamic_cast<FinisherAnim&>(anim_).currentHeroClipAssets();
            if (assets != feelHeroAssets_) {
                feelHeroAssets_ = assets;
                feel_->setHeroEvents(feelEvents_->ofHeroClips(assets));
            }
        } else if (!feelHeroAssets_.empty()) {
            feelHeroAssets_.clear();
            feel_->setHeroEvents({});
        }
        const float heroTime = heroClip ? heroClip->duration * heroClip->phase : 0.0f;
        for (const uint32_t channel : wam_->takeTimeScaleClears()) feel_->cancel(channel);
        feel_->setKillMove(heroClip != nullptr && wam_->moveKills());
        // The components count real time (realStepDt_); the hero clip's and the camera clip's clocks are the scaled game time.
        webShooter_->heroTimeScale(dt, rawStepDt_, *feel_);  // HeroTimeScaleManager's update: its channel's scale, before the resolve
        threats_->setExternalTimeScale(feel_->frame(heroClip != nullptr, heroTime, animCam_.active(), animCam_.clipTime(), realStepDt_));
    }

    Output step(float dt, double inputDt, const Pad& pad, const Observed& obs, World& world) override {
        // A clip's slow motion slows GTA's world (SET_TIME_SCALE, which scales GET_FRAME_TIME) and the hero with it: MSM2's hero clip runs on the
        // scaled game time (dev/finisher-feel-2, Kill_v11: the clip's second TimeScaleStartEvent, at 1.440 s of the clip, comes 127 real frames after
        // the first frame, 41 later than at real speed: what the first window stretched). So dt is the world's; only the time scale components
        // (real-time durations) take the real frame time, this frame's time over the last step's scale (the threats' frame below takes the scale after
        // the feel's update, the host sets it on GTA after the step).
        rawStepDt_ = dt;  // the world's (scaled) frame time, the anim camera's clip clock
        realStepDt_ = dt / std::max(feel_->scale(), 0.05f);
        // The hero actor's own time scale (webshooter.h: 1.7 under the air shot's slow motion, else 1): his components' dt is the world's times it. The match
        // component that sets it updates at the frame's start, under the global scale the last frame's resolve left (dev/airslow-1: hts_match before the
        // hero's states, the actor's scale 1.063 on the frame after the shot's, in that frame's own vf60).
        webShooter_->heroTimeScaleMatch(dt * webShooter_->heroActorScale(), feel_->scale());
        dt *= webShooter_->heroActorScale();
        Mat4 previousActor = xf_;
        previousActor.r[3].y += stairs_.lift();  // as the last frame drew it (stairs.h)
        world_ = &world;
        cq_.world = &world;
        wallRun_->probeWorld().world = &world;
        // After a ground() that requested this state, the frame's clock, input, mover and tracker ran there.
        const bool entry = groundEntry_;
        groundEntry_ = false;
        onGround_ = move_ == Move::Ground;
        if (!entry) {
            dt_ = dt;
            inputDt_ = inputDt;
            now_ += dt;
            ++frame_;
            animAdvanced_ = false;
            impactBatched_ = false;
            prevPos_ = pos_;
            pos_ = obs.pos - drawnUp_ * kPedOrigin - kUp * stairs_.lift();  // the ped is drawn lifted by the stairs' smoothing
        }
        pad_ = pad;
        hostGround_ = obs.hostGround;
        kickStart_ = false;
        grounded_ = false;
        disp_ = {};
        zip_.frameStart(dt);
        // HeroDodgeManager's batch 0x1083f40 (time scale 1); the state classes its cooldown block tests.
        dodge_.update(dt, {move_ == Move::Fall && air_.fall(),
                           move_ == Move::SwingKick || move_ == Move::MeleeSynced || air_.windup(),
                           move_ == Move::Swing});
        {
            const msm2::animgraph::Instance* heroClip = move_ == Move::MeleeSynced ? anim_.heroGraph().Current(0) : nullptr;
            meleeWebFrameStep(heroClip, heroClip ? heroClip->duration * heroClip->phase : 0.0f, dt);
            yankWebFrameStep();
        }
        // The attack records' component batches (HeroDodgeManager's drain and attack blocks, HeroSpiderSenseManager).
        threats_->frame(now_, dt, uint32_t(frame_), pos_, xyz(tm().cam.r[3]),
                        *reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(&tm()) + 0xb64));

        cameraRemoveEffects();
        if (!entry) setActorPos(pos_);
        // A seeded entry has no host frame before it: the mover job of MSM2's frame before runs here, at the seed.
        if (!entry && frame_ == 1) {
            moverDt_ = dt;
            moverFrame();
            pos_ = hostMover_.ActorPosition();
            setActorPos(pos_);
            if (groundSeedVel_) {
                msm2::mover::MoverStandard& m = moverFull();
                m.actorDelta = *groundSeedVel_ * dt;
                m.pub178 = m.velocity = Vec3{0.0f, 0.0f, 0.0f};
                m.pubMoveTime = dt;
            }
        }
        if (!entry) {
            // The hero manager batch 0x10bbd60 runs before the hero states (mover_lift.spec: hmm_upd before hero_update).
            if (!hostMover_.crawling) hostMover_.liftUpdate(dt);
            trackerFrame();
            if (seedSwingTracker_) {
                // The first trackerFrame represents the previous host frame. The recorded prior-frame context
                // replaces that initial numeric result before SwingOnEnter; following frames run normally.
                restoreSwingTracker(*seedSwingTracker_);
                seedSwingTracker_.reset();
            }
            dropoff_.collect(xf_);
            hunterFrame(dt);
            inputNow_ += inputDt_;
            input_->frame(rawPad(pad), inputNow_, inputDt_);
        }
        if (seedConsume_) {
            input_->consume(kActJump, 0.0f, 0, false);
            seedConsume_ = false;
        }
        if (!entry) {
            // HeroMacroState's batch 0xf1b930 (a component batch, before the hero states): +0x78 restarts while macro
            // bit 0 is set, else counts the frame's dt.
            macroTime_ = (macro() & 1) ? 0.0f : macroTime_ + dt_;
            avoidFill();
            // CombatTracker's batch 0xa589b0 (a component batch before the hero states): its attackers are the
            // TargetData set, the enemies in the fight.
            world.enemies(pos_, kEnemyRadius, enemies_);
            fighters_.clear();
            for (const WorldEnemy& e : enemies_)
                if (e.fighting) fighters_.push_back(e);
            {
                CombatEnv env(*this);
                msm2::combat::CombatTrackerUpdate(combat_, dt_, env);
            }
            // The hero's WAM components before the state machine (HeroWAMUser's updates, the attack picker 0xfcb280
            // with its hunter aim): the peds within the air melee's reach (HeroEnemyHalo's radius bound).
            std::vector<WorldPed> peds;
            world.peds(pos_, kWamPedRadius, peds);
            wamPeds_ = uint32_t(peds.size());
            wam_->setRealDt(inputDt_);
            wam_->setGuests(synced_.active() ? synced_.guests() : air_.meleeGuests());
            const std::vector<WorldPed> listed = peds;
            wam_->setFinderWorld(collisionFinder_ ? &world : nullptr);
            wam_->frame(inputNow_, now_, dt_, std::move(peds));
            wam_->update();
            // The AirCombatMotion system batch 0xfaa310 (the hero's component), before the states read its step.
            airCombat_->frame(dt_, air_.driverLive(), wam_->heroHitPaused(), trkF(0x154), mover_);
            tmInput();
            rangedFrame(listed);
            attitude_.phaseA(dt_, attitudeInputs());
            mount_.frame(mountFrameIn(), inputDt_);
            wallHunterFrame();
            deliverEvents();
            aimManagerFrame();
            aimFrame();
            webShooter_->weapon(webShooterFrameIn());
        }

        if (seedJump_) {
            const st::FallData data = *seedJump_;
            seedJump_.reset();
            air_.enterJumpData(data.type, data, airFrame());
            move_ = Move::Jump;
            stateChange(ZipState::Jump);
        }
        if (seedSwing_) {
            const st::SwingEnterData data = *seedSwing_;
            seedSwing_.reset();
            enterSwing(data);
        }
        hitRecord();
        if (hitReactCheck()) {
        } else if (move_ == Move::Ground) groundFrame();
        else if (move_ == Move::Swing) swingFrame(dt);
        else if (move_ == Move::Zip) zipFrame();
        else if (move_ == Move::Glide) glideFrame(dt);
        else if (move_ == Move::LaunchPull) launchFrame();
        else if (move_ == Move::LedgeCrest) ledgeCrestFrame();
        else if (move_ == Move::WallRun) wallRunFrame();
        else if (move_ == Move::WallCrawl) crawlFrame();
        else if (move_ == Move::SwingKick) kickFrame();
        else if (move_ == Move::MeleeSynced) syncedFrame();
        else if (move_ == Move::JumpToAirTarget) jumpAirFrame();
        else if (move_ == Move::SprintMount) sprintMountFrame();
        else if (move_ == Move::PivotDismount) pivotFrame();
        else if (move_ == Move::Perch) perchFrame();
        else if (move_ == Move::ScaledLedge) scaledLedgeFrame();
        else if (move_ == Move::LedgeVault) ledgeVaultFrame();
        else if (move_ == Move::Slingshot) slingFrame();
        else if (move_ == Move::VaultDismount) vaultDismountFrame();
        else if (move_ == Move::DodgeToWall) dodgeWallFrame();
        else if (move_ == Move::WallFlop) wallFlopFrame();
        else if (move_ == Move::WebStrike) webStrikeFrame();
        else if (move_ == Move::WebFire) webFireFrame();
        else if (move_ == Move::SyncedThrow) syncedThrowFrame();
        else if (move_ == Move::WebWhip) webWhipFrame();
        else airFrame(dt);
        if (std::exchange(aimTargetTick_, false)) wam_->clearBuffered();
        animAdvance();
        if (!std::exchange(impactBatched_, true)) wam_->impactBatch();  // after the advance: the fire reads this frame's clip time
        webShooter_->shots(webShooterFrameIn());
        timeScaleFrame(dt);
        attitude_.phaseB(dt_, attitudeInputs());
        if (move_ != Move::WallCrawl) crawl_->hunterFrame(crawlFrameIn());
        msm2::wallprobe::WallBasis crawlBasis;
        if (crawl_->wallBasis(crawlFrameIn(), crawlHost_, &crawlBasis)) wallRun_->probeBasis(crawlBasis);
        wallRun_->probeFrame(wallRunFrameIn());
        batchFrame(!grounded_ && (move_ == Move::Jump || move_ == Move::Fall || move_ == Move::SwingRelease ||
                                  move_ == Move::SwingJump || move_ == Move::LaunchAir));
        vel_ = disp_ * (1.0f / dt);
        moverDt_ = dt;
        // MSM2 issues the floor probes on a job after the hero update, from the matrix the next collect reads.
        Mat4 moved = xf_;
        moved.r[3] = {pos_.x + disp_.x, pos_.y + disp_.y, pos_.z + disp_.z, 1};
        kickWebFrame(moved);
        dropoff_.issue({moved, (macro() & 0x14004) != 0, (macro() & 0x10001000) != 0, vel_}, *world_);
        if (move_ == Move::Glide) wings_.issue(moved, *world_);
        const PerchFrame pf = perchFrameIn(moved);
        perch_.update(pf, *world_);
        promptUpdate();
        freeRun_.frame(freeRunFrameIn(moved), freeRunPaths_, *world_);
        zipTarget(moved);
        perch_.issue(pf, *world_);
        if (move_ == Move::LaunchPull) launch_.batchB(launchIn_, *world_);
        // The mover job runs after the states' MoveSubmit and before the camera reads the actor (moving-surface.md
        // "Frame order"); the next step starts from its placement.
        pos_ = xyz(moved.r[3]);
        setActorPos(pos_);
        seedVelocity_.reset();  // the first scripted frame has submitted its own motion now
        moverFrame();
        if (move_ != Move::WallCrawl) pos_ = hostMover_.ActorPosition();  // the crawl's pose is the mover's actor
        if (move_ == Move::Ground) {
            xf_ = hostMover_.actor;
            forward_ = pedForward(xf_);
        }
        setActorPos(pos_);
        // [ours] stairs.h: the body and the camera see the hero at the smoothed height on stairs; the mover keeps its own.
        stairs_.frame({dt, pos_, move_ == Move::Ground && moverFull().mode == 0 && moverFull().ground.found != 0}, *world_);
        stairSlopeVar();
        shown_ = xf_;
        shown_.r[3].y += stairs_.lift();
        cameraFrame(dt, shown_);
        // HTM vf12 0x1102720 ends a frame whose state machine took a transition (dil, 0x1102f05..0x1102f45) by copying
        // HeroMacroState +0x4c to +0x7d0 (0x110304e); the next frame's tracker update reads that copy before tmInput
        // rewrites it (peter_fall_answer_1004: trk_update +0x7d0 is the new state's macro at 117, 186 and 610).
        if (transitioned_) tm().f7d0 = macro();
        transitioned_ = false;

        Output o{};
        o.actor = shown_;
        o.previousActor = previousActor;
        o.moverContactTime = moverFull().contactTime;
        o.transitionFlags801 = reinterpret_cast<const uint8_t*>(&tm())[0x801];
        o.transitionFlags802 = reinterpret_cast<const uint8_t*>(&tm())[0x802];
        o.combatState = combat_.state;
        o.meleeMove = meleeReq_.move;
        o.enemy = synced_.active() ? synced_.enemy(meleeFrameIn()) : air_.windup() ? air_.meleeEnemy(airFrame()) : EnemyHero{xf_};
        o.enemy.dt = dt;
        o.enemy.realDt = inputDt_;
        o.enemy.share = wam_->pauseShare();
        o.enemy.objects = wam_.get();
        o.strike = (synced_.active() && synced_.struck(meleeFrameIn())) || std::exchange(strikeEvent_, false);
        o.pickCalls = wam_->pickLog().calls;
        o.pickHalo = wam_->pickLog().halo;
        o.pickHandle = wam_->pickLog().handle;
        o.pickType = wam_->pickLog().type;
        o.pickKind = wam_->pickLog().kind;
        o.wamPeds = wamPeds_;
        o.threats = &threats_->output();
        o.meleeTargets = -1;
        o.meleeState = 0;
        o.heroInvulnerable = wam_->takedownActive();
        if (const msm2::wam::WamMove* m = meleeReq_.move ? wam_->move(meleeReq_.move) : nullptr) {
            o.meleeTargets = m->targetCount;
            o.meleeState = wam_->stateType(meleeReq_.move);
        }
        o.settled = settled();
        o.grounded = grounded_;
        // Traversal-only mode's cancel is Back / View (user, 2026-10-05): MSM2 reads it only as the map, unused in
        // traversal; B is MSM2's dodge (circle, HeroButtonCache 0x5f911068 through HostTmInput).
        o.cancelled = handBackOnGround_ && (pad.buttons & Pad::Back) != 0;
        // GTA's explicit cancel must survive the native charge release grace period before another Idle entry.
        if (o.cancelled && move_ == Move::Ground) groundChargeCancelled_ = true;
        o.forward = forward_;
        const bool posed = move_ == Move::WallCrawl || move_ == Move::Perch || move_ == Move::LaunchPull;
        o.up = posed ? xyz(xf_.r[1]) : kUp;
        o.front = posed ? xyz(xf_.r[2]) : forward_;
        o.pos = pos_ + o.up * kPedOrigin + kUp * stairs_.lift();
        o.vel = (carry_ + disp_) * (1.0f / dt);
        drawnUp_ = o.up;
        o.line = move_ == Move::Swing;
        if (o.line) o.lineAnchor = attachWorld(p().handLocal);
        // The point launch hangs on its web lines (processor +0x518) while it holds them.
        if (move_ == Move::LaunchPull) {
            const msm2::launch::ZipToPointLaunch& lp = launch_.processor();
            o.line = lp.Lines[0] != 0 || lp.Lines[1] != 0;
            o.lineAnchor = lp.WorldPoint;
        }
        webs_.hero(pos_, carry_ + disp_, macro());
        o.webs = &webs_;
        o.webNearOnPose = meleeWeb_.onHeroJoints();
        o.shots = &webShooter_->flying();
        o.blankets = &blankets_->sheets();
        o.cineWebs = &cineWebs_->place(xf_, [this](int participant, CineWebGuest* g) { return synced_.propAlign(participant, &g->target, &g->guest, &g->fromGuest); });
        o.camera = cam_;
        o.cameraFollow = camFollow_;
        o.cameraFov = verticalFov(viewFov_);
        o.combatCamera = combatShown_;
        o.state = stateName();
        o.freeFall = freeFall();
        o.wings = wingsShown_;
        if (o.freeFall) belowAllCheck(o.pos);
        float arc = move_ == Move::Swing ? d().arc : 0.0f;
        o.anim = {move_, std::fmin(1.0f, std::fmax(0.0f, arc / 180.0f)), p().hand == 1, kickStart_};
        return o;
    }

private:
    msm2::hero::AttitudeInputs attitudeInputs() {
        msm2::hero::AttitudeInputs i{};
        i.controlActive = localF134Clear();
        i.tmPresent = true;
        i.tmFlags7d0 = tm().f7d0;
        const auto* bytes = reinterpret_cast<const uint8_t*>(&tm());
        i.tmMode801 = (bytes[0x801] & 2) != 0;   // 0x11387c0
        i.tmMode802 = (bytes[0x801] & 0x20) != 0;  // 0x11387f0 also reads +0x801
        // 0x1133b70(0,0,0): cached +7fc wins; otherwise the absent combat component rejects the request.
        i.tmVf258 = bytes[0x7fc] == 1;
        i.frameTime = dt_;
        // The hero's CombatTracker [cache+0x148] +0x48 (1 out of combat, 2 in combat, 3 a started combat): in combat the stance is the alert one, and for
        // 5 s after (the attitude's +0x70). The hero's state is a HeroStateMeleeBase (the dodge manager's test) or, a stand-in for its fire phase only,
        // the web strike (HeroStateWebLineFire): the alert stance for 5 s after its last frame (+0x68).
        i.mode148 = combat_.state;
        i.tmStateResets68 = move_ == Move::SwingKick || move_ == Move::MeleeSynced || air_.windup() || move_ == Move::WebStrike;
        // Absent on the host: the combat action's timer and the stealth component ([cache+0xd0] 0x115bac0, [cache+0x120]), the rage component
        // ([cache+0x220]), the halo count that shortens the 5 s to 1.5 out of combat ([cache+0x2c8] +0x184), the weapon states' two flags
        // (0x115c770 / 0x115c720), the goto component, the attitude's messages and a Vehicle on the mover actor.
        return i;
    }
    // The frame's graph advance (0x28d4560, every entity's graph): MSM2 runs it after the hero state's
    // CheckTransitions and the OnExit/OnEnter they lead to, before the motion (dev/peter_jump_zips 9185: Jump vf27,
    // TransitionFall, Fall OnEnter with its clip request, the advances, Fall batch A, Jump Motion), so checks read
    // the clip clock before this frame's step. Runs before the frame's first motion, or after the checks when no
    // motion runs.
    // The hero's HitPause holds his animation (dev/hitpause-1: the manager's clip time of the hero and his guest stands still on every solve while the pause runs, the
    // advance with the frame's step 0 holds the clocks, the roots and the events), docs/re/hit-pause.md.
    void animAdvance() {
        if (animAdvanced_) return;
        const bool held = wam_ && wam_->heroHitPaused();
        if (held) {
            anim_.frameHeld();  // no clip event again: the audio reads the graph's frame events every frame (host.cpp)
        } else {
            // SyncedAnimSystem 0x36a5c60 before the graphs advance: a synced move's manager lands the clips on an impact event the step reaches (dev/clipclock-1:
            // the rate set from 0x36a417c on each of the six impact frames; the hero's clip stands at the impact's time to the bit when the fire reads it).
            // Not on a held frame (MSM2: the component's +0x48 bit 2, which the host's component image does not carry).
            if (synced_.active()) synced_.preAdvance(dt_);
            else if (air_.windup()) air_.meleePreAdvance(*wam_, dt_);
            anim_.frameStart(dt_);
        }
        animAdvanced_ = true;
        eventsPending_ = !held;
    }

    // A HeroRopeAttachEvent / HeroRopeReleaseEvent: AttachHand (enum 0x54a30759: kLeftHand 0, kRightHand 1, the iron
    // arms and snatch slots on no Peter clip; DDL default 1, vf10 0x23b2930 / 0x23b2a20), AutoReleaseTime (default -1),
    // HeroRopeConfig (an asset: 0xaae010 resolves it with 0x3093c20, as StateLineCalls::RopeAsset).
    void ropeEvent(const msm2::animgraph::ClipEvent& ev) {
        int32_t hand = 1;
        if (const uint32_t* h = ev.Field(0x2f3b6036)) {
            if (*h == 0xeb643a7d) hand = 0;       // kLeftHand
            else if (*h == 0xcd169386) hand = 1;  // kRightHand
            else throw std::runtime_error("rope event: an AttachHand other than kLeftHand / kRightHand");
        }
        if (ev.type == kRopeReleaseEvent) {
            webs_.ropeRelease(hand);
            return;
        }
        const uint64_t asset = HeroRopeConfigOf(ev);
        const uint32_t* t = ev.Field(0x4bbd2af8);
        webs_.ropeAttach(hand, t ? __builtin_bit_cast(float, *t) : -1.0f, asset ? webs_.asset(asset) : 0);
    }

    // The clip events of the last advance, delivered at the start of the next frame (before the hero state's
    // checks) to the handlers ported so far.
    void deliverEvents() {
        if (!eventsPending_) return;
        eventsPending_ = false;
        for (const msm2::animgraph::Graph::Event& e : anim_.events()) {
            // OURS (the strike on vehicles and props, Output::strike): the swing kick's or the air melee's clip crossed its SyncedAnimImpactEvent, the
            // moment MSM2's impact manager would hit a target. The ground combo's strike is HostMeleeSynced::struck.
            if (e.ev->type == msm2::animimpact::kImpactEvent && (move_ == Move::SwingKick || air_.windup())) strikeEvent_ = true;
            if (e.ev->type == 0xc9305508)  // EnableSwingEvent, the tracker's handler
                msm2::tracker::OnEnableSwingEvent(tun_->trk, timersHost_, int32_t(EnableTypeOf(*e.ev)));
            else if (move_ == Move::LedgeCrest && (e.ev->type == 0xc2b52c3b || e.ev->type == 0x430d2232))
                ledgeCrest_.lineEvent(e.ev->type, WebLineHandOf(*e.ev));
            // The kick clip's StartWebLineEvent / StopWebLineEvent go to the hero's WebLineEventManager (handlers
            // 0x1032d90 / 0x1032e70). Other states' clips' web line events are not routed to it.
            else if (move_ == Move::SwingKick && (e.ev->type == 0xc2b52c3b || e.ev->type == 0x430d2232))
                kickWeb_.clipEvent(*e.ev);
            // The web strike's fire clip events go to the strike's own WebLineEventManager (0x1288350 adds it).
            else if ((move_ == Move::WebStrike || strikeLinesKept_) && (e.ev->type == 0xc2b52c3b || e.ev->type == 0x430d2232))
                webStrike_.clipEvent(webStrikeFrameIn(), *e.ev);
            // HeroDisableGravityEvent / HeroEnableGravityEvent go to the melee state's vf40 / vf41 (its handlers
            // 0x1248d90 / 0x1248d9c, registered by the melee base OnEnter).
            else if (move_ == Move::MeleeSynced && (e.ev->type == 0x022988d2 || e.ev->type == 0x8795799c))
                synced_.gravityEvent(meleeFrameIn(), e);
            // EnableJumpToAirTargetEvent: the melee driver's handler 0x124bad0 (TM +0x138 may be taken from here on).
            else if (move_ == Move::MeleeSynced && e.ev->type == 0x6552220d)
                synced_.jumpToAirEvent(e);
            // SyncedAnimSetAnchorTypeEvent: the synced manager's handler (0x36a0cf0, registered by its creation) queues the anchor change.
            else if (move_ == Move::MeleeSynced && e.ev->type == 0xc5c71e93)
                synced_.anchorEvent(meleeFrameIn(), e);
            // CameraStartBlendOutEvent: the combat camera hands back to the follow camera (the anim camera's blend out, anim_camera.h).
            else if (move_ == Move::MeleeSynced && e.ev->type == 0xf65b1f45)
                animCam_.startBlendOut();
            // HeroRopeAttachEvent / HeroRopeReleaseEvent go to the hero's rope manager (handlers 0xaae010 / 0xaae380,
            // registered by its init 0xaaa5a0 for every hero clip, whatever the state).
            else if (e.ev->type == kRopeAttachEvent || e.ev->type == kRopeReleaseEvent)
                ropeEvent(*e.ev);
            else if (e.ev->type == 0xd7b720c7) {  // HeroSetFallModeEvent, the tracker's handler
                const msm2::tracker::SetFallModeEvent fe = FallModeEventOf(*e.ev);
                // No clip of peter.tsag sets Deferred; the held-event apply 0xf32640 is not hosted.
                if (fe.deferred) throw std::runtime_error("deferred HeroSetFallModeEvent");
                msm2::tracker::OnSetFallModeEvent(tracker(), trackerHost_, fe);
            }
        }
    }

    // MSM2 runs the HTM batch update 0x113cf10, the stick lock's 0x145c210 and the tracker frame update 0xf348e0
    // after the hero state's motion.
    void batchFrame(bool jumpState) {
        jumpState_ = jumpState;
        float stickAngle;
        const float stickMag = input_->stickPolar(&stickAngle);
        zip_.stickLock().update(dt_, stickMag, stickAngle);
        air_.tmUpdate(dt_, frame_, moverMode716(), jumpState);
        float mover6dc;
        std::memcpy(&mover6dc, mover_ + 0x6dc, 4);
        const msm2::tracker::FrameIn fin{dt_, true, reinterpret_cast<const uint8_t*>(&tm()), mover6dc, tun_->cfg, false,
                                         false};
        msm2::tracker::Frame(tun_->trk, frameHost_, trackerHost_, timersHost_, fin);
    }

    msm2::SwingDriver& d() { return *reinterpret_cast<msm2::SwingDriver*>(drv_); }
    st::SwingLocal& s() { return *reinterpret_cast<st::SwingLocal*>(drv_); }
    an::SwingAnimProc& p() { return *reinterpret_cast<an::SwingAnimProc*>(proc_); }
    msm2::TraversalTracker& trk() { return *reinterpret_cast<msm2::TraversalTracker*>(tun_->trk); }
    msm2::tracker::Tracker& tracker() { return *reinterpret_cast<msm2::tracker::Tracker*>(tun_->trk); }
    const msm2::tracker::MomentumConfig& momentumCfg() {
        return *reinterpret_cast<const msm2::tracker::MomentumConfig*>(tun_->cfg + 0xc00);
    }
    const msm2::HeroSwingConfig& cfg() { return *reinterpret_cast<const msm2::HeroSwingConfig*>(tun_->cfg); }
    const st::HeroSwingConfig& scfg() { return *reinterpret_cast<const st::HeroSwingConfig*>(tun_->cfg); }
    msm2::MoverStandard& mover() { return *reinterpret_cast<msm2::MoverStandard*>(mover_); }
    msm2::mover::MoverStandard& moverFull() { return *reinterpret_cast<msm2::mover::MoverStandard*>(mover_); }

    // HTM vf224 0x112ede0 over the host: GTA has no NoSwimVolume (0x1138880 false); HeroStateSwim and
    // HeroStateWaterSkidLocal are not hosted, so their requests hand the ped to GTA (WaterEntry).
    struct SwimHost final : st::SwimEnv {
        Ported& o;
        explicit SwimHost(Ported& p) : o(p) {}
        bool NoSwimVolume() override { return false; }
        const msm2::mover::MoverStandard* Mover() override { return &o.moverFull(); }
        float MinSpeedForDragFirst() override { return st::kSwimMinSpeedForDragFirst; }
        float Tracker3f4() override {
            float v;
            std::memcpy(&v, o.tun_->trk + 0x3f4, 4);
            return v;
        }
        void ClearTracker3f4() override { std::memset(o.tun_->trk + 0x3f4, 0, 4); }
        bool WaterSkid() override { throw WaterEntry{"water_skid"}; }
        bool RequestSwim(uint32_t, const uint8_t*) override { throw WaterEntry{"swim"}; }
    };
    bool swim(uint32_t arg, bool forced, const uint8_t* data) override {
        SwimHost h(*this);
        return st::TransitionSwim(tm(), arg, forced, data, h);
    }
    const st::MoverStandard& smover() { return *reinterpret_cast<const st::MoverStandard*>(mover_); }
    st::TransitionManager& tm() { return air_.tm(); }
    // Every hero state change, HTM 0x11396f0: WebZipManager_StateChange 0x1162000 and the TM fields. STAND-IN: its
    // other component calls (camera manager vf34, tracker 0xf322b0, ...) are not made here.
    void stateChange(ZipState s) {
        // The tracker callbacks the glide's exit into a web zip registers (0xf2d4a0): 0x1436ff0 at the state change
        // after the zip's own, then 0x1436f70 at the one after that.
        switch (wingsHide_) {
            case WingsHide::None: break;
            case WingsHide::Arming: wingsHide_ = WingsHide::Zip; break;
            case WingsHide::Zip:
                wingsHide_ = msm2::abilities::WingsZipHide(s == ZipState::SwingJump, wingsState_) ? WingsHide::SwingJump
                                                                                                   : WingsHide::None;
                break;
            case WingsHide::SwingJump:
                msm2::abilities::WingsSwingJumpHide(s == ZipState::Glide, wingsState_);
                wingsHide_ = WingsHide::None;
                break;
        }
        zip_.stateChanged(s);
        st::TmStateChange(tm(), zip_.stateIsJump());
        hostMover_.stateChangeReset();
        transitioned_ = true;
    }
    float timeInState() { return static_cast<float>(now_ - s().enterTime); }

    msm2::SwingEnv swingEnv() {
        return {this, &trk(), &cfg(), &mover(), reinterpret_cast<msm2::SwingCameraHint*>(camera_.managerBytes() + 0x14c),
                reinterpret_cast<msm2::SwingProcessor*>(proc_), true, now_};
    }

    // ---- frame inputs

    // MSM2's FOV (radians) is horizontal at 16:9: its projection's y scale is 16/9 times the x scale 1 / tan(fov / 2)
    // (render_view 0x2c61a80 view +0x40 / +0x54 at 62 deg: 1.66428 / -2.95872, dev/peter_fall_answer_1004). GTA's
    // camera FOV is vertical (SET_CAM_FOV, degrees).
    static float verticalFov(float rad) { return 2.0f * std::atan(std::tan(rad * 0.5f) * (9.0f / 16.0f)) * 57.2957795f; }
    static float horizontalFov(float deg) { return 2.0f * std::atan(std::tan(deg * 0.5f * 0.0174532925f) * (16.0f / 9.0f)); }

    void placeCamera(const Seed& s) {
        camera_ = GtaCameraWorld::place(*camTun_, s.camera, xf_, static_cast<float>(now_) - s.cameraIdle);
        camFx_ = false;
        camRendered_ = s.camera;
        if (s.externalFov > 0) {
            // GTA's view as the previous camera node (0x2986790 copies the top node as the blend's from): its pose and
            // its FOV turned to MSM2's horizontal 16:9. The blend 0x2987f60 lerps the node FOV +0xf0 from it to the
            // Follow camera's lens; until that first camera frame it is the camera system's FOV the hero reads.
            cam::CameraNode gta = camera_.node();
            gta.fov = horizontalFov(s.externalFov);
            externalCamera_ = gta;
            viewFov_ = gta.fov;
        } else {
            externalCamera_.reset();
            viewFov_ = camera_.lensFov();
        }
        // The hero the camera reads starts at the hand-over: an entry's OnEnter camera calls run before this traversal's
        // first camera frame (the ground wall crawl's cut, wallcrawl.cpp CameraEnter; unset, its tracker read was null
        // on a first or post-recover entry; play1 replay rows 7727+).
        camSweeps_.world = world_;
        camWorld_.frame(cameraHero(0.0f, xf_, Move::Ground), camera_);
    }

    // The perched start's camera is MSM2's at the start of a level on the perch (every Peter opening): the follow
    // camera at the perched hero with SwingCam's init state (the tuning snapshot holds a swing's), its FollowController
    // updated with snap in the perch's mode (6: macro 0x180000) and activated with no previous camera. GTA's camera is
    // not its source. MSM2 activated it at the level load, s.perchCameraIdle before row 0: its reset 0x999f60 set the
    // Follower's block time (+0x4fc) and that frame's 0x9aa660 ran under it, a camera input: input time (+0x4f8) =
    // block time, turn accelerations (+0x104 / +0x110) cleared.
    void perchCamera(const Seed& s) {
        const float followerInput = static_cast<float>(now_) - s.perchCameraIdle;
        camera_ = GtaCameraWorld::atHero(*camTun_, xf_, followerInput);
        msm2::camera::SwingCam_Init(camera_.controller().swingcam, static_cast<float>(now_));
        camFx_ = false;
        externalCamera_.reset();
        camSweeps_.world = world_;
        camWorld_.frame(cameraHero(0.0f, xf_, move_), camera_);
        camera_.update(true, camWorld_);
        camera_.activateFirst(camWorld_);
        if (HostFollower* f = camera_.follower()) {
            f->m.input_time = f->m.block_until = followerInput;
            f->m.tf.yaw_acc = f->m.tf.pitch_acc = 0.0f;
        }
        cam_ = camRendered_ = camera_.view();
        viewFov_ = camera_.viewFov();
    }

    void activateExternalCamera() {
        if (!externalCamera_) return;
        // Native 29850a0 kind1: a new FollowCamera handle is absent from the previous GTA camera node.
        camera_.activateFrom(*externalCamera_, 0.0f, -1.0f, camWorld_);
        externalCamera_.reset();
    }

    CameraHero cameraHero(float dt, const Mat4& actor, Move state) {
        auto raw = [](float v) { return static_cast<int16_t>(std::lround(std::fmax(-1.0f, std::fmin(v, 1.0f)) * 32767.0f)); };
        CameraHero h;
        h.collision = camCollision_;
        h.time = now_;
        h.dt = dt;
        h.stateDt = dt;
        h.frame = frame_;
        h.actor = actor;
        h.mover = reinterpret_cast<const msm2::mover::MoverStandard*>(mover_);
        h.lift = stairs_.lift();
        h.pivotUp = msm2::Norm(h.mover->refUp);
        h.crawlNormal = h.mover->surfaceNormal;
        h.vel = vel_;
        // SwingOnEnter sets macro 0x1000 before CameraEnter, while move_ still holds the state being left.
        h.macro = state == Move::Swing ? 0x1000 : macro();
        h.glideState = state == Move::Glide;
        h.glide = h.glideState ? reinterpret_cast<const uint8_t*>(&wings_.driver()) : nullptr;
        h.tracker = tun_->trk;
        h.swingState = state == Move::Swing;
        h.jumpState = state == Move::Jump || state == Move::Fall || state == Move::SwingRelease ||
                      state == Move::SwingJump || state == Move::LaunchAir;
        h.landing = h.jumpState && (air_.procFlags() & 8);
        h.fallDive = state == Move::Fall && air_.image()[0x3a8] != 0;
        h.swing = h.swingState ? &d() : nullptr;
        if (state == Move::Perch) {
            h.beam = true;
            h.beamIdle = beam_.state() == HostBeam::State::BeamIdle || beam_.state() == HostBeam::State::ChargeJump;
            h.beamCharge = beamCharge();
            h.beamMove = beam_.state() == HostBeam::State::BeamMove;
            h.beamMoveAlong = h.beamMove && (beam_.moveLocal().f2ad & 0x20);
        }
        h.move[0] = disp_;  // STAND-IN: movement component +0x3c4 and +0x304 are not hosted (zero)
        if (const uint32_t t = camera_.controller().mb_target) {
            if (const uint64_t a = wam_->actorOf(t)) {
                h.strikeTarget = true;
                const Vec4& p = wam_->transformOf(a)->m.r[3];
                h.strikeTargetPos = {p.x, p.y, p.z};
            }
        }
        msm2::input::CameraStick(raw(pad_.rx), raw(pad_.ry), camTun_->stick_snap != 0, &h.stickX, &h.stickY);
        return h;
    }

    // HeroCameraManager after the hero update (MSM2 space): Update, target blender and mover frames A and B.
    // The Swing entry update runs at its actual OnEnter callback, before physics and the mover job.
    void cameraFrame(float dt, const Mat4& moved) {
        CameraHero h = cameraHero(dt, moved, move_);
        camSweeps_.world = world_;
        h.settingsSwing = h.swingState;
        camWorld_.frame(h, camera_);
        activateExternalCamera();
        // A landing frame is JumpLand's by the camera update, which registers no callback; HeroStateAirDiveLocal's
        // vf10 0x119f2a0 registers none either (AirTrick2 0x12c3b60 and MeleeAir run the Jump's 0x12e7c20).
        if (h.jumpState && !grounded_ && !air_.diving())
            air_.cameraCallback(dt, xyz(moved.r[3]), mover_, camTarget_);
        // [ours] HeroStateJumpToAirTarget's OnEnter hands the combat camera its target (0x103b120 / 0x103b1a0 on [cache+0x110], the launched
        // enemy), and MSM2's combat camera frames the jump. The fight camera is off here by the user's choice, and the follow camera's target
        // kept the ground's height: the hero left the picture (the user, 2026-10-13: "trevor just goes full out of view"; aircombo10: the
        // camera's height unchanged for 27 frames while he rose 2.9 m, 30 degrees above a lens of 41). So the follow camera's target point
        // (mode 3 from jumpAirEnter) goes with the hero, as the web zip's callback moves it (0x1061090(cm, 0, actor position, 0)).
        if (move_ == Move::JumpToAirTarget) camTarget_.at(xyz(moved.r[3]), 0);
        // The web-zip driver OnEnter 0x1394260 (zip and AutoLaunchSling) registers 0x1396a10 -> vf20 0x1395320:
        // with +0x314 (the entry effects set camera mode 3), 0x1061090(cm, 0, actor position, 0).
        if (move_ == Move::Zip && zip_.driver().f314) camTarget_.at(xyz(moved.r[3]), 0);
        if (move_ == Move::LaunchPull) {
            LaunchFrame f = launchFrameIn();
            f.dt = dt;
            launch_.camera(f, launchHost_, *world_);
        }
        if (move_ == Move::WallCrawl) crawl_->cameraCallback(crawlFrameIn());
        // The manager's selection, before the follow camera's frame (cm_select comes before nav_cam2 on a frame): a request for the follow camera is applied here.
        const CombatCameraOut handBack = combatCameraRequest(dt, moved);
        if (handBack.toFollow) {  // the follow request's own type and flags (0x105f0e0: type 1 out of the combat camera)
            const HostCamera::BlendRequest request{handBack.blendType, handBack.blendFlags};
            camera_.activateFrom(handBack.last, 0.0f, handBack.blendTime, camWorld_, &request);
        }
        const float followYaw = camera_.mover().yaw, followPitch = camera_.mover().pitch;
        camera_.targetFrame(dt, camWorld_);
        camera_.update(false, camWorld_);
        camera_.targetUpdate(camWorld_);
        camera_.frameA(camWorld_);
        camera_.frameB(dt, true, camWorld_);
        camFollow_ = camera_.matrix();
        camera_.applyRoll(dt, true);
        camera_.applyPitch(dt, true);
        camera_.targetEnd();
        camFx_ = true;
        const CombatCameraOut combat = combatCameraFrame(camera_.mover().yaw - followYaw, camera_.mover().pitch - followPitch);
        camera_.systemUpdate(dt, camWorld_);
        if (handBack.toFollow && g_combatCameraTest.record) {
            const msm2::camera::CameraNode& b = camera_.blendNode();
            g_combatCameraTest.followBlends.push_back({HostCombatCamera::kFollow, b.duration, uint32_t(b.type), uint32_t(b.flags)});
        }
        cam_ = combat.shown ? combat.view : camera_.view();
        combatShown_ = !combat.shown ? 0 : combatCam_->blendDuration() > 0.0f ? 1 : 2;
        float lensFov = combat.shown ? combat.fov : camera_.viewFov();
        grabCameraFrame(dt, moved, lensFov);  // [ours] a far vehicle's web throw has its own camera (grabcam.h); the shakes and the hit effects ride on it
        shakerFrame(dt, h);
        // The hero camera's hit effects (hit_effects.h): the cameraTarget joint's sample, the component's update, this frame's move starts, impacts' shakes
        // and move ends, then the camera turned by the joint tracking and the roll.
        {
            const std::optional<Mat4> joint = hitFx_.tracking() ? anim_.posedJoint(0x6fa4c3e9) : std::nullopt;  // cameraTarget
            hitFx_.track(joint ? &*joint : nullptr, anim_.rootFromStart());
        }
        hitFx_.frame(dt, hitFx_.clipClass() ? wamHero_.currentOf(hitFx_.clipClass()) : nullptr, now_);
        hitFxOps();
        cam_ = hitFx_.turn(dt, cam_, xf_);
        // The shakes rotate the viewport camera only; the hero reads the camera actor's matrix.
        shakes_.update(dt, frame_, cam_, lensFov);
        camRendered_ = cam_;
        viewFov_ = hitFx_.lens(lensFov);  // the lens with the hit effects' offset (0x990870: 0x9d3df0)
        animCameraFrame(dt, moved);
        grabCameraHandBack();
    }

    // [ours] The web throw of a far or high vehicle (grabcam.h): from its entry to its release the camera stands behind the hero where he, the vehicle and its orbit are all in the
    // picture; the player's camera (the follow camera, which goes on underneath) is blended out of and handed back to by the camera system's own blend. The throw goes where the
    // shown camera looks (throwaim.h), so it flies away from this one.
    void grabCameraFrame(float dt, const Mat4& moved, float& lens) {
        HostWebWhip::CarryView v;
        const bool carrying = move_ == Move::WebWhip && webWhip_.carryView(&v);
        if (!carrying) {
            grabTried_ = false;
            if (grabShot_.active()) grabShot_.startBlendOut();  // the state ended or was handed back with the camera still on
            if (!grabShot_.active()) return;
        }
        grabbed_ = carrying ? v : grabbed_;
        const World::Carryable c = world_->carryable(grabbed_.entity);
        const Vec3 hero = xyz(moved.r[3]);
        grabcam::Subject s;
        s.hero = hero;
        s.thing = c.kind == World::Carryable::Kind::None ? lastGrabThing_ : c.pos;
        lastGrabThing_ = s.thing;
        s.half = grabbed_.half, s.halfH = grabbed_.halfHeight, s.circle = grabbed_.circle, s.orbitY = grabbed_.orbitY;
        s.stick = std::fabs(pad_.rx) > 0.15f ? pad_.rx : 0.0f;
        const Vec3 fwd = xyz(camFollow_.r[2]);
        const float followYaw = std::atan2(fwd.x, fwd.z);
        if (!grabShot_.active()) {
            if (grabTried_ || !carrying || v.released) return;
            grabTried_ = true;  // one decision a throw
            if (!grabcam::wanted(v.aircraft, length(s.thing - hero))) return;
            grabShot_.begin(s, cam_, lens, followYaw);
            grabReleasedAt_ = -1.0, grabClear_ = 1.0f;
        }
        if (carrying && v.released && grabReleasedAt_ < 0.0) grabReleasedAt_ = now_;
        if (grabReleasedAt_ >= 0.0 && now_ - grabReleasedAt_ >= grabcam::kHoldAfterRelease) grabShot_.startBlendOut();
        // The world's answer for the camera's line, the follow camera's preset (11). The vehicle on the web is no obstacle (it swings round the line); a frame it is the nearest hit, the
        // last answer stands (the world answers the nearest hit only).
        const auto clear = [&](const Vec3& from, const Vec3& to) {
            const float len = length(to - from);
            std::vector<RayHit> hits;
            world_->sweeps(from, to, 0.35f, 1, coll::presetMask(11), hits);
            if (hits.empty()) return grabClear_ = 1.0f;
            if (hits[0].entity == grabbed_.entity) return grabClear_;
            return grabClear_ = len > 1e-3f ? std::max(hits[0].dist - 0.5f, 0.0f) / len : 1.0f;
        };
        grabShot_.frame(s, dt, clear, cam_, lens);
        cam_ = grabShot_.view();  // also the frame that ends it
        lens = grabShot_.fov();
    }
    // The frame after the camera ended: the follow camera is activated from the view it ended on (the camera system's hand-back).
    void grabCameraHandBack() {
        msm2::camera::CameraNode last;
        float blendTime = 0.0f;
        if (grabShot_.takeHandBack(&last, &blendTime)) camera_.activateFrom(last, 0.0f, blendTime, camWorld_);
    }

    // MSM2's combat camera (HostCombatCamera) in two halves, while the switch g_combatCamera is on: the manager's selection before the follow camera's frame
    // (combatCameraRequest) and the combat camera's own frame after it (combatCameraFrame). What they read of the hosted hero is built once, in the first.
    // The camera manager's enemy list (+0x1320) is the fight, not the street (the user, 2026-10-06: "in combat should only begin once fight begins"): the enemies in the fight with the hero (WorldEnemy::fighting: GTA's
    // combat AI on him, a ped his hit struck that does not flee, the police while he is wanted) and the peds of the melee move he is in (the synced move's
    // guests, the air melee's). A ped he knocked out stays until its MSM2 reaction ends and GTA's death takes it off World::enemies. The weigh, the sources
    // and the main target see no other ped. [ours]
    CombatCameraOut combatCameraRequest(float dt, const Mat4& moved) {
        if (!g_combatCamera) {
            if (combatCam_->active()) combatCam_->reset();  // switched off in a fight: the follow camera at once
            return {};
        }
        combatFight_.clear();
        {
            const std::vector<int> struck = synced_.active() ? synced_.guests() : air_.meleeGuests();
            for (const WorldEnemy& e : enemies_)
                if (e.fighting || std::find(struck.begin(), struck.end(), e.entity) != struck.end()) combatFight_.push_back(e);
        }
        using namespace msm2::combatcam;
        CombatCameraIn& in = combatIn_;
        in = CombatCameraIn{};
        // [ours] The clock: MSM2's game clock is minutes old at any fight and a built mover's and blender's own clocks are 0; the traversal's starts
        // at 0 with every hand-over, so it is given ten minutes on (within 0.5 s of 0 the blender puts no Ground context on: 0x9d1e80).
        in.dt = dt, in.now = now_ + 600.0, in.frame = frame_;
        in.hero = moved;
        in.heroVelocity = (carry_ + disp_) * (1.0f / dt);
        // The hero's WAMUserStateFlags as the blender's base context reads them (0x9d1e80): kOnGround and kNearGround are the hosted user's own
        // (LocationUpdate, every frame); kPerch and kBeam are the macro bits 19 and 20 HeroMacroState's vf10 0xf1b350 gives the user (the host's user
        // is not handed them). The velocity is the mover's GetVelocity as the user's location pass asks it (vf16's argument here is not read).
        const msm2::wamuser::HeroWAMUser& user = wam_->user();
        in.onGround = msm2::wamuser::HasFlags(user, msm2::wamuser::kOnGround), in.nearGround = msm2::wamuser::HasFlags(user, msm2::wamuser::kNearGround);
        in.perch = (macro() & 0x80000) != 0, in.beam = (macro() & 0x100000) != 0;
        in.moverVelocityY = moverVel(true).y;
        RayHit floor;
        const Vec3 feet = xyz(moved.r[3]);
        in.groundFound = world_->ray(feet + kUp * 0.5f, feet - kUp * 30.0f, floor);
        in.groundY = floor.pos.y;
        in.macro = macro();
        // The hosted moves as the selection's hero state classes: SwingJump, Fall, the web zip, the web strike's line fire, the wall crawl whole.
        in.stateClasses = move_ == Move::SwingJump ? kStateSwingJump : move_ == Move::Fall ? kStateFall : move_ == Move::Zip ? kStateWebZip
                          : move_ == Move::WebStrike ? kStateWebLineFire : move_ == Move::WallCrawl ? kStateWallCrawl : 0u;
        in.timeInState = timeInState();
        combatStickIdle_ = cameraIdleAfter(combatStickIdle_, pad_, dt);
        in.stickIdle = combatStickIdle_;
        in.enemies = &combatFight_;
        return combatCam_->request(in);
    }
    // The combat camera's frame after the follow camera's: followYaw / followPitch: how far the follow camera's mover turned this frame.
    CombatCameraOut combatCameraFrame(float followYaw, float followPitch) {
        if (!g_combatCamera) return {};
        struct Inputs final : CombatMoverInputs {
            Ported* o;
            const std::vector<WorldEnemy>* fight;
            float yaw, pitch;
            void Sources(std::vector<Source>& out) override {
                const Vec3 hero = o->pos_, chest = hero + kUp * 1.0f;
                for (const WorldEnemy& e : *fight) {
                    RayHit hit;
                    const bool blocked = o->world_->ray(chest, e.pos + kUp * 1.0f, hit) && hit.entity != e.entity;
                    out.push_back({e.entity, e.pos, e.rider, !blocked});
                }
                std::stable_sort(out.begin(), out.end(), [&](const Source& a, const Source& b) { return length(a.position - hero) < length(b.position - hero); });
            }
            int MainTarget() override {
                const msm2::wamuser::HeroWAMUser& u = o->wam_->user();
                const int ped = u.moveTargetCount > 0 ? o->wam_->pedOf(u.moveTargets[0]) : 0;
                for (const WorldEnemy& e : *fight)
                    if (e.entity == ped) return ped;
                return 0;
            }
            Vec3 Place(int entity) override {
                for (const WorldEnemy& e : *fight)
                    if (e.entity == entity) return e.pos;
                return o->pos_;
            }
            void Turn(float, float* y, float* p) override { *y = yaw, *p = pitch; }
            float Free(const Vec3& from, const Vec3& offset) override {
                RayHit hit;
                const float reach = length(offset);
                return reach > 0.0f && o->world_->sweep(from, from + offset, 0.2f, hit) ? std::max(0.05f, hit.dist / reach) : 1.0f;
            }
        } inputs;
        inputs.o = this, inputs.fight = &combatFight_, inputs.yaw = followYaw, inputs.pitch = followPitch;
        CombatCameraIn& in = combatIn_;
        in.follow = camera_.node();
        in.follow.m = in.follow.pose = camera_.matrix(), in.follow.fov = camera_.lensFov();
        in.pivotBase = camera_.blender().pos;
        return combatCam_->frame(in, inputs);
    }

    // A melee move's hit effects (hit_effects.h, docs/re/hit-effects.md): the manager's CombatCameraStart arms the lens kick, an impact's camera shake 0xaf6870
    // spawns the camerashake_meleeimpact config of its level (when the baked set has it: gta/plugin/tools/camera_shakes.py), and its HeroMeleeVibrationEvent
    // 0xaf6f70 is counted only: nothing in the exe or the install answers that event (the rumble of a hit is the victim's Conduit sounds, hero_audio.cpp).
    void hitFxOps() {
        for (const HostWam::HitFxOp& op : wam_->takeHitFx()) {
            switch (op.kind) {
                case HostWam::HitFxOp::Kind::Start:
                    if (!hitFx_.loaded())
                        if (const FinisherAnim* f = dynamic_cast<const FinisherAnim*>(&anim_)) hitFx_.setConfig(LoadHitEffectsConfig(f->installArchives()));
                    hitFx_.start(op.move, op.def, op.selector, op.clipClass, op.in, wamHero_.currentOf(op.clipClass), now_);
                    break;
                case HostWam::HitFxOp::Kind::End: hitFx_.end(now_); break;
                case HostWam::HitFxOp::Kind::Vibration: ++meleeVibrations_; break;
                case HostWam::HitFxOp::Kind::Shake: {
                    // 0xaf6870's four statics (configs/camerashake_explosionmedium/camerashake_meleeimpact_{light,medium,heavy,extreme}.config).
                    static constexpr const char* kLevels[] = {"light", "medium", "heavy", "extreme"};
                    const uint64_t asset = msm2::assets::AssetId(std::string("configs/camerashake_explosionmedium/camerashake_meleeimpact_") + kLevels[op.level - 1] + ".config");
                    if (shakes_.has(asset)) shakes_.spawn(asset, false, false);
                    break;
                }
            }
        }
    }
    // The finisher's anim camera (anim_camera.h; MSM2's order: the melee manager's CombatCameraStart at the move start records the driver, this frame's camera
    // blends from the follow camera to the clip's camera and back at the clip's CameraStartBlendOutEvent). Scaled time is the world's: dt is the real frame
    // time here (step() divided GTA's scaled one by the knock-out's scale).
    // The mover's anchor X (0x99ffa0 / 0x99e1e0): the move's synced-anim manager's sync anchor of the hero (0x36a0340, ported: SyncAnchor), as MSM2's cc_anchor
    // equals cc_syncanchor on every recorded update (dev/finisher-feel-3); without a live manager (STAND-IN for 0x99e1e0's unread fallback) the hero's yaw-only matrix.
    Mat4 animCameraAnchor(const Mat4& hero) const {
        Mat4 a;
        if (synced_.managerAnchor(&a, hero)) return a;
        const float yaw = std::atan2(hero.r[2].x, hero.r[2].z);
        const float c = std::cos(yaw), sn = std::sin(yaw);
        return Mat4{{{c, 0, -sn, 0}, {0, 1, 0, 0}, {sn, 0, c, 0}, {hero.r[3].x, hero.r[3].y, hero.r[3].z, 1}}};
    }
    void animCameraFrame(float dt, const Mat4& moved) {
        HostWam::CameraStart cs;
        if (wam_->takeCameraStart(&cs)) startAnimCamera(cs);
        if (!animCam_.active()) return;
        if (move_ != Move::MeleeSynced) animCam_.startBlendOut();
        const Mat4 anchor = animCameraAnchor(moved);
        // The camera system's blends run on real time: the wall clock.
        const auto now = std::chrono::steady_clock::now();
        float real = animCamLast_ ? std::chrono::duration<float>(now - *animCamLast_).count() : 1.0f / 60.0f;
        real = std::clamp(real, 1.0f / 240.0f, 0.1f);
        animCamLast_ = now;
        animCam_.frame(real, rawStepDt_, anchor, moved, cam_, viewFov_);
        cam_ = camRendered_ = animCam_.view();
        viewFov_ = animCam_.fov();
        // The blend back: the follow camera is activated from the anim camera's last view (as for any hand-back from another camera, 0x105f0e0 -> 0x2986790) and the camera system's
        // node blend carries the view to it over BlendToGameplayTime. This frame still shows the anim camera; the next frame's camera_.view() is the start of the blend.
        msm2::camera::CameraNode last;
        float blendTime = 0.0f;
        if (animCam_.takeHandBack(&last, &blendTime)) camera_.activateFrom(last, 0.0f, blendTime, camWorld_);
    }
    void startAnimCamera(const HostWam::CameraStart& cs) {
        if (!cs.force) return;
        try {
            const FinisherAnim& finisher = dynamic_cast<FinisherAnim&>(anim_);
            const msm2::assets::Archives& archives = finisher.installArchives();
            const std::vector<std::string> clips = camClips_.forHeroClips(finisher.currentHeroClipAssets());
            if (clips.empty()) {  // a move without camera clips
                std::fprintf(stderr, "animcam: driver %08x: no camera clips beside the %zu hero clip(s) of the current instance\n", cs.driver, finisher.currentHeroClipAssets().size());
                return;
            }  // the follow camera stays (MSM2's 0x99ef80 answers 0 too)
            std::vector<CameraClipTrack> tracks;
            for (const std::string& path : clips) {
                tracks.push_back(CameraClipTrack::Load(archives, path));
            }
            const Mat4 anchor = animCameraAnchor(xf_);
            animCamLast_.reset();
            // MSM2's 0x99db60 compares each clip's start facing with the follow camera's forward (the orientation struct of the pick is the follow camera's matrix).
            const Vec3 followForward{camFollow_.r[2].x, camFollow_.r[2].y, camFollow_.r[2].z};
            size_t picked = HostAnimCamera::pick(tracks, anchor, followForward);
            animCamHow_ = "own";
            if (!g_forcedCameraClip.empty()) {  // HARNESS ONLY (traversal.h g_forcedCameraClip): the move's clip with this name, when it has one
                for (size_t i = 0; i < clips.size(); ++i) {
                    if (clips[i].find(g_forcedCameraClip) != std::string::npos) {
                        picked = i;
                        animCamHow_ = "forced";
                        break;
                    }
                }
            }
            animCamName_ = clips[picked];
            const size_t slash = animCamName_.find_last_of("\\/");
            if (slash != std::string::npos) animCamName_.erase(0, slash + 1);
            if (animCamName_.size() > 9 && animCamName_.compare(animCamName_.size() - 9, 9, ".animclip") == 0) animCamName_.resize(animCamName_.size() - 9);
            // One line per camera start for the session log: with MSM2's anchor 7 m from the hero (Kill_v13) the host's anchor is what tells which of its inputs differs.
            std::fprintf(stderr, "animcam: driver %08x clips %zu picked %s hero (%.2f %.2f %.2f) anchor (%.2f %.2f %.2f) yaw %.0f; %s\n", cs.driver, tracks.size(), clips[picked].c_str(), xf_.r[3].x, xf_.r[3].y,
                         xf_.r[3].z, anchor.r[3].x, anchor.r[3].y, anchor.r[3].z, std::atan2(anchor.r[2].x, anchor.r[2].z) * 57.29578f, synced_.anchorNote().c_str());
            // The camera clip's own AnimCameraTimeScaleStartEvents start components when the camera clip's clock passes them (finisher_feel.h).
            try {
                feel_->setCameraEvents(ClipTimeScaleEventsOf(tracks[picked].clip->Asset()));
            } catch (const std::exception& e) {
                std::fprintf(stderr, "timescale: camera clip %s: %s\n", clips[picked].c_str(), e.what());
                feel_->setCameraEvents({});
            }
            // vf16's ray (0x2c00950, a sphere sweep from the driver point to the camera node) on the GTA world, the camera preset (see anim_camera.h)
            animCam_.begin(std::move(tracks[picked]), LoadAnimCameraSettings(archives, cs.driver),
                           [this](const msm2::Vec3& from, const msm2::Vec3& to, float radius, float* frac, msm2::Vec3* normal) {
                               coll::Hit h;
                               if (!coll::sweep(*world_, from, to, radius, coll::presetMask(11), h)) return false;
                               *frac = h.fraction;
                               *normal = h.normal;
                               return true;
                           });
        } catch (const std::exception&) {
            animCam_.end();  // a clip the install lacks: the follow camera stays
        }
    }

    // HeroTraversalCameraShaker batch 0xf80ee0 (port/camerashake/traversal_shaker.cpp). The dive flag +0x7c is set
    // where the fall's +0x3a8 goes to 1 (0x12d2e89, 0x12d4e4e) and cleared by the Fall driver OnExit 0x12d2f60
    // when +0x3b9 (pitch limits sent) is set. STAND-IN: that OnExit is not hosted, so the flag follows the fall's
    // +0x3a8; the batch's order against the shake manager's update 0x2987820 is not measured.
    void shakerFrame(float dt, const CameraHero& h) {
        msm2::camerashake::ShakerIn in{};
        in.Now = float(now_);
        in.Dt = dt;
        in.Swing = h.swingState;
        in.Glide = (h.macro & 0x10000000u) != 0;
        in.Traversal = (tun_->trk[0x76f] & 0x20) != 0;
        in.HeroCamera = true;
        in.Velocity = moverVel(false);
        in.Speed = msm2::mover::AverageSpeed(history_, 1, false);  // +0xf0 vf 0xd0(3.0, 1, 0)
        std::memcpy(&in.Dive, &camTun_->swing_cfg.DiveData.ShakeTimeMin, sizeof in.Dive);
        in.HasSwing = true;
        in.SwingVelocity = d().vel;
        if (h.swingState) in.SwingAngle = msm2::Swing_ArcAngles(msm2::Swing_WorldAttachB(d()), xyz(d().actor_xf.r[3]), d().tan_dir, false).arc;
        in.HasGlide = true;
        const uint8_t* glide = reinterpret_cast<const uint8_t*>(&wings_.driver());
        std::memcpy(&in.GlideVelocity, glide + 0x530, 12);
        std::memcpy(&in.GlideForward, glide + 0x548, 12);
        std::memcpy(&in.GlideF5f0, glide + 0x5f0, 4);
        in.HasRumble = true;
        shaker_.Dive = h.fallDive;
        // 0xf815f0: "Swing_Rumble" on the hero's SoundSource (0x2d38870) when the shaker sends it.
        if (msm2::camerashake::Update(shaker_, in, shakerWorld_).RumbleSet) setSoundParameter(0x2491284f, shaker_.RumbleSent);
    }

    // MSM2 removes the camera effects at the start of the frame (roll, then pitch), so the hero update reads the
    // camera without them. Not after placeCamera(): the effects then hold the tuning snapshot's rotation.
    void cameraRemoveEffects() {
        if (!camFx_) return;
        camera_.removeRoll();
        camera_.removePitch();
        camFx_ = false;
        cam_ = camera_.matrix();
    }

    // GTA's control values back to XInput's ranges.
    static RawPad rawPad(const Pad& p) {
        auto stick = [](float v) { return static_cast<int16_t>(std::lround(std::fmax(-1.0f, std::fmin(v, 1.0f)) * 32767.0f)); };
        auto trigger = [](float v) { return static_cast<uint8_t>(std::lround(std::fmax(0.0f, std::fmin(v, 1.0f)) * 255.0f)); };
        return {static_cast<uint16_t>(p.buttons), trigger(p.lt), trigger(p.rt),
                stick(p.lx),                      stick(p.ly),   stick(p.rx),
                stick(p.ry)};
    }

    // The HTM input update 0x113d250 (HostTmInput) writes the stick fields +0x760, +0x79c, +0x7d4, +0x7d8, +0x7e0,
    // the lock mask +0x7c0..+0x7cf and the macro flags +0x7d0. Before it HTM vf12 0x1102720 writes the fields it
    // reads: +0x6e0 the actor matrix (rows right, up, forward +0x700, position +0x710), +0x720 the camera matrix
    // (forward +0x740, from the camera's vf16), +0x7a8 / +0x7b4 the mover's vf16 velocity with / without the platform,
    // so after the last mover job and tracker update.
    void tmInput() {
        st::TransitionManager& t = tm();
        const float camYaw = std::atan2(cam_.r[2].x, cam_.r[2].z);
        camForward_ = {std::sin(camYaw), 0, std::cos(camYaw)};
        st::TmSet<Mat4>(t, 0x6e0, xf_);
        st::TmSet<Mat4>(t, 0x720, cam_);
        t.heroVel = moverVel(false);
        st::TmSet<Vec3>(t, 0x7b4, moverVel(true));
        // vf12 0x11028a7..0x110292a: +0x7ff bit 0 = the hero graph's layer-0 instance resolves, bit 1 = its sync record
        // (+0x3d0) lo < hi, +0x7e8 = the track value there ((hi - lo) * frac + lo; 0 with a negative phase or no
        // instance). Bits 2..7 are 0x1453a70's environment query (0x110295d..0x1102a50), not hosted.
        {
            const msm2::animgraph::Instance* layer0 = anim_.heroGraph().Current(0);
            uint8_t& f7ff = reinterpret_cast<uint8_t*>(&t)[0x7ff];
            float track = 0.0f;
            bool rising = false;
            if (layer0) {
                const msm2::pose::SyncRecord& w = layer0->window;
                if (!(0.0f > w.phase)) track = (w.hi - w.lo) * w.frac + w.lo;
                rising = w.lo < w.hi;
            }
            st::TmSet<float>(t, 0x7e8, track);
            f7ff = static_cast<uint8_t>((f7ff & 0xfc) | (layer0 ? 1 : 0) | (rising ? 2 : 0));
        }
        // HTM vf12 0x1102a83..0x1102d85: the combat words from the actors targeting the hero (TargetData [TM+0x668]
        // +0x140 through 0x36a8a70, at most 32: the fighters_, nearest first). +0x802 bit 0 = CombatTracker state 3, bit
        // 1 = an aim target (0x10481a0 types 8 / 1: none on the host, aim.h), bit 4 = an enemy within 50 m (20 m while
        // the previous frame's bit 3 is set) that is not a rider (no ChaseController 0xae77f60 or RidableRider
        // 0xad98d80); +0x7ec the nearest distance (1e30 without); +0x801 bit 7 any enemy, bit 6 one within 50 m.
        uint8_t* tb = reinterpret_cast<uint8_t*>(&t);
        uint8_t& f802 = tb[0x802];
        uint8_t& f801 = tb[0x801];
        {
            const msm2::sf range = (f802 & 8) ? msm2::sf(20.0f) : msm2::sf(50.0f);
            f802 &= 0xed;
            f801 &= 0x3f;
            msm2::sf nearest = msm2::FloatFromBits(0x7149f2ca);
            f802 = uint8_t((f802 & 0xfe) | (combat_.state == 3 ? 1 : 0));
            const bool aim = false;  // 0x10481a0: no aim target on the host
            f802 = uint8_t((f802 & 0xfd) | (aim ? 2 : 0));
            const Vec3 hero = st::TmGet<Vec3>(t, 0x710);
            const size_t n = fighters_.size() < 32 ? fighters_.size() : 32;
            for (size_t i = 0; i < n; ++i) {
                const WorldEnemy& en = fighters_[i];
                const msm2::sf dy = msm2::sf(en.pos.y) - msm2::sf(hero.y), dx = msm2::sf(en.pos.x) - msm2::sf(hero.x),
                               dz = msm2::sf(en.pos.z) - msm2::sf(hero.z);
                const msm2::sf m = msm2::fmax_sse(msm2::fmax_sse(msm2::fabs_bits(dz), msm2::fabs_bits(dy)),
                                                  msm2::fabs_bits(dx));
                const msm2::sf inv = msm2::sf(1.0f) / m;
                const msm2::sf y = inv * dy, z = inv * dz, x = inv * dx;
                const msm2::sf l = msm2::sqrt_ss((y * y + x * x) + z * z) * m;
                const msm2::sf dist = msm2::sf(0.0f) < m ? l : msm2::sf(0.0f);
                nearest = msm2::fmin_sse(nearest, dist);
                const bool near50 = (f801 & 0x40) || !(dist >= msm2::sf(50.0f)) || (f802 & 2);
                f801 = uint8_t((f801 & 0xbf) | (near50 ? 0xc0 : 0x80));
                if (f802 & 0x10) continue;
                if (dist >= range && !(f802 & 2)) continue;
                if (en.rider) continue;
                f802 |= 0x10;
            }
            st::TmSet<float>(t, 0x7ec, float(nearest));
        }
        // HTM vf12 0x1102dc3: +0x802 bit 3 (airborne, X is trick mode rather than melee) = tracker +0x76f bit 5 (set
        // by the tracker frame after a swing, ground jump or glide) && !bit 4 && !(+0x7d0 bit 14).
        const bool air = (reinterpret_cast<const uint8_t*>(&tracker())[0x76f] & 0x20) && !(f802 & 0x10) &&
                         !((t.f7d0 >> 14) & 1);
        f802 = static_cast<uint8_t>((f802 & 0xf7) | (air ? 8 : 0));
        // 0x1102e44: without an enemy, +0x801 bit 7 = CombatTracker state 2 or 3.
        if (!(f801 & 0x80)) f801 = uint8_t((f801 & 0x7f) | (combat_.state == 2 || combat_.state == 3 ? 0x80 : 0));
        // vf12 0x1102e6a..0x1102ea0: +0x802 bit 2 (TransitionTraversalDodge's gate) = tracker +0x76f bit 5 && the
        // mover not standing (+0x45c, its published mode) && !(+0x7ff bit 2).
        const bool traversal = (reinterpret_cast<const uint8_t*>(&tracker())[0x76f] & 0x20) && moverFull().pubMode != 0 &&
                               !(reinterpret_cast<const uint8_t*>(&t)[0x7ff] & 4);
        f802 = static_cast<uint8_t>((f802 & 0xfb) | (traversal ? 4 : 0));
        crawl_->trackerFrame(*input_, *this, dt_);
        st::FrameClock clk{};
        clk.now = now_;
        clk.frameDt = dt_;
        clk.inputDt = inputDt_;
        clk.frameValue = __builtin_bit_cast(float, frame_);
        input_->update(t, clk, *this);
        stickDir_ = st::TmGet<Vec3>(t, 0x760);
        stickMag_ = t.f7d4;
    }

    // TmInputHost
    msm2::Mat3 camera() override { return {xyz(cam_.r[0]), xyz(cam_.r[1]), xyz(cam_.r[2])}; }
    Vec3 up() override { return kUp; }
    uint32_t macroFlags() override { return macro(); }
    bool macroF82() override { return false; }  // 0 in every recording
    void lockMask(uint32_t out[4]) override { msm2::abilitylock::Mask(lock_, out, 4, now_); }
    void addLock(uint32_t index, uint32_t set, float time) override {
        msm2::abilitylock::Add(lock_, index, set, time, now_);
    }
    bool localF134Clear() override { return false; }  // HeroLocal +0x134 was 1 in every recording
    bool cacheF1c0() override { return false; }      // null in every recording
    bool gate() override { throw std::runtime_error("0x1139300 asked with game setting 0x59 = 1"); }
    bool wingsuitInputTest() override {
        const WingsFrame f = wingsFrame();
        return wings_.inputTest(tm(), f, *this);
    }
    bool abilityBusy(uint32_t) override { return false; }  // no ability manager in the host
    int32_t moverMode() override { return 1; }             // 1 in every recording
    bool inAirTrick() override { return air_.tricking(); }  // HeroStateAirTrick2 (AirDriver::enterTrick .. exitTrick)

    void setActor(Vec3 pos, Vec3 fwd) {
        Vec3 z = normalized(Vec3{fwd.x, 0, fwd.z});
        Vec3 x = cross(kUp, z);
        xf_.r[0] = {x.x, x.y, x.z, 0};
        xf_.r[1] = {0, 1, 0, 0};
        xf_.r[2] = {z.x, z.y, z.z, 0};
        xf_.r[3] = {pos.x, pos.y, pos.z, 1};
    }
    void setActorPos(Vec3 pos) { xf_.r[3] = {pos.x, pos.y, pos.z, 1}; }
    Vec3 actorPos() const { return xyz(xf_.r[3]); }

    // MSM2's hero MoverStandard (movertuning.py), at the hero's position, run by HostMover.
    void moverReset() {
        std::memcpy(mover_, &heroMover_, sizeof mover_);
        hostMover_.world = world_;
        hostMover_.mover = &moverFull();
        hostMover_.liftReset();
        surfaces_.reset();
        carry_ = {};
        hostMover_.surfaces = &surfaces_;
        hostMover_.proc = {};
        hostMover_.place(pos_);
        history_ = {};
    }

    // MSM2's mover frame (msm2host/mover.h) from the mover position to the hero's, then the last facing (+0x680).
    // The crawl runs the mover job in its own frame, with its actor and facing (HostWallCrawl). groundAbove_ is the
    // hero's height above the ground point (+0x440, 9999999 without ground within the 50 m probe), groundValid_ the
    // ground record's found byte (+0x24c).
    // HeroMoverManager's per-frame body-size selection vf15 0x10b9ff0 (from 0x10bc340, after the hero states; every
    // frame in MSM2: dev/hitref-trav2 6375..6402), hosted for the override 0x10bb290 sets (the air reaction's
    // kAirHitReact size) and the frame it is cleared on; the per-state sizes (macro 0x4000's crawl size, the web rush,
    // targeting and the other overrides' callers) stay the host's standing capsule.
    struct BodyWorld final : msm2::mover::BodySelectionWorld {
        Ported& o;
        explicit BodyWorld(Ported& p) : o(p) {}
        bool HasConfig() override { return true; }
        float BodyScale() override { return o.bodyTun_->scale; }
        bool HasMacro() override { return true; }
        bool Macro(uint32_t mask) override { return (o.macro() & mask) != 0; }  // HeroMacroState vf 0x60
        bool HasClass() override { return true; }
        // IsA HeroStateWebRushToMelee 0xb23f8f0: it and HeroStateTraversalStrikeFlight 0xb258580 (data/re/rtti.tsv).
        bool ClassKind3() override {
            const uint32_t c = o.zip_.stateClass();
            return c == 0xb23f8f0 || c == 0xb258580;
        }
        bool HasTargeting() override { return true; }
        uint32_t TargetKind() override { return 0; }  // 0x1097d70: no carried target on the host
        bool ActorHeightOn() override {
            throw std::logic_error("body size: the crawl size (macro 0x4000) is not hosted");
        }
        const msm2::mover::BodySize& SizeConfig(uint32_t mode) override { return o.bodyTun_->size(mode); }
        void ApplySize(const msm2::mover::BodySize& size, float scale) override {  // vf16(size, scale, 0, 1)
            msm2::mover::SetBodySize(o.hostMover_.lifts, o.moverBody_, o.moverFull(), size, scale, nullptr);
        }
    };
    void bodySizeFrame() {
        if (heroLifts_.bodyOverride || bodyOverrideLast_) {
            BodyWorld w(*this);
            msm2::mover::SelectHeroBodySize(heroLifts_, hostMover_.lifts, bodyOverride_, w);
        }
        bodyOverrideLast_ = heroLifts_.bodyOverride != 0;
    }

    // [ours] stairs.h kStairSlope: on a staircase the run graph's slope variable (0xe656b7c, the mover's move slope in degrees: GTA's stair slope is
    // 34 degrees, 42 in the variable at the stair's foot) is held to +-kStairSlope. The graph's instance duration falls with it, 2.1 s flat to
    // 0.034 s from 30 degrees on (the instance's phase then runs 0.745 of a cycle a frame at its clock's cap of 1.5), and the hero's legs strobe
    // at 60 Hz. MSM2's own maps never have a run-able slope that steep. The baked clips carry no slope pose (the bake's grids are X and Lean).
    void stairSlopeVar() {
        if (!g_stairsPhase || !stairs_.onStairs() || move_ != Move::Ground) return;
        msm2::animgraph::Graph& g = anim_.heroGraph();
        g.SetVar(kSlopeVar, std::clamp(g.Var(kSlopeVar), -StairSmoother::kStairSlope, StairSmoother::kStairSlope));
    }
    static constexpr uint32_t kSlopeVar = 0xe656b7c;  // run.cpp / run_proc.cpp: the move's slope in degrees

    void moverFrame() {
        bodySizeFrame();
        msm2::mover::MoverStandard& m = moverFull();
        hostMover_.posed = onGround_ && move_ != Move::Ground;
        if (move_ == Move::WallCrawl) {
            carry_ = {};
        } else {
            surfaces_.frame(*world_, m.position, moverDt_);
            hostMover_.actor = xf_;
            const StairsScope onStairs(*world_);  // [ours] the mover climbs GTA's stair slopes, not every tread
            hostMover_.step(moverDt_);
            carry_ = m.groundOffset + m.groundLift;
            if (move_ != Move::Ground) std::memcpy(mover_ + 0x680, &forward_, 12);
        }
        // HeroMoverManager's frame update 0x350abc0 pushes the history after the mover job; HostMover queues a move
        // every frame (+0x2b8).
        msm2::mover::Push(history_, m.position, true, m.actorDelta, m.pub178, m.velocity, moverDt_);
        groundAbove_ = m.heightGround;
        groundValid_ = m.ground.found;
    }
    Vec3 moverVel(bool excludePlatform) {
        // A scripted Swing/WallRun enters before a mover job exists. Its recorded entry velocity stays exact
        // through the first state frame; encoding it as position-prev at LS coordinates would round it away.
        return seedVelocity_ ? *seedVelocity_ : st::MoverVelocity(smover(), excludePlatform);
    }

    // HeroTraversalTracker update 0xf2f120, run after the mover with the mover's dt. The HTM fields are last frame's
    // tmInput's: MSM2 runs it late in the frame, after the states and the mover job.
    void restoreSwingTracker(const SwingTrackerStart& start) {
        // f359b0/f37100/f33910: momentum history, selected numeric parameter blocks, exertion and tracker flags.
        // Each reflected block keeps its native first8B pointer/type header from Tuning; raw game addresses never move.
        static constexpr std::pair<size_t, size_t> ranges[] = {
            {0x334, 0x3c}, {0x378, 0x20}, {0x398, 8}, {0x400, 0x10}, {0x488, 0x20}, {0x4b0, 0x38},
            {0x4f0, 0x58}, {0x550, 0x24}, {0x570, 8}, {0x710, 0x28}, {0x738, 4}, {0x76c, 8}};
        for (const auto& [offset, size] : ranges)
            std::memcpy(tun_->trk + offset, start.bytes.data() + offset, size);
    }

    void trackerFrame() {
        const msm2::tracker::UpdateIn in = trackerUpdateIn(moverDt_);
        const answers::TrackerUpdate a = answers::trackerUpdate(in, tun_->trk, mover_);
        answers::put(answers::Kind::TrackerUpdate, &a, sizeof a);
        msm2::tracker::Update(tun_->trk, trackerUpdateHost_, in);
    }

    msm2::tracker::UpdateIn trackerUpdateIn(float dt) {
        msm2::tracker::UpdateIn in{};
        in.dt = dt;
        in.momentum.config = tun_->cfg;
        for (int i = 0; i < 4; i++) in.momentum.decay[i] = tun_->decay[i].data();
        in.momentum.stages = tun_->stages.data();
        in.fall = airTun_->fallSpeed;
        auto setup = [&](int i) { return msm2::tracker::SwingSetup{tun_->setups[i].bytes, tun_->setups[i].drag.data()}; };
        in.low = setup(0);
        in.high = setup(1);
        in.fixed = setup(2);
        in.dataOverride = false;
        in.trackerSetup = {};
        in.moverVel = moverVel(false);
        in.moverVelNoPlatform = moverVel(true);
        in.mover716 = moverMode716();
        in.moverHeight = moverFull().heightC;  // 0xf37100 tests mover +0x448 < 8, not the ground height +0x440
        const st::TransitionManager& t = tm();
        const uint8_t* tb = reinterpret_cast<const uint8_t*>(&t);
        in.tmFixedSetup = (tb[0x7ff] >> 2) & 1;
        in.tmNoSpeedMomentum = (t.f7d0 >> 12) & 1;
        in.tm7a8 = t.heroVel;
        in.tm7d4 = t.f7d4;
        in.tm760 = st::TmGet<Vec3>(t, 0x760);
        in.tm740 = st::TmGet<Vec3>(t, 0x740);
        in.tm802b5 = (tb[0x802] >> 5) & 1;
        in.tmAe0 = st::TmGet<uint32_t>(t, 0xae0) != 0;
        return in;
    }

    uint8_t moverMode716() const { return mover_[0x716]; }

    // MSM2's late hunter update 0xf41830 of the frame before (as trackerFrame): it runs before this row's input
    // update, so its stick is that frame's.
    void hunterFrame(float dt) {
        HunterFrame f{};
        f.hero = xf_;
        f.camera = cam_;
        f.hasCamera = true;
        const msm2::stick::Args a{true, 0.0f, 0.03f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0};
        float angle;
        f.stick = input_->stickWorld(a, &f.stickMag, &angle, *this);
        f.moverVel = moverVel(true);
        f.transitionDisabled = tm().f7c0 < 0;
        f.setting5b = tun_->assist;
        f.params = reinterpret_cast<const msm2::attach::SwingPointParameters*>(tun_->trk + 0x418);
        f.lenTweak = trk().momentum.LineLengthTweak;
        f.angTweak = trk().momentum.LineAngleTweak;
        f.stickAssist = msm2::tracker::StickAssistOn(tracker(), false);
        f.dropoff = &dropoff_;
        f.floorA = groundValid_;
        std::memcpy(&f.floorAY, mover_ + 0x1b8, 4);
        const msm2::camera::FollowCameraMover& mv = camera_.mover();
        f.camTurnActive = mv.stick_x;
        f.camTurnRate = mv.turn_vx;
        f.dive = move_ == Move::Fall && air_.image()[0x3a8] != 0;
        hunter_.frame(dt, f, *world_);
        answers::put(answers::Kind::HunterInput,
                     reinterpret_cast<const uint8_t*>(&hunter_.state()) + answers::kHunterInputOffset,
                     answers::kHunterInputSize);
    }

    // ---- airborne (states Jump / Fall / SwingJump: ported OnEnter, CheckTransitions, Motion and Update)

    AirFrame airFrame() {
        float angle;
        return {now_,     dt_,       inputDt_, xf_,
                vel_,     cam_,      camForward_,
                stickDir_, stickMag_, input_->stickPolar(&angle),
                input_->value(kActSwing), input_->down(kActJump, true), mover_, trkF(0x154),
                &tracker(), &trackerHost_, &momentumCfg(),
                zip_.speedStacks(), st::TmGet<uint32_t>(tm(), 0xae0) != 0, &lock_, input_.get(), world_,
                &camera_.blender(), tun_->cfg, &zip_.stickLock(), &surfaces_, &camTarget_,
                &stateLines_, &aim_, this, &dodge_, &zip_.manager(), frame_, &hostMover_.lifts, aimMgr_.type(),
                &hunter_, this, camera_.managerBytes(), cfgF(0xec8)};
    }

    void airFrame(float dt) {
        const bool diving = air_.diving(), tricking = air_.tricking(), fall = air_.fall(), airFire = air_.airFire();
        const AirDriver::Dodge dodge = air_.dodge();
        AirDriver::Result r = air_.check(airFrame(), *this);
        if (!airFire && air_.airFire()) {  // HeroStateAirFire is a HeroStateJump (jump type 0x31), requested from a Jump or Fall
            move_ = Move::Jump;
            stateChange(ZipState::Jump);
        }
        if (air_.dodge() != AirDriver::Dodge::None && air_.dodge() != dodge) {
            move_ = Move::Jump;
            stateChange(dodgeZipState());
        }
        if (!diving && air_.diving()) stateChange(ZipState::AirDive);
        // HeroStateAirTrick2 is a HeroStateJump, the only class test the zip manager makes for it.
        if (!tricking && air_.tricking()) stateChange(ZipState::Jump);
        if ((diving && !air_.diving()) || (tricking && !air_.tricking() && air_.fall()) ||
            (!diving && !tricking && !fall && air_.fall())) {
            move_ = Move::Fall;
            stateChange(ZipState::Fall);
        }
        if (r == AirDriver::Result::Land) {
            nativeLanding(air_.landing());
            return;
        }
        if (r == AirDriver::Result::Swing) {
            swingMotion(dt);
            return;
        }
        if (r == AirDriver::Result::Zip) {
            zipEnter();
            return;
        }
        if (r == AirDriver::Result::Glide) {
            glideEnter();
            return;
        }
        if (r == AirDriver::Result::PointLaunch) {
            launchEnter();
            return;
        }
        if (r == AirDriver::Result::LedgeCrest) {
            ledgeCrestEnter();
            return;
        }
        if (r == AirDriver::Result::WallRun) {
            wallRunEnter(false);
            return;
        }
        if (r == AirDriver::Result::WallCrawl) {
            crawl_->enterRequested(crawlFrameIn(), crawlHost_);
            crawlEntered();
            return;
        }
        if (r == AirDriver::Result::Perch) {
            beam_.requestedEntry(beamFrameIn(), beamHost_);
            perchEntered();
            return;
        }
        if (r == AirDriver::Result::SwingKick) {
            kickEnter();
            return;
        }
        if (r == AirDriver::Result::MeleeSynced) {
            syncedEnter();
            return;
        }
        if (r == AirDriver::Result::WebStrike) {
            if (std::exchange(airWebWhipReq_, false)) webWhipEnter();
            else webStrikeEnter();
            return;
        }
        if (r == AirDriver::Result::MeleeExit) {
            meleeNext();
            return;
        }
        if (r == AirDriver::Result::SprintMount) {
            sprintMountEnter();
            return;
        }
        if (r == AirDriver::Result::LedgeGrab) {
            ledgeGrabEnter();
            return;
        }
        if (r == AirDriver::Result::DodgeToWall) {
            dodgeWallEnter();
            return;
        }
        if (r == AirDriver::Result::WallFlop) {
            wallFlopEnter();
            return;
        }
        airMotion();
    }

    ZipState dodgeZipState() const {
        switch (air_.dodge()) {
            case AirDriver::Dodge::Traversal: return ZipState::TraversalDodge;
            case AirDriver::Dodge::Air: return ZipState::AirDodge;
            case AirDriver::Dodge::Jump: return ZipState::JumpDodge;
            case AirDriver::Dodge::None: break;
        }
        throw std::logic_error("no dodge state");
    }

    // TM +0xe0 TransitionJump from a state outside the air driver (state classes neither HeroStateJumpBase nor
    // HeroStateDodgeToWall); the request waits in dodgeReq_ for the state's OnExit.
    bool dodgeJump(float window, const Vec3* dir, uint8_t kind, uint32_t flags) {
        dodgeReq_ = dodge_.transitionJump(dodgeFrameIn(false, false), window, dir, kind, flags, nullptr, -1.0f, -1);
        return dodgeReq_.has_value();
    }
    HostDodge::Frame dodgeFrameIn(bool jumpBase, bool dodgeToWall) {
        const AirFrame f = airFrame();
        return dodgeFrame(f, tm(), jumpBase, dodgeToWall, tun_->heroGravity, airTun_->stickMin);
    }
    // The requested dodge state after the requesting state's OnExit, and its first motion.
    void dodgeEnter() {
        air_.enterDodge(*dodgeReq_, airFrame());
        dodgeReq_.reset();
        move_ = Move::Jump;
        afterZip_ = false;
        stateChange(dodgeZipState());
        airMotion();
    }

    // The state the last TransitionLedgeGrab requested.
    void ledgeGrabEnter() {
        switch (grabExit_) {
            case GrabExit::ScaledLedge: scaledLedgeEnter(ledgeGrab_->request(), ledgeGrab_->jump()); return;
            case GrabExit::Mount: sprintMountEnter(); return;
            case GrabExit::WallRun: wallRunEnter(true); return;
        }
        throw std::logic_error("ledge grab exit");
    }

    void airMotion() {
        animAdvance();
        AirDriver::Motion m = air_.motion(airFrame(), *this);
        disp_ = m.disp;
        moverFull().facingRates = m.rates;
        moverFacing(m.facing, m.turn);
        setActor(pos_, forward_);
        // HeroStateMeleeAir with a target: the melee manager's hits of this frame go to the peds, and to the state's own handler.
        if (air_.windup()) {
            const std::vector<WamHit> due = air_.meleeHitsDue(dt_);
            for (const WamHit& h : due) air_.meleeHit(airFrame(), h.ped);
            pedHits(due);
            for (const WamHit& h : wam_->hits()) air_.meleeHit(airFrame(), h.ped);
            sendHits();
        }
    }

    // AirHooks
    MeleeGuests* meleeGuests() override { return guests_; }
    AirCombatHost* airCombat() override { return airCombat_.get(); }
    bool hunterPoint() override { return hunter_.attachPoint(actorPos(), &point_); }
    bool grounded() override { return air_.vy() <= 0 && groundAbove_ < 0.3f; }
    float groundHeight() override { return groundAbove_; }
    bool dodgeToWall() override { return transitionDodgeToWall(); }
    GraspResult dodgeWallGrasp() override {
        crawlNext_ = CrawlNext::None;
        if (!crawl_->dodgeGrasp(crawlFrameIn(), crawlHost_, dodge_.config().wallGraspMaxAngle)) return GraspResult::None;
        const CrawlNext next = crawlNext_;
        crawlNext_ = CrawlNext::None;
        switch (next) {
            case CrawlNext::None: return GraspResult::Grasp;
            case CrawlNext::WallRunStart: return GraspResult::WallRun;
            default: break;
        }
        throw std::logic_error("dodge wall grasp exit " + std::to_string(int(next)));
    }
    void dodgeWallArm(const st::DodgeWallConfig& c) override { zip_.dodgeWallArm(c); }
    void dodgeWallClear() override { zip_.dodgeWallClear(); }
    std::optional<DodgeStateRequest> airRoll(float window, uint32_t flags) override {
        const HostDodge::RollResult r = dodge_.roll(dodgeFrameIn(true, false), window, nullptr, flags, rollHost_);
        if (r.wall || r.roll) throw std::logic_error("air hit react: a ground roll from TM +0xc8 in the air");
        return r.dodge;
    }
    bool wallFlop(uint32_t handle, float c6) override {
        struct Env final : st::WallFlopEnv {
            // GTA's walls are no entities; the reaction's attacker id has no handle.
            uint64_t Handle(uint32_t id) override {
                if (id != 0) throw std::logic_error("wall flop: an entity handle on the host");
                return 0;
            }
            bool Request(const st::WallFlopRequest& r) override {
                req = r;
                return true;
            }
            std::optional<st::WallFlopRequest> req;
        } env;
        if (!st::TransitionWallFlop(tm(), *reinterpret_cast<const msm2::mover::MoverStandard*>(mover_), handle, c6, 0, env)) return false;
        wallFlopReq_ = env.req;
        return true;
    }
    const st::HeroReactConfig& reactConfig() override { return hitTun_->react; }
    void bodySize(uint32_t mode) override {
        heroLifts_.bodyOverride = 1;
        bodyOverride_ = bodyTun_->size(mode);
    }
    void bodySizeClear() override { heroLifts_.bodyOverride = 0; }
    // TM +0x3e0 TransitionWebZip 0x111b670(flags, type): its point launch +0x400 (webZipLaunch), then the web-zip
    // branch (HostZip::request: the input gate, HTM +0x7c0 bit 28, the zip).
    WebZipResult webZip(uint32_t flags, uint32_t type) override {
        if (webZipLaunch(flags)) return WebZipResult::PointLaunch;
        return zipStart(flags, type) ? WebZipResult::Zip : WebZipResult::None;
    }
    bool wingsuitGlide(uint32_t flags, const float* arg, uint32_t anim) override {
        const WingsFrame f = wingsFrame();
        return wings_.start(tm(), flags, arg, anim, f, *this);
    }
    bool pointLaunch(uint32_t flags) override { return launchStart(flags, 0); }
    bool wallRun(uint32_t flags) override { return wallRun_->request(flags, nullptr, 0, 0.0f, wallRunFrameIn(), wallRunHost_); }
    bool wallCrawl(const Vec3& vel) override {
        WallCrawlFrame f = crawlFrameIn();
        f.moverVel = vel;
        return crawl_->airEntry(f, crawlHost_);
    }
    // TransitionWallGrasp over HostWallCrawl; its wall run and ledge grab come back through crawlHost_.
    GraspResult wallGrasp(float a) override {
        crawlNext_ = CrawlNext::None;
        if (!crawl_->airGrasp(crawlFrameIn(), crawlHost_, a, false, -0.9f, 0)) return GraspResult::None;
        const CrawlNext next = crawlNext_;
        crawlNext_ = CrawlNext::None;
        switch (next) {
            case CrawlNext::None: return GraspResult::Grasp;
            case CrawlNext::WallRunStart: return GraspResult::WallRun;
            case CrawlNext::LedgeGrab: return GraspResult::LedgeGrab;
            // The grasp's first crawl step took a fall (crawlHost_ fall): the hero stays in his air state.
            case CrawlNext::Fall: return GraspResult::None;
            default: break;
        }
        throw std::logic_error("wall grasp exit " + std::to_string(int(next)));
    }
    bool freeRun(const Vec3& fwd, bool apex) override {
        return mount_.transitionFreeRun(false, &fwd, 0.785398f, true, apex);
    }
    bool perch(bool force) override { return beam_.perchRequest(beamFrameIn(), zip_.nearPerchTarget(), force, beamHost_); }
    void cameraSettle(const msm2::camera::CameraSettleDesc& d) override { camera_.settleSlot(0, d, now_); }
    // TransitionLedgeGrab over the perch hunter ([cache+0x270]); the mount it calls for ledges at hand height is
    // HostMount's, whose SprintMount request then wins; TransitionWallRunLedge is HostWallRun's.
    bool ledgeGrab(uint32_t flags) override {
        struct Exits final : LedgeMount, LedgeWallRun {
            Ported& o;
            GrabExit exit = GrabExit::ScaledLedge;
            explicit Exits(Ported& o) : o(o) {}
            bool mount(const st::LedgeMountData& d) override {
                if (!o.mount_.mount(d)) return false;
                exit = GrabExit::Mount;
                return true;
            }
            bool wallRunLedge(const msm2::ledge::Entry& e, float radius, float height, bool b4) override {
                if (!o.wallRun_->requestLedge(e, radius, height, b4, o.wallRunFrameIn(), o.wallRunHost_)) return false;
                exit = GrabExit::WallRun;
                return true;
            }
        } exits{*this};
        if (!ledgeGrab_->transition(flags, {&tm(), mover_, &perch_.hunter(), input_.get(), world_}, exits, exits))
            return false;
        grabExit_ = exits.exit;
        return true;
    }
    // HTM +0x170 0x1108b50 (TM +0x7c0 bit 3 gates; TM +0xb60 / +0xb74 = the frame), the WAM attack query and HTM
    // +0x168 0x1108c30 on its move.
    bool meleeAttack() override {
        struct Env final : st::MeleeAttackEnv {
            Ported& o;
            explicit Env(Ported& p) : o(p) {}
            bool Busy() override { return false; }  // 0xf1f570([cache+0x2d8]): no such component on the host hero
            bool Query(st::WamAttack& q) override { return o.wam_->query(q); }
            bool Move(const st::WamAttack& q) override { return o.wam_->move(q.move) != nullptr; }
            bool Melee(const st::WamAttack& q) override { return o.meleeTransition(q); }
        } env(*this);
        uint32_t b60 = st::TmGet<uint32_t>(tm(), 0xb60), b74 = st::TmGet<uint32_t>(tm(), 0xb74);
        const bool r = st::TmMeleeAttack(st::TmGet<uint32_t>(tm(), 0x7c0), uint32_t(frame_), b60, b74, env);
        st::TmSet<uint32_t>(tm(), 0xb60, b60);
        st::TmSet<uint32_t>(tm(), 0xb74, b74);
        return r;
    }
    // HTM +0x168 0x1108c30 on a WAM attack buffer: the request of the state the move's HeroStateType names; the host has
    // HeroStateMeleeAir, the swing kick's HeroStateMeleeTweakSync and HeroStateMeleeSynced, the other states throw.
    bool meleeTransition(const st::WamAttack& q) override {
        struct Env final : st::MeleeTransitionEnv, st::CombatLocationCalls {
            Ported& o;
            explicit Env(Ported& p) : o(p) {}
            st::WamMove* Move(const st::WamAttack& a) override { return reinterpret_cast<st::WamMove*>(o.wam_->move(a.move)); }
            bool Busy() override { return false; }  // 0xf1f570([cache+0x2d8])
            float MoverF6dc() override { return o.moverFull().contactTime; }
            void SetUserF128(uint32_t v) override {
                std::memcpy(reinterpret_cast<uint8_t*>(&o.wam_->user()) + 0x128, &v, 4);
            }
            bool TargetActor(uint32_t t) override { return o.wam_->actorOf(t) != 0; }
            bool WamTarget(uint32_t t) override { return o.wam_->wamTargetOf(o.wam_->actorOf(t)) != nullptr; }
            bool WamTargetFlag(uint32_t t) override {  // 0xfdde50: +0x108 | +0x10c bit 26
                const uint8_t* wt = o.wam_->wamTargetOf(o.wam_->actorOf(t));
                uint32_t a, b;
                std::memcpy(&a, wt + 0x108, 4);
                std::memcpy(&b, wt + 0x10c, 4);
                return ((a | b) >> 26) & 1;
            }
            // 0xfddcd0(component, hero, move): the WAMTarget's sub-location for the move; the peds have none.
            bool WamTargetSub(uint32_t, uint32_t, uint32_t*) override { return false; }
            uint32_t StateTypeHash(const st::WamMove& m) override { return o.wam_->stateType(handleOf(m)); }
            const st::MeleeAirStateType* AirStateType(const st::WamMove& m) override {
                return o.wam_->airStateType(handleOf(m));
            }
            bool ActionF1f2(const st::WamMove& m) override {
                return reinterpret_cast<const msm2::wam::WamMove&>(m).def[0x1f2] != 0;
            }
            // HeroInterestData (0xb1f1c10) +0x4c bit 0 of the target: a ped has no such component.
            bool TargetInterest(uint32_t) override { return false; }
            // 0xfb55c0(actor): WAMTargetOnGround's answer, else the mover, else the WAMTarget kOnGround bit.
            uint8_t TargetOnGround(uint32_t t) override {
                const uint8_t* wt = o.wam_->wamTargetOf(o.wam_->actorOf(t));
                uint32_t f;
                std::memcpy(&f, wt + 0x108, 4);
                return uint8_t((f >> 13) & 1);
            }
            uint32_t Stance() override { return st::CombatLocation(*this); }  // 0xfb9650([cache+0x1f0])
            const st::AirMotionMover& Mover() override { return *reinterpret_cast<const st::AirMotionMover*>(o.mover_); }
            const float* KeepConfig() override { return kMeleeKeepConfig; }
            bool HasThrow() override { return false; }  // [cache+0x1c0]: no held-bot component on the host hero
            bool HeldBot(uint64_t*) override { throw std::logic_error("melee: a held bot"); }
            bool RequestThrowHeldBot(const st::ThrowHeldBotData&) override { return unhosted("HeroStateThrowHeldBot"); }
            bool RequestGroundPound(const st::GroundPoundData&) override { return unhosted("HeroStateJumpGroundPound"); }
            bool RequestGroundPoundLand(const st::GroundPoundLandData&) override {
                return unhosted("HeroStateJumpGroundPoundLand");
            }
            bool RequestSyncedToPerch(const st::MeleeData&) override { return unhosted("HeroStateMeleeSyncedToPerch"); }
            bool RequestSynced(const st::MeleeData& d) override {
                o.meleeReq_ = {};
                o.meleeReq_.synced = true;
                o.meleeReq_.data = d;
                o.meleeReq_.move = d.move;
                return true;
            }
            bool RequestTweakSync(const st::MeleeData& d) override {
                o.meleeReq_ = {};
                o.meleeReq_.data = d;
                o.meleeReq_.move = d.move;
                return true;
            }
            bool RequestIronWhiplash(const st::MeleeData&) override { return unhosted("HeroStateMeleeIronWhiplash"); }
            bool RequestUnsynced(const st::MeleeData&) override { return unhosted("HeroStateMeleeUnsynced"); }
            bool RequestIntoCollision(const st::MeleeIntoCollisionData& d) override {  // on HostMeleeSynced, as RequestSynced
                o.meleeReq_ = {};
                o.meleeReq_.synced = o.meleeReq_.intoCollision = true;
                o.meleeReq_.intoData = d;
                o.meleeReq_.data = d.melee;
                o.meleeReq_.move = d.melee.move;
                return true;
            }
            bool RequestMeleeAir(const st::MeleeAirData& d) override {
                o.meleeReq_ = {};
                o.meleeReq_.air = true;
                o.meleeReq_.airData = d;
                o.meleeReq_.move = d.move;
                return true;
            }
            bool VaultIntro(const st::WamAttack&) override { return unhosted("HeroStateMeleeVaultIntro"); }
            bool Pivot(const st::WamAttack&) override { return unhosted("HeroStateMeleeParkourPivot"); }
            bool WebLineFire(const st::WamAttack&) override { return unhosted("HeroStateWebLineFire"); }
            bool WebStrikeIntro(const st::WamAttack& q) override {  // +0x198 0x110a0c0: only the line fire's move
                if (o.move_ != Move::WebStrike) return unhosted("HeroStateWebRushToMelee outside HeroStateWebLineFire");
                return o.webStrike_.rushTransition(q);
            }
            bool SymbioteStrike(const st::WamAttack&) override { return unhosted("HeroStateSymbioteStrike"); }
            bool JumpMelee(const st::WamAttack&) override { return unhosted("HeroStateJumpMelee"); }
            // CombatLocationCalls (0xfb9650).
            bool Macro(uint32_t mask) override { return (o.macro() & mask) != 0; }
            const uint8_t* BeamIdle() override { throw std::logic_error("melee: the combat location's BeamIdle lookup"); }
            bool WallGrasp() override {
                return o.move_ == Move::WallCrawl && o.crawl_->state() == HostWallCrawl::State::Grasp;
            }
            uint32_t handleOf(const st::WamMove& m) { return reinterpret_cast<const msm2::wam::WamMove&>(m).handle; }
            [[noreturn]] static bool unhosted(const char* what) {
                throw std::logic_error(std::string("melee: TM +0x168 requested ") + what + ", which the host does not have");
            }
        } env(*this);
        const st::MeleeTm mt{st::TmGet<uint32_t>(tm(), 0x7c0), st::TmGet<uint32_t>(tm(), 0x7c4),
                             st::TmGet<uint32_t>(tm(), 0x7c8), st::TmGet<Vec3>(tm(), 0x700),
                             st::TmGet<Vec3>(tm(), 0x760),     st::TmGet<float>(tm(), 0x7d4),
                             {st::TmGet<uint32_t>(tm(), 0x784), st::TmGet<uint32_t>(tm(), 0x788),
                              st::TmGet<uint32_t>(tm(), 0x78c)}};
        uint32_t b60 = st::TmGet<uint32_t>(tm(), 0xb60);
        const bool r = st::TransitionMelee(&q, mt, uint32_t(frame_), b60, kMeleeGlobals, env);
        st::TmSet<uint32_t>(tm(), 0xb60, b60);
        return r;
    }
    const MeleeRequest& meleeRequest() override { return meleeReq_; }
    HostWam& wam() override { return *wam_; }
    bool meleeWindow(bool ground, const KickCheckFrame& f, const st::TransitionWindow& w, uint32_t mask,
                     const st::AnimTransitionRequest& q) override {
        kickNext_ = KickNext::None;
        return ground ? MeleeGroundWindow(f, kickHost_, w, mask, &q) : MeleeAirWindow(f, kickHost_, w, mask, &q);
    }
    bool meleeIdle() override {
        kickNext_ = KickNext::None;
        return kickHost_.idle({false, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f,
                               false});
    }
    bool meleeGroundJump() override {
        kickNext_ = KickNext::None;
        return kickHost_.groundJump(0, 4, 0.2f);
    }
    uint32_t meleeExitClass() override {
        return kickNext_ == KickNext::Swing ? st::kClassSwingLocal : kickNext_ == KickNext::Zip ? st::kClassWebZipLocal : 0;
    }
    AirHooks::Crest ledgeCrest() override {
        switch (crest(false)) {
            case HostZip::Crest::None: return AirHooks::Crest::None;
            case HostZip::Crest::LedgeCrest: return AirHooks::Crest::LedgeCrest;
            case HostZip::Crest::PointLaunch: return AirHooks::Crest::PointLaunch;
            case HostZip::Crest::Sling: return AirHooks::Crest::Sling;
        }
        throw std::logic_error("vf129 result");
    }

    // TransitionSwing accepted: HeroStateSwing transition data (0x13296d0 + 0x132c1a0, world attach: entity-local
    // = world), then the driver's and the processor's OnEnter (enterSwing; a seeded start enters there with recorded
    // data). From the glide's CheckTransitions the OnEnter waits for the glide's OnExit.
    void startSwing(const st::SwingStartData& start) override {
        if (glideNext_ == GlideNext::Swing) {
            glideSwing_ = start;
            return;
        }
        st::SwingEnterData data;
        std::memcpy(&data, tun_->data, sizeof data);
        std::memset(data.target, 0, sizeof data.target);
        data.localP = point_.point;
        data.localA = point_.pivot;
        data.start = start;
        enterSwing(data);
        hunter_.commit();
    }

    void enterSwing(const st::SwingEnterData& data) {
        s().enterTime = now_;
        camTarget_.stateChange();
        st::SwingProcActivate(p(), p().cache, p().phaseActorHandle, animIn(), anim_.selection());
        st::SwingOnEnter(s(), data, *this);
        p().enterTime = now_;
        st::SwingProcEnterObjects o{&xf_, mover_, tun_->trk730, tun_->g632[0], tun_->g632[1], counters_,
                                    tun_->animVars, false};
        st::SwingProcOnEnter(p(), data, o, *this);
        air_.stateChanged(now_);
        move_ = Move::Swing;
        afterZip_ = false;
        stateChange(ZipState::Swing);
    }

    // ---- swing

    void swingFrame(float dt) {
        jumpReq_ = nullptr;
        landReq_ = false;
        launchReq_ = false;
        wallRunReq_ = false;
        swingGraspReq_ = false;
        if (st::SwingCheckTransitions(s(), tm(), *this)) {
            exitSwing();
            return;
        }
        swingMotion(dt);
    }

    void swingMotion(float dt) {
        animAdvance();
        msm2::SwingMotionEnv e{swingEnv(), now_, false};
        action_ = {};
        actions_ = 0;
        msm2::Swing_UpdateMotion(d(), e, *this, dt);
        if (actions_ != 1) throw std::runtime_error("UpdateMotion posted no action message");
        disp_ = action_.disp;
        vel_ = disp_ * (1.0f / dt);
        forward_ = normalized(Vec3{action_.facing.x, 0, action_.facing.z});
        an::SwingAnimUpdate(p(), dt, animIn(), anim_.graph(), swingEngine_);
        st::SwingUpdate(s(), now_, dt, *this);
    }

    // Actor clock: unit scale, zero base and offset, so actor time = game time = now_.
    an::SwingAnimIn animIn() {
        an::SwingAnimIn in{};
        in.actorXf = &xf_;
        in.clock = {1.0f, {}, 0.0, 0.0};
        in.gameTime = in.gameTime2 = now_;
        in.graphA0 = CharacterByte(0xa0);
        in.graphA8 = CharacterByte(0xa8);
        in.webObj = true;
        in.phaseActor = true;
        in.leanDirect = tun_->g81d8[0];
        std::memcpy(&in.leanPow, tun_->g81d8 + 4, 4);
        std::memcpy(&in.leanRampA, tun_->g81d8 + 8, 4);
        return in;
    }

    void exitSwing() {
        swingOnExits();
        if (dodgeReq_) {
            dodgeEnter();
            return;
        }
        exitSwingNext();
    }
    // The swing's driver and processor OnExits.
    void swingOnExits() {
        st::SwingExitObjects o{&cacheD0_, &obj258_, &perch_.targeting(), reinterpret_cast<st::TraversalTrackerExit*>(tun_->trk),
                               camera_.managerBytes(), &tm(), false, false, false};
        st::SwingDriverOnExit(s(), o, *this);
        st::SwingProcExitObjects po{mover_, false, true, false, false};
        st::SwingProcOnExit(p(), 0, po, *this);
    }
    void exitSwingNext() {
        if (glideStart_) {
            glideEnter();
            return;
        }
        if (launchReq_) {
            launchReq_ = false;
            launchEnter();
            return;
        }
        if (crestReq_) {
            ledgeCrestEnter();
            return;
        }
        if (wallRunReq_) {
            wallRunEnter(false);
            return;
        }
        if (swingGraspReq_) {
            crawl_->enterRequested(crawlFrameIn(), crawlHost_);
            crawlEntered();
            return;
        }
        if (zip_.requested()) {
            zipEnter();
            return;
        }
        if (landReq_) {
            groundEnter();
            return;
        }
        if (!jumpReq_) throw std::runtime_error("swing left for a state the host does not run");
        move_ = s().releaseAuto ? Move::SwingJump : Move::SwingRelease;
        stateChange(ZipState::SwingJump);
        air_.enterSwingJump(*jumpReq_, airFrame());
        airMotion();
    }

    // ---- web zip (HostZip: TM_TransitionWebZip, HeroStateWebZip, the targeting at the end of every frame)

    // HeroMacroState +0x4c as the hosted states set it (port-zip-13): air 0x20, swing 0x1000, zip 0x2000, the swing
    // jump after a zip 0x2020, glide 0x10000000 (dev/port-abilities-wings7), wall run and its jump 4 (dev/dropoff-1). STAND-IN: the point launch state's
    // value is not recorded (no TM dump during the launch); it gets the air value.
    bool beamCharge() const {
        const HostBeam::State s = beam_.state();
        return (s == HostBeam::State::BeamIdle || s == HostBeam::State::ChargeJump) && (beam_.idleProc().flags & 8);
    }
    uint32_t macro() const {
        if (move_ == Move::Ground) return ground_->macro();
        // ground() frames are MSM2's Run/Idle: macro 0 (dev/dropoff-1, docs/re/dropoff-hunter.md).
        if (onGround_) return 0;
        // The dodge processors' MacroSet(0x400) on the jump base's 0x20 (HeroStateJumpDodge's request +0xa4 bit 6
        // skips it: the wall grasp's 0x23, not reached).
        if (air_.dodging()) return 0x420;
        // HeroStateAirHitReact's processor MacroSet(0x20000000) on the jump base's 0x20.
        if (air_.hitReacting()) return 0x20000020;
        switch (move_) {
            case Move::Swing: return 0x1000;
            case Move::Zip: return 0x2000;
            case Move::Glide: return 0x10000000;
            case Move::WallRun: return 4;
            // The crawl's own bits (testset zip_wall, falls_landings: 0 in Enter/ToJump/ToFall, 0x4000 in Idle/Move/Corner);
            // ToWallRun has the wall run's 4 (swing_jump_chain 17/17 frames).
            case Move::WallCrawl: return crawl_->state() == HostWallCrawl::State::ToWallRun ? 4 : crawl_->macro();
            // The beam base's 0x100000 (BaseExit 0x1202e50 clears it) and BeamIdle's 0x80000 in charge mode (processor
            // +0x1a8 bit 3); 0x2 as testset point_launch records it in every perch frame (setter not located).
            case Move::Perch: return beamCharge() ? 0x180002 : 0x100002;
            case Move::Slingshot: return 0x2000;  // the processor's MacroSet(0x2000) on a ground state's 0
            case Move::DodgeToWall: return 0x20000;  // the processor's MacroSet(0x20000) (OnEnter 0x12cf4b0)
            case Move::MeleeSynced: return 0x4000000;  // batch A's MacroSet(0x4000000)
            case Move::JumpToAirTarget: return 0x20;  // the processor's MacroSet(0x20) (OnEnter 0x1241480)
            case Move::WallFlop: return 0x20000000;  // the processor's MacroSet(0x20000000) (OnEnter 0x133ea40)
            case Move::WebFire: return 0;  // HeroStateStationaryFire sets no macro bit: a ground state's 0
            case Move::SyncedThrow: return 0;  // the ported state sets none either
            case Move::WebWhip: return 0;      // HeroStateWebYankAndThrow sets none either
            default: return afterZip_ ? 0x2020 : 0x20;
        }
    }

    ZipFrame zipFrameIn() {
        ZipFrame f{};
        f.now = now_;
        f.dt = dt_;
        f.hero = xf_;
        f.moverVel = moverVel(true);
        f.moverUp = moverFull().surfaceNormal;
        f.camera = cam_;
        f.cameraFinal = camRendered_;
        f.fovRad = std::fmin(viewFov_, 2.44346f);
        const msm2::stick::Args a{true, 0.02f, 0.16f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0};
        f.stick.dir = input_->stickWorld(a, &f.stick.mag, &f.stick.ang, *this);
        const msm2::stick::Args ac{true, 0.02f, 0.0f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0};
        f.stickCtx.dir = input_->stickWorld(ac, &f.stickCtx.mag, nullptr, *this);
        f.moverVelPlatform = moverVel(false);
        f.rtDown = input_->down(kActSwing, true);
        f.ltDown = input_->down(msm2::zip::kActAim, true);
        f.tm7c0 = static_cast<uint32_t>(tm().f7c0);
        f.tm7d0 = tm().f7d0;
        f.tmA8c = st::TmGet<float>(tm(), 0xa8c);
        const uint8_t* tmb = reinterpret_cast<const uint8_t*>(&tm());
        f.htm387d0 = (tmb[0x801] >> 6) & 1;
        f.htm389b0 = (tmb[0x7ff] >> 2) & 1;
        f.htm38620 = !(0.0001f >= st::TmGet<float>(tm(), 0xaf8)) || tmb[0xb00] != 0;
        f.macro = macro();
        f.dodgePressed = dodgeButtonWallPress(*input_);
        f.dodgeHint = dodge_.hint();
        f.dodgeWallRange = dodge_.config().buttonWallRange;
        f.moverMode = moverMode716();
        f.swingState = move_ == Move::Swing;
        f.jumpState = move_ != Move::Swing && move_ != Move::Zip && move_ != Move::LaunchPull &&
                      move_ != Move::LedgeCrest && move_ != Move::WallRun && move_ != Move::WallCrawl &&
                      move_ != Move::SprintMount && move_ != Move::PivotDismount && move_ != Move::Perch &&
                      move_ != Move::ScaledLedge && move_ != Move::LedgeVault && move_ != Move::VaultDismount &&
                      move_ != Move::Ground;
        if (f.swingState) {
            f.swingAttach = msm2::Swing_WorldAttachA(d());
            f.swingFloor = d().floor_h;
            f.swingTan = d().tan_dir;
        }
        if (f.jumpState) {
            std::memcpy(&f.jumpGravity, air_.image() + 0x24c, 4);
            std::memcpy(&f.jumpGravityTarget, air_.image() + 0x250, 4);
        }
        f.groundActive = mover_[0x460] != 0;
        std::memcpy(&f.groundHeight, mover_ + 0x398, 4);
        f.tracker76f = tun_->trk[0x76f];
        f.aimAssist = msm2::tracker::StickAssistOn(tracker(), false);
        // HeroCameraManager +0xd4 (the target mode at the end of the last update) and 0x105cfe0(cm, 0) (+0x80).
        f.camD4 = static_cast<uint32_t>(camera_.targetState().prev.mode);
        f.camMode = static_cast<uint32_t>(camera_.targetState().src.mode);
        std::memcpy(f.trackerWall, tun_->trk + 0x104, sizeof f.trackerWall);
        // STAND-IN: HTM +0x801 and +0xa7c (zip kind) stay 0: the host does not model their writers.
        return f;
    }

    bool zipStart(uint32_t flags, uint32_t type) {
        const ZipFrame f = zipFrameIn();
        return zip_.request(flags, type, f, zipHost_, *world_);
    }

    // The check only requests the zip; driver/processor entry follows the old state's OnExit.
    void zipEnter() {
        air_.stateChanged(now_);
        const bool sling = zip_.requestedSling();
        zip_.enterRequested(zipFrameIn());
        move_ = Move::Zip;
        zipEnterMover_ = true;
        moverFull().facingRates = zip_.facingRates();
        stateChange(sling ? ZipState::Sling : ZipState::WebZip);
        zipMotion();
    }

    // The zip's platform is the mover's rider (0x35139d0: MoverStandard +0x740) as last frame's step left it.
    struct RiderPlatform final : msm2::zip::ZipPlatform {
        HostSurfaces& s;
        explicit RiderPlatform(HostSurfaces& s) : s(s) {}
        Quat PlatformYaw() override { return s.yaw(); }
        Vec3 PlatformPoint(const Vec3& p) override { return s.point(p); }
    };

    void zipFrame() {
        jumpReq_ = nullptr;
        RiderPlatform platform(surfaces_);
        zip_.platformMoved(platform);
        if (zip_.check(zipFrameIn(), zipHost_)) {
            msm2::zip::ProcExitMover(moverFull());
            zip_.exitLines(!crestReq_ && jumpReq_ ? jumpReq_->anim : 0, stateLines_);
            if (crestReq_) {
                ledgeCrestEnter();
                return;
            }
            if (!jumpReq_) throw std::runtime_error("web zip ended without its exit jump");
            move_ = Move::SwingJump;
            afterZip_ = true;
            stateChange(ZipState::SwingJump);
            air_.enterSwingJump(*jumpReq_, airFrame());
            airMotion();
            return;
        }
        zipMotion();
    }

    // Batch A 0x1392450: the motion vf25, the mover up, then MoverStandard_Move with the facing vf26 (processor
    // +0x150; +0x1bc, the snap, is never set), whose facing spring turns the hero toward the zip, then the
    // web-shooter aim 0x1393a70, then the web lines vf27. Move queues translation; its facing changes the actor
    // basis immediately, so aim reads xf_ here (actual13 native calls), before the later mover job places it.
    void zipMotion() {
        if (zipEnterMover_) msm2::zip::ProcEnterMover(zip_.processor(), moverFull());
        zipEnterMover_ = false;
        animAdvance();
        const ZipFrame f = zipFrameIn();
        disp_ = zip_.motion(f, *world_);
        msm2::mover::SetUp(moverFull(), zip_.moverUp(f));
        moverFacing(zip_.processor().dir, false);
        zip_.updateAim(dt_, xf_);
        zip_.lines(now_, stateLines_);
    }

    // MoverStandard_Move 0x35145b0's facing part: `turn` sets +0x77c bit 0 (the facing at once), the facing, then its
    // turn (else by the spring +0x5c8).
    // exact: for this call only the mover takes the facing as given (flags2 bit 0) instead of springing towards it.
    void moverFacing(const Vec3& facing, bool turn, bool exact = false) {
        msm2::mover::MoverStandard& m = moverFull();
        hostMover_.actor = xf_;
        hostMover_.frameDt(dt_);
        const uint32_t was = m.flags2 & 1;
        if (turn || exact) m.flags2 |= 1;
        msm2::mover::SetFacing(m, facing);
        msm2::mover::FacingTurn(m, false, hostMover_);
        if (exact && !turn) m.flags2 = (m.flags2 & ~1u) | was;
        for (int i = 0; i < 3; ++i) xf_.r[i] = hostMover_.actor.r[i];
        forward_ = pedForward(xf_);
    }

    // The targeting runs after this frame's motion, from the moved hero.
    void zipTarget(const Mat4& moved) {
        ZipFrame f = zipFrameIn();
        f.hero = moved;
        const msm2::ledge::Hunter& h = perch_.hunter();
        zip_.target(f, *world_, zipPoints_,
                    {h.lists[2], uint32_t(h.count[2]), &zipLedges_, h.lists[5], uint32_t(h.count[5])});
    }

    // ---- ledge crest (HTM vf129 0x111d9d0 over the zip targeting's perch record: HeroStateLedgeCrest, the
    // AutoLaunchSling zip or the point launch; HeroStateLedgeCrest ends in HeroStateJump type 0x2c)

    // Every granted state waits for the old state's OnExit: zipEnter, ledgeCrestEnter or launchEnter.
    HostZip::Crest crest(bool arg) {
        const uint8_t* tmb = reinterpret_cast<const uint8_t*>(&tm());
        const CrestFrame c{arg,  tmb[0x7ff], st::TmGet<uint32_t>(tm(), 0x7c4), st::TmGet<double>(tm(), 0xa90),
                           now_, tm().heroVel.x, tm().heroVel.z};
        return zip_.crest(c, zipFrameIn(), crestHost_, *world_);
    }

    void ledgeCrestEnter() {
        crestReq_ = false;
        move_ = Move::LedgeCrest;
        afterZip_ = false;
        air_.stateChanged(now_);
        stateChange(ZipState::LedgeCrest);
        camTarget_.stateChange();
        ledgeCrest_.enter(crestHost_.td, xf_, crestHost_);
        ledgeCrestMotion();
    }

    void ledgeCrestFrame() {
        if (!ledgeCrest_.check(actorPos(), crestHost_)) {
            ledgeCrestMotion();
            return;
        }
        ledgeCrest_.exit(true, tracker(), trackerHost_, stateLines_);
        move_ = Move::LaunchAir;
        stateChange(ZipState::Jump);
        air_.enterJumpData(msm2::zip::kLedgeCrestJumpType, crestJump_, airFrame());
        airMotion();
    }

    void ledgeCrestMotion() {
        animAdvance();
        float m74, m78;
        std::memcpy(&m74, mover_ + 0x74, 4);
        std::memcpy(&m78, mover_ + 0x78, 4);
        disp_ = ledgeCrest_.motion(dt_, xf_, m74, m78, crestHost_);
        ledgeCrest_.lines(crestHost_, stateLines_);
        const Vec3 f = ledgeCrest_.facing();
        forward_ = normalized(Vec3{f.x, 0, f.z});
        setActor(pos_, forward_);
    }

    struct CrestHostImpl final : ZipCrestLedges {
        using ZipCrestLedges::ZipCrestLedges;
        Ported* o = nullptr;
        uint8_t td[0x54] = {};
        bool SwingHeld() override {
            return msm2::input::ButtonHeld(o->input_->cache(), kActSwing, 0.2f, -1.0f, false, false, o->input_->now());
        }
        bool LedgeCrest(const uint8_t (&t)[0x54]) override {
            std::memcpy(td, t, sizeof td);
            o->crestReq_ = true;
            return true;
        }
        bool PointLaunch() override { return o->launchStart(0x601, 0); }
        // STAND-IN: the recorded type-0x2c jump data (the point launch's) for the base 0x12dec80 + 0x12df2d0.
        bool RequestJump(const msm2::zip::LedgeCrestJump& j) override {
            st::FallData& d = o->crestJump_;
            d = o->air_.jumpTemplate(msm2::zip::kLedgeCrestJumpType);
            d.dir = j.dir;
            d.vy = j.vy;
            d.hspeed = j.hspeed;
            d.gravity = j.gravity;
            d.anim = j.anim;
            d.jumpGravity = msm2::zip::kLedgeCrestJump64;
            d.f74 = msm2::zip::kLedgeCrestJump74;
            d.f78 = msm2::zip::kLedgeCrestJump78;
            return true;
        }
    };

    struct ZipHostImpl final : ZipHost {
        Ported* o = nullptr;
        bool swim(uint32_t arg, bool forced, const uint8_t* data) override { return o->swim(arg, forced, data); }
        bool Down(uint32_t action) override { return o->input_->down(action, true); }
        bool Pressed(uint32_t action, float window) override { return o->input_->pressed(action, window); }
        void Consume(uint32_t action) override { o->input_->consume(action, 0.0f, 0, false); }
        bool SwingJump(const Vec3& vel, const st::SwingJumpData& td, uint32_t flags) override {
            return st::TransitionSwingJump(o->tm(), vel, td, kJumpLaunch, flags, kUp, o->jumpEnv_);
        }
        void StickLockPolar(float* mag, float* angle) override {
            o->input_->stickWorld(msm2::zip::kStickLockArgs, mag, angle, *o);
        }
    };

    // The host camera is the active HeroCameraManager camera, so 0x105e270 is always true.
    struct ZipCameraImpl final : ZipCameraHost {
        Ported* o = nullptr;
        ZipCamera cam() { return ZipCamera(o->camera_, *o->camTun_); }
        void entry() override { cam().entry(); }
        bool active() override { return true; }
        void zipMode() override {
            o->camera_.targetMode(3, 2);
            o->camTarget_.at(o->actorPos(), 0);
        }
        void stateChange() override { o->camTarget_.stateChange(); }
        msm2::zip::EffectsWorld::Reaim reaim(const Vec3& dir, bool toEntity, bool f305) override {
            const ZipCamera::Reaim r = cam().reaim(dir, toEntity, f305, o->now_);
            return {r.f310, r.called, r.handle};
        }
        uint32_t followMode() override { return o->camera_.controller().mode; }
        void exit(bool tweak) override { cam().exit(tweak); }
        void shake(uint64_t asset) override { o->shakes_.spawn(asset, false, true); }
    };

    // HeroTraversalCameraShaker's camera manager calls. The host camera is always the hero camera and the
    // component never stops, so 0x2987760 is not reached.
    struct ShakerWorldImpl final : msm2::camerashake::ShakerWorld {
        Ported* o = nullptr;
        msm2::camerashake::Instance* Resolve(uint32_t handle) override { return o->shakes_.resolve(handle); }
        uint32_t Spawn(bool diveToSwing) override {
            const msm2::camera::SwingCameraDiveData& dive = o->camTun_->swing_cfg.DiveData;
            uint64_t asset;  // asset ref +0xc
            std::memcpy(&asset, (diveToSwing ? dive.ShakeSwingConfig : dive.ShakeConfig) + 0xc, 8);
            return o->shakes_.spawn(asset, diveToSwing, false);
        }
        void Release(uint32_t handle, float fadeout) override { o->shakes_.stop(handle, fadeout); }
        void StopFlagged() override { throw std::logic_error("ShakerWorld: 0x2987760 with the hero camera"); }
    };

    struct CameraTargetImpl final : CameraTargetCalls {
        Ported* o = nullptr;
        msm2::camera::HeroCameraTarget& state() override { return o->camera_.targetState(); }
        void stateChange() override {
            o->camera_.targetStateChange(*reinterpret_cast<const msm2::mover::MoverStandard*>(o->mover_));
        }
        void at(const Vec3& p, uint32_t flags) override {
            o->camWorld_.heroNow(o->camera_, o->xf_, reinterpret_cast<const msm2::mover::MoverStandard*>(o->mover_),
                                 o->macro());
            o->camera_.targetAt(0, p, flags, o->camWorld_);
        }
        Mat4 matrix() override { return o->camera_.target().mat; }
        float height() override { return o->camera_.controller().blend.v[1]; }
        Vec3 last() override { return o->camera_.targetLastPos(); }
        msm2::camera::FollowController& controller() override { return o->camera_.controller(); }
    };

    void lockAdd(uint32_t index) { msm2::abilitylock::Add(lock_, index, 2, 0.0f, now_); }

    struct TrackerHostImpl final : msm2::tracker::TrackerHost {
        Ported* o = nullptr;
        void FallModeTag(uint32_t hash) override { o->anim_.tag(0xcf48f8a7, hash); }
        void ReleaseEvent() override { o->lockAdd(0x1f); }
        float BonusSum(uint32_t off) override { return Perks().momentumBonusSum(off); }
    };

    struct TrackerUpdateHostImpl final : msm2::tracker::UpdateHost {
        Ported* o = nullptr;
        float BonusSum(uint32_t off) override { return o->trackerHost_.BonusSum(off); }
        bool Feature5a() override { return o->tun_->feature5a; }
        bool UpdraftVolume(uint32_t*) override { return false; }  // no WingsuitUpdraftVolume in LS
        void Event(uint32_t hash) override { sendActorEvent(hash); }
    };

    struct TimersHostImpl final : msm2::tracker::TimersHost {
        Ported* o = nullptr;
        bool Bit802_5() override { return (reinterpret_cast<const uint8_t*>(&o->tm())[0x802] >> 5) & 1; }
        void LockAdd(uint32_t index) override { o->lockAdd(index); }
        void LockRelease(uint32_t index) override { msm2::abilitylock::Release(o->lock_, index, 2); }
    };

    struct FrameHostImpl final : msm2::tracker::FrameHost {
        Ported* o = nullptr;
        void Effects(float) override {}    // speed lines, hand contrails and the screen effect are not drawn
        void Charge(float dt) override { o->charge_.update(o->tun_->trk, o->tm(), o->chargeStates(), dt); }
        void WingsMesh(bool show) override { o->wingsShown_ = show; }
        // HeroStateBase: never HeroStateAirDrag or HeroStateAirTrick2, which the host does not have.
        uint32_t StateClass() override { return 0xb22dfc0; }
        // procFlags in dev/tracker-frame-1..3: HeroStateFall has 0x20 on every frame, HeroStateJump and HeroStateFall
        // have 8 on some (landing allowed), SwingJump and Swing never, 0x10 no state.
        // STAND-IN: bit 8 from the host's landing test, as the camera's.
        bool StateFlag(uint32_t mask) override {
            if (o->onGround_) return false;  // ground() frames are Run/Idle, not the Jump/Fall move_ still holds
            const Move m = o->move_;
            if (mask == 0x20) return m == Move::Fall;
            const bool jump = m == Move::Jump || m == Move::Fall || m == Move::SwingRelease || m == Move::LaunchAir;
            return mask == 8 && jump && o->grounded();
        }
        bool FallLocal(float* diveTime, bool* dive) override {
            if (o->onGround_ || o->move_ != Move::Fall) return false;
            std::memcpy(diveTime, o->air_.image() + 0x3a0, 4);
            *dive = o->air_.image()[0x3a8] != 0;
            return true;
        }
        bool TmStateIsBeamEnter() override { return false; }
        bool JumpLocalDive() override { return o->jumpState_ && o->air_.diveTest(o->now_, o->mover_); }
        bool SwingStateIsWallRunIdle() override { return false; }  // the host's wall states: WallRunMove, WallRunJump
        Vec3 CameraZ() override { return {o->cam_.r[2].x, o->cam_.r[2].y, o->cam_.r[2].z}; }
        void AudioEvent(uint32_t hash, float value) override { std::memcpy(sendActorEvent(hash) + 0x138, &value, 4); }
        void AudioUpdate(float flow, float momentum, uint32_t exertion) override { setTraversalAudio(flow, momentum, exertion); }
    };

    // MSM2's registered zip points: none in LS until a generator places them.
    struct NoZipPoints final : ZipPoints {
        bool cone(const Vec3&, const Vec3&, float, float, Vec3&) override { return false; }
    };

    // ---- point launch (HostPerch: HeroPerchTargeting every frame; HostLaunch: TM_TransitionPointLaunch and
    // HeroStateZipToPointLaunch; then HeroStateJump with jump type 0x2c)

    // The button prompt manager's update 0x104eaa0 (msm2::launch::PromptUpdate: the top crest and perch prompts, slots
    // 5 and 0xe, +0xba86) after the states and the perch targeting's resolve, before its issue (IssueSweeps clears
    // Target.Selected); the next frame's TM_TransitionPointLaunch reads the slots.
    struct PromptQ final : msm2::launch::PromptQueries {
        Ported* o = nullptr;
        const msm2::launch::PerchRecord* PerchTarget() override { return o->perch_.resolvedTarget(o->frame_); }
        const msm2::launch::LedgePathComponent* Component(uint32_t id) override { return o->perch_.component(id); }
        bool TopCrest(Vec3* pos) override { return o->wallRun_->topCrest(pos); }
    };
    void promptUpdate() {
        const msm2::launch::PromptFrame f{frame_, st::TmGet<uint32_t>(tm(), 0xa28), st::TmGet<uint32_t>(tm(), 0xa44),
                                          st::TmGet<uint32_t>(tm(), 0x7c4), cam_};
        PromptQ q;
        q.o = this;
        msm2::launch::PromptUpdate(prompt_, f, q);
    }

    LaunchFrame launchFrameIn() {
        LaunchFrame f{};
        f.now = now_;
        f.dt = dt_;
        f.frame = frame_;
        f.hero = xf_;
        const bool perched = move_ == Move::Perch;
        f.moverVel = perched ? beam_.velocity() : moverVel(true);
        f.moverVelPlatform = perched ? beam_.velocity() : moverVel(false);
        f.moverSpeed = msm2::mover::AverageSpeed(history_, 1, false);
        std::memcpy(&f.moverHeight, mover_ + 0x6e0, 4);  // the host's probe is both 0x35139b0 and +0x6e0
        std::memcpy(&f.moverF6dc, mover_ + 0x6dc, 4);
        f.mover = mover_;
        f.lifts = &hostMover_.lifts;
        f.stickDir = stickDir_;
        f.stickMag = stickMag_;
        f.tm = reinterpret_cast<msm2::launch::TmFields*>(reinterpret_cast<uint8_t*>(&tm()) + 0x6e0);
        f.trackerSpeed = trkF(0x328);
        f.trackerMomentum = msm2::fmax_sse(trkF(0x338), trkF(0x334));
        std::memcpy(&f.trackerWallNormal, tun_->trk + 0x104, 12);
        f.trackerLedge = tracker().standLedge;
        f.input = reinterpret_cast<const uint8_t*>(&prompt_);
        f.webs = &webs_;
        return f;
    }

    // TM_TransitionPointLaunch 0x111cb10 from the swing CheckTransitions (0, point id) and the air states
    // (0x100010, 0). The launch OnEnters wait for the old state's OnExit (launchEnter).
    bool launchStart(uint32_t flags, uint32_t arg3) {
        launchIn_ = launchFrameIn();
        answers::LaunchStart a{flags, arg3, *launchIn_.tm, launchIn_.trackerSpeed, launchIn_.frame, {}};
        std::memcpy(a.input, launchIn_.input, sizeof a.input);
        answers::put(answers::Kind::LaunchStart, &a, sizeof a);
        const HostLaunch::Start r = launch_.start(flags, arg3, launchIn_, launchHost_);
        if (r == HostLaunch::Start::Other) throw std::runtime_error("point launch TM took a transition the host does not run");
        return r == HostLaunch::Start::Launch;
    }

    void launchEnter() {
        launchStateEnter();
        launchMotion();
    }

    // The OnEnters; the entry frame's update (motion, no CheckTransitions) follows.
    void launchStateEnter() {
        launchIn_ = launchFrameIn();
        camTarget_.stateChange();
        launch_.enter(launchIn_, launchHost_);
        air_.stateChanged(now_);
        move_ = Move::LaunchPull;
        afterZip_ = false;
        stateChange(ZipState::PointLaunch);
    }

    void launchFrame() {
        launchIn_ = launchFrameIn();
        launchNext_ = LaunchNext::None;
        if (launchEntry_ || !launch_.check(launchIn_, launchHost_)) {
            launchEntry_ = false;
            launchMotion();
            return;
        }
        switch (launchNext_) {
            case LaunchNext::Jump:
                move_ = Move::LaunchAir;
                stateChange(ZipState::Jump);
                air_.enterJumpData(kJumpPointLaunch, launchJump_, airFrame());
                break;
            case LaunchNext::Fall: {
                AirFrame af = airFrame();
                af.vel = launchFallVel_;
                air_.enterFall(af, nullptr);
                move_ = Move::Fall;
                stateChange(ZipState::Fall);
                break;
            }
            case LaunchNext::Perch: perchEntered(); return;
            case LaunchNext::Dodge: dodgeEnter(); return;
            case LaunchNext::None: throw std::runtime_error("point launch left for a state the host does not run");
        }
        airMotion();
    }

    void launchMotion() {
        animAdvance();
        const HostLaunch::Motion m = launch_.motion(launchIn_, launchHost_, *world_);
        st::TmSet<uint8_t>(tm(), 0xa56, m.tmA56);
        st::TmSet<float>(tm(), 0x9c, m.tm9c);
        disp_ = m.disp;
        // The hero keeps its up axis (the wall's after a crawl) until a hold step sets one.
        const Vec3 up = m.setUp ? m.up : xyz(xf_.r[1]);
        const Vec3 z = normalized(m.facing - up * dot(m.facing, up));
        const Vec3 x = cross(up, z);
        xf_.r[0] = {x.x, x.y, x.z, 0};
        xf_.r[1] = {up.x, up.y, up.z, 0};
        xf_.r[2] = {z.x, z.y, z.z, 0};
        xf_.r[3] = {pos_.x, pos_.y, pos_.z, 1};
        forward_ = pedForward(xf_);
    }

    // HeroPerchTargeting after this frame's motion, from the moved hero, over the zip targeting's context snapshot
    // 0x11414b0 (HeroTraversalTargeting +0x54). STAND-IN hero bounds: scale 1 (every recorded frame) and radius
    // 0.22, the median of the pose-dependent hero transform +0x4c over dev/launch-20's 3,312 recorded frames
    // (0.004 to 0.79).
    PerchFrame perchFrameIn(const Mat4& moved) const {
        const auto* view = reinterpret_cast<const msm2::launch::TargetingView*>(
            reinterpret_cast<const uint8_t*>(&zip_.targeting()) + 0x14);
        return {view, xyz(moved.r[3]), vel_, {1, 1, 1}, 0.22f, dt_, frame_,
                reinterpret_cast<const msm2::tracker::Tracker*>(tun_->trk)->standLedge};
    }

    struct LaunchHostImpl final : LaunchHost, msm2::launch::GateQ {
        Ported* o = nullptr;
        bool Pressed(uint32_t action, float window) override { return o->input_->pressed(action, window); }
        void Consume(uint32_t action) override { o->input_->consume(action, 0.0f, 0, false); }
        bool Gate() override { return msm2::launch::Gate(*this, false); }
        // GateQ (0x1139300) with MSM2's default settings: the debug binding 0x381260(0xac3d400, 0xc) unbound, game
        // setting 0x53 (0xbbc910) off, InputMode 0 (testset.1002-1507: 122,164 calls, all three every time).
        uint32_t DebugAction() override { return 0; }
        bool Down(uint32_t action) override { return o->input_->down(action, true); }
        bool Bbc910() override { return false; }
        bool Obj68() override { throw std::logic_error("0x1139300 reads the input object +0x68 only after 0xbbc910"); }
        int InputMode() override { return 0; }
        float Value(uint32_t action) override { return o->input_->value(action); }
        // HeroPerchTargeting records of type 0x14 lead to HeroStateLedgePerch, which the host does not run.
        bool TransitionPerch(bool) override { return false; }
        const msm2::launch::PerchRecord* TargetAlt() override { return o->zip_.perchTarget(); }
        bool Jump(const msm2::launch::LaunchOut& j) override {
            st::FallData& d = o->launchJump_;
            d = o->air_.jumpTemplate(kJumpPointLaunch);
            d.vy = j.Vel.y;
            d.hspeed = j.HorzSpeed;
            d.gravity = j.RiseGravity;
            d.jumpGravity = j.FallGravity;
            d.anim = j.Anim;
            d.f74 = 1.0f;
            if (j.FlagF4) d.flags |= 8;
            d.dir = msm2::abilities::JumpDataDirection(j.Facing, kUp);
            o->launchNext_ = LaunchNext::Jump;
            return true;
        }
        bool Fall(const Vec3& vel) override {
            o->launchFallVel_ = vel;
            o->launchNext_ = LaunchNext::Fall;
            return true;
        }
        // TM +0xe0 TransitionJump(0.2, 0, 0, flag, 0, 0, -1, -1): the dodge button during the pull.
        bool TmJump(uint32_t flag) override {
            if (!o->dodgeJump(0.2f, nullptr, 0, flag)) return false;
            o->launchNext_ = LaunchNext::Dodge;
            return true;
        }
        // 0x1108b50 returns 0 without HeroPointerCache +0x208, which the host has no object for.
        bool Tm170(float) override { return false; }
        bool Tm86e0() override { return o->input_->pressed(0x5f911068, 0.2f); }  // 0x11386e0: Pressed(kRoll, 0.2)
        // HTM +0x478 enters PointLaunchTunnel, which the host does not run.
        bool ToTarget(uint8_t) override { return false; }
        bool LedgePerch(uint32_t mode, float dist) override {
            if (!o->beam_.idleEntry(o->beamFrameIn(), o->launch_.driver().TargetId, dist, 0, mode, 0.0f, o->beamHost_))
                return false;
            o->launchNext_ = LaunchNext::Perch;
            return true;
        }
        void TrackerHint() override {
            o->tun_->trk[0x3ad] = 1;  // 0xf32fd0(tracker, 1)
            o->tun_->trk[0x76e] |= 0x10;
        }
        void TrackerFallMode0() override { msm2::tracker::SetFallMode(o->tracker(), o->trackerHost_, 0, 0, false); }
        void TrackerLaunch(float stick, float power) override {
            msm2::tracker::SetReleaseBlend(o->tracker(), o->trackerHost_, 1.0f, 1.0f);
            msm2::tracker::SetJumpBlend(o->tun_->trk, o->timersHost_, -1.0f, 1.0f);
            msm2::tracker::SetF3d0(o->tun_->trk, o->timersHost_, 1.0f);
            msm2::tracker::SetF3d8(o->tun_->trk, o->timersHost_, 1.0f);
            msm2::launch::TrackerLaunchMomentum(o->tracker(), o->trackerHost_, o->momentumCfg(), o->tun_->cfg, stick,
                                                power);
        }
        void TrackerReset() override {
            o->tun_->trk[0x3ad] = 0;  // 0xf32fd0(tracker, 0)
            o->tun_->trk[0x76e] &= 0xef;
        }
        void TrackerExit() override { o->tun_->trk[0x13a] = 1; }  // 0xf2f430(tracker)
        void RiderRelease() override { o->surfaces_.release(false); }
        void TrackerLedge(const msm2::ledge::Entry& ref) override { msm2::tracker::SetLedge(o->tracker(), ref, o->now_); }
        void TrackerF32780() override { o->tun_->trk[0x1bc] = 0; }  // 0xf32780(hero)
        void TrackerPerch() override {
            const float zip = 0.1f, f3f0 = 0.66f;
            std::memcpy(o->tun_->trk + 0x3ec, &zip, 4);
            std::memcpy(o->tun_->trk + 0x3f0, &f3f0, 4);
        }
        void AbilityLock(bool on) override {
            if (on)
                o->lockAdd(0x25);
            else
                msm2::abilitylock::Release(o->lock_, 0x25, 2);
        }
        void CameraExitReset() override {
            msm2::camera::FollowController& c = o->camera_.controller();
            c.swingcam.ovr_flags &= ~0xcu;  // 0xf73880
            c.swingcam.vel_ovr = {};        // 0xf73920
            c.swingcam.vel_ovr_on = 0;
            c.m6_set_68_on = 0;  // 0xf714b0
            c.m6_eb = 0;  // 0xf71630
            c.m2_b_local = {};
            o->camera_.targetState().src.flags &= 0x5f;
        }
        int32_t CameraForcedMode1() override { return o->camera_.controller().mode_req[1]; }
        void CameraClearMode1() override { o->camera_.clearMode(1); }
        void CameraTargetMode() override { o->camera_.targetMode(1, 2); }
        uint32_t CameraSlot0() override { return o->camera_.slotHandle(0); }
        void CameraSlot0Release() override { o->camera_.clearSlot(0, true); }
        msm2::launch::LaunchCameraManager& Camera() override { return o->launchCam_; }
    };

    struct LaunchCameraImpl final : msm2::launch::LaunchCameraManager {
        Ported* o = nullptr;
        Mat4 CameraTarget() override { return o->camera_.target().mat; }
        Mat4 CameraMatrix() override { return o->camera_.matrix(); }
        msm2::Mat3 CameraRotation() override {
            const Mat4& m = o->camera_.matrix();
            return {{xyz(m.r[0]), xyz(m.r[1]), xyz(m.r[2])}};
        }
        void TargetMode(int32_t mode, int32_t release) override { o->camera_.targetMode(mode, release); }
        void TargetAt(const Vec3& p, uint32_t flags) override { o->camTarget_.at(p, flags); }
        void TargetFlagsA0() override { o->camera_.targetState().src.flags |= 0xa0; }
        void ForceMode(int32_t mode) override { o->camera_.forceMode(mode, 1); }
        void ModeReselect() override {
            o->camera_.controller().ebd = 1;
            o->camera_.controller().m6_active = 0;
        }
        void Mode6Freeze(bool on) override { o->camera_.controller().m6_eb = on; }
        void Mode6Dir(const Vec3& d) override {
            o->camera_.controller().m6_set_68 = d;
            o->camera_.controller().m6_set_68_on = 1;
        }
        void Mode2BLocal(const Vec3& v) override { o->camera_.controller().m2_b_local = v; }
        void SwingCamVelocity(const Vec3& v) override {
            o->camera_.controller().swingcam.vel_ovr = v;
            o->camera_.controller().swingcam.vel_ovr_on = 1;
        }
        Vec3 PivotOffset() override {
            return msm2::camera::FollowController_Pivot(o->camera_.controller(), o->camera_.target().mat);
        }
        void PivotPoint(const Vec3& p) override { o->camera_.pivotPoint(p); }
        void PivotRelease() override { o->camera_.pivotRelease(); }
        void BlenderSnap() override { msm2::camera::CameraTargetBlender_Snap(o->camera_.blender(), false); }
        uint32_t Settle(const msm2::camera::CameraSettleDesc& d) override {
            return o->camera_.settleSlot(0, d, o->now_);
        }
    };

    // ---- wall run (HostWallRun: TransitionWallRun from the air and swing checks, HeroStateWallRunMove and
    // HeroStateWallRunJump, the hero's WallHunter and wall probe every frame)

    WallRunFrame wallRunFrameIn() {
        float height;
        std::memcpy(&height, mover_ + 0x6e0, 4);
        const bool swinging = move_ == Move::Swing;
        return {now_, dt_, frame_, xf_, moverVel(true), height, cam_, &tm(), input_.get(), this, &perch_.hunter(),
                &camera_, &camTarget_, &camWorld_, &moverFull(), swinging,
                swinging ? msm2::Swing_WorldAttachA(d()) : Vec3{}, &webs_, &hostMover_.lifts};
    }

    // WallHunter input update 0xf5d900. STAND-IN: no [cache+0x108] object (the anim transform is the actor's),
    // no ground flags (mover +0x2a0 is 0, so fan 7 is off), no platform; the state components fallReact,
    // ventTransitionWall, zipToVent and wallCrawlEnter are absent because the host runs none of those states.
    void wallHunterFrame() {
        msm2::wallprobe::HunterInput in{};
        in.actor = xf_;
        in.anim = xf_;
        const msm2::stick::Args a{true, 0.02f, 0.0f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0};
        in.stick = input_->stickWorld(a, &in.stickMag, nullptr, *this);
        in.vel = moverVel(false);
        in.vel1 = moverVel(true);
        in.moveMode = moverMode716();
        in.groundValid = groundValid_;
        in.groundHeight = groundAbove_;
        std::memcpy(&in.tracker104, tun_->trk + 0x104, 12);
        std::memcpy(&in.tracker110, tun_->trk + 0x110, 12);
        in.tracker76f = tun_->trk[0x76f];
        const uint32_t m = macro();
        in.state4000 = m & 0x4000;
        in.state10000 = m & 0x10000;
        in.state4 = m & 4;
        in.state40000 = m & 0x40000;
        in.hasShapeConfig = true;
        in.shapeConfig = kCrawlShapeRadius;
        msm2::wallprobe::HunterPose pose{};
        pose.narrow = __builtin_bit_cast(uint32_t, anim_.heroGraph().Var(0x6341694)) == 0x248b72be;
        wallRun_->hunterFrame(in, pose);
    }

    // The old state's OnExit has run; OnEnter, Motion and the batch this frame. ledge:
    // the request is TransitionWallRunLedge's (HostWallRun::requestLedge).
    void wallRunEnter(bool ledge) {
        wallRunReq_ = false;
        move_ = Move::WallRun;
        afterZip_ = false;
        air_.stateChanged(now_);
        stateChange(ZipState::WallRun);
        const WallRunFrame f = wallRunFrameIn();
        camTarget_.stateChange();
        if (ledge)
            wallRun_->enterLedge(f, wallRunHost_);
        else
            wallRun_->enter(f, wallRunHost_);
        wallRunMotion(f);
    }

    void wallRunFrame() {
        if (wallRunEntry_) {
            wallRunEntry_ = false;
            wallRunEnter(false);
            return;
        }
        wallNext_ = WallNext::None;
        const bool jumping = wallRun_->jumping();
        const WallRunFrame f = wallRunFrameIn();
        if (!wallRun_->check(f, wallRunHost_)) {
            if (wallRun_->jumping() != jumping)
                stateChange(wallRun_->jumping() ? ZipState::WallRunJump : ZipState::WallRun);
            wallRunMotion(f);
            return;
        }
        air_.stateChanged(now_);
        wallNextEnter();
    }

    // The state a wall run state's CheckTransitions requested through wallRunHost_ (wallNext_), after its OnExit.
    void wallNextEnter() {
        const WallNext next = wallNext_;
        wallNext_ = WallNext::None;
        switch (next) {
            case WallNext::Jump:
                move_ = Move::Jump;
                stateChange(ZipState::Jump);
                air_.enterJumpData(wallJump_.type, wallJump_, airFrame());
                airMotion();
                return;
            case WallNext::Fall: {
                AirFrame af = airFrame();
                af.vel = wallFallVel_;
                air_.enterFall(af, nullptr);
                move_ = Move::Fall;
                stateChange(ZipState::Fall);
                airMotion();
                return;
            }
            case WallNext::OverLedge:
                move_ = Move::Jump;
                stateChange(overLedge_.kind() == HostOverLedge::Kind::TopCrest ? ZipState::TopCrest
                                                                                      : ZipState::JumpOverLedge);
                air_.enterOverLedge(overLedge_, airFrame(), *ledges_, camera_, camera_.managerBytes());
                airMotion();
                return;
            case WallNext::Crawl:
                move_ = Move::WallCrawl;
                crawlState_ = HostWallCrawl::State::None;
                crawl_->enterFromWallRun(crawlFrameIn(), crawlHost_);
                crawlPose();
                return;
            case WallNext::PointLaunch:
                launchEnter();
                return;
            case WallNext::Mount:
                sprintMountEnter();
                return;
            case WallNext::GroundJump:
                move_ = Move::Jump;
                stateChange(ZipState::Jump);
                air_.enterJumpData(groundJump_.type, groundJump_, airFrame());
                airMotion();
                return;
            case WallNext::Ground:
                groundEnter();
                return;
            case WallNext::None: break;
        }
        throw std::runtime_error("wall run left for a state the host does not run");
    }

    void wallRunMotion(const WallRunFrame& f) {
        animAdvance();
        const HostWallRun::Motion m = wallRun_->motion(f, wallRunHost_);
        wallRun_->batch(f, wallRunHost_);
        disp_ = m.disp;
        forward_ = normalized(Vec3{m.facing.x, 0, m.facing.z});
        setActor(pos_, forward_);
    }

    struct WallRunHostImpl final : WallRunHost {
        Ported* o = nullptr;
        bool swim(uint32_t arg, bool forced, const uint8_t* data) override { return o->swim(arg, forced, data); }
        uint8_t* trk() { return o->tun_->trk; }
        bool trackerF3e4() override {
            float v;
            std::memcpy(&v, trk() + 0x3e4, 4);
            return v > 0.0f;
        }
        void trackerWallInfo(const Vec3& normal, const Vec3& velDir, const Vec3* dir) override {
            std::memcpy(trk() + 0x104, &normal, 12);
            std::memcpy(trk() + 0x110, &velDir, 12);
            if (dir) std::memcpy(trk() + 0x11c, dir, 12);
        }
        void trackerLedge(const msm2::ledge::Entry& ref) override {
            msm2::tracker::SetLedge(o->tracker(), ref, o->now_);
        }
        Vec3 trackerWallNormal() override {
            Vec3 n;
            std::memcpy(&n, trk() + 0x104, 12);
            return n;
        }
        float trackerEnterWallInfo(const Vec3& normal, const Vec3& velDir) override {
            std::memcpy(trk() + 0x104, &normal, 12);
            std::memcpy(trk() + 0x110, &velDir, 12);
            float v;
            std::memcpy(&v, trk() + 0x3bc, 4);
            return v;
        }
        float trackerF128() override {
            float v;
            std::memcpy(&v, trk() + 0x128, 4);
            return v;
        }
        void trackerJumpBlend(float t) override { msm2::tracker::SetJumpBlend(trk(), o->timersHost_, t, t); }
        void trackerJumpExit() override {
            msm2::tracker::SetReleaseBlend(o->tracker(), o->trackerHost_, 1.0f, 1.0f);
            msm2::tracker::SetF3d0(trk(), o->timersHost_, 1.0f);
            msm2::tracker::SetF3d8(trk(), o->timersHost_, 1.0f);
        }
        void lock(bool on) override {
            if (on)
                msm2::abilitylock::Add(o->lock_, 1, 3, 0.0f, o->now_);
            else
                msm2::abilitylock::Release(o->lock_, 1, 3);
        }
        float heroGravity() override { return o->tun_->heroGravity; }
        bool jump(const st::FallData& d) override {
            o->wallJump_ = d;
            o->wallNext_ = WallNext::Jump;
            return true;
        }
        bool fall(const Vec3& v) override {
            o->wallFallVel_ = v;
            o->wallNext_ = WallNext::Fall;
            return true;
        }
        bool pointLaunch(uint32_t flags) override {
            if (!o->launchStart(flags, 0)) return false;
            o->wallNext_ = WallNext::PointLaunch;
            return true;
        }
        void timedLock(float t) override { msm2::abilitylock::Add(o->lock_, 0x16, 2, t, o->now_); }
        bool jumpOverLedge(float speed, uint32_t handle, float t, bool flag, uint32_t anim) override {
            if (!o->overLedge_.jumpOverLedge(st::TmGet<float>(o->tm(), 0x714), speed, handle, t, flag, anim,
                                             *o->ledges_, o->overLedgeHero_))
                return false;
            o->wallNext_ = WallNext::OverLedge;
            return true;
        }
        bool topCrest(uint32_t handle, float t, bool flag, float speed) override {
            if (!o->overLedge_.topCrest(st::TmGet<float>(o->tm(), 0x714), BuildLedgeRef(*o->ledges_, handle, t, flag),
                                        speed, true, o->overLedgeHero_))
                return false;
            o->wallNext_ = WallNext::OverLedge;
            return true;
        }
        bool wallCrawl(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& velDir) override {
            if (!o->crawl_->requestFromWallRun(o->crawlFrameIn(), o->crawlHost_, point, normal, handle, velDir))
                return false;
            o->wallNext_ = WallNext::Crawl;
            return true;
        }
        bool mount(const st::MountTarget& d) override {
            if (!o->mount_.mount(d, false, false, false)) return false;
            o->wallNext_ = WallNext::Mount;
            return true;
        }
        bool groundJump() override {
            float gap;
            std::memcpy(&gap, o->mover_ + 0x6dc, 4);
            const st::GroundJumpWorld w{false, o->mover_[0x45c] != 0, gap, o->trkF(0x2fc), o->airTun_->stickMin,
                                        o->air_.jumpTemplate(kJumpGround).typeId, 0};
            const bool taken = st::TransitionGroundJump(o->tm(), 0, 0, nullptr, nullptr, 0.2f, w, o->groundEnv_);
            o->groundJumpReq_ = false;
            if (!taken) return false;
            o->wallNext_ = WallNext::GroundJump;
            return true;
        }
        bool run(const st::TransitionRunArgs& a) override {
            if (!o->groundRequestRun(a)) return false;
            o->wallNext_ = WallNext::Ground;
            return true;
        }
        bool idle(const st::TransitionIdleArgs& a) override {
            if (!o->groundRequestIdle(a)) return false;
            o->wallNext_ = WallNext::Ground;
            return true;
        }
    };

    // The over-ledge requests' hero answers: HeroButtonCache and the traversal tracker.
    struct OverLedgeHeroImpl final : OverLedgeHero {
        Ported* o = nullptr;
        uint8_t* trk() { return o->tun_->trk; }
        bool jumpPressed() override { return o->input_->pressed(kActJump, 0.25f); }
        void consumeJump() override { o->input_->consume(kActJump, 0.0f, 0, false); }
        bool heroE38() override { return false; }  // SyncStateMachine +0xe38: the host has no synced state machine
        float trackerMomentum() override { return msm2::fmax_sse(o->trkF(0x338), o->trkF(0x334)); }
        void releaseBlend(float a, float b) override {
            msm2::tracker::SetReleaseBlend(o->tracker(), o->trackerHost_, a, b);
        }
        void setF3d0(float x) override { msm2::tracker::SetF3d0(trk(), o->timersHost_, x); }
        void setF3d4(float x) override { msm2::tracker::SetF3d4(trk(), o->timersHost_, x); }
        void setF3d8(float x) override { msm2::tracker::SetF3d8(trk(), o->timersHost_, x); }
        void jumpBlend(float a, float b) override { msm2::tracker::SetJumpBlend(trk(), o->timersHost_, a, b); }
        float heroGravity() override { return o->tun_->heroGravity; }
    };

    // ---- wall crawl (HostWallCrawl: the air entry 0x112bed0 from the jump checks, Enter, Idle, Move, ToJump, ToFall)

    WallCrawlFrame crawlFrameIn() {
        const bool on = crawl_->active();
        return {now_, dt_, frame_, on ? crawl_->pose() : xf_, moverVel(true), cam_, &tm(), input_.get(), this,
                &camera_, &camWorld_, &camTarget_, &shakes_, &aim_};
    }

    // The old state's OnExit and the crawl's OnEnter/batches have run this frame.
    void crawlEntered() {
        move_ = Move::WallCrawl;
        afterZip_ = false;
        air_.stateChanged(now_);
        crawlState_ = HostWallCrawl::State::None;
        crawlPose();
    }

    void crawlFrame() {
        if (crawlEntry_) {
            crawlEntry_ = false;
            crawl_->enterRequested(crawlFrameIn(), crawlHost_);
            crawlEntered();
            return;
        }
        crawlNext_ = CrawlNext::None;
        if (crawl_->frame(crawlFrameIn(), crawlHost_)) {
            crawlPose();
            return;
        }
        const CrawlNext next = crawlNext_;
        crawlNext_ = CrawlNext::None;
        air_.stateChanged(now_);
        switch (next) {
            case CrawlNext::Jump:
                move_ = Move::Jump;
                stateChange(ZipState::Jump);
                air_.enterJumpData(crawlJump_.type, crawlJump_, airFrame());
                airMotion();
                return;
            case CrawlNext::Fall: {
                AirFrame af = airFrame();
                af.vel = crawlFallVel_;
                air_.enterFall(af, crawlFallReq_);
                move_ = Move::Fall;
                stateChange(ZipState::Fall);
                airMotion();
                return;
            }
            case CrawlNext::SwingJump:
                move_ = Move::SwingJump;
                stateChange(ZipState::SwingJump);
                air_.enterSwingJump(*jumpReq_, airFrame());
                airMotion();
                return;
            case CrawlNext::Ground:
                groundEnter();
                return;
            case CrawlNext::GroundJump:
                groundJumpReq_ = false;
                move_ = Move::Jump;
                stateChange(ZipState::Jump);
                air_.enterJumpData(groundJump_.type, groundJump_, airFrame());
                airMotion();
                return;
            case CrawlNext::DodgeToWall:
                dodgeWallEnter();
                return;
            case CrawlNext::PointLaunch:
                launchEnter();
                return;
            case CrawlNext::Dodge:
                dodgeEnter();
                return;
            case CrawlNext::WallRunStart:
                wallRunEnter(false);
                return;
            case CrawlNext::LedgeGrab:
                ledgeGrabEnter();
                return;
            case CrawlNext::WallRun: {
                move_ = Move::WallRun;
                stateChange(ZipState::WallRun);
                const WallRunFrame f = wallRunFrameIn();
                wallRun_->reenter(crawlReentry_, f, wallRunHost_);
                wallRunMotion(f);
                return;
            }
            case CrawlNext::WallRunState: {
                if (wallNext_ != WallNext::None) {
                    wallNextEnter();
                    return;
                }
                move_ = Move::WallRun;
                stateChange(ZipState::WallRun);
                const WallRunFrame f = wallRunFrameIn();
                if (!wallRun_->enterFromCrawl(f, wallRunHost_)) throw std::logic_error("crawl to a wall run state without its request");
                wallRunMotion(f);
                return;
            }
            case CrawlNext::None: break;
        }
        throw std::runtime_error("wall crawl left for a state the host does not run");
    }

    // ---- free run (HostFreeRun: the targeting batch after the hero's motion; HostMount: TransitionFreeRun from the
    // air states' Tm308 and SprintMount's chained mount; HostSprintMount: HeroStateSprintMount until its exits)

    FreeRunFrame freeRunFrameIn(const Mat4& hero) {
        FreeRunFrame f{};
        f.hero = hero;
        f.camera = camera();
        f.vel = moverVel(true);
        f.tm7c4 = st::TmGet<uint32_t>(tm(), 0x7c4);
        f.stick = input_->stickWorld(msm2::freerun::kStickArgs, &f.stickMag, nullptr, *this);
        const msm2::ledge::Hunter& h = perch_.hunter();
        f.paths = {h.lists[8], size_t(h.count[8])};
        f.nearDropoff = msm2::abilities::WingsDropoffNear(dropoff_.state(), xyz(hero.r[3]), 7.0f, 5.0f);
        f.indoor = false;  // STAND-IN: no interiors in the host (0x14543b0)
        f.frame = frame_;
        return f;
    }

    MountFrame mountFrameIn() {
        st::TransitionManager& t = tm();
        const uint8_t* tb = reinterpret_cast<const uint8_t*>(&t);
        MountFrame f{};
        f.in.pos = st::TmGet<Vec3>(t, 0x710);
        f.in.f700 = st::TmGet<Vec3>(t, 0x700);
        f.in.f7c0 = static_cast<uint32_t>(t.f7c0);
        f.in.f7c4 = st::TmGet<uint32_t>(t, 0x7c4);
        f.in.f7d4 = t.f7d4;
        f.in.f7e8 = st::TmGet<float>(t, 0x7e8);
        f.in.f7ff = tb[0x7ff];
        f.in.f802 = tb[0x802];
        f.in.fa0 = st::TmGet<double>(t, 0xa0);
        f.in.now = now_;
        f.in.g181c = airTun_->stickMin;
        f.in.hunter = true;
        f.in.f1c0 = cacheF1c0();
        f.input = input_.get();
        f.rng = rng_;
        f.hero = xf_;
        // STAND-IN: the host graph has no foot locators 0x6c8e2082 / 0x96811de1; both at the feet origin, so the
        // free-run launch clip is always 0xf57f8c6e.
        f.footL = f.footR = {0.0f, 0.0f, 0.0f};
        f.dropoff = &dropoff_.state();
        f.a98 = reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(&t) + 0xa98);
        return f;
    }

    SprintMountFrame sprintMountFrameIn() {
        SprintMountFrame f{};
        f.now = now_;
        f.frameDt = dt_;
        f.dt = dt_;
        f.inputDt = inputDt_;
        f.frame = frame_;
        f.hero = xf_;
        std::memcpy(&f.moverRadius, mover_ + 0x78, 4);
        f.moverUp = kUp;  // STAND-IN for MoverStandard vf17: the host's movers stand upright
        std::memcpy(&f.moverF6dc, mover_ + 0x6dc, 4);
        std::memcpy(&f.mover.pos, mover_ + 0x2d4, 12);
        std::memcpy(&f.mover.normal, mover_ + 0x2e0, 12);
        std::memcpy(&f.mover.up, mover_ + 0x2ec, 12);
        std::memcpy(&f.mover.offset, mover_ + 0x304, 12);
        std::memcpy(&f.mover.prev, mover_ + 0x3c4, 12);
        std::memcpy(&f.mover.dt, mover_ + 0x44c, 4);
        f.mover.f716 = mover_[0x716];
        f.camera = camera();
        f.dropoff = &dropoff_.state();
        f.tm = &tm();
        f.input = input_.get();
        f.inputHost = this;
        f.world = world_;
        f.moverImage = mover_;
        f.tracker = &tracker();
        return f;
    }

    // STAND-IN for HeroStateRun's layer 0 while the ground is GTA's (gtaGround: enterRequested from enter()) or the
    // request came from a hosted non-ground state (traversal-only mode). Run plays Move (0xdfaef7c8), the class the
    // mount's clip pick reads (SprintMountPick::prev). On GTA's ground it is requested even when the last hosted state
    // was Idle or Run (move_ Ground): the graph's layer 0 had emptied while GTA ran (handoff1-20261005-201946 air_tricks
    // 8955: "no clip playing on layer 0" at a mount 46 frames after the hand-back).
    void groundRunLayer(bool gtaGround) {
        if (handBackOnGround_ && (gtaGround || move_ != Move::Ground)) anim_.heroGraph().Request(0xdfaef7c8, 0.0f);
    }

    // The request frame: the air OnExit is not hosted; SprintMount's OnEnters and batches run this frame.
    void sprintMountEnter() {
        move_ = Move::SprintMount;
        afterZip_ = false;
        air_.stateChanged(now_);
        mountNext_ = MountNext::None;
        if (sprintMountVault_) {
            stateChange(ZipState::SprintMountToVault);
            ledgeMotion(sprintMount_->enter(vaultReq_, sprintMountFrameIn(), sprintMountHost_, sprintMountCam_));
            return;
        }
        stateChange(ZipState::SprintMount);
        ledgeMotion(sprintMount_->enter(sprintMountReq_, sprintMountFrameIn(), sprintMountHost_, sprintMountCam_));
    }

    void sprintMountFrame() {
        HostScaledLedge::Motion m;
        if (sprintMount_->frame(sprintMountFrameIn(), sprintMountHost_, sprintMountCam_, &m)) {
            ledgeMotion(m);
            return;
        }
        mountExit();
    }

    VaultDismountFrame vaultDismountFrameIn() {
        return {now_, dt_, frame_, xf_, camera(), mover_[0x716], &tm(), world_, mover_, &tracker(), &trackerHost_};
    }

    void vaultDismountEnter() {
        move_ = Move::VaultDismount;
        stateChange(ZipState::VaultDismount);
        const VaultDismountReq& r = vaultDismountReq_;
        const VaultDismountFrame f = vaultDismountFrameIn();
        vaultDismount_->enter(r.anim, r.radius, r.bits, r.hasDir ? &r.dir : nullptr, f, vaultDismountCam_);
        animAdvance();
        ledgeMotion(vaultDismount_->motion(f, vaultDismountCam_));
    }

    void vaultDismountFrame() {
        const VaultDismountFrame f = vaultDismountFrameIn();
        if (!vaultDismount_->check(f, vaultDismountHost_, vaultDismountCam_)) {
            animAdvance();
            ledgeMotion(vaultDismount_->motion(f, vaultDismountCam_));
            return;
        }
        mountExit();
    }

    // The exit SprintMount's or VaultDismount's CheckTransitions took.
    void mountExit() {
        const MountNext next = mountNext_;
        mountNext_ = MountNext::None;
        air_.stateChanged(now_);
        switch (next) {
            case MountNext::Ground:
                groundEnter();
                return;
            case MountNext::Fall: {
                AirFrame af = airFrame();
                af.vel = mountFallVel_;
                air_.enterFall(af, nullptr);
                move_ = Move::Fall;
                stateChange(ZipState::Fall);
                airMotion();
                return;
            }
            case MountNext::Jump:
                move_ = Move::Jump;
                stateChange(ZipState::Jump);
                air_.enterJumpData(groundJump_.type, groundJump_, airFrame());
                airMotion();
                return;
            case MountNext::Mount:
                sprintMountEnter();
                return;
            case MountNext::PointLaunch:
                launchEnter();
                return;
            case MountNext::Down:
                downEnter(true);
                return;
            case MountNext::Perch:
                beam_.requestedEntry(beamFrameIn(), beamHost_);
                perchEntered();
                return;
            case MountNext::VaultDismount:
                vaultDismountEnter();
                return;
            case MountNext::None: break;
        }
        throw std::runtime_error("mount left for a state the host does not run");
    }

    void ledgeMotion(const HostScaledLedge::Motion& m) {
        disp_ = m.step;
        if (m.facing.x != 0.0f || m.facing.z != 0.0f) forward_ = normalized(Vec3{m.facing.x, 0, m.facing.z});
        setActor(pos_, forward_);
    }

    // ---- ledge grab (HostScaledLedge, then HostLedgeVault or the over-ledge jump)

    ScaledLedgeFrame scaledLedgeFrameIn() {
        ScaledLedgeFrame f{};
        f.dt = dt_;
        f.frame = frame_;
        f.hero = xf_;
        std::memcpy(&f.moverRadius, mover_ + 0x78, 4);
        f.tm = &tm();
        f.sprint = input_->analogAbove(kActSprint, 0.0f);
        f.world = world_;
        f.moverImage = mover_;
        f.tracker = &tracker();
        f.now = now_;
        f.targeting = &freeRun_.state();
        return f;
    }

    // The request frame: the air OnExit is not hosted; ScaledAnimToLedge's OnEnters and batches run this frame.
    void scaledLedgeEnter(const st::ScaledLedgeJumpData& r, bool jump) {
        const st::ScaledLedgeJumpData req = r;
        move_ = Move::ScaledLedge;
        afterZip_ = false;
        air_.stateChanged(now_);
        stateChange(jump ? ZipState::ScaledLedgeJump : ZipState::ScaledLedge);
        camTarget_.stateChange();
        const ScaledLedgeFrame f = scaledLedgeFrameIn();
        scaledLedge_->enter(req, jump, f, sprintMountCam_);
        animAdvance();
        ledgeMotion(scaledLedge_->motion(f, sprintMountCam_));
    }

    void scaledLedgeFrame() {
        const ScaledLedgeFrame f = scaledLedgeFrameIn();
        ledgeNext_ = LedgeNext::None;
        const ScaledLedgeExit exit = scaledLedge_->check(f, sprintMountCam_, scaledLedgeExits_);
        if (exit == ScaledLedgeExit::None) {
            animAdvance();
            ledgeMotion(scaledLedge_->motion(f, sprintMountCam_));
            return;
        }
        air_.stateChanged(now_);
        switch (exit) {
            case ScaledLedgeExit::OverLedge: {
                const ScaledLedgeTrackerBlend& b = scaledLedge_->trackerBlend();
                msm2::tracker::SetReleaseBlend(tracker(), trackerHost_, b.release[0], b.release[1]);
                msm2::tracker::SetJumpBlend(tun_->trk, timersHost_, b.jump[0], b.jump[1]);
                msm2::tracker::SetF3d0(tun_->trk, timersHost_, b.f3d0);
                msm2::tracker::SetF3d8(tun_->trk, timersHost_, b.f3d8);
                overLedge_.requested(scaledLedge_->overLedge());
                move_ = Move::Jump;
                stateChange(ZipState::JumpOverLedge);
                air_.enterOverLedge(overLedge_, airFrame(), *ledges_, camera_, camera_.managerBytes());
                airMotion();
                return;
            }
            case ScaledLedgeExit::ScaledLedge:
                scaledLedgeEnter(scaledLedge_->request(), false);
                return;
            case ScaledLedgeExit::LedgeVault:
                move_ = Move::LedgeVault;
                stateChange(ZipState::LedgeVault);
                camTarget_.stateChange();
                vaultNext_ = VaultNext::None;
                ledgeVault_->enter(scaledLedge_->ledgeVault(), ledgeVaultCam_, tracker(), now_);
                animAdvance();
                ledgeMotion(ledgeVault_->motion(dt_, xf_, mover_));
                return;
            case ScaledLedgeExit::Fall: {
                AirFrame af = airFrame();
                af.vel = {0.0f, 0.0f, 0.0f};
                air_.enterFall(af, nullptr);
                move_ = Move::Fall;
                stateChange(ZipState::Fall);
                airMotion();
                return;
            }
            case ScaledLedgeExit::Taken:
                switch (ledgeNext_) {
                    case LedgeNext::WallRun: wallRunEnter(false); return;
                    case LedgeNext::Mount: sprintMountEnter(); return;
                    case LedgeNext::Down: downEnter(true); return;
                    case LedgeNext::None: break;
                }
                break;
            case ScaledLedgeExit::BeamIdle:
            case ScaledLedgeExit::None: break;
        }
        throw std::runtime_error("scaled ledge left for a state the host does not run");
    }

    struct ScaledLedgeExitsImpl final : ScaledLedgeExits {
        Ported* o = nullptr;
        bool wallRun() override {
            if (!o->wallRun_->request(3, nullptr, 0, 0.0f, o->wallRunFrameIn(), o->wallRunHost_)) return false;
            o->ledgeNext_ = LedgeNext::WallRun;
            return true;
        }
        bool sprintMount() override {
            if (!o->mount_.freeRunLaunch(true, false, false, false, false)) return false;
            o->ledgeNext_ = LedgeNext::Mount;
            return true;
        }
        bool jumpDown(const st::JumpDownParams& p) override {
            if (!o->jumpDownFromLedge(p)) return false;
            o->ledgeNext_ = LedgeNext::Down;
            return true;
        }
    };

    void ledgeVaultFrame() {
        if (!ledgeVault_->check(ledgeVaultExits_, ledgeVaultCam_)) {
            animAdvance();
            ledgeMotion(ledgeVault_->motion(dt_, xf_, mover_));
            return;
        }
        air_.stateChanged(now_);
        switch (vaultNext_) {
            case VaultNext::GroundJump:
                move_ = Move::Jump;
                stateChange(ZipState::Jump);
                air_.enterJumpData(groundJump_.type, groundJump_, airFrame());
                airMotion();
                return;
            case VaultNext::Ground:
                groundEnter();
                return;
            case VaultNext::None: break;
        }
        throw std::runtime_error("ledge vault left for a state the host does not run");
    }

    struct LedgeVaultExitsImpl final : LedgeVaultExits {
        Ported* o = nullptr;
        bool groundJump() override {
            float gap;
            std::memcpy(&gap, o->mover_ + 0x6dc, 4);
            const st::GroundJumpWorld w{false, o->mover_[0x45c] != 0, gap, o->trkF(0x2fc), o->airTun_->stickMin,
                                        o->air_.jumpTemplate(kJumpGround).typeId, 0};
            const bool taken = st::TransitionGroundJump(o->tm(), 0, 0, nullptr, nullptr, 0.2f, w, o->groundEnv_);
            o->groundJumpReq_ = false;
            if (!taken) return false;
            o->vaultNext_ = VaultNext::GroundJump;
            return true;
        }
        // TM +0x70 TransitionRun(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
        bool run() override {
            if (!o->groundRequestRun({1, false, false, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f}))
                return false;
            o->vaultNext_ = VaultNext::Ground;
            return true;
        }
        // TM +0x68 TransitionIdle(1, 0, 0, 0, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
        bool idle() override {
            if (!o->groundRequestIdle({true, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false,
                                       0.0f, false}))
                return false;
            o->vaultNext_ = VaultNext::Ground;
            return true;
        }
    };

    // cm +0x80 / +0x84 / +0xd0 are the target's src.mode / release / flags.
    struct LedgeVaultCameraImpl final : LedgeVaultCamera {
        Ported* o = nullptr;
        void enter() override {
            msm2::camera::CameraTargetSource& s = o->camTarget_.state().src;
            s.flags |= 0xa0;
            s.mode = 1;
            s.release = 2;
        }
        void exit() override { o->camTarget_.state().src.flags &= 0x5f; }
    };

    // ---- ledge drop: TransitionJumpDownFromLedge 0x1113f00's requests (HostPivotDismount, AirDriver::enterDismount)

    // STAND-IN: no [cache+0x128] +0x68 lock in the host. The request type ids are unread by the pivot and dismount
    // hosts.
    st::JumpDownWorld jumpDownWorld() {
        return {true, true, true, 0, dropoff_.state().aheadDist, airTun_->stickMin, now_, 0, 0};
    }
    // TM +0x320; a request sets downNext_ for downEnter(). The dive off a high drop is a ground jump request.
    bool jumpDownFromLedge(const st::JumpDownParams& p) {
        if (!st::TransitionJumpDownFromLedge(tm(), p, jumpDownWorld(), freeRunLaunchEnv_)) return false;
        if (groundJumpReq_) {
            groundJumpReq_ = false;
            downNext_ = DownNext::DiveOff;
        } else if (downNext_ == DownNext::None) {
            downNext_ = DownNext::Mount;  // its env.Mount took a SprintMount request
        }
        return true;
    }

    // inStep: false in enter(), whose step() runs the frame's motion.
    void downEnter(bool inStep) {
        const DownNext next = downNext_;
        downNext_ = DownNext::None;
        if (next == DownNext::Pivot) {
            pivotEnter();
            pivotEntry_ = !inStep;
            return;
        }
        if (next == DownNext::Mount) {
            sprintMountEnter();
            return;
        }
        air_.stateChanged(now_);
        if (next == DownNext::Dismount)
            air_.enterDismount(dismountReq_, airFrame(), lock_);
        else if (next == DownNext::DiveOff)
            air_.enterJumpData(groundJump_.type, groundJump_, airFrame());
        else
            throw std::logic_error("ledge drop entry without a request");
        move_ = Move::Jump;
        stateChange(ZipState::Jump);
        if (inStep) airMotion();
    }

    PivotDismountFrame pivotFrameIn() { return {xf_, surfaces_.displacement(), dt_, dt_, mover_}; }

    void pivotEnter() {
        move_ = Move::PivotDismount;
        afterZip_ = false;
        air_.stateChanged(now_);
        pivot_ = std::make_unique<HostPivotDismount>(anim_);
        pivotEntryMotion_ = pivot_->enter(pivotReq_, pivotFrameIn(), pivotHost_);
        pivotMotion(pivotEntryMotion_);
    }

    void pivotFrame() {
        if (pivotEntry_) {
            pivotEntry_ = false;
            pivotMotion(pivotEntryMotion_);
            return;
        }
        HostPivotDismount::Motion m;
        if (pivot_->frame(pivotFrameIn(), pivotHost_, &m)) {
            pivotMotion(m);
            return;
        }
        downEnter(true);
    }

    void pivotMotion(const HostPivotDismount::Motion& m) {
        disp_ = m.disp;
        if (m.facing.x != 0.0f || m.facing.z != 0.0f) forward_ = normalized(Vec3{m.facing.x, 0, m.facing.z});
        setActor(pos_, forward_);
    }

    struct PivotDismountHostImpl final : PivotDismountHost {
        Ported* o = nullptr;
        bool swim(uint32_t arg, bool forced, const uint8_t* data) override { return o->swim(arg, forced, data); }
        void animAdvance() override { o->animAdvance(); }
        void cameraModes() override {
            msm2::camera::CameraTargetSource& src = o->camTarget_.state().src;
            src.mode = 1;
            src.release = 2;
        }
        void freeRunEnter() override { o->freeRun_.state().perched = 1; }
        bool jumpDown(const st::JumpDownParams& p) override { return o->jumpDownFromLedge(p); }
    };

    struct MountHostImpl final : MountHost {
        Ported* o = nullptr;
        bool requestVault(const st::VaultRequest& r) override {
            o->vaultReq_ = r;
            o->sprintMountVault_ = true;
            return true;
        }
        bool requestSprintMount(const st::SprintMountRequest& r) override {
            o->sprintMountReq_ = r;
            o->sprintMountVault_ = false;
            return true;
        }
        int vaultVariants(uint32_t anim, uint8_t out[0x14]) override {
            return VaultVariants(o->anim_.heroGraph(), o->tun_->animVars, anim, out);
        }
    };

    struct SprintMountHostImpl final : SprintMountHost {
        Ported* o = nullptr;
        void animAdvance() override { o->animAdvance(); }
        // TM +0x68 TransitionIdle(0, 0, 0, anim != 0, anim, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
        bool idle(uint32_t anim) override {
            if (!o->groundRequestIdle({false, false, false, anim != 0, anim, nullptr, 1.0f, false, false, false, false,
                                       0.0f, false}))
                return false;
            o->mountNext_ = MountNext::Ground;
            return true;
        }
        // TM +0x70 TransitionRun(type, 0, 1, anim != 0, anim, anim, 0x6c5e4010, 0.01, 0, 0, 0.0)
        bool move(uint32_t type, uint32_t anim) override {
            if (!o->groundRequestRun({int32_t(type), false, true, anim != 0, anim, anim, 0x6c5e4010, 0.01f, false, 0, 0.0f}))
                return false;
            o->mountNext_ = MountNext::Ground;
            return true;
        }
        // TM +0xb0 0x1103dc0: with a = 0 only when -0.07 > MoverStandard +0x6dc; the host's Fall entry is forced.
        bool fall(const Vec3& vel, bool a) override {
            float gap;
            std::memcpy(&gap, o->mover_ + 0x6dc, 4);
            if (!a && !(-0.07f > gap)) return false;
            o->mountFallVel_ = vel;
            o->mountNext_ = MountNext::Fall;
            return true;
        }
        bool jump(uint8_t a, uint32_t b, const Vec3& dir, const st::SwingJumpData* jd) override {
            float gap;
            std::memcpy(&gap, o->mover_ + 0x6dc, 4);
            const st::GroundJumpWorld w{false, o->mover_[0x45c] != 0, gap, o->trkF(0x2fc), o->airTun_->stickMin,
                                        o->air_.jumpTemplate(kJumpGround).typeId, 0};
            const bool taken = st::TransitionGroundJump(o->tm(), a, b, &dir, jd, 0.2f, w, o->groundEnv_);
            o->groundJumpReq_ = false;
            if (!taken) return false;
            o->mountNext_ = MountNext::Jump;
            return true;
        }
        bool jumpDown(const st::JumpDownParams& p) override {
            if (!o->jumpDownFromLedge(p)) return false;
            o->mountNext_ = MountNext::Down;
            return true;
        }
        // Data 0x12e5f60 with +0x46 |= 0x40, +0x48 anim, +0x4c var, +0x50 speed, +0x58 8.
        bool jumpLand(uint32_t anim, float var, float speed) override {
            st::JumpLandData d = st::MakeJumpLandData(0);
            d.run05[0x46 - 5] |= 0x40;
            d.anim = anim;
            d.fallDist = var;
            d.vy = speed;
            d.type = 8;
            o->ground_->request(d);
            o->mountNext_ = MountNext::Ground;
            return true;
        }
        bool vaultDismount(uint32_t anim, float radius, uint8_t bits, const Vec3* dir) override {
            o->vaultDismountReq_ = {anim, radius, bits, dir != nullptr, dir ? *dir : Vec3{}};
            o->mountNext_ = MountNext::VaultDismount;
            return true;
        }
        bool freeRunLaunch(bool a, bool b) override {
            if (!o->mount_.freeRunLaunch(false, a, b, true, false)) return false;
            o->mountNext_ = MountNext::Mount;
            return true;
        }
        bool webZip(uint32_t flags) override {
            if (!o->webZipLaunch(flags)) return false;
            o->mountNext_ = MountNext::PointLaunch;
            return true;
        }
        bool beamIdle(uint64_t ledge, float t, uint32_t anim) override {
            if (!o->beam_.idleRequest(o->beamFrameIn(), ledge, t, anim, 0x10, 0.0f, o->beamHost_)) return false;
            o->mountNext_ = MountNext::Perch;
            return true;
        }
    };

    // The HeroCameraManager calls of SprintMount, its vault and ScaledAnimToLedge on the host camera.
    struct SprintMountCameraImpl final : SprintMountCamera {
        Ported* o = nullptr;
        Vec3 enter(bool motion) override {
            msm2::camera::CameraTargetSource& s = o->camera_.targetState().src;
            s.flags |= 0xa0;
            if (!motion) {
                o->camera_.targetMode(1, 2);
                return {};
            }
            const Vec3 start = o->camera_.targetLastPos();
            o->camera_.targetMode(3, 2);
            o->camTarget_.at(start, 0x19);
            return start;
        }
        void blend(float rate) override {
            o->camera_.forceMode(6, 1);
            o->camera_.controller().e4c = rate;
        }
        void exit() override {
            o->camera_.targetState().src.flags &= 0x5f;
            o->camera_.clearMode(1);
        }
        void move(const Vec3& p) override {
            o->camTarget_.at(p, 1);
            o->camera_.reset(o->camWorld_);
        }
        void collision(bool on) override { o->camCollision_ = on; }
        uint32_t handle() override { return o->camera_.slotHandle(0); }
        void release() override { o->camera_.clearSlot(0, false); }
        void targetAt(const Vec3& p) override { o->camTarget_.at(p, 1); }
        bool facingUpdate(uint32_t h, const Vec3& dir) override { return o->cameraFacingUpdate(h, dir); }
        uint32_t facingCreate(const Vec3& dir) override { return o->cameraFacingCreate(dir); }
    };

    struct SlingshotCameraImpl final : SlingshotCamera {
        Ported* o = nullptr;
        void blockIn(float gain, float damp, float speed) override {
            o->camera_.blockIn(o->camTun_->sling_cfg, gain, damp, speed);
        }
        uint32_t settle(const msm2::camera::CameraSettleDesc& d) override { return o->camera_.settleSlot(0, d, o->now_); }
        void settleDir(uint32_t h, const Vec3& dir) override { o->cameraFacingUpdate(h, dir); }
        void release() override { o->camera_.clearSlot(0, false); }
        void blockOut(float gain, float damp, float speed, float delay) override {
            o->camera_.blockOut(gain, damp, speed, delay);
        }
        void shake() override {
            msm2::camera::CameraTargetBlender_Lead(o->camera_.blender(), 30.0f, 0.0f);
            msm2::camera::CameraTargetBlender_Lead(o->camera_.blender(), 12.0f, 3.0f);
        }
    };

    // 0x29bd7b0(h) resolves to a FollowModifierTargetFacing: 0x9ad7c0 (its direction).
    bool cameraFacingUpdate(uint32_t h, const Vec3& dir) {
        HostSettle* s = camera_.settle(h);
        if (!s) return false;
        s->m.tf.vel_dir = dir;
        return true;
    }

    // 0x105fce0(cm, &h, 0, d) with SprintMount's and VaultDismount's settle (0x131c7d6, 0x133e961).
    uint32_t cameraFacingCreate(const Vec3& dir) {
        msm2::camera::CameraSettleDesc d{};
        d.dir = dir;
        d.acc = d.dec = 360.0f;
        d.vmax = 720.0f;
        d.tolerance = 0.5f;
        d.min_active = d.delay = d.timer = -1.0f;
        return camera_.settleSlot(0, d, now_);
    }

    // HeroStateVaultDismountLocal's exits (0x133e050), taken as SprintMount's (mountExit).
    struct VaultDismountHostImpl final : VaultDismountHost {
        Ported* o = nullptr;
        // TM +0x68 TransitionIdle(0, 0, 0, anim != 0, anim or -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
        bool idle(uint32_t anim) override {
            if (!o->groundRequestIdle({false, false, false, anim != 0, anim ? anim : 0xffffffffu, nullptr, 1.0f, false,
                                       false, false, false, 0.0f, false}))
                return false;
            o->mountNext_ = MountNext::Ground;
            return true;
        }
        // TM +0x70 TransitionRun(type, 0, 0, 0, anim, anim, 0x6c5e4010, 0.0, 0, 0, 0.0)
        bool move(uint8_t type, uint32_t anim) override {
            if (!o->groundRequestRun({type, false, false, false, anim, anim, 0x6c5e4010, 0.0f, false, 0, 0.0f}))
                return false;
            o->mountNext_ = MountNext::Ground;
            return true;
        }
        bool strafe(bool) override { return false; }  // STAND-IN: HeroStateStrafeStand is not hosted
        bool fall() override { return o->sprintMountHost_.fall({0.0f, 0.0f, 0.0f}, true); }
        // Data 0x1365e90 with +0x40 -5, +0x44 1, +0x48 anim, +0x4c byte 1, +0x33 f33.
        bool landIdle(uint32_t anim, uint8_t f33) override {
            st::JumpLandIdleData d = st::MakeJumpLandIdleData(0);
            d.vy = -5.0f;
            d.fallDist = 1.0f;
            d.anim = anim;
            d.type = 1;
            d.idle.stance = int8_t(f33);
            o->ground_->request(d);
            o->mountNext_ = MountNext::Ground;
            return true;
        }
        // Data 0x12e5f60 with +0x46 |= 0x40, +0x48 anim, +0x4c 1, +0x50 -5, +0x58 byte 1, +0x45 f45.
        bool land(uint32_t anim, uint8_t f45) override {
            st::JumpLandData d = st::MakeJumpLandData(0);
            d.run05[0x46 - 5] |= 0x40;
            d.anim = anim;
            d.fallDist = 1.0f;
            d.vy = -5.0f;
            d.type = 1;
            st::JumpLandF45(d) = f45;
            o->ground_->request(d);
            o->mountNext_ = MountNext::Ground;
            return true;
        }
    };

    // The HeroCameraManager calls of VaultDismount on the host camera.
    struct VaultDismountCameraImpl final : VaultDismountCamera {
        Ported* o = nullptr;
        Vec3 target() override { return xyz(o->camTarget_.matrix().r[3]); }
        void enter() override { o->camera_.targetMode(3, 2); }
        void targetAt(const Vec3& p, bool blend) override { o->camTarget_.at(p, blend); }
        uint32_t handle() override { return o->camera_.slotHandle(0); }
        void release() override { o->camera_.clearSlot(0, false); }
        bool facingUpdate(uint32_t h, const Vec3& dir) override { return o->cameraFacingUpdate(h, dir); }
        uint32_t facingCreate(const Vec3& dir) override { return o->cameraFacingCreate(dir); }
    };

    // ---- perch (HostBeam: TransitionPerch from the air checks, TransitionBeamIdle from the point launch,
    // HeroStatePerchEnter, HeroStateBeamIdle, HeroStateBeamIdleChargeJump and HeroStateBeamMove)

    // AimAngleGeneratorLocal's component batches, the frame step 0xf67600 and the update 0xf67590, ahead of the states,
    // which update it again (dev/aim-crawl2: the batch update came first in all 744 frames).
    // The aim batch 0x10461a0 -> 0x104d500 -> 0x104c100 before the hero states (its order against the other hero
    // components: aim_mode.spec's aimm_upd in the next test set). The host camera is the camera system's active camera
    // once GTA's view, held for the entry blend, has been handed over.
    void aimManagerFrame() {
        aimMgr_.frame({dt_, inputDt_, now_, input_.get(), &lock_, macro(), !externalCamera_.has_value(),
                       perch_.targeting().Lock, cam_, xf_, world_},
                      aimMgrHost_);
    }

    void aimFrame() {
        aim_.frame((macro() & 0x4000) != 0, moverFull().refUp);
        aim_.update({dt_, xf_, cam_, input_.get(), this});
    }

    BeamFrame beamFrameIn() {
        hostMover_.actor = xf_;
        hostMover_.frameDt(dt_);
        BeamFrame f{};
        f.now = now_;
        f.dt = dt_;
        f.inputDt = inputDt_;
        f.hero = xf_;
        f.moverVel = moverVel(true);
        // STAND-IN: HeroCameraManager vf+0x90 / +0x98 are 0.
        f.cameraMatrix = cam_;
        f.aim = &aim_;
        f.tm = &tm();
        f.input = input_.get();
        f.inputHost = this;
        f.world = world_;
        f.hunter = &perch_.hunter();
        f.moverRadius = heroMover_.capsule.radius;
        f.tracker = &tracker();
        f.moverImage = mover_;
        f.moverEnv = &hostMover_;
        f.camera = &camera_.controller();
        f.shakes = &shakes_;
        f.stickMin = airTun_->stickMin;
        return f;
    }

    // The entry ran the perch state's OnEnter and batches this frame (the old state's OnExit is not hosted).
    void perchEntered() {
        move_ = Move::Perch;
        afterZip_ = false;
        air_.stateChanged(now_);
        beamState_ = HostBeam::State::None;
        perchPose();
    }

    void perchFrame() {
        beamNext_ = BeamNext::None;
        if (beam_.frame(beamFrameIn(), beamHost_)) {
            perchPose();
            return;
        }
        const BeamNext next = beamNext_;
        beamNext_ = BeamNext::None;
        switch (next) {
            case BeamNext::Dodge:
                air_.stateChanged(now_);
                dodgeEnter();
                return;
            case BeamNext::Jump:
                air_.stateChanged(now_);
                move_ = Move::Jump;
                stateChange(ZipState::Jump);
                air_.enterJumpData(beamJump_.type, beamJump_, airFrame());
                airMotion();
                return;
            case BeamNext::Fall: {
                air_.stateChanged(now_);
                AirFrame af = airFrame();
                af.vel = beamFallVel_;
                air_.enterFall(af, nullptr);
                move_ = Move::Fall;
                stateChange(ZipState::Fall);
                airMotion();
                return;
            }
            case BeamNext::Zip: zipEnter(); return;
            case BeamNext::PointLaunch: launchEnter(); return;
            case BeamNext::Ground:
                air_.stateChanged(now_);
                groundEnter();
                return;
            case BeamNext::Down: downEnter(true); return;
            case BeamNext::None: break;
        }
        throw std::runtime_error("perch left for a state the host does not run");
    }

    // The perch state's pose is the hero's, as crawlPose.
    void perchPose() {
        const HostBeam::State st = beam_.state();
        if (st != beamState_) {
            stateChange(st == HostBeam::State::PerchEnter ? ZipState::PerchEnter
                              : st == HostBeam::State::BeamIdle ? ZipState::BeamIdle
                              : st == HostBeam::State::ChargeJump ? ZipState::BeamIdleChargeJump
                                                                : ZipState::BeamMove);
            beamState_ = st;
        }
        const Mat4& p = beam_.pose();
        disp_ = xyz(p.r[3]) - pos_;
        xf_ = p;
        xf_.r[3] = {pos_.x, pos_.y, pos_.z, 1};
        forward_ = pedForward(xf_);
    }

    struct BeamHostImpl final : BeamHost {
        Ported* o = nullptr;
        void animAdvance() override { o->animAdvance(); }
        bool groundJump(uint8_t type, uint32_t flags, const Vec3* dir, const st::SwingJumpData* d,
                        float window) override {
            float gap;
            std::memcpy(&gap, o->mover_ + 0x6dc, 4);
            const st::GroundJumpWorld w{false, false, gap, o->trkF(0x2fc), o->airTun_->stickMin,
                                        o->air_.jumpTemplate(kJumpGround).typeId, 0};
            return st::TransitionGroundJump(o->tm(), type, flags, dir, d, window, w, o->groundEnv_);
        }
        // TM +0xe0 TransitionJump(window, 0, 1, 0, 0, 0, -1, -1): the dodge button on a perch (kind 1: the
        // DodgeJumpFromPerch HeroStateJumpDodge, type 0x22).
        bool jump(float window) override {
            if (!o->dodgeJump(window, nullptr, 1, 0)) return false;
            o->beamNext_ = BeamNext::Dodge;
            return true;
        }
        bool fall(const Vec3& vel) override {
            o->beamFallVel_ = vel;
            o->beamNext_ = BeamNext::Fall;
            return true;
        }
        Zip webZip(uint32_t flags) override {
            switch (o->webZip(flags, 0)) {
                case WebZipResult::None: return Zip::None;
                case WebZipResult::Zip: o->beamNext_ = BeamNext::Zip; return Zip::Web;
                case WebZipResult::PointLaunch: o->beamNext_ = BeamNext::PointLaunch; return Zip::PointLaunch;
            }
            throw std::logic_error("web zip result");
        }
        void addLock(uint32_t index, uint32_t set, float time) override { o->addLock(index, set, time); }
        // The walk-off's HeroStateRun data (0x1204a40): constructor 0x1301d00, 0x1302190 (+0x33 speed, dword +0x37 type),
        // +0x3f speed, +0x43 0x13020c0(dir; the host's mover has no platform entity), flags 0; Run's OnEnter decodes +0x43.
        bool run(const st::BeamRunRequest& r) override {
            st::RunEnterData d = st::MakeRunEnterData();
            d.forcedTime = r.speed;
            d.forcedGait = int8_t(r.type);
            d.timer = r.speed;
            d.dir = msm2::UnitVectorUnpack(msm2::UnitVectorPack(r.dir));
            o->ground_->request(d);
            o->beamNext_ = BeamNext::Ground;
            return true;
        }
        // An LS path entity's packed id (index 0, serial = path index + 1) is its handle.
        void skipPerched(uint64_t handle, float time) override { o->zip_.skipTarget(uint32_t(handle), time); }
        bool groundFreeRun() override { return o->perchSideExit([&] { return o->groundFreeRunCheck(); }); }
        bool jumpDown(const st::JumpDownParams& p) override {
            return o->perchSideExit(
                [&] { return st::TransitionJumpDownFromLedge(o->tm(), p, o->jumpDownWorld(), o->freeRunLaunchEnv_); });
        }
        bool freeRunLaunch() override {
            return o->perchSideExit([&] { return o->mount_.freeRunLaunch(false, false, false, false, false); });
        }
        // The mover keeps the rates of the state before the perch.
        msm2::Mat3 turn(const Mat4& hero, const Vec3& facing, bool snap) override {
            for (int i = 0; i < 3; ++i) o->xf_.r[i] = hero.r[i];
            o->moverFacing(facing, snap);
            return {xyz(o->xf_.r[0]), xyz(o->xf_.r[1]), xyz(o->xf_.r[2])};
        }
    };

    // The perch's side exits run the ground's TM transitions: a ground jump request comes back as BeamNext::Jump
    // (GroundEnvImpl::RequestJump in Move::Perch), a pivot or dismount as downNext_, any other taken one is the
    // free-run mount's SprintMount / vault request.
    template <class F>
    bool perchSideExit(F&& transition) {
        downNext_ = DownNext::None;
        if (!transition()) return false;
        if (beamNext_ == BeamNext::Jump) return true;
        if (downNext_ == DownNext::None) downNext_ = DownNext::Mount;
        beamNext_ = BeamNext::Down;
        return true;
    }

    // ---- the swing kick's web line (HostKickWeb)

    // The WAM aim's window on the host: the MeleeAir windup and the kick.
    bool kickWebWindow() const { return move_ == Move::SwingKick || (move_ == Move::Jump && air_.windup()); }

    // The hero update's hunter and web line batches. MSM2 (dev/swingkick-web): batch A, the TweakSync batch (vf30, then
    // 0x125af80), batch B, the line batch; the hero matrix the batches read is the one the next frame starts from
    // (the WAM aim at frame N+1 equals batch B's at N), here the moved matrix, so batch A runs after the kick's step
    // (vf30 does not touch the hunter). A windup entered this frame gets the WAM aim before batch A.
    void kickWebFrame(const Mat4& moved) {
        kickWeb_.frame(moved, uint32_t(frame_));
        kickWeb_.batchA(dt_);
        if (move_ == Move::SwingKick) kick_.webPoint(kickFrameIn(), *world_);
        kickWeb_.batchB();
        kickWeb_.lineBatch(dt_);
        meleeWeb_.lineBatch(meleeWebFrame(moved), dt_);
        yankWeb_.lineBatch(yankWebFrame(moved), dt_);
        webStrike_.lineBatch(webStrikeFrameIn());
    }

    // ---- the air web strike (HostWebStrike: HeroStateWebLineFire, then HeroStateTraversalStrikeFlight), requested by
    // the air states' TM +0x260 and entered after the air driver's OnExit; it leaves for the melee move its TM +0x4f8
    // requested (HeroStateMeleeSynced, the windup or the kick) or for the fall.
    struct WebStrikeStance final : st::CombatLocationCalls {
        Ported& o;
        explicit WebStrikeStance(Ported& p) : o(p) {}
        bool Macro(uint32_t mask) override { return (o.macro() & mask) != 0; }
        // The actor's HeroStateBeamIdle component: the perch's idle processor (+0x1a8 bit 3 charge mode) while the
        // perch is in BeamIdle or its charge jump, else none.
        const uint8_t* BeamIdle() override {
            const HostBeam::State s = o.beam_.state();
            if (s != HostBeam::State::BeamIdle && s != HostBeam::State::ChargeJump) return nullptr;
            static uint8_t comp[0x1b0];
            comp[0x1a8] = uint8_t(o.beam_.idleProc().flags);
            return comp;
        }
        bool WallGrasp() override { return false; }
        float MoverF6dc() override { return o.moverFull().contactTime; }
    };
    // HeroRangedTargetProcessor's per-frame pipeline (the aim manager's update 0x1049290, rangedtarget.h) over the enemies the WAM lists, after the hero's input update (the
    // stick it reads) and before the hero states that read its picks.
    void rangedFrame(const std::vector<WorldPed>& peds) {
        HostRangedTarget::Frame f;
        f.now = now_, f.inputNow = inputNow_, f.dt = dt_, f.inputDt = float(inputDt_);
        f.hero = xf_, f.heroHandle = wam_->heroHandle(), f.mover = mover_, f.moverVelocity = moverVel(true);
        f.camera = cam_, f.cameraFov = viewFov_;
        f.stickDirection = st::TmGet<Vec3>(tm(), 0x760), f.stickAmount = tm().f7d4;
        f.world = world_;
        f.abilityLocked = [this](uint32_t id) { return msm2::abilitylock::Locked(lock_, id, now_); };
        f.buttonHold = [this](uint32_t h) { return msm2::input::ButtonDownTime(input_->cache(), h); };
        for (const WorldPed& p : peds) {
            const uint32_t handle = wam_->pedHandle(p.entity);
            const auto enemy = std::find_if(enemies_.begin(), enemies_.end(), [&](const WorldEnemy& e) { return e.entity == p.entity; });
            // Every enemy is a candidate (the user's rule); animals and peds the WAM does not list are not. [ours] The enemy list reaches kEnemyRadius (50 m) and the pick 60 m
            // (kWebStrikeReachScale): a ped listed farther out is a candidate too (the list holds no rider, World::peds).
            const float dx = p.m.r[3].x - xf_.r[3].x, dy = p.m.r[3].y - xf_.r[3].y, dz = p.m.r[3].z - xf_.r[3].z;
            const bool beyond = enemy == enemies_.end() && dx * dx + dy * dy + dz * dz > kEnemyRadius * kEnemyRadius;
            if (!handle || (enemy == enemies_.end() && !beyond)) continue;
            HostRangedTarget::Ped r;
            r.entity = p.entity, r.handle = handle, r.m = p.m, r.velocity = p.velocity;
            r.dead = p.dead, r.ragdoll = p.ragdoll, r.inAir = p.inAir, r.rider = !beyond && enemy->rider;
            r.boundsY = wam_->boundsCenterHeight(wam_->actorOf(handle));
            r.targetFlags = PedTargetFlags(p);
            f.peds.push_back(r);
        }
        ranged_->update(f);
    }
    WebStrikeFrame webStrikeFrameIn() {
        WebStrikeFrame f;
        f.now = now_;
        f.dt = dt_;
        f.frame = uint32_t(frame_);
        f.hero = xf_;
        f.mover = mover_;
        f.tm = &tm();
        f.input = input_.get();
        f.moverVel = moverVel(true);
        f.stance = [this] {
            WebStrikeStance s(*this);
            return st::CombatLocation(s);
        };
        f.camera = cam_;
        f.stickAmount = tm().f7d4;
        f.world = world_;
        f.wam = wam_.get();
        f.ranged = ranged_.get();
        f.anim = &anim_;
        f.ropes = &kickWebWorld_;
        f.hooks = &webStrikeHooks_;
        bool attached = false;
        if (strikeLinesKept_ && webWhip_.webPoint(&f.heldAt, &attached)) f.heldPed = webWhip_.carriedPed();
        return f;
    }
    // The air states' Y (HTM +0x260). [ours] With no ped for the line fire, the web throw of the vehicle the camera looks at, from the air as from the ground
    // (requestVehicleWhip); entered by airFrame after the air driver's OnExit (airWebWhipReq_).
    bool webLineFire() override {
        if (webStrike_.transition(webStrikeFrameIn())) return true;
        if (!requestVehicleWhip()) return false;
        airWebWhipReq_ = true;
        return true;
    }
    bool weaponFire(uint32_t flags) override { return webShooter_->transitionAir(webShooterFrameIn(), flags); }
    const st::AirFireData& airFireRequest() override { return webShooter_->airRequest(); }
    AirFireWeapon& airFireWeapon() override { return webShooter_->airWeapon(); }

    // ---- the web yank's kick throw (HostSyncedThrow: HeroStateSyncedThrow, requested by the web line fire's yank)

    SyncedThrowFrame syncedThrowFrameIn() {
        SyncedThrowFrame f;
        f.now = now_;
        f.dt = dt_;
        f.hero = xf_;
        f.anim = &anim_;
        f.guests = guests_;
        f.hooks = &syncedThrowHooks_;
        return f;
    }
    void syncedThrowEnter() {
        move_ = Move::SyncedThrow;
        afterZip_ = false;
        air_.stateChanged(now_);
        camTarget_.stateChange();
        hostMover_.actor = xf_;
        syncedThrow_.enter(syncedThrowFrameIn());
        animAdvance();
        syncedThrow_.step(syncedThrowFrameIn());
    }
    // CheckTransitions, then the batches after the graph advance; a request is entered after the state's OnExits.
    void syncedThrowFrame() {
        hostMover_.actor = xf_;
        kickNext_ = KickNext::None;
        if (!syncedThrow_.check(syncedThrowFrameIn())) {
            animAdvance();
            syncedThrow_.step(syncedThrowFrameIn());
            return;
        }
        syncedThrow_.exit(syncedThrowFrameIn());
        air_.stateChanged(now_);
        meleeNext();
    }

    // ---- the web whip and the web throw (HostWebWhip: HeroStateWebYankAndThrow, requested by the web line fire's yank on a ped, by a ground state's Y on a vehicle)

    WebWhipFrame webWhipFrameIn() {
        WebWhipFrame f;
        f.now = now_;
        f.dt = dt_;
        f.hero = xf_;
        f.world = world_;
        f.guests = guests_;
        f.hooks = &webWhipHooks_;
        f.anim = &anim_;
        f.perk = &webWhipPerk_;
        f.air = moverFull().contactTime < 0.0f;
        return f;
    }
    // The web throw of the vehicle the camera looks at (OURS: MSM2's own request of a throwable is HTM +0x270 0x110dd50 on its L1 + R1 target;
    // HostWebWhip::requestObject builds that request's state). As HTM +0x270 it asks for the button's press inside TM +0x9c (0x1056430) and consumes it when the state is
    // taken (0x1056b90); the ground and air states call their hook every frame. The state fires its own line and needs the button held through its prepare clip.
    bool requestVehicleWhip() {
        if (!input_->pressed(kActDash, st::TmGet<float>(tm(), 0x9c))) return false;
        const int vehicle = world_->aimedVehicle(cam_, moverFull().contactTime < 0.0f);
        if (!vehicle || !webWhip_.requestObject(webWhipFrameIn(), vehicle)) return false;
        input_->consume(kActDash, 0.0f, 0, false);
        return true;
    }
    // [ours] The hero in the air hangs for the whole move (the user, 2026-10-15: "when I do that in the air, lets say I jump off a ledge and then do the swing thing, it should
    // play it mid air, frozen for a moment"): the mover's vertical move is the state's (flags2 0x20: no gravity, its fall speed gone) and its placement the target's (0x80), the
    // pair the web line fire sets for its own hang (web_line_fire.cpp: 0x100000a0), re-asserted each frame until the state's OnExit clears them (0xffffff5f). When it ends he falls on
    // from where he hung, from rest (webWhipFrame).
    static constexpr uint32_t kWhipHangBits = 0xa0;
    void webWhipEnter() {
        move_ = Move::WebWhip;
        whipHang_ = moverFull().contactTime < 0.0f;
        whipNext_ = false;
        afterZip_ = false;
        air_.stateChanged(now_);
        camTarget_.stateChange();
        hostMover_.actor = xf_;
        webWhip_.enter(webWhipFrameIn());
        // [ours] The air throw of a ped is two-handed (MSM2's ThrowDown_Fire fires kBothHands, WebYank_Intro_2H raises both arms): the strike's line is the right hand's, the left hand's
        // is fired on the same manager as the arms come up, to the same ped.
        if (strikeLinesKept_ && webWhip_.airPerson()) webStrike_.startLine(webStrikeFrameIn(), 2);
        animAdvance();
        webWhip_.step(webWhipFrameIn());
    }
    void webWhipFrame() {
        hostMover_.actor = xf_;
        kickNext_ = KickNext::None;
        if (!webWhip_.check(webWhipFrameIn())) {
            if (whipHang_) moverFull().flags2 |= kWhipHangBits;
            animAdvance();
            webWhip_.step(webWhipFrameIn());
            return;
        }
        webWhip_.exit(webWhipFrameIn());
        air_.stateChanged(now_);
        if (std::exchange(whipHang_, false) && (kickNext_ == KickNext::Ground || kickNext_ == KickNext::GroundLeft)) {  // [ours] in the air: the fall goes on, no landing state
            AirFrame af = airFrame();
            af.vel = {0.0f, 0.0f, 0.0f};
            air_.enterFall(af, nullptr);
            move_ = Move::Fall;
            stateChange(ZipState::Fall);
            airMotion();
            return;
        }
        meleeNext();
    }

    // ---- the RB web shooter (HostWebShooter: HeroStateStationaryFire, requested through TM +0x688)

    WebShooterFrame webShooterFrameIn() {
        WebShooterFrame f;
        f.now = now_;
        f.dt = dt_;
        f.worldDt = rawStepDt_;
        f.frame = uint32_t(frame_);
        f.hero = xf_;
        f.camera = cam_;
        f.onGround = !(moverFull().contactTime < 0.0f);
        f.input = input_.get();
        f.attitude = uint32_t(attitude_.mode());
        f.aimType = uint8_t(aimMgr_.type());
        f.ranged = ranged_.get();
        f.world = world_;
        f.wam = wam_.get();
        f.anim = &anim_;
        f.hooks = &webShooterHooks_;
        f.guests = guests_;
        // TM +0x698's words: the mover's position, last position, platform displacement, dt and height (the air check's AirMover view).
        const st::AirMover& m = *reinterpret_cast<const st::AirMover*>(mover_);
        float height;
        std::memcpy(&height, mover_ + 0x6e0, 4);
        f.airMover = {m.pos, m.platDisp, m.prevPos, m.dt, height};
        f.heroGravity = tun_->heroGravity;
        f.tm801 = reinterpret_cast<const uint8_t*>(&tm())[0x801];
        return f;
    }
    void webFireEnter() {
        move_ = Move::WebFire;
        afterZip_ = false;
        air_.stateChanged(now_);
        camTarget_.stateChange();
        hostMover_.actor = xf_;
        webShooter_->enter(webShooterFrameIn());
        animAdvance();
        webShooter_->step(webShooterFrameIn());
    }
    // CheckTransitions, then the batches after the graph advance; a request is entered after the state's OnExits.
    void webFireFrame() {
        hostMover_.actor = xf_;
        kickNext_ = KickNext::None;
        if (!webShooter_->check(webShooterFrameIn())) {
            animAdvance();
            webShooter_->step(webShooterFrameIn());
            return;
        }
        webShooter_->exit(webShooterFrameIn());
        air_.stateChanged(now_);
        meleeNext();
    }
    void webStrikeEnter() {
        move_ = Move::WebStrike;
        afterZip_ = false;
        air_.stateChanged(now_);
        camTarget_.stateChange();
        webStrike_.enter(webStrikeFrameIn());
        animAdvance();
        webStrike_.step(webStrikeFrameIn());
    }
    void webStrikeFrame() {
        const HostWebStrike::Next n = webStrike_.check(webStrikeFrameIn());
        if (n == HostWebStrike::Next::None) {
            animAdvance();
            webStrike_.step(webStrikeFrameIn());
            return;
        }
        // The web throw of a ped is a yank base state: the line fire's lines stay on the ped (yankWebFrameStep ends them).
        strikeLinesKept_ = n == HostWebStrike::Next::Yank && whipNext_ && webWhip_.carriedPed() != 0;
        webStrike_.exit(webStrikeFrameIn(), strikeLinesKept_);
        air_.stateChanged(now_);
        if (n != HostWebStrike::Next::Yank && whipNext_) {  // the line fire went elsewhere: the whip's request is void
            whipNext_ = false;
            webWhip_.drop(webWhipFrameIn());
        }
        if (n == HostWebStrike::Next::Window) {
            meleeNext();
            return;
        }
        if (n == HostWebStrike::Next::Yank) {
            if (whipNext_) webWhipEnter();
            else syncedThrowEnter();
            return;
        }
        if (n == HostWebStrike::Next::Melee) {
            if (meleeReq_.synced) {
                syncedEnter();
            } else if (meleeReq_.air) {
                air_.enterWindup(airFrame(), *this);
                move_ = Move::Jump;
                stateChange(ZipState::Jump);
                airMotion();
            } else {
                kickEnter();
            }
            return;
        }
        AirFrame af = airFrame();
        air_.enterFall(af, nullptr);
        move_ = Move::Fall;
        stateChange(ZipState::Fall);
        airMotion();
    }

    // ---- swing kick (HeroStateMeleeTweakSync, HostSwingKick), entered from the AirDriver windup

    KickFrame kickFrameIn() {
        KickFrame f{};
        f.now = now_;
        f.dt = dt_;
        f.hero = xf_;
        std::memcpy(&f.mover.move, mover_ + 0x2bc, sizeof f.mover.move);
        std::memcpy(&f.mover.dt, mover_ + 0x450, 4);
        std::memcpy(&f.mover.normal, mover_ + 0x2ec, sizeof f.mover.normal);
        std::memcpy(&f.mover.f6dc, mover_ + 0x6dc, 4);
        f.moverVel = moverVel(true);
        f.stick = stickDir_;
        f.stickMag = stickMag_;
        f.web = &kickWeb_;
        f.wam = wam_.get();
        f.graph = &anim_.heroGraph();
        f.clip = &kickClip_;
        f.moverBytes = mover_;
        f.history = &history_;
        // TweakSync vf21 0x12565b0 (move flag 11): targeting +0x14ec0 zero, +0x14ec8..+0x14ee0 -1, +0x14ee4 0 (its low
        // byte; the rest is stack), +0x1503e 1.
        f.deliverDamage = [this] { wam_->deliverDamage(); };
        f.endMove = [this] { wam_->endMove(); };
        f.armDodgeToWall = [this] { zip_.dodgeWallArm({{0.0f, 0.0f, 0.0f}, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, -1.0f, 0, {}}); };
        return f;
    }

    enum class KickNext { None, Ground, GroundLeft, Windup, Kick, Dodge, Swing, Zip, PointLaunch, Perch, Grasp, WallRun,
                          LedgeGrab, DodgeToWall, Synced, WebFire, JumpToAir };
    // The melee state TM +0x168's last request names.
    KickNext meleeRequested() const {
        return meleeReq_.air ? KickNext::Windup : meleeReq_.synced ? KickNext::Synced : KickNext::Kick;
    }

    void kickEnter() {
        move_ = Move::SwingKick;
        afterZip_ = false;
        air_.stateChanged(now_);
        kickStart_ = true;
        camTarget_.stateChange();
        if (meleeReq_.air) throw std::logic_error("swing kick: entered on a HeroStateMeleeAir request");
        const msm2::wam::WamMove* km = wam_->move(meleeReq_.move);
        if (!km) throw std::logic_error("swing kick: its move does not resolve");
        kickCheck_.enter(xf_, meleeReq_.move, km->targets, km->targetCount);
        kick_.begin(kickFrameIn(), *world_, meleeReq_.data);
        kickMotion();
    }

    KickCheckFrame kickCheckFrameIn() {
        return {kick_.clipTime(), kick_.rate(), kick_.duration(), moverFull().contactTime, moverVel(true), xf_,
                st::TmGet<uint32_t>(tm(), 0x7c4)};
    }

    // The kick's CheckTransitions (HostKickCheck), before its step vf30 as in MSM2. A transition leaves the kick
    // (vf13 0x1256430, which clears targeting +0x1503e) for the state it requested.
    void kickFrame() {
        kickNext_ = KickNext::None;
        groundJumpReq_ = groundLaunchReq_ = groundMountReq_ = groundSlingReq_ = groundFallReq_ = groundMeleeReq_ = groundWebStrikeReq_ = groundWebWhipReq_ = false;
        groundWall_ = GroundWall::None;
        downNext_ = DownNext::None;
        hostMover_.actor = xf_;
        if (!kickCheck_.check(kickCheckFrameIn(), kick_.state(), uint32_t(wam_->move(kick_.state().move)->selector), kickHost_)) {
            kickMotion();
            return;
        }
        if (kickNext_ == KickNext::None) throw std::logic_error("swing kick: a transition without a hosted request");
        kick_.exit(kickFrameIn(), *world_);
        // vf13's ExitAnim: the hero graph's layer-0 rate back to 1 (0x28ce590) and 0x28cb150(anim, 0).
        anim_.graph().SetRate(1.0f, 0);
        anim_.graph().Restart(0);
        zip_.dodgeWallClear();
        air_.stateChanged(now_);
        meleeNext();
    }

    // The state a melee driver's CheckTransitions requested through KickHost (the kick's, HeroStateMeleeAirLocal's),
    // entered after that state's OnExit.
    void meleeNext() {
        switch (kickNext_) {
            case KickNext::None: break;
            case KickNext::Ground: groundEnter(); return;
            case KickNext::GroundLeft: groundLeft(); return;
            case KickNext::Windup:
                air_.enterWindup(airFrame(), *this);
                move_ = Move::Jump;  // HeroStateMeleeAir is a jump state (jump type 0x39)
                stateChange(ZipState::Jump);
                airMotion();
                return;
            case KickNext::Kick: kickEnter(); return;
            case KickNext::Synced: syncedEnter(); return;
            case KickNext::JumpToAir: jumpAirEnter(); return;
            case KickNext::WebFire: webFireEnter(); return;
            case KickNext::Dodge: dodgeEnter(); return;
            case KickNext::Swing:
                startSwing(*kickSwing_);
                swingMotion(dt_);
                return;
            case KickNext::Zip: zipEnter(); return;
            case KickNext::PointLaunch: launchEnter(); return;
            case KickNext::Perch:
                beam_.requestedEntry(beamFrameIn(), beamHost_);
                perchEntered();
                return;
            case KickNext::Grasp:
                crawl_->enterRequested(crawlFrameIn(), crawlHost_);
                crawlEntered();
                return;
            case KickNext::WallRun: wallRunEnter(false); return;
            case KickNext::LedgeGrab: ledgeGrabEnter(); return;
            case KickNext::DodgeToWall: dodgeWallEnter(); return;
        }
        throw std::logic_error("melee: request");
    }

    // TM +0xd0 TransitionDodgeToWall 0x11050c0 into HeroStateDodgeToWall (HostDodgeToWall): the swing kick's vf27 and
    // the dodges' vf12; the request waits in dodgeWallReq_ for the state's OnExit.
    struct DodgeWallEnv final : st::DodgeToWallEnv, st::CombatLocationCalls {
            Ported& o;
            explicit DodgeWallEnv(Ported& o) : o(o) {}
            bool TrackerTarget() override { return false; }  // the host never sets tracker +0xfc
            const st::DodgeWallBlock* Target() override { return o.zip_.dodgeWallTarget(*o.world_); }
            const st::DodgeWallBlock* ButtonTarget() override { return o.zip_.dodgeButtonTarget(*o.world_); }
            uint32_t Stance() override { return st::CombatLocation(*this); }  // 0xfb9650([cache+0x1f0])
            // GTA's walls are no entities: id 0 has no handle (0x34d2ae0: 0x34d2ea0 of no entity is 0).
            uint64_t Handle(uint32_t id) override {
                if (id != 0) throw std::logic_error("dodge to wall: an entity's wall on the host");
                return 0;
            }
            bool Request(const st::DodgeToWallData& d) override {
                o.dodgeWallReq_ = d;
                return true;
            }
            // 0xfb9650's reads: HeroMacroState vf12 0x3480020 (any bit), the actor's BeamIdle and WallGrasp
            // processors, mover +0x6dc. The kick and the dodges are no perch states: their macro has no 0x100000.
            bool Macro(uint32_t mask) override { return (o.macro() & mask) != 0; }
            const uint8_t* BeamIdle() override {
                throw std::logic_error("dodge to wall: the combat location's BeamIdle lookup outside a perch");
            }
            bool WallGrasp() override {
                return o.move_ == Move::WallCrawl && o.crawl_->state() == HostWallCrawl::State::Grasp;
            }
            float MoverF6dc() override { return o.moverFull().contactTime; }
    };
    bool transitionDodgeToWall() {
        DodgeWallEnv env(*this);
        return st::TransitionDodgeToWall(uint32_t(tm().f7c0), 0, env);
    }
    // TM +0xd8 0x1105280(flags): the dodge button's wall (targeting block +0x14b60); the request waits in
    // dodgeWallReq_ for the requesting state's OnExit (groundLeft: dodgeWallEnter).
    bool transitionDodgeWallButton(uint8_t flags) {
        DodgeWallEnv env(*this);
        return st::TransitionDodgeWallButton(uint32_t(tm().f7c0), tm().f7d4, flags, 0, env);
    }
    struct DodgeRollHostImpl final : HostDodge::RollHost {
        Ported* o = nullptr;
        bool dodgeWallButton(uint8_t flags) override { return o->transitionDodgeWallButton(flags); }
    };

    // HostKickCheck's TM transitions over the host's states.
    struct KickHostImpl final : KickHost {
        Ported* o = nullptr;
        bool swim(uint32_t arg, bool forced, const uint8_t* data) override { return o->swim(arg, forced, data); }
        bool next(KickNext n) {
            o->kickNext_ = n;
            return true;
        }
        bool jumpPressed(float window) override { return o->input_->pressed(kActJump, window); }
        bool actionHeld(uint32_t action) override { return o->input_->analogAbove(action, 0.0f); }
        uint8_t aimType() override { return uint8_t(o->aimMgr_.type()); }
        void tmStamp() override { st::TmSet<float>(o->tm(), 0xb60, float(o->now_)); }
        bool dodgeToWall() override { return o->transitionDodgeToWall() && next(KickNext::DodgeToWall); }
        bool wallGrasp(float a, bool p3, float p4, uint8_t p5) override {
            o->crawlNext_ = CrawlNext::None;
            if (!o->crawl_->airGrasp(o->crawlFrameIn(), o->crawlHost_, a, p3, p4, p5)) return false;
            const CrawlNext n = o->crawlNext_;
            o->crawlNext_ = CrawlNext::None;
            if (n == CrawlNext::None) return next(KickNext::Grasp);
            if (n == CrawlNext::WallRunStart) return next(KickNext::WallRun);
            if (n == CrawlNext::LedgeGrab) return next(KickNext::LedgeGrab);
            if (n == CrawlNext::Fall) return false;  // the grasp's first crawl step took a fall: no grasp
            throw std::logic_error("swing kick: wall grasp exit " + std::to_string(int(n)));
        }
        bool fall(const Vec3& vel, bool force, const st::FallRequest* req) override {
            if (req) throw std::logic_error("swing kick: a fall request");  // 0x119fb80 and 0x11a0420 get no request
            return o->groundHost_.fall(vel, force, false) && next(KickNext::GroundLeft);
        }
        bool idle(const st::TransitionIdleArgs& a) override { return o->groundRequestIdle(a) && next(KickNext::Ground); }
        bool weaponFire() override {
            return o->webShooter_->transition(o->webShooterFrameIn(), 0) && next(KickNext::WebFire);
        }
        bool run(int32_t mode, bool a4) override {
            return o->groundRequestRun({mode, false, a4, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f}) &&
                   next(KickNext::Ground);
        }
        bool groundJump(uint8_t type, uint32_t flags, float window) override {
            return o->groundHost_.groundJump(type, flags, window) && next(KickNext::GroundLeft);
        }
        bool groundWebZip() override { return o->groundHost_.webZip(0x22, 0) && next(KickNext::GroundLeft); }
        // TM +0x6d0 TransitionPerch(0), on the ground as in the air.
        bool groundPerch() override { return airPerch(); }
        bool aimIdle(uint32_t anim) override {
            o->hostMover_.actor = o->xf_;
            return o->ground_->requestAimIdle(o->groundFrameIn(), anim, o->groundHost_) && next(KickNext::Ground);
        }
        bool airMelee() override {
            return o->meleeAttack() && next(o->meleeRequested());
        }
        bool melee(const st::WamAttack& q) override {
            return o->meleeTransition(q) && next(o->meleeRequested());
        }
        bool jumpToAirTarget(uint32_t target, uint32_t anim) override {
            return o->transitionJumpToAirTarget(target, anim) && next(KickNext::JumpToAir);
        }
        bool airRoll(float window, uint32_t flags) override {
            const HostDodge::RollResult r = o->dodge_.roll(o->dodgeFrameIn(false, false), window, nullptr, flags, o->rollHost_);
            if (r.wall || r.roll) throw std::logic_error("melee air: a ground roll from TM +0xc8");
            o->dodgeReq_ = r.dodge;
            return o->dodgeReq_ && next(KickNext::Dodge);
        }
        // On the ground the dodge type is 0x20 (contact): TM +0xd8's HeroStateDodgeToWall (dodgeWallReq_) or the
        // ground roll HeroStateRoll, entered after the melee state's OnExit.
        bool groundRoll(float window, uint32_t flags) override {
            const HostDodge::RollResult r = o->dodge_.roll(o->dodgeFrameIn(false, false), window, nullptr, flags, o->rollHost_);
            if (r.dodge) throw std::logic_error("melee ground window: an air dodge from TM +0xc8");
            if (r.wall) return next(KickNext::DodgeToWall);
            if (!r.roll) return false;
            o->ground_->request(*r.roll);
            return next(KickNext::Ground);
        }
        HostWam& wam() override { return *o->wam_; }
        float stickMag() override { return o->tm().f7d4; }
        uint8_t tmStance() override { return o->tm().f800 & 1; }
        bool meleeLand(const st::MeleeLandData& d) override {
            o->ground_->request(d);
            return next(KickNext::Ground);
        }
        bool meleeLandIdle(const st::MeleeLandIdleData& d) override {
            o->ground_->request(d);
            return next(KickNext::Ground);
        }
        bool airWebZip(uint32_t f04) override {
            switch (o->webZip(0x20, f04)) {
                case WebZipResult::None: return false;
                case WebZipResult::Zip: return next(KickNext::Zip);
                case WebZipResult::PointLaunch: return next(KickNext::PointLaunch);
            }
            throw std::logic_error("swing kick: web zip result");
        }
        bool airPerch() override { return o->perch(false) && next(KickNext::Perch); }
        bool airJump(float window, const st::SwingJumpData& d) override {
            o->dodgeReq_ = o->air_.transitionJump(o->airFrame(), *o, window, 0x800, d);
            return o->dodgeReq_ && next(KickNext::Dodge);
        }
        bool airSwing(const st::SwingRequest& r) override {
            o->kickSwing_ = o->air_.transitionSwing(o->airFrame(), *o, r);
            return o->kickSwing_ && next(KickNext::Swing);
        }
    };

    void kickMotion() {
        animAdvance();
        const KickMotion m = kick_.step(kickFrameIn(), *world_);
        anim_.graph().SetRate(kick_.rate(), 0);  // vf30's SetAnimRate 0x28ce590(anim, rate, 0)
        disp_ = m.disp;
        forward_ = m.dir;
        uint32_t f77c;
        std::memcpy(&f77c, mover_ + 0x77c, 4);
        f77c &= m.moverKeep;
        std::memcpy(mover_ + 0x77c, &f77c, 4);
        if (m.vyLimitSet) std::memcpy(mover_ + 0x718, &m.vyLimit, 4);
        setActor(pos_, forward_);
        sendHits();
    }

    // The melee manager's hits this frame (0x69bdc0 to each target's HitReactGame): GTA's reaction on the peds.
    void sendHits() {
        pedHits(wam_->hits());
        wam_->clearHits();
    }
    void pedHits(const std::vector<WamHit>& hits) {
        for (const WamHit& h : hits) {
            PedHit p;
            p.entity = h.ped;
            p.amount = h.packet.amount;
            p.knockback = h.packet.knockback;
            p.knockbackAmount = h.packet.knockbackAmount;
            world_->hitPed(p);
        }
    }

    // ---- CombatTracker [cache+0x148] (msm2/combat_tracker.h): its update 0xa596f0 and the state setters' words.
    struct CombatEnv final : msm2::combat::CombatTrackerEnv {
        Ported& o;
        explicit CombatEnv(Ported& p) : o(p) {}
        int32_t Mode() override { return 0; }  // .data 0xc1e5a60: no scripted combat in free roam
        // The component at +0x58: its +0xfff4 counts the actors targeting the hero (the TargetData set).
        bool Attackers(int32_t* n) override {
            *n = int32_t(o.fighters_.size());
            return true;
        }
        // +0x5c, the passive mode's melee interactable yank POIs (YankPOITimerOff / On): not hosted, none.
        bool Near(uint32_t, bool*) override { return false; }
        // 0xa59330 / 0xa59450 / 0xa59530: their tracker words (their devstats, effects 0x2a3eea0 and 0xa59220 are
        // telemetry and audio).
        void Enter3() override {
            msm2::combat::CombatTracker& t = o.combat_;
            if (t.state == 3) return;
            t.f80 = 6;
            t.f84 = -1.0f;
            t.f68 = t.f70 = o.now_;
            t.f8c |= 4;
            t.state = 3;
        }
        void Enter2() override {
            msm2::combat::CombatTracker& t = o.combat_;
            if (t.state == 2) return;
            t.f80 = 2;
            t.f84 = -1.0f;
            if (t.state == 3) t.f78 = o.now_;
            t.f8c |= 4;
            t.f68 = o.now_;
            t.state = 2;
        }
        void Enter1() override {
            msm2::combat::CombatTracker& t = o.combat_;
            if (t.state == 1) return;
            if (t.f8c & 4) {
                if (t.state == 3) t.f78 = o.now_;
                t.f8c &= ~4u;
            }
            t.fa8 |= 2;
            t.f9c = t.fa0;
            t.state = 1;
        }
    };

    // ---- HeroStateMeleeSynced (HostMeleeSynced): the ground combo and the other Synced moves, entered after the
    // requesting state's OnExit

    struct MeleeHooksImpl final : MeleeHooks {
        Ported* o = nullptr;
        void move(const Vec3& disp, const Vec3& face, bool turn) override {
            o->disp_ = disp;
            o->moverFacing(face, turn);
        }
        bool predict(msm2::predict::TrajectoryResult& r, const msm2::predict::PredictArgs& a) override {
            return o->groundPredict_.predict(*o->world_, o->mover_, r, a);
        }
        void dodgeContinue() override { o->dodge_.cont(o->now_); }
        void dropoffDirection(const Vec3& v) override { o->dropoff_.requestDirection(v); }
        void hits(const std::vector<WamHit>& h) override { o->pedHits(h); }
    };
    MeleeFrame meleeFrameIn() {
        return {now_, dt_, xf_, mover_, &hostMover_, &dropoff_.state(), air_.ceilMargin(), wam_.get(), &anim_,
                &meleeHooks_, guests_};
    }
    KickCheckFrame syncedCheckFrameIn() {
        msm2::animgraph::Graph& g = anim_.heroGraph();
        const msm2::animgraph::Instance* c = g.Current(0);
        KickCheckFrame k{g.LayerTime(0), c ? c->rate : 1.0f, g.LayerDuration(0), moverFull().contactTime,
                         moverVel(true), xf_, st::TmGet<uint32_t>(tm(), 0x7c4)};
        k.graph = &g;
        return k;
    }
    void syncedEnter() {
        if (!meleeReq_.synced) throw std::logic_error("melee synced: entered without its request");
        move_ = Move::MeleeSynced;
        afterZip_ = false;
        air_.stateChanged(now_);
        camTarget_.stateChange();
        hostMover_.actor = xf_;
        if (meleeReq_.intoCollision) synced_.begin(meleeFrameIn(), meleeReq_.intoData);
        else synced_.begin(meleeFrameIn(), meleeReq_.data);
        syncedMotion();
    }
    // CheckTransitions 0x1249e80 before the batches, as in MSM2; a transition leaves through vf13 for the requested
    // state.
    void syncedFrame() {
        kickNext_ = KickNext::None;
        groundJumpReq_ = groundLaunchReq_ = groundMountReq_ = groundSlingReq_ = groundFallReq_ = groundMeleeReq_ = groundWebStrikeReq_ = groundWebWhipReq_ = false;
        groundWall_ = GroundWall::None;
        downNext_ = DownNext::None;
        hostMover_.actor = xf_;
        if (!synced_.check(meleeFrameIn(), syncedCheckFrameIn(), kickHost_)) {
            syncedMotion();
            return;
        }
        if (kickNext_ == KickNext::None) throw std::logic_error("melee synced: a transition without a hosted request");
        synced_.exit(meleeFrameIn());
        air_.stateChanged(now_);
        meleeNext();
    }
    void syncedMotion() {
        animAdvance();
        hostMover_.actor = xf_;
        synced_.step(meleeFrameIn());
        sendHits();
    }

    // ---- HeroStateJumpToAirTarget (HostJumpToAirTarget): TM +0x138 0x1107fd0 from the melee driver's CheckTransitions
    // (jump pressed after the clip's EnableJumpToAirTargetEvent, the one target's WAMTarget bit 3); the request waits
    // in jumpAirReq_ for the melee state's OnExit.
    bool transitionJumpToAirTarget(uint32_t target, uint32_t anim) {
        struct Env final : st::TmJumpToAirTargetEnv {
            Ported& o;
            explicit Env(Ported& p) : o(p) {}
            bool JumpPressed(float window) override { return o.input_->pressed(kActJump, window); }
            uint64_t PickedTarget() override { throw std::logic_error("TM +0x138 without a target"); }
            bool Request(const st::JumpToAirTargetRequest& r) override { return o.jumpAirReq_ = r, true; }
            bool F50E38() override { return false; }  // SyncStateMachine +0xe38, as JumpEnv::HeroE38
            void JumpConsume() override { o.input_->consume(kActJump, 0.0f, 0, false); }
        } env(*this);
        return st::TmJumpToAirTarget(st::TmGet<uint32_t>(tm(), 0x7c0), target, true, anim, 0, env);
    }
    JumpAirFrame jumpAirFrameIn() {
        return {now_, dt_, xf_, mover_, wam_.get(), &anim_, &meleeHooks_, guests_, airTun_->standMotion};
    }
    void jumpAirEnter() {
        move_ = Move::JumpToAirTarget;
        afterZip_ = false;
        air_.stateChanged(now_);
        camTarget_.stateChange();
        // [ours] the camera target follows a point from here (mode 3, as the web zip's entry sets it), which cameraFrame moves with the hero:
        // in the ground's mode 0 the target is the mover's smoothed point, which keeps the ground's height through the jump.
        camera_.targetMode(3, 2);
        camTarget_.at(actorPos(), 0);
        hostMover_.actor = xf_;
        jumpAir_.begin(jumpAirFrameIn(), jumpAirReq_);
        jumpAirMotion();
    }
    // CheckTransitions 0x1241d10 before the batch, as the takes have it (dev/jumptoair-1: 0x1241d10, then 0x1242560, from
    // the frame after the entry); a transition leaves through the two OnExits for the requested state.
    void jumpAirFrame() {
        kickNext_ = KickNext::None;
        groundJumpReq_ = groundLaunchReq_ = groundMountReq_ = groundSlingReq_ = groundFallReq_ = groundMeleeReq_ = groundWebStrikeReq_ = groundWebWhipReq_ = false;
        groundWall_ = GroundWall::None;
        downNext_ = DownNext::None;
        hostMover_.actor = xf_;
        if (!jumpAir_.check(jumpAirFrameIn(), syncedCheckFrameIn(), kickHost_)) {
            jumpAirMotion();
            return;
        }
        if (kickNext_ == KickNext::None) throw std::logic_error("jump to air target: a transition without a hosted request");
        jumpAir_.exit(jumpAirFrameIn(), kickNext_ == KickNext::Windup);  // Windup: HeroStateMeleeAir
        air_.stateChanged(now_);
        meleeNext();
    }
    void jumpAirMotion() {
        animAdvance();
        hostMover_.actor = xf_;
        jumpAir_.step(jumpAirFrameIn());
    }

    // ---- dodge to wall (HostDodgeToWall: HeroStateDodgeToWall, requested by the swing kick's TM +0xd0)

    DodgeWallFrame dodgeWallFrameIn() {
        return {now_, dt_, xf_, &moverFull(), &hostMover_.lifts, &history_, &tm(), &wallRun_->hunter()};
    }

    enum class DodgeNext { None, Ground, GroundLeft, Windup, WallRun, LedgeGrab, Dodge, Synced };

    // After the kick's OnExit: OnEnter, then this frame's batches.
    void dodgeWallEnter() {
        move_ = Move::DodgeToWall;
        afterZip_ = false;
        air_.stateChanged(now_);
        stateChange(ZipState::DodgeToWall);
        camTarget_.stateChange();
        hostMover_.actor = xf_;
        dodgeWall_.enter(*dodgeWallReq_, dodgeWallFrameIn(), dodgeWallHost_);
        dodgeWallReq_.reset();
        dodgeWall_.frame(dodgeWallFrameIn(), dodgeWallHost_);
    }

    // CheckTransitions, then the batches; a transition leaves through the state's OnExit pair.
    void dodgeWallFrame() {
        dodgeNext_ = DodgeNext::None;
        groundJumpReq_ = groundLaunchReq_ = groundMountReq_ = groundSlingReq_ = groundFallReq_ = groundMeleeReq_ = groundWebStrikeReq_ = groundWebWhipReq_ = false;
        groundWall_ = GroundWall::None;
        downNext_ = DownNext::None;
        hostMover_.actor = xf_;
        if (!dodgeWall_.check(dodgeWallFrameIn(), dodgeWallHost_)) {
            dodgeWall_.frame(dodgeWallFrameIn(), dodgeWallHost_);
            return;
        }
        if (dodgeNext_ == DodgeNext::None) throw std::logic_error("dodge to wall: a transition without a hosted request");
        dodgeWall_.exit(dodgeWallFrameIn(), dodgeWallHost_);
        air_.stateChanged(now_);
        switch (dodgeNext_) {
            case DodgeNext::None: break;
            case DodgeNext::Ground: groundEnter(); return;
            case DodgeNext::GroundLeft: groundLeft(); return;
            case DodgeNext::Windup:
                air_.enterWindup(airFrame(), *this);
                move_ = Move::Jump;  // HeroStateMeleeAir is a jump state (jump type 0x39)
                stateChange(ZipState::Jump);
                airMotion();
                return;
            case DodgeNext::WallRun: wallRunEnter(false); return;
            case DodgeNext::LedgeGrab: ledgeGrabEnter(); return;
            case DodgeNext::Dodge: dodgeEnter(); return;
            case DodgeNext::Synced: syncedEnter(); return;
        }
        throw std::logic_error("dodge to wall: request");
    }

    // HostDodgeToWall's TM transitions and mover over the host's states.
    struct DodgeWallHostImpl final : DodgeWallHost {
        Ported* o = nullptr;
        bool next(DodgeNext n) {
            o->dodgeNext_ = n;
            return true;
        }
        void animAdvance() override { o->animAdvance(); }
        // MoverStandard_Move's facing part now (its turn sets the actor basis), its translation as the frame's
        // displacement (the mover job then carries the body), as the zip's motion.
        void move(const Vec3& disp, const Vec3& facing, bool turn) override {
            o->disp_ = disp;
            o->moverFacing(facing, turn);
        }
        void cameraModes() override {
            msm2::camera::CameraTargetSource& src = o->camTarget_.state().src;
            src.mode = 1;
            src.release = 2;
        }
        bool ledgeGrab() override { return o->ledgeGrab(0) && next(DodgeNext::LedgeGrab); }
        bool wallRun() override {
            return o->wallRun_->request(0x80, nullptr, 0, 0.0f, o->wallRunFrameIn(), o->wallRunHost_) &&
                   next(DodgeNext::WallRun);
        }
        bool melee() override {
            if (!o->meleeAttack()) return false;
            if (o->meleeReq_.synced) return next(DodgeNext::Synced);
            if (!o->meleeReq_.air) throw std::logic_error("dodge to wall: a swing kick from its melee transition");
            return next(DodgeNext::Windup);
        }
        bool jumpPressed(float window) override { return o->input_->pressed(kActJump, window); }
        bool fall(const Vec3& vel) override {
            return o->groundHost_.fall(vel, true, false) && next(DodgeNext::GroundLeft);
        }
        bool roll() override {
            const HostDodge::RollResult r = o->dodge_.roll(o->dodgeFrameIn(false, true), 0.0f, nullptr, 0x82, o->rollHost_);
            if (r.wall) throw std::logic_error("dodge to wall: TM +0xd8 with flags bit 7");
            if (r.roll) {  // on the ground (dev/air_dodge 925: DodgeToWall after JumpLandIdle, B: HeroStateRoll)
                o->ground_->request(*r.roll);
                return next(DodgeNext::Ground);
            }
            o->dodgeReq_ = r.dodge;
            return o->dodgeReq_ && next(DodgeNext::Dodge);
        }
        bool wallJump(const Vec3& n) override {
            o->dodgeReq_ = o->dodge_.jumpOffWall(o->dodgeFrameIn(false, true), n, 0x21, 0.2f, false);
            return o->dodgeReq_ && next(DodgeNext::Dodge);
        }
    };

    // The crawl's pose is the hero's: GTA moves the ped by the displacement to it and the hero matrix takes its
    // rotation. The GTA ped's heading faces the surface on walls and follows the crawl forward on floors.
    void crawlPose() {
        const HostWallCrawl::State st = crawl_->state();
        if (st != crawlState_) {
            stateChange(zipCrawlState(st));
            crawlState_ = st;
        }
        const Mat4& p = crawl_->pose();
        disp_ = xyz(p.r[3]) - pos_;
        xf_ = p;
        xf_.r[3] = {pos_.x, pos_.y, pos_.z, 1};
        forward_ = pedForward(xf_);
    }

    static Vec3 pedForward(const Mat4& m) {
        const Vec4& f = std::fabs(m.r[1].y) < 0.7f ? Vec4{-m.r[1].x, 0, -m.r[1].z, 0} : m.r[2];
        return normalized(Vec3{f.x, 0, f.z});
    }

    static ZipState zipCrawlState(HostWallCrawl::State s) {
        switch (s) {
            case HostWallCrawl::State::Enter: return ZipState::WallCrawlEnter;
            case HostWallCrawl::State::Idle: return ZipState::WallCrawlIdle;
            case HostWallCrawl::State::Move: return ZipState::WallCrawlMove;
            case HostWallCrawl::State::ToJump: return ZipState::WallCrawlToJump;
            case HostWallCrawl::State::ToFall: return ZipState::WallCrawlToFall;
            case HostWallCrawl::State::ToStand: return ZipState::WallCrawlToStand;
            case HostWallCrawl::State::ToWallRun: return ZipState::WallCrawlToWallRun;
            case HostWallCrawl::State::FromWallRun: return ZipState::WallRunToWallCrawl;
            case HostWallCrawl::State::Corner: return ZipState::WallCrawlCorner;
            case HostWallCrawl::State::Grasp: return ZipState::WallGrasp;
            case HostWallCrawl::State::Perch: return ZipState::WallCrawlPerch;
            case HostWallCrawl::State::None: break;
        }
        throw std::logic_error("wall crawl state");
    }

    struct CrawlHostImpl final : WallCrawlHost, st::WallAttachJumpEnv {
        Ported* o = nullptr;
        void animAdvance() override { o->animAdvance(); }
        float heroGravity() override { return o->tun_->heroGravity; }
        void lock(bool on) override {
            if (on)
                msm2::abilitylock::Add(o->lock_, 1, 3, 0.0f, o->now_);
            else
                msm2::abilitylock::Release(o->lock_, 1, 3);
        }
        bool jump(const Vec3& up) override {
            const AirTuning& t = *o->airTun_;
            uint32_t typeId;
            std::memcpy(&typeId, t.wallAttach.data, 4);
            return st::TransitionWallAttachJump(up, st::TmGet<Vec3>(o->tm(), 0x760), st::TmGet<float>(o->tm(), 0x7d4),
                                                t.stickMin, typeId, *this);
        }
        st::JumpMotionConfig MotionConfig() override { return o->airTun_->wallAttachMotion; }
        float HeroGravity() override { return o->tun_->heroGravity; }
        st::JumpSpeedConfig SpeedConfig() override { return o->airTun_->wallAttachSpeed; }
        bool RequestJump(const st::FallData& d) override {
            o->crawlJump_ = d;
            o->crawlNext_ = CrawlNext::Jump;
            return true;
        }
        bool InputHeld() override { return false; }
        void Consume() override { o->input_->consume(kActJump, 0.0f, 0, false); }
        // TM vf91 / vf92: 0xf3c0d0 / 0xf3c610 give type 0x19 the type 0x18 configs (WallAttachJumpConfig and Speed).
        struct PerchJumpEnv final : st::PerchJumpEnv {
            CrawlHostImpl& h;
            explicit PerchJumpEnv(CrawlHostImpl& c) : h(c) {}
            st::JumpMotionConfig MotionConfig(uint32_t) override { return h.o->airTun_->wallAttachMotion; }
            float StickInput() override { throw std::logic_error("perch jump: 0xf3ba60 stick input is type 0x1c only"); }
            uint32_t TraversalAnim(uint32_t) override { throw std::logic_error("perch jump: 0xf3ba60 traversal anim"); }
            bool OverrideAnim(uint32_t*) override { throw std::logic_error("perch jump: 0xf3ba60 override anim is type 0x2a only"); }
            float HeroGravity() override { return h.o->tun_->heroGravity; }
            bool Pressed(uint32_t action, float window) override { return h.o->input_->pressed(action, window); }
            float RunSpeedMaxMin(uint32_t) override { return h.o->airTun_->wallAttachSpeed.runSpeedMaxMin; }
            bool RequestJump(const st::FallData& d) override { return h.RequestJump(d); }
            bool InputHeld() override { return false; }
            void Consume(uint32_t action) override { h.o->input_->consume(action, 0.0f, 0, false); }
        };
        uint32_t perchTypeId() const {
            uint32_t typeId;
            std::memcpy(&typeId, o->airTun_->crawlPerchJump.data, 4);
            return typeId;
        }
        bool perchJump(const Vec3& fwd, float window) override {
            PerchJumpEnv env(*this);
            return st::TransitionPerchJump(o->tm(), fwd, window, perchTypeId(), env);
        }
        bool perchDrop(const Vec3& fwd, float window) override {
            PerchJumpEnv env(*this);
            return st::TransitionPerchDrop(o->tm(), fwd, window, perchTypeId(), env);
        }
        bool fall(const Vec3& vel, const st::FallRequest* r, bool force) override {
            AirFrame af = o->airFrame();
            af.vel = vel;
            if (!o->air_.fallTaken(af, r, force)) return false;
            o->crawlFallVel_ = vel;
            o->crawlFallReq_ = r ? &(o->crawlFall_ = *r) : nullptr;
            o->crawlNext_ = CrawlNext::Fall;
            return true;
        }
        bool swingJump(float gravity) override {
            st::SwingJumpData jd;
            jd.anim = 0xaa782917;
            jd.gravity = jd.jumpGravity = gravity;
            o->jumpReq_ = nullptr;
            if (!st::TransitionSwingJump(o->tm(), Vec3{-0.0f, -1.0f, -0.0f}, jd, 0xff, 0, kUp, o->jumpEnv_)) return false;
            o->crawlNext_ = CrawlNext::SwingJump;
            return true;
        }
        bool idle(const st::TransitionIdleArgs& a) override {
            if (!o->groundRequestIdle(a)) return false;
            o->crawlNext_ = CrawlNext::Ground;
            return true;
        }
        bool run(const st::TransitionRunArgs& a) override {
            if (!o->groundRequestRun(a)) return false;
            o->crawlNext_ = CrawlNext::Ground;
            return true;
        }
        bool groundJump() override {
            o->groundJumpReq_ = false;
            if (!st::TransitionGroundJump(o->tm(), 3, 0x22, nullptr, nullptr, 0.2f, o->groundJumpWorld(), o->groundEnv_))
                return false;
            o->crawlNext_ = CrawlNext::GroundJump;
            return true;
        }
        // On the ground the dodge type is 0x20 (contact): HeroStateDodgeToWall (dodgeWallReq_) or HeroStateRoll.
        bool roll() override {
            const HostDodge::RollResult r = o->dodge_.roll(o->dodgeFrameIn(false, false), 0.2f, nullptr, 0, o->rollHost_);
            if (r.dodge) throw std::logic_error("wall crawl: an air dodge from TM +0xc8");
            if (r.wall) {
                o->crawlNext_ = CrawlNext::DodgeToWall;
                return true;
            }
            if (!r.roll) return false;
            o->ground_->request(*r.roll);
            o->crawlNext_ = CrawlNext::Ground;
            return true;
        }
        bool webZip(uint32_t flags) override {
            if (!o->webZipLaunch(flags)) return false;
            o->crawlNext_ = CrawlNext::PointLaunch;
            return true;
        }
        bool wallRunFromCrawl(const Vec3& dir, msm2::wallcorner::Hunter& corner,
                              msm2::wallcrawl::ToWallRunRequest* q) override {
            HostWallRun::CrawlToWallRun r;
            if (!o->wallRun_->requestFromCrawl(dir, corner, o->wallRunFrameIn(), o->wallRunHost_, &r)) return false;
            q->wall_ref = r.handle;
            q->point = r.point;
            q->normal = r.normal;
            q->up = r.up;
            return true;
        }
        bool reenterWallRun(const msm2::wallrun::WallRunReentry& q) override {
            o->crawlReentry_ = q;
            o->crawlNext_ = CrawlNext::WallRun;
            return true;
        }
        // ToWallRun's TM +0x5f0 / +0x5f8 / +0x630 on HostWallRun; TryTopMount's over-ledge jump and mount come back
        // through wallRunHost_ (wallNext_).
        bool topMount(const Vec3& normal, const Vec3& dir, float speed, bool low) override {
            o->wallNext_ = WallNext::None;
            return o->wallRun_->crawlTopMount(normal, dir, speed, low, o->wallRunFrameIn(), o->wallRunHost_) &&
                   wallState();
        }
        bool toLedge(const Vec3& normal, const Vec3& dir) override {
            return o->wallRun_->crawlToLedge(normal, dir, o->wallRunFrameIn(), o->wallRunHost_) && wallState();
        }
        bool animToWallRun(const Vec3& normal, const Vec3& dir, uint32_t handle, float speed, float) override {
            return o->wallRun_->crawlAnimToWallRun(normal, dir, handle, speed, o->wallRunFrameIn(), o->wallRunHost_) &&
                   wallState();
        }
        bool wallState() {
            o->crawlNext_ = CrawlNext::WallRunState;
            return true;
        }
        const msm2::WallRunProbe& wallRunProbe() override { return o->wallRun_->wallRunProbe(); }
        void probeWall(const Vec3& normal, const Vec3& disp, bool timed) override {
            o->wallRun_->probeWall(normal, disp, timed);
        }
        const msm2::WallRunConfig& wallRunConfig() override { return o->wallRun_->tuning().run; }
        bool wallRun(uint32_t flags, const Vec3* dir) override {
            if (!o->wallRun_->request(flags, dir, 0, 0.0f, o->wallRunFrameIn(), o->wallRunHost_)) return false;
            o->crawlNext_ = CrawlNext::WallRunStart;
            return true;
        }
        bool groundWallRun(const msm2::wallrun::WallRunEntryRequest& q) override {
            o->wallRun_->requestGround(q, o->wallRunFrameIn(), o->wallRunHost_);
            o->crawlNext_ = CrawlNext::WallRunStart;
            return true;
        }
        bool jumpDodge(const Vec3& n, float window) override {
            o->dodgeReq_ = o->dodge_.jumpOffWall(o->dodgeFrameIn(false, false), n, 0x23, window, false);
            if (!o->dodgeReq_) return false;
            o->crawlNext_ = CrawlNext::Dodge;
            return true;
        }
        bool ledgeGrab(uint32_t flags) override {
            if (!o->ledgeGrab(flags)) return false;
            o->crawlNext_ = CrawlNext::LedgeGrab;
            return true;
        }
        void trackerWallInfo(const Vec3& normal, const Vec3& dir) override {
            o->wallRunHost_.trackerWallInfo(normal, dir, nullptr);
        }
    };

    // ---- web wings (HostWings: TransitionWingsuitGlide from the air and swing checks, HeroStateWingsuitGlide)

    float trkF(uint32_t off) {
        float v;
        std::memcpy(&v, tun_->trk + off, 4);
        return v;
    }
    float cfgF(uint32_t off) {  // HeroSwingConfig
        float v;
        std::memcpy(&v, tun_->cfg + off, 4);
        return v;
    }

    // STAND-IN mover fields the glide reads and HostMover does not fill (the move vf24 is not ported): +0x444
    // ground distance (+0x278 valid) is the height above the ground point; no contact (+0x1a8 stays 0).
    WingsFrame wingsFrame() {
        std::memcpy(glideMover_, mover_, sizeof glideMover_);
        std::memcpy(glideMover_ + 0x444, &groundAbove_, 4);
        glideMover_[0x278] = groundValid_;
        WingsFrame f{};
        f.now = now_;
        f.gameTime = now_;
        f.dt = dt_;
        f.inputDt = inputDt_;
        f.xf = xf_;
        f.camera = cam_;
        f.mover = glideMover_;
        f.moverVel = moverVel(true);
        f.aero = trkF(0x398);
        f.tracker3f8 = trkF(0x3f8);
        f.trackerState = static_cast<uint32_t>(msm2::tracker::JumpState(tracker()));
        f.heroGravity = tun_->heroGravity;
        return f;
    }

    // The old state's OnExit has run; the state change (HTM 0x11396f0, before the new state's OnEnter: the tracker
    // callbacks of an earlier glide's exit into a web zip hide the wings there), OnEnter (its 0.3 s show request) and
    // the first update this frame.
    void glideEnter() {
        glideStart_ = false;
        air_.stateChanged(now_);
        const WingsFrame f = wingsFrame();
        camTarget_.stateChange();
        move_ = Move::Glide;
        stateChange(ZipState::Glide);
        wings_.enter(f, *this);
        msm2::abilities::WingsStateEnter(wingsState_);
        glideMotion(f);
    }

    void glideFrame(float dt) {
        glideNext_ = GlideNext::None;
        const WingsFrame f = wingsFrame();
        if (!wings_.check(f, *this)) {
            glideMotion(f);
            return;
        }
        const GlideNext next = glideNext_;
        glideNext_ = GlideNext::None;
        // HeroStateWingsuitGlide's state OnExit by the next state's class: Fall and the dodge jump are HeroStateJump, the
        // zip HeroStateWebZip (its kind from the request), the others none of the classes it tests.
        {
            namespace ab = msm2::abilities;
            ab::WingsNext cls = ab::WingsNext::Other;
            uint32_t kind = 0;
            if (next == GlideNext::Fall || next == GlideNext::Dodge) cls = ab::WingsNext::Jump;
            if (next == GlideNext::Zip) {
                cls = ab::WingsNext::WebZip;
                kind = zip_.requestedKind();
            }
            ab::WingsStateExit(cls, kind, wingsState_);
        }
        switch (next) {
            case GlideNext::Swing:
                startSwing(glideSwing_);
                swingMotion(dt);
                return;
            case GlideNext::Zip:
                zipEnter();
                return;
            case GlideNext::PointLaunch:
                launchEnter();
                return;
            case GlideNext::Fall: {
                AirFrame af = airFrame();
                af.vel = glideFallVel_;
                air_.enterFall(af, &glideFall_);
                move_ = Move::Fall;
                stateChange(ZipState::Fall);
                airMotion();
                return;
            }
            case GlideNext::Land:
                groundEnter();
                return;
            case GlideNext::Dodge: dodgeEnter(); return;
            case GlideNext::None: break;
        }
        throw std::runtime_error("glide left for a state the host does not run");
    }

    struct WingsStateHost final : msm2::abilities::WingsStateEnv {
        Ported* o = nullptr;
        void MoverFlags(bool set) override {
            uint32_t& f = o->moverFull().flags2;
            f = set ? f | 0xa0u : f & ~0xa0u;
        }
        void WingsMesh(bool show, float delay) override {
            msm2::tracker::WingsMeshRequest(o->tun_->trk, o->frameHost_, show, delay);
        }
        void Timer308(float t) override { msm2::tracker::SetTimer308(o->tun_->trk, t); }
        void ZipExitHide() override { o->wingsHide_ = WingsHide::Arming; }
    };

    void glideMotion(const WingsFrame& f) {
        animAdvance();
        const HostWings::Motion m = wings_.update(f, *this);
        disp_ = m.disp;
        forward_ = normalized(Vec3{m.facing.x, 0, m.facing.z});
        setActor(pos_, forward_);
    }

    // WingsHost
    float axis(uint32_t action, float window) override { return input_->axis(action, window); }
    bool pressed(uint32_t action, float buffer) override { return input_->pressed(action, buffer); }
    bool down(uint32_t action, bool downOnly) override { return input_->down(action, downOnly); }
    void consume(uint32_t action) override { input_->consume(action, 0.0f, 0, false); }
    bool divePressed() override { return (pad_.buttons & Pad::LS) != 0; }  // kFallDive held
    bool floorPoint(const Vec3& from, Vec3* hit) override { return dropoff_.nearest(from, hit); }
    bool dropoffNear(float a, float b) override {
        return msm2::abilities::WingsDropoffNear(dropoff_.state(), actorPos(), a, b);
    }
    // The air component (HeroStateJumpLocal) answers in Jump, Fall and the swing jumps; the glide starts from the
    // swing found none (dev/port-abilities-wings6). The ground states are none: Idle, Run, Roll and their children
    // (JumpLand under Run, JumpLandIdle and IdleChargeJump under Idle; data/re/statedump) are not HeroStateJump
    // 0xb245e90. TmUpdateInput asks on every frame the glide input is down (freeplay_fuzz seed 2052, in jump_land).
    int airState() override {
        switch (move_) {
            case Move::Jump:
            case Move::Fall:
            case Move::SwingRelease:
            case Move::SwingJump:
            case Move::LaunchAir: return air_.dodge() == AirDriver::Dodge::Air ? 1 : 2;
            case Move::Swing:
            case Move::Ground: return 0;
            default: throw std::runtime_error(std::string("glide air state query in ") + stateName());
        }
    }
    float airStateTime() override { return static_cast<float>(now_ - air_.enterTime()); }
    float airStateAirTime() override { return air_.timeToLand(mover_); }
    // The hero graph: 0x28cc750(graph, 0) layer 0's time, +0xa0 bit 0 (layer 0 holds an instance), +0xa8 bit 0 (a
    // non-looping one ended), 0x28cb900(graph, window, 0).
    float graphPhase() override { return anim_.graph().LayerTime(0); }
    bool graphPending() override { return !anim_.heroGraph().Layer(0).empty(); }
    bool graphBlending() override { return anim_.heroGraph().Completion().ended & 1; }
    bool graphNearEnd(float w) override { return anim_.graph().NearEnd(w, 0); }
    uint32_t graphRequest(uint32_t cls, float blend) override { return anim_.graph().Request(cls, blend); }
    void graphSpeed(float s) override { anim_.graph().SetRate(s, 0); }
    void graphVar(uint32_t hash, float v) override { anim_.graph().SetVar(hash, v); }
    float graphVarGet(uint32_t hash) override { return anim_.heroGraph().Var(hash); }
    bool graphInGlide() override {
        const msm2::animgraph::Instance* in = anim_.heroGraph().Current(0);
        return in && in->cls->hash() == 0x8cf29450;  // Wingsuit_Fly
    }
    void graphReset() override { anim_.graph().Restart(0); }
    void graphPinTag(uint32_t handle, uint32_t key, bool pin) override {
        if (!anim_.heroGraph().HandleInstance(handle)) throw std::runtime_error("glide: pin on a removed request");
        anim_.heroGraph().PinTag(key, pin);
    }
    size_t clipVariant(uint32_t, std::span<const msm2::abilities::WingsFrameEnv::AnimClip>) override { return 0; }
    void fallMomentum(float rate, float limit, float min) override {
        msm2::tracker::FallMomentum(tracker(), trackerHost_, momentumCfg(), rate, limit, min);
    }
    void aeroReward(float add, float max, float delay) override {
        msm2::tracker::AeroReward(tracker(), cfgF(0x1028), add, max, delay);
    }
    void swingEnd() override {
        msm2::tracker::SetFallMode(tracker(), trackerHost_, 1, 0, false);
        msm2::tracker::MomentumFromFall(tracker(), trackerHost_, momentumCfg(), cfgF(0xf88), cfgF(0xf8c));
    }
    void swingCarry(float* a, float* b, float* rate) override {
        const msm2::tracker::Carry c = msm2::tracker::SwingCarry(tracker(), trackerHost_, momentumCfg(), false);
        *a = c.momentum;
        *b = c.fallMomentum;
        *rate = c.rate;
    }
    void swingHandoff(float carry, bool flag20) override {
        tun_->trk[0x771] = (tun_->trk[0x771] & ~8) | 0x10;
        msm2::tracker::SetF3dc(tun_->trk, timersHost_, carry);
        if (flag20) msm2::tracker::SetStickAssist(tracker(), 0.5f, 1.25f);
        else msm2::tracker::DefaultStickAssist(tracker(), cfgF(0x1098));
    }
    bool landingEnabled() override { return false; }  // as the swing's LandingEnabled
    bool landingIdle(float, float) override { return false; }
    void landingPredict(float, float) override {}
    void cameraLeveling(const msm2::camera::CameraSettleDesc& d) override {
        camera_.settleSlot(0, d, now_);
        camera_.followerInputClear();
    }
    uint32_t shakeSpawn(uint64_t asset) override { return shakes_.spawn(asset, false, true); }
    void shakeScale(uint32_t handle, float amplitude, float timeRate) override {
        if (msm2::camerashake::Instance* i = shakes_.resolve(handle)) {
            i->Amplitude = amplitude;
            i->TimeRate = timeRate;
        }
    }
    void shakeStop(uint32_t handle, float fade) override { shakes_.stop(handle, fade); }
    void cameraHeading(const Vec3& v) override {
        std::memcpy(camera_.managerBytes() + 0x14c, &v, sizeof v);
        camera_.managerBytes()[0x158] = 1;
        camera_.controller().swingcam.vel_ovr = v;
        camera_.controller().swingcam.vel_ovr_on = 1;
    }
    void cameraHeadingClear() override {
        std::memset(camera_.managerBytes() + 0x14c, 0, 13);
        camera_.controller().swingcam.vel_ovr = {};
        camera_.controller().swingcam.vel_ovr_on = 0;
    }
    void blenderHold(float time) override { msm2::camera::CameraTargetBlender_Hold(camera_.blender(), time); }
    void blenderHoldEnd(float dt) override {
        msm2::camera::CameraTargetBlender_HoldRelease(camera_.blender());
        if (dt < 1.0f) msm2::camera::CameraTargetBlender_Catchup(camera_.blender(), 0.0f, 0.25f);
    }
    bool jump() override {
        if (!dodgeJump(0.2f, nullptr, 0, 0)) return false;
        glideNext_ = GlideNext::Dodge;
        return true;
    }
    bool swing() override {
        glideNext_ = GlideNext::Swing;
        if (air_.transitionSwing(airFrame(), *this)) return true;
        glideNext_ = GlideNext::None;
        return false;
    }
    bool webZip(uint32_t flags) override {
        switch (webZip(flags, 0)) {
            case WebZipResult::None: return false;
            case WebZipResult::Zip: glideNext_ = GlideNext::Zip; return true;
            case WebZipResult::PointLaunch: glideNext_ = GlideNext::PointLaunch; return true;
        }
        throw std::logic_error("web zip result");
    }
    bool fall(const Vec3& vel, uint32_t hash, uint32_t hashC, bool flag) override {
        glideFall_ = st::DefaultFallRequest();
        glideFall_.anim = hash;
        glideFall_.f0c = hashC;
        if (flag) {
            glideFall_.flags98 |= 0x10;
            glideFall_.flags99 |= 1;
        }
        glideFallVel_ = vel;
        glideNext_ = GlideNext::Fall;
        return true;
    }
    // 0x143d9d0's RequestTransition data (constructors 0x1365e90 / 0x12e5f60) with the fields of its request.
    bool landIdle(const msm2::abilities::WingsLandIdle& r) override {
        st::JumpLandIdleData d = st::MakeJumpLandIdleData(0);
        d.vy = r.f40;
        d.fallDist = r.f44;
        d.anim = r.hash48;
        d.idle.stance = int8_t(r.f33);
        if (r.settled) {
            const uint32_t f4c = 0x101000c;
            std::memcpy(&d.type, &f4c, 4);
            d.f51 = 1;  // +0x50 word 0x100
        } else {
            d.type = 0xb;
            d.f4f = 1;
        }
        ground_->request(d);
        glideNext_ = GlideNext::Land;
        return true;
    }
    // +0x43 is 0x13020c0(data, &dir, no platform entity); +0x3f the Run timer.
    bool land(const msm2::abilities::WingsLand& r) override {
        st::JumpLandData d = st::MakeJumpLandData(0);
        d.fallDist = r.f4c;
        d.vy = r.f50;
        d.speed = r.f54;
        d.type = r.f58;
        st::JumpLandF45(d) = r.f45;
        const uint16_t packed = msm2::UnitVectorPack(r.dir);
        std::memcpy(d.run05 + (0x43 - 5), &packed, 2);
        std::memcpy(d.run05 + (0x3f - 5), &r.f3f, 4);
        d.anim = r.hash48;
        ground_->request(d);
        glideNext_ = GlideNext::Land;
        return true;
    }

    Vec3 attachWorld(const Vec3& local) {
        const float* m = s().attachM;
        return {local.x * m[0] + local.y * m[4] + local.z * m[8] + m[12],
                local.x * m[1] + local.y * m[5] + local.z * m[9] + m[13],
                local.x * m[2] + local.y * m[6] + local.z * m[10] + m[14]};
    }

    msm2::attach::ColliderInput colliderInput() {
        msm2::attach::ColliderInput ci{};
        ci.heroPos = actorPos();
        ci.vel = d().vel;
        ci.ownerX = d().actor_xf.r[3].x;
        ci.ownerZ = d().actor_xf.r[3].z;
        ci.attach = msm2::Swing_WorldAttachB(d());
        ci.wallPlant = moverFull().f1a8 != 0;
        ci.moverVel = moverVel(false);
        ci.timeInState = timeInState();
        return ci;
    }

    const char* stateName() const {
        if (move_ == Move::Ground) {
            if (ground_->state() == HostGround::State::Run) return "run";
            if (ground_->state() == HostGround::State::JumpLandIdle) return "jump_land_idle";
            if (ground_->state() == HostGround::State::JumpLand) return "jump_land";
            if (ground_->state() == HostGround::State::IdleChargeJump) return "idle_charge_jump";
            if (ground_->state() == HostGround::State::RollLand) return "roll_land";
            if (ground_->state() == HostGround::State::AimModeIdle) return "aim_mode_idle";
            if (ground_->state() == HostGround::State::MeleeLand) return "melee_land";
            if (ground_->state() == HostGround::State::MeleeLandIdle) return "melee_land_idle";
            if (ground_->state() == HostGround::State::JumpDodgeLand) return "jump_dodge_land";
            if (ground_->state() == HostGround::State::Roll) return "roll";
            if (ground_->state() == HostGround::State::HitReact) return "hit_react";
            if (ground_->state() == HostGround::State::ReactRecover) return "react_recover";
            return "idle";
        }
        switch (air_.dodge()) {
            case AirDriver::Dodge::Traversal: return "traversal_dodge";
            case AirDriver::Dodge::Air: return "air_dodge";
            case AirDriver::Dodge::Jump: return "jump_dodge";
            case AirDriver::Dodge::None: break;
        }
        if (air_.hitReacting()) return "air_hit_react";
        if (air_.diving()) return "airdive";
        if (air_.tricking()) return "air_trick";
        if (air_.windup()) return "melee_air";
        if (air_.airFire()) return "air_fire";
        if (air_.overLedge()) return "over_ledge";
        switch (move_) {
            case Move::Jump: return "jump";
            case Move::Fall: return "fall";
            case Move::Swing: return "swing";
            case Move::SwingRelease: return "swing_release";
            case Move::SwingJump: return "swing_jump";
            case Move::Zip: return "zip";
            case Move::Glide: return "glide";
            case Move::LedgeCrest: return "ledge_crest";
            case Move::LaunchPull: return "point_launch";
            case Move::LaunchAir: return "launch_jump";
            case Move::WallRun: return wallRun_->jumping() ? "wall_run_jump" : "wall_run";
            case Move::WallCrawl: return "wall_crawl";
            case Move::SwingKick: return "swing_kick";
            case Move::MeleeSynced: return synced_.intoCollision() ? "melee_into_collision" : "melee_synced";
            case Move::SprintMount: return sprintMount_->toVault() ? "sprint_mount_vault" : "sprint_mount";
            case Move::PivotDismount: return "pivot_dismount";
            case Move::Perch:
                switch (beam_.state()) {
                    case HostBeam::State::PerchEnter: return "perch_enter";
                    case HostBeam::State::BeamIdle: return "beam_idle";
                    case HostBeam::State::ChargeJump: return "beam_charge_jump";
                    case HostBeam::State::BeamMove: return "beam_move";
                    case HostBeam::State::None: break;
                }
                throw std::logic_error("perch move without a perch state");
            case Move::ScaledLedge: return "scaled_ledge";
            case Move::LedgeVault: return "ledge_vault";
            case Move::Slingshot: return "slingshot";
            case Move::VaultDismount: return "vault_dismount";
            case Move::DodgeToWall: return "dodge_to_wall";
            case Move::WallFlop: return "wall_flop";
            case Move::JumpToAirTarget: return "jump_to_air_target";
            case Move::WebStrike: return webStrike_.stateName();
            case Move::WebFire: return "stationary_fire";
            case Move::SyncedThrow: return "synced_throw";
            case Move::WebWhip: return "web_whip";
            default: return "?";
        }
    }

    // The lowest point of GTA's map (MSM2 space y): the sea floor ends above it.
    static constexpr float kMapFloor = -1000.0f;
    // A hosted fall with no geometry straight under the ped's origin (`origin`, kPedOrigin above the feet: an opening
    // such as the Pillbox Hill metro shaft, a building shell without a floor, under the map) has nothing that will ever
    // catch him: GTA takes the ped (BelowAll). The sweep is the hero mover's capsule radius: what his capsule would land
    // on (GTA's meshes have centimetre cracks a ray passes, the LS river bed at 835.17, -548.58; a fall 0.35 m past the
    // metro shaft's floor edge at 355.0, -592.3 lands on it, as GTA's ped does). The radius is the standing body's
    // (HeroMoverConfig DefaultBodySize): the air reaction's 0.6 m body (kAirHitReact) dips into the floor it lands on
    // (origin 0.57 m above it), where a sweep that starts inside the floor finds nothing (freeplay_fuzz --hits 9105).
    void belowAllCheck(const Vec3& origin) {
        RayHit h{};
        if (world_->sweep(origin, {origin.x, kMapFloor, origin.z}, bodyTun_->defaultSize.radius, h)) return;
        throw BelowAll{stateName(), origin};
    }
    bool freeFall() const {
        if (move_ == Move::Ground) return false;
        if (air_.diving() || air_.tricking()) return true;
        if (air_.windup() || air_.overLedge()) return false;
        switch (move_) {
            case Move::Jump:
            case Move::Fall:
            case Move::SwingRelease:
            case Move::SwingJump:
            case Move::LaunchAir: return true;
            case Move::WallRun: return wallRun_->jumping();
            default: return false;
        }
    }

    // ---- SwingWorld / SwingMotionWorld (UpdateMotion's engine services)

    bool FloorPoint(const Vec3& a, Vec3* hit) override { return dropoff_.nearest(a, hit); }
    // 0x145eda0 returned -1e30 (none) on every swing Physics call of the test set.
    float GroundHeight(const Vec3&) override { return -1e30f; }
    // 0x145d7f0 / 0x145e2e0 query MSM2's platform volumes (.data 0xb261c20 / 0xb261d10), which GTA has none of:
    // with no volume around p0 they return zero and the displacement unchanged.
    Vec3 PlatformVelocity(const Vec3&, const Vec3&) override { return {0.0f, 0.0f, 0.0f}; }
    Vec3 PlatformDisplacement(const Vec3&, const Vec3& disp) override { return disp; }
    float CameraTurn() override { return camera_.turn(); }
    void Impact(float, float) override {}
    Mat4 CameraMatrix() override { return cam_; }
    Vec3 StickWorldDirection(float* mag, float* angle) override {
        const msm2::stick::Args a{true, 0.08f, 0.1f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0};
        return input_->stickWorld(a, mag, angle, *this);
    }
    Vec3 StickTurn(const Vec3& stick, const Mat4& cam, float maxAngle) override {
        return msm2::zip::StickCone(stick, cam, maxAngle);
    }
    void StickObject(uint32_t handle, Vec3*) override {
        if (handle) throw std::runtime_error("stick redirect object not supported");
    }
    bool StickOverride(Vec3* stick) override { return zip_.stickLock().read(*stick); }
    void StickClamp(Vec3* stick, float weight, bool remove) override {
        float mag, angle;
        input_->stickWorld(msm2::zip::kStickLockArgs, &mag, &angle, *this);
        zip_.stickLock().set(*stick, weight, mag, angle, remove);
    }
    float GameSetting(uint32_t id) override {
        if (id != 0x5b) throw std::runtime_error("game setting " + std::to_string(id) + " not in the snapshot");
        return tun_->assist;
    }
    uint8_t FaceRequest(Vec3* out, const Vec3& dir) override {
        *out = dir;
        return 0;
    }
    Quat CharacterRotation() override {
        float a = std::atan2(forward_.x, forward_.z) * 0.5f;
        return {0, std::sin(a), 0, std::cos(a)};
    }
    void SetActorMatrix(const Mat4& m) override {
        xf_ = m;
        xf_.r[0].w = xf_.r[1].w = xf_.r[2].w = 0;
        xf_.r[3].w = 1;
    }
    uint64_t VolumeObject(const Vec3&) override { return 0; }
    void GravityVolumes(float* f71c, float* f720) override {
        *f71c = 0;
        *f720 = 1;
    }
    msm2::attach::CollisionQueries& Collisions() override { return cq_; }
    void CameraSwingTurn(float yaw, float weight) override { camera_.followerRoll(yaw, weight); }
    bool CameraBlendRange(float* t0, float* t1, float* c0, float* c1) override {
        const auto& b = camera_.blender();  // 33339b0/33339a0: configured/current up gain and damp
        *t0 = b.up_gain_cfg;
        *t1 = b.up_damp_cfg;
        *c0 = b.up_gain;
        *c1 = b.up_damp;
        return true;
    }
    void SetCameraBlendRange(float a, float b) override {
        msm2::camera::CameraTargetBlender_SetUp(camera_.blender(), a, b, true);  // 3333e10, snap1
    }
    void SetSteepUpswing(bool on) override { steep_ = on; }
    // Hero graph +0xa0 bit 0 is set on the host; +0xa8 bit 0 is layer 0's clip ended (MSM2 peter_fall_rt140 4628: set
    // on the frame the kick returns to web_swing_rh_a, swing processor phase 4 -> 5).
    uint8_t CharacterByte(uint32_t off) override {
        if (off == 0xa0) return 1;
        if (off == 0xa8) return anim_.graph().NearEnd(0.0f, 0);
        throw std::runtime_error("hero graph byte " + std::to_string(off));
    }
    float StateClock(const msm2::SwingStateValue& sv) override {
        throw std::runtime_error("state value time source " + std::to_string(sv.flags));
    }
    // HeroStateSwing::vf15 0x1328ec0, the HeroStateSwingAction handler, runs as the motion posts it (before the anim
    // update): the processor takes vel (+0x26c), yaw_rate (+0x288) and dir (+0x278, the arc angles' velocity).
    void PostAction(const msm2::SwingAction& a) override {
        action_ = a;
        ++actions_;
        p().vel = a.vel;
        p().yaw = a.yaw_rate;
        p().arcVel = a.dir;
    }
    void PostPitch(uint32_t) override {}

    // ---- SwingInitVelEnv / SwingEnterEnv (OnEnter 0x132f260)

    Vec3 MoverVelocity() override { return moverVel(true); }
    Vec3 MoverVelocity(const msm2::MoverStandard& mover, bool excludePlatform) override {
        return seedVelocity_ ? *seedVelocity_ : msm2::SwingMotionWorld::MoverVelocity(mover, excludePlatform);
    }
    void HunterVelOverride(Vec3* vel) override {
        if (hunter_.state().velOverrideOn) *vel = hunter_.state().velOverride;
    }
    float HunterCamTurnBlend() override { return hunter_.state().camTurnBlend; }
    uint32_t AttachHandle(const uint8_t[8]) override { return 0; }
    // Driver 0x1339720 and processor 0x132c020 with no attach object: identity attach matrices (the driver's is set
    // by OnEnter before the call).
    void AttachTransform() override {
        static constexpr float kIdent[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        std::memcpy(&p().attachXf, kIdent, sizeof kIdent);
    }
    Vec3 Position() override { return actorPos(); }
    float Dt() override {
        float scale;
        std::memcpy(&scale, drv_ + 0x18, 4);
        return dt_ * scale;
    }
    const Mat4& Transform() override { return xf_; }
    // 0x3676910 with the g_now time source.
    void SetStateValue(uint8_t* sv, uint8_t v) override {
        auto& x = *reinterpret_cast<msm2::SwingStateValue*>(sv);
        if (x.value != v) x.prev = x.value;
        x.flags |= 1;
        x.time = static_cast<float>(now_);
        x.value = v;
    }
    void UpdateInputAndConfig() override {
        msm2::SwingEnv e = swingEnv();
        msm2::Swing_UpdateInputAndConfig(d(), e, *this, 0.0f);
    }
    Vec3 TangentVel(const Vec3& vel, const Vec3& pos) override {
        msm2::SwingEnv e = swingEnv();
        return msm2::Swing_TangentVel(d(), e, vel, pos, true, nullptr, nullptr);
    }
    uint64_t MessageType(const char* name) override { return std::strcmp(name, "HeroStateSwingUpdate") ? 2 : 1; }
    // 0x1466c90 (six stores; to be replaced by the attach port's collider init).
    void ColliderInit() override {
        auto& c = d().collider;
        c._owner = drv_;
        c.stuckTime = 0;
        c.wallPending = 0;
        c.lineHandle = msm2::attach::kNoCollision;
        c.lineBlockedTime = 0;
        c.lineFraction = -1.0f;
    }
    void TrackerEntryPenalty() override {
        msm2::tracker::MomentumPenalty(tracker(), cfgF(0xeb8), cfgF(0xebc), 0.5f);
        msm2::tracker::MomentumUpdate(tun_->trk, trackerUpdateHost_, trackerUpdateIn(0.0f));
    }
    void TrackerSwingEnter() override {
        msm2::tracker::MomentumFromFall(tracker(), trackerHost_, momentumCfg(), cfgF(0xf88), cfgF(0xf8c));
        tun_->trk[0x76e] |= 0x10;
    }
    const st::SwingMotionSpeedParams& SpeedParams() override {
        return *reinterpret_cast<const st::SwingMotionSpeedParams*>(tun_->trk + 0x480);
    }
    const st::SwingDragItem& DragItem() override {
        return *reinterpret_cast<const st::SwingDragItem*>(tun_->trk + 0x708);
    }
    float StickPolar(float* angle) override { return input_->stickPolar(angle); }
    void MacroState() override {}
    uint32_t TmF7d0() override { return tm().f7d0; }
    void CacheD0Flag() override {}
    void CameraEnter() override {
        // HeroStateSwingLocal::OnEnter 0x132fe71 -> HeroCameraManager 0x105ea30, before motion.
        // HTM vf12 has not copied the new state's class yet: settingsSwing remains false here.
        camSweeps_.world = world_;
        camWorld_.frame(cameraHero(dt_, xf_, Move::Swing), camera_);
        activateExternalCamera();
        if (seedSwingCamera_) {
            if (seedSwingCamera_->followerTurn) {
                auto* follower = camera_.follower();
                if (!follower) throw std::runtime_error("Swing camera turn seed requires a native Follower");
                const auto turn = *seedSwingCamera_->followerTurn;
                if (!std::isfinite(turn.yawSpeed) || !std::isfinite(turn.pitchSpeed))
                    throw std::runtime_error("Swing camera turn seed requires finite angular speeds");
                follower->m.tf.vel_yaw = turn.yawSpeed;
                follower->m.tf.vel_pitch = turn.pitchSpeed;
            }
            // SwingCam::Update 0xf74650 history: durations/angles, local base and FOV/Z/Y/X/pitch springs.
            // Layout provenance is camera_layout.h. Exclude object handles, pointers, world vectors,
            // absolute sub_time, padding bytes and airborne world-space aim state.
            constexpr std::pair<size_t, size_t> ranges[] = {
                {0xcc, 0x14}, {0x108, 4}, {0x124, 0x38}, {0x1d0, 0x50}, {0x230, 0x14},
                {0x250, 5}, {0x258, 0x16}, {0x270, 0x18}, {0x2a0, 0x61}};
            auto* dst = reinterpret_cast<uint8_t*>(&camera_.controller().swingcam);
            for (const auto& [offset, size] : ranges)
                std::memcpy(dst + offset, seedSwingCamera_->bytes.data() + offset, size);
            seedSwingCamera_.reset();
        }
        camera_.enter(camWorld_);
    }
    void Cache2d8Mode() override {}
    uint32_t ComponentF1c() override { return 0; }
    uint32_t ActorHandle() override { return 1; }
    // Two interfaces share this override: SwingEnter's EnterEvent(ActorHandle() = 1) sends PlayerSwingStartEvent, the
    // swing proc's EnterEvent(hash) its event (HeroWebSwingStartEvent 0xe2aee49e, 0x4385de3d).
    void EnterEvent(uint32_t v) override { sendActorEvent(v == ActorHandle() ? 0x4bda4014 : v); }
    void Subscribe(int) override {}

    // ---- SwingExitEnv (CheckTransitions 0x1330070)

    bool SwingTrigger(float* value) override {
        *value = input_->value(kActSwing);
        return true;
    }
    bool AssistMode() override { return false; }
    bool HandleAlive(uint32_t) override { return true; }
    bool ColliderLine() override { return msm2::attach::collider_line_broken(d().collider, dt_, cq_); }
    const msm2::SwingAutoBreakParams& AutoBreak() override { return trk().autobreak; }
    float VolumeHeight() override { throw std::runtime_error("volume height without a volume object"); }
    bool WallHit(uint8_t hit[0x40]) override {
        Vec3 n;
        bool h = msm2::attach::collider_wall_hit(d().collider, cq_, &n);
        std::memset(hit, 0, 0x40);
        std::memcpy(hit, &n, sizeof n);
        return h;
    }
    uint64_t DashTarget() override { return 0; }
    bool DashButton() override { return input_->down(kActDash, true); }
    bool LandingEnabled() override { return false; }
    float LandingLead() override { return 0; }
    void LandingPredict(float, float) override {}
    bool LandingIdle(float, float) override { return false; }
    // 0x1330070 step 8: RequestTransition 0x119fac0 with the constructors' data 0x1365e90 / 0x12e5f60 and these fields.
    bool RequestLandIdle(const st::LandIdleData& r) override {
        st::JumpLandIdleData d = st::MakeJumpLandIdleData(0);
        d.vy = r.vy;
        d.fallDist = r.f44;
        d.anim = r.hash;
        std::memcpy(&d.type, &r.flags, 4);  // +0x4c dword: type, +0x4d, +0x4e, +0x4f
        std::memcpy(&d.f50, &r.f50, 2);
        d.idle.stance = int8_t(r.f33);
        ground_->request(d);
        return landReq_ = true;
    }
    bool RequestLand(const st::LandData& r) override {
        st::JumpLandData d = st::MakeJumpLandData(0);
        d.fallDist = r.f4c;
        d.vy = r.f50;
        d.speed = r.f54;
        d.type = r.f58;
        st::JumpLandF45(d) = r.f45;
        ground_->request(d);
        return landReq_ = true;
    }
    void ProcessorFlags(uint8_t* f2e1, uint8_t* f2e2) override {
        *f2e1 = proc_[0x2e1];
        *f2e2 = proc_[0x2e2];
    }
    st::ReleaseWorld ReleaseInputs() override {
        st::ReleaseWorld w{};
        w.moverVel = moverVel(true);
        w.timeInState = timeInState();
        w.position = actorPos();
        w.heroGravity = tun_->heroGravity;
        w.jumpBoostPerk = Perks().swingJumpSpeed();
        w.redirectEnabled = tun_->redirect;
        w.zonesSlow = tun_->slow.data();
        w.zonesFast = tun_->fast.data();
        return w;
    }
    const st::HeroSwingConfig& SwingConfig() override { return scfg(); }
    const st::SwingReleaseParameters& ReleaseParams() override {
        return *reinterpret_cast<const st::SwingReleaseParameters*>(tun_->trk + st::kTrackerReleaseParams);
    }
    void ReleaseEvent(uint32_t hash, uint8_t, uint32_t) override { sendActorEvent(hash); }
    void DefaultReleaseEvent() override {}
    float ProcessorF2dc() override {
        float v;
        std::memcpy(&v, proc_ + 0x2dc, 4);
        return v;
    }
    const uint32_t* AnimOverrideKey() override { return nullptr; }  // no MSM2 entity registry in GTA
    uint32_t Random() override { return st::Xorshift128(rng_); }
    float HeroGravity() override { return tun_->heroGravity; }
    float ProcessorF210() override { return p().arc; }
    float TimeInState() override { return timeInState(); }
    const st::MoverStandard& Mover() override { return smover(); }
    bool WallRun() override {
        return wallRunReq_ = wallRun_->request(0x100, nullptr, 0, 0.0f, wallRunFrameIn(), wallRunHost_);
    }
    bool WallVault() override { return false; }
    bool LedgeCrest(bool arg) override {
        const HostZip::Crest c = crest(arg);
        if (c == HostZip::Crest::PointLaunch) launchReq_ = true;
        return c != HostZip::Crest::None;
    }
    // HTM vf206 0x112c7e0 over HostWallCrawl (hit +0..+0xb: the collider's wall normal); its wall run comes back
    // through crawlHost_ as the swing's own.
    bool WallGrasp(const Vec3* vel, const uint8_t hit[0x40]) override {
        Vec3 n;
        std::memcpy(&n, hit, sizeof n);
        crawlNext_ = CrawlNext::None;
        if (!crawl_->swingGrasp(crawlFrameIn(), crawlHost_, *vel, n)) return false;
        const CrawlNext next = crawlNext_;
        crawlNext_ = CrawlNext::None;
        if (next == CrawlNext::WallRunStart) return wallRunReq_ = true;
        // The grasp's first crawl step took a fall: the hero keeps swinging.
        if (next == CrawlNext::Fall) return false;
        if (next != CrawlNext::None) throw std::logic_error("swing wall grasp exit " + std::to_string(int(next)));
        return swingGraspReq_ = true;
    }
    bool AirDash(uint64_t) override { return false; }
    bool Pickup() override { return false; }
    bool ZipToGround() override { return false; }
    bool Tm438() override { return false; }
    bool Tm448() override { return false; }
    bool WebZip() override { return false; }
    bool WebZipEarly() override {
        switch (webZip(0, 0)) {
            case WebZipResult::None: return false;
            case WebZipResult::Zip: return true;
            case WebZipResult::PointLaunch: launchReq_ = true; return true;
        }
        throw std::logic_error("web zip result");
    }
    bool Swim() override { return swim(0x7855324c, false, nullptr); }
    bool SwingJump(const Vec3* vel, const st::SwingJumpData& data, uint32_t flags) override {
        return st::TransitionSwingJump(tm(), *vel, data, 0xff, flags, kUp, jumpEnv_);
    }
    bool ChaseZip(const Vec3*, float) override { return false; }
    bool WebYank() override { return false; }
    bool WebLineFire() override { return false; }
    bool WingsuitGlide(uint32_t flags) override {
        const WingsFrame f = wingsFrame();
        return glideStart_ = wings_.start(tm(), flags, nullptr, 0, f, *this);
    }
    bool SwingCorner() override { return false; }
    bool Tm1c0() override { return false; }
    bool Tm1f8() override { return false; }
    bool PointLaunch(uint32_t id) override { return launchReq_ = launchStart(0, id); }
    bool Tm450() override { return false; }
    bool Tm490() override { return false; }
    // TM +0xe0 TransitionJump(0.2, 0, 0, 0, 0, 0, -1, -1): the dodge button on the line.
    bool Jump() override { return dodgeJump(0.2f, nullptr, 0, 0); }

    // ---- SwingUpdateEnv (Update 0x133bf70)

    bool JumpEvent() override { return input_->pressed(kActJump, 0.05f); }
    float ArcAngle(const Vec3& worldA, const Vec3& f404, const Vec3& arcDir) override {
        return msm2::Swing_ArcAngles(worldA, f404, arcDir, false).arc;
    }
    uint32_t WindowCount() override { return static_cast<uint32_t>(tun_->windows.size()); }
    const st::SwingJumpWindow& Window(uint32_t i) override { return tun_->windows.at(i); }
    void ColliderUpdate(float) override { msm2::attach::collider_issue(d().collider, colliderInput(), cq_); }
    Quat PlatformYaw() override { return surfaces_.yaw(); }
    void SendUpdate() override {}

    // ---- SwingJumpEnv (TransitionSwingJump 0x111a4b0)

    struct JumpEnv final : st::SwingJumpEnv {
        Ported* o = nullptr;
        uint8_t TrackerFcd0() override { return static_cast<uint8_t>(msm2::tracker::JumpState(o->tracker())); }
        void TrackerF32fc0(uint8_t v) override { o->tracker().flip139 = v; }
        bool RequestSwingJump(const st::SwingJumpRequest& r) override {
            o->jumpStore_ = r;
            o->jumpReq_ = &o->jumpStore_;
            return true;
        }
        bool HeroE38() override { return false; }
        void JumpEvent() override { o->input_->consume(kActJump, 0.0f, 0, false); }
    };

    // ---- ground point launch: HeroStateIdle vf20 0x1363bf0 (and Run) -> TM_TransitionWebZip 0x111b670 (flags, 0)
    // -> TM_TransitionPointLaunch +0x400 (flags, 0) every frame, before the ground jump in vf20. 0x111b670's zip
    // input gate only sets a zip target flag; it decides nothing until the web-zip branch after +0x400.

    // TM +0x3e0 TransitionWebZip 0x111b670(flags, 0, 0) up to its point launch +0x400; webZip() runs the rest.
    bool webZipLaunch(uint32_t flags) {
        if (tm().f7d0 >> 24 & 1) return false;  // HTM +0x7d3 bit 0
        // STAND-IN: the transitions 0x111b670 tries before +0x400 are not run: +0x450 tunnels (none in LS), +0x458
        // ZipToGround, +0x3d8 web zip, +0x430 VehicleAttach, +0x440 SyncedAnim, +0x3f8 vf127 (needs prompt slot 8,
        // which the host never fills); nor those between it and the web-zip branch (+0x418, 0x1139300, +0x428,
        // +0x410, +0x3e8). The ground, SprintMount and the crawl stop here: no web zip from them on the host.
        return launchStart(flags, 0);
    }

    bool groundLaunchCheck() {
        // STAND-IN for MSM2's choice of ground state, as in groundJumpCheck: Run (0x102) with the stick out of the
        // dead zone, else Idle (2).
        const uint32_t flags = tm().f7d4 > airTun_->stickMin ? 0x102 : 0x2;
        if (webZipLaunch(flags)) return true;
        groundSlingReq_ = slingshotCheck(flags);
        return false;
    }

    // ---- ground slingshot: 0x111b670 -> TransitionSlingshot +0x3e8 with its ZipTarget, after the point launch
    // (HostSlingshot: HeroStateSlingshotPlant, launch into HeroStateSwingJump type 0x12)

    // STAND-IN: the transitions between the point launch and +0x3e8 (+0x418, 0x1139300, +0x428, +0x410) are not
    // run, as in webZipLaunch.
    bool slingshotCheck(uint32_t flags) {
        if (tm().f7d0 >> 24 & 1) return false;  // HTM +0x7d3 bit 0
        if (tm().f7c0 >> 28 & 1) return false;
        const ZipFrame zf = zipFrameIn();
        uint8_t zt[0x64];
        zip_.zipTarget(flags, zf, zt);
        return sling_.request(slingFrameIn(), zt, zip_.tdWorld(zf, *world_));
    }

    SlingshotFrame slingFrameIn() {
        SlingshotFrame f{};
        f.dt = dt_;
        f.hero = sling_.active() ? sling_.pose() : xf_;
        f.tm = &tm();
        f.input = input_.get();
        f.tracker = &tracker();
        f.trackerHost = &trackerHost_;
        f.momentum = &momentumCfg();
        std::memcpy(&f.aeroMeterMax, tun_->cfg + 0x1028, 4);
        f.perks = &Perks();
        f.zipComp = zip_.targetingFlags().zip_comp;
        f.moverImage = mover_;
        f.lines = &stateLines_;
        f.camera = &slingCamera_;
        return f;
    }

    void slingFrame() {
        jumpReq_ = nullptr;
        slingNext_ = SlingNext::None;
        const bool entry = slingEntry_;
        slingEntry_ = false;
        if (sling_.frame(slingFrameIn(), entry, slingHost_)) {
            slingPose();
            return;
        }
        const SlingNext next = slingNext_;
        slingNext_ = SlingNext::None;
        switch (next) {
            case SlingNext::Jump:
                if (!jumpReq_) throw std::logic_error("slingshot launch without its jump request");
                air_.stateChanged(now_);
                move_ = Move::SwingJump;
                stateChange(ZipState::SwingJump);
                air_.enterSwingJump(*jumpReq_, airFrame());
                airMotion();
                return;
            case SlingNext::Ground:
                air_.stateChanged(now_);
                groundEnter();
                return;
            case SlingNext::None: break;
        }
        throw std::runtime_error("slingshot left for a state the host does not run");
    }

    void slingPose() {
        const Mat4& p = sling_.pose();
        disp_ = xyz(p.r[3]) - pos_;
        xf_ = p;
        xf_.r[3] = {pos_.x, pos_.y, pos_.z, 1};
        forward_ = pedForward(xf_);
    }

    struct SlingHostImpl final : SlingshotHost {
        Ported* o = nullptr;
        void animAdvance() override { o->animAdvance(); }
        bool swingJump(const Vec3& vel, const st::SwingJumpData& d) override {
            if (!st::TransitionSwingJump(o->tm(), vel, d, 0x12, 8, kUp, o->jumpEnv_)) return false;
            o->slingNext_ = SlingNext::Jump;
            return true;
        }
        void zipLockout(float t) override { o->zip_.lockout(t, false); }
        // HTM +0x68 TransitionIdle(1, 0, 0, 1, 0x1e6e13d8, 0, 1.0, 0, 0, 0, 1, 0.0, 0)
        bool idle() override {
            if (!o->groundRequestIdle({true, false, false, true, 0x1e6e13d8, nullptr, 1.0f, false, false, true, false, 0.0f,
                                       false}))
                return false;
            o->slingNext_ = SlingNext::Ground;
            return true;
        }
    };

    // ---- the ground states (HostGround): they submit their own motion and leave before a requested state enters

    GroundFrame groundFrameIn() {
        float sx, sy;
        msm2::input::CameraStick(rawPad(pad_).rx, rawPad(pad_).ry, camTun_->stick_snap != 0, &sx, &sy);
        return {now_, dt_, double(dt_), cam_, sx, sy, &tm(), input_.get(), this, &aim_, &tracker(), &lock_,
                &dropoff_.state(), aimMgr_.type(), macroTime_, avoid_.data(), int32_t(avoid_.size()), attitude_.mode()};
    }

    // The avoid list [cache+0x2c0] (fn_1095540, a component batch before the hero states): the entities within 10 m of the hero's position (0x52f9bec), at
    // most 64 (+0x180 = 0x40, 0x1094d99), each with its id (+0), position (+4), velocity (+0x10) and distance from
    // the hero (+0x1c). The bump byte (+0x22: a ped that started touching the hero, 0x1095995) stays 0 here as on
    // the whole MSM2 flat take (dev/claude_ground_watch_avoid).
    void avoidFill() {
        world_->crowd(actorPos(), 10.0f, crowd_);
        avoid_.clear();
        for (const CrowdPed& c : crowd_) {
            if (avoid_.size() == 64) break;
            msm2::state::AvoidPoint p{};
            std::memcpy(p.pad0, &c.entity, 4);
            p.pos = c.pos;
            std::memcpy(p.pad10, &c.velocity, 12);
            p.radius = length(c.pos - actorPos());
            avoid_.push_back(p);
        }
    }

    ZipState groundZipState() const {
        switch (ground_->state()) {
            case HostGround::State::Idle: return ZipState::Idle;
            case HostGround::State::Run: return ZipState::Run;
            case HostGround::State::JumpLandIdle: return ZipState::JumpLandIdle;
            case HostGround::State::JumpLand: return ZipState::Ground;
            case HostGround::State::IdleChargeJump: return ZipState::IdleChargeJump;
            case HostGround::State::RollLand: return ZipState::RollLand;
            case HostGround::State::AimModeIdle: return ZipState::AimModeIdle;
            case HostGround::State::MeleeLand: return ZipState::MeleeLand;
            case HostGround::State::MeleeLandIdle: return ZipState::MeleeLandIdle;
            case HostGround::State::JumpDodgeLand: return ZipState::JumpDodgeLand;
            case HostGround::State::Roll: return ZipState::Roll;
            case HostGround::State::HitReact: return ZipState::HitReact;
            case HostGround::State::ReactRecover: return ZipState::ReactRecover;
            default: throw std::logic_error("ground: no active state for HTM state change");
        }
    }

    void nativeLanding(const LandRequest& request) {
        const auto* idle = std::get_if<st::JumpLandIdleData>(&request.data);
        const auto* run = std::get_if<st::JumpLandData>(&request.data);
        const auto* roll = std::get_if<st::AnimMotionData>(&request.data);
        const auto* dodgeLand = std::get_if<st::JumpDodgeLandRequest>(&request.data);
        // AirDriver::check ran its driver/processor OnExits before returning this request.
        if (request.transform) {
            xf_ = *request.transform;
            pos_ = xyz(xf_.r[3]);
            forward_ = pedForward(xf_);
        }
        const auto* recover = std::get_if<st::ReactRecoverRequest>(&request.data);
        if (idle) ground_->request(*idle);
        else if (run) ground_->request(*run);
        else if (roll) ground_->request(*roll);
        else if (recover) ground_->request(*recover);
        else ground_->request(*dodgeLand);
        groundEnter();
    }

    // TM +0x68 TransitionIdle / +0x70 TransitionRun from a traversal state's CheckTransitions, at the actor of the call.
    bool groundRequestIdle(const st::TransitionIdleArgs& a) {
        hostMover_.actor = xf_;
        return ground_->requestIdle(groundFrameIn(), a, groundHost_);
    }
    bool groundRequestRun(const st::TransitionRunArgs& a) {
        hostMover_.actor = xf_;
        return ground_->requestRun(groundFrameIn(), a, groundHost_);
    }

    // The ground state HostGround holds the request for, entered after the requesting state's OnExits ran.
    void groundEnter() {
        move_ = Move::Ground;
        onGround_ = true;
        hostMover_.actor = xf_;
        hostMover_.frameDt(dt_);
        ground_->enterRequested(groundFrameIn(), groundHost_);
        stateChange(groundZipState());
        xf_ = hostMover_.actor;
        forward_ = pedForward(xf_);
        disp_ = moverFull().queued - pos_;
        groundHandBack();
    }

    // Output::settled: Idle or Run on the ground (the mover's contact time +0x6dc positive) with the graph showing the
    // class alone. On a ground state's first frame the landing (roll) clip still carries the pose and its crossfade
    // into the class is MSM2's; GTA's motion state forced at a hand-back drops the held clip, so a landing pose handed
    // over at run speed stood Trevor up in one frame (hpni-20261006-044504 corners_turns 397).
    bool settled() {
        return move_ == Move::Ground && moverFull().contactTime > 0.0f &&
               (ground_->state() == HostGround::State::Idle || ground_->state() == HostGround::State::Run) &&
               anim_.heroGraph().Layer(0).size() == 1;
    }

    // Traversal-only mode borrows MSM2's ground states only until they settle (Output::settled); there GTA locomotion
    // takes over. Off the ground MSM2's state keeps running and its own CheckTransitions take the fall: air_tricks'
    // mount vault ended in Run over an 18 m drop, and the hand-back left Trevor to GTA's fall and parachute
    // (airmelee4-20261005-193513 peter_air_tricks_perch row 249). The host's own ground must be under him too: that Run
    // was on a parapet top the traversal's world has and GTA's does not (GTA height above ground 17.95 m;
    // part8c-20261006-024625 rows 249-328: GTA ran him off it into its fall).
    void groundHandBack() {
        if (handBackOnGround_ && hostGround_ < kHandBackGround && settled()) grounded_ = true;
    }

    st::GroundJumpWorld groundJumpWorld() {
        return {false, mover_[0x45c] != 0, moverFull().contactTime, trkF(0x2fc), airTun_->stickMin,
                air_.jumpTemplate(kJumpGround).typeId, 0};
    }

    struct GroundHostImpl final : GroundHost {
        Ported* o = nullptr;
        void aimTargetTick() override { o->wam_->clearBuffered(); }
        bool swim(uint32_t arg, bool forced, const uint8_t* data) override { return o->swim(arg, forced, data); }
        bool fall(const Vec3& vel, bool force, bool sprint) override {
            if (!force && !(-0.07f > o->moverFull().contactTime)) return false;
            o->groundFall_ = st::DefaultFallRequest();
            if (sprint) o->groundFall_.flags98 |= 8;
            o->groundFallVel_ = vel;
            o->groundFallReq_ = true;
            return true;
        }
        bool jump() override {
            const st::RunDriver& d = o->run_->driver();
            const st::RunJumpIn in{d.sprint != 0, false, d.momentum, d.dir, o->airTun_->sprintAngleMax,
                                   o->airTun_->sprintMoveStart};
            const st::RunJump j = st::RunJumpRequest(in, o->groundEnv_);
            return st::TransitionGroundJump(o->tm(), j.type, 0x22, nullptr, &j.data, 0.2f, o->groundJumpWorld(),
                                            o->groundEnv_);
        }
        bool groundJump(uint8_t type, uint32_t flags, float window) override {
            return st::TransitionGroundJump(o->tm(), type, flags, nullptr, nullptr, window, o->groundJumpWorld(),
                                            o->groundEnv_);
        }
        bool landingJump(uint8_t type, uint32_t flags, const st::SwingJumpData& data, float window) override {
            return st::TransitionGroundJump(o->tm(), type, flags, nullptr, &data, window, o->groundJumpWorld(),
                                            o->groundEnv_);
        }
        int32_t cameraMode() override { return o->camera_.controller().mode; }
        void cameraTargetMode(int mode, int blend) override { o->camera_.targetMode(mode, blend); }
        bool landingFall(const Vec3& vel, const st::FallRequest& data) override {
            if (!(-0.07f > o->moverFull().contactTime)) return false;
            o->groundFall_ = data; o->groundFallVel_ = vel; o->groundFallReq_ = true; return true;
        }
        void cameraLandBlend() override {
            auto& c = o->camera_.controller();
            c.eb0 = 1.0f;
            c.ebb = 1;  // 0xf7dec0(controller, 1): eb0=max(1,0), ebb=1
        }
        bool wallEngage() override {
            o->groundWallCheck();
            return o->groundWall_ != GroundWall::None;
        }
        bool wallRun() override {
            if (!o->wallRun_->request(8, nullptr, 0, 0.0f, o->wallRunFrameIn(), o->wallRunHost_)) return false;
            o->groundWall_ = GroundWall::WallRun;
            return true;
        }
        // 0x111b670: the point launch +0x400, TransitionSlingshot +0x3e8 (slingshotCheck; the slots between them as
        // webZipLaunch says), then the web zip.
        bool webZip(uint32_t mode, uint32_t type) override {
            if (o->webZipLaunch(mode)) {
                o->groundLaunchReq_ = true;
                return true;
            }
            if ((o->groundSlingReq_ = o->slingshotCheck(mode))) return true;
            return o->zipStart(mode, type);
        }
        // STAND-IN: ground TransitionPerchEnter/BeamMove and dodge roll need their own TM request adapters.
        bool perch() override { return false; }
        bool beamMove(uint8_t) override { return false; }
        bool perchForce() override { return false; }  // STAND-IN as perch(): the ground TransitionPerch is not hosted
        void dodgeContinue() override { o->dodge_.cont(o->now_); }
        void dropoffDirection(const Vec3& v) override { o->dropoff_.requestDirection(v); }
        // TM +0xc8 TransitionRoll: with mover contact (+0x6dc > 0) the dodge type is 0x20: TM +0xd8's
        // HeroStateDodgeToWall (dodgeWallReq_), else the ground roll HeroStateRoll (requested on the ground states).
        // Without contact (a ground state keeps running until contact is below -0.07 s: Run off a curb or down a
        // slope) 0x1087060 gives 0x24 and 0x11048d0 takes TransitionJump: HeroStateAirDodge, entered after the ground
        // state's OnExit (groundLeft's dodgeEnter), as from the air.
        bool roll(float t, uint32_t flags) override {
            const HostDodge::RollResult r = o->dodge_.roll(o->dodgeFrameIn(false, false), t, nullptr, flags, o->rollHost_);
            if (r.dodge) o->dodgeReq_ = r.dodge;
            if (r.roll) o->ground_->request(*r.roll);
            return r.dodge || r.wall || r.roll;
        }
        bool dodgeJump(float window, const Vec3* dir, uint32_t flags, const st::SwingJumpData* data) override {
            o->dodgeReq_ =
                o->dodge_.transitionJump(o->dodgeFrameIn(false, false), window, dir, 0, flags, data, -1.0f, -1);
            return o->dodgeReq_.has_value();
        }
        void dodgeStart(int32_t type, const Vec3& dir) override { o->dodge_.start(o->now_, uint32_t(type), dir); }
        bool dodgeCounterRecord(uint32_t target) override { return o->dodge_.counterRecord(target); }
        void dodgeHint(const Vec3& dir) override { o->dodge_.setHint(dir); }
        void dodgeHintClear() override { o->dodge_.clearHint(); }
        void dropoffOverride(const Vec3& dir) override { o->dropoff_.overrideDirection(dir); }
        bool predict(msm2::predict::TrajectoryResult& r, const msm2::predict::PredictArgs& a) override {
            return o->groundPredict_.predict(*o->world_, o->mover_, r, a);
        }
        bool freeRun() override {
            if (!o->groundFreeRunCheck()) return false;
            o->groundMountReq_ = !o->groundJumpReq_ && o->downNext_ == DownNext::None;
            return true;
        }
        void immunity(uint32_t bit, bool on) override {
            if (bit >= 64) throw std::logic_error("HeroHealth immunity past +0x220's qword");
            o->health_.immunities = on ? o->health_.immunities | (1ull << bit) : o->health_.immunities & ~(1ull << bit);
        }
        void dodgeReset() override { o->dodge_.hitReset(); }
        bool dodgeQueued() override { return (o->dodge_.manager().b[0x1d98] & 0xc) != 0; }
        const st::HeroReactConfig& reactConfig() override { return o->hitTun_->react; }
        void animAdvance() override { o->animAdvance(); }
        bool melee() override {
            if (!o->meleeAttack()) return false;
            o->groundMeleeReq_ = true;
            return true;
        }
        bool webLineFire() override {
            if (o->webStrike_.transition(o->webStrikeFrameIn())) {
                o->groundWebStrikeReq_ = true;
                return true;
            }
            // No ped for the line: the web throw of the vehicle the camera looks at (OURS: MSM2's own request of a throwable is HTM +0x270 on its L1 + R1
            // target; HostWebWhip::requestObject builds that request's state). As HTM +0x270 0x110dd50 it asks for the button's press inside TM +0x9c
            // (0x1056430) and consumes it when the state is taken (0x1056b90); the ground states call this hook every frame. The state fires its own line and
            // needs the button held through its prepare clip.
            if (!o->requestVehicleWhip()) return false;
            o->groundWebWhipReq_ = true;
            return true;
        }
        bool weaponFire() override {
            if (!o->webShooter_->transition(o->webShooterFrameIn(), 0)) return false;
            o->groundWebFireReq_ = true;
            return true;
        }
        // HTM 0x11396f0 before the next ground state's OnEnter: the camera target and the DropoffHunter's override.
        void stateChange() override {
            o->camTarget_.stateChange();
            o->dropoff_.clearOverride();
        }
    };

    // ---- hit reactions: HeroHealth's record of GTA's hits, TransitionHitReact 0x1115bc0 -------------------------

    void hit(const HeroHit& h) override { hits_.push_back(h); }
    std::string hitNote() override { return std::exchange(hitNote_, {}); }
    std::string finisherCameraRow() const override {
        if (grabShot_.active()) {  // [ours] the grab camera (grabcam.h): "grabcam/back m/lens deg/blend weight/the vehicle's half/circle/orbit height"
            char g[96];
            std::snprintf(g, sizeof g, "grabcam/%.1f/%.1f/%.2f/%.1f/%.1f/%.1f", grabShot_.pose().back, grabShot_.pose().fov * 57.29578f, grabShot_.weight(), grabbed_.half, grabbed_.circle, grabbed_.orbitY);
            return g;
        }
        if (!animCam_.active()) return "-";
        char b[64];
        std::snprintf(b, sizeof b, "/%.3f/%.1f/", animCam_.clipTime(), animCam_.fov() * 57.29578f);
        return animCamName_ + b + animCamHow_;
    }
    std::string stairsRow() const override {
        const StairSmoother::Debug& d = stairs_.debug();
        char b[160];
        std::snprintf(b, sizeof b, "%.4f/%.4f/%.4f/%.4f/%d/%d/%.3f/%.2f/%d/%d", stairs_.lift(), pos_.y, d.mean, d.under, d.up, d.down, d.blend, d.weight, d.proxied ? 1 : 0,
                      static_cast<int>(move_));
        return b;
    }
    void threat(const ThreatInput& in) override { threats_->input(in); }

    // GTA's hits since the last step (Traversal::hit), each through HeroHealth vf11 0xee4c00's knockback rule and vf12
    // 0xee5460's record (Health::RecordPacket 0x346ffc0: the packet applied at this frame's clock; the stagger meter).
    void hitRecord() {
        hitNoteDue_ = !hits_.empty();
        for (const HeroHit& h : hits_) {
            uint8_t* p = hitPacket_.data();
            std::memset(p, 0, st::kPktSize);
            const auto put = [p](uint32_t off, const auto& v) { std::memcpy(p + off, &v, sizeof v); };
            put(st::kPktDamager, h.attacker ? kHitAttacker : 0u);
            put(st::kPktType, h.type);
            put(st::kPktCategory, h.category);
            put(st::kPktAmount, h.amount);
            put(st::kPktKnockback, h.knockback);
            put(st::kPktKnockbackAmount, h.knockbackAmount);
            put(st::kPktHitDirection, h.hitDirection);
            if (h.attacker) hitAttackerPos_ = h.attackerPos;
            st::HeroHealthImmunity(p, health_.immunities);
            const double previous = health_.appliedTime;
            health_.packet = health_.applied = p;
            health_.appliedTime = now_;
            st::HeroHealthStagger(health_, p, previous, now_, hitTun_->consecutiveHitTime);
            // The applied packet's DamageEvent 0xa37b9229 to the hero (its payload is the packet from +0x138), the
            // target's ActorFilterTypes kHero | kLocalHero at +0x2a8: the hero's damage Conduits.
            uint8_t* ev = sendActorEvent(0xa37b9229);
            std::memcpy(ev + st::kPktDamager, p + st::kPktDamager, st::kPktSize - st::kPktDamager);
            const uint32_t target = 3;
            std::memcpy(ev + 0x2a8, &target, 4);
        }
        hits_.clear();
    }

    struct HitReactEnvImpl final : st::HitReactEnv, st::CombatLocationCalls {
        Ported& o;
        explicit HitReactEnvImpl(Ported& p) : o(p) {}
        bool HealthDead() override { return false; }  // GTA owns death: a dead ped is GTA's before the step
        float TimeSinceHit() override { return st::HeroHealthTimeSinceHit(o.health_, o.now_, false); }
        // 0xee5bd0 is false while HeroHealth +0x230 bit 5 is clear (Peter in free roam: dev/hitref-cfg).
        bool Invulnerable(const uint8_t*) override { return false; }
        void Reacted() override { o.health_.reactedTime = o.now_; }
        void ClearStagger() override { o.health_.stagger = 0.0f; }
        Vec3 NormalVelocity() override { return st::MoverUpVelocity(o.smover()); }
        uint32_t StateClass() override { return o.zip_.stateClass(); }
        // The host's states derive from none of the classes TransitionHitReact asks about (HeroStatePileOnBase,
        // HeroStateWallCrawlSplineIdle / Move).
        bool StateIsA(uint32_t, uint32_t) override { return false; }
        bool SyncedAttacker() override { return false; }  // no synced attacks in GTA
        const void* Entity(uint32_t handle) override { return handle == kHitAttacker ? &o.hitAttackerPos_ : nullptr; }
        Vec3 EntityPos(const void* e) override { return *static_cast<const Vec3*>(e); }
        bool EntityEnviroInteract(const void*) override { return false; }
        bool EntityTrainCar(const void*) override { return false; }
        Vec3 TrackerUp() override { return {o.trkF(0x64), o.trkF(0x68), o.trkF(0x6c)}; }
        bool CustomData(uint32_t, void*, uint32_t) override { return false; }  // the host's packets carry none
        bool CustomOverride(st::CustomOverrideHeroReact*) override { return false; }
        bool CustomAirHang(st::CustomDamagedAirHang*) override { return false; }
        bool CustomStuckToAttacker() override { return false; }
        bool CustomThrowTarget() override { return false; }
        bool CustomKnockdownTarget() override { return false; }
        bool AutoDodge(const void*, const Vec3&, int32_t) override { return false; }  // no HeroAutoDodgeDamage attacker
        bool MacroActive() override { return (o.macro() & 0x10) == 0x10; }  // HeroMacroStateBase vf13 0x3480030(0x10)
        int8_t ElevationIndex() override {
            const uint32_t tag = o.anim_.heroGraph().Tag(0x6341694);
            const auto& e = o.run_->tuning().gaitEnum;
            for (size_t i = 0; i < e.size(); ++i)
                if (e[i] == tag) return int8_t(i);
            return -1;  // 0x30bcfd0: not in the table
        }
        bool Coop() override { return false; }
        uint64_t Handle(const void* e) override {
            if (e != &o.hitAttackerPos_) throw std::logic_error("hit react: a handle of another entity");
            return kHitAttacker;
        }
        uint32_t WebF1f0() override { return st::CombatLocation(*this); }  // 0xfb9650([cache+0x1f0])
        // 0xfb9650's reads as DodgeWallEnv answers them: the macro, the actor's BeamIdle and WallGrasp, mover +0x6dc.
        bool Macro(uint32_t mask) override { return (o.macro() & mask) != 0; }
        // The perch states' HeroStateBeamIdle processor (HostBeam's; macro 0x100000 is set only while perched).
        const uint8_t* BeamIdle() override {
            if (o.move_ != Move::Perch) throw std::logic_error("hit react: the combat location's BeamIdle lookup outside a perch");
            return reinterpret_cast<const uint8_t*>(&o.beam_.idleProc());
        }
        bool WallGrasp() override {
            return o.move_ == Move::WallCrawl && o.crawl_->state() == HostWallCrawl::State::Grasp;
        }
        float MoverF6dc() override { return o.moverFull().contactTime; }
        bool RequestHitReact(const st::HitReactRequest& r) override {
            o.hitReq_ = r;
            return true;
        }
        bool RequestAirHitReact(const st::AirHitReactBytes& r) override {
            o.airHitReq_.emplace();
            std::memcpy(o.airHitReq_->data(), r, sizeof r);
            return true;
        }
        bool EnvironmentVentVolume() override { return false; }
        bool RequestWallCrawlHitReact(int8_t) override {
            throw std::logic_error("hit react: HeroStateWallCrawlHitReact (.data 0x99e7af8 is 1: not reached)");
        }
        // TM vf+0x5a0 TransitionWallCrawlToFall 0x1126250(1, 0, 0): the crawl's release (HostWallCrawl::hitRelease).
        bool WallRelease() override {
            if (o.move_ != Move::WallCrawl) throw std::logic_error("hit react: a wall release outside the crawl");
            return o.hitRelease_ = o.crawl_->hitRelease(o.crawlFrameIn(), o.crawlHost_);
        }
    };

    // HTM vf263 0x1133fd0 from TM vf12 0x1102720, before the state's CheckTransitions: its pre-checks (scripted,
    // death and interaction states: none on the host) and TransitionHitReact 0x1115bc0. A reaction it requested is
    // entered here, after the current state's OnExits.
    bool hitReactCheck() {
        hitReq_.reset();
        airHitReq_.reset();
        hitRelease_ = false;
        HitReactEnvImpl env(*this);
        const st::HitReactWorld w{&health_, reinterpret_cast<const st::HitReactMover*>(mover_), &hitTun_->react, now_,
                                  false, false, 0, 0};
        const double a00 = st::TmGet<double>(tm(), 0xa00), a08 = st::TmGet<double>(tm(), 0xa08);
        const int a10 = st::TmGet<int8_t>(tm(), 0xa10);
        const bool taken = st::TransitionHitReact(tm(), w, env);
        if (hitNoteDue_) {
            char b[256];
            std::snprintf(b, sizeof b,
                          "f7d0=%x f801=%x l7c0=%x gap=%.3f f6e0=%.3f up_vy=%.2f since=%.3f a10=%d a00=%.2f a08=%.2f taken=%d%s",
                          tm().f7d0, uint32_t(tm().f801), st::TmGet<uint32_t>(tm(), 0x7c0), w.mover->groundGap, w.mover->f6e0,
                          st::MoverUpVelocity(smover()).y, st::HeroHealthTimeSinceHit(health_, now_, false), a10,
                          a00 - now_, a08 - now_, int(taken),
                          !taken ? "" : airHitReq_ ? " air" : hitReq_ ? " ground" : hitRelease_ ? " release" : " other");
            hitNote_ = b;
            hitNoteDue_ = false;
        }
        if (!taken) return false;
        if (hitRelease_) {  // on a wall: the crawl's release into HeroStateWallCrawlToFall, which the crawl runs on
            hitRelease_ = false;
            const WallCrawlFrame cf = crawlFrameIn();
            crawl_->hitReleaseEnter(cf, crawlHost_);
            crawlPose();
            return true;
        }
        if (move_ == Move::Ground && hitReq_) {  // a ground state's OnExits, then HeroStateHitReact (HostGround)
            hostMover_.actor = xf_;
            hostMover_.frameDt(dt_);
            ground_->hitReact(groundFrameIn(), groundHost_, *hitReq_);
            stateChange(groundZipState());
            xf_ = hostMover_.actor;
            forward_ = pedForward(xf_);
            disp_ = moverFull().queued - pos_;
            return true;
        }
        hitLeave(airHitReq_.has_value());
        if (airHitReq_) {
            airHitReactStart();
            return true;
        }
        ground_->request(*hitReq_);
        groundEnter();
        return true;
    }

    // TransitionHitReact took HeroStateAirHitReact (toAir: a HeroStateJump) or HeroStateHitReact before the current
    // state's CheckTransitions: the current state's OnExits. The air driver's states leave inside the air reaction's
    // entry (AirDriver::begin), else through AirDriver::leaveFor.
    void hitLeave(bool toAir) {
        hostMover_.actor = xf_;
        hostMover_.frameDt(dt_);
        switch (move_) {
            case Move::Ground:
                ground_->leave(groundFrameIn(), groundHost_);
                onGround_ = false;
                return;
            case Move::Jump:
            case Move::Fall:
            case Move::SwingRelease:
            case Move::SwingJump:
            case Move::LaunchAir:
                if (!toAir) air_.leaveFor(kClassHitReactLocal, airFrame());
                return;
            case Move::Swing: swingOnExits(); break;
            case Move::Zip:
                zip_.leave(zipFrameIn(), zipHost_);
                msm2::zip::ProcExitMover(moverFull());
                zip_.exitLines(0, stateLines_);
                break;
            case Move::LaunchPull:
                launchEntry_ = false;
                launch_.leave(launchFrameIn(), launchHost_);
                break;
            case Move::Glide: {
                wings_.leave(wingsFrame(), *this);
                namespace ab = msm2::abilities;
                ab::WingsStateExit(toAir ? ab::WingsNext::Jump : ab::WingsNext::Other, 0, wingsState_);
                break;
            }
            case Move::LedgeCrest: ledgeCrest_.exit(toAir, tracker(), trackerHost_, stateLines_); break;
            case Move::WallRun:
                if (wallRunEntry_) wallRunEntry_ = false;  // requested, not yet entered
                else wallRun_->leave(wallRunFrameIn(), wallRunHost_);
                break;
            case Move::WallCrawl:
                if (crawlEntry_) crawlEntry_ = false;  // requested, not yet entered
                else crawl_->leave(crawlFrameIn(), crawlHost_);
                break;
            case Move::SwingKick:
                kick_.exit(kickFrameIn(), *world_);
                // vf13's ExitAnim: the hero graph's layer-0 rate back to 1 (0x28ce590) and 0x28cb150(anim, 0).
                anim_.graph().SetRate(1.0f, 0);
                anim_.graph().Restart(0);
                zip_.dodgeWallClear();
                break;
            case Move::SprintMount: sprintMount_->leave(sprintMountFrameIn(), sprintMountHost_, sprintMountCam_); break;
            case Move::PivotDismount: pivot_->exit(pivotFrameIn()); break;
            case Move::Perch:
                beam_.leave(beamFrameIn(), beamHost_);
                beamState_ = HostBeam::State::None;
                break;
            case Move::ScaledLedge: scaledLedge_->leave(scaledLedgeFrameIn(), sprintMountCam_, scaledLedgeExits_); break;
            case Move::LedgeVault: ledgeVault_->leave(ledgeVaultExits_, ledgeVaultCam_); break;
            case Move::Slingshot:
                slingEntry_ = false;
                sling_.leave(slingFrameIn(), slingHost_);
                break;
            case Move::VaultDismount:
                vaultDismount_->leave(vaultDismountFrameIn(), vaultDismountHost_, vaultDismountCam_);
                break;
            case Move::DodgeToWall: dodgeWall_.exit(dodgeWallFrameIn(), dodgeWallHost_); break;
            case Move::MeleeSynced: synced_.exit(meleeFrameIn()); break;
            case Move::JumpToAirTarget: jumpAir_.exit(jumpAirFrameIn(), false); break;
            case Move::WallFlop: wallFlopExit(); break;
            case Move::WebFire: webShooter_->exit(webShooterFrameIn()); break;
            case Move::SyncedThrow: syncedThrow_.exit(syncedThrowFrameIn()); break;
            case Move::WebWhip: webWhip_.exit(webWhipFrameIn()); break;
        }
        air_.stateChanged(now_);
    }
    // The air reaction's OnEnters (the air driver's own state's OnExits first) and its first motion.
    void airHitReactStart() {
        air_.enterHitReact(*reinterpret_cast<const st::AirHitReactBytes*>(airHitReq_->data()), airFrame());
        airHitReq_.reset();
        move_ = Move::Jump;
        onGround_ = false;
        afterZip_ = false;
        stateChange(ZipState::AirHitReact);
        airMotion();
    }

    // ---- wall flop: HeroStateWallFlop (processor 0x133ea40..) and HeroStateWallFlopLocal (driver 0x133f5b0..),
    // requested by the air reaction's TM vf208 (wallFlopReq_).
    struct WallFlopCalls final : st::WallFlopProcEnterCalls, st::WallFlopProcExitCalls, st::WallFlopBatchCalls,
                                 st::WallFlopDriverEnterCalls, st::WallFlopDriverExitCalls {
        Ported& o;
        msm2::animgraph::Graph& g;
        explicit WallFlopCalls(Ported& p) : o(p), g(p.anim_.heroGraph()) {}
        // processor OnEnter
        void StateOnEnter() override { o.wallFlopEnter_ = o.now_; }
        const Mat4& Transform() override { return o.xf_; }
        uint32_t HandleId(const uint8_t* h) override {
            uint32_t id;
            std::memcpy(&id, h, 4);
            return id;
        }
        void GraphRestart() override { g.Restart(0); }
        void SetGraphVar(uint32_t name, uint32_t value) override { g.SetTag(name, value); }
        void GraphRequest(uint32_t cls) override { g.Request(cls, -1.0f); }
        float ActorValue(uint32_t hash) override {  // 0x3256ed0: layer 0's first event of the type, -1 without
            const auto* c = g.Current(0);
            if (!c) return -1.0f;
            const auto e = g.FirstEvent(*c, hash);
            return e ? e->time : -1.0f;
        }
        float LayerDuration() override { return g.LayerDuration(0); }
        void MoverFlags() override { o.moverFull().flags2 |= 0xa0u; }
        void MoverSetF5c8(float a, float b, float c) override {  // Mover_SetF5c8 0x3514e50: radians
            constexpr float kDegToRad = 0.017453292f;
            o.moverFull().facingRates = {a * kDegToRad, b * kDegToRad, c * kDegToRad};
        }
        Vec3 MoverVelocity() override { return o.moverVel(false); }  // vf+0x80(&v, 0)
        void ImpactEffect(const Mat4&) override {}  // HeroWallGraspStartEvent: no effect receiver on the host
        void MacroSet(uint32_t) override {}         // Ported::macro() answers the state's macro bits
        // The wall's damage packet to the hero: Amount c6 (0 from the host's air reactions, whose requests carry no
        // custom value), KnockbackLevel 0. GTA owns the health: no damage to apply, no reaction to take.
        void SelfDamage(const Vec3&, const Vec3&, const Vec3&, uint32_t, float c6) override {
            if (c6 != 0.0f) throw std::logic_error("wall flop: a damage amount from a custom value");
        }
        // processor OnExit
        void BaseOnExit() override {}
        void MoverFlagsClear() override { o.moverFull().flags2 &= ~0xa0u; }
        void MacroClear(uint32_t) override {}
        // batch
        Vec3 ActorPosition() override { return o.pos_; }
        Vec3 PlatformDir(const Vec3&, const Vec3& d) override { return o.surfaces_.dir(d); }
        Vec3 PlatformPoint(const Vec3& p) override { return o.surfaces_.point(p); }
        float TimeInPhase() override { return float(o.now_ - o.wallFlopEnter_); }
        void HeroMove(const Vec3& disp, const Vec3& facing) override {
            o.disp_ = disp;
            o.moverFacing(facing, false);
        }
        void WallFeet(const Vec3& v) override { msm2::mover::WallFeet(o.hostMover_.lifts, o.moverFull(), v); }
        // driver OnEnter
        void BaseOnEnter() override {}
        // The actor's transform block: the matrix, then its scales at +0x70 (the hero's are 1).
        struct ActorBlock {
            Mat4 m;
            uint8_t pad[0x30];
            float scale[3];
        } actor{};
        const uint8_t* Actor() override {
            actor.m = o.xf_;
            actor.scale[0] = actor.scale[1] = actor.scale[2] = 1.0f;
            return reinterpret_cast<const uint8_t*>(&actor);
        }
        // HeroCameraConfig +0x1b8 ShakeWebRushLandWall (camerashake_webrush_land_wallcrawl.config), "Wall Flop Impact".
        void CameraShake() override { o.shakes_.spawn(0xa37eda1d1357005d, true, false); }
        void HunterWanted(const Vec3& v) override { o.wallRun_->hunter().setWanted(v); }
        // driver OnExit
        void BaseLocalOnExit() override {}
        bool HasHunter() override { return true; }
        void HunterExit() override { o.wallRun_->hunter().setWanted({0.0f, 0.0f, 0.0f}); }
    };

    // After the air reaction's OnExits: the driver's OnEnter, the processor's, then this frame's batch.
    void wallFlopEnter() {
        move_ = Move::WallFlop;
        afterZip_ = false;
        air_.stateChanged(now_);
        stateChange(ZipState::WallFlop);
        camTarget_.stateChange();
        WallFlopCalls c(*this);
        st::WallFlopDriverOnEnter(wallFlopD_, *wallFlopReq_, c);
        st::WallFlopProcOnEnter(wallFlopP_, *wallFlopReq_, c);
        wallFlopReq_.reset();
        wallFlopBatch();
    }
    void wallFlopBatch() {
        animAdvance();
        WallFlopCalls c(*this);
        st::WallFlopBatch(wallFlopP_, dt_, c);
    }
    void wallFlopExit() {
        WallFlopCalls c(*this);
        st::WallFlopDriverOnExit(c);
        st::WallFlopProcOnExit(c);
    }
    // CheckTransitions (the fall once the clip ends), then the batch.
    void wallFlopFrame() {
        groundFallReq_ = false;
        hostMover_.actor = xf_;
        struct Check final : st::WallFlopCheckCalls {
            Ported& o;
            explicit Check(Ported& p) : o(p) {}
            bool LayerDone() override { return o.anim_.heroGraph().NearEnd(0.0f, 0); }  // 0x3673dc0, as LedgeVault's
            Vec3 MoverVelocity() override { return o.moverVel(true); }  // vf+0x80(&v, 1)
            bool Fall(const Vec3& vel) override { return o.groundHost_.fall(vel, true, false); }  // TM +0xb0
        } c(*this);
        if (!st::WallFlopCheck(wallFlopD_, c)) {
            wallFlopBatch();
            return;
        }
        wallFlopExit();
        air_.stateChanged(now_);
        groundLeft();
    }

    void groundFrame() {
        groundJumpReq_ = groundLaunchReq_ = groundMountReq_ = groundSlingReq_ = groundFallReq_ = groundMeleeReq_ = groundWebStrikeReq_ = groundWebWhipReq_ = false;
        groundWall_ = GroundWall::None;
        downNext_ = DownNext::None;
        hostMover_.actor = xf_;
        hostMover_.frameDt(dt_);
        const HostGround::State before = ground_->state();
        const GroundFrame f = groundFrameIn();
        bool alive;
        if (before == HostGround::State::None) {
            alive = groundSeedVel_ &&
                    ground_->requestRun(f, {1, false, false, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f},
                                        groundHost_);
            groundSeedVel_.reset();
            if (!alive)
                alive = ground_->requestIdle(f, {true, false, false, false, 0xffffffff, nullptr, 1.0f, false, false,
                                                 false, false, 0.0f, false}, groundHost_);
            if (alive) ground_->enterRequested(f, groundHost_);
        } else {
            alive = ground_->frame(f, groundHost_);
        }
        if (alive) {
            if (before != ground_->state()) stateChange(groundZipState());
            // Idle/Run already called MoverStandard_Move/Face/Hold. Keep the queued position and its turn.
            xf_ = hostMover_.actor;
            forward_ = pedForward(xf_);
            disp_ = moverFull().queued - pos_;
            groundHandBack();
            return;
        }
        onGround_ = false;
        groundLeft();
    }

    // The state a ground state's (or the swing kick's) CheckTransitions requested through GroundHostImpl, after its
    // OnExits: the fall, the zip, or a jump, launch, mount, wall or ledge request.
    void groundLeft() {
        dropoff_.clearOverride();  // HTM 0x11396f0 at the state change
        if (dodgeReq_) {
            dodgeEnter();
            return;
        }
        if (dodgeWallReq_) {
            dodgeWallEnter();
            return;
        }
        if (groundWebStrikeReq_) {
            groundWebStrikeReq_ = false;
            webStrikeEnter();
            return;
        }
        if (groundWebWhipReq_) {
            groundWebWhipReq_ = false;
            webWhipEnter();
            return;
        }
        if (groundWebFireReq_) {
            groundWebFireReq_ = false;
            webFireEnter();
            return;
        }
        if (groundMeleeReq_) {
            groundMeleeReq_ = false;
            air_.stateChanged(now_);
            kickNext_ = meleeRequested();
            meleeNext();
            return;
        }
        if (groundFallReq_) {
            groundFallReq_ = false;
            AirFrame af = airFrame();
            af.vel = groundFallVel_;
            air_.enterFall(af, &groundFall_);
            move_ = Move::Fall;
            stateChange(ZipState::Fall);
            airMotion();
            return;
        }
        if (zip_.requested()) {
            zipEnter();
            return;
        }
        if (!(groundJumpReq_ || groundLaunchReq_ || groundMountReq_ || groundSlingReq_ ||
              groundWall_ != GroundWall::None || downNext_ != DownNext::None))
            throw std::logic_error("ground: state left without a hosted request");
        const Seed s{pos_ + kUp * kPedOrigin, moverVel(false), forward_, cam_, 0.0f, 0.0f};
        enterRequested(s, false);
        switch (move_) {
            case Move::Jump: airMotion(); return;
            case Move::LaunchPull: launchFrame(); return;
            case Move::WallRun: wallRunFrame(); return;
            case Move::WallCrawl: crawlFrame(); return;
            case Move::SprintMount: sprintMountFrame(); return;
            case Move::PivotDismount: pivotFrame(); return;
            case Move::Slingshot: slingFrame(); return;
            default: throw std::logic_error("ground: requested state has no first-frame handler");
        }
    }

    // ---- ground jump: HeroStateRun vf45 0x1305920 and HeroStateIdle vf20 0x1363bf0 -> TransitionGroundJump 0x110f620

    // The classes 0xf34cb0 tests the hero state against, a bit per ChargeJumpState: the ground states derive from Idle
    // or Run (RollLand and Roll from neither), the perch states are HeroStateBeamBase.
    uint32_t chargeStates() {
        using CS = msm2::abilities::ChargeJumpState;
        if (move_ == Move::Ground) {
            const auto s = ground_->state();
            if (s == HostGround::State::RollLand) return 0; // RollLand derives from AnimMotion, not Idle or Run
            if (s == HostGround::State::Roll) return 0;      // HeroStateRoll is neither Idle nor Run
            const bool run =
                s == HostGround::State::Run || s == HostGround::State::JumpLand || s == HostGround::State::MeleeLand;
            return 1u << int(run ? CS::Run : CS::Idle);
        }
        if (onGround_) return 1u << int(tm().f7d4 > airTun_->stickMin ? CS::Run : CS::Idle);
        if (move_ == Move::Perch) return 1u << int(CS::BeamBase);
        if (move_ == Move::SprintMount) return 1u << int(CS::SprintMount);
        return 0;
    }

    // Idle's and Run's TM +0x640 0x112b6c0 (Idle vf20 0x1363bf0 runs it last, Run vf27 0x1304320 before +0x250; both
    // after the jump): the wall run 0x112b700 or the crawl 0x112baf0 toward the wall.
    void groundWallCheck() {
        crawlNext_ = CrawlNext::None;
        if (!crawl_->groundEngage(crawlFrameIn(), crawlHost_)) return;
        groundWall_ = crawlNext_ == CrawlNext::WallRunStart ? GroundWall::WallRun : GroundWall::Crawl;
        crawlNext_ = CrawlNext::None;
    }

    void groundJumpCheck() {
        float gap;
        std::memcpy(&gap, mover_ + 0x6dc, 4);
        // ground() runs only while GTA's ped is on the ground: MoverStandard +0x45c (in the air) is 0. The tracker's
        // jump type global 0xb22e03c is never read: TrackerTarget is false.
        const st::GroundJumpWorld w{false, false, gap, trkF(0x2fc), airTun_->stickMin,
                                    air_.jumpTemplate(kJumpGround).typeId, 0};
        // STAND-IN for MSM2's choice of ground state: Run with the stick out of the dead zone, else Idle.
        if (tm().f7d4 > airTun_->stickMin) {
            st::RunJumpIn in{};
            // STAND-IN for Run +0x241 (sprinting): the sprint action held, HTM +0x802 bit 6.
            in.sprint = (reinterpret_cast<const uint8_t*>(&tm())[0x802] >> 6) & 1;
            in.cache1c0 = false;
            // Run's motion processor ran GTA's last step; STAND-IN: Run +0x144 is never 3.
            runMomentum_ = in.sprint ? st::SprintMomentum(runMomentum_, pos_ - prevPos_, forward_, dt_,
                                                          airTun_->sprintMomentum)
                                     : Vec3{0.0f, 0.0f, 0.0f};
            in.move = runMomentum_;
            in.facing = forward_;
            in.maxAngle = airTun_->sprintAngleMax;
            in.sprintMove = airTun_->sprintMoveStart;
            const st::RunJump j = st::RunJumpRequest(in, groundEnv_);
            st::TransitionGroundJump(tm(), j.type, 0x22, nullptr, &j.data, 0.2f, w, groundEnv_);
        } else {
            runMomentum_ = {0.0f, 0.0f, 0.0f};  // Run OnEnter 0x13022e0 from Idle
            st::TransitionGroundJump(tm(), kJumpStand, 0x22, nullptr, nullptr, 0.2f, w, groundEnv_);
        }
    }

    // ---- free-run launch off the ground: TM vf102 0x1114d00 (vf98 0x1113b30, vf100 0x1113f00)

    bool groundFreeRunCheck() {
        return st::TransitionGroundFreeRun(tm(), false, jumpDownWorld(), freeRunLaunchEnv_);
    }

    struct FreeRunLaunchEnvImpl final : st::FreeRunLaunchEnv {
        Ported* o = nullptr;
        st::JumpMotionConfig MotionConfig(uint32_t type) override { return o->groundEnv_.MotionConfig(type); }
        float StickInput() override { return o->groundEnv_.StickInput(); }
        uint32_t TraversalAnim(uint32_t offset) override { return o->groundEnv_.TraversalAnim(offset); }
        bool OverrideAnim(uint32_t* anim) override { return o->groundEnv_.OverrideAnim(anim); }
        float HeroGravity() override { return o->groundEnv_.HeroGravity(); }
        int32_t CombatMode() override { return 0; }  // 0x1069280 gave 0 or 1 on every recorded call (charge-jump.md)
        float Clearance(const Vec3& dir) override { return o->wallRun_->hunter().clearance(dir); }
        bool DownSweep(const Vec3& from, const Vec3& to, float* hitY) override {
            coll::Hit h;
            if (!coll::sweep(*o->world_, from, to, 0.2f, coll::presetMask(8), h)) return false;
            *hitY = h.pos.y;
            return true;
        }
        bool NearDropoff() override {
            return msm2::abilities::WingsDropoffNear(o->dropoff_.state(), o->actorPos(), 5.0f, 5.0f);
        }
        bool ActionPressed() override {
            return msm2::input::ButtonHeld(o->input_->cache(), 0x83646ce7, 0.2f, -1.0f, false, false, o->input_->now());
        }
        bool Setting59() override { return o->input_->setting(0x59) == 1; }
        uint32_t LocomotionState() override { return 0; }  // STAND-IN: the hero graph's +0x70 state is not in the graph port
        uint32_t Random() override { return st::Xorshift128(o->rng_); }
        bool Mount(bool b, bool c) override { return o->mount_.freeRunLaunch(false, false, false, b, c); }
        bool WallRunEntry(const Vec3&, uint32_t) override { return false; }  // STAND-IN: TM +0x328 0x1114ba0
        Vec3 DropoffHighest() override { return o->dropoff_.highest(o->actorPos(), 20.0f, 8.0f); }
        bool GroundJump(const st::SwingJumpData& d) override {
            float gap;
            std::memcpy(&gap, o->mover_ + 0x6dc, 4);
            const st::GroundJumpWorld w{false, false, gap, o->trkF(0x2fc), o->airTun_->stickMin,
                                        o->air_.jumpTemplate(kJumpGround).typeId, 0};
            return st::TransitionGroundJump(o->tm(), 2, 1, nullptr, &d, 0.2f, w, o->groundEnv_);
        }
        Vec3 MoverVelocity() override { return o->moverVel(false); }
        bool RequestPivot(const st::PivotDismountRequest& r) override {
            o->pivotReq_ = r;
            o->downNext_ = DownNext::Pivot;
            return true;
        }
        bool RequestDismount(const st::FallData& d) override {
            o->dismountReq_ = d;
            o->downNext_ = DownNext::Dismount;
            return true;
        }
        bool InputHeld() override { return false; }  // [tm+0x50] +0xe38, as GroundEnvImpl
        const msm2::freerun::FitTarget* LaunchTarget() override { return o->freeRun_.runLaunchTarget(); }
        float TargetReach() override { throw std::logic_error("free-run launch: 0x10a1130, vf102 passes no reach"); }
        bool FreeRun(bool a) override { return o->mount_.transitionFreeRun(a, nullptr, 6.2831855f, false, false); }
    };

    struct GroundEnvImpl final : st::GroundJumpEnv, st::RunJumpEnv {
        Ported* o = nullptr;
        [[noreturn]] static void unhosted(const char* what) {
            throw std::runtime_error(std::string("ground jump: not hosted: ") + what);
        }
        st::JumpMotionConfig MotionConfig(uint32_t type) override {
            // 0xf3c0d0's default case covers PerchEnter's type 0x1e. With TM +0x7ff bit 2 or +0x801 bit 6 the set's
            // override entry: SingleJumpConfig's equals its standard data, Sprint / ParkourLaunch differ
            // (AirTuning::setCombatOverrides); the other sets have none.
            const bool combat = combatConfigs();
            if (type == kJumpGround || type == kJumpStand || type == 0x1e) return o->airTun_->standMotion;
            if (type == kJumpSprint) return combat ? o->airTun_->sprintMotionCombat : o->airTun_->sprintMotion;
            if (type == kJumpParkourLaunch) return combat ? o->airTun_->parkourMotionCombat : o->airTun_->parkourMotion;
            if (type == kJumpPerch) return o->airTun_->perchMotion;
            if (type == kJumpHandspring) return o->airTun_->handspringMotion;
            if (type >= kJumpLedgeDown && type <= kJumpLedgeHandPlant)
                return o->airTun_->ledgeDownMotion[type - kJumpLedgeDown];
            unhosted("0xf3c0d0 jump type");
        }
        float StickInput() override {
            float angle;
            return o->input_->stickPolar(&angle);
        }
        uint32_t TraversalAnim(uint32_t) override { unhosted("0x107db10 traversal anim"); }
        bool OverrideAnim(uint32_t*) override { unhosted("component 0xb1f3fb0 (type 0x2a)"); }
        float HeroGravity() override { return o->tun_->heroGravity; }
        bool JumpPressed(float window) override { return o->input_->pressed(kActJump, window); }
        bool InputBuffered() override {
            const float p[3] = {0.0f, 0.05f, 0.0f};
            return o->input_->jumpReleased(p);
        }
        int32_t DebugChargeAction() override { return 0; }
        bool ActionDown(uint32_t action) override { return o->input_->down(action, true); }
        bool ChargeReady() override { return o->charge_.ready(o->tun_->trk, o->tm()); }
        bool JumpPressedAlt() override { return o->input_->tapped(kActJump, 0.2f, 0.2f); }
        // STAND-IN: the target 0x1087f70 checks ([HeroPointerCache+0x168]) is not hosted; no recorded ground jump
        // has its type 0x3d.
        bool TargetInRange() override { return false; }
        bool VolumeJump() override { return false; }  // no jump volumes in LS
        bool ComboModes24() override { return false; }  // 0x1069280 gave 1 or 0 on every recorded call (as HostMount)
        // STAND-IN: TransitionJumpToCeilingCrawl 0x1126f70 is not hosted; MSM2 crawls up to a ceiling within 10.5 m.
        bool ChargeState() override { return false; }
        void TrackerStickAssist() override { msm2::tracker::DefaultStickAssist(o->tracker(), o->cfgF(0x1098)); }
        bool TrackerTarget() override { return false; }  // the host never sets tracker +0xfc
        int32_t TrackerMode() override { unhosted("0xf30360 tracker mode"); }
        bool RequestTrackerJump(const st::TrackerJumpRequest&) override { unhosted("tracker jump request"); }
        bool combatConfigs() {
            const uint8_t* tb = reinterpret_cast<const uint8_t*>(&o->tm());
            return ((tb[0x7ff] >> 2) & 1) || ((tb[0x801] >> 6) & 1);
        }
        // 0xf3c610: GroundJumpSpeed has no override entry; SprintJumpSpeed / ParkourLaunchJumpSpeed do.
        st::GroundJumpSpeed SpeedConfig(uint32_t type) override {
            const bool combat = combatConfigs();
            if (type == kJumpGround || type == kJumpStand || type == 0x1e) return o->airTun_->standSpeed;
            if (type == kJumpSprint) return combat ? o->airTun_->sprintSpeedCombat : o->airTun_->sprintSpeed;
            if (type == kJumpParkourLaunch) return combat ? o->airTun_->parkourSpeedCombat : o->airTun_->parkourSpeed;
            if (type == kJumpPerch) return o->airTun_->perchSpeed;
            if (type == kJumpHandspring) return o->airTun_->handspringSpeed;
            unhosted("0xf3c610 jump type");
        }
        Vec3 PlanarVelocity() override { return st::MoverPlanarVelocity(o->smover()); }
        Vec3 NormalVelocity() override { unhosted("0x1137ac0 normal velocity"); }
        Vec3 MoverVf78() override { unhosted("mover vf+0x78"); }
        bool ChargeLaunch(st::SwingJumpData& d, float force) override {
            return o->charge_.launch(d, o->tun_->trk, o->tm(), force);
        }
        void Event(uint32_t hash) override { sendActorEvent(hash); }
        bool RequestJump(const st::FallData& d) override {
            if (o->move_ == Move::Perch) {
                o->beamJump_ = d;
                o->beamNext_ = BeamNext::Jump;
                return true;
            }
            o->groundJump_ = d;
            // STAND-IN for the ground states' layer-0 classes (traversal-only mode): in MSM2 Idle and Run hold layer 0,
            // so the jump class starts at phase 0. While the ground is GTA's (not a hosted ground state) layer 0 may
            // still hold the last jump's class: the request is forced (+0x9a bit 0).
            if (o->handBackOnGround_ && o->move_ != Move::Ground) o->groundJump_.f9a |= 1;
            o->groundJumpReq_ = true;
            return true;
        }
        void SetReleaseBlend(float a, float b) override {
            msm2::tracker::SetReleaseBlend(o->tracker(), o->trackerHost_, a, b);
        }
        void SetF3d0(float x) override { msm2::tracker::SetF3d0(o->tun_->trk, o->timersHost_, x); }
        void SetF3d8(float x) override { msm2::tracker::SetF3d8(o->tun_->trk, o->timersHost_, x); }
        void SetF3f0(float x) override { msm2::tracker::SetF3f0(o->tun_->trk, x); }
        bool InputHeld() override { return false; }  // [tm+0x50] +0xe38, as JumpEnv::HeroE38
        void Consume() override { o->input_->consume(kActJump, 0.0f, 0, false); }
        bool Blocked() override { return msm2::abilitylock::Locked(o->lock_, 6, o->now_); }
        Vec3 MoverVelocity() override { return o->moverVel(false); }
    };

    // ---- SwingProcEnterEnv (processor OnEnter 0x1328600)

    float ArcAngles(const Vec3& pivot, const Vec3& pos, const Vec3& vel, float* tilt) override {
        msm2::SwingArc a = msm2::Swing_ArcAngles(pivot, pos, vel, false);
        *tilt = a.tilt;
        return a.arc;
    }
    uint32_t MacroSet(uint32_t) override { return 0; }
    void AnimRestart(uint32_t layer) override { anim_.graph().Restart(static_cast<int>(layer)); }
    void TrackerSwingAnim(int8_t mode, int8_t arg, bool flip) override {
        msm2::tracker::SetFallMode(tracker(), trackerHost_, mode, arg, flip);
    }
    void AnimSetVar(uint32_t hash, uint32_t value) override {
        anim_.graph().SetVar(hash, __builtin_bit_cast(float, value));
    }
    void AnimSwingVars() override {
        an::SwingVars(p(), 0.0f, animIn(), anim_.graph(), swingEngine_);
    }
    void ProcInit() override {
        // STAND-IN: no chase or interiors in the host.
        InitAnimHero h{static_cast<uint32_t>(msm2::tracker::JumpState(tracker())), tun_->trk[0x700],
                       input_->axis(msm2::stick::kMoveX, 0.01f), false, false};
        const answers::InitAnim a{h.trackerState, h.tracker700, h.chase, h.indoors, h.inputAxis};
        answers::put(answers::Kind::InitAnim, &a, sizeof a);
        anim_.initAnim(p(), animIn(), h);
    }
    void ActorF35206b0() override {}
    bool AttachComponent() override { return false; }
    void PlatformAttach() override {}
    void PlatformDetach() override { surfaces_.drop(); }
    void Obj2b0() override {}
    bool AttachEntity() override { return false; }
    void AttachEvent() override {}

    // ---- SwingOnExitEnv (driver OnExit 0x1330b80)

    void TrackerEvent(uint32_t index) override { lockAdd(index); }
    const st::SwingMomentumConfig& MomentumConfig() override {
        return *reinterpret_cast<const st::SwingMomentumConfig*>(tun_->cfg + 0xda8);
    }
    const st::SwingMomentumStage* MomentumStages(bool releaseAuto) override {
        return (releaseAuto ? tun_->autoStages : tun_->manualStages).data();
    }
    float MomentumPerk() override { return Perks().swingJumpMomentum(); }
    void TrackerMomentum(float a, float b, float c, float d) override {
        msm2::tracker::SetMomentum(tracker(), trackerHost_, momentumCfg(), a, b, c, d);
    }
    st::SwingLoopConfig LoopConfig() override {
        st::SwingLoopConfig c;
        std::memcpy(&c.f1028, tun_->cfg + 0x1028, 4);
        std::memcpy(&c.f1050, tun_->cfg + 0x1050, 12);
        return c;
    }
    // HeroStateAirHitReact is a HeroStateJump too.
    bool NextIsJump() override { return jumpReq_ != nullptr || airHitReq_.has_value(); }
    bool HasNext() override { return true; }
    void TraversalConfig(float* a, float* b) override { *a = *b = 0; }
    void RumbleA(float) override {}
    void RumbleB(float) override {}
    void CameraExit() override { camera_.followerRoll(0.0f, 0.0f); }  // SwingProc13313a0 ->1060cd0
    void CameraRelease(float, float) override {}
    bool SsmE38() override { return false; }
    uint32_t FrameValue() override { return frame_; }
    double Now() override { return now_; }
    void ExitEvent() override { sendActorEvent(0xcdd16db5); }  // PlayerSwingCompleteEvent

    // ---- SwingProcExitEnv (processor OnExit 0x1328fd0)

    void ChestOff() override {}
    void ChestReset() override {}
    bool NextIsForceReturn() override { return false; }
    uint32_t AnimClip() override { return 0; }
    bool ClipBlend(uint32_t, float*) override { return false; }
    void AnimClipRelease(uint32_t) override {}
    void ActorF351fc80() override {}
    void PlatformF3533ce0() override { surfaces_.release(true); }
    void WebSlot(uint32_t id) override { webs_.slot(id, 0); }
    void WebSingleHand(uint32_t id) override { webs_.singleHand(id); }
    void WebReleaseAfter(uint32_t* id, float t) override { webs_.releaseAfter(id, t); }
    void WebDelayRelease(uint32_t id) override { webs_.delayRelease(id, 0, 0.5f); }
    void WebRelease(uint32_t* id) override { webs_.release(id, false, false); }
    void AnimRelease(uint32_t) override {}
    void MacroClear(uint32_t) override {}

    std::string inputPath_;
    std::string wallRunPath_;
    std::string crawlPath_;
    std::string runPath_;
    std::unique_ptr<HostTmInput> input_;
    double inputNow_ = 0.0;  // MSM2's input clock 0xc10e6f8, from the snapshot's
    std::unique_ptr<Tuning> tun_;
    std::unique_ptr<AirTuning> airTun_;
    std::unique_ptr<TrickTuning> trickTun_;
    SwingAnim& anim_;
    HostAttitude attitude_;
    alignas(16) uint8_t drv_[0x730];
    alignas(16) uint8_t proc_[0x2f0];
    alignas(16) uint8_t mover_[0x780] = {};
    msm2::mover::MoverStandard heroMover_{};
    HostSurfaces surfaces_;
    HostMover hostMover_;
    msm2::mover::History history_;
    uint32_t cacheD0_ = 0;
    float obj258_ = 0;
    uint32_t counters_[11];
    uint32_t rng_[4] = {0x2545f491, 0x9e3779b9, 0x6a09e667, 0xbb67ae85};
    Mat4 xf_{};
    Mat4* xfp_ = nullptr;
    Mat4 cam_{};
    World* world_ = nullptr;
    SyncCollisions cq_;
    JumpEnv jumpEnv_;
    HostHunter hunter_;
    HostDropoff dropoff_;
    HostPredict groundPredict_;  // the landing predictor's casts for the ground states' result blocks (HeroStateRoll)
    msm2::attach::AttachPoint point_{};
    AirDriver air_;
    Move move_ = Move::Fall;
    Pad pad_{};
    double now_ = 0;
    uint32_t frame_ = 0;
    float dt_ = 1.0f / 30.0f;
    double inputDt_ = 1.0 / 30.0;  // MSM2's raw frame time f64 0xc10e700 (Traversal::step)
    Vec3 pos_{}, prevPos_{}, vel_{}, forward_{0, 0, 1}, disp_{};
    Vec3 drawnUp_{0, 1, 0};  // Output::up of the last hosted frame: the ped's origin sits kPedOrigin along it
    StairSmoother stairs_;   // [ours] the ped's lift on stairs (stairs.h); zero outside the ground states
    Mat4 shown_{};           // xf_ lifted by it: what the camera and the draw see
    // The last mover frame's move of the hero by the surface it rides (vf27's ground offset and lift). With the state's
    // move it is the output velocity, which GTA gets at the hand-back; the placement's push out of the world is not
    // motion (a landing's lift onto the ground would be +13 m/s up).
    Vec3 carry_{};
    float moverDt_ = 0.0f;  // dt of the step that moved the hero to pos_
    std::optional<SwingTrackerStart> seedSwingTracker_;
    std::optional<SwingCameraStart> seedSwingCamera_;
    std::optional<cam::CameraNode> externalCamera_;
    std::optional<Vec3> seedVelocity_;
    std::optional<Vec3> groundSeedVel_;  // Seed::ground's planar velocity when he was moving (enter)
    float macroTime_ = 100.0f;  // HeroMacroState +0x78 (GroundFrame::macroTime)
    std::vector<CrowdPed> crowd_;                     // avoidFill's query
    std::vector<msm2::state::AvoidPoint> avoid_;      // GroundFrame::avoid
    std::optional<st::FallData> seedJump_;
    std::optional<st::SwingEnterData> seedSwing_;
    Vec3 stickDir_{}, camForward_{0, 0, 1};
    float stickMag_ = 0, groundAbove_ = 100.0f;
    bool grounded_ = false, steep_ = false, landReq_ = false;
    float hostGround_ = 0;  // Observed::hostGround of this frame
    bool onGround_ = false;  // ground() frames or a ground state: ground macro and transition queries
    bool handBackOnGround_ = false;  // Seed::handBack: traversal-only mode
    bool groundChargeReq_ = false, groundChargePrev_ = false;
    bool groundChargeCancelled_ = false;
    bool groundEntry_ = false;  // ground() requested a state this frame and ran the frame's start
    Vec3 runMomentum_{};  // Run +0x24c on GTA's ground (groundJumpCheck)
    // A dodge state a TM transition requested from outside the air driver (swing, launch, perch, glide, kick, dodge to
    // wall), entered after the requesting state's OnExit (dodgeEnter).
    std::optional<DodgeStateRequest> dodgeReq_;
    DodgeRollHostImpl rollHost_;
    std::unique_ptr<HostRun> run_;
    std::unique_ptr<HostGround> ground_;
    GroundHostImpl groundHost_;
    bool groundFallReq_ = false;
    bool groundMeleeReq_ = false;  // a ground state's TM +0x170 took a WAM move (meleeReq_)
    bool groundWebStrikeReq_ = false;  // a ground state's TM +0x260 requested HeroStateWebLineFire (HostWebStrike)
    bool groundWebWhipReq_ = false;    // a ground state's Y press with a vehicle in view requested the web throw (HostWebWhip::requestObject)
    bool groundWebFireReq_ = false;    // a ground state's TM +0x688 requested HeroStateStationaryFire (HostWebShooter)
    Vec3 groundFallVel_{};
    st::FallRequest groundFall_{};
    bool jumpState_ = false;  // the air driver is the hero state at this frame's batch (batchFrame)
    bool animAdvanced_ = false;  // animAdvance ran this frame (step() starts it)
    bool impactBatched_ = false;  // the impact batch ran this frame (once, after the advance)
    bool eventsPending_ = false;  // the last advance's events are not delivered yet
    msm2::SwingAction action_{};
    int actions_ = 0;
    st::SwingJumpRequest jumpStore_{};
    const st::SwingJumpRequest* jumpReq_ = nullptr;
    TrackerHostImpl trackerHost_;
    TrackerUpdateHostImpl trackerUpdateHost_;
    TimersHostImpl timersHost_;
    FrameHostImpl frameHost_;
    WingsStateHost wingsState_;
    bool wingsShown_ = false;  // FrameHost::WingsMesh: the tracker's +0x76e bit 2
    enum class WingsHide { None, Arming, Zip, SwingJump };
    WingsHide wingsHide_ = WingsHide::None;
    msm2::abilitylock::Lock lock_{};  // HeroAbilityLock [cache+0x60]
    ZipCameraImpl zipCamera_;
    CameraTargetImpl camTarget_;
    HostZip zip_;
    ZipHostImpl zipHost_;
    NoZipPoints zipPoints_;
    float viewFov_ = 0.0f;  // the camera system's FOV of the last camera frame (0x29851a0), radians
    GroundEnvImpl groundEnv_;
    FreeRunLaunchEnvImpl freeRunLaunchEnv_;
    bool groundMountReq_ = false;  // a ground state's free-run launch requested HeroStateSprintMount this frame
    st::FallData groundJump_{};   // TransitionGroundJump's HeroStateJump request
    bool groundJumpReq_ = false;  // a state requested it this frame
    bool groundLaunchReq_ = false;  // a ground state started a point launch this frame
    bool groundSlingReq_ = false;   // a ground state requested the slingshot this frame
    bool slingEntry_ = false;       // the slingshot was entered this frame: no CheckTransitions in its first frame
    bool launchEntry_ = false;      // the launch was entered from the ground this frame: step() runs its motion only
    // The ground wall engage's request this frame (TM +0x640 0x112b6c0), entered by step() as the state's first frame.
    enum class GroundWall { None, WallRun, Crawl };
    GroundWall groundWall_ = GroundWall::None;
    bool wallRunEntry_ = false;  // the wall run was requested from the ground: its first frame is enter() and motion
    bool crawlEntry_ = false;    // the ground crawl request waits for enterRequested on its first frame
    bool seedConsume_ = false;      // enter() took a seeded jump request: step() consumes the takeoff's kJump press
    bool transitioned_ = false;     // stateChange() ran this frame: HTM vf12's macro copy at the frame's end
    bool afterZip_ = false;  // in the swing jump a zip ended with (macro 0x2020)
    bool zipEnterMover_ = false;  // the zip's OnEnter mover flags wait for the left state's OnExit
    HostWings wings_;
    // The state the glide's CheckTransitions requested, entered after its OnExit.
    enum class GlideNext { None, Swing, Zip, PointLaunch, Fall, Land, Dodge };
    GlideNext glideNext_ = GlideNext::None;
    bool glideStart_ = false;  // the swing's CheckTransitions requested the glide
    st::SwingStartData glideSwing_{};
    st::FallRequest glideFall_{};
    Vec3 glideFallVel_{};
    alignas(16) uint8_t glideMover_[0x780] = {};
    bool groundValid_ = false;
    std::unique_ptr<CameraTuning> camTun_;
    WorldSweeps camSweeps_;
    GtaCameraWorld camWorld_;
    HostCamera camera_;
    bool camFx_ = false;  // the roll and pitch effects are applied to camera_'s matrix
    Mat4 camRendered_{};  // the last rendered camera, with effects
    Mat4 camFollow_{};    // Output::cameraFollow
    bool camCollision_ = true;  // the hero camera's CameraCollisionBase +0x74 (0x105f890)
    std::vector<uint8_t> ledgeFile_;
    std::unique_ptr<tslp::LedgeWorld> ledges_;
    HostPerch perch_;
    ZipLedgeWorld zipLedges_{*ledges_, perch_.components()};
    CrestHostImpl crestHost_{zip_, zipLedges_};
    HostLedgeCrest ledgeCrest_;
    bool crestReq_ = false;   // vf129 or the sling requested HeroStateLedgeCrest (td in crestHost_)
    st::FallData crestJump_{};  // the ledge crest's HeroStateJump request
    HostShakes shakes_;
    // HeroAimManagerLocal: activated at the mode entry, updated before the hero states (aimManagerFrame).
    HostAimManager aimMgr_;
    HostAim aim_{anim_, aimMgr_, [this] { return macro(); }};
    struct AimMgrHostImpl final : AimManagerHost {
        Ported* o = nullptr;
        void cameraCut(float time) override {
            o->camera_.cut(o->camWorld_);
            o->camera_.cutPush(time);
        }
        void lookMoverGyro(uint8_t v) override { o->camera_.mover().gyro_on = v; }
        void targetTick() override { o->aimTargetTick_ = true; }
    } aimMgrHost_;
    // The aim manager asked for the attack picker's 0xfc6450 this frame. MSM2 runs the aim batch after the hero states' checks (testset/peter_slingshot:
    // the button cache's update, the states' TM +0x170, then aimm_upd in all 123 frames with the three); the host updates the manager before the states, so
    // the drop waits until they have had the frame's press.
    bool aimTargetTick_ = false;
    msm2::camerashake::Shaker shaker_{};
    ShakerWorldImpl shakerWorld_;
    HostLaunch launch_;
    // The TweakSync move's clip on the hero graph (KickClip): the instance of its class, its root motion from the clip
    // start, the 'sync' joint of the instance's pose. STAND-IN for the root component's window (+0x94 / +0x98, set by
    // MSM2's SyncedAnimManagerGame from the participants' clips, 0x369e430): the hero clip's SyncedAnimStartEvent to
    // its SyncedAnimImpactEvent, which is MSM2's window on both recorded clips (Peter's swing kick 0x5d236361 0.336 ..
    // 0.700 s, Miles' 0x40077f22 0.297 .. 0.604 s in testset/air_tricks).
    struct GraphKickClip final : KickClip {
        Ported* o = nullptr;
        const msm2::animgraph::Instance& clip() {
            const msm2::animgraph::Instance* c = o->anim_.heroGraph().CurrentOf(o->kick_.animClass());
            if (!c) throw std::logic_error("TweakSync: its class is not playing on the hero graph");
            return *c;
        }
        float duration() override { return clip().duration; }
        msm2::animgraph::Graph::RootPose from0(float t) { return o->anim_.rootMotion(clip(), 0.0f, t); }
        msm2::launch::RootDelta delta(float t0, float t1) override {
            const auto a = from0(t0), b = from0(t1);
            const Quat c{-a.q.x, -a.q.y, -a.q.z, a.q.w}, d = b.q;  // conj(a) * b (swingkick.cpp's product)
            const Quat q{c.w * d.x + c.x * d.w + c.y * d.z - c.z * d.y, c.w * d.y - c.x * d.z + c.y * d.w + c.z * d.x,
                         c.w * d.z + c.x * d.y - c.y * d.x + c.z * d.w, c.w * d.w - c.x * d.x - c.y * d.y - c.z * d.z};
            return {q, {b.t.x - a.t.x, b.t.y - a.t.y, b.t.z - a.t.z}};
        }
        Vec3 rootTotal() override { return from0(clip().duration).t; }
        Vec3 sync(float t) override {
            const Mat4 m = o->anim_.instancePose(clip(), t).Joint(0xbc899af4);
            return {m.r[3].x, m.r[3].y, m.r[3].z};
        }
        void window(float* start, float* end) override {
            msm2::animgraph::Graph& g = o->anim_.heroGraph();
            const auto s = g.FirstEvent(clip(), 0x89565fe0), e = g.FirstEvent(clip(), 0x5c8c0ec0);
            if (!s || !e) throw std::logic_error("TweakSync: a clip without SyncedAnimStartEvent / SyncedAnimImpactEvent");
            *start = s->time;
            *end = e->time;
        }
        uint32_t tag(uint32_t name) override { return o->anim_.heroGraph().Tag(name); }
        float windupDamp() override { return 0.2f; }  // .data 0x99e8044 (swing_kick.tssk's snapshot)
        bool rateLocked() override { return false; }  // .data 0xb216100: 0 in every recorded kick
    } kickClip_;
    HostSwingKick kick_;
    HostMeleeSynced synced_;
    HostJumpToAirTarget jumpAir_;
    st::JumpToAirTargetRequest jumpAirReq_{};  // TM +0x138's request, entered after the melee state's OnExit
    MeleeGuests* guests_ = nullptr;  // the host's HostEnemies (setGuests)
    bool collisionFinder_ = false;   // the WAMCollisionFinder runs (setCollisionFinder)
    std::unique_ptr<HostCombatCamera> combatCam_;  // MSM2's combat camera in fights (g_combatCamera)
    CombatCameraIn combatIn_;                      // what combatCameraRequest read of the hero this frame, for combatCameraFrame
    std::vector<WorldEnemy> combatFight_;          // combatIn_.enemies: the enemies in the fight
    float combatStickIdle_ = 0.0f;                 // seconds since the player turned the camera, for its enter
    int combatShown_ = 0;                          // Output::combatCamera
    uint32_t wamPeds_ = 0;                      // the peds HostWam got this frame (the plugin log)
    std::vector<WorldEnemy> enemies_;           // this frame's enemies (World::enemies within kEnemyRadius): all attackable
    std::vector<WorldEnemy> fighters_;          // the ones in the fight: MSM2's TargetData set (the combat words, CombatTracker)
    msm2::combat::CombatTracker combat_{};      // the hero's CombatTracker [cache+0x148]
    bool strikeEvent_ = false;                  // a swing kick's or air melee's impact event this frame (deliverEvents): the next Output's strike
    MeleeHooksImpl meleeHooks_;
    HostKickCheck kickCheck_;
    KickNext kickNext_ = KickNext::None;  // the state the kick's CheckTransitions requested

    std::optional<st::SwingStartData> kickSwing_;
    KickHostImpl kickHost_;
    HostDodge dodge_;  // HeroDodgeManager [cache+0x168]
    HostDodgeToWall dodgeWall_;
    std::optional<st::DodgeToWallData> dodgeWallReq_;  // TM +0xd0's request, entered after the kick's OnExit
    DodgeNext dodgeNext_ = DodgeNext::None;             // the state the dodge's CheckTransitions requested
    DodgeWallHostImpl dodgeWallHost_;
    // HostWam's view of the hero.
    struct WamHeroImpl final : WamHero {
        Ported* o = nullptr;
        std::unordered_map<uint32_t, const msm2::animgraph::Instance*> probes;
        msm2::animgraph::Graph& g() { return o->anim_.heroGraph(); }
        const msm2::animgraph::Instance& inst(uint32_t h) {
            if (const msm2::animgraph::Instance* c = g().Current(0); c && c->handle == h) return *c;
            auto it = probes.find(h);
            if (it == probes.end()) throw std::logic_error("HostWam: an anim instance handle the hero graph does not hold");
            return *it->second;
        }
        Mat4 matrix() override { return o->xf_; }
        msm2::input::ButtonCache& buttons() override { return o->input_->cache(); }
        float stickAmount() override { return o->tm().f7d4; }                 // 0x1136cb0: TM +0x7d4
        Vec3 stickDirection() override { return st::TmGet<Vec3>(o->tm(), 0x760); }  // 0x1136c70: TM +0x760
        float inputWindow() override {  // 0x1137d30(TM, 0, -1)
            const uint32_t b60 = st::TmGet<uint32_t>(o->tm(), 0xb60);
            if (uint32_t(o->frame_) - 1u <= b60) return kTmDefaultWindow;
            return msm2::fmax_sse(st::TmGet<float>(o->tm(), 0x9c), kTmDefaultWindow);
        }
        uint32_t tmFrame() override { return st::TmGet<uint32_t>(o->tm(), 0xb60); }
        float animTime() override { return g().LayerTime(0); }
        // [[cache+0x148]+0x48]: CombatTracker's state (combat_, its attackers the peds in the fight).
        uint8_t combatState() override { return uint8_t(o->combat_.state); }
        bool abilityLocked(uint32_t lock) override { return msm2::abilitylock::Locked(o->lock_, lock, o->now_); }
        const uint8_t* mover() override { return o->mover_; }
        Vec3 moverVelocity() override { return o->moverVel(true); }
        bool trackerSprint() override { return (o->tun_->trk[0x770] >> 1) & 1; }
        msm2::hunter::Hunter& hunter() override { return o->kickWeb_.hunterRef(); }
        msm2::hunter::HunterEngine& hunterEngine() override { return o->kickWeb_.hunterEngine(); }
        bool swingAttachPoint(const Vec3& from) override {
            msm2::attach::AttachPoint p;
            return o->hunter_.attachPoint(from, &p);
        }
        uint32_t* rng() override { return o->rng_; }
        uint32_t currentAnim() override {
            const msm2::animgraph::Instance* c = g().Current(0);
            return c ? c->handle : 0;
        }
        uint32_t probeAnim(uint32_t cls) override {
            const msm2::animgraph::Instance& in = g().Probe(cls);
            probes[in.handle] = &in;
            return in.handle;
        }
        void releaseAnim(uint32_t h) override { probes.erase(h); }
        float animDuration(uint32_t h) override { return inst(h).duration; }
        uint32_t animClass(uint32_t h) override { return inst(h).cls->hash(); }
        float animEvent(uint32_t h, uint32_t hash) override {
            const auto ev = g().FirstEvent(inst(h), hash);
            return ev ? ev->time : -1.0f;
        }
        float animParam(uint32_t hash) override { return g().Var(hash); }
        std::vector<float> animEvents(uint32_t h, uint32_t hash) override {
            std::vector<float> t;
            for (const auto& ev : g().EventsOf(inst(h), hash)) t.push_back(ev.time);
            return t;
        }
        std::vector<std::vector<std::pair<uint32_t, uint32_t>>> animEventData(uint32_t h, uint32_t hash) override {
            std::vector<std::vector<std::pair<uint32_t, uint32_t>>> d;
            for (const auto& ev : g().EventsOf(inst(h), hash)) d.push_back(ev.ev->fields);
            return d;
        }
        const msm2::animgraph::Instance* currentOf(uint32_t cls) override { return g().CurrentOf(cls); }
        bool macro(uint32_t mask) override { return (o->macro() & mask) != 0; }
        const uint8_t* beamIdle() override {
            throw std::logic_error("HostWam: the combat location's BeamIdle lookup outside a perch");
        }
        bool wallGrasp() override {
            return o->move_ == Move::WallCrawl && o->crawl_->state() == HostWallCrawl::State::Grasp;
        }
        void trackerFallMode0() override { msm2::tracker::SetFallMode(o->tracker(), o->trackerHost_, 0, 0, false); }
        void trackerF146() override { o->tun_->trk[0x146] = 1; }
    } wamHero_;
    // The melee manager's WebLineEventManager on a hosted melee move (melee_weblines.h): the hero clip's web line events, the lines on webs_.
    struct MeleeWebFightImpl final : MeleeWebFight {
        Ported* o = nullptr;
        uint32_t heroHandle() override { return o->wam_->heroHandle(); }
        bool actor(uint32_t handle, Mat4* m, float* center) override {
            const uint64_t a = o->wam_->actorOf(handle);
            if (!a) return false;
            *m = o->wam_->transformOf(a)->m;
            *center = o->wam_->boundsCenterHeight(a);
            return true;
        }
        bool bone(uint32_t handle, uint32_t joint, Vec3* pos) override {
            if (handle == heroHandle()) {
                // WebLineLocationWebEndJoints: the hero's own LF_ / RT_webEnd joint on the pose the clip posed (the clip authors where the strand ends).
                if (joint != msm2::assets::NameHash("LF_webEnd") && joint != msm2::assets::NameHash("RT_webEnd")) return false;
                const auto m = o->anim_.posedJoint(joint);
                if (!m) return false;
                const Mat4 w = msm2::Mul(*m, o->xf_);
                *pos = {w.r[3].x, w.r[3].y, w.r[3].z};
                return true;
            }
            int ped = o->wam_->pedOf(handle);
            if (!ped) {
                const auto it = o->ropePeds_.find(handle);
                ped = it == o->ropePeds_.end() ? 0 : it->second.ped;
            }
            return ped != 0 && o->world_ != nullptr && o->world_->pedBone(ped, joint, pos);
        }
    } meleeWebFight_;
    // A ped's end of a web line by the line's handle (HostWam's): HostWam drops a ped that died or left its list, GTA's ragdoll lying or still flying, and the lines on it
    // must go on ending on it until they die (the user, 2026-10-13: the web left standing where the target had been). The last ped and bounds centre a handle named stand in.
    struct RopePed {
        int ped = 0;
        float centre = 0.0f;
    };
    std::map<uint32_t, RopePed> ropePeds_;
    bool ropePed(uint32_t handle, Mat4* m, float* centre) {
        if (const uint64_t a = wam_->actorOf(handle)) {
            *m = wam_->transformOf(a)->m;
            *centre = wam_->boundsCenterHeight(a);
            if (const int ped = wam_->pedOf(handle)) ropePeds_[handle] = {ped, *centre};
            return true;
        }
        const auto it = ropePeds_.find(handle);
        Mat4 e;
        if (it == ropePeds_.end() || !world_ || !world_->entityMatrix(it->second.ped, &e)) return false;
        *m = world_->pedMatrix(it->second.ped);
        *centre = it->second.centre;
        return true;
    }
    HostMeleeWebLines meleeWeb_;
    std::unique_ptr<ClipMeleeWebEvents> meleeWebEvents_;
    std::vector<uint64_t> meleeWebAssets_;  // the hero clips meleeWeb_ holds the events of
    MeleeWebFrame meleeWebFrame(const Mat4& hero) { return {uint32_t(frame_), hero, &meleeWebFight_, &kickWebWorld_}; }
    std::unique_ptr<HostCineWebs> cineWebs_;  // the finishers' cine web props (cineweb.h): spawned by the hero clip's AnimSpawnActorEvents
    // The frame's start: the component's starts and ends from the melee manager, then the hero clip's events by its clock (a MeleeSynced move's): the web line
    // events to the component, the cine web spawns to the props (the hero's AnimSpawnActorManager, there with or without the component).
    void meleeWebFrameStep(const msm2::animgraph::Instance* heroClip, float heroTime, float dt) {
        const MeleeWebFrame f = meleeWebFrame(xf_);
        for (const HostWam::WebLineOp& op : wam_->takeWebLineOps()) {
            if (op.start) meleeWeb_.start(f, op.targets, op.count);
            else meleeWeb_.end(f);
        }
        if (heroClip) {
            const std::vector<uint64_t> assets = dynamic_cast<FinisherAnim&>(anim_).currentHeroClipAssets();
            if (assets != meleeWebAssets_) {
                meleeWebAssets_ = assets;
                meleeWeb_.setEvents(meleeWebEvents_->ofHeroClips(assets));
                cineWebs_->setSpawns(cineWebs_->spawnsOf(assets));
            }
        } else if (!meleeWebAssets_.empty()) {
            meleeWebAssets_.clear();
            meleeWeb_.setEvents({});
            cineWebs_->setSpawns({});
        }
        meleeWeb_.frame(f, heroClip && meleeWeb_.live(), heroTime);
        cineWebs_->frame(heroClip != nullptr, heroClip ? heroClip->cls->hash() : 0, heroTime, heroClip ? heroClip->phase : 0.0f, dt);
        // The guest's own clip events: the web blanket of a stealth takedown (webblanket.h), on the move's first guest.
        const std::vector<int> guests = synced_.guests();
        blankets_->setGuest(guests.empty() ? 0 : synced_.guestClass(), guests.empty() ? 0 : guests.front());
        for (const HostWebShooter::WallStick& stick : webShooter_->takeWallSticks()) blankets_->wall(stick.ped, stick.normal, pos_, blanketWorld_);
        for (const int ped : webShooter_->takeWebbedOpen()) blankets_->floor(ped);
        for (const HostWebShooter::WebHit& hit : webShooter_->takeWebHits()) blankets_->shell(hit.ped, hit.at);
        blankets_->frame(heroClip != nullptr, heroTime, dt, pos_, blanketWorld_);
    }
    // The web of the yank states the host runs with a WebLineEventManager of their own (one HostMeleeWebLines: the melee moves' manager port and ropes, the hero
    // clips' StartWebLineEvent / StopWebLineEvent read from the install):
    // - HeroStateSyncedThrow, the kick throw: its OnEnter makes the manager on the target (0x1032080 / 0x28a42c0 class 0xb21e980; the line fire's own is released at
    //   its exit, the kick throw being no HeroStateWebYankBase: 0x1288350's NextIs) and its OnExit releases it; the KickThrow clips start both hands' lines at time 0
    //   and stop them at 0.467 s. The far end is the guest's bounds centre.
    // - The web throw (HostWebWhip on a vehicle or an unarmed ped): MSM2's state keeps managers on the hero (0x129aa50; the line objects of 0x12a7180), whose lines
    //   the clips fire: WebSling (right hand), WebSling_Spin_Prepare and the heavy yank (left, right, left); the light yank, the spin and the throw have none and no
    //   clip of the unperked family stops a line. A ped's web is the line fire's: its manager is kept for a yank base state (HostWebStrike::exit) with its two
    //   lines, the right hand's to the ped's bounds centre and the left hand's to its neck, and this manager is not used. OURS, each a STAND-IN for what the
    //   unported line objects of the state do: the lines end at the state's release of the target (and at its exit), dying as a stopped melee line does; a
    //   vehicle's far end is one point, its origin (HostWebWhip::webPoint), not the entity's own location.
    static constexpr uint32_t kYankWebTarget = 0x7ff00001;  // the yank's target as a line entity (no WAM handle: those are (1 << 20) | n)
    // Where the running yank state's web ends; attached: the web is the line fire's kept lines, not this manager's.
    bool yankWebPoint(Vec3* at, bool* attached) {
        if (move_ == Move::WebWhip) return webWhip_.webPoint(at, attached);
        *attached = false;
        return move_ == Move::SyncedThrow && world_ && syncedThrow_.webPoint(at, *world_);
    }
    struct YankWebFight final : MeleeWebFight {
        Ported* o = nullptr;
        uint32_t heroHandle() override { return o->wam_->heroHandle(); }
        bool actor(uint32_t handle, Mat4* m, float* center) override {
            if (handle != kYankWebTarget) return false;
            Vec3 at;
            bool attached;
            // A vehicle's lines end on the vehicle itself, wherever GTA has it (the user, 2026-10-13: "the webs must go with the car"): on the web it follows
            // its place by velocity and trails it by metres at the swing's speed (live f05-20261013-120601: line ends up to 10.6 m from the car), and
            // after the throw the state is over. A ped's lines end on the state's point.
            const bool point = o->yankWebPoint(&at, &attached);
            Mat4 e;
            if (o->yankTrail_ && (!point || o->webWhip_.carriedObject()) && o->world_ && o->world_->entityMatrix(o->yankTrail_, &e))
                at = xyz(e.r[3]) + o->world_->entityLead(o->yankTrail_);  // where it is when this frame is drawn
            else if (!point) return false;
            *m = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {at.x, at.y, at.z, 1}}};
            *center = 0.0f;
            return true;
        }
        bool bone(uint32_t, uint32_t, Vec3*) override { return false; }
    } yankWebFight_;
    HostMeleeWebLines yankWeb_;
    std::vector<uint64_t> yankWebAssets_;  // the hero clips yankWeb_ holds the events of
    bool strikeLinesKept_ = false;         // the line fire's manager lives on in the web throw of a ped (HostWebStrike::exit's intoYankBase)
    int yankTrail_ = 0;                    // the vehicle the yank state's lines end on (kYankWebTarget), on the web and after the state let it go, while they die
    MeleeWebFrame yankWebFrame(const Mat4& hero) { return {uint32_t(frame_), hero, &yankWebFight_, &kickWebWorld_}; }
    void yankWebFrameStep() {
        const MeleeWebFrame f = yankWebFrame(xf_);
        Vec3 at;
        bool attached = false;
        const bool web = yankWebPoint(&at, &attached);
        if (const int vehicle = move_ == Move::WebWhip ? webWhip_.carriedObject() : 0) yankTrail_ = vehicle;
        else if (!yankWeb_.live() && !yankWeb_.dying()) yankTrail_ = 0;
        if (strikeLinesKept_ && !(web && attached)) {  // the state let the ped go, or ended
            webStrike_.linesEnd(webStrikeFrameIn());
            strikeLinesKept_ = false;
        }
        const bool on = web && !attached;
        if (on != yankWeb_.live()) {
            if (on) {
                const uint32_t targets[2] = {kYankWebTarget, 0};
                yankWeb_.start(f, targets, 1);
            } else {
                yankWeb_.end(f);
                yankWeb_.setEvents({});
            }
            yankWebAssets_.clear();
        }
        if (!on) return;
        const msm2::animgraph::Instance* clip = anim_.heroGraph().Current(0);
        const std::vector<uint64_t> assets = dynamic_cast<FinisherAnim&>(anim_).currentHeroClipAssets();
        if (clip && assets != yankWebAssets_) {
            yankWebAssets_ = assets;
            yankWeb_.setEvents(meleeWebEvents_->ofHeroClips(assets));
        }
        yankWeb_.frame(f, clip != nullptr, clip ? clip->duration * clip->phase : 0.0f);
    }
    std::unique_ptr<HostWebBlankets> blankets_;
    struct BlanketWorld final : WebBlanketWorld {
        Ported* o = nullptr;
        bool actor(int ped, Mat4* m) override {
            Vec3 chest;
            if (!o->world_ || !o->world_->pedBone(ped, msm2::assets::NameHash("igLoc_chest"), &chest)) return false;
            if (chest.x == 0.0f && chest.y == 0.0f && chest.z == 0.0f) return false;  // GTA answers the origin for a ped that is gone
            if (m) *m = o->world_->pedMatrix(ped);
            return true;
        }
        bool bone(int ped, uint32_t locator, Vec3* pos) override { return o->world_ && o->world_->pedBone(ped, locator, pos); }
        bool ray(const Vec3& from, const Vec3& to, Vec3* hit, Vec3* normal, int* entity) override {
            RayHit h;
            if (!o->world_ || !o->world_->ray(from, to, h)) return false;
            *hit = h.pos, *normal = h.normal, *entity = h.vehicle ? h.entity : 0;
            return true;
        }
        bool entity(int id, Mat4* m) override { return o->world_ && o->world_->entityMatrix(id, m); }
        bool webbed(int ped) override { return !o->webShooter_ || o->webShooter_->shellHeld(ped); }
    } blanketWorld_;
    std::unique_ptr<FinisherFeel> feel_;  // the knock-out's time scale (finisher_feel.h)
    std::unique_ptr<ClipTimeScaleEvents> feelEvents_;  // the hero clips' TimeScale events, read from the install
    std::vector<uint64_t> feelHeroAssets_;             // the hero clips feel_'s hero track holds the events of
    FinisherCameraClips camClips_;        // the camera clips of the hero clip a kill move plays (found in the install's path list)
    HostAnimCamera animCam_;              // the finisher's anim camera (anim_camera.h)
    grabcam::Shot grabShot_;              // [ours] the camera of a far vehicle's web throw (grabcam.h)
    HostWebWhip::CarryView grabbed_;      // .. the vehicle on the web as the camera last saw it
    Vec3 lastGrabThing_{};
    float grabClear_ = 1.0f;              // .. the last answer of the world for the camera's line
    bool grabTried_ = false;              // .. the decision for this throw is made
    double grabReleasedAt_ = -1.0;        // .. the game time of the release
    std::string animCamName_, animCamHow_;  // its clip's file name (no folder, no extension) and how it was picked ("own" or "forced": g_forcedCameraClip): combat.csv's fin_cam
    HostHitFx hitFx_;                     // the camera's hit effects: the lens kick of a melee hit (hit_effects.h)
    uint32_t meleeVibrations_ = 0;        // HeroMeleeVibrationEvents the impacts posted (0xaf6f70)
    float rawStepDt_ = 1.0f / 60.0f;      // step()'s dt: the world's (scaled) frame time
    float realStepDt_ = 1.0f / 60.0f;     // and the real frame time under it (dt over the time scale it carries)
    std::optional<std::chrono::steady_clock::time_point> animCamLast_;  // the anim camera's wall clock
    std::unique_ptr<HostWam> wam_;  // the hero's WAM components (picker, user, target picker, melee manager)
    std::unique_ptr<AirCombatHost> airCombat_;  // the hero's air combat helper [cache+0x228] and the AirCombatMotion components (air_combat_host.h)
    std::unique_ptr<HostRangedTarget> ranged_;  // the hero's ranged target (HeroRangedTargetProcessor, the aim manager's pick)
    MeleeRequest meleeReq_;         // HTM +0x168's last request (HeroStateMeleeAir or the swing kick)
    bool kickStart_ = false;
    LaunchHostImpl launchHost_;
    LaunchCameraImpl launchCam_;
    LaunchFrame launchIn_{};                   // this frame's launch inputs (start, check, motion, then batch B)
    msm2::launch::PromptInput prompt_{};  // input object +0xba80: the button prompt slots
    bool launchReq_ = false;                   // the swing's CheckTransitions requested the launch
    enum class LaunchNext { None, Jump, Fall, Perch, Dodge };  // the exit the launch's CheckTransitions took
    LaunchNext launchNext_ = LaunchNext::None;
    st::FallData launchJump_{};
    Vec3 launchFallVel_{};
    std::unique_ptr<HostWallRun> wallRun_;  // built at the first mode entry, which passes the world
    WallRunHostImpl wallRunHost_;
    bool wallRunReq_ = false;                // the swing's CheckTransitions requested the wall run
    bool swingGraspReq_ = false;             // the swing's CheckTransitions requested HeroStateWallGrasp
    enum class WallNext { None, Jump, Fall, OverLedge, Crawl, PointLaunch, Mount, GroundJump, Ground };  // the exit the wall run's CheckTransitions took
    WallNext wallNext_ = WallNext::None;
    st::FallData wallJump_{};  // the wall jump's HeroStateJump request
    std::unique_ptr<OverLedgeTuning> overLedgeTun_;
    HostOverLedge overLedge_;  // ToLedge's JumpOverLedge and the wall jump's TopCrest requests
    OverLedgeHeroImpl overLedgeHero_;
    Vec3 wallFallVel_{};  // the wall run Fall request's velocity
    std::unique_ptr<HostWallCrawl> crawl_;  // built at the first mode entry, after wallRun_ (it shares its hunter)
    CrawlHostImpl crawlHost_;
    HostWallCrawl::State crawlState_ = HostWallCrawl::State::None;  // the crawl state the zip manager last saw
    // The exit the crawl took; WallRun is the re-entry from ToWallRun, WallRunStart WallGrasp's TransitionWallRun.
    // WallRunState: a HostWallRun state ToWallRun's TM slots requested, or TryTopMount's exit in wallNext_.
    enum class CrawlNext {
        None, Jump, Fall, SwingJump, Ground, GroundJump, DodgeToWall, PointLaunch, WallRun, WallRunStart, LedgeGrab,
        WallRunState, Dodge
    };
    CrawlNext crawlNext_ = CrawlNext::None;
    st::FallData crawlJump_{};  // the crawl jump's HeroStateJump request
    st::FallRequest crawlFall_{};
    const st::FallRequest* crawlFallReq_ = nullptr;  // &crawlFall_, or null for ToWallRun's fall
    msm2::wallrun::WallRunReentry crawlReentry_{};
    Vec3 crawlFallVel_{};
    HostFreeRun freeRun_;
    TslpFreeRunPaths freeRunPaths_{*ledges_, perch_.components()};
    MountHostImpl mountHost_;
    HostMount mount_{freeRun_, mountHost_};
    std::unique_ptr<LedgeGrabTuning> ledgeGrabTun_;
    std::unique_ptr<HostSprintMount> sprintMount_;  // a fresh one at every mode entry
    SprintMountHostImpl sprintMountHost_;
    SprintMountCameraImpl sprintMountCam_;
    SlingshotCameraImpl slingCamera_;
    st::SprintMountRequest sprintMountReq_{};  // the mount's last SprintMount request
    st::VaultRequest vaultReq_{};               // its last SprintMountToVault request
    bool sprintMountVault_ = false;             // the last request was the vault
    enum class DownNext { None, Pivot, Dismount, DiveOff, Mount };  // the state TransitionJumpDownFromLedge requested
    DownNext downNext_ = DownNext::None;
    st::PivotDismountRequest pivotReq_{};
    st::FallData dismountReq_{};
    std::unique_ptr<HostPivotDismount> pivot_;  // a fresh one at every entry
    bool pivotEntry_ = false;  // the pivot was entered from the ground this frame: step() runs its motion only
    HostPivotDismount::Motion pivotEntryMotion_{};
    PivotDismountHostImpl pivotHost_;
    // The exit SprintMount's or VaultDismount's CheckTransitions took.
    enum class MountNext { None, Ground, Fall, Jump, Mount, PointLaunch, Down, Perch, VaultDismount };
    MountNext mountNext_ = MountNext::None;
    Vec3 mountFallVel_{};
    std::unique_ptr<HostVaultDismount> vaultDismount_;  // a fresh one at every mode entry
    VaultDismountHostImpl vaultDismountHost_;
    VaultDismountCameraImpl vaultDismountCam_;
    struct VaultDismountReq {
        uint32_t anim;
        float radius;
        uint8_t bits;
        bool hasDir;
        Vec3 dir;
    };
    VaultDismountReq vaultDismountReq_{};  // SprintMountToVault's request
    HostBeam beam_;
    HostCharge charge_;
    // The web ropes' far-end entities: HostWam's actors (a strike line's ped) as MSM2's object records (the actor's
    // matrix, the bounds centre above its feet, type byte 0), else the ledge world's LedgePaths (handle = index + 1).
    struct RopeEntities final : msm2::ledge::RefLookup {
        Ported* o = nullptr;
        msm2::ledge::CurveXform x{};
        const msm2::ledge::CurveXform* resolve(uint64_t h, Vec3* joint) override {
            if (h == kYankWebTarget) {  // a yank state's web target: one point (yankWebFight_)
                Mat4 m;
                float center;
                if (!o->yankWebFight_.actor(kYankWebTarget, &m, &center)) return nullptr;
                x = {};
                x.m = m;
                x.entity = kYankWebTarget;
                *joint = {0.0f, 0.0f, 0.0f};
                return &x;
            }
            Mat4 m;
            float center;
            if (o->ropePed(uint32_t(h), &m, &center)) {
                x = {};
                x.m = m;
                x.center = {0.0f, center, 0.0f};
                x.entity = uint32_t(h);
                *joint = {0.0f, 0.0f, 0.0f};
                return &x;
            }
            return o->ledges_->resolve(h, joint);
        }
        // A ped's joint (the melee web lines' far end): GTA's bone, as a translation in the ped's frame and the ped's matrix.
        bool joint(uint64_t h, uint32_t hash, Mat4* model, Mat4* object) override {
            float center;
            Vec3 b;
            if (!o->ropePed(uint32_t(h), object, &center) || !o->meleeWebFight_.bone(uint32_t(h), hash, &b)) return false;
            *model = PedLocatorMatrix(*object, b);
            return true;
        }
    } ropeEntities_;
    WebRopes webs_;
    // The swing kick's hunter rays on the host World (preset 10, the targeting mask) and its lines on webs_.
    struct KickWebWorldImpl final : KickWebWorld {
        Ported* o = nullptr;
        bool EntityPos(uint32_t handle, Vec3* pos) override {  // the actor's transform +0x30 (HostWam's actors)
            const uint64_t a = o->wam_->actorOf(handle);
            if (!a) return false;
            const Vec4& p = o->wam_->transformOf(a)->m.r[3];
            *pos = {p.x, p.y, p.z};
            return true;
        }
        bool Ray(const Vec3& from, const Vec3& to, Vec3* hit) override {
            coll::Hit h{};
            if (!coll::ray(*o->world_, from, to, coll::presetMask(10), h)) return false;
            *hit = h.pos;
            return true;
        }
        bool Acquire(uint32_t* h, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) override {
            return o->webs_.acquire(h, kind, slot, cfg, user, f984);
        }
        msm2::webline::Rope* Lookup(uint32_t h) override { return o->webs_.lookup(h); }
        void FarPoint(uint32_t h, const Vec3& p) override { o->webs_.farPoint(h, p); }
        void FarEntity(uint32_t h, uint32_t e, const Vec3& p, bool local) override { o->webs_.farEntity(h, e, p, local); }
        void FarJoint(uint32_t h, uint32_t e, uint32_t j) override { o->webs_.farJoint(h, e, j); }
        void Release(uint32_t* h, bool now, bool keep) override { o->webs_.release(h, now, keep); }
        void TakeDelayed(uint32_t* h0, uint32_t* h1) override { o->webs_.takeDelayed(h0, h1); }
    } kickWebWorld_;
    HostKickWeb kickWeb_{kickWebWorld_};
    // The air web strike (HostWebStrike): HeroStateWebLineFire and HeroStateTraversalStrikeFlight with their lines.
    struct WebStrikeHooksImpl final : WebStrikeHooks {
        Ported* o = nullptr;
        void move(const Vec3& disp, const Vec3& face, bool turn) override {
            o->disp_ = disp;
            o->moverFacing(face, turn);
        }
        bool meleeTransition(const st::WamAttack& q) override { return o->meleeTransition(q); }
        // The line's hit (MSM2's kind 0xf packet: a twitch, no damage). With the one-hit rule (AGENTS.md) GTA's hit is a final blow, and the web strike's blow is what
        // follows its line: the yank's throw or whip (Y held), the kick of the rush or of the flight (Y tapped). So under the rule the line's hit is not sent
        // (the lead, 2026-10-13: "the hit of a web strike is its kick").
        void hit(const PedHit& h) override {
            if (g_oneHit) return;
            o->world_->hitPed(h);
        }
        void camForceMode(int32_t mode) override {
            o->camera_.forceMode(mode < 0 ? o->camera_.controller().mode : mode, 1);
        }
        void camClearMode() override { o->camera_.clearMode(1); }
        void camTargetMode(int32_t mode, int32_t release) override { o->camera_.targetMode(mode, release); }
        void camStrikeTarget(uint32_t id) override {
            msm2::camera::ModeB_SetTarget(o->camera_.controller(), id, o->wam_->actorOf(id) != 0);
        }
        void camStrikeTimer(float t) override { msm2::camera::ModeB_SetTimer(o->camera_.controller(), t); }
        void camStrikeRelease() override { msm2::camera::ModeB_Release(o->camera_.controller(), o->camera_.swingCalls()); }
        void camClearSlot0() override { o->camera_.clearSlot(0, false); }
        void camFollower(bool on, bool reset) override { o->camera_.followerEnable(on, reset, 0, o->now_); }
        // STAND-IN for the yank's choice (HTM +0x268 with the target's reaction record, syncedthrow.h), on the ground, when the web strike button was held for MSM2's
        // yank hold in this line fire or is down when the line fire asks. (It asked only for the button down at the question, 0.43 s in for an unaware ped and 0.83 s
        // for an aware one: a hold let go before that became the strike. The user, 2026-10-13, playing: "how the hell do I throw people? Whenever I try holding
        // triangle on them, it just web zips to them and goes to their back and does the back finisher".)
        bool yank(int ped, const Mat4& world, bool held) override {
            if (!(held || o->input_->down(kActDash, true))) return false;
            // [ours] In the air the swing is given too, at any height (a hold at a person while jumping or falling gave the lines and nothing after them: the yank was declined and
            // the strike not taken; the user, 2026-10-14; 2026-10-15: "it should play it mid air, frozen for a moment"). The hero hangs where the line fire held him for the whole
            // move and falls on from there (webWhipEnter, whipHang_).
            // A ped, armed or not, is swung round on the web and thrown ([ours] on MSM2's animation; the user, 2026-10-12: "real spin", 2026-10-13 of the kick throw that a
            // hold without RB gave: "theres no swing at all", 2026-10-14 of the armed ped's Web Whip: "screw weapon grab, just person grab imo"). With g_weaponWhip on, an
            // armed one gets MSM2's Web Whip of his weapon. MSM2's own kick throw is what is left when the web throw declines the ped.
            if (g_weaponWhip && o->webWhip_.request(o->webWhipFrameIn(), ped)) return o->whipNext_ = true;
            if (g_holdSwingsPeople && o->webWhip_.requestObject(o->webWhipFrameIn(), ped)) return o->whipNext_ = true;
            return o->syncedThrow_.request(o->syncedThrowFrameIn(), ped, world);
        }
        bool animTransition(const st::TransitionWindow& w) override {
            o->kickNext_ = KickNext::None;
            const bool ground = !(o->moverFull().contactTime < 0.0f);  // 0x11a0de0: mover +0x6dc < 0 is the air's
            const KickCheckFrame f = o->syncedCheckFrameIn();
            return ground ? MeleeGroundWindow(f, o->kickHost_, w, 0xffffffff, nullptr)
                          : MeleeAirWindow(f, o->kickHost_, w, 0xffffffff, nullptr);
        }
    } webStrikeHooks_;
    HostWebStrike webStrike_;  // the hero's MeleeSwingPointHunter and WebLineEventManager (the kick's line)
    struct WebShooterHooksImpl final : WebShooterHooks {
        Ported* o = nullptr;
        bool groundWindow(const st::TransitionWindow& w, uint32_t mask, const st::AnimTransitionRequest& q) override {
            o->kickNext_ = KickNext::None;
            return DriverGroundWindow(o->syncedCheckFrameIn(), o->kickHost_, w, mask, &q);
        }
        bool idle(const st::TransitionIdleArgs& a) override { return o->kickHost_.idle(a); }
        bool moverActive() override { return o->moverFull().active; }
        void moverHold() override { msm2::mover::Hold(o->moverFull(), o->hostMover_); }
        void weaponFired() override { o->air_.airFireEvent(o->webShooter_->airWeapon()); }
    } webShooterHooks_;
    std::unique_ptr<HostWebShooter> webShooter_;  // the RB web shooter: the weapon, HeroStateStationaryFire, the shots
    struct SyncedThrowHooksImpl final : SyncedThrowHooks {
        Ported* o = nullptr;
        bool groundWindow(const st::TransitionWindow& w, uint32_t mask) override {
            o->kickNext_ = KickNext::None;
            return DriverGroundWindow(o->syncedCheckFrameIn(), o->kickHost_, w, mask, nullptr);
        }
        void move(const Vec3& disp, const Vec3& heading) override {
            o->disp_ = disp;
            o->moverFacing(heading, true);
        }
        void moverOr(uint32_t bits) override { o->moverFull().flags2 |= bits; }
        void moverAnd(uint32_t keep) override { o->moverFull().flags2 &= keep; }
    } syncedThrowHooks_;
    HostSyncedThrow syncedThrow_;  // the web yank's kick throw (HeroStateSyncedThrow on a SyncedAnimManager)
    struct WebWhipHooksImpl final : WebWhipHooks {
        Ported* o = nullptr;
        bool groundWindow(const st::TransitionWindow& w, uint32_t mask) override {
            o->kickNext_ = KickNext::None;
            return DriverGroundWindow(o->syncedCheckFrameIn(), o->kickHost_, w, mask, nullptr);
        }
        void moverOr(uint32_t bits) override { o->moverFull().flags2 |= bits; }
        void moverAnd(uint32_t keep) override { o->moverFull().flags2 &= keep; }
        // [ours] The hero hangs through a move made in the air (whipHang_): the air throw's clips carry vertical root motion (aggro_airattack_sling_toss: 0.5 m down), which the hang drops.
        void move(const Vec3& disp) override {
            o->disp_ = disp;
            if (o->whipHang_) o->disp_.y = 0.0f;
        }
        void face(const Vec3& facing, bool exact) override { o->moverFacing(facing, false, exact); }
        bool whipButtonDown() override { return o->input_->down(kActDash, true); }
        // The hero reads the camera actor's matrix (cameraRemoveEffects), the player's follow camera; the web throw aims where the shown camera looks, which is the grab camera's while it is on (grabcam.h).
        Mat4 camera() override { return o->grabShot_.active() ? o->grabShot_.aimMatrix() : o->cam_; }
        void shake(int level) override {
            static constexpr const char* kLevels[] = {"light", "medium", "heavy", "extreme"};
            const uint64_t asset = msm2::assets::AssetId(std::string("configs/camerashake_explosionmedium/camerashake_meleeimpact_") + kLevels[level - 1] + ".config");
            if (o->shakes_.has(asset)) o->shakes_.spawn(asset, false, false);
        }
    } webWhipHooks_;
    WebWhipPerk webWhipPerk_;  // configs/equipment/skill_web_whip_pitch.config
    HostWebWhip webWhip_;  // HeroStateWebYankAndThrow: the web whip on an armed ped (kind 0x13), the web throw of an unarmed ped or a vehicle
    bool whipHang_ = false;  // the web throw began in the air: the hero hangs until it ends (webWhipEnter)
    bool airWebWhipReq_ = false;  // an air state's Y with a vehicle in view requested the web throw (requestVehicleWhip)
    bool whipNext_ = false;  // the web line fire's yank was the whip (webWhip_ holds its request), not the kick throw
    // The swing processor's engine: the graph's joints (SwingAnim::engine) and the swing line on webs_.
    struct SwingEngine final : an::SwingAnimEngine {
        Ported* o = nullptr;
        an::SwingAnimEngine& graph() { return o->anim_.engine(); }
        Vec3 ToLocal(uint32_t attach, const Vec3& world) override { return graph().ToLocal(attach, world); }
        Mat4 JointA(uint32_t hash) override { return graph().JointA(hash); }
        Mat4 JointB(uint32_t hash) override { return graph().JointB(hash); }
        Mat4 JointAnim(uint32_t hash) override { return graph().JointAnim(hash); }
        void ChestOffset(const Mat4& m) override { graph().ChestOffset(m); }
        bool WebAttach(uint32_t& line, uint32_t hand) override {
            return o->webs_.acquire(&line, 2, int32_t(hand), 0, 0, 0);
        }
        // 0x132ef51: 0xab5290(webs, line, attach, &p, 0).
        void WebSetEnd(uint32_t line, uint32_t attach, const Vec3& p) override {
            o->webs_.farEntity(line, attach, p, false);
        }
        void WebSetHand(uint32_t line, uint32_t hand) override { o->webs_.slot(line, int32_t(hand)); }
        void WebHandChanged(uint32_t line) override { o->webs_.singleHand(line); }
        void WebTwoHand(uint32_t line) override { o->webs_.twoHands(line); }
        void WebGrip(uint32_t line, float t) override { o->webs_.grabTime(line, t); }
        void WebFired() override {
            sendActorEvent(0x21bbe6e8);
            const uint32_t webSwing = 0x1d974ef7;
            std::memcpy(sendActorEvent(0x7507304a) + 0x13c, &webSwing, 4);
        }
        void SwingTimeParameter(float v) override { setSoundParameter(0xee08d2af, v); }  // Player_Swing_Time
    };
    SwingEngine swingEngine_;
    // The zip's, the slingshot's, the ledge crest's and the jumps' web lines on webs_.
    struct StateLines final : msm2::webline::StateLineCalls {
        Ported* o = nullptr;
        bool Entity(uint32_t handle) override { return o->webs_.entity(handle); }
        uint64_t RopeAsset(uint64_t ref) override { return o->webs_.asset(ref); }
        bool Acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) override {
            return o->webs_.acquire(handle, kind, slot, cfg, user, f984);
        }
        void FarJoint(uint32_t handle, uint32_t entity, uint32_t joint) override {
            o->webs_.farJoint(handle, entity, joint);
        }
        void FarEntity(uint32_t handle, uint32_t entity, const Vec3& p, bool local) override {
            o->webs_.farEntity(handle, entity, p, local);
        }
        void FarPoint(uint32_t handle, const Vec3& p) override { o->webs_.farPoint(handle, p); }
        void Release(uint32_t* handle) override { o->webs_.release(handle, false, false); }
        void DropTogether(uint32_t h0, uint32_t h1, float t) override { o->webs_.delayRelease(h0, h1, t); }
        void TakeDelayed(uint32_t* h0, uint32_t* h1) override { o->webs_.takeDelayed(h0, h1); }
        void ReleaseDelayed() override { o->webs_.releaseDelayed(); }
    };
    StateLines stateLines_;
    BeamHostImpl beamHost_;
    HostBeam::State beamState_ = HostBeam::State::None;  // the perch state the zip manager last saw
    enum class BeamNext { None, Jump, Fall, Zip, PointLaunch, Ground, Down, Dodge };  // the exit the perch state took
    BeamNext beamNext_ = BeamNext::None;
    HostSlingshot sling_;
    SlingHostImpl slingHost_;
    enum class SlingNext { None, Jump, Ground };  // the exit the slingshot took
    SlingNext slingNext_ = SlingNext::None;
    st::FallData beamJump_{};  // the perch jump's HeroStateJump request
    Vec3 beamFallVel_{};
    std::unique_ptr<HostLedgeGrab> ledgeGrab_;      // these three: fresh ones at every mode entry
    std::unique_ptr<HostScaledLedge> scaledLedge_;
    std::unique_ptr<HostLedgeVault> ledgeVault_;
    enum class GrabExit { ScaledLedge, Mount, WallRun };
    GrabExit grabExit_ = GrabExit::ScaledLedge;  // the state the last ledge grab requested
    LedgeVaultExitsImpl ledgeVaultExits_;
    // HeroHealth [cache+0x90] as the hit reactions read it, GTA's hits as MSM2 packets (hitRecord).
    static constexpr uint32_t kHitAttacker = 1;           // the entity id of a hit's attacker
    static constexpr uint32_t kClassHitReactLocal = 0xb231a00;  // HeroStateHitReactLocal's ClassInfo
    std::unique_ptr<HitReactTuning> hitTun_;
    ThreatTuning threatTun_;
    std::unique_ptr<HostThreats> threats_;  // GTA's attacks as the HeroDodgeManager's attack records
    st::HeroHealthView health_{};
    std::array<uint8_t, st::kPktSize> hitPacket_{};
    Vec3 hitAttackerPos_{};
    std::vector<HeroHit> hits_;
    std::optional<st::HitReactRequest> hitReq_;
    std::optional<std::array<uint8_t, st::kAhrSize>> airHitReq_;  // TransitionHitReact's HeroStateAirHitReact request
    std::optional<st::WallFlopRequest> wallFlopReq_;              // TransitionWallFlop's request
    std::unique_ptr<HeroBodyTuning> bodyTun_;
    msm2::mover::HeroLifts heroLifts_{};       // HeroMoverManager +0xe8c..: the override flag +0xe9f, +0xebc
    msm2::mover::BodySize bodyOverride_{};     // +0xe48
    msm2::mover::MoverBody moverBody_{2, 7, 2, {}, {}};  // +0xdb4: the constructor's filters
    bool bodyOverrideLast_ = false;            // bodySizeFrame ran the selection for the override last frame
    std::string hitNote_;      // hitNote()
    bool hitNoteDue_ = false;  // this step recorded hits
    bool hitRelease_ = false;  // TransitionHitReact's crawl release (WallRelease) was taken
    st::WallFlopProcTail wallFlopP_{};
    st::WallFlopDriverTail wallFlopD_{};
    double wallFlopEnter_ = 0;  // the processor's State_OnEnter clock
    LedgeVaultCameraImpl ledgeVaultCam_;
    enum class VaultNext { None, GroundJump, Ground };  // the exit LedgeVault's CheckTransitions took
    VaultNext vaultNext_ = VaultNext::None;
    ScaledLedgeExitsImpl scaledLedgeExits_;
    enum class LedgeNext { None, WallRun, Mount, Down };  // the ScaledLedgeExits call that took ScaledAnimToLedge's exit
    LedgeNext ledgeNext_ = LedgeNext::None;
};

}  // namespace

std::unique_ptr<Traversal> makePorted(const std::string& tuningPath, SwingAnim& anim) {
    const std::string dir = tuningPath.substr(0, tuningPath.find_last_of("/\\") + 1);
    return makePorted(tuningPath, dir + "../ledgepaths/gta_ledgepaths.tslp", anim);
}

std::unique_ptr<Traversal> makePorted(const std::string& tuningPath, const std::string& ledgePathsPath, SwingAnim& anim) {
    if (!tuningPath.ends_with(".tst")) throw std::runtime_error("tuning path does not end in .tst: " + tuningPath);
    std::string airPath = tuningPath.substr(0, tuningPath.size() - 4) + ".tsair20";
    std::string dir = tuningPath.substr(0, tuningPath.find_last_of("/\\") + 1);
    return std::make_unique<Ported>(loadTuning(tuningPath), loadAirTuning(airPath), dir + "zip.tzt", dir + "wings.twt",
                                    dir + "camera.tct5", dir + "buttons.tbc", dir + "perch.tpt", dir + "launch.tpl",
                                    ledgePathsPath, dir + "air_tricks.tstrick",
                                    dir + "wallrun.tswr8", dir + "wallcrawl.twc5", dir,
                                    dir + "overledge.tsol", dir + "camerashake.tcs", dir + "freerun.tsfr",
                                    dir + "ledgegrab.tslg", dir + "hero_mover.tmv", dir + "beam.tsbm3", dir + "charge.tscj",
                                    dir + "webline.tswl2", dir + "run.tsrn", anim);
}

}  // namespace msm2host

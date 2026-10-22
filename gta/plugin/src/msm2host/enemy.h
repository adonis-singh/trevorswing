// MSM2's enemy reactions on GTA peds (docs/re/enemy-react.md): every ped the hero's melee hits is, while it reacts,
// an MSM2 bot (the unarmed Kraven hunter, docs/re/enemy-react.md "The hunter's data") whose state machine, anim graph
// (data/anim/graph/hunter.tsag) and motion the host runs; GTA's AI, tasks and physics are off for the ped meanwhile
// (World::takePed), its pose is the bot graph's baked clips (trevorswing@enemy, anim/bake_classes.py --actor hunter)
// and its position the bot's (World::placePed). When the reaction ends with the bot back on its feet, or GTA's health
// of the ped reaches 0, GTA takes the ped back (World::releasePed: GTA's AI, or GTA's ragdoll and death).
//
// MSM2's flow for a melee hit (dev/enemyreact-2..7): the hero's move start sends the packet; the bot's react graph runs
// its DamageIncoming starts at once and its DamageImpact starts when the hero's SyncedAnimManager lets the guest join
// (the hero clip at the guest's sync time); BehaviorBotReactGraph executes the chosen synced reaction
// (BotStateSyncedHitReact: the move's guest class React_<attack>, joined to the hero's manager), then the attack
// reaction the graph continued to (BotStateKnockUp, BotStateFlung, BotStateWallFlop, BotStateHitReactGame, ...), and the
// follow-ups their ends request (BotStateGroundFlop, BotStateStunned's get-up). MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "anim.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/bot_react.h"
#include "msm2/pose.h"
#include "swing_anim_graph.h"
#include "traversal.h"

namespace msm2host {

// The hunter's graph data, clips and rig, shared by every bot, and its bake (hunter_clips.tsv).
struct EnemyAnim {
    EnemyAnim(const std::string& animGraphDir, const std::string& msm2Dir);
    std::shared_ptr<const msm2::animgraph::Data> data;  // hunter.tsag
    std::shared_ptr<msm2::animgraph::VariantHistory> history = std::make_shared<msm2::animgraph::VariantHistory>();
    msm2::assets::Archives archives;
    msm2::pose::Rig rig;
    msm2::animgraph::Clips clips;
    BakedClips baked;
    uint32_t orientationJoint;  // the name hash of the hit react config's ActorOrientationJoint (the joint MSM2's hit react reads the bot's pose tags from)
};

// One bot's anim graph: its requests, the frame's advance (root motion and events), and the instance poses the synced
// alignment reads (the "sync" joint, docs/re/enemy-react.md).
class BotGraph {
public:
    // history: the clip variant history of this graph (the bots share EnemyAnim's; a preview graph has its own, so its draws leave the bots' alone).
    explicit BotGraph(EnemyAnim& a, std::shared_ptr<msm2::animgraph::VariantHistory> history = nullptr);
    // 0x28c7080 AnimGraph_Request on layer 0: blend < 0 takes the class's own blend time.
    void request(uint32_t cls, float blend, float startTime = 0.0f);
    // The frame's advance (GraphSwingAnim::frameStart's): the clocks, the frame's root motion (graph +0x538), events.
    void advance(float dt);
    msm2::pose::Root frameRoot() const { return frameRoot_; }
    // The last advance's clip events (the graph's native frame outputs, as the hero's GraphSwingAnim delivers his).
    std::vector<msm2::animgraph::Graph::Event> events() const { return g_.Events(); }
    // The advance's root from the instance's start (the graph's second root block, +0x5b0): what the manager's participant keeps as its pose root.
    msm2::pose::Root rootFromStart() const { return fromStart_; }
    // The current layer-0 instance (null before the first request).
    const msm2::animgraph::Instance* current() const { return g_.Current(0); }
    // The instance's "sync" joint (crc32_name 0xbc899af4, 0x369cad0's joint for participants 0 and 1) at instance time
    // t, model space.
    Mat4 sync(const msm2::animgraph::Instance& in, float t) const;
    // A joint of the instance's pose at instance time t (the joint's name crc), model space.
    Mat4 joint(const msm2::animgraph::Instance& in, float t, uint32_t name) const;
    // The instance's whole pose at instance time t.
    msm2::pose::Pose pose(const msm2::animgraph::Instance& in, float t) const;
    // The current layer-0 instance is put at `phase` (0 .. 1) of its clip (a class that follows another actor's clip: the last advance's clock is replaced).
    void setPhase(float phase);
    // RootMotion 0x28cbdd0 of the instance between instance times t0 and t1.
    msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance& in, float t0, float t1) const;
    // The first event of a payload type over the instance, its time; -1 without one.
    float eventTime(const msm2::animgraph::Instance& in, uint32_t type) const;
    // What the ped shows: the newest layer-0 instance the last advance clocked, as baked clips.
    ClipPlay shown() const;
    bool hasShown() const;  // the last advance clocked an instance with weight
    // The layer-3 partials the last advance clocked (React_Webbed_Partial: an arm pose the effect requests at the third web hit, docs/re/enemy-react.md "Round thirty-three"), as baked
    // clips with their graph weight (ClipPlay::weight: the instance's layer entry weight, 1 when it is not blending) and phase.
    std::vector<ClipPlay> partials() const;
    msm2::animgraph::Graph& graph() { return g_; }

private:
    EnemyAnim& a_;
    msm2::animgraph::Graph g_;
    double clock_ = 0.0;
    msm2::pose::Root frameRoot_{{0, 0, 0, 1}, {0, 0, 0}}, fromStart_{{0, 0, 0, 1}, {0, 0, 0}};
    std::vector<uint32_t> advanced_, advancedPartials_;  // the instance handles of layer 0 / layer 3 the last advance clocked
    std::vector<uint8_t> scratch_ = std::vector<uint8_t>(1u << 18);
    std::vector<msm2::pose::CommandEvent> nativeEvents_;
    std::vector<uint8_t> eventScratch_ = std::vector<uint8_t>(1u << 18);
};

// The ground words of a bot's mover as the ported executors read them (the generic react's 0x4b1060 / 0x4b55e0, the fly back's 0x4b30c0): +0x6dc its
// clock, seconds on the ground (above 0) or in the air (below 0: dev/enemyreact-2's knock up, -0.017 a frame); +0x6e0 and +0x440 its height above the
// ground. OURS: the host keeps no such clock outside a knock up: a bot on the ground counts as standing there for a second (the executors ask "more
// than 0.1 s"), an airborne one as a frame in the air.
void BotMoverGround(uint8_t* mover, bool airborne, float height);

class HostEnemies final : public MeleeGuests {
public:
    // reactGraph: the hunter's react graph snapshot (react_hunter.twam, gta/plugin/tools/wam_graph.py).
    HostEnemies(const std::string& animGraphDir, const std::string& msm2Dir, const std::string& reactGraph);
    ~HostEnemies() override;
    void moveStart(int ped, const msm2::melee::DamagePacket& packet, const uint8_t* move) override;
    void webWall(int ped, const uint8_t* request) override;
    std::vector<int> takeWebPatches() override { return std::exchange(webPatches_, {}); }
    bool webImpact(int ped, const Vec3& dir) override;
    bool webTense(int ped, const Vec3& shooter) override;
    SyncedActor* syncBegin(int ped, uint32_t guestClass, uint32_t direction) override;
    void syncPlace(int ped, const Mat4& world) override;
    void syncEnd(int ped, bool thrown) override;
    bool syncActive(int ped) const override;
    bool canPlay(uint32_t guestClass) const override;
    SyncedActor* syncPreview(int ped, uint32_t guestClass, SyncJoin join) override;
    void syncRefresh(int ped) override;
    bool syncDriven(int ped) const override;
    void syncShift(int ped, float dy) override;
    void syncPreviewEnd(int ped) override;
    // The web whip's weapon (webwhip.h): the ped is held where it stands from the weapon's take, then hit by it (the final blow, flung along dir) or given back to GTA.
    void weaponHold(int ped) override;
    void weaponStrike(int ped, const Vec3& dir, float kinetic) override;
    void weaponRelease(int ped) override;
    // The web throw (webwhip.h): the ped on the hero's web from the state's hit test (the react graph's BotReactAttachedToWebNodeDef), its pelvis where the state's web
    // holds it every frame and its own class of the hero's clip at the hero's phase (MatchSourceAnim), flung at the release as the fly back of the node's OnThrowAway
    // says (the final blow), or given back to GTA.
    void carryBegin(int ped, uint32_t cls) override;
    void carryClass(int ped, uint32_t cls) override;
    void carryPlace(int ped, const Mat4& hold, float phase) override;
    void carryBody(int ped, const Body& hero) override;
    bool carriedBody(int ped, Body* out) const override;
    Vec3 carryThrow(int ped, const Vec3& dir, float aimDist, float aimRise) override;
    void carryAbort(int ped) override;
    // The knock up's communicator (the hero's jump to a launched bot holds it up for him): the ported setters on the bot's image.
    void knockUpHero(int ped, KnockUpCall call, float time) override;
    bool knockUpPoint(int ped, uint8_t* active, Vec3* point) const override;
    // The hero's AirCombatMotion components (air_combat_host.h): a bot takes its copy's step in its knock up and updates it in its own frame.
    void setAirCombat(AirCombatHost* air) override;
    // The state (+0x4c) of the ped's bot's communicator: 0 none yet, 2 the hero on his way, 3 there, 4 let go; -1: no component (a test's view).
    int knockUpCommState(int ped) const;
    // The phase (+0x78) of the ped's BotStateWallFlop: 0 carried to the wall, 1 on it, 3 coming off, 4 over; -1: the ped is not in one.
    int wallFlopPhase(int ped) const;
    // A pause only this ped has (docs/re/hit-pause.md: the target's second pause in dev/hitpause-1 is a bot state's own Apply, BotStateWallFlop 0x894ab0, not hosted):
    // counted down from the next frame() on (call it before the frame whose advance the pause should hold); its clips and motion hold while it runs.
    void pause(int ped, float duration);
    // The reactions' draws start from this seed (a test: the draw of a take's knock up).
    void reseed(uint32_t seed) { rng_.seed(seed); }
    // The frame: every reacting bot's state machine, motion and pose, the GTA ped placed and posed; bots back on
    // their feet or dead go back to GTA.
    void frame(World& w, double now, float dt, const EnemyHero& hero);
    // Crash safety: every bot and preview dropped without touching the World (Host::recover releases the peds through GtaWorld::releaseAll).
    void forget();
    // The peds MSM2 drives now and their bot states (the plugin's log).
    std::string status() const;
    // The plugin log's per-frame column: each bot as ped:phase:clip:x/y/z (its MSM2 world):x/y/z (GTA's ped,
    // MSM2 axes):phase the host sent the clip:GTA's time of the clip (-1 none playing), ';'-separated.
    std::string row() const;
    // combat.csv's enemy_yaw column (gta/harness/finisher_bar.py): per bot "id:yaw/yaw", the heading in degrees of the bot's MSM2 actor and of the GTA ped (+z of the matrix, atan2(x, z)); "-" with none
    std::string yawRow() const;

    struct Bot;
    struct ReactWorldOf;
    struct StartEnv;
    struct DeathEnv;
    struct DeathGate;
    struct KnockUpState;
    struct HitReactState;
    struct WallFlopState;
    struct Preview;

private:
    // The react context of a hit on bot b (BotReactGraphComponent vf12 0x4c58c0 with 0x4cb4a0 / 0x4ca7f0, from the
    // host's bot and hero state; impact: the DamageImpact run's, 0x4c58c0's last argument).
    void context(msm2::bot::ReactContext& c, const Bot& b, const EnemyHero& hero, bool impact) const;
    // A follow-up reaction node (the react graph's BotReactFullBodyNodeBaseDef pick) starts on b.
    void startReaction(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero, bool continues = false);
    void startClipReaction(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero);
    // The generic death 0x4bc180 of a bot a hit killed and its synced reaction's start kept out (docs/re/enemy-react.md "A hit that kills"); height: the bot's
    // height off the ground.
    void genericDeath(Bot& b, const EnemyHero& hero, float height);
    bool deathAnim(Bot& b, const EnemyHero& hero, const msm2::bot::ReactContext& ctx);
    // [ours] A bot the hero's hit has killed (World::pedDoomed: the one-hit rule) whose react graph picked a stagger on its feet (a knock back, a generic hit react, a stun)
    // goes down with the hit instead: MSM2's death animation (deathAnim), else the generic death. True when it did (the caller does not start the node).
    bool doomedStagger(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero, const msm2::bot::ReactContext& ctx);
    // The generic hit react of a living bot whose synced reaction's start kept it out (docs/re/enemy-react.md "Round twenty-two"): on the ground
    // BotStateHitReactGame's params, in the air BotStateKnockUp's. False: nothing started.
    bool genericReact(Bot& b, const EnemyHero& hero, const msm2::bot::ReactContext& ctx, float dt);
    // A bot leaves bots_: a preview the hero's manager still holds (syncPreview, not joined) outlives it until syncPreviewEnd.
    void keepPreview(Bot& b);
    static void keepSound(Bot& b, const msm2::animgraph::Graph::Event& e);
    static uint32_t BotTargetFlags(const Bot& b);
    const msm2::wam::GraphNode* throwFlyBack(uint32_t guestClass) const;
    const msm2::wam::GraphNode* attachedToWeb() const;
    const msm2::wam::GraphNode* flyBackOf(uint64_t plug) const;
    void flyBack(Bot& b, const msm2::wam::GraphNode& fly, const Vec3& dir, bool continues, uint8_t* params);
    void flyBackLaunch(Bot& b, const msm2::wam::GraphNode& fly, const Vec3& dir);
    void knockUpEnter(Bot& b, const EnemyHero& hero, const uint8_t* params);
    // The bot enters BotStateHitReactGame (msm2/bot_react.h, ported: HitReactEnter .. HitReactOver) with these params (0x94 bytes).
    void hitReactEnter(Bot& b, const EnemyHero& hero, const uint8_t* params);
    // A BotReactKnockbackNodeDef (the hit react config's AR_Knockback: React_ImpactWeb, Distance 1.5, ...) starts that state; its executor 0x4b93b0 is not ported: [ours] params.
    bool knockbackReact(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero);
    // A BotReactMeleeWallFlopNodeDef (the wall combo's reaction) starts BotStateWallFlop (msm2/bot_react.h, ported) from the executor 0x4b9ab0 on the wall the hero's move
    // was aimed at (the packet's copy of HeroWAMUser +0x68). False: no wall in the packet (the stand-in's ragdoll throw).
    bool wallFlopReact(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero);
    bool groundBelow(const Bot& b, float* height) const;
    float heightOff(const Bot& b) const;
    AirCombatHost* airCombat_ = nullptr;  // setAirCombat
    EnemyAnim anim_;
    msm2::wam::Graph reactData_;
    msm2::bot::ReactGraph react_;
    double now_ = 0.0;
    std::vector<int> webPatches_;  // takeWebPatches
    std::mt19937 rng_{0x7e5u};  // the reactions' variances (MSM2 draws them from its global Xorshift128)  // the frame's game clock (the react graph's 0xc10e6e0)
    std::map<int, std::unique_ptr<Bot>> bots_;
    std::map<int, std::unique_ptr<Preview>> previews_;  // by ped: the previews of bots that left before their move ended
    World* world_ = nullptr;  // the last frame's (a new bot's matrix before its first frame)
    // Status counters: moves started on a ped, joins, moves that ended before the join; the last frame's hero.
    std::map<uint32_t, int> picks_;  // the react nodes started, by class (status)
    int starts_ = 0, joins_ = 0, misses_ = 0, unreacted_ = 0, ragdolls_ = 0, clipReplays_ = 0, responses_ = 0, staggerCuts_ = 0;  // staggerCuts: doomed staggers replaced by the death (doomedStagger); responses: joins the react graph answered with an attack response (the bot counters, GTA's AI takes it back); unreacted: joins the react graph picked nothing for; clipReplays: clips GTA stopped playing that were started again
    int deathAnims_ = 0;  // death animations started (deathAnim)
    int wallFlops_ = 0;   // BotStateWallFlop entered (wallFlopReact)
    int genericGround_ = 0, genericAir_ = 0;  // generic hit reacts started (genericReact)
    // The baked enemy dictionaries are streamed in (requested every frame from the first until all are loaded).
    bool dictsLoaded_ = false;
    EnemyHero hero_;
};

}  // namespace msm2host

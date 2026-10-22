// MSM2's enemy reactions on GTA peds (enemy.h).
#include "enemy.h"

#include "syncanim_host.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <stdexcept>
#include <unordered_set>

#include "actor_events.h"
#include "air_combat_host.h"
#include "fire_overlay.h"
#include "msm2/anim_impact.h"
#include "msm2/bot_knockup_comm.h"
#include "msm2/hit_pause.h"
#include "msm2/sound_event.h"
#include "msm2/status_config.h"
#include "msm2/wam_graph.h"
#include "throwaim.h"
#include "wallstuck.h"
#include "wam.h"

namespace msm2host {

namespace ag = msm2::animgraph;
using msm2::Quat;

namespace {

constexpr uint32_t kClipSoundEvent = 0x3609711f;  // the SoundEvent clip event's type (hero_audio.cpp)
constexpr uint32_t kAnimRagdollEvent = 0x8b8bf08f;  // the clip event that hands a bot to its ragdoll
constexpr uint32_t kRagdollBodyDropEvent = 0xcbb1ebd7, kDeathFinishedEvent = 0x33b7c4b7;  // enm_aud_shared's: the body hitting the ground, the death's end
constexpr int kMaxReplays = 4;
constexpr int kReplayAfterFrames = 2;  // [ours] frames a ped's clip may be reported not playing before it is started again
constexpr int kPartialLayer = 3;  // React_Webbed_Partial's layer in the hunter's animset
constexpr uint32_t kSyncJoint = 0xbc899af4;  // crc32_name("sync"): 0x369cad0's joint (table 0xa34db58) for guests 0, 1

Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
void SetPos(Mat4& m, const Vec3& p) { m.r[3] = {p.x, p.y, p.z, 1.0f}; }
Mat4 At0() {
    Mat4 m{};
    m.r[0] = {1.0f, 0.0f, 0.0f, 0.0f};
    m.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
    m.r[2] = {0.0f, 0.0f, 1.0f, 0.0f};
    m.r[3] = {0.0f, 0.0f, 0.0f, 1.0f};
    return m;
}
// The matrix with its rotation reduced to a yaw about +Y (the bot's root stays upright; its pose leans in the clip).
Mat4 Upright(const Mat4& m) {
    Vec3 f{m.r[2].x, 0.0f, m.r[2].z};
    const float l = std::sqrt(f.x * f.x + f.z * f.z);
    f = l > 1e-5f ? Vec3{f.x / l, 0.0f, f.z / l} : Vec3{0.0f, 0.0f, 1.0f};
    Mat4 o{};
    o.r[0] = {f.z, 0.0f, -f.x, 0.0f};
    o.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
    o.r[2] = {f.x, 0.0f, f.z, 0.0f};
    o.r[3] = m.r[3];
    return o;
}

}  // namespace

// ---- EnemyAnim / BotGraph -------------------------------------------------------------------------------------

EnemyAnim::EnemyAnim(const std::string& dir, const std::string& msm2Dir)
    : data(ag::Data::Load(dir + "/hunter.tsag")),
      archives(msm2Dir),
      rig(archives.Extract(ag::HeroModel("hunter")), msm2::assets::AssetId(ag::HeroModel("hunter"))),
      clips(archives, ag::Animsets(archives, "hunter"), rig),
      baked(dir + "/hunter_clips.tsv"),
      orientationJoint(msm2::assets::NameHash(msm2::status::LoadEnemyWebConfig(archives, ag::HeroActor("hunter")).orientationJoint)) {
    // BotStateDeathAnimGame's OnEnter reads the bot's BotConfigDeath.DeathReactionMods (msm2::bot::DeathAnimEnter). No config of the install authors any
    // (the hunter's configs/baseoddeathconfig has CorpseCleanup and DeleteOnDeath only), and an entry's class defaults are not read: an install whose
    // hunter has them is refused instead of played without them.
    const msm2::assets::ConfigNode bot = msm2::assets::ActorComponent(archives, ag::HeroActor("hunter"), "ThugBot");
    const msm2::assets::ConfigNode* base = bot.find("BotBaseData");
    const msm2::assets::ConfigNode* path = base ? base->find("DeathConfig") : nullptr;
    if (path && !path->text.empty()) {
        const auto config = msm2::assets::LoadConfig(archives, path->text);
        const msm2::assets::ConfigNode* mods = config.content.find("DeathReactionMods");
        if (mods && !mods->items.empty()) throw std::runtime_error("enemy: the hunter's death config has DeathReactionMods, which are not hosted");
    }
}

BotGraph::BotGraph(EnemyAnim& a, std::shared_ptr<ag::VariantHistory> history)
    : a_(a), g_(a.data, history ? history : a.history) {
    g_.BindEvents(a.clips, a.rig, scratch_);
}

void BotGraph::request(uint32_t cls, float blend, float startTime) {
    g_.SetTime(clock_);
    g_.Request(cls, blend);
    if (startTime > 0.0f) g_.SetLayerTime(0, startTime);
}

void BotGraph::advance(float dt) {
    msm2::pose::Commands cmds(0x4000, 0x32, 0);
    const ag::Graph::Emit emit{cmds, a_.clips, nullptr, nullptr};
    clock_ += double(dt);
    g_.SetTime(clock_);
    g_.Advance(dt, &emit);
    advanced_.clear();
    for (const ag::Instance* in : g_.Layer(0)) advanced_.push_back(in->handle);
    advancedPartials_.clear();
    for (const ag::Instance* in : g_.Layer(kPartialLayer)) advancedPartials_.push_back(in->handle);
    cmds.Finish();
    const auto roots = msm2::pose::FrameRoots(cmds);
    frameRoot_ = roots.frame;
    fromStart_ = roots.fromStart;
    nativeEvents_ = cmds.Nodes() ? msm2::pose::Events(cmds, a_.rig, eventScratch_) : std::vector<msm2::pose::CommandEvent>{};
    g_.SetFrameEvents(nativeEvents_);
}

Mat4 BotGraph::sync(const ag::Instance& in, float t) const { return joint(in, t, kSyncJoint); }

Mat4 BotGraph::joint(const ag::Instance& in, float t, uint32_t name) const { return pose(in, t).Joint(name); }

msm2::pose::Pose BotGraph::pose(const ag::Instance& in, float t) const { return g_.InstancePose(in, t, a_.clips, a_.rig, nullptr); }

void BotGraph::setPhase(float phase) {
    if (g_.Current(0)) g_.SetLayerTime(0, phase * g_.LayerDuration(0));
}

ag::Graph::RootPose BotGraph::rootMotion(const ag::Instance& in, float t0, float t1) const {
    return g_.RootMotion(in, t0, t1, a_.clips);
}

float BotGraph::eventTime(const ag::Instance& in, uint32_t type) const {
    const auto e = g_.FirstEvent(in, type);
    return e ? e->time : -1.0f;
}

bool BotGraph::hasShown() const {
    for (const ag::Instance* i : g_.Layer(0))
        if (std::find(advanced_.begin(), advanced_.end(), i->handle) != advanced_.end() && i->weight > 0 && !(i->flags & 0x80000000u)) return true;
    return false;
}

std::vector<ClipPlay> BotGraph::partials() const {
    std::vector<ClipPlay> out;
    for (const ag::Instance* in : g_.Layer(kPartialLayer)) {
        if (std::find(advancedPartials_.begin(), advancedPartials_.end(), in->handle) == advancedPartials_.end()) continue;
        const bool blending = in->flags & (ag::kBlendIn | ag::kBlendOut | ag::kWeightHeld);
        if (!a_.baked.all().count(in->cls->hash()) || (blending && !(in->weight > 0.0f))) continue;
        ClipPlay c = a_.baked.play(g_, *in);
        c.weight = blending ? in->weight : 1.0f;
        out.push_back(std::move(c));
    }
    return out;
}

ClipPlay BotGraph::shown() const {
    const ag::Instance* in = nullptr;
    for (const ag::Instance* i : g_.Layer(0))
        if (std::find(advanced_.begin(), advanced_.end(), i->handle) != advanced_.end() && i->weight > 0 &&
            !(i->flags & 0x80000000u))
            in = i;
    if (!in) throw std::logic_error("enemy: no layer-0 instance clocked by the last advance");
    return a_.baked.play(g_, *in);
}

// ---- the bot ---------------------------------------------------------------------------------------------------

// A hit bot: the react graph (msm2/bot_react.h) picks its reactions; the synced reaction follows the hero's synced
// attack (the move's guest class on the guest anchor), its follow-up (the graph's full body pick) starts at the hero
// clip's release. A knock up is MSM2's BotStateKnockUp (msm2/bot_react.h, ported: Bot::KnockUp). STAND-IN (enemy.h): the
// other follow-up states are host motions with their node's values, not MSM2's BotState* code (BotStateHitReactGame, BotStateWallFlop and
// BotStateKnockUp are the ported states: Bot::hitReact, wallFlop, knockUp); a fly back and the fall after a knock up are GTA's ragdoll (Phase).
struct HostEnemies::Bot {
    // The exchange boundary (the user's design): MSM2 drives the ped inside a combat exchange (synced reactions,
    // staggers, launches, air juggles); GTA's physics (euphoria ragdoll) takes it at the end of one: Ragdoll on a
    // knockdown (a knock up's fall) or a final blow (a fly back), and on death; Done hands a ped back to GTA's AI
    // standing (an exchange that ends without a knockdown).
    // Managed: the guest of a synced move of the hero's manager (syncBegin .. syncEnd): its transform is the manager's.
    // Carried: on the hero's web (carryBegin .. carryThrow): its transform is the web throw's (carryPlace).
    // Tense: BotStatePlayAnim's StandToTense, the turn an unaware bot makes to a web shot's shooter (webTense): the clip's root motion turns it, then GTA's AI has it again.
    enum class Phase { Waiting, Synced, KnockUp, HitReact, Done, Ragdoll, Managed, Carried, Tense };
    int ped;
    BotGraph graph;
    std::unique_ptr<ClipSink> sink;
    Mat4 world{};
    Phase phase = Phase::Waiting;
    msm2::melee::DamagePacket packet{};
    const uint8_t* move = nullptr;  // the packet's move (moveStart)
    // The synced reaction: the guest class, the anchor its join set (the bot's "sync" joint in the world at the join),
    // the hero clip's release time, the synced reaction's node (its OnRelease / OnDone pick the follow-up).
    uint32_t guestClass = 0;
    bool joined = false;
    Mat4 anchor{};
    float release = -1.0f;
    const msm2::wam::GraphNode* synced = nullptr;  // the synced reaction's node
    // The current reaction's name (the react context's +0x2cc: its node's Name crc, 0x4cb4a0), 0 when not reacting.
    uint32_t reactName = 0;
    // KnockUp: BotStateKnockUp's image (msm2/bot_react.h, ported) and the images of what it writes to and reads from (KnockUpState lists the host's
    // answers): the mover (its flag words; its clock and height each frame), the BotStateKnockUpCommunicator, the WAMTarget (+0x10c: the current
    // state's bits, the state's entry sets bit 3: BotTargetFlags). clock: the mover's +0x6dc, seconds on the ground (above 0) or in the air (below).
    struct KnockUp {
        uint8_t st[msm2::bot::kKnockUpStateSize] = {};
        uint8_t mover[0x780] = {}, comm[0x90] = {}, target[0x110] = {};
        float clock = 0.0f;
    };
    std::unique_ptr<KnockUp> knockUp;
    // HitReact: BotStateHitReactGame's image (msm2/bot_react.h, ported: Bot::HitReact) and the images it writes to and reads from (HitReactState lists the
    // host's answers): the mover (its flag words), the mover manager (+0xd98 .. +0xdac, the feet's lift), the WAMTarget (+0x10c bit 6: BotTargetFlags).
    struct HitReact {
        uint8_t st[msm2::bot::kHitReactStateSize] = {};
        uint8_t mover[0x780] = {}, manager[0xe00] = {}, target[0x110] = {};
    };
    std::unique_ptr<HitReact> hitReact;
    // WallFlop: BotStateWallFlop's image and the images behind its pointers (WallFlopState lists the host's answers).
    struct WallFlop {
        uint8_t st[msm2::bot::kWallFlopStateSize] = {};
        alignas(16) uint8_t actor[0x100] = {}, xf[0x90] = {}, cache[0x140] = {}, anim[0x600] = {}, manager[0xe00] = {}, mover[0x780] = {};
        alignas(16) uint8_t hitReact[0x360] = {}, slot[0x2f0] = {}, target[0x120] = {}, physics[0x40] = {}, contact[0x80] = {}, identity[0x40] = {}, tagObject[0x40] = {};
        uint32_t handles[4] = {};
        Vec3 normal{};  // the wall's horizontal normal (the contact sensor looks the other way)
    };
    std::unique_ptr<WallFlop> wallFlop;
    // A BotStateKnockUpCommunicator the hero's state added to a bot that is in no knock up (0x28a42c0 at his call sites, knockUpHero): the bot's next
    // knock up finds it (KnockUpState::AddCommunicator). Empty: none.
    std::vector<uint8_t> heroComm;
    Vec3 vel{};  // m/s, the bot's motion (GTA's ragdoll starts with it)
    bool airborne = false;
    // The clip shown on the ped.
    uint32_t shownHandle = 0, shownVariant = 0;
    uint32_t shownPartial = 0, shownPartialVariant = 0;  // the layer-3 partial lying over the clip (its instance handle and baked variant; 0: none)
    float overlayWeight = 0.0f;                           // its weight on the arms' priorities
    std::string overlayClip;                              // its clip, with the weight the log's clip column carries ("+<clip>@<weight>")
    int replays = 0;     // clips started again for this bot (kMaxReplays)
    int lostFrames = 0;  // frames in a row the engine reported the ped's clip not playing (replayClip)
    float sentPhase = -1.0f;  // the phase the last frame sent the ped's clip (the log's column next to GTA's own time of it)
    bool taken = false;
    bool pending = false;  // a move hit it and has not joined it yet
    // HitReact: the reaction's clips (class, seconds held: < 0 until the clip ends), the playing one and its time;
    // whether the reaction ends in GTA's ragdoll.
    struct Clip {
        uint32_t cls;
        float hold;
    };
    std::vector<Clip> clips;
    size_t clipIdx = 0;
    float clipT = 0.0f;
    bool endRagdoll = false;
    float tenseWarp = 1.0f;  // Tense: the factor on the clip's turn (webTense)
    bool pinned = false;  // stuck to a wall: the wall state has the body and its clips, and the reaction does not end
    bool flung = false;   // a fly back that continues the synced clip: the clip's root motion is the flight (startReaction)
    // BehaviorBotReactGraph's image for the fly back's executor (flyBack): it keeps the last fly back's damage hash (+0x3d0) and its repeat count (+0x3cc).
    uint8_t behavior[0x4c0] = {};
    // The death animation (deathAnim): BotStateDeathAnimGame's image and BotStateDeathAnimLocal's two values (msm2/bot_react.h, ported), the mover image the
    // state writes its flags to (no host reader), the class it plays; ragdollDue: the local state's gate passed after the last advance (the ragdoll takes
    // the bot a frame later).
    struct Death {
        uint8_t st[msm2::bot::kDeathStateSize] = {};
        uint8_t mover[0x780] = {};
        msm2::bot::DeathLocal local;
        uint32_t cls = 0;
    };
    std::unique_ptr<Death> death;
    bool ragdollDue = false;
    // Its share of the hero's hit pause was not there at the join (the impact's answer comes after it: an offline rig's order, a fire that waits for its gate):
    // asked again at the next frame's start. awaitShare holds the bot until then (a death animation), shareRetry does not (a synced guest).
    bool awaitShare = false, shareRetry = false;
    std::unique_ptr<HostWallStuck> wall;  // BotStateWallStuck (wallstuck.h), from webWall
    std::unique_ptr<GraphActor> actor;  // Managed / driven: the bot as the manager's participant
    // The melee move's preview (syncPreview): a private graph playing the guest class and its actor, until the bot's synced reaction joins the move.
    std::unique_ptr<BotGraph> preview;
    std::unique_ptr<GraphActor> previewActor;
    MeleeGuests::SyncJoin managerJoin;  // the move's manager: its Join, the class request it is given, its Start of this guest (called at the synced reaction's start)
    std::vector<uint32_t> heldSounds;  // clip SoundEvents (Wwise ids) that wait for the bot's next step (frame's posts)
    bool driven = false;  // Synced: the manager's placed transform is the bot's world (syncPlace), not the anchor formula
    Mat4 placedBefore{};  // the world before the manager's last syncPlace (the frame of the release gives that placement back)
    bool rooted = false;  // Synced after the manager let a driven guest go with no follow-up: the reaction's clip moves the bot by its own root motion from where it is
    bool rateBack = false;  // the manager let the guest go with the rate its CopyRates gave the clip: the bot takes it back to 1 (BotStateSyncedHitReact vf12)
    // Carried: where the web holds the bot (its pelvis; carryPlace), the hero's clip phase, and whether the bot plays its own class of the hero's clip (then at that phase).
    Mat4 hold{};
    float heroPhase = 0.0f;
    bool matched = false;
    // OURS (bodyclear.h): the hero's body as the air throw sent it this frame, the push that keeps the bot's body clear of it, and the bot's body as shown.
    Body heroBody{}, shown{};
    Vec3 push{};
    bool fight = false;  // an attack response: GTA's AI takes the ped back fighting the hero
    // The ped's HitPause (docs/re/hit-pause.md): the share its synced reaction asked the hero's pause for, applied (queuedShare) at the next frame's start when the hero's
    // own is, and counting down on the real frame time. While it runs the ped's clips and motion hold.
    msm2::hitpause::Component pause;
    float queuedShare = 0.0f;

    Bot(int p, EnemyAnim& a) : ped(p), graph(a) {}
};

namespace {
const float kNoShake[3] = {0.0f, 0.0f, 0.0f};
constexpr size_t kAttachedOnThrowAway = 0xa8;  // BotReactAttachedToWebNodeDef's OnThrowAway plug (data/re/reflect.tsv), its id at +8 as the synced node's plugs
constexpr uint32_t kPelvisJoint = msm2::wam::Crc32Name("pelvis");  // where the hero's web holds a carried bot (carryPlace)
static_assert(msm2::wam::Crc32Name("sync") == kSyncJoint);
constexpr float kStandingPelvis = 0.95f;  // its height in the hunter's standing poses: a carried ped without a class to play is held there
// The actor side of the ped's HitPause 0x342a450 is not hosted: the countdown and the remaining time are what the host reads.
struct PedPauseEnv final : msm2::hitpause::Env {
    bool Disabled() override { return false; }
    bool ApplyNow() override { return true; }
    void ActorActivate() override {}
    void ActorDeactivate() override {}
    bool ActorActive() override { return true; }
    void FlagAnimController() override {}
    bool Shake(const float[3]) override { return false; }
    void ResetShake() override {}
    void Destroy() override {}
    void PostUpdate() override {}
};
PedPauseEnv pauseEnv_;
// StandToTense's clip group (the hunter's tsag: 0x4548da6 kDirection x kGripStyle, five entries: c000 / r090 / r180 / l090 / l180 of the unarmed thug) is picked by the
// graph's tags; a bot that leaves the state for another gives them back, the next class picks by its own.
constexpr uint32_t kTagDirection = 0x4548da6, kTagGripStyle = 0x2b3256bf, kGripStyleNeutral = 0x56cd1468;
constexpr uint32_t kDirectionNorth = 0x3444af63, kDirectionEast = 0xeef2044b, kDirectionWest = 0x13eb3383, kDirectionSouthEast = 0x609b31a4, kDirectionSouthWest = 0x9d82066c;
void EndTense(HostEnemies::Bot& b) {
    if (b.phase != HostEnemies::Bot::Phase::Tense) return;
    b.graph.graph().SetTag(kTagDirection, 0);
    b.graph.graph().SetTag(kTagGripStyle, 0);
}
std::vector<uint8_t> ReadFile(const std::string& p) {
    std::FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) throw std::runtime_error("enemy: cannot read " + p);
    std::vector<uint8_t> v;
    uint8_t buf[1 << 16];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) v.insert(v.end(), buf, buf + n);
    std::fclose(f);
    return v;
}
constexpr uint64_t kHunterReactGraph = 0x8354eb3574d2f8fcull;  // Enm_kraven_melee_reacts.botreact.nodegraph
}  // namespace

HostEnemies::HostEnemies(const std::string& dir, const std::string& msm2Dir, const std::string& reactGraph)
    : anim_(dir, msm2Dir), reactData_(ReadFile(reactGraph), kHunterReactGraph), react_(reactData_) {}
HostEnemies::~HostEnemies() = default;

void HostEnemies::forget() {
    bots_.clear();
    previews_.clear();
    webPatches_.clear();
    hero_ = {};
}

namespace {
uint32_t ClassHash(const ag::Data& d, const char* name) {
    const uint32_t h = msm2::wam::Crc32Name(name);
    if (!d.classes.count(h)) throw std::runtime_error(std::string("enemy: hunter.tsag has no class ") + name);
    return h;
}
}  // namespace


// ---- the react graph's inputs ------------------------------------------------------------------------------------

namespace {
template <class T> T DefGet(const uint8_t* def, size_t off) {
    T v;
    std::memcpy(&v, def + off, sizeof v);
    return v;
}
// A def string ({u64 chars, u32 length, u32 crc}) as text.
std::string DefString(const uint8_t* def, size_t off) {
    const char* p = DefGet<const char*>(def, off);
    return p ? std::string(p, DefGet<uint32_t>(def, off + 8)) : std::string();
}
// A react node's Name crc (BotReactGraphBaseNode +0x28 Name: its crc word +0x34, the context's +0x2cc).
uint32_t NodeName(const msm2::wam::GraphNode& n) { return DefGet<uint32_t>(n.def, 0x34); }
constexpr uint32_t kCustomSpecialReact = msm2::wam::Crc32Name("CustomDamageSpecialReact");
}  // namespace

// The handlers' world for a run on bot b: its packet (custom data, the special react), the packet's move; the game
// clock; guestWaiting: the DamageImpact run's guest test (the hero's manager holds the bot, not started), false for
// DamageIncoming (no manager yet).
struct HostEnemies::ReactWorldOf final : msm2::bot::ReactWorld {
    const Bot& b;
    double now;
    bool waiting;
    ReactWorldOf(const Bot& bot, double clock, bool guestWaiting) : b(bot), now(clock), waiting(guestWaiting) {}
    const uint8_t* PacketMove(const msm2::bot::ReactContext&) override { return b.move; }
    const uint8_t* Move(uint32_t handle) override {
        if (handle) throw std::logic_error("enemy: the react context holds no move handles");
        return nullptr;
    }
    int32_t SpecialReact(const msm2::bot::ReactContext&) override {  // 0xbe08d0: the entry's value ({1, value}: enum 0xe1b3ed6c), 0 without the entry
        const msm2::melee::DamageCustom* c = b.packet.Find(kCustomSpecialReact);
        return c && c->data.size() >= 2 && c->data[0] ? c->data[1] : 0;
    }
    bool CustomData(const msm2::bot::ReactContext&, uint32_t hash) override { return b.packet.Find(hash) != nullptr; }
    bool HeroHasItem(int64_t) override { return false; }  // Trevor has none of the MSM2 hero's skills
    bool GuestWaiting(const msm2::bot::ReactContext&) override { return waiting; }
    void ResetHitCount(const msm2::bot::ReactContext&) override {}  // the bots keep no WAM hit history (+0x350 empty)
    float Now() override { return float(now); }
};

// STAND-IN (enemy.h): MSM2 fills the context from the bot's components (AI awareness, WAMTarget, mover, combo,
// stagger meters, hit history); the host has the GTA ped and the bot below. Filled: the packet words, awareness (the
// peds the hero fights are aware: +0x2c0 bit 2), hit reacting (bit 4), the current reaction's name, the hero's WAM
// state, the height off the ground, the WAMTarget flags and pose (0x4ca7f0), the run flags (+0x8d4: bit 0 / 1 as the
// recorded hunters', bit 2 the impact run). Left 0: movement / move phase, combo names and tags, angles, the hit and
// special histories, the meters.
// The WAMTarget's word of the CURRENT STATE's bits (+0x10c; docs/re/enemy-react.md "The WAMTarget's knocked up bit"): a state's OnEnter sets its
// bits and the bot's state change (0x3282dc0 -> the bot's vf49 0x3e6d50 -> 0xfddfa0) writes the word 0 before the next state's OnEnter. So the
// word is a function of the state the bot is in, and here of Bot::phase, in this one function: a change of the phase away from a state drops its
// bits. KnockUp: what BotStateKnockUp's ported OnEnter wrote to the WAMTarget's image (0xfdd410(target, 8): bit 3, "knocked up"; on from the
// state's entry through its last frame). Synced, HitReact: 0x40 (BotStateSyncedHitReact's OnEnter 0x888b1f; in the air too: MSM2 has 0x40 alone in
// the synced reaction of an air hit, dev/jumptoair-1 5944 .. 5947). "In the air" is the lasting word's 0x800 (PedTargetFlags).
uint32_t HostEnemies::BotTargetFlags(const Bot& b) {
    // Bit 3 (launched) only in the knock up: BotStateKnockUp's OnEnter sets it (0xfdd410 at 0x84878f) and the bot's state change clears the word (0xfddfa0); a synced
    // reaction in the air has 0x40 as on the ground (dev/jumptoair-1: +0x10c 0x40 at 5945 .. 5947 and 5971 .. 5981 between the knock ups' 8).
    if (b.phase == Bot::Phase::KnockUp) return b.knockUp ? DefGet<uint32_t>(b.knockUp->target, 0x10c) : 0u;
    if (b.phase == Bot::Phase::Synced || b.phase == Bot::Phase::HitReact) return 0x40;
    return 0;
}

// The ground below the bot's feet (the host's ray, 50 m down): its distance, false without one.
bool HostEnemies::groundBelow(const Bot& b, float* height) const {
    const Vec3 p = Pos(b.world);
    RayHit hit{};
    if (!world_->ray({p.x, p.y + 0.05f, p.z}, {p.x, p.y - 50.0f, p.z}, hit)) return false;
    *height = p.y - hit.pos.y;
    return true;
}

// The mover's height above the ground (+0x6e0) below the bot's feet: 0 for a bot that is not airborne.
float HostEnemies::heightOff(const Bot& b) const {
    if (!b.airborne) return 0.0f;
    float height;
    if (!groundBelow(b, &height)) throw std::runtime_error("enemy: no ground below an airborne bot");
    return height;
}

void BotMoverGround(uint8_t* mover, bool airborne, float height) {
    const float clock = airborne ? -1.0f / 60.0f : 1.0f;
    std::memcpy(mover + 0x6dc, &clock, 4), std::memcpy(mover + 0x6e0, &height, 4), std::memcpy(mover + 0x440, &height, 4);
}

void HostEnemies::context(msm2::bot::ReactContext& c, const Bot& b, const EnemyHero& hero, bool impact) const {
    using C = msm2::bot::ReactContext;
    std::memset(c.b, 0, sizeof c.b);
    c.at<uint32_t>(C::kBot) = uint32_t(b.ped);
    c.at<uint32_t>(C::kDamager) = b.packet.damager;
    c.at<int32_t>(C::kKnockback) = b.packet.knockback;
    c.at<uint32_t>(C::kDamageHash) = b.packet.damageHash;
    const bool reacting = b.phase != Bot::Phase::Waiting && b.phase != Bot::Phase::Done;
    c.at<uint32_t>(C::kFlags2c0) = 4u | (reacting ? 0x10u : 0u);
    c.at<uint32_t>(C::kReactName) = b.reactName;
    c.at<uint32_t>(C::kDamagerState) = hero.wamFlags;
    const float height = heightOff(b);
    c.at<float>(C::kHeight) = height;
    WorldPed wp;
    wp.inAir = b.airborne;
    wp.heightAbove = height;
    wp.botFlags = BotTargetFlags(b);
    const uint32_t tf = PedTargetFlags(wp);
    c.at<uint32_t>(C::kTargetFlags) = tf;
    // 0x4ca7f0: 3 in the air, 2 down, else 1 when the damager is more than acos(0.1305) behind the bot's facing, 0.
    int32_t pose;
    if (tf & 0x888) pose = 3;
    else if (tf & 4) pose = 2;
    else {
        Vec3 d = Pos(hero.world) - Pos(b.world);
        const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        d = l > 0.0f ? d * (1.0f / l) : d;
        const float facing = b.world.r[2].x * d.x + b.world.r[2].y * d.y + b.world.r[2].z * d.z;
        pose = -facing > std::cos(1.43989f) ? 1 : 0;
    }
    c.at<int32_t>(C::kPose) = pose;
    c.b[C::kFlags8d4] = uint8_t(3u | (impact ? 4u : 0u));
}

// BotStateKnockUp (msm2::bot::KnockUpEnter and KnockUpUpdate with the plan, the phase, the motion, the rate and the communicator's point: oracle-checked,
// docs/re/enemy-react.md "Round twenty-four") on the host's bot. What the state asks of the game is answered here; an answer that is not MSM2's is [ours].
//  - The anim graph: the bot's (the class request with the params' blend, the playing instance, a clip's events, its time and end, its root travel
//    between two times, the frame's root block, the rate, the graph tag kHitDirection, the loop class at the descent with its drawn place).
//  - The bot's place and forward: its world matrix, scale 1. The hit pause: the bot's own component and its share of the hero's (0xaf6010).
//  - The WAMTarget: an image the entry ORs bit 3 into (BotTargetFlags reads it). The game clock: the host's.
//  - The communicator (0xae3caf0, found or added at the entry): an image of the knock up; the hero's hosted states write its state (+0x4c) and time
//    (+0x58) through the ported setters (knockUpHero: 0x848f50 from HeroStateJumpToAirTarget's message with the time he still needs, 0x848f20 from
//    HeroStateMeleeAir's processor OnEnter, 0x848ef0 from their exits), and the state's phase 1 (the rise planned again while he needs longer) and the
//    pull to his height read them. Its life is OnExit 0x848ff0's (read, not ported): removed with the state (kept only for a next knock up whose
//    damage hash is the component's +0x7c, which neither the bot nor these hero states write: 0); one the hero added to a bot in no knock up
//    (Bot::heroComm) is found by the next entry. [ours]: the hero's handle (+0x48) is 1; the hero's writes of a frame come before the bot's Update of
//    that frame (the host's order; MSM2's order of the two is not read).
//  - [ours] the mover: Move (vf21) adds the step to the bot's place, a step that passes the ground under the bot ends on it (the host's ray), and
//    turns the bot to the facing (upright); its clock (+0x6dc) counts the frames the ray finds the ground within 1 cm of the feet (above 0) or not
//    (below 0); its height (+0x440, +0x6e0) is that ray's, before the frame's step; its velocity (vf16) is the step just asked over the frame time;
//    it touches nothing and stands on nothing (+0x40c, +0x400, the carrier: no impact in the air, no landing message).
//  - [ours] 0x32cf230, the facing from the clip: against the travel's direction on the ground plane (the state's own fallback without an instance;
//    the takes' entries have exactly that: dev/enemyreact-2 3752, 3809).
//  - [ours] 0x849190, the state's impact (not ported): GTA's ragdoll takes the bot (frame()'s KnockUp phase), as at the state's own end.
//  - [ours] the setting 0x2daf300(0x9f97420, 0xb) is 1: the descent's step is the whole frame's (the takes': every frame).
//  - The AirCombatMotion (flag 0x40, the air combo hits': 0xfaa950's height step) is the hero's copy on the bot (AirCombatHost, updated in the bot's frame).
//  - [ours] none of: an AirLauncherDamageModifier, a FloatInAirReactMarker, a CeilingCushioner, an ActorApplyShader, a HitReactGame component to tell the
//    damager, an object the mover stands on.
//  - [ours] the class a node asks for at the descent (PopUp_Flail, React_Flail: seven of the hunter's node kinds) is requested only when the ped's
//    bake has it; today's bake (hunter_clips.tsv) has neither, so the knock up's clip plays on through the descent.
//  - Not hosted (no-ops): BotStateBase's entry and vf19, the mover's vf46 and limits, 0xa27300, 0x351f9a0, 0xf6cc40, 0x3520520 / 0x351fd90, the
//    messages. A node with flag 0x10 or 0x20 (the damager's time 0xae1dd0): the hunter's graph has none, and the answer throws.
struct HostEnemies::KnockUpState final : msm2::bot::KnockUpEnv {
    HostEnemies& o;
    Bot& b;
    const EnemyHero& hero;
    Bot::KnockUp& k;
    uint8_t inst[0x410] = {}, xf[0x80] = {}, root[0x78] = {};
    uint32_t instHandle = 0;
    Vec3 stepVel{};       // the step last handed to Move over its frame time
    bool impact = false;  // 0x849190 was called
    KnockUpState(HostEnemies& host, Bot& bot, const EnemyHero& h) : o(host), b(bot), hero(h), k(*bot.knockUp) {
        const msm2::pose::Root r = b.graph.frameRoot();
        std::memcpy(root + 4, &r.q, 16), std::memcpy(root + 0x14, &r.t, 12);
    }
    // The mover's answers of this frame, before the state's Update.
    void frame(float dt) {
        float height = 50.0f;
        o.groundBelow(b, &height);
        k.clock = height > 0.01f ? (k.clock < 0.0f ? k.clock - dt : -dt) : (k.clock > 0.0f ? k.clock + dt : dt);
        std::memcpy(k.mover + 0x6dc, &k.clock, 4), std::memcpy(k.mover + 0x6e0, &height, 4), std::memcpy(k.mover + 0x440, &height, 4);
    }
    // The place the phase drew for a looping instance (written to the image Instance gave) goes to the graph.
    void flush() {
        if (instHandle && (inst[8] & 1)) b.graph.graph().SetInstancePhase(instHandle, DefGet<uint16_t>(inst, 0x3fc), DefGet<float>(inst, 0x3f4));
        instHandle = 0;
    }
    const ag::Instance* current() const { return b.graph.current(); }
    void Note(uint32_t what, uint32_t) override {
        if (what == kBaseEnter) std::memcpy(k.st + msm2::bot::kKuStart, &o.now_, 8);
    }
    float Clock(uint8_t) override { return float(o.now_); }
    void BotPosition(float out[3]) override { out[0] = b.world.r[3].x, out[1] = b.world.r[3].y, out[2] = b.world.r[3].z; }
    const uint8_t* Transform() override {
        std::memcpy(xf, &b.world, 0x40);
        const float one[3] = {1.0f, 1.0f, 1.0f};
        std::memcpy(xf + 0x70, one, sizeof one);
        return xf;
    }
    // The AirCombatMotion on the bot (air_combat_host.h): the hero's air hit copied his component to it (0xfaa600); the state holds its handle from the entry.
    uint32_t AirMotionHandle() override { return o.airCombat_ ? o.airCombat_->componentOf(b.ped) : 0; }
    uint8_t* AirMotion() override { return o.airCombat_ ? o.airCombat_->image(DefGet<uint32_t>(k.st, msm2::bot::kKuAir)) : nullptr; }
    const uint8_t* LauncherModifier() override { return nullptr; }
    uint8_t* AddCommunicator() override {
        if (!b.heroComm.empty()) std::memcpy(k.comm, b.heroComm.data(), sizeof k.comm), b.heroComm.clear();
        const uint32_t handle = 1;
        std::memcpy(k.comm + 0x1c, &handle, 4);
        return k.comm;
    }
    uint8_t* Communicator() override { return k.comm; }
    uint8_t* Target() override { return k.target; }
    void SetTag(uint32_t tag, uint32_t value) override { b.graph.graph().SetTag(tag, value); }
    int32_t Request(uint32_t cls, float blend) override {
        if (!o.anim_.data->classes.count(cls)) return 0;
        b.graph.request(cls, blend);
        b.graph.advance(0.0f);
        return int32_t(current()->handle);
    }
    float EventTime(uint32_t event) override { return current() ? b.graph.eventTime(*current(), event) : -1.0f; }
    void SetTime(float time) override { b.graph.graph().SetLayerTime(0, time); }
    int32_t Playing() override { return current() ? int32_t(current()->handle) : 0; }
    void PauseShare() override {
        if (hero.share) b.queuedShare = std::max(b.queuedShare, hero.share->take(b.ped));
    }
    uint8_t* Instance(int32_t handle) override {
        flush();
        for (const ag::Instance* in : b.graph.graph().Layer(0)) {
            if (handle <= 0 || in->handle != uint32_t(handle)) continue;
            std::memset(inst, 0, sizeof inst);
            std::memcpy(inst + 4, &in->flags, 4), std::memcpy(inst + 0x3f0, &in->prevPhase, 4), std::memcpy(inst + 0x3f4, &in->phase, 4);
            std::memcpy(inst + 0x3fc, &in->loops, 2), std::memcpy(inst + 0x400, &in->duration, 4);
            instHandle = in->handle;
            return inst;
        }
        return nullptr;
    }
    void ClipFacing(const float dir[3], const uint8_t*, float out[3]) override {
        const float l = std::sqrt(dir[0] * dir[0] + dir[2] * dir[2]);
        if (l > 1e-5f) out[0] = -dir[0] / l, out[1] = 0.0f, out[2] = -dir[2] / l;
        else out[0] = b.world.r[2].x, out[1] = b.world.r[2].y, out[2] = b.world.r[2].z;
    }
    bool Movable() override { return true; }
    bool HitReact() override { return false; }
    uint32_t DamagerId() override { return b.packet.damager; }
    uint8_t* Mover() override { return k.mover; }
    float AnimTime() override { return current() ? current()->Time() : 0.0f; }
    float AnimEnd() override { return current() ? current()->duration : 0.0f; }
    void RootBetween(float t0, float t1, float t[3]) override {
        const Vec3 v = current() ? b.graph.rootMotion(*current(), t0, t1).t : Vec3{};
        t[0] = v.x, t[1] = v.y, t[2] = v.z;
    }
    bool Shader() override { return false; }
    void ApplyShader(uint64_t, float, float) override {}
    bool MoverBase(uint32_t*) override { return false; }
    bool Machine() override { return true; }
    bool HitPaused() override { return msm2::hitpause::IsPaused(b.pause) || b.queuedShare > 0.0f || b.awaitShare; }
    void Paused(float) override {}
    float DamagerTime() override { throw std::logic_error("enemy: a knock up that asks the damager's time (node flags 0x10 / 0x20) is not hosted"); }
    int32_t RequestLoop(uint32_t cls) override {
        if (!o.anim_.data->classes.count(cls) || !o.anim_.baked.all().count(cls)) return 0;
        b.graph.request(cls, -1.0f);
        b.graph.advance(0.0f);
        return int32_t(current()->handle);
    }
    uint32_t Xorshift() override { return uint32_t(o.rng_()); }
    float Setting() override { return 1.0f; }
    bool Floating() override { return false; }
    bool AirMotionStep(float* dy) override { return o.airCombat_ && o.airCombat_->step(DefGet<uint32_t>(k.st, msm2::bot::kKuAir), dy); }
    const uint8_t* RootBlock() override { return root; }
    bool Damager() override { return true; }
    void DamagerPosition(float out[3]) override { out[0] = hero.world.r[3].x, out[1] = hero.world.r[3].y, out[2] = hero.world.r[3].z; }
    bool Cushion(float[3], float) override { return false; }
    float Speed() override { return 0.0f; }
    void Move(const float delta[3], const float facing[3], float dt, bool) override {
        const Vec3 from = Pos(b.world);
        Vec3 p = from + Vec3{delta[0], delta[1], delta[2]};
        RayHit hit{};
        if (delta[1] < 0.0f && o.world_->ray({from.x, from.y + 0.05f, from.z}, p, hit)) p.y = hit.pos.y;
        Mat4 m = b.world;
        m.r[2] = {facing[0], facing[1], facing[2], 0.0f};
        b.world = Upright(m);
        SetPos(b.world, p);
        if (dt > 0.0f) stepVel = Vec3{delta[0], delta[1], delta[2]} * (1.0f / dt);
    }
    const uint8_t* Other(uint32_t) override { return nullptr; }
    bool Carrier(uint32_t*) override { return false; }
    void MoverVelocity(float out[3]) override { out[0] = stepVel.x, out[1] = stepVel.y, out[2] = stepVel.z; }
    void Impact(const uint8_t*, const float[3], uint32_t) override { impact = true; }
    double Now() override { return o.now_; }
    void SetRate(float rate) override { b.graph.graph().SetRate(rate, 0); }
};

// BotStateHitReactGame (msm2/bot_react.h, ported and oracle-checked: tests/bot/hitreact_oracle.cpp) on the host's bot: the ground hit react of the generic react
// 0x4b5c70 and (with [ours] params) of the knockback node. What the state asks of the game is answered here; an answer that is not MSM2's is [ours].
//  - The anim graph: the bot's (the class request with the params' blend, the instance image the state reads its time, length and rate from and writes the rate
//    to, a clip's events, the clip's root travel between two times and whole, the frame's root block, the graph tags kHitDirection and the Distance variable).
//    The class's request answers the state's markers (HitReactRanges) from the baked clip's events. What vf26 does to the instance that plays first: nothing.
//  - The bot's place and forward: its world matrix, scale 1. The hit pause: the bot's own component, its share of the hero's (0xaf6010) asked for a bot a melee
//    move hit only (a web hit has none; [ours]); the game clock: the host's. The WAMTarget: an image the entry ORs bit 6 into (BotTargetFlags answers 0x40).
//  - [ours] the mover: Move (vf21) adds the step to the bot's place and turns it to the facing (upright), with no collision (the stand-in's); the mover
//    manager's lift of the feet (0x350d190) does nothing; the feet's +0xd98 is an image the shove writes.
//  - [ours] the facing's turns 0x32cf790 (flag bits 8, 9: not set by 0x4b5c70) turn the bot to / from the direction at once; 0x32cf730 (the tag's turn, flag bit 0)
//    does nothing (the stand-in's: the clip variants of kHitDirection carry the direction); 0x28c8f30 and 0x32d6d60 (flag bit 12) do nothing.
//  - [ours] no AnimArcFollower (flag bit 11), no abort event (AbortOn), no speed (0x3520520), no push (vf29), no hit react component messages.
//  - [ours] the breakout object ([cache +0xd8] +0x48 vf0): the clip is at its ReactBreakoutAvailableEvent (the state's +0xdc, -1 without one: the clip goes to its
//    AllowEarlyTransitionEvent or its end). The takes' exits at 2.32 s of a 2.667 s clip without the event are not explained by it (dev/enemyreact-5 6658).
//  - The state's end (HitReactOver): the ped goes back to GTA's AI standing (Phase::Done).
struct HostEnemies::HitReactState final : msm2::bot::HitReactEnv {
    HostEnemies& o;
    Bot& b;
    const EnemyHero& hero;
    Bot::HitReact& h;
    const uint8_t* params = nullptr;  // the entry's (the direction block's tags)
    uint8_t inst[0x410] = {}, xf[0x80] = {}, root[0x78] = {};
    uint32_t instHandle = 0, cls = 0;  // the instance image's handle; the class the last request started
    HitReactState(HostEnemies& host, Bot& bot, const EnemyHero& hr) : o(host), b(bot), hero(hr), h(*bot.hitReact) {
        const msm2::pose::Root r = b.graph.frameRoot();
        std::memcpy(root + 4, &r.q, 16), std::memcpy(root + 0x14, &r.t, 12);
    }
    // The rate the state wrote to the instance image goes to the graph (+8 bit 0, +0x404), before the image is made again and at the end of each call.
    void flush() {
        if (instHandle && (inst[8] & 1)) b.graph.graph().SetInstanceRate(instHandle, DefGet<float>(inst, 0x404));
        instHandle = 0;
    }
    const ag::Instance* current() const { return b.graph.current(); }
    void Note(uint32_t what, uint32_t) override {
        if (what == kBaseEnter) std::memcpy(h.st + msm2::bot::kHrStart, &o.now_, 8);
        if (what == kDirTags && params) {
            const float dir[3] = {DefGet<float>(params, msm2::bot::kHpDir), 0.0f, DefGet<float>(params, msm2::bot::kHpDir + 8)};
            const float facing[3] = {b.world.r[2].x, b.world.r[2].y, b.world.r[2].z};
            const uint8_t flags = params[msm2::bot::kHpDirFlags];
            b.graph.graph().SetTag(msm2::bot::kTagHitDirection, msm2::bot::HitDirection(dir, facing, (flags & 1) != 0, (flags & 2) != 0, false));
        }
    }
    uint32_t DamagerId(uint64_t) override { return b.packet.damager; }
    uint8_t* Target() override { return h.target; }
    void AbortOn(uint32_t) override {}
    float Speed() override { return 0.0f; }
    bool Anim() override { return true; }
    bool Movable() override { return true; }
    void SetFloat(uint32_t tag, float v) override { b.graph.graph().SetVar(tag, v); }
    uint32_t Tag(uint32_t tag) override { return b.graph.graph().Tag(tag); }
    uint8_t* Instance(int32_t handle) override {
        flush();
        for (const ag::Instance* in : b.graph.graph().Layer(0)) {
            if (handle <= 0 || in->handle != uint32_t(handle)) continue;
            std::memset(inst, 0, sizeof inst);
            std::memcpy(inst + 0x3f4, &in->phase, 4), std::memcpy(inst + 0x400, &in->duration, 4), std::memcpy(inst + 0x404, &in->rate, 4);
            instHandle = in->handle;
            return inst;
        }
        return nullptr;
    }
    void Turn(const float dir[3], const uint8_t*) override {
        const float l = std::sqrt(dir[0] * dir[0] + dir[2] * dir[2]);
        if (!(l > 1e-5f)) return;
        Mat4 m = b.world;
        m.r[2] = {dir[0] / l, 0.0f, dir[2] / l, 0.0f};
        b.world = Upright(m);
    }
    void TurnByTag(const float[3], uint32_t) override {}
    void StartAt(const uint8_t*, float t) override { b.graph.graph().SetLayerTime(0, t); }
    float EventOf(const uint8_t*, uint32_t event) override { return current() ? b.graph.eventTime(*current(), event) : -1.0f; }
    float Marker(const uint8_t* instance, uint32_t event) override { return EventOf(instance, event); }
    void RootBetween(const uint8_t*, float t0, float t1, float t[3]) override {
        const Vec3 v = current() ? b.graph.rootMotion(*current(), t0, t1).t : Vec3{};
        t[0] = v.x, t[1] = v.y, t[2] = v.z;
    }
    const uint8_t* Transform() override {
        std::memcpy(xf, &b.world, 0x40);
        const float one[3] = {1.0f, 1.0f, 1.0f};
        std::memcpy(xf + 0x70, one, sizeof one);
        return xf;
    }
    uint8_t* Mover() override { return h.mover; }
    void BotPosition(float out[3]) override { out[0] = b.world.r[3].x, out[1] = b.world.r[3].y, out[2] = b.world.r[3].z; }
    bool ArcWanted(const uint8_t*) override { return false; }
    uint32_t AddArc(int32_t, float, float, float, bool) override { return 0; }
    uint32_t HitPause(float time, const float[3]) override {
        if (time > b.queuedShare) b.queuedShare = time;
        return 1;
    }
    bool Machine() override { return true; }
    void PauseShare(uint64_t) override {
        if (!b.move) return;
        if (hero.share) b.queuedShare = hero.share->take(b.ped);
        b.awaitShare = !(b.queuedShare > 0.0f);
    }
    bool HitPaused() override { return msm2::hitpause::IsPaused(b.pause) || b.queuedShare > 0.0f || b.awaitShare; }
    float EventTime(uint32_t event) override { return EventOf(nullptr, event); }
    void SetTime(float time) override { b.graph.graph().SetLayerTime(0, time); }
    int32_t Playing() override { return current() ? int32_t(current()->handle) : 0; }
    void Request(uint8_t* st, uint32_t c, float blend) override {
        if (!o.anim_.data->classes.count(c)) return;
        b.graph.request(c, blend);
        b.graph.advance(0.0f);
        cls = c;
        const int32_t handle = int32_t(current()->handle);
        std::memcpy(st + msm2::bot::kHrAnim, &handle, 4);
        msm2::bot::HitReactRanges(st, *this);
    }
    uint8_t* Manager() override { return h.manager; }
    void RootAll(float t[3]) override {
        const Vec3 v = current() ? b.graph.rootMotion(*current(), 0.0f, current()->duration).t : Vec3{};
        t[0] = v.x, t[1] = v.y, t[2] = v.z;
    }
    void LiftFeet(const float[3]) override {}
    const uint8_t* RootBlock() override { return root; }
    bool ArcStep(float[3]) override { return false; }
    void FaceTarget(const float facing[3], float out[3]) override { std::memcpy(out, facing, 12); }
    void Face(float[3], const float[3], float, float) override {}
    void Move(const float delta[3], const float facing[3], float) override {
        Mat4 m = b.world;
        m.r[2] = {facing[0], facing[1], facing[2], 0.0f};
        b.world = Upright(m);
        SetPos(b.world, Pos(b.world) + Vec3{delta[0], delta[1], delta[2]});
    }
    void SetSpeed(float) override {}
    double Now() override { return o.now_; }
    bool Breakout() override {
        const float at = DefGet<float>(h.st, msm2::bot::kHrBreakout);
        return at >= 0.0f && current() && current()->Time() >= at;
    }
    bool ClipOver() override { return !current() || current()->phase >= 1.0f; }
    double Clock() override { return o.now_; }
};

void HostEnemies::hitReactEnter(Bot& b, const EnemyHero& hero, const uint8_t* params) {
    b.hitReact = std::make_unique<Bot::HitReact>();
    b.death.reset();
    b.joined = false;
    b.driven = b.rooted = false;
    b.pinned = false;
    b.flung = false;
    b.ragdollDue = false;
    b.endRagdoll = false;
    b.airborne = false;
    HitReactState state(*this, b, hero);
    state.params = params;
    msm2::bot::HitReactEnter(b.hitReact->st, params, state);
    state.flush();
    b.clips = {{state.cls, -1.0f}};
    b.clipIdx = 0;
    b.clipT = 0.0f;
    b.phase = Bot::Phase::HitReact;
}

// A BotReactKnockbackNodeDef (16 in the hunter's react graph, AllowGenericDeath all) starts BotStateHitReactGame through its executor 0x4b93b0, which is NOT
// ported (no take has a call of it). [ours] params from the node's fields and the constructor's defaults: the class ReactDriverName (+0xa0) with the class's own
// blend; the hit direction away from the hero on the ground plane (the web hit's: from the shooter); the packet's knockback level; the damager; the Distance
// (+0xb4; DistanceMax +0xb8 is not used) with flag bit 4 (the hit react config's ApplyImpactDirection: AR_Knockback of dev/webshot-4), the AnimStartTime
// (+0xc0) and ForcedAnimDuration (+0xc4) when above 0. FaceAttacker (+0xb0), FallInterruptHeight, ClampToNav and BustBreakables are not hosted. False: the node
// names no driver clip.
bool HostEnemies::knockbackReact(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero) {
    const uint8_t* def = node.def;
    const std::string name = DefString(def, 0xa0);
    if (name.empty()) return false;
    uint8_t p[msm2::bot::kHitReactParamsSize] = {};
    msm2::bot::HitReactParamsInit(p);
    Vec3 away = Pos(b.world) - Pos(hero.world);
    const float l = std::sqrt(away.x * away.x + away.z * away.z);
    away = l > 1e-4f ? Vec3{away.x / l, 0.0f, away.z / l} : Vec3{b.world.r[2].x, 0.0f, b.world.r[2].z};
    const float dir[3] = {away.x, 0.0f, away.z};
    const uint32_t cls = ClassHash(*anim_.data, name.c_str());
    std::memcpy(p + msm2::bot::kHpDir, dir, sizeof dir);
    std::memcpy(p + msm2::bot::kHpClass, &cls, 4);
    const int32_t level = b.packet.knockback;
    std::memcpy(p + msm2::bot::kHpLevel, &level, 4);
    const uint64_t damager = b.packet.damager;
    std::memcpy(p + msm2::bot::kHpDamager, &damager, 8);
    const float blend = -1.0f;
    std::memcpy(p + msm2::bot::kHpShake, &blend, 4);
    const float distance = DefGet<float>(def, 0xb4);
    if (distance > 0.0f) {
        std::memcpy(p + msm2::bot::kHpDistance, &distance, 4);
        const uint32_t flags = DefGet<uint32_t>(p, msm2::bot::kHpFlags) | 0x10;
        std::memcpy(p + msm2::bot::kHpFlags, &flags, 4);
    }
    if (const float start = DefGet<float>(def, 0xc0); start > 0.0f) std::memcpy(p + msm2::bot::kHpStartTime, &start, 4);
    if (const float play = DefGet<float>(def, 0xc4); play > 0.0f) std::memcpy(p + msm2::bot::kHpPlayTime, &play, 4);
    hitReactEnter(b, hero, p);
    return true;
}

namespace {
Vec3 RootStep(Mat4& world, const msm2::pose::Root& r);  // below
}

// BotStateWallFlop (msm2/bot_react.h, ported and oracle-checked: tests/bot/wallflop_oracle.cpp, the six replays) on the host's bot: the state the wall combo's reaction
// puts a punched bot in. It is carried to the wall point within a second (phase 0), stays on the wall playing its reaction class (phase 1) and goes on to phase 3 / 4
// when the clip is over. Its pointers (the actor, the component cache with the anim, the mover manager and the mover) lead to the images of Bot::WallFlop. What it asks of
// the game is answered here; an answer that is not MSM2's is [ours].
//  - The anim graph: the bot's (the class request, the instance image, the clip's events as the entity config's times by hash, its time, rate, root travel between two
//    times as the whole record, the frame's root block in the anim image at +0x538, the instance's pose). The hit pause: the bot's component.
//  - The wall: the packet's copy of HeroWAMUser +0x68 {type, ground, body, point, normal, material} in the executor's behavior record (+0x388 .. +0x3a0), which is the
//    hero's finder result, not the bot's own record (its writer is not read). The wall is the map: no wall actor, so the matrix is the identity (0xa019980).
//  - [ours] 0x28c9600 (the engine's root-motion solve to a point, phase 0 of a standing bot): not ported. A straight step toward the point at the pace that brings the bot
//    there at the clip's wall time (+0x1cc), the whole way once that time is near. The point is the state's own (the wall point pushed out along the normal by the clip's reach).
//  - [ours] the contact sensor (0x2b7e610 .. 0x2b7ace0): the host's ray from the bot's pelvis against the wall's normal reversed (1 m): a hit is a kind-4 object with the hit as
//    its point, in a body of the identity matrix, and a triangle that is that point; no hit is a kind-1 object (nothing to follow).
//  - [ours] the tag instance state 0x28d7b40: the two kDirection values select different variants (0 then 1), so the state tests the bot's forward against the normal; the hit
//    react component's directions (0x69cfd0) are kDirection South when the bot's forward is along the normal, else North (no Down / Up, no impact speed); its pose tags
//    0x69cb80 are not set (the wall classes are keyed by kDirection alone for this bot).
//  - [ours] the mover: Move (vf21) adds the step to the bot's place and turns it to the facing (upright), no collision; the mover manager's feet (0x3f8060, 0x350d2f0) do
//    nothing; the move data bits, the WAMTarget's tags and the engine's messages do nothing; the WAMTarget's +0x108 gets the flag it asks for (kept in its image).
//  - [ours] the end: the state does not leave phase 1 by itself in the takes (MSM2's state machine ends it: 1.2 .. 2.3 s after the last hit or at the next hit). Here the
//    reaction ends with its clip (the instance's end) or phase 4, and GTA's ragdoll takes the bot with no velocity.
struct HostEnemies::WallFlopState final : msm2::bot::WallFlopEnv {
    HostEnemies& o;
    Bot& b;
    const EnemyHero& hero;
    World* w;
    Bot::WallFlop& h;
    float dt;
    uint8_t inst[0x410] = {};
    uint32_t cls = 0, instanceCalls = 0;
    WallFlopState(HostEnemies& host, Bot& bot, const EnemyHero& hr, World* world, float frameDt) : o(host), b(bot), hero(hr), w(world), h(*bot.wallFlop), dt(frameDt) {
        std::memcpy(h.xf, &b.world, 0x40);
        const float one[3] = {1.0f, 1.0f, 1.0f};
        std::memcpy(h.xf + 0x70, one, sizeof one);
        const msm2::pose::Root r = b.graph.frameRoot();
        std::memcpy(h.anim + 0x538 + 4, &r.q, 16), std::memcpy(h.anim + 0x538 + 0x14, &r.t, 12);
        if (current()) h.handles[0] = current()->handle;
    }
    const ag::Instance* current() const { return b.graph.current(); }
    void Note(uint32_t, uint32_t) override {}
    const uint8_t* Actor(uint32_t) override { return nullptr; }
    const uint8_t* DefaultMatrix() override { return h.identity; }
    int32_t Request(uint32_t c) override {
        if (!o.anim_.data->classes.count(c)) return 0;
        b.graph.request(c, -1.0f);
        b.graph.advance(0.0f);
        cls = c;
        h.handles[0] = current()->handle;
        return int32_t(current()->handle);
    }
    uint8_t* Instance(int32_t handle) override {
        const ag::Instance* in = current();
        if (!in || handle <= 0 || in->handle != uint32_t(handle)) return nullptr;
        std::memset(inst, 0, sizeof inst);
        const uint8_t* tags = h.tagObject;
        std::memcpy(inst + 0x50, &tags, 8);
        std::memcpy(inst + 0x3f4, &in->phase, 4), std::memcpy(inst + 0x400, &in->duration, 4);
        return inst;
    }
    void InstanceTag(const uint8_t*, uint32_t, uint32_t) override {}
    uint32_t InstanceState(const uint8_t*) override { return instanceCalls++ & 1; }
    void AnimApply(int32_t) override {}
    const uint8_t* HitReact() override { return h.hitReact; }
    void HitReactSet(const uint8_t*, uint32_t) override {}
    void HitReactNormal(const uint8_t*, const float n[3]) override {
        const float dot = (b.world.r[2].y * n[1] + b.world.r[2].x * n[0]) + b.world.r[2].z * n[2];
        b.graph.graph().SetTag(0x04548da6, dot > 0.0f ? 0xa97bead5u : 0x3444af63u);  // kDirection South / North (hit_react_tags.h)
    }
    const uint8_t* HitReactSlot(const uint8_t*) override {
        std::memcpy(h.slot + 0x298, &b.packet.damager, 4), std::memcpy(h.slot + 0x1cc, &b.packet.damageHash, 4);
        return h.slot;
    }
    uint8_t* Target(bool) override { return h.target; }
    void TargetTags(const uint8_t*) override {}
    void SetTag(uint32_t group, uint32_t value) override { b.graph.graph().SetTag(group, value); }
    void TargetFlag(uint32_t flag) override {
        uint32_t v = DefGet<uint32_t>(h.target, 0x108) | flag;
        std::memcpy(h.target + 0x108, &v, 4);
    }
    // The exe's request (0x28ce180 in OnEnter) makes its instance at the graph's next update, so at the start 0x28cc1a0 finds none yet: the start requests the class again
    // and puts the clip at its impact event (the takes' first carry Update is at 0.35 s).
    bool ClassPlaying(uint32_t) override { return false; }
    bool RequestClass(uint8_t* st, uint32_t c) override {
        const int32_t handle = Request(c);
        if (!handle) return false;
        std::memcpy(st + 0x60, &handle, 4);
        return true;
    }
    void ConfigBegin(const uint8_t*, const uint8_t*) override {}
    float ConfigFloat(uint32_t hash) override { return current() ? b.graph.eventTime(*current(), hash) : -1.0f; }
    void SetClipTime(float t) override { b.graph.graph().SetLayerTime(0, t); }
    float LayerTime() override { return current() ? current()->Time() : 0.0f; }
    float ActorDt() override { return dt; }
    static void Pairs(const msm2::pose::RootBlock& r, uint8_t* block, int pairs) {
        static const size_t kQ[4] = {4, 0x24, 0x40, 0x5c}, kT[4] = {0x14, 0x34, 0x50, 0x6c};
        for (int i = 0; i < pairs; ++i) std::memcpy(block + kQ[i], &r.pair[i].q, 16), std::memcpy(block + kT[i], &r.pair[i].t, 12);
    }
    void RootTravel(float from, float to, uint8_t block[0x78]) override {
        std::memset(block, 0, 0x78);
        const float one = 1.0f;
        for (size_t q : {size_t(0x30), size_t(0x4c), size_t(0x68)}) std::memcpy(block + q, &one, 4);
        if (current()) Pairs(b.graph.graph().RootMotionBlock(*current(), from, to, o.anim_.clips), block, 4);
    }
    void SetRate(float rate) override { b.graph.graph().SetRate(rate, 0); }
    float Clock(uint8_t) override { return float(o.now_); }
    float InstanceB() override { return current() ? current()->rate : 1.0f; }
    void RootSolve(const float p[6], uint16_t, float out[3]) override {
        const float left = std::fmax(p[5] - LayerTime(), dt), k = std::fmin(1.0f, dt / left);
        out[0] = (p[0] - b.world.r[3].x) * k, out[1] = (p[1] - b.world.r[3].y) * k, out[2] = (p[2] - b.world.r[3].z) * k;
    }
    void Move(const float step[3], const float facing[3], float, bool) override {
        Mat4 m = b.world;
        m.r[2] = {facing[0], facing[1], facing[2], 0.0f};
        b.world = Upright(m);
        SetPos(b.world, Pos(b.world) + Vec3{step[0], step[1], step[2]});
    }
    void BaseMove(uint8_t*, float) override { SetPos(b.world, RootStep(b.world, b.graph.frameRoot())); }
    bool ClipOver(uint8_t*, bool, uint32_t) override { return !current() || current()->phase >= 1.0f; }
    void AnimPose(uint8_t pose[0x40]) override {
        std::memset(pose, 0, 0x40);
        const float one = 1.0f;
        std::memcpy(pose + 0x10, &one, 4), std::memcpy(pose + 0x30, &one, 4);
        if (current()) Pairs(b.graph.graph().RootMotionBlock(*current(), 0.0f, current()->Time(), o.anim_.clips), pose, 2);
    }
    void FeetBlend(float, const float[3], float, float, float) override {}
    void ProbeFeet(const float[3], bool, float, bool) override {}
    bool Paused() override { return msm2::hitpause::IsPaused(b.pause) || b.queuedShare > 0.0f || b.awaitShare; }
    void MoveDataSet(uint32_t) override {}
    void MoveDataClear(uint32_t) override {}
    void ContactFree(const uint8_t*) override {}
    uint64_t ContactBody(const uint8_t*) override { return 1; }
    uint8_t* ContactCreate(uint32_t, uint64_t, const float pos[3], float radius, uint16_t, uint16_t) override {
        std::memset(h.contact, 0, sizeof h.contact);
        const Vec3 from{pos[0], pos[1] + kStandingPelvis, pos[2]}, to = from - h.normal * (radius + 0.3f);
        RayHit hit{};
        const uint16_t kind = w && w->ray(from, to, hit) ? 4 : 1;
        std::memcpy(h.contact + 8, &kind, 2);
        if (kind == 4) {
            const uint64_t body = 1;
            std::memcpy(h.contact + 0x3c, &body, 8);
            std::memcpy(h.contact + 0x50, &hit.pos, 12);
        }
        return h.contact;
    }
    const uint8_t* ContactMatrix(uint64_t) override { return h.identity; }
    bool ContactTriangle(const uint8_t* record, float v1[3], float v2[3], float v3[3]) override {
        std::memcpy(v1, record + 0x14, 12), std::memcpy(v2, record + 0x14, 12), std::memcpy(v3, record + 0x14, 12);
        return true;
    }
};

// The wall combo's reaction: BotStateWallFlop's params from the ported executor 0x4b9ab0 (msm2::bot::WallFlopNode) on the behavior's wall record built from the packet's copy
// of HeroWAMUser +0x68 ({u32 type, ground, body, point at +0xc, normal at +0x18, material}; [ours]: the hero's finder result stands for the bot's own record, +0x38c and
// +0x3ac zero), then the state's entry. The executor's engine calls (the behavior's phase, 0x4b1810, 0x4b25a0, 0x4b1350, 0x4aecf0) are not hosted; the hit react config
// (node +0xa0, none of the hunter's wall flops?) is zeros.
bool HostEnemies::wallFlopReact(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero) {
    uint8_t place[0x28];
    if (!b.packet.ReadCustom(msm2::melee::kCdUser68, place, sizeof place)) return false;
    struct Env final : msm2::bot::WallFlopNodeEnv {
        const Bot& b;
        uint8_t config[0x100] = {}, move[0xd8] = {}, noClass[0x28] = {};
        uint8_t params[msm2::bot::kWallFlopParamsSize] = {};
        explicit Env(const Bot& bot) : b(bot) {
            if (b.move) {
                std::memcpy(move, b.move, sizeof move);
                if (!DefGet<const uint8_t*>(move, 0x98)) {
                    const uint8_t* none = noClass;
                    std::memcpy(move + 0x98, &none, 8);
                }
            }
        }
        void ParamsInit(uint8_t* p) override { msm2::bot::WallFlopParamsInit(p); }
        const uint8_t* HitReactConfig() override { return config; }
        uint64_t Handle(uint32_t handle) override { return handle; }
        const uint8_t* Move(uint32_t) override { return b.move ? move : nullptr; }
        void SetState(const uint8_t* p) override { std::memcpy(params, p, sizeof params); }
        void Phase(uint8_t) override {}
        void Started(const uint8_t*, uint32_t) override {}
        void Held(uint8_t) override {}
        void Settled() override {}
        void WallReaction(const uint8_t*) override {}
    } env(b);
    uint8_t slot[0x2e8] = {};
    std::memcpy(slot + 0x1cc, &b.packet.damageHash, 4);
    std::memcpy(slot + 0x298, &b.packet.damager, 4);
    const uint32_t moveHandle = b.move ? 1u : 0u;
    std::memcpy(slot + 0x29c, &moveHandle, 4);
    std::memset(b.behavior + 0x388, 0, 0x40);
    const uint32_t type = DefGet<uint32_t>(place, 0);
    std::memcpy(b.behavior + 0x388, &type, 4);
    std::memcpy(b.behavior + 0x390, place + 8, 4);
    std::memcpy(b.behavior + 0x394, place + 0xc, 12);
    std::memcpy(b.behavior + 0x3a0, place + 0x18, 12);
    // The node's ReactDriverName is empty (the class is the move's own): the snapshot stores the crc of an empty string there, 0xedb88320, where the exe's is 0.
    uint8_t def[0x100];
    std::memcpy(def, node.def, sizeof def);
    if (DefGet<uint32_t>(def, 0x88) == 0) std::memset(def + 0x8c, 0, 4);
    if (!msm2::bot::WallFlopNode(b.behavior, slot, 0, def, env)) return false;
    ++wallFlops_;
    b.hitReact.reset();
    b.death.reset();
    b.joined = false;
    b.driven = b.rooted = false;
    b.pinned = false;
    b.flung = false;
    b.ragdollDue = false;
    b.airborne = false;
    b.wallFlop = std::make_unique<Bot::WallFlop>();
    Bot::WallFlop& h = *b.wallFlop;
    const Vec3 n{DefGet<float>(place, 0x18), 0.0f, DefGet<float>(place, 0x20)};
    const float l = std::sqrt(n.x * n.x + n.z * n.z);
    h.normal = l > 1e-4f ? Vec3{n.x / l, 0.0f, n.z / l} : Vec3{0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 4; ++i) {
        const float one = 1.0f;
        std::memcpy(h.identity + 20 * i, &one, 4);
    }
    const uint8_t* actor = h.actor;
    const uint8_t* xf = h.xf;
    std::memcpy(h.actor, &xf, 8);
    const uint32_t id = uint32_t(b.ped) & 0xfffffu;
    std::memcpy(h.actor + 0xc, &id, 4);
    const uint8_t *anim = h.anim, *manager = h.manager, *mover = h.mover, *physics = h.physics, *handles = reinterpret_cast<const uint8_t*>(h.handles);
    std::memcpy(h.cache + 0x50, &anim, 8), std::memcpy(h.cache + 0x98, &manager, 8), std::memcpy(h.cache + 0xf8, &mover, 8), std::memcpy(h.cache + 0x108, &physics, 8);
    std::memcpy(h.anim + 0x150, &handles, 8);
    const uint8_t* cache = h.cache;
    std::memcpy(h.st + msm2::bot::kWsActor, &actor, 8), std::memcpy(h.st + msm2::bot::kWsCache, &cache, 8);
    WallFlopState state(*this, b, hero, world_, 1.0f / 60.0f);
    msm2::bot::WallFlopEnter(h.st, env.params, state);
    ++picks_[node.cls];
    const uint32_t cls = DefGet<uint32_t>(env.params, msm2::bot::kWfClass);
    b.clips = {{cls, -1.0f}};
    b.clipIdx = 0;
    b.clipT = 0.0f;
    b.endRagdoll = true;
    b.phase = Bot::Phase::HitReact;
    return true;
}

// The bot enters BotStateKnockUp with the params its executor (startReaction) or the generic air react (genericReact) built.
void HostEnemies::knockUpEnter(Bot& b, const EnemyHero& hero, const uint8_t* params) {
    b.knockUp = std::make_unique<Bot::KnockUp>();
    b.death.reset();
    b.hitReact.reset();
    b.wallFlop.reset();
    b.joined = false;
    b.driven = b.rooted = false;
    b.pinned = false;
    b.flung = false;
    b.ragdollDue = false;
    b.airborne = true;
    KnockUpState state(*this, b, hero);
    msm2::bot::KnockUpEnter(b.knockUp->st, params, state);
    b.phase = Bot::Phase::KnockUp;
}

// continues: the reaction follows the bot's synced reaction, whose clip is still playing (the synced node's OnRelease).
void HostEnemies::startReaction(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero, bool continues) {
    ++picks_[node.cls];
    const uint8_t* def = node.def;
    b.reactName = NodeName(node);
    b.joined = false;
    if (node.cls == msm2::wam::Crc32Name("BotReactKnockUpNodeDef")) {
        // BotStateKnockUp's params from the node's ported executor 0x4b89b0 (msm2::bot::KnockUpNode, oracle-checked), then the state's entry.
        //  - The slot: the packet's damage hash, damager and move handle; for a knock up that continues the bot's synced reaction the node's
        //    ContinueSyncedReact plug as the reaction's (the continue test 0x4b1b70 then sets the params' flag bit 0: the playing clip is kept and its
        //    class taken; the takes: every knock up after a synced reaction, dev/enemyreact-2's nine; the lifted enemy's voice once, dev/hitaudio-1 5346).
        //  - [ours] the synced state's +0xdc, the height its clip already rose (0.35 .. 0.37 m at the launcher's release in the takes; the state
        //    shortens its rise by it): the bot's height over the ground under it (the host's ray) for a bot the synced reaction lifted off the ground,
        //    0 for one that was in the air before it (MSM2's air hits: 0.04 m).
        //  - [ours] the base direction 0x4afdd0 (not ported): away from the hero on the ground plane, the bot's forward when he stands in it. No impact
        //    record of the hit react component (the direction stays the base's; a node with +0x113 takes the bot's velocity as the push). The config's
        //    flag 0x3eeea0 no. The draw is the host's generator (MSM2's is its global Xorshift128).
        //  - Not hosted (no-ops): the interrupt of the playing clip (the node's +0x110: none of the hunter's has it), the behavior's phase, 0x4b1810,
        //    0x4b25a0, 0x4b1350, the effect 0x4aeac0, the wall reaction 0x4aecf0. A packet with a KineticMultiplier throws (the host's packet does not
        //    carry its value), as the fly back's.
        struct Env final : msm2::bot::KnockUpNodeEnv {
            HostEnemies& o;
            const Bot& b;
            const EnemyHero& hero;
            bool continues;
            uint8_t synced[0x100] = {}, move[0xd8] = {}, noClass[0x28] = {}, inst[0x404] = {};
            uint8_t params[msm2::bot::kKnockUpParamsSize] = {};
            Env(HostEnemies& host, const Bot& bot, const EnemyHero& h, bool c) : o(host), b(bot), hero(h), continues(c) {
                float risen = 0.0f;
                if (!b.airborne && o.groundBelow(b, &risen)) std::memcpy(synced + 0xdc, &risen, 4);
                if (b.move) {
                    std::memcpy(move, b.move, sizeof move);
                    if (!DefGet<const uint8_t*>(move, 0x98)) {
                        const uint8_t* none = noClass;
                        std::memcpy(move + 0x98, &none, 8);
                    }
                }
            }
            void ParamsInit(uint8_t* p) override {
                std::memset(p, 0, msm2::bot::kKnockUpParamsSize);
                msm2::bot::KnockUpParamsInit(p);
            }
            uint64_t Handle(uint32_t handle) override { return handle; }
            const uint8_t* Move(uint32_t) override { return b.move ? move : nullptr; }
            const uint8_t* SyncedState() override { return continues ? synced : nullptr; }
            bool SyncedClass(uint32_t* cls) override { return b.graph.current() ? (*cls = b.guestClass, true) : false; }
            bool PacketFlag(const uint8_t*, uint32_t member) override {
                if (member == 0x11 && ((b.packet.set >> member) & 1)) throw std::logic_error("enemy: a packet with a KineticMultiplier (the host's packet does not carry its value)");
                return (b.packet.set >> member) & 1;
            }
            uint32_t Xorshift() override { return uint32_t(o.rng_()); }
            const uint8_t* Damager(uint32_t) override { return synced; }
            void BaseDirection(uint32_t, const uint8_t*, const uint8_t*, float d[3]) override {
                const Vec3 away = Pos(b.world) - Pos(hero.world);
                const float l = std::sqrt(away.x * away.x + away.z * away.z);
                const Vec3 dir = l > 1e-4f ? Vec3{away.x / l, 0.0f, away.z / l} : Vec3{b.world.r[2].x, 0.0f, b.world.r[2].z};
                d[0] = dir.x, d[1] = dir.y, d[2] = dir.z;
            }
            bool ImpactDirection(float[3]) override { return false; }
            void MoverVelocity(float out[3]) override { out[0] = b.vel.x, out[1] = b.vel.y, out[2] = b.vel.z; }
            void BotPosition(float p[3]) override { p[0] = b.world.r[3].x, p[1] = b.world.r[3].y, p[2] = b.world.r[3].z; }
            void Position(const uint8_t*, float p[3]) override { p[0] = hero.world.r[3].x, p[1] = hero.world.r[3].y, p[2] = hero.world.r[3].z; }
            bool ConfigFlag() override { return false; }
            const uint8_t* PlayingInstance() override {
                const ag::Instance* in = b.graph.current();
                if (!in) return nullptr;
                std::memcpy(inst + 0x3f4, &in->phase, 4), std::memcpy(inst + 0x400, &in->duration, 4);
                return inst;
            }
            void Interrupt(uint32_t) override {}
            void SetState(const uint8_t* p) override { std::memcpy(params, p, sizeof params); }
            void Started(const uint8_t*, uint32_t, uint8_t) override {}
            void Effect(const uint8_t*, uint32_t, uint32_t) override {}
            void WallReaction(const uint8_t*, bool, uint64_t) override {}
            int32_t FlagIndex(uint32_t i) override {
                static const int32_t kBits[6] = {1, 16, 32, 110, 101, 140};  // the exe's file image, 0x991f460
                return kBits[i];
            }
        } env(*this, b, hero, continues);
        uint8_t slot[0x2e8] = {};
        std::memcpy(slot + 0x1cc, &b.packet.damageHash, 4);
        std::memcpy(slot + 0x298, &b.packet.damager, 4);
        const uint32_t moveHandle = b.move ? 1u : 0u;
        std::memcpy(slot + 0x29c, &moveHandle, 4);
        if (continues) {
            std::memcpy(slot + 0x2d0, def + 0x88, 8);
            slot[0x2dc] = 1;
        }
        msm2::bot::KnockUpNode(b.behavior, slot, 0, def, env);
        knockUpEnter(b, hero, env.params);
    } else if (node.cls == msm2::wam::Crc32Name("BotReactFlyBackNodeDef") ||
               node.cls == msm2::wam::Crc32Name("BotReactFlyBackOverRailingNodeDef")) {
        // A final blow: BotStateFlung's params from the ported executor (flyBack). STAND-IN for BotStateFlung (0x8341b0, not ported: its gravity, drag, flight
        // driver, wall flop and landing): GTA's ragdoll flies the ped, launched with the params' velocity.
        // A fly back that continues the bot's synced reaction with a node WITHOUT ModifyDirectionData (17 of the hunter's 42, the ground combo ender's among
        // them) gets no launch velocity and no flight driver: the synced clip plays on and carries the bot. Here: the clip plays to its end with its root motion
        // on the bot's own basis (the HitReact phase), then GTA's ragdoll takes the ped with the motion it has. Without a playing synced clip: GTA's ragdoll
        // where it is.
        Vec3 away = Pos(b.world) - Pos(hero.world);
        const float l = std::sqrt(away.x * away.x + away.z * away.z);
        away = l > 1e-4f ? Vec3{away.x / l, 0.0f, away.z / l} : Vec3{b.world.r[2].x, 0.0f, b.world.r[2].z};
        const ag::Instance* in = b.graph.current();
        uint8_t params[msm2::bot::kFlungParamsSize];
        flyBack(b, node, away, continues, params);
        b.vel = DefGet<Vec3>(params, msm2::bot::kFpVelocity);
        b.phase = Bot::Phase::Ragdoll;
        const bool launched = b.vel.x != 0.0f || b.vel.y != 0.0f || b.vel.z != 0.0f;
        if (!launched && !DefGet<uint32_t>(params, msm2::bot::kFpDriver) && continues && in && in->phase < 1.0f) {
            b.clips = {{b.guestClass, -1.0f}};
            b.death.reset();
            b.hitReact.reset();
            b.wallFlop.reset();
    b.wallFlop.reset();
            b.clipIdx = 0;
            b.clipT = 0.0f;
            b.endRagdoll = true;
            b.pinned = false;
            b.flung = true;
            b.phase = Bot::Phase::HitReact;
        }
    } else {
        startClipReaction(b, node, hero);
    }
}

namespace {
constexpr uint32_t C(const char* s) { return msm2::wam::Crc32Name(s); }
}  // namespace

// The other full body reactions the hunter's graph picks, by node class: the node's driver clips (their def offsets)
// played in order on the bot with their root motion (a loop held for its node's duration), then the end of the
// exchange: GTA's AI standing (staggers, stuns, web struggles) or GTA's ragdoll (knockdowns: slams, flops, bounces,
// wall flops, takedowns), the user's boundary. STAND-IN (enemy.h): MSM2's BotState* motions (BotStateAirKnockDown's
// slam, BotStateKnockback's Distance, BotStateYankFly's flight to the hero) are not ported; a stun without drivers
// holds the baked Stunned class. A driver the bake lacks throws (ClassHash / BakedClips).
void HostEnemies::startClipReaction(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero) {
    if (node.cls == C("BotReactKnockbackNodeDef") && knockbackReact(b, node, hero)) return;
    if (node.cls == C("BotReactMeleeWallFlopNodeDef") && wallFlopReact(b, node, hero)) return;
    const ag::Data& d = *anim_.data;
    const uint8_t* def = node.def;
    struct Kind {
        uint32_t cls;
        size_t drivers[3];  // def offsets of the clips in order (0: none)
        size_t loop;        // which of them loops (index + 1; 0 none) and the duration field (float, 0: until it ends)
        size_t duration;
        bool ragdoll;       // the reaction ends the exchange in GTA's ragdoll
    };
    static const Kind kKinds[] = {
        {C("BotReactGenericNodeDef"), {0x80, 0, 0}, 0, 0, false},
        {C("BotReactKnockbackNodeDef"), {0xa0, 0, 0}, 0, 0, false},
        {C("BotReactFaceWebNodeDef"), {0x80, 0, 0}, 0, 0, false},
        {C("BotReactAttachedToWebNodeDef"), {0x80, 0, 0}, 0, 0, false},
        {C("BotReactStuckToAttackerNodeDef"), {0x80, 0, 0}, 0, 0, false},
        {C("BotReactYankedByGadgetNodeDef"), {0x90, 0xa0, 0}, 0, 0, false},
        {C("BotReactGrabbedAndHeldNodeDef"), {0x80, 0, 0}, 0, 0, false},
        {C("BotReactStunnedNodeDef"), {0x80, 0x90, 0xa0}, 2, 0xb0, false},
        {C("BotReactWebStruggleNodeDef"), {0x80, 0x90, 0xa0}, 2, 0, false},
        {C("BotReactStruggleWithHeroNodeDef"), {0, 0, 0}, 0, 0, false},
        {C("BotReactWebFaceStruggleNodeDef"), {0, 0, 0}, 0, 0, false},
        {C("BotReactAirKnockDownNodeDef"), {0, 0, 0}, 0, 0, true},
        {C("BotReactGroundFlopNodeDef"), {0x80, 0, 0}, 0, 0, true},
        {C("BotReactGroundBounceNodeDef"), {0x80, 0, 0}, 0, 0, true},
        {C("BotReactKnockdownWebbedNodeDef"), {0x80, 0, 0}, 0, 0, true},
        {C("BotReactMeleeWallFlopNodeDef"), {0x80, 0, 0}, 0, 0, true},
        {C("BotReactWebBlanketNodeDef"), {0, 0, 0}, 0, 0, true},
        {C("BotReactStealthKillNodeDef"), {0, 0, 0}, 0, 0, true},
        {C("BotReactYankFlyNodeDef"), {0, 0, 0}, 0, 0, true},
        {C("BotReactTentaclePunchImpactNodeDef"), {0, 0, 0}, 0, 0, true},
    };
    const Kind* k = nullptr;
    for (const Kind& x : kKinds)
        if (x.cls == node.cls) k = &x;
    if (!k) {
        char buf[96];
        std::snprintf(buf, sizeof buf, "enemy: react node class 0x%08x is not hosted", node.cls);
        throw std::logic_error(buf);
    }
    b.clips.clear();
    b.death.reset();
    b.hitReact.reset();
    b.wallFlop.reset();
    for (size_t i = 0; i < 3; ++i) {
        if (!k->drivers[i]) continue;
        const std::string name = DefString(def, k->drivers[i]);
        if (name.empty()) continue;
        const float hold = k->loop == i + 1 && k->duration ? DefGet<float>(def, k->duration) : -1.0f;
        b.clips.push_back({ClassHash(d, name.c_str()), hold});
    }
    if (k->loop && b.clips.empty()) {
        const float hold = k->duration ? DefGet<float>(def, k->duration) : -1.0f;
        b.clips.push_back({ClassHash(d, "Stunned"), hold});
    }
    b.endRagdoll = k->ragdoll;
    b.flung = false;
    if (node.cls == C("BotReactAirKnockDownNodeDef")) {
        // The slam: the node's VerticalSpeed down, its HorizontalMomentumFactor of the bot's motion.
        const float vy = DefGet<float>(def, 0xc4), hk = DefGet<float>(def, 0xe4);
        b.vel = {b.vel.x * hk, -std::fabs(vy), b.vel.z * hk};
    } else if (node.cls == C("BotReactYankFlyNodeDef")) {
        // Pulled to the hero: GTA's ragdoll launched at him.
        Vec3 to = Pos(hero.world) - Pos(b.world);
        const float l = std::sqrt(to.x * to.x + to.z * to.z);
        if (l > 1e-3f) b.vel = {to.x / l * 10.0f, 2.0f, to.z / l * 10.0f};
    } else if (node.cls == C("BotReactMeleeWallFlopNodeDef")) {
        // STAND-IN for BotStateWallFlop where the packet has no wall (wallFlopReact hosts the state when it has one): GTA's ragdoll launched at the place the hero's move
        // was aimed at (the packet's copy of HeroWAMUser +0x68: HeroStateMeleeIntoCollision's wall point), with the yank's numbers.
        uint8_t place[0x28];
        if (b.packet.ReadCustom(msm2::melee::kCdUser68, place, sizeof place)) {
            const Vec3 to = DefGet<Vec3>(place, 0xc) - Pos(b.world);
            const float l = std::sqrt(to.x * to.x + to.z * to.z);
            if (l > 1e-3f) b.vel = {to.x / l * 10.0f, 2.0f, to.z / l * 10.0f};
        }
    }
    if (b.clips.empty()) {
        b.phase = k->ragdoll ? Bot::Phase::Ragdoll : Bot::Phase::Done;
        return;
    }
    b.clipIdx = 0;
    b.clipT = 0.0f;
    b.graph.request(b.clips[0].cls, -1.0f);
    b.phase = Bot::Phase::HitReact;
}

// The hero's manager holds a guest's preview actor until the move ends (MeleeManager's slot); MSM2's manager holds the bot itself, which outlives its reaction.
struct HostEnemies::Preview {
    std::unique_ptr<BotGraph> graph;
    std::unique_ptr<GraphActor> actor;
};

void HostEnemies::keepPreview(Bot& b) {
    if (!b.previewActor) return;
    auto p = std::make_unique<Preview>();
    p->graph = std::move(b.preview);
    p->actor = std::move(b.previewActor);
    previews_[b.ped] = std::move(p);
}

// BotReactSyncedNodeDef's start 0x4ba8e0 (msm2::bot::SyncedStart, oracle-checked) on the host's bot: what it asks of the game.
//  - The damager's manager: the hero's, which holds the bot as a guest (the join's condition). STAND-IN: an image with the mode 1 (+0xbc0) that every hosted melee
//    move's manager has and no damage hash (+0xc98), which its action test 0x16ed4d0 (msm2::bot::ManagerAction) passes; MSM2's holds the move's hash, the packet's
//    own (dev/kill-1 frame 3924).
//  - A plug's connection: the react graph's connections (the graph's source map).
//  - 0x69dae0 (msm2::bot::Unsynced, oracle-checked): the move's damage application (0x699ec0: [def +0x268 +0x28], or the move's own +0x138 +0x28 with +0x1b8 bit 2,
//    when it IsA WAMDamageApplicationType_Synced 0x65f62a4b), the WAMTarget's state flags as the react context carries them, the manager's participant flags 0
//    (wam.cpp's image). Asked for every bot, as MSM2 does; "dead" (0x34712c0, the bot's Health) is OURS: World::pedDoomed, the one-hit rule's final blow. A
//    living bot it keeps out (a ground move on a target in the air, a move that is no prone targeter on a target that is down) gets the generic hit react
//    (genericReact).
//  - The guest class the manager has for the bot (0x369f1c0): the hero's move's; the bot's graph has a class: the hunter's graph data.
//  - The state change: the host's synced reaction with the params' class. The wall reaction 0x4aecf0 is not hosted (STAND-IN: none).
struct HostEnemies::StartEnv final : msm2::bot::SyncedStartEnv {
    const HostEnemies& o;
    const Bot& b;
    const EnemyHero& hero;
    uint32_t targetFlags;
    uint8_t manager[0xc9c] = {};
    uint32_t cls = 0;  // the class of the reaction that started
    StartEnv(const HostEnemies& host, const Bot& bot, const EnemyHero& h, uint32_t flags) : o(host), b(bot), hero(h), targetFlags(flags) {
        const int32_t mode = 1;
        std::memcpy(manager + 0xbc0, &mode, 4);
    }
    const uint8_t* DamagerManager(const uint8_t*) override { return manager; }
    bool Guest(const uint8_t*) override { return true; }
    bool ManagerAction(const uint8_t* m, uint32_t hash) override { return msm2::bot::ManagerAction(m, hash); }
    bool Connected(const uint8_t* plug) override {
        const uint64_t id = DefGet<uint64_t>(plug, 8);
        if (!id) return false;
        for (const auto& [from, to] : o.reactData_.conns)
            if (from == id) return true;
        return false;
    }
    bool Unsynced(uint32_t, const uint8_t* mgr) override {
        if (!hero.objects || !b.move) return false;
        msm2::bot::UnsyncedIn in;
        in.move = b.move;
        const uint8_t* props = (b.move[0x1b8] & 4) ? b.move + 0x138 : DefGet<const uint8_t*>(b.move, 0x90) + 0x268;
        const uint8_t* app = DefGet<const uint8_t*>(props, 0x28);
        in.synced = app && hero.objects->isA(app, 0x65f62a4b) ? app : nullptr;
        uint8_t target[0x110] = {};
        std::memcpy(target + 0x108, &targetFlags, 4);
        in.target = target;
        in.dead = o.world_->pedDoomed(b.ped);
        in.manager = mgr;
        in.guest = true;
        return msm2::bot::Unsynced(in);
    }
    void ParamsInit(uint8_t* params) override { std::memset(params, 0, msm2::bot::kSyncedParamsSize); }
    uint64_t DamagerHandle(const uint8_t*) override { return b.packet.damager; }
    uint32_t ManagerClass(const uint8_t*) override { return hero.guestClass; }
    bool HasClass(uint32_t c) override { return o.anim_.data->classes.count(c) != 0; }
    bool Custom(const uint8_t*, uint32_t hash, uint8_t* out, uint32_t size) override { return b.packet.ReadCustom(hash, out, size); }
    const uint8_t* Move(uint32_t) override { return b.move; }
    void SetState(const uint8_t* params) override { cls = DefGet<uint32_t>(params, msm2::bot::kSpClass); }
    void Started(const uint8_t*, uint32_t, uint8_t) override {}
    void WallReaction(const uint8_t*, uint64_t, bool) override {}
};

// 0x4bc180, the generic death: BotStateRagdollGame at once (params of 0x868cb0), launched by the last packet's knockback level and HitDirection
// (msm2::bot::GenericDeathLaunch) for a bot on the ground; a bot in the air gets no launch. The HitDirection is the impact's damage request's (0xaf55e0): the horizontal
// unit vector from the hero to the target. STAND-IN: GTA's ragdoll for BotStateRagdollGame (0x868d50, not ported), started with that velocity; the speed's draw is the
// host's generator (MSM2's is its global Xorshift128); the launch's other conditions (the bot's +0x3dd bit 1, the behavior's +0x498 bit 4, a wall flop) are taken as
// clear, and the function's early outs (the behavior's +0x498 bit 2, a bot attached to a parent with component 0xb6a8650) as not met.
void HostEnemies::genericDeath(Bot& b, const EnemyHero& hero, float height) {
    Vec3 d = Pos(b.world) - Pos(hero.world);
    const float l = std::sqrt(d.x * d.x + d.z * d.z);
    const Vec3 dir = l > 0.0f ? Vec3{d.x / l, 0.0f, d.z / l} : Vec3{};
    Vec3 v;
    const auto draw = [](void* g) { return uint32_t((*static_cast<std::mt19937*>(g))()); };
    if (msm2::bot::GenericDeathLaunch(b.packet.knockback, height, false, dir, draw, &rng_, &v)) b.vel = v;
    b.reactName = 0;
    b.phase = Bot::Phase::Ragdoll;
}

// [ours] The one-hit rule (AGENTS.md: "every hit should be a finisher") against MSM2's reaction to a hit that does not kill: a bot that is MOVING when the hero's strike joins gets the
// react graph's knock back node (React_Knockback: a stagger of 1.8 or 3.6 s on its feet, the take's bot then fights on), where a standing one gets the knock down. The host's bot is
// dead to MSM2 from the hit on (World::pedDoomed) and goes down only when its reaction ends: GTA's ragdoll and death then, with no feedback, 2 to 4 s after a kick it stood through
// (the user, 2026-10-22: "they stood normally and then a second later just fell over"; pedreact_check.py: every wandering, walking and fleeing ped of eight). A dead bot gets MSM2's
// own death animation (the ported DeathAnim: the knock down of a melee hit), which goes down with the hit.
bool HostEnemies::doomedStagger(Bot& b, const msm2::wam::GraphNode& node, const EnemyHero& hero, const msm2::bot::ReactContext& ctx) {
    if (!world_->pedDoomed(b.ped)) return false;
    if (node.cls != msm2::wam::Crc32Name("BotReactKnockbackNodeDef") && node.cls != msm2::wam::Crc32Name("BotReactGenericNodeDef") &&
        node.cls != msm2::wam::Crc32Name("BotReactStunnedNodeDef"))
        return false;
    ++staggerCuts_;
    ++picks_[node.cls];
    if (!deathAnim(b, hero, ctx)) genericDeath(b, hero, ctx.at<float>(msm2::bot::ReactContext::kHeight));
    return true;
}

namespace {
// The frame's root motion on the bot's own basis, and its turn: the next frame's motion is in the turned basis (QuatToMat(root q) * frame).
// STAND-IN for BotStateBase's vf18 0x32e8260 (not ported).
Vec3 RootStep(Mat4& world, const msm2::pose::Root& r) {
    Vec3 p = Pos(world);
    p = p + Vec3{world.r[0].x, world.r[0].y, world.r[0].z} * r.t.x + Vec3{world.r[1].x, world.r[1].y, world.r[1].z} * r.t.y +
        Vec3{world.r[2].x, world.r[2].y, world.r[2].z} * r.t.z;
    const msm2::Mat3 turn = msm2::QuatToMat(r.q);
    Vec3 rows[3];
    for (int i = 0; i < 3; ++i) {
        const Vec3& t = turn.r[i];
        rows[i] = {t.x * world.r[0].x + t.y * world.r[1].x + t.z * world.r[2].x, t.x * world.r[0].y + t.y * world.r[1].y + t.z * world.r[2].y,
                   t.x * world.r[0].z + t.y * world.r[1].z + t.z * world.r[2].z};
    }
    for (int i = 0; i < 3; ++i) world.r[i] = {rows[i].x, rows[i].y, rows[i].z, 0.0f};
    return p;
}
}  // namespace

// BotStateDeathAnimGame (msm2::bot::DeathAnimEnter / DeathAnimStart / DeathAnimUpdate, oracle-checked) on the host's bot: what the state asks of the game.
//  - The bot's share of the hero's hit pause (0xaf6010): HitPauseShare::take. In the traversal the impact batch lists the ped before this frame's join (Ported::step:
//    the advance, the batch, then the guests), so the share is there. Where it is not yet (Bot::awaitShare) it is asked again at the next frame's start and the bot
//    counts as paused meanwhile: its class is requested without a blend, as MSM2's paused bot's, and the ped holds in the clip's first pose.
//  - The graph: the bot's (requests, tags, rate, time, events, the root between two clip times). The kHitDirection tag is the ported 0x32cf830 of the
//    params' direction block against the bot's forward; the block's other tags (0x32ceed0: kHitMeleeDirection, kRange, kHitWeakspot) are not set.
//  - The config's DeathReactionMods: none (EnemyAnim's constructor refuses an install whose hunter authors any: the entries' class defaults are not read).
//  - Move (vf21): the world delta added, the bot turned to the facing (upright). DefaultMove (vf18): the clip's root motion on the bot's basis (RootStep).
//  - STAND-INS: no ragdoll component handle (0xc1e7f60), no 0xae511e0 (the turn about of a React_Knockdown hit from behind needs it and a packet with a
//    HitDirection: a melee packet has none), no root motion scaling component; the turns 0x32cf730 / 0x32cf790 and the hit react component's pose
//    (0x69cb80, 0x69cfd0) are not hosted; the mover's flags go to an image nothing reads; the engine's notifications (Note) are dropped.
struct HostEnemies::DeathEnv final : msm2::bot::DeathStateEnv {
    HostEnemies& o;
    Bot& b;
    const EnemyHero& hero;
    uint8_t inst[0x404] = {};
    uint8_t xf[0x80] = {};
    DeathEnv(HostEnemies& host, Bot& bot, const EnemyHero& h) : o(host), b(bot), hero(h) {}
    uint8_t* st() { return b.death->st; }
    void Note(uint32_t, uint32_t) override {}
    bool Machine() override { return true; }
    bool HitPaused() override { return msm2::hitpause::IsPaused(b.pause) || b.queuedShare > 0.0f || b.awaitShare; }
    uint32_t Xorshift() override { return uint32_t(o.rng_()); }
    bool Config() override { return true; }
    const uint8_t* DeathMods(uint32_t* count) override { return *count = 0, nullptr; }
    uint8_t* Mover() override { return b.death->mover; }
    bool Movable() override { return true; }
    void AnimStart() override { msm2::bot::DeathAnimStart(st(), true, *this); }
    uint32_t DamagerId(const uint8_t*) override { return b.packet.damager; }
    void HitReactPose(const float[3], uint32_t) override {}
    const uint8_t* Component(uint32_t) override { return nullptr; }
    const uint8_t* Instance(int32_t handle) override {
        const ag::Instance* in = handle > 0 ? b.graph.current() : nullptr;
        if (!in) return nullptr;
        std::memcpy(inst, &b.death->cls, 4);
        std::memcpy(inst + 0x3f4, &in->phase, 4);
        std::memcpy(inst + 0x400, &in->duration, 4);
        return inst;
    }
    float EventRange(const uint8_t*, uint32_t event) override { return b.graph.eventTime(*b.graph.current(), event); }
    float EventTime(uint32_t event) override {
        const ag::Instance* in = b.graph.current();
        return in ? b.graph.eventTime(*in, event) : -1.0f;
    }
    void RootBetween(const uint8_t*, float t0, float t1, float t[3]) override {
        const Vec3 v = b.graph.rootMotion(*b.graph.current(), t0, t1).t;
        t[0] = v.x, t[1] = v.y, t[2] = v.z;
    }
    const uint8_t* Transform() override {
        std::memcpy(xf, &b.world, 0x40);
        const float one[3] = {1.0f, 1.0f, 1.0f};
        std::memcpy(xf + 0x70, one, sizeof one);
        return xf;
    }
    bool CanScale(const uint8_t*) override { return false; }
    uint32_t AddScaler(int32_t, float, float, float) override { return 0; }
    uint32_t HitPause(float duration, const float[3]) override {
        if (duration > b.queuedShare) b.queuedShare = duration;
        return 1;
    }
    void PauseShare() override {
        if (hero.share) b.queuedShare = hero.share->take(b.ped);
        b.awaitShare = !(b.queuedShare > 0.0f);
    }
    void DirectionTags() override {
        const uint8_t* block = st() + msm2::bot::kDsParams + msm2::bot::kDpDir;
        const float dir[3] = {DefGet<float>(block, 0), 0.0f, DefGet<float>(block, 8)};
        const float facing[3] = {b.world.r[2].x, b.world.r[2].y, b.world.r[2].z};
        b.graph.graph().SetTag(msm2::bot::kTagHitDirection, msm2::bot::HitDirection(dir, facing, (block[0x1c] & 1) != 0, (block[0x1c] & 2) != 0, false));
    }
    void SetTag(uint32_t tag, uint32_t value) override { b.graph.graph().SetTag(tag, value); }
    uint32_t Tag(uint32_t tag) override { return b.graph.graph().Tag(tag); }
    int32_t Request(uint32_t cls, float blend) override {
        if (!o.anim_.data->classes.count(cls)) return 0;
        b.graph.request(cls, blend);
        b.graph.advance(0.0f);
        b.death->cls = cls;
        return 1;
    }
    void SetRate(float rate) override { b.graph.graph().SetRate(rate, 0); }
    void SetTime(float time) override { b.graph.graph().SetLayerTime(0, time); }
    bool NearEnd(float time) override { return b.graph.graph().NearEnd(time, 0); }
    void PopToMotion(const uint8_t*) override {}
    void Turn(uint32_t) override {}
    void SetTransform(const Mat4& m) override { b.world = m; }
    void WebBlanket(uint32_t, uint32_t) override {}
    bool Scaler() override { return false; }
    void ScalerDelta(float[3]) override {}
    void RootDelta(float q[4], float t[3]) override {
        const msm2::pose::Root r = b.graph.frameRoot();
        q[0] = r.q.x, q[1] = r.q.y, q[2] = r.q.z, q[3] = r.q.w;
        t[0] = r.t.x, t[1] = r.t.y, t[2] = r.t.z;
    }
    void Move(const float delta[3], const float facing[3], float) override {
        const Vec3 p = Pos(b.world) + Vec3{delta[0], delta[1], delta[2]};
        Mat4 m = b.world;
        m.r[2] = {facing[0], facing[1], facing[2], 0.0f};
        b.world = Upright(m);
        SetPos(b.world, p);
    }
    void DefaultMove(float) override { SetPos(b.world, RootStep(b.world, b.graph.frameRoot())); }
};

// BotStateDeathAnimLocal's gate (msm2::bot::DeathLocalGate, oracle-checked): what holds GTA's ragdoll until the clip's AnimRagdollEvent.
// STAND-INS: GTA's ragdoll is always there and ready (the component of the game state's +0xe0, 0x32beec0); no component 0xbae3b20; the actor's transform
// flags (+0x5f, +0x8e) clear; the bot is dead (deathAnim runs for a ped the hit killed).
struct HostEnemies::DeathGate final : msm2::bot::DeathLocalEnv {
    Bot& b;
    uint8_t health[0x110] = {};
    explicit DeathGate(Bot& bot) : b(bot) {}
    bool Component(uint32_t) override { return false; }
    const uint8_t* Game() override { return b.death->st; }
    bool Gone() override { return b.graph.current() == nullptr; }
    const uint8_t* Health() override { return health; }
    bool Dead() override { return true; }
    float AnimTime() override { return b.graph.current()->Time(); }
    bool NearEnd(float time) override { return b.graph.graph().NearEnd(time, 0); }
    bool Ragdoll() override { return true; }
    const uint8_t* Transform() override { return nullptr; }
    bool RagdollReady() override { return true; }
};

// The death animation 0x4b4fa0 (msm2::bot::DeathAnim, oracle-checked) on the host's bot, as BehaviorBotReactGraph vf15 0x4a9080 calls it for a dead bot whose
// synced reaction did not start: (behavior, the slot, hit, 0, 0, 0). What it asks of the game:
//  - The slot: the packet image of the react context with the damager (+0x298) and the move (+0x29c: 1 for a hit by a melee move, which raises the knockback
//    level to 5) and no attack reaction node (+0x2c8: the slot is the synced reaction's). The packet's HitDirection is left zero, as dev/kill-2's is at its
//    kill (frame 3719: the behavior's copy +0x274), so the direction is the one from the hero to the bot.
//  - The params: the ported constructor 0x823380 (msm2::bot::DeathParamsInit). The packet's vf15(n) is "member n is set" (0x11 KineticMultiplier, 0x22
//    HitDirection: the params' turn flag), answered from the host packet's member bits.
//  - The bot's graph has a class: the hunter's graph data. The WAMTarget's flags: the react context's.
//  - STAND-INS, answered as the take's hunter: no lock, no component on the damager (0xaeadbc0) or the bot (0xb8792d0, 0xb87a210, 0xb877d70); the
//    params' fill from the packet (0x32f1da0: the HitDirection block, the packet's custom anim and hit pause time) is not run.
// The state it starts is the ported BotStateDeathAnimGame (DeathEnv) with BotStateDeathAnimLocal's gate (DeathGate); frame()'s HitReact phase runs its
// Update, and GTA's ragdoll takes the ped the frame after the gate passed (dev/kill-2, frames 3722 .. 3748: React_Knockdown's first Front clip, event at
// 0.42 s), with the motion it has (STAND-IN for BotStateRagdollGame). False: no class (a bot in the air, a graph without the classes): the generic death follows.
bool HostEnemies::deathAnim(Bot& b, const EnemyHero& hero, const msm2::bot::ReactContext& ctx) {
    struct Env final : msm2::bot::DeathAnimEnv {
        const HostEnemies& o;
        const Bot& b;
        const EnemyHero& hero;
        uint32_t flags;
        uint8_t out[msm2::bot::kDeathParamsSize] = {};
        Env(const HostEnemies& host, const Bot& bot, const EnemyHero& h, uint32_t f) : o(host), b(bot), hero(h), flags(f) {}
        const uint8_t* Lock() override { return nullptr; }
        const uint8_t* Health() override { return nullptr; }
        bool Dead(const uint8_t*) override { return true; }
        void ParamsInit(uint8_t* params) override {
            std::memset(params, 0, msm2::bot::kDeathParamsSize);
            msm2::bot::DeathParamsInit(params);
        }
        bool HasClass(uint32_t c) override { return o.anim_.data->classes.count(c) != 0; }
        const uint8_t* LastPacket() override { return nullptr; }
        bool Valid(const uint8_t*) override { return true; }
        void ParamsPacket(uint8_t* params, const uint8_t*) override { std::memset(params + msm2::bot::kDpDir, 0, 12); }
        uint32_t TargetFlags() override { return flags; }
        const uint8_t* Damager(const uint8_t* slot) override { return slot; }
        void BotPosition(float p[3]) override { p[0] = b.world.r[3].x, p[1] = b.world.r[3].y, p[2] = b.world.r[3].z; }
        void Position(const uint8_t*, float p[3]) override { p[0] = hero.world.r[3].x, p[1] = hero.world.r[3].y, p[2] = hero.world.r[3].z; }
        bool IsKnockback(const uint8_t*) override { return false; }
        bool PacketFlag(const uint8_t*, uint32_t member) override { return (b.packet.set >> member) & 1; }
        const uint8_t* Actor(uint32_t) override { return out; }
        bool ActorHas(const uint8_t*, uint32_t) override { return false; }
        uint64_t Handle(uint32_t handle) override { return handle; }
        void SetState(const uint8_t* params) override { std::memcpy(out, params, sizeof out); }
        void Phase() override {}
    } env(*this, b, hero, ctx.at<uint32_t>(msm2::bot::ReactContext::kTargetFlags));
    uint8_t slot[0x2e8] = {};
    std::memcpy(slot, ctx.b + msm2::bot::ReactContext::kPacket, 0x298);
    std::memset(slot + 0x1e8, 0, 12);
    std::memcpy(slot + 0x298, &b.packet.damager, 4);
    const uint32_t moveHandle = b.move ? 1u : 0u;
    std::memcpy(slot + 0x29c, &moveHandle, 4);
    if (!msm2::bot::DeathAnim(slot, 0, false, 0, 0, env)) return false;
    ++deathAnims_;
    b.reactName = 0;
    b.joined = false;
    b.endRagdoll = true;
    b.pinned = false;
    b.flung = false;
    b.clipIdx = 0;
    b.clipT = 0.0f;
    b.ragdollDue = false;
    b.death = std::make_unique<Bot::Death>();
    DeathEnv state(*this, b, hero);
    msm2::bot::DeathAnimEnter(b.death->st, env.out, state);
    msm2::bot::DeathLocalEnter(b.death->local, uint32_t(rng_()));
    if (!b.death->cls) throw std::logic_error("enemy: a death animation without a class of the bot's graph");
    b.clips = {{b.death->cls, -1.0f}};
    b.phase = Bot::Phase::HitReact;
    return true;
}

// BehaviorBotReactGraph's generic hit react (msm2::bot::GenericReact: 0x4b1060, 0x4b5c70, 0x4b55e0, oracle-checked) on the host's bot: what a living bot
// plays when its synced reaction's start kept it out. Near the ground (within 1 m, this frame's fall counted) BotStateHitReactGame with React_Knockback
// (React_Knockdown at level 5; the move's own react class for a light hit of a synced move on a bot that is not down), else BotStateKnockUp with
// React_AirDefault: a rise of 0.4 m in 0.2 s (one draw in 0.85 .. 1.15 for both), 0.4 m down in 0.45 s, 0.5 m away from the hero.
//  - The slot: the packet's words, the damager, a move handle. OURS: its level (+0x2a4) is the packet's KnockbackLevel, its type (+0x2a0), +0x13c and
//    hit type (+0x140) 0, no custom HitPauseTime or anim class beyond the host packet's custom data, no parry data.
//  - The move: the host's image; "has a synced application" as StartEnv asks it. OURS: an image without a class block (+0x98) has no react class.
//  - OURS: the packet's direction block (0x32cf5c0) is left as constructed; the mover's height is the ray of heightOff and its clock BotMoverGround's
//    (below 0 for a bot in the air: the air react's direction is flattened only for a bot that has stood on the ground for 0.1 s), its velocity
//    the bot's; the actor's rate 1; the WAMTarget has no object of its own to answer "near the ground"; the config's flag 0x3eeea0 no; the draw is the
//    host's generator.
//  - Not hosted (no-ops): the wall reaction 0x4aecf0, the behavior's phase, 0x4b1810, 0x4b1350, the held object.
// The ground react's state is MSM2's BotStateHitReactGame (hitReactEnter, HitReactState: OnEnter 0x843cf0 with vf28 0x843fe0, Update 0x3300690, vf12, vf7, all
// ported); BotStateKnockUp is the other ported state (knockUpEnter, KnockUpState).
bool HostEnemies::genericReact(Bot& b, const EnemyHero& hero, const msm2::bot::ReactContext& ctx, float dt) {
    struct Env final : msm2::bot::GenericReactEnv {
        HostEnemies& o;
        const Bot& b;
        const EnemyHero& hero;
        float dt;
        uint8_t move[0xd8] = {}, noClass[0x28] = {}, target[0x110] = {}, mover[0x700] = {}, xf[0x80] = {}, behavior[0x4c0] = {};
        uint8_t params[msm2::bot::kHitReactParamsSize] = {};
        bool knockUp = false;
        Env(HostEnemies& host, const Bot& bot, const EnemyHero& h, float frameDt, uint32_t flags) : o(host), b(bot), hero(h), dt(frameDt) {
            std::memcpy(target + 0x108, &flags, 4);
            BotMoverGround(mover, b.airborne, o.heightOff(b));
            std::memcpy(xf + 0x20, &hero.world.r[2], 12);
            const float one = 1.0f;
            std::memcpy(xf + 0x78, &one, 4);
            if (b.move) {
                std::memcpy(move, b.move, sizeof move);
                if (!DefGet<const uint8_t*>(move, 0x98)) {
                    const uint8_t* none = noClass;
                    std::memcpy(move + 0x98, &none, 8);
                }
            }
        }
        void HitReactInit(uint8_t* p) override {
            std::memset(p, 0, msm2::bot::kHitReactParamsSize);
            msm2::bot::HitReactParamsInit(p);
        }
        void KnockUpInit(uint8_t* p) override {
            std::memset(p, 0, msm2::bot::kKnockUpParamsSize);
            msm2::bot::KnockUpParamsInit(p);
        }
        void PacketDirection(uint8_t*, const uint8_t*) override {}
        void Custom(const uint8_t*, uint32_t hash, uint8_t* out) override { b.packet.ReadCustom(hash, out, 4); }
        const uint8_t* Move(uint32_t) override { return b.move ? move : nullptr; }
        bool MoveSynced(const uint8_t*) override {
            if (!hero.objects) return false;
            const uint8_t* props = (b.move[0x1b8] & 4) ? b.move + 0x138 : DefGet<const uint8_t*>(b.move, 0x90) + 0x268;
            const uint8_t* app = DefGet<const uint8_t*>(props, 0x28);
            return app && hero.objects->isA(app, 0x65f62a4b);
        }
        const uint8_t* Damager(uint32_t) override { return xf; }
        void Position(const uint8_t*, float out[3]) override { out[0] = hero.world.r[3].x, out[1] = hero.world.r[3].y, out[2] = hero.world.r[3].z; }
        void BotPosition(float out[3]) override { out[0] = b.world.r[3].x, out[1] = b.world.r[3].y, out[2] = b.world.r[3].z; }
        const uint8_t* Transform(const uint8_t*) override { return xf; }
        const uint8_t* Target() override { return target; }
        bool TargetNearGround(const uint8_t*, float, bool*) override { return false; }
        bool HasClass(uint32_t cls) override { return o.anim_.data->classes.count(cls) != 0; }
        bool Parry(const uint8_t*, bool*) override { return false; }
        uint64_t Handle(uint32_t handle) override { return handle; }
        const uint8_t* Mover() override { return mover; }
        void MoverVelocity(float out[3]) override { out[0] = b.vel.x, out[1] = b.vel.y, out[2] = b.vel.z; }
        float ActorRate() override { return 1.0f; }
        double FrameTime() override { return double(dt); }
        uint32_t Xorshift() override { return uint32_t(o.rng_()); }
        bool ConfigFlag() override { return false; }
        void SetState(bool up, const uint8_t* p) override {
            knockUp = up;
            std::memcpy(params, p, up ? msm2::bot::kKnockUpParamsSize : msm2::bot::kHitReactParamsSize);
        }
        void Started(const uint8_t*, uint32_t, uint32_t) override {}
        bool ReleaseHeld() override { return false; }
        void Settled() override {}
        void WallReaction(const uint8_t*, Wall) override {}
        int32_t FlagIndex(uint32_t i) override {
            static const int32_t kBits[6] = {1, 16, 32, 110, 101, 140};  // the exe's file image, 0x991f460
            return kBits[i];
        }
    } env(*this, b, hero, dt, ctx.at<uint32_t>(msm2::bot::ReactContext::kTargetFlags));
    uint8_t slot[0x2e8] = {};
    std::memcpy(slot, ctx.b + msm2::bot::ReactContext::kPacket, 0x298);
    std::memset(slot + 0x1e8, 0, 0x30);
    std::memcpy(slot + 0x298, &b.packet.damager, 4);
    const uint32_t moveHandle = b.move ? 1u : 0u;
    std::memcpy(slot + 0x29c, &moveHandle, 4);
    const int32_t level = b.packet.knockback;
    std::memcpy(slot + 0x2a4, &level, 4);
    if (!msm2::bot::GenericReact(env.behavior, slot, 0, env)) return false;
    b.reactName = 0;
    b.joined = false;
    b.driven = b.rooted = false;
    b.death.reset();
    b.hitReact.reset();
    b.wallFlop.reset();
    b.pinned = false;
    b.flung = false;
    b.ragdollDue = false;
    const uint8_t* p = env.params;
    if (env.knockUp) {
        ++genericAir_;
        knockUpEnter(b, hero, p);
        return true;
    }
    ++genericGround_;
    hitReactEnter(b, hero, p);
    return true;
}

void HostEnemies::moveStart(int ped, const msm2::melee::DamagePacket& packet, const uint8_t* move) {
    ++starts_;
    auto& b = bots_[ped];
    if (!b) b = std::make_unique<Bot>(ped, anim_);
    b->packet = packet;
    b->move = move;
    b->joined = false;
    b->guestClass = 0;
    // A new move's hit: the bot keeps its reaction until the move's join, where it takes the new synced reaction.
    b->pending = true;
    if (!world_) throw std::logic_error("enemy: a hit before the first enemy frame");
    if (!b->taken) {
        world_->takePed(ped);
        b->sink = world_->pedClips(ped);
        b->world = world_->pedMatrix(ped);
        b->taken = true;
    }
    // The react graph's DamageIncoming run (0x4c7390) on the packet's arrival.
    msm2::bot::ReactContext ctx;
    context(ctx, *b, hero_, false);
    ReactWorldOf rw(*b, now_, false);
    const msm2::bot::ReactResult r = react_.Incoming(ctx, rw);
    if (r.synced) throw std::logic_error("enemy: a synced reaction on DamageIncoming is not hosted");
    if (r.response) {
        EndTense(*b);
        b->fight = true;
        ++responses_;
        b->phase = Bot::Phase::Done;
    } else if (r.attack) {
        EndTense(*b);
        startReaction(*b, *r.attack, hero_);
    }
}

// The wall stick: MSM2's BotStateWallStuck (wallstuck.h: the ported state over this bot's graph, body and World) entered with the request BehaviorBotReactGraph's
// builder made (0x4bd5f0, hosted in webshooter.cpp). The state's kill event (its OnEnter's: Type 22, kKill, IsWebBlanket) is World::hitPed's final blow: the ped stays
// the bot's until it leaves the world. The graph's tags the wall classes' variants are keyed by (kDirection, kUprightStyle) are set by the state's own call of the
// bot's hit react component (wallstuck.h: the ported 0x69cb80 / 0x69cfd0).
void HostEnemies::webWall(int ped, const uint8_t* request) {
    if (!world_) throw std::logic_error("enemy: a wall stick before the first enemy frame");
    auto& b = bots_[ped];
    if (!b) b = std::make_unique<Bot>(ped, anim_);
    if (!b->taken) {
        world_->takePed(ped);
        b->sink = world_->pedClips(ped);
        b->world = world_->pedMatrix(ped);
        b->taken = true;
    }
    EndTense(*b);
    b->pending = b->joined = false;
    b->move = nullptr;
    b->clips.clear();
    b->hitReact.reset();
    b->wallFlop.reset();
    b->endRagdoll = false;
    b->pinned = true;
    b->phase = Bot::Phase::HitReact;
    b->wall = std::make_unique<HostWallStuck>(b->graph, *world_, ped, b->world, anim_.orientationJoint);
    b->wall->enter(request, b->vel);
    b->vel = {};
    if (b->wall->takeKill()) world_->hitPed({ped, 100.0f, 0, 0.0f});
}

// A ped webbed away from a wall: the web status sends the bot a StatusWebbedImpact event (react type 5, hash 0xda8cf860: dev/webshot-4 / 5, the hunter at the wall, where
// the react graph's run answers with BotStateHitReactGame two frames before the wall stick), which the hunter's hit react config answers with AR_Knockback
// {ReactDriverName React_ImpactWeb, Distance 1.5, ApplyImpactDirection}. Here the react graph's DamageImpact run picks the node on a packet of that hash and the bot plays
// it as its other clip reactions (startClipReaction: the driver with its root motion; BotStateKnockback's Distance and impact direction are not ported), facing the
// shooter. No take has the reaction without a wall (the takes' other webbed bot is of a type whose graph does not react to webs).
bool HostEnemies::webImpact(int ped, const Vec3&) {
    if (!world_) throw std::logic_error("enemy: a web impact before the first enemy frame");
    constexpr uint32_t kStatusWebbedImpact = 0xda8cf860;
    auto& slot = bots_[ped];
    const bool fresh = !slot;
    if (fresh) slot = std::make_unique<Bot>(ped, anim_);
    Bot& b = *slot;
    if (!fresh && b.phase != Bot::Phase::Waiting && b.phase != Bot::Phase::Done && b.phase != Bot::Phase::Tense) return false;  // the bot is in a reaction of the hero's: that one stays
    const msm2::melee::DamagePacket kept = b.packet;
    b.packet = {};
    b.packet.type = 0;
    b.packet.damageHash = kStatusWebbedImpact;
    const uint8_t special[2] = {1, 5};  // CustomDamageSpecialReact: StatusWebbedImpact (dev/webshot-4: hr_kind answers 5 for this event)
    b.packet.SetCustom(kCustomSpecialReact, special, sizeof special);
    if (!b.taken) b.world = world_->pedMatrix(ped);
    msm2::bot::ReactContext ctx;
    context(ctx, b, hero_, true);
    ReactWorldOf rw(b, now_, true);
    const msm2::bot::ReactResult r = react_.Impact(ctx, rw);
    if (!r.attack || r.synced || r.response) {
        b.packet = kept;
        if (fresh) bots_.erase(ped);
        return false;
    }
    if (!b.taken) {
        world_->takePed(ped);
        b.sink = world_->pedClips(ped);
        b.taken = true;
    }
    b.pending = b.joined = false;
    b.move = nullptr;
    // The third hit's reaction takes the bot from its StandToTense (dev/webopen-1 3444: HitReactGame 33 frames into the clip) and its heading snaps to the shooter: the
    // three takes' bots (webshot-4 3998, webshot-5 4119, webopen-1 3444) are within 5 degrees of him on the HitReactGame's first frame, after 74, 70 and 60 degrees of the
    // clip's turn. [ours] the snap is the remaining turn (no function of it was read; the clip's own turn scaled to the shooter's angle ends there as well).
    if (b.phase == Bot::Phase::Tense) {
        const Vec3 to = Pos(hero_.world) - Pos(b.world);
        if (to.x * to.x + to.z * to.z > 1e-6f) {
            const Vec3 pos = Pos(b.world);
            b.world = Upright([&] {
                Mat4 m = b.world;
                m.r[2] = {to.x, 0.0f, to.z, 0.0f};
                return m;
            }());
            SetPos(b.world, pos);
        }
    }
    EndTense(b);
    startReaction(b, *r.attack, hero_);
    // The effect's start (StatusEffectWebbed OnEnter 0x16c62c0, at 0x16c702c) requests React_Webbed_Partial, the layer-3 arm pose the webbed bot holds (dev/webopen-1 583: the
    // request in the frame of the HitReactGame; the third hit of dev/webshot-4 / 5 likewise, at the wall too). It stays on the graph while the bot is the host's.
    b.graph.request(ClassHash(*anim_.data, "React_Webbed_Partial"), -1.0f);
    ++picks_[msm2::wam::Crc32Name("React_Webbed_Partial")];
    return true;
}

// The first web hit on a bot that has not noticed the hero: MSM2's BehaviorConfirming (OnEnter 0x501e90; also 0x503f90, 0x504660) starts BotStatePlayAnim with the class StandToTense
// at a random speed 0.9 + 0.3 u (u the 24-bit draw, 0x3299999d and 0x3f666666) and blend -1 (dev/webopen-1 3411, dev/webshot-4 3962, dev/webshot-5 4083: the same frame as the hit
// or two after, speeds 0.905 / 1.164 / 1.158). The class's clip group is picked by the graph's kDirection: the five turns of the unarmed thug (c000, r090, r180, l090, l180).
// OURS: what sets that tag is not read (BotStatePlayAnim's OnEnter 0x330c920 sets none); the three takes show the 180 turns for a shooter 144, 136 and 144 degrees off the bot's
// front, toward him, so the host picks the turn nearest the shooter's angle (the boundaries at 45 and 135 degrees) and the grip style neutral (the unarmed clips). The clip's root
// motion turns the bot (dev/webshot-4: 3 degrees a frame at the steadiest, 74 degrees by the third hit's reaction). The state holds to the clip's end; a second web hit finds the
// ped aware and does nothing (the takes: no state at taps 2); the third (the effect) hands over to webImpact's reaction. After the clip GTA's AI has the ped (it has been hit:
// aware, so in the fight as the World has it).
bool HostEnemies::webTense(int ped, const Vec3& shooter) {
    if (!world_) throw std::logic_error("enemy: a web tense before the first enemy frame");
    auto& slot = bots_[ped];
    const bool fresh = !slot;
    if (fresh) slot = std::make_unique<Bot>(ped, anim_);
    Bot& b = *slot;
    if (!fresh && b.phase != Bot::Phase::Waiting && b.phase != Bot::Phase::Done) return false;
    if (!b.taken) {
        b.world = world_->pedMatrix(ped);
        world_->takePed(ped);
        b.sink = world_->pedClips(ped);
        b.taken = true;
    }
    b.pending = b.joined = false;
    b.move = nullptr;
    const Vec3 front{b.world.r[2].x, 0.0f, b.world.r[2].z}, right{b.world.r[0].x, 0.0f, b.world.r[0].z};
    const Vec3 to = shooter - Pos(b.world);
    // Toward the matrix' first row positive: MSM2's axes are right handed (x right of a viewer looking along -z), so that row is the bot's LEFT when it faces +z, and the
    // West clips turn toward it (dev/webshot-4: the yaw grew toward r[0] with the shooter on that side; the baked l180 turns that way, r180 away).
    const float angle = std::atan2(to.x * right.x + to.z * right.z, to.x * front.x + to.z * front.z) * 57.29578f;
    const float a = std::fabs(angle);
    const uint32_t direction = a < 45.0f ? kDirectionNorth : a < 135.0f ? (angle > 0.0f ? kDirectionWest : kDirectionEast) : (angle > 0.0f ? kDirectionSouthWest : kDirectionSouthEast);
    b.graph.graph().SetTag(kTagDirection, direction);
    b.graph.graph().SetTag(kTagGripStyle, kGripStyleNeutral);
    constexpr uint32_t kScaleBits = 0x3299999d, kBaseBits = 0x3f666666;  // the requester's constants: 0.3 / 2^24 and 0.9
    float scale, base;
    std::memcpy(&scale, &kScaleBits, 4);
    std::memcpy(&base, &kBaseBits, 4);
    const float speed = float(rng_() & 0xffffffu) * scale + base;
    b.graph.request(ClassHash(*anim_.data, "StandToTense"), -1.0f);
    b.graph.advance(0.0f);
    b.graph.graph().SetRate(speed, 0);
    // OURS, from the takes: the natural StandToTense turns end facing the hero (dev/webshot-4 5167: needed 80 degrees, turned 79; 3679 needed 83, turned 83; heading 0, 1 and -8
    // off the hero 99 frames on), though the clip's own turn is a fixed amount: the turn is scaled to the angle the shooter is off (a variant that turns at all, in his direction).
    b.tenseWarp = 1.0f;
    if (const ag::Instance* in = b.graph.current(); in && in->duration > 0.0f) {
        constexpr int kPieces = 16;
        float total = 0.0f;
        for (int i = 0; i < kPieces; ++i) {
            Mat4 m = At0();
            const auto step = b.graph.rootMotion(*in, in->duration * float(i) / kPieces, in->duration * float(i + 1) / kPieces);
            RootStep(m, {step.q, {0.0f, 0.0f, 0.0f}});
            total += std::atan2(m.r[2].x, m.r[2].z) * 57.29578f;
        }
        if (std::fabs(total) >= 20.0f && total * angle > 0.0f) b.tenseWarp = std::fmin(std::fabs(angle / total), 1.5f);
    }
    ++picks_[msm2::wam::Crc32Name("StandToTense")];
    b.clips.clear();
    b.death.reset();
    b.hitReact.reset();
    b.wallFlop.reset();
    b.endRagdoll = b.flung = b.pinned = false;
    b.phase = Bot::Phase::Tense;
    return true;
}

SyncedActor* HostEnemies::syncBegin(int ped, uint32_t guestClass, uint32_t direction) {
    if (!world_) throw std::logic_error("enemy: a synced move before the first enemy frame");
    auto& b = bots_[ped];
    if (!b) b = std::make_unique<Bot>(ped, anim_);
    if (!b->taken) {
        world_->takePed(ped);
        b->sink = world_->pedClips(ped);
        b->world = world_->pedMatrix(ped);
        b->taken = true;
    }
    EndTense(*b);
    b->pending = b->joined = b->pinned = false;
    b->move = nullptr;
    b->vel = {};
    b->guestClass = guestClass;
    if (direction) b->graph.graph().SetTag(0x4548da6, direction);  // kDirection: the guest's clip of the pair
    b->graph.request(guestClass, 0.0f);
    b->graph.advance(0.0f);
    b->actor = std::make_unique<GraphActor>(uint32_t(ped), b->graph.graph(), anim_.clips, anim_.rig);
    b->actor->setActorMatrix(b->world);
    b->actor->setObject(b->world, {1.0f, 1.0f, 1.0f});
    b->phase = Bot::Phase::Managed;
    return b->actor.get();
}

void HostEnemies::syncPlace(int ped, const Mat4& world) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || !(it->second->phase == Bot::Phase::Managed || (it->second->driven && it->second->phase == Bot::Phase::Synced))) return;
    Bot& b = *it->second;
    b.placedBefore = b.world;
    b.world = world;
    b.actor->setActorMatrix(world);
    b.actor->setObject(world, {1.0f, 1.0f, 1.0f});
}

// The fly back a synced throw's release leads to in the react graph: the BotReactSyncedThrowNodeDef whose
// ReactDriverName (+0xa0) is the guest class, its OnRelease plug's connection. Null without one.
const msm2::wam::GraphNode* HostEnemies::throwFlyBack(uint32_t guestClass) const {
    using msm2::wam::Crc32Name;
    for (const msm2::wam::GraphNode& n : reactData_.nodes) {
        if (n.cls != Crc32Name("BotReactSyncedThrowNodeDef")) continue;
        if (Crc32Name(DefString(n.def, 0xa0).c_str()) != guestClass) continue;
        if (const msm2::wam::GraphNode* fly = flyBackOf(DefGet<uint64_t>(n.def, msm2::bot::ReactGraph::kSyncedOnRelease + 8))) return fly;
    }
    return nullptr;
}

// The BotReactFlyBackNodeDef an output plug is connected to. Null without one.
const msm2::wam::GraphNode* HostEnemies::flyBackOf(uint64_t plug) const {
    for (const auto& [from, to] : reactData_.conns) {
        if (from != plug) continue;
        for (const msm2::wam::GraphNode& t : reactData_.nodes) {
            if (t.cls != msm2::wam::Crc32Name("BotReactFlyBackNodeDef")) continue;
            for (uint32_t i = 0; i < t.plugCount; ++i)
                if (reactData_.plugs[t.firstPlug + i].id == to) return &t;
        }
    }
    return nullptr;
}

// BotReactFlyBackNodeDef's executor 0x4b30c0 (msm2::bot::FlyBack, oracle-checked) on the host's bot: BotStateFlung's params for a fly back along dir.
// What it asks of the game, and what the host answers:
//  - The slot: the packet's Type, DamageHash and damager, a move handle; its +0x2d0 / +0x2dc (the plug the node was reached through) name the node's
//    ContinueSyncedReact plug when the reaction follows the bot's synced reaction (OURS: the react graph's run does not keep the plug).
//  - The params: the ported constructor 0x832d70. The node's data and arrays: the react graph's snapshot. The draws: the host's generator.
//  - The base direction 0x4afdd0 by the node's BaseDirectionType: not ported. OURS: dir (the callers': away from the hero on the ground plane; a web throw's).
//  - OURS, answered as "none": the hit react component's impact record (no impact point, direction or target: the launch is not aimed), the target bias
//    0x4af390 (no redirect toward another enemy), the kinetic component 0xb2624b0 and the packet's KineticMultiplier (the launch is the node's OutgoingSpeed, not
//    lerped to OutgoingSpeedMax), the damager's components (0xb6b33c0's speed scale, 0xb1e7120), the bot's component 0xae12cc0, the config's flag 0x3eeea0, a
//    BotStateFlung already running (RetainPreviousVelocityOnRepeatedDamage keeps nothing), the hit react data's +0xa2 (0), the slot's +0x2a0.
//  - Not hosted (no-ops): the wall reaction 0x4aecf0, the effect 0x4aeac0, the params' actor fill 0x833490, 0x832ff0, the behavior's phase and flag bits.
void HostEnemies::flyBack(Bot& b, const msm2::wam::GraphNode& fly, const Vec3& dir, bool continues, uint8_t* params) {
    struct Env final : msm2::bot::FlyBackEnv {
        HostEnemies& o;
        const Bot& b;
        Vec3 dir;
        bool continues;
        uint8_t* out;
        uint8_t synced[0x100] = {}, mover[0x700] = {}, hitReact[0x100] = {};
        Env(HostEnemies& host, const Bot& bot, const Vec3& d, bool c, uint8_t* p) : o(host), b(bot), dir(d), continues(c), out(p) {}
        void Note(uint32_t) override {}
        void Started(const uint8_t*, uint32_t, uint32_t) override {}
        const uint8_t* SyncedState() override { return continues ? synced : nullptr; }
        const uint8_t* Damager(const uint8_t* slot) override { return slot; }
        const uint8_t* Mover() override { return mover; }
        const uint8_t* Move(uint32_t) override { return b.move; }
        void ParamsInit(uint8_t* p) override {
            std::memset(p, 0, msm2::bot::kFlungParamsSize);
            msm2::bot::FlungParamsInit(p);
        }
        const uint8_t* HitReactData() override { return hitReact; }
        const uint8_t* Component(uint32_t) override { return nullptr; }
        const uint8_t* DamagerComponent(const uint8_t*, uint32_t) override { return nullptr; }
        bool PacketFlag(const uint8_t*, uint32_t member) override {
            if (member == 0x11 && ((b.packet.set >> member) & 1)) throw std::logic_error("enemy: a packet with a KineticMultiplier (the host's packet does not carry its value)");
            return (b.packet.set >> member) & 1;
        }
        void BaseDirection(uint32_t, const uint8_t*, const uint8_t*, float d[3]) override { d[0] = dir.x, d[1] = dir.y, d[2] = dir.z; }
        uint64_t DamagerHandle(const uint8_t*) override { return b.packet.damager; }
        const uint8_t* Impact() override { return nullptr; }
        const uint8_t* ImpactTarget(const uint8_t*) override { return nullptr; }
        void Position(const uint8_t*, float p[3]) override { p[0] = p[1] = p[2] = 0.0f; }
        void ImpactPoint(const uint8_t*, float p[3]) override { p[0] = p[1] = p[2] = 0.0f; }
        void ImpactDirection(const uint8_t*, float p[3]) override { p[0] = p[1] = p[2] = 0.0f; }
        void BotPosition(float p[3]) override { p[0] = b.world.r[3].x, p[1] = b.world.r[3].y, p[2] = b.world.r[3].z; }
        const uint8_t* DamagerAbility(const uint8_t*) override { return nullptr; }
        float AbilityScale(const uint8_t*) override { return 1.0f; }
        uint32_t Xorshift() override { return uint32_t(o.rng_()); }
        // 0x3098730: an array field's elements, a pointer or (negative) an offset from the field.
        const uint8_t* Array(const uint8_t* field) override {
            const int64_t v = DefGet<int64_t>(field, 0);
            return v < 0 ? field + int32_t(v) : reinterpret_cast<const uint8_t*>(v);
        }
        bool FlungVelocity(float[3]) override { return false; }
        uint32_t Custom(const uint8_t*, uint32_t hash) override {
            uint32_t v = 0;
            return b.packet.ReadCustom(hash, &v, 4) ? v : 0u;
        }
        bool TargetBias(float[3], const uint8_t*, const float[3], const uint8_t*, bool, float) override { return false; }
        uint64_t Handle(uint32_t handle) override { return handle; }
        uint64_t Entity(const uint8_t*) override { return b.packet.damager; }
        bool ConfigFlag() override { return false; }
        void ParamsActor(uint8_t*) override {}
        void RailingPoint(float p[3]) override { p[0] = p[1] = p[2] = 0.0f; }
        void SetState(const uint8_t* p) override { std::memcpy(out, p, msm2::bot::kFlungParamsSize); }
        void Effect(const uint8_t*, uint32_t, uint32_t, uint32_t) override {}
        void WallReaction(const uint8_t*, const float[3], float) override {}
        void Predict(const uint8_t*, float) override {}
        int32_t FlagIndex(uint32_t i) override {
            static const int32_t kBits[7] = {1, 16, 32, 110, 101, 140, 3};  // the exe's file image, 0x991f460
            return kBits[i];
        }
    } env(*this, b, dir, continues, params);
    const float height = heightOff(b);
    BotMoverGround(env.mover, b.airborne, height);
    const float ground = Pos(b.world).y - height;
    std::memcpy(env.mover + 0x6b0, &ground, 4);
    uint8_t slot[0x2e8] = {};
    std::memcpy(slot + 0x13c, &b.packet.type, 4);
    std::memcpy(slot + 0x1cc, &b.packet.damageHash, 4);
    std::memcpy(slot + 0x298, &b.packet.damager, 4);
    const uint32_t moveHandle = b.move ? 1u : 0u;
    std::memcpy(slot + 0x29c, &moveHandle, 4);
    if (continues) {
        std::memcpy(slot + 0x2d0, fly.def + 0x88, 8);
        slot[0x2dc] = 1;
    }
    msm2::bot::FlyBack(b.behavior, slot, 0, fly.def, fly.cls, 0, env);
}

// A fly back that does not follow a synced reaction of the bot's (a throw's, a web throw's): the launch.
void HostEnemies::flyBackLaunch(Bot& b, const msm2::wam::GraphNode& fly, const Vec3& dir) {
    uint8_t params[msm2::bot::kFlungParamsSize];
    flyBack(b, fly, dir, false, params);
    b.vel = DefGet<Vec3>(params, msm2::bot::kFpVelocity);
    ++picks_[fly.cls];
    b.reactName = NodeName(fly);
}

// The bot after the manager let it go. MSM2 (dev/yank-3, frame 5366): BotStateSyncedHitReact ends and the react
// graph's fly back of the throw starts BotStateFlung with the node's ModifyDirectionData, a
// FlybackModifiedDirectionSpeedBased: OutgoingSpeed (+0x28) at OutgoingPitch (+0x30, degrees) along the horizontal
// from the hero to the bot (the take's request: 22 m/s at 7 deg, gravity 9.8, drag -0.5, the node "YankGroundCloseRange").
// STAND-IN: the flight is GTA's ragdoll launched with that velocity (the exchange's end, Bot), not BotStateFlung
// (0x8341b0, not ported: its gravity, drag, wall flop and landing); the graph is not run from the synced node (the
// OnRelease connection is followed as it is), and BaseDirectionType (7 on this node) is taken as "from the damager".
// A throw without such a fly back, or a guest let go for another reason: GTA's ragdoll where it is.
void HostEnemies::syncEnd(int ped, bool thrown) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || it->second->phase != Bot::Phase::Managed) return;
    Bot& b = *it->second;
    b.actor.reset();
    b.vel = {};
    if (const msm2::wam::GraphNode* fly = thrown ? throwFlyBack(b.guestClass) : nullptr) {
        const Vec3 away = Pos(b.world) - Pos(hero_.world);
        const float l = std::sqrt(away.x * away.x + away.z * away.z);
        flyBackLaunch(b, *fly, l > 1e-4f ? Vec3{away.x / l, 0.0f, away.z / l} : Vec3{b.world.r[2].x, 0.0f, b.world.r[2].z});
    }
    b.phase = Bot::Phase::Ragdoll;
    world_->hitPed({ped, 100.0f, 0, 0.0f});
}

bool HostEnemies::syncActive(int ped) const {
    const auto it = bots_.find(ped);
    return it != bots_.end() && it->second->phase == Bot::Phase::Managed;
}

bool HostEnemies::canPlay(uint32_t guestClass) const { return anim_.data->classes.count(guestClass) != 0 && anim_.baked.all().count(guestClass) != 0; }

// STAND-IN: the preview graph (the guest instance the engine's manager finds at the hero's Start) is a private graph with its own variant history, the
// ped's matrix its actor matrix. The bot stays Waiting: nothing of it is shown until its synced reaction joins.
SyncedActor* HostEnemies::syncPreview(int ped, uint32_t guestClass, SyncJoin join) {
    if (!world_) throw std::logic_error("enemy: a synced move before the first enemy frame");
    previews_.erase(ped);
    auto& b = bots_[ped];
    if (!b) b = std::make_unique<Bot>(ped, anim_);
    if (b->phase == Bot::Phase::Managed) throw std::logic_error("enemy: a melee move on the guest of a synced throw");
    b->preview = std::make_unique<BotGraph>(anim_, std::make_shared<ag::VariantHistory>());
    b->preview->request(guestClass, 0.0f);
    b->preview->advance(0.0f);
    b->previewActor = std::make_unique<GraphActor>(uint32_t(ped), b->preview->graph(), anim_.clips, anim_.rig);
    b->managerJoin = std::move(join);
    b->driven = false;
    syncRefresh(ped);
    return b->previewActor.get();
}

void HostEnemies::syncRefresh(int ped) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || !it->second->previewActor) return;
    Bot& b = *it->second;
    const Mat4 m = b.taken ? b.world : world_->pedMatrix(ped);
    b.previewActor->setActorMatrix(m);
    b.previewActor->setObject(m, {1.0f, 1.0f, 1.0f});
}

void HostEnemies::syncShift(int ped, float dy) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || !it->second->actor || !(it->second->phase == Bot::Phase::Managed || (it->second->driven && it->second->phase == Bot::Phase::Synced))) return;
    Bot& b = *it->second;
    Mat4 m = b.actor->actorMatrix();
    m.r[3].y += dy;
    b.actor->setActorMatrix(m);
}

bool HostEnemies::syncDriven(int ped) const {
    const auto it = bots_.find(ped);
    return it != bots_.end() && it->second->driven && it->second->phase == Bot::Phase::Synced;
}

void HostEnemies::syncPreviewEnd(int ped) {
    previews_.erase(ped);
    const auto it = bots_.find(ped);
    if (it == bots_.end()) return;
    Bot& b = *it->second;
    b.previewActor.reset();
    b.preview.reset();
    b.managerJoin = nullptr;
    if (b.driven) {
        b.driven = false;
        b.rateBack = true;
        b.actor.reset();
    }
}

// The web whip took the ped's weapon (HostWebWhip): in dev/whip-4 the ped does not move from the take until the weapon hits it (its bot states never ran), so the ped is the
// host's and stays as it stands: a Waiting bot, GTA's AI off (World::takePed), nothing posed.
void HostEnemies::weaponHold(int ped) {
    if (!world_) throw std::logic_error("enemy: a weapon taken before the first enemy frame");
    auto& b = bots_[ped];
    if (!b) b = std::make_unique<Bot>(ped, anim_);
    if (!b->taken) {
        world_->takePed(ped);
        b->sink = world_->pedClips(ped);
        b->world = world_->pedMatrix(ped);
        b->taken = true;
    }
}

// The weapon hit the ped: the whip's final blow (one hit per enemy, the user's scope) and the fly back. MSM2 (dev/whip-4, the three whips): the strike is nine to ten frames after
// the release; the ped turns about, flies away from the hero along the hero-to-ped line (6.6 m in 40 frames, its y a 0.5 m arc, its speed 11.5 .. 12 m/s for the first 20 frames, then falling off to a stop in
// about 80 frames) and lies there; which react node and damage packet MSM2 uses for a thrown weapon (the MeleeInteractable's impact event 0xafcf80 builds it) is not read.
// STAND-IN, as syncEnd's fly back: GTA's ragdoll launched along dir with the take's launch speed (kStrikeSpeed, kStrikeLift) times the FlybackReactionMod's KineticMultiplier (MSM2's: the
// hero config's PerSpinData, port/state/web_yank_flyback_mod.cpp; the take's is the entry of no spin) and the hit's lethal damage (World::hitPed).
void HostEnemies::weaponStrike(int ped, const Vec3& dir, float kinetic) {
    if (!world_) throw std::logic_error("enemy: a weapon strike before the first enemy frame");
    constexpr float kStrikeSpeed = 11.7f, kStrikeLift = 3.5f;
    world_->hitPed({ped, 100.0f, 0, 0.0f});
    ++ragdolls_;
    world_->releasePed(ped, true, Vec3{dir.x * kStrikeSpeed * kinetic, kStrikeLift * kinetic, dir.z * kStrikeSpeed * kinetic});
    bots_.erase(ped);
}

void HostEnemies::weaponRelease(int ped) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || it->second->phase != Bot::Phase::Waiting || !it->second->taken) return;
    world_->releasePed(ped, false, Vec3{});
    bots_.erase(it);
}

// ---- the web throw's ped (HostWebWhip on an unarmed ped; the user, 2026-10-12: "real spin, ours on msm animation")
// MSM2's side of a bot on the web (kind 0x1d, read from the exe and the hunter's react graph, never recorded: no save owns the WebThrowEnemies skill): the hero state's
// hit test sends the bot the reaction of kind 0x1d and puts a BotWebAttachedMarker (0xad92610: the hero, the hero's spin clip class, the yank duration) on it; the
// react graph answers with its one BotReactAttachedToWebNodeDef (MatchSourceAnim on, no DefaultDriverName, HeightOffset / RadialOffset 0, DamageWhileAttached), whose
// bot state (BotStateWebYankAndThrow 0xad859f0, BehaviorWebYankAttached 0xad892b0, not ported) plays the bot's own class of the hero's clip (the hunter's graph has
// WebSling_Spin_Yank and WebSling_Spin_Spin under the hero's hashes) and whose OnThrowAway leads to the fly back "YankedWhileWebbed" (FlightDriver
// React_WebSling_Spin_Throw, 20 m/s at 5 degrees, gravity 12, drag 0.2).
// Here: the node is looked up in the graph (not run from a DamageIncoming: the host's hero always "owns the skill"); the bot plays the hero's clip class on its own
// graph when the graph and the bake have it, at the hero's clip phase (a bake without WebSling_Spin_Yank / WebSling_Spin_Spin for the hunter: the graph's held
// pose React_Carry_Idle, our choice; without that either the ped keeps the pose it has); its pelvis is where HostWebWhip's web holds it, which is how the clip pair is
// authored (aligned by their "sync" joints the bot's pelvis lies on the hero's RT_webEnd and the bot faces him: docs/re/web-yank.md "Round twelve"); the path of that point is HostWebWhip's (OURS: whipcarry.h); the throw is
// the fly back's launch as GTA's ragdoll (STAND-IN as syncEnd's: BotStateFlung is not ported, so its flight driver does not play) and the hit's lethal damage.
const msm2::wam::GraphNode* HostEnemies::attachedToWeb() const {
    for (const msm2::wam::GraphNode& n : reactData_.nodes)
        if (n.cls == msm2::wam::Crc32Name("BotReactAttachedToWebNodeDef")) return &n;
    return nullptr;
}

void HostEnemies::carryBegin(int ped, uint32_t cls) {
    if (!world_) throw std::logic_error("enemy: a web throw before the first enemy frame");
    auto& b = bots_[ped];
    if (!b) b = std::make_unique<Bot>(ped, anim_);
    if (!b->taken) {
        world_->takePed(ped);
        b->sink = world_->pedClips(ped);
        b->world = world_->pedMatrix(ped);
        b->taken = true;
    }
    EndTense(*b);
    b->pending = b->joined = b->pinned = b->driven = false;
    b->move = nullptr;
    b->vel = {};
    b->guestClass = 0;
    b->matched = false;
    b->airborne = true;
    b->hold = b->world;
    b->hold.r[3].y += kStandingPelvis;
    b->heroPhase = 0.0f;
    b->heroBody = b->shown = {};
    b->push = {};
    b->phase = Bot::Phase::Carried;
    if (const msm2::wam::GraphNode* n = attachedToWeb()) {
        ++picks_[n->cls];
        b->reactName = NodeName(*n);
    }
    carryClass(ped, cls);
}

void HostEnemies::carryClass(int ped, uint32_t cls) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || it->second->phase != Bot::Phase::Carried) return;
    Bot& b = *it->second;
    // The bot's own class of the hero's clip (MatchSourceAnim) when its graph and its bake have it: it follows the hero's phase from here. A hero clip the bot has no
    // class of (his throw: the bot's React_WebSling_Spin_Throw is its fly back's flight driver) leaves the class it plays running on its own clock; a bot that plays
    // none yet (a bake without the WebSling_Spin_* classes) takes the graph's held pose React_Carry_Idle (OURS: the choice).
    const auto playable = [&](uint32_t c) { return anim_.data->classes.count(c) && anim_.baked.all().count(c); };
    const uint32_t held = msm2::wam::Crc32Name("React_Carry_Idle");
    b.matched = playable(cls);
    const uint32_t use = b.matched ? cls : b.guestClass ? b.guestClass : playable(held) ? held : 0;
    if (!use || use == b.guestClass) return;
    b.guestClass = use;
    b.graph.request(use, -1.0f);
}

void HostEnemies::carryPlace(int ped, const Mat4& hold, float phase) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || it->second->phase != Bot::Phase::Carried) return;
    it->second->hold = hold;
    it->second->heroPhase = phase;
}

void HostEnemies::carryBody(int ped, const Body& hero) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || it->second->phase != Bot::Phase::Carried) return;
    it->second->heroBody = hero;
}

bool HostEnemies::carriedBody(int ped, Body* out) const {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || it->second->phase != Bot::Phase::Carried || !it->second->shown.valid) return false;
    *out = it->second->shown;
    return true;
}

// A carried bot's matrix: the hold's axes, its pelvis (model space, in the pose it shows) on the hold's point.
static Mat4 CarriedWorld(const Mat4& hold, const Vec3& pelvis) {
    Mat4 m = hold;
    m.r[3].x -= pelvis.x * hold.r[0].x + pelvis.y * hold.r[1].x + pelvis.z * hold.r[2].x;
    m.r[3].y -= pelvis.x * hold.r[0].y + pelvis.y * hold.r[1].y + pelvis.z * hold.r[2].y;
    m.r[3].z -= pelvis.x * hold.r[0].z + pelvis.y * hold.r[1].z + pelvis.z * hold.r[2].z;
    return m;
}

Vec3 HostEnemies::carryThrow(int ped, const Vec3& dir, float aimDist, float aimRise) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || it->second->phase != Bot::Phase::Carried) return {};
    Bot& b = *it->second;
    b.vel = {};
    const msm2::wam::GraphNode* node = attachedToWeb();
    if (const msm2::wam::GraphNode* fly = node ? flyBackOf(DefGet<uint64_t>(node->def, kAttachedOnThrowAway + 8)) : nullptr) flyBackLaunch(b, *fly, dir);
    // OURS: the web throw of a person launches harder than the react graph's fly back (20 m/s at 5 degrees): the user, 2026-10-13, on the
    // clip with that launch: "almost perfect but can we throw them with a bit more power?"
    constexpr float kWebThrowPower = 1.5f;
    b.vel = b.vel * kWebThrowPower;
    // OURS (throwaim.h): the speed stays, the pitch is the one that reaches the player's aim point.
    if (aimDist > 0.0f) {
        const float speed = std::sqrt(b.vel.x * b.vel.x + b.vel.y * b.vel.y + b.vel.z * b.vel.z);
        const float l = std::sqrt(dir.x * dir.x + dir.z * dir.z);
        if (speed > 1e-3f && l > 1e-4f) b.vel = throwaim::velocity({dir.x / l, 0.0f, dir.z / l}, throwaim::pitch(speed, aimDist, aimRise, throwaim::kPersonDrag), speed);
    }
    b.phase = Bot::Phase::Ragdoll;
    world_->hitPed({ped, 100.0f, 0, 0.0f});
    return b.vel;
}

void HostEnemies::carryAbort(int ped) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || it->second->phase != Bot::Phase::Carried) return;
    world_->placePed(ped, it->second->world);
    world_->releasePed(ped, true, Vec3{});  // let go in the air: the fall is GTA's
    bots_.erase(it);
}

// The hero's side of the bot's BotStateKnockUpCommunicator (KnockUpState's list has its life): the knock up's image while the bot is in the state, else
// the one the hero added (0x848f50's and 0x848f20's call sites add a missing component, 0x28a42c0; 0x848ef0's only find it). [ours] a ped the bot
// host does not hold has no components: nothing.
static uint8_t* KnockUpComm(HostEnemies::Bot& b, bool add) {
    if (b.phase == HostEnemies::Bot::Phase::KnockUp && b.knockUp) return b.knockUp->comm;
    if (b.heroComm.empty() && add) b.heroComm.assign(sizeof b.knockUp->comm, 0);
    return b.heroComm.empty() ? nullptr : b.heroComm.data();
}

void HostEnemies::setAirCombat(AirCombatHost* air) {
    airCombat_ = air;
    if (air) air->setBotExists([this](int ped) { return bots_.count(ped) != 0; });
}

void HostEnemies::knockUpHero(int ped, KnockUpCall call, float time) {
    const auto it = bots_.find(ped);
    if (it == bots_.end()) return;
    uint8_t* comm = KnockUpComm(*it->second, call != KnockUpCall::Release);
    if (!comm) return;
    struct Env final : msm2::bot::KnockUpCommEnv {
        double now;
        float Clock(uint8_t) override { return float(now); }
    } env;
    env.now = now_;
    if (call == KnockUpCall::Arrival) msm2::bot::KnockUpCommArrival(comm, 1, time, env);
    else if (call == KnockUpCall::Reached) msm2::bot::KnockUpCommReached(comm, env);
    else msm2::bot::KnockUpCommRelease(comm, env);
}

bool HostEnemies::knockUpPoint(int ped, uint8_t* active, Vec3* point) const {
    const auto it = bots_.find(ped);
    const uint8_t* comm = it == bots_.end() ? nullptr : KnockUpComm(*it->second, false);
    if (!comm) return false;
    *active = comm[0x5c];
    std::memcpy(point, comm + 0x6c, 12);
    return true;
}

int HostEnemies::wallFlopPhase(int ped) const {
    const auto it = bots_.find(ped);
    return it == bots_.end() || !it->second->wallFlop ? -1 : int(int8_t(it->second->wallFlop->st[0x78]));
}

int HostEnemies::knockUpCommState(int ped) const {
    const auto it = bots_.find(ped);
    const uint8_t* comm = it == bots_.end() ? nullptr : KnockUpComm(*it->second, false);
    return comm ? int(comm[0x4c]) : -1;
}

void HostEnemies::pause(int ped, float duration) {
    const auto it = bots_.find(ped);
    if (it != bots_.end() && duration > it->second->queuedShare) it->second->queuedShare = duration;
}

std::string HostEnemies::status() const {
    char head[300];
    std::snprintf(head, sizeof head, "enemy_starts=%d enemy_joins=%d enemy_misses=%d enemy_unreacted=%d enemy_ragdolls=%d enemy_replays=%d enemy_responses=%d enemy_staggercuts=%d enemy_hero=%d/%.3f/%.3f/%.3f/0x%08X/%zu",
                  starts_, joins_, misses_, unreacted_, ragdolls_, clipReplays_, responses_, staggerCuts_, int(hero_.attack), hero_.time, hero_.impact, hero_.release, hero_.guestClass,
                  hero_.guests.size());
    std::string s = " enemy_deathanims=" + std::to_string(deathAnims_) + " enemy_generic=" + std::to_string(genericGround_) + "/" + std::to_string(genericAir_) + " enemy_wallflops=" + std::to_string(wallFlops_) + " enemy_picks=";
    for (const auto& [cls, n] : picks_) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%08x:%d,", cls, n);
        s += buf;
    }
    s += " enemy_bots=";
    for (const auto& [p, b] : bots_) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%s%d:%d", s.empty() ? "" : ",", p, int(b->phase));
        s += buf;
    }
    return head + (s.empty() ? std::string("-") : s);
}

std::string HostEnemies::row() const {
    std::string s;
    for (const auto& [p, b] : bots_) {
        char buf[300];
        // no clip while a reaction requested under the hit pause has no weight yet (the death animation's first frames)
        const ClipPlay c = b->phase == Bot::Phase::Waiting || !b->graph.hasShown() ? ClipPlay{} : b->graph.shown();
        char over[160] = "";
        if (!b->overlayClip.empty()) std::snprintf(over, sizeof over, "+%s@%.2f", b->overlayClip.c_str(), b->overlayWeight);
        const Mat4 g = world_->pedMatrix(p);  // where GTA has the ped
        // the last two: the phase the host sent the clip last frame and the time GTA reports for it now (-1: none playing); they differ by a frame's step
        std::snprintf(buf, sizeof buf, "%s%d:%d:%s%s:%.2f/%.2f/%.2f:%.2f/%.2f/%.2f:%.3f/%.3f", s.empty() ? "" : ";", p, int(b->phase),
                      c.clips[0].c_str(), over, b->world.r[3].x, b->world.r[3].y, b->world.r[3].z, g.r[3].x, g.r[3].y, g.r[3].z, b->sentPhase,
                      b->sink ? b->sink->playTime() : -1.0f);
        s += buf;
    }
    return s.empty() ? "-" : s;
}

std::string HostEnemies::yawRow() const {
    std::string s;
    for (const auto& [p, b] : bots_) {
        const Mat4 g = world_->pedMatrix(p);
        char buf[64];
        std::snprintf(buf, sizeof buf, "%s%d:%.1f/%.1f", s.empty() ? "" : ";", p, std::atan2(b->world.r[2].x, b->world.r[2].z) * 57.2957795f,
                      std::atan2(g.r[2].x, g.r[2].z) * 57.2957795f);
        s += buf;
    }
    return s.empty() ? "-" : s;
}

// A clip SoundEvent of the bot's graph that posts (action 0) is kept for the frame's posts.
void HostEnemies::keepSound(Bot& b, const msm2::animgraph::Graph::Event& e) {
    if (!e.ev->authored) return;
    const auto s = msm2::audio::BindAuthoredSoundEvent(*e.ev->authored);
    if (s && s->id && s->action == 0) b.heldSounds.push_back(s->id);
}

void HostEnemies::frame(World& w, double, float dt, const EnemyHero& hero) {
    world_ = &w;
    now_ += double(dt);  // the react graph's game clock (only its history checks read it)
    hero_ = hero;
    if (!dictsLoaded_) {
        std::set<std::string> dicts;
        for (const auto& [cls, b] : anim_.baked.all()) dicts.insert(b.dict);
        const std::unique_ptr<ClipSink> loader = w.pedClips(0);
        dictsLoaded_ = true;
        for (const std::string& d : dicts) dictsLoaded_ &= loader->load(d.c_str());
    }
    if (!bots_.empty() && !dictsLoaded_) throw std::runtime_error("enemy: a ped hit before the enemy clips streamed in");
    for (auto it = bots_.begin(); it != bots_.end();) {
        Bot& b = *it->second;
        const bool guest = std::find(hero.guests.begin(), hero.guests.end(), b.ped) != hero.guests.end();
        bool joinedNow = false;  // a reaction that takes a share of the hit pause started in this frame's join
        if (!b.taken) {
            w.takePed(b.ped);
            b.sink = w.pedClips(b.ped);
            b.world = w.pedMatrix(b.ped);
            b.taken = true;
        }
        if (w.pedDead(b.ped)) {
            ++ragdolls_;
            w.releasePed(b.ped, true, b.vel);
            keepPreview(b);
            it = bots_.erase(it);
            continue;
        }
        // The join: the hero clip at its SyncedAnimImpactEvent (the guest's t40 in dev/enemyreact-3's managers), where
        // the react graph's DamageImpact run (0x4c76e0) picks the synced reaction and its follow-up.
        if (b.pending && guest && hero.attack && hero.impact <= hero.time + hero.lead) {
            EndTense(b);
            b.pending = false;
            ++joins_;
            msm2::bot::ReactContext ctx;
            context(ctx, b, hero, true);
            ReactWorldOf rw(b, now_, true);
            const msm2::bot::ReactResult r = react_.Impact(ctx, rw);
            // The synced reaction's start (0x4ba8e0) on the result's synced slot: the packet's words it reads (+0x1cc the damage hash, +0x298 the damager).
            uint32_t syncedClass = 0;
            bool generic = false, none = false;  // none: nothing reacts to the hit
            if (r.synced && !r.response) {
                uint8_t slot[0x2a0] = {};
                std::memcpy(slot + 0x1cc, &b.packet.damageHash, 4);
                std::memcpy(slot + 0x298, &b.packet.damager, 4);
                StartEnv start(*this, b, hero, ctx.at<uint32_t>(msm2::bot::ReactContext::kTargetFlags));
                if (msm2::bot::SyncedStart(slot, 0, r.synced->def, &generic, start)) syncedClass = start.cls;
            }
            if (r.response) {
                // An attack response (BotReactComboNodeDef: the bot counters with a combo of its own): the exchange ends
                // and GTA's AI takes the ped back attacking the hero (the bots' combat AI is not hosted).
                b.fight = true;
                ++responses_;
                b.phase = Bot::Phase::Done;
            } else if (syncedClass) {
                b.guestClass = syncedClass;
                b.release = hero.release;
                // BotStateSyncedHitReact's OnEnter 0x888980 (read): the manager's Join (0x369d2e0: the manager's graph tags and the participant's kind tag
                // 0x93c5124a on the guest's component), the class requested from its start (0x889450 -> BotStateBase vf26 0x32e8b20 -> AnimGraph_Request, blend 0
                // for a bot in a hit pause, which its share just put it in), then the manager's Start of the guest (0x369cc80): its clip ranges, and
                // ClampGuestTime 0x36a2140 moves the clip to the hero clip's time through the two start offsets (the clips' SyncedAnimImpactEvents). In the takes
                // the guest's clip stands at that time on the impact's frame (19 starts of dev/hitaudio-1 / -2). The request comes after Join: a tag set after
                // it has the graph pick the class's clip again at the next advance, with a blend a held bot's clock never runs (no pose for the pause's frames).
                const auto request = [&] {
                    b.graph.request(b.guestClass, 0.0f);
                    b.graph.advance(0.0f);
                };
                b.driven = b.rooted = false;
                if (b.managerJoin && b.previewActor) {
                    b.actor = std::make_unique<GraphActor>(uint32_t(b.ped), b.graph.graph(), anim_.clips, anim_.rig);
                    b.actor->setActorMatrix(b.world);
                    b.actor->setObject(b.world, {1.0f, 1.0f, 1.0f});
                    b.driven = b.managerJoin(b.actor.get(), [&] {
                        request();
                        b.actor->markPlayed(*b.graph.current());
                    });
                    if (!b.driven) b.actor.reset();
                }
                if (!b.driven) {
                    // OURS: the move's manager is gone before its guest's start (the state removed it): the same retime (ClampGuestTime's) on the hero clip's
                    // time and the two clips' impact times, and the bot stays on the anchor formula below.
                    request();
                    const ag::Instance* own = b.graph.current();
                    const float t = std::min(b.graph.graph().LayerDuration(0), msm2::syncanim::Retime(hero.time, hero.impact, b.graph.eventTime(*own, msm2::animimpact::kImpactEvent)));
                    if (t > 0.0f) b.graph.graph().SetLayerTime(0, t);
                }
                const ag::Instance* in = b.graph.current();
                // OURS: MSM2's hero clip stands on its impact event at the guest's start (18 of the takes' 19 starts), so the guest's clip starts on its own; the
                // host's may be up to a frame past it. The guest's SoundEvents the late start passed are posted with its first step, which is where MSM2's
                // clip crosses them (the lifted enemy's ENM_NV_PAIN_LAUNCH_MASTER is 0.011 s after its clip's impact).
                if (const float own = b.graph.eventTime(*in, msm2::animimpact::kImpactEvent); own >= 0.0f)
                    for (const ag::Graph::Event& e : b.graph.graph().EventsOf(*in, kClipSoundEvent))
                        if (e.time > own && e.time <= in->Time()) keepSound(b, e);
                b.anchor = msm2::Mul(b.graph.sync(*in, in->Time()), b.world);
                b.joined = true;
                b.reactName = NodeName(*r.synced);
                b.synced = r.synced;
                ++picks_[r.synced->cls];
                b.phase = Bot::Phase::Synced;
                // BotStateSyncedHitReact's start asks the hero's manager for its share of the hit pause (0xaf6010; the take: the same duration as the hero's, on the same frame).
                // It is applied and counted down below, this frame: the manager reads a guest's clip one advance late (it updates before the bot host), so the ped's hold
                // runs one frame ahead of the hero's (his pause applies at the next frame's start; the ped's advance of this frame is the one the manager sees then).
                if (hero.share) b.queuedShare = hero.share->take(b.ped);
                // In the traversal the impact batch (HostWam::hitPause) has listed the ped by now (it runs after the hero's advance, before the guests). Where the
                // answer comes after the join the share is asked once more at the next frame's start; the guest's clip runs on until then.
                b.shareRetry = !(b.queuedShare > 0.0f);
                joinedNow = true;
            } else if (r.synced && generic) {
                // BehaviorBotReactGraph vf15 0x4a9080 after a failed start that allows the generic react: the re-pick 0x4c8b60 is empty (the node has no
                // connections), then for a dead bot the death animation 0x4b4fa0 (a melee hit on a bot on the ground: React_Knockdown), and where that
                // finds no class (a bot in the air) the generic death. The bot takes its share of the hero's hit pause (dev/kill-2 frame 3718: two Applies
                // of 0.06 s on the bot after the failed start; it holds for the three frames the hero does). A bot that is not dead: the generic hit react.
                if (!w.pedDoomed(b.ped)) {
                    // Its state's start asks for the share as the death animation's does (BotStateHitReactGame's vf28 0x843fe0, read).
                    if (genericReact(b, hero, ctx, dt)) joinedNow = b.phase == Bot::Phase::HitReact;
                    else none = true;
                } else if (deathAnim(b, hero, ctx)) {
                    // The state's start asked for the share (DeathEnv::PauseShare); without one yet it is asked again at the next frame's start, and the bot
                    // holds until then (Bot::awaitShare).
                    joinedNow = true;
                } else {
                    genericDeath(b, hero, ctx.at<float>(msm2::bot::ReactContext::kHeight));
                }
            } else if (r.attack) {
                if (doomedStagger(b, *r.attack, hero, ctx)) joinedNow = b.phase == Bot::Phase::HitReact;  // the death animation asked for its share of the hit pause, as the generic branch's
                else startReaction(b, *r.attack, hero);
            } else {
                none = true;
            }
            if (none) {
                ++unreacted_;
                if (b.phase == Bot::Phase::Waiting) {
                    // The graph picked nothing for a bot that was not reacting: GTA keeps the ped.
                    w.releasePed(b.ped, false, Vec3{});
                    keepPreview(b);
                    it = bots_.erase(it);
                    continue;
                }
            }
        }
        if (b.pending && !guest) {
            // The move ended without the guest joining (it missed): a bot that was not reacting goes back to GTA.
            ++misses_;
            b.pending = false;
            if (b.phase == Bot::Phase::Waiting) {
                w.releasePed(b.ped, false, Vec3{});
                keepPreview(b);
                it = bots_.erase(it);
                continue;
            }
        }
        if (b.phase == Bot::Phase::Waiting) {
            ++it;
            continue;
        }
        // A ped on the web without a class to play (carryClass) is placed and keeps the pose it has.
        if (b.phase == Bot::Phase::Carried && !b.guestClass) {
            b.world = CarriedWorld(b.hold, {0.0f, kStandingPelvis, 0.0f});
            w.placePed(b.ped, b.world);
            w.pedBotState(b.ped, true, BotTargetFlags(b));
            ++it;
            continue;
        }
        const Vec3 prevPos = Pos(b.world);
        // The manager runs a synced move's participants on one clock: the guest's clip advances by the hero's frame time, not the world's (the two differ
        // while a knock-out slows the world: session fin-ok-20261011-172703, the ped 0.36 s behind the hero from the slow motion on).
        // The ped's HitPause (a share queued at the reaction's start, then the countdown on the real frame time) holds its clips and motion; its state is MSM2's one frame
        // ahead (the join comment). A synced guest also holds while the hero's pause runs, which the guest clock must be told explicitly (hero.dt 0 would read as "the world's").
        if ((b.awaitShare || b.shareRetry) && !joinedNow) {
            if (hero.share) b.queuedShare = hero.share->take(b.ped);
            b.awaitShare = b.shareRetry = false;
        }
        // A bot that moves by its own state (the death animation, a generic hit react) has its share in MSM2's frame order: the HitPause system's tick comes before the
        // bot states' starts, so a share this frame's join applied is first counted down in the next frame (dev/kill-2: applied in 3718 after the hero's, the bot's
        // place unchanged through 3721, moving in 3722 with the hero's clip). A synced guest's is counted down at once: its hold runs a frame ahead (the join's comment).
        const bool tickFirst = joinedNow && b.phase == Bot::Phase::HitReact;
        const float pauseDt = hero.realDt > 0.0f ? hero.realDt : dt;
        if (tickFirst && b.pause.alive) msm2::hitpause::Tick(b.pause, pauseDt, pauseEnv_);
        if (b.queuedShare > 0.0f) {
            msm2::hitpause::Apply(b.pause, b.queuedShare, kNoShake, false, pauseEnv_);
            b.queuedShare = 0.0f;
        }
        if (!tickFirst && b.pause.alive) msm2::hitpause::Tick(b.pause, pauseDt, pauseEnv_);
        const bool held = msm2::hitpause::IsPaused(b.pause) || b.awaitShare;
        const float bdt = held ? 0.0f : dt;
        // The AirCombatMotion system batch 0xfaa310 for this bot's component, before its states read the step (a hit pause holds it as it holds the bot).
        if (airCombat_) airCombat_->updateBot(b.ped, dt, held);
        const bool heroClock = guest && hero.dt > 0.0f && (b.phase == Bot::Phase::Synced || b.phase == Bot::Phase::Managed);
        const float step = held ? 0.0f : heroClock ? hero.dt : dt;
        // BotStateSyncedHitReact vf12 0x889c70 (read, no oracle) on a bot whose manager is gone: the clip's rate goes back to 1, min(rate + 8 dt, 1) a frame. In MSM2
        // the bot stays the manager's guest to the hero's move's end and the same line runs once its sync window is open (MeleeManager::guestRates). OURS: the
        // host's manager lets the guest go at the reaction's release, earlier than MSM2's.
        if (b.rateBack && !b.driven && !held) {
            const ag::Instance* c = b.graph.current();
            const float rate = msm2::fmin_sse(float(msm2::sf(c ? c->rate : 1.0f) + msm2::sf(dt) * msm2::sf(8.0f)), 1.0f);
            b.graph.graph().SetRate(rate, 0);
            b.rateBack = rate < 1.0f;
        }
        b.graph.advance(step);
        // The bot's clip SoundEvents (its pain and death voice, docs/log/claude-audio-combat.md) go to its sound source, as the hero's do (HeroAudio::clipEvent).
        // Not on a held frame: a step of 0 selects the last step's events again (SwingAnim::frameHeld).
        if (step > 0.0f) {
            for (const ag::Graph::Event& e : b.graph.events()) {
                if (e.ev->type == kClipSoundEvent) keepSound(b, e);
                // OURS: the synced reaction's landing sound. At the clip's AnimRagdollEvent (v13: clip 2.217 s, the take's CHR_gbl_BodyImpact_ObjectMaterial_Soft at 2.27 s
                // and Stop_OBJ_Yanked_Flewby at 2.24 s of the move) MSM2's bot goes to its ragdoll, whose contact makes the Conduits' RagdollBodyDropEvent (Velocity
                // 3 or less: the soft body impact) and the death's end (DeathFinishedEvent: Stop_OBJ_Yanked_Flewby). The host plays no MSM2 ragdoll; the event is the
                // body's last frame of the clip. Which of the ragdoll's own contacts MSM2 sends (a harder first drop in v14, v15, v16, v17; BotReactGroundSlammedEvent
                // in v13, v6) is not read.
                if (e.ev->type == kAnimRagdollEvent && b.phase == Bot::Phase::Synced) {
                    const Vec3 at{b.world.r[3].x, b.world.r[3].y, b.world.r[3].z};
                    const float velocity = 1.0f;
                    std::memcpy(sendEnemyActorEvent(b.ped, at.x, at.y, at.z, kRagdollBodyDropEvent) + 0x13c, &velocity, 4);
                    sendEnemyActorEvent(b.ped, at.x, at.y, at.z, kDeathFinishedEvent);
                }
            }
            // OURS: MSM2's guest stands at its start time through its hit pause (the share is applied in its start) and the first step after the pause
            // crosses the clip's next events (dev/hitaudio-1 5340: the launch voice 6 frames after the impact). The host's guest steps once before its
            // hold (its share comes at the next frame's start, shareRetry): that step's SoundEvents wait for the first step after the hold.
            if (!(joinedNow && b.shareRetry && hero.share)) {
                for (uint32_t id : b.heldSounds) sendEnemyClipSound({b.ped, {b.world.r[3].x, b.world.r[3].y, b.world.r[3].z}, id});
                b.heldSounds.clear();
            }
        }
        // A carried bot's class of the hero's clip is at the hero's phase (MatchSourceAnim); the advance above runs its blend from the class before.
        if (b.phase == Bot::Phase::Carried && b.matched) b.graph.setPhase(b.heroPhase);
        const ag::Instance* in = b.graph.current();
        // The manager samples a guest's clip on its bulk frames once the clip has played (GraphActor::markPlayed).
        if ((b.phase == Bot::Phase::Managed || b.driven) && b.actor && in) b.actor->markPlayed(*in);
        // The guest's anim component keeps this advance's root blocks (+0x538 the frame's, +0x5b0 from the instance's start) for the manager's next
        // update: its pose root, where a flip or a throw's travel in the clip is placed (without them the guest stays where its sync joint puts it).
        if (b.driven && b.actor) b.actor->setRoots({b.graph.frameRoot().q, b.graph.frameRoot().t}, {b.graph.rootFromStart().q, b.graph.rootFromStart().t});
        switch (b.phase) {
            case Bot::Phase::Synced: {
                // The guest anchored: its root follows the anchor through its clip's sync joint.
                // The anchor formula is the host's stand-in for the manager's placement; a driven bot's world is the manager's (syncPlace).
                // A guest the manager let go stays where the manager had it and moves by its clip's root motion, as a reaction's driver clip does
                // (the user, 2026-10-13, on the stealth takedown: "the ped just teleports once the takedown is done": the anchor formula put it 3.5 m
                // off at the release; the manager's own guest locator jumps as far there, so its values after the release are not a place either).
                if (b.rooted) SetPos(b.world, RootStep(b.world, b.graph.frameRoot()));
                else if (!b.driven) b.world = Upright(msm2::Mul(msm2::InverseRigid(b.graph.sync(*in, in->Time())), b.anchor));
                // A pending move (a new hit) holds the reaction until its join.
                const bool released = !b.pending && ((b.release >= 0.0f && hero.attack && guest && hero.time >= b.release) ||
                                                     in->phase >= 1.0f || !guest);
                if (!released) break;
                b.joined = false;
                b.rateBack = b.driven;
                const bool wasDriven = b.driven;
                b.driven = false;  // the manager lets the guest go with the reaction's follow-up
                // The synced node's OnRelease (at the release) or OnDone (the clip ended first) run (0x4c88f0) on the
                // context as it is now picks what follows.
                const bool atRelease = in->phase < 1.0f;
                msm2::bot::ReactContext ctx;
                context(ctx, b, hero, false);
                ReactWorldOf rw(b, now_, false);
                const size_t plug = atRelease ? msm2::bot::ReactGraph::kSyncedOnRelease : msm2::bot::ReactGraph::kSyncedOnDone;
                const msm2::bot::ReactResult after = react_.Output(DefGet<uint64_t>(b.synced->def, plug + 8), ctx, rw);
                if (after.synced) throw std::logic_error("enemy: a synced reaction after a synced one is not hosted");
                if (after.response) {
                    b.fight = true;
                    ++responses_;
                    b.phase = Bot::Phase::Done;
                } else if (after.attack) {
                    if (!doomedStagger(b, *after.attack, hero, ctx)) startReaction(b, *after.attack, hero, atRelease);
                } else if (b.airborne) {
                    b.phase = Bot::Phase::Ragdoll;  // an air reaction without a follow-up: the fall is GTA's
                } else {
                    b.phase = in->phase >= 1.0f ? Bot::Phase::Done : Bot::Phase::Synced;
                    if (b.phase == Bot::Phase::Synced) {
                        b.release = -1.0f;
                        // Let go with nothing to follow (the takedowns' kills): the reaction's clip plays on and moves the bot by its own root motion
                        // from where it was. The manager placed the guest once more this frame, at the release's own time, where its guest locator
                        // has already jumped (3.2 m in v3, 1.2 m in v4, in one step): that placement is given back. (A release WITH a follow-up
                        // keeps it: the launcher's knock up starts from it, to 0.015 m of the take, tests/host/jump_to_air_host.cpp.)
                        if (wasDriven) {
                            b.rooted = true;
                            b.world = b.placedBefore;
                            SetPos(b.world, RootStep(b.world, b.graph.frameRoot()));
                        }
                    }
                }
                break;
            }
            case Bot::Phase::HitReact: {
                if (b.death) {
                    // The death animation: the ported state's Update moves the bot (a paused bot by nothing); the ragdoll one frame after the local
                    // state's gate passed (the advance that passed the clip's AnimRagdollEvent).
                    if (b.ragdollDue) {
                        b.phase = Bot::Phase::Ragdoll;
                        break;
                    }
                    DeathEnv state(*this, b, hero);
                    msm2::bot::DeathAnimUpdate(b.death->st, bdt, state);
                    msm2::bot::DeathLocalUpdate(
                        b.death->local, [](void* bot) { return static_cast<Bot*>(bot)->graph.eventTime(*static_cast<Bot*>(bot)->graph.current(), C("AnimRagdollEvent")); }, &b);
                    DeathGate gate(b);
                    b.ragdollDue = msm2::bot::DeathLocalGate(b.death->local, gate);
                } else if (b.wallFlop) {
                    // BotStateWallFlop: the ported Update carries the bot to the wall, holds it on the wall and settles it (a paused bot waits); the reaction ends with
                    // the state's phase 4 or its clip, and GTA's ragdoll takes the bot where it hangs.
                    if (!held) {
                        WallFlopState state(*this, b, hero, &w, dt);
                        msm2::bot::WallFlopUpdate(b.wallFlop->st, dt, state);
                        // [ours] The state goes from phase 0 to phase 1 when the clip has reached its wall time (+0x1cc): in the six takes the last carry Update's clip time
                        // (+0x1c8) is that time to within a frame and no Update changes the phase itself; what sets it is not found. (The value's set 0x3676910: the value
                        // before, flag bit 0, the time.)
                        uint8_t* st = b.wallFlop->st;
                        if (int8_t(st[0x78]) == 0 && DefGet<float>(st, 0x1c8) >= DefGet<float>(st, 0x1cc)) {
                            const float at = float(now_);
                            st[0x79] = 0, st[0x7a] |= 1, st[0x78] = 1;
                            std::memcpy(st + 0x7c, &at, 4);
                        }
                    }
                    if (int8_t(b.wallFlop->st[0x78]) >= 4 || in->phase >= 1.0f) {
                        b.vel = {};
                        b.phase = Bot::Phase::Ragdoll;
                    }
                    break;
                } else if (b.hitReact) {
                    // BotStateHitReactGame: the ported Update moves the bot (a paused bot by nothing), vf12 watches the clip's events, vf7 says when it is over
                    // (the ped goes back to GTA's AI standing).
                    HitReactState state(*this, b, hero);
                    msm2::bot::HitReactUpdate(b.hitReact->st, dt, state);
                    msm2::bot::HitReactTick(b.hitReact->st, state);
                    state.flush();
                    if (msm2::bot::HitReactOver(b.hitReact->st, state)) b.phase = Bot::Phase::Done;
                    break;
                } else if (!b.pinned || !b.wall) {
                    // The reaction's driver clips with their root motion in the bot's basis.
                    const Vec3 p = RootStep(b.world, b.graph.frameRoot());
                    // A flung bot that meets the world (OURS: a ray along the frame's travel at the pelvis' height; MSM2's BotStateFlung has its wall flop): GTA's
                    // ragdoll takes it there with the motion it has.
                    RayHit wall{};
                    const Vec3 from = Pos(b.world) + Vec3{0.0f, kStandingPelvis, 0.0f}, to = p + Vec3{0.0f, kStandingPelvis, 0.0f};
                    if (b.flung && (to.x != from.x || to.z != from.z) && w.ray(from, to, wall)) {
                        b.phase = Bot::Phase::Ragdoll;
                        break;
                    }
                    SetPos(b.world, p);
                } else {
                    // The wall state has the body and requests its own clips; nothing in it ends the reaction.
                    b.wall->frame(bdt);
                    if (b.wall->takePatch()) webPatches_.push_back(b.ped);
                    break;
                }
                b.clipT += bdt;
                const float hold = b.clips[b.clipIdx].hold;
                if (hold >= 0.0f ? b.clipT < hold : in->phase < 1.0f) break;
                if (++b.clipIdx < b.clips.size()) {
                    b.clipT = 0.0f;
                    b.graph.request(b.clips[b.clipIdx].cls, -1.0f);
                } else {
                    b.phase = b.endRagdoll ? Bot::Phase::Ragdoll : Bot::Phase::Done;
                }
                break;
            }
            case Bot::Phase::Tense:
                // BotStatePlayAnim: the clip's root motion moves and turns the bot; the state ends with the clip.
                {
                    msm2::pose::Root step = b.graph.frameRoot();
                    if (b.tenseWarp != 1.0f) step.q = msm2::QuatSlerp({0.0f, 0.0f, 0.0f, 1.0f}, step.q, b.tenseWarp);
                    SetPos(b.world, RootStep(b.world, step));
                }
                if (in->phase >= 1.0f) {
                    EndTense(b);
                    b.phase = Bot::Phase::Done;
                }
                break;
            case Bot::Phase::Carried:
                {
                    const msm2::pose::Pose pose = b.graph.pose(*in, in->Time());
                    b.world = CarriedWorld(b.hold, Pos(pose.Joint(kPelvisJoint)));
                    // OURS (bodyclear.h): the air throw's person (the hero's body sent) is moved out of the hero's body; the push is found on the bot's body at the web's hold, so it
                    // is the one the frame shows. The ground throw is sent none and is placed as the web holds it.
                    b.shown = {};
                    if (b.heroBody.valid) {
                        const Body person = bodyclear::make([&](const char* name, Vec3* at) {
                            const uint32_t h = msm2::wam::Crc32Name(name);
                            if (std::find(pose.hashes.begin(), pose.hashes.end(), h) == pose.hashes.end()) return false;
                            *at = Pos(msm2::Mul(pose.Joint(h), b.world));
                            return true;
                        });
                        if (person.valid) {
                            b.push = bodyclear::resolve(person, b.heroBody, b.push);
                            SetPos(b.world, Pos(b.world) + b.push);
                            b.shown = bodyclear::shifted(person, b.push);
                        }
                    }
                    b.heroBody.valid = false;
                }
                break;
            case Bot::Phase::KnockUp: {
                // BotStateKnockUp's Update (KnockUpState: the env's answers). The state ends itself: over (its phase 3: the descent's time is out, or the
                // mover is on the ground in the descent) or its impact 0x849190 at a landing; [ours] GTA's ragdoll takes the bot there, with the motion
                // it has (what MSM2's machine does after phase 3 is not read).
                KnockUpState state(*this, b, hero);
                state.frame(bdt);
                msm2::bot::KnockUpUpdate(b.knockUp->st, dt, state);
                state.flush();
                if (state.impact || msm2::bot::KnockUpOver(b.knockUp->st)) {
                    if (dt > 0.0f) b.vel = (Pos(b.world) - prevPos) * (1.0f / dt);
                    b.phase = Bot::Phase::Ragdoll;
                }
                break;
            }
            default:
                break;
        }
        if (b.phase != Bot::Phase::Ragdoll && dt > 0.0f) b.vel = (Pos(b.world) - prevPos) * (1.0f / dt);
        if (b.phase == Bot::Phase::Done || b.phase == Bot::Phase::Ragdoll) {
            if (b.phase == Bot::Phase::Ragdoll) ++ragdolls_;
            w.placePed(b.ped, b.world);
            w.releasePed(b.ped, b.phase == Bot::Phase::Ragdoll, b.phase == Bot::Phase::Ragdoll ? b.vel : Vec3{});
            if (b.fight) w.pedFight(b.ped);
            keepPreview(b);
            it = bots_.erase(it);
            continue;
        }
        // A reaction requested with a blend while the bot's hit pause holds its clock has no weight yet: the ped keeps the pose it has.
        if (held && !b.graph.hasShown()) {
            w.placePed(b.ped, b.world);
            w.pedBotState(b.ped, b.airborne, BotTargetFlags(b));
            ++it;
            continue;
        }
        // The pose: the shown instance as baked clips on the ped, then its matrix.
        const ClipPlay c = b.graph.shown();
        // The layer-3 arm partial (React_Webbed_Partial) lies over the body's clip on the arms' bone masks, at the graph's phase and weight (the hero's fire animations'
        // way, AnimDriver::update): the body keeps the first priority, the partial the other two, one per arm. A body that is a blend of grid clips has no free priority: no partial.
        const std::vector<ClipPlay> parts = b.graph.partials();
        const bool over = !parts.empty() && !(c.weights[1] > 0.0f) && !(c.weights[2] > 0.0f);
        const ClipPlay* part = over ? &parts.back() : nullptr;
        const uint32_t partKey = part ? part->handle : 0, partVariant = part ? part->variant : 0;
        b.overlayWeight = part ? part->weight : 0.0f;
        b.overlayClip = part ? part->clips[0] : std::string();
        // [ours] The ped's clip task is GTA's, and GTA's own AI can replace it (a gunman's aim task, a flee from the fight): the ped then stands in whatever GTA gives him while the
        // host believes its reaction plays (the user, 2026-10-13: a finisher's ped "just stays standing"). A clip the engine reports gone for two frames in a row is played
        // again at the phase it has reached, without a blend; at most kMaxReplays times for a bot (a task that is taken from him again at once is not won by asking again).
        b.lostFrames = b.shownHandle != 0 && b.sink->lost() ? b.lostFrames + 1 : 0;
        const bool replay = b.lostFrames >= kReplayAfterFrames && b.replays < kMaxReplays;
        if (replay) {
            b.lostFrames = 0;
            ++b.replays;
            ++clipReplays_;
        }
        if (replay || c.handle != b.shownHandle || c.variant != b.shownVariant || partKey != b.shownPartial || partVariant != b.shownPartialVariant) {
            std::string dicts[3]{c.dict, c.dict, c.dict};
            float phases[3]{c.phase, c.phase, c.phase};
            float weights[3]{c.weights[0], c.weights[1], c.weights[2]};
            if (part) {
                dicts[1] = dicts[2] = part->dict;
                phases[1] = phases[2] = part->phase;
                // The task starts with the priorities' own weights (GtaClipSink: low 1, mid w1 / (w0 + w1), high w2): 1, the partial's, the partial's.
                weights[0] = 1.0f - part->weight, weights[1] = weights[2] = part->weight;
                const std::string clips[3]{c.clips[0], part->clips[0], part->clips[0]};
                const uint32_t filters[3]{0u, kArmOnlyRight, kArmOnlyLeft};
                b.sink->setFilters(filters);
                b.sink->playBlend(dicts, clips, weights, phases, replay ? 0.0f : c.blendIn, 0.1f, kAnimHoldLast);
                const float layers[3]{1.0f, part->weight, part->weight};
                b.sink->setLayers(layers);
            } else {
                b.sink->playBlend(dicts, c.clips, c.weights, phases, replay ? 0.0f : c.blendIn, 0.1f, kAnimHoldLast);
            }
            b.shownHandle = c.handle;
            b.shownVariant = c.variant;
            b.shownPartial = partKey;
            b.shownPartialVariant = partVariant;
        } else {
            float phases[3]{c.phase, c.phase, c.phase};
            if (part) {
                phases[1] = phases[2] = part->phase;
                const float layers[3]{1.0f, part->weight, part->weight};
                b.sink->setLayers(layers);
            }
            b.sink->setTimes(phases);
        }
        b.sentPhase = c.phase;
        w.placePed(b.ped, b.world);
        w.pedBotState(b.ped, b.airborne, BotTargetFlags(b));
        ++it;
    }
}

}  // namespace msm2host

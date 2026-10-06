// MSM2's enemy reactions on GTA peds (enemy.h).
#include "enemy.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <stdexcept>
#include <unordered_set>

#include "msm2/wam_graph.h"

namespace msm2host {

namespace ag = msm2::animgraph;
using msm2::Quat;

namespace {

constexpr uint32_t kSyncJoint = 0xbc899af4;  // crc32_name("sync"): 0x369cad0's joint (table 0xa34db58) for guests 0, 1

Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
void SetPos(Mat4& m, const Vec3& p) { m.r[3] = {p.x, p.y, p.z, 1.0f}; }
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
      baked(dir + "/hunter_clips.tsv") {}

BotGraph::BotGraph(EnemyAnim& a) : a_(a), g_(a.data, a.history) { g_.BindEvents(a.clips, a.rig, scratch_); }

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
    cmds.Finish();
    frameRoot_ = msm2::pose::FrameRoots(cmds).frame;
}

Mat4 BotGraph::sync(const ag::Instance& in, float t) const {
    return g_.InstancePose(in, t, a_.clips, a_.rig, nullptr).Joint(kSyncJoint);
}

ag::Graph::RootPose BotGraph::rootMotion(const ag::Instance& in, float t0, float t1) const {
    return g_.RootMotion(in, t0, t1, a_.clips);
}

float BotGraph::eventTime(const ag::Instance& in, uint32_t type) const {
    const auto e = g_.FirstEvent(in, type);
    return e ? e->time : -1.0f;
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

// STAND-IN (enemy.h, until the react graph port lands): the reaction the hunter's react graph chose in
// dev/enemyreact-2..7 for each packet, by its knockback level and the bot's state (docs/re/enemy-react.md "What a hit
// does"): the synced reaction (the move's guest class), then BotStateKnockUp for a pop up or a hit while airborne,
// BotStateFlung for a fly back, nothing on the ground. The KnockUp / Flung motions are ballistic with the hunter's
// BotReactKnockUpNodeDef / FlyBack values (MSM2's 0x849a60 / BotStateFlung are not ported yet).
struct HostEnemies::Bot {
    enum class Phase { Waiting, Synced, KnockUp, Flung, GroundFlop, GetUp, Done };
    int ped;
    BotGraph graph;
    std::unique_ptr<ClipSink> sink;
    Mat4 world{};
    Phase phase = Phase::Waiting;
    msm2::melee::DamagePacket packet{};
    // The synced reaction: the guest class, the anchor its join set (the bot's "sync" joint in the world at the join),
    // the hero clip's release time, the follow-up chosen for the release.
    uint32_t guestClass = 0;
    bool joined = false;
    Mat4 anchor{};
    float release = -1.0f;
    Phase followUp = Phase::Done;
    // KnockUp: BotReactKnockUpNodeDef's PeakHeight / TimeToPeak (the rise), DescendHeight / TimeToDescend (the slow
    // descent after it), TravelDistance (away from the hero over both), Drag; Flung: a flight with gravity.
    float peak = 0.0f, tPeak = 0.0f, descend = 0.0f, tDescend = 0.0f, travel = 0.0f, drag = 0.0f;
    Vec3 dir{}, vel{};
    float gravity = 0.0f, t = 0.0f, y0 = 0.0f;
    bool airborne = false;
    // The clip shown on the ped.
    uint32_t shownHandle = 0, shownVariant = 0;
    bool taken = false;
    bool pending = false;  // a move hit it and has not joined it yet

    Bot(int p, EnemyAnim& a) : ped(p), graph(a) {}
};

HostEnemies::HostEnemies(const std::string& dir, const std::string& msm2Dir) : anim_(dir, msm2Dir) {}
HostEnemies::~HostEnemies() = default;

namespace {
uint32_t ClassHash(const ag::Data& d, const char* name) {
    const uint32_t h = msm2::wam::Crc32Name(name);
    if (!d.classes.count(h)) throw std::runtime_error(std::string("enemy: hunter.tsag has no class ") + name);
    return h;
}
}  // namespace

void HostEnemies::moveStart(int ped, const msm2::melee::DamagePacket& packet) {
    ++starts_;
    auto& b = bots_[ped];
    if (!b) b = std::make_unique<Bot>(ped, anim_);
    b->packet = packet;
    b->joined = false;
    b->guestClass = 0;
    // A new move's hit: the bot keeps its reaction until the move's join, where it takes the new synced reaction.
    b->pending = true;
    if (!b->taken && world_) {
        world_->takePed(ped);
        b->sink = world_->pedClips(ped);
        b->world = world_->pedMatrix(ped);
        b->taken = true;
    }
}

bool HostEnemies::anchor(int ped, uint32_t guestClass, float t, Mat4* out) {
    const auto it = bots_.find(ped);
    if (it == bots_.end() || !it->second->taken) return false;
    Bot& b = *it->second;
    if (b.joined) {
        *out = b.anchor;
        return true;
    }
    // Before the join: the anchor a join now would set, from the guest class's probe at guest time t.
    const ag::Instance& probe = b.graph.graph().Probe(guestClass);
    *out = msm2::Mul(b.graph.sync(probe, t), b.world);
    return true;
}

std::string HostEnemies::status() const {
    char head[160];
    std::snprintf(head, sizeof head, "enemy_starts=%d enemy_joins=%d enemy_misses=%d enemy_hero=%d/%.3f/%.3f/%.3f/0x%08X/%zu enemy_bots=",
                  starts_, joins_, misses_, int(hero_.attack), hero_.time, hero_.impact, hero_.release, hero_.guestClass,
                  hero_.guests.size());
    std::string s;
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
        char buf[200];
        const ClipPlay c = b->phase == Bot::Phase::Waiting ? ClipPlay{} : b->graph.shown();
        const Mat4 g = world_->pedMatrix(p);  // where GTA has the ped
        std::snprintf(buf, sizeof buf, "%s%d:%d:%s:%.2f/%.2f/%.2f:%.2f/%.2f/%.2f", s.empty() ? "" : ";", p, int(b->phase),
                      c.clips[0].c_str(), b->world.r[3].x, b->world.r[3].y, b->world.r[3].z, g.r[3].x, g.r[3].y, g.r[3].z);
        s += buf;
    }
    return s.empty() ? "-" : s;
}

void HostEnemies::frame(World& w, double, float dt, const EnemyHero& hero) {
    world_ = &w;
    hero_ = hero;
    if (!dictsLoaded_) {
        std::set<std::string> dicts;
        for (const auto& [cls, b] : anim_.baked.all()) dicts.insert(b.dict);
        const std::unique_ptr<ClipSink> loader = w.pedClips(0);
        dictsLoaded_ = true;
        for (const std::string& d : dicts) dictsLoaded_ &= loader->load(d.c_str());
    }
    if (!bots_.empty() && !dictsLoaded_) throw std::runtime_error("enemy: a ped hit before the enemy clips streamed in");
    const ag::Data& d = *anim_.data;
    for (auto it = bots_.begin(); it != bots_.end();) {
        Bot& b = *it->second;
        const bool guest = std::find(hero.guests.begin(), hero.guests.end(), b.ped) != hero.guests.end();
        if (!b.taken) {
            w.takePed(b.ped);
            b.sink = w.pedClips(b.ped);
            b.world = w.pedMatrix(b.ped);
            b.taken = true;
        }
        if (w.pedDead(b.ped)) {
            w.releasePed(b.ped, true);
            it = bots_.erase(it);
            continue;
        }
        // The join: the hero clip at its SyncedAnimImpactEvent (the guest's t40 in dev/enemyreact-3's managers).
        if (b.pending && guest && hero.attack && hero.time >= hero.impact) {
            b.pending = false;
            b.guestClass = hero.guestClass;
            b.release = hero.release;
            b.graph.request(b.guestClass, 0.0f, hero.time);
            b.graph.advance(0.0f);
            const ag::Instance* in = b.graph.current();
            b.anchor = msm2::Mul(b.graph.sync(*in, in->Time()), b.world);
            b.joined = true;
            ++joins_;
            // STAND-IN decision (see Bot).
            const int kb = b.packet.knockback;
            if (kb == 9 || (kb == 3 && b.airborne)) b.followUp = Bot::Phase::KnockUp;
            else if (kb == 6 || kb == 10) b.followUp = Bot::Phase::Flung;
            else b.followUp = Bot::Phase::Done;
            b.phase = Bot::Phase::Synced;
        }
        if (b.pending && !guest) {
            // The move ended without the guest joining (it missed): a bot that was not reacting goes back to GTA.
            ++misses_;
            b.pending = false;
            if (b.phase == Bot::Phase::Waiting) {
                w.releasePed(b.ped, false);
                it = bots_.erase(it);
                continue;
            }
        }
        if (b.phase == Bot::Phase::Waiting) {
            ++it;
            continue;
        }
        b.graph.advance(dt);
        const ag::Instance* in = b.graph.current();
        switch (b.phase) {
            case Bot::Phase::Synced: {
                // The guest anchored: its root follows the anchor through its clip's sync joint.
                b.world = Upright(msm2::Mul(msm2::InverseRigid(b.graph.sync(*in, in->Time())), b.anchor));
                // A pending move (a new hit) holds the reaction until its join.
                const bool released = !b.pending && ((b.release >= 0.0f && hero.attack && guest && hero.time >= b.release) ||
                                                     in->phase >= 1.0f || !guest);
                if (!released) break;
                b.joined = false;
                if (b.followUp == Bot::Phase::KnockUp) {
                    // The hunter's knock ups in dev/enemyreact-7: the launcher PeakHeight 2.64, TimeToPeak 0.568,
                    // DescendHeight 0.4, TimeToDescend 0.35, TravelDistance 1.25; an air hit (AttackReactionAirOverrides)
                    // PeakHeight 0, DescendHeight 0.25, TimeToDescend 0.5, TravelDistance 1.5, Drag -0.2.
                    const bool air = b.airborne;
                    b.peak = air ? 0.0f : 2.64f, b.tPeak = air ? 0.0f : 0.568f;
                    b.descend = air ? 0.25f : 0.4f, b.tDescend = air ? 0.5f : 0.35f;
                    b.travel = air ? 1.5f : 1.25f, b.drag = air ? -0.2f : 0.0f;
                    const Vec3 away = Pos(b.world) - Pos(hero.world);
                    const float l = std::sqrt(away.x * away.x + away.z * away.z);
                    b.dir = l > 1e-4f ? Vec3{away.x / l, 0.0f, away.z / l} : Vec3{b.world.r[2].x, 0.0f, b.world.r[2].z};
                    b.t = 0.0f;
                    b.y0 = Pos(b.world).y;
                    b.airborne = true;
                    b.phase = Bot::Phase::KnockUp;
                } else if (b.followUp == Bot::Phase::Flung) {
                    // The fly back's flight driver is the playing guest clip (FlightDriverAlreadyPlaying): the bot
                    // stays on the anchor through the clip, then falls.
                    b.vel = {0.0f, 0.0f, 0.0f};
                    b.gravity = 9.8f;
                    b.airborne = true;
                    b.phase = Bot::Phase::Flung;
                } else if (b.airborne) {
                    b.vel = {0.0f, 0.0f, 0.0f};
                    b.gravity = 9.8f;
                    b.phase = Bot::Phase::Flung;
                } else {
                    b.phase = in->phase >= 1.0f ? Bot::Phase::Done : Bot::Phase::Synced;
                    if (b.phase == Bot::Phase::Synced) b.release = -1.0f;
                }
                break;
            }
            case Bot::Phase::KnockUp: {
                // STAND-IN flight (see Bot): the rise to PeakHeight at TimeToPeak (constant deceleration), then the
                // descent of DescendHeight over TimeToDescend, then a fall; the travel away from the hero over both.
                const float t0 = b.t;
                b.t += dt;
                auto height = [&](float t) {
                    if (t <= b.tPeak) {
                        const float u = b.tPeak > 0.0f ? t / b.tPeak : 1.0f;
                        return b.peak * (2.0f * u - u * u);
                    }
                    const float d = t - b.tPeak, g = 2.0f * b.descend / (b.tDescend * b.tDescend);
                    return b.peak - 0.5f * g * d * d;
                };
                const float span = std::fmax(b.tPeak + b.tDescend, 1e-3f);
                const float speed = b.travel / span * std::exp(b.drag * b.t);
                Vec3 p = Pos(b.world);
                p.x += b.dir.x * speed * dt;
                p.z += b.dir.z * speed * dt;
                p.y += height(b.t) - height(t0);
                RayHit hit{};
                if (b.t > b.tPeak && w.ray({p.x, p.y + 1.0f, p.z}, {p.x, p.y - 0.05f, p.z}, hit)) {
                    p.y = hit.pos.y;
                    b.airborne = false;
                    b.graph.request(ClassHash(d, "React_Ground_Flop"), 0.1f);
                    b.phase = Bot::Phase::GroundFlop;
                }
                SetPos(b.world, p);
                break;
            }
            case Bot::Phase::Flung: {
                if (in->phase < 1.0f) {
                    const Mat4 prev = b.world;
                    b.world = Upright(msm2::Mul(msm2::InverseRigid(b.graph.sync(*in, in->Time())), b.anchor));
                    if (dt > 0.0f) b.vel = (Pos(b.world) - Pos(prev)) * (1.0f / dt);
                    break;
                }
                b.vel.y -= b.gravity * dt;
                Vec3 p = Pos(b.world) + b.vel * dt;
                RayHit hit{};
                if (b.vel.y < 0.0f && w.ray({p.x, p.y + 1.0f, p.z}, {p.x, p.y - 0.05f, p.z}, hit)) {
                    p.y = hit.pos.y;
                    b.airborne = false;
                    b.graph.request(ClassHash(d, "React_Ground_Flop"), 0.1f);
                    b.phase = Bot::Phase::GroundFlop;
                }
                SetPos(b.world, p);
                break;
            }
            case Bot::Phase::GroundFlop:
                if (in->phase >= 1.0f) {
                    b.graph.request(ClassHash(d, "React_Prone_GetUp"), 0.15f);
                    b.phase = Bot::Phase::GetUp;
                }
                break;
            case Bot::Phase::GetUp:
                if (in->phase >= 1.0f) b.phase = Bot::Phase::Done;
                break;
            default:
                break;
        }
        if (b.phase == Bot::Phase::Done) {
            w.releasePed(b.ped, false);
            it = bots_.erase(it);
            continue;
        }
        // The pose: the shown instance as baked clips on the ped, then its matrix.
        const ClipPlay c = b.graph.shown();
        if (c.handle != b.shownHandle || c.variant != b.shownVariant) {
            const std::string dicts[3]{c.dict, c.dict, c.dict};
            const float phases[3]{c.phase, c.phase, c.phase};
            b.sink->playBlend(dicts, c.clips, c.weights, phases, c.blendIn, 0.1f, kAnimHoldLast);
            b.shownHandle = c.handle;
            b.shownVariant = c.variant;
        } else {
            const float phases[3]{c.phase, c.phase, c.phase};
            b.sink->setTimes(phases);
        }
        w.placePed(b.ped, b.world);
        w.pedBotState(b.ped, b.airborne, b.phase == Bot::Phase::GroundFlop || b.phase == Bot::Phase::GetUp);
        ++it;
    }
}

}  // namespace msm2host

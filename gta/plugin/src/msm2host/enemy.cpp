// MSM2's enemy reactions on GTA peds (enemy.h).
#include "enemy.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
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
    // KnockUp / Flung: the flight.
    Vec3 vel{};
    float gravity = 0.0f, peakTime = 0.0f, t = 0.0f;
    bool airborne = false;
    // The clip shown on the ped.
    uint32_t shownHandle = 0, shownVariant = 0;
    bool taken = false;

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
    auto& b = bots_[ped];
    if (!b) b = std::make_unique<Bot>(ped, anim_);
    b->packet = packet;
    b->joined = false;
    b->guestClass = 0;
    if (b->phase == Bot::Phase::Done) b->phase = Bot::Phase::Waiting;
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
    std::string s;
    for (const auto& [p, b] : bots_) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%s%d:%d", s.empty() ? "" : ",", p, int(b->phase));
        s += buf;
    }
    return s.empty() ? "-" : s;
}

void HostEnemies::frame(World& w, double, float dt, const EnemyHero& hero) {
    world_ = &w;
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
        if (b.phase == Bot::Phase::Waiting && guest && hero.attack && hero.time >= hero.impact) {
            b.guestClass = hero.guestClass;
            b.release = hero.release;
            b.graph.request(b.guestClass, 0.0f, hero.time);
            b.graph.advance(0.0f);
            const ag::Instance* in = b.graph.current();
            b.anchor = msm2::Mul(b.graph.sync(*in, in->Time()), b.world);
            b.joined = true;
            // STAND-IN decision (see Bot).
            const int kb = b.packet.knockback;
            if (kb == 9 || (kb == 3 && b.airborne)) b.followUp = Bot::Phase::KnockUp;
            else if (kb == 6 || kb == 10) b.followUp = Bot::Phase::Flung;
            else b.followUp = Bot::Phase::Done;
            b.phase = Bot::Phase::Synced;
        }
        if (b.phase == Bot::Phase::Waiting && !guest) {
            // The move ended without the guest joining (it missed): GTA keeps the ped.
            w.releasePed(b.ped, false);
            it = bots_.erase(it);
            continue;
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
                const bool released = (b.release >= 0.0f && hero.attack && guest && hero.time >= b.release) ||
                                      in->phase >= 1.0f || !guest;
                if (!released) break;
                b.joined = false;
                if (b.followUp == Bot::Phase::KnockUp) {
                    // BotReactKnockUpNodeDef (the hunter's React_AirDefault knock up): PeakHeight / TimeToPeak, the
                    // descent DescendHeight / TimeToDescend.
                    const float peak = b.airborne ? 0.4f : 1.6f, tPeak = b.airborne ? 0.2f : 0.45f;
                    b.gravity = 2.0f * peak / (tPeak * tPeak);
                    b.vel = {0.0f, b.gravity * tPeak, 0.0f};
                    b.peakTime = tPeak;
                    b.t = 0.0f;
                    b.airborne = true;
                    b.phase = Bot::Phase::KnockUp;
                } else if (b.followUp == Bot::Phase::Flung) {
                    const Vec3 away = Pos(b.world) - Pos(hero.world);
                    const float l = std::sqrt(away.x * away.x + away.z * away.z);
                    const Vec3 dir = l > 1e-4f ? Vec3{away.x / l, 0.0f, away.z / l} : Vec3{b.world.r[2].x, 0, b.world.r[2].z};
                    b.vel = {dir.x * 8.0f, 3.0f, dir.z * 8.0f};
                    b.gravity = 20.0f;
                    b.graph.request(ClassHash(d, "React_Knockdown"), 0.1f);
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
            case Bot::Phase::KnockUp:
            case Bot::Phase::Flung: {
                b.t += dt;
                b.vel.y -= b.gravity * dt;
                Vec3 p = Pos(b.world) + b.vel * dt;
                RayHit hit{};
                const Vec3 from{p.x, p.y + 1.0f, p.z};
                if (b.vel.y < 0.0f && w.ray(from, {p.x, p.y - 0.05f, p.z}, hit)) {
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
        ++it;
    }
}

}  // namespace msm2host

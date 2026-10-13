#include "threats.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "natives.h"
#include "shv.h"

namespace msm2host {
namespace {

constexpr float kReach = 120.0f;          // m: peds farther than this post no attacks (MSM2's combat radius order)
constexpr float kMeleeReach = 3.0f;       // m: a swing farther than this is not at Trevor
// GTA's unarmed swing from IS_PED_PERFORMING_MELEE_ACTION's rise to the hit on the hosted ped (measured, see the log).
constexpr float kMeleeImpact = 0.45f;
// MSM2's FightRing RangedAndMelee (configs/other/fightring.config): OfferDelay, RepostDelay, AttackTime (the job's
// hold after its shot), MaxOnScreenAttackersA1 / MaxOffScreenAttackersA1 by difficulty.
constexpr float kOfferDelay = 1.5f, kRepostDelay = 1.0f, kCooldown = 1.0f;
constexpr float kShotWindow = 0.5f;  // OURS: how long after the host's shot a gunman's damage counts as that shot's
constexpr int kMaxOnScreen[5] = {1, 1, 2, 3, 4}, kMaxOffScreen[5] = {0, 1, 1, 2, 3};
constexpr int kBoneHead = 31086, kBoneChest = 24818, kBoneRightHand = 57005;
constexpr Hash kGroupSniper = 0xB7BBD827, kGroupShotgun = 0x33431399, kGroupPistol = 0x18D5FA97;
constexpr const char* kDict = "trevorswing_fx";

GVec g(Vector3 v) { return {v.x, v.y, v.z}; }
GVec sub(GVec a, GVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float len(GVec a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
GVec bone(int ped, int id) { return g(PED::GET_PED_BONE_COORDS(ped, id, 0.0f, 0.0f, 0.0f)); }

ThreatClass classOf(int ped, bool& gun) {
    const Hash w = WEAPON::GET_SELECTED_PED_WEAPON(ped);
    gun = WEAPON::IS_PED_ARMED(ped, 4);  // guns (bit 2 of the armed type flags)
    if (!gun) return ThreatClass::Melee;
    const Hash group = WEAPON::GET_WEAPONTYPE_GROUP(w);
    if (group == kGroupSniper) return ThreatClass::Sniper;
    if (group == kGroupShotgun) return ThreatClass::Shotgun;
    if (group == kGroupPistol) return ThreatClass::Pistol;
    return ThreatClass::Rifle;
}

bool onScreen(GVec p) {
    float x, y;
    return GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(p.x, p.y, p.z, &x, &y);
}

void quad(GVec a, GVec b, GVec side, int r, int gg, int bb, int alpha) {
    const GVec a0{a.x - side.x, a.y - side.y, a.z - side.z}, a1{a.x + side.x, a.y + side.y, a.z + side.z};
    const GVec b0{b.x - side.x, b.y - side.y, b.z - side.z}, b1{b.x + side.x, b.y + side.y, b.z + side.z};
    for (int pass = 0; pass < 2; ++pass) {  // both windings: DRAW_POLY culls one side
        const GVec& p = pass ? a1 : a0;
        const GVec& q = pass ? a0 : a1;
        GRAPHICS::DRAW_POLY(p.x, p.y, p.z, q.x, q.y, q.z, b0.x, b0.y, b0.z, r, gg, bb, alpha);
        GRAPHICS::DRAW_POLY(q.x, q.y, q.z, b1.x, b1.y, b1.z, b0.x, b0.y, b0.z, r, gg, bb, alpha);
        GRAPHICS::DRAW_POLY(b0.x, b0.y, b0.z, q.x, q.y, q.z, p.x, p.y, p.z, r, gg, bb, alpha);
        GRAPHICS::DRAW_POLY(b0.x, b0.y, b0.z, b1.x, b1.y, b1.z, q.x, q.y, q.z, r, gg, bb, alpha);
    }
}

const char* className(ThreatClass c) {
    static const char* const names[] = {"melee", "pistol", "rifle", "sniper", "shotgun"};
    return names[int(c)];
}

}  // namespace

void GtaThreats::note(const char* fmt, ...) {
    char buf[256];
    const int n = snprintf(buf, sizeof buf, "frame=%d ms=%d ", MISC::GET_FRAME_COUNT(), MISC::GET_GAME_TIMER());
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + n, sizeof buf - n, fmt, ap);
    va_end(ap);
    events_.emplace_back(buf);
}

void GtaThreats::begin(int) {
    attackers_.clear();
    warnings_.clear();
    tracers_.clear();
    offer_ = 0;
    halo_ = red_ = 0;
    if (!textures_) {
        GRAPHICS::REQUEST_STREAMED_TEXTURE_DICT(kDict, false);
        textures_ = true;
    }
}

void GtaThreats::end(int) {
    for (auto& [ped, a] : attackers_) {
        if (!a.tasked || !ENTITY::DOES_ENTITY_EXIST(ped) || PED::IS_PED_DEAD_OR_DYING(ped, true)) continue;
        // the gun back to GTA's combat AI on the player
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, false);
        TASK::TASK_COMBAT_PED(ped, PLAYER::PLAYER_PED_ID(), 0, 16);
    }
    attackers_.clear();
    tracers_.clear();
    if (timeScale_ != 1.0f) MISC::SET_TIME_SCALE(1.0f);
    timeScale_ = 1.0f;
}

ThreatInput GtaThreats::frame(int self, float dt, const Mat4&, bool heroDodging) {
    ThreatInput in;
    const GVec at = g(ENTITY::GET_ENTITY_COORDS(self, true));
    int arr[1024];
    const int n = shv::worldGetAllPeds(arr, 1024);
    std::unordered_map<int, bool> seen;
    int onScreenJobs = 0, offScreenJobs = 0;
    for (auto& [ped, a] : attackers_)
        if (a.phase == Attacker::Phase::Aim) (onScreen(bone(ped, kBoneChest)) ? onScreenJobs : offScreenJobs)++;
    offer_ -= dt;
    for (int i = 0; i < n; ++i) {
        const int ped = arr[i];
        if (ped == self || PED::IS_PED_A_PLAYER(ped) || PED::IS_PED_DEAD_OR_DYING(ped, true) ||
            PED::IS_PED_IN_ANY_VEHICLE(ped, false) || !PED::IS_PED_HUMAN(ped))
            continue;
        const GVec chest = bone(ped, kBoneChest);
        const float d = len(sub(chest, at));
        // A gunman the host tasked stays an attacker: TASK_AIM_GUN_AT_ENTITY replaces his combat task, so
        // IS_PED_IN_COMBAT no longer answers for him.
        const auto known = attackers_.find(ped);
        const bool tasked = known != attackers_.end() && known->second.tasked;
        if (d > kReach || !(tasked || PED::IS_PED_IN_COMBAT(ped, self))) continue;
        seen[ped] = true;
        Attacker& a = attackers_[ped];
        a.cls = classOf(ped, a.gun);
        if (a.pendingHit) {
            // the shot fired last frame: MSM2's impact (0x108fbf0) and the attack's end (0x108fb90)
            in.ops.push_back({ThreatOp::Kind::Hit, ped, a.cls, true, -1.0f});
            in.ops.push_back({ThreatOp::Kind::End, ped, a.cls, true, -1.0f});
            a.pendingHit = a.registered = false;
        }
        const bool visible = onScreen(chest);
        in.actors.push_back({ped, toMsm2(chest), visible, a.cls});
        if (!a.gun) {
            // MSM2's BotStateMeleeGame posts its swing (0x850260): GTA's swing on Trevor.
            const bool swing = PED::IS_PED_PERFORMING_MELEE_ACTION(ped) && d < kMeleeReach &&
                               PED::GET_MELEE_TARGET_FOR_PED(ped) == self;
            if (swing && !a.melee) {
                in.ops.push_back({ThreatOp::Kind::Register, ped, a.cls, false, kMeleeImpact});
                a.registered = true;
            } else if (!swing && a.melee && a.registered) {
                in.ops.push_back({ThreatOp::Kind::End, ped, a.cls, false, -1.0f});
                a.registered = false;
            }
            a.melee = swing;
            continue;
        }
        // The gun: MSM2's attack jobs. The gunman holds his aim from here on and fires only the host's shots: GTA's events (a shot near him, the
        // player coming close) put him back in its combat AI, which walks up and fires at will with no warning (the user, 2026-10-13, on the
        // bullet dodge clip: "they shoot and hit him at 7 seconds in before which there was no spidey sense"; that run: nine unwarned hits).
        // So the events are blocked while he is the host's, and an aim task GTA dropped all the same is given again.
        static const Hash kAimTask = MISC::GET_HASH_KEY("SCRIPT_TASK_AIM_GUN_AT_ENTITY");
        const int task = a.tasked ? TASK::GET_SCRIPT_TASK_STATUS(ped, kAimTask) : -1;
        if (!a.tasked || (task != 0 && task != 1)) {
            if (a.tasked) note("retask attacker=%d status=%d", ped, task);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, true);
            TASK::TASK_AIM_GUN_AT_ENTITY(ped, self, -1, false);
            a.tasked = true;
        }
        a.sinceShot += dt;
        switch (a.phase) {
            case Attacker::Phase::Idle: {
                a.wait -= dt;
                const bool los = ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY(ped, self, 17);
                const int cap = visible ? kMaxOnScreen[4] : kMaxOffScreen[4];
                int& jobs = visible ? onScreenJobs : offScreenJobs;
                // OURS (the job timing is the host's stand-in for MSM2's ranged job manager): no job is offered while the hero is in a dodge, so a
                // warning never starts where he cannot answer it; the offer waits for the dodge's end (the user, 2026-10-13: "do warnings not show
                // up when its in mid dodge or smt?? improve this logic": the warning of f09-20261013-114627's shot at 5.95 s began 0.42 s before
                // the dodge before it ended).
                if (a.wait <= 0 && offer_ <= 0 && los && jobs < cap && !heroDodging) {
                    in.ops.push_back({ThreatOp::Kind::Register, ped, a.cls, true, -1.0f});
                    a.phase = Attacker::Phase::Aim;
                    a.registered = true;
                    a.dodged = false;
                    a.aimed = 0;
                    ++jobs;
                    offer_ = kOfferDelay;
                }
                break;
            }
            case Attacker::Phase::Aim:
                a.aimed += dt;
                break;
            case Attacker::Phase::Cooldown:
                if ((a.wait -= dt) <= 0) {
                    a.phase = Attacker::Phase::Idle;
                    a.wait = kRepostDelay;
                }
                break;
        }
    }
    for (const ThreatOp& op : in.ops)
        note("%s attacker=%d class=%s ranged=%d tti=%.3f",
             op.kind == ThreatOp::Kind::Register ? "register" : op.kind == ThreatOp::Kind::Hit ? "hit" : "end",
             op.attacker, className(op.cls), int(op.ranged), op.timeToImpact);
    for (auto it = attackers_.begin(); it != attackers_.end();) {
        if (seen.count(it->first)) {
            ++it;
            continue;
        }
        if (it->second.registered) {
            in.ops.push_back({ThreatOp::Kind::End, it->first, it->second.cls, it->second.gun, -1.0f});
            note("end attacker=%d gone=1", it->first);
        }
        // out of reach or out of the fight: a gunman the host held goes back to GTA's combat AI, as at the mode's end
        if (it->second.tasked && ENTITY::DOES_ENTITY_EXIST(it->first) && !PED::IS_PED_DEAD_OR_DYING(it->first, true)) {
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(it->first, false);
            TASK::TASK_COMBAT_PED(it->first, self, 0, 16);
        }
        it = attackers_.erase(it);
    }
    return in;
}

void GtaThreats::apply(int self, const ThreatOutput& out, const Mat4& camera, float dt) {
    if (out.haloStarts) note("halo_start");
    if (out.imminentStarts) note("imminent_start");
    if (out.imminentStops) note("imminent_stop");
    if (out.haloStops) note("halo_stop");
    for (const ThreatOutput::Dodged& d : out.dodged) {
        note("dodged attacker=%d result=%u", d.attacker, d.result);
        if (auto it = attackers_.find(d.attacker); it != attackers_.end()) it->second.dodged = true;
    }
    // The impacts: each gun's shot when its record's impact time comes (lead <= 0).
    const GVec chest = bone(self, kBoneChest);
    for (const ThreatOutput::Impact& im : out.impacts) {
        auto it = attackers_.find(im.attacker);
        if (it == attackers_.end() || !it->second.gun || it->second.phase != Attacker::Phase::Aim || im.lead > 0) continue;
        Attacker& a = it->second;
        GVec aim = chest;
        if (a.dodged || im.dodged) {
            // beside him: the side the shooter's line misses by 1.5 m
            const GVec from = bone(im.attacker, kBoneRightHand);
            const GVec dir = sub(chest, from);
            const float l = std::hypot(dir.x, dir.y);
            if (l > 0) aim = {chest.x - dir.y / l * 1.5f, chest.y + dir.x / l * 1.5f, chest.z};
        }
        PED::SET_PED_ACCURACY(im.attacker, 100);
        PED::SET_PED_SHOOTS_AT_COORD(im.attacker, aim.x, aim.y, aim.z, true);
        note("shot attacker=%d class=%s dodged=%d lead=%.3f", im.attacker, className(a.cls), int(a.dodged || im.dodged),
             im.lead);
        ++a.shots;
        a.sinceShot = 0;
        a.phase = Attacker::Phase::Cooldown;
        a.wait = kCooldown;
        a.pendingHit = true;
    }
    for (const ThreatOutput::Ranged& r : out.rangedNew) {
        warnings_[r.handle] = r.attacker;
        note("ranged_warning attacker=%d lead=%.3f perfect=%.3f", r.attacker, r.lead, r.perfect);
        tracers_.push_back({r.attacker, 0.0f, r.lead, r.perfect});
    }
    for (uint32_t h : out.rangedReleased) {
        auto it = warnings_.find(h);
        if (it == warnings_.end()) continue;
        tracers_.erase(std::remove_if(tracers_.begin(), tracers_.end(),
                                      [&](const Tracer& t) { return t.attacker == it->second; }),
                       tracers_.end());
        warnings_.erase(it);
    }
    // The halo: MSM2's hero_danger_rings while the warning is on (fade 0.1 s), red with the imminent danger.
    halo_ = std::clamp(halo_ + (out.halo ? dt : -dt) / 0.1f, 0.0f, 1.0f);
    red_ = std::clamp(red_ + (out.imminent ? dt : -dt) / 0.05f, 0.0f, 1.0f);
    if (halo_ > 0 && GRAPHICS::HAS_STREAMED_TEXTURE_DICT_LOADED(kDict)) {
        const GVec head = bone(self, kBoneHead);
        float sx, sy, ex, ey;
        const Vec3 cx = row(camera, 0);
        const GVec side = toGta(cx);
        const GVec edge{head.x + side.x * 0.38f, head.y + side.y * 0.38f, head.z + side.z * 0.38f};
        if (GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(head.x, head.y, head.z, &sx, &sy) &&
            GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(edge.x, edge.y, edge.z, &ex, &ey)) {
            const float w = 2.0f * std::hypot(ex - sx, (ey - sy) / GRAPHICS::GET_ASPECT_RATIO(false));
            const float h = w * GRAPHICS::GET_ASPECT_RATIO(false);
            const int alpha = int(230 * halo_);
            // MSM2's red state (dev/spidersense-1 3898-3905): the rings stay visible, pink, over a soft red glow
            // about 1.6 times their size.
            const int gb = int(255 - 110 * red_);
            if (red_ > 0)
                GRAPHICS::DRAW_SPRITE(kDict, "ss_glow", sx, sy, w * 1.6f, h * 1.6f, 0.0f, 255, 30, 20,
                                      int(140 * red_ * halo_), false, 0);
            GRAPHICS::DRAW_SPRITE(kDict, "ss_halo", sx, sy, w, h, 0.0f, 255, gb, gb, alpha, false, 0);
        }
    }
    // The ranged warnings: a line from each warned shooter's gun hand to Trevor's chest, white, red in the perfect
    // window.
    const Vec3 cf = row(camera, 2);
    const GVec viewDir = toGta(cf);
    for (Tracer& t : tracers_) {
        t.age += dt;
        if (!ENTITY::DOES_ENTITY_EXIST(t.attacker)) continue;
        const GVec from = bone(t.attacker, kBoneRightHand);
        const GVec d = sub(chest, from);
        GVec side{d.y * viewDir.z - d.z * viewDir.y, d.z * viewDir.x - d.x * viewDir.z, d.x * viewDir.y - d.y * viewDir.x};
        const float l = len(side);
        if (l <= 0) continue;
        // MSM2's beam is ~0.15 m wide, translucent white, orange-red in the perfect window
        side = {side.x / l * 0.075f, side.y / l * 0.075f, side.z / l * 0.075f};
        const bool perfect = t.lead - t.age <= t.perfect;
        quad(from, chest, side, 255, perfect ? 90 : 255, perfect ? 60 : 255, perfect ? 130 : 80);
    }
    // MSM2's dodge time scale.
    if (out.timeScale != timeScale_) {
        MISC::SET_TIME_SCALE(out.timeScale);
        timeScale_ = out.timeScale;
    }
    double lead = -1;  // the next impact's time to impact
    for (const ThreatOutput::Impact& im : out.impacts)
        if (im.lead > 0 && (lead < 0 || im.lead < lead)) lead = im.lead;
    char buf[200];
    snprintf(buf, sizeof buf, "attacks=%zu halo=%d red=%d lead=%.3f warnings=%zu immune=%zu scale=%.2f",
             out.attacks.size(), int(out.halo), int(out.imminent), lead, tracers_.size(), out.immune.size(),
             out.timeScale);
    last_ = buf;
}

bool GtaThreats::filtered(int ped, const GtaHit& hit, const ThreatOutput& out) {
    if (!hit.attacker) return false;
    // A gunman of the host's hurts the hero with the host's shots only (the attack's impact, warned by MSM2's sense): damage of his that comes
    // more than kShotWindow after his last shot is a bullet or a blow GTA's AI got in by itself, and is undone like a dodged attack's.
    const auto known = attackers_.find(hit.attacker);
    const bool untimed = known != attackers_.end() && known->second.gun && known->second.tasked && known->second.sinceShot > kShotWindow;
    if (!untimed && std::find(out.immune.begin(), out.immune.end(), hit.attacker) == out.immune.end()) return false;
    ENTITY::SET_ENTITY_HEALTH(ped, ENTITY::GET_ENTITY_HEALTH(ped) + hit.amount, 0, 0);  // armour loss stays (GTA's)
    note("filtered attacker=%d amount=%d untimed=%d", hit.attacker, hit.amount, int(untimed));
    return true;
}

std::string GtaThreats::status() const { return last_; }

}  // namespace msm2host

#include "threats.h"

#include "world.h"

#include "drawbudget.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>

#include "natives.h"
#include "threat_look.h"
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
// OURS (MSM2's takes have no moving gunman: their ranged attackers stand on rooftops 30 .. 40 m away; docs/log/claude-spidersense.md): the gunmen's
// movement between their shots. They keep a band of range to the hero, circle in it, close in when far and step back when he comes close.
constexpr float kBandLo = 6.5f, kBandHi = 12.0f, kPreferred = 9.0f;  // m: the range band they strafe in; where they go back to
constexpr float kCloseIn = 5.0f, kFar = 14.0f;                       // m: nearer than this he steps back, farther he closes in
constexpr float kSettle = 0.6f;                                      // s: he starts to stop this long before a job is offered
constexpr float kStill = 0.25f;                                      // m/s: slower than this he is standing
constexpr int kMoveMax = 6000;                                       // ms: the move task's own limit
constexpr int kMaxOnScreen[5] = {1, 1, 2, 3, 4}, kMaxOffScreen[5] = {0, 1, 1, 2, 3};
constexpr int kBoneHead = 31086, kBoneChest = 24818, kBoneRightHand = 57005;
constexpr Hash kGroupSniper = 0xB7BBD827, kGroupShotgun = 0x33431399, kGroupPistol = 0x18D5FA97;
constexpr const char* kDict = "trevorswing_fx";
using namespace look;

constexpr float kPi = 3.14159265f;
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

GVec add(GVec a, GVec b, float k = 1.0f) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }
GVec unit(GVec a) {
    const float l = len(a);
    return l > 1e-6f ? GVec{a.x / l, a.y / l, a.z / l} : GVec{0, 0, 1};
}
GVec cross(GVec a, GVec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(GVec a, GVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

constexpr uint32_t kQuadPolys = 4;  // texturedQuad submits 4 triangles (both windings)

// A textured world-space quad, corners (u, v) = (0, 0) (1, 0) (1, 1) (0, 1) in order; both windings (script polygons are one-sided).
void texturedQuad(const char* name, const GVec c[4], int r, int gg, int b, int alpha) {
    static const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    static const int tri[2][3] = {{0, 1, 2}, {0, 2, 3}};
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& t : tri) {
            const int i0 = t[0], i1 = pass ? t[2] : t[1], i2 = pass ? t[1] : t[2];
            GRAPHICS::DRAW_TEXTURED_POLY(c[i0].x, c[i0].y, c[i0].z, c[i1].x, c[i1].y, c[i1].z, c[i2].x, c[i2].y, c[i2].z, r, gg, b,
                                         alpha, kDict, name, uv[i0][0], uv[i0][1], 1.0f, uv[i1][0], uv[i1][1], 1.0f, uv[i2][0],
                                         uv[i2][1], 1.0f);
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
    halo_ = red_ = haloAge_ = 0;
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

ThreatInput GtaThreats::frame(int self, float dt, const Mat4&, bool heroDodging, const GtaWorld& world) {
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
        // A ped MSM2 drives (the guest of a takedown, a finisher or a throw; a reaction) is not an attacker while it does: steer()'s aim task would replace the
        // clip the bot host plays on him and his job's shot would still be fired (the user, 2026-10-13, playing: "one takedown while it was happening the cop was
        // still shooting me/ in his shooting pose"). His job ends here; he is not tasked, the bot host has him. Released alive he is found again by GTA's combat.
        if (world.taken(ped)) {
            if (const auto held = attackers_.find(ped); held != attackers_.end()) {
                if (held->second.registered) in.ops.push_back({ThreatOp::Kind::End, ped, held->second.cls, held->second.gun, -1.0f});
                note("taken attacker=%d", ped);
                attackers_.erase(held);
            }
            seen[ped] = true;
            continue;
        }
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
        // The gun: MSM2's attack jobs. The gunman is the host's from here on and fires only the host's shots: GTA's events (a shot near him, the
        // player coming close) put him back in its combat AI, which walks up and fires at will with no warning (the user, 2026-10-13, on the
        // bullet dodge clip: "they shoot and hit him at 7 seconds in before which there was no spidey sense"; that run: nine unwarned hits).
        // So the events are blocked while he is the host's. His task is steer()'s below: the aim hold from the job's start to the shot, a move
        // that keeps the gun on the hero and does not fire in between (the user, 2026-10-13: "moving is better").
        a.sinceShot += dt;
        bool hold = a.phase == Attacker::Phase::Aim;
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
                    hold = true;
                } else if (a.wait <= kSettle && offer_ <= kSettle && los && jobs < cap) {
                    hold = true;  // the offer is due: he stands before the warning, not in it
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
        steer(ped, self, a, std::hypot(chest.x - at.x, chest.y - at.y), hold, dt);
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

float GtaThreats::random(float lo, float hi) {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return lo + (hi - lo) * float(rng_ & 0xFFFFFF) / float(0x1000000);
}

void GtaThreats::steer(int ped, int self, Attacker& a, float dist, bool hold, float dt) {
    static const Hash kAimTask = MISC::GET_HASH_KEY("SCRIPT_TASK_AIM_GUN_AT_ENTITY");
    static const Hash kMoveTask = MISC::GET_HASH_KEY("SCRIPT_TASK_GO_TO_COORD_WHILE_AIMING_AT_ENTITY");
    const auto running = [&](Hash task) {
        if (a.taskAge < 0.6f) return true;
        const int status = TASK::GET_SCRIPT_TASK_STATUS(ped, task);
        return status == 0 || status == 1;
    };
    const auto aim = [&](const char* why) {
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, true);
        TASK::TASK_AIM_GUN_AT_ENTITY(ped, self, -1, false);
        a.mode = Attacker::Mode::Hold;
        a.taskAge = 0;
        a.tasked = true;
        note("%s attacker=%d range=%.2f", why, ped, dist);
    };
    a.dwell -= dt;
    a.taskAge += dt;
    a.moveLeft -= dt;
    a.moveAge += dt;
    if (hold || a.mode == Attacker::Mode::None) {
        // From a walk the aim task takes about a second to bring him to a stop (measured: 1.5 m/s at the switch, 0.25 m/s a second later), the
        // stand-still task 0.35 s: he stops first and takes up the aim at a stand, so he is still from the warning to the shot.
        const bool walking = (a.mode == Attacker::Mode::Move || a.mode == Attacker::Mode::Stop) && ENTITY::GET_ENTITY_SPEED(ped) > kStill;
        if (walking && (a.mode == Attacker::Mode::Move || a.moveAge < 1.0f)) {
            if (a.mode == Attacker::Mode::Move) {
                PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, true);
                TASK::TASK_STAND_STILL(ped, 3000);
                a.taskAge = 0;
                a.mode = Attacker::Mode::Stop;
                a.moveAge = 0;
                note("stop attacker=%d range=%.2f", ped, dist);
            }
            return;
        }
        // A task GTA dropped is given again ("retask")
        if (a.mode != Attacker::Mode::Hold || !running(kAimTask)) {
            const bool dropped = a.mode == Attacker::Mode::Hold;
            aim(dropped ? "retask" : hold ? "hold" : "start");
            a.dwell = random(0.5f, 1.2f);
        }
        return;
    }
    const bool arrived = a.mode == Attacker::Mode::Move && !running(kMoveTask);
    const bool outOfBand = dist < kCloseIn || dist > kFar;
    if (a.mode == Attacker::Mode::Hold && !running(kAimTask)) return aim("retask");  // GTA dropped the hold between his moves
    if (a.mode == Attacker::Mode::Move && !arrived && a.moveLeft > 0 && (!outOfBand || a.moveAge < 1.0f)) return;
    if (arrived) {
        // he stops a moment where he is, as a shooter does, before the next move
        aim("arrive");
        a.dwell = random(0.5f, 1.2f);
        return;
    }
    if (a.mode == Attacker::Mode::Hold && a.dwell > 0 && !outOfBand) return;
    // choose the next destination on a ring around the hero (the horizontal plane), reached by the navmesh
    const GVec me = g(ENTITY::GET_ENTITY_COORDS(self, true)), from = g(ENTITY::GET_ENTITY_COORDS(ped, true));
    const float bearing = std::atan2(from.y - me.y, from.x - me.x);
    const char* kind = outOfBand ? (dist < kCloseIn ? "back" : "close") : "strafe";
    for (int attempt = 0; attempt < 6; ++attempt) {
        float radius, angle;
        if (outOfBand) {
            // the ring's point nearest him, then others round the ring and nearer / farther from it when that one is off the navmesh
            radius = kPreferred + (attempt == 0 ? 0.0f : random(-1.5f, 3.0f));
            angle = bearing + random(-0.35f, 0.35f) * float(1 + 2 * attempt);
        } else {
            radius = std::clamp(dist + random(-1.5f, 1.5f) + 0.3f * (kPreferred - dist), kBandLo, kBandHi);  // a pull to the preferred range
            angle = bearing + float(a.strafe) * random(0.45f, 1.0f);  // 26 .. 57 deg round him: the chord stays 5.9 m from him at least
        }
        const GVec want = {me.x + std::cos(angle) * radius, me.y + std::sin(angle) * radius, from.z};
        Vector3 safe{};
        if (PATH::GET_SAFE_COORD_FOR_PED(want.x, want.y, want.z, false, &safe, 16) &&
            std::hypot(safe.x - want.x, safe.y - want.y) < 2.5f && std::fabs(safe.z - from.z) < 3.0f &&
            std::hypot(safe.x - me.x, safe.y - me.y) >= kBandLo - 1.0f) {
            // strafing walks; stepping back and closing in run (a hero who rolls 2.5 m every half second outruns a walk)
            // shooting off: the gun stays on the hero and the shots are the host's (SET_PED_SHOOTS_AT_COORD at the job's end)
            TASK::TASK_GO_TO_COORD_WHILE_AIMING_AT_ENTITY(ped, safe.x, safe.y, safe.z, self, std::string(kind) == "strafe" ? 1.0f : 2.0f,
                                                          false, 0.6f, 1.5f, true, 0, true, MISC::GET_HASH_KEY("FIRING_PATTERN_SINGLE_SHOT"),
                                                          kMoveMax);
            a.mode = Attacker::Mode::Move;
            a.taskAge = 0;
            a.moveLeft = random(1.2f, 2.4f);
            a.moveAge = 0;
            note("move attacker=%d kind=%s range=%.2f to=%.2f,%.2f", ped, kind, dist, safe.x, safe.y);
            return;
        }
        a.strafe = -a.strafe;  // that side is blocked: the other
    }
    a.dwell = random(0.4f, 0.8f);  // nowhere to go: he stands and tries again
    if (a.mode != Attacker::Mode::Hold) aim("blocked");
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
    // The halo: MSM2's hero_danger_rings while the warning is on. It shows 2 frames after the event, fades in over 3 and grows from
    // 0.38 to full size over 8 (dev/spidersense-1 n=3333..3340: first visible 3 frames after the registration, full at 11);
    // the fade out stays the host's 0.1 s. The red glow comes in over 0.05 s.
    haloAge_ = out.halo ? haloAge_ + dt : 0.0f;
    halo_ = std::clamp(halo_ + (out.halo ? dt : -dt) / kHaloFadeOut, 0.0f, 1.0f);
    red_ = std::clamp(red_ + (out.imminent ? dt : -dt) / kRedFade, 0.0f, 1.0f);
    const GVec head = bone(self, kBoneHead);
    const GVec camPos = toGta(row(camera, 3));
    const GVec camUp = toGta(row(camera, 1)), camFwd = toGta(row(camera, 2));
    const GVec camRight = unit(cross(camFwd, camUp));
    if (halo_ > 0 && GRAPHICS::HAS_STREAMED_TEXTURE_DICT_LOADED(kDict)) {
        const float shown = haloShown(haloAge_) * halo_;
        const float scale = out.halo ? haloScale(haloAge_) : 1.0f;
        if (shown > 0) {
            // the glow over the scene (a screen sprite: MSM2's tints the hero too)
            float sx, sy, ex, ey;
            const GVec edge = add(head, camRight, kHaloRadius * kGlowEdge * scale);
            if (red_ > 0 && GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(head.x, head.y, head.z, &sx, &sy) &&
                GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(edge.x, edge.y, edge.z, &ex, &ey)) {
                const float aspect = GRAPHICS::GET_ASPECT_RATIO(false);
                const float w = 2.0f * std::hypot(ex - sx, (ey - sy) / aspect);
                GRAPHICS::DRAW_SPRITE(kDict, "ss_glow", sx, sy, w, w * aspect, 0.0f, 255, 255, 255, int(255 * red_ * shown), false, 0);
            }
            // the rings: a camera-facing quad behind the head (the head hides its middle, as in MSM2)
            const GVec centre = add(add(head, {0, 0, 1}, kHaloLift), camFwd, kHaloBack);
            const float r = kHaloRadius * kHaloEdge * scale;
            const GVec corner[4] = {add(add(centre, camRight, -r), camUp, r), add(add(centre, camRight, r), camUp, r),
                                    add(add(centre, camRight, r), camUp, -r), add(add(centre, camRight, -r), camUp, -r)};
            const int tint = int(255 - 60 * red_);  // the rings turn pink in the red stage (dev/spidersense-1 n=3397)
            if (texturedBudget().take(MISC::GET_FRAME_COUNT(), kQuadPolys) == kQuadPolys) texturedQuad("ss_halo", corner, 255, tint, tint, int(255 * shown));
        }
    }
    // The ranged warnings: MSM2's chain of drops (SpiderSenseRangedWarning) from each warned shooter's gun hand to the hero's head,
    // white, red in the perfect window; 8 frames after the registration, fading in over 3. Each drop is a quad facing the camera, its
    // long axis along the chain as the camera sees it, rim toward the hero.
    size_t tracersLeft = tracers_.size();
    for (Tracer& t : tracers_) {
        t.age += dt;
        --tracersLeft;
        const bool perfect = t.lead - t.age <= t.perfect;
        t.red = std::clamp(t.red + (perfect ? dt : -dt) / kRedFade, 0.0f, 1.0f);
        if (!ENTITY::DOES_ENTITY_EXIST(t.attacker) || !GRAPHICS::HAS_STREAMED_TEXTURE_DICT_LOADED(kDict)) continue;
        const float shown = beamShown(t.age);
        if (shown <= 0) continue;
        const GVec from = bone(t.attacker, kBoneRightHand);
        const GVec toShooter = sub(from, head);
        const float length = len(toShooter);
        if (length < kBeadPitch) continue;
        const GVec a = unit(toShooter);
        t.phase = std::fmod(t.phase + kBeadDrift * dt, kBeadPitch);
        // The drops share the frame's textured polys with the web shells (drawbudget.h): each warning an equal share of what is left, every n-th drop when its chain is longer.
        const uint32_t polysPerBead = kQuadPolys * ((t.red < 1) + (t.red > 0));
        const uint32_t beadsWanted = uint32_t((length - t.phase) / kBeadPitch) + 1;
        const uint32_t share = texturedBudget().left(MISC::GET_FRAME_COUNT()) / uint32_t(tracersLeft + 1) / polysPerBead;
        const uint32_t every = ThinEvery(beadsWanted, share);
        uint32_t bead = 0;
        for (float rim = t.phase; rim < length && every; rim += kBeadPitch, ++bead) {
            if (bead % every != 0) continue;
            const GVec mid = add(head, a, rim + kBeadPitch * 0.5f);
            const GVec view = unit(sub(mid, camPos));
            const float depth = dot(sub(mid, camPos), camFwd);
            if (depth < 0.4f) continue;
            const GVec flat = add(a, view, -dot(a, view));  // the chain's direction in the view plane here
            const float m = len(flat);
            const GVec along = m > 1e-3f ? GVec{flat.x / m, flat.y / m, flat.z / m} : camUp;
            const GVec side = unit(cross(view, along));
            const float half = std::max(kBeadPitch * m, kBeadWidth * 0.9f) * 0.5f;
            const float w = kBeadWidth * 0.5f;
            const float fade = std::min(1.0f, (rim + kBeadPitch) / kBeadPitch);  // the last drop slides into the head
            const GVec corner[4] = {add(add(mid, along, half), side, -w), add(add(mid, along, half), side, w),
                                    add(add(mid, along, -half), side, w), add(add(mid, along, -half), side, -w)};
            if (texturedBudget().take(MISC::GET_FRAME_COUNT(), polysPerBead) != polysPerBead) break;
            if (t.red < 1) texturedQuad("ss_bead", corner, 255, 255, 255, int(250 * shown * fade * (1 - t.red)));
            if (t.red > 0) texturedQuad("ss_beadr", corner, 255, 255, 255, int(255 * shown * fade * t.red));
        }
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

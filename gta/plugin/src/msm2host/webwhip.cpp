// HeroStateWebYankAndThrow on the host (webwhip.h): the web whip (kind 0x13) and the web throw of an unarmed ped or a vehicle.
#include "webwhip.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>
#include <map>
#include <stdexcept>
#include <string>

#include "actor_events.h"
#include "coords.h"
#include "msm2/assets.h"
#include "msm2/animgraph.h"
#include "msm2/state_web_yank.h"
#include "msm2/state_web_yank_and_throw.h"
#include "msm2/state_web_yank_and_throw_local.h"
#include "msm2/state_web_yank_and_throw_phase.h"
#include "msm2/state_web_yank_and_throw_proc.h"
#include "msm2/state_web_yank_base_enter.h"
#include "msm2/state_web_yank_flyback_mod.h"
#include "msm2/state_web_yank_local_base.h"
#include "msm2/state_web_yank_null_envs.h"
#include "msm2/state_web_yank_virtuals.h"
#include "ported.h"
#include "webwhip_globals.h"
#include "whipcarry.h"
#include "whipweapon.h"

namespace msm2::state {
// The message under construction (0x3133b60 buffer + class pointer): the Local's batches fill it, nothing sends it on the host.
struct AtMsg {
    uint8_t b[0x440];
};
}  // namespace msm2::state

namespace msm2host {

WebThrowLog g_webThrowLog;

namespace st = msm2::state;

namespace {

template <class T> T ld(const uint8_t* b, size_t off) {
    T v;
    std::memcpy(&v, b + off, sizeof v);
    return v;
}
template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
void put64(uint8_t* b, size_t off, const void* p) {
    const uint64_t v = reinterpret_cast<uint64_t>(p);
    std::memcpy(b + off, &v, 8);
}

constexpr uint32_t kHeroId = 1;  // the hero's entity id in the state's words (a GTA ped's is its handle)
// Component classes of the ped (the ClassInfo RVAs the ports ask FindComp for).
constexpr uint32_t kHitReactClass = 0xadf08f0, kMeleeClass = 0xae90a30, kWamClass = 0xb21e790, kProcClass = 0xb240010, kBaseClass = 0xb2404b0;
constexpr uint32_t kPerkClass = 0xb6b9bf0;  // WebWhipPitchPerk's ClassInfo (docs/re/web-yank.md)
constexpr uint32_t kBotClass = 0xad6ec60;   // Bot: the state's test for a bot target (the YankThrowBotData block, the clips' bot variant)
constexpr uint32_t kThrowRecord = 0x1111a067;  // BotReactAttachedToWebNodeDef: the reaction record HTM +0x268 takes for a throw
constexpr uint32_t kMeleeButton = 0x2221b6d3;  // kMelee: the perk's fast throw press (PerkOverride), not hosted
constexpr uint32_t kSizeLarge = 2;          // MeleeInteractablePrius Size kLarge (enum 0x32b52f24), the MeleeInteractable's +0x80
constexpr float kPi = 3.14159265f;
constexpr float kPedHold = 0.95f;  // where the web takes a standing ped: its pelvis over its feet (the hunter's clips' standing pelvis height)
// [ours] The web throw made in the air plays MSM2's own air throw of a grabbed thing (the user, 2026-10-22, on the grab from a roof: "he also looks like he's standing midair. see if
// theres a more appropriate msm animation to use here thats more like throwing someone midair? ik he can do this with fire hydrants and boxes"): HeroStateWebYankAndThrowDown, which MSM2
// requests for a throwable in the air (HTM +0x270 0x110dd50) and whose processor sets (0x129c6e0, read) the yank class WebYank_Intro_2H, the pull WebSling_ThrowDown_Intro
// (aggro_airattack_sling_toss_intro) and the throw WebSling_ThrowDown (aggro_airattack_sling_toss, release at 0.83 s); its line fire is WebSling_ThrowDown_Fire. That state is not ported: our
// HeroStateWebYankAndThrow (the ground's, ported) takes those classes instead of its WebSling_Spin_Yank / WebSling_Spin_Throw and goes from the pull straight to the throw (the data's bit
// the whip's request sets, +0x7d bit 2), the thing circling him through the throw clip's 0.83 s before its release.
constexpr uint32_t kAirLine = 0xf48fd357, kAirYank = 0x367f6001, kAirThrow = 0xee1c4784;  // WebSling_ThrowDown_Fire / _Intro / WebSling_ThrowDown
constexpr uint32_t kGroundLine = 0xc4e9885e, kGroundYank = 0x39908058, kGroundThrow = 0x5f20b9f2;  // WebSling / WebSling_Spin_Yank / WebSling_Spin_Throw
constexpr int kJerkShake = 3, kCatchShake = 2;  // [ours] camerashake_meleeimpact heavy at the jerk of a vehicle's yank, medium at its catch on the circle
// AllowHeroTransitionEvent and its AllowedTransitions field; the range events 0x14563e0 reads (AllowEarly, Lock, Unlock, AllowCombo transitions): as melee.cpp's window.
constexpr uint32_t kAllowTransition = 0xad5d536a, kAllowedTransitions = 0x6b90827d;
constexpr float kAirYankSlow = 1.5f;  // [ours] the air throw of a person: its yank takes this many times the install's duration (a ped 8 m away: the phase before the throw 0.17 s to 0.26 s)
constexpr uint32_t kStopWebLine = 0x430d2232, kReleaseEvent = 0xa166aa82, kReleaseMarker = 0xb4549942;
constexpr uint32_t kRangeEvents[4] = {0x3bff28c9, 0x74afcc3f, 0xcfa2c928, 0x07eff416};
constexpr uint32_t kStanceDefault = 0x28320e0e;  // the ground stance's hash (HeroStateWebYankAndThrow's data +0x64 default)

// An actor record the ports read: +0 the object (the matrix), +8 / +0xc the id's parts (the hero's and the ped's).
struct ActorRec {
    alignas(8) uint8_t rec[0x90]{};
    alignas(8) uint8_t object[0x90]{};
    void set(uint32_t id, const Mat4& m) {
        std::memcpy(object, &m, sizeof m);
        const float one = 1.0f;
        put(object, 0x70, one), put(object, 0x74, one), put(object, 0x78, one);
        const uint8_t* o = object;
        std::memcpy(rec, &o, 8);
        put<uint16_t>(rec, 8, uint16_t(id >> 20 & 0x7ff));
        put<uint32_t>(rec, 0xc, id & 0xfffff);
    }
};

}  // namespace

struct HostWebWhip::Impl {
    st::AndThrowProc p{};
    st::AndThrowLocal l{};
    uint8_t data[0xb4]{};
    const WebWhipFrame* f = nullptr;
    bool active = false, requested = false, armed = false, taken = false;
    // What the state's target is: the armed ped's weapon (the whip), an unarmed ped or a vehicle (the web throw).
    enum class Target { Weapon, Person, Object } what = Target::Weapon;
    bool gone = false;  // the vehicle left the world: the state finds no target and ends itself
    bool air = false, airLine = false;  // [ours] the throw was requested in the air: the air classes (kAir*), and the air's line fire (the bake has it)
    WhipCarry carry;
    uint32_t carryClass = 0;  // the hero's clip class the carried ped was told last (the react node's MatchSourceAnim)
    WhipWeapon weapon;
    alignas(8) uint8_t flybackMod[0x80]{};  // the FlybackReactionMod the throw's release makes on the weapon actor (0xb2624b0)
    bool hasFlybackMod = false;
    std::vector<std::array<uint8_t, 0x18>> spinEntry;  // the hero config's PerSpinData as the code reads it (0x1f487a0(cfg + 0xd08, i))
    uint32_t weaponHandle = 0;
    bool held = false;  // the ped is held for the weapon's strike (MeleeGuests::weaponHold)
    bool wamAttached = false;  // MiStart (the hit test) attaches the WebAttachedMotion to the target: the phase step of the entry frame runs before it
    int ped = 0;  // the target's handle: the ped (the whip, the web throw) or the vehicle
    double entered = 0;
    Trace tr;
    // The clip images the ports read through the graph's calls (0x28cc1a0 / 0x28b6720): the instance's hash +0, layer +0x1e, previous phase +0x3f0, phase +0x3f4,
    // duration +0x400 and rate +0x404, rebuilt for each call of the host (the instances live until the owner's next advance).
    struct Image {
        alignas(8) uint8_t b[0x420]{};
        const msm2::animgraph::Instance* in = nullptr;
    };
    std::map<const msm2::animgraph::Instance*, Image> images;
    std::map<uint32_t, const msm2::animgraph::Instance*> probes;  // GraphClipHandle's probes by handle (they are not in the graph's lookup)
    WebWhipPerk perkData;
    alignas(8) uint8_t perkRec[0x40]{};
    bool perked = false;
    uint32_t lastRequested = 0;  // the handle of the last class requested: the clip 0x3256ed0 (ConfigValue) reads
    std::vector<uint32_t> before;  // the layer-0 instances of the state before (graphRecord)
    Vec3 pedPos{}, heroPos{};
    throwaim::Point aim;  // the web throw's aim point of the last frame (throwaim.h)
    float relSmooth = 0.0f, relWeight = 0.0f;  // faceTarget: the web end's bearing in the hero's frame, smoothed, and its weight
    // The objects the state reaches through its cache, the ped and the lines: blocks the ports read and write (zero unless named).
    alignas(16) uint8_t cache[0x330]{}, graphRec[0x100]{}, swingObj[0x100]{}, mgrRec[0x100]{}, mi[0x300]{}, wamT[0x200]{}, hitReact[0x100]{}, heroConfig[0x1000]{};
    alignas(16) uint8_t lineObj[4][0x100]{}, posted[0x200]{}, scratch[0x200]{}, zero16[0x10]{}, wamUser[4][0x200]{};
    ActorRec hero, target;
    st::AtMsg msg{};
    std::map<uint32_t, uint8_t*> handles;
    uint32_t nextHandle = 1;

    st::AtGlobals gAt = whipg::MakeAtGlobals();
    st::AtProcGlobals gProc = whipg::MakeAtProcGlobals();
    st::AtRunGlobals gRun = whipg::MakeAtRunGlobals();
    st::AtPhaseGlobals gPhase = whipg::MakeAtPhaseGlobals();
    st::WybGlobals gWyb = whipg::MakeWybGlobals();
    st::WyvGlobals gWyv = whipg::MakeWyvGlobals();

    uint32_t pedId() const { return uint32_t(ped); }
    float now() const { return float(f->now); }
    st::TransitionWindow& window() { return *reinterpret_cast<st::TransitionWindow*>(l.b + 0x344); }
    const uint8_t* entityRec(uint32_t id) const {
        if (id == kHeroId) return hero.rec;
        if (ped != 0 && id == pedId() && !gone) return target.rec;
        return nullptr;
    }
    const uint8_t* findComp(const uint8_t* actor, uint32_t cls) {
        if (actor == hero.rec) {
            if (cls == kPerkClass) return perked ? perkRec : nullptr;
            return (cls == kProcClass || cls == kBaseClass) ? p.b : nullptr;
        }
        if (actor != target.rec) return nullptr;
        // The target's components: the whip's weapon and a vehicle are MeleeInteractables, an unarmed ped is a Bot with a HitReactGame.
        if (cls == kMeleeClass) return what == Target::Object || (what == Target::Weapon && armed) ? mi : nullptr;
        if (cls == kHitReactClass) return what == Target::Person || (what == Target::Weapon && armed) ? hitReact : nullptr;
        if (cls == kBotClass) return what == Target::Person ? hitReact : nullptr;
        if (cls == kWamClass) return wamAttached ? wamT : nullptr;
        return nullptr;
    }
    msm2::animgraph::Graph& g() { return f->anim->heroGraph(); }
    // The graph component's record ([[cache]+0x50]: +0xa0 / +0xa8 as the state tests them): layer 0 has an active non-looping clip, and one of them has ended (the
    // graph's completion mask 0x28d4560; the replay of the entry frames sets the same pair, tests/state/web_yank_and_throw_phase_replay.cpp).
    // OURS: the clips that were on the layer before the state entered do not count. The takes' whips enter in the middle of the line fire's clip (RB takes the whip
    // 20 frames into its 50), so no ended clip is there; the host's line fire is over when it asks for the yank, and its ended clip, still blending out, read as "the
    // yank clip is done" in the entry frame: the yank phase (9 .. 12 frames in the takes) was skipped in the game (web_whip 104 frames live where the takes'
    // game time is 113 .. 115 frames of 1/60 s).
    void graphRecord() {
        uint64_t playing = 0, ended = 0;
        for (const msm2::animgraph::Instance* in : g().Layer(0)) {
            if (std::find(before.begin(), before.end(), in->handle) != before.end()) continue;
            if (!(in->flags & msm2::animgraph::kActive) || (in->flags & msm2::animgraph::kLoop)) continue;
            playing = 1;
            if (in->flags & msm2::animgraph::kEnded) ended = 1;
        }
        std::memcpy(graphRec + 0xa0, &playing, 8), std::memcpy(graphRec + 0xa8, &ended, 8);
    }
    void frameIn(const WebWhipFrame& fr) {
        if (!fr.anim) throw std::logic_error("Web Whip: no hero anim graph");
        f = &fr;
        images.clear(), probes.clear();
        graphRecord();
        perked = fr.perk != nullptr;
        if (perked) perkData = *fr.perk;
        heroPos = row(fr.hero, 3);
        hero.set(kHeroId, fr.hero);
        if (ped && what == Target::Object) {
            // A vehicle: its origin under the hero's axes (the state reads the position only); once thrown it is the world's and the state keeps the last record.
            if (carry.stage != WhipCarry::Stage::Thrown) {
                const World::Carryable c = fr.world->carryable(ped);
                gone = c.kind == World::Carryable::Kind::None;
                if (!gone) pedPos = c.pos;
            }
            Mat4 pm = fr.hero;
            pm.r[3] = {pedPos.x, pedPos.y, pedPos.z, 1.0f};
            target.set(pedId(), pm);
            std::memcpy(wamT + 0xd0, &pedPos, 12);
        } else if (ped) {
            const Mat4 pm = fr.world->pedMatrix(ped);
            pedPos = row(pm, 3);
            target.set(pedId(), pm);
            std::memcpy(wamT + 0xd0, &pedPos, 12);
        }
    }
    uint8_t* image(const msm2::animgraph::Instance& in) {
        Image& im = images[&in];
        im.in = &in;
        std::memset(im.b, 0, sizeof im.b);
        const uint32_t hash = in.cls->hash();
        std::memcpy(im.b, &hash, 4);
        im.b[0x1e] = uint8_t(in.layer);
        std::memcpy(im.b + 0x3f0, &in.prevPhase, 4), std::memcpy(im.b + 0x3f4, &in.phase, 4);
        std::memcpy(im.b + 0x400, &in.duration, 4), std::memcpy(im.b + 0x404, &in.rate, 4);
        return im.b;
    }
    const msm2::animgraph::Instance* instanceOf(const uint8_t* clip) const {
        for (const auto& [in, im] : images)
            if (im.b == clip) return in;
        return nullptr;
    }
    // 0x28b6720: the clip of a handle (a live instance or one of this call's probes).
    uint8_t* clipOf(uint32_t handle) {
        if (const auto it = probes.find(handle); it != probes.end()) return image(*it->second);
        const msm2::animgraph::Instance* in = g().ByHandle(handle);
        return in ? image(*in) : nullptr;
    }
    // EntityConfig_Float over an instance (0x3256ed0 / 0x3257000): the first event of the type, its time; -1 without.
    float eventTime(const msm2::animgraph::Instance* in, uint32_t type) {
        if (!in) return -1.0f;
        const auto e = g().FirstEvent(*in, type);
        return e ? e->time : -1.0f;
    }
    // The clip 0x3256ed0 reads: the one the state requested last (the throw's config values are read right after its request, before the graph has clocked it), else layer 0's.
    const msm2::animgraph::Instance* configClip() {
        if (const msm2::animgraph::Instance* in = lastRequested ? g().ByHandle(lastRequested) : nullptr) return in;
        return g().Current(0);
    }
    // INFERRED: 0x11609d0 (no port, no decompilation in the repo) writes the web line's end time of the clip to both outputs: all three takes' throw clip (cdead51e) has +0x2a4 =
    // +0x2a8 = 0.299974 = its StopWebLineEvent (0x430d2232), and the yank clip, which has none, leaves 1e30 (the "absent" branch of AtVfC8).
    float lineEnd(const msm2::animgraph::Instance* in) { return eventTime(in, kStopWebLine); }
    // 0x3256ed0(actor, hash, 0). The throw's release time (0xa166aa82) is a payload event of the unperked throw clips and, in the perked whip clips, a payload-less marker
    // (kMarkerRelease, graph_data.py MARKER_EVENTS): the takes' +0x348 is the marker's time in all three whips, which is how the alias is known (not from MSM2's code).
    float configValue(uint32_t hash) {
        const msm2::animgraph::Instance* in = configClip();
        const float t = eventTime(in, hash);
        return t < 0.0f && hash == kReleaseEvent ? eventTime(in, kReleaseMarker) : t;
    }
    float layerRate() {
        const msm2::animgraph::Instance* c = g().Current(0);
        return c ? c->rate : 1.0f;
    }
    uint32_t request(uint32_t cls, float blend) {
        if (air && what != Target::Weapon) {  // [ours] the air throw's classes (kAir*) in place of the ground's, whichever way the state asks for them
            if (cls == kGroundYank) cls = kAirYank;
            else if (cls == kGroundThrow) cls = kAirThrow;
            else if (cls == kGroundLine && what == Target::Object && airLine) cls = kAirLine;
        }
        const uint32_t h = g().Request(cls, blend);
        if (h == msm2::animgraph::kMissingClassHandle) throw std::runtime_error("Web Whip: the hero graph has no class " + std::to_string(cls));
        lastRequested = h;
        tr.classes.push_back(cls);
        return h;
    }
    // The Local base's per-frame window (0x14563e0 on layer 0's clip, as the takes' Local holds it: docs/log/claude-yankport.md "Round nine"): the range events and the
    // AllowHeroTransition events of the instance playing.
    void fillWindow() {
        const msm2::animgraph::Instance* c = g().Current(0);
        if (!c) {
            st::TransitionWindowFill(window(), nullptr, false);
            return;
        }
        st::TransitionWindowClip clip{eventTime(c, kRangeEvents[0]), eventTime(c, kRangeEvents[1]), eventTime(c, kRangeEvents[2]), eventTime(c, kRangeEvents[3]), c->duration, {}};
        for (const auto& e : g().EventsOf(*c, kAllowTransition)) {
            const auto* mask = e.ev->Field(kAllowedTransitions);
            if (!mask) throw std::runtime_error("Web Whip: an AllowHeroTransitionEvent without AllowedTransitions");
            clip.events.push_back({*mask, e.time});
        }
        st::TransitionWindowFill(window(), &clip, false);
    }
    // The weapon leaves the ped's hand (the hit test's MiStart in the entry frame): the world's prop, moved by WhipWeapon from here; the ped is held where it stands until
    // the weapon's strike (the takes: it does not move until then).
    void takeWeapon(float) {
        if (taken) return;
        taken = true;
        wamAttached = true;
        tr.weaponFrame = tr.frames;
        const World::WeaponTaken w = f->world->takeWeapon(ped);
        if (!w.taken) return;
        weaponHandle = w.handle;
        weapon.take(w.hand);
        if (f->guests) f->guests->weaponHold(ped), held = true;
    }
    // The weapon's frame, after the state's step and the graph advance: the pose's right web end, the release (the throw clip's time past +0x348) and the ped's chest in.
    void weaponStep() {
        if (weapon.stage == WhipWeapon::Stage::None) return;
        WhipWeapon::In in;
        in.dt = f->dt;
        in.hero = f->hero;
        Mat4 end{};
        if (const auto loc = f->anim->posedLocator(msm2::assets::NameHash("igLoc_RT_webEnd"))) {
            end = msm2::Mul(*loc, f->hero);
            in.webEnd = &end;
        }
        const float release = ld<float>(p.b, 0x348);
        in.throwPhase = p.b[0x2fc] == 4;
        in.released = in.throwPhase && release >= 0.0f && g().LayerTime(0) >= release;
        if (!f->world->pedBone(ped, msm2::assets::NameHash("igLoc_chest"), &in.target)) in.target = {pedPos.x, pedPos.y + 1.1f, pedPos.z};
        const bool wasFlying = weapon.stage == WhipWeapon::Stage::Flight;
        const bool hit = weapon.step(in);
        if (!wasFlying && weapon.stage == WhipWeapon::Stage::Flight && tr.releaseFrame < 0) tr.releaseFrame = tr.frames;
        if (weaponHandle) f->world->placeWeapon(weaponHandle, weapon.matrix(f->hero));
        if (!hit) return;
        tr.strikeFrame = tr.frames;
        Vec3 dir{weapon.vel.x, 0.0f, weapon.vel.z};
        float l = std::sqrt(dir.x * dir.x + dir.z * dir.z);
        if (l < 1e-4f) dir = {pedPos.x - heroPos.x, 0.0f, pedPos.z - heroPos.z}, l = std::sqrt(dir.x * dir.x + dir.z * dir.z);
        dir = l > 1e-4f ? dir * (1.0f / l) : Vec3{0.0f, 0.0f, 1.0f};
        if (weaponHandle) f->world->dropWeapon(weaponHandle, Vec3{dir.x * 3.0f, 2.0f, dir.z * 3.0f});  // the weapon bounces off the ped
        if (f->guests) f->guests->weaponStrike(ped, dir, hasFlybackMod ? ld<float>(flybackMod, 0x48) : 1.0f);
        held = false;
    }
    // The state ended (exit or a hand-back): a weapon still on the web falls where it is and the ped goes back to GTA.
    void weaponEnd() {
        if (weapon.stage != WhipWeapon::Stage::None && weapon.stage != WhipWeapon::Stage::Done && weaponHandle) f->world->dropWeapon(weaponHandle, Vec3{});
        if (held && f->guests) f->guests->weaponRelease(ped);
        held = false;
        weapon = {};
        weaponHandle = 0;
    }
    // MSM2's event posts of the state (0x2a3eea0: HeroWebYankAndThrowEvent, HeroWebYankEvent to the hero, WebYankAndThrowVictimYankedEvent to the target) go to the
    // Conduits of the actor they are posted to (actor_events.h): the hero's, or a ped's. The caller fills the returned payload. A vehicle has no Conduits (MSM2 has no
    // vehicle on a web), so its events are dropped into a scratch buffer.
    uint8_t* post(uint32_t key, uint32_t to) {
        if (to == kHeroId) return sendActorEvent(key);
        if (what == Target::Person && to == pedId()) return sendEnemyActorEvent(ped, pedPos.x, pedPos.y, pedPos.z, key);
        std::memset(posted, 0, sizeof posted);
        return posted;
    }
    // ---- the web throw's target (whipcarry.h)
    // The state's hit test reached the target: a vehicle's MiStart, a ped's reaction of kind 0x1d (0xbe0df0) with its BotWebAttachedMarker. It is on the web from here.
    void attach() {
        if (carry.stage != WhipCarry::Stage::Line) return;
        wamAttached = true;
        tr.weaponFrame = tr.frames;
        aim = {};
        carry.attach(what == Target::Person ? Vec3{pedPos.x, pedPos.y + kPedHold, pedPos.z} : pedPos);
        if (what == Target::Object) f->world->carryTake(ped);
        else if (f->guests) f->guests->carryBegin(ped, carryClass = tr.classes.empty() ? 0 : tr.classes.back());
    }
    // OURS (throwaim.h): the aim point from the shown camera, every frame from the yank to the release; the state's throw vector +0x314 is the heading from the hero to it.
    void updateAim() {
        const Vec3 hero = row(f->hero, 3);
        const Mat4 cam = f->hooks->camera();
        aim = what == Target::Object ? throwaim::point(*f->world, cam, hero, ped, throwaim::kVehicleSpeed, throwaim::kVehicleDrag, aim.entity) : throwaim::point(*f->world, cam, hero, ped, throwaim::kPersonSpeed, throwaim::kPersonDrag, aim.entity);
        g_webThrowLog.aim = aim.at, g_webThrowLog.aimHit = aim.hit, g_webThrowLog.aimEntity = aim.entity;
        const Vec3 d{aim.at.x - hero.x, 0.0f, aim.at.z - hero.z};
        const float l = std::sqrt(d.x * d.x + d.z * d.z);
        if (l > 1.0f) put<float>(p.b, 0x314, d.x / l), put<float>(p.b, 0x318, 0.0f), put<float>(p.b, 0x31c, d.z / l);
    }
    // The throw vector's heading (+0x314, +0x31c), the hero's facing without one.
    Vec3 throwDir() const {
        Vec3 d{ld<float>(p.b, 0x314), 0.0f, ld<float>(p.b, 0x31c)};
        float l = std::sqrt(d.x * d.x + d.z * d.z);
        if (!(l > 1e-4f)) d = {f->hero.r[2].x, 0.0f, f->hero.r[2].z}, l = std::sqrt(d.x * d.x + d.z * d.z);
        return l > 1e-4f ? d * (1.0f / l) : Vec3{0.0f, 0.0f, 1.0f};
    }
    // 0x129a670, read from Hex-Rays and the constants (not ported: no oracle of its own): the angle about up from the hero's facing to the throw vector +0x314
    // (0x3127b50: the arc cosine of their dot, negative when b.x * a.z - a.x * b.z is), taken the long way round, minus two pi, from pi less a quarter pi (the kinds
    // that spin, +0x39d bit 4) on. The Local's update turns the hero by it over the throw clip's time to +0x37c. The whip (kind 0x13) keeps the answer 0 it was merged
    // and seen live with.
    float throwAngle() const {
        if (what == Target::Weapon) return 0.0f;
        const Vec3 a = row(f->hero, 2), b = ld<Vec3>(p.b, 0x314);
        const float dot = std::fmin(std::fmax(a.x * b.x + a.y * b.y + a.z * b.z, -1.0f), 1.0f);
        const float angle = std::acos(dot) * (b.x * a.z - a.x * b.z >= 0.0f ? 1.0f : -1.0f);
        const float limit = kPi - ((p.b[0x39d] & 0x10) ? 0.25f * kPi : 0.0f);
        return angle >= limit ? angle - 2.0f * kPi : angle;
    }
    // The carried target's frame, after the state's step and the graph advance; `released`: the state's throw flag (+0x39c bit 0) turned on in this step.
    // OURS: the hero faces the thing on his web (the user, 2026-10-14: "his hands sometimes move weird depending on where he was looking and where the target was"). MSM2's own
    // whip holds the weapon on the pose's right web end, so the arm reaches it whatever way it is; the circle here is ours (whipcarry.h) and the clip's root turn is applied by
    // the mover only in part, so the arm swung in its own place while the thing circled and the line crossed him. Through the line, the pull (phases 0 .. 2) he faces the thing; in
    // the spin (3) his facing is the thing's bearing less the web end's bearing in his own frame (smoothed, eased in), which puts the web end, the hand that holds the line,
    // on the thing's bearing: the body turns with the circle. The throw (4) is the Local's own turn to the aim.
    void faceTarget(bool released) {
        if (what == Target::Weapon || released || carry.stage == WhipCarry::Stage::None || carry.stage == WhipCarry::Stage::Thrown) return;
        if (carry.followEnd && carry.stage == WhipCarry::Stage::Carry) return;  // the web end is behind him and over him as he turns over: he does not turn to it
        const uint8_t phase = p.b[0x2fc];
        if (phase >= 4) {
            relWeight = 0.0f;
            return;
        }
        const Vec3 o{f->hero.r[3].x, f->hero.r[3].y, f->hero.r[3].z};
        const float dx = carry.pos.x - o.x, dz = carry.pos.z - o.z;
        if (dx * dx + dz * dz < 0.25f) return;
        float bearing = std::atan2(dx, dz);
        if (phase == 3) {
            if (const auto loc = f->anim->posedLocator(msm2::assets::NameHash("igLoc_RT_webEnd")); loc && loc->r[3].x * loc->r[3].x + loc->r[3].z * loc->r[3].z > 1.0f) {
                const float raw = std::atan2(loc->r[3].x, loc->r[3].z);
                if (relWeight <= 0.0f) relSmooth = raw;
                float d = raw - relSmooth;
                d -= 2.0f * kPi * std::floor((d + kPi) / (2.0f * kPi));
                relSmooth += d * (1.0f - std::exp(-f->dt / 0.05f));
                relWeight = std::fmin(1.0f, relWeight + f->dt / 0.15f);
                bearing -= relSmooth * relWeight;
            }
        } else {
            relWeight = 0.0f;
        }
        f->hooks->face({std::sin(bearing), 0.0f, std::cos(bearing)}, phase == 3);
    }
    void carryStep(bool released) {
        if (!carry.carried()) {
            if (what == Target::Object && carry.stage == WhipCarry::Stage::Line) {  // [ours] the line strains the thing before the jerk (whipcarry.h strain)
                carry.strain(f->dt, f->hero, pedPos);
                f->world->carryLean(ped, carry.toward, carry.lean);
            }
            faceTarget(released);
            return;
        }
        if (what == Target::Person && f->guests && !tr.classes.empty() && tr.classes.back() != carryClass) f->guests->carryClass(ped, carryClass = tr.classes.back());
        if (released) {
            // OURS (throwaim.h): from the place it leaves from to the aim point, horizontally; the pitch reaches it at the launch speed.
            Vec3 dir = throwDir();
            float dist = 0.0f, rise = 0.0f;
            const Vec3 to{aim.at.x - carry.pos.x, 0.0f, aim.at.z - carry.pos.z};
            const float l = std::sqrt(to.x * to.x + to.z * to.z);
            if (l > 1.0f) dir = to * (1.0f / l), dist = l, rise = aim.at.y - carry.pos.y;
            carry.stage = WhipCarry::Stage::Thrown;
            tr.releaseFrame = tr.frames;
            WebThrowLog& log = g_webThrowLog;
            log.from = carry.pos, log.person = what != Target::Object;
            ++log.throws;
            if (what == Target::Object) {
                const float kinetic = hasFlybackMod ? ld<float>(flybackMod, 0x48) : 1.0f;
                const float pitch = dist > 0.0f ? throwaim::pitch(WhipCarry::kThrowSpeed * kinetic, dist, rise, throwaim::kVehicleDrag, &log.reached) : WhipCarry::kThrowPitch;
                tr.throwVelocity = WhipCarry::throwVelocity(dir, kinetic, pitch);
                f->world->carryThrow(ped, tr.throwVelocity);
                log.velocity = tr.throwVelocity;
            } else {
                tr.throwVelocity = dir;
                if (f->guests) log.velocity = f->guests->carryThrow(ped, dir, dist, rise);
                if (dist > 0.0f) throwaim::pitch(std::sqrt(log.velocity.x * log.velocity.x + log.velocity.y * log.velocity.y + log.velocity.z * log.velocity.z), dist, rise, throwaim::kPersonDrag, &log.reached);
            }
            log.pitchDeg = std::atan2(log.velocity.y, std::hypot(log.velocity.x, log.velocity.z)) * 57.29578f;
            return;
        }
        WhipCarry::In in;
        in.dt = f->dt;
        in.hero = f->hero;
        in.phase = p.b[0x2fc];
        in.pullTime = ld<float>(p.b, 0x344);
        const float duration = g().LayerDuration(0), clock = g().LayerTime(0), rate = layerRate();
        in.clipPhase = duration > 0.0f ? clock / duration : 0.0f;
        if (in.phase >= 4 && rate > 1e-4f) in.releaseIn = (ld<float>(p.b, 0x348) - clock) / rate;  // the Local's own remain / rate (0x12a3070)
        in.aim = throwDir();
        in.aimPoint = aim.at, in.hasAimPoint = true;
        Mat4 end{};
        if (const auto loc = f->anim->posedLocator(msm2::assets::NameHash("igLoc_RT_webEnd"))) {
            end = msm2::Mul(*loc, f->hero);
            in.webEnd = &end;
        }
        const bool wasCarry = carry.stage == WhipCarry::Stage::Carry;
        carry.step(in);
        if (what == Target::Object && carry.jerked) f->hooks->shake(kJerkShake);  // [ours] the jerk of the yank
        if (what == Target::Object && !wasCarry && carry.stage == WhipCarry::Stage::Carry) f->hooks->shake(kCatchShake);  // and the catch on the circle
        g_webThrowLog.aimIterations = carry.aimIterations, g_webThrowLog.aimResidualDeg = carry.aimResidual * 57.29578f;
        faceTarget(false);
        if (what == Target::Object) {
            f->world->carryMove(ped, carry.pos, f->dt, carry.turn);
            f->world->carryLean(ped, carry.toward, carry.lean);
        }
        else if (f->guests) {
            if (carry.followEnd) {  // OURS (bodyclear.h): the person on the air throw's web end is kept out of the hero's body
                const Body hero = bodyclear::make([&](const char* name, Vec3* at) {
                    try {
                        const auto j = f->anim->posedJoint(msm2::assets::NameHash(name));
                        if (!j) return false;
                        const Mat4 m = msm2::Mul(*j, f->hero);
                        *at = {m.r[3].x, m.r[3].y, m.r[3].z};
                        return true;
                    } catch (const std::exception&) {
                        return false;
                    }
                });
                f->guests->carryBody(ped, hero);
            }
            f->guests->carryPlace(ped, carry.holdMatrix(f->hero), g().LayerDuration(0) > 0.0f ? g().LayerTime(0) / g().LayerDuration(0) : 0.0f);
        }
    }
    // The state ended (exit or a hand-back) with the target still on the web: a vehicle falls where it is, a ped goes back to GTA (the react node's OnAbort).
    void carryEnd() {
        if (carry.carried()) {
            if (what == Target::Object) f->world->carryDrop(ped);
            else if (f->guests) f->guests->carryAbort(ped);
        }
        carry = {};
    }
    // 0x129a0f0 (msm2/state_web_yank_flyback_mod.h, exe-oracle checked): the FlybackReactionMod the throw's release puts on the weapon actor, from the hero config's PerSpinData
    // (the install's, loaded with the perk). The state's calls at the release (AtThrowStep) and at its exit without a throw both end here.
    struct FlybackEnv final : st::FlybackModEnv {
        Impl& o;
        explicit FlybackEnv(Impl& i) : o(i) {}
        const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
        const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override {
            if (a == o.target.rec && cls == 0xb2624b0) return o.hasFlybackMod ? o.flybackMod : nullptr;
            return nullptr;  // no YankForcedTarget on the weapon, no WebWhipPitchWebStatusPerk on the hero
        }
        const uint8_t* HeroConfig(const st::AndThrowProc&) override { return o.heroConfig; }
        const uint8_t* SpinEntry(const uint8_t*, uint32_t index) override { return o.spinEntry[index].data(); }
        void Destroy(const uint8_t*) override { o.hasFlybackMod = false; }
        uint8_t* AddComponent(const uint8_t*, uint32_t) override {
            std::memset(o.flybackMod, 0, sizeof o.flybackMod);
            o.hasFlybackMod = true;
            return o.flybackMod;
        }
        float PerkValue(const uint8_t*) override { return 0.0f; }
    };
    void flyback() {
        FlybackEnv env(*this);
        st::FlybackModFromSpin(p, env);
        if (hasFlybackMod) tr.flybackKinetic = ld<float>(flybackMod, 0x48), tr.flybackThrowDamage = ld<float>(flybackMod, 0x4c);
    }
    // The intro (0x129aa50, from the entry tail or from phase 0's step) writes the clip's rate (+0x404) through the clip record it looked up: the graph's instance takes it.
    void imageRates() {
        for (const auto& [in, im] : images) {
            float rate;
            std::memcpy(&rate, im.b + 0x404, 4);
            if (in == g().Current(0) && rate != in->rate) g().SetRate(rate, 0);
        }
    }
    uint8_t* newLine() {
        uint8_t* b = lineObj[nextHandle % 4];
        std::memset(b, 0, 0x100);
        put<uint32_t>(b, 0x1c, nextHandle);
        put<uint32_t>(b, 0xb8, 1);
        handles[nextHandle++] = b;
        return b;
    }
};

namespace {

using Impl = HostWebWhip::Impl;

struct PhaseEnv;
struct VirtEnv;

// ---- the engine calls of the yank base's OnEnter (st::WybEnv)
struct BaseEnterEnv final : st::NullBaseEnterEnv {
    Impl& o;
    explicit BaseEnterEnv(Impl& i) : o(i) {}
    void StateOnEnter(st::AndThrowProc& p, const uint8_t*) override { p.b[0x25] = 1; }
    void LocCopy(uint8_t* dst, const uint8_t* src) override { std::memcpy(dst, src, 0x40); }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override { return o.findComp(a, cls); }
    const uint8_t* Transform(const uint8_t* e) override { return e == o.hero.rec ? o.hero.object : e == o.target.rec ? o.target.object : nullptr; }
    Vec3 ActorPosition(st::AndThrowProc&) override { return o.heroPos; }
    const uint8_t* ActorTransform(st::AndThrowProc&) override { return o.hero.object; }
    void LineList(st::WybLineList& out) override { out = {}; }
    uint32_t HeroId(st::AndThrowProc&) override { return kHeroId; }
};

// ---- the Local base (st::WylEnv)
struct LocalBaseEnv final : st::NullLocalBaseEnv {
    Impl& o;
    explicit LocalBaseEnv(Impl& i) : o(i) {}
    void InitDriver(st::AndThrowLocal& l) override { put<float>(l.b, 0x18, 1.0f); }
    uint64_t MessageClass(const char*) override { return 1; }
    void DriverEnter(st::AndThrowLocal& l, const uint8_t*) override { l.b[0x25] = 1; }
    void LocCopy(uint8_t* dst, const uint8_t* src) override { std::memcpy(dst, src, 0x40); }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* Transform(const uint8_t* e) override { return e == o.hero.rec ? o.hero.object : e == o.target.rec ? o.target.object : nullptr; }
    Vec3 ActorPosition(st::AndThrowLocal&) override { return o.heroPos; }
    const uint8_t* ActorTransform(st::AndThrowLocal&) override { return o.hero.object; }
    // STAND-IN: the hero's WAM user (HeroWAMUser) objects the Local sets bits on: plain blocks.
    uint8_t* WamObj208() override { return o.wamUser[0]; }
    uint8_t* Obj188() override { return o.wamUser[1]; }
    uint8_t* Obj160() override { return o.wamUser[2]; }
    uint8_t* Obj1b8() override { return o.wamUser[3]; }
    void DriverExit(st::AndThrowLocal& l) override { l.b[0x25] = 0; }
    uint32_t HeroId(st::AndThrowLocal&) override { return kHeroId; }
};

// ---- the line event hit test and the yank duration (st::WyvEnv)
struct VirtEnv final : st::NullVirtualsEnv {
    Impl& o;
    explicit VirtEnv(Impl& i) : o(i) {}
    uint32_t HeroId(st::AndThrowProc&) override { return kHeroId; }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override { return o.findComp(a, cls); }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    Vec3 ActorPosition(st::AndThrowProc&) override { return o.heroPos; }
    Vec3 EntityPosition(const uint8_t* e) override { return e == o.target.rec ? o.pedPos : o.heroPos; }
    const uint8_t* ActorTransform(st::AndThrowProc&) override { return o.hero.object; }
    const uint8_t* HeroConfig(st::AndThrowProc&) override { return o.heroConfig; }
    uint8_t LocQuery(size_t, uint8_t) override { return 1; }
    uint32_t LocHandle(size_t, uint8_t) override { return o.pedId(); }
    Vec3 LocPosition(st::AndThrowProc&, size_t, const Vec3&) override { return o.pedPos; }
    // STAND-IN: 0x1160790 (the line events' times of a clip, *a / *b) has no port and no recording of its own: "absent". 0x11609d0 is INFERRED (see lineEnd).
    void ClipTimes(st::AndThrowProc&, const uint8_t*, float* a, float* b) override { *a = -1.0f, *b = -1.0f; }
    void Call11609d0(st::AndThrowProc&, const uint8_t* clip, float* a, float* b) override { *a = *b = o.lineEnd(o.instanceOf(clip)); }
    float ConfigRange(st::AndThrowProc&, const uint8_t* clip, uint32_t hash) override { return o.eventTime(o.instanceOf(clip), hash); }
    float ConfigValue(st::AndThrowProc&, uint32_t hash) override { return o.configValue(hash); }
    // 0x28ce180(graph, &out, cls, 1): a probe of the class (not in the layers); 0x28cc150 releases it, which the graph does at its next advance.
    uint32_t GraphClipHandle(st::AndThrowProc&, uint32_t cls) override {
        if (!o.g().data().classes.count(cls)) return 0;
        const msm2::animgraph::Instance& in = o.g().Probe(cls);
        o.probes[in.handle] = &in;
        return in.handle;
    }
    uint8_t* ClipLookup(uint32_t handle) override { return o.clipOf(handle); }
    void GraphCall28cc150(st::AndThrowProc&, uint32_t) override {}
    float Angle(const Vec3& a, const Vec3& b) override {
        const float la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z), lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
        if (!(la > 0.0f && lb > 0.0f)) return 0.0f;
        const float c = (a.x * b.x + a.y * b.y + a.z * b.z) / (la * lb);
        return std::acos(c > 1.0f ? 1.0f : c < -1.0f ? -1.0f : c);
    }
    bool MiReady(const uint8_t*) override { return o.what == Impl::Target::Object || o.armed; }
    void MiStart(const uint8_t*, uint32_t, float dur, uint32_t) override {
        if (o.what == Impl::Target::Weapon) o.takeWeapon(dur);
        else o.attach();
    }
    // 0xbe0df0(target, kind, hero): the hit test's reaction to a target without a MeleeInteractable, the unarmed ped of kind 0x1d.
    void Call_be0df0(uint32_t, uint32_t, uint32_t) override { o.attach(); }
    uint8_t* AddComponent(const uint8_t*, uint32_t, const uint32_t*, int) override { return o.scratch; }
    uint8_t* EventBegin() override { return o.scratch; }
    uint8_t* PostMsg(const st::AtPost& a) override { return o.post(a.key, a.hero); }
    void* HandleObject(uint32_t h) override {
        auto it = o.handles.find(h);
        return it == o.handles.end() ? nullptr : it->second;
    }
};

// ---- the processor's and the Local's environments
template <class Base> struct Common : Base {
    Impl& o;
    explicit Common(Impl& i) : o(i) {}
    uint32_t HeroId() override { return kHeroId; }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override { return o.findComp(a, cls); }
    const uint8_t* HeroConfig() override { return o.heroConfig; }
    uint8_t* Graph() override { return o.graphRec; }
    uint8_t* PostMessage(uint32_t key, uint32_t hero) override { return o.post(key, hero); }
    bool HasMover() override { return true; }
    void MoverClearBits(uint32_t keep) override { o.f->hooks->moverAnd(keep); }
    uint64_t MessageClass(const char*) override { return 1; }
    void ReleaseHandle(size_t off) override { put<uint32_t>(o.p.b, off, 0); }
    void LocalBaseInit() override;
    void BaseExit(uint64_t) override;
    void Init420(uint8_t* obj) override { std::memset(obj, 0, 0x18); }
    // 0x11a0de0(self, &self+0x344, -1, 0): the Local's window (BaseUpdate fills it each frame) over the host's ground states.
    bool Transitions() override { return o.f->hooks->groundWindow(o.window(), 0xffffffff); }
};

struct PhaseEnv final : st::NullPhaseEnv {
    Impl& o;
    explicit PhaseEnv(Impl& i) : o(i) {}
    uint32_t HeroId() override { return kHeroId; }
    const uint8_t* Entity(uint32_t id) override { return o.entityRec(id); }
    const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override { return o.findComp(a, cls); }
    const uint8_t* HeroConfig() override { return o.heroConfig; }
    void Call129a0f0() override { o.flyback(); }
    const uint8_t* ConfigEntry(const uint8_t*, uint32_t i) override { return o.spinEntry[i].data(); }
    uint8_t* Graph() override { return o.graphRec; }
    float StateClock(const uint8_t*) override { return o.now(); }
    Vec3 SelfPosition() override { return o.heroPos; }
    Vec3 EntityPosition(const uint8_t* e) override { return e == o.target.rec ? o.pedPos : o.heroPos; }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    float GraphTime(uint32_t layer) override { return o.g().LayerTime(int(layer)); }
    float GraphRate(uint32_t) override { return o.layerRate(); }
    float GraphLength(uint32_t layer) override { return o.g().LayerDuration(int(layer)); }
    const uint8_t* GraphClip(uint32_t cls) override {
        const msm2::animgraph::Instance* in = o.g().CurrentOf(cls);
        return in ? o.image(*in) : nullptr;
    }
    void GraphSetRate(float rate, uint8_t) override { o.g().SetRate(rate, 0); }
    void GraphSetTime(float t, uint32_t layer) override { o.g().SetLayerTime(int(layer), t); }
    void GraphReset() override { o.g().Restart(0); }  // 0x28cb150
    void GraphTag(uint32_t hash, uint32_t v) override { o.f->anim->tag(hash, v); }
    bool GraphReady() override { return true; }
    uint32_t GraphRequest(uint32_t cls, float blend) override { return o.request(cls, blend); }
    uint32_t GraphHandle() override {
        const msm2::animgraph::Instance* c = o.g().Current(0);
        return c ? c->handle : 0;
    }
    uint8_t* ClipLookup(uint32_t handle) override { return o.clipOf(handle); }
    float ConfigRange(const uint8_t* clip, uint32_t hash) override { return o.eventTime(o.instanceOf(clip), hash); }
    float ConfigValue(uint32_t hash) override { return o.configValue(hash); }
    void Call11609d0(const uint8_t* clip, float* a, float* b) override { *a = *b = o.lineEnd(o.instanceOf(clip)); }
    float TimeInPhase(uint32_t) override { return o.g().LayerTime(0); }
    float TimeInState() override { return float(o.f->now - o.entered); }
    // The spin's "again" press (kWebYankBot and its alternate): the button down. The perk's fast throw press (kMelee, 0x129aa50's PerkOverride) is not hosted.
    bool Pressed(uint32_t hash, float, uint8_t) override { return hash != kMeleeButton && o.f->hooks->whipButtonDown(); }
    uint32_t ButtonHash(uint32_t slot) override { return 0xb513d2d6u + slot; }
    uint8_t* PostMsg(const st::AtPost& a) override { return o.post(a.key, a.hero); }
    bool HasPose() override { return false; }
    uint32_t PerkClip(const uint8_t*, uint8_t) override { return o.perkData.lateThrow; }
    float PerkRate(const uint8_t*) override { return o.perkData.rateScale; }
    void Lines12a7180() override;
    uint8_t* Cache228() override { return nullptr; }
    const uint8_t* Call37030(const uint8_t*) override { return o.zero16; }
    uint8_t* AddLineMgr(size_t, uint8_t) override { return o.newLine(); }
    uint8_t* AddIntroMgr() override { return o.newLine(); }
    void* HandleObject(uint32_t h) override {
        auto it = o.handles.find(h);
        return it == o.handles.end() ? nullptr : it->second;
    }
    float LineProgress(const void*) override { return 1.0f; }
    // The instance's virtuals (the object's vtable): bound to the ports.
    bool SelfVf30(st::AndThrowProc&) override { return false; }
    uint32_t SelfVfB8(st::AndThrowProc& p, uint8_t v) override;
    void SelfVfC0(st::AndThrowProc& p, const uint8_t* clip) override;
    void SelfVfC8(st::AndThrowProc& p, uint32_t v) override;
    bool SelfVfE0(st::AndThrowProc&, const uint8_t* x) override { return st::WebYankBaseVfE0(x); }
    void SelfVfE8(st::AndThrowProc& p) override { st::WebYankBaseVfE8(p, *this); }
    bool SelfVfF8(st::AndThrowProc& p, uint32_t i) override;
    void SelfVf100(st::AndThrowProc& p, uint8_t a, uint8_t) override { st::WebYankBaseVf100(p, a, *this); }
    void SelfVf120(st::AndThrowProc& p) override { st::AtEnd(p, o.gPhase, *this); }
    void SelfVf138(st::AndThrowProc& p) override { st::WebYankBaseVf138(p, *this); }
    void SelfVf140(st::AndThrowProc& p, uint32_t i, uint8_t v) override;
    void SelfVf148(st::AndThrowProc& p, uint32_t i, uint8_t v) override;
    void SelfVf150(st::AndThrowProc& p, uint32_t i, uint8_t a, uint8_t b) override;
    void SelfVf158(st::AndThrowProc& p, const uint8_t* line) override;
};

struct ProcEnv final : Common<st::NullProcEnv> {
    explicit ProcEnv(Impl& i) : Common<st::NullProcEnv>(i) {}
    void BaseInit() override { st::WebYankBaseInit(o.p, *this); }
    void BaseVf21() override { st::WebYankBaseLook(o.p, o.gProc, *this); }
    void BaseEnter(const uint8_t* data) override;
    void LocSetAttached(uint8_t) override {}
    uint32_t LocId1160180() override { return o.pedId(); }
    uint32_t LocEntity() override { return o.pedId(); }
    uint32_t LocEntityAt(size_t) override { return o.pedId(); }
    void MoverSetBits(uint32_t bits) override { o.f->hooks->moverOr(bits); }
    void SelfVfA8() override { st::AtPerkClips(o.p, *this); }
    void SelfVfB0() override { st::AtEntryTail(o.p, *this); }
    uint8_t* LineEvent(size_t off) override {
        auto it = o.handles.find(ld<uint32_t>(o.p.b, off));
        return it == o.handles.end() ? nullptr : it->second;
    }
    uint8_t LineEventQuery(uint8_t*, uint8_t) override { return 1; }
    void Call12a76f0() override { st::WebYankEntryMessage(o.p, *this); }
    void Call12a6fe0() override { st::WebYankEntryLines(o.p, *this); }
    void TailVf110() override;
    void TailVf118() override;
    void Tail129aa50() override;
    uint32_t HandleId(const uint8_t* h) override { return ld<uint32_t>(h, 0); }
    float GraphTime() override { return o.g().LayerTime(0); }
    float GraphRate() override { return o.layerRate(); }
    // WebWhipPitchPerk 0x15a08f0 / 0x15a08b0 / 0x15a0890 / 0x15a0910 (WebWhipPerk).
    uint32_t PerkYank(const uint8_t*, bool air) override { return air ? o.perkData.yankAir : o.perkData.yank; }
    uint32_t PerkThrow(const uint8_t*, bool air) override { return air ? o.perkData.earlyThrowAir : o.perkData.earlyThrow; }
    float PerkRate(const uint8_t*) override { return o.perkData.rateScale; }
    float PerkSpeed(const uint8_t*) override { return o.perkData.attachScale; }
    bool ButtonDown(uint32_t) override { return o.f->hooks->whipButtonDown(); }
    uint32_t ButtonHash(uint32_t slot) override { return 0xb513d2d6u + slot; }
    void SelfVfD0(st::AndThrowProc& p, float dt) override;
    void SelfVfD8(st::AndThrowProc& p, float) override;
    void SelfVfF0(st::AndThrowProc& p) override;
    void SelfVf108(st::AndThrowProc& p) override;
    void InitProcessor() override { put<float>(o.p.b, 0x18, 1.0f); }
    void ExitBase() override { o.p.b[0x25] = 0; }
    void SelfVf138() override;
    bool HasObj1f8() override { return false; }
    void SelfVf148(uint32_t i, uint8_t v) override;
    void SelfVf158(const void* line) override;
    uint8_t* PostBaseMessage(uint32_t key, uint32_t hero) override { return o.post(key, hero); }
    bool HandleResolves(uint32_t h) override { return o.handles.count(h) != 0; }
    const void* HandleObject(uint32_t h) override {
        auto it = o.handles.find(h);
        return it == o.handles.end() ? nullptr : it->second;
    }
};

struct RunEnv final : Common<st::NullRunEnv> {
    explicit RunEnv(Impl& i) : Common<st::NullRunEnv>(i) {}
    float StateClock(const uint8_t*) override { return o.now(); }
    const float* ActorMatrix() override { return reinterpret_cast<const float*>(o.hero.object); }
    Vec3 ActorPosition(st::AndThrowLocal&) override { return o.heroPos; }
    st::AtMsg* MsgNew(uint64_t) override {
        std::memset(&o.msg, 0, sizeof o.msg);
        return &o.msg;
    }
    float TimeInState(st::AndThrowLocal&) override { return float(o.f->now - o.entered); }
    void SelfVfB0(st::AndThrowLocal& l, float dt, st::AtMsg* m) override { st::AtlUpdate(l, dt, m, o.gRun, *this); }
    void LocalBaseEnter(st::AndThrowLocal& l, const uint8_t* data) override;
    uint32_t LocId1160180(st::AndThrowLocal&) override { return o.pedId(); }
    void ProcCall129a0f0(const uint8_t*) override { o.flyback(); }
    float ProcCall129a670(const uint8_t*) override { return o.throwAngle(); }
    uint32_t LocEntity(st::AndThrowLocal&) override { return o.pedId(); }
    void LocalBaseExit(st::AndThrowLocal& l) override;
    const uint8_t* Processor(st::AndThrowLocal&) override { return o.p.b; }
    void ReleaseLocalHandle(size_t off) override { put<uint32_t>(o.l.b, off, 0); }
    Vec3 ComponentPosition(const uint8_t*) override { return o.pedPos; }
    float GraphTime() override { return o.g().LayerTime(0); }
    float GraphRate() override { return o.layerRate(); }
    // 0x425ee0: the graph's frame motion record (+0x538: rotation +0x53c, translation +0x54c) of layer 0 (SwingAnim::frameRoot), identity without a clip.
    st::AtGraphMotion GraphMotion() override {
        st::AtGraphMotion m{};
        m.rot = {0.0f, 0.0f, 0.0f, 1.0f};
        if (const msm2::animgraph::Instance* c = o.g().Current(0)) {
            const auto r = o.f->anim->frameRoot(*c);
            m.rot = r.q, m.delta = r.t;
        }
        return m;
    }
    // 0x119fa30(self, &msg, &move, &facing): the Local base's update. It refreshes the transition window from layer 0's clip each frame (the takes' Local: filled on the first
    // update, again one frame after the throw clip starts); the facing it is given (the actor's heading turned by the clip's root rotation, then the throw direction) goes
    // to the hero's mover. UNVERIFIED: that 0x119fa30 turns the hero by this vector as the mover's facing is not recorded (no take holds the hero's heading).
    void BaseUpdate(st::AndThrowLocal&, st::AtMsg*, const Vec3&, const Vec3& facing) override {
        o.fillWindow();
        // The throw clip's turn to the aim (phase 4 of a web throw) is the Local's fraction of the angle left each frame: it ends on the aim at the release only when the
        // mover applies each facing as given (the mover's spring left the hero 34 degrees short of it in the session k13-spin).
        o.f->hooks->face(facing, o.what != Impl::Target::Weapon && o.p.b[0x2fc] == 4);
    }
    void MoveActor(const Vec3& v) override { o.f->hooks->move(v); }
    Vec3 Cushion(const uint8_t*, const Vec3& in, float, const Vec3&) override { return in; }
    Vec3 PlatformPos(const uint8_t*, const Vec3& pos, const Vec3&) override { return pos; }
};

// ---- bodies that need the other environments
void PhaseEnv::Lines12a7180() {
    ProcEnv pe(o);
    st::WebYankBaseLines(o.p, pe);
}
uint32_t PhaseEnv::SelfVfB8(st::AndThrowProc& p, uint8_t v) {
    VirtEnv ve(o);
    return st::WebYankBaseVfB8(p, v, o.gWyv, ve);
}
void PhaseEnv::SelfVfC0(st::AndThrowProc& p, const uint8_t* clip) {
    VirtEnv ve(o);
    st::WebYankBaseVfC0(p, clip, o.gWyv, ve);
}
void PhaseEnv::SelfVfC8(st::AndThrowProc& p, uint32_t) {
    VirtEnv ve(o);
    st::AtVfC8(p, nullptr, o.gWyv, ve);
}
bool PhaseEnv::SelfVfF8(st::AndThrowProc& p, uint32_t i) {
    VirtEnv ve(o);
    return st::AtVfF8(p, i, o.gWyv, ve);
}
void PhaseEnv::SelfVf140(st::AndThrowProc& p, uint32_t i, uint8_t v) {
    VirtEnv ve(o);
    st::WebYankBaseVf140(p, i, v, ve);
}
void PhaseEnv::SelfVf148(st::AndThrowProc& p, uint32_t i, uint8_t v) {
    VirtEnv ve(o);
    st::AtVf148(p, i, v, ve);
}
void PhaseEnv::SelfVf150(st::AndThrowProc& p, uint32_t i, uint8_t a, uint8_t b) {
    VirtEnv ve(o);
    st::WebYankBaseVf150(p, i, a, b, ve);
}
void PhaseEnv::SelfVf158(st::AndThrowProc& p, const uint8_t* line) {
    VirtEnv ve(o);
    st::AtVf158(p, line, ve);
}
void ProcEnv::BaseEnter(const uint8_t* data) {
    BaseEnterEnv be(o);
    st::WebYankBaseOnEnter(o.p, data, o.gWyb, be);
}
void ProcEnv::TailVf110() {
    PhaseEnv pe(o);
    st::AtResetPhase(o.p, o.gPhase, pe);
}
void ProcEnv::TailVf118() {
    PhaseEnv pe(o);
    st::AtBeginYank(o.p, o.gPhase, pe);
}
void ProcEnv::Tail129aa50() {
    PhaseEnv pe(o);
    st::AtStartIntro(o.p, o.gPhase, pe);
    o.imageRates();
}
void ProcEnv::SelfVfD0(st::AndThrowProc& p, float dt) {
    PhaseEnv pe(o);
    st::AtPhaseStep(p, dt, o.gPhase, pe);
}
void ProcEnv::SelfVfD8(st::AndThrowProc& p, float) {
    PhaseEnv pe(o);
    st::WebYankBaseVfD8(p, pe);
}
void ProcEnv::SelfVfF0(st::AndThrowProc& p) {
    PhaseEnv pe(o);
    st::WebYankBaseVfF0(p, o.gPhase, pe);
}
void ProcEnv::SelfVf108(st::AndThrowProc& p) {
    PhaseEnv pe(o);
    st::WebYankBaseVf108(p, o.gPhase, pe);
}
void ProcEnv::SelfVf138() {
    PhaseEnv pe(o);
    st::WebYankBaseVf138(o.p, pe);
}
void ProcEnv::SelfVf148(uint32_t i, uint8_t v) {
    VirtEnv ve(o);
    st::AtVf148(o.p, i, v, ve);
}
void ProcEnv::SelfVf158(const void* line) {
    VirtEnv ve(o);
    st::AtVf158(o.p, static_cast<const uint8_t*>(line), ve);
}
template <class Base> void Common<Base>::LocalBaseInit() {
    LocalBaseEnv le(o);
    st::WylInit(o.l, le);
}
template <class Base> void Common<Base>::BaseExit(uint64_t) {
    ProcEnv pe(o);
    st::WebYankBaseExit(o.p, pe);
}
void RunEnv::LocalBaseEnter(st::AndThrowLocal& l, const uint8_t* data) {
    LocalBaseEnv le(o);
    st::WylOnEnter(l, data, le);
}
void RunEnv::LocalBaseExit(st::AndThrowLocal& l) {
    LocalBaseEnv le(o);
    st::WylOnExit(l, le);
}

// ---- HTM +0x268 (STAND-IN for the reaction record: an armed ped answers kind 0x13; the web throw's target answers kind 0x1d with the react graph's
// BotReactAttachedToWebNodeDef record, as the hunter's graph does for a hero that owns WebThrowEnemies)
struct TmEnv final : st::WebYankEnv {
    Impl& o;
    explicit TmEnv(Impl& i) : o(i) {}
    uint32_t Stance() override { return kStanceDefault; }
    uint32_t ButtonHash(uint32_t slot) override { return 0xb513d2d6u + slot; }
    uint64_t FindComponent(const uint8_t*, uint32_t cls) override { return cls == kHitReactClass && (o.armed || o.what != Impl::Target::Weapon) ? 1 : 0; }
    uint32_t ResolveKind(uint64_t, bool, uint32_t* slot) override { return *slot = 0x13; }
    bool PacketAccepts(uint64_t, uint32_t, uint32_t) override { return true; }
    bool KindOk(uint64_t, uint32_t, uint32_t) override { return true; }
    bool HealthDown(uint64_t) override { return false; }
    uint8_t HealthFlags(uint64_t) override { return 0; }
    void LocNew(uint32_t) override {}
    void LocSetAttached(uint32_t) override {}
    void LocCopy(uint8_t dst[0x40], bool) override {
        std::memset(dst, 0, 0x40);
        put<uint32_t>(dst, 0, o.pedId());
        put<uint16_t>(dst, 0x3c, 0xffff);
    }
    void InfoNew() override {}
    bool InfoFill(uint64_t, uint32_t, uint32_t, st::WebYankInfo* info) override {
        *info = {};
        if (o.what != Impl::Target::Weapon) info->desc2c8 = o.hitReact;
        return true;
    }
    void InfoDone() override {}
    bool DescHas(const uint8_t*, uint32_t tag) override { return o.what != Impl::Target::Weapon && tag == kThrowRecord; }
    bool HasHeld() override { return false; }
    Vec3 MoverVec() override { return {}; }
    uint64_t EntityHandle(const uint8_t*) override { return 0; }
    bool Request(uint32_t, const uint8_t* data) override {
        std::memcpy(o.data, data, sizeof o.data);
        return true;
    }
    bool MachineLocked() override { return false; }
    void Consume(uint32_t) override {}
};

}  // namespace

WebWhipPerk LoadWebWhipPerk(const msm2::assets::Archives& archives) {
    using Node = msm2::assets::ConfigNode;
    const auto cfg = msm2::assets::LoadConfig(archives, "configs/equipment/skill_web_whip_pitch.config");
    if (cfg.type != "PerkItemConfig") throw std::runtime_error("web whip perk: unexpected config type " + cfg.type);
    const Node* wrapper = cfg.content.find("PerkPrius");  // { Obj { ... } Type = WebWhipPitchPerkPrius }
    const Node* prius = wrapper ? wrapper->find("Obj") : nullptr;
    if (!prius) throw std::runtime_error("web whip perk: no PerkPrius");
    const auto cls = [&](const char* name) {
        const Node* n = prius->find(name);
        return n && !n->text.empty() ? msm2::assets::NameHash(n->text) : 0u;
    };
    const auto num = [&](const char* name, float def) {
        const Node* n = prius->find(name);
        return n && n->kind == Node::Kind::Number ? n->f32() : def;
    };
    WebWhipPerk p;
    p.yank = cls("YankOverride"), p.earlyThrow = cls("EarlyThrowOverride"), p.lateThrow = cls("LateThrowOverride");
    p.yankAir = cls("InAirYankOverride"), p.earlyThrowAir = cls("InAirEarlyThrowOverride");
    p.rateScale = num("RateScale", 1.0f), p.attachScale = num("YankAttachScale", 1.0f);
    // The spin data (HeroMeleeConfig.YankThrowSpinData.PerSpinData): the entries of the hero's melee config.
    const auto melee = msm2::assets::LoadConfig(archives, "configs/heromeleeconfig/heromeleeconfig.config");
    const Node* spin = melee.content.find("YankThrowSpinData");
    const Node* per = spin ? spin->find("PerSpinData") : nullptr;
    if (!per || per->kind != Node::Kind::Array) throw std::runtime_error("web whip: no YankThrowSpinData.PerSpinData in the hero's melee config");
    for (const Node& e : per->items) {
        const auto field = [&](const char* name) {
            const Node* n = e.find(name);
            return n && n->kind == Node::Kind::Number ? n->f32() : 1.0f;
        };
        p.spins.push_back({field("SpinDamageMultiplier"), field("ThrowDamageMultiplier"), field("KineticMultiplier")});
    }
    const auto val = [](const Node* at, const char* name, float def) {
        const Node* n = at ? at->find(name) : nullptr;
        return n && n->kind == Node::Kind::Number ? n->f32() : def;
    };
    p.spin.damage = val(spin, "DefaultSpinDamage", p.spin.damage), p.spin.rate = val(spin, "DefaultSpinRate", p.spin.rate);
    p.spin.heavyRate = val(spin, "HeavyObjectSpinRate", p.spin.heavyRate), p.spin.perSpinIncrease = val(spin, "PerSpinIncrease", p.spin.perSpinIncrease);
    p.spin.maxRate = val(spin, "MaxSpinRate", p.spin.maxRate), p.spin.maxSpins = uint32_t(val(spin, "MaxSpins", float(p.spin.maxSpins)));
    p.spin.maxTimeBetweenPresses = val(spin, "MaxTimeBetweenPresses", p.spin.maxTimeBetweenPresses);
    const std::pair<const char*, WebWhipPerk::Yank*> yanks[] = {{"YankThrowData", &p.throwData}, {"YankThrowFastData", &p.throwFast}, {"YankThrowBotData", &p.throwBot}};
    for (const auto& [name, y] : yanks) {
        const Node* n = melee.content.find(name);
        y->intro = val(n, "IntroDuration", y->intro), y->scale = val(n, "YankDurationScale", y->scale);
    }
    p.holdLarge = val(&melee.content, "YankHoldDuration_LargeThrowables", p.holdLarge);
    return p;
}

HostWebWhip::HostWebWhip() : m_(std::make_unique<Impl>()) {}
HostWebWhip::~HostWebWhip() = default;

void HostWebWhip::reset() {
    Impl& m = *m_;
    m.active = m.requested = false;
    m.ped = 0;
}

bool HostWebWhip::active() const { return m_->active; }
const HostWebWhip::Trace& HostWebWhip::trace() const { return m_->tr; }

bool HostWebWhip::request(const WebWhipFrame& fr, int ped) {
    Impl& m = *m_;
    if (m.active || ped == 0 || !fr.world) return false;
    m.ped = ped;
    m.f = &fr;
    m.what = Impl::Target::Weapon;
    m.gone = false;
    m.carry = {};
    put<uint32_t>(m.mi, 0x80, 0);
    m.armed = fr.world->pedWeapon(ped) != 0;
    if (!m.armed) {
        m.ped = 0;
        return false;
    }
    m.frameIn(fr);
    const st::WebYankTm tm{0, {0, 0, 0}};
    st::WebYankGlobals g{};
    g.f80b8 = 1;
    TmEnv env(m);
    const st::WebYankArgs args{0x13, 0x42, true, 0};
    std::memset(m.data, 0, sizeof m.data);
    if (!st::TransitionWebYank(tm, m.hero.rec, m.target.rec, args, g, env)) {
        m.ped = 0;
        return false;
    }
    m.requested = true;
    return true;
}

bool HostWebWhip::webPoint(Vec3* at, bool* attached) const {
    const Impl& m = *m_;
    if (!m.active || m.what == Impl::Target::Weapon || m.gone || m.carry.stage == WhipCarry::Stage::None || m.carry.stage == WhipCarry::Stage::Thrown) return false;
    const bool person = m.what == Impl::Target::Person;
    // On the web the target is where this frame's step sent it (a vehicle follows by velocity and is there when the frame is drawn); before, where it stands.
    *at = m.carry.stage != WhipCarry::Stage::Line ? m.carry.pos : person ? Vec3{m.pedPos.x, m.pedPos.y + kPedHold, m.pedPos.z} : m.pedPos;
    *attached = person;
    return true;
}

int HostWebWhip::carriedPed() const { return (m_->active || m_->requested) && m_->what == Impl::Target::Person ? m_->ped : 0; }

bool HostWebWhip::airPerson() const { return (m_->active || m_->requested) && m_->what == Impl::Target::Person && m_->air; }

int HostWebWhip::carriedObject() const { return (m_->active || m_->requested) && m_->what == Impl::Target::Object ? m_->ped : 0; }

bool HostWebWhip::carryView(CarryView* out) const {
    const Impl& m = *m_;
    if (!(m.active || m.requested) || m.what != Impl::Target::Object || m.gone || m.carry.stage == WhipCarry::Stage::None) return false;
    const WhipCarry& c = m.carry;
    out->entity = m.ped, out->half = c.half, out->halfHeight = c.halfHeight, out->aircraft = c.aircraft;
    out->released = c.stage == WhipCarry::Stage::Thrown;
    // The circle: the pose's once the pull is over, else the least it can be (WhipCarry::circle: a vehicle's near side kClear from him, its underside kLift over his feet).
    const bool known = c.stage == WhipCarry::Stage::Carry || c.stage == WhipCarry::Stage::Thrown;
    out->circle = known ? c.radius : c.half + WhipCarry::kClear;
    out->orbitY = known ? c.height : c.halfHeight + WhipCarry::kLift;
    return true;
}

bool HostWebWhip::requestObject(const WebWhipFrame& fr, int entity) {
    Impl& m = *m_;
    if (m.active || entity == 0 || !fr.world) return false;
    const World::Carryable c = fr.world->carryable(entity);
    if (c.kind == World::Carryable::Kind::None) return false;
    const bool person = c.kind == World::Carryable::Kind::Ped;
    m.ped = entity;
    m.f = &fr;
    m.armed = false;
    m.what = person ? Impl::Target::Person : Impl::Target::Object;
    m.gone = false;
    put<uint32_t>(m.mi, 0x80, person ? 0 : kSizeLarge);
    m.frameIn(fr);
    const st::WebYankTm tm{0, {0, 0, 0}};
    st::WebYankGlobals g{};
    g.f80b8 = 1;
    TmEnv env(m);
    // A ped: the Generic Local's request of the kind 0x1460560 answers (0x12b2490: kind 0x1d, flags 2, the line attached by the line fire). A vehicle: HTM +0x270
    // 0x110dd50's request for a MeleeInteractable on the ground (read, not ported): the same data constructor 0x1299ea0 with the location on the entity, not attached
    // (the state fires the line), the constructor's kind word (8), +0x84 0 and +0x88 the hold (0x11377e0: YankHoldDuration_LargeThrowables for Size kLarge).
    m.air = fr.air && fr.anim && fr.anim->hasBakedClass(kAirYank) && fr.anim->hasBakedClass(kAirThrow);
    m.airLine = m.air && fr.anim->hasBakedClass(kAirLine);  // [ours] without the bake the ground's classes stay
    const st::WebYankArgs args{0x1d, person ? 2u : 0u, true, 0};
    std::memset(m.data, 0, sizeof m.data);
    if (!st::TransitionWebYank(tm, m.hero.rec, m.target.rec, args, g, env)) {
        m.ped = 0;
        m.what = Impl::Target::Weapon;
        return false;
    }
    if (m.air) m.data[0x7d] |= 4;  // [ours] the whip's flag (data +0x7d bit 2: the pull goes straight to the throw, no spin phase), which the request sets for a kind 0x13 only
    if (!person) {
        put<uint32_t>(m.data, 0x80, 8);
        put<float>(m.data, 0x88, fr.perk ? fr.perk->holdLarge : 0.0f);
    }
    m.carry.line(person, c.half, c.halfHeight, m.pedPos, c.aircraft, m.air ? 2.0f * 3.14159265f : 0.0f);
    m.carry.followEnd = m.air && person;  // [ours] the air throw's person hangs on the clip's own web end (whipcarry.h)
    m.relWeight = 0.0f;
    m.requested = true;
    return true;
}

void HostWebWhip::enter(const WebWhipFrame& fr) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("Web Whip: entered without its request");
    m.requested = false;
    m.active = true;
    m.taken = false;
    m.wamAttached = false;
    m.tr = {};
    m.handles.clear();
    m.nextHandle = 1;
    m.before.clear();
    if (fr.anim)
        for (const msm2::animgraph::Instance* in : fr.anim->heroGraph().Layer(0)) m.before.push_back(in->handle);
    m.frameIn(fr);
    m.entered = fr.now;
    m.p = {};
    m.l = {};
    m.weapon = {};
    m.weaponHandle = 0;
    m.held = false;
    m.hasFlybackMod = false;
    m.carryClass = 0;
    m.spinEntry.clear();
    std::memset(m.heroConfig, 0, sizeof m.heroConfig);
    if (fr.perk) {
        for (const auto& e : fr.perk->spins) {
            std::array<uint8_t, 0x18> b{};
            std::memcpy(b.data() + 8, e.data(), 12);  // +8 SpinDamageMultiplier, +0xc ThrowDamageMultiplier, +0x10 KineticMultiplier
            m.spinEntry.push_back(b);
        }
        // HeroMeleeConfig as the state reads it (data/re/reflect.tsv): the yank blocks' IntroDuration / YankDurationScale and YankThrowSpinData. The whip keeps the
        // zero yank blocks it was merged with (its +0x378 is the perk's; +0x2ac only feeds the intro's clip events).
        const WebWhipPerk& k = *fr.perk;
        if (m.what != Impl::Target::Weapon) {
            put<float>(m.heroConfig, 0xc08, k.throwData.intro), put<float>(m.heroConfig, 0xc10, k.throwData.scale);
            put<float>(m.heroConfig, 0xc20, k.throwFast.intro), put<float>(m.heroConfig, 0xc28, k.throwFast.scale);
            put<float>(m.heroConfig, 0xc38, k.throwBot.intro), put<float>(m.heroConfig, 0xc40, k.throwBot.scale);
        }
        put<float>(m.heroConfig, 0xd10, k.spin.damage), put<float>(m.heroConfig, 0xd14, k.spin.rate), put<float>(m.heroConfig, 0xd18, k.spin.heavyRate);
        put<float>(m.heroConfig, 0xd1c, k.spin.perSpinIncrease), put<float>(m.heroConfig, 0xd20, k.spin.maxRate), put<uint32_t>(m.heroConfig, 0xd24, k.spin.maxSpins);
        put<float>(m.heroConfig, 0xd28, k.spin.maxTimeBetweenPresses);
    }
    put<uint32_t>(m.heroConfig, 0xd38, uint32_t(m.spinEntry.size()));
    std::memset(m.cache, 0, sizeof m.cache);
    const uint8_t* cache = m.cache;
    const uint8_t* actor = m.hero.rec;
    put64(m.p.b, 0x10, actor), put64(m.p.b, 0xf0, cache), put64(m.l.b, 0x10, actor), put64(m.l.b, 0x128, cache);
    put64(m.cache, 0x80, m.swingObj), put64(m.cache, 0x2e8, m.mgrRec);
    put<float>(m.l.b, 0x18, 1.0f);
    put<uint32_t>(m.p.b, 0x1c, 1);
    ProcEnv pe(m);
    RunEnv re(m);
    st::AtInit(m.p, pe);
    st::AtlInit(m.l, re);
    st::AtlOnEnter(m.l, m.data, m.gRun, re);
    st::AtOnEnter(m.p, m.data, m.gProc, pe);
    if (m.air && m.what != Impl::Target::Weapon) put<float>(m.p.b, 0x37c, 1.0f);  // [ours] the air throw's clips at their own speed: the whip's flag brought the perk's rate scale
    // [ours] The air throw's yank of a person takes kAirYankSlow times as long as the install's duration (the speed word +0x378 scales the duration and the clip time it ends at, +0x370):
    // the intro clip and the throw phase follow the slower pull (WhipCarry::kEndPullBase).
    if (m.air && m.what == Impl::Target::Person) put<float>(m.p.b, 0x378, ld<float>(m.p.b, 0x378) * kAirYankSlow);
}

bool HostWebWhip::check(const WebWhipFrame& fr) {
    Impl& m = *m_;
    m.frameIn(fr);
    RunEnv re(m);
    return st::AtlCheckTransitions(m.l, m.gAt, re);
}

void HostWebWhip::step(const WebWhipFrame& fr) {
    Impl& m = *m_;
    m.frameIn(fr);
    ProcEnv pe(m);
    RunEnv re(m);
    st::AndThrowLocal* locals[1] = {&m.l};
    st::AndThrowProc* procs[1] = {&m.p};
    // The web throw's aim: the throw vector the TargetAction message would set (webwhip.h).
    if (m.what != Impl::Target::Weapon && m.p.b[0x2fc] >= 2 && !(m.p.b[st::kAtFlags] & 1)) m.updateAim();
    // STAND-IN for the message that hands the Local its throw facing (+0x388) and the clip time the turn to it ends (+0x37c; neither writer is read): the
    // processor's throw vector and its release time. The Local's own update (0x12a3070, ported) then turns the hero by 0x129a670's angle and holds the facing.
    if (m.what != Impl::Target::Weapon && m.p.b[0x2fc] == 4) {
        const Vec3 dir = m.throwDir();
        std::memcpy(m.l.b + 0x388, &dir, 12);
        put<float>(m.l.b, 0x37c, ld<float>(m.p.b, 0x348));
    }
    const bool wasThrown = m.p.b[st::kAtFlags] & 1;
    st::AtlBatchA(locals, 1, fr.dt, m.gRun, re);  // includes the Local's update 0x12a3070 (AtlPlatformStep -> vf +0xb0)
    st::AtBatch(procs, 1, fr.dt, m.gProc, pe);
    m.imageRates();
    st::AtlBatchB(locals, 1, fr.dt, m.gRun, re);
    Words w;
    w.phase = m.p.b[0x2fc];
    w.yankDuration = ld<float>(m.p.b, 0x344), w.release = ld<float>(m.p.b, 0x348), w.releaseRamp = ld<float>(m.p.b, 0x374), w.rate = ld<float>(m.p.b, 0x37c);
    w.speed = ld<float>(m.p.b, 0x378), w.f370 = ld<float>(m.p.b, 0x370), w.t2a4 = ld<float>(m.p.b, 0x2a4), w.t2a8 = ld<float>(m.p.b, 0x2a8);
    w.yankClip = ld<uint32_t>(m.p.b, 0x2d4), w.throwClip = ld<uint32_t>(m.p.b, 0x354);
    std::memcpy(w.window, m.l.b + 0x344, sizeof w.window);
    w.clipTime = m.g().LayerTime(0);
    w.spins = ld<uint32_t>(m.p.b, 0x38c), w.spinRate = ld<float>(m.p.b, 0x364);
    m.tr.words.push_back(w);
    m.weaponStep();
    m.carryStep(!wasThrown && (m.p.b[st::kAtFlags] & 1));
    m.tr.weaponPos.push_back(m.weapon.pos);
    m.tr.weaponStage.push_back(uint8_t(m.weapon.stage));
    m.tr.carryPos.push_back(m.carry.pos);
    m.tr.carryStage.push_back(uint8_t(m.carry.stage));
    m.tr.frames++;
}

void HostWebWhip::exit(const WebWhipFrame& fr) {
    Impl& m = *m_;
    m.frameIn(fr);
    ProcEnv pe(m);
    RunEnv re(m);
    st::AtlOnExit(m.l, m.gRun, re);
    st::AtOnExit(m.p, 0, pe);
    m.weaponEnd();
    m.carryEnd();
    m.active = false;
}

void HostWebWhip::drop(const WebWhipFrame& fr) {
    Impl& m = *m_;
    if (m.active) {
        m.frameIn(fr);
        m.weaponEnd();
        m.carryEnd();
    }
    m.active = m.requested = false;
}

}  // namespace msm2host

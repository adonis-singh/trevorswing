#include "hero_audio.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <variant>

#include "actor_events.h"
#include "msm2/math.h"
#include "msm2/sound_event.h"

namespace msm2host {

namespace {

constexpr const char* kHeroActor = "actors/HRM_BDY_firstHero/Hero_SpiderMan.actor";
constexpr uint64_t kEnemyBase = 0x300;
// Game objects: MSM2's listeners 0 "Primary Listener" (the default listeners, 0x2d41381) and 1 "Controller Listener"
// (the Wwise Motion output's; the hero's objects add it, ak_listeners on dev/claude_audio_peter_swing_launch); the
// room reverb object MSM2's emitters send their aux to (0x10 "<unnamed room> (Room Reverb)", at the listener with a
// fixed orientation, dev/claude_audio_global); the hero's locators; impact proxies.
constexpr uint64_t kListener = 0, kMotionListener = 1, kRoom = 0x10, kLocatorBase = 0x100, kProxyBase = 0x200;

// Switch group "Material" (the Conduit Sound response's 0xe6640542), GROUND_MATERIAL, hand_material.
constexpr uint32_t kMaterialGroup = 0xe6640542, kGroundMaterialGroup = 0xd2fa5af8, kHandMaterialGroup = 0xad252446;
constexpr uint32_t kFootstepEvent = 0xf786c9b6, kHandplantEvent = 0xe944bdd7, kClipSoundEvent = 0x3609711f;
constexpr uint32_t kDialogEvent = 0xb3badb74;
constexpr uint32_t kOnLandEvent = 0x0b47a06a, kWingsuitStart = 0xe2d240ca, kWingsuitStop = 0x09e4ff0a;

// MSM2's global audio state as its boot sets it (dev/claude_audio_global, from the main menu on): states that are
// not None and the settings' game parameters.
struct GlobalState {
    uint32_t group, value;
};
const GlobalState kStates[] = {
    {0x9cf8e770, WwiseId("Normal")},
    {WwiseId("VoiceBoost"), WwiseId("VoiceBoost_Off")},
    {WwiseId("Haptics_Setting"), WwiseId("Haptics_Setting_Experiential")},
    {WwiseId("Frequency_Removal_Low_Cut_Setting"), WwiseId("Frequency_Removal_Low_Cut_Setting_Disabled")},
    {WwiseId("Frequency_Removal_High_Cut_Setting"), WwiseId("Frequency_Removal_High_Cut_Setting_Disabled")},
    {WwiseId("Controller_Speaker_Setting"), WwiseId("Controller_Speaker_Setting_Experiential")},
    {WwiseId("Accessibility_Narration_ASL"), WwiseId("Narration_ASL_Off")},
    {0xd65c5771, 0xe7115f43},
    {0xc6946232, WwiseId("Notch_Frequency_Filter_Setting_Disabled")},
    {0x708b5f31, WwiseId("SpiderPete")},
    {WwiseId("LightingModeGame"), WwiseId("kDay")},
};
struct GlobalParameter {
    const char* name;
    float value;
};
const GlobalParameter kParameters[] = {
    {"MasterVolume", 1}, {"MusicVolume", 1}, {"DialogueVolume", 1}, {"SFXVolume", 1}, {"UIVolume", 1},
    {"HapticsIntensity", 10}, {"ControllerSpeakerVolume", 10}, {"VoiceBoost", 0}, {"ScreenReaderVolume", 0},
    {"Descriptive_Audio_Volume_Value", 0}, {"TimeScaleGame", 1}, {"TimeScale", 1},
};
// The aux sends MSM2 gives the hero's objects outdoors, on the room object (the city's two reverbs, 0.5 each, on
// every frame of dev/claude_audio_peter_zip_wings).
const std::vector<std::pair<uint32_t, float>> kOutdoorAux = {{0xc4aa6cc5, 0.5f}, {0xbefa02c9, 0.5f}};

AkVec3 ak(const Vec3& v) { return {-v.x, v.y, v.z}; }  // MSM2 to Wwise: x negated (0x2d40e2d, 0x2d4d02f)
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 scale(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float len(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

std::string enumText(const std::optional<msm2::assets::EventEnum>& v, const char* field) {
    if (!v) return ConduitEnumName(kFootstepEvent, field, 0);
    if (const auto* s = std::get_if<std::string>(&*v)) return *s;
    return ConduitEnumName(kFootstepEvent, field, int32_t(std::get<uint32_t>(*v)));
}

}  // namespace

HeroAudio::HeroAudio(const std::string& msm2Dir, const std::string& tlsDllPath, const std::string& logPath)
    : engine_(msm2Dir, tlsDllPath, logPath), archives_(msm2Dir) {
    const auto boom = msm2::assets::LoadConfig(archives_, "configs/soundconfig/soundlistenerconfig.config").content.at("BoomProperties");
    boomLength_ = boom.at("BoomLength").f32();
    rangeMin_ = boom.at("RangeMin").f32();
    rangeMax_ = boom.at("RangeMax").f32();
    const auto* up = boom.find("TargetUpOffset");
    targetUpOffset_ = up ? up->f32() : 0.0f;
    boomTarget_ = msm2::assets::NameHash(boom.at("TargetLocator").text);
    const auto flow = msm2::assets::LoadConfig(archives_, "configs/hero/hero_swingconfig.config").content.at("MomentumConfig").at("AudioData");
    flowParameter_ = WwiseId(flow.at("RTCPNameFlow").text.c_str());
    momentumParameter_ = WwiseId(flow.at("RTCPNameMomentum").text.c_str());
    flowGroup_ = WwiseId(flow.at("SwitchGroupName").text.c_str());
    flowDefault_ = WwiseId(flow.at("SwitchGroupDefault").text.c_str());
    for (const auto& item : flow.at("SwitchGroupItemList").items)
        flowValues_.push_back({item.at("MomentumValue").f32(), WwiseId(item.at("SwitchGroupValue").text.c_str())});

    const auto ray = msm2::assets::LoadConfig(archives_, "configs/hero/hero_raycastsoundsource.config").content.at("RaycastSoundSource");
    groundLocator_ = msm2::assets::NameHash(ray.at("DistanceToGroundLocatorName").text);
    groundParameter_ = WwiseId(ray.at("DistanceToGroundRtpcName").text.c_str());
    groundRay_ = ray.at("DownRaycastDistance").f32();
    groundSmoothing_ = ray.at("DistanceToGroundSmoothing").f32();
    groundHit_ = groundRay_;

    conduits_ = HeroConduits(archives_, [this] { return groundMaterial_; });
    enemyConduits_ = EnemyConduits(archives_);
    for (const auto& sw : msm2::assets::ActorComponent(archives_, kEnemyConduitsActor, "SoundSourceComponent").at("SwitchGroupList").items)
        enemySwitches_[uint32_t(sw.at("SwitchGroupId").number)] = uint32_t(sw.at("SwitchId").number);
    for (uint32_t e : enemyConduits_->soundEvents()) engine_.loadBankOf(e);
    shotConduits_ = ShotConduits(archives_);
    for (uint32_t e : shotConduits_->soundEvents()) engine_.loadBankOf(e);

    engine_.registerObject(kListener, "Listener");
    engine_.registerObject(kMotionListener, "Controller Listener");
    engine_.registerObject(kRoom, "<unnamed room> (Room Reverb)");
    engine_.defaultListeners({kListener});
    engine_.addMotionOutput(kMotionListener);
    for (const GlobalState& s : kStates) engine_.setState(s.group, s.value);
    for (const GlobalParameter& p : kParameters) engine_.rtpc(WwiseId(p.name), p.value, ~0ull);
    for (uint32_t i = 0; i < HeroAudio::kProxies; ++i) {
        engine_.registerObject(kProxyBase + i, "Conduit Sound Proxy");
        engine_.auxSends(kProxyBase + i, kOutdoorAux, kRoom);
    }

    // The source's own switches (SoundSourceComponent SwitchGroupList) and the default suit's (vanity: DEFAULT; the
    // mask on: CHR_HASMASK_SWITCH TRUE and CHR_HASMASK 1, as MSM2 sets them on the hero at gameplay start).
    const auto source = msm2::assets::ActorComponent(archives_, kHeroActor, "SoundSourceComponent");
    for (const auto& s : source.at("SwitchGroupList").items)
        switches_[uint32_t(s.at("SwitchGroupId").number)] = uint32_t(s.at("SwitchId").number);
    switches_[WwiseId("SpiderHero_Vanity")] = WwiseId("DEFAULT");
    switches_[WwiseId("CHR_HASMASK_SWITCH")] = WwiseId("TRUE");
    parameters_[WwiseId("CHR_HASMASK")] = 1;
    object(0);
    for (uint32_t e : conduits_->soundEvents()) engine_.loadBankOf(e);
}

HeroAudio::~HeroAudio() = default;

uint64_t HeroAudio::object(uint32_t locator) {
    for (const Locator& l : locators_)
        if (l.hash == locator) return l.obj;
    // A new locator object (0x2d360f0 AcquireLocator: registered, then the source's switches and parameters).
    const uint64_t obj = kLocatorBase + locators_.size();
    engine_.registerObject(obj, "Spider-Man");
    engine_.addListener(obj, kMotionListener);
    engine_.auxSends(obj, kOutdoorAux, kRoom);
    for (const auto& [g, v] : switches_) engine_.setSwitch(g, v, obj);
    for (const auto& [p, v] : parameters_) engine_.rtpc(p, v, obj);
    locators_.push_back({locator, obj});
    return obj;
}

void HeroAudio::sourceSwitch(uint32_t group, uint32_t value) {
    const auto it = switches_.find(group);
    if (it != switches_.end() && it->second == value) return;  // 0x2d38b30: an unchanged switch is not sent
    switches_[group] = value;
    for (const Locator& l : locators_) engine_.setSwitch(group, value, l.obj);
}

void HeroAudio::sourceParameter(uint32_t id, float value) {
    const auto it = parameters_.find(id);
    if (it != parameters_.end() && it->second == value) return;  // 0x2d38870: an unchanged value is not sent
    parameters_[id] = value;
    for (const Locator& l : locators_) engine_.rtpc(id, value, l.obj);
}

void HeroAudio::post(uint32_t event, uint32_t locator) {
    engine_.post(event, object(locator));
    char id[16];
    std::snprintf(id, sizeof id, "%s%08x", posts_.empty() ? "" : ";", event);
    posts_ += id;
}

std::string HeroAudio::takePosts() { return std::exchange(posts_, {}); }

void HeroAudio::respond(const ConduitEvent& e) {
    std::vector<ConduitResponse> rs;
    conduits_->respond(e, now_, rs);
    for (const ConduitResponse& r : rs) {
        switch (r.type) {
            case ConduitResponse::Type::Sound:
                if (!r.material.empty()) sourceSwitch(kMaterialGroup, WwiseId(r.material.c_str()));
                if (r.id) post(r.id, r.locator);  // SoundEventId 0: SourcePost posts nothing
                break;
            case ConduitResponse::Type::Switch: sourceSwitch(r.group, r.id); break;
            case ConduitResponse::Type::Parameter: sourceParameter(r.id, r.value); break;
            case ConduitResponse::Type::State: engine_.setState(r.group, r.id); break;
            case ConduitResponse::Type::Trigger: engine_.trigger(r.id, object(0)); break;
        }
    }
}

// A struck ped's object (an MSM2 pooled emitter: registered with the controller listener added, 0x2d4ea40), with the
// enemy source's switches; the ped's oldest object is reused once all are taken.
uint64_t HeroAudio::enemyObject(int ped, const Vec3& pos) {
    uint32_t slot = 0;
    for (uint32_t i = 0; i < kEnemies; ++i) {
        if (enemies_[i].ped == ped) {
            slot = i;
            break;
        }
        if (enemies_[i].used < enemies_[slot].used) slot = i;
    }
    Enemy& e = enemies_[slot];
    const uint64_t obj = kEnemyBase + slot;
    if (e.ped != ped) {
        if (e.used >= 0) engine_.stopAll(obj);
        else {
            engine_.registerObject(obj, "Enemy");
            engine_.addListener(obj, kMotionListener);
            engine_.auxSends(obj, kOutdoorAux, kRoom);
        }
        for (const auto& [g, v] : enemySwitches_) engine_.setSwitch(g, v, obj);
        e.ped = ped;
        enemyRespond({msm2::assets::NameHash("ActivatedEvent"), {}}, obj);  // the actor's activation
    }
    e.pos = pos;
    e.used = now_;
    if (placed_) placeNow(obj, pos);
    return obj;
}

// AnimImpactEventManager::ApplySounds 0xaf6ac0 (HostWam::impactSound): Hero_Combo_Depth globally on the component's
// first sound, the victim's Enemy_Impact_Intensity switch (the ImpactLevel's name), then the victim's impact event
// (ImpactConduitEvent, conduit.h); a tool outside the enum returns. The victim's Conduits answer it on its sound source.
// The host's ped dies at the impact, so the victim's DeathEvent (DeathConduitEvent) is sent from here too.
void HeroAudio::impactSound(const ImpactSound& s) {
    if (s.comboDepthSet) engine_.rtpc(WwiseId("Hero_Combo_Depth"), s.comboDepth, ~0ull);
    const uint64_t obj = enemyObject(s.victim, {s.pos[0], s.pos[1], s.pos[2]});
    ConduitEvent e;
    const char* level = nullptr;
    const bool known = ImpactConduitEvent(s.data, s.dead, &e, &level);
    engine_.setSwitch(WwiseId("Enemy_Impact_Intensity"), WwiseId(level), obj);
    // A kill outside a finisher: the victim's kStandard DeathEvent first (its death voice), as dev/hitfx-1 orders them at frame 11283.
    if (s.dead && !s.finisher) enemyRespond(DeathConduitEvent(), obj);
    if (known) enemyRespond(e, obj);
}

// A SoundEvent of a clip the ped's bot graph played (HostEnemies::frame), on the ped's object: SoundSource 0x2d37b10, as HeroAudio::clipEvent posts the hero's.
// The event's locator is not placed: the object stands at the ped's root.
void HeroAudio::enemyClipSound(const EnemyClipSound& s) {
    engine_.post(s.id, enemyObject(s.ped, {s.pos[0], s.pos[1], s.pos[2]}));
    char id[16];
    std::snprintf(id, sizeof id, "%s%08x", posts_.empty() ? "" : ";", s.id);
    posts_ += id;
}

// An actor event sent to a ped (actor_events.h EnemyActorEvent): the ped's Conduits answer it on its object.
// An event to a web shot's own actor: its Conduits answer on the shot's sound object, a Conduit Sound Proxy that stays with the shot while it flies (moveShotSound).
void HeroAudio::shotEvent(const ActorEvent& a, const ConduitEvent& e) {
    std::vector<ConduitResponse> rs;
    shotConduits_->respond(e, now_, rs);
    uint32_t slot = kProxies;
    for (uint32_t i = 0; i < kProxies; ++i)
        if (proxyShot_[i] == a.shot) slot = i;
    for (const ConduitResponse& r : rs) {
        if (r.type != ConduitResponse::Type::Sound) continue;
        if (slot == kProxies) {
            slot = nextProxy_++ % kProxies;
            proxyShot_[slot] = a.shot;
        }
        proxyActive_[slot] = true;
        proxyPos_[slot] = {a.pos[0], a.pos[1], a.pos[2]};
        placeNow(kProxyBase + slot, proxyPos_[slot]);
        if (!r.material.empty()) engine_.setSwitch(kMaterialGroup, WwiseId(r.material.c_str()), kProxyBase + slot);
        if (!r.id) continue;
        engine_.post(r.id, kProxyBase + slot);
        char id[16];
        std::snprintf(id, sizeof id, "%s%08x", posts_.empty() ? "" : ";", r.id);
        posts_ += id;
    }
}

void HeroAudio::enemyActorEvent(const EnemyActorEvent& e) {
    enemyRespond(DecodeActorEvent(e.hash, e.payload.data()), enemyObject(e.ped, {e.pos[0], e.pos[1], e.pos[2]}));
}

// The enemy's Conduit responses to an event on its object.
void HeroAudio::enemyRespond(const ConduitEvent& e, uint64_t obj) {
    std::vector<ConduitResponse> rs;
    enemyConduits_->respond(e, now_, rs);
    for (const ConduitResponse& r : rs) {
        switch (r.type) {
            case ConduitResponse::Type::Sound:
                if (!r.material.empty()) engine_.setSwitch(kMaterialGroup, WwiseId(r.material.c_str()), obj);
                if (r.id) {
                    engine_.post(r.id, obj);
                    char id[16];
                    std::snprintf(id, sizeof id, "%s%08x", posts_.empty() ? "" : ";", r.id);
                    posts_ += id;
                }
                break;
            case ConduitResponse::Type::Switch: engine_.setSwitch(r.group, r.id, obj); break;
            case ConduitResponse::Type::Parameter: engine_.rtpc(r.id, r.value, obj); break;
            case ConduitResponse::Type::State: engine_.setState(r.group, r.id); break;
            case ConduitResponse::Type::Trigger: engine_.trigger(r.id, obj); break;
        }
    }
}

std::string HeroAudio::material(const RayHit& hit) const { return ConduitEnumName(kFootstepEvent, "Material", hit.material); }

Vec3 HeroAudio::locatorPos(uint32_t hash, const HeroAudioFrame& f) const {
    if (!hash || !f.pose) return row(f.out.actor, 3);
    return row(msm2::Mul(f.pose->Locator(f.rig, hash), f.out.actor), 3);
}

void HeroAudio::clipEvent(const msm2::animgraph::ClipEvent& ev, const HeroAudioFrame& f) {
    if (ev.type == kClipSoundEvent) {
        const auto s = msm2::audio::BindAuthoredSoundEvent(*ev.authored);
        if (!s || !s->id) return;
        if (s->action != 0) throw std::runtime_error("clip SoundEvent action " + std::to_string(s->action) + " is not hosted");
        post(s->id, s->locator);  // SoundSource 0x2d37b10 on the event's locator
        return;
    }
    if (ev.type == kDialogEvent) return;  // the hero's lines: MSM2's dialogue system, not hosted
    if (ev.type == kFootstepEvent) {
        // GroundEvent collision (0x3439cb0): a short query at the foot's locator; the Conduits read the result.
        const auto fs = ev.authored->Footstep();
        ConduitEvent e{kFootstepEvent, {}};
        const std::string foot = enumText(fs->foot, "Foot");
        const uint32_t loc = msm2::assets::NameHash(fs->locator && !fs->locator->empty() ? *fs->locator
                                                    : foot == "Left" ? "igLoc_ball_l" : "igLoc_ball_r");
        const Vec3 at = locatorPos(loc, f), u = f.out.up;
        RayHit hit{};
        const bool found = f.ray(add(at, scale(u, 0.2f)), sub(at, scale(u, 0.2f)), hit);
        e.fields["Foot"] = ConduitValue::Str(foot);
        e.fields["Strength"] = ConduitValue::Str(enumText(fs->strength, "Strength"));
        e.fields["Speed"] = ConduitValue::Str(enumText(fs->speed, "Speed"));
        e.fields["Material"] = ConduitValue::Str(found ? material(hit) : enumText(fs->material, "Material"));
        e.fields["FoundCollision"] = ConduitValue::Num(found);
        e.fields["InWater"] = ConduitValue::Num(0);
        e.fields["EventLocatorHash"] = ConduitValue::Num(loc);
        if (fs->label) e.fields["Label"] = ConduitValue::Str(*fs->label);
        respond(e);
        return;
    }
    if (!conduits_->handles(ev.type)) return;
    ConduitEvent e = DecodeClipEvent(ev.type, ev.fields);
    if (ev.type == kHandplantEvent) {
        // The plant's collision (0x3439cb0; post-material callback 0xc40ab0 sets hand_material): the hand's surface.
        const bool left = e.fields.count("Hand") && e.fields["Hand"].text == "Left";
        const uint32_t loc = msm2::assets::NameHash(left ? "igLoc_handCenter_L" : "igLoc_handCenter_R");
        const Vec3 at = locatorPos(loc, f), u = f.out.up, fw = f.out.front;
        RayHit hit{};
        const bool found = f.ray(add(at, scale(u, 0.3f)), sub(at, scale(u, 0.3f)), hit) ||
                           f.ray(sub(at, scale(fw, 0.3f)), add(at, scale(fw, 0.3f)), hit);
        if (found) {
            e.fields["Material"] = ConduitValue::Str(material(hit));
            sourceSwitch(kHandMaterialGroup, WwiseId(material(hit).c_str()));
        }
        e.fields["FoundCollision"] = ConduitValue::Num(found);
        e.fields["EventLocatorHash"] = ConduitValue::Num(loc);
    }
    respond(e);
}

// HeroTraversalTracker::UpdateAudio 0xf33910's sound calls (its values come from the ported tracker,
// tracker_frame.h AudioUpdate): the flow, global; the momentum on the source; the flow switch, the last of its items
// at or below the flow (else the default); Exert_Swinging by the exertion.
void HeroAudio::traversalAudio() {
    const TraversalAudio t = takeTraversalAudio();
    if (!t.set) return;
    engine_.rtpc(flowParameter_, t.flow, ~0ull);
    sourceParameter(momentumParameter_, t.momentum);
    uint32_t value = flowDefault_;
    for (const auto& [at, v] : flowValues_)
        if (at <= t.flow) value = v;
    sourceSwitch(flowGroup_, value);
    static const uint32_t kExertion[] = {WwiseId("Normal"), WwiseId("Exerting"), WwiseId("Wingsuit")};
    sourceSwitch(WwiseId("Exert_Swinging"), kExertion[t.exertion - 1]);
}

void HeroAudio::movementParameters(const HeroAudioFrame& f) {
    // HeroCameraManager_BatchC 0x105a760: CameraHeight, the camera's height, on the hero's source and globally.
    const float camY = f.out.camera.r[3].y;
    sourceParameter(WwiseId("CameraHeight"), camY);
    engine_.rtpc(WwiseId("CameraHeight"), camY, ~0ull);
    // The hero mover manager's update 0x10bb960: HorizontalSpeed on the source and Speed3D globally, the mover's
    // horizontal / 3D displacement over the last min(+0xe84, 0.5) s divided by that time; both 0 and +0xe84 reset
    // when either speed passes 105 m/s (a warp). The window's average matches dev/claude_audio_peter_swing_launch
    // to 0.07 m/s in the air.
    const Vec3 pos = row(f.out.actor, 3);
    speedWindow_ += f.dt;
    moverTrail_.push_back({float(now_), pos});
    const float window = std::min(speedWindow_ - f.dt, 0.5f);
    while (moverTrail_.size() > 2 && moverTrail_[1].first <= now_ - window) moverTrail_.erase(moverTrail_.begin());
    float h = 0, s3 = 0;
    if (window > 0 && moverTrail_.size() > 1) {
        const auto& [t0, p0] = moverTrail_.front();
        const float dtw = float(now_) - t0;
        const Vec3 d = sub(pos, p0);
        h = std::hypot(d.x, d.z) / dtw;
        s3 = len(d) / dtw;
    }
    const float nowSpeed = len(f.out.vel);
    if (std::max(s3, nowSpeed) > 105.0f) h = s3 = 0, speedWindow_ = 0, moverTrail_.assign(1, {float(now_), pos});
    if (s3 != speed3d_) engine_.rtpc(WwiseId("Speed3D"), s3, ~0ull), speed3d_ = s3;
    sourceParameter(WwiseId("HorizontalSpeed"), h);
}

// HeroRaycastSoundSource::UpdateAsync 0xf233f0 ("Hero down raycast sound"): a ray from the locator
// (igLoc_chest) straight down DownRaycastDistance; the distance to its hit (the ray's length without one) is smoothed
// d' = (1 - s) d + s d' (DistanceToGroundSmoothing) and set globally as Height_Above_Ground; water (MSM2's water
// volume query 0x2e0b1c0, AboveWaterConfig; GTA's water height on the host) closer than the ray's length and nearer
// than the hit counts instead. MSM2's ray is asynchronous: the value set in a frame is the last frame's ray. The down
// sound (DownRaycastSound, no event) is not hosted.
void HeroAudio::groundDistance(const HeroAudioFrame& f) {
    groundDistance_ = (1.0f - groundSmoothing_) * groundHit_ + groundSmoothing_ * groundDistance_;
    engine_.rtpc(groundParameter_, groundDistance_, ~0ull);
    const Vec3 at = locatorPos(groundLocator_, f);
    RayHit hit{};
    groundHit_ = f.ray(at, {at.x, at.y - groundRay_, at.z}, hit) ? at.y - hit.pos.y : groundRay_;
    float surface;
    if (f.water(at, surface) && at.y - surface < groundRay_) groundHit_ = std::min(groundHit_, at.y - surface);
}

// An emitter e at P + (e - P) |e - A| / |e - P| (0x2d4e1d0; at e itself within 1e-15 of P), P the listener, A the boom point of the last placement.
Vec3 HeroAudio::remapEmitter(Vec3 e) const {
    const Vec3 pe = sub(e, listenerP_);
    const float d2 = pe.x * pe.x + pe.y * pe.y + pe.z * pe.z;
    if (d2 < 1e-15f) return e;
    return add(listenerP_, scale(pe, len(sub(e, boomA_)) / std::sqrt(d2)));
}

// A new emitter is placed before its first post: Wwise gives a game object no position until SetPosition, and a voice that starts at (0, 0, 0) is attenuated to nothing
// (MSM2 places an object when it creates it); the frame's place() moves it on afterwards.
void HeroAudio::placeNow(uint64_t obj, Vec3 e) {
    if (placed_) engine_.setPosition(obj, ak(remapEmitter(e)), {0, 0, 1}, {0, 1, 0});
}

void HeroAudio::place(const HeroAudioFrame& f) {
    // Listener record (0x2d40cae): the Wwise listener at the camera P (record +0x30), facing the camera's forward, up
    // its up; the boom point A (+0xc) on the line from the target T (TargetLocator, raised by TargetUpOffset along the
    // hero's up) towards the camera, min(max(|P - T| - BoomLength, RangeMin), RangeMax) from T.
    const Vec3 P = row(f.out.camera, 3), fw = row(f.out.camera, 2), upv = row(f.out.camera, 1);
    const Vec3 T = add(locatorPos(boomTarget_, f), scale(f.out.up, targetUpOffset_));
    const float d = len(sub(P, T));
    const float r = std::min(std::max(d - boomLength_, rangeMin_), rangeMax_);
    const Vec3 A = d > 0 ? add(T, scale(sub(P, T), r / d)) : T;
    engine_.setPosition(kListener, ak(P), ak(fw), ak(upv));
    engine_.setPosition(kMotionListener, ak(P), ak(fw), ak(upv));
    engine_.setPosition(kRoom, ak(P), {0, 0, -1}, {0, 1, 0});
    listenerP_ = P, boomA_ = A, placed_ = true;
    auto remap = [&](Vec3 e) { return remapEmitter(e); };
    for (const Locator& l : locators_) {
        const Mat4 m = l.hash && f.pose ? msm2::Mul(f.pose->Locator(f.rig, l.hash), f.out.actor) : f.out.actor;
        engine_.setPosition(l.obj, ak(remap(row(m, 3))), ak(row(m, 2)), ak(row(m, 1)));
    }
    for (uint32_t i = 0; i < kEnemies; ++i)
        if (enemies_[i].used >= 0) engine_.setPosition(kEnemyBase + i, ak(remap(enemies_[i].pos)), {0, 0, 1}, {0, 1, 0});
    for (uint32_t i = 0; i < kProxies; ++i)
        if (proxyActive_[i]) engine_.setPosition(kProxyBase + i, ak(remap(proxyPos_[i])), {0, 0, 1}, {0, 1, 0});
}

void HeroAudio::frame(const HeroAudioFrame& f) {
    now_ += f.dt;
    if (!active_) {
        active_ = true;
        speedWindow_ = 0;
        moverTrail_.clear();
    }
    // Events MSM2 sends from code the host does not run: the landing (HeroOnLandEvent), the web wings' start / stop.
    if (f.prev.anim.move != Move::Ground && f.out.anim.move == Move::Ground) sendActorEvent(kOnLandEvent);
    if (f.out.wings != f.prev.wings) sendActorEvent(f.out.wings ? kWingsuitStart : kWingsuitStop);
    for (const ActorEvent& a : takeActorEvents()) {
        ConduitEvent e = DecodeActorEvent(a.hash, a.payload.data());
        if (a.shot) {
            shotEvent(a, e);
            continue;
        }
        if (!a.positioned) {
            respond(e);
            continue;
        }
        // An event sent to a place (a web line's impact): MSM2's Conduit Sound Proxy actor there (0x29cc9a0).
        std::vector<ConduitResponse> rs;
        conduits_->respond(e, now_, rs);
        for (const ConduitResponse& r : rs) {
            if (r.type != ConduitResponse::Type::Sound) continue;
            const uint32_t i = nextProxy_++ % kProxies;
            proxyShot_[i] = 0;
            proxyActive_[i] = true;
            proxyPos_[i] = {a.pos[0], a.pos[1], a.pos[2]};
            placeNow(kProxyBase + i, proxyPos_[i]);
            engine_.post(r.id, kProxyBase + i);
        }
    }
    for (const ShotMove& m : takeShotMoves())
        for (uint32_t i = 0; i < kProxies; ++i)
            if (proxyShot_[i] == m.shot) proxyPos_[i] = {m.pos[0], m.pos[1], m.pos[2]};
    for (const auto& e : f.clipEvents) clipEvent(*e.ev, f);
    for (const ImpactSound& i : takeImpactSounds()) impactSound(i);
    for (const EnemyClipSound& s : takeEnemyClipSounds()) enemyClipSound(s);
    for (const EnemyActorEvent& e : takeEnemyActorEvents()) enemyActorEvent(e);
    for (const SoundParameter& p : takeSoundParameters()) {
        if (!p.reset) {
            sourceParameter(p.id, p.value);
            continue;
        }
        parameters_.erase(p.id);
        for (const Locator& l : locators_) engine_.resetRtpc(p.id, l.obj);
    }
    movementParameters(f);
    groundDistance(f);
    traversalAudio();
    // GROUND_MATERIAL: the surface under the hero's root while on the ground (the mover's ground material).
    if (f.out.anim.move == Move::Ground) {
        const Vec3 at = row(f.out.actor, 3), u = f.out.up;
        RayHit hit{};
        if (f.ray(add(at, scale(u, 0.3f)), sub(at, scale(u, 0.5f)), hit) && material(hit) != groundMaterial_) {
            groundMaterial_ = material(hit);
            sourceSwitch(kGroundMaterialGroup, WwiseId(groundMaterial_.c_str()));
        }
    }
    place(f);
    engine_.render();
}

void HeroAudio::idle() {
    takeActorEvents();
    takeImpactSounds();
    takeEnemyClipSounds();
    takeEnemyActorEvents();
    takeShotMoves();
    takeSoundParameters();
    takeTraversalAudio();
    engine_.render();
}

void HeroAudio::handBack() {
    for (const Locator& l : locators_) engine_.stopAll(l.obj);
    active_ = false;
    engine_.render();
}

void HeroAudio::volume(float v) { engine_.outputVolume(v); }

}  // namespace msm2host

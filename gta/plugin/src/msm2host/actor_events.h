// The MSM2 actor events (and sound parameters, below) the hosted states send (0x2a3eea0(0xbb51c20, event class hash, actor, ...): MSM2's event
// system, which GTA lacks). The ported states' event calls queue them here with their payload (the event object the
// sender fills from +0x138; reflected fields in data/re/reflect.tsv); the GTA host hands them to MSM2's audio after
// the step (hero_audio.h: the Conduits), the offline game discards them (takeActorEvents). Header-only: every target that links
// a ported state links this.
// From claude-polish's rumble work (data/worktrees/claude-polish, docs/log/claude-audio.md).
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>

namespace msm2host {

constexpr size_t kActorEventSize = 0x2b0;  // DamageEvent's TargetActorFilterTypes is at +0x2a8
struct ActorEvent {
    uint32_t hash;
    std::array<uint8_t, kActorEventSize> payload;
    bool positioned = false;  // sent to a place (a web line's far end), not to the hero
    float pos[3] = {};        // MSM2 space
    uint32_t shot = 0;        // > 0: sent to that web shot's own actor (conduit.h ShotConduits), on the shot's sound object at pos
};

inline std::deque<ActorEvent> g_actorEvents;  // a deque keeps each payload in place while later events are queued

// Queues the event; returns its zeroed payload for the sender to fill (valid until takeActorEvents).
inline uint8_t* sendActorEvent(uint32_t hash) { return g_actorEvents.emplace_back(ActorEvent{hash, {}}).payload.data(); }
inline uint8_t* sendActorEventAt(uint32_t hash, float x, float y, float z) {
    ActorEvent& e = g_actorEvents.emplace_back(ActorEvent{hash, {}, true, {x, y, z}});
    return e.payload.data();
}
// An event to a web shot's own actor (ProjectileFlyingStartEvent at its creation, WebProjectileHitEvent / WebShooterSplashZoneEvent at its hit): `shot` names its sound object.
inline uint8_t* sendShotEvent(uint32_t shot, uint32_t hash, float x, float y, float z) {
    ActorEvent& e = g_actorEvents.emplace_back(ActorEvent{hash, {}, true, {x, y, z}});
    e.shot = shot;
    return e.payload.data();
}
// Where a flying shot's sound object is this frame (the object follows the shot).
struct ShotMove {
    uint32_t shot;
    float pos[3];
};
inline std::deque<ShotMove> g_shotMoves;
inline void moveShotSound(uint32_t shot, float x, float y, float z) { g_shotMoves.push_back({shot, {x, y, z}}); }
inline std::deque<ShotMove> takeShotMoves() { return std::exchange(g_shotMoves, {}); }
inline std::deque<ActorEvent> takeActorEvents() { return std::exchange(g_actorEvents, {}); }  // in send order

// The parameters the hosted states set on the hero's sound component (SoundSource 0x2d38870 SetParameter,
// 0x2d38590 ResetParameter): id is the parameter's Wwise id (0x307b760 of its name).
struct SoundParameter {
    uint32_t id;
    float value;
    bool reset;
};
constexpr uint64_t kSoundComponent = 1;  // what the states' "the actor's SoundSource component" calls return
inline std::deque<SoundParameter> g_soundParameters;
inline void setSoundParameter(uint32_t id, float value) { g_soundParameters.push_back({id, value, false}); }
inline void resetSoundParameter(uint32_t id) { g_soundParameters.push_back({id, 0.0f, true}); }
inline std::deque<SoundParameter> takeSoundParameters() { return std::exchange(g_soundParameters, {}); }

// HeroTraversalTracker::UpdateAudio's values this frame (tracker_frame.h FrameHost::AudioUpdate).
struct TraversalAudio {
    float flow = 0, momentum = 0;
    uint32_t exertion = 1;
    bool set = false;
};
inline TraversalAudio g_traversalAudio;
inline void setTraversalAudio(float flow, float momentum, uint32_t exertion) { g_traversalAudio = {flow, momentum, exertion, true}; }
inline TraversalAudio takeTraversalAudio() { return std::exchange(g_traversalAudio, {}); }

// AnimImpactEventManager::ApplySounds 0xaf6ac0's inputs at a synced impact (HostWam::impactSound, from the synced hit
// 0xaf67c0): the victim (a GTA ped), the clip's SyncedAnimImpactEvent payload (SyncedAnimImpactDataHero fields,
// {name CRC, value}: enums as the CRC of their name) and Hero_Combo_Depth on the component's first sound.
struct ImpactSound {
    int victim;                   // World::peds entity
    float pos[3];                 // its feet, MSM2 space
    bool dead;                    // 0x34711b0 false: the event's IsDead
    std::vector<std::pair<uint32_t, uint32_t>> data;
    bool comboDepthSet;           // the component's +0x1189 bit 3 was clear
    float comboDepth;             // [move +0x90] +0x1dc, 0 with +0x1d8 set
    bool finisher;                // the move is an active finisher (its selector's bit 0): the victim's death is not a kStandard one
};
inline std::deque<ImpactSound> g_impactSounds;
inline void sendImpactSound(ImpactSound s) { g_impactSounds.push_back(std::move(s)); }
inline std::deque<ImpactSound> takeImpactSounds() { return std::exchange(g_impactSounds, {}); }

// A SoundEvent (clip event type 0x3609711f) of a clip a bot's graph played this frame (HostEnemies::frame): MSM2's anim system posts it on the bot's own
// SoundSource (0x2d37b10 <- 0x29383a0, docs/re/rumble.md), which is how a struck enemy voices its pain (ENM_NV_PAIN_*_MASTER in its reaction clips).
struct EnemyClipSound {
    int ped;       // World::peds entity
    float pos[3];  // its root, MSM2 space
    uint32_t id;   // the Wwise event (the payload's SoundEventId)
};
inline std::deque<EnemyClipSound> g_enemyClipSounds;
inline void sendEnemyClipSound(EnemyClipSound s) { g_enemyClipSounds.push_back(std::move(s)); }
inline std::deque<EnemyClipSound> takeEnemyClipSounds() { return std::exchange(g_enemyClipSounds, {}); }

// An MSM2 actor event sent to a struck or handled enemy (the ped's actor, not the hero's: WebYankAndThrowVictimYankedEvent, TargetWebbedEvent, WebBlanketActivateEvent,
// BotWallStuckEvent, StealthTakedown*VictimSideEvent ...): the enemy's own Conduits answer it on the ped's sound object (HeroAudio::enemyActorEvent,
// enm_aud_shared / enm_I20_Thug_Combat). Same payload layout as ActorEvent; valid until takeEnemyActorEvents.
struct EnemyActorEvent {
    int ped;       // World::peds entity
    float pos[3];  // its root, MSM2 space
    uint32_t hash;
    std::array<uint8_t, kActorEventSize> payload;
};
inline std::deque<EnemyActorEvent> g_enemyActorEvents;
inline uint8_t* sendEnemyActorEvent(int ped, float x, float y, float z, uint32_t hash) {
    return g_enemyActorEvents.emplace_back(EnemyActorEvent{ped, {x, y, z}, hash, {}}).payload.data();
}
inline std::deque<EnemyActorEvent> takeEnemyActorEvents() { return std::exchange(g_enemyActorEvents, {}); }

}  // namespace msm2host

// GTA's attackers as MSM2's bots for the hero's attack warnings (docs/log/claude-spidersense.md; threat_host.h the MSM2
// side). While Trevor is hosted (MSM2 mode, fists) every armed ped in combat with him attacks as MSM2's gunmen do and
// every melee ped's swing is posted as MSM2's melee bots post theirs:
//
// - Gunmen (GTA's combat AI on the player: gangs, cops while wanted, any ped Trevor fought): MSM2's Firing state
//   (0xa240a0) takes an attack job, registers the attack (RegisterAttack 0x108fe30, the description's time to impact
//   -1: the hero's dodge time) and fires when the record's impact time comes (0x108fbf0, then the end 0x108fb90). The
//   host takes the ped's gun for the attack: TASK_AIM_GUN_AT_ENTITY from the job on (no GTA shot), at the impact one
//   shot (SET_PED_SHOOTS_AT_COORD) at Trevor's chest, or beside him when MSM2's reaction (0x1088650) marked the attack
//   dodged. Between his shots he moves (strafes, closes in, steps back; TASK_GO_TO_COORD_WHILE_AIMING_AT_ENTITY with
//   shooting off) and stands from shortly before the job's start (the warning) to the shot. Jobs follow MSM2's FightRing RangedAndMelee timing (configs/other/fightring.config: a job offered every
//   OfferDelay 1.5 s, RepostDelay 1 s per attacker, MaxOnScreenAttackersA1 / MaxOffScreenAttackersA1 at the
//   difficulty) - STAND-IN for MSM2's ranged job manager (JobManagerRangedAttack, not ported).
// - Melee peds: GTA's own swing (IS_PED_PERFORMING_MELEE_ACTION on Trevor, GET_MELEE_TARGET_FOR_PED) registers a melee
//   attack whose time to impact is GTA's swing to its hit (kMeleeImpact, measured on GTA's unarmed peds); its end
//   unregisters it.
// - The damage filter: GTA's damage from an attacker in MSM2's filter (a dodged attack's immunity) is undone before it
//   becomes a hit packet.
//
// What GTA shows of MSM2's response: the halo on Trevor's head (MSM2's hero_danger_rings: SpiderSenseWarningStartEvent
// .. the stop; red with SpiderSenseWarningImminentDangerStartEvent), the ranged warning between each warned shooter
// and Trevor (SpiderSenseRangedWarning), MSM2's dodge time scale (SET_TIME_SCALE).
#pragma once
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "coords.h"
#include "herohit.h"
#include "threat_host.h"

namespace msm2host {

class GtaWorld;

class GtaThreats {
public:
    // Mode entry / exit: the attackers' guns go back to GTA's combat AI at the exit.
    void begin(int ped);
    void end(int ped);
    // Before the hosted step: the attackers' state from GTA, their posts for MSM2 (Traversal::threat).
    // heroDodging: the hero is in a dodge state (no ranged job is offered then: threats.cpp)
    // world: a ped MSM2 drives (GtaWorld::taken) is no attacker while it does: no aim task, no job, no shot.
    ThreatInput frame(int ped, float dt, const Mat4& camera, bool heroDodging, const GtaWorld& world);
    // The scale GTA's clock runs at (the last SET_TIME_SCALE): the next GET_FRAME_TIME carries it.
    float timeScale() const { return timeScale_; }
    // After the step: MSM2's answer (the shots' aim, the halo, the ranged warnings, the time scale).
    void apply(int ped, const ThreatOutput& out, const Mat4& camera, float dt);
    // GTA's hit on the ped this frame: true when its attacker is in MSM2's damage filter (the damage is undone).
    bool filtered(int ped, const GtaHit& hit, const ThreatOutput& out);
    std::string status() const;
    // What happened since the last call, one line per event ("<what> frame=<GTA frame> ..."): the posts (register,
    // hit, end), the halo / imminent starts and stops, the dodges, the shots and the filtered hits.
    std::vector<std::string> takeEvents() { return std::exchange(events_, {}); }

private:
    struct Attacker {
        enum class Phase { Idle, Aim, Cooldown } phase = Phase::Idle;
        ThreatClass cls = ThreatClass::Melee;
        bool gun = false, registered = false, dodged = false, melee = false, tasked = false, pendingHit = false;
        float wait = 0;     // Idle: the repost delay; Cooldown: time left
        float aimed = 0;    // seconds since the job started
        int shots = 0;
        float sinceShot = 1e9f;  // seconds since the host's last shot of his
        // What the host has him doing (threats.cpp steer): holding the aim (from the job's start to its shot) or moving between his shots.
        enum class Mode { None, Hold, Move, Stop } mode = Mode::None;
        float dwell = 0;      // Hold between two moves: seconds left before the next move may start
        float moveLeft = 0;   // Move: seconds left before a new destination is chosen
        float moveAge = 0;    // Move: seconds since the destination was given; Stop: seconds since the stand-still
        float taskAge = 1e9f; // seconds since the host gave him a task (GTA's status of a task just given is not read before it has started)
        int strafe = 1;       // the side he last circled to (+1 / -1)
    };
    std::unordered_map<int, Attacker> attackers_;
    std::unordered_map<uint32_t, int> warnings_;   // ranged warning handle -> attacker
    struct Tracer {
        int attacker;
        float age, lead, perfect;
        float red = 0, phase = 0;  // the red stage's fade, the drops' drift
    };
    std::vector<Tracer> tracers_;
    float offer_ = 0;       // time to the next job offer
    float halo_ = 0;        // the halo's fade (0..1)
    float red_ = 0;         // its red (0..1)
    float haloAge_ = 0;     // seconds the halo has been on
    float timeScale_ = 1;
    bool textures_ = false;
    std::string last_;
    std::vector<std::string> events_;
    void note(const char* fmt, ...);
    uint32_t rng_ = 0x2545F491u;
    float random(float lo, float hi);
    // The gunman's task for this frame: the aim hold (hold) or a move that keeps the gun on the hero and does not fire.
    void steer(int ped, int self, Attacker& a, float dist, bool hold, float dt);
};

}  // namespace msm2host

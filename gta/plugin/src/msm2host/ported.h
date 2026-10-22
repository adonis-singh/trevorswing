// Traversal that runs the ported MSM2 hero states: HeroStateSwingLocal (CheckTransitions 0x1330070, UpdateMotion
// 0x133b2b0, Update 0x133bf70, OnEnter 0x132f260, OnExit 0x1330b80), the HeroStateSwing processor (OnEnter 0x1328600,
// animation update 0x132daf0, OnExit 0x1328fd0), TransitionSwing 0x1119d70 with the SwingPointHunter attach point
// 0xf475b0, and TransitionSwingJump 0x111a4b0. Per frame, in the order measured in testset/fall_rt170:
//   swing:  CheckTransitions -> UpdateMotion -> processor animation update -> Update
//   entry:  air CheckTransitions -> TransitionSwing -> OnEnter -> processor OnEnter -> UpdateMotion -> ... -> Update
//   exit:   CheckTransitions -> OnExit, processor OnExit (no motion that frame)
// Tuning (HeroTraversalTracker, HeroSwingConfig, release zones, jump windows) and the first-entry images of the
// driver and processor come from a snapshot of an MSM2 recording (tools/tuning.py).
//
// The airborne states (Jump, Fall, SwingJump) run the ported OnEnter, CheckTransitions, air motion vf41 0x12eb300
// and Update (air.h), with the tracker's fall speed update 0xf34660.
// Not MSM2 yet (marked STAND-IN in ported.cpp and air.h): the camera, the stick world direction 0x144e060,
// AutoRelease 0x1339930, the tracker's per-swing updates (momentum stages), the air states' anim graph answers,
// the ground jump's transition data (TransitionGroundJump), attaching to moving vehicles (attach handle 0: world
// points only).
// No GTA natives here: the standalone engine links this file too.
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "msm2/anim.h"
#include "msm2/anim_initanim.h"
#include "msm2/animgraph.h"
#include "msm2/dodge_config.h"
#include "msm2/hero_moves.h"
#include "msm2/state_air_fire.h"
#include "msm2/status_config.h"
#include "msm2/web_shooter_config.h"
#include "traversal.h"

namespace msm2host {

// Hero answers of SwingProc_InitAnim 0x132b040 (msm2/anim_initanim.h).
struct InitAnimHero {
    uint32_t trackerState;  // HeroTraversalTracker JumpState 0xf2fcd0
    uint8_t tracker700;     // tracker +0x700
    float inputAxis;        // Input_Axis 0x348aad0(0x4453c00, 0.01)
    bool chase, indoors;    // 0x1138450, 0x11389b0
};

// The hero animation graph and the engine services of the swing processor's animation update 0x132daf0. Owned by
// the caller; must outlive the traversal.
class SwingAnim {
public:
    virtual ~SwingAnim() = default;
    virtual msm2::anim::AnimGraph& graph() = 0;
    virtual msm2::anim::SwingAnimEngine& engine() = 0;
    // 0x28d4560: advances every graph layer clock by dt, once per frame after the hero state's CheckTransitions and
    // OnEnter and before its motion.
    virtual void frameStart(float dt) = 0;
    // A frame of the hero's HitPause: the clocks, the roots and the pose hold as frameStart(0) holds them, and no clip event is delivered. A step of 0
    // selects the last step's events again; MSM2 posts a clip's SoundEvent once across a pause (dev/hitfx-1 .. 7: one HERO_NV_ATTACK_LARGE_MASTER per
    // Combo_Ground_3 on the impact's own frame, docs/log/claude-audio-combat.md round two).
    virtual void frameHeld() { frameStart(0.0f); }
    // The clip events of frameStart's advance (Graph::Events), for this frame's handlers (the game delivers an
    // advance's events at the start of the next frame). Valid until the next frameStart.
    virtual const std::vector<msm2::animgraph::Graph::Event>& events() const = 0;
    // 0x132b040 at processor OnEnter: the swing's classes and timings from the SwingAnimList.
    virtual void initAnim(msm2::anim::SwingAnimProc& p, const msm2::anim::SwingAnimIn& in, const InitAnimHero& hero) = 0;
    // MSM2 globals 0xb24b668 (selection) and 0xc149df8 (InitAnim's xorshift128).
    virtual msm2::anim::SwingAnimSelectState& selection() = 0;
    // 0x28f3b50: the hero's animation tag `key` (e.g. the fall mode 0xcf48f8a7 from the tracker) set to `value`.
    virtual void tag(uint32_t key, uint32_t value) = 0;
    // The hero graph runtime (HostLaunch requests, probes and reads its instances and clip events).
    virtual msm2::animgraph::Graph& heroGraph() = 0;
    // The layer-0 class has a baked clip (anim/bake_classes.py): a state that takes an optional class of ours (webwhip.cpp's air throw) asks first; fakes answer yes.
    virtual bool hasBakedClass(uint32_t /*cls*/) const { return true; }
    // UniqueHeroConfig +0x550, consumed by Hero::Attitude through 0x107e0a0.
    virtual int32_t heroDefaultAttitude() const = 0;
    // HeroCharacterData +0x170 (CharacterOptions.Abilities.MoveAbilities) of the hero's character, which the
    // character apply 0x106a110 turns into HeroAbilityLock set-0 locks at hero spawn.
    virtual const msm2::abilitylock::MoveAbilities& heroMoveAbilities() const = 0;
    // The hero's HeroDodgeConfig (configs/hero/hero_dodgeconfig.config, LoadDodgeConfig): 0x1086c10's config.
    virtual const msm2::state::DodgeConfig& heroDodgeConfig() const = 0;
    // The RB web shooter's weapon and ammo configs (configs/equipment/wpn_web_shooter_weapon.config,
    // LoadWebShooterConfig).
    virtual const msm2::weapon::WebShooterConfig& webShooterConfig() const = 0;
    // HeroGadgetConfig.AirFireData (configs/hero/hero_gadgetconfig.config, LoadAirFireSteps): HeroStateAirFire's step rows.
    virtual const std::vector<msm2::state::AirFireStep>& airFireSteps() const = 0;
    // The web status values a GTA ped takes: the Kraven melee hunter's (LoadWebbedConfig of its StatusEffectsConfig).
    virtual const msm2::status::WebbedConfig& webbedConfig() const = 0;
    // Evaluate the scripted entry's recorded predecessor into entity/queued/prior pose after tags/vars are set.
    virtual void seedPredecessor(uint32_t cls, float time) = 0;
    // RootDelta 0x28cbdd0 of a heroGraph() instance between instance times t0 and t1 (Graph::RootMotion: the
    // root motion interpreter 0x2936380 on the instance's commands).
    virtual msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance& in, float t0,
                                                        float t1) const = 0;
    // The whole root motion record of an instance between two instance times (Graph::RootMotionBlock: 0x28d79e0's
    // output; rootMotion is its first pair).
    virtual msm2::pose::RootBlock rootBlock(const msm2::animgraph::Instance& in, float t0, float t1) const = 0;
    // Graph +0x538 record (rotation +0x53c, translation +0x54c) from the latest native advance: marked layer-0
    // subtree through 0x2938e10, then 0x28cb50e's starting-root-frame conversion. The record stays unchanged
    // across subsequent requests in the same frame; `in` identifies the caller's layer-0 instance, not a query.
    virtual msm2::animgraph::Graph::RootPose frameRoot(const msm2::animgraph::Instance& in) const = 0;
    // Graph +0x5b0 from the same latest advance: the marked subtree's native 0..current root, retained across
    // requests within the frame. This is not rootMotion(instance, 0, instance.Time()).
    virtual msm2::animgraph::Graph::RootPose rootFromStart() const = 0;
    // Model-space position of rig joint `hash` in a heroGraph() instance alone at its time (Graph::InstancePose,
    // 0x28da520). Throws on a joint the hero's rig does not have.
    virtual msm2::Vec3 jointPosition(const msm2::animgraph::Instance& in, uint32_t hash) const = 0;
    // Model-space matrix of rig joint `hash` in the entity's pose (the posed model matrix entity+0xd8 that
    // Anim_JointMatrix 0x2b15dc0 reads); nullopt before the graph's pose exists. Throws on a joint the rig does not
    // have.
    virtual std::optional<msm2::Mat4> posedJoint(uint32_t hash) const = 0;
    // Model-space matrix of the pose's locator `hash` (igLoc_RT_webEnd ..: Pose::Locator, 0x28da620's), nullopt before the pose exists or without that locator.
    virtual std::optional<msm2::Mat4> posedLocator(uint32_t) const { return std::nullopt; }
    // The entity's pose (entity +0xd8) that the IK service edits in place after the animation update (0x28eada0 on
    // its model matrices), and the hero model's rig; null before the graph's pose exists.
    virtual msm2::pose::Pose* ikPose() = 0;
    virtual const msm2::pose::Rig& heroRig() const = 0;
    // A heroGraph() instance alone at instance time t (Graph::InstancePose), whose locators and joints 0x28da620 /
    // 0x28da300 read.
    virtual msm2::pose::Pose instancePose(const msm2::animgraph::Instance& in, float t) const = 0;
    // EntityConfig_Range 0x3257000 / 0x32570a0 on an instance of heroGraph() (or a probe): the time of the first event of the payload type in its clips (0x28d7820 over the
    // installed clips, so also the types the graph data does not carry), -1 without one.
    virtual float eventRange(const msm2::animgraph::Instance&, uint32_t) { return -1.0f; }
    // 0x28da300's sample for the synced-anim manager: as instancePose, but a clip's bulk frames only once the graph has
    // played the clip (a move's first sample reads the resident frames: docs/log/claude-syncanim.md, round six).
    virtual msm2::pose::Pose playedPose(const msm2::animgraph::Instance& in, float t) const { return instancePose(in, t); }
};

std::unique_ptr<Traversal> makePorted(const std::string& tuningPath, SwingAnim& anim);
// The same with the ledge paths (.tslp) from `ledgePathsPath`; the one above reads ../ledgepaths/gta_ledgepaths.tslp
// beside the tuning (downtown; the GTA plugin reads the whole map's, volumes/merge_world.py).
std::unique_ptr<Traversal> makePorted(const std::string& tuningPath, const std::string& ledgePathsPath, SwingAnim& anim);

// STAND-IN for the hosts that run without the hero graph data (air_host): every clip lasts 1 s, graph variables
// are dropped, joints are the identity, attach space is world space (attach handle 0 only).
std::unique_ptr<SwingAnim> makeSwingAnimStandIn();

}  // namespace msm2host

// The swing animation side over the ported MSM2 hero graph, native rig poses and root motion. current() adapts
// layer-0 instances to baked clips (anim/bake_classes.py) for the GTA oracle's ped.
#pragma once
#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "msm2/anim_initanim.h"
#include "airtrick.h"
#include "finisher_host.h"
#include "fire_overlay.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/pose.h"
#include "msm2/tracker.h"
#include "msm2/tracker_timers.h"
#include "ported.h"

namespace msm2host {

// The current layer-0 instance as up to three baked clips of its class's (X, Y) grid (Y: Lean or Aim_Vertical): the corners of the grid triangle
// holding the graph's values, with barycentric weights (classes without X: the two Lean neighbours, third weight 0).
struct ClipPlay {
    std::string dict;      // the class's baked dictionary (trevorswing@class<n>)
    std::string clips[3];  // clip names in it
    float weights[3];      // sum 1
    float phase;           // 0..1: Swing_Time for classes whose clips follow it, else the instance phase
    float rate;            // the instance's clock rate (+0x404); 0 for clips that follow Swing_Time
    float blendIn;         // seconds the instance blends in over (0 = cut)
    uint32_t handle;       // graph instance handle; a new handle on top is a new request
    // The baked variant of the clips the instance's groups resolved (its tags: kFallMode, kSpeed, ...; 0: its class
    // has no clip group). It changes under one handle when 0x28d2b60 crossfades the instance into its new clips: the
    // GTA side blends over blendIn (word 17).
    uint32_t variant;
    // Its layer entry weight (0x28d5050, Graph::Advance): the factor it blends onto the layer's instances before it
    // at (its crossfade weight over the layer's running sum, 1 when not blending). current(): 1.
    float weight;
};

// The clips anim/bake_classes.py baked for an actor graph's layer-0 classes (<actor>_clips.tsv: dictionary, clip
// prefix, phase variable, X / Y grids, the clip variants of the class's groups), loaded on first use.
class BakedClips {
public:
    struct Class {
        std::string dict;  // dictionary
        std::string clip;  // clip name prefix
        uint32_t phaseVar;  // 0: instance phase
        uint32_t xVar;      // 0: Lean grid only
        std::vector<float> xs, leans;  // leans: the Y grid
        uint32_t leanVar;   // Y: Lean or Aim_Vertical; 0: X grid only (both 0: one clip)
        bool xInt;          // X is an int variable (a select index)
        // Clip sets per clip variant of the class's groups: suffix and the clip key each group key resolves to; empty:
        // one set.
        struct Variant {
            uint32_t suffix;
            std::vector<std::pair<uint32_t, uint32_t>> picks;
        };
        std::vector<Variant> variants;
    };
    explicit BakedClips(std::string path) : path_(std::move(path)) {}
    const std::unordered_map<uint32_t, Class>& all() const { load(); return classes_; }
    const Class& at(uint32_t cls) const;  // throws on a class the bake does not have
    // Instance `in` of graph g as its class's baked clips, phase, rate and blend (weight 1). Throws on a class without
    // baked clips, and when the clips its groups resolved have no baked variant.
    ClipPlay play(const msm2::animgraph::Graph& g, const msm2::animgraph::Instance& in) const;

private:
    // The grid from the instance's bound variables: a Fall entry unbinds the mirrors and Lean from the playing
    // instance (0x28db0d0) before it sets them for the next class.
    void corners(const msm2::animgraph::Graph& g, const msm2::animgraph::Instance& in, const Class& b, ClipPlay& out) const;
    void load() const;
    std::string path_;
    mutable std::unordered_map<uint32_t, Class> classes_;
    mutable bool loaded_ = false;
};

// Clip event payloads (anim/graph_data.py fields) as the handlers' event objects. events() is read before the next
// advance, so the source instance exists and no event is suppressed (0x32582c0).
// AirTrickTransitionOnEvent 0x2c38e1a9 / AirTrickSetToFallDriverEvent 0xf5731f11: ToAirAnim / ToFallDriver (+0x144,
// the string's hash) and FreezeTrickDriverOnFall (+0x148); AirTrickTransitionOffEvent has no fields.
msm2::abilities::TrickEvent TrickEventOf(const msm2::animgraph::ClipEvent& e);
// HeroSetFallModeEvent 0xd7b720c7: FallMode (+0x138, enum table 0xaa49cc8), FallIndex (+0x13c: kIndexOne 0,
// kIndexTwo 1), Mirrored (+0x140), Deferred (+0x141). Throws on a value outside the enums.
msm2::tracker::SetFallModeEvent FallModeEventOf(const msm2::animgraph::ClipEvent& e);
// EnableSwingEvent 0xc9305508: EnableType (+0x138), kAll when the payload does not set it. Throws on another value.
msm2::tracker::EnableType EnableTypeOf(const msm2::animgraph::ClipEvent& e);
// StartWebLineEvent 0xc2b52c3b / StopWebLineEvent 0x430d2232 (one DDL, defaults vf 0x20f51e0): HandType (+0x138), the
// index of its name hash in enum 0x1d9b2bb0 (table 0x9c7b250), 0 when the payload does not set it. Throws on another
// value.
uint8_t WebLineHandOf(const msm2::animgraph::ClipEvent& e);
// StartWebLineEvent's RopeConfig: the asset id (+0x164, inside the +0x158 asset ref), 0 when the payload does not
// set it. The graph data keeps the crc32_name of the config path; throws on a path not among the three of Peter's
// and Miles' events.
uint64_t WebLineRopeOf(const msm2::animgraph::ClipEvent& e);
// A HeroRopeAttachEvent's HeroRopeConfig (field 0x0de76c9f, the crc32 of the .config path) as its asset id (crc64_path)
// for WebRopes::asset; 0 without one.
uint64_t HeroRopeConfigOf(const msm2::animgraph::ClipEvent& e);

class GraphSwingAnim final : public SwingAnim, public TrickAnim, public FinisherAnim {
public:
    // dir: data/anim/graph (<hero>.tsag from anim/graph_data.py, swinganims.tsal from anim/swing_anim_list.py);
    // msm2Dir: the MSM2 install, whose hero model and animsets supply native poses and root motion; hero:
    // "peter" or "miles". The GTA adapter current() loads <hero>_clips.tsv only when called.
    // model: chosen suit's primary .model, with its actual helpers and bind translations; empty uses HeroModel.
    GraphSwingAnim(const std::string& dir, const std::string& msm2Dir, const std::string& hero,
                   const std::string& model = {});
    // A new hero graph and swing-anim selection state, as at construction. Every traversal entry starts from one: GTA
    // ran no hero graph since the last exit, and a layer left playing would clock the entry's request in sync with it.
    void reset();
    // Fill a new hero's entity/prior from its already evaluated command-tree queue, or evaluate its current
    // layer-0 instance (native InstancePose 0x28da330) before a queue exists. No clock, request, physics or event
    // step; an existing pose and queued output are retained.
    // Returns false while layer 0 is empty.
    bool initializePose();
    // A scripted attach's recorded predecessor, after its tags/vars have been set on heroGraph(). Requests the
    // real layer-0 class, sets its clock and evaluates its native pose into the entity and queued frame before
    // OnEnter reads joints. Requires an empty layer 0; following requests use the graph's normal crossfade.
    void seedPredecessor(uint32_t cls, float time) override;
    // A side-by-side's recorded generator: from now on the n-th InitAnim starts from states[n], MSM2's xorshift128
    // 0xc149df8 when its n-th 0x132b040 ran (anim.spec fn_132b040 pre 'rng'), so its weighted pick and jerk draw are
    // MSM2's. `states`: 32 hex digits per call (the 16 dump bytes), comma-separated; empty: the host's own generator.
    // reset() keeps them.
    void initAnimRng(const std::string& states);
    msm2::anim::AnimGraph& graph() override { return graph_; }
    msm2::anim::SwingAnimEngine& engine() override { return engine_; }
    void frameStart(float dt) override;
    void frameHeld() override {
        frameStart(0.0f);
        nativeEvents_.clear();
        graph_.SetFrameEvents(nativeEvents_);
    }
    const std::vector<msm2::animgraph::Graph::Event>& events() const override { return graph_.FrameEvents(); }
    // Actual native32B outputs; payloads borrow this character's Clips, without actor/source dispatch.
    std::span<const msm2::pose::CommandEvent> nativeEvents() const { return nativeEvents_; }
    void initAnim(msm2::anim::SwingAnimProc& p, const msm2::anim::SwingAnimIn& in, const InitAnimHero& hero) override;
    msm2::anim::SwingAnimSelectState& selection() override { return select_; }
    void tag(uint32_t key, uint32_t value) override { graph_.SetTag(key, value); }
    msm2::animgraph::Graph& heroGraph() override { return graph_; }
    bool hasBakedClass(uint32_t cls) const override { return baked_.all().count(cls) != 0; }
    int32_t heroDefaultAttitude() const override { return defaultAttitude_; }
    const msm2::abilitylock::MoveAbilities& heroMoveAbilities() const override { return moves_; }
    const msm2::state::DodgeConfig& heroDodgeConfig() const override { return dodge_; }
    const msm2::weapon::WebShooterConfig& webShooterConfig() const override { return webShooter_; }
    const FinisherInstall& finisherInstall() const override { return finisher_; }  // FinisherAnim
    const msm2::assets::Archives& installArchives() const override { return archives_; }
    std::vector<uint64_t> currentHeroClipAssets() const override {
        std::vector<uint64_t> out;
        const msm2::animgraph::Instance* in = graph_.Current(0);
        if (!in) return out;
        for (size_t w = 0; w < in->clipOf.size(); ++w) {
            const msm2::animgraph::ClipDef* c = in->clipOf[w];
            if (!c || !in->Reached(w) || c->kind != msm2::animgraph::ClipDef::Clip) continue;
            if (std::find(out.begin(), out.end(), c->asset) == out.end()) out.push_back(c->asset);
        }
        return out;
    }
    const msm2::status::WebbedConfig& webbedConfig() const override { return webbed_; }
    const std::vector<msm2::state::AirFireStep>& airFireSteps() const override { return airFireSteps_; }

    const msm2::animgraph::Graph& hero() const { return graph_; }
    // The newest layer-0 instance the last advance clocked with weight above 0 (the oldest of them while none has):
    // what the graph shows. Throws when the advance clocked none, on a class with no baked clip
    // or on a fall mode the class's clip groups have no entry for. Read in the swing and the Jump / Fall states;
    // other states' classes (zip, wall run, ...) have no baked clips.
    ClipPlay current() const;
    // Every layer-0 instance whose last clock pushed a pose (0x28db140 kPushed), in slot order (blending out first,
    // 0x28d2b60's frozen clones included, the newest last), each with its entry weight. Empty when every layer-0
    // instance was requested after the last advance (frameStart did not clock it). Throws as current(), on an additive layer-0
    // instance and when clocked instances pushed no pose.
    std::vector<ClipPlay> layer() const;
    // The fire animations (layers 3 and 4) on the graph as overlay clips over the layer-0 instance the hero shows, with the phase and
    // weight of their instances; none for a hero without overlays, and none for a fire animation whose base class and clip variants
    // the bake has no overlay for (fireWhy() says why, empty otherwise). A clip is chosen when the instance is first seen, with the
    // base's phase then, and again when the base's class changes.
    std::vector<FirePlay> fire() const;
    const std::string& fireWhy() const { return fireWhy_; }
    // The clip key each clip group key resolves to in baked variant `variant` of class cls (ClipPlay::variant).
    // Throws on a class or variant the bake does not have.
    const std::vector<std::pair<uint32_t, uint32_t>>& bakedPicks(uint32_t cls, uint32_t variant) const;
    // The bake against the graph data and the loaded configs, at boot. First every playable class of dataClasses() has
    // a baked clip (the classes the ported code and the tuning snapshots name are baked by anim/bake_classes.py's
    // lists). Then every baked class: for every tag set (each tag key the entries of the clip groups its root reaches
    // name unset, kTagAny or one of the values an entry names, another value matching as unset does; a key none of
    // them names unset or kTagAny), the entry 0x28f7245 selects in each group and every combination of those entries'
    // variants: a baked variant holds those picks. Throws listing every class or class and pick set without one.
    // Returns {classes, pick sets}.
    std::pair<size_t, size_t> checkBaked() const;
    // The layer-0 classes the hosted states take from data: the HeroDodgeConfig entries' anim names (HeroStateRoll,
    // the jump and air dodges, JumpDodgeLand), the swing anim list's and the trick config's names, and, transitively,
    // every layer-0 class a clip event field names (HeroParkourTransitionEvent: JumpDodgeLand's request +0x64 and the
    // sprint mount's exits; AllowIdleTransitionEvent; HeroReswingEvent) in the clips (every variant of a group) the
    // root of a baked class or of one of these reaches. anim/bake_classes.py config_classes / event_classes.
    std::set<uint32_t> dataClasses() const;
    // The dictionaries the baked classes are in (<hero>_clips.tsv's last column), sorted.
    std::vector<std::string> bakedDicts() const;
    msm2::pose::RootBlock rootBlock(const msm2::animgraph::Instance& in, float t0, float t1) const override;
    msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance& in, float t0,
                                                float t1) const override;
    msm2::animgraph::Graph::RootPose frameRoot(const msm2::animgraph::Instance&) const override { return frameRoot_; }
    msm2::animgraph::Graph::RootPose rootFromStart() const override { return rootFromStart_; }
    msm2::Vec3 jointPosition(const msm2::animgraph::Instance& in, uint32_t hash) const override;
    std::optional<msm2::Mat4> posedJoint(uint32_t hash) const override;
    std::optional<msm2::Mat4> posedLocator(uint32_t hash) const override;
    msm2::pose::Pose* ikPose() override { return pose_ ? &*pose_ : nullptr; }
    const msm2::pose::Rig& heroRig() const override { return rig_; }
    msm2::pose::Pose instancePose(const msm2::animgraph::Instance& in, float t) const override {
        return graph_.InstancePose(in, t, clips_, rig_, nullptr);
    }
    msm2::pose::Pose playedPose(const msm2::animgraph::Instance& in, float t) const override {
        return graph_.InstancePose(in, t, clips_, rig_, &played_);
    }
    // Entity-space matrices in MSM2 axes, row-vector convention, indexed by Pose::hashes (helpers included).
    // Null until the entity's first pose is ready. The renderer applies the model's inverse binds by hash.
    const msm2::pose::Pose* nativePose() const { return pose_ ? &*pose_ : nullptr; }
    const msm2::pose::Pose* previousNativePose() const { return previous_ ? &*previous_ : nullptr; }
    const msm2::pose::Rig& nativeRig() const { return rig_; }
    const msm2::animgraph::Clips& clips() const { return clips_; }
    const std::unordered_set<uint32_t>& playedClips() const { return played_; }  // same skeleton/order as nativePose(); owned by this graph

    // TrickAnim: HostAirTrick's clips on the hero graph. The entity of a request is its instance handle.
    const msm2::abilities::HeroTrickConfig* heroTrickConfig() const override { return &trickConfig_; }
    bool hasGraph() override { return true; }
    uint32_t request(uint32_t clip) override { return graph_.Request(clip, -1.0f); }  // blend -1: graph +0x68
    uint64_t entity(uint32_t handle) override { return graph_.HandleInstance(handle) ? handle : 0; }
    float range(uint64_t entity, uint32_t key) override;
    float eventRange(const msm2::animgraph::Instance& in, uint32_t key) override;
    bool clipDone() override { return graph_.NearEnd(0.0f, 0); }
    bool clipValid(uint32_t clip) override { return graph_.data().classes.count(clip) != 0; }
    // STAND-IN: AirTrickTransitionOverride 0x12c2d80 (the hero entity config's combination clips) is not ported.
    uint32_t overrideClip(int32_t) override { return 0; }
    void setClipVar(uint32_t value) override { graph_.SetTag(0xfb7ab66d, value); }
    void setRate(float rate) override { graph_.SetRate(rate, 0); }

private:
    ClipPlay play(const msm2::animgraph::Instance& in) const;  // in's baked clips, phase and blend; weight 1

    // The swing's engine calls. The joints are positions from the graph's pose (SwingVars reads only the position
    // rows; the rotation rows are identity); the attach space is world space (no attach entities in the host).
    class Engine final : public msm2::anim::SwingAnimEngine {
    public:
        explicit Engine(GraphSwingAnim& a) : a_(a) {}
        msm2::Vec3 ToLocal(uint32_t attach, const msm2::Vec3& world) override;
        // 0x2b15dc0 joint / 0x2b15fe0 locator of the entity's pose (pose_).
        msm2::Mat4 JointA(uint32_t hash) override;
        msm2::Mat4 JointB(uint32_t hash) override;
        // 0x28da620: the locator in layer 0's current instance at time 0 (the swing's xmm3, 0x132c796).
        msm2::Mat4 JointAnim(uint32_t hash) override;
        // STAND-IN: the chest offset (0x1461840) is a visual, not hosted.
        void ChestOffset(const msm2::Mat4&) override {}
        // The swing line's calls go to the traversal's web lines (Ported's SwingEngine), never to the graph.
        bool WebAttach(uint32_t&, uint32_t) override { webs(); }
        void WebSetEnd(uint32_t, uint32_t, const msm2::Vec3&) override { webs(); }
        void WebSetHand(uint32_t, uint32_t) override { webs(); }
        void WebHandChanged(uint32_t) override { webs(); }
        void WebTwoHand(uint32_t) override { webs(); }
        void WebGrip(uint32_t, float) override { webs(); }
        void WebFired() override { webs(); }
        void SwingTimeParameter(float) override { webs(); }

    private:
        [[noreturn]] static void webs() {
            throw std::logic_error("GraphSwingAnim: the swing line's calls belong to the traversal's web lines");
        }
        GraphSwingAnim& a_;
    };
    const msm2::pose::Pose& entityPose() const;

    std::shared_ptr<const msm2::animgraph::Data> data_;  // <hero>.tsag
    // The animset's group variant history (0x28f5880 records +0xb): it outlives the graph across resets.
    std::shared_ptr<msm2::animgraph::VariantHistory> history_ = std::make_shared<msm2::animgraph::VariantHistory>();
    msm2::animgraph::Graph graph_;
    double clock_ = 0.0;  // frameStart's dts summed: the actor time requests and the binding refresh blend by
    std::vector<msm2::pose::CommandEvent> nativeEvents_;
    std::vector<uint32_t> advanced_;  // layer 0's instance handles at the last advance (frameStart)
    BakedClips baked_;  // <hero>_clips.tsv
    FireClips fire_;    // <hero>_fire_clips.tsv: the web shooter's fire animations over the aim hold (Peter's only)
    bool fireOn_;
    mutable std::unordered_map<uint32_t, FirePlay> firePicks_;  // fire instance handle -> its overlay clip (chosen when first seen)
    mutable std::string fireWhy_;
    msm2::assets::Archives archives_;
    msm2::abilities::HeroTrickConfig trickConfig_;
    int32_t defaultAttitude_;
    msm2::abilitylock::MoveAbilities moves_;  // msm2::abilitylock::LoadCharacterMoves
    msm2::state::DodgeConfig dodge_;          // msm2::state::LoadDodgeConfig
    msm2::weapon::WebShooterConfig webShooter_;  // msm2::weapon::LoadWebShooterConfig
    msm2::status::WebbedConfig webbed_;       // msm2::status::LoadEnemyWebConfig of the Kraven melee hunter
    std::vector<msm2::state::AirFireStep> airFireSteps_;  // msm2::state::LoadAirFireSteps
    FinisherInstall finisher_;                // loadFinisherInstall: the active finisher's install values
    msm2::pose::Rig rig_;
    msm2::animgraph::Clips clips_;
    // The clips the entity has played (frameStart's emissions): their bulk part is in from then on (MSM2's streamer
    // brings it in on the clip's first played frame and mostly keeps it; dev/claude-qa-emitclip).
    std::unordered_set<uint32_t> played_;
    std::vector<uint8_t> eventScratch_ = std::vector<uint8_t>(1u << 20);  // native retained event-query arena
    uint32_t character_;
    // The entity's pose (entity +0xd8, AnimTreeEvaluateJob 0x2922830): the pose VM on the commands of the advance
    // before the latest one; pose_ is empty until two advances ran.
    std::optional<msm2::pose::Pose> pose_, next_, previous_;
    msm2::animgraph::Graph::RootPose frameRoot_{{0, 0, 0, 1}, {0, 0, 0}};
    msm2::animgraph::Graph::RootPose rootFromStart_{{0, 0, 0, 1}, {0, 0, 0}};
    std::vector<msm2::anim::SwingAnimEntry> list_;
    // MSM2 globals 0xb24b668 (selection) and 0xc149df8 (the game-wide xorshift128, here only InitAnim's).
    msm2::anim::SwingAnimSelectState select_{};
    std::vector<std::array<uint32_t, 4>> rngStates_;  // initAnimRng()
    size_t initAnims_ = 0;                            // InitAnim calls since initAnimRng()
    Engine engine_{*this};
};

}  // namespace msm2host

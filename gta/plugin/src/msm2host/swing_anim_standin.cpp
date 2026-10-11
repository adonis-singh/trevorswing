// STAND-IN swing animation side (ported.h makeSwingAnimStandIn), NOT MSM2 code. Replaced by the hosted
// port/animgraph runtime. The swing physics reads the animation update only through the hand point (attach space =
// world space here) and the processor flags it sets; the clips drive the phases, so their lengths change when the
// hand swaps and the release clip plays, not the line or the motion.
#include <cmath>
#include <stdexcept>

#include "ported.h"

namespace msm2host {
namespace {

namespace an = msm2::anim;

constexpr float kClipSeconds = 1.0f;

class Graph final : public an::AnimGraph {
public:
    void advance(float dt) {
        for (Layer& l : layers_) l.phase = std::fmin(1.0f, l.phase + dt * l.rate / kClipSeconds);
    }
    void SetVar(uint32_t, float) override {}
    float LayerTime(int layer) override { return at(layer).phase * kClipSeconds; }
    float LayerDuration(int) override { return kClipSeconds; }
    float LayerPhase(int layer) override { return at(layer).phase; }
    bool NearEnd(float thr, int layer) override {
        const Layer& l = at(layer);
        return kClipSeconds - l.phase * kClipSeconds <= l.rate * thr;
    }
    void Restart(int layer) override { at(layer).phase = 0; }
    void SetRate(float rate, int layer) override { at(layer).rate = std::fmax(-20.0f, std::fmin(20.0f, rate)); }
    uint32_t Request(uint32_t, float) override {
        layers_[0] = {};
        return ++handle_;
    }
    bool LayerInstance(int) override { return true; }
    bool HandleInstance(uint32_t) override { return true; }
    void SetInstanceFlag(uint32_t) override {}
    void TrackerReset() override {}

private:
    struct Layer {
        float phase = 0, rate = 1;
    };
    Layer& at(int layer) {
        if (layer < 0 || layer > 1) throw std::runtime_error("stand-in graph has layers 0 and 1");
        return layers_[layer];
    }
    Layer layers_[2];
    uint32_t handle_ = 0;
};

class Engine final : public an::SwingAnimEngine {
public:
    msm2::Vec3 ToLocal(uint32_t attach, const msm2::Vec3& world) override {
        if (attach != 0) throw std::runtime_error("stand-in swing animation: entity attach");
        return world;
    }
    msm2::Mat4 JointA(uint32_t) override { return identity(); }
    msm2::Mat4 JointB(uint32_t) override { return identity(); }
    msm2::Mat4 JointAnim(uint32_t) override { return identity(); }
    void ChestOffset(const msm2::Mat4&) override {}
    // The swing line's calls go to the traversal's web lines (Ported's SwingEngine), never to the animation.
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
        throw std::logic_error("stand-in swing animation: the swing line's calls belong to the traversal's web lines");
    }
    static msm2::Mat4 identity() {
        msm2::Mat4 m{};
        m.r[0].x = m.r[1].y = m.r[2].z = m.r[3].w = 1;
        return m;
    }
};

class StandIn final : public SwingAnim {
public:
    an::AnimGraph& graph() override { return graph_; }
    an::SwingAnimEngine& engine() override { return engine_; }
    void frameStart(float dt) override { graph_.advance(dt); }
    const std::vector<msm2::animgraph::Graph::Event>& events() const override {
        throw std::logic_error("swing anim stand-in has no clip events");
    }
    // InitAnim is not run: the processor's animation fields keep what activation and the snapshot left.
    void initAnim(an::SwingAnimProc&, const an::SwingAnimIn&, const InitAnimHero&) override {}
    an::SwingAnimSelectState& selection() override { return select_; }
    void tag(uint32_t, uint32_t) override {}
    msm2::animgraph::Graph& heroGraph() override { throw std::logic_error("swing anim stand-in has no hero graph"); }
    int32_t heroDefaultAttitude() const override { throw std::logic_error("swing anim stand-in has no hero profile"); }
    const msm2::state::DodgeConfig& heroDodgeConfig() const override {
        throw std::logic_error("swing anim stand-in has no hero dodge config");
    }
    const msm2::weapon::WebShooterConfig& webShooterConfig() const override {
        throw std::logic_error("swing anim stand-in has no web shooter config");
    }
    const std::vector<msm2::state::AirFireStep>& airFireSteps() const override {
        throw std::logic_error("swing anim stand-in has no air fire config");
    }
    const msm2::status::WebbedConfig& webbedConfig() const override {
        throw std::logic_error("swing anim stand-in has no web status config");
    }
    const msm2::abilitylock::MoveAbilities& heroMoveAbilities() const override {
        throw std::logic_error("swing anim stand-in has no hero character");
    }
    void seedPredecessor(uint32_t, float) override {
        throw std::logic_error("swing anim stand-in has no predecessor pose");
    }
    msm2::pose::RootBlock rootBlock(const msm2::animgraph::Instance&, float, float) const override {
        throw std::logic_error("swing anim stand-in has no hero graph");
    }
    msm2::animgraph::Graph::RootPose rootMotion(const msm2::animgraph::Instance&, float, float) const override {
        throw std::logic_error("swing anim stand-in has no root tracks");
    }
    msm2::animgraph::Graph::RootPose frameRoot(const msm2::animgraph::Instance&) const override {
        throw std::logic_error("swing anim stand-in has no frame root motion");
    }
    msm2::animgraph::Graph::RootPose rootFromStart() const override {
        throw std::logic_error("swing anim stand-in has no root-from-start cache");
    }
    msm2::Vec3 jointPosition(const msm2::animgraph::Instance&, uint32_t) const override {
        throw std::logic_error("swing anim stand-in has no joint tracks");
    }
    std::optional<msm2::Mat4> posedJoint(uint32_t) const override { return std::nullopt; }
    msm2::pose::Pose* ikPose() override { return nullptr; }
    const msm2::pose::Rig& heroRig() const override { throw std::logic_error("swing anim stand-in has no rig"); }
    msm2::pose::Pose instancePose(const msm2::animgraph::Instance&, float) const override {
        throw std::logic_error("swing anim stand-in has no joint tracks");
    }

private:
    Graph graph_;
    Engine engine_;
    an::SwingAnimSelectState select_{};
};

}  // namespace

std::unique_ptr<SwingAnim> makeSwingAnimStandIn() { return std::make_unique<StandIn>(); }

}  // namespace msm2host

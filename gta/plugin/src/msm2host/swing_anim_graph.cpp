#include "swing_anim_graph.h"

#include "msm2/animgraph_initanim.h"
#include "msm2/hero_tricks.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_roll.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace msm2host {
namespace {

namespace ag = msm2::animgraph;
namespace st = msm2::state;

constexpr uint32_t kFallMode = 0xcf48f8a7, kFallModeAirPose = 0xc2b934e1, kIndex = 0x6db5aa73,
                   kIndexOne = 0x0434dc07;
constexpr uint32_t kPeter = 0x42e14ae8;  // 0x1069260 character id
constexpr uint32_t kMiles = 0xca15752a;  // anim_ia_char, testset.1003-0354/web_zip frames 9388, 9432, 9494

msm2::pose::Matrix identity() {
    msm2::pose::Matrix m{};
    for (int i = 0; i < 4; ++i) m.m[i][i] = 1.0f;
    return m;
}

int32_t defaultAttitude(const msm2::assets::Archives& archives, const std::string& hero) {
    const char* path = hero == "peter" ? "configs/hero/hero_uniqueheroconfig_peterparker.config"
                                     : "configs/uniqueheroconfigboxman/hero_uniqueheroconfig_milesspiderman.config";
    const auto config = msm2::assets::LoadConfig(archives, path);
    if (config.type != "UniqueHeroConfig") throw std::runtime_error("hero attitude: unexpected profile type");
    const auto* field = config.content.find("HeroDefaultAttitude");
    if (!field) return 0;  // UniqueHeroConfig defaults 0x1f05df0/0x1f0a679.
    if (field->kind != msm2::assets::ConfigNode::Kind::String)
        throw std::runtime_error("hero attitude: expected enum name");
    // Enum 0x4a6aea4e, names in native order at 0x9ac02f8.
    if (field->text == "kRelaxed") return 0;
    if (field->text == "kAlerted") return 1;
    if (field->text == "kScared") return 2;
    throw std::runtime_error("hero attitude: unknown profile mode");
}

}  // namespace

namespace {

constexpr uint32_t kToAirAnim = 0x68382ce5, kToFallDriver = 0xe8dd8fb3, kFreezeOnFall = 0xba04e39f;
constexpr uint32_t kFallModeField = 0x912eee90, kFallIndex = 0xe37c8501, kMirrored = 0x697ea0e8,
                   kDeferred = 0x596555ea;
// FallMode's values (0xaa49cc8): kAirPose kSkydive kFastFall kFall kReverseFall kReverseSkydive.
constexpr uint32_t kFallModeValues[] = {0x140d130f, 0xd8e7e9f3, 0x01c20c0d, 0x8a74fdaa, 0x28b1bb3e, 0x6fd027c1};
// The Index enum's names kIndexOne..kIndexThirty in value order (name table 0x9e9a090, indexed by the value).
constexpr uint32_t kIndexValues[] = {
    0x0434dc07, 0x6f92d090, 0xce444a83, 0x16638683, 0xba102c35, 0x3d4f7c0d, 0x1ed53f1a, 0xee8bacf0,
    0xfdbf9c83, 0x606190d5, 0x30d1df7e, 0x08e7166f, 0x37bcd457, 0xb8911e6f, 0x72ff2105, 0x98c9bb8f,
    0x0e12f4d2, 0xd100d1e1, 0xb375892a, 0x2d54fccc, 0xf1da4d56, 0x9a7c41c1, 0xeaec70aa, 0x0afa0970,
    0xa689a3c6, 0xc8a1ed5c, 0x3a7d0533, 0xca2396d9, 0xe1261370, 0x900e1933};
constexpr uint32_t kEnableType = 0xb8f74eb3, kEnableAll = 0xa1d52ebf, kEnableRePressOnly = 0xf974541b;
constexpr uint32_t kHandType = 0xe20806ea;
constexpr uint32_t kHandNames[] = {0x5a5b5a9f, 0xcd169386, 0xeb643a7d, 0x3a04c160,
                                   0x1dc10b11, 0x86c1a209, 0xe7ce3672, 0x7cce9f6a};

uint32_t field(const ag::ClipEvent& e, uint32_t name) {
    const uint32_t* v = e.Field(name);
    return v ? *v : 0;
}

}  // namespace

msm2::abilities::TrickEvent TrickEventOf(const ag::ClipEvent& e) {
    return {false, field(e, kToAirAnim) | field(e, kToFallDriver), uint8_t(field(e, kFreezeOnFall) != 0)};
}

msm2::tracker::SetFallModeEvent FallModeEventOf(const ag::ClipEvent& e) {
    msm2::tracker::SetFallModeEvent out{false, 0, 0, uint8_t(field(e, kMirrored) != 0),
                                        uint8_t(field(e, kDeferred) != 0)};
    if (const uint32_t* m = e.Field(kFallModeField)) {
        const uint32_t* end = std::end(kFallModeValues);
        const uint32_t* it = std::find(std::begin(kFallModeValues), end, *m);
        if (it == end) throw std::runtime_error("swing anim: fall mode event with an unknown FallMode");
        out.mode = int32_t(it - std::begin(kFallModeValues));
    }
    if (const uint32_t* i = e.Field(kFallIndex)) {
        const uint32_t* end = std::end(kIndexValues);
        const uint32_t* it = std::find(std::begin(kIndexValues), end, *i);
        if (it == end) throw std::runtime_error("swing anim: fall mode event with an unknown FallIndex");
        out.arg = int32_t(it - std::begin(kIndexValues));
    }
    return out;
}

GraphSwingAnim::GraphSwingAnim(const std::string& dir, const std::string& msm2Dir, const std::string& hero,
                               const std::string& model)
    : data_(ag::Data::Load(dir + "/" + hero + ".tsag")),
      graph_(data_, history_),
      baked_(dir + "/" + hero + "_clips.tsv"),
      fire_(dir + "/" + hero + "_fire_clips.tsv"),
      fireOn_(hero == "peter"),
      archives_(msm2Dir),
      trickConfig_(msm2::abilities::LoadHeroTrickConfig(archives_, hero)),
      defaultAttitude_(defaultAttitude(archives_, hero)),
      moves_(msm2::abilitylock::LoadCharacterMoves(archives_, hero)),
      dodge_(msm2::state::LoadDodgeConfig(archives_)),
      webShooter_(msm2::weapon::LoadWebShooterConfig(archives_)),
      webbed_(msm2::status::LoadEnemyWebConfig(archives_, "characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor")),
      airFireSteps_(msm2::state::LoadAirFireSteps(archives_)),
      finisher_(loadFinisherInstall(archives_)),
      rig_(archives_.Extract(model.empty() ? ag::HeroModel(hero) : model),
           msm2::assets::AssetId(model.empty() ? ag::HeroModel(hero) : model)),
      clips_(archives_, ag::Animsets(archives_, hero), rig_),
      character_(hero == "peter" ? kPeter : kMiles),
      list_(msm2::anim::LoadSwingAnimList((dir + "/swinganims.tsal").c_str())) {
    reset();
}

void BakedClips::load() const {
    if (loaded_) return;
    std::ifstream f(path_);
    if (!f) throw std::runtime_error("cannot read " + path_);
    std::string line;
    auto hex = [](const std::string& v) { return uint32_t(std::stoul(v, nullptr, 16)); };
    auto floats = [](const std::string& v) {
        std::vector<float> out;
        if (v == "-") return out;
        std::istringstream s(v);
        for (std::string x; std::getline(s, x, ',');) out.push_back(std::stof(x));
        return out;
    };
    // <suffix>:<group>=<clip>,...;...
    auto variants = [&](const std::string& v) {
        std::vector<Class::Variant> out;
        if (v == "-") return out;
        std::istringstream s(v);
        for (std::string x; std::getline(s, x, ';');) {
            const size_t colon = x.find(':');
            Class::Variant var{hex(x.substr(0, colon)), {}};
            std::istringstream p(x.substr(colon + 1));
            for (std::string pick; std::getline(p, pick, ',');)
                var.picks.emplace_back(hex(pick.substr(0, pick.find('='))), hex(pick.substr(pick.find('=') + 1)));
            out.push_back(std::move(var));
        }
        return out;
    };
    while (std::getline(f, line)) {
        std::istringstream s(line);
        std::string cls, clip, var, frames, xVar, xs, leanVar, leans, vars, xInt, dict;
        s >> cls >> clip >> var >> frames >> xVar >> xs >> leanVar >> leans >> vars >> xInt >> dict;
        if (dict.empty()) throw std::runtime_error(path_ + ": old format, rerun anim/bake_classes.py");
        classes_[hex(cls)] = {dict, clip, hex(var), hex(xVar), floats(xs), floats(leans), hex(leanVar), xInt == "1",
                            variants(vars)};
    }
    loaded_ = true;
}

const BakedClips::Class& BakedClips::at(uint32_t cls) const {
    load();
    const auto it = classes_.find(cls);
    if (it == classes_.end()) {
        char m[96];
        std::snprintf(m, sizeof m, "baked clips: class %08x has no baked clip (anim/bake_classes.py)", cls);
        throw std::runtime_error(path_ + ": " + m);
    }
    return it->second;
}

void GraphSwingAnim::reset() {
    graph_ = ag::Graph(data_, history_);
    firePicks_.clear();
    fireWhy_.clear();
    graph_.BindEvents(clips_, rig_, eventScratch_);
    nativeEvents_.clear();
    pose_.reset();
    next_.reset();
    previous_.reset();
    frameRoot_ = {{0, 0, 0, 1}, {0, 0, 0}};
    rootFromStart_ = {{0, 0, 0, 1}, {0, 0, 0}};
    select_ = {};
    select_.rng[0] = 123456789;  // without initAnimRng() the game's generator is not known; Marsaglia's seed
    select_.rng[1] = 362436069;
    select_.rng[2] = 521288629;
    select_.rng[3] = 88675123;
    // Actor tags: the tracker's SetFallMode sets kFallMode through tag(); AirPose is its mode 0.
    graph_.SetTag(kFallMode, kFallModeAirPose);
    graph_.SetTag(kIndex, kIndexOne);
}

bool GraphSwingAnim::initializePose() {
    if (pose_) return true;
    if (next_) {
        pose_ = next_;
        previous_ = pose_;
        return true;
    }
    const ag::Instance* in = graph_.Current(0);
    if (!in) return false;
    pose_ = graph_.InstancePose(*in, in->Time(), clips_, rig_, nullptr);
    next_ = pose_;
    previous_ = pose_;
    return true;
}

void GraphSwingAnim::seedPredecessor(uint32_t cls, float time) {
    if (graph_.Current(0)) throw std::runtime_error("swing anim: predecessor seed requires an empty layer 0");
    const auto c = data_->classes.find(cls);
    if (c == data_->classes.end() || c->second.layer() != 0)
        throw std::runtime_error("swing anim: predecessor seed must name a hero layer-0 class");
    graph_.Request(cls, 0.0f);
    graph_.SetLayerTime(0, time);
    pose_ = graph_.InstancePose(*graph_.Current(0), time, clips_, rig_, nullptr);
    next_ = pose_;
    previous_ = pose_;
    graph_.SetFrameEvents({});
    nativeEvents_.clear();
}

void GraphSwingAnim::initAnimRng(const std::string& states) {
    rngStates_.clear();
    initAnims_ = 0;
    std::istringstream in(states);
    for (std::string s; std::getline(in, s, ',');) {
        if (s.size() != 32) throw std::runtime_error("initAnimRng: want 32 hex digits per state, got '" + s + "'");
        uint8_t b[16];
        for (size_t i = 0; i < 16; ++i) b[i] = uint8_t(std::stoul(s.substr(2 * i, 2), nullptr, 16));
        std::array<uint32_t, 4>& w = rngStates_.emplace_back();
        std::memcpy(w.data(), b, sizeof b);
    }
}

msm2::tracker::EnableType EnableTypeOf(const ag::ClipEvent& e) {
    const uint32_t* v = e.Field(kEnableType);
    if (!v || *v == kEnableAll) return msm2::tracker::EnableType::kAll;
    if (*v == kEnableRePressOnly) return msm2::tracker::EnableType::kRePressOnly;
    throw std::runtime_error("swing anim: enable swing event with an unknown EnableType");
}

uint8_t WebLineHandOf(const ag::ClipEvent& e) {
    const uint32_t* v = e.Field(kHandType);
    if (!v) return 0;
    const auto it = std::find(std::begin(kHandNames), std::end(kHandNames), *v);
    if (it == std::end(kHandNames)) throw std::runtime_error("swing anim: web line event HandType not in enum 0x1d9b2bb0");
    return uint8_t(it - std::begin(kHandNames));
}

uint64_t WebLineRopeOf(const ag::ClipEvent& e) {
    static constexpr uint32_t kRopeConfig = 0x5ee054a4;
    // msm2lib crc64_path of the paths, all three in the game's TOC.
    static constexpr std::pair<uint32_t, uint64_t> kRopes[] = {
        {0xef706c62, 0x886d55d0161a3ea6},  // configs/other/RopeConfig_PerchToPerch.config
        {0x19805fa9, 0x968ecc6ee4fc486b},  // configs/other/ropeconfig_zip_fastfade.config
        {0x36bce315, 0x8509c9d4f574904d},  // configs/other/ropeconfig_wallruncrest.config
    };
    const uint32_t* v = e.Field(kRopeConfig);
    if (!v) return 0;
    const auto it = std::find_if(std::begin(kRopes), std::end(kRopes), [&](const auto& r) { return r.first == *v; });
    if (it == std::end(kRopes)) throw std::runtime_error("swing anim: web line event RopeConfig path not in kRopes");
    return it->second;
}

uint64_t HeroRopeConfigOf(const ag::ClipEvent& e) {
    static constexpr uint32_t kHeroRopeConfig = 0x0de76c9f;
    // msm2lib crc64_path of the paths, all three on peter.tsag's HeroRopeAttachEvents (hero_meleerope 7 events,
    // FastTaut 3, HeliAttach 14).
    static constexpr std::pair<uint32_t, uint64_t> kRopes[] = {
        {0xeef74f8a, 0x8a3952f101c5e5be},  // configs/hero/hero_meleerope.config
        {0x6cd0404e, 0x80f542bd5e909b31},  // configs/other/RopeConfig_FastTaut.config
        {0xabb27089, 0x86b9bd21e4a819fe},  // configs/other/RopeConfig_HeliAttach.config
    };
    const uint32_t* v = e.Field(kHeroRopeConfig);
    if (!v) return 0;
    const auto it = std::find_if(std::begin(kRopes), std::end(kRopes), [&](const auto& r) { return r.first == *v; });
    if (it == std::end(kRopes)) throw std::runtime_error("swing anim: rope event HeroRopeConfig path not in kRopes");
    return it->second;
}

ag::Graph::RootPose GraphSwingAnim::rootMotion(const ag::Instance& in, float t0, float t1) const {
    return graph_.RootMotion(in, t0, t1, clips_);
}

msm2::pose::RootBlock GraphSwingAnim::rootBlock(const ag::Instance& in, float t0, float t1) const {
    return graph_.RootMotionBlock(in, t0, t1, clips_);
}

msm2::Vec3 GraphSwingAnim::jointPosition(const ag::Instance& in, uint32_t hash) const {
    // 0x28da300 samples a clip the entity may not be playing: its bulk part is in only once the host has played it
    // (MSM2 streams it in when the clip plays; testset fall_rt100 4442, hitches 6495: the scaled ledge's OnEnter
    // sample of a clip not played before reads the resident frames).
    const msm2::Mat4 m = graph_.InstancePose(in, in.duration * in.phase, clips_, rig_, &played_).Joint(hash);
    return {m.r[3].x, m.r[3].y, m.r[3].z};
}

const msm2::pose::Pose& GraphSwingAnim::entityPose() const {
    if (!pose_) throw std::runtime_error("swing anim: joint read before the graph's pose exists");
    return *pose_;
}

std::optional<msm2::Mat4> GraphSwingAnim::posedJoint(uint32_t hash) const {
    if (!pose_) return std::nullopt;
    return pose_->Joint(hash);
}

std::optional<msm2::Mat4> GraphSwingAnim::posedLocator(uint32_t hash) const {
    if (!pose_ || !rig_.HasLocator(hash)) return std::nullopt;
    return pose_->Locator(rig_, hash);
}

void GraphSwingAnim::frameStart(float dt) {
    msm2::pose::Commands cmds(0x4000, 0x32, 0);
    const ag::Graph::Emit emit{cmds, clips_, nullptr, &played_};
    clock_ += double(dt);  // the game clock 0xc10e6e0 (+= the frame's dt): the hero's actor time
    graph_.SetTime(clock_);
    graph_.Advance(dt, &emit);
    advanced_.clear();
    for (const ag::Instance* in : graph_.Layer(0)) advanced_.push_back(in->handle);
    cmds.Finish();
    const auto roots = msm2::pose::FrameRoots(cmds);
    frameRoot_ = {roots.frame.q, roots.frame.t};
    rootFromStart_ = {roots.fromStart.q, roots.fromStart.t};
    if (cmds.Nodes() != 0) {  // 0x28b3fc0 runs no evaluation job on an empty buffer: the entity keeps its pose
        previous_ = std::move(pose_);
        pose_ = std::move(next_);
        next_ = msm2::pose::Run(cmds, rig_, identity());
    } else {
        previous_ = pose_;
    }
    nativeEvents_ = cmds.Nodes() ? msm2::pose::Events(cmds, rig_, eventScratch_)
                                : std::vector<msm2::pose::CommandEvent>{};
    graph_.SetFrameEvents(nativeEvents_);
}

msm2::Vec3 GraphSwingAnim::Engine::ToLocal(uint32_t attach, const msm2::Vec3& world) {
    if (attach != 0) throw std::runtime_error("swing anim: web attached to an entity");
    return world;
}

msm2::Mat4 GraphSwingAnim::Engine::JointA(uint32_t hash) { return a_.entityPose().Joint(hash); }

msm2::Mat4 GraphSwingAnim::Engine::JointB(uint32_t hash) { return a_.entityPose().Locator(a_.rig_, hash); }

msm2::Mat4 GraphSwingAnim::Engine::JointAnim(uint32_t hash) {
    const ag::Instance* in = a_.graph_.Current(0);
    if (!in) throw std::runtime_error("swing anim: instance joint read with layer 0 empty");
    return a_.graph_.InstancePose(*in, 0.0f, a_.clips_, a_.rig_, nullptr).Locator(a_.rig_, hash);
}

namespace {

struct InitEnv final : ag::GraphInitAnimEnv {
    const InitAnimHero& hero;
    uint32_t character;
    InitEnv(ag::Graph& g, const InitAnimHero& h, uint32_t c) : GraphInitAnimEnv(g), hero(h), character(c) {}
    bool Chase() override { return hero.chase; }
    bool Indoors() override { return hero.indoors; }
    float InputAxis() override { return hero.inputAxis; }
    uint32_t Character() override { return character; }
};

}  // namespace

// EntityConfig_Range 0x3257000 = 0x28d7820: the first event of the payload type over the instance, its time; -1
// without one.
float GraphSwingAnim::range(uint64_t entity, uint32_t key) {
    const ag::Instance* in = graph_.ByHandle(static_cast<uint32_t>(entity));
    if (!in) throw std::runtime_error("swing anim: trick range on a removed instance");
    const auto events = graph_.InstanceEvents(*in, key, clips_, rig_, eventScratch_, 1);
    return events.empty() ? -1.f : events.front().time;
}

float GraphSwingAnim::eventRange(const ag::Instance& in, uint32_t key) {
    const auto events = graph_.InstanceEvents(in, key, clips_, rig_, eventScratch_, 1);
    return events.empty() ? -1.f : events.front().time;
}

void GraphSwingAnim::initAnim(msm2::anim::SwingAnimProc& p, const msm2::anim::SwingAnimIn& in,
                              const InitAnimHero& hero) {
    if (!rngStates_.empty()) {
        if (initAnims_ >= rngStates_.size())
            throw std::runtime_error("InitAnim " + std::to_string(initAnims_) + ": MSM2 ran it " +
                                     std::to_string(rngStates_.size()) + " times");
        std::copy(rngStates_[initAnims_].begin(), rngStates_[initAnims_].end(), select_.rng);
    }
    ++initAnims_;
    InitEnv env(graph_, hero, character_);
    msm2::anim::SwingInitAnimIn ii{&in, hero.trackerState, hero.tracker700, true, true, true, 0, &list_};
    msm2::anim::SwingInitAnim(p, ii, select_, env);
}

namespace {

// A grid value as the clip names hold it (anim/bake_classes.py bp): basis points.
std::string bp(float v) { return std::to_string(std::lround(double(v) * 10000.0)); }

// Grid interval holding v and the fraction along it. A float variable is clamped as 0x28dc4e0 clamps a 1-D blend's
// input to its ranges, which end at the grid's ends: to [first, last - 1e-5].
std::pair<size_t, float> cell(const std::vector<float>& g, float v, bool isInt) {
    if (!isInt) v = std::min(g.back() - 1e-5f, std::max(g.front(), v));
    size_t i = 0;
    while (i + 2 < g.size() && v > g[i + 1]) ++i;
    float u = (v - g[i]) / (g[i + 1] - g[i]);
    return {i, std::clamp(u, 0.0f, 1.0f)};
}

// The baked clips' phase. MSM2 samples a clip node at its own clip time (0x28dddf0: ClipTime of the instance phase),
// which leaves the instance phase once the node has phase-synced to the previous instance's window (+0x5c the phase
// at the sync, +0x60 the clip time it synced to): a landing roll after Fall_Land starts at the sync time and runs at
// (segment - from) / (1 - p0). The bake samples every unbound clip node of a class at one normalized time, so the
// first unbound clip node with a clip gives it; the instance phase when there is none.
float clipPhase(const ag::Graph& g, const ag::Instance& in) {
    for (size_t w = 0; w < in.clipOf.size(); ++w) {
        const ag::ClipDef* c = in.clipOf[w];
        if (!c) continue;
        const uint32_t off = uint32_t(w * 4);
        uint16_t nflags;
        std::memcpy(&nflags, in.blob.data() + off + 0x28, 2);
        if ((in.blob[off + 5] & 1) || (nflags & 0x11)) continue;  // a bound phase or a held frame
        return g.ClipTime(in, off, *c, in.phase, in.loops) / c->duration;
    }
    return in.phase;
}

}  // namespace

void BakedClips::corners(const ag::Graph& graph_, const ag::Instance& in, const Class& b, ClipPlay& out) const {
    std::string set = b.clip;
    out.variant = 0;
    if (!b.variants.empty()) {
        // The clips 0x28dbef0 resolved the instance's group nodes to (node +0x2c the group key, clipOf its clip, by
        // the instance's tags, +0x58 when it is frozen or pinned): the variant baked with the same picks. Only the
        // nodes the instance's last clock reached count: a 1-D blend or a select reaches its current children, the
        // others keep the clip of the tags of their last visit and are not in the pose.
        auto same = [&](const Class::Variant& v) { return ClipPickMisses(v.picks, in) == 0; };
        auto v = std::find_if(b.variants.begin(), b.variants.end(), same);
        if (v == b.variants.end()) {
            std::string m = "baked clips: " + b.clip + " has no baked variant for its resolved clips";
            for (size_t w = 0; w < in.clipOf.size(); ++w)
                if (const ag::ClipDef* c = in.clipOf[w]; c && in.Reached(w)) {
                    char k[12];
                    std::snprintf(k, sizeof k, " %08x", c->id);
                    m += k;
                }
            throw std::runtime_error(m);
        }
        out.variant = v->suffix;
        char f[12];
        std::snprintf(f, sizeof f, "_v%08x", v->suffix);
        set += f;
    }
    auto name = [&](size_t xi, size_t li) {
        return set + (b.xVar ? "_x" + bp(b.xs[xi]) : std::string()) +
               (b.leanVar ? "_l" + bp(b.leans[li]) : std::string());
    };
    if (!b.leanVar && !b.xVar) {
        out.clips[0] = out.clips[1] = out.clips[2] = set;
        out.weights[0] = 1, out.weights[1] = out.weights[2] = 0;
        return;
    }
    auto bound = [&](uint32_t var, bool isInt) {
        const uint32_t bits = graph_.BoundBits(in, var);
        return isInt ? float(int32_t(bits)) : std::bit_cast<float>(bits);
    };
    auto [i, u] = b.xVar ? cell(b.xs, bound(b.xVar, b.xInt), b.xInt)
                         : std::pair<size_t, float>{0, 0.0f};
    if (!b.leanVar) {
        out.clips[0] = name(i, 0);
        out.clips[1] = out.clips[2] = name(i + 1, 0);
        out.weights[0] = 1 - u, out.weights[1] = u, out.weights[2] = 0;
        return;
    }
    auto [j, v] = cell(b.leans, bound(b.leanVar, false), false);
    if (!b.xVar) {
        out.clips[0] = name(0, j);
        out.clips[1] = out.clips[2] = name(0, j + 1);
        out.weights[0] = 1 - v, out.weights[1] = v, out.weights[2] = 0;
        return;
    }
    if (u + v <= 1) {
        out.clips[0] = name(i, j), out.clips[1] = name(i + 1, j), out.clips[2] = name(i, j + 1);
        out.weights[0] = 1 - u - v, out.weights[1] = u, out.weights[2] = v;
    } else {
        out.clips[0] = name(i + 1, j + 1), out.clips[1] = name(i, j + 1), out.clips[2] = name(i + 1, j);
        out.weights[0] = u + v - 1, out.weights[1] = 1 - u, out.weights[2] = 1 - v;
    }
}

const std::vector<std::pair<uint32_t, uint32_t>>& GraphSwingAnim::bakedPicks(uint32_t cls, uint32_t variant) const {
    const BakedClips::Class& b = baked_.at(cls);
    for (const BakedClips::Class::Variant& v : b.variants)
        if (v.suffix == variant) return v.picks;
    throw std::runtime_error("swing anim: " + b.clip + " has no baked variant " + std::to_string(variant));
}

std::vector<std::string> GraphSwingAnim::bakedDicts() const {
    std::set<std::string> dicts;
    for (const auto& [cls, b] : baked_.all()) dicts.insert(b.dict);
    if (fireOn_)
        for (const std::string& d : fire_.dicts()) dicts.insert(d);
    return {dicts.begin(), dicts.end()};
}

std::set<uint32_t> GraphSwingAnim::dataClasses() const {
    std::set<uint32_t> named;
    for (const st::DodgeJumpEntry& e : dodge_.jump) {
        named.insert(st::NameRecordHash(e.jumpAnimName));
        named.insert(st::NameRecordHash(e.landAnimName));
    }
    for (const st::DodgeAirEntry& e : dodge_.air) named.insert(st::NameRecordHash(e.animName));
    for (const st::DodgeGroundEntry& e : dodge_.ground) {
        named.insert(st::NameRecordHash(e.animName));
        named.insert(st::NameRecordHash(e.recoveryAnimName));
    }
    for (const msm2::anim::SwingAnimEntry& s : list_)
        for (const msm2::anim::SwingAnimHand* h : {&s.item.right, &s.item.left})
            for (const msm2::anim::SwingAnimName* n : {&h->main, &h->intro, &h->kick, &h->flop}) named.insert(n->hash);
    const auto& t = trickConfig_;
    for (const msm2::abilities::TrickModeData* m : {&t.up, &t.down, &t.left, &t.right, &t.reverseFall, &t.fastFall}) {
        named.insert(m->intoPose);
        named.insert(m->pose);
        for (const auto* c : {&m->up, &m->down, &m->left, &m->right}) {
            named.insert(c->name);
            named.insert(c->loop);
        }
    }
    auto layer0 = [&](uint32_t h) {
        const auto c = data_->classes.find(h);
        return c != data_->classes.end() && c->second.layer() == 0;
    };
    std::set<uint32_t> out;
    std::vector<uint32_t> todo;
    for (const uint32_t h : named)
        if (layer0(h)) out.insert(h), todo.push_back(h);
    for (const auto& [h, b] : baked_.all()) todo.push_back(h);
    while (!todo.empty()) {
        const ag::ClassDef& cls = data_->Class(todo.back());
        todo.pop_back();
        if (!cls.nodes()) continue;
        for (const uint32_t off : ag::ReachableNodes(cls)) {
            if (cls.blob[off + 4] != 1) continue;  // node type: clip
            uint32_t key;
            std::memcpy(&key, cls.blob.data() + off + 0x2c, 4);
            const auto c = data_->clips.find(key);
            if (c == data_->clips.end()) continue;
            std::vector<const ag::ClipDef*> clips{&c->second};
            if (c->second.kind == ag::ClipDef::Group) {
                clips.clear();
                for (const ag::GroupEntry& e : c->second.group)
                    for (const uint32_t v : e.variants) clips.push_back(&data_->clips.at(v));
            }
            for (const ag::ClipDef* clip : clips)
                for (const ag::ClipEvent& e : clip->events)
                    for (const auto& [field, v] : e.fields)
                        if (layer0(v) && !baked_.all().count(v) && out.insert(v).second) todo.push_back(v);
        }
    }
    return out;
}

std::pair<size_t, size_t> GraphSwingAnim::checkBaked() const {
    constexpr uint32_t kOtherTag = 1;  // no clip group entry names tag key 1
    std::string unbaked;
    for (const uint32_t h : dataClasses()) {
        if (baked_.all().count(h)) continue;
        // anim/bake_classes.py playable(): nodes, and every clip node the root reaches has a clip lookup key.
        const ag::ClassDef& cls = data_->Class(h);
        const std::vector<uint32_t> nodes = cls.nodes() ? ag::ReachableNodes(cls) : std::vector<uint32_t>{};
        const bool playable = cls.nodes() && std::all_of(nodes.begin(), nodes.end(), [&](uint32_t off) {
            if (cls.blob[off + 4] != 1) return true;
            uint32_t key;
            std::memcpy(&key, cls.blob.data() + off + 0x2c, 4);
            const auto c = data_->clips.find(key);
            return c != data_->clips.end() && c->second.kind != ag::ClipDef::Missing;
        });
        if (!playable) continue;
        char m[16];
        std::snprintf(m, sizeof m, " %08x", h);
        unbaked += m;
    }
    if (!unbaked.empty())
        throw std::runtime_error("swing anim: classes the configs or clip events name have no baked clip "
                                 "(anim/bake_classes.py):" + unbaked);
    std::string missing;
    size_t sets = 0, misses = 0;
    static const std::vector<uint32_t> kNone{0};
    for (const auto& [hash, b] : baked_.all()) {
        const ag::ClassDef& cls = data_->Class(hash);
        std::vector<const ag::ClipDef*> groups;  // the clip groups the class's root reaches
        for (const uint32_t off : ag::ReachableNodes(cls)) {
            if (cls.blob[off + 4] != 1) continue;  // node type: clip
            uint32_t key;
            std::memcpy(&key, cls.blob.data() + off + 0x2c, 4);
            const auto c = data_->clips.find(key);
            if (c == data_->clips.end() || c->second.kind != ag::ClipDef::Group) continue;
            if (std::find(groups.begin(), groups.end(), &c->second) == groups.end()) groups.push_back(&c->second);
        }
        std::sort(groups.begin(), groups.end(), [](const ag::ClipDef* l, const ag::ClipDef* r) { return l->id < r->id; });
        std::map<uint32_t, std::vector<uint32_t>> dims;  // tag key -> 0 (unset), kTagAny, the values entries name
        for (const ag::ClipDef* g : groups)
            for (const ag::GroupEntry& e : g->group)
                for (const auto& [k, v] : e.tags) {
                    auto& vs = dims.try_emplace(k, std::vector<uint32_t>{0, ag::kTagAny}).first->second;
                    if (std::find(vs.begin(), vs.end(), v) == vs.end()) vs.push_back(v);
                }
        // A key no entry names holding kAny (kDirection after a launch or a beam exit, in a class whose groups do not
        // name it): 0x28f7245 adds the set's wildcards to every entry's score, so the first all-wildcard entry wins
        // instead of the last.
        dims.try_emplace(kOtherTag, std::vector<uint32_t>{0, ag::kTagAny});
        std::set<std::vector<uint32_t>> picks;  // per group (in `groups` order): its clip, 0 when it resolves none
        std::vector<size_t> at(dims.size(), 0);
        for (bool more = true; more;) {
            ag::TagSet tags;
            size_t d = 0;
            for (const auto& [k, vs] : dims)
                if (const uint32_t v = vs[at[d++]]) ag::SetNativeTag(tags.bytes.data(), k, v);
            std::vector<const std::vector<uint32_t>*> choice;
            for (const ag::ClipDef* g : groups) {
                const int64_t e = ag::MatchGroupEntry(*g, tags);
                choice.push_back(e < 0 ? &kNone : &g->group[size_t(e)].variants);
            }
            std::vector<size_t> vi(groups.size(), 0);
            for (bool next = true; next;) {
                std::vector<uint32_t> p;
                for (size_t i = 0; i < groups.size(); ++i) p.push_back((*choice[i])[vi[i]]);
                picks.insert(std::move(p));
                next = false;
                for (size_t i = 0; i < vi.size() && !next; ++i) {
                    if (++vi[i] < choice[i]->size()) next = true;
                    else vi[i] = 0;
                }
            }
            more = false;
            d = 0;
            for (auto it = dims.begin(); it != dims.end() && !more; ++it, ++d) {
                if (++at[d] < it->second.size()) more = true;
                else at[d] = 0;
            }
        }
        for (const std::vector<uint32_t>& p : picks) {
            ++sets;
            const bool resolves = std::any_of(p.begin(), p.end(), [](uint32_t c) { return c != 0; });
            const bool found = !resolves || std::any_of(b.variants.begin(), b.variants.end(), [&](const BakedClips::Class::Variant& v) {
                for (size_t i = 0; i < groups.size(); ++i) {
                    if (!p[i]) continue;
                    auto q = std::find_if(v.picks.begin(), v.picks.end(),
                                          [&](const auto& g) { return g.first == groups[i]->id; });
                    if (q == v.picks.end() || q->second != p[i]) return false;
                }
                return true;
            });
            if (found) continue;
            ++misses;
            missing += "\n  " + b.clip + ":";
            for (size_t i = 0; i < groups.size(); ++i) {
                char k[24];
                std::snprintf(k, sizeof k, " %08x=%08x", groups[i]->id, p[i]);
                missing += k;
            }
        }
    }
    if (misses)
        throw std::runtime_error("swing anim: " + std::to_string(misses) + " of " + std::to_string(sets) +
                                 " resolvable clip pick sets have no baked variant (anim/bake_classes.py):" + missing);
    return {baked_.all().size(), sets};
}

ClipPlay GraphSwingAnim::play(const ag::Instance& in) const { return baked_.play(graph_, in); }

ClipPlay BakedClips::play(const ag::Graph& g, const ag::Instance& in) const {
    const Class& b = at(in.cls->hash());
    ClipPlay c{};
    c.dict = b.dict;
    corners(g, in, b, c);
    c.phase = b.phaseVar ? g.Var(b.phaseVar) : clipPhase(g, in);
    c.rate = b.phaseVar ? 0.0f : in.rate;
    c.blendIn = in.blendSecs, c.handle = in.handle, c.weight = 1.0f;
    return c;
}

std::vector<FirePlay> GraphSwingAnim::fire() const {
    std::vector<FirePlay> out;
    fireWhy_.clear();
    if (!fireOn_) return out;
    // The base the overlays are laid over, and how much of layer 0 it stands for. Layer 0 is a chain of crossfades (layer() has it so: each
    // instance's entry weight over the running sum), so an instance's share of the composed pose is its fraction times what the newer ones
    // leave. An overlay replaces the arm with the base it was baked over plus the fire animation, so it stands for as much of the arm as the
    // bases it was baked over (the aim hold and its entry from Stand_ToAimMode: the same stance) are of the mix; an idle or a jump pose
    // under a blend into the stance is not, and the overlay comes in as the stance does (no snap from the old pose). The base is the heaviest
    // of those (the newest on a tie): the one of a stance entry still showing when the hold has begun to blend in.
    const ag::Instance* heaviest = nullptr;
    float share = 0.0f;
    std::vector<std::pair<const ag::Instance*, float>> frac;
    {
        float sum = 0.0f;
        for (const ag::Instance* in : graph_.Layer(0)) {
            sum += in->flags & (ag::kBlendIn | ag::kBlendOut | ag::kWeightHeld) ? in->weight : 1.0f;
            if (!(in->flags & ag::kPushed) || !(in->weight > 0) || (in->flags & 0x80000000u)) continue;
            frac.emplace_back(in, (in->flags & (ag::kBlendIn | ag::kBlendOut | ag::kWeightHeld) ? in->weight : 1.0f) / std::max(sum, FLT_MIN));
        }
        float left = 1.0f, best = 0.0f;
        for (size_t k = frac.size(); k-- > 0;) {
            const float mine = frac[k].second * left;
            left *= 1.0f - frac[k].second;
            if (!fire_.isBase(frac[k].first->cls->hash())) continue;
            share += mine;
            if (mine > best) best = mine, heaviest = frac[k].first;
        }
    }
    std::unordered_map<uint32_t, FirePlay> live;
    for (int layer : {3, 4}) {
        // One overlay per hand: while a hand's old animation blends out under the next tap's, the newest (the last in the layer's
        // slots) is shown at its own weight, so the new strike is not hidden behind the old one's fade (the old one's end pose is the rest).
        const ag::Instance* newest = nullptr;
        for (const ag::Instance* in : graph_.Layer(layer))
            if (fire_.isFire(in->cls->hash())) newest = in;
        if (!newest) continue;
        const ag::Instance* in = newest;
        // A fire animation keeps the base its clip was picked over while that base is still in the mix.
        const ag::Instance* base = heaviest;
        if (auto kept = firePicks_.find(in->handle); kept != firePicks_.end())
            for (const auto& [l0, f] : frac)
                if (l0->cls->hash() == kept->second.base) base = l0;
        if (!base) {
            fireWhy_ = "no base:";
            for (const ag::Instance* l0 : graph_.Layer(0)) {
                char b[64];
                std::snprintf(b, sizeof b, " %08x/%x/%.2f", l0->cls->hash(), l0->flags, l0->weight);
                fireWhy_ += b;
            }
            continue;
        }
        auto kept = firePicks_.find(in->handle);
        FirePlay p;
        if (kept != firePicks_.end() && kept->second.base == base->cls->hash()) {
            p = kept->second;
        } else {
            const ClipPlay b = play(*base);
            if (!fire_.pick(graph_, *in, *base, b.variant, b.phase, p, fireWhy_)) continue;
        }
        p.phase = std::clamp(in->phase, 0.0f, 1.0f);
        p.weight = (in->flags & (ag::kBlendIn | ag::kBlendOut | ag::kWeightHeld) ? in->weight : 1.0f) * share;
        live[in->handle] = p;
        out.push_back(p);
    }
    firePicks_ = std::move(live);
    return out;
}

ClipPlay GraphSwingAnim::current() const {
    const std::vector<ag::Instance*>& list = graph_.Layer(0);
    // What MSM2 composed at the frame's advance: the instances frameStart clocked. A request made after it (in the
    // motion or the next state's OnEnter) is not shown until the next advance, also when its blend time is 0 and it
    // holds weight 1 already (web_wings_perch 336: Wall_Run_Out_2m requested from Wall_Run_Outro_Up). 0x28d2b60's
    // frozen clones (flag 0x80000000) fade out the clips their instance had: the instance is shown, its new clips
    // blending in (ClipPlay::variant).
    std::vector<const ag::Instance*> clocked;
    for (const ag::Instance* in : list)
        if (std::find(advanced_.begin(), advanced_.end(), in->handle) != advanced_.end()) clocked.push_back(in);
    if (clocked.empty()) throw std::runtime_error("swing anim: no layer-0 instance clocked by the last advance");
    auto shown = std::find_if(clocked.rbegin(), std::prev(clocked.rend()), [](const ag::Instance* i) {
        return i->weight > 0 && !(i->flags & 0x80000000u);
    });
    return play(**shown);
}

std::vector<ClipPlay> GraphSwingAnim::layer() const {
    std::vector<ClipPlay> out;
    float sum = 0.0f;
    for (const ag::Instance* in : graph_.Layer(0)) {
        if (in->flags & ag::kAdditive) throw std::runtime_error("swing anim: additive instance on layer 0");
        // Graph::Advance's entry weights (0x28d5050).
        const float w = in->flags & (ag::kBlendIn | ag::kBlendOut | ag::kWeightHeld) ? in->weight : 1.0f;
        sum += w;
        if (!(in->flags & ag::kPushed)) continue;
        ClipPlay c = play(*in);
        c.weight = w / std::max(sum, FLT_MIN);
        out.push_back(std::move(c));
    }
    // Every instance requested after the last advance (a state's motion ran it, then the next state's OnEnter
    // requested its class, e.g. Wall_Run_Intro_R from Run; Insert's UpdateBlends drops the instances an earlier
    // request of the same frame blended out in 0 s): MSM2 composed this frame at the advance, from instances that are
    // gone now. The pose stays the last one shown until the next advance clocks the new ones. Insert's own first
    // clock (0x28cff60, no command buffer) counts in `updates` but pushes nothing, so the advance's handles decide.
    const auto& list = graph_.Layer(0);
    if (out.empty() && std::none_of(list.begin(), list.end(), [&](const ag::Instance* in) {
            return std::find(advanced_.begin(), advanced_.end(), in->handle) != advanced_.end();
        }))
        return out;
    if (out.empty()) {
        std::string what = "swing anim: no layer-0 instance pushed a pose (layer 0:";
        char buf[64];
        for (const ag::Instance* in : graph_.Layer(0)) {
            snprintf(buf, sizeof buf, " %08x flags %08x updates %u", in->cls->hash(), in->flags, in->updates);
            what += buf;
        }
        throw std::runtime_error(what + ")");
    }
    return out;
}

// ---- fire_overlay.h

// The clips 0x28dbef0 resolved the instance's group nodes to (node +0x2c the group key, clipOf its clip): only the nodes the
// instance's last clock reached count, a plain clip node (its +0x2c is its own clip) is in every variant.
int ClipPickMisses(const std::vector<std::pair<uint32_t, uint32_t>>& picks, const ag::Instance& in) {
    int misses = 0;
    for (size_t w = 0; w < in.clipOf.size(); ++w) {
        const ag::ClipDef* c = in.clipOf[w];
        if (!c || !in.Reached(w)) continue;
        uint32_t node;
        std::memcpy(&node, in.blob.data() + w * 4 + 0x2c, 4);
        if (node == c->id) continue;
        auto p = std::find_if(picks.begin(), picks.end(), [&](const auto& g) { return g.first == node; });
        if (p == picks.end() || p->second != c->id) ++misses;
    }
    return misses;
}

namespace {


size_t nearest(const std::vector<float>& grid, float v) {
    size_t best = 0;
    for (size_t i = 1; i < grid.size(); ++i)
        if (std::fabs(grid[i] - v) < std::fabs(grid[best] - v)) best = i;
    return best;
}

std::string hex8(uint32_t v) {
    char b[12];
    std::snprintf(b, sizeof b, "%08x", v);
    return b;
}

}  // namespace

void FireClips::load() const {
    if (loaded_) return;
    std::ifstream f(path_);
    if (!f) throw std::runtime_error("cannot read " + path_ + " (anim/bake_fire.py)");
    auto hex = [](const std::string& v) { return uint32_t(std::stoul(v, nullptr, 16)); };
    auto floats = [](const std::string& v) {
        std::vector<float> out;
        if (v == "-") return out;
        std::istringstream s(v);
        for (std::string x; std::getline(s, x, ',');) out.push_back(std::stof(x));
        return out;
    };
    auto split = [](const std::string& v, char sep) {
        std::vector<std::string> out;
        std::istringstream s(v);
        for (std::string x; std::getline(s, x, sep);) out.push_back(x);
        return out;
    };
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream s(line);
        std::string hand, base, tag, dict, frames, ahVar, ahs, avVar, avs, starts, fireVariants, baseVariants, pairs;
        s >> hand >> base >> tag >> dict >> frames >> ahVar >> ahs >> avVar >> avs >> starts >> fireVariants >> baseVariants >> pairs;
        if (pairs.empty()) throw std::runtime_error(path_ + ": short row, rerun anim/bake_fire.py");
        Row r;
        r.hand = hex(hand), r.base = hex(base), r.baseTag = tag.at(0), r.dict = dict;
        r.ahVar = hex(ahVar), r.avVar = hex(avVar);
        r.ahs = floats(ahs), r.avs = floats(avs), r.starts = floats(starts);
        for (const std::string& v : split(fireVariants, ';')) {
            const size_t colon = v.find(':');
            Variant var{hex(v.substr(0, colon)), {}};
            for (const std::string& pick : split(v.substr(colon + 1), ','))
                var.picks.emplace_back(hex(pick.substr(0, pick.find('='))), hex(pick.substr(pick.find('=') + 1)));
            r.fireVariants.push_back(std::move(var));
        }
        for (const std::string& p : split(pairs, ','))
            r.pairs.emplace(hex(p.substr(0, p.find('/'))), hex(p.substr(p.find('/') + 1)));
        rows_.push_back(std::move(r));
    }
    loaded_ = true;
}

std::vector<std::string> FireClips::dicts() const {
    load();
    std::set<std::string> out;
    for (const Row& r : rows_) out.insert(r.dict);
    return {out.begin(), out.end()};
}

bool FireClips::isBase(uint32_t cls) const {
    load();
    return std::any_of(rows_.begin(), rows_.end(), [&](const Row& r) { return r.base == cls; });
}

bool FireClips::isFire(uint32_t cls) const {
    load();
    return std::any_of(rows_.begin(), rows_.end(), [&](const Row& r) { return r.hand == cls; });
}

bool FireClips::pick(const ag::Graph& g, const ag::Instance& fire, const ag::Instance& base, uint32_t baseVariant, float basePhase,
                     FirePlay& out, std::string& why) const {
    load();
    const Row* row = nullptr;
    for (const Row& r : rows_)
        if (r.hand == fire.cls->hash() && r.base == base.cls->hash()) row = &r;
    if (!row) {
        why = "no overlay over base class " + hex8(base.cls->hash());
        return false;
    }
    // The fire instance's clip variant: the one whose picks its reached clip nodes resolved to.
    const Variant* variant = nullptr;
    int best = 1 << 30;
    for (const Variant& v : row->fireVariants) {
        const int m = ClipPickMisses(v.picks, fire);
        if (m < best) best = m, variant = &v;
    }
    if (!variant || best > 0) {
        why = "no fire variant for its clips";
        return false;
    }
    const uint32_t bv = baseVariant;
    if (!row->pairs.count({variant->suffix, bv})) {
        why = "no overlay for fire variant " + hex8(variant->suffix) + " over base variant " + hex8(bv);
        return false;
    }
    const float ah = std::bit_cast<float>(g.BoundBits(fire, row->ahVar));
    size_t y = 0;
    std::string av = "0";
    if (row->avVar) {
        const std::optional<uint32_t> bits = g.InstanceParam(base, row->avVar);
        if (!bits) {
            why = "the base does not bind Aim_Vertical";
            return false;
        }
        y = nearest(row->avs, std::bit_cast<float>(*bits));
        av = bp(row->avs[y]);
    }
    // The base's start phase: the nearest baked one (the loop of the aim hold wraps; its entry does not).
    const bool cyclic = row->starts.size() > 1 && row->starts.back() < 1.0f;
    size_t s = 0;
    float bestDist = 1e9f;
    for (size_t i = 0; i < row->starts.size(); ++i) {
        float d = std::fabs(row->starts[i] - basePhase);
        if (cyclic) d = std::min(d, 1.0f - d);
        if (d < bestDist) bestDist = d, s = i;
    }
    out.handle = fire.handle;
    out.hand = fire.cls->hash() == kFireRight ? 'R' : 'L';
    out.dict = row->dict;
    out.clip = std::string("f") + char(std::tolower(out.hand)) + "_" + row->baseTag + "_" + hex8(variant->suffix) + "_" +
               (bv ? hex8(bv) : "0") + "_x" + bp(row->ahs[nearest(row->ahs, ah)]) + "_l" + av + "_b" + std::to_string(s);
    out.filter = out.hand == 'R' ? kArmOnlyRight : kArmOnlyLeft;
    out.base = base.cls->hash();
    return true;
}

}  // namespace msm2host

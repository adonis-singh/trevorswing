#include "cineweb.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

#include "msm2/animgraph.h"
#include "msm2/pose.h"
#include "msm2/prop_align.h"

namespace msm2host {

namespace as = msm2::assets;
namespace ag = msm2::animgraph;
namespace pa = msm2::propalign;
namespace pose = msm2::pose;

namespace {

constexpr uint32_t kAnimSpawnActorEvent = 0xe2ee0df5, kAnimPropActionEvent = 0x99442740;
constexpr const char* kPropWebActor = "equipment/projectile/proj_web_cine/prop_web_1.actor";  // OURS: the prop webs' strand (header)
constexpr const char* kCineWebActors = "proj_web_cine/prop_web_";
// The strand is not drawn while it is shorter than this, or while its first joint is scaled below kMinStrandScale: the clips fold the strand into the hand
// before it is shot and scale its joints to 0 once it is gone, which leaves MSM2's skinned strand nothing to show. OURS.
constexpr float kMinStrandLength = 0.01f, kMinStrandScale = 1e-3f;

const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

template <class T> T At(std::span<const uint8_t> s, size_t off) {
    if (off + sizeof(T) > s.size()) throw std::runtime_error("cine web: animset section too short");
    T v;
    std::memcpy(&v, s.data() + off, sizeof v);
    return v;
}

bool Flag(const as::ConfigNode& obj, const char* name, bool otherwise) {
    const as::ConfigNode* f = obj.find(name);
    return f && f->kind == as::ConfigNode::Kind::Number ? f->number != 0.0 : otherwise;
}

}  // namespace

uint32_t AnimsetClassClip(std::span<const uint8_t> animset, uint32_t cls) {
    const as::Dat1 dat(animset);
    const auto built = dat.Section(0x66CA6C6F), lookup = dat.Section(0xA40B51D2), data = dat.Section(0x73CEE17F), clips = dat.Section(0xB79CF1D7);
    std::vector<uint32_t> keys;
    for (size_t o = 0; o + 24 <= clips.size(); o += 24)
        if (At<uint32_t>(clips, o + 4) != 1) keys.push_back(At<uint32_t>(clips, o));
    for (size_t i = 0; (i + 1) * 80 <= built.size() && (i + 1) * 16 <= lookup.size(); ++i) {
        if (At<uint32_t>(built, i * 80) != cls) continue;
        const uint32_t size = At<uint32_t>(built, i * 80 + 12), at = At<uint32_t>(lookup, i * 16);
        if (size == 0 || uint64_t(at) + size > data.size()) return 0;
        uint32_t found = 0;
        for (uint32_t o = 0; o + 4 <= size; o += 4) {
            const uint32_t w = At<uint32_t>(data, at + o);
            if (std::find(keys.begin(), keys.end(), w) == keys.end() || w == found) continue;
            if (found != 0) return 0;
            found = w;
        }
        return found;
    }
    return 0;
}

uint64_t AnimsetClipAsset(std::span<const uint8_t> animset, uint32_t key) {
    const auto clips = as::Dat1(animset).Section(0xB79CF1D7);
    for (size_t o = 0; o + 24 <= clips.size(); o += 24)
        if (At<uint32_t>(clips, o) == key && At<uint32_t>(clips, o + 4) != 1) return At<uint64_t>(clips, o + 12);
    return 0;
}

namespace {

Mat4 ToMat4(const pose::Matrix& m) {
    Mat4 out;
    std::memcpy(&out, &m, sizeof out);
    return out;
}

// One prop actor of the install: its skeleton, its animsets' clips, its SyncedAnimPropAlign and the strand's joints.
struct Prop {
    as::Model model;
    pose::Rig rig;
    std::vector<std::string> animsetPaths;
    std::vector<std::vector<uint8_t>> animsets;
    ag::Clips clips;
    std::unordered_map<uint32_t, size_t> indexOf;  // joint hash -> joint
    bool align = false;
    uint32_t start = 0, end = 0;  // the Prius' AutoWeightJointStart / End
    bool positionOnly = false;    // DoPositionalAdjustmentOnly
    int guest = 1;                // InitAnimFilter kSyncedAnimParticipant: kSyncedAnimParticipantGuest2 is 2, anything else 1 (0x36a5560)
    std::vector<pa::JointEntry> entries;
    std::vector<size_t> strand;  // joints from the hand to the guest
    std::vector<size_t> meshes;  // the strand's meshes
    float radius = 0.0f;
    std::unordered_map<uint32_t, uint32_t> clipOf;  // driver class -> clip key, 0 not hosted

    Prop(const as::Archives& archives, const std::string& actor, const std::string& modelPath)
        : model(as::LoadModel(archives, modelPath)),
          rig(archives.Extract(modelPath), as::AssetId(modelPath)),
          animsetPaths(as::ActorAnimsets(archives, actor)),
          clips(archives, animsetPaths, rig) {
        for (const std::string& p : animsetPaths) animsets.push_back(archives.Extract(p));
        for (size_t i = 0; i < model.joints.size(); ++i) indexOf.emplace(model.joints[i].hash, i);
        readAlign(archives, actor);
        readFilter(archives, actor);
        measure();
    }

    // vf7 0x3265160: the Prius' JointData in order; a joint the model lacks is left out, ApplyToChildren adds the joint's descendants (0x2afc9b0: the
    // records after it) with its weight, a joint named again gets the later weight (0x3265d90). MaxNumJoints defaults to -1, the model's joint count.
    void readAlign(const as::Archives& archives, const std::string& actor) {
        as::ConfigNode prius;
        try {
            prius = as::ActorComponent(archives, actor, "SyncedAnimPropAlign");
        } catch (const std::exception&) {
            return;  // a prop without the component plays its clip as it is
        }
        const auto text = [&](const char* name) {
            const as::ConfigNode* f = prius.find(name);
            return f && f->kind == as::ConfigNode::Kind::String && !f->text.empty() ? as::NameHash(f->text) : 0u;
        };
        start = text("AutoWeightJointStart");
        end = text("AutoWeightJointEnd");
        positionOnly = Flag(prius, "DoPositionalAdjustmentOnly", false);
        if (const as::ConfigNode* cap = prius.find("MaxNumJoints"); cap && cap->number >= 0.0) throw std::runtime_error("cine web: a MaxNumJoints limit is not hosted");
        std::unordered_map<uint32_t, size_t> entryOf;
        const auto add = [&](size_t jointIndex, float weight) {
            const uint32_t hash = model.joints[jointIndex].hash;
            if (const auto it = entryOf.find(hash); it != entryOf.end()) return void(entries[it->second].weight = weight);
            pa::JointEntry e{};
            e.joint = hash;
            e.weight = weight;
            e.pose = e.delta = kIdentity;
            e.applied = {-100000.0f, -100000.0f, -100000.0f};  // 0x3265d90: 0xc9800000 x 3
            entryOf.emplace(hash, entries.size());
            entries.push_back(e);
        };
        if (const as::ConfigNode* list = prius.find("JointData"); list && list->kind == as::ConfigNode::Kind::Array) {
            for (const as::ConfigNode& j : list->items) {
                const as::ConfigNode* name = j.find("JointName");
                if (!name || name->kind != as::ConfigNode::Kind::String) continue;
                const auto it = indexOf.find(as::NameHash(name->text));
                if (it == indexOf.end()) continue;
                const as::ConfigNode* w = j.find("Weight");
                const float weight = w && w->kind == as::ConfigNode::Kind::Number ? w->f32() : -1.0f;  // JointAlignEntry's default 0xbf800000 (0x37e39d0)
                add(it->second, weight);
                if (Flag(j, "ApplyToChildren", false))
                    for (size_t d = 1; d <= model.joints[it->second].descendants && it->second + d < model.joints.size(); ++d) add(it->second + d, weight);
            }
        }
        align = true;
    }

    void readFilter(const as::Archives& archives, const std::string& actor) {
        try {
            const as::ConfigNode filter = as::ActorComponent(archives, actor, "InitAnimFilter");
            const as::ConfigNode* list = filter.find("FilterList");
            if (!list || list->kind != as::ConfigNode::Kind::Array) return;
            for (const as::ConfigNode& f : list->items) {
                const as::ConfigNode* group = f.find("FilterGroup");
                const as::ConfigNode* id = f.find("FilterId");
                if (group && id && group->text == "kSyncedAnimParticipant" && id->text == "kSyncedAnimParticipantGuest2") guest = 2;
            }
        } catch (const std::exception&) {
        }
    }

    // The strand: the joints beside AutoWeightJointStart under its parent, by their bind position along the start-to-end axis from the start on (the
    // model has them as web_1 .. web_48 side by side under web_master). Its meshes: those of the material of the mesh that keeps closest to that axis
    // (the core tube; the ribbons round it share its material, the end cones have their own). radius: those meshes' farthest vertex from the axis.
    void measure() {
        const auto s = indexOf.find(start), e = indexOf.find(end);
        if (s == indexOf.end() || e == indexOf.end()) return;
        pose::Commands cmds(0x400, 0x8, 0x20);
        cmds.Empty(0, 0);
        cmds.Finish();
        pose::Matrix identity{};
        for (int i = 0; i < 4; ++i) identity.m[i][i] = 1.0f;
        const pose::Pose bind = pose::Run(cmds, rig, identity);
        const auto at = [&](size_t i) { return Vec3{bind.model[i].m[3][0], bind.model[i].m[3][1], bind.model[i].m[3][2]}; };
        const Vec3 a = at(s->second), b = at(e->second);
        const Vec3 d{b.x - a.x, b.y - a.y, b.z - a.z};
        const float length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (!(length > 0.0f)) return;
        const Vec3 axis{d.x / length, d.y / length, d.z / length};
        const auto along = [&](const Vec3& p) { return (p.x - a.x) * axis.x + (p.y - a.y) * axis.y + (p.z - a.z) * axis.z; };
        std::vector<std::pair<float, size_t>> order;
        for (size_t i = 0; i < model.joints.size(); ++i)
            if (model.joints[i].parent == model.joints[s->second].parent && along(at(i)) >= 0.0f) order.emplace_back(along(at(i)), i);
        std::sort(order.begin(), order.end());
        for (const auto& [t, i] : order) strand.push_back(i);
        std::vector<float> reach(model.meshes.size(), 0.0f);
        for (size_t m = 0; m < model.meshes.size(); ++m) {
            const as::ModelMesh& mesh = model.meshes[m];
            for (size_t o = 0; o + 16 <= mesh.verts.size(); o += 16) {
                int16_t q[3];
                std::memcpy(q, mesh.verts.data() + o, sizeof q);
                const Vec3 p{float(q[0]) * mesh.positionScale, float(q[1]) * mesh.positionScale, float(q[2]) * mesh.positionScale};
                const float t = along(p);
                const Vec3 off{p.x - a.x - axis.x * t, p.y - a.y - axis.y * t, p.z - a.z - axis.z * t};
                reach[m] = std::max(reach[m], std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z));
            }
        }
        if (reach.empty()) return;
        const size_t core = size_t(std::min_element(reach.begin(), reach.end()) - reach.begin());
        for (size_t m = 0; m < model.meshes.size(); ++m) {
            if (model.meshes[m].material != model.meshes[core].material) continue;
            meshes.push_back(m);
            radius = std::max(radius, reach[m]);
        }
    }

    uint32_t clipOfClass(uint32_t cls) {
        if (const auto it = clipOf.find(cls); it != clipOf.end()) return it->second;
        uint32_t key = 0;
        for (size_t i = 0; i < animsets.size() && key == 0; ++i) {
            if ((key = AnimsetClassClip(animsets[i], cls)) == 0) continue;
            // the key's clip record in that animset's lookup (24 bytes: key, kind, -1, u64 asset id, 0)
            const as::Dat1 dat(animsets[i]);
            const auto lookup = dat.Section(0xB79CF1D7);
            ag::ClipDef def{};
            def.kind = ag::ClipDef::Clip;
            def.id = def.key = key;
            def.animset = uint32_t(i);
            for (size_t o = 0; o + 24 <= lookup.size() && def.asset == 0; o += 24)
                if (At<uint32_t>(lookup, o) == key && At<uint32_t>(lookup, o + 4) != 1) def.asset = At<uint64_t>(lookup, o + 12);
            if (def.asset == 0) key = 0;
            else defs.emplace(key, def);
        }
        return clipOf.emplace(cls, key).first->second;
    }
    // OURS (header, prop webs): a clip by its asset, outside the animset's classes. The key is made of the asset id.
    uint32_t explicitClip(uint64_t asset) {
        const uint32_t key = uint32_t(asset ^ (asset >> 32)) | 0x80000000u;
        if (!defs.count(key)) {
            ag::ClipDef def{};
            def.kind = ag::ClipDef::Clip;
            def.id = def.key = key;
            def.animset = 0;
            def.asset = asset;
            defs.emplace(key, def);
        }
        return key;
    }
    // The first time (30 Hz samples) a clip's strand is stretched to more than 0.15 m between its two end joints (model space); -1 when it never is.
    float shownFrom(uint64_t asset) {
        const ag::ClipDef& def = defs.at(explicitClip(asset));
        const pose::Clip& clip = clips.Get(def, true);
        pose::Matrix identity{};
        for (int i = 0; i < 4; ++i) identity.m[i][i] = 1.0f;
        for (float t = 0.0f; t <= clip.clip.duration; t += 0.1f) {
            pose::Commands cmds(0x2000, 0x32, 0x20);
            cmds.ClipModified(clip, clips.Modifier(def), t, t, t, 0, 0);
            cmds.Finish();
            const pose::Pose p = pose::Run(cmds, rig, identity);
            const auto& a = p.model.at(strand.front()).m[3];
            const auto& b = p.model.at(strand.back()).m[3];
            const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
            if (dx * dx + dy * dy + dz * dz > 0.15f * 0.15f) return t;
        }
        return -1.0f;
    }
    std::unordered_map<uint32_t, ag::ClipDef> defs;  // by clip key
};

}  // namespace

std::vector<CineWebSpawn> CineWebSpawnsOf(std::span<const uint8_t> clipAsset) {
    const as::Dat1 dat(clipAsset);
    const float duration = as::ClipDuration(dat);
    std::vector<CineWebSpawn> out;
    for (const as::AnimEvent& a : as::ClipEvents(dat)) {
        if (a.type != kAnimSpawnActorEvent || a.payload.kind != as::ConfigNode::Kind::Object) continue;
        const as::ConfigNode* actor = a.payload.find("Actor");
        if (!actor || actor->kind != as::ConfigNode::Kind::String || actor->text.find(kCineWebActors) == std::string::npos) continue;
        CineWebSpawn s;
        s.time = float(a.time) / 65535.0f * duration;
        s.actor = actor->text;
        if (const as::ConfigNode* d = a.payload.find("DriverName"); d && d->kind == as::ConfigNode::Kind::String && !d->text.empty()) s.driver = as::NameHash(d->text);
        // AnimSpawnActorEvent's defaults (0x20ff7d0): MatchParentTiming 1, the other flags 0.
        const as::ConfigNode* locator = a.payload.find("LocatorOrJoint");
        s.hosted = Flag(a.payload, "MatchParentTiming", true) && !(locator && locator->kind == as::ConfigNode::Kind::String && !locator->text.empty());
        out.push_back(std::move(s));
    }
    std::stable_sort(out.begin(), out.end(), [](const CineWebSpawn& a, const CineWebSpawn& b) { return a.time < b.time; });
    return out;
}

std::vector<PropWebEvent> PropWebEventsOf(std::span<const uint8_t> clipAsset) {
    const as::Dat1 dat(clipAsset);
    const float duration = as::ClipDuration(dat);
    std::vector<PropWebEvent> out;
    for (const as::AnimEvent& a : as::ClipEvents(dat)) {
        if (a.type != kAnimPropActionEvent || a.payload.kind != as::ConfigNode::Kind::Object) continue;
        const as::ConfigNode* action = a.payload.find("ActionType");
        const as::ConfigNode* name = a.payload.find("PropName");
        // ActionType (enum e76a4768): kAttachLocator is 15; the payload has the name or the number.
        const bool attach = action && (action->kind == as::ConfigNode::Kind::Number ? action->number == 15.0 : action->text == "kAttachLocator");
        if (!attach || !name || name->kind != as::ConfigNode::Kind::String || name->text.rfind("Prop_WebLine", 0) != 0) continue;
        out.push_back({float(a.time) / 65535.0f * duration, name->text});
    }
    std::stable_sort(out.begin(), out.end(), [](const PropWebEvent& a, const PropWebEvent& b) { return a.time < b.time; });
    return out;
}

struct HostCineWebs::Impl {
    // A spawned prop: MSM2's AnimSpawnActorManager entry (0x78 bytes) and the prop's align component.
    struct Live {
        Prop* prop;
        uint32_t driver, clip, heroClass;
        float phase;
        bool atTime = false;  // a prop web's clip: played at the hero clip's time
        float time = 0.0f;
        int grace = 2;  // entry +0x70 (0x3bb5c0)
        pa::Align align{};
        std::vector<pa::JointEntry> entries;
    };
    const as::Archives* archives;
    std::map<std::string, std::unique_ptr<Prop>> props;  // null: the actor could not be read
    std::map<uint64_t, std::vector<CineWebSpawn>> spawnCache;
    std::function<std::string(uint64_t)> pathOf;
    std::vector<CineWebSpawn> spawns;
    std::vector<bool> fired;
    float last = 0.0f, dt = 0.0f;
    std::vector<Live> lives;
    std::vector<CineWebStrand> strands;
    uint32_t skipped = 0;

    Prop* propOf(const std::string& actor) {
        auto it = props.find(actor);
        if (it == props.end()) {
            std::unique_ptr<Prop> p;
            try {
                p = std::make_unique<Prop>(*archives, actor, as::ActorModel(*archives, actor));
            } catch (const std::exception& e) {
                std::fprintf(stderr, "cine web: %s: %s\n", actor.c_str(), e.what());
            }
            it = props.emplace(actor, std::move(p)).first;
        }
        return it->second.get();
    }

    void placeOne(Live& l, const Mat4& hero, const CineWebGuestFn& guest, const pose::Matrix& identity);
    std::vector<CineWebSpawn> propWebs(uint64_t id, const std::vector<uint8_t>& bytes);

    void spawn(const CineWebSpawn& s, uint32_t heroClass, float phase) {
        Prop* prop = s.hosted ? propOf(s.actor) : nullptr;
        const uint32_t driver = s.driver != 0 ? s.driver : heroClass;  // 0x3bc820: the event's driver, else the hero's
        uint32_t clip = 0;
        try {
            if (s.clipAsset != 0) clip = prop && !prop->strand.empty() && !prop->meshes.empty() ? prop->explicitClip(s.clipAsset) : 0;
            else clip = prop && !prop->strand.empty() && !prop->meshes.empty() ? prop->clipOfClass(driver) : 0;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "cine web: driver %08x of %s: %s\n", driver, s.actor.c_str(), e.what());
        }
        if (clip == 0) return void(++skipped);
        Live l{prop, driver, clip, heroClass, phase, s.clipAsset != 0, s.time, 2, {}, prop->entries};
        pa::Init(l.align);
        lives.push_back(std::move(l));
    }
};

HostCineWebs::HostCineWebs(const as::Archives& archives) : m_(std::make_unique<Impl>()) { m_->archives = &archives; }
HostCineWebs::~HostCineWebs() = default;

void HostCineWebs::reset() {
    m_->lives.clear();
    m_->strands.clear();
    m_->spawns.clear();
    m_->fired.clear();
    m_->last = 0.0f;
}

std::vector<CineWebSpawn> HostCineWebs::spawnsOf(const std::vector<uint64_t>& assets) {
    std::vector<CineWebSpawn> out;
    for (const uint64_t id : assets) {
        auto it = m_->spawnCache.find(id);
        if (it == m_->spawnCache.end()) {
            std::vector<CineWebSpawn> spawns;
            try {
                const std::vector<uint8_t> bytes = m_->archives->Extract(id);
                spawns = CineWebSpawnsOf(bytes);
                for (CineWebSpawn& p : m_->propWebs(id, bytes)) spawns.push_back(std::move(p));
            } catch (const std::exception& e) {
                std::fprintf(stderr, "cine web: clip %016llx: %s\n", (unsigned long long)id, e.what());
            }
            it = m_->spawnCache.emplace(id, std::move(spawns)).first;
        }
        out.insert(out.end(), it->second.begin(), it->second.end());
    }
    std::stable_sort(out.begin(), out.end(), [](const CineWebSpawn& a, const CineWebSpawn& b) { return a.time < b.time; });
    return out;
}

void HostCineWebs::setPathOf(std::function<std::string(uint64_t)> pathOf) { m_->pathOf = std::move(pathOf); }

// OURS (header, prop webs): each AnimPropActionEvent of the hero clip takes, of the sibling clips `<stem>_web1 / _web2 / _webl / _webr` (the hero clip's file name without
// `_spiderman`) that exist in the install, the one not taken yet whose strand is shown from the time nearest the event's.
std::vector<CineWebSpawn> HostCineWebs::Impl::propWebs(uint64_t id, const std::vector<uint8_t>& bytes) {
    std::vector<CineWebSpawn> out;
    const std::vector<PropWebEvent> events = PropWebEventsOf(bytes);
    if (events.empty() || !pathOf) return out;
    const std::string path = pathOf(id);
    const size_t slash = path.find_last_of("/\\"), dot = path.rfind('.');
    if (path.empty() || slash == std::string::npos || dot == std::string::npos || dot < slash) return out;
    std::string stem = path.substr(slash + 1, dot - slash - 1);
    if (const size_t at = stem.rfind("_spiderman"); at != std::string::npos && at + 10 == stem.size()) stem.erase(at);
    Prop* prop = propOf(kPropWebActor);
    if (!prop || prop->strand.empty() || prop->meshes.empty()) return out;
    struct Candidate {
        uint64_t asset;
        float from;
        bool taken = false;
    };
    std::vector<Candidate> candidates;
    for (const char* suffix : {"_web1", "_web2", "_webl", "_webr"}) {
        const uint64_t asset = as::AssetId(path.substr(0, slash + 1) + stem + suffix + ".animclip");
        if (!archives->Has(asset)) continue;  // the move has no such clip
        try {
            if (const float from = prop->shownFrom(asset); from >= 0.0f) candidates.push_back({asset, from});
        } catch (const std::exception& e) {
            std::fprintf(stderr, "cine web: prop web clip %016llx: %s\n", (unsigned long long)asset, e.what());
        }
    }
    for (const PropWebEvent& e : events) {
        Candidate* best = nullptr;
        for (Candidate& c : candidates)
            if (!c.taken && (!best || std::fabs(c.from - e.time) < std::fabs(best->from - e.time))) best = &c;
        CineWebSpawn s;
        s.time = e.time;
        s.actor = kPropWebActor;
        if (!best) {
            s.hosted = false;
            out.push_back(std::move(s));
            continue;
        }
        best->taken = true;
        s.clipAsset = best->asset;
        out.push_back(std::move(s));
    }
    return out;
}

void HostCineWebs::setSpawns(std::vector<CineWebSpawn> spawns) {
    m_->spawns = std::move(spawns);
    m_->fired.assign(m_->spawns.size(), false);
    m_->last = 0.0f;
}

void HostCineWebs::frame(bool playing, uint32_t heroClass, float clipTime, float phase, float dt) {
    Impl& m = *m_;
    m.dt = dt;
    if (!playing) {  // the hero's state changed: InterruptedBehavior, destroyed at once (0x3bd960 -> 0x3bc380 -> 0x3bbd20)
        m.lives.clear();
        m.fired.assign(m.spawns.size(), false);
        m.last = 0.0f;
        return;
    }
    if (clipTime < m.last) m.fired.assign(m.spawns.size(), false);  // the clip restarted
    m.last = clipTime;
    // 0x3bd960: the prop's driver takes the hero driver's phase while that driver plays; once it does not, the entry lives two more frames.
    std::erase_if(m.lives, [&](Impl::Live& l) {
        if (l.heroClass == heroClass && phase < 1.0f) return l.phase = phase, l.time = clipTime, false;
        return l.grace-- <= 0;
    });
    for (size_t i = 0; i < m.spawns.size(); ++i) {
        if (m.fired[i] || clipTime < m.spawns[i].time) continue;
        m.fired[i] = true;
        const size_t before = m.lives.size();
        m.spawn(m.spawns[i], heroClass, phase);
        if (m.lives.size() > before) m.lives.back().time = clipTime;
    }
}

const std::vector<CineWebStrand>& HostCineWebs::place(const Mat4& hero, const CineWebGuestFn& guest) {
    Impl& m = *m_;
    m.strands.clear();
    pose::Matrix identity{};
    for (int i = 0; i < 4; ++i) identity.m[i][i] = 1.0f;
    // A prop whose clip cannot be posed is dropped and counted: the finisher goes on without that strand.
    std::erase_if(m.lives, [&](Impl::Live& l) {
        try {
            m.placeOne(l, hero, guest, identity);
            return false;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "cine web: driver %08x: %s\n", l.driver, e.what());
            ++m.skipped;
            return true;
        }
    });
    return m.strands;
}

void HostCineWebs::Impl::placeOne(Live& l, const Mat4& hero, const CineWebGuestFn& guest, const pose::Matrix& identity) {
    Prop& p = *l.prop;
    const ag::ClipDef& def = p.defs.at(l.clip);
    const pose::Clip& clip = p.clips.Get(def, true);
    const float t = l.atTime ? std::min(l.time, clip.clip.duration) : l.phase * clip.clip.duration;
    pose::Commands cmds(0x2000, 0x32, 0x20);
    cmds.ClipModified(clip, p.clips.Modifier(def), t, t, t, 0, 0);
    cmds.Finish();
    const pose::Pose sampled = pose::Run(cmds, p.rig, identity);
    std::vector<Mat4> joints(sampled.model.size());
    for (size_t i = 0; i < joints.size(); ++i) joints[i] = ToMat4(sampled.model[i]);
    // The align batch 0x32656a0: vf11's blend, the job's deltas on the pose as sampled, then each delta into the pose (0x2b12ce0) and the joint's new
    // position kept (entry +0x88).
    CineWebGuest g;
    if (p.align && pa::BlendStep(l.align, dt) && guest(p.guest, &g)) {
        l.align.target = g.target;
        l.align.flags = uint8_t((l.align.flags & 7) | (p.positionOnly ? pa::kPositionOnly : 0) | (g.fromGuest ? pa::kFromGuest : 0));
        const pa::JointFn joint = [&](uint32_t hash) -> const Mat4* {
            const auto it = p.indexOf.find(hash);
            return it == p.indexOf.end() || it->second >= joints.size() ? nullptr : &joints[it->second];
        };
        pa::Process(l.align, p.start, p.end, hero, g.guest, l.entries, joint);
        for (pa::JointEntry& e : l.entries) {
            Mat4& j = joints[p.indexOf.at(e.joint)];
            j = pa::Apply(j, e.delta);
            e.applied = {j.r[3].x, j.r[3].y, j.r[3].z};
        }
    }
    const Vec3 scale = pa::RowLengths(ToMat4(sampled.model.at(p.strand.front())));
    if (std::max({scale.x, scale.y, scale.z}) < kMinStrandScale) return;
    CineWebStrand s;
    s.model = &p.model;
    s.meshes = &p.meshes;
    s.frame = hero;
    s.radius = p.radius;
    s.driver = l.driver;
    float length = 0.0f;
    for (const size_t i : p.strand) {
        const Mat4 world = msm2::Mul(joints.at(i), hero);
        const Vec3 at{world.r[3].x, world.r[3].y, world.r[3].z};
        if (!s.points.empty()) length += std::sqrt((at.x - s.points.back().x) * (at.x - s.points.back().x) + (at.y - s.points.back().y) * (at.y - s.points.back().y) + (at.z - s.points.back().z) * (at.z - s.points.back().z));
        s.points.push_back(at);
    }
    if (length < kMinStrandLength) return;
    s.joints = std::move(joints);
    strands.push_back(std::move(s));
}

const std::vector<CineWebStrand>& HostCineWebs::strands() const { return m_->strands; }
size_t HostCineWebs::live() const { return m_->lives.size(); }
uint32_t HostCineWebs::skipped() const { return m_->skipped; }

}  // namespace msm2host

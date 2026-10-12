#include "webblanket.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include "cineweb.h"
#include "msm2/animgraph.h"

namespace msm2host {

namespace as = msm2::assets;

namespace {

constexpr uint32_t kWebBlanketActivateEvent = 0xa1b36bc4;
// 0x16cd110's actor for Coverage 0.
constexpr const char* kBlanketActor = "visualeffect/characters/enemy/enm_webblanket_attachedtowall_rigged/enm_webblanket_attachedtowall_rigged.actor";
// The material's slot of the shape texture (webblanket_fullshape_02.texture: the net is its green channel), by the slot's name hash.
constexpr uint32_t kShapeSlot = 0xabdad780;
constexpr uint32_t kBc1 = 71;  // DXGI_FORMAT_BC1_UNORM
constexpr uint32_t kMaskSize = 512;
constexpr int kGrid = 6;  // the model's joints r1_c1 .. r6_c6
// OURS (header, the drape): how far from a hint joint the blanket lies over the body, and where it is back on the floor.
constexpr float kBodyPlateau = 0.35f, kBodyReach = 0.7f;

// WebBlanketPrius, with the defaults of its init 0x1c6ba80 (the pairing of the values with the fields is Hex-Rays' order of the stores).
struct Prius {
    float idealLength = 1.5f, jointSkew = 1.2f, outerJointNudge = 0.02f, centerJointNudge = 0.15f, dissolveTime = 0.5f, collisionRadius = 0.2f, maxLineCheckLength = 5.0f;
    std::string centerJoint = "chest";
    std::vector<uint32_t> hints;
};

// The green channel of a BC1 texture's mip of `size` texels a side.
WebBlanketMask ShapeMask(const as::Texture& t, uint32_t size) {
    if (t.dxgiFormat != kBc1 || t.width != t.height) throw std::runtime_error("web blanket: the shape texture is not a square BC1 texture");
    size_t at = 0;
    uint32_t w = t.width;
    for (uint32_t mip = 0; w > size && mip + 1 < t.mips; ++mip, w /= 2) at += size_t(w / 4) * (w / 4) * 8;
    const uint32_t blocks = w / 4;
    if (at + size_t(blocks) * blocks * 8 > t.data.size()) throw std::runtime_error("web blanket: the shape texture's mip is cut short");
    WebBlanketMask m;
    m.size = w;
    m.cover.resize(size_t(w) * w);
    for (uint32_t by = 0; by < blocks; ++by) {
        for (uint32_t bx = 0; bx < blocks; ++bx) {
            const uint8_t* b = t.data.data() + at + (size_t(by) * blocks + bx) * 8;
            const uint16_t c0 = uint16_t(b[0] | b[1] << 8), c1 = uint16_t(b[2] | b[3] << 8);
            const int g0 = ((c0 >> 5) & 63) * 255 / 63, g1 = ((c1 >> 5) & 63) * 255 / 63;
            const int g[4] = {g0, g1, c0 > c1 ? (2 * g0 + g1) / 3 : (g0 + g1) / 2, c0 > c1 ? (g0 + 2 * g1) / 3 : 0};
            uint32_t bits;
            std::memcpy(&bits, b + 4, 4);
            for (uint32_t i = 0; i < 16; ++i) m.cover[size_t(by * 4 + i / 4) * w + bx * 4 + i % 4] = uint8_t(g[(bits >> (2 * i)) & 3]);
        }
    }
    return m;
}

// The blanket actor of the install: its model, Prius and shape mask, and the grid's joints.
struct Blanket {
    as::Model model;
    Prius prius;
    WebBlanketMask mask;
    size_t grid[kGrid][kGrid];  // [row][column] -> joint
    Vec3 bind[kGrid][kGrid];    // the joints' bind positions on the 1 m sheet
    std::vector<Mat4> bindModel;  // every joint's bind model matrix (the inverse of the model's inverse bind)

    explicit Blanket(const as::Archives& archives) : model(as::LoadModel(archives, as::ActorModel(archives, kBlanketActor))) {
        const as::ConfigNode p = as::ActorComponent(archives, kBlanketActor, "WebBlanket");
        const auto number = [&](const char* name, float* out) {
            if (const as::ConfigNode* f = p.find(name); f && f->kind == as::ConfigNode::Kind::Number) *out = f->f32();
        };
        number("IdealLength", &prius.idealLength);
        number("JointSkew", &prius.jointSkew);
        number("OuterJointNudge", &prius.outerJointNudge);
        number("CenterJointNudge", &prius.centerJointNudge);
        number("DissolveTime", &prius.dissolveTime);
        number("CollisionRadius", &prius.collisionRadius);
        number("MaxLineCheckLength", &prius.maxLineCheckLength);
        if (const as::ConfigNode* c = p.find("CenterJointName"); c && c->kind == as::ConfigNode::Kind::String && !c->text.empty()) prius.centerJoint = c->text;
        if (const as::ConfigNode* list = p.find("JointHints"); list && list->kind == as::ConfigNode::Kind::Array)
            for (const as::ConfigNode& h : list->items)
                if (const as::ConfigNode* n = h.find("JointOrLocatorName"); n && n->kind == as::ConfigNode::Kind::String) prius.hints.push_back(as::NameHash(n->text));
        bool found[kGrid][kGrid] = {};
        bindModel.resize(model.joints.size());
        for (size_t i = 0; i < model.joints.size(); ++i) {
            Mat4 inverse;
            std::memcpy(&inverse, model.joints[i].inverseBind.data(), sizeof inverse);
            bindModel[i] = msm2::InverseAffine(inverse);
            int r = 0, c = 0;
            if (std::sscanf(model.joints[i].name.c_str(), "r%d_c%d", &r, &c) != 2 || r < 1 || r > kGrid || c < 1 || c > kGrid) continue;
            grid[r - 1][c - 1] = i;
            bind[r - 1][c - 1] = {bindModel[i].r[3].x, bindModel[i].r[3].y, bindModel[i].r[3].z};
            found[r - 1][c - 1] = true;
        }
        for (const auto& row : found)
            for (const bool f : row)
                if (!f) throw std::runtime_error("web blanket: the model lacks a joint of its 6 x 6 grid");
        const as::Material material = as::LoadMaterial(archives, model.materials.at(model.meshes.at(0).material));
        const auto slot = std::find_if(material.slots.begin(), material.slots.end(), [](const as::Material::Slot& s) { return s.nameHash == kShapeSlot; });
        if (slot == material.slots.end()) throw std::runtime_error("web blanket: the material has no shape texture slot");
        mask = ShapeMask(as::LoadTexture(archives, slot->texture), kMaskSize);
    }
};

Vec3 Add(const Vec3& a, const Vec3& b, float k) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }

}  // namespace

float WebBlanketMask::at(float u, float v, float reach) const {
    if (size == 0) return 0.0f;
    const auto texel = [&](float x) { return std::min(int(size) - 1, std::max(0, int(x * float(size)))); };
    const int x0 = texel(u - reach), x1 = texel(u + reach), y0 = texel(v - reach), y1 = texel(v + reach);
    uint32_t sum = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) sum += cover[size_t(y) * size + size_t(x)];
    return float(sum) / (255.0f * float((x1 - x0 + 1) * (y1 - y0 + 1)));
}

std::vector<WebBlanketEvent> WebBlanketEventsOf(std::span<const uint8_t> clipAsset) {
    const as::Dat1 dat(clipAsset);
    const float duration = as::ClipDuration(dat);
    std::vector<WebBlanketEvent> out;
    for (const as::AnimEvent& a : as::ClipEvents(dat)) {
        if (a.type != kWebBlanketActivateEvent) continue;
        WebBlanketEvent e;
        e.time = float(a.time) / 65535.0f * duration;
        // The four stealth kills' events have no payload: Coverage 0, no SpawnJoint or CenteredJoint, SpawnOrientationType 0.
        if (a.payload.kind == as::ConfigNode::Kind::Object)
            for (const char* field : {"Coverage", "SpawnJoint", "CenteredJoint"})
                if (const as::ConfigNode* f = a.payload.find(field); f && (f->kind == as::ConfigNode::Kind::Number ? f->number != 0.0 : !f->text.empty())) e.hosted = false;
        out.push_back(e);
    }
    return out;
}

struct HostWebBlankets::Impl {
    struct Live {
        int ped;
        float age = 0.0f;
        std::vector<Mat4> joints;
    };
    const as::Archives* archives;
    std::vector<std::vector<uint8_t>> animsets;  // the enemy's, read on first use
    std::unique_ptr<Blanket> blanket;
    bool failed = false;
    uint32_t guestClass = 0;
    int ped = 0;
    std::vector<WebBlanketEvent> events;
    std::vector<bool> fired;
    float last = 0.0f;
    std::vector<Live> lives;
    std::vector<WebBlanketSheet> sheets;
    uint32_t skipped = 0;

    // The events of the guest class's clip in the enemy's animsets (the GTA peds' MSM2 enemy, the hunter).
    std::vector<WebBlanketEvent> eventsOf(uint32_t cls) {
        if (animsets.empty())
            for (const std::string& path : msm2::animgraph::Animsets(*archives, "hunter")) animsets.push_back(archives->Extract(path));
        for (const std::vector<uint8_t>& set : animsets) {
            const uint32_t key = AnimsetClassClip(set, cls);
            if (key == 0) continue;
            for (const std::vector<uint8_t>& holder : animsets)
                if (const uint64_t asset = AnimsetClipAsset(holder, key)) return WebBlanketEventsOf(archives->Extract(asset));
        }
        return {};
    }

    Blanket* model() {
        if (!blanket && !failed) {
            try {
                blanket = std::make_unique<Blanket>(*archives);
            } catch (const std::exception& e) {
                std::fprintf(stderr, "web blanket: %s\n", e.what());
                failed = true;
            }
        }
        return blanket.get();
    }

    // OURS (header): the grid over the victim. False when the victim is gone.
    bool drape(Live& l, WebBlanketWorld& world) {
        const Blanket& b = *blanket;
        const Prius& p = b.prius;
        Mat4 actor;
        if (!world.actor(l.ped, &actor)) return false;
        Vec3 centre{actor.r[3].x, actor.r[3].y, actor.r[3].z};
        if (!world.bone(l.ped, as::NameHash(p.centerJoint), &centre)) world.bone(l.ped, as::NameHash("igLoc_" + p.centerJoint), &centre);
        const Vec3 up{0.0f, 1.0f, 0.0f};
        const auto floorUnder = [&](const Vec3& at, float fallback) {
            Vec3 hit;
            return world.ray(Add(at, up, 1.0f), Add(at, up, -p.maxLineCheckLength), &hit) ? hit.y : fallback;
        };
        const float floor = floorUnder(centre, actor.r[3].y);
        // The sheet's sides along the victim's actor, flat on the ground.
        Vec3 side{actor.r[0].x, 0.0f, actor.r[0].z};
        const float n = std::sqrt(side.x * side.x + side.z * side.z);
        side = n > 1e-4f ? Vec3{side.x / n, 0.0f, side.z / n} : Vec3{1.0f, 0.0f, 0.0f};
        const Vec3 ahead{side.z, 0.0f, -side.x};
        std::vector<Vec3> hints;
        for (const uint32_t h : p.hints)
            if (Vec3 at; world.bone(l.ped, h, &at)) hints.push_back(at);
        hints.push_back(centre);
        // A joint's model matrix that takes the sheet's point `from` to `to`, the sheet's x along the side, its y ahead, its z up, at the blanket's length:
        // the joint's bind matrix times that placement of the model's space (so the skin, inverse bind times it, is the placement itself).
        const float scale = p.idealLength;
        const auto placed = [&](size_t joint, const Vec3& from, const Vec3& to) {
            const Vec3 moved = Add(Add(Add(to, side, -from.x * scale), ahead, -from.y * scale), up, -from.z * scale);
            return msm2::Mul(b.bindModel[joint], Mat4{{{side.x * scale, 0, side.z * scale, 0}, {ahead.x * scale, 0, ahead.z * scale, 0}, {0, scale, 0, 0}, {moved.x, moved.y, moved.z, 1}}});
        };
        // Every joint that is not of the grid (the root) keeps the sheet's own place at the centre on the floor.
        l.joints.resize(b.model.joints.size());
        for (size_t i = 0; i < l.joints.size(); ++i) l.joints[i] = placed(i, {0.0f, 0.0f, 0.0f}, {centre.x, floor, centre.z});
        const float half = 0.5f;
        for (int r = 0; r < kGrid; ++r) {
            for (int c = 0; c < kGrid; ++c) {
                // The bind position on the 1 m sheet, drawn towards the centre by the skew, at the blanket's length.
                const auto skew = [&](float x) { return std::copysign(std::pow(std::fabs(x) / half, p.jointSkew) * half, x); };
                const float x = skew(b.bind[r][c].x) * scale, z = skew(b.bind[r][c].y) * scale;
                Vec3 at = Add(Add({centre.x, floor, centre.z}, side, x), ahead, z);
                at.y = floorUnder(at, floor) + p.outerJointNudge;
                // Over the body: a joint within kBodyPlateau of a hint joint lies CenterJointNudge above it, and comes down to the floor by kBodyReach.
                for (const Vec3& h : hints) {
                    const float dx = at.x - h.x, dz = at.z - h.z, d = std::sqrt(dx * dx + dz * dz);
                    const float part = std::min(1.0f, std::max(0.0f, (kBodyReach - d) / (kBodyReach - kBodyPlateau)));
                    at.y = std::max(at.y, floor + (h.y + p.centerJointNudge - floor) * part);
                }
                l.joints[b.grid[r][c]] = placed(b.grid[r][c], b.bind[r][c], at);
            }
        }
        return true;
    }
};

HostWebBlankets::HostWebBlankets(const as::Archives& archives) : m_(std::make_unique<Impl>()) { m_->archives = &archives; }
HostWebBlankets::~HostWebBlankets() = default;

void HostWebBlankets::reset() {
    m_->lives.clear();
    m_->sheets.clear();
    m_->guestClass = 0;
    m_->ped = 0;
    m_->events.clear();
    m_->fired.clear();
    m_->last = 0.0f;
}

void HostWebBlankets::setGuest(uint32_t guestClass, int ped) {
    Impl& m = *m_;
    if (guestClass == m.guestClass && ped == m.ped) return;
    m.guestClass = guestClass;
    m.ped = ped;
    m.events.clear();
    if (guestClass != 0 && ped != 0) {
        try {
            m.events = m.eventsOf(guestClass);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "web blanket: guest class %08x: %s\n", guestClass, e.what());
        }
    }
    m.fired.assign(m.events.size(), false);
    m.last = 0.0f;
}

void HostWebBlankets::frame(bool playing, float clipTime, float dt, WebBlanketWorld& world) {
    Impl& m = *m_;
    if (playing) {
        if (clipTime < m.last) m.fired.assign(m.events.size(), false);  // the clip restarted
        m.last = clipTime;
        for (size_t i = 0; i < m.events.size(); ++i) {
            if (m.fired[i] || clipTime < m.events[i].time) continue;
            m.fired[i] = true;
            if (!m.events[i].hosted || !m.model()) {
                ++m.skipped;
                continue;
            }
            std::erase_if(m.lives, [&](const Impl::Live& l) { return l.ped == m.ped; });  // 0x3ee560: a victim has one blanket
            Impl::Live l{m.ped, 0.0f, {}};
            if (m.drape(l, world)) m.lives.push_back(std::move(l));
        }
    }
    m.sheets.clear();
    std::erase_if(m.lives, [&](Impl::Live& l) {
        l.age += dt;
        const float over = l.age - kBlanketSeconds, fade = m.blanket->prius.dissolveTime;
        if (over >= fade) return true;
        if (l.age < kSettleSeconds && !m.drape(l, world)) return true;
        m.sheets.push_back({&m.blanket->model, &m.blanket->mask, l.joints, over > 0.0f && fade > 0.0f ? over / fade : 0.0f, l.ped});
        return false;
    });
}

const std::vector<WebBlanketSheet>& HostWebBlankets::sheets() const { return m_->sheets; }
uint32_t HostWebBlankets::skipped() const { return m_->skipped; }

}  // namespace msm2host
